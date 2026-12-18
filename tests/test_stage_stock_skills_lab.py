import io
import sys
import zipfile
import unittest
import hashlib
import json
import tempfile
from pathlib import Path
from unittest.mock import patch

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
    def test_cli_action_proof_metadata_is_opt_in(self):
        import stage_stock_skills_lab as lab
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            archive = root / "stock.pak"
            with zipfile.ZipFile(archive, "w") as stock:
                stock.writestr(lab.CATALOG, b'Script("common_skills.xml");\n')
                stock.writestr(lab.PAUSE, PAUSE)
                stock.writestr(lab.SKILLS, MENU)
                stock.writestr(lab.COMMON, COMMON_XML)
            for enabled in (False, True):
                output = root / ("proof" if enabled else "ordinary")
                args = ["stage_stock_skills_lab.py", str(archive), str(output)]
                if enabled:
                    args.append("--action-proof")
                with patch.object(sys, "argv", args):
                    self.assertEqual(lab.main(), 0)
                sidecar = json.loads((output / "stock-skills-lab.json").read_text(encoding="utf-8"))
                self.assertEqual("action_proof" in sidecar, enabled)
                if enabled:
                    self.assertEqual(sidecar["action_proof"]["native_skill_id"], SKILL_ID)
                    self.assertEqual(sidecar["action_proof"]["mod_id"], lab.ACTION_MOD_ID)
                else:
                    self.assertFalse((output / "action-proof").exists())

    def test_action_proof_is_exact_separate_locked_project(self):
        import stage_stock_skills_lab as lab
        from dluma_mod_package import validate_lock, validate_manifest
        with tempfile.TemporaryDirectory() as directory:
            output = Path(directory)
            proof = lab.stage_action_proof(output)
            package = output / proof["package"]
            self.assertEqual(proof["native_skill_id"], SKILL_ID)
            self.assertEqual(proof["mod_id"], lab.ACTION_MOD_ID)
            self.assertEqual(package, output / "action-proof/data/scripts/lua/project" / lab.ACTION_MOD_ID)
            manifest, _ = validate_manifest(package)
            self.assertEqual(manifest["id"], lab.ACTION_MOD_ID)
            validate_lock(package)
            for name in ("main.lua", "mod.dluma.json"):
                source = (lab.ACTION_TRIAL / name).read_bytes()
                self.assertEqual((package / name).read_bytes(), source)
                self.assertEqual(proof["sha256"][name], hashlib.sha256(source).hexdigest())
            self.assertFalse((output / "data").exists())

    def test_action_proof_rejects_wrong_mod_identity(self):
        import stage_stock_skills_lab as lab
        from dluma_mod_package import PackageError
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source = root / "source"
            source.mkdir()
            manifest = json.loads((lab.ACTION_TRIAL / "mod.dluma.json").read_text(encoding="utf-8"))
            manifest["id"] = "example.some-other-project"
            (source / "mod.dluma.json").write_text(json.dumps(manifest), encoding="utf-8")
            (source / "main.lua").write_bytes((lab.ACTION_TRIAL / "main.lua").read_bytes())
            with self.assertRaises(PackageError):
                lab.stage_action_proof(root / "output", source)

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
