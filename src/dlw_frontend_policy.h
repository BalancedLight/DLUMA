#ifndef DLUMA_FRONTEND_POLICY_H
#define DLUMA_FRONTEND_POLICY_H

#include "../sdk/c/dluma_api.h"

/* Private Player integration shared with native projects built against this
 * checkout. It is optional and does not extend the public V2 callback table. */
#define DLUMA_FRONTEND_POLICY_SERVICE "dluma.internal.player.frontend.v1"
#define DLUMA_FRONTEND_HIDE_TICKER 1U
#define DLUMA_FRONTEND_SILENCE_MUSIC 2U
#define DLUMA_FRONTEND_MAP_SCRIPTS 4U
#define DLUMA_FRONTEND_USE_STOCK 8U
#define DLUMA_FRONTEND_HIDE_LOADING_TEXT 16U
#define DLUMA_LEVEL_OTHER 0U
#define DLUMA_LEVEL_FRONTEND 1U
#define DLUMA_LEVEL_CUSTOM 2U

/* Borrow valid only during the current serialized native callback. */
typedef struct DlumaNativePlayerFrame {
    uintptr_t gamedll;
    uint32_t image_size;
    void* player;
    void* level;
} DlumaNativePlayerFrame;

typedef struct DlumaEncounterFrame {
    DlumaNativePlayerFrame actor;
    void* game_object;
    void* control;
    DlumaVec3 position;
    uint32_t position_valid;
    uint32_t paused;
    uint32_t developer_mode;
    uint32_t debug_lines;
    uint32_t respawn;
    uint32_t actors_sampled;
    uint32_t actors_suppressed;
    uint32_t actor_counts_valid;
} DlumaEncounterFrame;

/* Consumed once on an unpaused update. The frame record above remains
 * unchanged so older native packages can continue to use the V1 prefix. */
typedef struct DlumaEncounterControls {
    uint32_t type, spawn, retire, frozen, clock, timings;
    uint32_t path_matches, opened, failed, bypassed;
    uint32_t candidates, fallback_ids, stale, mutation_failures;
    uint32_t actor_us, peak_actor_us;
} DlumaEncounterControls;

typedef struct DlumaFrontendPolicyV1 {
    uint32_t struct_size;
    uint32_t version;
    uint64_t owner;
    DlumaStatus (DLUMA_API_CALL *set)(uint64_t owner, uint32_t flags);
    DlumaStatus (DLUMA_API_CALL *level_kind)(
        uint64_t owner, uint32_t generation, uint32_t* kind);
    DlumaStatus (DLUMA_API_CALL *install_map_scripts)(uint64_t owner,
        const char* spawn, const char* events, const char* horde, const char* invoke);
    void (DLUMA_API_CALL *script_hits)(uint32_t out[4]);
    DlumaStatus (DLUMA_API_CALL *current_frame)(uint64_t owner,
        uint32_t generation, DlumaNativePlayerFrame* frame);
    DlumaStatus (DLUMA_API_CALL *encounter_frame)(uint64_t owner,
        uint32_t generation, DlumaEncounterFrame* frame);
    DlumaStatus (DLUMA_API_CALL *report)(uint64_t owner, uint32_t generation,
        uint32_t active, uint32_t locked, DlumaStringView status);
    DlumaStatus (DLUMA_API_CALL *close_on_catch)(uint64_t owner, uint32_t generation);
    DlumaStatus (DLUMA_API_CALL *restore_settings)(uint64_t owner, uint32_t respawn);
    DlumaStatus (DLUMA_API_CALL *play_positional)(uint64_t owner, uint32_t generation,
        const DlumaAudioCuePlayRequest* request, const DlumaVec3* position, DlumaTokenResult* result);
    DlumaStatus (DLUMA_API_CALL *controls)(uint64_t owner, uint32_t generation,
        DlumaEncounterControls* result);
    int (DLUMA_API_CALL *debug_line)(uint64_t owner, uint32_t generation,
        int visible, float x, float y);
    DlumaStatus (DLUMA_API_CALL *sample_frame)(uint64_t owner, uint32_t generation,
        DlumaEncounterFrame* frame, uint32_t need_scene);
    DlumaStatus (DLUMA_API_CALL *developer_preference)(uint64_t owner,
        uint32_t* enabled, int restore);
    int (DLUMA_API_CALL *hint)(uint64_t owner, uint32_t generation, DlumaStringView message);
    /* Local Player speech. Empty cue stops only the current owned voice. */
    int (DLUMA_API_CALL *voice2d)(uint64_t owner, uint32_t generation, DlumaStringView cue);
    /* Optional tail for a one-shot from a stock bank at a fixed point. */
    int (DLUMA_API_CALL *stock3d)(uint64_t owner, uint32_t generation,
        DlumaStringView cue, DlumaVec3 position);
    /* One-shot developer action consumed by the first eligible gameplay tick. */
    int (DLUMA_API_CALL *take_hint_request)(uint64_t owner, uint32_t generation);
} DlumaFrontendPolicyV1;

#ifdef __cplusplus
extern "C" {
#endif
int dluma_frontend_hide_ticker(void);
int dluma_frontend_silence_music(void);
int dluma_frontend_map_scripts(void);
int dluma_frontend_use_stock(void);
int dluma_frontend_hide_loading_text(void);
int dluma_frontend_run_active(void);
int dluma_frontend_generation_active(unsigned int generation);
int dluma_frontend_exit_level_matches(unsigned int generation, const void* level);
int dluma_static_session_exit_begin(unsigned int state, unsigned int generation, const void* level);
void dluma_static_session_exit_end(int armed);
void dluma_frontend_note_final_close(void);
void dluma_static_session_final_exit(unsigned int generation, const void* level);
int dluma_frontend_take_completed_exit(void);
int dluma_frontend_surface_allowed(uint64_t owner, uint32_t generation);
int dluma_frontend_quit_locked(void);
int dluma_frontend_developer_mode(void);
int dluma_ui_encounter_hint(uint32_t generation, DlumaStringView message);
int dluma_frontend_debug_text(char* out, unsigned int capacity);
void dluma_frontend_record_ui_time(uint64_t ticks);
int dluma_frontend_debug_setting(unsigned int index);
void dluma_frontend_set_debug_setting(unsigned int index, int enabled);
void dluma_frontend_check_menu_music(void* screen);
#ifdef __cplusplus
}
#endif
#endif
