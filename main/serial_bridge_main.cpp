#include "config.h"
#include "nvs_manager.h"
#include "wifi_manager.h"
#include "uart_manager.h"
#include "led_controller.h"
#include "telnet_server.h"
#include "web_server.h"
#include "ota_handler.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <inttypes.h>

static const char *TAG = "main";
static bridge_config_t g_config;

void wifi_status_changed(bool is_sta_connected, bool is_ap_mode) {
    led_controller_update_wifi_status(is_sta_connected, is_ap_mode);
}

void connection_status_changed(bool is_connected) {
    led_controller_update_connection_status(is_connected);
}

void config_updated(const bridge_config_t *new_config) {
    ESP_LOGI(TAG, "Configuration updated via web interface");

    // Check if hostname changed
    bool hostname_changed = (strcmp(g_config.hostname, new_config->hostname) != 0);

    // Check if WiFi settings changed
    bool wifi_changed = (strcmp(g_config.ap_ssid, new_config->ap_ssid) != 0) ||
                        (strcmp(g_config.ap_password, new_config->ap_password) != 0) ||
                        (strcmp(g_config.sta_ssid, new_config->sta_ssid) != 0) ||
                        (strcmp(g_config.sta_password, new_config->sta_password) != 0) ||
                        hostname_changed;

    // Check if UART baud rate changed
    bool uart_changed = (g_config.baud_rate != new_config->baud_rate);

    if (wifi_changed) {
        ESP_LOGI(TAG, "WiFi or hostname settings changed, restarting WiFi...");
        wifi_manager_restart(new_config);
    }

    if (uart_changed) {
        ESP_LOGI(TAG, "UART baud rate changed, reconfiguring UART...");
        uart_manager_reconfigure(new_config->baud_rate);
    }
}

extern "C" void app_main(void)
{
    ESP_LOGI(TAG, "Serial Bridge starting...");
    esp_log_level_set("esp_netif", ESP_LOG_WARN);
    esp_log_level_set("esp_netif_lwip", ESP_LOG_WARN);

    // Initialize NVS
    ESP_ERROR_CHECK(nvs_manager_init());
    ESP_LOGI(TAG, "NVS initialized");

    // Load configuration
    ESP_ERROR_CHECK(nvs_load_config(&g_config));
    ESP_LOGI(TAG, "Configuration loaded");
    ESP_LOGI(TAG, "  Hostname: %s", g_config.hostname);
    ESP_LOGI(TAG, "  AP SSID: %s", g_config.ap_ssid);
    ESP_LOGI(TAG, "  STA SSID: %s", g_config.sta_ssid[0] ? g_config.sta_ssid : "(not configured)");
    ESP_LOGI(TAG, "  Baud Rate: %" PRIu32, g_config.baud_rate);
    ESP_LOGI(TAG, "  UART: UART%d, TX=%d, RX=%d", g_config.uart_num, g_config.uart_tx_pin, g_config.uart_rx_pin);
    ESP_LOGI(TAG, "  LEDs: WiFi=%d, Connected=%d", g_config.wifi_led_pin, g_config.connected_led_pin);

    // Initialize LED controller
    ESP_ERROR_CHECK(led_controller_init(&g_config));
    ESP_LOGI(TAG, "LED controller initialized");

    // Initialize WiFi
    ESP_ERROR_CHECK(wifi_manager_init(&g_config, wifi_status_changed));
    ESP_LOGI(TAG, "WiFi initialized");

    // Initialize UART
    ESP_ERROR_CHECK(uart_manager_init(&g_config));
    ESP_LOGI(TAG, "UART initialized");

    // Initialize OTA
    ESP_ERROR_CHECK(ota_handler_init());
    ESP_LOGI(TAG, "OTA handler initialized");

    // Start web server
    ESP_ERROR_CHECK(web_server_init(&g_config, config_updated));
    ESP_LOGI(TAG, "Web server started");

    // Start telnet server
    ESP_ERROR_CHECK(telnet_server_init(connection_status_changed));
    ESP_LOGI(TAG, "Telnet server started");

    ESP_LOGI(TAG, "Serial Bridge initialization complete");
    ESP_LOGI(TAG, "Telnet server listening on port 23");
    ESP_LOGI(TAG, "Web interface: http://%s.local/ or http://<device-ip>/", g_config.hostname);
    ESP_LOGI(TAG, "OTA updates: http://%s.local/ota or http://<device-ip>/ota", g_config.hostname);
    ESP_LOGI(TAG, "Telnet server listening on port 23");
    ESP_LOGI(TAG, "Web configuration available at http://<device-ip>/");

    // Main loop (could be used for monitoring, status updates, etc.)
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(10000));
    }
}
