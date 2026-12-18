import subprocess
import sys
from pathlib import Path

import pytest


SCRIPT = Path(__file__).resolve().parents[1] / "tools" / "prepare_build_directories.py"


def paths(root):
    return {
        "int": root / "build/obj/msvc/Release",
        "out": root / "bin/x64/Release",
        "package": root / "build/package/Release",
        "quest-graph": root / "build/quest-graph/Release",
        "editor-wiki": root / "build/editor-wiki/Release",
        "editor-git": root / "build/editor-git/Release",
        "editor-theme": root / "build/editor-theme/Release",
    }


def run(root, mode, values):
    cmd = [sys.executable, str(SCRIPT), "--project-dir", str(root),
           "--configuration", "Release", "--mode", mode]
    for name, path in values.items():
        cmd += [f"--{name}-dir", str(path)]
    return subprocess.run(cmd, text=True, capture_output=True)


def test_reset_staging_and_custom_native_are_independent(tmp_path):
    values = paths(tmp_path)
    values["int"] = tmp_path / "custom-objects"
    for path in values.values():
        path.mkdir(parents=True)
        (path / "sentinel").write_text("keep")
    result = run(tmp_path, "reset-staging", values)
    assert result.returncode == 0, result.stderr
    assert (values["int"] / "sentinel").exists()
    assert (values["out"] / "sentinel").exists()
    assert values["package"].is_dir() and values["editor-theme"].is_dir()
    assert all(not (values[name] / "sentinel").exists() for name in list(values)[2:])
    result = run(tmp_path, "clean-native", values)
    assert result.returncode == 0, result.stderr
    assert (values["int"] / "sentinel").exists()
    assert not values["out"].exists()


@pytest.mark.parametrize("override", ["package", "editor-git", "out", "int"])
def test_invalid_paths_fail_before_deletion(tmp_path, override):
    values = paths(tmp_path)
    values["package"].mkdir(parents=True)
    sentinel = values["package"] / "sentinel"
    sentinel.write_text("keep")
    if override in ("int", "out"):
        values[override] = values["package"] / "nested"
    else:
        values[override] = tmp_path
    result = run(tmp_path, "reset-staging", values)
    assert result.returncode != 0
    assert sentinel.read_text() == "keep"


def test_reparse_path_rejected_before_cleanup(tmp_path):
    values = paths(tmp_path)
    values["package"].mkdir(parents=True)
    sentinel = values["package"] / "sentinel"
    sentinel.write_text("keep")
    target = tmp_path / "elsewhere"
    target.mkdir()
    link = tmp_path / "build/editor-git"
    try:
        link.symlink_to(target, target_is_directory=True)
    except OSError:
        pytest.skip("directory symlinks unavailable")
    result = run(tmp_path, "reset-staging", values)
    assert result.returncode != 0
    assert sentinel.exists()


def test_missing_directories_validate(tmp_path):
    result = run(tmp_path, "validate", paths(tmp_path))
    assert result.returncode == 0, result.stderr


def test_staging_validation_precedes_native_clean(tmp_path):
    values = paths(tmp_path)
    values["out"].mkdir(parents=True)
    sentinel = values["out"] / "existing.mod"
    sentinel.write_text("keep")
    values["editor-theme"] = tmp_path / "unrelated"
    result = run(tmp_path, "clean-native", values)
    assert result.returncode != 0
    assert sentinel.read_text() == "keep"


def test_manifest_reports_stale_source_object_without_removing_it(tmp_path):
    project = tmp_path / "project.vcxproj"
    project.write_text(
        '<Project xmlns="http://schemas.microsoft.com/developer/msbuild/2003">'
        '<ItemGroup><ClCompile Include="current.c" /></ItemGroup></Project>'
    )
    (tmp_path / "current.obj").write_bytes(b"current")
    stale = tmp_path / "removed.obj"
    stale.write_bytes(b"stale")
    result = subprocess.run(
        [sys.executable, str(SCRIPT.with_name("verify_msvc_object_manifest.py")),
         "--project", str(project), "--object-dir", str(tmp_path)],
        capture_output=True, text=True,
    )
    assert result.returncode != 0
    assert "removed.obj" in result.stderr and "Clean or Rebuild" in result.stderr
    assert stale.read_bytes() == b"stale"
