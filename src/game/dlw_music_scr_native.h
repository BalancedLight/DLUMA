#ifndef DLUMA_MUSIC_SCR_NATIVE_H
#define DLUMA_MUSIC_SCR_NATIVE_H

#include "../dlw_common.h"
#include "dlw_music_scr.h"

#ifdef __cplusplus
extern "C" {
#endif

void dluma_music_scr_native_start(HMODULE gamedll);
int dluma_music_scr_native_stop(void);
int dluma_music_scr_native_has_presets(void);
int dluma_music_scr_native_lookup(const void* manager, const void* native_preset,
    const char* name, DlumaMusicScrPreset* result);
int dluma_music_scr_native_allows_playback(const void* manager, const void* preset);
typedef struct DlumaMusicStockStatus {
    int32_t choice;
    int32_t forced;
    int manager_matches;
    int ambient_requested;
    int ambient_held;
    int combat_coexisting;
} DlumaMusicStockStatus;
void dluma_music_scr_native_stock_status(const void* manager, DlumaMusicStockStatus* status);
int dluma_music_scr_native_reserve_ambient(const void* manager, const void* preset, int reserved);
void dluma_music_scr_native_publish_playback(const DlumaMusicScrPlaybackInfo* info);

#ifdef __cplusplus
}
#endif

#endif
