#include "dlw_media_service.h"
#include "dlw_music_sequence.h"
#include "dlw_music_sensor.h"
#include "dlw_music_scr_native.h"

#include "../dlw_player_media_adapter.h"
#include "../dlw_lua_project_exit.h"

#include <string.h>

#define DLUMA_MEDIA_MAX_BANKS 16U
#define DLUMA_MEDIA_MAX_WAVES 128U
#define DLUMA_MEDIA_MAX_WAVES_PER_OWNER 16U
#define DLUMA_MEDIA_MAX_POSITION_MS 86400000ULL
#define DLUMA_MEDIA_MAX_CAPABILITY_REGISTRIES 256U
#define DLUMA_MEDIA_TOKEN_BANK 4U
#define DLUMA_MEDIA_TOKEN_WAVE 5U
#define DLUMA_MEDIA_TOKEN_MUSIC 6U
#define DLUMA_MEDIA_MAX_PRESETS 16U
#define DLUMA_MEDIA_ONE_SHOT_ASSET (DLUMA_MEDIA_MAX_PRESETS * 3U + 1U)

typedef struct DlumaMediaBankSlot {
    uint64_t owner_id;
    uint32_t owner_generation;
    uint32_t generation;
    DlumaCompanionArchive* archive;
    DlumaCompanionArchiveAudioManifest manifest;
    DlumaMediaToken adapter_token;
    unsigned char active;
    unsigned char reserved[7];
} DlumaMediaBankSlot;

typedef struct DlumaMediaWaveOwnerSlot {
    uint64_t owner_id;
    uint32_t owner_generation;
    uint32_t generation;
    DlumaMediaToken adapter_token;
    unsigned char active;
    unsigned char reserved[7];
} DlumaMediaWaveOwnerSlot;

typedef struct DlumaMediaMusicOwner {
    uint64_t owner_id;
    uint32_t owner_generation;
    uint32_t generation;
    DlumaMediaToken adapter_token;
    unsigned char active;
    unsigned char reserved[7];
} DlumaMediaMusicOwner;

typedef struct DlumaMediaMusicAsset {
    uint64_t bank;
    char cue[DLUMA_COMPANION_ARCHIVE_MAX_CUE_NAME];
} DlumaMediaMusicAsset;

typedef struct DlumaMediaMusicPreset {
    uint64_t owner;
    uint32_t generation;
    char name[64];
    DlumaMusicTrack tracks[3];
    DlumaMediaMusicAsset assets[3];
} DlumaMediaMusicPreset;

typedef struct DlumaMediaRegistry {
    DlumaMediaBankSlot banks[DLUMA_MEDIA_MAX_BANKS];
    DlumaMediaWaveOwnerSlot waves[DLUMA_MEDIA_MAX_WAVES];
    DlumaMediaMusicOwner music;
    DlumaMediaMusicPreset presets[DLUMA_MEDIA_MAX_PRESETS];
    DlumaMusicSequence sequence;
    DlumaMediaMusicAsset one_shot;
    uint64_t sequence_owner;
    uint32_t sequence_generation;
    uint32_t sequence_preset;
    uint32_t random_state;
    DlumaCapabilityRegistry* capability_registries[
        DLUMA_MEDIA_MAX_CAPABILITY_REGISTRIES];
    uint32_t capability_registry_count;
    volatile LONG token_generation;
    volatile LONG stopping;
    volatile LONG transitioning;
    volatile LONG transition_refusals;
    unsigned int transition_map_generation;
    void* transition_outgoing_level;
    unsigned char transition_cleanup_failed;
    unsigned char initialized;
    unsigned char retained;
    unsigned char reserved[2];
} DlumaMediaRegistry;

static DlumaMediaRegistry g_dluma_media;

static uint32_t dluma_media_next_generation(void)
{
    uint32_t value = (uint32_t)dluma_atomic_increment(
        &g_dluma_media.token_generation) & 0x00FFFFFFU;
    if (!value)
        value = (uint32_t)dluma_atomic_increment(
            &g_dluma_media.token_generation) & 0x00FFFFFFU;
    return value;
}

static uint64_t dluma_media_token(
    uint32_t kind,
    uint32_t generation,
    uint32_t index)
{
    return ((uint64_t)(kind & 0xFFU) << 56U) |
        ((uint64_t)(generation & 0x00FFFFFFU) << 32U) |
        ((uint64_t)index + 1U);
}

static int dluma_media_decode_token(
    uint64_t token,
    uint32_t kind,
    uint32_t capacity,
    uint32_t* index,
    uint32_t* generation)
{
    uint32_t low = (uint32_t)(token & 0xFFFFFFFFULL);
    if (!index || !generation ||
        (uint32_t)(token >> 56U) != kind || !low ||
        low > capacity)
        return 0;
    *generation = (uint32_t)(
        (token >> 32U) & 0x00FFFFFFULL);
    *index = low - 1U;
    return *generation != 0U;
}

static int dluma_media_copy_view(
    char* output,
    uint32_t capacity,
    DlumaStringView value)
{
    uint64_t index;
    if (!output || !capacity || value.size >= capacity ||
        (!value.data && value.size))
        return 0;
    for (index = 0; index < value.size; ++index)
        if (!value.data[index]) return 0;
    if (value.size)
        memcpy(output, value.data, (size_t)value.size);
    output[value.size] = 0;
    return 1;
}

static DlumaStatus dluma_media_status(int result)
{
    switch (result) {
    case DLUMA_MEDIA_RESULT_SUCCESS:
        return DLUMA_STATUS_OK;
    case DLUMA_MEDIA_RESULT_INVALID:
        return DLUMA_STATUS_INVALID_ARGUMENT;
    case DLUMA_MEDIA_RESULT_WRONG_THREAD:
        return DLUMA_STATUS_WRONG_THREAD;
    case DLUMA_MEDIA_RESULT_BUSY:
        return DLUMA_STATUS_LIMIT_EXCEEDED;
    case DLUMA_MEDIA_RESULT_BUFFER_TOO_SMALL:
        return DLUMA_STATUS_INSUFFICIENT_BUFFER;
    case DLUMA_MEDIA_RESULT_STALE:
        return DLUMA_STATUS_STALE_HANDLE;
    case DLUMA_MEDIA_RESULT_UNAVAILABLE:
    default:
        return DLUMA_STATUS_UNAVAILABLE;
    }
}

static DlumaStatus dluma_media_write_string(
    DlumaStringBuffer* output,
    const char* value)
{
    size_t length;
    if (!output || !value) return DLUMA_STATUS_INVALID_ARGUMENT;
    length = strlen(value);
    output->required = (uint64_t)length + 1U;
    if (!output->data || output->capacity < output->required)
        return DLUMA_STATUS_INSUFFICIENT_BUFFER;
    memcpy(output->data, value, length + 1U);
    return DLUMA_STATUS_OK;
}

static DlumaStatus dluma_media_vehicle_state(
    DlumaVehicleStateResult* result)
{
    DlumaVehicleAdapterState state;
    DlumaStatus status;
    int adapter_result;
    if (!result) return DLUMA_STATUS_INVALID_ARGUMENT;
    memset(&state, 0, sizeof(state));
    state.size = (unsigned int)sizeof(state);
    state.version = DLUMA_MEDIA_STRUCT_VERSION;
    adapter_result = dluma_player_media_adapter_get_vehicle_state(&state);
    status = dluma_media_status(adapter_result);
    if (status != DLUMA_STATUS_OK) return status;
    if (!state.available) return DLUMA_STATUS_UNAVAILABLE;
    result->player_present = state.local_player_present;
    result->vehicle_present = state.vehicle_present;
    result->is_local_driver = state.is_local_driver;
    result->linear_velocity.x = state.velocity_x;
    result->linear_velocity.y = state.velocity_y;
    result->linear_velocity.z = state.velocity_z;
    result->speed_mps = state.speed_mps;
    result->speed_mph = state.speed_mph;
    result->level_epoch = state.level_epoch;
    status = dluma_media_write_string(
        &result->vehicle_type,
        state.vehicle_present
            ? (state.is_buggy ? "buggy" : "vehicle")
            : "none");
    if (status != DLUMA_STATUS_OK) return status;
    return dluma_media_write_string(
        &result->class_name,
        state.vehicle_present
            ? (state.is_buggy ? "Buggy" : "Vehicle")
            : "");
}

