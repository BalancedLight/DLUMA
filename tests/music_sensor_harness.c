#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../src/game/dlw_music_sensor.c"

static const void* active_sensor;
static const void* active_preset;
static int manager_anchor, sensor_a, sensor_b, enhanced, ordinary;
static int available = 1;
static int allowed = 1;
static int ambient_ready = 1;
static int ambient_requested;
static int playing;
static uint64_t current_position;
static uint64_t started_position;
static uint64_t token;
static unsigned int starts;
static char cue_name[128];
static int missing_main;
static int finite_end;
static int stop_refused;
static int reset_during_stop;
static int fail_main_play;
static int fail_wave_state;
static DlumaMusicScrPlaybackInfo displayed;

int dluma_music_scr_native_has_presets(void) { return 1; }
void dluma_music_scr_native_publish_playback(const DlumaMusicScrPlaybackInfo* info)
{
    if (info) displayed = *info;
    else memset(&displayed, 0, sizeof(displayed));
}

int dluma_player_media_adapter_music_sensor(
    void** manager, const void** sensor, const void** preset,
    char* name, unsigned int capacity, int* occupied)
{
    if (!available) return DLUMA_MEDIA_RESULT_UNAVAILABLE;
    *manager = &manager_anchor;
    *sensor = active_sensor;
    *preset = active_preset;
    *occupied = active_sensor != 0;
    strcpy_s(name, capacity, active_preset == &enhanced ? "Encounter" : "Ordinary");
    return DLUMA_MEDIA_RESULT_SUCCESS;
}

int dluma_music_scr_native_lookup(const void* manager, const void* preset,
    const char* name, DlumaMusicScrPreset* result)
{
    unsigned int index;
    const char* cues[] = {"intro.ogg", "main.ogg", "end.ogg"};
    if (manager != &manager_anchor || preset != &enhanced || strcmp(name, "Encounter"))
        return 0;
    memset(result, 0, sizeof(*result));
    strcpy_s(result->name, sizeof(result->name), name);
    for (index = 0; index < 3; ++index) {
        result->phases[index].playback.asset = index + 1;
        result->phases[index].playback.gain = 1.0f;
        result->phases[index].playback.repeats =
            index == 0 || (index == 2 && finite_end) ? 0 : -1;
        strcpy_s(result->phases[index].cue, sizeof(result->phases[index].cue), cues[index]);
    }
    return 1;
}

int dluma_music_scr_native_allows_playback(const void* manager, const void* preset)
{
    (void)preset;
    return manager == &manager_anchor && allowed;
}

void dluma_music_scr_native_stock_status(const void* manager, DlumaMusicStockStatus* status)
{
    memset(status, 0, sizeof(*status));
    status->manager_matches = manager == &manager_anchor;
    status->forced = -1;
    status->ambient_requested = ambient_requested;
    status->ambient_held = ambient_requested && ambient_ready;
}

int dluma_music_scr_native_reserve_ambient(const void* manager, const void* preset, int reserved)
{
    (void)preset;
    ambient_requested = manager == &manager_anchor && reserved;
    return ambient_requested && ambient_ready;
}

int dluma_player_media_adapter_probe_music_preset_cue(
    void* manager, const char* cue, DlumaMediaToken* duration)
{
    assert(manager == &manager_anchor);
    if (strchr(cue, '.') || (missing_main && !strcmp(cue, "main")))
        return DLUMA_MEDIA_RESULT_UNAVAILABLE;
    *duration = 1500;
    return DLUMA_MEDIA_RESULT_SUCCESS;
}

