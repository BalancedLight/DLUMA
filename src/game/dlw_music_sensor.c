#include "dlw_music_sensor.h"
#include "dlw_music_scr_native.h"
#include "../dlw_player_media_adapter.h"

#include <string.h>

typedef struct DlumaMusicSensorRuntime {
    DlumaMusicSequence sequence;
    DlumaMusicScrPreset preset;
    void* manager;
    const void* sensor;
    const void* stock_preset;
    const void* failed_sensor;
    const void* failed_preset;
    const void* observed_sensor;
    const void* observed_preset;
    uint64_t retry_at;
    uint32_t attempts;
    uint32_t random_state;
    uint32_t logged_revision;
    DlumaMusicPhase retry_phase;
    uint64_t retry_position;
    DlumaMusicStockStatus observed_stock;
    int observed_stock_valid;
    int observed_occupied;
    int observed_allowed;
    int observed_exclusive;
    const char* diagnostic;
    uint32_t sample_scope_generation;
    DlumaMusicSensorSample sample;
} DlumaMusicSensorRuntime;

static DlumaMusicSensorRuntime g_music_sensor;
/* Close admission and the sensor's single writer are separate from the
 * sequence object: reentrant native callbacks must never erase it mid-stop. */
static volatile LONG g_sensor_owner;
static volatile LONG g_sensor_close_frozen;
static volatile LONG g_sensor_deferred_reset;
static volatile LONG g_sensor_occupied;

static void sensor_publish_occupancy(void)
{
    dluma_atomic_exchange(&g_sensor_occupied,
        (g_music_sensor.sequence.lease || g_music_sensor.sequence.wave ||
         g_music_sensor.sequence.fading_wave) ? 1 : 0);
}

static int sensor_try_enter(void)
{
    return dluma_atomic_compare_exchange(&g_sensor_owner, 1, 0) == 0;
}
static void sensor_leave(void)
{
    dluma_atomic_exchange(&g_sensor_owner, 0);
}
static void sensor_reset_owned(void)
{
    (void)dluma_music_scr_native_reserve_ambient(0, 0, 0);
    memset(&g_music_sensor, 0, sizeof(g_music_sensor));
    dluma_atomic_exchange(&g_sensor_occupied, 0);
    dluma_music_scr_native_publish_playback(0);
}

static void sensor_reason(DlumaMusicSensorRuntime* runtime, const char* reason)
{
    if (runtime->diagnostic != reason) {
        runtime->diagnostic = reason;
        dluma_log_pair("INFO", "music_sensor_state", reason);
    }
}

static void sensor_schedule_retry(DlumaMusicSensorRuntime* runtime, uint64_t now)
{
    uint32_t shift = runtime->attempts < 4U ? runtime->attempts : 4U;
    if (runtime->attempts < 5U) ++runtime->attempts;
    runtime->retry_at = now + (500ULL << shift);
}


static int sensor_acquire(void* context, uint64_t* lease)
{
    DlumaMusicSensorRuntime* runtime = context;
    if (!runtime->manager) return 0;
    /* This synthetic lease tracks DLUMA's own channels. Native ambient
     * selection and native event blocking continue to run. */
    *lease = 1;
    return 1;
}

static int sensor_ready(void* context, uint64_t lease)
{
    (void)context;
    return lease == 1 ? 1 : -1;
}

static int sensor_release(void* context, uint64_t lease)
{
    (void)context;
    return lease == 1;
}

static int sensor_play(void* context, const DlumaMusicTrack* track,
    uint64_t position, int loop, uint64_t* wave)
{
    DlumaMusicSensorRuntime* runtime = context;
    DlumaMediaCuePlayRequest request = {0};
    const DlumaMusicScrTrack* source;
    if (track->asset < 1 || track->asset > 3) return 0;
    source = &runtime->preset.phases[track->asset - 1];
    request.size = sizeof(request);
    request.version = DLUMA_MEDIA_STRUCT_VERSION;
    request.start_ms = position;
    request.initial_gain = track->gain;
    request.route = DLUMA_MEDIA_ROUTE_MUSIC;
    request.flags = loop ? DLUMA_MEDIA_CUE_FLAG_LOOP : 0;
    request.fade_in_ms = track->fade_in_ms;
    request.fade_out_ms = track->fade_out_ms;
    if (dluma_player_media_adapter_play_music_preset_cue(runtime->manager,
            source->cue, &request, wave) == DLUMA_MEDIA_RESULT_SUCCESS)
        return 1;
    if (track->asset <= DLUMA_MUSIC_MAIN) {
        runtime->retry_phase = (DlumaMusicPhase)track->asset;
        runtime->retry_position = position;
    }
    return 0;
}