static DlumaStatus dluma_media_resolve_bank(
    DlumaModOwner* owner,
    uint64_t token,
    DlumaMediaBankSlot** slot_out,
    uint32_t* index_out)
{
    uint32_t index;
    uint32_t generation;
    DlumaMediaBankSlot* slot;
    if (slot_out) *slot_out = 0;
    if (!owner || !slot_out ||
        !dluma_media_decode_token(
            token, DLUMA_MEDIA_TOKEN_BANK,
            DLUMA_MEDIA_MAX_BANKS, &index, &generation))
        return DLUMA_STATUS_STALE_HANDLE;
    slot = &g_dluma_media.banks[index];
    if (!slot->active || slot->generation != generation)
        return DLUMA_STATUS_STALE_HANDLE;
    if (slot->owner_id != owner->owner_id ||
        slot->owner_generation != owner->generation)
        return DLUMA_STATUS_FOREIGN_HANDLE;
    *slot_out = slot;
    if (index_out) *index_out = index;
    return DLUMA_STATUS_OK;
}

static DlumaStatus dluma_media_resolve_wave(
    DlumaModOwner* owner,
    uint64_t token,
    DlumaMediaWaveOwnerSlot** slot_out,
    uint32_t* index_out)
{
    uint32_t index;
    uint32_t generation;
    DlumaMediaWaveOwnerSlot* slot;
    if (slot_out) *slot_out = 0;
    if (!owner || !slot_out ||
        !dluma_media_decode_token(
            token, DLUMA_MEDIA_TOKEN_WAVE,
            DLUMA_MEDIA_MAX_WAVES, &index, &generation))
        return DLUMA_STATUS_STALE_HANDLE;
    slot = &g_dluma_media.waves[index];
    if (!slot->active || slot->generation != generation)
        return DLUMA_STATUS_STALE_HANDLE;
    if (slot->owner_id != owner->owner_id ||
        slot->owner_generation != owner->generation)
        return DLUMA_STATUS_FOREIGN_HANDLE;
    *slot_out = slot;
    if (index_out) *index_out = index;
    return DLUMA_STATUS_OK;
}

static DlumaStatus dluma_media_resolve_music(
    DlumaModOwner* owner,
    uint64_t token,
    DlumaMediaMusicOwner** slot_out)
{
    uint32_t index;
    uint32_t generation;
    DlumaMediaMusicOwner* slot = &g_dluma_media.music;
    if (slot_out) *slot_out = 0;
    if (!owner || !slot_out ||
        !dluma_media_decode_token(
            token, DLUMA_MEDIA_TOKEN_MUSIC, 1U,
            &index, &generation))
        return DLUMA_STATUS_STALE_HANDLE;
    if (!slot->active || slot->generation != generation)
        return DLUMA_STATUS_STALE_HANDLE;
    if (slot->owner_id != owner->owner_id ||
        slot->owner_generation != owner->generation)
        return DLUMA_STATUS_FOREIGN_HANDLE;
    *slot_out = slot;
    return DLUMA_STATUS_OK;
}

static const DlumaCompanionArchiveEntry* dluma_media_bank_entry(
    const DlumaCompanionArchive* archive,
    const char* path)
{
    unsigned int index;
    if (!archive || !path) return 0;
    for (index = 0; index < archive->entry_count; ++index)
        if (archive->entries[index].is_csb &&
            dluma_stricmp(
                archive->entries[index].virtual_path,
                path) == 0)
            return &archive->entries[index];
    return 0;
}

static DlumaStatus dluma_media_bank_open(
    DlumaGameHostContext* host_context,
    DlumaModOwner* owner,
    const DlumaAudioBankOpenRequest* request,
    DlumaTokenResult* result)
{
    DlumaCompanionArchive* archive = 0;
    const DlumaCompanionArchiveAudioManifest* manifest;
    const DlumaCompanionArchiveEntry* entry;
    char bank_id[DLUMA_COMPANION_ARCHIVE_MAX_ID];
    DlumaMediaToken adapter_token = 0;
    DlumaStatus status;
    unsigned int index;
    int adapter_result;
    if (!host_context || !owner || !request || !result ||
        !dluma_media_copy_view(
            bank_id, DLUMA_ARRAY_COUNT(bank_id),
            request->bank_id))
        return DLUMA_STATUS_INVALID_ARGUMENT;
    status = dluma_game_host_context_resolve_companion(
        host_context, request->companion_token, &archive);
    if (status != DLUMA_STATUS_OK) return status;
    manifest = dluma_companion_archive_find_bank(archive, bank_id);
    if (!manifest) return DLUMA_STATUS_NOT_FOUND;
    entry = dluma_media_bank_entry(archive, manifest->bank_path);
    if (!entry) return DLUMA_STATUS_NOT_FOUND;
    for (index = 0; index < DLUMA_MEDIA_MAX_BANKS; ++index) {
        DlumaMediaBankSlot* existing = &g_dluma_media.banks[index];
        if (existing->active &&
            existing->owner_id == owner->owner_id &&
            existing->owner_generation == owner->generation &&
            existing->archive == archive &&
            dluma_stricmp(
                existing->manifest.bank_identifier,
                bank_id) == 0) {
            adapter_result = dluma_player_media_adapter_open_bank(
                archive, entry, &adapter_token);
            status = dluma_media_status(adapter_result);
            if (status != DLUMA_STATUS_OK) return status;
            existing->adapter_token = adapter_token;
            result->token = dluma_media_token(
                DLUMA_MEDIA_TOKEN_BANK,
                existing->generation, index);
            return DLUMA_STATUS_OK;
        }
    }
    for (index = 0; index < DLUMA_MEDIA_MAX_BANKS; ++index)
        if (!g_dluma_media.banks[index].active) break;
    if (index == DLUMA_MEDIA_MAX_BANKS)
        return DLUMA_STATUS_LIMIT_EXCEEDED;
    adapter_result = dluma_player_media_adapter_open_bank(
        archive, entry, &adapter_token);
    status = dluma_media_status(adapter_result);
    if (status != DLUMA_STATUS_OK) return status;
    memset(&g_dluma_media.banks[index], 0,
           sizeof(g_dluma_media.banks[index]));
    g_dluma_media.banks[index].owner_id = owner->owner_id;
    g_dluma_media.banks[index].owner_generation = owner->generation;
    g_dluma_media.banks[index].generation = dluma_media_next_generation();
    g_dluma_media.banks[index].archive = archive;
    g_dluma_media.banks[index].manifest = *manifest;
    g_dluma_media.banks[index].adapter_token = adapter_token;
    g_dluma_media.banks[index].active = 1U;
    result->token = dluma_media_token(
        DLUMA_MEDIA_TOKEN_BANK,
        g_dluma_media.banks[index].generation, index);
    return DLUMA_STATUS_OK;
}

static DlumaStatus dluma_media_cue_duration(
    DlumaModOwner* owner,
    const DlumaAudioCueRequest* request,
    DlumaU64Result* result)
{
    DlumaMediaBankSlot* bank;
    char cue[DLUMA_COMPANION_ARCHIVE_MAX_CUE_NAME];
    DWORD declared_duration = 0;
    DlumaMediaToken probed_duration = 0;
    DlumaStatus status;
    int adapter_result;
    if (!request || !result ||
        !dluma_media_copy_view(
            cue, DLUMA_ARRAY_COUNT(cue), request->cue))
        return DLUMA_STATUS_INVALID_ARGUMENT;
    status = dluma_media_resolve_bank(
        owner, request->bank_token, &bank, 0);
    if (status != DLUMA_STATUS_OK) return status;
    if (!dluma_companion_archive_manifest_has_cue(
            bank->archive, bank->manifest.bank_identifier,
            cue, &declared_duration))
        return DLUMA_STATUS_NOT_FOUND;
    adapter_result = dluma_player_media_adapter_probe_duration(
        bank->adapter_token, cue, &probed_duration);
    status = dluma_media_status(adapter_result);
    if (status != DLUMA_STATUS_OK) return status;
    if (probed_duration != declared_duration)
        return DLUMA_STATUS_CHANGED_SINCE_APPROVAL;
    result->value = probed_duration;
    return DLUMA_STATUS_OK;
}

