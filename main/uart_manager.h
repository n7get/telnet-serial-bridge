#pragma once

#include "config.h"
#include "esp_err.h"

esp_err_t uart_manager_init(const bridge_config_t *config);
esp_err_t uart_manager_reconfigure(uint32_t baud_rate);
int uart_manager_read(uint8_t *data, size_t length, uint32_t timeout_ms);
int uart_manager_write(const uint8_t *data, size_t length);