int dluma_player_media_adapter_play_music_preset_cue(
    void* manager, const char* cue, const DlumaMediaCuePlayRequest* request,
    DlumaMediaToken* wave)
{
    assert(manager == &manager_anchor);
    assert(!playing && !strchr(cue, '.') && ambient_requested && ambient_ready);
    if (fail_main_play && !strcmp(cue, "main")) {
        --fail_main_play;
        return DLUMA_MEDIA_RESULT_UNAVAILABLE;
    }
    assert((request->flags != 0) ==
        (strcmp(cue, "intro") != 0 && !(finite_end && !strcmp(cue, "end"))));
    started_position = current_position = request->start_ms;
    strcpy_s(cue_name, sizeof(cue_name), cue);
    playing = 1;
    ++starts;
    *wave = ++token;
    return DLUMA_MEDIA_RESULT_SUCCESS;
}

int dluma_player_media_adapter_wave_state(DlumaMediaToken wave, DlumaMediaCueState* state)
{
    if (wave != token) return DLUMA_MEDIA_RESULT_STALE;
    if (fail_wave_state) return DLUMA_MEDIA_RESULT_UNAVAILABLE;
    state->playing = playing != 0;
    state->position_ms = current_position;
    return DLUMA_MEDIA_RESULT_SUCCESS;
}

int dluma_player_media_adapter_stop_wave_fade(DlumaMediaToken wave, unsigned int fade)
{
    (void)fade;
    if (wave != token) return DLUMA_MEDIA_RESULT_STALE;
    if (reset_during_stop) {
        reset_during_stop = 0;
        assert(dluma_music_sensor_reset() == 0);
        assert(g_music_sensor.sequence.wave == wave);
    }
    if (stop_refused) return DLUMA_MEDIA_RESULT_UNAVAILABLE;
    playing = 0;
    return DLUMA_MEDIA_RESULT_SUCCESS;
}

int dluma_stricmp(const char* a, const char* b) { return _stricmp(a, b); }
void dluma_str_copy(char* dest, unsigned int capacity, const char* source)
{
    assert(strlen(source) < capacity);
    strcpy_s(dest, capacity, source);
}
void dluma_log_pair(const char* level, const char* label, const char* value)
{ (void)level; (void)label; (void)value; }
void dluma_log_u64(const char* level, const char* label, ULONGLONG value)
{ (void)level; (void)label; (void)value; }

