#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cassert>
#include "../src/dlw_asset_mod_native.h"

#define dluma_atomic_compare_exchange InterlockedCompareExchange
#define dluma_atomic_exchange InterlockedExchange

static struct { volatile LONG stop_requested; } g_dluma;
static volatile LONG g_original_shutdown_count, g_ready, g_stopping, g_active_calls;
static bool g_adapter_installed;
static int g_public = 1, g_native = 2, g_full_path = 3;
static HMODULE g_original_game_dll;
static struct {
    int host, managed, native, redirects, restores, fixes, original, retained;
    int localization, unmount, crash, logger, adapter;
    bool restore_failed, menu_busy, managed_busy, block_forward;
    ULONGLONG elapsed;
    HANDLE entered, resume;
} calls;

static __int64 dluma_player_shutdown(void);
static void dluma_log_line(const char*, const char*) {}
static void dluma_log_pair(const char*, const char*, const char*) {}
static void dluma_log_emergency(const char*) {}
static void dluma_player_startup_abort(const char*) {}
static int dluma_configure_runtime_paths() { return 1; }
static int dluma_editor_model_animation_fix_quiesce() { return 1; }
static void dluma_editor_model_animation_fix_retain() { ++calls.retained; }
static int dluma_animation_refresh_runtime_player_game_thread_shutdown() { return 1; }
static void dluma_runtime_list_capacity_stop() {}
static void dluma_localization_quiesce() {}
static int dluma_custom_main_menu_runtime_stop() { return !calls.menu_busy; }
static int dluma_xui_document_service_shutdown() { return 1; }
static int dluma_texture_service_shutdown() { return 1; }
static int dluma_boss_actions_stop() { return 1; }
static int dluma_hud_visibility_shutdown() { return 1; }
static int dluma_quest_phase_player_stop() { return 1; }
static int dluma_media_service_quiesce_all() { return 1; }
static int dluma_host_stop() { ++calls.host; return 1; }
static int dluma_managed_host_shutdown(int drained) {
    assert(drained && calls.host == 1);
    ++calls.managed;
    return !calls.managed_busy;
}
static void dluma_native_mods_shutdown_chain(HMODULE, int drained) {
    assert(calls.managed == 1 && drained == !calls.managed_busy);
    ++calls.native;
}
static void dluma_ui_restore_workshop_menu_redirect() { ++calls.redirects; }
static void dluma_ui_restore_main_menu_redirect() { ++calls.redirects; }
struct DlumaAssetModNativeAdapter {};
static void dluma_asset_mod_runtime_set_adapter(const DlumaAssetModNativeAdapter*) {
    ++calls.adapter;
}
static bool Restore(int route) {
    assert(g_stopping && !g_ready && !g_adapter_installed);
    ++calls.restores;
    return !(calls.restore_failed && route == g_native);
}
namespace dluma::fixes {
    static void ShutdownAllFixes() { assert(!g_active_calls); ++calls.fixes; }
}
static void dluma_localization_shutdown() { ++calls.localization; }
static int dluma_resolve_original_game_script() { return 1; }
static constexpr __int64 original_result = 0x12345678abcdefLL;
static __int64 g_original_shutdown() {
    assert(calls.managed_busy || (calls.fixes == 1 && calls.localization == 1));
    ++calls.original;
    assert(dluma_player_shutdown() == 0); // Recursive export from the game.
    if (calls.block_forward) {
        SetEvent(calls.entered);
        assert(WaitForSingleObject(calls.resume, 5000) == WAIT_OBJECT_0);
    }
    return original_result;
}
static int dluma_editor_model_animation_fix_restore() { assert(calls.original == 1); return 1; }
static void dluma_unmount_content_pack() { ++calls.unmount; }
static int dluma_crash_reporting_stop() { ++calls.crash; return 1; }
static int dluma_log_stop() { assert(calls.crash == 1); ++calls.logger; return 1; }

#define GetTickCount64() (calls.elapsed)
#define Sleep(ms) (calls.elapsed += (ms))
#include "player_shutdown.inc"
#undef Sleep
#undef GetTickCount64

static void reset() {
    calls = {};
    g_player_shutdown_state = DLUMA_PLAYER_SHUTDOWN_IDLE;
    g_original_shutdown_count = 0;
    g_dluma.stop_requested = g_active_calls = g_stopping = 0;
    g_adapter_installed = true;
    g_ready = 1;
}

static DWORD WINAPI resume_shutdown(void*) {
    return dluma_player_shutdown() == original_result ? 0 : 1;
}

static void check_completed() {
    assert(g_player_shutdown_state == DLUMA_PLAYER_SHUTDOWN_COMPLETED);
    assert(dluma_player_shutdown() == 0);
    assert(calls.host == 1 && calls.managed == 1 && calls.native == 1);
    assert(calls.redirects == 2 && calls.restores == 3 && calls.adapter == 1);
    assert(calls.original == 1 && g_original_shutdown_count == 1);
    assert(calls.unmount == 1 && calls.crash == 1 && calls.logger == 1);
}

int main() {
    reset();
    assert(dluma_player_shutdown() == original_result);
    check_completed();

    reset();
    g_active_calls = 1;
    assert(dluma_player_shutdown() == 0);
    assert(g_player_shutdown_state == DLUMA_PLAYER_SHUTDOWN_WAITING_FOR_ASSETS);
    assert(dluma_player_shutdown() == 0);
    assert(calls.elapsed == 2000 && calls.original == 0 && calls.retained == 0);
    assert(!calls.fixes && !calls.localization && !calls.unmount && !calls.crash && !calls.logger);
    g_active_calls = 0;
    calls.block_forward = true;
    calls.entered = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    calls.resume = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    HANDLE worker = CreateThread(nullptr, 0, resume_shutdown, nullptr, 0, nullptr);
    assert(worker && WaitForSingleObject(calls.entered, 5000) == WAIT_OBJECT_0);
    assert(g_player_shutdown_state == DLUMA_PLAYER_SHUTDOWN_RUNNING);
    assert(dluma_player_shutdown() == 0); // Competing caller during forwarding.
    SetEvent(calls.resume);
    assert(WaitForSingleObject(worker, 5000) == WAIT_OBJECT_0);
    DWORD result;
    assert(GetExitCodeThread(worker, &result) && result == 0);
    CloseHandle(worker);
    CloseHandle(calls.entered);
    CloseHandle(calls.resume);
    check_completed();

    reset();
    calls.restore_failed = true;
    g_active_calls = 1;
    assert(dluma_player_shutdown() == 0);
    g_active_calls = 0;
    assert(dluma_player_shutdown() == 0);
    assert(g_player_shutdown_state == DLUMA_PLAYER_SHUTDOWN_RETAINED);
    assert(calls.restores == 3 && calls.retained == 1 && !calls.original && !calls.fixes);

    reset();
    calls.menu_busy = true;
    assert(dluma_player_shutdown() == 0 && dluma_player_shutdown() == 0);
    assert(g_player_shutdown_state == DLUMA_PLAYER_SHUTDOWN_RETAINED);
    assert(calls.retained == 1 && !calls.host && !calls.original);

    reset();
    calls.managed_busy = true;
    assert(dluma_player_shutdown() == original_result);
    assert(g_player_shutdown_state == DLUMA_PLAYER_SHUTDOWN_RETAINED);
    assert(dluma_player_shutdown() == 0);
    assert(calls.original == 1 && !calls.unmount && !calls.fixes && !calls.restores);
}
