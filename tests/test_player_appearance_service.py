from pathlib import Path
import subprocess


def test_player_appearance_service(tmp_path):
    root = Path(__file__).resolve().parents[1]
    command = tmp_path / "test.cmd"
    command.write_text(
        '@echo off\n'
        f'call "{root / "tools/setup_msvc.bat"}" || exit /b 1\n'
        f'cl /nologo /TC /W4 /WX /Gy /D_CRT_SECURE_NO_WARNINGS '
        f'"{root / "tests/player_appearance_service_harness.c"}" /link /OPT:REF || exit /b 1\n'
        'player_appearance_service_harness.exe\n',
        encoding="utf-8",
    )
    subprocess.run(["cmd.exe", "/d", "/c", str(command)], cwd=tmp_path, check=True)


def test_lua_appearance_log_history_wired_only_on_selection_and_retired_with_host():
    root = Path(__file__).resolve().parents[1]
    backend = (root / "src/game/dlw_game_backend.c").read_text(encoding="utf-8")
    host = (root / "src/game/dlw_game_host_context.c").read_text(encoding="utf-8")
    runtime = (root / "src/dlw_lua_runtime.c").read_text(encoding="utf-8")
    lua = (root / "src/dlw_lua54_helper.c").read_text(encoding="utf-8")
    selection = backend.split("case 3015U:", 1)[1].split("case 4002U:", 1)[0]
    reads = backend.split("case 3013U:", 1)[1].split("case 3015U:", 1)[0]
    assert "dluma_player_appearance_invoke(owner, operation_id, request, result, NULL)" in reads
    assert "dluma_game_host_context_appearance_diagnostics((DlumaGameHostContext*)user, owner)" in selection
    assert "state->owner == owner && !state->map_exit_suspended" in host
    for boundary in (
        "dluma_game_host_context_advance_scope",
        "dluma_game_host_context_suspend_map_for_exit",
        "dluma_game_host_context_rebind_map",
    ):
        body = host.split("\n" + (
            "int " if boundary.endswith("suspend_map_for_exit") else "void "
        ) + boundary + "(", 1)[1].split("\n}\n", 1)[0]
        assert "memset(&state->appearance_diagnostics, 0," in body
    assert "state->magic = 0U;" in host and "dluma_free(state);" in host
    assert "definition.language = DLUMA_MOD_LANGUAGE_LUA" in runtime
    assert "dluma_game_backend_initialize_for_host(\n        &slot->api_backend,\n        &slot->api_host)" in runtime
    setter = lua.split("static int dluma_helper_player_set_appearance(", 1)[1].split(
        "static int ", 1
    )[0]
    assert "dluma_helper_host_api_invoke(script, 3015U" in setter
    assert "dluma_helper_appearance_error(state, &error, result.reason" in setter
