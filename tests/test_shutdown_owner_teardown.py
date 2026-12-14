from pathlib import Path
import subprocess


ROOT = Path(__file__).resolve().parents[1]


def test_revoking_lua_owner_can_remove_only_its_own_callbacks(tmp_path):
    source = (ROOT / 'src/dlw_lua_runtime.c').read_text()
    host = source.split('static int dluma_lua_runtime_host_slot(', 1)[1].split('\nstatic int dluma_lua_runtime_module_path', 1)[0]
    remove = source.split('static int dluma_lua_runtime_subscription_removed(', 1)[1].split('\nstatic int dluma_lua_runtime_world_find', 1)[0]
    stub = r'''
#include <cassert>
#include <cstdint>
enum { DLUMA_MOD_OWNER_ACTIVE=1, DLUMA_MOD_OWNER_REVOKING=2,
    DLUMA_LUA54_EVENT_MOD_HANDLER=8, DLUMA_LUA54_EVENT_QUEST_PHASE_PROVIDER=9,
    DLUMA_LUA54_EVENT_QUEST_PHASE_OBSERVER=10, DLUMA_MOD_EVENT_QUEST_PHASE_PROVIDER=11,
    DLUMA_MOD_EVENT_QUEST_PHASE_OBSERVER=12 };
struct DlumaLua54Error {};
struct DlumaLuaRuntimeSlot {
    int occupied;
    uint64_t owner_id;
    struct { int state; unsigned active_subscriptions; } api_owner;
    int teardown_pending;
};
static unsigned removal_count;
static void dluma_lua_runtime_host_error(DlumaLua54Error*, const char*, const char*, const char*, const char*, const char*) {}
static int dluma_mod_handler_service_unregister_callback(uint64_t owner, uint64_t token) {
    assert(owner==42 && token==7); ++removal_count; return 1;
}
static int dluma_quest_phase_service_unregister_callback(uint64_t, uint32_t, uint64_t, const char*) { return 0; }
static int dluma_native_gameplay_subscription_remove(uint64_t, uint32_t, uint32_t, const char*, DlumaLua54Error*) { return 0; }
'''
    main = r'''
int main() {
    DlumaLuaRuntimeSlot owner = {1, 42, {DLUMA_MOD_OWNER_REVOKING, 1}, 1};
    assert(!dluma_lua_runtime_host_slot(&owner, nullptr, nullptr));
    assert(dluma_lua_runtime_subscription_removed(&owner, 7, DLUMA_LUA54_EVENT_MOD_HANDLER, "shared", nullptr));
    assert(removal_count==1);
    owner.teardown_pending=0;
    assert(!dluma_lua_runtime_subscription_removed(&owner, 7, DLUMA_LUA54_EVENT_MOD_HANDLER, "shared", nullptr));
    owner.teardown_pending=1;
    owner.api_owner.state=0;
    assert(!dluma_lua_runtime_subscription_removed(&owner, 7, DLUMA_LUA54_EVENT_MOD_HANDLER, "shared", nullptr));
    assert(removal_count==1);
}
'''
    cpp = tmp_path / 'owner.cpp'
    cpp.write_text(stub + 'static int dluma_lua_runtime_host_slot(' + host
                   + 'static int dluma_lua_runtime_subscription_removed(' + remove + main)
    script = tmp_path / 'build.cmd'
    script.write_text('@echo off\n'
                      f'call "{ROOT / "tools/setup_msvc.bat"}" || exit /b 1\n'
                      'cl.exe /nologo /TP /W4 /WX /Feowner.exe owner.cpp || exit /b 1\n'
                      'owner.exe\nexit /b %errorlevel%\n')
    result = subprocess.run(['cmd.exe', '/d', '/c', str(script)], cwd=tmp_path,
                            capture_output=True, text=True, timeout=90)
    assert result.returncode == 0, result.stdout + result.stderr


def test_workshop_wrappers_restore_before_registry_checks_owned_slots():
    base = (ROOT / 'src/dlw_ui.c').read_text()
    wrapper = (ROOT / 'src/dlw_ui_patched.c').read_text()
    restore = base.split('static void dluma_ui_restore_registry_hooks_now(void)', 1)[1].split('\nstatic void', 1)[0]
    assert '#define DLUMA_UI_RESTORE_WORKSHOP_WRAPPERS() dluma_ui_fix_restore_lifecycle_hooks()' in wrapper
    assert restore.index('g_dluma_registry_hooks_stopping, 1') < restore.index('DLUMA_UI_RESTORE_WORKSHOP_WRAPPERS()')
    assert restore.index('DLUMA_UI_RESTORE_WORKSHOP_WRAPPERS()') < restore.index('"show"')
    assert restore.index('DLUMA_UI_RESTORE_WORKSHOP_WRAPPERS()') < restore.index('"post_init"')