static int sensor_wave_state(void* context, uint64_t wave, uint64_t* position)
{
    DlumaMediaCueState state;
    int status = dluma_player_media_adapter_wave_state(wave, &state);
    (void)context;
    if (status == DLUMA_MEDIA_RESULT_STALE) return 0;
    if (status != DLUMA_MEDIA_RESULT_SUCCESS) return -1;
    *position = state.position_ms;
    return state.playing != 0;
}

static int sensor_stop(void* context, uint64_t wave, uint32_t fade)
{
    int status = dluma_player_media_adapter_stop_wave_fade(wave, fade);
    (void)context;
    return status == DLUMA_MEDIA_RESULT_SUCCESS || status == DLUMA_MEDIA_RESULT_STALE;
}

static uint32_t sensor_random(void* context, uint32_t upper_bound)
{
    DlumaMusicSensorRuntime* runtime = context;
    runtime->random_state = runtime->random_state * 1664525U + 1013904223U;
    return runtime->random_state % upper_bound;
}

static const DlumaMusicSequenceBackend g_sensor_backend = {
    &g_music_sensor, sensor_acquire, sensor_ready, sensor_release, sensor_play,
    sensor_wave_state, sensor_stop, sensor_random
};

static void publish_playback(const DlumaMusicSensorRuntime* runtime, int waiting)
{
    DlumaMusicScrPlaybackInfo info = {0};
    info.phase = runtime->sequence.current.phase;
    info.playback = runtime->sequence.current.playback;
    info.waiting_for_stock = waiting;
    if (info.phase >= DLUMA_MUSIC_INTRO && info.phase <= DLUMA_MUSIC_END)
        memcpy(info.cue, runtime->preset.phases[info.phase - 1].cue, sizeof(info.cue));
    dluma_music_scr_native_publish_playback(&info);
}

static int prepare_track(void* manager, DlumaMusicScrTrack* track)
{
    size_t length;
    if (!track->playback.asset) return 1;
    if (dluma_player_media_adapter_probe_music_preset_cue(manager,
            track->cue, &track->playback.duration_ms) == DLUMA_MEDIA_RESULT_SUCCESS)
        return 1;
    length = strlen(track->cue);
    if (length <= 4 || dluma_stricmp(track->cue + length - 4, ".ogg") != 0)
        return 0;
    track->cue[length - 4] = '\0';
    return dluma_player_media_adapter_probe_music_preset_cue(manager,
        track->cue, &track->playback.duration_ms) == DLUMA_MEDIA_RESULT_SUCCESS;
}

static int start_sensor(DlumaMusicSensorRuntime* runtime, DlumaMusicScrPreset* preset,
    const void* sensor, const void* stock, uint64_t now)
{
    DlumaMusicPresetTracks tracks;
    if (!prepare_track(runtime->manager, &preset->phases[1])) {
        if (!runtime->attempts)
            dluma_log_pair("WARN", "music_sensor_missing_main", preset->name);
        sensor_schedule_retry(runtime, now);
        sensor_reason(runtime, "main cue unavailable; retry scheduled");
        return 0;
    }
    if (!prepare_track(runtime->manager, &preset->phases[0])) {
        dluma_log_pair("WARN", "music_sensor_missing_intro", preset->name);
        preset->phases[0].playback.asset = 0;
    }
    if (!prepare_track(runtime->manager, &preset->phases[2])) {
        dluma_log_pair("WARN", "music_sensor_missing_end", preset->name);
        preset->phases[2].playback.asset = 0;
    }
    tracks.intro = preset->phases[0].playback;
    tracks.main = preset->phases[1].playback;
    tracks.ending = preset->phases[2].playback;
    if (dluma_music_sequence_stop(&runtime->sequence, &g_sensor_backend, 0) != DLUMA_SEQUENCE_OK)
        return 0;
    runtime->sequence.inside = 0;
    runtime->preset = *preset;
    if (dluma_music_sequence_start(&runtime->sequence, &g_sensor_backend,
            &tracks, runtime->retry_phase ? runtime->retry_phase : DLUMA_MUSIC_INTRO,
            1, now) != DLUMA_SEQUENCE_OK) {
        sensor_schedule_retry(runtime, now);
        sensor_reason(runtime, "sequence start failed; retry scheduled");
        return 0;
    }
    if (runtime->retry_position && runtime->retry_phase &&
        runtime->retry_position < preset->phases[runtime->retry_phase - 1].playback.duration_ms) {
        runtime->sequence.current.position_ms = runtime->retry_position;
        runtime->sequence.current.restore_position = 1;
    }
    runtime->retry_phase = DLUMA_MUSIC_IDLE;
    runtime->retry_position = 0;
    runtime->sensor = sensor;
    runtime->stock_preset = stock;
    dluma_log_pair("INFO", "music_sensor_enter", preset->name);
    return 1;
}

