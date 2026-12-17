#pragma once
#include <stdbool.h>
#include "esp_err.h"
typedef enum { MODE_UPLOAD = 0, MODE_PRINTER = 1 } storage_mode_t;
#define SD_MOUNT "/sd"
#define SD_PARTIAL SD_MOUNT "/.saturn-upload.part"
esp_err_t storage_init(storage_mode_t mode);
storage_mode_t storage_mode(void);
bool storage_ready(void);
const char *storage_mode_name(void);
esp_err_t storage_save_next_mode(storage_mode_t mode);
storage_mode_t storage_boot_mode(void);
