#ifndef SATURN_PROTOCOL_H
#define SATURN_PROTOCOL_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SATURN_FILENAME_MAX 160
typedef enum {
    PRINTER_UNKNOWN = 0, PRINTER_IDLE, PRINTER_STARTING, PRINTER_PRINTING, PRINTER_PAUSED
} printer_state_t;

typedef struct {
    printer_state_t state;
    uint64_t current_bytes, total_bytes;
    bool has_z;
    float z_mm;
    char filename[SATURN_FILENAME_MAX + 1];
} printer_status_t;

const char *protocol_state_name(printer_state_t state);
bool protocol_parse_status(const char *line, printer_status_t *out);
bool protocol_parse_filename(const char *line, char *out, size_t capacity);
bool protocol_valid_filename(const char *name);
bool protocol_is_active(printer_state_t state);
bool protocol_control_allowed(printer_state_t state, const char *action);
bool protocol_make_select(const char *name, char *out, size_t cap);
bool protocol_make_start(const char *name, char *out, size_t cap);
#endif