static void record_sample(DlumaMusicSensorRuntime* runtime, uint32_t generation,
    DlumaMusicSensorReason reason, const char* selected)
{
    DlumaMusicSensorSample* sample = &runtime->sample;
    if (!generation) return;
    sample->struct_size = sizeof(*sample);
    sample->map_generation = generation;
    sample->reason = reason;
    sample->phase = runtime->sequence.current.phase;
    sample->playback = runtime->sequence.current.playback;
    sample->main_probe_attempts = runtime->attempts;
    if (selected)
        dluma_str_copy(sample->selected_preset, sizeof(sample->selected_preset), selected);
    if (runtime->sequence.lease)
        dluma_str_copy(sample->sequence_preset, sizeof(sample->sequence_preset), runtime->preset.name);
    if (sample->phase >= DLUMA_MUSIC_INTRO && sample->phase <= DLUMA_MUSIC_END)
        dluma_str_copy(sample->cue, sizeof(sample->cue), runtime->preset.phases[sample->phase - 1].cue);
}

static void sensor_tick_owned(uint64_t now, int exclusive, uint32_t generation)
{
    DlumaMusicSensorRuntime* runtime = &g_music_sensor;
    const void* sensor = 0;
    const void* stock = 0;
    void* manager = 0;
    char name[DLUMA_MUSIC_SCR_NAME_CAPACITY] = {0};
    DlumaMusicScrPreset preset;
    const char* selected;
    int occupied = 0;
    int allowed;
    DlumaMusicStockStatus stock_status;
    DlumaMusicSequenceResult tick_result;
    DlumaMusicPhase previous_phase;
    uint64_t previous_position;
    if (!runtime->sequence.lease && !dluma_music_scr_native_has_presets())
        return;
    if (dluma_player_media_adapter_music_sensor(&manager, &sensor, &stock,
            name, sizeof(name), &occupied) != DLUMA_MEDIA_RESULT_SUCCESS) {
        if (runtime->sequence.current.playback == DLUMA_MUSIC_RELEASING)
            (void)dluma_music_sequence_tick(&runtime->sequence, &g_sensor_backend, now);
        else
            (void)dluma_music_sequence_suspend(&runtime->sequence, &g_sensor_backend);
        (void)dluma_music_scr_native_reserve_ambient(0, 0, 0);
        sensor_reason(runtime, "sensor unavailable");
        record_sample(runtime, generation, DLUMA_SENSOR_MANAGER_UNAVAILABLE, 0);
        return;
    }
    if (runtime->manager && manager != runtime->manager &&
        runtime->sequence.lease) {
        (void)dluma_music_scr_native_reserve_ambient(0, 0, 0);
        sensor_reason(runtime, "manager transition pending");
        record_sample(runtime, generation, DLUMA_SENSOR_TRANSITION_PENDING, 0);
        return; /* Transition teardown owns cleanup for the outgoing manager. */
    }
    runtime->manager = manager;
    selected = stock && sensor ? name : 0;
    allowed = !exclusive && dluma_music_scr_native_allows_playback(manager, stock);
    dluma_music_scr_native_stock_status(manager, &stock_status);
    if (!runtime->observed_stock_valid ||
        memcmp(&runtime->observed_stock, &stock_status, sizeof(stock_status)) ||
        runtime->observed_occupied != occupied || runtime->observed_allowed != allowed ||
        runtime->observed_exclusive != exclusive) {
        runtime->observed_stock = stock_status;
        runtime->observed_stock_valid = 1;
        runtime->observed_occupied = occupied;
        runtime->observed_allowed = allowed;
        runtime->observed_exclusive = exclusive;
        dluma_log_u64("INFO", "music_sensor_occupied", occupied != 0);
        dluma_log_u64("INFO", "music_sensor_allowed", allowed != 0);
        dluma_log_u64("INFO", "music_sensor_exclusive", exclusive != 0);
        dluma_log_u64("INFO", "music_sensor_stock_manager_matches", stock_status.manager_matches != 0);
        dluma_log_u64("INFO", "music_sensor_stock_choice_known", stock_status.choice >= 0);
        if (stock_status.choice >= 0)
            dluma_log_u64("INFO", "music_sensor_stock_choice", (uint32_t)stock_status.choice);
        dluma_log_u64("INFO", "music_sensor_stock_forced_active", stock_status.forced >= 0);
        if (stock_status.forced >= 0)
            dluma_log_u64("INFO", "music_sensor_stock_forced_type", (uint32_t)stock_status.forced);
        dluma_log_u64("INFO", "music_sensor_ambient_requested", stock_status.ambient_requested != 0);
        dluma_log_u64("INFO", "music_sensor_ambient_held", stock_status.ambient_held != 0);
        dluma_log_u64("INFO", "music_sensor_combat_coexisting", stock_status.combat_coexisting != 0);
    }
    if (sensor != runtime->observed_sensor || stock != runtime->observed_preset) {
        runtime->observed_sensor = sensor;
        runtime->observed_preset = stock;
        dluma_log_pair("INFO", "music_sensor_selection",
            stock ? name : sensor ? "preset_pending" : "outside");
    }
    if (sensor != runtime->failed_sensor || stock != runtime->failed_preset) {
        runtime->failed_sensor = sensor;
        runtime->failed_preset = stock;
        runtime->attempts = 0;
        runtime->retry_at = 0;
        runtime->retry_phase = DLUMA_MUSIC_IDLE;
        runtime->retry_position = 0;
    }
    if (runtime->sensor && (sensor != runtime->sensor ||
            (stock && stock != runtime->stock_preset))) {
        if (dluma_music_sequence_leave(&runtime->sequence, &g_sensor_backend) != DLUMA_SEQUENCE_OK) {
            record_sample(runtime, generation, DLUMA_SENSOR_TRANSITION_PENDING, selected);
            return;
        }
        runtime->sensor = 0;
        runtime->stock_preset = 0;
        dluma_log_pair("INFO", "music_sensor_leave", runtime->preset.name);
    }
    if (!allowed || (runtime->sensor && occupied && !stock)) {
        (void)dluma_music_scr_native_reserve_ambient(manager, 0, 0);
        if (runtime->sequence.current.playback != DLUMA_MUSIC_RELEASING)
            (void)dluma_music_sequence_suspend(&runtime->sequence, &g_sensor_backend);
        sensor_reason(runtime, exclusive ? "exclusive music active" :
            !allowed ? "stock music blocks playback" : "selected preset pending");
        if (runtime->sequence.current.playback == DLUMA_MUSIC_RELEASING)
            (void)dluma_music_sequence_tick(&runtime->sequence, &g_sensor_backend, now);
        publish_playback(runtime, 1);
        record_sample(runtime, generation, exclusive ? DLUMA_SENSOR_API_OWNER :
            occupied && !stock ? DLUMA_SENSOR_SELECTOR_PENDING :
            !sensor && !runtime->sequence.lease ? DLUMA_SENSOR_IDLE :
            DLUMA_SENSOR_STOCK_BLOCKED, selected);
        return;
    }
    if (runtime->retry_phase && runtime->sensor == sensor &&
        runtime->stock_preset == stock &&
        runtime->sequence.outcome == DLUMA_SEQUENCE_FAILED &&
        !runtime->sequence.lease && !runtime->sequence.wave &&
        !runtime->sequence.fading_wave) {
        runtime->sensor = 0;
        runtime->stock_preset = 0;
        runtime->sequence.inside = 0;
        sensor_schedule_retry(runtime, now);
        sensor_reason(runtime, "playback failed; retry scheduled");
    }
    if (stock && sensor && !runtime->sensor && now >= runtime->retry_at) {
        if (dluma_music_scr_native_lookup(manager, stock, name, &preset))
            (void)start_sensor(runtime, &preset, sensor, stock, now);
        else sensor_reason(runtime, "selected preset has no extended binding");
    }
    if (runtime->sequence.current.playback == DLUMA_MUSIC_RELEASING)
        (void)dluma_music_scr_native_reserve_ambient(manager, 0, 0);
    else if (runtime->sequence.lease &&
        !dluma_music_scr_native_reserve_ambient(manager, stock, 1)) {
        sensor_reason(runtime, "waiting for ambient reservation");
        publish_playback(runtime, 0);
        record_sample(runtime, generation, DLUMA_SENSOR_AMBIENT_PENDING, selected);
        return;
    }
    previous_phase = runtime->sequence.current.phase;
    previous_position = runtime->sequence.current.position_ms;
    tick_result = dluma_music_sequence_tick(&runtime->sequence, &g_sensor_backend, now);
    if (tick_result == DLUMA_SEQUENCE_FAILED && runtime->sensor &&
        sensor == runtime->sensor && stock == runtime->stock_preset) {
        if (!runtime->retry_phase && previous_phase >= DLUMA_MUSIC_INTRO &&
            previous_phase <= DLUMA_MUSIC_MAIN) {
            runtime->retry_phase = previous_phase;
            runtime->retry_position = previous_position;
        }
        if (runtime->retry_phase && !runtime->sequence.lease &&
            !runtime->sequence.wave && !runtime->sequence.fading_wave) {
            runtime->sensor = 0;
            runtime->stock_preset = 0;
            runtime->sequence.inside = 0;
            sensor_schedule_retry(runtime, now);
            sensor_reason(runtime, "playback failed; retry scheduled");
        } else sensor_reason(runtime, "playback failure awaiting retirement");
    } else if (runtime->sequence.lease)
        sensor_reason(runtime, "sequence active");
    if (!runtime->sequence.lease)
        (void)dluma_music_scr_native_reserve_ambient(manager, 0, 0);
    publish_playback(runtime, 0);
    record_sample(runtime, generation,
        runtime->sequence.outcome == DLUMA_SEQUENCE_FAILED ? DLUMA_SENSOR_SEQUENCE_FAILED :
        runtime->sequence.lease ? DLUMA_SENSOR_ACTIVE :
        runtime->attempts ? DLUMA_SENSOR_MAIN_UNAVAILABLE :
        occupied && !stock ? DLUMA_SENSOR_SELECTOR_PENDING : DLUMA_SENSOR_IDLE, selected);
    if (runtime->logged_revision != runtime->sequence.revision) {
        runtime->logged_revision = runtime->sequence.revision;
        dluma_log_u64("INFO", "music_sensor_phase", runtime->sequence.current.phase);
    }
}

