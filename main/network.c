#include "network.h"
#include "sdkconfig.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "esp_log.h"
#include <string.h>

static const char *TAG = "saturn_wifi";
static void wifi_event(void *arg, esp_event_base_t base, int32_t id, void *data) {
    (void)arg;
    if (base == WIFI_EVENT && (id == WIFI_EVENT_STA_START || id == WIFI_EVENT_STA_DISCONNECTED)) {
        esp_err_t e = esp_wifi_connect();
        if (e != ESP_OK) ESP_LOGW(TAG, "wifi connect: %s", esp_err_to_name(e));
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        const ip_event_got_ip_t *ip = data;
        ESP_LOGI(TAG, "Dashboard: http://" IPSTR ":8080/", IP2STR(&ip->ip_info.ip));
    }
}
#define TRY(expr) do { esp_err_t e = (expr); if (e != ESP_OK) return e; } while(0)
esp_err_t network_start(void) {
    if (!strlen(CONFIG_SATURN_WIFI_SSID) || strlen(CONFIG_SATURN_WIFI_SSID) > 32 ||
        strlen(CONFIG_SATURN_WIFI_PASSWORD) < 8 || strlen(CONFIG_SATURN_WIFI_PASSWORD) > 63) {
        ESP_LOGW(TAG, "Configure a protected 2.4 GHz network in menuconfig; Wi-Fi disabled");
        return ESP_ERR_INVALID_ARG;
    }
    TRY(esp_netif_init());
    TRY(esp_event_loop_create_default());
    if (!esp_netif_create_default_wifi_sta()) return ESP_FAIL;
    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    TRY(esp_wifi_init(&init));
    TRY(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    TRY(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_event, NULL));
    TRY(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, wifi_event, NULL));
    wifi_config_t wifi = {0};
    memcpy(wifi.sta.ssid, CONFIG_SATURN_WIFI_SSID, strlen(CONFIG_SATURN_WIFI_SSID));
    memcpy(wifi.sta.password, CONFIG_SATURN_WIFI_PASSWORD, strlen(CONFIG_SATURN_WIFI_PASSWORD));
    wifi.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;
    wifi.sta.pmf_cfg.capable = true;
    TRY(esp_wifi_set_mode(WIFI_MODE_STA));
    TRY(esp_wifi_set_config(WIFI_IF_STA, &wifi));
    TRY(esp_wifi_start());
    return ESP_OK;
}
