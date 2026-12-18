#include <stdio.h>
#include <string.h>

#include "../src/game/dlw_media_service.c"
#include "../src/game/dlw_music_sequence.c"

int dluma_music_sensor_reset(void) { return 1; }
static int sensor_owner;
int dluma_music_sensor_lifecycle_enter(void) { if (sensor_owner) return 0; sensor_owner = 1; return 1; }
void dluma_music_sensor_lifecycle_reset(void) {}
void dluma_music_sensor_lifecycle_leave(void) { sensor_owner = 0; }
int dluma_music_sensor_begin_close(void) { return 1; }
int dluma_music_sensor_drain_for_close(void) { return 1; }
void dluma_music_sensor_tick(uint64_t now, int exclusive, uint32_t generation)
{ (void)now; (void)exclusive; (void)generation; }
int dluma_music_sensor_sample(uint32_t generation, DlumaMusicSensorSample* out)
{ (void)generation; (void)out; return 0; }
int dluma_music_sensor_has_sequence(void) { return 0; }
int dluma_music_sensor_command(unsigned int command, unsigned int phase, unsigned int fade_ms)
{ (void)command; (void)phase; (void)fade_ms; return 0; }
void dluma_music_sensor_state(DlumaMusicSequenceStateResult* result) { (void)result; }
int dluma_music_scr_native_stop(void) { return 1; }

#define CHECK(value) do { if (!(value)) { \
    printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #value); return 0; \
} } while (0)

static DlumaCompanionArchive g_archive;
static unsigned int g_map_generation;
static void* g_session_level;
unsigned int dluma_lua_runtime_current_map_generation(void) { return g_map_generation; }
static DlumaGameHostContext g_host_context;
static DlumaMediaToken g_next_wave = 1000U;
static int g_stop_result = DLUMA_MEDIA_RESULT_SUCCESS;
static int g_music_release_result = DLUMA_MEDIA_RESULT_SUCCESS;
static int g_force_cleanup = 1;
static int g_reenter_cleanup;
static int g_reenter_result;
static int g_cleanup_calls;
static int g_reenter_level;
static int g_vehicle_available = 1;
static unsigned int g_stop_calls;
static unsigned int g_music_release_calls;
static unsigned int g_music_maintain_calls;
static unsigned int g_archive_mount_calls;
static unsigned int g_bank_open_calls;
static int g_bank_open_result;
static DlumaMediaToken g_bank_adapter_token;
static int g_wave_playing;
static DlumaMediaToken g_ended_wave, g_stale_wave, g_unavailable_wave;
static DlumaMediaToken g_last_stopped_wave;
static unsigned int g_last_stop_fade;
static unsigned int g_wave_state_calls;
static int g_state_starts_transition;
static int g_state_transition_result;
static uint64_t g_wave_start_position;
static DlumaVec3 g_wave_position;
static unsigned int g_positional_plays;
static unsigned int g_positional_flags;
static int g_frame_active = 1;
DlumaRuntime g_dluma;

int dluma_is_readable(const void* address, SIZE_T bytes)
{ return address != 0 && bytes != 0; }
int dluma_engine_game_frame_dispatch_active_on_current_thread(const DlumaEngineState* state)
{ (void)state; return g_frame_active; }
DlumaStatus dluma_mod_owner_require(const DlumaModOwner* candidate,
    uint32_t scope_mask, uint32_t access_id, uint32_t requires_game_thread,
    uint32_t current_thread_id)
{
    (void)scope_mask; (void)access_id;
    if (!candidate || candidate->state != DLUMA_MOD_OWNER_ACTIVE)
        return DLUMA_STATUS_OWNER_REVOKED;
    if (!candidate->access_count || candidate->access_ids[0] != DLUMA_ACCESS_AUDIO_PLAY)
        return DLUMA_STATUS_ACCESS_DENIED;
    if (requires_game_thread && candidate->game_thread_id != current_thread_id)
        return DLUMA_STATUS_WRONG_THREAD;
    return DLUMA_STATUS_OK;
}

int dluma_stricmp(const char* left, const char* right)
{
    return _stricmp(left, right);
}

DlumaStatus dluma_capability_registry_set(
    DlumaCapabilityRegistry* registry, uint32_t capability_id,
    int configured, int ready, DlumaStringView status)
{
    size_t size;
    if (!registry || capability_id > DLUMA_CAPABILITY_REGISTRY_MAX_ID)
        return DLUMA_STATUS_INVALID_ARGUMENT;
    registry->entries[capability_id].configured = configured ? 1U : 0U;
    registry->entries[capability_id].ready = ready ? 1U : 0U;
    size = status.size < DLUMA_CAPABILITY_STATUS_MAX_BYTES
        ? (size_t)status.size : DLUMA_CAPABILITY_STATUS_MAX_BYTES;
    if (size) memcpy(registry->entries[capability_id].status, status.data, size);
    registry->entries[capability_id].status[size] = 0;
    return DLUMA_STATUS_OK;
}

DlumaStatus dluma_game_host_context_resolve_companion(
    DlumaGameHostContext* context, uint64_t token,
    DlumaCompanionArchive** archive_out)
{
    (void)context;
    if (!archive_out || token != 77U) return DLUMA_STATUS_STALE_HANDLE;
    *archive_out = &g_archive;
    return DLUMA_STATUS_OK;
}

int dluma_companion_archive_mount(DlumaCompanionArchive* archive)
{
    ++g_archive_mount_calls;
    archive->mounted = 1U;
    return 1;
}

const DlumaCompanionArchiveAudioManifest* dluma_companion_archive_find_bank(
    const DlumaCompanionArchive* archive, const char* bank_identifier)
{
    if (archive == &g_archive && strcmp(bank_identifier, "media") == 0)
        return &g_archive.audio_catalog.banks[0];
    return 0;
}

