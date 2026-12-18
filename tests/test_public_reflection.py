from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]


def test_reflection_public_bindings():
    completed = subprocess.run(
        ["cmd.exe", "/d", "/s", "/c", r"call tests\run_reflection_offline.bat"],
        cwd=ROOT, text=True, capture_output=True, timeout=180,
    )
    assert completed.returncode == 0, completed.stdout + completed.stderr
    for scenario in ("native SDK service and example", "Lua reflection example",
                     "Lua reflection ok", "Lua reflection denied",
                     "Lua reflection wrong_thread", "Lua reflection foreign_handle",
                     "Lua reflection unsupported_capability", "Lua reflection stale_handle",
                     "Lua reflection same_generation", "Lua reflection invalid_host_snapshot"):
        assert f"PASS {scenario}" in completed.stdout
