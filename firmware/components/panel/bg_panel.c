#include "bg_panel.h"

#include <string.h>

enum {
    PAGE_MS = 5000,
    IDENTIFY_MS = 60000,
    PULSE_MS = 1000,
    STALE_MS = 3000,
};

void bg_panel_identify(bg_panel_t *panel, bool enable, uint64_t now_ms)
{
    panel->overview_ms = enable ? now_ms + IDENTIFY_MS : now_ms;
}

bg_panel_view_t bg_panel_view(bg_panel_t *panel, uint64_t now_ms, uint64_t progress_ms)
{
    static const bg_panel_page_t pages[] = {
        BG_PANEL_OVERVIEW, BG_PANEL_NETWORK, BG_PANEL_SERIAL, BG_PANEL_OPTIONS,
    };
    bg_panel_view_t view = {0};
    if (now_ms < panel->overview_ms) {
        view.page = BG_PANEL_IDENTIFY;
        uint64_t elapsed = IDENTIFY_MS - (panel->overview_ms - now_ms);
        view.border = (elapsed / PULSE_MS) % 2 == 0;
    } else {
        uint64_t index = (now_ms - panel->overview_ms) / PAGE_MS;
        view.page = pages[index % (sizeof pages / sizeof pages[0])];
    }
    // Only a fresh health sample can advance the triangle animation.
    if (progress_ms > panel->last_progress_ms && progress_ms <= now_ms) {
        panel->last_progress_ms = progress_ms;
        panel->filled = !panel->filled;
    }
    view.run_visible = panel->last_progress_ms && now_ms - panel->last_progress_ms < STALE_MS;
    view.run_filled = panel->filled;
    return view;
}

void bg_panel_overlay(bg_panel_view_t view, uint8_t pixels[BG_PANEL_BYTES])
{
    if (view.border) {
        for (unsigned x = 0; x < BG_PANEL_WIDTH; ++x) {
            pixels[x] |= 0x03;
            pixels[BG_PANEL_BYTES - BG_PANEL_WIDTH + x] |= 0xc0;
        }
        for (unsigned i = 0; i < BG_PANEL_BYTES; i += BG_PANEL_WIDTH) {
            pixels[i] = pixels[i + 1] = 0xff;
            pixels[i + BG_PANEL_WIDTH - 2] = pixels[i + BG_PANEL_WIDTH - 1] = 0xff;
        }
    }
    if (view.run_visible) {
        static const uint8_t solid[] = {0x7f, 0x3e, 0x3e, 0x1c, 0x08};
        static const uint8_t outline[] = {0x7f, 0x22, 0x22, 0x14, 0x08};
        // Move up by one text row to clear the locator border.
        unsigned offset = view.page == BG_PANEL_IDENTIFY ? BG_PANEL_WIDTH : 0;
        memcpy(pixels + BG_PANEL_BYTES - offset - 8, view.run_filled ? solid : outline,
               sizeof solid);
    }
}
