"""Compile the production hide, authority, lookup, queue cancellation and presenter against fake screens."""
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]


def function(source, signature):
    start = source.index(signature)
    brace = source.index("{", start)
    depth = 1
    end = brace + 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end]


def test_restart_notice_after_hide(tmp_path):
    ui = (ROOT / "src/dlw_ui.c").read_text()
    presenter = (ROOT / "src/dlw_restart_native.inl").read_text()
    tick = ui[ui.index("static void dluma_ui_game_thread_tick_impl(unsigned int tick_source)\n{"):]
    authority = tick[tick.index("    authority_status ="):tick.index("    if (g_dluma.engine.ready)")]
    cancellation = tick[tick.index("    ++g_dluma_restart_frame;"):tick.index("    /* Trace folding")]
    pieces = [
        function(ui, "static int dluma_ui_find_screen("),
        function(ui, "static void __fastcall dluma_ui_restart_hide_hook("),
        function(ui, "static int dluma_ui_is_authoritative_game_thread_tick("),
        presenter[presenter.index("static int dluma_ui_restart_find("):presenter.index("/* Admission remains held")],
        "static void pump(unsigned tick_source) { int authority_status, authoritative_tick; "
        "struct {unsigned game_frame_authority_conflict_reason;} authority_snapshot;\n"
        + authority + cancellation + "\n dluma_ui_restart_tick_body(&fake_level);\ndone: return; }",
    ]
    (tmp_path / "lifecycle.inc").write_text("\n".join(pieces))
    cmd = tmp_path / "run.cmd"
    cmd.write_text(f'@echo off\ncall "{ROOT / "tools/setup_msvc.bat"}" || exit /b 1\n'
                   f'cl /nologo /W4 /WX /wd4505 /I"{tmp_path}" /I"{ROOT / "src"}" '
                   f'"{ROOT / "tests/popup_exit_lifecycle_fake.c"}" || exit /b 1\npopup_exit_lifecycle_fake.exe\n')
    subprocess.run(["cmd.exe", "/d", "/c", str(cmd)], cwd=tmp_path, check=True)
