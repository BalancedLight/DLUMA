import sys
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
<AdvControl><Properties><Id>G_7</Id><ClassOverride>UIButton</ClassOverride><Show>false</Show><Enabled>false</Enabled><Visual>SkillButtonBigV</Visual><NavLeft>G_10</NavLeft></Properties></AdvControl>
<AdvControl><Properties><Id>G_8</Id><ClassOverride>UIButton</ClassOverride><NavLeft>G_10</NavLeft></Properties></AdvControl>
<!-- Don't reformat unrelated controls, including comments. -->
<AdvControl><Properties><Id>G_10</Id><ClassOverride>UIButton</ClassOverride><NavUp>G_8</NavUp></Properties></AdvControl>
</AdvGroup></AdvGroup></AdvGroup></XuiScene></XuiCanvas>"""
COMMON_XML = b'<skill id="Lookback" cat="runner" tier="8"/>\n'


class StockSkillLabTests(unittest.TestCase):
    def test_only_runner_slot_and_previously_missing_edge_change(self):
        result = build_overlay(PAUSE, MENU, {"common_skills.xml": COMMON_XML})
        patched = result[SKILLS]
        self.assertEqual(
            patched.replace(b"<Show>true</Show>", b"<Show>false</Show>")
            .replace(b"<Enabled>true</Enabled>", b"<Enabled>false</Enabled>")
            .replace(b"<NavLeft>G_8</NavLeft>", b"<NavLeft>G_10</NavLeft>")
            .replace(b"<NavRight>G_7</NavRight>\n", b""),
            MENU,
        )
        self.assertTrue(result[COMMON].startswith(COMMON_XML))
        self.assertEqual(result[COMMON].count(SKILL_ID.encode()), 2)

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
