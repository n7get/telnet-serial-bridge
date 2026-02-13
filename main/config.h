#pragma once

#include <cstring>

#define MAX_SSID_LEN 32
#define MAX_PASSWORD_LEN 64
#define MAX_HOSTNAME_LEN 32

struct bridge_config_t {
    char ap_ssid[MAX_SSID_LEN];
    char ap_password[MAX_PASSWORD_LEN];
    char sta_ssid[MAX_SSID_LEN];
    char sta_password[MAX_PASSWORD_LEN];
    char hostname[MAX_HOSTNAME_LEN];
    uint32_t baud_rate;
    int uart_num;
    int uart_rx_pin;
    int uart_tx_pin;
    int wifi_led_pin;
    int connected_led_pin;

    bridge_config_t() {
        memset(this, 0, sizeof(bridge_config_t));
    }
};
