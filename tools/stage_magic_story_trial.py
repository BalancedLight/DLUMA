#!/usr/bin/env python3
"""Stage the authored Magic Story payload in a new directory for offline checks."""

from __future__ import annotations

import argparse
from pathlib import Path
import re
import shutil
import sys
import xml.etree.ElementTree as ET

from dluma_mod_package import PackageError, validate_lock, validate_manifest, write_lock
from dluma_quest_phase_authoring import (check_authored_routes, compile_and_emit,
                                        sidecar_path_for, validate_sidecar)


EXAMPLES = Path(__file__).resolve().parents[1] / "examples"
TRIAL = EXAMPLES / "magic-story-trial"
MOD_ID = "example.magic-story-proof"
MAP_NAME = "dluma_api_lab"
QUEST_ID = "Quest_DlumaMagicSession1"
CHECKPOINT_ID = "MagicRespawnCheckpoint"
TRAINED_CHECKPOINT_ID = "WardTrainedCheckpoint"
ROUTES = {
    "MagicReveal": ("session1-reveal", {}),
    "CheckpointReached": ("checkpoint-reached", {"checkpoint_id": CHECKPOINT_ID}),
    "Session1WardLesson": ("session1-ward-lesson", {"checkpoint_id": CHECKPOINT_ID}),
    "WardGranted": ("ward-granted", {}),
    "ResumeWardCheckpoint": ("ward-checkpoint-resumed", {"checkpoint_id": TRAINED_CHECKPOINT_ID}),
    "WardCheckpointReplay": ("ward-checkpoint-resumed", {"checkpoint_id": TRAINED_CHECKPOINT_ID}),
    "WardEquipmentGranted": ("ward-equipment-granted", {}),
    "WardTrainedCheckpointReached": ("ward-checkpoint-captured", {"checkpoint_id": TRAINED_CHECKPOINT_ID}),
    "WardPracticeII": ("session1-ward-practice", {"checkpoint_id": TRAINED_CHECKPOINT_ID}),
}
TIER_SPEC = re.compile(
    r'\s*--[^\n]*\n\s*return\s*\{\s*skill_id\s*=\s*"ward"\s*,'
    r'\s*tiers\s*=\s*\{\s*"([A-Za-z][A-Za-z0-9_]*)"\s*,'
    r'\s*"([A-Za-z][A-Za-z0-9_]*)"\s*\}\s*,'
    r'\s*use_policy\s*=\s*"unlimited"\s*,'
    r'\s*count_display\s*=\s*"hidden"\s*,?\s*\}\s*'
)
ITEM_DECLARATION = re.compile(
    r'^\s*Item\("([A-Za-z][A-Za-z0-9_]*)",\s*CategoryType_Throwable\)\s*$', re.MULTILINE
)


def validate_equipment_assets(spec, inventory, compiled):
    """Check the data-only tier list, authored declarations and quest grant agree."""
    match = TIER_SPEC.fullmatch(spec)
    if not match or match.group(1) == match.group(2):
        raise ValueError("expected two distinct Ward equipment tiers")
    tiers = match.groups()
    declarations = ITEM_DECLARATION.findall(inventory)
    if len(declarations) != len(tiers) or set(declarations) != set(tiers):
        raise ValueError("Ward tiers must match the authored inventory declarations")
    root = ET.fromstring(compiled)
    quests = [quest for quest in root.iter("Quest") if quest.get("name") == QUEST_ID]
    if len(quests) != 1:
        raise ValueError("Expected exactly one Magic Story quest")
    rewards = [phase for phase in quests[0].iter("Phase") if phase.get("type") == "give weapon"]
    if (len(rewards) != 1 or rewards[0].get("name") != "GrantTrialWand"
            or rewards[0].get("weapon_id") != tiers[0] or rewards[0].get("count") != "2"):
        raise ValueError("GrantTrialWand must grant two of the first Ward tier")
    return tiers


