extern "C" {
#include "../dlw_common.h"
}
#include "dlw_music_scr_native.h"
#include "../fixes/custom_map_asset_isolation/NativeDetourMemory.h"
#include <cstring>

extern "C" {
__declspec(dllimport) VOID WINAPI AcquireSRWLockShared(PVOID);
__declspec(dllimport) VOID WINAPI ReleaseSRWLockShared(PVOID);
__declspec(dllimport) VOID WINAPI AcquireSRWLockExclusive(PVOID);
__declspec(dllimport) VOID WINAPI ReleaseSRWLockExclusive(PVOID);
}

namespace {
namespace memory = dluma::fixes::custom_map_asset_isolation::detour;

// Exact DevTools Player, Windows IDA receipts a797da57359b6eec096f80946fef2812
// and 9bca9a944da023b61bdf395dc22d7ae1. The two calls belong exclusively to
// the music preset reader. Both original functions continue to own all CTC
// and preset objects.
constexpr uintptr_t parse_call = 0x978F7B;
constexpr uintptr_t insert_call = 0x97977F;
constexpr uintptr_t choose_call = 0x97858B;
constexpr uintptr_t debug_call = 0x978DB9;
constexpr uintptr_t parse_target = 0x12C64C0;
constexpr uintptr_t insert_target = 0xDAB1B0;
constexpr uintptr_t choose_target = 0x977E60;
constexpr uintptr_t debug_target = 0x1283DA0;
constexpr unsigned int map_offset = 152;
constexpr unsigned int forced_type_offset = 88;
constexpr unsigned int max_presets = 64;
constexpr unsigned int max_parser_threads = 4;
constexpr unsigned int max_source_presets = 256;
constexpr char player_hash[] =
    "61D9DFB20CFA179C6D097537DA46BA9DBE3D58797938762EF4EACFF5DFCC4B3A";
constexpr char module_hash[] =
    "CBC7DD7923778936341CDFB755474A0C714079D910849DF16FFC5EC88A103B95";

struct Patch {
    uintptr_t block;
    unsigned char before[8], after[8];
    void* relay;
    bool installed;
    memory::ProtectionState protection;
};

struct Staging {
    DWORD thread;
    unsigned int count;
    unsigned int remaining;
    DlumaMusicScrPreset presets[max_source_presets];
};

struct Binding {
    const void* manager;
    const void* stock;
    DlumaMusicScrPreset preset;
};

using Parse = void* (__fastcall *)(const char*);
using Insert = void** (__fastcall *)(void*, const void*);
using Choose = int32_t (__fastcall *)(const void*, void*);
using DebugString = void* (__fastcall *)(void*, const char*);

void* lock;
bool reading;
volatile LONG has_presets;
volatile LONG active_calls;
volatile LONG debug_observed;
Patch parse_patch{}, insert_patch{}, choose_patch{}, debug_patch{};
Parse parse_original;
Insert insert_original;
Choose choose_original;
DebugString debug_original;
DlumaMusicScrPlaybackInfo playback_info{};
Staging staging[max_parser_threads]{};
Binding bindings[max_presets]{};
unsigned int next_binding;
const void* choice_manager;
int32_t choice = -1;
int32_t forced_choice = -1;
const void* ambient_requested_manager;
const void* ambient_requested_preset;
const void* ambient_held_manager;
bool ambient_combat_coexisting;
uint32_t ambient_request_revision;
uint32_t ambient_held_revision;

struct Callback {
    Callback() { dluma_atomic_increment(&active_calls); }
    ~Callback() { dluma_atomic_decrement(&active_calls); }
};

bool FileMatches(HMODULE module, const char* expected)
{
    WCHAR path[DLUMA_MAX_WPATH];
    char hash[65];
    DWORD length = GetModuleFileNameW(module, path, DLUMA_ARRAY_COUNT(path));
    return length && length < DLUMA_ARRAY_COUNT(path) &&
        dluma_sha256_file_hex(path, 64ULL * 1024 * 1024, hash) &&
        !dluma_stricmp(hash, expected);
}

int Read(const void* address, void* out, unsigned int size)
{
    if (!dluma_is_readable(address, size)) return 0;
    __try {
        std::memcpy(out, address, size);
        return 1;
    } __except (1) {
        return 0;
    }
}

/* Player CBC7 exact-build receipts 9d2485497da8c45555b9bf51a86c23bd,
 * a12e0adb7aa2e45f024de0b6d134cba5 and db564eb619b439667a0978a8a0e5da29.
 * During ENEMIES_ATTACK stock keeps its day/night channel only when the
 * preset has no attack cue and does not request that channel to stop. The
 * extra idle check avoids layering over a still-running stock background. */
bool CombatCoexistSafe(const void* manager, const void* preset)
{
    const void* active = nullptr;
    const void* background = nullptr;
    uint32_t attack_cue = 0;
    unsigned char stop_day_night = 0;
    int32_t background_handle = 0;
    float background_transition = 0;
    bool binding_found = false;
    if (!manager || !preset) return false;
    for (const auto& binding : bindings)
        if (binding.manager == manager && binding.stock == preset) {
            binding_found = true;
            break;
        }
    if (!binding_found ||
        !Read(static_cast<const unsigned char*>(manager) + 176U, &active, sizeof(active)) ||
        active != preset ||
        !Read(static_cast<const unsigned char*>(preset) + 728U, &attack_cue, sizeof(attack_cue)) ||
        !Read(static_cast<const unsigned char*>(preset) + 1033U, &stop_day_night, sizeof(stop_day_night)) ||
        !Read(static_cast<const unsigned char*>(manager) + 64U, &background, sizeof(background)) ||
        !background ||
        !Read(static_cast<const unsigned char*>(background) + 80U, &background_handle, sizeof(background_handle)) ||
        !Read(static_cast<const unsigned char*>(background) + 96U, &background_transition, sizeof(background_transition)))
        return false;
    return dluma_music_scr_combat_coexist(14, -1, attack_cue != 0,
        stop_day_night != 0, background_handle == 0 && background_transition == 0.0f) != 0;
}

bool ReadPresetName(const void* preset, char (&name)[DLUMA_MUSIC_SCR_NAME_CAPACITY])
{
    struct { const char* data; uint32_t size, capacity; } value{};
    return Read(preset, &value, sizeof(value)) && value.size &&
        value.size < sizeof(name) && value.capacity >= value.size &&
        Read(value.data, name, value.size + 1U) && name[value.size] == '\0';
}

Staging* ThreadStage(bool create)
{
    const DWORD thread = GetCurrentThreadId();
    Staging* free_stage = nullptr;
    for (auto& entry : staging) {
        if (entry.thread == thread) return &entry;
        if (!entry.thread && !free_stage) free_stage = &entry;
    }
    if (create && free_stage) {
        free_stage->thread = thread;
        return free_stage;
    }
    return nullptr;
}

void Stage(void* user, const DlumaMusicScrPreset* preset)
{
    auto* target = static_cast<Staging*>(user);
    if (target->count < max_source_presets)
        target->presets[target->count++] = *preset;
}

void* __fastcall ParseTree(const char* path)
{
    const Callback callback;
    void* root = parse_original(path);
    AcquireSRWLockExclusive(&lock);
    Staging* state = reading ? ThreadStage(true) : nullptr;
    if (state) {
        state->count = 0;
        if (root && !dluma_music_scr_read_tree(root, Read, Stage, state))
            dluma_log_pair("WARN", "music_presets", "invalid_extended_preset");
        state->remaining = state->count;
        if (!state->remaining) state->thread = 0;
    }
    ReleaseSRWLockExclusive(&lock);
    return root;
}

void** __fastcall InsertPreset(void* map, const void* preset)
{
    const Callback callback;
    void** slot = insert_original(map, preset);
    char name[DLUMA_MUSIC_SCR_NAME_CAPACITY];
    if (!slot || !ReadPresetName(preset, name)) return slot;
    const auto* manager = reinterpret_cast<const void*>(
        reinterpret_cast<uintptr_t>(map) - map_offset);
    AcquireSRWLockExclusive(&lock);
    Staging* state = reading ? ThreadStage(false) : nullptr;
    if (state) {
        Binding* free_binding = nullptr;
        for (auto& entry : bindings) {
            if (entry.manager == manager &&
                (entry.stock == preset || std::strcmp(entry.preset.name, name) == 0))
                entry.stock = nullptr;
            if (!entry.stock && !free_binding) free_binding = &entry;
        }
        for (unsigned int i = 0; i < state->count; ++i) {
            auto& candidate = state->presets[i];
            if (std::strcmp(candidate.name, name) != 0) continue;
            if (candidate.phases[1].playback.asset) {
                auto& entry = free_binding ? *free_binding : bindings[next_binding++ % max_presets];
                entry.manager = manager;
                entry.stock = preset;
                entry.preset = candidate;
                dluma_atomic_exchange(&has_presets, 1);
                dluma_log_pair("INFO", "music_preset_registered", entry.preset.name);
            }
            // Stock insertion walks the same root list. Consume each match in
            // order, including repeated names within the same script.
            candidate.name[0] = '\0';
            if (!--state->remaining) state->thread = 0;
            break;
        }
    }
    ReleaseSRWLockExclusive(&lock);
    return slot;
}

int32_t __fastcall ChooseTrack(const void* manager, void* description)
{
    const Callback callback;
    const int32_t track = choose_original(manager, description);
    if (!dluma_music_scr_native_has_presets()) return track;
    int32_t forced = 0; // Preserve stock output if the forced field cannot be read.
    int32_t output = track;
    if (manager && !Read(static_cast<const unsigned char*>(manager) +
            forced_type_offset, &forced, sizeof(forced)))
        forced = 0;
    AcquireSRWLockExclusive(&lock);
    if (reading) {
        const auto* previously_held = ambient_held_manager;
        choice_manager = manager;
        choice = track;
        forced_choice = forced;
        output = dluma_music_scr_output_type(track, forced,
            manager && ambient_requested_manager == manager);
        ambient_combat_coexisting = manager && ambient_requested_manager == manager &&
            track == 14 && forced == -1 && CombatCoexistSafe(manager, ambient_requested_preset);
        ambient_held_manager = output != track || ambient_combat_coexisting ? manager : nullptr;
        ambient_held_revision = ambient_request_revision;
        if (previously_held != ambient_held_manager)
            dluma_log_pair("INFO", "music_stock_ambient",
                ambient_held_manager ? "held" : "released");
    }
    ReleaseSRWLockExclusive(&lock);
    return output;
}

void* __fastcall MusicDebugText(void* string, const char* stock)
{
    const Callback callback;
    DlumaMusicScrPlaybackInfo snapshot;
    char combined[1408];
    AcquireSRWLockShared(&lock);
    snapshot = playback_info;
    snapshot.stock_type = choice;
    snapshot.stock_ambient_held = ambient_held_manager != nullptr;
    ReleaseSRWLockShared(&lock);
    // The original caller built this string for the native MusicManager page.
    // Keep its selector and channel rows as stock diagnostics.
    if (snapshot.phase != DLUMA_MUSIC_IDLE &&
        dluma_music_scr_format_debug(&snapshot, stock, combined, sizeof(combined))) {
        if (dluma_atomic_compare_exchange(&debug_observed, 1, 0) == 0)
            dluma_log_pair("INFO", "music_presets", "debug_overlay_displayed");
        return debug_original(string, combined);
    }
    return debug_original(string, stock);
}

bool Protect(uintptr_t address, size_t bytes, uint32_t mode, uint32_t* previous)
{
    DWORD old_mode;
    if (!VirtualProtect(reinterpret_cast<void*>(address), bytes, mode, &old_mode)) return false;
    *previous = old_mode;
    return true;
}

bool Flush(uintptr_t address, size_t bytes)
{
    return FlushInstructionCache(GetCurrentProcess(),
        reinterpret_cast<const void*>(address), bytes) != 0;
}

bool Exchange(uintptr_t address, size_t, const uint8_t* expected, const uint8_t* desired)
{
    long long old_value, new_value;
    std::memcpy(&old_value, expected, sizeof(old_value));
    std::memcpy(&new_value, desired, sizeof(new_value));
    return _InterlockedCompareExchange64(reinterpret_cast<volatile long long*>(address),
        new_value, old_value) == old_value;
}

bool Prepare(uintptr_t base, uintptr_t call, uintptr_t original,
    uintptr_t callback, const unsigned char (&expected)[8], Patch& patch)
{
    unsigned char call_bytes[5];
    int32_t displacement;
    const uintptr_t call_address = base + call;
    patch.block = (call_address + 1) & ~uintptr_t{7};
    if (!Read(reinterpret_cast<const void*>(call_address), call_bytes, sizeof(call_bytes)) ||
        call_bytes[0] != 0xE8 ||
        !Read(reinterpret_cast<const void*>(patch.block), patch.before, sizeof(patch.before)) ||
        std::memcmp(expected, patch.before, sizeof(patch.before)))
        return false;
    std::memcpy(&displacement, call_bytes + 1, sizeof(displacement));
    if (static_cast<int64_t>(call + 5) + displacement != static_cast<int64_t>(original))
        return false;
    patch.relay = memory::AllocateRelayNear(call_address, PAGE_READWRITE,
        [](uintptr_t address, size_t size, uint32_t protection) {
            return VirtualAlloc(reinterpret_cast<void*>(address), size,
                MEM_RESERVE | MEM_COMMIT, protection);
        });
    if (!patch.relay) return false;
    unsigned char jump[14] = {0xFF, 0x25};
    std::memcpy(jump + 6, &callback, sizeof(callback));
    std::memcpy(patch.relay, jump, sizeof(jump));
    DWORD old;
    if (!VirtualProtect(patch.relay, sizeof(jump), PAGE_EXECUTE_READ, &old) ||
        !Flush(reinterpret_cast<uintptr_t>(patch.relay), sizeof(jump)))
        return false;
    int64_t distance = reinterpret_cast<int64_t>(patch.relay) -
        static_cast<int64_t>(call_address + 5);
    if (distance < INT32_MIN || distance > INT32_MAX) return false;
    displacement = static_cast<int32_t>(distance);
    std::memcpy(patch.after, patch.before, sizeof(patch.before));
    std::memcpy(patch.after + (call_address + 1 - patch.block),
        &displacement, sizeof(displacement));
    MEMORY_BASIC_INFORMATION info{};
    if (!VirtualQuery(reinterpret_cast<void*>(patch.block), &info, sizeof(info)))
        return false;
    patch.protection = {info.Protect, true, false};
    return true;
}

bool Set(Patch& patch, bool enable)
{
    if (patch.installed == enable)
        return !patch.protection.pending ||
            memory::RestoreProtection(patch.block, 8, &patch.protection, Protect);
    const auto result = memory::AtomicPatch(patch.block, 8,
        enable ? patch.before : patch.after, enable ? patch.after : patch.before,
        Protect, Flush, Exchange, &patch.protection);
    if (result.exchanged) patch.installed = enable;
    return result.Succeeded();
}

void Retire(Patch& patch)
{
    if (patch.relay) VirtualFree(patch.relay, 0, MEM_RELEASE);
    patch = {};
}
}

