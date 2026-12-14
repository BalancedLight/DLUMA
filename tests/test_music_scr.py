import re
import subprocess
from pathlib import Path

import pytest


ROOT = Path(__file__).resolve().parents[1]


def test_music_scr_def_matches_compiled_tree_reader():
    source = (ROOT / "PakAssets/Audio/DLUMAMusicPhases.def").read_text()
    header = (ROOT / "src/game/dlw_music_scr.h").read_text()
    constants = re.findall(r"^\$(INTRO|MAIN|END)\s+\(i, (\d+)\)$", source, re.M)
    assert [name for name, _ in constants] == ["INTRO", "MAIN", "END"]
    assert len({value for _, value in constants}) == 3
    for name, value in constants:
        assert f"#define DLUMA_MUSIC_SCR_{name}_ID {value}\n" in header


@pytest.mark.parametrize(
    ("harness", "source"),
    [
        ("music_scr_harness", "dlw_music_scr"),
        ("music_sensor_harness", "dlw_music_sequence"),
    ],
)
def test_music_scr_native_paths(tmp_path, harness, source):
    command = tmp_path / "test.cmd"
    command.write_text(
        "@echo off\n"
        f'call "{ROOT / "tools/setup_msvc.bat"}" || exit /b 1\n'
        f"cl /nologo /TC /W4 /WX /Zi /Fe:{harness}.exe "
        f'"{ROOT / "tests" / (harness + ".c")}" '
        f'"{ROOT / "src/game" / (source + ".c")}" || exit /b 1\n'
        f"{harness}.exe\n",
        encoding="utf-8",
    )
    subprocess.run(["cmd.exe", "/d", "/c", str(command)], cwd=tmp_path, check=True)
