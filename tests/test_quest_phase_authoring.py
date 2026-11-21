from __future__ import annotations

import hashlib
import importlib.util
import json
import os
import sys
from pathlib import Path

import pytest


ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location(
    "dluma_quest_phase_authoring", ROOT / "tools" / "dluma_quest_phase_authoring.py"
)
assert SPEC and SPEC.loader
authoring = importlib.util.module_from_spec(SPEC)
sys.modules[SPEC.name] = authoring
SPEC.loader.exec_module(authoring)


def _source(*directives: str) -> bytes:
    return ("Quest -name=<<Fixture>>\n" + "\n".join(directives) + "\n").encode()


def _xml(
    phases: list[tuple[str, int, str] | tuple[str, int, str, str]] | None = None,
) -> bytes:
    phases = phases or [("phase_one", 2, "wait guard")]
    body = "".join(
        f'<Phase type="{phase[2]}" name="{phase[0]}" '
        f'time="{phase[3] if len(phase) == 4 else "0"}" '
        f'time2p="{phase[3] if len(phase) == 4 else "0"}" '
        f'time3p="{phase[3] if len(phase) == 4 else "0"}" '
        f'time4p="{phase[3] if len(phase) == 4 else "0"}" '
        f'pxsl_line="{phase[1]}" />'
        for phase in phases
    )
    return (
        '<?xml version="1.0" encoding="UTF-8"?>'
        '<QuestsDefinitions level="fixture" pxsl_line="1">'
        '<Quest name="FixtureQuest" final="true" pxsl_line="1">'
        f"{body}</Quest></QuestsDefinitions>"
    ).encode()


def _write_fixture(tmp_path: Path, source: bytes, output: bytes) -> tuple[Path, Path, Path]:
    root = tmp_path / "project"
    quests = root / "data" / "quests"
    quests.mkdir(parents=True)
    source_path = quests / "fixture_quest.pxsl"
    output_path = quests / "fixture_quest.xml"
    source_path.write_bytes(source)
    output_path.write_bytes(output)
    return root, source_path, output_path


def _compile_with(output_bytes: bytes, calls: list[int]):
    def compile_once(_source_path: Path, output_path: Path) -> bool:
        calls.append(1)
        output_path.write_bytes(output_bytes)
        return True

    return compile_once


def test_json_limits_and_one_line_directives() -> None:
    parsed, compact = authoring.canonicalize_arguments(
        '{ "message" : "héllo", "nested" : {"value":1}}'.encode()
    )
    assert parsed["message"] == "héllo"
    assert compact == '{"message":"héllo","nested":{"value":1}}'.encode()
    with pytest.raises(authoring.QuestPhaseAuthoringError, match="duplicate"):
        authoring.canonicalize_arguments(b'{"a":1,"\\u0061":2}')
    with pytest.raises(authoring.QuestPhaseAuthoringError, match="object root"):
        authoring.canonicalize_arguments(b"[]")
    with pytest.raises(authoring.QuestPhaseAuthoringError, match="depth"):
        authoring.canonicalize_arguments(b'{"a":{"b":{"c":{"d":{"e":{"f":{"g":{"h":{}}}}}}}}}')
    with pytest.raises(authoring.QuestPhaseAuthoringError, match="UTF-8"):
        authoring.canonicalize_arguments(b'{"a":"\xff"}')

    line = (
        b',call-lua <<phase one>> -mod=<<owner.mod>> -handler=<<start>> '
        b'-arguments=<<{"key":"value"}>> -wait=0'
    )
    directives = authoring.parse_directives(line + b"\n", [])
    assert len(directives) == 1
    assert directives[0].contract_id == "owner.mod:start"
    assert directives[0].completion == "fire_and_forget"
    neutral = line.replace(b"call-lua", b"call-mod")
    neutral_directives = authoring.parse_directives(neutral + b"\n", [])
    assert neutral_directives[0].runtime_kind == "mod"
    assert authoring.lower_source(neutral + b"\n", neutral_directives) == (
        b',call-mod <<phase one>> <<owner.mod>> <<start>> <<{}>> 0\n'
    )
    assert authoring.parse_directives(
        line.replace(b'"value"', b'"raw >> token"') + b"\n", []
    )[0].arguments == {"key": "raw >> token"}
    with pytest.raises(authoring.QuestPhaseAuthoringError, match="wait"):
        authoring.parse_directives(line.replace(b"-wait=0", b"-wait=nan") + b"\n", [])



