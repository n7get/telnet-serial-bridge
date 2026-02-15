#include "wifi_manager.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_mac.h"
#include "mdns.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include <cstring>

static const char *TAG = "wifi_manager";
static const int WIFI_CONNECTED_BIT = BIT0;
static const int WIFI_FAIL_BIT = BIT1;

static EventGroupHandle_t s_wifi_event_group;
static wifi_status_callback_t s_status_callback = nullptr;
static bool s_is_sta_connected = false;
static bool s_is_ap_mode = false;
static int s_retry_num = 0;
static const int MAX_RETRY = 5;
static char s_hostname[32] = "serial-bridge";

static void wifi_event_handler(void* arg, esp_event_base_t event_base,
                               int32_t event_id, void* event_data) {
    if (event_base == WIFI_EVENT) {
        switch (event_id) {
            case WIFI_EVENT_STA_START:
                ESP_LOGI(TAG, "STA started, connecting...");
                esp_wifi_connect();
                break;

            case WIFI_EVENT_STA_DISCONNECTED:
                if (s_retry_num < MAX_RETRY) {
                    esp_wifi_connect();
                    s_retry_num++;
                    ESP_LOGI(TAG, "Retry to connect to the AP (attempt %d/%d)", s_retry_num, MAX_RETRY);
                } else {
                    xEventGroupSetBits(s_wifi_event_group, WIFI_FAIL_BIT);
                }
                s_is_sta_connected = false;
                if (s_status_callback) {
                    s_status_callback(s_is_sta_connected, s_is_ap_mode);
                }
                ESP_LOGI(TAG, "STA disconnected");
                break;

            case WIFI_EVENT_AP_START:
                ESP_LOGI(TAG, "AP started");
                s_is_ap_mode = true;
                if (s_status_callback) {
                    s_status_callback(s_is_sta_connected, s_is_ap_mode);
                }
                break;

            case WIFI_EVENT_AP_STACONNECTED: {
                wifi_event_ap_staconnected_t* event = (wifi_event_ap_staconnected_t*) event_data;
                ESP_LOGI(TAG, "Station " MACSTR " joined, AID=%d",
                         MAC2STR(event->mac), event->aid);
                break;
            }

            case WIFI_EVENT_AP_STADISCONNECTED: {
                wifi_event_ap_stadisconnected_t* event = (wifi_event_ap_stadisconnected_t*) event_data;
                ESP_LOGI(TAG, "Station " MACSTR " left, AID=%d",
                         MAC2STR(event->mac), event->aid);
                break;
            }

            default:
                break;
        }
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t* event = (ip_event_got_ip_t*) event_data;
        ESP_LOGI(TAG, "Got IP: " IPSTR, IP2STR(&event->ip_info.ip));
        s_retry_num = 0;
        s_is_sta_connected = true;
        s_is_ap_mode = false;
        if (s_status_callback) {
            s_status_callback(s_is_sta_connected, s_is_ap_mode);
        }
        
        // Start mDNS
        ESP_LOGI(TAG, "Starting mDNS with hostname: %s", s_hostname);
        esp_err_t err = mdns_init();
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "mDNS init failed: %s", esp_err_to_name(err));
        } else {
            mdns_hostname_set(s_hostname);
            mdns_instance_name_set("Serial Bridge");
            mdns_service_add(NULL, "_http", "_tcp", 80, NULL, 0);
            mdns_service_add(NULL, "_telnet", "_tcp", 23, NULL, 0);
            ESP_LOGI(TAG, "mDNS started, hostname: %s.local", s_hostname);
        }
        
        xEventGroupSetBits(s_wifi_event_group, WIFI_CONNECTED_BIT);
    }
}

esp_err_t wifi_manager_init(const bridge_config_t *config, wifi_status_callback_t callback) {
    s_status_callback = callback;
    s_wifi_event_group = xEventGroupCreate();

    // Store hostname
    strncpy(s_hostname, config->hostname, sizeof(s_hostname) - 1);
    s_hostname[sizeof(s_hostname) - 1] = '\0';

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    esp_netif_create_default_wifi_sta();
    esp_netif_create_default_wifi_ap();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_event_handler, NULL));

    // Configure WiFi mode based on whether STA SSID is set
    bool has_sta_ssid = (strlen(config->sta_ssid) > 0);

    if (has_sta_ssid) {
        ESP_LOGI(TAG, "Configuring WiFi in STA+AP mode");
        ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));

        // Configure STA
        wifi_config_t sta_config = {};
        strncpy((char*)sta_config.sta.ssid, config->sta_ssid, sizeof(sta_config.sta.ssid));
        strncpy((char*)sta_config.sta.password, config->sta_password, sizeof(sta_config.sta.password));
        sta_config.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;
        ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &sta_config));

        // Configure AP (fallback)
        wifi_config_t ap_config = {};
        strncpy((char*)ap_config.ap.ssid, config->ap_ssid, sizeof(ap_config.ap.ssid));
        strncpy((char*)ap_config.ap.password, config->ap_password, sizeof(ap_config.ap.password));
        ap_config.ap.ssid_len = strlen(config->ap_ssid);
        ap_config.ap.max_connection = 4;
        ap_config.ap.authmode = (strlen(config->ap_password) > 0) ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
        ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ap_config));

        ESP_ERROR_CHECK(esp_wifi_start());

        // Wait for connection or failure
        EventBits_t bits = xEventGroupWaitBits(s_wifi_event_group,
                WIFI_CONNECTED_BIT | WIFI_FAIL_BIT,
                pdFALSE, pdFALSE, pdMS_TO_TICKS(10000));

        if (bits & WIFI_CONNECTED_BIT) {
            ESP_LOGI(TAG, "Connected to STA SSID: %s", config->sta_ssid);
            // Stop AP mode since we're connected as STA
            ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
            s_is_ap_mode = false;
        } else {
            ESP_LOGI(TAG, "Failed to connect to STA, staying in AP mode");
            s_is_ap_mode = true;
        }
    } else {
        ESP_LOGI(TAG, "No STA SSID configured, starting in AP mode only");
        ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));

        wifi_config_t ap_config = {};
        strncpy((char*)ap_config.ap.ssid, config->ap_ssid, sizeof(ap_config.ap.ssid));
        strncpy((char*)ap_config.ap.password, config->ap_password, sizeof(ap_config.ap.password));
        ap_config.ap.ssid_len = strlen(config->ap_ssid);
        ap_config.ap.max_connection = 4;
        ap_config.ap.authmode = (strlen(config->ap_password) > 0) ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;

        ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ap_config));
        ESP_ERROR_CHECK(esp_wifi_start());

        s_is_ap_mode = true;
    }

    if (s_status_callback) {
        s_status_callback(s_is_sta_connected, s_is_ap_mode);
    }

    return ESP_OK;
}

