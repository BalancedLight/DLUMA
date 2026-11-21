"""Offline fixture ABI checks; these do not load or call game modules."""
from pathlib import Path
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]


def test_isolated_windows_x64_scalar_export_calls():
    with tempfile.TemporaryDirectory(prefix="dluma-export-call-") as folder:
        output = Path(folder)
        batch = output / "build.bat"
        batch.write_text(
            f'@echo off\ncall "{ROOT / "tools" / "setup_msvc.bat"}" || exit /b 1\n'
            f'cd /d "{output}" || exit /b 1\n'
            f'cl.exe /nologo /TC /MT /O2 /W4 /WX /LD '
            f'"{ROOT / "tests" / "game_export_call_fixture.c"}" '
            f'/link /out:game_export_call_fixture.dll || exit /b 1\n'
            f'cl.exe /nologo /std:c++17 /EHsc /MT /O2 /W4 /WX /guard:cf /I "{ROOT / "src"}" '
            f'"{ROOT / "src" / "game" / "dlw_game_export_call.cpp"}" '
            f'"{ROOT / "tests" / "game_export_call_fake_harness.c"}" '
            f'/Fe:game_export_call_fake_harness.exe || exit /b 1\n'
            'game_export_call_fake_harness.exe game_export_call_fixture.dll\n'
            'exit /b %errorlevel%\n',
            encoding="utf-8",
        )
        completed = subprocess.run(
            ["cmd.exe", "/d", "/c", str(batch)], cwd=ROOT,
            text=True, capture_output=True, timeout=120,
        )
        assert completed.returncode == 0, completed.stdout + completed.stderr
        assert "game export call isolated scalar ABI scenarios passed" in completed.stdout
