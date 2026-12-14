#ifndef DLW_HUD_VISIBILITY_BACKEND_H
#define DLW_HUD_VISIBILITY_BACKEND_H
#include <stdint.h>
#include <stddef.h>
#include "dlw_xui_element_core.h"
#define DLUMA_HUD_RULE_LIMIT 96U
#define DLUMA_HUD_SCREEN_CAPACITY 128U
#define DLUMA_HUD_TARGET_CAPACITY 384U
#define DLUMA_HUD_CHILD_PAGE 16U
#define DLUMA_HUD_CHILD_BUFFER (DLUMA_HUD_CHILD_PAGE * DLUMA_HUD_TARGET_CAPACITY + 1U)
#define DLUMA_HUD_TEXT_CAPACITY 4096U
typedef struct DlumaHudVisibilityRule {
    char screen[DLUMA_HUD_SCREEN_CAPACITY];
    char target[DLUMA_HUD_TARGET_CAPACITY];
    uint32_t hidden;
} DlumaHudVisibilityRule;
typedef enum DlumaHudTimelineProperty {
    DLUMA_HUD_TIMELINE_PLAYING,
    DLUMA_HUD_TIMELINE_TIME,
    DLUMA_HUD_TIMELINE_SPEED
} DlumaHudTimelineProperty;
typedef struct DlumaHudTimelineSample {
    uint32_t playing;
    float time;
    float speed;
} DlumaHudTimelineSample;
#ifdef __cplusplus
extern "C" {
#endif
int dluma_hud_visibility_backend_initialize(void);
/* 1: unique target, 0: missing screen/target, -1: ambiguous, -2: limit. */
int dluma_hud_visibility_backend_validate(const DlumaHudVisibilityRule* rule);
int dluma_hud_visibility_backend_get_visible(const char* screen, const char* target,
    unsigned* visible);
int dluma_hud_visibility_backend_get_opacity(const char* screen, const char* target,
    float* opacity);
int dluma_hud_visibility_backend_get_timeline(const char* screen,const char* target,
    DlumaHudTimelineProperty property,float* value);
int dluma_hud_visibility_backend_sample_timeline(const char* screen,
    const char* rooted_path, DlumaHudTimelineSample* sample);
int dluma_hud_visibility_backend_set_animation_speed(const char* screen,
    const char* target, float speed);
int dluma_hud_visibility_backend_get_vector(const char* screen, const char* target,
    int color, float value[3]);
int dluma_hud_visibility_backend_get_script(const char* screen, char* value,
    unsigned capacity);
/* Read stored text only. -5 means the native string exceeds the copy limit. */
int dluma_hud_visibility_backend_get_text(const char* screen, const char* target,
    char value[DLUMA_HUD_TEXT_CAPACITY], unsigned* length);
int dluma_hud_visibility_backend_list_children(const char* screen,const char* target,
    unsigned offset,char data[DLUMA_HUD_CHILD_BUFFER],unsigned* count,unsigned* total);
typedef int (*DlumaHudElementVisitor)(void* user, void* element);
/* Synchronous current-frame callback; element is borrowed only for the call.
 * Returns 1 on success, 0 if missing, -1 ambiguous, -2 unavailable or visitor
 * failure, -3 wrong element class, -4 native entry may have partially changed
 * the UI. Do not automatically retry -4. The caller qualifies its native calls. */
int dluma_hud_visibility_backend_visit(const char* screen, const char* target,
    const char* required_class, DlumaHudElementVisitor visitor, void* user);
/* Resolve and mutate in one frame; no element pointer escapes this call.
 * Returns 1 on success, 0 if missing, -1 if ambiguous, -2 if unavailable. */
int dluma_hud_visibility_backend_set_position(void* unused, const char* screen,
    const char* target, const float position[3]);
int dluma_hud_visibility_backend_position_available(void);
/* Private diagnostic context only; ordinary builds always remain unavailable. */
void dluma_hud_visibility_backend_diagnostic_context(const wchar_t* project,
    const char* map, uint32_t generation);
int dluma_hud_visibility_backend_diagnostic_owner_allowed(uint32_t scope, uint32_t generation);
int dluma_hud_visibility_backend_visual_available(void);
int dluma_hud_visibility_backend_set_visual(void* unused, const char* screen,
    const char* target, DlumaXuiVisualProperty property, const float* values);
int dluma_hud_visibility_backend_named_available(DlumaXuiNamedAction action);
int dluma_hud_visibility_backend_apply_named(void* unused, const char* screen,
    const char* target, DlumaXuiNamedAction action, const char* value);
int dluma_hud_visibility_backend_stop_animation(const char* screen,
    const char* target);
void dluma_hud_visibility_backend_apply(const DlumaHudVisibilityRule* rules, unsigned count);
void dluma_hud_visibility_backend_reset(void);
/* Reserve the resolver across a same-map HUD rebuild. No game UI is touched.
 * A successful begin must be paired with end even after a native fault. */
int dluma_hud_visibility_backend_begin_document_reload(void);
void dluma_hud_visibility_backend_end_document_reload(void);
/* A contended query also refuses native texture admission. */
int dluma_hud_visibility_backend_document_reload_active(void);
int dluma_hud_visibility_backend_shutdown(void);
#ifdef __cplusplus
}
#endif
#endif