void dluma_music_sensor_tick(uint64_t now, int exclusive, uint32_t map_generation)
{
    if (dluma_atomic_compare_exchange(&g_sensor_close_frozen, 0, 0) ||
        !sensor_try_enter()) return;
    if (!dluma_atomic_compare_exchange(&g_sensor_close_frozen, 0, 0)) {
        /* Publish before a play can create a token. */
        dluma_atomic_exchange(&g_sensor_occupied, 1);
        memset(&g_music_sensor.sample, 0, sizeof(g_music_sensor.sample));
        if (!g_music_sensor.sample_scope_generation)
            g_music_sensor.sample_scope_generation = map_generation;
        /* Never relabel outgoing sensor state with an incoming generation.
         * The existing media lifecycle reset retires the old receiver. */
        sensor_tick_owned(now, exclusive,
            map_generation == g_music_sensor.sample_scope_generation ? map_generation : 0);
        sensor_publish_occupancy();
    }
    sensor_leave();
}

int dluma_music_sensor_sample(uint32_t generation, DlumaMusicSensorSample* out)
{
    int ok;
    if (!out || !generation || !sensor_try_enter()) return 0;
    ok = !dluma_atomic_compare_exchange(&g_sensor_close_frozen, 0, 0) &&
        g_music_sensor.sample.map_generation == generation &&
        g_music_sensor.sample.reason != DLUMA_SENSOR_NONE;
    if (ok) *out = g_music_sensor.sample;
    sensor_leave();
    return ok;
}

