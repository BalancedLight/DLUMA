from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]


def test_ui_text_format_native_harness(tmp_path):
    executable = tmp_path / "ui_text_format.exe"
    command = subprocess.list2cmdline([
        "cl.exe", "/nologo", "/TC", "/W4", "/WX",
        str(ROOT / "tests/ui_text_format_harness.c"),
        str(ROOT / "src/core/dlw_ui_text_format.c"),
        f"/Fe{executable}",
        f"/Fo{tmp_path}\\",
    ])
    compiled = subprocess.run(
        ["cmd.exe", "/d", "/c", "call tools\\setup_msvc.bat && " + command],
        cwd=ROOT, capture_output=True, text=True, timeout=180,
    )
    assert compiled.returncode == 0, compiled.stdout + compiled.stderr
    ran = subprocess.run([str(executable)], capture_output=True, text=True, timeout=30)
    assert ran.returncode == 0, ran.stdout + ran.stderr
    assert "UI text formatting passed" in ran.stdout
