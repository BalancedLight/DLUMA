#ifndef DLUMA_MUSIC_SCR_H
#define DLUMA_MUSIC_SCR_H

#include "dlw_music_sequence.h"
#include <stddef.h>

#define DLUMA_MUSIC_SCR_NAME_CAPACITY 128U
#define DLUMA_MUSIC_SCR_INTRO_ID 1145839873
#define DLUMA_MUSIC_SCR_MAIN_ID 1145839874
#define DLUMA_MUSIC_SCR_END_ID 1145839875

typedef struct DlumaMusicScrTrack {
    char cue[DLUMA_MUSIC_SCR_NAME_CAPACITY];
    DlumaMusicTrack playback;
} DlumaMusicScrTrack;

typedef struct DlumaMusicScrPreset {
    char name[DLUMA_MUSIC_SCR_NAME_CAPACITY];
    DlumaMusicScrTrack phases[3];
} DlumaMusicScrPreset;

typedef struct DlumaMusicScrPlaybackInfo {
    DlumaMusicPhase phase;
    DlumaMusicPlayback playback;
    int waiting_for_stock;
    int stock_ambient_held;
    int32_t stock_type;
    char cue[DLUMA_MUSIC_SCR_NAME_CAPACITY];
} DlumaMusicScrPlaybackInfo;

/* Interpret borrowed CTC nodes while the stock parser owns them. The sink
 * receives an empty phase list for stock-only and invalid declarations, so
 * duplicate names can be associated in the stock parser's insertion order. */
typedef int (*DlumaMusicScrRead)(const void* address, void* out, unsigned int size);
typedef void (*DlumaMusicScrPublish)(void* user, const DlumaMusicScrPreset* preset);

#ifdef __cplusplus
extern "C" {
#endif

int dluma_music_scr_read_tree(const void* root, DlumaMusicScrRead read,
    DlumaMusicScrPublish publish, void* user);
int dluma_music_scr_format_debug(const DlumaMusicScrPlaybackInfo* playback,
    const char* stock_report, char* out, size_t capacity);
int dluma_music_scr_is_ambient(int32_t type);
int dluma_music_scr_combat_coexist(int32_t type, int32_t forced,
    int enemy_cue_present, int stop_day_night, int background_idle);
int32_t dluma_music_scr_output_type(int32_t wanted, int32_t forced, int reserve_ambient);

#ifdef __cplusplus
}
#endif

#endif
