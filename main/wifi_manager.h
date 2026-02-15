#pragma once

#include "config.h"
#include "esp_err.h"
#include "esp_wifi_types.h"

typedef void (*wifi_status_callback_t)(bool is_sta_connected, bool is_ap_mode);

typedef struct {
    char ssid[33];
    int8_t rssi;
    wifi_auth_mode_t authmode;
} wifi_scan_result_t;

esp_err_t wifi_manager_init(const bridge_config_t *config, wifi_status_callback_t callback);
esp_err_t wifi_manager_restart(const bridge_config_t *config);
bool wifi_manager_is_sta_connected();
bool wifi_manager_is_ap_mode();
int wifi_manager_scan(wifi_scan_result_t *results, int max_results);