int dluma_companion_archive_manifest_has_cue(
    const DlumaCompanionArchive* archive, const char* bank_identifier,
    const char* cue_name, DWORD* duration_ms_out)
{
    if (archive != &g_archive || strcmp(bank_identifier, "media") != 0 ||
        strcmp(cue_name, "Main") != 0)
        return 0;
    if (duration_ms_out) *duration_ms_out = 1000U;
    return 1;
}

void dluma_player_media_adapter_reset(void) {}
int dluma_player_media_adapter_stop_exit_hook(void) { return 1; }
void dluma_player_media_adapter_bind(HMODULE module, void* manager)
{ (void)module; (void)manager; }
void dluma_player_media_adapter_tick(
    void* game, void* level, ULONGLONG now, float delta)
{ (void)game; (void)level; (void)now; (void)delta; }
int dluma_player_media_adapter_get_session_level(void** level)
{ if (level) *level = g_session_level; return g_session_level ? DLUMA_MEDIA_RESULT_SUCCESS : DLUMA_MEDIA_RESULT_UNAVAILABLE; }
unsigned int dluma_player_media_adapter_capabilities(void)
{
    return DLUMA_PLAYER_MEDIA_CAP_VEHICLE_STATE |
        DLUMA_PLAYER_MEDIA_CAP_CUE_PLAYBACK |
        DLUMA_PLAYER_MEDIA_CAP_WAVE_BANK |
        DLUMA_PLAYER_MEDIA_CAP_MUSIC_EXCLUSIVE;
}
int dluma_player_media_adapter_get_vehicle_state(DlumaVehicleAdapterState* state)
{
    state->available = g_vehicle_available ? 1U : 0U;
    state->local_player_present = 1U;
    state->vehicle_present = 1U; state->is_local_driver = 1U;
    state->is_buggy = 1U; state->velocity_x = 3.0f;
    state->velocity_y = 4.0f; state->speed_mps = 5.0;
    state->speed_mph = 11.1847; state->level_epoch = 9U;
    return DLUMA_MEDIA_RESULT_SUCCESS;
}
int dluma_player_media_adapter_open_bank(
    DlumaCompanionArchive* archive, const DlumaCompanionArchiveEntry* entry,
    DlumaMediaToken* token)
{
    (void)archive; (void)entry; ++g_bank_open_calls;
    if (g_bank_open_result != DLUMA_MEDIA_RESULT_SUCCESS)
        return g_bank_open_result;
    *token = g_bank_adapter_token;
    return g_bank_open_result;
}
int dluma_player_media_adapter_bank_loaded_for_pack(
    const DlumaCompanionArchive* archive)
{ (void)archive; return 0; }
int dluma_player_media_adapter_probe_duration(
    DlumaMediaToken bank, const char* cue, DlumaMediaToken* duration)
{
    if (bank != g_bank_adapter_token || strcmp(cue, "Main") != 0) return DLUMA_MEDIA_RESULT_INVALID;
    *duration = 1000U; return DLUMA_MEDIA_RESULT_SUCCESS;
}
int dluma_player_media_adapter_play(
    DlumaMediaToken bank, const char* cue,
    const DlumaMediaCuePlayRequest* request, DlumaMediaToken* wave)
{
    if (bank != 100U || strcmp(cue, "Main") != 0 ||
        request->route != DLUMA_MEDIA_ROUTE_MUSIC)
        return DLUMA_MEDIA_RESULT_INVALID;
    g_wave_start_position = request->start_ms;
    *wave = ++g_next_wave; return DLUMA_MEDIA_RESULT_SUCCESS;
}
int dluma_player_media_adapter_play_positional(
    DlumaMediaToken bank, const char* cue,
    const DlumaMediaCuePlayRequest* request, const DlumaVec3* point,
    DlumaMediaToken* wave)
{
    if (bank != 100U || strcmp(cue, "Main") != 0 ||
        request->route != DLUMA_MEDIA_ROUTE_POSITIONAL ||
        request->fade_in_ms || request->fade_out_ms)
        return DLUMA_MEDIA_RESULT_INVALID;
    g_wave_start_position = request->start_ms;
    g_wave_position = *point;
    g_positional_flags = request->flags;
    ++g_positional_plays;
    *wave = ++g_next_wave;
    return DLUMA_MEDIA_RESULT_SUCCESS;
}
int dluma_player_media_adapter_wave_state(
    DlumaMediaToken wave, DlumaMediaCueState* state)
{
    ++g_wave_state_calls;
    if (g_state_starts_transition) {
        g_state_starts_transition = 0;
        g_state_transition_result = dluma_media_service_begin_transition(7U, &g_reenter_level);
    }
    if (wave == g_stale_wave || wave == g_last_stopped_wave)
        return DLUMA_MEDIA_RESULT_STALE;
    if (wave == g_unavailable_wave) return DLUMA_MEDIA_RESULT_UNAVAILABLE;
    state->playing = g_wave_playing && wave != g_ended_wave ? 1U : 0U;
    state->position_ms = state->playing ? 250U : 0U;
    state->duration_ms = 1000U; return DLUMA_MEDIA_RESULT_SUCCESS;
}
int dluma_player_media_adapter_seek(DlumaMediaToken wave, DlumaMediaToken position)
{ (void)wave; (void)position; return DLUMA_MEDIA_RESULT_SUCCESS; }
int dluma_player_media_adapter_gain(DlumaMediaToken wave, float gain)
{ (void)wave; (void)gain; return DLUMA_MEDIA_RESULT_SUCCESS; }
int dluma_player_media_adapter_wave_filter(
    DlumaMediaToken wave, float wet, float cutoff)
{ (void)wave; (void)wet; (void)cutoff; return DLUMA_MEDIA_RESULT_SUCCESS; }
int dluma_player_media_adapter_stop_wave(DlumaMediaToken wave)
{ return dluma_player_media_adapter_stop_wave_fade(wave, 0U); }
int dluma_player_media_adapter_stop_wave_fade(
    DlumaMediaToken wave, unsigned int fade)
{
    ++g_stop_calls;
    if (wave == g_stale_wave || wave == g_last_stopped_wave)
        return DLUMA_MEDIA_RESULT_STALE;
    if (g_stop_result == DLUMA_MEDIA_RESULT_SUCCESS) {
        g_last_stopped_wave = wave;
        g_last_stop_fade = fade;
    }
    return g_stop_result;
}
int dluma_player_media_adapter_music_acquire(
    unsigned int fade, DlumaMediaToken* token)
{ (void)fade; *token = 500U; return DLUMA_MEDIA_RESULT_SUCCESS; }
int dluma_player_media_adapter_music_state(
    DlumaMediaToken token, DlumaMediaMusicState* state)
{ (void)token; state->phase = DLUMA_MEDIA_MUSIC_OWNED; return DLUMA_MEDIA_RESULT_SUCCESS; }
int dluma_player_media_adapter_music_maintain(DlumaMediaToken token)
{ (void)token; ++g_music_maintain_calls; return DLUMA_MEDIA_RESULT_SUCCESS; }
int dluma_player_media_adapter_music_filter(
    DlumaMediaToken token, float wet, float cutoff)
{ (void)token; (void)wet; (void)cutoff; return DLUMA_MEDIA_RESULT_SUCCESS; }
int dluma_player_media_adapter_music_release(DlumaMediaToken token)
{ (void)token; ++g_music_release_calls; return g_music_release_result; }
int dluma_player_media_adapter_music_release_after(
    DlumaMediaToken token, unsigned int delay)
{ (void)token; (void)delay; ++g_music_release_calls; return g_music_release_result; }
int dluma_player_media_adapter_force_cleanup(void) {
    ++g_cleanup_calls;
    if (g_reenter_cleanup) {
        g_reenter_cleanup = 0;
        g_reenter_result = dluma_media_service_begin_transition(7U, &g_reenter_level);
    }
    return g_force_cleanup;
}