def test_canonical_raw_arguments_and_aliases() -> None:
    alias = authoring.AliasDeclaration("fade-music", "music.mod", "fade", "native")
    source = (
        b',call-mod <<Change appearance to mesmer>> -mod=example.appearance-probe '
        b'-handler=mesmer -arguments={"repeat_count":1, "nested":[{"text":"<< >> \\\""}]} -wait=0\n'
        b',fade-music <<phase two>> -arguments={ "text": ">>", "data": {"n": 1} } -wait=2.5\n'
    )
    directives = authoring.parse_directives(source, [alias])
    assert directives[0].contract_id == "example.appearance-probe:mesmer"
    assert directives[0].arguments["nested"][0]["text"] == '<< >> \"'
    assert directives[1].arguments == {"text": ">>", "data": {"n": 1}}
    assert authoring.lower_source(source, directives) == (
        b',call-mod <<Change appearance to mesmer>> <<example.appearance-probe>> <<mesmer>> <<{}>> 0\n'
        b',fade-music <<phase two>> <<{}>> 2.5\n'
    )


@pytest.mark.parametrize("arguments", [
    b'{"bad":1', b'{"bad":1}junk', b'[]', b'{"bad":1,"bad":2}',
    b'{"x":"' + b'a' * 8193 + b'"}',
])
def test_raw_arguments_reject_invalid_or_out_of_bounds(arguments: bytes) -> None:
    line = b',call-mod <<phase>> -mod=owner.mod -handler=start -arguments=' + arguments + b' -wait=0'
    with pytest.raises(authoring.QuestPhaseAuthoringError):
        authoring.parse_directives(line, [])

def test_stock_command_and_alias_collisions_leave_valid_aliases(tmp_path: Path) -> None:
    stock = tmp_path / "stock.edf"
    stock.write_text(
        ",wait name time =\n,Play-Anim name actor anim =\n", encoding="utf-8"
    )
    declarations = [
        authoring.AliasDeclaration("wait", "a.mod", "wait", "native"),
        authoring.AliasDeclaration("CALL-LUA", "a.mod", "call", "lua"),
        authoring.AliasDeclaration("fade-music", "a.mod", "fade", "native"),
        authoring.AliasDeclaration("FADE-MUSIC", "b.mod", "fade", "native"),
        authoring.AliasDeclaration("show-fx", "b.mod", "show", "lua"),
    ]
    accepted, rejected = authoring.filter_aliases(
        declarations, authoring.parse_stock_commands([stock])
    )
    assert [value.command for value in accepted] == ["show-fx"]
    assert set(rejected) == {
        "wait", "CALL-LUA", "fade-music", "FADE-MUSIC"
    }
    edf = authoring.build_edf(accepted)
    assert edf.startswith(b"# Generated by DL Universal Loader")
    assert not edf.startswith(b";")
    assert b",call-lua name mod handler arguments wait =" in edf
    assert b"# DLUMA authoring: ,call-mod <<phase_name>> -mod=mod.id -handler=handler -arguments={} -wait=0" in edf
    assert b",fade-music name arguments wait =" not in edf
    assert b"-time4p=<(,wait)>" in edf
    assert b",wait " not in edf