void dluma_music_scr_native_start(HMODULE gamedll)
{
    if (!gamedll || parse_patch.installed || insert_patch.installed ||
        choose_patch.installed || debug_patch.installed ||
        !FileMatches(nullptr, player_hash) || !FileMatches(gamedll, module_hash))
        return;
    const auto base = reinterpret_cast<uintptr_t>(gamedll);
    constexpr unsigned char parse_bytes[] = {0x48,0x8B,0xCB,0xE8,0x40,0xD5,0x94,0x00};
    constexpr unsigned char insert_bytes[] = {0x2C,0x1A,0x43,0x00,0x4C,0x89,0x30,0x48};
    constexpr unsigned char choose_bytes[] = {0x00,0x00,0x00,0xE8,0xD0,0xF8,0xFF,0xFF};
    constexpr unsigned char debug_bytes[] = {0xD6,0xE8,0xE2,0xAF,0x90,0x00,0x48,0x8B};
    parse_original = reinterpret_cast<Parse>(base + parse_target);
    insert_original = reinterpret_cast<Insert>(base + insert_target);
    choose_original = reinterpret_cast<Choose>(base + choose_target);
    debug_original = reinterpret_cast<DebugString>(base + debug_target);
    if (!Prepare(base, parse_call, parse_target, reinterpret_cast<uintptr_t>(ParseTree), parse_bytes, parse_patch) ||
        !Prepare(base, insert_call, insert_target, reinterpret_cast<uintptr_t>(InsertPreset), insert_bytes, insert_patch) ||
        !Prepare(base, choose_call, choose_target, reinterpret_cast<uintptr_t>(ChooseTrack), choose_bytes, choose_patch) ||
        !Set(insert_patch, true) || !Set(parse_patch, true) || !Set(choose_patch, true)) {
        (void)dluma_music_scr_native_stop();
        dluma_log_pair("WARN", "music_presets", "native_parser_unavailable");
        return;
    }
    AcquireSRWLockExclusive(&lock);
    reading = true;
    ReleaseSRWLockExclusive(&lock);
    if (Prepare(base, debug_call, debug_target, reinterpret_cast<uintptr_t>(MusicDebugText), debug_bytes, debug_patch) &&
        Set(debug_patch, true)) {
        dluma_log_pair("INFO", "music_presets", "debug_overlay_ready");
    } else {
        if (Set(debug_patch, false)) Retire(debug_patch);
        dluma_log_pair("WARN", "music_presets", "debug_overlay_unavailable");
    }
    dluma_log_pair("INFO", "music_presets", "native_parser_ready");
}

