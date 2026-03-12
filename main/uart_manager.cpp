#include "uart_manager.h"
#include "driver/uart.h"
#include "esp_log.h"
#include <inttypes.h>

static const char *TAG = "uart_manager";
static uart_port_t s_uart_num = UART_NUM_1;

#define UART_BUF_SIZE (1024)

// Kantronics-style command to force exit/reset from KISS mode.
static constexpr uint8_t KISS_EXIT_SEQUENCE[] = {0xC0, 0xFF, 0xC0};

esp_err_t uart_manager_init(const bridge_config_t *config) {
    s_uart_num = (uart_port_t)config->uart_num;

    uart_config_t uart_config = {
        .baud_rate = (int)config->baud_rate,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .rx_flow_ctrl_thresh = 122,
        .source_clk = UART_SCLK_DEFAULT,
        .flags = {},
    };

    ESP_ERROR_CHECK(uart_driver_install(s_uart_num, UART_BUF_SIZE * 2, UART_BUF_SIZE * 2, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(s_uart_num, &uart_config));
    ESP_ERROR_CHECK(uart_set_pin(s_uart_num, config->uart_tx_pin, config->uart_rx_pin,
                                  UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));

    // Explicitly disable loopback mode
    ESP_ERROR_CHECK(uart_set_loop_back(s_uart_num, false));

    int reset_written = uart_write_bytes(s_uart_num,
                                         reinterpret_cast<const char *>(KISS_EXIT_SEQUENCE),
                                         sizeof(KISS_EXIT_SEQUENCE));
    if (reset_written == (int)sizeof(KISS_EXIT_SEQUENCE)) {
        ESP_ERROR_CHECK(uart_wait_tx_done(s_uart_num, pdMS_TO_TICKS(100)));
        ESP_LOGI(TAG, "Sent Kantronics KISS reset command after UART init");
    } else {
        ESP_LOGW(TAG, "Failed to send full KISS reset sequence: %d/%zu bytes",
                 reset_written, sizeof(KISS_EXIT_SEQUENCE));
    }

    ESP_LOGI(TAG, "UART%d initialized: baud=%" PRIu32 ", TX=%d, RX=%d",
             s_uart_num, config->baud_rate, config->uart_tx_pin, config->uart_rx_pin);

    return ESP_OK;
}

esp_err_t uart_manager_reconfigure(uint32_t baud_rate) {
    ESP_LOGI(TAG, "Reconfiguring UART baud rate to %" PRIu32, baud_rate);
    return uart_set_baudrate(s_uart_num, baud_rate);
}

int uart_manager_read(uint8_t *data, size_t length, uint32_t timeout_ms) {
    int len = uart_read_bytes(s_uart_num, data, length, pdMS_TO_TICKS(timeout_ms));
    if (len > 0) {
        ESP_LOGD(TAG, "Read %d bytes from UART", len);
    }
    return len;
}

int uart_manager_write(const uint8_t *data, size_t length) {
    int written = uart_write_bytes(s_uart_num, data, length);
    if (written < 0) {
        ESP_LOGE(TAG, "Failed to write to UART: %d", written);
    } else if (written != length) {
        ESP_LOGW(TAG, "Partial UART write: %d/%zu bytes", written, length);
    } else {
        ESP_LOGI(TAG, "Wrote %d bytes to UART", written);
    }

    // Flush to ensure data is sent
    uart_wait_tx_done(s_uart_num, pdMS_TO_TICKS(100));

    return written;
}
