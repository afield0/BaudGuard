#pragma once

#include <stdbool.h>
#include <stdint.h>

#define BG_PANEL_WIDTH 128
#define BG_PANEL_HEIGHT 64
#define BG_PANEL_BYTES (BG_PANEL_WIDTH * BG_PANEL_HEIGHT / 8)

typedef enum {
    BG_PANEL_OVERVIEW,
    BG_PANEL_NETWORK,
    BG_PANEL_SERIAL,
    BG_PANEL_OPTIONS,
    BG_PANEL_IDENTIFY,
} bg_panel_page_t;

typedef struct {
    uint64_t overview_ms;     // In the future while identifying
    uint64_t last_progress_ms;
    bool filled;
} bg_panel_t;

typedef struct {
    bg_panel_page_t page;
    bool border;
    bool run_visible;
    bool run_filled;
} bg_panel_view_t;

// Zero-initialize at boot. Use monotonic milliseconds since boot throughout.
// The caller authorizes and deduplicates requests before delivery.
void bg_panel_identify(bg_panel_t *panel, bool enable, uint64_t now_ms);

// progress_ms is the last successful Walter health check, or zero until ready.
bg_panel_view_t bg_panel_view(bg_panel_t *panel, uint64_t now_ms, uint64_t progress_ms);

// Draw on a freshly composed 128 x 64 SSD1306 frame, eight vertical pixels per
// byte, bit zero at the top. Reserve the bottom right 8 x 8 for the icon. During
// identification, reserve 8 x 16 there and leave a two-pixel margin around the ID.
void bg_panel_overlay(bg_panel_view_t view, uint8_t pixels[BG_PANEL_BYTES]);
