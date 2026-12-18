from __future__ import annotations

import importlib.util
import json
import re
import subprocess
import sys
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location(
    "quest_sidecar_interop_authoring", ROOT / "tools/dluma_quest_phase_authoring.py"
)
assert SPEC and SPEC.loader
authoring = importlib.util.module_from_spec(SPEC)
sys.modules[SPEC.name] = authoring
SPEC.loader.exec_module(authoring)


@pytest.fixture(scope="module")
def parser_exe(tmp_path_factory: pytest.TempPathFactory) -> Path:
    build = tmp_path_factory.mktemp("sidecar-parser")
    exe = build / "parser.exe"
    cmd = build / "compile.cmd"
    utility = (ROOT / "src/dlw_util.c").read_text(encoding="utf-8")
    names = (
        "dluma_ascii_lower", "dluma_wascii_lower", "dluma_stricmp", "dluma_wstricmp",
        "dluma_str_copy", "dluma_wstr_copy", "dluma_wstr_append",
        "dluma_alloc", "dluma_free", "dluma_utf8_to_wide", "dluma_wide_to_utf8",
    )
    functions = []
    for name in names:
        match = re.search(
            r"(?m)^(?:char|WCHAR|int|void|void\*)\s+" + name + r"\([^;]*?\)\s*\{",
            utility,
        )
        assert match, name
        opening = utility.index("{", match.start())
        depth = 1
        position = opening + 1
        while depth:
            depth += (utility[position] == "{") - (utility[position] == "}")
            position += 1
        functions.append(utility[match.start():position])
    support = build / "support.c"
    support.write_text(
        '#include "' + (ROOT / "src/dlw_common.h").as_posix() + '"\n' +
        "\n\n".join(functions), encoding="utf-8",
    )
    cmd.write_text(
        "@echo off\ncall tools\\setup_msvc.bat\nif errorlevel 1 exit /b 1\n"
        f'cl /nologo /TC /MT /O2 /Oi- /Gy /W4 /wd4505 /Fe"{exe}" /Fo"{build}\\\\" '
        "tests\\quest_sidecar_parser_fake_harness.c src\\core\\dlw_json_reader.c "
        f'src\\core\\dlw_quest_phase.c src\\dlw_sha256.c "{support}" '
        "src\\dlw_path_security.c src\\dlw_project_owner_identity.c "
        "/link /OPT:REF kernel32.lib user32.lib\nexit /b %errorlevel%\n",
        encoding="utf-8",
    )
    result = subprocess.run(["cmd", "/d", "/c", str(cmd)], cwd=ROOT, capture_output=True, text=True, timeout=90)
    assert result.returncode == 0, result.stdout + result.stderr
    return exe


def run_parser(exe: Path, root: Path, sidecar: Path) -> str:
    result = subprocess.run([str(exe), str(root), str(sidecar)], capture_output=True, text=True, timeout=20)
    assert result.returncode == 0, result.stdout + result.stderr
    return result.stdout.strip()


def create_sidecar(root: Path) -> tuple[Path, Path, Path]:
    quest = root / "data/quests/fixture"
    quest.mkdir(parents=True)
    source = quest / "fixture.pxsl"
    output = quest / "fixture_quest.xml"
    source.write_text(
        'Quest -name=<<Fixture>>\n'
        ',call-mod <<switch>> -mod=fixture.mod -handler=sample '
        '-arguments={"label":"before"} -wait=0.25\n',
        encoding="utf-8",
    )
    xml = (
        '<QuestsDefinitions level="fixture"><Quest name="FixtureQuest">'
        '<Phase type="wait guard" name="switch" pxsl_line="2" '
        'time="0.25" time2p="0.25" time3p="0.25" time4p="0.25" />'
        '</Quest></QuestsDefinitions>'
    ).encode()
    def compile_once(_source: Path, destination: Path) -> bool:
        destination.write_bytes(xml)
        return True
    result = authoring.compile_and_emit(
        source_path=source, output_path=output, project_root=root,
        aliases=[], compiler=compile_once,
    )
    assert result is not None
    return source, output, result