def test_compile_matches_exact_pxsl_line_and_emits_deterministic_sidecar(
    tmp_path: Path,
) -> None:
    source = _source(
        ',call-mod <<phase_one>> -mod=<<owner.mod>> -handler=<<start>> '
        '-arguments=<<{"key":"value","count":2}>> -wait=0',
        ',fade-music <<phase_two>> -arguments=<<{"seconds":2.5}>> -wait=2.5',
    )
    root, source_path, output_path = _write_fixture(
        tmp_path,
        source,
        _xml([
            ("phase_one", 2, "wait guard", "0"),
            ("phase_two", 3, "wait guard", "2.5"),
        ]),
    )
    aliases = [
        authoring.AliasDeclaration(
            "fade-music", "music.mod", "fade_stemmed", "native", 5
        )
    ]
    calls: list[int] = []
    result = authoring.compile_and_emit(
        source_path=source_path,
        output_path=output_path,
        project_root=root,
        aliases=aliases,
        compiler=_compile_with(
            _xml([
                ("phase_one", 2, "wait guard", "0"),
                ("phase_two", 3, "wait guard", "2.5"),
            ]),
            calls,
        ),
        provider_hashes={"owner.mod": {"manifest_sha256": "A" * 64}},
    )
    assert result == output_path.with_suffix(".dlumaq.json")
    assert calls == [1]
    first = result.read_bytes()
    document = authoring.validate_sidecar(
        sidecar_path=result, output_path=output_path, project_root=root
    )
    assert [item["quest"] for item in document["bindings"]] == [
        "FixtureQuest",
        "FixtureQuest",
    ]
    assert document["bindings"][0]["arguments"] == {"key": "value", "count": 2}
    assert document["bindings"][0]["runtime_kind"] == "mod"
    assert document["bindings"][1]["completion"] == "stock_timed_wait"
    assert document["provider_hashes_diagnostic"] == {
        "owner.mod": {"manifest_sha256": "A" * 64}
    }
    calls.clear()
    authoring.compile_and_emit(
        source_path=source_path,
        output_path=output_path,
        project_root=root,
        aliases=aliases,
        compiler=_compile_with(output_path.read_bytes(), calls),
        provider_hashes={"owner.mod": {"manifest_sha256": "A" * 64}},
    )
    assert calls == [1]
    assert result.read_bytes() == first
    assert len(first) < authoring.MAX_SIDECAR_BYTES


@pytest.mark.parametrize(
    "phases,match",
    [
        ([("phase_one", 9, "wait guard", "1")], "matched 0"),
        ([("phase_one", 2, "kill", "1")], "matched 0"),
        ([("phase_one", 2, "wait guard", "2")], "matched 0"),
        (
            [
                ("phase_one", 2, "wait guard", "1"),
                ("phase_one", 2, "wait guard", "1"),
            ],
            "matched 2",
        ),
    ],
)
def test_compile_fails_closed_on_inexact_generated_phase(
    tmp_path: Path,
    phases: list[tuple[str, int, str] | tuple[str, int, str, str]],
    match: str,
) -> None:
    source = _source(
        ',call-native <<phase_one>> -mod=<<owner.mod>> -handler=<<start>> '
        '-arguments=<<{}>> -wait=1'
    )
    root, source_path, output_path = _write_fixture(tmp_path, source, _xml(phases))
    with pytest.raises(authoring.QuestPhaseAuthoringError, match=match):
        authoring.compile_and_emit(
            source_path=source_path,
            output_path=output_path,
            project_root=root,
            aliases=[],
            compiler=_compile_with(_xml(phases), []),
        )
    assert not output_path.with_suffix(".dlumaq.json").exists()


