#include "nvs_manager.h"
#include "nvs_flash.h"
#include "nvs.h"
#include "esp_log.h"
#include "sdkconfig.h"
#include <cstring>

static const char *TAG = "nvs_manager";
static const char *NVS_NAMESPACE = "serial_bridge";

esp_err_t nvs_manager_init() {
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    return ret;
}

esp_err_t nvs_load_config(bridge_config_t *config) {
    nvs_handle_t handle;
    esp_err_t err;

    err = nvs_open(NVS_NAMESPACE, NVS_READONLY, &handle);
    if (err != ESP_OK) {
        ESP_LOGI(TAG, "NVS not found, using defaults");

        // Load defaults from sdkconfig
        strncpy(config->ap_ssid, CONFIG_BRIDGE_DEFAULT_AP_SSID, MAX_SSID_LEN);
        strncpy(config->ap_password, CONFIG_BRIDGE_DEFAULT_AP_PASSWORD, MAX_PASSWORD_LEN);
        strncpy(config->sta_ssid, CONFIG_BRIDGE_DEFAULT_STA_SSID, MAX_SSID_LEN);
        strncpy(config->sta_password, CONFIG_BRIDGE_DEFAULT_STA_PASSWORD, MAX_PASSWORD_LEN);
        strncpy(config->hostname, "serial-bridge", MAX_HOSTNAME_LEN);
        config->baud_rate = CONFIG_BRIDGE_DEFAULT_BAUD_RATE;
        config->uart_num = CONFIG_BRIDGE_UART_NUM;
        config->uart_rx_pin = CONFIG_BRIDGE_UART_RX_PIN;
        config->uart_tx_pin = CONFIG_BRIDGE_UART_TX_PIN;
        config->wifi_led_pin = CONFIG_BRIDGE_WIFI_LED_PIN;
        config->connected_led_pin = CONFIG_BRIDGE_CONNECTED_LED_PIN;

        return ESP_OK;
    }

    size_t len;

    // Load AP SSID
    len = MAX_SSID_LEN;
    err = nvs_get_str(handle, "ap_ssid", config->ap_ssid, &len);
    if (err != ESP_OK) {
        strncpy(config->ap_ssid, CONFIG_BRIDGE_DEFAULT_AP_SSID, MAX_SSID_LEN);
    }

    // Load AP Password
    len = MAX_PASSWORD_LEN;
    err = nvs_get_str(handle, "ap_pass", config->ap_password, &len);
    if (err != ESP_OK) {
        strncpy(config->ap_password, CONFIG_BRIDGE_DEFAULT_AP_PASSWORD, MAX_PASSWORD_LEN);
    }

    // Load STA SSID
    len = MAX_SSID_LEN;
    err = nvs_get_str(handle, "sta_ssid", config->sta_ssid, &len);
    if (err != ESP_OK) {
        strncpy(config->sta_ssid, CONFIG_BRIDGE_DEFAULT_STA_SSID, MAX_SSID_LEN);
    }

    // Load STA Password
    len = MAX_PASSWORD_LEN;
    err = nvs_get_str(handle, "sta_pass", config->sta_password, &len);
    if (err != ESP_OK) {
        strncpy(config->sta_password, CONFIG_BRIDGE_DEFAULT_STA_PASSWORD, MAX_PASSWORD_LEN);
    }

    // Load hostname
    len = MAX_HOSTNAME_LEN;
    err = nvs_get_str(handle, "hostname", config->hostname, &len);
    if (err != ESP_OK) {
        strncpy(config->hostname, "serial-bridge", MAX_HOSTNAME_LEN);
    }

    // Load baud rate
    err = nvs_get_u32(handle, "baud_rate", &config->baud_rate);
    if (err != ESP_OK) {
        config->baud_rate = CONFIG_BRIDGE_DEFAULT_BAUD_RATE;
    }

    // Load GPIO pin assignments (not changeable through web, use defaults)
    config->uart_num = CONFIG_BRIDGE_UART_NUM;
    config->uart_rx_pin = CONFIG_BRIDGE_UART_RX_PIN;
    config->uart_tx_pin = CONFIG_BRIDGE_UART_TX_PIN;
    config->wifi_led_pin = CONFIG_BRIDGE_WIFI_LED_PIN;
    config->connected_led_pin = CONFIG_BRIDGE_CONNECTED_LED_PIN;

    nvs_close(handle);
    ESP_LOGI(TAG, "Configuration loaded from NVS");
    return ESP_OK;
}

esp_err_t nvs_save_config(const bridge_config_t *config) {
    nvs_handle_t handle;
    esp_err_t err;

    err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to open NVS handle: %s", esp_err_to_name(err));
        return err;
    }

    // Save AP SSID
    err = nvs_set_str(handle, "ap_ssid", config->ap_ssid);
    if (err != ESP_OK) goto error;

    // Save AP Password
    err = nvs_set_str(handle, "ap_pass", config->ap_password);
    if (err != ESP_OK) goto error;

    // Save STA SSID
    err = nvs_set_str(handle, "sta_ssid", config->sta_ssid);
    if (err != ESP_OK) goto error;

    // Save STA Password
    err = nvs_set_str(handle, "sta_pass", config->sta_password);
    if (err != ESP_OK) goto error;

    // Save hostname
    err = nvs_set_str(handle, "hostname", config->hostname);
    if (err != ESP_OK) goto error;

    // Save baud rate
    err = nvs_set_u32(handle, "baud_rate", config->baud_rate);
    if (err != ESP_OK) goto error;

    // Commit changes
    err = nvs_commit(handle);
    if (err != ESP_OK) goto error;

    nvs_close(handle);
    ESP_LOGI(TAG, "Configuration saved to NVS");
    return ESP_OK;

error:
    ESP_LOGE(TAG, "Failed to save configuration: %s", esp_err_to_name(err));
    nvs_close(handle);
    return err;
}
