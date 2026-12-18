import subprocess
import sys
import tempfile
import unittest
import copy
import os
import shutil
import xml.etree.ElementTree as ET
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
STAGER = ROOT / 'tools' / 'stage_magic_story_trial.py'
PACKAGE = ROOT / 'tools' / 'validate_mod_package.py'
QUEST_TOOL = ROOT / 'tools' / 'dluma_quest_phase_authoring.py'
SAMPLE = ROOT / 'examples' / 'magic-story-trial'
sys.path.insert(0, str(ROOT / 'tools'))
from stage_magic_story_trial import ROUTES, validate_checkpoint_route, validate_equipment_assets


def run(*args):
    return subprocess.run([sys.executable, *map(str, args)], cwd=ROOT,
                          text=True, capture_output=True, check=False)


class StageMagicStoryTrialTests(unittest.TestCase):
    def test_staged_project_authored_lesson_and_checkpoint_replay(self):
        lua = (os.environ.get('DLUMA_TEST_LUA') or shutil.which('lua5.4')
               or shutil.which('lua54') or shutil.which('lua'))
        if not lua:
            self.skipTest('Set DLUMA_TEST_LUA to a Lua 5.4 interpreter')
        version = subprocess.run(
            [lua, '-e', 'assert(_VERSION == "Lua 5.4")'],
            cwd=ROOT, text=True, capture_output=True, check=False, timeout=20)
        if version.returncode != 0:
            if os.environ.get('DLUMA_TEST_LUA'):
                self.fail('DLUMA_TEST_LUA must identify Lua 5.4: ' + version.stderr)
            self.skipTest('A Lua 5.4 interpreter is required')
        with tempfile.TemporaryDirectory() as tmp:
            project = Path(tmp) / 'project'
            staged = subprocess.run(
                [sys.executable, str(STAGER), str(project)], cwd=ROOT,
                text=True, capture_output=True, check=False, timeout=20)
            self.assertEqual(staged.returncode, 0, staged.stdout + staged.stderr)
            package = project / 'data/scripts/lua/project/example.magic-story-proof'
            result = subprocess.run(
                [lua, str(ROOT / 'tests/fixtures/magic_trial_inventory_session.lua'), str(package)],
                cwd=ROOT, text=True, capture_output=True, check=False, timeout=20)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn('PASS authored lesson and project checkpoint replay', result.stdout)

    def test_equipment_tiers_require_distinct_declared_items_and_one_first_tier_grant(self):
        spec = (SAMPLE / 'equipment_tiers.lua').read_text(encoding='utf-8')
        inventory = (SAMPLE / 'inventory/trial_wand.scr').read_text(encoding='utf-8')
        xml = (SAMPLE / 'quest/dluma_magic_session1_quest.xml').read_bytes()
        self.assertEqual(validate_equipment_assets(spec, inventory, xml),
                         ('DlumaRepeatCastTrial', 'DlumaRepeatCastTrialII'))
        variants = [
            (spec.replace('DlumaRepeatCastTrialII', 'DlumaRepeatCastTrial'), inventory, xml),
            (spec, inventory.replace('Item("DlumaRepeatCastTrialII"', 'Item("OtherItem"'), xml),
            (spec, inventory, xml.replace(b'weapon_id="DlumaRepeatCastTrial"', b'weapon_id="DlumaRepeatCastTrialII"')),
            (spec, inventory, xml.replace(b'count="2"', b'count="1"')),
            (spec, inventory, xml.replace(
                b'<Phase type="give weapon" name="GrantTrialWand"',
                b'<Phase type="give weapon" name="ExtraReward" weapon_id="DlumaRepeatCastTrial" count="2" />'
                b'<Phase type="give weapon" name="GrantTrialWand"')),
            (spec, inventory + '\nItem("DlumaRepeatCastTrial", CategoryType_Throwable)\n', xml),
            (spec + '\nprint("unexpected")\n', inventory, xml),
        ]
        for altered_spec, altered_inventory, altered_xml in variants:
            with self.subTest(spec=altered_spec, inventory=altered_inventory, xml=altered_xml):
                with self.assertRaises(ValueError):
                    validate_equipment_assets(altered_spec, altered_inventory, altered_xml)

    def test_checkpoint_route_requires_safe_quest_order_and_exact_bindings(self):
        xml = (SAMPLE / 'quest/dluma_magic_session1_quest.xml').read_bytes()
        rows = [
            {'quest': 'Quest_DlumaMagicSession1', 'phase': phase, 'runtime_kind': 'mod',
             'provider_mod': 'example.magic-story-proof', 'handler': handler,
             'contract_id': 'example.magic-story-proof:' + handler, 'arguments': arguments,
             'wait': 0, 'completion': 'fire_and_forget'}
            for phase, (handler, arguments) in ROUTES.items()
        ]
        validate_checkpoint_route(xml, rows)
        for bad_rows in (rows[:-1], rows + [rows[0]]):
            with self.assertRaises(ValueError):
                validate_checkpoint_route(xml, bad_rows)
        for phase, field, value in (
            ('Session1WardLesson', 'arguments', {'checkpoint_id': 'WardTrainedCheckpoint'}),
            ('ResumeWardCheckpoint', 'arguments', {'checkpoint_id': 'other'}),
            ('WardCheckpointReplay', 'handler', 'wrong'),
            ('WardTrainedCheckpointReached', 'runtime_kind', 'lua'),
            ('WardPracticeII', 'arguments', {'checkpoint_id': 'MagicRespawnCheckpoint'}),
            ('WardPracticeII', 'wait', 1),
            ('MagicReveal', 'completion', 'await'),
        ):
            bad_rows = copy.deepcopy(rows)
            next(row for row in bad_rows if row['phase'] == phase)[field] = value
            with self.subTest(phase=phase, field=field), self.assertRaises(ValueError):
                validate_checkpoint_route(xml, bad_rows)

        def altered(change):
            tree = ET.fromstring(xml)
            quest = tree.find('Quest')
            change(quest)
            return ET.tostring(tree)

        def find(quest, name):
            return next(node for node in quest.iter('Phase') if node.get('name') == name)

        def reorder(parent, first, second):
            left, right = list(parent).index(first), list(parent).index(second)
            parent[left], parent[right] = parent[right], parent[left]

        changes = [
            lambda q: find(q, 'MagicRespawnCheckpoint').set('type', 'wait guard'),
            lambda q: find(q, 'WardTrainedCheckpoint').find('Destination/QuestObject').set('name', 'Other'),
            lambda q: find(q, 'Session1WardLesson').set('name', 'CheckpointReached'),
            lambda q: find(q, 'ResumeWardCheckpoint').set('type', 'semaphore'),
            lambda q: find(q, 'HoldWardCheckpoint').set('type', 'wait guard'),
            lambda q: find(q, 'WardTrainedCheckpointReached').set('name', 'Other'),
            lambda q: reorder(q, find(q, 'CheckpointReached'), find(q, 'Session1WardLesson')),
            lambda q: reorder(q.findall('Phase')[6].find('Path'),
                              find(q, 'WardCheckpointReplay'), find(q, 'HoldWardCheckpoint')),
            lambda q: reorder(q.findall('Phase')[7].find('Path'),
                              find(q, 'GrantTrialWand'), find(q, 'WardTrainedCheckpoint')),
            lambda q: reorder(q.findall('Phase')[7].find('Path'),
                              find(q, 'WardPracticeII'), find(q, 'MagicTrainingComplete')),
            lambda q: q.findall('Phase')[6].find('Path').append(
                ET.Element('Phase', type='give weapon', name='UnsafeReward')),
            lambda q: find(q, 'WardPracticeII').append(
                ET.Element('Phase', type='give weapon', name='HiddenReward')),
        ]
        for change in changes:
            with self.subTest(change=change), self.assertRaises(ValueError):
                validate_checkpoint_route(altered(change), rows)

    def test_fresh_stage_has_valid_package_and_nine_authored_routes(self):
        with tempfile.TemporaryDirectory() as tmp:
            destination = Path(tmp) / 'project'
            result = run(STAGER, destination)
            self.assertEqual(result.returncode, 0, result.stderr)
            mod = destination / 'data/scripts/lua/project/example.magic-story-proof'
            validated = run(PACKAGE, 'validate', mod, '--require-lock')
            self.assertEqual(validated.returncode, 0, validated.stderr)
            for filename in ('main.lua', 'trial.lua', 'mod.dluma.json', 'equipment_preference.lua', 'floor_recovery.lua', 'skills_view.lua',
                             'magic_equipment.lua', 'equipment_tiers.lua'):
                self.assertEqual((mod / filename).read_bytes(), (SAMPLE / filename).read_bytes())
            self.assertEqual((mod / 'magic_story.lua').read_bytes(),
                             (ROOT / 'examples/api-lab/magic_story.lua').read_bytes())

            quest = destination / 'data/quests/dluma_api_lab'
            source = quest / 'dluma_magic_session1.pxsl'
            output = quest / 'dluma_magic_session1_quest.xml'
            self.assertEqual(source.read_bytes(), (SAMPLE / 'quest/dluma_magic_session1.pxsl').read_bytes())
            self.assertEqual(output.read_bytes(), (SAMPLE / 'quest/dluma_magic_session1_quest.xml').read_bytes())
            self.assertTrue(list(quest.glob('*.dlumaq.json')))
            invoke = (SAMPLE / 'quest/dluma_api_lab_invoke.scr').read_bytes()
            self.assertEqual((quest / 'dluma_api_lab_invoke.scr').read_bytes(), invoke)
            self.assertEqual((destination / 'data/maps/dluma_api_lab/dluma_api_lab_invoke.scr').read_bytes(), invoke)
            checked = run(QUEST_TOOL, '--source', source, '--output', output,
                          '--project-root', destination, '--check-routes')
            self.assertEqual(checked.returncode, 0, checked.stderr)
            self.assertIn('Checked 9 authored route(s)', checked.stdout)
            for phase, handler in (('MagicReveal', 'session1-reveal'),
                                   ('CheckpointReached', 'checkpoint-reached'),
                                   ('Session1WardLesson', 'session1-ward-lesson'),
                                   ('WardGranted', 'ward-granted'),
                                   ('ResumeWardCheckpoint', 'ward-checkpoint-resumed'),
                                   ('WardCheckpointReplay', 'ward-checkpoint-resumed'),
                                   ('WardEquipmentGranted', 'ward-equipment-granted'),
                                   ('WardTrainedCheckpointReached', 'ward-checkpoint-captured'),
                                   ('WardPracticeII', 'session1-ward-practice')):
                self.assertIn(f' / {phase} -> example.magic-story-proof:{handler} ', checked.stdout)

            self.assertEqual((destination / 'authoring/texts_steam_workshop.scr').read_bytes(),
                             (SAMPLE / 'quest/texts_steam_workshop.scr').read_bytes())
            self.assertEqual((destination / 'authoring/trial_wand.scr').read_bytes(),
                             (SAMPLE / 'inventory/trial_wand.scr').read_bytes())
            self.assertFalse((destination / 'data/default_player_setup.scr').exists())

    def test_existing_destination_is_never_overwritten(self):
        with tempfile.TemporaryDirectory() as tmp:
            destination = Path(tmp) / 'existing'
            destination.mkdir()
            sentinel = destination / 'existing.txt'
            sentinel.write_bytes(b'keep this file')
            result = run(STAGER, destination)
            self.assertNotEqual(result.returncode, 0)
            self.assertEqual(sentinel.read_bytes(), b'keep this file')
            self.assertEqual(sorted(path.name for path in destination.iterdir()), ['existing.txt'])
            empty = Path(tmp) / 'empty'
            empty.mkdir()
            result = run(STAGER, empty)
            self.assertNotEqual(result.returncode, 0)
            self.assertEqual(list(empty.iterdir()), [])


if __name__ == '__main__':
    unittest.main()