def test_source_mutation_is_denied_or_detected(tmp_path: Path) -> None:
    source = _source(
        ',call-lua <<phase_one>> -mod=<<owner.mod>> -handler=<<start>> '
        '-arguments=<<{}>> -wait=0'
    )
    root, source_path, output_path = _write_fixture(tmp_path, source, _xml())
    mutation_denied = False

    def mutating_compiler(_source: Path, output: Path) -> bool:
        nonlocal mutation_denied
        try:
            source_path.write_bytes(source + b"; replaced\n")
        except OSError:
            mutation_denied = True
        output.write_bytes(_xml())
        return True

    try:
        result = authoring.compile_and_emit(
            source_path=source_path,
            output_path=output_path,
            project_root=root,
            aliases=[],
            compiler=mutating_compiler,
        )
    except authoring.QuestPhaseAuthoringError as exc:
        assert "changed during compilation" in str(exc)
        assert not output_path.with_suffix(".dlumaq.json").exists()
    else:
        assert mutation_denied
        assert result and result.is_file()


def test_stale_xml_hash_and_changed_binding_fail_runtime_validation(tmp_path: Path) -> None:
    source = _source(
        ',call-native <<phase_one>> -mod=<<owner.mod>> -handler=<<start>> '
        '-arguments=<<{"nul":"\\u0000"}>> -wait=1'
    )
    xml = _xml([("phase_one", 2, "wait guard", "1")])
    root, source_path, output_path = _write_fixture(tmp_path, source, xml)
    sidecar = authoring.compile_and_emit(
        source_path=source_path,
        output_path=output_path,
        project_root=root,
        aliases=[],
        compiler=_compile_with(xml, []),
    )
    assert sidecar
    document = authoring.validate_sidecar(
        sidecar_path=sidecar, output_path=output_path, project_root=root
    )
    assert document["bindings"][0]["arguments"]["nul"] == "\x00"
    output_path.write_bytes(xml + b"\n")
    with pytest.raises(authoring.QuestPhaseAuthoringError, match="XML hash"):
        authoring.validate_sidecar(
            sidecar_path=sidecar, output_path=output_path, project_root=root
        )

    output_path.write_bytes(xml)
    tampered = json.loads(sidecar.read_text(encoding="utf-8"))
    tampered["bindings"][0]["arguments"]["added"] = True
    sidecar.write_text(json.dumps(tampered, separators=(",", ":")), encoding="utf-8")
    with pytest.raises(authoring.QuestPhaseAuthoringError, match="hash"):
        authoring.validate_sidecar(
            sidecar_path=sidecar, output_path=output_path, project_root=root
        )


def test_root_escape_and_reparse_paths_fail_closed(tmp_path: Path) -> None:
    source = _source(
        ',call-lua <<phase_one>> -mod=<<owner.mod>> -handler=<<start>> '
        '-arguments=<<{}>> -wait=0'
    )
    root, source_path, output_path = _write_fixture(tmp_path, source, _xml())
    outside = tmp_path / "outside.xml"
    outside.write_bytes(_xml())
    with pytest.raises(authoring.QuestPhaseAuthoringError, match="escapes project root"):
        authoring.compile_and_emit(
            source_path=source_path,
            output_path=outside,
            project_root=root,
            aliases=[],
            compiler=lambda _source, _output: True,
        )

    link = root / "linked-source.pxsl"
    try:
        link.symlink_to(source_path)
    except OSError:
        return
    compiler_calls: list[tuple[Path, Path]] = []

    def compiler(input_path: Path, emitted_path: Path) -> bool:
        compiler_calls.append((input_path, emitted_path))
        return True

    with pytest.raises(authoring.QuestPhaseAuthoringError, match="reparse"):
        authoring.compile_and_emit(
            source_path=link,
            output_path=output_path,
            project_root=root,
            aliases=[],
            compiler=compiler,
        )
    assert not compiler_calls


