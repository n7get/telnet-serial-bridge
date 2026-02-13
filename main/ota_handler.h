#pragma once

#include "esp_err.h"
#include "esp_http_server.h"

/**
 * Initialize OTA handler
 * Returns ESP_OK on success
 */
esp_err_t ota_handler_init();

/**
 * Register OTA HTTP handler with the web server
 * @param server HTTP server handle
 * @return ESP_OK on success
 */
esp_err_t ota_handler_register(httpd_handle_t server);

/**
 * Get current OTA status (progress percentage)
 * @return Progress percentage (0-100)
 */
int ota_handler_get_progress();
