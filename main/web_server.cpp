#include "web_server.h"
#include "web_templates.h"
#include "wifi_manager.h"
#include "ota_handler.h"
#include "nvs_manager.h"
#include "telnet_server.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_app_desc.h"
#include "esp_ota_ops.h"
#include <cstring>
#include <cstdlib>
#include <inttypes.h>
#include <cctype>

static const char *TAG = "web_server";
static bridge_config_t *s_config = nullptr;
static config_update_callback_t s_update_callback = nullptr;

static esp_err_t recv_request_body(httpd_req_t *req, char *buf, size_t buf_size, int *out_len) {
    if (req == nullptr || buf == nullptr || out_len == nullptr || buf_size == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    int remaining = req->content_len;
    int total_read = 0;

    if (remaining <= 0 || remaining >= static_cast<int>(buf_size)) {
        return ESP_ERR_INVALID_SIZE;
    }

    while (remaining > 0) {
        int read_now = httpd_req_recv(req, buf + total_read, remaining);
        if (read_now == HTTPD_SOCK_ERR_TIMEOUT) {
            continue;
        }
        if (read_now <= 0) {
            return ESP_FAIL;
        }

        total_read += read_now;
        remaining -= read_now;
    }

    buf[total_read] = '\0';
    *out_len = total_read;
    return ESP_OK;
}

// Helper functions
static void url_decode(char *dst, const char *src, size_t dst_size) {
    char a, b;
    char *dst_end = dst + dst_size - 1;
    
    while (*src && dst < dst_end) {
        if ((*src == '%') && ((a = src[1]) && (b = src[2])) && (isxdigit(a) && isxdigit(b))) {
            if (a >= 'a') a -= 'a'-'A';
            if (a >= 'A') a -= ('A' - 10);
            else a -= '0';
            if (b >= 'a') b -= 'a'-'A';
            if (b >= 'A') b -= ('A' - 10);
            else b -= '0';
            *dst++ = 16*a+b;
            src+=3;
        } else if (*src == '+') {
            *dst++ = ' ';
            src++;
        } else {
            *dst++ = *src++;
        }
    }
    *dst = '\0';
}

static int parse_post_data(char *buf, const char *key, char *value, size_t value_len) {
    char *p = strstr(buf, key);
    if (p == nullptr) {
        value[0] = '\0';
        return 0;
    }

    p += strlen(key);
    if (*p != '=') {
        value[0] = '\0';
        return 0;
    }
    p++;

    char *end = strchr(p, '&');
    size_t len = end ? (end - p) : strlen(p);
    if (len >= value_len) len = value_len - 1;

    char temp[256];
    if (len >= sizeof(temp)) len = sizeof(temp) - 1;
    strncpy(temp, p, len);
    temp[len] = '\0';
    url_decode(value, temp, value_len);

    return 1;
}

// GET / - Home page
static esp_err_t root_handler(httpd_req_t *req) {
    char *response = (char *)malloc(8192);
    if (response == NULL) {
        httpd_resp_send_500(req);
        return ESP_FAIL;
    }

    snprintf(response, 8192, home_page_template,
             s_config->hostname,  // Page title
             common_styles,       // CSS
             s_config->hostname); // Header title

    httpd_resp_set_type(req, "text/html");
    httpd_resp_send(req, response, strlen(response));
    free(response);
    return ESP_OK;
}

// GET /config - Configuration page
static esp_err_t config_page_handler(httpd_req_t *req) {
    char *response = (char *)malloc(16384);
    if (response == NULL) {
        httpd_resp_send_500(req);
        return ESP_FAIL;
    }

    snprintf(response, 16384, config_page_template,
             s_config->hostname,     // Page title
             common_styles,          // CSS
             s_config->hostname,     // Form fields...
             s_config->ap_ssid,
             s_config->ap_password,
             s_config->sta_ssid,
             s_config->sta_password,
             s_config->baud_rate);

    httpd_resp_set_type(req, "text/html");
    httpd_resp_send(req, response, strlen(response));
    free(response);
    return ESP_OK;
}

// GET /ota - OTA update page
static esp_err_t ota_page_handler(httpd_req_t *req) {
    char *response = (char *)malloc(16384);
    if (response == NULL) {
        httpd_resp_send_500(req);
        return ESP_FAIL;
    }

    const esp_app_desc_t *app_desc = esp_app_get_description();
    
    char git_hash[16];
    snprintf(git_hash, sizeof(git_hash), "%.7s", app_desc->version);
    
    snprintf(response, 16384, ota_page_template,
             s_config->hostname,        // Page title
             common_styles,             // CSS
             app_desc->version,         // App version
             git_hash,                  // Git hash (short)
             app_desc->date,            // Build date
             app_desc->time);           // Build time

    httpd_resp_set_type(req, "text/html");
    httpd_resp_send(req, response, strlen(response));
    free(response);
    return ESP_OK;
}

// POST /api/config - Save configuration
static esp_err_t api_config_handler(httpd_req_t *req) {
    const size_t BUF_SIZE = 2048;
    char *buf = (char *)malloc(BUF_SIZE);
    if (buf == NULL) {
        ESP_LOGE(TAG, "Failed to allocate buffer");
        httpd_resp_send_500(req);
        return ESP_FAIL;
    }

    if (req->content_len <= 0 || req->content_len >= static_cast<int>(BUF_SIZE)) {
        ESP_LOGE(TAG, "Invalid content length: %d", req->content_len);
        free(buf);
        httpd_resp_send_500(req);
        return ESP_FAIL;
    }

    int body_len = 0;
    if (recv_request_body(req, buf, BUF_SIZE, &body_len) != ESP_OK) {
        ESP_LOGE(TAG, "Failed to receive request body");
        free(buf);
        httpd_resp_send_500(req);
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "Received POST data (%d bytes)", body_len);

    // Parse form data
    char temp[MAX_PASSWORD_LEN];

    parse_post_data(buf, "hostname", s_config->hostname, MAX_HOSTNAME_LEN);
    parse_post_data(buf, "ap_ssid", s_config->ap_ssid, MAX_SSID_LEN);
    parse_post_data(buf, "ap_pass", s_config->ap_password, MAX_PASSWORD_LEN);
    parse_post_data(buf, "sta_ssid", s_config->sta_ssid, MAX_SSID_LEN);
    parse_post_data(buf, "sta_pass", s_config->sta_password, MAX_PASSWORD_LEN);

    // Ensure all strings are null-terminated
    s_config->hostname[MAX_HOSTNAME_LEN - 1] = '\0';
    s_config->ap_ssid[MAX_SSID_LEN - 1] = '\0';
    s_config->ap_password[MAX_PASSWORD_LEN - 1] = '\0';
    s_config->sta_ssid[MAX_SSID_LEN - 1] = '\0';
    s_config->sta_password[MAX_PASSWORD_LEN - 1] = '\0';

    if (parse_post_data(buf, "baud_rate", temp, sizeof(temp))) {
        s_config->baud_rate = atoi(temp);
    }

    // Save to NVS
    esp_err_t err = nvs_save_config(s_config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to save config to NVS");
        free(buf);
        httpd_resp_send_500(req);
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "Configuration updated");

    // Notify callback
    if (s_update_callback) {
        s_update_callback(s_config);
    }

    httpd_resp_set_type(req, "text/html");
    httpd_resp_send(req, success_page, strlen(success_page));

    free(buf);
    return ESP_OK;
}

// GET /api/status - Get telnet connection status
static esp_err_t api_status_handler(httpd_req_t *req) {
    char json[256];
    bool is_connected = telnet_server_is_connected();
    const char *client_ip = telnet_server_get_client_ip();
    
    snprintf(json, sizeof(json),
             "{\"telnet_connected\":%s,\"client_ip\":\"%s\"}",
             is_connected ? "true" : "false",
             is_connected ? client_ip : "");
    
    httpd_resp_set_type(req, "application/json");
    httpd_resp_send(req, json, strlen(json));
    return ESP_OK;
}

// POST /api/disconnect - Disconnect telnet client
static esp_err_t api_disconnect_handler(httpd_req_t *req) {
    telnet_server_disconnect_client();
    
    const char *json = "{\"status\":\"disconnected\"}";
    httpd_resp_set_type(req, "application/json");
    httpd_resp_send(req, json, strlen(json));
    return ESP_OK;
}

// GET /scan - Scan for WiFi networks
static esp_err_t scan_handler(httpd_req_t *req) {
    const int MAX_SCAN_RESULTS = 20;
    wifi_scan_result_t *scan_results = (wifi_scan_result_t *)malloc(sizeof(wifi_scan_result_t) * MAX_SCAN_RESULTS);
    
    if (scan_results == nullptr) {
        httpd_resp_send_500(req);
        return ESP_FAIL;
    }

    int count = wifi_manager_scan(scan_results, MAX_SCAN_RESULTS);
    
    char *json = (char *)malloc(4096);
    if (json == nullptr) {
        free(scan_results);
        httpd_resp_send_500(req);
        return ESP_FAIL;
    }

    int offset = 0;
    offset += snprintf(json + offset, 4096 - offset, "{\"networks\":[");
    
    for (int i = 0; i < count && offset < 4000; i++) {
        if (i > 0) {
            offset += snprintf(json + offset, 4096 - offset, ",");
        }
        offset += snprintf(json + offset, 4096 - offset,
                          "{\"ssid\":\"%s\",\"rssi\":%d,\"auth\":%d}",
                          scan_results[i].ssid,
                          scan_results[i].rssi,
                          scan_results[i].authmode);
    }
    
    offset += snprintf(json + offset, 4096 - offset, "]}");
    
    httpd_resp_set_type(req, "application/json");
    httpd_resp_send(req, json, strlen(json));
    
    free(json);
    free(scan_results);
    return ESP_OK;
}

// POST /reboot - Reboot device
static esp_err_t reboot_handler(httpd_req_t *req) {
    const char *json_response = "{\"status\":\"rebooting\"}";
    
    httpd_resp_set_type(req, "application/json");
    httpd_resp_send(req, json_response, strlen(json_response));
    
    ESP_LOGI(TAG, "Reboot requested via web interface");
    
    vTaskDelay(pdMS_TO_TICKS(500));
    esp_restart();
    
    return ESP_OK;
}

// Initialize web server
esp_err_t web_server_init(bridge_config_t *config, config_update_callback_t callback) {
    s_config = config;
    s_update_callback = callback;

    httpd_handle_t server = NULL;
    httpd_config_t http_config = HTTPD_DEFAULT_CONFIG();
    http_config.server_port = 80;
    http_config.max_uri_handlers = 16;
    http_config.stack_size = 8192;

    ESP_LOGI(TAG, "Starting HTTP server on port %d", http_config.server_port);

    if (httpd_start(&server, &http_config) == ESP_OK) {
        // GET / - Home page
        httpd_uri_t root_uri = {
            .uri       = "/",
            .method    = HTTP_GET,
            .handler   = root_handler,
            .user_ctx  = NULL
        };
        httpd_register_uri_handler(server, &root_uri);

        // GET /config - Config page
        httpd_uri_t config_page_uri = {
            .uri       = "/config",
            .method    = HTTP_GET,
            .handler   = config_page_handler,
            .user_ctx  = NULL
        };
        httpd_register_uri_handler(server, &config_page_uri);

        // POST /config - Legacy alias for save config
        httpd_uri_t config_save_legacy_uri = {
            .uri       = "/config",
            .method    = HTTP_POST,
            .handler   = api_config_handler,
            .user_ctx  = NULL
        };
        httpd_register_uri_handler(server, &config_save_legacy_uri);

        // POST /api/config - Save config
        httpd_uri_t config_save_uri = {
            .uri       = "/api/config",
            .method    = HTTP_POST,
            .handler   = api_config_handler,
            .user_ctx  = NULL
        };
        httpd_register_uri_handler(server, &config_save_uri);

        // GET /ota - OTA page
        httpd_uri_t ota_page_uri = {
            .uri       = "/ota",
            .method    = HTTP_GET,
            .handler   = ota_page_handler,
            .user_ctx  = NULL
        };
        httpd_register_uri_handler(server, &ota_page_uri);

        // GET /api/status - Status API
        httpd_uri_t status_uri = {
            .uri       = "/api/status",
            .method    = HTTP_GET,
            .handler   = api_status_handler,
            .user_ctx  = NULL
        };
        httpd_register_uri_handler(server, &status_uri);

        // POST /api/disconnect - Disconnect telnet
        httpd_uri_t disconnect_uri = {
            .uri       = "/api/disconnect",
            .method    = HTTP_POST,
            .handler   = api_disconnect_handler,
            .user_ctx  = NULL
        };
        httpd_register_uri_handler(server, &disconnect_uri);

        // GET /scan - Network scan
        httpd_uri_t scan_uri = {
            .uri       = "/scan",
            .method    = HTTP_GET,
            .handler   = scan_handler,
            .user_ctx  = NULL
        };
        httpd_register_uri_handler(server, &scan_uri);

        // POST /reboot - Reboot device
        httpd_uri_t reboot_uri = {
            .uri       = "/reboot",
            .method    = HTTP_POST,
            .handler   = reboot_handler,
            .user_ctx  = NULL
        };
        httpd_register_uri_handler(server, &reboot_uri);

        // Register OTA handlers
        ota_handler_register(server);

        ESP_LOGI(TAG, "HTTP server started successfully");
        return ESP_OK;
    }

    ESP_LOGE(TAG, "Failed to start HTTP server");
    return ESP_FAIL;
}
