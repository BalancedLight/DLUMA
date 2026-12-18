from pathlib import Path
import subprocess


ROOT = Path(__file__).resolve().parents[1]


def test_player_shutdown_with_fake_owners(tmp_path):
    """Compile the production shutdown and asset drain with fake owners and time."""
    exports = (ROOT / "src/dlw_exports.c").read_text(encoding="utf-8")
    assets = (ROOT / "src/dlw_asset_mod_native.cpp").read_text(encoding="utf-8")
    state = exports[exports.index("enum DlumaPlayerShutdownState"):exports.index(
        "static volatile LONG g_original_initialize_count;")]
    shutdown = exports[exports.index("static __int64 dluma_retain_player_shutdown("):
                       exports.index('extern "C" __declspec(dllexport) void* __cdecl InitializeGameScriptDLL(')]
    drain = assets[assets.index('extern "C" int dluma_asset_mod_native_drained('):
                   assets.index('extern "C" int dluma_asset_mod_native_ready(')]
    (tmp_path / "player_shutdown.inc").write_text(state + drain + shutdown, encoding="utf-8")
    script = tmp_path / "build.cmd"
    script.write_text(
        '@echo off\n'
        f'call "{ROOT / "tools/setup_msvc.bat"}" || exit /b 1\n'
        'cl.exe /nologo /TP /W4 /WX /std:c++17 /I. /Feshutdown.exe '
        f'"{ROOT / "tests/player_shutdown_fake_harness.cpp"}" || exit /b 1\n'
        'shutdown.exe\nexit /b %errorlevel%\n',
        encoding="utf-8",
    )
    result = subprocess.run(["cmd.exe", "/d", "/c", str(script)], cwd=tmp_path,
                            capture_output=True, text=True, timeout=90)
    assert result.returncode == 0, result.stdout + result.stderr
