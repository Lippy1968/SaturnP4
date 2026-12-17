#include "nvs_flash.h"
#include "esp_log.h"
#include "storage.h"
#include "network.h"
#include "printer.h"
#include "web.h"
static const char *TAG = "saturn_p4";

void app_main(void) {
    // Never automatically erase NVS on failure: it contains the owner mode.
    esp_err_t e = nvs_flash_init();
    if (e != ESP_OK) {
        ESP_LOGE(TAG, "NVS failed: %s; stop (no media exported)", esp_err_to_name(e));
        return;
    }
    e = storage_init(storage_boot_mode());
    if (e != ESP_OK) ESP_LOGE(TAG, "Storage unavailable: %s; not formatted", esp_err_to_name(e));
    e = printer_init();
    if (e != ESP_OK) ESP_LOGE(TAG, "UART unavailable: %s", esp_err_to_name(e));
    e = network_start();
    if (e != ESP_OK) {
        ESP_LOGE(TAG, "Network unavailable: %s; inspect C6/SSID in serial console", esp_err_to_name(e));
        return;
    }
    e = web_start();
    if (e != ESP_OK) ESP_LOGE(TAG, "Web startup: %s", esp_err_to_name(e));
}