int dluma_music_scr_native_stop(void)
{
    AcquireSRWLockExclusive(&lock);
    reading = false;
    dluma_atomic_exchange(&has_presets, 0);
    dluma_atomic_exchange(&debug_observed, 0);
    std::memset(staging, 0, sizeof(staging));
    std::memset(bindings, 0, sizeof(bindings));
    playback_info = {};
    choice_manager = nullptr;
    choice = -1;
    forced_choice = -1;
    ambient_requested_manager = nullptr;
    ambient_requested_preset = nullptr;
    ambient_held_manager = nullptr;
    ambient_combat_coexisting = false;
    ambient_request_revision = 0;
    ambient_held_revision = 0;
    ReleaseSRWLockExclusive(&lock);
    const bool parser = Set(parse_patch, false);
    const bool insertion = Set(insert_patch, false);
    const bool selector = Set(choose_patch, false);
    const bool debug = Set(debug_patch, false);
    if (!parser || !insertion || !selector || !debug ||
        dluma_atomic_compare_exchange(&active_calls, 0, 0) != 0) {
        HMODULE retained;
        (void)GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
            reinterpret_cast<LPCWSTR>(dluma_music_scr_native_stop), &retained);
        return 0;
    }
    Retire(parse_patch);
    Retire(insert_patch);
    Retire(choose_patch);
    Retire(debug_patch);
    return 1;
}

