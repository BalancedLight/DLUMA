import unittest
import xml.etree.ElementTree as ET

from tools.stage_xp_bar_lab import TEMPLATE, merge


STOCK = b'''<XuiCanvas><XuiScene><Properties><Id>HUD_DI</Id></Properties>
<AdvGroup><Properties><Id>Stock</Id></Properties></AdvGroup>
<!-- Keep all stock bytes. -->
</XuiScene></XuiCanvas>'''


class StageXpBarLabTests(unittest.TestCase):
    def test_inserts_both_hidden_groups_without_changing_stock(self):
        result = merge(STOCK, TEMPLATE.read_bytes())
        scene = ET.fromstring(result).find('XuiScene')
        groups = {node.findtext('Properties/Id'): node for node in scene.findall('AdvGroup')}
        for name in ('ApiLabXP', 'ApiLabMagicOverlay'):
            self.assertEqual(groups[name].findtext('Properties/Show'), 'false')
        overlay = groups['ApiLabMagicOverlay']
        def child(parent, name):
            matches = [node for node in parent if node.findtext('Properties/Id') == name]
            self.assertEqual(len(matches), 1)
            return matches[0]
        for group, expected in (('Spark', ('Icon','Active','Disabled')),
                                ('Ward', ('Icon','Locked','Available','Learned')),
                                ('Points', ('Zero','One'))):
            parent = child(overlay, group)
            for name in expected:
                child(parent, name)
        xp = child(overlay, 'XP')
        for i in range(1, 9):
            child(xp, f'Fill{i:02d}')
        start = result.index(b'<AdvGroup>\n      <Properties><Id>ApiLabXP')
        end_marker = b'<!-- End API Lab HUD -->\n'
        end = result.index(end_marker, start) + len(end_marker)
        self.assertEqual(result[:start] + result[end:], STOCK)

    def test_refuses_existing_group_and_missing_control(self):
        for name in ('ApiLabXP', 'ApiLabMagicOverlay'):
            with self.assertRaises(ValueError):
                merge(STOCK.replace(b'<Id>Stock</Id>', f'<Id>{name}</Id>'.encode()), TEMPLATE.read_bytes())
        with self.assertRaises(ValueError):
            merge(STOCK, TEMPLATE.read_bytes().replace(b'<Id>Available</Id>', b'<Id>Missing</Id>'))


if __name__ == '__main__':
    unittest.main()
