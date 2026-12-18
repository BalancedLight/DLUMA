"""Exercise the owned inventory through its interactive command interface."""

import os
from pathlib import Path
import shutil
import subprocess
from threading import Timer

import pytest


ROOT = Path(__file__).resolve().parents[1]


def test_owned_inventory_commands():
    lua = (os.environ.get("DLUMA_TEST_LUA") or shutil.which("lua5.4")
           or shutil.which("lua54") or shutil.which("lua"))
    if not lua:
        pytest.skip("Set DLUMA_TEST_LUA to a Lua 5.4 interpreter")

    # Instance identifiers are returned by give, so exchange commands with
    # the same live process rather than assuming an implementation detail.
    process = subprocess.Popen(
        [lua, "-e", "io.stdout:setvbuf('no'); dofile('examples/owned-secondary-inventory/main.lua')"],
        cwd=ROOT, text=True, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
    )
    watchdog = Timer(20, process.kill)
    watchdog.start()

    def command(text, expected):
        process.stdin.write(text + "\n")
        process.stdin.flush()
        line = process.stdout.readline().rstrip("\n")
        assert line.startswith(expected), (text, line, expected)
        return line

    try:
        knife = command("give knife 1 damage137", "give ok ").split()[-1]
        assert command(f"equip 4 {knife}", "equip ok ")
        throwable = command("give throwable 2 ordinary", "give ok ").split()[-1]
        assert command(f"equip 1 {throwable}", "equip ok ")
        spare = command("give spare 1 sparedata", "give ok ").split()[-1]
        assert command("claim wand unlimited", "claim ok ")
        assert command("checkpoint training", "checkpoint training")
        for action in ("drop 4", "unequip 4", "move 4 2", "move 1 4"):
            assert command(action, "error secondary_slot_reserved")
        assert command(f"equip 4 {spare}", "error secondary_slot_reserved")
        assert command("use 4", "used wand ").endswith(" 1 false")
        assert command("use 4", "used wand ").endswith(" 1 false")
        assert command("use 1", "used throwable ").endswith(" 1 true")
        assert command("upgrade wand2", "upgrade ok ")
        assert command("continue other 1", "error unknown_checkpoint")
        assert command("continue training 1", "continued true")
        assert command("continue training 1", "continued false")
        assert command("release", "release ok ")
        assert command("release", "release ok ")
        assert command("move 1 2", "move ok ")
        assert command("unequip 2", f"unequip ok throwable {throwable} 2")
        assert command(f"equip 3 {throwable}", "equip ok ")
        assert command("drop 3", f"drop ok throwable {throwable} 2")
        process.stdin.write("inspect\nquit\n")
        process.stdin.flush()
        output, error = process.communicate(timeout=20)
        assert process.returncode == 0, error
        assert f"slot 4 knife {knife} 1 damage137" in output
        assert "wand" not in output
    finally:
        watchdog.cancel()
        if process.poll() is None:
            process.kill()
            process.wait(timeout=5)
