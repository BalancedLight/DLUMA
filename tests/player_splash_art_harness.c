#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>

#include "../src/dlw_player_splash_art.h"

#define REQUIRE(condition) do { if (!(condition)) {                       \
    fprintf(stderr, "layered splash check failed at line %d\n", __LINE__); \
    return 1;                                                            \
} } while (0)

int main(int argc, char **argv)
{
    DlumaPlayerSplashMetrics full, small, hidpi;
    TEXTMETRICW metrics;
    HDC dc;
    HGDIOBJ old;
    UINT style, flags;
    const char *status = "Loading plugins: startup preview";
    const int expected = argc == 2 && strcmp(argv[1], "loaded") == 0;
    REQUIRE(dluma_player_splash_art_test_frame(0, 0, 1920, 1080, 96U, status, &full) == expected);
    if (!expected) {
        puts("Missing or invalid PNG fails open");
        return 0;
    }
    REQUIRE(full.width == 1200U && full.height == 736U);
    REQUIRE(full.left == 360 && full.top == 172 && full.right == 1560 && full.bottom == 908);
    REQUIRE(full.corner_alpha == 0U && full.transparent == 87584U && full.opaque == 735921U);
    REQUIRE(full.partial > 0U && !full.bad_premultiplied && !full.alpha_changed);
    REQUIRE(full.transparent + full.partial + full.opaque == full.width * full.height);
    REQUIRE(full.status_pixels > 0U && full.stock_font_selected);
    dc = CreateCompatibleDC(NULL);
    REQUIRE(dc);
    old = SelectObject(dc, GetStockObject(DEFAULT_GUI_FONT));
    REQUIRE(old && old != HGDI_ERROR && GetTextMetricsW(dc, &metrics));
    SelectObject(dc, old);
    DeleteDC(dc);
    REQUIRE(full.font_height == (UINT)metrics.tmHeight);
    REQUIRE(full.font_ascent == (UINT)metrics.tmAscent);
    REQUIRE(full.font_descent == (UINT)metrics.tmDescent);
    REQUIRE(full.font_weight == (UINT)metrics.tmWeight && full.font_dpi == 96U);
    REQUIRE(dluma_player_splash_art_test_frame(0, 0, 1920, 1080, 144U, status, &hidpi));
    REQUIRE(hidpi.stock_font_selected && hidpi.font_height == full.font_height);
    REQUIRE(hidpi.font_dpi == 144U && hidpi.text_mask_height == full.text_mask_height + 2U);
    REQUIRE(hidpi.status_pixels && !hidpi.alpha_changed);
    REQUIRE(dluma_player_splash_art_test_click_contract(&style, &flags));
    REQUIRE((style & WS_EX_LAYERED) && (style & WS_EX_APPWINDOW) && (style & WS_EX_TOPMOST));
    REQUIRE(!(style & (WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT)));
    REQUIRE((flags & (SWP_SHOWWINDOW | SWP_NOACTIVATE)) == (SWP_SHOWWINDOW | SWP_NOACTIVATE));
    REQUIRE(dluma_player_splash_art_test_frame(-800, -16, 0, 560, 96U, "", &small));
    REQUIRE(small.left >= -788 && small.right <= -12 && small.top >= -4 && small.bottom <= 548);
    REQUIRE(small.width == 776U && small.height == 476U);
    REQUIRE(small.corner_alpha == 0U && small.transparent > 0U && small.partial > 0U);
    REQUIRE(!small.alpha_changed && !small.bad_premultiplied && !small.status_pixels);
    REQUIRE(!dluma_player_splash_art_test_frame(0, 0, 30, 30, 96U, status, &small));
    printf("Full %u x %u, alpha counts: transparent %u, partial %u, opaque %u; "
           "status pixels %u, changed alpha %u; premultiplication passed\n",
           full.width, full.height, full.transparent, full.partial, full.opaque,
           full.status_pixels, full.alpha_changed);
    printf("Original DEFAULT_GUI_FONT metrics: height %u, ascent %u, descent %u, weight %u; "
           "96/144 DPI padding verified\n",
           full.font_height, full.font_ascent, full.font_descent, full.font_weight);
    puts("Independent splash thread accepted click activation, refreshed and shut down offscreen");
    puts("Small negative-origin monitor fitted to 776 x 476 with transparency preserved");
    return 0;
}