static DlumaStringView view(const char* text)
{
    DlumaStringView result = {text, (uint64_t)strlen(text)};
    return result;
}

static DlumaModOwner owner(uint64_t id, uint32_t generation)
{
    DlumaModOwner value;
    memset(&value, 0, sizeof(value));
    value.owner_id = id; value.generation = generation;
    value.state = DLUMA_MOD_OWNER_ACTIVE;
    return value;
}

static uint64_t open_bank(DlumaModOwner* mod_owner)
{
    DlumaAudioBankOpenRequest request;
    DlumaTokenResult result;
    memset(&request, 0, sizeof(request)); memset(&result, 0, sizeof(result));
    request.companion_token = 77U; request.bank_id = view("media");
    if (dluma_media_service_invoke(
            &g_host_context, mod_owner, 6004U, &request, &result) !=
        DLUMA_STATUS_OK) return 0;
    return result.token;
}

static uint64_t play_cue_with_loop(
    DlumaModOwner* mod_owner, uint64_t bank, unsigned int loop)
{
    DlumaAudioCuePlayRequest request;
    DlumaTokenResult result;
    memset(&request, 0, sizeof(request)); memset(&result, 0, sizeof(result));
    request.bank_token = bank; request.cue = view("Main");
    request.initial_gain = 1.0f; request.loop = loop;
    if (dluma_media_service_invoke(0, mod_owner, 6002U, &request, &result) !=
        DLUMA_STATUS_OK) return 0;
    return result.token;
}

static uint64_t play_cue(DlumaModOwner* mod_owner, uint64_t bank)
{
    return play_cue_with_loop(mod_owner, bank, 1U);
}

static void reset_fixture(void)
{
    memset(&g_archive, 0, sizeof(g_archive));
    strcpy_s(g_archive.entries[0].virtual_path,
        sizeof(g_archive.entries[0].virtual_path), "Media.csb");
    g_archive.entries[0].is_csb = 1U; g_archive.entry_count = 1U;
    strcpy_s(g_archive.audio_catalog.banks[0].bank_identifier,
        sizeof(g_archive.audio_catalog.banks[0].bank_identifier), "media");
    strcpy_s(g_archive.audio_catalog.banks[0].bank_path,
        sizeof(g_archive.audio_catalog.banks[0].bank_path), "Media.csb");
    g_archive.audio_catalog.banks[0].valid = 1U;
    g_archive.audio_catalog.bank_count = 1U;
    g_stop_result = DLUMA_MEDIA_RESULT_SUCCESS;
    g_music_release_result = DLUMA_MEDIA_RESULT_SUCCESS;
    g_force_cleanup = 1; g_stop_calls = 0U; g_music_release_calls = 0U;
    g_archive_mount_calls = 0U;
    g_bank_open_calls = 0U;
    g_bank_open_result = DLUMA_MEDIA_RESULT_SUCCESS;
    g_bank_adapter_token = 100U;
    g_vehicle_available = 1;
    g_wave_playing = 1;
    g_ended_wave = g_stale_wave = g_unavailable_wave = 0U;
    g_last_stopped_wave = 0U;
    g_last_stop_fade = g_wave_state_calls = 0U;
    g_state_starts_transition = 0;
    g_state_transition_result = -1;
    g_wave_start_position = 0;
    g_map_generation = 0U;
    g_session_level = 0;
    dluma_media_service_start();
}

