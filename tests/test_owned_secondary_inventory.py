"""Exercise the owned secondary inventory and its controller contract."""
import os
from pathlib import Path
import shutil
import subprocess

import pytest

ROOT = Path(__file__).resolve().parents[1]


@pytest.mark.parametrize(("fixture", "receipt"), [
    ("owned_secondary_inventory.lua", "PASS owned secondary inventory"),
    ("magic_story_retry.lua", "PASS magic story retry"),
])
def test_owned_secondary_inventory(fixture, receipt):
    lua = (os.environ.get("DLUMA_TEST_LUA") or shutil.which("lua5.4")
           or shutil.which("lua54") or shutil.which("lua"))
    if not lua:
        pytest.skip("Set DLUMA_TEST_LUA to a Lua 5.4 interpreter")
    result = subprocess.run(
        [lua, str(ROOT / "tests/fixtures" / fixture)],
        cwd=ROOT, text=True, capture_output=True, check=False, timeout=20,
    )
    assert result.returncode == 0, result.stdout + result.stderr
    assert receipt in result.stdout
