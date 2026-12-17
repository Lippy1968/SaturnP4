#include "printer.h"
#include "storage.h"
#include "sdkconfig.h"
#include "driver/uart.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_log.h"
#include <string.h>
#include <stdio.h>

#ifndef CONFIG_SATURN_UART_ENABLE
#define CONFIG_SATURN_UART_ENABLE 0
#endif
#ifndef CONFIG_SATURN_ALLOW_CONTROLS
#define CONFIG_SATURN_ALLOW_CONTROLS 0
#endif
#define PORT UART_NUM_1
static SemaphoreHandle_t lock;
static bool initialized;
static const char *TAG = "saturn_uart";
bool printer_enabled(void) { return initialized; }
bool printer_uart_configured(void) { return CONFIG_SATURN_UART_ENABLE != 0; }
bool printer_controls_enabled(void) { return initialized && CONFIG_SATURN_ALLOW_CONTROLS; }

esp_err_t printer_init(void) {
#if CONFIG_SATURN_UART_ENABLE
    // Limit choices to known unused P4 pins from the Waveshare header.
    const int tx = CONFIG_SATURN_UART_TX, rx = CONFIG_SATURN_UART_RX;
    if (tx == rx || !((tx >= 20 && tx <= 23) || tx == 26 || tx == 27) ||
        !((rx >= 20 && rx <= 23) || rx == 26 || rx == 27)) {
        ESP_LOGE(TAG, "Select distinct unused P4 pins IO20-23 or IO26-27");
        return ESP_ERR_INVALID_ARG;
    }
    lock = xSemaphoreCreateMutex();
    if (!lock) return ESP_ERR_NO_MEM;
    const uart_config_t cfg = {
        .baud_rate = 115200, .data_bits = UART_DATA_8_BITS, .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1, .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT
    };
    esp_err_t e = uart_param_config(PORT, &cfg);
    if (e == ESP_OK) e = uart_set_pin(PORT, tx, rx, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    if (e == ESP_OK) e = uart_driver_install(PORT, 2048, 0, 0, NULL, 0);
    initialized = e == ESP_OK;
    return e;
#else
    ESP_LOGI(TAG, "UART disabled: enable after bench wiring checks");
    return ESP_OK;
#endif
}

// One command, one line reader. Ignore stray keepalives for typed requests.
typedef enum { EXPECT_STATUS, EXPECT_FILENAME, EXPECT_SELECT, EXPECT_SENT } expected_t;
static bool query(const char *cmd, expected_t expected, printer_status_t *status,
                  char *name, size_t name_cap, int timeout_ms) {
    if (uart_flush_input(PORT) != ESP_OK) return false;
    char wire[SATURN_FILENAME_MAX + 24];
    int len = snprintf(wire, sizeof(wire), "%s\r\n", cmd);
    if (len < 0 || len >= (int)sizeof(wire)) return false;
    if (uart_write_bytes(PORT, wire, len) != len) return false;
    if (uart_wait_tx_done(PORT, pdMS_TO_TICKS(200)) != ESP_OK) return false;
    // Do not claim execution from bare "ok": it could be a keepalive.
    // For control commands, success means transmission only, not confirmation.
    if (expected == EXPECT_SENT) return true;
    int64_t deadline = esp_timer_get_time() + (int64_t)timeout_ms * 1000;
    char line[512];
    size_t used = 0;
    bool overflow = false;
    uint8_t ch;
    while (esp_timer_get_time() < deadline) {
        if (uart_read_bytes(PORT, &ch, 1, pdMS_TO_TICKS(25)) != 1) continue;
        if (ch == '\r' || ch == '\n') {
            if (used && !overflow) {
                line[used] = 0;
                if (expected == EXPECT_STATUS && protocol_parse_status(line, status)) return true;
                if (expected == EXPECT_FILENAME && protocol_parse_filename(line, name, name_cap)) return true;
                if (expected == EXPECT_SELECT &&
                    (strstr(line, "File opened") || strstr(line, "File selected")) &&
                    !strstr(line, "Error")) return true;
            }
            used = 0; overflow = false;
        } else if (used < sizeof(line) - 1 && ch >= 32 && ch != 127) {
            line[used++] = (char)ch;
        } else {
            overflow = true;
        }
    }
    return false;
}
static bool status_locked(printer_status_t *out, bool filename) {
    *out = (printer_status_t){0};
    if (!query("M4000", EXPECT_STATUS, out, NULL, 0, 1500)) return false;
    if (filename && protocol_is_active(out->state)) {
        // A missing filename doesn't invalidate the independently parsed state.
        query("M4006", EXPECT_FILENAME, NULL, out->filename, sizeof(out->filename), 1200);
    }
    return true;
}
bool printer_get_status(printer_status_t *out) {
    *out = (printer_status_t){0};
    if (!initialized || xSemaphoreTake(lock, pdMS_TO_TICKS(100)) != pdTRUE) return false;
    bool ok = status_locked(out, true);
    xSemaphoreGive(lock);
    return ok;
}
bool printer_confirm_idle(void) {
    if (!initialized || xSemaphoreTake(lock, pdMS_TO_TICKS(100)) != pdTRUE) return false;
    printer_status_t a, b;
    bool ok = status_locked(&a, false) && a.state == PRINTER_IDLE;
    if (ok) {
        vTaskDelay(pdMS_TO_TICKS(200));
        ok = status_locked(&b, false) && b.state == PRINTER_IDLE;
    }
    xSemaphoreGive(lock);
    return ok;
}
esp_err_t printer_control(const char *action, const char *filename) {
    if (!printer_controls_enabled() || !storage_ready() || storage_mode() != MODE_PRINTER)
        return ESP_ERR_INVALID_STATE;
    if (xSemaphoreTake(lock, pdMS_TO_TICKS(100)) != pdTRUE) return ESP_ERR_TIMEOUT;
    printer_status_t s;
    esp_err_t result = ESP_ERR_INVALID_STATE;
    if (!status_locked(&s, false) || !protocol_control_allowed(s.state, action)) goto done;
    if (!strcmp(action, "start")) {
        char cmd[SATURN_FILENAME_MAX+20], selected[SATURN_FILENAME_MAX+1];
        if (!protocol_make_select(filename, cmd, sizeof(cmd)) ||
            !query(cmd, EXPECT_SELECT, NULL, NULL, 0, 1800) ||
            !query("M4006", EXPECT_FILENAME, NULL, selected, sizeof(selected), 1500) ||
            strcmp(selected, filename) ||
            !status_locked(&s, false) || s.state != PRINTER_IDLE ||
            !protocol_make_start(filename, cmd, sizeof(cmd))) goto done;
        result = query(cmd, EXPECT_SENT, NULL, NULL, 0, 0) ? ESP_OK : ESP_FAIL;
    } else {
        const char *cmd = !strcmp(action,"pause") ? "M25" : !strcmp(action,"resume") ? "M24" : "M33";
        result = query(cmd, EXPECT_SENT, NULL, NULL, 0, 0) ? ESP_OK : ESP_FAIL;
    }
done:
    xSemaphoreGive(lock);
    return result;
}