static uint32_t dluma_media_owner_wave_count(
    const DlumaModOwner* owner)
{
    uint32_t count = 0;
    uint32_t index;
    for (index = 0; index < DLUMA_MEDIA_MAX_WAVES; ++index)
        if (g_dluma_media.waves[index].active &&
            g_dluma_media.waves[index].owner_id == owner->owner_id &&
            g_dluma_media.waves[index].owner_generation == owner->generation)
            ++count;
    return count;
}

static void dluma_media_reclaim_finished_owner_cues(const DlumaModOwner* owner)
{
    const uint64_t owner_id = owner->owner_id;
    const uint32_t owner_generation = owner->generation;
    uint32_t index;
    /* Only on quota pressure. Poll this caller's exact handles, never cue
       names, never issue native stop, and never infer completion on failure. */
    for (index = 0; index < DLUMA_MEDIA_MAX_WAVES; ++index) {
        DlumaMediaWaveOwnerSlot* wave = &g_dluma_media.waves[index];
        DlumaMediaCueState state = {0};
        DlumaMediaToken token;
        uint32_t generation;
        int status;
        if (g_dluma_media.transitioning || g_dluma_media.stopping ||
            dluma_atomic_compare_exchange(&g_dluma_media.transition_refusals, 0, 0))
            break;
        if (!wave->active || wave->owner_id != owner_id ||
            wave->owner_generation != owner_generation)
            continue;
        generation = wave->generation;
        token = wave->adapter_token;
        state.size = (unsigned int)sizeof(state);
        state.version = DLUMA_MEDIA_STRUCT_VERSION;
        status = dluma_player_media_adapter_wave_state(token, &state);
        if ((status == DLUMA_MEDIA_RESULT_STALE ||
             (status == DLUMA_MEDIA_RESULT_SUCCESS && !state.playing)) &&
            wave->active && wave->generation == generation &&
            wave->adapter_token == token)
            memset(wave, 0, sizeof(*wave));
    }
}

static DlumaStatus dluma_media_cue_play_internal(
    DlumaModOwner* owner,
    const DlumaAudioCuePlayRequest* request,
    const DlumaVec3* point,
    DlumaTokenResult* result)
{
    DlumaMediaBankSlot* bank;
    DlumaMediaCuePlayRequest adapter_request;
    DlumaMediaToken adapter_token = 0;
    char cue[DLUMA_COMPANION_ARCHIVE_MAX_CUE_NAME];
    DWORD duration = 0;
    DlumaStatus status;
    uint32_t index;
    int adapter_result;
    if (!request || !result ||
        !dluma_media_copy_view(
            cue, DLUMA_ARRAY_COUNT(cue), request->cue) ||
        request->start_ms > DLUMA_MEDIA_MAX_POSITION_MS ||
        request->initial_gain != request->initial_gain ||
        request->initial_gain < 0.0f ||
        request->initial_gain > 4.0f ||
        request->fade_in_ms > 60000U ||
        request->fade_out_ms > 60000U)
        return DLUMA_STATUS_INVALID_ARGUMENT;
    status = dluma_media_resolve_bank(
        owner, request->bank_token, &bank, 0);
    if (status != DLUMA_STATUS_OK) return status;
    if ((point != 0) != (dluma_stricmp(bank->manifest.route, "positional") == 0))
        return DLUMA_STATUS_ACCESS_DENIED;
    if (!dluma_companion_archive_manifest_has_cue(
            bank->archive, bank->manifest.bank_identifier,
            cue, &duration))
        return DLUMA_STATUS_NOT_FOUND;
    if (request->start_ms > duration)
        return DLUMA_STATUS_INVALID_ARGUMENT;
    if (dluma_media_owner_wave_count(owner) >= DLUMA_MEDIA_MAX_WAVES_PER_OWNER) {
        dluma_media_reclaim_finished_owner_cues(owner);
        if (g_dluma_media.transitioning || g_dluma_media.stopping ||
            dluma_atomic_compare_exchange(&g_dluma_media.transition_refusals, 0, 0))
            return DLUMA_STATUS_UNAVAILABLE;
        /* A native read must not leave a pre-transition bank borrowed. */
        status = dluma_media_resolve_bank(owner, request->bank_token, &bank, 0);
        if (status != DLUMA_STATUS_OK) return status;
        if (dluma_media_owner_wave_count(owner) >= DLUMA_MEDIA_MAX_WAVES_PER_OWNER)
            return DLUMA_STATUS_LIMIT_EXCEEDED;
    }
    for (index = 0; index < DLUMA_MEDIA_MAX_WAVES; ++index)
        if (!g_dluma_media.waves[index].active) break;
    if (index == DLUMA_MEDIA_MAX_WAVES)
        return DLUMA_STATUS_LIMIT_EXCEEDED;
    memset(&adapter_request, 0, sizeof(adapter_request));
    adapter_request.size = (unsigned int)sizeof(adapter_request);
    adapter_request.version = DLUMA_MEDIA_STRUCT_VERSION;
    adapter_request.start_ms = request->start_ms;
    adapter_request.initial_gain = request->initial_gain;
    adapter_request.route = point
        ? DLUMA_MEDIA_ROUTE_POSITIONAL : DLUMA_MEDIA_ROUTE_MUSIC;
    adapter_request.flags = request->loop
        ? DLUMA_MEDIA_CUE_FLAG_LOOP : 0U;
    adapter_request.fade_in_ms = request->fade_in_ms;
    adapter_request.fade_out_ms = request->fade_out_ms;
    adapter_result = point
        ? dluma_player_media_adapter_play_positional(
              bank->adapter_token, cue, &adapter_request, point, &adapter_token)
        : dluma_player_media_adapter_play(
              bank->adapter_token, cue, &adapter_request, &adapter_token);
    status = dluma_media_status(adapter_result);
    if (status != DLUMA_STATUS_OK) return status;
    memset(&g_dluma_media.waves[index], 0,
           sizeof(g_dluma_media.waves[index]));
    g_dluma_media.waves[index].owner_id = owner->owner_id;
    g_dluma_media.waves[index].owner_generation = owner->generation;
    g_dluma_media.waves[index].generation = dluma_media_next_generation();
    g_dluma_media.waves[index].adapter_token = adapter_token;
    g_dluma_media.waves[index].active = 1U;
    result->token = dluma_media_token(
        DLUMA_MEDIA_TOKEN_WAVE,
        g_dluma_media.waves[index].generation, index);
    return DLUMA_STATUS_OK;
}

static DlumaStatus dluma_media_cue_play(
    DlumaModOwner* owner, const DlumaAudioCuePlayRequest* request,
    DlumaTokenResult* result)
{
    return dluma_media_cue_play_internal(owner, request, 0, result);
}

DlumaStatus dluma_media_play_positional(
    DlumaModOwner* owner, const DlumaAudioCuePlayRequest* request,
    const DlumaVec3* point, DlumaTokenResult* result)
{
    DlumaStatus status;
    DlumaVec3 position;
    if (!owner || !request || !point || !result ||
        !dluma_is_readable(request, sizeof(*request)) ||
        !dluma_is_readable(point, sizeof(*point)) ||
        !dluma_is_readable(result, sizeof(*result)) ||
        request->struct_size < sizeof(*request) || request->struct_version != 1U ||
        result->struct_size < sizeof(*result) || result->struct_version != 1U ||
        request->fade_in_ms || request->fade_out_ms || request->loop > 1U)
        return DLUMA_STATUS_INVALID_ARGUMENT;
    position = *point;
    if (!(position.x >= -1000000.0f && position.x <= 1000000.0f &&
          position.y >= -1000000.0f && position.y <= 1000000.0f &&
          position.z >= -1000000.0f && position.z <= 1000000.0f))
        return DLUMA_STATUS_INVALID_ARGUMENT;
    status = dluma_mod_owner_require(
        owner, 7U, DLUMA_ACCESS_AUDIO_PLAY, 1U, GetCurrentThreadId());
    if (status != DLUMA_STATUS_OK) return status;
    if (!dluma_engine_game_frame_dispatch_active_on_current_thread(&g_dluma.engine))
        return DLUMA_STATUS_WRONG_THREAD;
    if (!g_dluma_media.initialized || g_dluma_media.stopping ||
        g_dluma_media.transitioning ||
        dluma_atomic_compare_exchange(&g_dluma_media.transition_refusals, 0, 0))
        return DLUMA_STATUS_UNAVAILABLE;
    if (!owner->map_generation || owner->map_generation !=
            dluma_lua_runtime_current_map_generation())
        return DLUMA_STATUS_STALE_HANDLE;
    return dluma_media_cue_play_internal(owner, request, &position, result);
}

