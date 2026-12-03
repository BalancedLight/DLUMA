import importlib.util
from pathlib import Path
import unittest

spec = importlib.util.spec_from_file_location(
    "inspect_stock_skills", Path(__file__).resolve().parents[1] / "tools/inspect_stock_skills.py"
)
audit = importlib.util.module_from_spec(spec)
spec.loader.exec_module(audit)


def node(kind, key, inner="", cls=""):
    override = f"<ClassOverride>{cls}</ClassOverride>" if cls else ""
    return f"<{kind}><Properties><Id>{key}</Id>{override}</Properties>{inner}</{kind}>"


def scene(key, cls, inner):
    return ("<XuiCanvas>" + node("XuiScene", key, inner, cls) + "</XuiCanvas>").encode()


class StockSkillsAudit(unittest.TestCase):
    def test_separates_outer_tabs_and_inner_trees(self):
        outer = scene("MenuBackgroundTab", "MenuBackgroundGameplayTab",
            node("AdvGroup", "tabs", node("AdvGroup", "G_0", node("AdvControl", "B_Btn"))))
        group = node("AdvGroup", "G_FighterSkills", "".join([
            node("AdvControl", "G_1", cls="UIButton"),
            node("AdvControl", "G_2", cls="UIButton").replace("</Properties>", "<Show>false</Show><NavUp>G_1</NavUp></Properties>"),
            node("AdvControl", "G_3", cls="UIButton"),
            node("AdvControl", "G_3", cls="UIButton"),
            node("MyImage", "G_5"),
        ]))
        inner = scene("MenuSkills", "MenuSkills", node("AdvGroup", "G_Tabs",
            node("AdvGroup", "G_Fighter", group)))
        skills = b"""<!---------------- invalid XML syntax in stock comments ----------->
            <skill id="Existing" cat="fighter" tier="1"/>
            <skill id="Hidden" cat="fighter" tier="80"/>
            <skill id="Other" cat="runner" tier="2"/>
            <skill id="NotIndexed" cat="fighter"/>"""
        report = audit.inspect(outer, inner, {"common.xml": skills})
        self.assertEqual(report["pause_tab_slots"], ["G_0"])
        fighter = report["skill_trees"]["fighter"]
        self.assertEqual(fighter["selector"], "MenuSkills/G_Tabs/G_Fighter/G_FighterSkills")
        self.assertEqual(fighter["declared_on_authored_button"], {"1": ["Existing"]})
        self.assertEqual(fighter["declared_without_button"], {"80": ["Hidden"]})
        self.assertEqual(fighter["authored_unclaimed"], [2])
        self.assertEqual(fighter["ambiguous_button_ids"], [3])
        candidate = fighter["candidate_details"]["2"]
        self.assertEqual(candidate["authored_flags"], {"Show": "false"})
        self.assertEqual(candidate["outgoing_navigation"], {"NavUp": "G_1"})

    def test_authored_skill_inventory_has_no_player_rank(self):
        report = audit.skill_catalog({
            "legend.xml": b'<skill id="Auto" cat="legend_auto" auto_install="InstallRemoveOnStart"/>',
            "common.xml": b'<skill id="LookBack" cat="runner" tier="8" max_level="1" skill_points="1" skill_points_type="Runner"/>',
        })
        self.assertEqual(report["scope"], "authored_definitions")
        self.assertEqual(report["count"], 2)
        self.assertFalse(report["live_verified"])
        rows = report["skills"]
        self.assertEqual([x["id"] for x in rows], ["LookBack", "Auto"])
        self.assertEqual(rows[0], {"id": "LookBack", "category": "runner", "source": "common.xml",
                                   "tier": 8, "max_level": 1, "point_cost": 1, "point_pool": "Runner"})
        self.assertEqual(rows[1]["auto_install"], "InstallRemoveOnStart")
        self.assertNotIn("max_level", rows[1])
        self.assertNotIn("rank", rows[0])
        self.assertNotIn("owned", rows[0])

    def test_authored_inventory_rejects_ambiguous_identity(self):
        with self.assertRaisesRegex(ValueError, "Duplicate skill ID"):
            audit.skill_catalog({
                "one.xml": b'<skill id="LookBack" cat="runner"/>',
                "two.xml": b'<skill id="lookback" cat="runner"/>',
            })

    def test_container_shape_is_not_inferred_from_a_label(self):
        with self.assertRaisesRegex(ValueError, "MenuSkills"):
            audit.inspect(scene("MenuBackgroundTab", "MenuBackgroundGameplayTab", ""),
                scene("MenuSkills", "SomeOtherClass", ""), {})

    def test_catalog_rejects_escaping_names_and_keeps_order(self):
        self.assertEqual(audit.source_files('Script("common.xml");\nScript("legend.xml");'),
                         ["common.xml", "legend.xml"])
        with self.assertRaises(ValueError):
            audit.source_files('Script("../foreign.xml");')
        with self.assertRaises(ValueError):
            audit.source_files('Script("base.xml"); Script("BASE.xml");')


if __name__ == "__main__":
    unittest.main()