static int test_vehicle_and_capabilities(void)
{
    DlumaVehicleStateResult result;
    DlumaCapabilityRegistry registry;
    char type[16], class_name[16];
    reset_fixture(); memset(&result, 0, sizeof(result)); memset(&registry, 0, sizeof(registry));
    result.vehicle_type.data = type; result.vehicle_type.capacity = sizeof(type);
    result.class_name.data = class_name; result.class_name.capacity = sizeof(class_name);
    CHECK(dluma_media_service_invoke(0, 0, 3012U, 0, &result) == DLUMA_STATUS_OK);
    CHECK(result.is_local_driver && result.speed_mps == 5.0 && strcmp(type, "buggy") == 0);
    g_vehicle_available = 0;
    CHECK(dluma_media_service_invoke(
        0, 0, 3012U, 0, &result) == DLUMA_STATUS_UNAVAILABLE);
    dluma_media_service_prepare_capabilities(&registry);
    CHECK(registry.entries[DLUMA_CAPABILITY_PLAYER_VEHICLE].ready == 1U);
    CHECK(registry.entries[DLUMA_CAPABILITY_AUDIO_WAVE_FILTER].ready == 0U);
    return 1;
}

static int test_cue_lifecycle_and_ownership(void)
{
    DlumaModOwner first = owner(1U, 1U), foreign = owner(2U, 1U);
    DlumaAudioCueRequest duration_request;
    DlumaU64Result duration_result;
    DlumaTokenRequest state_request;
    DlumaAudioCueStateResult state_result;
    DlumaAudioCueSeekRequest seek_request;
    DlumaAudioCueGainRequest gain_request;
    DlumaAudioFilterRequest filter_request;
    DlumaAudioCueStopRequest stop_request;
    DlumaBoolResult bool_result;
    uint64_t bank, wave;
    reset_fixture(); bank = open_bank(&first); wave = play_cue(&first, bank);
    CHECK(bank && wave);
    CHECK(g_archive_mount_calls == 0U);
    CHECK(!g_archive.mounted);
    memset(&duration_request, 0, sizeof(duration_request)); memset(&duration_result, 0, sizeof(duration_result));
    duration_request.bank_token = bank; duration_request.cue = view("Main");
    CHECK(dluma_media_service_invoke(0, &first, 6005U, &duration_request, &duration_result) == DLUMA_STATUS_OK);
    CHECK(duration_result.value == 1000U);
    memset(&state_request, 0, sizeof(state_request)); memset(&state_result, 0, sizeof(state_result));
    state_request.token = wave;
    CHECK(dluma_media_service_invoke(0, &foreign, 6006U, &state_request, &state_result) == DLUMA_STATUS_FOREIGN_HANDLE);
    CHECK(dluma_media_service_invoke(0, &first, 6006U, &state_request, &state_result) == DLUMA_STATUS_OK);
    memset(&seek_request, 0, sizeof(seek_request)); seek_request.cue_token = wave; seek_request.position_ms = 500U;
    CHECK(dluma_media_service_invoke(0, &first, 6007U, &seek_request, &bool_result) == DLUMA_STATUS_OK);
    memset(&gain_request, 0, sizeof(gain_request)); gain_request.cue_token = wave; gain_request.gain = 4.0f;
    CHECK(dluma_media_service_invoke(0, &first, 6008U, &gain_request, &bool_result) == DLUMA_STATUS_OK);
    gain_request.gain = 4.1f;
    CHECK(dluma_media_service_invoke(0, &first, 6008U, &gain_request, &bool_result) == DLUMA_STATUS_INVALID_ARGUMENT);
    memset(&filter_request, 0, sizeof(filter_request)); filter_request.token = wave; filter_request.wet_mix = 0.5f; filter_request.cutoff_hz = 900.0f;
    CHECK(dluma_media_service_invoke(0, &first, 6009U, &filter_request, &bool_result) == DLUMA_STATUS_UNAVAILABLE);
    memset(&stop_request, 0, sizeof(stop_request)); stop_request.cue_token = wave; stop_request.fade_out_ms = 60000U;
    CHECK(dluma_media_service_invoke(0, &first, 6003U, &stop_request, &bool_result) == DLUMA_STATUS_OK);
    CHECK(dluma_media_service_invoke(0, &first, 6006U, &state_request, &state_result) == DLUMA_STATUS_STALE_HANDLE);
    return 1;
}

static int test_positional_companion_cue(void)
{
    DlumaModOwner first = owner(1U, 1U), foreign = owner(2U, 1U);
    DlumaAudioCuePlayRequest request = {0};
    DlumaTokenResult result = {0};
    DlumaAudioCueStopRequest stop = {0};
    DlumaBoolResult stopped = {0};
    DlumaVec3 point = {12.0f, -8.0f, 4.0f};
    uint64_t bank;
    reset_fixture();
    g_positional_plays = 0U;
    g_frame_active = 1;
    g_map_generation = 7U;
    first.map_generation = foreign.map_generation = 7U;
    first.scope = foreign.scope = DLUMA_SCOPE_GLOBAL;
    first.game_thread_id = foreign.game_thread_id = GetCurrentThreadId();
    first.access_count = foreign.access_count = 1U;
    first.access_ids[0] = foreign.access_ids[0] = DLUMA_ACCESS_AUDIO_PLAY;
    strcpy_s(g_archive.audio_catalog.banks[0].route,
        sizeof(g_archive.audio_catalog.banks[0].route), "positional");
    bank = open_bank(&first);
    CHECK(bank);
    request.struct_size = sizeof(request); request.struct_version = 1U;
    request.bank_token = bank; request.cue = view("Main");
    request.start_ms = 500U; request.initial_gain = 0.8f; request.loop = 1U;
    result.struct_size = sizeof(result); result.struct_version = 1U;
    CHECK(dluma_media_play_positional(&foreign, &request, &point, &result) ==
        DLUMA_STATUS_FOREIGN_HANDLE);
    strcpy_s(g_dluma_media.banks[0].manifest.route,
        sizeof(g_dluma_media.banks[0].manifest.route), "music");
    CHECK(dluma_media_play_positional(&first, &request, &point, &result) ==
        DLUMA_STATUS_ACCESS_DENIED);
    strcpy_s(g_dluma_media.banks[0].manifest.route,
        sizeof(g_dluma_media.banks[0].manifest.route), "positional");
    request.fade_in_ms = 1U;
    CHECK(dluma_media_play_positional(&first, &request, &point, &result) ==
        DLUMA_STATUS_INVALID_ARGUMENT);
    request.fade_in_ms = 0U;
    first.map_generation = 6U;
    CHECK(dluma_media_play_positional(&first, &request, &point, &result) ==
        DLUMA_STATUS_STALE_HANDLE);
    first.map_generation = 7U;
    g_frame_active = 0;
    CHECK(dluma_media_play_positional(&first, &request, &point, &result) ==
        DLUMA_STATUS_WRONG_THREAD);
    g_frame_active = 1;
    CHECK(dluma_media_play_positional(&first, &request, &point, &result) ==
        DLUMA_STATUS_OK);
    CHECK(result.token && g_positional_plays == 1U &&
        g_wave_start_position == 500U &&
        g_positional_flags == DLUMA_MEDIA_CUE_FLAG_LOOP &&
        g_wave_position.x == point.x && g_wave_position.y == point.y &&
        g_wave_position.z == point.z);
    stop.cue_token = result.token;
    CHECK(dluma_media_service_invoke(0, &foreign, 6003U, &stop, &stopped) ==
        DLUMA_STATUS_FOREIGN_HANDLE);
    CHECK(dluma_media_service_invoke(0, &first, 6003U, &stop, &stopped) ==
        DLUMA_STATUS_OK);
    CHECK(g_last_stop_fade == 0U && g_last_stopped_wave == g_next_wave);
    return 1;
}

