#pragma once
#include <stdio.h>
#include <string.h>

static inline const char *registration(const char *line)
{
    static const char *const names[] = {
        "idle", "home", "searching", "denied", "unknown", "roaming"
    };
    unsigned state;
    int end = 0;
    // A CEREG notification omits the reporting mode.
    if (sscanf(line, "+CEREG: 5,%u%n", &state, &end) != 1 ||
        (line[end] && line[end] != ',') || state >= 6) return "unknown";
    return names[state];
}

static inline void signal_text(const char *line, char *out, size_t size)
{
    int q, p;
    char power[16] = "unknown", quality[16] = "unknown";
    if (sscanf(line, "+CESQ: %*d,%*d,%*d,%*d,%d,%d", &q, &p) == 2) {
        if (p >= 0 && p <= 97) snprintf(power, sizeof power, "%d", p - 141);
        if (q >= 0 && q <= 34) snprintf(quality, sizeof quality, "-%d.%d", (40-q)/2, q%2*5);
    }
    snprintf(out, size, "rsrp_dbm=%s rsrq_db=%s", power, quality);
}

static inline void address_text(const char *line, char *out, size_t size)
{
    unsigned a,b,c,d;
    int end = 0;
    if (!strncmp(line, "+CGPADDR: 1,\"", 13)) line += 13;
    else if (!strncmp(line, "+CGPADDR: 1,", 12)) line += 12;
    else line = "";
    if (sscanf(line, "%3u.%3u.%3u.%3u%n", &a,&b,&c,&d,&end) == 4 &&
        (!line[end] || line[end] == '"') && a && a <= 255 && b <= 255 && c <= 255 && d <= 255)
        snprintf(out, size, "%u.%u.%u.%u", a,b,c,d);
    else snprintf(out, size, "none");
}

// Mode 5 query replies include the mode. Notifications begin with the state.
// Preserve empty TAC, cell ID and access technology fields without logging IDs.
static inline void remember_denial(const char *line, char *out, size_t size)
{
    if (strncmp(line, "+CEREG:", 7)) return;
    const char *p = line + 7;
    while (*p == ' ') ++p;
    if (!strncmp(p, "5,", 2)) p += 2;
    while (*p == ' ') ++p;
    if (*p != '3' || (p[1] && p[1] != ',')) return;
    if (!*out) snprintf(out, size, "denied cause=unknown");
    for (int i = 0; i < 4; ++i) {
        p = strchr(p, ',');
        if (!p) return;
        ++p;
    }
    unsigned type, code;
    int end = 0;
    if (sscanf(p, "%3u, %3u%n", &type, &code, &end) == 2 &&
        (!p[end] || p[end] == ',') && type <= 255 && code <= 255)
        snprintf(out, size, "denied type=%u cause=%u", type, code);
}

typedef struct {
    char data[1536];
    int truncated;
} OperatorList;

// Sequans may use +COPS=: instead of +COPS: and concatenate tuples.
static inline void append_operators(OperatorList *list, const char *line)
{
    if (!strncmp(line, "+COPS=:", 7)) line += 7;
    else if (!strncmp(line, "+COPS:", 6)) line += 6;
    else if (*line != '(' && strncmp(line, ",(", 2)) return;
    while (*line == ' ') ++line;
    size_t used = strlen(list->data);
    size_t room = sizeof list->data - used - 1;
    size_t n = strlen(line);
    if (n > room) {
        n = room;
        list->truncated = 1;
    }
    memcpy(list->data + used, line, n);
    list->data[used+n] = 0;
}

// EF_FPLMN uses swapped decimal nibbles. F in digit six denotes a 2-digit MNC.
static inline int plmn_slot(const char *hex, char id[7])
{
    if (!strncmp(hex, "FFFFFF", 6) || !strncmp(hex, "ffffff", 6)) return 0;
    const int order[] = {1,0,3,5,4,2};
    for (int i = 0; i < 6; ++i) {
        char c = hex[order[i]];
        if (i == 5 && (c == 'F' || c == 'f')) c = 0;
        else if (c < '0' || c > '9') return -1;
        id[i] = c;
    }
    id[6] = 0;
    return 1;
}

typedef struct {
    unsigned passes, connections, searching, no_cell, denied, registered;
} RadioEvents;

// Count unsolicited transitions only, not repeated CEREG? or CSCON? samples.
static inline void radio_event(RadioEvents *events, const char *line)
{
    unsigned value;
    int end = 0;
    if (sscanf(line, "+SQNSEARCHSTEP: %u", &value) == 1) events->passes = value;
    if (sscanf(line, "+CSCON: %u%n", &value, &end) == 1 && !line[end] && value == 1)
        ++events->connections;
    if (sscanf(line, "+CEREG: %u%n", &value, &end) != 1) return;
    if (value == 5 && line[end] == ',' && line[end+1] >= '0' && line[end+1] <= '9') return;
    switch (value) {
    case 1: case 5: ++events->registered; break;
    case 2: ++events->searching; break;
    case 3: ++events->denied; break;
    case 4: ++events->no_cell; break;
    }
}

// Exclude cell IDs and tracking area from the local status report.
static inline void cell_summary(const char *line, char *out, size_t size)
{
    const char *keys[] = {"Cc:", "Nc:", "BAND:", "EARFCN:", "RSRP:", "RSRQ:", "CINR:"};
    size_t used = 0;
    for (unsigned i = 0; i < sizeof keys / sizeof keys[0]; ++i) {
        const char *field = strstr(line, keys[i]);
        if (!field) continue;
        const char *p = field + strlen(keys[i]);
        size_t len = strspn(p, "0123456789.-");
        if (!len || len > 12) continue;
        int n = snprintf(out+used, size-used, "%s%s%.*s", used ? " " : "", keys[i], (int)len, p);
        if (n < 0 || (size_t)n >= size-used) return;
        used += n;
    }
    if (!used) snprintf(out, size, "unavailable");
}

// Keep only public network identifiers and frequencies, never TAC or cell IDs.
typedef struct {
    char list[1024];
    unsigned rows, invalid, truncated;
} CellList;

static inline void add_cell(CellList *cells, const char *line)
{
    if (strncmp(line, "+SQNINS:", 8)) return;
    ++cells->rows;
    const char *p = line + 8;
    for (int field = 0; field < 5; field++) {
        p = strchr(p, ',');
        if (!p) { ++cells->invalid; return; }
        ++p;
    }
    p += strspn(p, " \"");
    char network[7] = "";
    unsigned channel;
    int end = 0;
    if (sscanf(p, "%6[0-9]%n", network, &end) != 1 || end < 5) {
        ++cells->invalid;
        return;
    }
    p += end;
    p += strspn(p, " \"");
    if (sscanf(p, ",%6u%n", &channel, &end) != 1 || p[end] != ',') {
        ++cells->invalid;
        return;
    }
    char pair[24];
    snprintf(pair, sizeof pair, " %s@%u ", network, channel);
    if (strstr(cells->list, pair)) return;
    if (strlen(cells->list)+strlen(pair) >= sizeof cells->list) ++cells->truncated;
    else strcat(cells->list, pair);
}
