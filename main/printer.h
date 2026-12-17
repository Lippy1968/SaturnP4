#pragma once
#include "esp_err.h"
#include "protocol.h"
esp_err_t printer_init(void);
bool printer_enabled(void);
bool printer_uart_configured(void);
bool printer_controls_enabled(void);
bool printer_get_status(printer_status_t *out);
bool printer_confirm_idle(void);
esp_err_t printer_control(const char *action, const char *filename);