static int test_exact_same_cue_stop(void)
{
    DlumaModOwner first = owner(1U, 1U), second = owner(2U, 1U);
    DlumaModOwner later = owner(1U, 2U);
    DlumaAudioCueStopRequest stop = {0};
    DlumaTokenRequest state = {0};
    DlumaAudioCueStateResult snapshot = {0};
    DlumaBoolResult stopped = {0};
    DlumaMediaToken a_handle, b_handle, c_handle;
    uint64_t first_bank, second_bank, a, b, c;
    reset_fixture();
    first_bank = open_bank(&first);
    second_bank = open_bank(&second);
    a = play_cue(&first, first_bank);
    a_handle = g_next_wave;
    b = play_cue(&first, first_bank);
    b_handle = g_next_wave;
    c = play_cue(&second, second_bank);
    c_handle = g_next_wave;
    CHECK(a && b && c && a != b && b != c && a != c);
    CHECK(a_handle != b_handle && b_handle != c_handle);
    stop.cue_token = a;
    stop.fade_out_ms = 173U;
    CHECK(dluma_media_service_invoke(0, &second, 6003U, &stop, &stopped) ==
        DLUMA_STATUS_FOREIGN_HANDLE);
    CHECK(dluma_media_service_invoke(0, &later, 6003U, &stop, &stopped) ==
        DLUMA_STATUS_FOREIGN_HANDLE);
    CHECK(g_stop_calls == 0U);
    CHECK(dluma_media_service_invoke(0, &first, 6003U, &stop, &stopped) ==
        DLUMA_STATUS_OK && stopped.value);
    CHECK(g_stop_calls == 1U && g_last_stopped_wave == a_handle &&
        g_last_stop_fade == 173U);
    CHECK(dluma_media_service_invoke(0, &first, 6003U, &stop, &stopped) ==
        DLUMA_STATUS_STALE_HANDLE && g_stop_calls == 1U);
    state.token = b;
    CHECK(dluma_media_service_invoke(0, &first, 6006U, &state, &snapshot) ==
        DLUMA_STATUS_OK && snapshot.playing);
    state.token = c;
    CHECK(dluma_media_service_invoke(0, &second, 6006U, &state, &snapshot) ==
        DLUMA_STATUS_OK && snapshot.playing);
    return 1;
}

static int test_completed_one_shot_reclaims_only_own_quota(void)
{
    DlumaModOwner first = owner(1U, 1U), second = owner(2U, 1U);
    DlumaAudioCueStopRequest stop = {0};
    DlumaTokenRequest state = {0};
    DlumaAudioCueStateResult snapshot = {0};
    DlumaBoolResult stopped = {0};
    DlumaMediaToken foreign_handle;
    uint64_t bank, foreign_bank, foreign_token, ended_token, unavailable_token;
    uint64_t stale_token, still_playing_token, replacement;
    unsigned int i, state_checks_before;
    reset_fixture();
    bank = open_bank(&first);
    foreign_bank = open_bank(&second);
    foreign_token = play_cue_with_loop(&second, foreign_bank, 0U);
    foreign_handle = g_next_wave;
    ended_token = play_cue_with_loop(&first, bank, 0U);
    g_ended_wave = g_next_wave;
    stale_token = play_cue_with_loop(&first, bank, 0U);
    g_stale_wave = g_next_wave;
    unavailable_token = play_cue_with_loop(&first, bank, 0U);
    g_unavailable_wave = g_next_wave;
    still_playing_token = play_cue_with_loop(&first, bank, 1U);
    CHECK(foreign_token && ended_token && stale_token &&
        unavailable_token && still_playing_token);
    for (i = 4U; i < DLUMA_MEDIA_MAX_WAVES_PER_OWNER; ++i)
        CHECK(play_cue_with_loop(&first, bank, 0U));
    CHECK(g_wave_state_calls == 0U && g_stop_calls == 0U);
    replacement = play_cue_with_loop(&first, bank, 0U);
    CHECK(replacement && replacement != ended_token && replacement != stale_token);
    CHECK(g_wave_state_calls == DLUMA_MEDIA_MAX_WAVES_PER_OWNER &&
        g_stop_calls == 0U && g_last_stopped_wave != foreign_handle);
    CHECK(play_cue_with_loop(&first, bank, 0U));
    CHECK(!play_cue_with_loop(&first, bank, 0U));
    CHECK(g_stop_calls == 0U);
    state.token = ended_token;
    CHECK(dluma_media_service_invoke(0, &first, 6006U, &state, &snapshot) ==
        DLUMA_STATUS_STALE_HANDLE);
    state.token = stale_token;
    CHECK(dluma_media_service_invoke(0, &first, 6006U, &state, &snapshot) ==
        DLUMA_STATUS_STALE_HANDLE);
    state.token = unavailable_token;
    CHECK(dluma_media_service_invoke(0, &first, 6006U, &state, &snapshot) ==
        DLUMA_STATUS_UNAVAILABLE);
    state.token = still_playing_token;
    CHECK(dluma_media_service_invoke(0, &first, 6006U, &state, &snapshot) ==
        DLUMA_STATUS_OK && snapshot.playing);
    state.token = foreign_token;
    CHECK(dluma_media_service_invoke(0, &second, 6006U, &state, &snapshot) ==
        DLUMA_STATUS_OK && snapshot.playing);
    stop.cue_token = ended_token;
    CHECK(dluma_media_service_invoke(0, &first, 6003U, &stop, &stopped) ==
        DLUMA_STATUS_STALE_HANDLE && g_stop_calls == 0U);
    state_checks_before = g_wave_state_calls;
    CHECK(dluma_media_service_begin_transition(7U, &foreign_handle));
    g_map_generation = 8U;
    /* No new level/manager yet: neither the old nor a new owner's play can
       trigger the quota sweep, and the old tokens stay stale. */
    dluma_media_service_tick(0, 0, 0.0f);
    CHECK(!open_bank(&first));
    CHECK(!play_cue_with_loop(&first, bank, 0U));
    CHECK(g_wave_state_calls == state_checks_before && g_stop_calls == 0U);
    stop.cue_token = replacement;
    CHECK(dluma_media_service_invoke(0, &first, 6003U, &stop, &stopped) ==
        DLUMA_STATUS_STALE_HANDLE && g_stop_calls == 0U);
    return 1;
}

