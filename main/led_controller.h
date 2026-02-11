#pragma once

#include "config.h"
#include "esp_err.h"

esp_err_t led_controller_init(const bridge_config_t *config);
void led_controller_update_wifi_status(bool is_sta_connected, bool is_ap_mode);
void led_controller_update_connection_status(bool is_connected);