static DlumaStatus dluma_media_cue_state(
    DlumaModOwner* owner,
    uint64_t token,
    DlumaAudioCueStateResult* result)
{
    DlumaMediaWaveOwnerSlot* wave;
    DlumaMediaCueState state;
    DlumaStatus status = dluma_media_resolve_wave(
        owner, token, &wave, 0);
    int adapter_result;
    if (status != DLUMA_STATUS_OK) return status;
    memset(&state, 0, sizeof(state));
    state.size = (unsigned int)sizeof(state);
    state.version = DLUMA_MEDIA_STRUCT_VERSION;
    adapter_result = dluma_player_media_adapter_wave_state(
        wave->adapter_token, &state);
    status = dluma_media_status(adapter_result);
    if (status != DLUMA_STATUS_OK) return status;
    result->playing = state.playing;
    result->position_ms = state.position_ms;
    result->duration_ms = state.duration_ms;
    return DLUMA_STATUS_OK;
}

static DlumaStatus dluma_media_cue_seek(
    DlumaModOwner* owner,
    const DlumaAudioCueSeekRequest* request,
    DlumaBoolResult* result)
{
    DlumaMediaWaveOwnerSlot* wave;
    DlumaStatus status;
    if (!request || !result ||
        request->position_ms > DLUMA_MEDIA_MAX_POSITION_MS)
        return DLUMA_STATUS_INVALID_ARGUMENT;
    status = dluma_media_resolve_wave(
        owner, request->cue_token, &wave, 0);
    if (status != DLUMA_STATUS_OK) return status;
    status = dluma_media_status(dluma_player_media_adapter_seek(
        wave->adapter_token, request->position_ms));
    result->value = status == DLUMA_STATUS_OK ? 1U : 0U;
    return status;
}

static DlumaStatus dluma_media_cue_gain(
    DlumaModOwner* owner,
    const DlumaAudioCueGainRequest* request,
    DlumaBoolResult* result)
{
    DlumaMediaWaveOwnerSlot* wave;
    DlumaStatus status;
    if (!request || !result || request->gain != request->gain ||
        request->gain < 0.0f || request->gain > 4.0f)
        return DLUMA_STATUS_INVALID_ARGUMENT;
    status = dluma_media_resolve_wave(
        owner, request->cue_token, &wave, 0);
    if (status != DLUMA_STATUS_OK) return status;
    status = dluma_media_status(dluma_player_media_adapter_gain(
        wave->adapter_token, request->gain));
    result->value = status == DLUMA_STATUS_OK ? 1U : 0U;
    return status;
}

static DlumaStatus dluma_media_filter_values(
    float wet_mix,
    float cutoff_hz)
{
    if (wet_mix != wet_mix || cutoff_hz != cutoff_hz ||
        wet_mix < 0.0f || wet_mix > 1.0f ||
        cutoff_hz < 20.0f || cutoff_hz > 18000.0f)
        return DLUMA_STATUS_INVALID_ARGUMENT;
    return DLUMA_STATUS_OK;
}

static DlumaStatus dluma_media_cue_filter(
    DlumaModOwner* owner,
    const DlumaAudioFilterRequest* request,
    DlumaBoolResult* result)
{
    DlumaStatus status;
    if (!request || !result) return DLUMA_STATUS_INVALID_ARGUMENT;
    status = dluma_media_filter_values(
        request->wet_mix, request->cutoff_hz);
    if (status != DLUMA_STATUS_OK) return status;
    {
        DlumaMediaWaveOwnerSlot* wave;
        status = dluma_media_resolve_wave(
            owner, request->token, &wave, 0);
        (void)wave;
    }
    if (status != DLUMA_STATUS_OK) return status;
    result->value = 0U;
    return DLUMA_STATUS_UNAVAILABLE;
}

static DlumaStatus dluma_media_cue_stop(
    DlumaModOwner* owner,
    const DlumaAudioCueStopRequest* request,
    DlumaBoolResult* result)
{
    DlumaMediaWaveOwnerSlot* wave;
    uint32_t index;
    DlumaStatus status;
    if (!request || !result || request->fade_out_ms > 60000U)
        return DLUMA_STATUS_INVALID_ARGUMENT;
    status = dluma_media_resolve_wave(
        owner, request->cue_token, &wave, &index);
    if (status != DLUMA_STATUS_OK) return status;
    status = dluma_media_status(
        dluma_player_media_adapter_stop_wave_fade(
            wave->adapter_token, request->fade_out_ms));
    if (status == DLUMA_STATUS_OK ||
        status == DLUMA_STATUS_STALE_HANDLE) {
        memset(&g_dluma_media.waves[index], 0,
               sizeof(g_dluma_media.waves[index]));
        result->value = 1U;
        return DLUMA_STATUS_OK;
    }
    result->value = 0U;
    return status;
}

static DlumaStatus dluma_media_music_acquire(
    DlumaModOwner* owner,
    const DlumaAudioMusicAcquireRequest* request,
    DlumaTokenResult* result)
{
    DlumaMediaToken adapter_token = 0;
    DlumaStatus status;
    if (!owner || !request || !result ||
        request->fade_out_ms > 60000U)
        return DLUMA_STATUS_INVALID_ARGUMENT;
    if (g_dluma_media.music.active)
        return DLUMA_STATUS_LIMIT_EXCEEDED;
    status = dluma_media_status(
        dluma_player_media_adapter_music_acquire(
            request->fade_out_ms, &adapter_token));
    if (status != DLUMA_STATUS_OK) return status;
    memset(&g_dluma_media.music, 0, sizeof(g_dluma_media.music));
    g_dluma_media.music.owner_id = owner->owner_id;
    g_dluma_media.music.owner_generation = owner->generation;
    g_dluma_media.music.generation = dluma_media_next_generation();
    g_dluma_media.music.adapter_token = adapter_token;
    g_dluma_media.music.active = 1U;
    result->token = dluma_media_token(
        DLUMA_MEDIA_TOKEN_MUSIC,
        g_dluma_media.music.generation, 0U);
    return DLUMA_STATUS_OK;
}

static DlumaStatus dluma_media_music_state(
    DlumaModOwner* owner,
    uint64_t token,
    DlumaAudioMusicStateResult* result)
{
    DlumaMediaMusicOwner* music;
    DlumaMediaMusicState state;
    DlumaStatus status = dluma_media_resolve_music(
        owner, token, &music);
    if (status != DLUMA_STATUS_OK) return status;
    memset(&state, 0, sizeof(state));
    state.size = (unsigned int)sizeof(state);
    state.version = DLUMA_MEDIA_STRUCT_VERSION;
    status = dluma_media_status(
        dluma_player_media_adapter_music_state(
            music->adapter_token, &state));
    if (status == DLUMA_STATUS_OK)
        result->phase = state.phase;
    return status;
}

static DlumaStatus dluma_media_music_filter(
    DlumaModOwner* owner,
    const DlumaAudioFilterRequest* request,
    DlumaBoolResult* result)
{
    DlumaStatus status;
    if (!request || !result) return DLUMA_STATUS_INVALID_ARGUMENT;
    status = dluma_media_filter_values(
        request->wet_mix, request->cutoff_hz);
    if (status != DLUMA_STATUS_OK) return status;
    {
        DlumaMediaMusicOwner* music;
        status = dluma_media_resolve_music(
            owner, request->token, &music);
        (void)music;
    }
    if (status != DLUMA_STATUS_OK) return status;
    result->value = 0U;
    return DLUMA_STATUS_UNAVAILABLE;
}