def validate_checkpoint_route(compiled, bindings):
    """Validate the whole authored route and the native checkpoint boundaries."""
    if len(bindings) != len(ROUTES):
        raise ValueError("The quest must have exactly nine authored routes")
    seen = set()
    for row in bindings:
        phase = row.get("phase")
        expected = ROUTES.get(phase)
        if (expected is None or phase in seen or row.get("quest") != QUEST_ID
                or row.get("runtime_kind") != "mod" or row.get("provider_mod") != MOD_ID
                or row.get("handler") != expected[0] or row.get("contract_id") != MOD_ID + ":" + expected[0]
                or row.get("arguments") != expected[1] or row.get("wait") != 0
                or row.get("completion") != "fire_and_forget"):
            raise ValueError("The quest route does not match its expected handler and arguments")
        seen.add(phase)
    root = ET.fromstring(compiled)
    quests = [node for node in root.iter("Quest") if node.get("name") == QUEST_ID]
    if len(quests) != 1:
        raise ValueError("Expected exactly one Magic Story quest")
    quest = quests[0]

    expected_phases = set()

    def expect_sequence(parent, expected):
        children = list(parent)
        if len(children) != len(expected) or any(
                node.tag != "Phase" or (node.get("type"), node.get("name")) != spec
                for node, spec in zip(children, expected)):
            raise ValueError("The quest phase order or type does not match the safe route")
        expected_phases.update(children)
        return children

    def path(block, expected):
        children = list(block)
        if len(children) != 1 or children[0].tag != "Path":
            raise ValueError("Each authored quest block must have one path")
        return expect_sequence(children[0], expected)

    def checkpoint(node):
        destinations = node.findall("Destination")
        if len(destinations) != 1 or len(node) != 1 or len(destinations[0]) != 1:
            raise ValueError("The native checkpoint must have one destination")
        destination = destinations[0][0]
        if (destination.tag != "QuestObject" or destination.get("class") != "SpawnPoint"
                or destination.get("name") != "MapStart"):
            raise ValueError("The native checkpoint must use the MapStart spawn point")

    outer = expect_sequence(quest, [
        ("AND", "_"), ("checkpoint", CHECKPOINT_ID), ("wait guard", "CheckpointReached"),
        ("wait guard", "Session1WardLesson"), ("AND", "_"), ("AND", "_"),
        ("AND", "_"), ("AND", "_"),
    ])
    path(outer[0], [("wait guard", "Observe the first spell"), ("wait guard", "MagicReveal")])
    checkpoint(outer[1])
    path(outer[4], [("semaphore", "AwaitWard")])
    path(outer[5], [("wait guard", "WardGranted"), ("semaphore", "AwaitWardReward")])
    path(outer[6], [("wait guard", "ResumeWardCheckpoint"), ("wait guard", "WardCheckpointReplay"),
                    ("semaphore", "HoldWardCheckpoint")])
    completion = path(outer[7], [("give weapon", "GrantTrialWand"), ("wait guard", "WardEquipmentGranted"),
                                ("checkpoint", TRAINED_CHECKPOINT_ID),
                                ("wait guard", "WardTrainedCheckpointReached"),
                                ("wait guard", "WardPracticeII"),
                                ("semaphore", "MagicTrainingComplete")])
    checkpoint(completion[2])
    if set(quest.iter("Phase")) != expected_phases:
        raise ValueError("Unexpected nested quest phases")


def stage(destination: Path) -> int:
    destination.mkdir()
    root = destination.resolve(strict=True)

    package = root / "data/scripts/lua/project" / MOD_ID
    package.mkdir(parents=True)
    for name in ("mod.dluma.json", "main.lua", "trial.lua", "equipment_preference.lua", "floor_recovery.lua", "skills_view.lua",
                 "magic_equipment.lua", "equipment_tiers.lua"):
        shutil.copyfile(TRIAL / name, package / name)
    shutil.copyfile(EXAMPLES / "api-lab/magic_story.lua", package / "magic_story.lua")
    manifest, _ = validate_manifest(package)
    if manifest["id"] != MOD_ID or manifest["scope"] != "project":
        raise PackageError("the staged manifest does not match the Magic Story project mod")
    write_lock(package)
    validate_lock(package)

    quest = root / "data/quests" / MAP_NAME
    map_dir = root / "data/maps" / MAP_NAME
    quest.mkdir(parents=True)
    map_dir.mkdir(parents=True)
    for name in ("dluma_magic_session1.pxsl", "dluma_magic_session1_quest.xml", "dluma_api_lab_invoke.scr"):
        shutil.copyfile(TRIAL / "quest" / name, quest / name)
    shutil.copyfile(quest / "dluma_api_lab_invoke.scr", map_dir / "dluma_api_lab_invoke.scr")

    # These are merge inputs for a compiled Workshop project. Keeping them
    # outside data prevents a partial file from replacing its runtime script.
    snippets = root / "authoring"
    snippets.mkdir()
    shutil.copyfile(TRIAL / "quest/texts_steam_workshop.scr", snippets / "texts_steam_workshop.scr")
    shutil.copyfile(TRIAL / "inventory/trial_wand.scr", snippets / "trial_wand.scr")

    source = quest / "dluma_magic_session1.pxsl"
    output = quest / "dluma_magic_session1_quest.xml"
    validate_equipment_assets(
        (package / "equipment_tiers.lua").read_text(encoding="utf-8"),
        (snippets / "trial_wand.scr").read_text(encoding="utf-8"),
        output.read_bytes(),
    )
    compile_and_emit(
        source_path=source, output_path=output, project_root=root, aliases=(),
        compiler=lambda _source, compiled: compiled.is_file(),
    )
    routes = check_authored_routes(source_path=source, output_path=output, project_root=root)
    if not routes or any(not route.contract_id.startswith(MOD_ID + ":") for route in routes):
        raise ValueError("the quest must route its authored phases to the staged mod")
    sidecar = validate_sidecar(sidecar_path=sidecar_path_for(output), output_path=output, project_root=root)
    validate_checkpoint_route(output.read_bytes(), sidecar["bindings"])
    return len(routes)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("destination", type=Path, help="new directory for the authored payload")
    args = parser.parse_args()
    try:
        routes = stage(args.destination)
    except (OSError, ValueError) as exc:
        print(f"Magic Story staging failed: {exc}", file=sys.stderr)
        return 1
    print(f"Staged the Magic Story payload and validated {routes} quest routes.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
