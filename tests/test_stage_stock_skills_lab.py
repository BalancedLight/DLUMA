import io
import sys
import zipfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from stage_stock_skills_lab import COMMON, SKILL_ID, SKILLS, build_overlay

PAUSE = b"""<XuiCanvas><XuiScene>
<Properties><Id>MenuBackgroundTab</Id><ClassOverride>MenuBackgroundGameplayTab</ClassOverride></Properties>
<AdvGroup><Properties><Id>tabs</Id></Properties></AdvGroup>
</XuiScene></XuiCanvas>"""
MENU = b"""<XuiCanvas><XuiScene>
<Properties><Id>MenuSkills</Id><ClassOverride>MenuSkills</ClassOverride></Properties>
<AdvGroup><Properties><Id>G_Tabs</Id></Properties>
<AdvGroup><Properties><Id>G_Runner</Id></Properties>
<AdvGroup><Properties><Id>G_RunnerSkills</Id></Properties>
<AdvControl><Properties><Id>G_7</Id><ClassOverride>UIButton</ClassOverride><Show>false</Show><Enabled>false</Enabled><Visual>SkillButtonBigV</Visual><Position>713.999939,461.999969,0.000000</Position><NavLeft>G_10</NavLeft></Properties></AdvControl>
<AdvControl><Properties><Id>G_8</Id><ClassOverride>UIButton</ClassOverride><NavLeft>G_10</NavLeft></Properties></AdvControl>
<!-- Don't reformat unrelated controls, including comments. -->
<AdvControl><Properties><Id>G_10</Id><ClassOverride>UIButton</ClassOverride><NavUp>G_8</NavUp></Properties></AdvControl>
</AdvGroup></AdvGroup></AdvGroup></XuiScene></XuiCanvas>"""
COMMON_XML = b'<skill id="Lookback" cat="runner" tier="8"/>\n'


class StockSkillLabTests(unittest.TestCase):
    def test_prepares_one_native_point_without_changing_other_setup_bytes(self):
        import stage_stock_skills_lab as lab
        stock = (b'// Example: Level(1, "Runner");\r\n'
                 b'    Level(1, "Fighter");\r\n'
                 b'\tLevel(1, "Runner");\r\n'
                 b'    Level(1, "Status");\r\n')
        expected = stock.replace(b'\tLevel(1,', b'\tLevel(2,')
        stage = getattr(lab, "prepare_purchase_setup", None)
        self.assertIsNotNone(stage, "Missing offline purchase setup generator")
        self.assertEqual(stage(stock), expected)

    def test_refuses_absent_already_raised_or_ambiguous_runner_level(self):
        import stage_stock_skills_lab as lab
        stage = getattr(lab, "prepare_purchase_setup", None)
        self.assertIsNotNone(stage, "Missing offline purchase setup generator")
        for stock in (b'', b'Level(2, "Runner");\n',
                      b'Level(1, "Runner");\nLevel(3, "Runner");\n'):
            with self.assertRaisesRegex(ValueError, "Runner"):
                stage(stock)

    def test_only_runner_slot_and_previously_missing_edge_change(self):
        result = build_overlay(PAUSE, MENU, {"common_skills.xml": COMMON_XML})
        patched = result[SKILLS]
        self.assertEqual(
            patched.replace(b"<Show>true</Show>", b"<Show>false</Show>")
            .replace(b"<Enabled>true</Enabled>", b"<Enabled>false</Enabled>")
            .replace(b"<NavLeft>G_8</NavLeft>", b"<NavLeft>G_10</NavLeft>")
            .replace(b"<NavRight>G_7</NavRight>\n", b"")
            .replace(b"<Position>480.000000,273.000000,0.000000</Position>",
                     b"<Position>713.999939,461.999969,0.000000</Position>"),
            MENU,
        )
        self.assertIn(b"<Position>480.000000,273.000000,0.000000</Position>", patched)
        self.assertTrue(result[COMMON].startswith(COMMON_XML))
        self.assertEqual(result[COMMON].count(SKILL_ID.encode()), 2)

    def test_never_moves_on_top_of_an_existing_button(self):
        changed = MENU.replace(b"<Id>G_10</Id>", b"<Id>G_10</Id><Position>480.000000,273.000000,0.000000</Position>")
        with self.assertRaisesRegex(ValueError, "position is occupied"):
            build_overlay(PAUSE, changed, {"common_skills.xml": COMMON_XML})

    def test_private_pack_only_replaces_catalog_and_adds_overlay(self):
        import stage_stock_skills_lab as lab
        base = io.BytesIO()
        with zipfile.ZipFile(base, "w") as archive:
            archive.writestr("data/unrelated.scr", b"unchanged")
            archive.writestr("data/locale/En/loader_texts_all.scr",
                             '!String(s, s)\r\nString("KeepMe", "Same")\r\n'.encode("utf-16"))
        dst = io.BytesIO()
        with zipfile.ZipFile(base) as original:
            lab.build_startup_pack(original, dst, {SKILLS: b"xui", COMMON: b"skills"})
        with zipfile.ZipFile(dst) as generated:
            self.assertIsNone(generated.testzip())
            self.assertEqual(generated.read("data/unrelated.scr"), b"unchanged")
            self.assertEqual(generated.read(SKILLS), b"xui")
            self.assertEqual(generated.read(COMMON), b"skills")
            catalog = generated.read("data/locale/En/loader_texts_all.scr").decode("utf-16")
            self.assertIn('String("KeepMe", "Same")', catalog)
            self.assertIn('String("Skill_DLUMAApiLabRunnerSlot7", "Lab: Second Wind")', catalog)
            self.assertIn('String("SkillDesc_DLUMAApiLabRunnerSlot7",', catalog)

    def test_never_takes_an_occupied_slot(self):
        with self.assertRaisesRegex(ValueError, "does not match"):
            build_overlay(PAUSE, MENU, {
                "common_skills.xml": COMMON_XML,
                "some_other_mod.xml": b'<skill id="Other" cat="runner" tier="7"/>',
            })

    def test_never_replaces_an_existing_controller_edge(self):
        changed = MENU.replace(b"<NavLeft>G_10</NavLeft></Properties></AdvControl>\n<!--",
                               b"<NavLeft>G_10</NavLeft><NavRight>G_10</NavRight></Properties></AdvControl>\n<!--")
        with self.assertRaisesRegex(ValueError, "navigation edge"):
            build_overlay(PAUSE, changed, {"common_skills.xml": COMMON_XML})


if __name__ == "__main__":
    unittest.main()
