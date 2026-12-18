#ifndef DLUMA_PLAYER_SPLASH_ART_H
#define DLUMA_PLAYER_SPLASH_ART_H

/* Only called by the existing exact-profile Player splash coordinator. */
int dluma_player_splash_art_start(void *stock_splash, const char *status);
int dluma_player_splash_art_status(const char *status);
void dluma_player_splash_art_clear(int restore_stock);

#ifdef DLUMA_PLAYER_SPLASH_OFFSCREEN_TEST
typedef struct DlumaPlayerSplashMetrics {
    long left, top, right, bottom;
    unsigned int width, height, transparent, partial, opaque, bad_premultiplied;
    unsigned int alpha_changed, status_pixels, corner_alpha;
    unsigned int font_height, font_ascent, font_descent, font_weight;
    unsigned int font_dpi, text_mask_height, stock_font_selected;
} DlumaPlayerSplashMetrics;
int dluma_player_splash_art_test_frame(long left, long top, long right, long bottom,
    unsigned int dpi, const char *status, DlumaPlayerSplashMetrics *metrics);
int dluma_player_splash_art_test_click_contract(unsigned int *style, unsigned int *show_flags);
#endif
#endif
