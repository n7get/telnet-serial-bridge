#pragma once

#include "config.h"
#include "esp_err.h"

typedef void (*wifi_status_callback_t)(bool is_sta_connected, bool is_ap_mode);

esp_err_t wifi_manager_init(const bridge_config_t *config, wifi_status_callback_t callback);
esp_err_t wifi_manager_restart(const bridge_config_t *config);
bool wifi_manager_is_sta_connected();
bool wifi_manager_is_ap_mode();