static DlumaStatus dluma_media_music_release(
    DlumaModOwner* owner,
    const DlumaAudioMusicReleaseRequest* request,
    DlumaBoolResult* result)
{
    DlumaMediaMusicOwner* music;
    DlumaStatus status;
    if (!request || !result || request->resume_delay_ms > 60000U)
        return DLUMA_STATUS_INVALID_ARGUMENT;
    status = dluma_media_resolve_music(
        owner, request->token, &music);
    if (status != DLUMA_STATUS_OK) return status;
    status = dluma_media_status(
        dluma_player_media_adapter_music_release_after(
            music->adapter_token,
            request->resume_delay_ms));
    if (status == DLUMA_STATUS_OK ||
        status == DLUMA_STATUS_STALE_HANDLE) {
        memset(&g_dluma_media.music, 0, sizeof(g_dluma_media.music));
        result->value = 1U;
        return DLUMA_STATUS_OK;
    }
    result->value = 0U;
    return status;
}

static int dluma_media_adapter_retired(int status)
{
    return status == DLUMA_MEDIA_RESULT_SUCCESS || status == DLUMA_MEDIA_RESULT_STALE;
}

static int dluma_media_sequence_acquire(void* context, uint64_t* lease)
{
    (void)context;
    return dluma_player_media_adapter_music_acquire(0, lease) == DLUMA_MEDIA_RESULT_SUCCESS;
}

static int dluma_media_sequence_ready(void* context, uint64_t lease)
{
    DlumaMediaMusicState state;
    (void)context;
    if (dluma_player_media_adapter_music_state(lease, &state) != DLUMA_MEDIA_RESULT_SUCCESS)
        return -1;
    if (state.phase == DLUMA_MEDIA_MUSIC_OWNED) return 1;
    return state.phase == DLUMA_MEDIA_MUSIC_ACQUIRING ? 0 : -1;
}

static int dluma_media_sequence_release(void* context, uint64_t lease)
{
    (void)context;
    return dluma_media_adapter_retired(dluma_player_media_adapter_music_release(lease));
}

static int dluma_media_sequence_play(
    void* context, const DlumaMusicTrack* track, uint64_t position,
    int loop, uint64_t* wave)
{
    const DlumaMediaMusicAsset* asset = &g_dluma_media.one_shot;
    DlumaMediaCuePlayRequest request = {0};
    const DlumaMediaBankSlot* bank;
    uint32_t generation, bank_index;
    (void)context;
    if (track->asset != DLUMA_MEDIA_ONE_SHOT_ASSET) {
        uint32_t index = (uint32_t)(track->asset - 1);
        asset = &g_dluma_media.presets[index / 3U].assets[index % 3U];
    }
    if (!dluma_media_decode_token(asset->bank, DLUMA_MEDIA_TOKEN_BANK,
            DLUMA_MEDIA_MAX_BANKS, &bank_index, &generation))
        return 0;
    bank = &g_dluma_media.banks[bank_index];
    if (!bank->active || bank->generation != generation ||
        bank->owner_id != g_dluma_media.sequence_owner ||
        bank->owner_generation != g_dluma_media.sequence_generation)
        return 0;
    request.size = sizeof(request);
    request.version = DLUMA_MEDIA_STRUCT_VERSION;
    request.start_ms = position;
    request.initial_gain = track->gain;
    request.route = DLUMA_MEDIA_ROUTE_MUSIC;
    request.flags = loop ? DLUMA_MEDIA_CUE_FLAG_LOOP : 0;
    request.fade_in_ms = track->fade_in_ms;
    request.fade_out_ms = track->fade_out_ms;
    return dluma_player_media_adapter_play(bank->adapter_token, asset->cue, &request, wave) ==
        DLUMA_MEDIA_RESULT_SUCCESS;
}

static int dluma_media_sequence_state(void* context, uint64_t wave, uint64_t* position)
{
    DlumaMediaCueState state;
    int status = dluma_player_media_adapter_wave_state(wave, &state);
    (void)context;
    if (status == DLUMA_MEDIA_RESULT_STALE) return 0;
    if (status != DLUMA_MEDIA_RESULT_SUCCESS) return -1;
    *position = state.position_ms;
    return state.playing != 0;
}

static int dluma_media_sequence_stop(void* context, uint64_t wave, uint32_t fade)
{
    (void)context;
    return dluma_media_adapter_retired(dluma_player_media_adapter_stop_wave_fade(wave, fade));
}

static uint32_t dluma_media_sequence_random(void* context, uint32_t bound)
{
    (void)context;
    g_dluma_media.random_state = g_dluma_media.random_state * 1664525U + 1013904223U;
    return g_dluma_media.random_state % bound;
}

static const DlumaMusicSequenceBackend g_dluma_music_backend = {
    0, dluma_media_sequence_acquire, dluma_media_sequence_ready,
    dluma_media_sequence_release, dluma_media_sequence_play,
    dluma_media_sequence_state, dluma_media_sequence_stop, dluma_media_sequence_random
};

static int dluma_media_sequence_owned(const DlumaModOwner* owner)
{
    return g_dluma_media.sequence_owner == owner->owner_id &&
        g_dluma_media.sequence_generation == owner->generation;
}

static uint32_t dluma_media_find_preset(const DlumaModOwner* owner, const char* name)
{
    uint32_t index;
    for (index = 0; index < DLUMA_MEDIA_MAX_PRESETS; ++index) {
        const DlumaMediaMusicPreset* preset = &g_dluma_media.presets[index];
        if (preset->owner == owner->owner_id &&
            preset->generation == owner->generation &&
            strcmp(preset->name, name) == 0)
            break;
    }
    return index;
}

static DlumaStatus dluma_media_music_asset(
    DlumaModOwner* owner, uint64_t bank_token, DlumaStringView cue,
    DlumaMediaMusicAsset* asset, uint64_t* duration)
{
    DlumaAudioCueRequest request = {0};
    DlumaU64Result result = {0};
    DlumaStatus status;
    if (!dluma_media_copy_view(asset->cue, sizeof(asset->cue), cue))
        return DLUMA_STATUS_INVALID_ARGUMENT;
    request.bank_token = bank_token;
    request.cue = cue;
    status = dluma_media_cue_duration(owner, &request, &result);
    if (status == DLUMA_STATUS_OK) {
        asset->bank = bank_token;
        *duration = result.value;
    }
    return status;
}

static DlumaStatus dluma_media_music_define_track(
    DlumaModOwner* owner, const DlumaMusicDefineTrackRequest* request, DlumaBoolResult* result)
{
    DlumaMediaMusicAsset asset = {0};
    DlumaMusicTrack track = {0};
    DlumaMediaMusicPreset* target;
    char name[64];
    uint32_t preset, phase;
    DlumaStatus status;
    if (request->phase < DLUMA_MUSIC_INTRO || request->phase > DLUMA_MUSIC_END ||
        request->repeats < -1 ||
        request->loop_delay_ms < (request->phase == DLUMA_MUSIC_INTRO ? -1 : 0) ||
        request->fade_in_ms > 60000 || request->fade_out_ms > 60000 ||
        !(request->gain >= 0.0f && request->gain <= 4.0f) ||
        request->random_start > 1 || !request->preset.size ||
        !dluma_media_copy_view(name, sizeof(name), request->preset))
        return DLUMA_STATUS_INVALID_ARGUMENT;
    preset = dluma_media_find_preset(owner, name);
    if (preset == DLUMA_MEDIA_MAX_PRESETS) {
        for (preset = 0; preset < DLUMA_MEDIA_MAX_PRESETS; ++preset)
            if (!g_dluma_media.presets[preset].owner) break;
        if (preset == DLUMA_MEDIA_MAX_PRESETS) return DLUMA_STATUS_LIMIT_EXCEEDED;
    }
    if (g_dluma_media.sequence.lease && g_dluma_media.sequence_preset == preset + 1U)
        return DLUMA_STATUS_LIMIT_EXCEEDED;
    status = dluma_media_music_asset(owner, request->bank_token, request->cue, &asset, &track.duration_ms);
    if (status != DLUMA_STATUS_OK) return status;
    phase = request->phase - 1U;
    track.asset = preset * 3U + phase + 1U;
    track.fade_in_ms = request->fade_in_ms;
    track.fade_out_ms = request->fade_out_ms;
    track.loop_delay_ms = request->loop_delay_ms;
    track.repeats = request->repeats;
    track.gain = request->gain;
    track.random_start = request->random_start;
    target = &g_dluma_media.presets[preset];
    target->owner = owner->owner_id;
    target->generation = owner->generation;
    memcpy(target->name, name, (size_t)request->preset.size + 1U);
    target->tracks[phase] = track;
    target->assets[phase] = asset;
    result->value = 1;
    return DLUMA_STATUS_OK;
}

