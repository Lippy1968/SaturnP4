#include "protocol.h"
#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char *protocol_state_name(printer_state_t s) {
    switch (s) {
    case PRINTER_IDLE: return "idle";
    case PRINTER_STARTING: return "starting";
    case PRINTER_PRINTING: return "printing";
    case PRINTER_PAUSED: return "paused";
    default: return "unknown";
    }
}
bool protocol_is_active(printer_state_t s) {
    return s == PRINTER_STARTING || s == PRINTER_PRINTING || s == PRINTER_PAUSED;
}
static bool read_uint(const char **p, uint64_t *v) {
    if (**p < '0' || **p > '9') return false;
    uint64_t n = 0;
    while (**p >= '0' && **p <= '9') {
        unsigned digit = (unsigned)(**p - '0');
        if (n > (UINT64_MAX - digit) / 10) return false;
        n = n * 10 + digit;
        ++*p;
    }
    *v = n;
    return true;
}
static const char *field(const char *line, const char *key) {
    const char *p = line;
    while ((p = strstr(p, key))) {
        if (p == line || isspace((unsigned char)p[-1])) return p + strlen(key);
        ++p;
    }
    return NULL;
}
bool protocol_parse_status(const char *line, printer_status_t *out) {
    if (!line || !out) return false;
    *out = (printer_status_t){0};
    if (strncmp(line, "ok ", 3)) return false;
    const char *p = field(line, "D:");
    uint64_t cur, total, pause;
    if (!p || !read_uint(&p, &cur) || *p++ != '/' ||
        !read_uint(&p, &total) || *p++ != '/' || !read_uint(&p, &pause) ||
        (*p && !isspace((unsigned char)*p)) || pause > 1 || cur > total ||
        (!total && pause)) return false;
    out->current_bytes = cur;
    out->total_bytes = total;
    out->state = !total ? PRINTER_IDLE : pause ? PRINTER_PAUSED :
                 !cur ? PRINTER_STARTING : PRINTER_PRINTING;
    const char *z = field(line, "Z:");
    if (z) {
        char *end;
        errno = 0;
        float pos = strtof(z, &end);
        if (!errno && end != z && (!*end || isspace((unsigned char)*end)) && isfinite(pos)) {
            out->has_z = true;
            out->z_mm = pos;
        }
    }
    return true;
}
bool protocol_parse_filename(const char *line, char *out, size_t cap) {
    if (!line || !out || !cap) return false;
    out[0] = '\0';
    if (strncmp(line, "ok '", 4)) return false;
    const char *p = line + 4;
    if (*p == '/') ++p;
    const char *end = strchr(p, '\'');
    if (!end || end == p || (size_t)(end - p) >= cap) return false;
    for (const char *q = end + 1; *q; ++q)
        if (!isspace((unsigned char)*q)) return false;
    for (const char *q = p; q < end; ++q)
        if ((unsigned char)*q < 32 || (unsigned char)*q == 127) return false;
    memcpy(out, p, (size_t)(end - p));
    out[end - p] = '\0';
    return true;
}
bool protocol_valid_filename(const char *name) {
    if (!name) return false;
    size_t n = strlen(name);
    if (n < 5 || n > SATURN_FILENAME_MAX || name[0] == '.' || name[0] == ' ') return false;
    if (tolower((unsigned char)name[n-3]) != 'c' ||
        tolower((unsigned char)name[n-2]) != 't' ||
        tolower((unsigned char)name[n-1]) != 'b' || name[n-4] != '.') return false;
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)name[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == ' ' || c == '-' || c == '_' || c == '.'))
            return false;
    }
    if (strstr(name, "..")) return false;
    // FAT/Windows reserved device names are invalid, even with an extension.
    char stem[9] = {0};
    size_t len = strcspn(name, ".");
    if (len <= 8) {
        for (size_t i = 0; i < len; ++i) stem[i] = (char)toupper((unsigned char)name[i]);
        if (!strcmp(stem,"CON") || !strcmp(stem,"PRN") || !strcmp(stem,"AUX") ||
            !strcmp(stem,"NUL") || (strlen(stem)==4 &&
            (!strncmp(stem,"COM",3) || !strncmp(stem,"LPT",3)) &&
            stem[3]>='1' && stem[3]<='9')) return false;
    }
    return true;
}
bool protocol_control_allowed(printer_state_t state, const char *action) {
    if (!action) return false;
    if (!strcmp(action,"start")) return state == PRINTER_IDLE;
    if (!strcmp(action,"pause")) return state == PRINTER_PRINTING;
    if (!strcmp(action,"resume")) return state == PRINTER_PAUSED;
    if (!strcmp(action,"cancel")) return protocol_is_active(state);
    return false;
}
static bool make_command(const char *fmt, const char *name, char *out, size_t cap) {
    if (!out || !cap || !protocol_valid_filename(name)) return false;
    int n = snprintf(out, cap, fmt, name);
    return n >= 0 && (size_t)n < cap;
}
bool protocol_make_select(const char *name, char *out, size_t cap) {
    return make_command("M23 /%s", name, out, cap);
}
bool protocol_make_start(const char *name, char *out, size_t cap) {
    return make_command("M6030 '%s'", name, out, cap);
}
