idf_component_register(
    SRCS "app_main.c" "storage.c" "printer.c" "protocol.c" "web.c" "network.c"
    INCLUDE_DIRS "."
    REQUIRES esp_driver_uart esp_driver_sdmmc esp_driver_gpio sdmmc fatfs
             esp_http_server esp_wifi esp_event esp_netif nvs_flash esp_timer
             esp_system json
    EMBED_TXTFILES "index.html"
)
