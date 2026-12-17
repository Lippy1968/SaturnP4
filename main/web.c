#include "web.h"
#include "storage.h"
#include "printer.h"
#include "sdkconfig.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_system.h"
#include "cJSON.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

extern const unsigned char page_start[] asm("_binary_index_html_start");
extern const unsigned char page_end[] asm("_binary_index_html_end");
static httpd_handle_t server;
static const char *TAG = "saturn_web";

static esp_err_t error(httpd_req_t *r, const char *status, const char *message) {
    httpd_resp_set_status(r, status);
    httpd_resp_set_type(r, "text/plain");
    httpd_resp_set_hdr(r, "Cache-Control", "no-store");
    return httpd_resp_sendstr(r, message);
}
static bool header(httpd_req_t *r, const char *key, char *value, size_t cap) {
    size_t n = httpd_req_get_hdr_value_len(r, key);
    if (!n || n >= cap) return false;
    return httpd_req_get_hdr_value_str(r, key, value, cap) == ESP_OK;
}
static bool authorized(httpd_req_t *r) {
    char provided[129];
    const char *key = CONFIG_SATURN_API_KEY;
    // Unique per-deployment secret; no credentials in the URL or embedded UI.
    if (!header(r, "X-Saturn-Key", provided, sizeof(provided))) return false;
    size_t n = strlen(key);
    if (strlen(provided) != n) return false;
    unsigned diff = 0;
    for (size_t i = 0; i < n; i++) diff |= (unsigned char)provided[i] ^ (unsigned char)key[i];
    return diff == 0;
}
#define AUTH() do { if (!authorized(req)) return error(req, "401 Unauthorized", "Dashboard key required"); } while(0)
static esp_err_t json_reply(httpd_req_t *req, cJSON *json) {
    if (!json) return error(req, "500 Internal Server Error", "Out of memory");
    char *encoded = cJSON_PrintUnformatted(json);
    cJSON_Delete(json);
    if (!encoded) return error(req,"500 Internal Server Error","Out of memory");
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    esp_err_t e = httpd_resp_sendstr(req, encoded);
    cJSON_free(encoded);
    return e;
}
static esp_err_t page(httpd_req_t *req) {
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    httpd_resp_set_hdr(req, "X-Content-Type-Options", "nosniff");
    httpd_resp_set_hdr(req, "X-Frame-Options", "DENY");
    httpd_resp_set_hdr(req, "Content-Security-Policy",
        "default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; connect-src 'self'; img-src 'self' data:; base-uri 'none'; frame-ancestors 'none'; form-action 'none'");
    return httpd_resp_send(req, (const char *)page_start, page_end - page_start - 1);
}
static esp_err_t status(httpd_req_t *req) {
    AUTH();
    printer_status_t p = {0};
    bool confirmed = printer_get_status(&p);
    cJSON *j = cJSON_CreateObject();
    if (!j) return error(req, "500 Internal Server Error", "Out of memory");
    cJSON_AddStringToObject(j, "mode", storage_mode_name());
    cJSON_AddBoolToObject(j, "storage_ready", storage_ready());
    cJSON_AddBoolToObject(j, "uart_enabled", printer_uart_configured());
    cJSON_AddBoolToObject(j, "uart_initialized", printer_enabled());
    cJSON_AddBoolToObject(j, "controls_enabled", printer_controls_enabled() && storage_mode() == MODE_PRINTER && storage_ready());
    cJSON_AddBoolToObject(j, "confirmed", confirmed);
    cJSON_AddStringToObject(j, "state", confirmed ? protocol_state_name(p.state) : "unknown");
    cJSON_AddStringToObject(j, "filename", p.filename);
    cJSON_AddNumberToObject(j, "current_bytes", (double)p.current_bytes);
    cJSON_AddNumberToObject(j, "total_bytes", (double)p.total_bytes);
    if (p.has_z) cJSON_AddNumberToObject(j,"z_mm",p.z_mm); else cJSON_AddNullToObject(j,"z_mm");
    return json_reply(req, j);
}
static esp_err_t list_files(httpd_req_t *req) {
    AUTH();
    if (storage_mode() != MODE_UPLOAD || !storage_ready())
        return error(req, "409 Conflict", "Files available in upload mode only");
    DIR *dir = opendir(SD_MOUNT);
    if (!dir) return error(req, "503 Service Unavailable", "SD card cannot be opened");
    cJSON *root = cJSON_CreateObject();
    cJSON *files = cJSON_CreateArray();
    if (!root || !files) {
        cJSON_Delete(root); cJSON_Delete(files); closedir(dir);
        return error(req, "500 Internal Server Error", "Out of memory");
    }
    cJSON_AddItemToObject(root, "files", files);
    struct dirent *ent;
    size_t count = 0;
    bool truncated = false;
    while ((ent = readdir(dir))) {
        if (!protocol_valid_filename(ent->d_name)) continue;
        char path[sizeof(SD_MOUNT) + SATURN_FILENAME_MAX + 2];
        snprintf(path, sizeof(path), "%s/%s", SD_MOUNT, ent->d_name);
        struct stat info;
        if (stat(path,&info) != 0 || !S_ISREG(info.st_mode)) continue;
        if (count >= 200) { truncated = true; break; }
        cJSON *f = cJSON_CreateObject();
        if (!f) { truncated = true; break; }
        cJSON_AddStringToObject(f,"name",ent->d_name);
        cJSON_AddNumberToObject(f,"size",(double)info.st_size);
        cJSON_AddItemToArray(files,f);
        ++count;
    }
    closedir(dir);
    cJSON_AddBoolToObject(root,"truncated",truncated);
    return json_reply(req, root);
}
static esp_err_t upload(httpd_req_t *req) {
    AUTH();
    if (storage_mode() != MODE_UPLOAD || !storage_ready())
        return error(req,"409 Conflict","Switch to upload mode while printer is idle and USB disconnected");
    char name[SATURN_FILENAME_MAX + 1];
    if (!header(req,"X-Filename",name,sizeof(name)) || !protocol_valid_filename(name))
        return error(req,"400 Bad Request","Use a root-level ASCII .ctb filename; letters, digits, spaces, dots, - and _ only");
    if (req->content_len == 0 || req->content_len > (size_t)CONFIG_SATURN_UPLOAD_MAX_MB * 1024 * 1024)
        return error(req,"413 Payload Too Large","Empty file or exceeds upload limit");
    char path[sizeof(SD_MOUNT)+SATURN_FILENAME_MAX+2];
    snprintf(path,sizeof(path),"%s/%s",SD_MOUNT,name);
    struct stat info;
    if (stat(path,&info) == 0) return error(req,"409 Conflict","File already exists; rename it before uploading");
    if (errno != ENOENT) return error(req,"503 Service Unavailable","Cannot check destination");
    // Exactly one local FAT owner and HTTPD handles one request at a time.
    // The staging name is reserved and never advertised as a CTB.
    FILE *file = fopen(SD_PARTIAL,"wb");
    if (!file) return error(req,"507 Insufficient Storage","Cannot open staging file");
    char *buf = malloc(16384);
    if (!buf) { fclose(file); unlink(SD_PARTIAL); return error(req,"500 Internal Server Error","Out of memory"); }
    size_t remaining = req->content_len;
    bool ok = true;
    unsigned timeouts = 0;
    while (remaining) {
        int r = httpd_req_recv(req, buf, remaining > 16384 ? 16384 : remaining);
        if (r == HTTPD_SOCK_ERR_TIMEOUT && ++timeouts <= 2) continue;
        if (r <= 0 || fwrite(buf,1,(size_t)r,file) != (size_t)r) { ok = false; break; }
        timeouts = 0;
        remaining -= (size_t)r;
    }
    if (ok && (fflush(file) != 0 || fsync(fileno(file)) != 0)) ok = false;
    if (fclose(file) != 0) ok = false;
    free(buf);
    if (ok && (stat(SD_PARTIAL,&info) != 0 || (uint64_t)info.st_size != (uint64_t)req->content_len)) ok = false;
    // No overwrite, no partial final filename. FAT rename is not a guarantee
    // against arbitrary power loss: always wait for completion before switching.
    if (ok && rename(SD_PARTIAL,path) != 0) ok = false;
    if (!ok) {
        unlink(SD_PARTIAL);
        ESP_LOGW(TAG,"Upload failed; partial file removed");
        // Closing the connection prevents unconsumed request data being treated as another request.
        httpd_resp_set_hdr(req,"Connection","close");
        error(req,"507 Insufficient Storage","Upload incomplete or write failed; no complete file committed");
        return ESP_FAIL;
    }
    ESP_LOGI(TAG,"Saved %u bytes", (unsigned)req->content_len);
    httpd_resp_set_status(req, "201 Created");
    return httpd_resp_sendstr(req,"File saved");
}
static esp_err_t switch_mode(httpd_req_t *req) {
    AUTH();
    char target[16], confirm[64];
    if (req->content_len != 0 ||
        !header(req,"X-Storage-Mode",target,sizeof(target)) ||
        !header(req,"X-Saturn-Confirm",confirm,sizeof(confirm)) ||
        strcmp(confirm,"usb-disconnected-and-idle"))
        return error(req,"400 Bad Request","Confirm USB cable physically disconnected and printer idle");
    storage_mode_t next;
    if (!strcmp(target,"upload")) next = MODE_UPLOAD;
    else if (!strcmp(target,"printer")) next = MODE_PRINTER;
    else return error(req,"400 Bad Request","Unknown mode");
    if (next == storage_mode()) return error(req,"409 Conflict","Already in requested mode");
    if (printer_uart_configured() && !printer_confirm_idle())
        return error(req,"409 Conflict","Two confirmed idle readings required. Check J6 or use the printer screen.");
    // When UART disabled this is a bench-only test: the physical-disconnect
    // confirmation is the operator's responsibility. Never switch during a print.
    if (storage_save_next_mode(next) != ESP_OK)
        return error(req,"500 Internal Server Error","Could not persist storage mode; not restarting");
    httpd_resp_set_status(req,"202 Accepted");
    httpd_resp_sendstr(req,"Mode saved. Restarting, leaving SD ownership exclusive.");
    vTaskDelay(pdMS_TO_TICKS(800));
    esp_restart();
    return ESP_OK;
}
static esp_err_t control(httpd_req_t *req) {
    AUTH();
    char action[16], filename[SATURN_FILENAME_MAX+1] = {0}, confirm[48];
    if (req->content_len != 0 || !header(req,"X-Printer-Action",action,sizeof(action)) ||
        !header(req,"X-Saturn-Confirm",confirm,sizeof(confirm)) ||
        strcmp(confirm,"printer-physically-supervised"))
        return error(req,"400 Bad Request","Explicit confirmation required");
    if (!strcmp(action,"start") &&
        (!header(req,"X-Filename",filename,sizeof(filename)) || !protocol_valid_filename(filename)))
        return error(req,"400 Bad Request","Valid root-level CTB filename required");
    if (!printer_controls_enabled())
        return error(req,"403 Forbidden","Experimental controls disabled in firmware");
    esp_err_t e = printer_control(action, filename);
    if (e != ESP_OK) return error(req,"409 Conflict","Command not confirmed eligible. Check printer screen before retrying.");
    httpd_resp_set_status(req,"202 Accepted");
    return httpd_resp_sendstr(req,"Command transmitted once; verify actual printer state on its screen.");
}
esp_err_t web_start(void) {
    size_t len = strlen(CONFIG_SATURN_API_KEY);
    if (len < 16 || len > 128) {
        ESP_LOGE(TAG,"Configure a private 16-128 character dashboard key; HTTP disabled");
        return ESP_ERR_INVALID_ARG;
    }
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.server_port = 8080;
    config.stack_size = 12288;
    config.max_uri_handlers = 8;
    config.recv_wait_timeout = 10;
    config.send_wait_timeout = 10;
    config.lru_purge_enable = true;
    esp_err_t e = httpd_start(&server,&config);
    if (e != ESP_OK) return e;
    const httpd_uri_t routes[] = {
        {.uri="/", .method=HTTP_GET, .handler=page},
        {.uri="/api/status", .method=HTTP_GET, .handler=status},
        {.uri="/api/files", .method=HTTP_GET, .handler=list_files},
        {.uri="/api/upload", .method=HTTP_POST, .handler=upload},
        {.uri="/api/mode", .method=HTTP_POST, .handler=switch_mode},
        {.uri="/api/control", .method=HTTP_POST, .handler=control}
    };
    for (size_t i = 0; i < sizeof(routes)/sizeof(routes[0]); i++) {
        e = httpd_register_uri_handler(server,&routes[i]);
        if (e != ESP_OK) { httpd_stop(server); server = NULL; return e; }
    }
    ESP_LOGI(TAG,"Dashboard running on port 8080");
    return ESP_OK;
}