static DlumaStatus dluma_media_sequence_result(DlumaMusicSequenceResult status, DlumaBoolResult* result)
{
    result->value = status == DLUMA_SEQUENCE_OK;
    switch (status) {
    case DLUMA_SEQUENCE_OK: return DLUMA_STATUS_OK;
    case DLUMA_SEQUENCE_INVALID: return DLUMA_STATUS_INVALID_ARGUMENT;
    case DLUMA_SEQUENCE_BUSY: return DLUMA_STATUS_LIMIT_EXCEEDED;
    default: return DLUMA_STATUS_UNAVAILABLE;
    }
}

static DlumaStatus dluma_media_music_command(
    DlumaModOwner* owner, const DlumaMusicSequenceCommandRequest* request, DlumaBoolResult* result)
{
    DlumaMusicSequence* sequence = &g_dluma_media.sequence;
    DlumaMusicSequenceResult status;
    if (sequence->lease && !dluma_media_sequence_owned(owner))
        return DLUMA_STATUS_LIMIT_EXCEEDED;
    if (!sequence->lease &&
        (owner->scope == DLUMA_SCOPE_PROJECT || owner->scope == DLUMA_SCOPE_MAP) &&
        (request->command == 4 || request->command == 5) &&
        dluma_music_sensor_has_sequence()) {
        int applied = dluma_music_sensor_command(
            request->command, request->phase, request->fade_out_ms);
        result->value = applied > 0;
        return applied > 0 ? DLUMA_STATUS_OK : DLUMA_STATUS_INVALID_ARGUMENT;
    }
    switch (request->command) {
    case 1:
    case 2: {
        char name[64];
        uint32_t index;
        DlumaMusicPresetTracks tracks;
        const DlumaMediaMusicPreset* preset;
        if (g_dluma_media.music.active) return DLUMA_STATUS_LIMIT_EXCEEDED;
        if (request->phase > DLUMA_MUSIC_END || !request->preset.size ||
            !dluma_media_copy_view(name, sizeof(name), request->preset))
            return DLUMA_STATUS_INVALID_ARGUMENT;
        index = dluma_media_find_preset(owner, name);
        if (index == DLUMA_MEDIA_MAX_PRESETS) return DLUMA_STATUS_NOT_FOUND;
        if (sequence->lease && g_dluma_media.sequence_preset != index + 1U)
            return DLUMA_STATUS_LIMIT_EXCEEDED;
        preset = &g_dluma_media.presets[index];
        tracks.intro = preset->tracks[0];
        tracks.main = preset->tracks[1];
        tracks.ending = preset->tracks[2];
        if (!dluma_media_sequence_owned(owner)) sequence->inside = 0;
        status = dluma_music_sequence_start(sequence, &g_dluma_music_backend, &tracks,
            request->phase ? (DlumaMusicPhase)request->phase : DLUMA_MUSIC_INTRO,
            request->command == 2, GetTickCount64());
        if (status == DLUMA_SEQUENCE_OK) {
            g_dluma_media.sequence_owner = owner->owner_id;
            g_dluma_media.sequence_generation = owner->generation;
            g_dluma_media.sequence_preset = index + 1U;
        }
        break;
    }
    case 3:
        if (!dluma_media_sequence_owned(owner)) return DLUMA_STATUS_NOT_FOUND;
        status = dluma_music_sequence_leave(sequence, &g_dluma_music_backend);
        break;
    case 4:
        if (!dluma_media_sequence_owned(owner)) return DLUMA_STATUS_NOT_FOUND;
        if (request->phase < DLUMA_MUSIC_INTRO || request->phase > DLUMA_MUSIC_END)
            return DLUMA_STATUS_INVALID_ARGUMENT;
        status = dluma_music_sequence_phase(sequence, &g_dluma_music_backend, (DlumaMusicPhase)request->phase);
        break;
    case 5:
        if (!dluma_media_sequence_owned(owner)) return DLUMA_STATUS_NOT_FOUND;
        status = dluma_music_sequence_stop(sequence, &g_dluma_music_backend, request->fade_out_ms);
        break;
    case 6:
        if (!dluma_media_sequence_owned(owner)) return DLUMA_STATUS_NOT_FOUND;
        status = dluma_music_sequence_cancel_one_shot(sequence, &g_dluma_music_backend, GetTickCount64());
        break;
    default:
        return DLUMA_STATUS_INVALID_ARGUMENT;
    }
    return dluma_media_sequence_result(status, result);
}

static DlumaStatus dluma_media_music_one_shot(
    DlumaModOwner* owner, const DlumaMusicOneShotRequest* request, DlumaBoolResult* result)
{
    DlumaMediaMusicAsset asset = {0};
    DlumaMusicTrack track = {0};
    DlumaMusicSequence* sequence = &g_dluma_media.sequence;
    DlumaMusicSequenceResult started;
    DlumaStatus status;
    if (g_dluma_media.music.active ||
        (sequence->lease && !dluma_media_sequence_owned(owner)))
        return DLUMA_STATUS_LIMIT_EXCEEDED;
    if (!request->timeout_ms || request->timeout_ms > DLUMA_MEDIA_MAX_POSITION_MS ||
        request->fade_in_ms > 60000 || !(request->gain >= 0.0f && request->gain <= 4.0f))
        return DLUMA_STATUS_INVALID_ARGUMENT;
    status = dluma_media_music_asset(owner, request->bank_token, request->cue, &asset, &track.duration_ms);
    if (status != DLUMA_STATUS_OK) return status;
    track.asset = DLUMA_MEDIA_ONE_SHOT_ASSET;
    track.fade_in_ms = request->fade_in_ms;
    track.gain = request->gain;
    started = dluma_music_sequence_one_shot(sequence, &g_dluma_music_backend,
        &track, GetTickCount64(), request->timeout_ms);
    if (started == DLUMA_SEQUENCE_OK) {
        if (!dluma_media_sequence_owned(owner)) {
            sequence->inside = 0;
            sequence->sensor_started = 0;
            g_dluma_media.sequence_preset = 0;
        }
        g_dluma_media.one_shot = asset;
        g_dluma_media.sequence_owner = owner->owner_id;
        g_dluma_media.sequence_generation = owner->generation;
    }
    return dluma_media_sequence_result(started, result);
}

void dluma_media_service_start(void)
{
    LONG generation;
    if (!dluma_music_sensor_lifecycle_enter()) return;
    generation = g_dluma_media.token_generation;
    memset(&g_dluma_media, 0, sizeof(g_dluma_media));
    g_dluma_media.token_generation = generation;
    g_dluma_media.initialized = 1U;
    dluma_music_sensor_lifecycle_reset();
    dluma_player_media_adapter_reset();
    dluma_music_sensor_lifecycle_leave();
}

void dluma_media_service_bind(
    HMODULE original_gamedll,
    void* game_script_manager)
{
    uint32_t index;
    dluma_player_media_adapter_bind(
        original_gamedll, game_script_manager);
    for (index = 0;
         index < g_dluma_media.capability_registry_count;
         ++index)
        dluma_media_service_prepare_capabilities(
            g_dluma_media.capability_registries[index]);
}

void dluma_media_service_tick(
    void* game_subobject,
    void* observed_level,
    float delta_seconds)
{
    if (dluma_atomic_compare_exchange(&g_dluma_media.transition_refusals, 0, 0))
        return;
    dluma_player_media_adapter_tick(
        game_subobject, observed_level,
        GetTickCount64(), delta_seconds);
    /* The adapter owns the snapshot until release. Keep the same lease when
     * game scripts restart music; state() reports a failed reassertion to the
     * owner, which can stop its own audio and release or retry. Transitions
     * deliberately retire the lease through the existing cleanup path. */
    if (g_dluma_media.music.active && !g_dluma_media.transitioning &&
        !g_dluma_media.stopping)
        (void)dluma_player_media_adapter_music_maintain(
            g_dluma_media.music.adapter_token);
    if (g_dluma_media.sequence.lease && !g_dluma_media.transitioning &&
        !g_dluma_media.stopping) {
        (void)dluma_player_media_adapter_music_maintain(g_dluma_media.sequence.lease);
        (void)dluma_music_sequence_tick(&g_dluma_media.sequence,
            &g_dluma_music_backend, GetTickCount64());
    }
    if (!g_dluma_media.transitioning && !g_dluma_media.stopping)
        dluma_music_sensor_tick(GetTickCount64(),
            g_dluma_media.music.active || g_dluma_media.sequence.lease != 0,
            dluma_lua_runtime_current_map_generation());
    if (g_dluma_media.transitioning && !g_dluma_media.retained &&
        !g_dluma_media.transition_cleanup_failed &&
        dluma_lua_runtime_current_map_generation() !=
            g_dluma_media.transition_map_generation) {
        void* level = 0;
        (void)dluma_player_media_adapter_get_session_level(&level);
        if (level && level != g_dluma_media.transition_outgoing_level)
            dluma_atomic_exchange(&g_dluma_media.transitioning, 0);
    }
}

