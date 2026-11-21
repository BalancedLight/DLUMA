import os
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def test_real_files_and_conflicts(tmp_path: Path) -> None:
    exe = tmp_path / "checkpoint_store.exe"
    script = tmp_path / "compile.cmd"
    script.write_text(
        '@echo off\ncall tools\\setup_msvc.bat\nif errorlevel 1 exit /b 1\n'
        f'cl.exe /nologo /TC /MT /W4 /WX /D_CRT_SECURE_NO_WARNINGS /Fe"{exe}" '
        f'/Fo"{tmp_path}/" tests\\checkpoint_store_harness.c '
        'src\\game\\dlw_checkpoint_store.c src\\dlw_sha256.c\nexit /b %errorlevel%\n',
        encoding="utf-8",
    )
    build = subprocess.run(["cmd.exe", "/d", "/c", str(script)], cwd=ROOT,
                           capture_output=True, text=True, timeout=90)
    assert build.returncode == 0, build.stdout + build.stderr
    run = subprocess.run([str(exe), str(tmp_path / "slot.dlcp")],
                         capture_output=True, text=True, timeout=15)
    assert run.returncode == 0, run.stdout + run.stderr
    assert "PASS: checkpoint store" in run.stdout
    race_path = tmp_path / "race.dlcp"
    subprocess.run([str(exe), str(race_path), "seed"], check=True, timeout=10)
    writers = [subprocess.Popen([str(exe), str(race_path), "race"]) for _ in range(2)]
    assert sorted(writer.wait(timeout=10) for writer in writers) == [10, 11]
    hardlinked = tmp_path / "linked.dlcp"
    os.link(race_path, hardlinked)
    subprocess.run([str(exe), str(race_path), "probe"], check=True, timeout=10)

    # Synthetic cooperating transition owner: only this test chooses the
    # chapter slot's real OS lock. No production character backend exists.
    shared_path = tmp_path / "synthetic-shared.dlcp"
    subprocess.run([str(exe), str(shared_path), "seed"], check=True, timeout=10)
    prior = shared_path.read_bytes()
    target = tmp_path / "synthetic-target.bin"
    world = tmp_path / "synthetic-world.bin"
    target_bytes = b"durably captured target progression"
    world_bytes = b"independent current world witness"
    target.write_bytes(target_bytes)
    world.write_bytes(world_bytes)
    holder = subprocess.Popen([str(exe), str(shared_path), "hold"], stdin=subprocess.PIPE,
                              stdout=subprocess.PIPE, text=True)
    try:
        assert holder.stdout.readline().strip() == "READY"
        for action in ("race", "read", "race"):
            attempt = subprocess.run([str(exe), str(shared_path), action], timeout=10)
            assert attempt.returncode == 11
        assert shared_path.read_bytes() == prior
        assert target.read_bytes() == target_bytes
        assert world.read_bytes() == world_bytes
    finally:
        holder.stdin.write("\n")
        holder.stdin.flush()
        assert holder.wait(timeout=10) == 0
    assert subprocess.run([str(exe), str(shared_path), "race"], timeout=10).returncode == 10
    advanced = shared_path.read_bytes()
    assert int.from_bytes(advanced[12:20], "little") == 2
    assert subprocess.run([str(exe), str(shared_path), "race"], timeout=10).returncode == 11
    assert shared_path.read_bytes() == advanced
    assert target.read_bytes() == target_bytes
    assert world.read_bytes() == world_bytes