int dluma_music_sensor_lifecycle_enter(void)
{
    return sensor_try_enter();
}
void dluma_music_sensor_lifecycle_reset(void)
{
    sensor_reset_owned();
    dluma_atomic_exchange(&g_sensor_deferred_reset, 0);
}
void dluma_music_sensor_lifecycle_leave(void)
{
    sensor_leave();
}

int dluma_music_sensor_reset(void)
{
    /* Callers have positively retired the adapter's outgoing resources.
     * An in-flight owner must finish before logical state may be erased. */
    if (!sensor_try_enter()) {
        dluma_atomic_exchange(&g_sensor_deferred_reset, 1);
        return 0;
    }
    sensor_reset_owned();
    dluma_atomic_exchange(&g_sensor_deferred_reset, 0);
    sensor_leave();
    return 1;
}

int dluma_music_sensor_begin_close(void)
{
    int occupied;
    dluma_atomic_exchange(&g_sensor_close_frozen, 1);
    if (!sensor_try_enter()) return 1; /* a creator is in flight */
    occupied = dluma_atomic_compare_exchange(&g_sensor_occupied, 0, 0) != 0;
    sensor_leave();
    return occupied;
}

int dluma_music_sensor_drain_for_close(void)
{
    int stopped;
    if (!dluma_atomic_compare_exchange(&g_sensor_close_frozen, 0, 0))
        return 0;
    if (!sensor_try_enter()) return -1;
    stopped = dluma_music_sequence_stop(&g_music_sensor.sequence,
        &g_sensor_backend, 0) == DLUMA_SEQUENCE_OK &&
        !g_music_sensor.sequence.wave && !g_music_sensor.sequence.fading_wave &&
        !g_music_sensor.sequence.lease;
    if (stopped) {
        (void)dluma_music_scr_native_reserve_ambient(g_music_sensor.manager, 0, 0);
        if (dluma_atomic_exchange(&g_sensor_deferred_reset, 0))
            sensor_reset_owned();
        else
            publish_playback(&g_music_sensor, 0);
    }
    sensor_publish_occupancy();
    sensor_leave();
    return stopped ? 1 : 0;
}

