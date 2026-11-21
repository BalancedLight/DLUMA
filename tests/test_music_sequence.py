from pathlib import Path
import subprocess


def test_music_sequence(tmp_path):
    root = Path(__file__).resolve().parents[1]
    command = tmp_path / "test.cmd"
    command.write_text(
        "@echo off\n"
        f'call "{root / "tools/setup_msvc.bat"}" || exit /b 1\n'
        'cl /nologo /TC /W4 /WX /Zi /Fe:music_sequence_harness.exe '
        f'"{root / "tests/music_sequence_harness.c"}" '
        f'"{root / "src/game/dlw_music_sequence.c"}" || exit /b 1\n'
        "music_sequence_harness.exe\n",
        encoding="utf-8",
    )
    subprocess.run(["cmd.exe", "/d", "/c", str(command)], cwd=tmp_path, check=True)