def rewrite(path: Path, value: dict) -> None:
    path.write_text(json.dumps(value, ensure_ascii=False, separators=(",", ":")), encoding="utf-8")


def test_staged_magic_story_exposes_nine_native_parser_routes(tmp_path: Path, parser_exe: Path) -> None:
    root = tmp_path / "magic-story"
    staged = subprocess.run(
        [sys.executable, str(ROOT / "tools/stage_magic_story_trial.py"), str(root)],
        cwd=ROOT, capture_output=True, text=True, timeout=20,
    )
    assert staged.returncode == 0, staged.stdout + staged.stderr
    sidecar = root / "data/quests/dluma_api_lab/dluma_magic_session1_quest.dlumaq.json"
    assert run_parser(parser_exe, root, sidecar) == "header=1 full=1 owned=1 inventory=1 load=1 count=9"


def test_real_runtime_loads_both_authors_and_rejects_tampering(
    tmp_path: Path, parser_exe: Path
) -> None:
    root = tmp_path / "project"
    source, output, sidecar = create_sidecar(root)
    doc = json.loads(sidecar.read_text(encoding="utf-8"))
    assert doc["generated_by"] == "dluma"
    expected = "header=1 full=1 owned=1 inventory=1 load=1 count=1"
    assert run_parser(parser_exe, root, sidecar) == expected
    assert authoring.validate_sidecar(sidecar_path=sidecar, output_path=output, project_root=root)

    doc["generated_by"] = "dl-universal-loader"
    rewrite(sidecar, doc)
    assert run_parser(parser_exe, root, sidecar) == expected
    assert authoring.validate_sidecar(sidecar_path=sidecar, output_path=output, project_root=root)

    doc["generated_by"] = "dluma"
    if sys.platform == "win32":
        for section in ("source", "output"):
            doc[section]["path"] = "\\\\?\\" + doc[section]["path"]
            doc[section]["sha256"] = doc[section]["sha256"].lower()
        doc["bindings"][0]["binding_hash"] = doc["bindings"][0]["binding_hash"].lower()
        rewrite(sidecar, doc)
        assert run_parser(parser_exe, root, sidecar) == expected
        assert authoring.validate_sidecar(sidecar_path=sidecar, output_path=output, project_root=root)

    doc["generated_by"] = "other"
    rewrite(sidecar, doc)
    assert run_parser(parser_exe, root, sidecar) == "header=0 full=0 owned=0 inventory=0 load=0 count=0"
    with pytest.raises(authoring.QuestPhaseAuthoringError, match="ownership"):
        authoring.validate_sidecar(sidecar_path=sidecar, output_path=output, project_root=root)

    doc["generated_by"] = "dluma"
    doc["bindings"][0]["arguments"]["label"] = "altered"
    rewrite(sidecar, doc)
    assert run_parser(parser_exe, root, sidecar) == "header=1 full=0 owned=1 inventory=1 load=0 count=0"
    with pytest.raises(authoring.QuestPhaseAuthoringError, match="hash"):
        authoring.validate_sidecar(sidecar_path=sidecar, output_path=output, project_root=root)

    doc["bindings"][0]["arguments"]["label"] = "before"
    rewrite(sidecar, doc)
    source.write_bytes(source.read_bytes() + b"\n")
    assert run_parser(parser_exe, root, sidecar) == "header=1 full=1 owned=1 inventory=0 load=0 count=0"


@pytest.mark.parametrize("marker", ["dluma", "dl-universal-loader"])
def test_stale_cleanup_recognizes_both_loader_generators(tmp_path: Path, marker: str) -> None:
    root = tmp_path / "project"
    source, output, sidecar = create_sidecar(root)
    value = json.loads(sidecar.read_text(encoding="utf-8"))
    value["generated_by"] = marker
    rewrite(sidecar, value)
    source.write_text('Quest -name=<<Fixture>>\n,wait <<ordinary>> 1\n', encoding="utf-8")
    assert authoring.compile_and_emit(
        source_path=source, output_path=output, project_root=root, aliases=[],
        compiler=lambda _source, _output: True,
    ) is None
    assert not sidecar.exists()