static int test_cue_retry_vetoed_by_transition_during_sweep(void)
{
    DlumaModOwner first = owner(1U, 1U);
    DlumaTokenRequest state = {0};
    DlumaAudioCueStateResult snapshot = {0};
    DlumaMediaToken before;
    uint64_t bank;
    unsigned int i;
    reset_fixture();
    bank = open_bank(&first);
    CHECK(bank);
    state.token = play_cue_with_loop(&first, bank, 0U);
    CHECK(state.token);
    for (i = 1U; i < DLUMA_MEDIA_MAX_WAVES_PER_OWNER; ++i)
        CHECK(play_cue_with_loop(&first, bank, 0U));
    CHECK(!play_cue_with_loop(&first, bank, 0U) &&
        g_wave_state_calls == DLUMA_MEDIA_MAX_WAVES_PER_OWNER);
    g_wave_state_calls = 0U;
    g_state_starts_transition = 1;
    before = g_next_wave;
    CHECK(!play_cue_with_loop(&first, bank, 0U));
    CHECK(g_state_transition_result == 1 && g_dluma_media.transitioning);
    CHECK(g_next_wave == before && g_wave_state_calls == 1U && g_stop_calls == 0U);
    CHECK(dluma_media_service_invoke(0, &first, 6006U, &state, &snapshot) ==
        DLUMA_STATUS_STALE_HANDLE);
    CHECK(dluma_media_service_all_drained());
    return 1;
}

static int test_retired_adapter_cue_does_not_pin_owner(void)
{
    DlumaModOwner first = owner(1U, 5U), second = owner(2U, 5U);
    DlumaTokenRequest state = {0};
    DlumaAudioCueStateResult snapshot = {0};
    uint64_t bank, replacement_bank;
    reset_fixture();
    bank = open_bank(&first);
    CHECK(bank && play_cue_with_loop(&first, bank, 0U));
    g_stale_wave = g_next_wave;
    replacement_bank = open_bank(&second);
    CHECK(replacement_bank);
    state.token = play_cue_with_loop(&second, replacement_bank, 0U);
    CHECK(state.token);
    CHECK(dluma_media_service_revoke_owner(first.owner_id, first.generation));
    CHECK(!g_dluma_media.retained && g_stop_calls == 1U);
    CHECK(dluma_media_service_invoke(0, &second, 6006U, &state, &snapshot) ==
        DLUMA_STATUS_OK && snapshot.playing);
    CHECK(dluma_media_service_revoke_owner(second.owner_id, second.generation));
    CHECK(dluma_media_service_all_drained());
    return 1;
}

static int test_music_contention_and_revoke(void)
{
    DlumaModOwner first = owner(1U, 3U), second = owner(2U, 1U);
    DlumaAudioMusicAcquireRequest request;
    DlumaTokenResult result;
    DlumaTokenRequest state_request;
    DlumaAudioMusicStateResult state_result;
    DlumaAudioFilterRequest filter;
    DlumaBoolResult bool_result;
    uint64_t token;
    reset_fixture(); memset(&request, 0, sizeof(request)); request.fade_out_ms = 1500U;
    memset(&result, 0, sizeof(result));
    CHECK(dluma_media_service_invoke(0, &first, 6010U, &request, &result) == DLUMA_STATUS_OK);
    token = result.token; CHECK(token != 0U);
    g_music_maintain_calls = 0U;
    dluma_media_service_tick(0, 0, 0.0f);
    CHECK(g_music_maintain_calls == 1U);
    CHECK(dluma_media_service_invoke(0, &second, 6010U, &request, &result) == DLUMA_STATUS_LIMIT_EXCEEDED);
    memset(&state_request, 0, sizeof(state_request)); state_request.token = token;
    CHECK(dluma_media_service_invoke(0, &first, 6011U, &state_request, &state_result) == DLUMA_STATUS_OK);
    CHECK(state_result.phase == DLUMA_MEDIA_MUSIC_OWNED);
    memset(&filter, 0, sizeof(filter)); filter.token = token; filter.wet_mix = 1.0f; filter.cutoff_hz = 20.0f;
    CHECK(dluma_media_service_invoke(0, &first, 6012U, &filter, &bool_result) == DLUMA_STATUS_UNAVAILABLE);
    CHECK(dluma_media_service_revoke_owner(first.owner_id, first.generation));
    dluma_media_service_tick(0, 0, 0.0f);
    CHECK(g_music_maintain_calls == 1U);
    CHECK(g_music_release_calls == 1U);
    CHECK(dluma_media_service_invoke(0, &first, 6011U, &state_request, &state_result) == DLUMA_STATUS_STALE_HANDLE);
    return 1;
}

