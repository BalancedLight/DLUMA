import unittest
import json
import hashlib
import sys
import tempfile
from pathlib import Path
from unittest.mock import patch
import xml.etree.ElementTree as ET
import zipfile

from tools.stage_magic_skills_lab import (TEMPLATE, LEGEND_RIGHT, MAGIC_LEFT,
                                         layout_plan, merge, navigation_delta, stock_layout)


MENU = b'''<XuiCanvas><XuiScene>
<Properties><Id>MenuSkills</Id><ClassOverride>MenuSkills</ClassOverride></Properties>
<AdvGroup><Properties><Id>screen</Id></Properties>
<AdvGroup><Properties><Id>G_Tabs</Id><Width>1024</Width></Properties>
<AdvGroup><Properties><Id>G_Status</Id><Width>244</Width></Properties><AdvGroup><Properties><Id>G_Inner</Id></Properties><AdvButton><Properties><Id>B_Btn</Id></Properties></AdvButton></AdvGroup></AdvGroup>
<AdvGroup><Properties><Id>G_Runner</Id><Width>244</Width><Position>260,0,0</Position></Properties><AdvGroup><Properties><Id>G_Inner</Id></Properties><AdvButton><Properties><Id>B_Btn</Id></Properties></AdvButton></AdvGroup></AdvGroup>
<AdvGroup><Properties><Id>G_Fighter</Id><Width>244</Width><Position>520,0,0</Position></Properties><AdvGroup><Properties><Id>G_Inner</Id></Properties><AdvButton><Properties><Id>B_Btn</Id></Properties></AdvButton></AdvGroup></AdvGroup>
<AdvGroup><Properties><Id>G_Driver</Id><Width>244</Width><Position>520,0,0</Position><Show>false</Show></Properties><AdvGroup><Properties><Id>G_Inner</Id></Properties><AdvButton><Properties><Id>B_Btn</Id></Properties></AdvButton></AdvGroup></AdvGroup>
<AdvGroup><Properties><Id>G_Legend</Id><Width>244</Width><Position>780,0,0</Position></Properties><AdvGroup><Properties><Id>G_Inner</Id></Properties><AdvButton><Properties><Id>B_Btn</Id></Properties></AdvButton></AdvGroup></AdvGroup>
<Timelines><NamedFrames><NamedFrame><Name>Layout4</Name><Time>0</Time></NamedFrame><NamedFrame><Name>Layout5</Name><Time>1</Time></NamedFrame></NamedFrames>STOCK_TRACKS</Timelines></AdvGroup>
<!-- Keep this stock formatting and the timeline exactly. -->
<Timelines><NamedFrames/></Timelines>
</AdvGroup></XuiScene><Timelines/></XuiCanvas>'''

def stock_track(name, properties, first, second):
    def frame(time, values):
        return (f'<KeyFrame><Time>{time}</Time><Interpolation>0</Interpolation>'
                + ''.join(f'<Prop>{value}</Prop>' for value in values) + '</KeyFrame>')
    return (f'<Timeline><Id>{name}</Id>' + ''.join(f'<TimelineProp>{p}</TimelineProp>' for p in properties)
            + frame(0, first) + frame(1, second) + '</Timeline>').encode()

MENU = MENU.replace(b'STOCK_TRACKS', b''.join([
    stock_track('G_Status', ['Width','Position'], ['244','0,0,0'], ['196','0,0,0']),
    stock_track('G_Runner', ['Width','Position'], ['244','260,0,0'], ['196','207,0,0']),
    stock_track('G_Fighter', ['Position','Width'], ['520,0,0','244'], ['414,0,0','196']),
    stock_track('G_Legend', ['Width','Position'], ['244','780,0,0'], ['196','828,0,0']),
    stock_track('G_Driver', ['Position','Width','Show'], ['520,0,0','244','false'], ['621,0,0','196','true']),
]))


