from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]


def test_sensor_close_atomic_transitions(tmp_path):
    output = tmp_path / "sensor-close-handoff.exe"
    command = tmp_path / "compile.cmd"
    command.write_text(
        '@echo off\ncall tools\\setup_msvc.bat || exit /b 1\n'
        f'cl.exe /nologo /TC /MT /W4 /WX /Fe"{output}" '
        f'/Fo"{tmp_path / "sensor-close-handoff.obj"}" '
        'tests\\sensor_close_handoff_harness.c || exit /b 1\n'
        f'"{output}"\nexit /b %errorlevel%\n', encoding="utf-8")
    subprocess.run(["cmd.exe", "/d", "/c", str(command)], cwd=ROOT, check=True)



def test_window_replay_waits_for_ack_or_unclaimed_timeout():
    source = (ROOT / "src/dlw_shutdown.c").read_text(encoding="utf-8")
    timer = source.split("if (message == WM_TIMER && window == g_dluma_sensor_close_window", 1)[1]
    timer = timer.split("if ((message == WM_ENDSESSION", 1)[0]
    assert "dluma_sensor_close_take(" in timer
    assert "dluma_game_window_proc(window, saved_message, saved_wparam, saved_lparam)" in timer
    assert "SendMessageW(window, saved_message" not in timer
    assert "g_dluma_sensor_close_internal_valid = 0" in timer


def test_reentrant_close_keeps_one_shot_replay_and_invalidates_on_end_session():
    source = (ROOT / "src/dlw_shutdown.c").read_text(encoding="utf-8")
    proc = source.split("static LRESULT CALLBACK dluma_game_window_proc(", 1)[1]
    proc = proc.split("static void dluma_shutdown_restore_window_hook(void)", 1)[0]
    assert "message == g_dluma_sensor_close_message" in proc
    assert "wparam == g_dluma_sensor_close_wparam && lparam == g_dluma_sensor_close_lparam" in proc
    assert proc.index("g_dluma_sensor_close_replaying = 0;") < proc.index("replaying = 1;")
    assert "!replaying && window == g_dluma_game_window" in proc
    assert "message == WM_NCDESTROY" in proc
    assert "DLUMA_SENSOR_CLOSE_CANCELLED" in proc.split("message == WM_NCDESTROY", 1)[1]


def test_external_quiesce_does_not_touch_window_thread_timer():
    source = (ROOT / "src/dlw_shutdown.c").read_text(encoding="utf-8")
    quiesce = source.split("static void dluma_request_quiesce_impl(", 1)[1]
    quiesce = quiesce.split("void dluma_request_quiesce(", 1)[0]
    assert "DLUMA_SENSOR_CLOSE_CANCELLED" in quiesce
    assert "KillTimer(" not in quiesce
    restore = source.split("static void dluma_shutdown_restore_window_hook(void)\n{", 1)[1]
    assert "g_dluma_sensor_close_timer_installed" in restore
    assert "g_dluma_window_active_calls" in restore