int main(void)
{
    DlumaMusicSequenceStateResult output = {0};
    DlumaMusicSensorSample sample = {0};
    assert(!dluma_music_sensor_sample(17, &sample));
    dluma_music_sensor_reset();
    assert(dluma_music_sensor_begin_close() == 0);
    g_sensor_close_frozen = 0;
    assert(sensor_try_enter());
    assert(dluma_music_sensor_begin_close() == 1);
    sensor_leave();
    g_sensor_close_frozen = 0;
    available = 0;
    dluma_music_sensor_tick(90, 0, 17);
    assert(dluma_music_sensor_sample(17, &sample) && sample.reason == DLUMA_SENSOR_MANAGER_UNAVAILABLE);
    available = 1;
    active_sensor = &sensor_a;
    dluma_music_sensor_tick(95, 0, 17);
    assert(dluma_music_sensor_sample(17, &sample) && sample.reason == DLUMA_SENSOR_SELECTOR_PENDING);
    active_preset = &ordinary;
    dluma_music_sensor_tick(100, 0, 17);
    assert(dluma_music_sensor_sample(17, &sample) && sample.reason == DLUMA_SENSOR_IDLE
        && !strcmp(sample.selected_preset, "Ordinary"));
    assert(starts == 0);
    active_preset = &enhanced;
    missing_main = 1;
    dluma_music_sensor_tick(110, 0, 17);
    assert(dluma_music_sensor_sample(17, &sample) && sample.reason == DLUMA_SENSOR_MAIN_UNAVAILABLE
        && sample.main_probe_attempts == 1 && !strcmp(sample.selected_preset, "Encounter"));
    assert(starts == 0);
    missing_main = 0;
    ambient_ready = 0;
    dluma_music_sensor_tick(612, 0, 17);
    assert(dluma_music_sensor_sample(17, &sample) && sample.reason == DLUMA_SENSOR_AMBIENT_PENDING);
    assert(starts == 0 && ambient_requested);
    ambient_ready = 1;
    dluma_music_sensor_tick(613, 0, 17);
    assert(starts == 1 && !strcmp(cue_name, "intro"));
    dluma_music_sensor_tick(615, 0, 17);
    assert(dluma_music_sensor_sample(17, &sample) && sample.reason == DLUMA_SENSOR_ACTIVE
        && !strcmp(sample.sequence_preset, "Encounter") && !strcmp(sample.cue, "intro"));
    assert(starts == 1);
    dluma_music_sensor_tick(616, 0, 18);
    assert(!dluma_music_sensor_sample(18, &sample)); /* outgoing sequence */
    assert(!dluma_music_sensor_sample(17, &sample));
    playing = 0;
    dluma_music_sensor_tick(2200, 0, 17);
    assert(starts == 2 && !strcmp(cue_name, "main"));
    assert(displayed.phase == DLUMA_MUSIC_MAIN && displayed.playback == DLUMA_MUSIC_PLAYING);
    assert(strcmp(displayed.cue, "main") == 0);

    current_position = 520;
    allowed = 0;
    dluma_music_sensor_tick(2220, 0, 17);
    assert(dluma_music_sensor_sample(17, &sample) && sample.reason == DLUMA_SENSOR_STOCK_BLOCKED);
    assert(starts == 2 && !playing && !ambient_requested);
    assert(displayed.waiting_for_stock);
    allowed = 1;
    dluma_music_sensor_tick(2230, 0, 17);
    assert(starts == 3 && started_position == 520);
    dluma_music_sensor_tick(2240, 1, 17);
    assert(dluma_music_sensor_sample(17, &sample) && sample.reason == DLUMA_SENSOR_API_OWNER);
    assert(!playing);
    dluma_music_sensor_tick(2250, 0, 17);
    assert(starts == 4 && started_position == 520);

    active_sensor = 0;
    active_preset = 0;
    dluma_music_sensor_tick(2260, 0, 17);
    assert(starts == 5 && !strcmp(cue_name, "end") && ambient_requested);
    dluma_music_sensor_tick(5000, 0, 17);
    assert(starts == 5 && playing);
    dluma_music_sensor_state(&output);
    assert(output.phase == DLUMA_MUSIC_END && output.playback == DLUMA_MUSIC_PLAYING);
    assert(dluma_music_sensor_command(5, 0, 0) == 1);
    assert(!playing && !dluma_music_sensor_has_sequence() && !ambient_requested);
    finite_end = 1;
    active_sensor = &sensor_b;
    active_preset = &enhanced;
    dluma_music_sensor_tick(5010, 0, 17);
    assert(starts == 6 && !strcmp(cue_name, "intro"));
    active_sensor = active_preset = 0;
    dluma_music_sensor_tick(5030, 0, 17);
    assert(starts == 7 && !strcmp(cue_name, "end") && ambient_requested);
    playing = 0;
    dluma_music_sensor_tick(6530, 0, 17);
    assert(starts == 7 && !ambient_requested && !dluma_music_sensor_has_sequence());
    dluma_music_sensor_reset();
    dluma_music_sensor_tick(6540, 0, 17);
    assert(starts == 7 && !g_music_sensor.sequence.lease);
    /* A close never claims success while a live owner rejects its stop. */
    finite_end = 0;
    active_sensor = &sensor_a; active_preset = &enhanced;
    dluma_music_sensor_tick(7000, 0, 17);
    assert(playing && g_music_sensor.sequence.wave);
    assert(dluma_music_sensor_begin_close() == 1);
    assert(dluma_music_sensor_lifecycle_enter());
    assert(dluma_music_sensor_drain_for_close() == -1);
    dluma_music_sensor_lifecycle_leave();
    stop_refused = 1; reset_during_stop = 1;
    assert(dluma_music_sensor_drain_for_close() == 0);
    assert(playing && g_music_sensor.sequence.wave);
    assert(dluma_music_sensor_command(5, 0, 0) == -1);
    dluma_music_sensor_tick(7100, 0, 17);
    assert(!dluma_music_sensor_sample(17, &sample)); /* close frozen */
    assert(playing);
    stop_refused = 0;
    assert(dluma_music_sensor_drain_for_close() == 1);
    assert(!playing && !g_music_sensor.sequence.wave && !g_music_sensor.sequence.lease);
    { unsigned int before = starts;
      dluma_music_sensor_tick(7200, 0, 17);
      assert(starts == before);
    }
    /* A stale sensor token must not stop a new generation in the same slot. */
    g_sensor_close_frozen = 0;
    assert(dluma_music_sensor_reset());
    dluma_music_sensor_tick(8000, 0, 18);
    assert(!dluma_music_sensor_sample(17, &sample));
    assert(dluma_music_sensor_sample(18, &sample) && sample.reason == DLUMA_SENSOR_ACTIVE);
    assert(playing && g_music_sensor.sequence.wave);
    ++token; /* another owner now has a different generation */
    assert(dluma_music_sensor_begin_close() == 1);
    assert(dluma_music_sensor_drain_for_close() == 1);
    assert(playing); /* the new owner's wave was not stopped */
    /* A transient MAIN start failure retries the selected phase after full
     * retirement, even after more than three failures, without replaying INTRO. */
    playing = 0;
    g_sensor_close_frozen = 0;
    assert(dluma_music_sensor_reset());
    active_sensor = &sensor_a; active_preset = &enhanced;
    fail_main_play = 4;
    dluma_music_sensor_tick(9000, 0, 18);
    assert(playing && !strcmp(cue_name, "intro"));
    { unsigned int after_intro = starts;
      playing = 0;
      dluma_music_sensor_tick(10500, 0, 18);
      assert(starts == after_intro && !playing && !g_music_sensor.sequence.lease);
      dluma_music_sensor_tick(10999, 0, 18);
      assert(starts == after_intro);
      dluma_music_sensor_tick(11000, 0, 18);
      dluma_music_sensor_tick(12000, 0, 18);
      dluma_music_sensor_tick(14000, 0, 18);
      assert(starts == after_intro && !playing);
      dluma_music_sensor_tick(18000, 0, 18);
      assert(starts == after_intro + 1 && playing && !strcmp(cue_name, "main"));
      fail_wave_state = 1;
      stop_refused = 1;
      dluma_music_sensor_tick(18010, 0, 18);
      assert(g_music_sensor.sequence.lease && g_music_sensor.retry_phase == DLUMA_MUSIC_MAIN);
      fail_wave_state = 0;
      stop_refused = 0;
      allowed = 0;
      dluma_music_sensor_tick(18020, 0, 18);
      assert(!g_music_sensor.sequence.lease && starts == after_intro + 1);
      allowed = 1;
      dluma_music_sensor_tick(18030, 0, 18);
      assert(starts == after_intro + 1 && g_music_sensor.retry_at > 18030);
      dluma_music_sensor_tick(g_music_sensor.retry_at, 0, 18);
      assert(starts == after_intro + 2 && playing && !strcmp(cue_name, "main"));
      {
          uint64_t failure_time = g_music_sensor.retry_at + 10;
          fail_wave_state = 1;
          stop_refused = 1;
          dluma_music_sensor_tick(failure_time, 0, 18);
          assert(g_music_sensor.sequence.lease && g_music_sensor.retry_phase == DLUMA_MUSIC_MAIN);
          fail_wave_state = 0;
          stop_refused = 0;
          ambient_ready = 0;
          dluma_music_sensor_tick(failure_time + 1, 0, 18);
          assert(!g_music_sensor.sequence.lease && !playing);
          ambient_ready = 1;
          dluma_music_sensor_tick(g_music_sensor.retry_at, 0, 18);
          assert(starts == after_intro + 3 && playing && !strcmp(cue_name, "main"));
      }
    }
    puts("Stock music sensor offline cases passed");
    return 0;
}
