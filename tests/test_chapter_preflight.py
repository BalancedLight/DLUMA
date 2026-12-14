"""Advisory authoring preflight against real compiled sidecar format."""
import hashlib
import json
import subprocess
import sys

import unittest
from pathlib import Path
from tempfile import TemporaryDirectory

from tools import custom_map_save as saves
from tools import dluma_quest_phase_authoring as authoring


def authored(tmp_path):
    root = tmp_path.resolve(strict=True) / 'My Workshop Map'
    level = root / 'data/maps/arena/arena.map'
    level.parent.mkdir(parents=True)
    level.write_bytes(b'fake geometry')
    quests = root / 'data/quests/arena'
    quests.mkdir(parents=True)
    invoke = quests / 'arena_invoke.scr'
    invoke.write_text('QuestStage("arrival","Expedition","Camp")\n'
                      'QuestStage("bridge","Expedition","BridgeEntry")\n')
    source = quests / 'finale_quest.pxsl'
    output = quests / 'finale_quest.xml'
    sidecar = authoring.sidecar_path_for(output)

    def emit(*, checkpoint='bridge', label='Bridge', args=None, reached='RecordBridge',
             quest='Expedition', runtime='mod', handler='save', include_reached=True,
             entry='BridgeEntry', native_wait=False):
        if args is None:
            args = json.dumps({'checkpoint': checkpoint, 'chapter': label})
        source.write_text(f',call-{runtime} <<{reached}>> -mod=dluma.chapters '
                          f'-handler={handler} -arguments={args} -wait=0\n', encoding='utf-8')
        phase = (f'<Phase name="{reached}" type="wait guard" pxsl_line="1" '
                 f'time="0" time2p="0" time3p="0" time4p="0"/>' if include_reached else '')
        output.write_text(f'<QuestsDefinitions><Quest name="{quest}">'
                          f'<Phase name="Camp"/><Phase name="Unused"/><Phase name="{entry}"/>{phase}'
                          f'</Quest></QuestsDefinitions>', encoding='utf-8')
        directive, = authoring.parse_directives(source.read_bytes(), [])
        artifact = authoring.build_sidecar(
            source_path=source, source_sha256=hashlib.sha256(source.read_bytes()).hexdigest(),
            output_path=output, output_sha256=hashlib.sha256(output.read_bytes()).hexdigest(),
            matches=[(directive, quest)])
        if native_wait:
            # The stock Editor emits a raw zero, while Python emits 0.0.
            document = json.loads(artifact)
            row, = document["bindings"]
            row.pop("binding_hash")
            row["wait"] = 0
            native_bytes = json.dumps(row, ensure_ascii=False, separators=(",", ":")).encode()
            row["binding_hash"] = hashlib.sha256(native_bytes).hexdigest().upper()
            artifact = json.dumps(document, ensure_ascii=False, separators=(",", ":")).encode()
        sidecar.write_bytes(artifact)

    emit()
    return root, invoke, source, output, sidecar, emit


def joins(authored):
    root, _, _, _, _, _ = authored
    rows = saves.preflight_chapters(root, 'arena')
    assert [(r.stage_index, r.checkpoint, r.entry_phase, r.save_phases) for r in rows] == [
        (0, 'arrival', 'Camp', ()),
        (1, 'bridge', 'BridgeEntry', ('RecordBridge',)),
    ]


def command(authored):
    root, _, _, _, _, _ = authored
    before = {p: p.read_bytes() for p in root.rglob('*') if p.is_file()}
    process = subprocess.run([sys.executable, saves.__file__, 'preflight', '--project',
                              str(root), '--map', 'ARENA'], capture_output=True, text=True)
    assert process.returncode == 0, process.stderr
    assert 'arrival' in process.stdout and 'entry only' in process.stdout
    assert 'bridge' in process.stdout and 'RecordBridge' in process.stdout
    assert 'not a Player or Retry test' in process.stdout
    assert {p: p.read_bytes() for p in root.rglob('*') if p.is_file()} == before


CASES = [
    ('absent', 'no built-in save marker'),
    ('source_stale', 'quest source hash'),
    ('xml_stale', 'compiled XML hash'),
    ('unknown_stage', 'no matching QuestStage'),
    ('missing_stage', 'restart phase'),
    ('missing_marker_phase', 'wait-guard'),
    ('bad_arguments', 'checkpoint arguments'),
    ('bad_label', 'checkpoint arguments'),
    ('duplicate_marker', 'save marker must resolve exactly once'),
    ('wrong_runtime', 'no built-in save marker'),
    ('wrong_quest', 'same quest'),
    ('duplicate_stage', 'restart phase'),
    ('orphan', 'no matching compiled quest XML'),
]

def check_error(test, authored, kind, expected):
    root, invoke, source, output, sidecar, emit = authored
    if kind == 'absent':
        sidecar.unlink()
    elif kind == 'source_stale':
        source.write_text('// Rewritten since compilation\n')
    elif kind == 'xml_stale':
        output.write_text('<ChangedSinceCompilation/>')
    elif kind == 'unknown_stage':
        emit(checkpoint='old_bridge')
    elif kind == 'missing_stage':
        emit(entry='RenamedEntry')
    elif kind == 'missing_marker_phase':
        emit(include_reached=False)
    elif kind == 'bad_arguments':
        emit(args='{"checkpoint":"bridge","extra":true}')
    elif kind == 'bad_label':
        emit(label='contains\x7fcontrol')
    elif kind == 'duplicate_marker':
        emit(reached='Unused')
    elif kind == 'wrong_runtime':
        emit(runtime='lua')
    elif kind == 'wrong_quest':
        invoke.write_text('QuestStage("bridge","Other","OtherEntry")\n')
        (output.parent/'other_quest.xml').write_text(
            '<QuestsDefinitions><Quest name="Other"><Phase name="OtherEntry"/></Quest>'
            '</QuestsDefinitions>')
    elif kind == 'duplicate_stage':
        (output.parent/'other_quest.xml').write_text(
            '<QuestsDefinitions><Quest name="Expedition">'
            '<Phase name="BridgeEntry"/></Quest></QuestsDefinitions>')
    else:
        output.rename(output.parent/'Moved_quest.xml')
    with test.assertRaisesRegex(ValueError, expected):
        saves.preflight_chapters(root, 'arena')

class ChapterPreflightTests(unittest.TestCase):
    def test_exact_marker_joins_a_different_entry_phase(self):
        with TemporaryDirectory() as directory:
            joins(authored(Path(directory)))

    def test_cli_operates_without_a_save_and_preserves_project_bytes(self):
        with TemporaryDirectory() as directory:
            command(authored(Path(directory)))

    def test_broken_authoring_is_actionable(self):
        for kind, expected in CASES:
            with self.subTest(kind=kind), TemporaryDirectory() as directory:
                check_error(self, authored(Path(directory)), kind, expected)

    def test_editor_integer_wait_and_utf8_chapter_label_are_accepted(self):
        with TemporaryDirectory() as directory:
            root, _, _, _, _, emit = authored(Path(directory))
            emit(native_wait=True, label="Traversée")
            assert saves.preflight_chapters(root, "arena")[1].save_phases == ("RecordBridge",)
