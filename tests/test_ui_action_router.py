"""Exercise the Lua router contract with an isolated synthetic host."""

import os
from pathlib import Path
import shutil
import subprocess

import pytest


ROOT = Path(__file__).resolve().parents[1]


def test_ui_action_router_contract():
    interpreter = (os.environ.get("DLUMA_TEST_LUA") or shutil.which("lua5.4")
                   or shutil.which("lua54") or shutil.which("lua"))
    if not interpreter:
        pytest.skip("Set DLUMA_TEST_LUA to a Lua 5.4 interpreter")
    result = subprocess.run(
        [interpreter, str(ROOT / "tests/fixtures/ui_actions.lua")],
        cwd=ROOT,
        text=True,
        capture_output=True,
        check=False,
    )
    assert result.returncode == 0, result.stdout + result.stderr
    assert "ui action router contract passed" in result.stdout