def test_no_custom_directives_remove_only_owned_stale_sidecar(tmp_path: Path) -> None:
    root, source_path, output_path = _write_fixture(
        tmp_path, b"Quest -name=<<Fixture>>\n,wait <<ordinary>> 1 1 1 1\n", _xml([])
    )
    sidecar = output_path.with_suffix(".dlumaq.json")
    sidecar.write_text(
        json.dumps({"schema": authoring.SCHEMA, "generated_by": authoring.GENERATED_BY}),
        encoding="utf-8",
    )
    assert (
        authoring.compile_and_emit(
            source_path=source_path,
            output_path=output_path,
            project_root=root,
            aliases=[],
            compiler=_compile_with(_xml([]), []),
        )
        is None
    )
    assert not sidecar.exists()

    sidecar.write_text('{"owner":"someone-else"}', encoding="utf-8")
    authoring.compile_and_emit(
        source_path=source_path,
        output_path=output_path,
        project_root=root,
        aliases=[],
        compiler=_compile_with(_xml([]), []),
    )
    assert sidecar.read_text(encoding="utf-8") == '{"owner":"someone-else"}'


def test_stock_edf_is_never_modified(tmp_path: Path) -> None:
    stock = tmp_path / "stock.edf"
    stock.write_bytes(b",wait name time =\r\n")
    before = hashlib.sha256(stock.read_bytes()).digest()
    aliases, _ = authoring.filter_aliases([], authoring.parse_stock_commands([stock]))
    assert authoring.build_edf(aliases)
    assert hashlib.sha256(stock.read_bytes()).digest() == before


def test_quest_editor_adapter_intercepts_plugin_load_before_initialize() -> None:
    source = (ROOT / "src" / "dlw_quest_editor.c").read_text(encoding="utf-8")
    assert "DLUMA_EDITOR_LOAD_LIBRARY_IAT_RVA 0x011457D0UL" in source
    assert "dluma_quest_editor_find_load_library_iat" in source
    assert "dluma_quest_editor_load_library_hook" in source
    assert 'dluma_stricmp(import_name, "LoadLibraryA")' in source
    assert "dluma_quest_editor_install_module(module)" in source
    assert "before plugin InitializeMe" in source
    assert "DEFERRED_STABLE" not in source
    assert "deferred_worker" not in source
    assert "dluma_quest_editor_callbacks_drained" in source


def test_quest_editor_validates_generated_definition_and_reports_lock_stage() -> None:
    editor = (ROOT / "src" / "dlw_quest_editor.c").read_text(encoding="utf-8")
    authoring = (ROOT / "src" / "dlw_quest_authoring.c").read_text(
        encoding="utf-8"
    )

    assert "dluma_quest_editor_validate_loaded_definition" in editor
    assert "count_after != count_before + 1U" in editor
    assert "parse_state + 160U" in editor
    assert "definition + 112U" in editor
    assert "quest_editor_definition_published_count" in editor
    assert "quest_editor_definition_macro_name" in editor
    assert "macro_entries + (SIZE_T)index * 48U" in editor
    assert "3U +\n        g_dluma_quest_editor.accepted_alias_count" in editor
    assert "quest_compile_source_raw" in editor
    assert "quest_compile_source_resolved" in editor
    assert "quest_compile_lowered_source" in editor
    assert "quest_compile_lowered_sha256" in editor
    assert "dluma_quest_authoring_compiler_source(transaction)" in editor
    assert "dluma_editor_quest_native_filename_from_utf8" in editor
    assert "quest source could not be locked without write/delete sharing" in authoring
    assert "quest source file identity is invalid or ambiguous" in authoring
    assert "quest source is outside the authoritative project" in authoring
    assert "compiled output parent escapes the authoritative project" in authoring
    assert "dluma_quest_authoring_create_lowered_source" in authoring
    assert "GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ" in authoring
    assert "CREATE_NEW, FILE_ATTRIBUTE_NORMAL" in authoring
    assert "information.nNumberOfLinks != 1U" in authoring
    assert "dluma_quest_phase_build_compiler_line" in authoring
    assert "DeleteFileW(transaction->lowered_path)" in authoring


