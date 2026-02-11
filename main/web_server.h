#pragma once

#include "config.h"
#include "esp_err.h"

typedef void (*config_update_callback_t)(const bridge_config_t *new_config);

esp_err_t web_server_init(bridge_config_t *config, config_update_callback_t callback);