int dluma_music_scr_native_allows_playback(const void* manager, const void* preset)
{
    AcquireSRWLockShared(&lock);
    // Stock DAY, NIGHT and DAY_COMMING are the normal ambient selection.
    const int allowed = manager && choice_manager == manager &&
        forced_choice == -1 && (dluma_music_scr_is_ambient(choice) ||
            (choice == 14 && CombatCoexistSafe(manager, preset)));
    ReleaseSRWLockShared(&lock);
    return allowed;
}

void dluma_music_scr_native_stock_status(const void* manager, DlumaMusicStockStatus* status)
{
    if (!status) return;
    AcquireSRWLockShared(&lock);
    status->choice = choice;
    status->forced = forced_choice;
    status->manager_matches = manager && choice_manager == manager;
    status->ambient_requested = manager && ambient_requested_manager == manager;
    status->ambient_held = manager && ambient_held_manager == manager &&
        ambient_held_revision == ambient_request_revision;
    status->combat_coexisting = status->ambient_held && ambient_combat_coexisting;
    ReleaseSRWLockShared(&lock);
}

int dluma_music_scr_native_reserve_ambient(const void* manager, const void* preset, int reserved)
{
    if (!dluma_music_scr_native_has_presets()) return 0;
    AcquireSRWLockExclusive(&lock);
    const void* requested = reading && reserved ? manager : nullptr;
    const void* requested_preset = requested ? preset : nullptr;
    if (ambient_requested_manager != requested || ambient_requested_preset != requested_preset) {
        ambient_requested_manager = requested;
        ambient_requested_preset = requested_preset;
        ++ambient_request_revision;
    }
    const int ready = ambient_requested_manager &&
        ambient_held_manager == ambient_requested_manager &&
        ambient_held_revision == ambient_request_revision;
    ReleaseSRWLockExclusive(&lock);
    return ready;
}

int dluma_music_scr_native_has_presets(void)
{
    return dluma_atomic_compare_exchange(&has_presets, 0, 0) != 0;
}

void dluma_music_scr_native_publish_playback(const DlumaMusicScrPlaybackInfo* info)
{
    if (!dluma_music_scr_native_has_presets()) return;
    AcquireSRWLockExclusive(&lock);
    if (reading) playback_info = info ? *info : DlumaMusicScrPlaybackInfo{};
    ReleaseSRWLockExclusive(&lock);
}

int dluma_music_scr_native_lookup(const void* manager, const void* preset,
    const char* name, DlumaMusicScrPreset* result)
{
    if (!manager || !preset || !name || !result) return 0;
    int found = 0;
    AcquireSRWLockShared(&lock);
    for (const auto& entry : bindings) {
        if (entry.manager == manager && entry.stock == preset &&
            std::strcmp(entry.preset.name, name) == 0) {
            *result = entry.preset;
            found = 1;
            break;
        }
    }
    ReleaseSRWLockShared(&lock);
    return found;
}
