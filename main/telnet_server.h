#pragma once

#include "config.h"
#include "esp_err.h"

typedef void (*connection_status_callback_t)(bool is_connected);

esp_err_t telnet_server_init(connection_status_callback_t callback);
void telnet_server_task(void *pvParameters);
