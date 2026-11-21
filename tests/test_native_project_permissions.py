from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]
NATIVE = (ROOT / "src/dlw_native_mods.c").read_text(encoding="utf-8")
QUEST = (ROOT / "src/game/dlw_quest_phase_service.c").read_text(encoding="utf-8")


def test_native_project_access_mapping_is_shared_by_grants_and_preflight():
    mapping = NATIVE.split("static DWORD dluma_native_access_policy_bit", 1)[1].split(
        "static int dluma_native_api_initialize_entry", 1
    )[0]
    pairs = dict(re.findall(
        r"case DLUMA_ACCESS_(\w+): return DLUMA_LOCAL_LUA_POLICY_(\w+);", mapping
    ))
    assert pairs == {name: name for name in (
        "GAME_READ", "PLAYER_READ", "WORLD_QUERY", "WORLD_WRITE",
        "EVENTS_SENSOR", "EVENTS_INTERACT", "EVENTS_ENEMY_KILLED",
        "UI_OVERLAY", "AUDIO_PLAY", "QUEST_WRITE", "STORAGE_MOD",
        "QUEST_PHASE_HANDLE", "QUEST_PHASE_OBSERVE",
    )}
    initialize = NATIVE.split("static int dluma_native_api_initialize_entry", 1)[1].split(
        "static DlumaEditorStatusV1", 1
    )[0]
    assert "dluma_native_access_policy_bit(manifest->access_ids[i])" in initialize
    assert "manifest->scope == DLUMA_SCOPE_GLOBAL || !bit ||" in initialize
    assert "definition.access_ids = allowed_access;" in initialize
    assert "definition.access_count = allowed_count;" in initialize
    preflight = NATIVE.split("int dluma_native_project_permission_preflight", 1)[1].split(
        "void dluma_native_mods_activate_scope", 1
    )[0]
    assert "dluma_native_access_policy_bit(manifest->access_ids[j])" in preflight
    assert "~g_dluma.config.lua_local_permission_policy" in preflight
    assert "snapshot.post_init_succeeded" in preflight
    assert "DLUMA_NATIVE_PHASE_READY" in preflight
    assert "dluma_wstricmp(entry->project_root, project_root)" in preflight
    assert "map_name && map_name[0]" in preflight
    assert "dluma_stricmp(manifest->map, map_name)" in preflight
    assert "LoadLibrary" not in preflight


def test_quest_phase_direct_resolution_and_dispatch_check_owner_grants():
    declaration = QUEST.split("static int dluma_qps_handler_declared", 1)[1].split(
        "static void dluma_qps_dispatch", 1
    )[0]
    assert "dluma_mod_owner_has_access(" in declaration
    assert "DLUMA_ACCESS_QUEST_PHASE_HANDLE" in declaration
    dispatch = QUEST.split("static void dluma_qps_dispatch", 1)[1].split(
        "int dluma_quest_phase_service_resolve_named", 1
    )[0]
    assert "DLUMA_ACCESS_QUEST_PHASE_OBSERVE" in dispatch
    assert "dluma_mod_owner_has_access(" in dispatch
