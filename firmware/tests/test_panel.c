#include "bg_panel.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    bg_panel_t panel = {0};
    uint8_t pixels[BG_PANEL_BYTES] = {0};
    assert(bg_panel_view(&panel, 0, 0).page == BG_PANEL_OVERVIEW);
    assert(!bg_panel_view(&panel, 0, 0).run_visible);
    assert(bg_panel_view(&panel, 4999, 0).page == BG_PANEL_OVERVIEW);
    assert(bg_panel_view(&panel, 5000, 0).page == BG_PANEL_NETWORK);
    assert(bg_panel_view(&panel, 10000, 0).page == BG_PANEL_SERIAL);
    assert(bg_panel_view(&panel, 15000, 0).page == BG_PANEL_OPTIONS);
    assert(bg_panel_view(&panel, 20000, 0).page == BG_PANEL_OVERVIEW);

    // A two-second health check toggles the icon even with refreshes between samples.
    panel = (bg_panel_t){0};
    bg_panel_overlay(bg_panel_view(&panel, 1000, 1000), pixels);
    assert(pixels[BG_PANEL_BYTES - 7] == 0x3e);
    assert(bg_panel_view(&panel, 2000, 1000).run_filled);
    bg_panel_overlay(bg_panel_view(&panel, 3000, 3000), pixels);
    assert(pixels[BG_PANEL_BYTES - 7] == 0x22);
    assert(!bg_panel_view(&panel, 3100, 2000).run_filled);
    assert(bg_panel_view(&panel, 5999, 3000).run_visible);
    assert(!bg_panel_view(&panel, 6000, 3000).run_visible);
    assert(!bg_panel_view(&panel, 6100, 6101).run_visible);

    // Identification interrupts detail pages and expires even with no network.
    const uint64_t start = 12000;
    bg_panel_identify(&panel, true, start);
    bg_panel_view_t view = bg_panel_view(&panel, start, start);
    assert(view.page == BG_PANEL_IDENTIFY && view.border && view.run_visible);
    memset(pixels, 0, sizeof pixels);
    pixels[300] = 0xab;
    bg_panel_overlay(view, pixels);
    assert(pixels[300] == 0xab && pixels[0] == 0xff && pixels[128] == 0xff);
    assert(pixels[64] == 0x03 && pixels[BG_PANEL_BYTES - 64] == 0xc0);
    assert(pixels[BG_PANEL_BYTES - 7] == 0xc0);
    assert(pixels[BG_PANEL_BYTES - BG_PANEL_WIDTH - 7] == 0x3e);
    assert(!bg_panel_view(&panel, start + 1000, 0).border);
    assert(bg_panel_view(&panel, start + 59999, 0).page == BG_PANEL_IDENTIFY);
    assert(bg_panel_view(&panel, start + 60000, 0).page == BG_PANEL_OVERVIEW);
    assert(bg_panel_view(&panel, start + 65000, 0).page == BG_PANEL_NETWORK);

    const uint64_t later = (uint64_t)UINT32_MAX - 500;
    bg_panel_identify(&panel, true, later);
    assert(bg_panel_view(&panel, later + 1000, 0).page == BG_PANEL_IDENTIFY);
    bg_panel_identify(&panel, false, later + 2000);
    assert(bg_panel_view(&panel, later + 2000, 0).page == BG_PANEL_OVERVIEW);
    assert(bg_panel_view(&panel, later + 7000, 0).page == BG_PANEL_NETWORK);
    bg_panel_identify(&panel, true, later + 8000);
    panel = (bg_panel_t){0};
    assert(bg_panel_view(&panel, 1, 0).page == BG_PANEL_OVERVIEW);
    puts("Panel tests passed");
    return 0;
}
