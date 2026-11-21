import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def test_xui_retired_summary_and_fallback(tmp_path):
    exe = tmp_path / "xui_collect_summary.exe"
    obj = tmp_path / "objs"
    obj.mkdir()
    script = tmp_path / "compile.cmd"
    script.write_text(
        '@echo off\ncall tools\\setup_msvc.bat\nif errorlevel 1 exit /b 1\n'
        'cl.exe /nologo /TP /MT /O2 /Oi- /W4 /WX /EHs-c- /GR- /std:c++17 '
        '/D_HAS_EXCEPTIONS=0 /I src '
        f'/Fo"{obj}/" /Fe"{exe}" '
        'tests\\native_xui_collect_summary_fake_harness.cpp '
        'src\\fixes\\custom_map_asset_isolation\\NativeXuiInstanceOwner.cpp '
        '/link kernel32.lib\nexit /b %errorlevel%\n',
        encoding="utf-8",
    )
    built = subprocess.run(
        ["cmd.exe", "/d", "/c", str(script)],
        cwd=ROOT, capture_output=True, text=True, timeout=90,
    )
    assert built.returncode == 0, built.stdout + built.stderr
    run = subprocess.run([str(exe)], capture_output=True, text=True, timeout=40)
    assert run.returncode == 0, run.stdout + run.stderr
    assert "PASS XUI retired-count summary and fallback" in run.stdout