esp_err_t wifi_manager_restart(const bridge_config_t *config) {
    ESP_LOGI(TAG, "Restarting WiFi with new configuration");

    ESP_ERROR_CHECK(esp_wifi_stop());
    s_retry_num = 0;
    s_is_sta_connected = false;
    s_is_ap_mode = false;

    return wifi_manager_init(config, s_status_callback);
}

bool wifi_manager_is_sta_connected() {
    return s_is_sta_connected;
}

bool wifi_manager_is_ap_mode() {
    return s_is_ap_mode;
}

int wifi_manager_scan(wifi_scan_result_t *results, int max_results) {
    if (results == nullptr || max_results <= 0) {
        return 0;
    }

    // Check current WiFi mode and ensure scanning is supported
    wifi_mode_t current_mode;
    esp_err_t err = esp_wifi_get_mode(&current_mode);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to get WiFi mode: %s", esp_err_to_name(err));
        return 0;
    }

    // If in AP-only mode, temporarily switch to APSTA to enable scanning
    bool need_mode_restore = false;
    wifi_mode_t original_mode = current_mode;
    
    if (current_mode == WIFI_MODE_AP) {
        ESP_LOGI(TAG, "Temporarily switching to APSTA mode for scanning");
        err = esp_wifi_set_mode(WIFI_MODE_APSTA);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "Failed to set APSTA mode: %s", esp_err_to_name(err));
            return 0;
        }
        need_mode_restore = true;
        vTaskDelay(pdMS_TO_TICKS(100)); // Give time for mode switch
    }

    wifi_scan_config_t scan_config = {
        .ssid = nullptr,
        .bssid = nullptr,
        .channel = 0,
        .show_hidden = false,
        .scan_type = WIFI_SCAN_TYPE_ACTIVE,
        .scan_time = {.active = {.min = 100, .max = 300}, .passive = 0},
        .home_chan_dwell_time = 0,
        .channel_bitmap = {.ghz_2_channels = 0, .ghz_5_channels = 0}
    };

    ESP_LOGI(TAG, "Starting WiFi scan...");
    err = esp_wifi_scan_start(&scan_config, true);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "WiFi scan failed: %s", esp_err_to_name(err));
        if (need_mode_restore) {
            esp_wifi_set_mode(original_mode);
        }
        return 0;
    }

    uint16_t ap_count = 0;
    esp_wifi_scan_get_ap_num(&ap_count);
    ESP_LOGI(TAG, "Found %d access points", ap_count);

    if (ap_count == 0) {
        if (need_mode_restore) {
            esp_wifi_set_mode(original_mode);
        }
        return 0;
    }

    // Allocate temporary buffer for scan results
    int count = (ap_count < max_results) ? ap_count : max_results;
    wifi_ap_record_t *ap_info = (wifi_ap_record_t *)malloc(sizeof(wifi_ap_record_t) * count);
    if (ap_info == nullptr) {
        ESP_LOGE(TAG, "Failed to allocate memory for scan results");
        if (need_mode_restore) {
            esp_wifi_set_mode(original_mode);
        }
        return 0;
    }

    uint16_t got_count = count;
    err = esp_wifi_scan_get_ap_records(&got_count, ap_info);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to get scan results: %s", esp_err_to_name(err));
        free(ap_info);
        if (need_mode_restore) {
            esp_wifi_set_mode(original_mode);
        }
        return 0;
    }

    // Copy results to output buffer
    for (int i = 0; i < got_count; i++) {
        strncpy(results[i].ssid, (char *)ap_info[i].ssid, sizeof(results[i].ssid) - 1);
        results[i].ssid[sizeof(results[i].ssid) - 1] = '\0';
        results[i].rssi = ap_info[i].rssi;
        results[i].authmode = ap_info[i].authmode;
    }

    free(ap_info);
    esp_wifi_scan_stop();
    
    // Restore original WiFi mode
    if (need_mode_restore) {
        ESP_LOGI(TAG, "Restoring AP-only mode");
        esp_wifi_set_mode(original_mode);
    }
    
    ESP_LOGI(TAG, "Scan completed, returned %d results", got_count);
    return got_count;
}
