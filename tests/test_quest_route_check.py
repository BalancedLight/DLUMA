"""Offline check of actual PXSL, compiled XML and generated route metadata."""
import hashlib
import json
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
import unittest

from tools import dluma_quest_phase_authoring as authoring


def compact(value):
    return json.dumps(value, ensure_ascii=False, separators=(",", ":")).encode()


class QuestRouteCheckTests(unittest.TestCase):
    def setUp(self):
        tmp = TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name).resolve(strict=True)
        self.source = self.root / "chapter.pxsl"
        self.output = self.root / "chapter_quest.xml"
        self.sidecar = authoring.sidecar_path_for(self.output)
        self.prepare()

    def prepare(self, statement=None, aliases=()):
        self.source.write_text(
            "Quest -name=<<Arena>>\n" + (statement or
            ',call-mod <<on_entry>> -mod=map.mod -handler=start '
            '-arguments={"count":1} -wait=0.25\n'), encoding="utf-8")
        self.output.write_text(
            '<QuestsDefinitions level="arena"><Quest name="Arena">'
            '<Phase name="on_entry" type="wait guard" pxsl_line="2" '
            'time="0.25" time2p="0.25" time3p="0.25" time4p="0.25"/>'
            '</Quest></QuestsDefinitions>', encoding="utf-8")
        bindings = authoring.parse_directives(self.source.read_bytes(), aliases)
        self.sidecar.write_bytes(authoring.build_sidecar(
            source_path=self.source, source_sha256=self.digest(self.source),
            output_path=self.output, output_sha256=self.digest(self.output),
            matches=[(binding, "Arena") for binding in bindings]))

    @staticmethod
    def digest(path):
        return hashlib.sha256(path.read_bytes()).hexdigest()

    def sidecar_document(self):
        return json.loads(self.sidecar.read_bytes())

    def write_sidecar(self, document):
        for binding in document["bindings"]:
            binding.pop("binding_hash", None)
            binding["binding_hash"] = hashlib.sha256(compact(binding)).hexdigest()
        self.sidecar.write_bytes(compact(document))

    def check(self, aliases=(), source=None):
        return authoring.check_authored_routes(
            source_path=source or self.source, output_path=self.output,
            project_root=self.root, aliases=aliases)

    def run_cli(self, *extra):
        return subprocess.run(
            [sys.executable, authoring.__file__, "--source", str(self.source),
             "--output", str(self.output), "--project-root", str(self.root),
             "--check-routes", *extra], text=True, capture_output=True, check=False)

    def test_known_route_reports_exact_phase_kind_and_wait(self):
        [route] = self.check()
        self.assertEqual((route.quest, route.phase, route.source_line, route.runtime_kind,
                          route.contract_id, route.wait, route.completion),
                         ("Arena", "on_entry", 2, "mod", "map.mod:start", 0.25, "stock_timed_wait"))

    def test_cli_check_refuses_to_write_edf_and_changes_no_files(self):
        before = {p.name: p.read_bytes() for p in self.root.iterdir()}
        run = self.run_cli()
        self.assertEqual(run.returncode, 0, run.stderr)
        self.assertIn("Arena / on_entry", run.stdout)
        self.assertIn("map.mod:start", run.stdout)
        self.assertIn("stock_timed_wait", run.stdout)
        self.assertIn("does not prove live", run.stdout)
        rejected = self.run_cli("--write-edf", str(self.root / "test.edf"))
        self.assertEqual(rejected.returncode, 2)
        self.assertIn("read-only", rejected.stderr)
        self.assertEqual({p.name: p.read_bytes() for p in self.root.iterdir()}, before)

    def test_old_validator_passed_rehashed_but_wrong_routes(self):
        cases = [
            ({"runtime_kind": "lua"}, "runtime_kind"),
            ({"handler": "old", "contract_id": "map.mod:old"}, "handler"),
            ({"provider_mod": "other.mod", "contract_id": "other.mod:start"}, "provider_mod"),
            ({"arguments": {"count": True}}, "arguments"),
            ({"wait": 0, "completion": "fire_and_forget"}, "wait"),
            ({"source_line": 11}, "source_line"),
            ({"quest": "ArenaOLD"}, "missing compiled binding"),
            ({"phase": "old_entry"}, "missing compiled binding"),
        ]
        for updates, field in cases:
            with self.subTest(updates=updates):
                self.prepare()
                doc = self.sidecar_document()
                doc["bindings"][0].update(updates)
                self.write_sidecar(doc)
                self.assertTrue(authoring.validate_sidecar(
                    sidecar_path=self.sidecar, output_path=self.output, project_root=self.root))
                with self.assertRaisesRegex(authoring.QuestPhaseAuthoringError, field):
                    self.check()

    def test_xml_wait_guard_drift_is_not_a_ready_route(self):
        self.output.write_bytes(self.output.read_bytes().replace(b'time2p="0.25"', b'time2p="0.5"'))
        doc = self.sidecar_document()
        doc["output"]["sha256"] = self.digest(self.output)
        self.write_sidecar(doc)
        with self.assertRaisesRegex(authoring.QuestPhaseAuthoringError, "matched 0 stock wait-guard"):
            self.check()

    def test_valid_hash_of_other_identical_source_is_not_the_selected_pxsl(self):
        another = self.root / "other.pxsl"
        another.write_bytes(self.source.read_bytes())
        with self.assertRaisesRegex(authoring.QuestPhaseAuthoringError, "not the selected PXSL"):
            self.check(source=another)

    def test_no_sidecar_fails_for_a_mod_call_but_not_for_a_native_stock_quest(self):
        self.sidecar.unlink()
        with self.assertRaisesRegex(authoring.QuestPhaseAuthoringError, "sidecar is missing"):
            self.check()
        self.source.write_text("Quest -name=<<Arena>>\n")
        self.assertEqual(self.check(), [])

    def test_failed_cli_check_does_not_regenerate_stale_sidecar(self):
        saved = self.sidecar.read_bytes()
        self.source.write_bytes(self.source.read_bytes().replace(b"handler=start", b"handler=renamed"))
        result = self.run_cli()
        self.assertEqual(result.returncode, 2)
        self.assertIn("quest source hash does not match", result.stderr)
        self.assertEqual(self.sidecar.read_bytes(), saved)

    def test_extra_old_route_is_reported(self):
        doc = self.sidecar_document()
        doc["bindings"].append(dict(doc["bindings"][0], phase="deleted"))
        self.write_sidecar(doc)
        with self.assertRaisesRegex(authoring.QuestPhaseAuthoringError, "unexpected .*Arena / deleted"):
            self.check()

    def test_alias_inventory_is_used_instead_of_guessing_unrecognized_command(self):
        alias = authoring.AliasDeclaration("custom_advance", "map.mod", "start", "native")
        self.prepare(',custom_advance <<on_entry>> -arguments={"count":1} -wait=0.25\n',
                     aliases=[alias])
        with self.assertRaisesRegex(authoring.QuestPhaseAuthoringError, "unexpected .*on_entry"):
            self.check()
        self.assertEqual(self.check(aliases=[alias])[0].runtime_kind, "native")
