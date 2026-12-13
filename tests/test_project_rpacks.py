from pathlib import Path
import os
import struct
import subprocess

import pytest


ROOT = Path(__file__).resolve().parents[1]
EXE = ROOT / "build/project-rpack-tests/project_rpacks.exe"


@pytest.fixture(scope="module", autouse=True)
def build():
    subprocess.run(
        ["cmd.exe", "/d", "/s", "/c", "call tools\\build_project_rpack_tests.bat"],
        cwd=ROOT,
        check=True,
    )


def project(tmp: Path, relative=("data/motion_pc.rpack", "data/model.rpack")):
    tmp.mkdir(exist_ok=True)
    for rel in relative:
        path = tmp / rel
        path.parent.mkdir(parents=True, exist_ok=True)
        # Satisfies the bounded table check only. Native registration is mocked.
        path.write_bytes(struct.pack("<4s8I", b"RP6L", 1, 0, 1, 1, 1, 8, 1, 1) + bytes(99))
    (tmp / "DLuma_RPacks.scr").write_text(
        "\n".join(f'RPack("{rel}");' for rel in relative),
        encoding="utf-8",
    )
    return tmp


def run(root: Path, mode="normal", other=None):
    return subprocess.check_output(
        [EXE, root, mode, *([other] if other else [])], cwd=ROOT, text=True
    )


def test_two_packs_retained_idempotently_and_one_project(tmp_path):
    first = project(tmp_path / "first")
    other = project(tmp_path / "second")
    output = run(first, other=other)
    assert [line for line in output.splitlines() if line.startswith("load ")] == [
        "load motion", "load model"
    ]
    assert "count 2 calls 2" in output
    assert output.count("already_processed_reopen_to_reload ") == 2
    assert output.count("other_project_reopen_required ") == 2
    assert "final calls 2" in output


@pytest.mark.parametrize("mode,expected", [("owner-lost", "owner_changed"), ("refuse-first", "stock_loader_refused")])
def test_partial_outcome_stays_exact(tmp_path, mode, expected):
    output = run(project(tmp_path), mode)
    assert f"fixture {expected} " in output
    assert "count 1 calls " in output


def test_unselected_and_absent_are_inert(tmp_path):
    assert "count 0 calls 0" in run(tmp_path)
    assert "count 0 calls 0" in run(project(tmp_path), "unselected")


def test_duplicate_platform_and_case_name_refuses_batch(tmp_path):
    output = run(project(tmp_path, ("data/tree_pc.rpack", "data/folder/TREE.rpack")))
    assert "manifest_name_conflict" in output
    assert "fixture duplicate_pack_name data/tree_pc.rpack" in output
    assert "fixture duplicate_pack_name data/folder/TREE.rpack" in output
    assert "count 0 calls 0" in output


@pytest.mark.parametrize("line", [
    'RPack("data/../model.rpack");',
    'RPack("../data/model.rpack");',
    'RPack("C:/data/model.rpack");',
    'RPack("data/NUL/model.rpack");',
    'RPack("data/folder./model.rpack");',
    'RPack("data/model.rpack:alternate");',
    'RPack("data\\\\model.rpack");',
    'RPack("data/model.rpack"); Exec("data/other.scr");',
])
def test_escape_and_executable_syntax_refused(tmp_path, line):
    (tmp_path / "DLuma_RPacks.scr").write_text(line, encoding="utf-8")
    output = run(tmp_path)
    assert "fixture manifest_syntax_refused" in output
    assert "count 0 calls 0" in output


def test_hardlink_and_damaged_pack_refused(tmp_path):
    project(tmp_path)
    original = tmp_path / "outside.rpack"
    path = tmp_path / "data/motion_pc.rpack"
    path.rename(original)
    os.link(original, path)
    (tmp_path / "data/model.rpack").write_bytes(b"RP6L")
    output = run(tmp_path)
    assert "fixture pack_path_refused data/motion_pc.rpack" in output
    assert "fixture pack_header_refused data/model.rpack" in output
    assert "count 0 calls 0" in output


def test_reparse_directory_refused(tmp_path):
    root = project(tmp_path / "project", ("data/model.rpack",))
    outside = tmp_path / "external"
    (root / "data").rename(outside)
    subprocess.run(
        ["cmd.exe", "/d", "/c", "mklink", "/J", str(root / "data"), str(outside)],
        capture_output=True,
        check=True,
    )
    output = run(root)
    assert "fixture pack_path_refused data/model.rpack" in output
    assert "count 0 calls 0" in output



def test_missing_pack_does_not_prevent_independent_pack(tmp_path):
    root = project(tmp_path)
    (root / "data/motion_pc.rpack").unlink()
    output = run(root)
    assert "fixture pack_missing data/motion_pc.rpack" in output
    assert "fixture stock_registered data/model.rpack" in output
    assert "count 1 calls 1" in output

def test_first_open_retention_survives_later_refresh_and_reopened_document(tmp_path):
    root = project(tmp_path / "selected")
    output = run(root, mode="first-open-reopen")
    assert output.count("load motion") == 1
    assert output.count("load model") == 1
    assert "refresh result 0 calls 2" in output
    assert "reopen result 0 calls 2" in output


def test_recent_scope_requires_selected_project_physical_map_and_anchor(tmp_path):
    selected = project(tmp_path / "selected")
    other = project(tmp_path / "other")
    expected = selected / "data/maps/example/example.map"
    foreign = other / "data/maps/example/example.map"
    for path in (expected, foreign):
        path.parent.mkdir(parents=True)
        path.write_bytes(b"map")
        path.with_suffix(".scr").write_bytes(b"")
    assert "recent_scope 1" in run(selected, mode="recent-scope", other=expected)
    assert "recent_scope 0" in run(selected, mode="recent-scope", other=foreign)
    expected.with_suffix(".scr").unlink()
    assert "recent_scope 0" in run(selected, mode="recent-scope", other=expected)
