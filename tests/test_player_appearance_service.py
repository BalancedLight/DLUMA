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
