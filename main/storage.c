#include "storage.h"
#include "sdkconfig.h"
#include "esp_vfs_fat.h"
#include "esp_log.h"
#include "driver/sdmmc_host.h"
#include "sdmmc_cmd.h"
#include "sd_pwr_ctrl_by_on_chip_ldo.h"
#include "tinyusb.h"
#include "tinyusb_default_config.h"
#include "tinyusb_msc.h"
#include "nvs.h"
#include <stdio.h>
#include <unistd.h>

static const char *TAG = "saturn_storage";
static storage_mode_t mode;
static bool ready;
static sdmmc_card_t *card;
static sdmmc_card_t raw_card;
static sd_pwr_ctrl_handle_t ldo;
static tinyusb_msc_storage_handle_t msc;

storage_mode_t storage_mode(void) { return mode; }
bool storage_ready(void) { return ready; }
const char *storage_mode_name(void) { return mode == MODE_PRINTER ? "printer" : "upload"; }
storage_mode_t storage_boot_mode(void) {
    nvs_handle_t h;
#ifdef CONFIG_SATURN_INITIAL_PRINTER_MODE
    uint8_t v = MODE_PRINTER;
#else
    uint8_t v = MODE_UPLOAD;
#endif
    if (nvs_open("saturn_mode", NVS_READONLY, &h) == ESP_OK) {
        uint8_t stored;
        if (nvs_get_u8(h, "owner", &stored) == ESP_OK) v = stored;
        nvs_close(h);
    }
    return v == MODE_PRINTER ? MODE_PRINTER : MODE_UPLOAD;
}
esp_err_t storage_save_next_mode(storage_mode_t next) {
    nvs_handle_t h;
    esp_err_t e = nvs_open("saturn_mode", NVS_READWRITE, &h);
    if (e != ESP_OK) return e;
    e = nvs_set_u8(h, "owner", (uint8_t)next);
    if (e == ESP_OK) e = nvs_commit(h);
    nvs_close(h);
    return e;
}

esp_err_t storage_init(storage_mode_t selected) {
    mode = selected;
    ready = false;
    sdmmc_host_t host = SDMMC_HOST_DEFAULT();
    // Slot 0 is the fixed IOMUX SD card connection; C6 occupies slot 1.
    host.slot = SDMMC_HOST_SLOT_0;
    host.max_freq_khz = SDMMC_FREQ_DEFAULT; // 20 MHz conservative initial testing
    host.flags &= ~SDMMC_HOST_FLAG_DDR;
    if (CONFIG_SATURN_SD_LDO_CHANNEL > 0) {
        sd_pwr_ctrl_ldo_config_t cfg = { .ldo_chan_id = CONFIG_SATURN_SD_LDO_CHANNEL };
        esp_err_t e = sd_pwr_ctrl_new_on_chip_ldo(&cfg, &ldo);
        if (e != ESP_OK) return e;
        host.pwr_ctrl_handle = ldo;
    }
    sdmmc_slot_config_t slot = SDMMC_SLOT_CONFIG_DEFAULT();
    slot.width = 4;
    slot.clk = 43; slot.cmd = 44; slot.d0 = 39; slot.d1 = 40;
    slot.d2 = 41; slot.d3 = 42;
    slot.flags |= SDMMC_SLOT_FLAG_INTERNAL_PULLUP;

    if (mode == MODE_UPLOAD) {
        // NO TinyUSB driver in this mode, so the printer cannot access the FAT.
        esp_vfs_fat_sdmmc_mount_config_t cfg = {
            .format_if_mount_failed = false, .max_files = 6, .allocation_unit_size = 0
        };
        esp_err_t e = esp_vfs_fat_sdmmc_mount(SD_MOUNT, &host, &slot, &cfg, &card);
        if (e != ESP_OK) return e;
        // Remove only the app's reserved unfinished-upload filename, never a CTB.
        if (unlink(SD_PARTIAL) == 0) ESP_LOGW(TAG, "Removed incomplete upload");
        ready = true;
        return ESP_OK;
    }

    // Printer mode: no VFS registration of this card in the application.
    esp_err_t e = host.init();
    if (e != ESP_OK) return e;
    e = sdmmc_host_init_slot(host.slot, &slot);
    if (e != ESP_OK) return e;
    e = sdmmc_card_init(&host, &raw_card);
    if (e != ESP_OK) return e;
    const tinyusb_msc_driver_config_t msc_driver = {
        .user_flags.auto_mount_off = 1, // never silently remount locally
    };
    e = tinyusb_msc_install_driver(&msc_driver);
    if (e != ESP_OK) return e;
    const tinyusb_msc_storage_config_t cfg = {
        .medium.card = &raw_card,
        .mount_point = TINYUSB_MSC_STORAGE_MOUNT_USB,
        .fat_fs = {
            .base_path = SD_MOUNT,
            .config = { .format_if_mount_failed = false, .max_files = 4 },
            .do_not_format = true,
        }
    };
    e = tinyusb_msc_new_storage_sdmmc(&cfg, &msc);
    if (e != ESP_OK) return e;
    tinyusb_msc_mount_point_t mp;
    e = tinyusb_msc_get_storage_mount_point(msc, &mp);
    if (e != ESP_OK || mp != TINYUSB_MSC_STORAGE_MOUNT_USB) return ESP_ERR_INVALID_STATE;
    // On P4 the documented default config uses its dedicated HS controller.
    tinyusb_config_t usb = TINYUSB_DEFAULT_CONFIG();
    e = tinyusb_driver_install(&usb);
    if (e != ESP_OK) return e;
    ready = true;
    return ESP_OK;
}
