#pragma once

#include "config.h"
#include "esp_err.h"

esp_err_t nvs_manager_init();
esp_err_t nvs_load_config(bridge_config_t *config);
esp_err_t nvs_save_config(const bridge_config_t *config);
