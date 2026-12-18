#ifndef DLUMA_CUSTOM_MAIN_MENU_RUNTIME_H
#define DLUMA_CUSTOM_MAIN_MENU_RUNTIME_H

#include "dlw_common.h"
#include "dlw_custom_main_menu_core.h"

#ifdef __cplusplus
extern "C" {
#endif

int dluma_custom_main_menu_runtime_start(HMODULE gamedll);
/* Scoped stock Player static-background preference, applied after native mod
 * approval and before the original game-script initializer. */
int dluma_custom_main_menu_static_background_acquire(HMODULE gamedll);
int dluma_custom_main_menu_static_background_active(void);
int dluma_custom_main_menu_silence_acquire(HMODULE gamedll);
void dluma_custom_main_menu_runtime_tick(
    const char *map_name, void *level, ULONGLONG now_ms);
void dluma_custom_main_menu_runtime_note_source_retired(
    unsigned int reason, ULONGLONG frontend_generation);
/* Notify only after the outgoing level and project cleanup have completed. */
void dluma_custom_main_menu_runtime_frontend_ready(void);
int dluma_custom_main_menu_runtime_audio_ready(void);
/* Returns -1 while the published menu is waiting for its native screen name. */
int dluma_custom_main_menu_runtime_news(void *screen, DlumaCustomMainMenuNews *out);
void dluma_custom_main_menu_runtime_quiesce(void);
int dluma_custom_main_menu_runtime_stop(void);

#ifdef __cplusplus
}
#endif

#endif
