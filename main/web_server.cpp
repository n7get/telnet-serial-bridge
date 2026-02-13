#include "web_server.h"
#include "ota_handler.h"
#include "nvs_manager.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include <cstring>
#include <cstdlib>
#include <inttypes.h>
#include <cctype>

static const char *TAG = "web_server";
static bridge_config_t *s_config = nullptr;
static config_update_callback_t s_update_callback = nullptr;

static const char *html_page_template = R"html(
<!DOCTYPE html>
<html>
<head>
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0">
    <title>Serial Bridge Configuration</title>
    <style>
        body { font-family: Arial, sans-serif; max-width: 600px; margin: 50px auto; padding: 20px; }
        h1 { color: #333; }
        .form-group { margin-bottom: 15px; }
        label { display: block; margin-bottom: 5px; font-weight: bold; }
        input[type="text"], input[type="password"], input[type="number"] {
            width: 100%%; padding: 8px; box-sizing: border-box; border: 1px solid #ddd; border-radius: 4px;
        }
        button { background-color: #4CAF50; color: white; padding: 10px 20px; border: none;
                 border-radius: 4px; cursor: pointer; font-size: 16px; }
        button:hover { background-color: #45a049; }
        .success { color: green; margin-top: 10px; }
        .info { background-color: #e7f3fe; padding: 10px; border-left: 4px solid #2196F3; margin-bottom: 20px; }
        .ota-link { margin-top: 30px; padding: 15px; background-color: #fff3cd; border-left: 4px solid #ffc107; }
        .ota-link a { color: #856404; font-weight: bold; text-decoration: none; }
        .ota-link a:hover { text-decoration: underline; }
    </style>
</head>
<body>
    <h1>Serial Bridge Configuration</h1>

    <div class="info">
        Configure your serial bridge settings below. Changes will be saved to flash memory.
    </div>

    <form action="/config" method="POST">
        <h2>Network Settings</h2>
        <div class="form-group">
            <label for="hostname">Hostname:</label>
            <input type="text" id="hostname" name="hostname" value="%s" maxlength="31" pattern="[a-zA-Z0-9-]+" title="Only letters, numbers, and hyphens allowed" required>
            <small>Used for mDNS (access via hostname.local)</small>
        </div>

        <h2>Access Point Settings</h2>
        <div class="form-group">
            <label for="ap_ssid">AP SSID:</label>
            <input type="text" id="ap_ssid" name="ap_ssid" value="%s" maxlength="31" required>
        </div>

        <div class="form-group">
            <label for="ap_pass">AP Password (optional):</label>
            <input type="password" id="ap_pass" name="ap_pass" value="%s" maxlength="63">
        </div>

        <h2>Station Mode Settings</h2>
        <div class="form-group">
            <label for="sta_ssid">STA SSID (leave empty for AP mode only):</label>
            <input type="text" id="sta_ssid" name="sta_ssid" value="%s" maxlength="31">
        </div>

        <div class="form-group">
            <label for="sta_pass">STA Password (optional):</label>
            <input type="password" id="sta_pass" name="sta_pass" value="%s" maxlength="63">
        </div>

        <h2>UART Settings</h2>
        <div class="form-group">
            <label for="baud_rate">Baud Rate:</label>
            <input type="number" id="baud_rate" name="baud_rate" value="%u" min="300" max="921600" required>
        </div>

        <button type="submit">Save Configuration</button>
    </form>

    <div class="ota-link">
        <strong>📦 Firmware Update:</strong> <a href="/ota">Upload new firmware (OTA)</a>
    </div>
</body>
</html>
)html";

static const char *success_page = R"html(
<!DOCTYPE html>
<html>
<head>
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0">
    <title>Configuration Saved</title>
    <style>
        body { font-family: Arial, sans-serif; max-width: 600px; margin: 50px auto; padding: 20px; text-align: center; }
        .success { color: green; font-size: 24px; margin: 20px 0; }
        a { color: #2196F3; text-decoration: none; }
        a:hover { text-decoration: underline; }
    </style>
</head>
<body>
    <h1>Configuration Saved</h1>
    <div class="success">✓ Configuration saved successfully!</div>
    <p>Your settings have been saved to flash memory.</p>
    <p><a href="/">Back to Configuration</a></p>
</body>
</html>
)html";

static void url_decode(char *dst, const char *src) {
    char a, b;
    while (*src) {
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
    strncpy(temp, p, len);
    temp[len] = '\0';
    url_decode(value, temp);

    return 1;
}

static esp_err_t root_handler(httpd_req_t *req) {
    char *response = (char*)malloc(4096);
    if (response == nullptr) {
        httpd_resp_send_500(req);
        return ESP_FAIL;
    }

    snprintf(response, 4096, html_page_template,
             s_config->ap_ssid,
             s_config->hostname,
             s_config->ap_password,
             s_config->sta_ssid,
             s_config->sta_password,
             s_config->baud_rate);

    httpd_resp_set_type(req, "text/html");
    httpd_resp_send(req, response, strlen(response));

    free(response);
    return ESP_OK;
}

static esp_err_t config_handler(httpd_req_t *req) {
    char buf[512];
    int ret, remaining = req->content_len;

    if (remaining >= sizeof(buf)) {
        httpd_resp_send_500(req);
        return ESP_FAIL;
    }

    ret = httpd_req_recv(req, buf, remaining);
    if (ret <= 0) {
        httpd_resp_send_500(req);
        return ESP_FAIL;
    }
    buf[ret] = '\0';

    ESP_LOGI(TAG, "Received POST data: %s", buf);

    // Parse form data
    char temp[MAX_PASSWORD_LEN];

    parse_post_data(buf, "hostname", s_config->hostname, MAX_HOSTNAME_LEN);
    parse_post_data(buf, "ap_ssid", s_config->ap_ssid, MAX_SSID_LEN);
    parse_post_data(buf, "ap_pass", s_config->ap_password, MAX_PASSWORD_LEN);
    parse_post_data(buf, "sta_ssid", s_config->sta_ssid, MAX_SSID_LEN);
    parse_post_data(buf, "sta_pass", s_config->sta_password, MAX_PASSWORD_LEN);

    if (parse_post_data(buf, "baud_rate", temp, sizeof(temp))) {
        s_config->baud_rate = atoi(temp);
    }

    // Save to NVS
    esp_err_t err = nvs_save_config(s_config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to save config to NVS");
        httpd_resp_send_500(req);
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "Configuration updated: AP_SSID=%s, STA_SSID=%s, Baud=%" PRIu32,
             s_config->ap_ssid, s_config->sta_ssid, s_config->baud_rate);

    // Notify callback
    if (s_update_callback) {
        s_update_callback(s_config);
    }

    httpd_resp_set_type(req, "text/html");
    httpd_resp_send(req, success_page, strlen(success_page));

    return ESP_OK;
}

esp_err_t web_server_init(bridge_config_t *config, config_update_callback_t callback) {
    s_config = config;
    s_update_callback = callback;

    httpd_handle_t server = NULL;
    httpd_config_t http_config = HTTPD_DEFAULT_CONFIG();
    http_config.server_port = 80;
    http_config.max_uri_handlers = 8;

    ESP_LOGI(TAG, "Starting HTTP server on port %d", http_config.server_port);

    if (httpd_start(&server, &http_config) == ESP_OK) {
        httpd_uri_t root_uri = {
            .uri       = "/",
            .method    = HTTP_GET,
            .handler   = root_handler,
            .user_ctx  = NULL
        };
        httpd_register_uri_handler(server, &root_uri);

        httpd_uri_t config_uri = {
            .uri       = "/config",
            .method    = HTTP_POST,
            .handler   = config_handler,
            .user_ctx  = NULL
        };
        httpd_register_uri_handler(server, &config_uri);

        // Register OTA handlers
        ota_handler_register(server);

        ESP_LOGI(TAG, "HTTP server started successfully");
        return ESP_OK;
    }

    ESP_LOGE(TAG, "Failed to start HTTP server");
    return ESP_FAIL;
}