static int test_generation_wildcard_and_failed_drain(void)
{
    DlumaModOwner first = owner(9U, 8U);
    uint64_t bank, wave;
    reset_fixture(); bank = open_bank(&first); wave = play_cue(&first, bank);
    CHECK(bank && wave); g_stop_result = DLUMA_MEDIA_RESULT_UNAVAILABLE;
    CHECK(!dluma_media_service_revoke_owner(first.owner_id, 0U));
    CHECK(!dluma_media_service_all_drained());
    g_force_cleanup = 0;
    CHECK(!dluma_media_service_quiesce_all());
    CHECK(!dluma_media_service_all_drained());
    reset_fixture(); CHECK(dluma_media_service_all_drained());
    return 1;
}

static int test_cached_bank_revalidation(void)
{
    DlumaModOwner first = owner(1U, 1U);
    DlumaAudioBankOpenRequest request;
    DlumaTokenResult result;
    DlumaAudioCueRequest duration_request;
    DlumaU64Result duration_result;
    uint64_t bank;
    unsigned int index, active = 0U;
    reset_fixture();
    bank = open_bank(&first);
    CHECK(bank && g_bank_open_calls == 1U);
    memset(&request, 0, sizeof(request));
    memset(&result, 0, sizeof(result));
    request.companion_token = 77U;
    request.bank_id = view("media");
    g_bank_open_result = DLUMA_MEDIA_RESULT_UNAVAILABLE;
    CHECK(dluma_media_service_invoke(&g_host_context, &first, 6004U,
        &request, &result) == DLUMA_STATUS_UNAVAILABLE);
    CHECK(result.token == 0U && g_bank_open_calls == 2U);
    g_bank_open_result = DLUMA_MEDIA_RESULT_SUCCESS;
    g_bank_adapter_token = 101U;
    CHECK(dluma_media_service_invoke(&g_host_context, &first, 6004U,
        &request, &result) == DLUMA_STATUS_OK);
    CHECK(result.token == bank && g_bank_open_calls == 3U);
    for (index = 0; index < DLUMA_MEDIA_MAX_BANKS; ++index)
        if (g_dluma_media.banks[index].active) ++active;
    CHECK(active == 1U);
    memset(&duration_request, 0, sizeof(duration_request));
    memset(&duration_result, 0, sizeof(duration_result));
    duration_request.bank_token = bank;
    duration_request.cue = view("Main");
    CHECK(dluma_media_service_invoke(0, &first, 6005U, &duration_request,
        &duration_result) == DLUMA_STATUS_OK);
    CHECK(duration_result.value == 1000U);
    return 1;
}

static int test_transition_drain_and_retry(void)
{
    DlumaModOwner first = owner(4U, 1U);
    DlumaAudioMusicAcquireRequest acquire;
    DlumaAudioCueStopRequest stop;
    DlumaBoolResult stopped;
    DlumaTokenResult result;
    uint64_t bank, wave;
    int outgoing_level, next_level;
    reset_fixture();
    sensor_owner = 1;
    g_dluma_media.token_generation = 1234;
    g_dluma_media.waves[0].active = 1;
    dluma_media_service_start();
    CHECK(g_dluma_media.token_generation == 1234 && g_dluma_media.waves[0].active);
    { int before = g_cleanup_calls;
      CHECK(!dluma_media_service_quiesce_all());
      CHECK(g_cleanup_calls == before);
    }
    sensor_owner = 0;
    CHECK(dluma_media_service_quiesce_all());
    reset_fixture();
    sensor_owner = 1;
    { int before = g_cleanup_calls;
      CHECK(!dluma_media_service_begin_transition(7U, &outgoing_level));
      CHECK(g_cleanup_calls == before);
      CHECK(!dluma_media_service_all_drained());
      CHECK(!open_bank(&first));
    }
    sensor_owner = 0;
    CHECK(dluma_media_service_begin_transition(7U, &outgoing_level));
    CHECK(dluma_media_service_all_drained());
    reset_fixture();
    g_reenter_level = 0; g_reenter_cleanup = 1; g_reenter_result = -1;
    CHECK(!dluma_media_service_begin_transition(7U, &g_reenter_level));
    CHECK(g_reenter_result == 0 && !sensor_owner && !dluma_media_service_all_drained());
    CHECK(dluma_media_service_begin_transition(7U, &g_reenter_level));
    CHECK(dluma_media_service_all_drained());
    reset_fixture();
    bank = open_bank(&first);
    wave = play_cue(&first, bank);
    CHECK(bank && wave);
    memset(&acquire, 0, sizeof(acquire));
    memset(&result, 0, sizeof(result));
    CHECK(dluma_media_service_invoke(0, &first, 6010U, &acquire, &result) == DLUMA_STATUS_OK);
    g_force_cleanup = 0;
    CHECK(!dluma_media_service_begin_transition(7U, &outgoing_level));
    CHECK(g_dluma_media.music.active && g_dluma_media.banks[0].active &&
          g_dluma_media.waves[0].active);
    CHECK(dluma_media_service_invoke(0, &first, 6010U, &acquire, &result) == DLUMA_STATUS_UNAVAILABLE);
    CHECK(!open_bank(&first));
    dluma_media_service_frontend_ready();
    CHECK(g_dluma_media.transitioning);
    g_force_cleanup = 1;
    CHECK(dluma_media_service_begin_transition(7U, &outgoing_level));
    CHECK(!g_dluma_media.retained && !g_dluma_media.music.active &&
          !g_dluma_media.banks[0].active && !g_dluma_media.waves[0].active);
    memset(&stop, 0, sizeof(stop));
    memset(&stopped, 0, sizeof(stopped));
    stop.cue_token = wave;
    CHECK(dluma_media_service_invoke(0, &first, 6003U, &stop, &stopped) == DLUMA_STATUS_STALE_HANDLE);
    CHECK(!open_bank(&first));
    g_map_generation = 8U;
    g_session_level = &outgoing_level;
    dluma_media_service_tick(0, 0, 0.0f);
    CHECK(g_dluma_media.transitioning && !open_bank(&first));
    g_session_level = &next_level;
    dluma_media_service_tick(0, 0, 0.0f);
    CHECK(!g_dluma_media.transitioning);
    CHECK(open_bank(&first));
    CHECK(dluma_media_service_begin_transition(8U, &next_level));
    CHECK(!open_bank(&first));
    dluma_media_service_frontend_ready();
    CHECK(open_bank(&first));
    return 1;
}

