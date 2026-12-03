import unittest
from pathlib import Path
from tools.inspect_xp_bar_xui import paths_for_bar

TEMPLATE = Path(__file__).resolve().parents[1] / "examples/api-lab/xp-bar-controls.xui"


class XuiXpBarTests(unittest.TestCase):
    def test_verified_template(self):
        fills = [f"Fill{i:02d}" for i in range(1, 9)]
        self.assertEqual(paths_for_bar(TEMPLATE.read_bytes(), "ApiLabXP", fills),
                         ["ApiLabXP/" + name for name in fills])

    def test_explicit_fill_order_and_nested_group(self):
        markup = b"""<XuiCanvas><XuiScene>
        <AdvGroup><Properties><Id>Outer</Id></Properties>
        <AdvGroup><Properties><Id>Meter</Id></Properties>
        <IUIAARectangle><Properties><Id>Right</Id></Properties></IUIAARectangle>
        <IUIAARectangle><Properties><Id>Left</Id></Properties></IUIAARectangle>
        </AdvGroup></AdvGroup></XuiScene></XuiCanvas>"""
        self.assertEqual(paths_for_bar(markup, "Outer/Meter", ["Left", "Right"]),
                         ["Outer/Meter/Left", "Outer/Meter/Right"])

    def test_missing_and_duplicate_ids(self):
        template = TEMPLATE.read_bytes()
        with self.assertRaisesRegex(ValueError, "not found.*Missing"):
            paths_for_bar(template, "ApiLabXP", ["Missing"])
        with self.assertRaisesRegex(ValueError, "ambiguous.*Fill01"):
            paths_for_bar(template.replace(b"<Id>Fill02</Id>", b"<Id>fill01</Id>"),
                          "ApiLabXP", ["Fill01"])
        with self.assertRaisesRegex(ValueError, "duplicate"):
            paths_for_bar(template, "ApiLabXP", ["Fill01", "fill01"])

    def test_rejects_multiple_scenes_and_dtd(self):
        with self.assertRaisesRegex(ValueError, "one XuiScene"):
            paths_for_bar(b"<XuiCanvas><XuiScene/><XuiScene/></XuiCanvas>", "Meter", ["Fill"])
        with self.assertRaisesRegex(ValueError, "DOCTYPE"):
            paths_for_bar(b"<!DOCTYPE XuiCanvas><XuiCanvas/>", "Meter", ["Fill"])


if __name__ == "__main__":
    unittest.main()
