idf_component_register(
    SRCS
        "serial_bridge_main.cpp"
        "nvs_manager.cpp"
        "wifi_manager.cpp"
        "uart_manager.cpp"
        "led_controller.cpp"
        "telnet_server.cpp"
        "web_server.cpp"
        "ota_handler.cpp"
    INCLUDE_DIRS "."
    REQUIRES mdns
        app_update
        driver
        esp_http_server
        esp_netif
        esp_wifi
        lwip
        nvs_flash
)
