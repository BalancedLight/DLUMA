/* Portable fake only; production sensor state machine and sequence are compiled unchanged. */
#define DLUMA_MUSIC_SCR_NATIVE_H
#define DLUMA_PLAYER_MEDIA_ADAPTER_H
#include "dlw_music_scr.h"
#include <stdlib.h>
#include <strings.h>
#include <string.h>
typedef long LONG;
typedef uint64_t ULONGLONG;
#define _stricmp strcasecmp
static inline int strcpy_s(char* dest, size_t cap, const char* text)
{
    size_t size = strlen(text) + 1;
    if (size > cap) abort();
    memcpy(dest, text, size);
    return 0;
}
static inline LONG dluma_atomic_compare_exchange(volatile LONG* p, LONG next, LONG expected)
{
    LONG old = *p;
    if (old == expected) *p = next;
    return old;
}
static inline LONG dluma_atomic_exchange(volatile LONG* p, LONG next)
{
    LONG old = *p;
    *p = next;
    return old;
}
#define DLUMA_MEDIA_RESULT_SUCCESS 1
#define DLUMA_MEDIA_RESULT_UNAVAILABLE 0
#define DLUMA_MEDIA_RESULT_STALE (-5)
#define DLUMA_MEDIA_STRUCT_VERSION 1U
#define DLUMA_MEDIA_ROUTE_MUSIC 1U
#define DLUMA_MEDIA_CUE_FLAG_LOOP 1U
typedef uint64_t DlumaMediaToken;
typedef struct DlumaMediaCuePlayRequest {
    unsigned int size, version;
    uint64_t start_ms;
    float initial_gain;
    unsigned int route, flags, fade_in_ms, fade_out_ms;
} DlumaMediaCuePlayRequest;
typedef struct DlumaMediaCueState {
    unsigned int size, version, playing, reserved;
    uint64_t position_ms, duration_ms;
} DlumaMediaCueState;
int dluma_player_media_adapter_music_sensor(void**, const void**, const void**,
    char*, unsigned int, int*);
int dluma_player_media_adapter_probe_music_preset_cue(void*, const char*, uint64_t*);
int dluma_player_media_adapter_play_music_preset_cue(void*, const char*,
    const DlumaMediaCuePlayRequest*, uint64_t*);
int dluma_player_media_adapter_wave_state(uint64_t, DlumaMediaCueState*);
int dluma_player_media_adapter_stop_wave_fade(uint64_t, unsigned int);
int dluma_music_scr_native_has_presets(void);
int dluma_music_scr_native_lookup(const void*, const void*, const char*, DlumaMusicScrPreset*);
int dluma_music_scr_native_allows_playback(const void*);
int dluma_music_scr_native_reserve_ambient(const void*, int);
void dluma_music_scr_native_publish_playback(const DlumaMusicScrPlaybackInfo*);
int dluma_stricmp(const char*, const char*);
void dluma_str_copy(char*, unsigned int, const char*);
void dluma_log_pair(const char*, const char*, const char*);
void dluma_log_u64(const char*, const char*, ULONGLONG);