class MagicSkillsLabTests(unittest.TestCase):
    def test_private_pack_appends_only_staged_skills_and_preserves_source(self):
        from tools import stage_magic_skills_lab as lab
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            data0, base, output = root / 'data0.pak', root / 'dluma.pak', root / 'private.pak'
            original = {'data/unrelated.bin': b'keep\x00bytes',
                        'data/locale/En/loader_texts_all.scr': 'Localized Ω'.encode('utf-16')}
            with zipfile.ZipFile(data0, 'w') as pack:
                pack.writestr(lab.SKILLS, MENU)
            with zipfile.ZipFile(base, 'w') as pack:
                pack.comment = b'preserve this comment'
                for name, contents in original.items():
                    pack.writestr(name, contents)
            original_archive = base.read_bytes()
            with patch.object(sys, 'argv', ['stage', str(data0), '--base-pack', str(base), '--private-pack', str(output)]):
                lab.main()
            self.assertEqual(base.read_bytes(), original_archive)
            with zipfile.ZipFile(output) as pack:
                self.assertIsNone(pack.testzip())
                self.assertEqual(pack.comment, b'preserve this comment')
                self.assertEqual(pack.namelist(), [*original, lab.SKILLS])
                for name, contents in original.items():
                    self.assertEqual(pack.read(name), contents)
                self.assertEqual(pack.read(lab.SKILLS), merge(MENU, TEMPLATE.read_bytes()))

    def test_private_pack_rejects_occupied_duplicate_and_existing_output(self):
        from tools import stage_magic_skills_lab as lab
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            data0 = root / 'data0.pak'
            with zipfile.ZipFile(data0, 'w') as pack:
                pack.writestr(lab.SKILLS, MENU)
            for kind in ('occupied', 'duplicate', 'existing'):
                base, output = root / (kind + '-base.pak'), root / (kind + '-output.pak')
                with zipfile.ZipFile(base, 'w') as pack:
                    pack.writestr('data/keep.bin', b'untouched')
                    if kind == 'occupied':
                        pack.writestr(lab.SKILLS.upper(), b'other')
                    elif kind == 'duplicate':
                        pack.writestr('DATA/KEEP.BIN', b'collision')
                if kind == 'existing':
                    output.write_bytes(b'preserve destination')
                before = base.read_bytes()
                with patch.object(sys, 'argv', ['stage', str(data0), '--base-pack', str(base), '--private-pack', str(output)]):
                    with self.assertRaises(SystemExit):
                        lab.main()
                self.assertEqual(base.read_bytes(), before)
                if kind == 'existing':
                    self.assertEqual(output.read_bytes(), b'preserve destination')
                else:
                    self.assertFalse(output.exists())

    def test_private_pack_requires_both_flags(self):
        from tools import stage_magic_skills_lab as lab
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            data0 = root / 'data0.pak'
            with zipfile.ZipFile(data0, 'w') as pack:
                pack.writestr(lab.SKILLS, MENU)
            for flag in ('--base-pack', '--private-pack'):
                destination = root / (flag[2:] + '.pak')
                with patch.object(sys, 'argv', ['stage', str(data0), flag, str(destination)]):
                    with self.assertRaises(SystemExit):
                        lab.main()
                self.assertFalse(destination.exists())

    def test_stock_layout_reports_driver_and_button_anchors(self):
        stock = stock_layout(MENU)
        self.assertEqual(stock['width'], 1024)
        self.assertEqual(stock['frames'], ['Layout4', 'Layout5'])
        self.assertEqual(stock['groups']['G_Driver']['position'][0], 520)
        self.assertFalse(stock['groups']['G_Driver']['shown'])
        self.assertEqual(stock['groups']['G_Legend']['button'], 'G_Legend/G_Inner/B_Btn')
        json.dumps(stock)

    def test_layout_plan_adds_magic_after_legend_in_both_driver_states(self):
        for visible, expected in ((False, ['G_Status', 'G_Runner', 'G_Fighter', 'G_Legend', 'ApiLabMagicEntry']),
                                  (True, ['G_Status', 'G_Runner', 'G_Fighter', 'G_Driver', 'G_Legend', 'ApiLabMagicEntry'])):
            plan = layout_plan(visible)
            self.assertEqual([row['id'] for row in plan], expected)
            self.assertEqual(plan[0]['x'], 0)
            for previous, row in zip(plan, plan[1:]):
                self.assertGreaterEqual(row['x'], previous['x'] + previous['width'])
                self.assertEqual(previous['next'], row['id'])
                self.assertEqual(row['previous'], previous['id'])
            self.assertLessEqual(plan[-1]['x'] + plan[-1]['width'], 1024)

    def test_hidden_page_is_a_sibling_and_stock_bytes_remain(self):
        result = merge(MENU, TEMPLATE.read_bytes())
        root = ET.fromstring(result)
        screen = root.find('XuiScene/AdvGroup')
        tabs = next(node for node in screen.findall('AdvGroup')
                    if node.findtext('Properties/Id') == 'G_Tabs')
        card = next((node for node in tabs.findall('AdvGroup')
                     if node.findtext('Properties/Id') == 'ApiLabMagicEntry'), None)
        self.assertIsNotNone(card)
        self.assertEqual(card.findtext('Properties/Show'), 'false')
        buttons = list(card.iter('AdvButton'))
        self.assertEqual(len(buttons), 1)
        inner = next(node for node in card.findall('AdvGroup')
                     if node.findtext('Properties/Id') == 'G_Inner')
        self.assertIn(buttons[0], list(inner))
        self.assertEqual(buttons[0].findtext('Properties/Id'), 'B_Btn')
        self.assertEqual(buttons[0].findtext('Properties/NavLeft'), MAGIC_LEFT)
        self.assertEqual(buttons[0].findtext('Properties/CanFocus'), 'true')
        self.assertIsNone(buttons[0].find('Properties/NavRight'))
        legend = next(node for node in tabs.findall('AdvGroup')
                      if node.findtext('Properties/Id') == 'G_Legend')
        self.assertIsNone(legend.find('AdvGroup/AdvButton/Properties/NavRight'))
        frames = [frame.findtext('Name') for frame in card.findall('Timelines/NamedFrames/NamedFrame')]
        self.assertEqual(frames, ['DriverHidden', 'DriverVisible'])
        timeline = tabs.find('Timelines')
        self.assertEqual([(f.findtext('Name'), f.findtext('Time'))
                          for f in timeline.findall('NamedFrames/NamedFrame')],
                         [('Layout4','0'),('Layout5','1'),('MagicDriverHidden','2'),('MagicDriverVisible','3')])
        for track in timeline.findall('Timeline'):
            properties = [p.text for p in track.findall('TimelineProp')]
            frames = track.findall('KeyFrame')
            self.assertEqual([f.findtext('Time') for f in frames], ['0','1','2','3'])
            self.assertTrue(all(len(f.findall('Prop')) == len(properties) for f in frames))
            name = track.findtext('Id')
            for index, visible in ((2, False), (3, True)):
                values = dict(zip(properties, (p.text for p in frames[index].findall('Prop'))))
                plan = {row['id']: row for row in layout_plan(visible)}
                if name in plan:
                    self.assertEqual(float(values['Width']), plan[name]['width'])
                    self.assertEqual(float(values['Position'].split(',')[0]), plan[name]['x'])
                if name == 'G_Driver':
                    self.assertEqual(values['Show'], 'true' if visible else 'false')
            if track.findtext('Id') == 'ApiLabMagicEntry':
                self.assertEqual([f.findall('Prop')[-1].text for f in frames], ['false','false','true','true'])
        positions = next(t for t in card.findall('Timelines/Timeline')
                         if t.findtext('TimelineProp') == 'Position')
        self.assertEqual([frame.findtext('Prop') for frame in positions.findall('KeyFrame')],
                         ['832,0,0', '860,0,0'])
        page = next((node for node in screen.findall('AdvGroup')
                     if node.findtext('Properties/Id') == 'ApiLabMagicPage'), None)
        self.assertIsNotNone(page)
        self.assertEqual(page.findtext('Properties/Show'), 'false')
        self.assertEqual([node.findtext('Properties/Id') for node in page.findall('AdvButton')],
                         ['WardPurchase'])
        groups = {node.findtext('Properties/Id'): node for node in page.findall('AdvGroup')}
        self.assertIn('MagicSpark', groups)
        self.assertIn('WardIcon', groups)
        text_controls = {node.findtext('Properties/Id'): node for node in page.findall('MyText')}
        for name in ('MagicLevel', 'MagicXPText', 'MagicPoints', 'WardRank'):
            self.assertIn(name, text_controls)
            self.assertEqual(text_controls[name].findtext('Properties/Text', ''), '')
        bar = groups['MagicXP']
        self.assertEqual([node.findtext('Properties/Id') for node in bar
                          if node.tag == 'IUIAARectangle'],
                         ['Track'] + [f'Fill{i:02d}' for i in range(1, 9)])
        # Removing the inserted bytes must restore every original byte.
        start = result.index(b'<AdvGroup><Properties><Id>ApiLabMagicEntry')
        end = result.index(b'</AdvGroup>\n<!-- End ApiLabMagicEntry -->', start)
        end += len(b'</AdvGroup>\n<!-- End ApiLabMagicEntry -->\n')
        result = result[:start] + result[end:]
        import re
        result = re.sub(br'<!-- ApiLabMagicTimelineBegin -->.*?<!-- ApiLabMagicTimelineEnd -->\n', b'', result, flags=re.S)
        start = result.index(b'<AdvGroup><Properties><Id>ApiLabMagicPage')
        end = result.index(b'</AdvGroup>\n<!-- End ApiLabMagicPage -->', start)
        end += len(b'</AdvGroup>\n<!-- End ApiLabMagicPage -->\n')
        self.assertEqual(result[:start] + result[end:], MENU)

    def test_delta_has_only_conditional_legend_edge_and_four_frames(self):
        result = merge(MENU, TEMPLATE.read_bytes())
        delta = navigation_delta(MENU, result)
        self.assertEqual(delta['original_sha256'], hashlib.sha256(MENU).hexdigest())
        self.assertEqual(delta['result_sha256'], hashlib.sha256(result).hexdigest())
        self.assertEqual(delta['target'], 'G_Tabs/G_Legend/G_Inner/B_Btn')
        self.assertEqual(delta['property'], 'NavRight')
        self.assertEqual(delta['when_magic_visible'], LEGEND_RIGHT)
        self.assertEqual(delta['when_magic_hidden'], {'present': False, 'value': None})
        self.assertEqual([(row['driver_visible'], row['magic_visible'], row['id']) for row in delta['frames']],
                         [(False, False, 'Layout4'), (True, False, 'Layout5'),
                          (False, True, 'MagicDriverHidden'), (True, True, 'MagicDriverVisible')])
        legend = (b'<Id>G_Legend</Id><Width>244</Width><Position>780,0,0</Position></Properties>'
                  b'<AdvGroup><Properties><Id>G_Inner</Id></Properties><AdvButton>'
                  b'<Properties><Id>B_Btn</Id>')
        stock = MENU.replace(legend, legend + b'<NavRight>original-link</NavRight>')
        self.assertNotEqual(stock, MENU)
        restored = navigation_delta(stock, merge(stock, TEMPLATE.read_bytes()))['when_magic_hidden']
        self.assertEqual(restored, {'present': True, 'value': 'original-link'})

    def test_offline_focus_uses_staged_links_for_arrows_and_dpad(self):
        result = merge(MENU, TEMPLATE.read_bytes())
        delta = navigation_delta(MENU, result)
        screen = ET.fromstring(result).find('XuiScene/AdvGroup')
        tabs = next(group for group in screen.findall('AdvGroup')
                    if group.findtext('Properties/Id') == 'G_Tabs')
        groups = {group.findtext('Properties/Id'): group for group in tabs.findall('AdvGroup')}
        controls = {f"G_Tabs/{name}/G_Inner/B_Btn": group.find('AdvGroup/AdvButton/Properties')
                    for name, group in groups.items()}
        legend = delta['target']
        magic = 'G_Tabs/ApiLabMagicEntry/G_Inner/B_Btn'
        track = next(node for node in tabs.findall('Timelines/Timeline')
                     if node.findtext('Id') == 'ApiLabMagicEntry')
        shown_at = {node.findtext('Time'): node.findall('Prop')[-1].text == 'true'
                    for node in track.findall('KeyFrame')}
        frame_time = {node.findtext('Name'): node.findtext('Time')
                      for node in tabs.findall('Timelines/NamedFrames/NamedFrame')}

        def move(current, key, seen):
            field = {'ArrowRight': 'NavRight', 'DPadRight': 'NavRight',
                     'ArrowLeft': 'NavLeft', 'DPadLeft': 'NavLeft'}[key]
            edge = controls[current].findtext(field)
            if current == legend and field == delta['property']:
                edge = delta['when_magic_visible'] if seen else delta['when_magic_hidden']['value']
            if not edge:
                return current
            parts = current.split('/')[:-1]
            for part in edge.split('\\'):
                if part == '..':
                    parts.pop()
                else:
                    parts.append(part)
            destination = '/'.join(parts)
            self.assertIn(destination, controls)
            return current if destination == magic and not seen else destination

        for frame in delta['frames']:
            seen = shown_at[frame_time[frame['id']]]
            self.assertEqual(seen, frame['magic_visible'])
            for right, left in (('ArrowRight', 'ArrowLeft'), ('DPadRight', 'DPadLeft')):
                after = move(legend, right, seen)
                self.assertEqual(after, magic if seen else legend)
                if seen:
                    self.assertEqual(move(after, left, seen), legend)

    def test_cli_writes_private_delta_only_when_requested(self):
        from tools import stage_magic_skills_lab as lab
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            archive, output, delta = root / 'stock.pak', root / 'staged.xui', root / 'delta.json'
            with zipfile.ZipFile(archive, 'w') as pack:
                pack.writestr(lab.SKILLS, MENU)
            with patch.object(sys, 'argv', ['stage', str(archive), '--output', str(output), '--delta', str(delta)]):
                lab.main()
            data = json.loads(delta.read_text(encoding='utf-8'))
            self.assertEqual({key: value for key, value in data.items() if key != 'insertions'},
                             navigation_delta(MENU, output.read_bytes()))
            reconstructed = MENU
            for insertion in reversed(data['insertions']):
                offset = insertion['byte_offset']
                reconstructed = reconstructed[:offset] + insertion['utf8'].encode('utf-8') + reconstructed[offset:]
            self.assertEqual(reconstructed, output.read_bytes())
            with patch.object(sys, 'argv', ['stage', str(archive), '--delta', str(delta)]):
                with self.assertRaises(SystemExit):
                    lab.main()
            self.assertEqual(json.loads(delta.read_text(encoding='utf-8')), data)

    def test_rejects_incorrect_magic_button_or_extra_button(self):
        template = TEMPLATE.read_bytes()
        with self.assertRaises(ValueError):
            merge(MENU, template.replace(MAGIC_LEFT.encode(), b'wrong-link'))
        with self.assertRaises(ValueError):
            merge(MENU, template.replace(b'</AdvButton>',
                  b'</AdvButton><AdvButton><Properties><Id>extra</Id></Properties></AdvButton>', 1))
        for control in (b'MagicLevel', b'MagicXPText', b'MagicPoints', b'WardRank', b'WardIcon', b'WardPurchase'):
            with self.subTest(control=control):
                with self.assertRaises(ValueError):
                    merge(MENU, template.replace(b'<Id>' + control + b'</Id>', b'<Id>missing</Id>', 1))

    def test_rejects_wrong_scene_and_existing_page(self):
        with self.assertRaises(ValueError):
            merge(MENU.replace(b'MenuSkills', b'Other'), TEMPLATE.read_bytes())
        result = merge(MENU, TEMPLATE.read_bytes())
        with self.assertRaises(ValueError):
            merge(result, TEMPLATE.read_bytes())
        self.assertIn(b'<Id>ApiLabMagicEntry</Id>', result)

    def test_rejects_missing_or_ambiguous_stock_container(self):
        with self.assertRaises(ValueError):
            merge(MENU.replace(b'<Id>screen</Id>', b'<Id>other</Id>'), TEMPLATE.read_bytes())
        duplicate = MENU.replace(b'</XuiScene>', b'<AdvGroup><Properties><Id>screen</Id></Properties></AdvGroup></XuiScene>')
        with self.assertRaises(ValueError):
            merge(duplicate, TEMPLATE.read_bytes())


if __name__ == '__main__':
    unittest.main()