int dluma_media_service_sensor_sample(uint32_t generation, DlumaMusicSensorSample* out)
{
    if (!g_dluma_media.initialized || g_dluma_media.transitioning || g_dluma_media.stopping ||
        dluma_atomic_compare_exchange(&g_dluma_media.transition_refusals, 0, 0))
        return 0;
    return dluma_music_sensor_sample(generation, out);
}

int dluma_media_service_begin_transition(
    unsigned int map_generation, void* outgoing_level)
{
    LONG refusal_snapshot;
    if (!g_dluma_media.initialized || g_dluma_media.stopping || !outgoing_level)
        return 0;
    if (!dluma_music_sensor_lifecycle_enter()) {
        /* A reentrant destruction is about to continue without cleanup.
         * Fence subsequent media work until a checked retry succeeds. */
        dluma_atomic_increment(&g_dluma_media.transition_refusals);
        return 0;
    }
    refusal_snapshot = dluma_atomic_compare_exchange(&g_dluma_media.transition_refusals, 0, 0);
    if (dluma_atomic_compare_exchange(&g_dluma_media.stopping, 0, 0)) {
        dluma_music_sensor_lifecycle_leave();
        return 0;
    }
    if (!g_dluma_media.transitioning) {
        if (g_dluma_media.retained) {
            dluma_music_sensor_lifecycle_leave();
            return 0;
        }
        g_dluma_media.transition_map_generation = map_generation;
        g_dluma_media.transition_outgoing_level = outgoing_level;
        dluma_atomic_exchange(&g_dluma_media.transitioning, 1);
    } else {
        if (g_dluma_media.transition_outgoing_level != outgoing_level) {
            dluma_music_sensor_lifecycle_leave();
            return 0;
        }
        if (!g_dluma_media.transition_cleanup_failed && !refusal_snapshot) {
            dluma_music_sensor_lifecycle_leave();
            return 1;
        }
    }
    if (!dluma_player_media_adapter_force_cleanup()) {
        g_dluma_media.transition_cleanup_failed = 1U;
        dluma_music_sensor_lifecycle_leave();
        return 0;
    }
    dluma_music_sensor_lifecycle_reset();
    g_dluma_media.transition_cleanup_failed = 0U;
    memset(g_dluma_media.waves, 0, sizeof(g_dluma_media.waves));
    memset(g_dluma_media.banks, 0, sizeof(g_dluma_media.banks));
    memset(&g_dluma_media.music, 0, sizeof(g_dluma_media.music));
    memset(&g_dluma_media.sequence, 0, sizeof(g_dluma_media.sequence));
    memset(g_dluma_media.presets, 0, sizeof(g_dluma_media.presets));
    g_dluma_media.sequence_owner = 0;
    if (refusal_snapshot)
        (void)dluma_atomic_compare_exchange(&g_dluma_media.transition_refusals, 0, refusal_snapshot);
    dluma_music_sensor_lifecycle_leave();
    return dluma_atomic_compare_exchange(&g_dluma_media.transition_refusals, 0, 0) == 0;
}

void dluma_media_service_frontend_ready(void)
{
    if (!g_dluma_media.retained && !g_dluma_media.transition_cleanup_failed &&
        !dluma_atomic_compare_exchange(&g_dluma_media.transition_refusals, 0, 0))
        dluma_atomic_exchange(&g_dluma_media.transitioning, 0);
}

static void dluma_media_set_capability(
    DlumaCapabilityRegistry* registry,
    uint32_t capability,
    int ready,
    const char* message)
{
    DlumaStringView status;
    status.data = message;
    status.size = (uint64_t)strlen(message);
    (void)dluma_capability_registry_set(
        registry, capability, 1, ready, status);
}

void dluma_media_service_track_registry(DlumaCapabilityRegistry* registry)
{
    unsigned int index;
    if (!registry) return;
    for (index = 0;
         index < g_dluma_media.capability_registry_count;
         ++index)
        if (g_dluma_media.capability_registries[index] == registry)
            break;
    if (index == g_dluma_media.capability_registry_count &&
        index < DLUMA_MEDIA_MAX_CAPABILITY_REGISTRIES) {
        g_dluma_media.capability_registries[index] = registry;
        ++g_dluma_media.capability_registry_count;
    }
}

void dluma_media_service_prepare_capabilities(
    DlumaCapabilityRegistry* registry)
{
    unsigned int capabilities =
        dluma_player_media_adapter_capabilities();
    int vehicle = (capabilities &
        DLUMA_PLAYER_MEDIA_CAP_VEHICLE_STATE) != 0;
    int cues = (capabilities &
        (DLUMA_PLAYER_MEDIA_CAP_CUE_PLAYBACK |
         DLUMA_PLAYER_MEDIA_CAP_WAVE_BANK)) ==
        (DLUMA_PLAYER_MEDIA_CAP_CUE_PLAYBACK |
         DLUMA_PLAYER_MEDIA_CAP_WAVE_BANK);
    int music = (capabilities &
        DLUMA_PLAYER_MEDIA_CAP_MUSIC_EXCLUSIVE) != 0;
    if (!registry) return;
    dluma_media_service_track_registry(registry);
    dluma_media_set_capability(
        registry, DLUMA_CAPABILITY_PLAYER_VEHICLE,
        vehicle, vehicle ? "ready" :
            "exact-build vehicle binding unavailable");
    dluma_media_set_capability(
        registry, DLUMA_CAPABILITY_AUDIO_STEM,
        cues, cues ? "ready" :
            "exact-build bank and cue bindings unavailable");
    dluma_media_set_capability(
        registry, DLUMA_CAPABILITY_AUDIO_MUSIC_EXCLUSIVE,
        music, music ? "ready" :
            "exact-build music ownership binding unavailable");
    dluma_media_set_capability(
        registry, DLUMA_CAPABILITY_AUDIO_MUSIC_SEQUENCE,
        cues && music, cues && music ? "ready" :
            "exact-build cue playback and music ownership required");
    dluma_media_set_capability(
        registry, DLUMA_CAPABILITY_AUDIO_WAVE_FILTER,
        0, "exact-build wave filter binding unavailable");
    dluma_media_set_capability(
        registry, DLUMA_CAPABILITY_AUDIO_MUSIC_FILTER,
        0, "exact-build music filter binding unavailable");
}