def test_live_editor_paths_are_resolved_against_validated_physical_roots() -> None:
    editor = (ROOT / "src" / "dlw_quest_editor.c").read_text(encoding="utf-8")
    launch = (ROOT / "src" / "dlw_editor_launch.c").read_text(encoding="utf-8")
    authoring = (ROOT / "src" / "dlw_quest_authoring.c").read_text(encoding="utf-8")

    assert 'L"DW\\\\Data\\\\Quests\\\\_underlay"' in editor
    assert "dluma_quest_editor_resolve_stock_path" in editor
    assert "dluma_editor_quest_resolve_compile_paths" in editor
    assert "dluma_quest_authoring_prepare_for_project" in editor
    assert "player_approval_valid" not in editor
    assert "requested_host_flags" not in editor
    assert "dluma_editor_derive_player_directory" in launch
    assert "dluma_project_map_anchor_is_contained(selected_project, map_name)" in launch
    assert "dluma_find_project_for_map" not in launch
    assert "source_after_sha256" in authoring
    assert "transaction->source_sha256" in authoring


@pytest.mark.skipif(os.name != "nt", reason="Windows file sharing contract")
def test_lowered_source_allows_compiler_reads_and_denies_mutation(tmp_path: Path) -> None:
    import ctypes
    from ctypes import wintypes
    import subprocess

    source = (ROOT / "src/dlw_quest_authoring.c").read_text(encoding="utf-8")
    start = source.index("static int dluma_quest_authoring_lock_compiler_source(")
    end = source.index("\nstatic int dluma_quest_authoring_create_lowered_source(", start)
    helper = source[start:end].replace("static int", "__declspec(dllexport) int", 1)
    harness = tmp_path / "source_lock.c"
    harness.write_text('#include "dlw_win32.h"\n' + helper, encoding="utf-8")
    build = tmp_path / "build.bat"
    build.write_text(
        '@echo off\n'
        f'call "{ROOT / "tools/setup_msvc.bat"}" || exit /b 1\n'
        f'cd /d "{tmp_path}"\n'
        f'cl /nologo /LD /W4 /WX /I"{ROOT / "src"}" source_lock.c '
        '/link kernel32.lib /out:source_lock.dll\n',
        encoding="utf-8",
    )
    subprocess.run(["cmd.exe", "/d", "/c", str(build)], check=True,
                   capture_output=True, text=True, timeout=90)
    library = ctypes.CDLL(str(tmp_path / "source_lock.dll"))
    transfer = library.dluma_quest_authoring_lock_compiler_source
    transfer.argtypes = [ctypes.POINTER(wintypes.HANDLE)]
    transfer.restype = wintypes.BOOL
    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel.CreateFileW.argtypes = [wintypes.LPCWSTR, wintypes.DWORD, wintypes.DWORD,
                                  ctypes.c_void_p, wintypes.DWORD, wintypes.DWORD,
                                  wintypes.HANDLE]
    kernel.CreateFileW.restype = wintypes.HANDLE
    kernel.CloseHandle.argtypes = [wintypes.HANDLE]
    kernel.CloseHandle.restype = wintypes.BOOL
    invalid = wintypes.HANDLE(-1).value
    path = tmp_path / "lowered.pxsl"
    path.write_bytes(b"Quest -name=<<Fixture>>\n")
    read, write, delete, share_read = 0x80000000, 0x40000000, 0x10000, 1

    def open_file(access: int, sharing: int = share_read):
        return kernel.CreateFileW(str(path), access, sharing, None, 3, 0x80, None)

    handle = wintypes.HANDLE(open_file(read | write))
    assert handle.value != invalid
    try:
        # Reproduce the bug before transferring the production handle.
        assert open_file(read) == invalid
        assert ctypes.get_last_error() == 32
        assert transfer(ctypes.byref(handle))
        reader = open_file(read)
        assert reader != invalid
        kernel.CloseHandle(reader)
        # Even a caller willing to share everything cannot mutate this source.
        for access in (write, delete):
            assert open_file(access, 7) == invalid
            assert ctypes.get_last_error() == 32
        assert path.read_bytes() == b"Quest -name=<<Fixture>>\n"
    finally:
        kernel.CloseHandle(handle)
