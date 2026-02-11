#include "led_controller.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/timers.h"
#include "esp_log.h"

static const char *TAG = "led_controller";

static int s_wifi_led_pin = -1;
static int s_connected_led_pin = -1;
static TimerHandle_t s_blink_timer = NULL;
static bool s_should_blink = false;
static bool s_blink_state = false;

static void blink_timer_callback(TimerHandle_t xTimer) {
    if (s_should_blink) {
        s_blink_state = !s_blink_state;
        gpio_set_level((gpio_num_t)s_wifi_led_pin, s_blink_state ? 1 : 0);
    }
}

esp_err_t led_controller_init(const bridge_config_t *config) {
    s_wifi_led_pin = config->wifi_led_pin;
    s_connected_led_pin = config->connected_led_pin;

    // Configure WiFi LED pin
    gpio_config_t wifi_led_conf = {
        .pin_bit_mask = (1ULL << s_wifi_led_pin),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&wifi_led_conf);
    gpio_set_level((gpio_num_t)s_wifi_led_pin, 0);

    // Configure Connected LED pin
    gpio_config_t conn_led_conf = {
        .pin_bit_mask = (1ULL << s_connected_led_pin),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&conn_led_conf);
    gpio_set_level((gpio_num_t)s_connected_led_pin, 0);

    // Create blink timer (500ms interval)
    s_blink_timer = xTimerCreate("led_blink", pdMS_TO_TICKS(500), pdTRUE, NULL, blink_timer_callback);
    if (s_blink_timer == NULL) {
        ESP_LOGE(TAG, "Failed to create blink timer");
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "LED controller initialized: WiFi LED=%d, Connected LED=%d",
             s_wifi_led_pin, s_connected_led_pin);

    return ESP_OK;
}

void led_controller_update_wifi_status(bool is_sta_connected, bool is_ap_mode) {
    if (is_sta_connected) {
        // STA connected: solid LED
        s_should_blink = false;
        xTimerStop(s_blink_timer, 0);
        gpio_set_level((gpio_num_t)s_wifi_led_pin, 1);
        ESP_LOGI(TAG, "WiFi LED: Solid (STA connected)");
    } else if (is_ap_mode) {
        // AP mode: blinking LED
        s_should_blink = true;
        s_blink_state = false;
        xTimerStart(s_blink_timer, 0);
        ESP_LOGI(TAG, "WiFi LED: Blinking (AP mode)");
    } else {
        // Neither: LED off
        s_should_blink = false;
        xTimerStop(s_blink_timer, 0);
        gpio_set_level((gpio_num_t)s_wifi_led_pin, 0);
        ESP_LOGI(TAG, "WiFi LED: Off");
    }
}

void led_controller_update_connection_status(bool is_connected) {
    gpio_set_level((gpio_num_t)s_connected_led_pin, is_connected ? 1 : 0);
    ESP_LOGI(TAG, "Connected LED: %s", is_connected ? "On" : "Off");
}