DlumaStatus dluma_media_service_invoke(
    DlumaGameHostContext* host_context,
    DlumaModOwner* owner,
    uint32_t operation_id,
    const void* request,
    void* result)
{
    if (!g_dluma_media.initialized ||
        dluma_atomic_compare_exchange(&g_dluma_media.transition_refusals, 0, 0) ||
        dluma_atomic_compare_exchange(
            &g_dluma_media.stopping, 0, 0) != 0)
        return DLUMA_STATUS_UNAVAILABLE;
    if (g_dluma_media.transitioning &&
        (operation_id == 6002U || operation_id == 6004U ||
         operation_id == 6010U ||
         (operation_id >= 6014U && operation_id <= 6017U)))
        return DLUMA_STATUS_UNAVAILABLE;
    switch (operation_id) {
    case 3012U:
        return dluma_media_vehicle_state(
            (DlumaVehicleStateResult*)result);
    case 6002U:
        return dluma_media_cue_play(
            owner, (const DlumaAudioCuePlayRequest*)request,
            (DlumaTokenResult*)result);
    case 6003U:
        return dluma_media_cue_stop(
            owner, (const DlumaAudioCueStopRequest*)request,
            (DlumaBoolResult*)result);
    case 6004U:
        return dluma_media_bank_open(
            host_context, owner,
            (const DlumaAudioBankOpenRequest*)request,
            (DlumaTokenResult*)result);
    case 6005U:
        return dluma_media_cue_duration(
            owner, (const DlumaAudioCueRequest*)request,
            (DlumaU64Result*)result);
    case 6006U:
        if (!request) return DLUMA_STATUS_INVALID_ARGUMENT;
        return dluma_media_cue_state(
            owner, ((const DlumaTokenRequest*)request)->token,
            (DlumaAudioCueStateResult*)result);
    case 6007U:
        return dluma_media_cue_seek(
            owner, (const DlumaAudioCueSeekRequest*)request,
            (DlumaBoolResult*)result);
    case 6008U:
        return dluma_media_cue_gain(
            owner, (const DlumaAudioCueGainRequest*)request,
            (DlumaBoolResult*)result);
    case 6009U:
        return dluma_media_cue_filter(
            owner, (const DlumaAudioFilterRequest*)request,
            (DlumaBoolResult*)result);
    case 6010U:
        return dluma_media_music_acquire(
            owner, (const DlumaAudioMusicAcquireRequest*)request,
            (DlumaTokenResult*)result);
    case 6011U:
        if (!request) return DLUMA_STATUS_INVALID_ARGUMENT;
        return dluma_media_music_state(
            owner, ((const DlumaTokenRequest*)request)->token,
            (DlumaAudioMusicStateResult*)result);
    case 6012U:
        return dluma_media_music_filter(
            owner, (const DlumaAudioFilterRequest*)request,
            (DlumaBoolResult*)result);
    case 6013U:
        return dluma_media_music_release(
            owner, (const DlumaAudioMusicReleaseRequest*)request,
            (DlumaBoolResult*)result);
    case 6014U:
        if (!owner || !request || !result) return DLUMA_STATUS_INVALID_ARGUMENT;
        return dluma_media_music_define_track(owner, request, result);
    case 6015U:
        if (!owner || !request || !result) return DLUMA_STATUS_INVALID_ARGUMENT;
        return dluma_media_music_command(owner, request, result);
    case 6016U: {
        DlumaMusicSequenceStateResult* output = result;
        if (!owner || !output) return DLUMA_STATUS_INVALID_ARGUMENT;
        if (dluma_media_sequence_owned(owner) &&
            (g_dluma_media.sequence.lease || !dluma_music_sensor_has_sequence())) {
            const DlumaMusicSequence* sequence = &g_dluma_media.sequence;
            output->phase = sequence->current.phase;
            output->playback = sequence->current.playback;
            output->position_ms = sequence->current.position_ms;
            output->revision = sequence->revision;
            output->resumed_by_seek = sequence->resumed_by_seek != 0;
            output->failed = sequence->outcome == DLUMA_SEQUENCE_FAILED;
        } else if (!g_dluma_media.sequence.lease &&
                   (owner->scope == DLUMA_SCOPE_PROJECT || owner->scope == DLUMA_SCOPE_MAP)) {
            dluma_music_sensor_state(output);
        }
        return DLUMA_STATUS_OK;
    }
    case 6017U:
        if (!owner || !request || !result) return DLUMA_STATUS_INVALID_ARGUMENT;
        return dluma_media_music_one_shot(owner, request, result);
    default:
        return DLUMA_STATUS_UNAVAILABLE;
    }
}

int dluma_media_service_revoke_owner(
    uint64_t owner_id,
    uint32_t owner_generation)
{
    unsigned int index;
    int drained = 1;
    if (g_dluma_media.sequence_owner == owner_id &&
        (!owner_generation || g_dluma_media.sequence_generation == owner_generation)) {
        if (dluma_music_sequence_stop(&g_dluma_media.sequence,
                &g_dluma_music_backend, 0) != DLUMA_SEQUENCE_OK) {
            drained = 0;
        } else {
            memset(&g_dluma_media.sequence, 0, sizeof(g_dluma_media.sequence));
            g_dluma_media.sequence_owner = 0;
        }
    }
    for (index = 0; index < DLUMA_MEDIA_MAX_WAVES; ++index) {
        DlumaMediaWaveOwnerSlot* wave = &g_dluma_media.waves[index];
        if (!wave->active || wave->owner_id != owner_id ||
            (owner_generation &&
             wave->owner_generation != owner_generation))
            continue;
        if (dluma_media_adapter_retired(
                dluma_player_media_adapter_stop_wave(wave->adapter_token)))
            memset(wave, 0, sizeof(*wave));
        else
            drained = 0;
    }
    if (g_dluma_media.music.active &&
        g_dluma_media.music.owner_id == owner_id &&
        (!owner_generation ||
         g_dluma_media.music.owner_generation == owner_generation)) {
        if (dluma_player_media_adapter_music_release(
                g_dluma_media.music.adapter_token) ==
            DLUMA_MEDIA_RESULT_SUCCESS)
            memset(&g_dluma_media.music, 0, sizeof(g_dluma_media.music));
        else
            drained = 0;
    }
    if (drained) {
        for (index = 0; index < DLUMA_MEDIA_MAX_PRESETS; ++index) {
            DlumaMediaMusicPreset* preset = &g_dluma_media.presets[index];
            if (preset->owner == owner_id &&
                (!owner_generation || preset->generation == owner_generation))
                memset(preset, 0, sizeof(*preset));
        }
        for (index = 0; index < DLUMA_MEDIA_MAX_BANKS; ++index) {
            DlumaMediaBankSlot* bank = &g_dluma_media.banks[index];
            if (bank->active && bank->owner_id == owner_id &&
                (!owner_generation ||
                 bank->owner_generation == owner_generation))
                memset(bank, 0, sizeof(*bank));
        }
    } else {
        g_dluma_media.retained = 1U;
    }
    return drained;
}

int dluma_media_service_archive_in_use(
    const DlumaCompanionArchive* archive)
{
    unsigned int index;
    if (!archive) return 0;
    if (dluma_player_media_adapter_bank_loaded_for_pack(archive))
        return 1;
    for (index = 0; index < DLUMA_MEDIA_MAX_BANKS; ++index)
        if (g_dluma_media.banks[index].active &&
            g_dluma_media.banks[index].archive == archive)
            return 1;
    return 0;
}

int dluma_media_service_begin_sensor_close(void)
{
    return dluma_music_sensor_begin_close();
}
int dluma_media_service_drain_sensor_for_close(void)
{
    return dluma_music_sensor_drain_for_close();
}

int dluma_media_service_quiesce_all(void)
{
    dluma_atomic_exchange(&g_dluma_media.stopping, 1);
    if (!dluma_music_sensor_lifecycle_enter()) return 0;
    if (dluma_atomic_compare_exchange(&g_dluma_media.transition_refusals, 0, 0)) {
        dluma_music_sensor_lifecycle_leave();
        return 0;
    }
    if (!dluma_music_scr_native_stop() ||
        !dluma_player_media_adapter_stop_exit_hook() ||
        !dluma_player_media_adapter_force_cleanup()) {
        g_dluma_media.retained = 1U;
        dluma_music_sensor_lifecycle_leave();
        return 0;
    }
    dluma_music_sensor_lifecycle_reset();
    memset(g_dluma_media.waves, 0, sizeof(g_dluma_media.waves));
    memset(g_dluma_media.banks, 0, sizeof(g_dluma_media.banks));
    memset(&g_dluma_media.music, 0, sizeof(g_dluma_media.music));
    memset(&g_dluma_media.sequence, 0, sizeof(g_dluma_media.sequence));
    memset(g_dluma_media.presets, 0, sizeof(g_dluma_media.presets));
    g_dluma_media.sequence_owner = 0;
    dluma_music_sensor_lifecycle_leave();
    return 1;
}

int dluma_media_service_all_drained(void)
{
    unsigned int index;
    if (g_dluma_media.retained || g_dluma_media.transition_cleanup_failed ||
        dluma_atomic_compare_exchange(&g_dluma_media.transition_refusals, 0, 0)) return 0;
    if (g_dluma_media.music.active || g_dluma_media.sequence.lease) return 0;
    for (index = 0; index < DLUMA_MEDIA_MAX_WAVES; ++index)
        if (g_dluma_media.waves[index].active) return 0;
    return 1;
}