int dluma_music_sensor_has_sequence(void)
{
    int active;
    if (!sensor_try_enter()) return 1; /* conservatively report in-flight */
    active = g_music_sensor.sequence.lease != 0;
    sensor_leave();
    return active;
}

int dluma_music_sensor_command(unsigned int command, unsigned int phase,
    unsigned int fade_out_ms)
{
    DlumaMusicSequenceResult result;
    int outcome;
    if (dluma_atomic_compare_exchange(&g_sensor_close_frozen, 0, 0) ||
        !sensor_try_enter()) return -1;
    if (dluma_atomic_compare_exchange(&g_sensor_close_frozen, 0, 0)) {
        sensor_leave();
        return -1;
    }
    if (!g_music_sensor.sequence.lease) { sensor_leave(); return 0; }
    if (command == 4 && phase >= DLUMA_MUSIC_INTRO && phase <= DLUMA_MUSIC_END)
        result = dluma_music_sequence_phase(&g_music_sensor.sequence,
            &g_sensor_backend, (DlumaMusicPhase)phase);
    else if (command == 5)
        result = dluma_music_sequence_stop(&g_music_sensor.sequence,
            &g_sensor_backend, fade_out_ms);
    else {
        sensor_leave();
        return -1;
    }
    if (!g_music_sensor.sequence.lease)
        (void)dluma_music_scr_native_reserve_ambient(g_music_sensor.manager, 0, 0);
    outcome = result == DLUMA_SEQUENCE_OK ? 1 : -1;
    sensor_publish_occupancy();
    sensor_leave();
    return outcome;
}

void dluma_music_sensor_state(DlumaMusicSequenceStateResult* result)
{
    const DlumaMusicSequence* sequence = &g_music_sensor.sequence;
    if (!result) return;
    if (!sensor_try_enter()) {
        result->phase = 0;
        result->playback = 0;
        result->position_ms = 0;
        result->revision = 0;
        result->resumed_by_seek = 0;
        result->failed = 1;
        return;
    }
    result->phase = sequence->current.phase;
    result->playback = sequence->current.playback;
    result->position_ms = sequence->current.position_ms;
    result->revision = sequence->revision;
    result->resumed_by_seek = sequence->resumed_by_seek != 0;
    result->failed = sequence->outcome == DLUMA_SEQUENCE_FAILED;
    sensor_leave();
}