static int test_sequence_end_to_end(void)
{
    DlumaModOwner first = owner(1U, 1U);
    DlumaModOwner other = owner(2U, 1U);
    DlumaMusicDefineTrackRequest track = {0};
    DlumaMusicSequenceCommandRequest command = {0};
    DlumaMusicOneShotRequest cue = {0};
    DlumaMusicSequenceStateResult state = {0};
    DlumaBoolResult result = {0};
    uint64_t bank;
    reset_fixture();
    bank = open_bank(&first);
    CHECK(bank);
    track.preset = view("Battle");
    track.bank_token = bank;
    track.cue = view("Missing");
    track.phase = DLUMA_MUSIC_MAIN;
    track.repeats = -1;
    track.gain = 1.0f;
    CHECK(dluma_media_service_invoke(0, &first, 6014U, &track, &result) ==
        DLUMA_STATUS_NOT_FOUND);
    track.cue = view("Main");
    CHECK(dluma_media_service_invoke(0, &other, 6014U, &track, &result) ==
        DLUMA_STATUS_FOREIGN_HANDLE);
    CHECK(dluma_media_service_invoke(0, &first, 6014U, &track, &result) == DLUMA_STATUS_OK);
    command.command = 2;
    command.preset = track.preset;
    CHECK(dluma_media_service_invoke(0, &first, 6015U, &command, &result) == DLUMA_STATUS_OK);
    CHECK(dluma_media_service_invoke(0, &other, 6015U, &command, &result) ==
        DLUMA_STATUS_LIMIT_EXCEEDED);
    dluma_media_service_tick(0, 0, 0.0f);
    CHECK(dluma_media_service_invoke(0, &first, 6016U, 0, &state) == DLUMA_STATUS_OK);
    CHECK(state.phase == DLUMA_MUSIC_MAIN && state.playback == DLUMA_MUSIC_PLAYING);
    cue.bank_token = bank;
    cue.cue = track.cue;
    cue.timeout_ms = 10000;
    cue.gain = 1.0f;
    CHECK(dluma_media_service_invoke(0, &first, 6017U, &cue, &result) == DLUMA_STATUS_OK);
    dluma_media_service_tick(0, 0, 0.0f);
    g_wave_playing = 0;
    dluma_media_service_tick(0, 0, 0.0f);
    g_wave_playing = 1;
    CHECK(g_wave_start_position == 250);
    CHECK(dluma_media_service_invoke(0, &first, 6016U, 0, &state) == DLUMA_STATUS_OK);
    CHECK(state.phase == DLUMA_MUSIC_MAIN && state.resumed_by_seek);
    CHECK(dluma_media_service_revoke_owner(first.owner_id, first.generation));
    CHECK(g_music_release_calls == 1 && dluma_media_service_all_drained());
    CHECK(!dluma_media_service_archive_in_use(&g_archive));
    return 1;
}

int main(void)
{
    unsigned int passed = 0U;
    if (!test_vehicle_and_capabilities()) return 1;
    ++passed; puts("[PASS] generic vehicle state and capability gates");
    if (!test_cue_lifecycle_and_ownership()) return 1;
    ++passed; puts("[PASS] cue lifecycle, bounds, filters, and owner tokens");
    if (!test_positional_companion_cue()) return 1;
    ++passed; puts("[PASS] positional companion routing, ownership, seek and hard stop");
    if (!test_music_contention_and_revoke()) return 1;
    ++passed; puts("[PASS] exclusive music contention and owner revocation");
    if (!test_generation_wildcard_and_failed_drain()) return 1;
    ++passed; puts("[PASS] wildcard revocation and retained failed drain");
    if (!test_cached_bank_revalidation()) return 1;
    ++passed; puts("[PASS] cached bank revalidation and retry");
    if (!test_transition_drain_and_retry()) return 1;
    ++passed; puts("[PASS] transition drain, gate, and retry");
    if (!test_sequence_end_to_end()) return 1;
    ++passed; puts("[PASS] music sequence API, contention, interruption, and owner drain");
    if (!test_exact_same_cue_stop()) return 1;
    ++passed; puts("[PASS] exact same-cue stop within and across owners, with no foreign stop");
    if (!test_completed_one_shot_reclaims_only_own_quota()) return 1;
    ++passed; puts("[PASS] finished one-shots release own quota, unknown/live remain, stale/no-map blocked");
    if (!test_cue_retry_vetoed_by_transition_during_sweep()) return 1;
    ++passed; puts("[PASS] transition during quota sweep vetoes play and retires old tokens");
    if (!test_retired_adapter_cue_does_not_pin_owner()) return 1;
    ++passed; puts("[PASS] adapter-stale cue does not pin owner retirement or affect another owner");
    printf("media service fake cases passed: %u\n", passed);
    return 0;
}
