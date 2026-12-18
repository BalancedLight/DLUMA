import subprocess
import sys
import os
import xml.etree.ElementTree as ET
from pathlib import Path

import pytest


ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from generate_item_equip_rule import generate_quest, write_quest


@pytest.mark.parametrize("item", ["Throwable_Decoy", "Medkit_HealthPackLarge", "fixture:wand & lantern"])
def test_generated_quest_has_independent_held_stages(item):
    root = ET.fromstring(generate_quest("fixture_map", "Quest_Fixture", item))
    assert root.tag == "QuestsDefinitions" and root.attrib == {"level": "fixture_map"}
    quest, = root
    assert quest.tag == "Quest" and quest.attrib == {"name": "Quest_Fixture", "final": "true"}
    paths = [list(block.find("Path")) for block in quest]
    assert len(paths) == 3
    assert [[(node.get("type"), node.get("name")) for node in path] for path in paths] == [
        [("wait guard", "ReadyItemEquip"), ("semaphore", "HoldItemEquipReady")],
        [("wait guard", "BlockItemEquip"), ("player control", "_"), ("semaphore", "HoldItemEquipBlocked")],
        [("wait guard", "AllowItemEquip"), ("player control", "_"), ("semaphore", "HoldItemEquipAllowed")],
    ]
    assert paths[1][1].attrib == {"type": "player control", "name": "_", "block_item": item}
    assert paths[2][1].attrib == {"type": "player control", "name": "_", "unblock_item": item}
    for path in paths:
        assert {key: path[0].get(key) for key in ("time", "time2p", "time3p", "time4p")} == {
            "time": "0", "time2p": "0", "time3p": "0", "time4p": "0",
        }


@pytest.mark.parametrize(("map_name", "quest_id", "item_id"), [
    ("../unsafe", "Quest", "item"),
    ("map/name", "Quest", "item"),
    ("", "Quest", "item"),
    ("x" * 65, "Quest", "item"),
    ("lab", "", "item"),
    ("lab", " Quest", "item"),
    ("lab", "Quest", ""),
    ("lab", "Quest", "item\x00other"),
    ("lab", "Quest", "x" * 128),
    ("lab", "Quest", "\ud800"),
])
def test_invalid_inputs_never_create_a_file(tmp_path, map_name, quest_id, item_id):
    output = tmp_path / "quest.xml"
    with pytest.raises(ValueError):
        write_quest(output, map_name, quest_id, item_id)
    assert list(tmp_path.iterdir()) == []


def test_existing_output_is_not_replaced(tmp_path):
    output = tmp_path / "quest.xml"
    output.write_bytes(b"existing")
    with pytest.raises(FileExistsError):
        write_quest(output, "lab", "Quest", "Throwable_Decoy")
    assert output.read_bytes() == b"existing"
    assert list(tmp_path.iterdir()) == [output]


def test_failed_write_removes_the_new_partial_file(tmp_path, monkeypatch):
    output = tmp_path / "quest.xml"

    def fail_sync(_descriptor):
        raise OSError("fixture sync failure")

    monkeypatch.setattr(os, "fsync", fail_sync)
    with pytest.raises(OSError, match="fixture sync failure"):
        write_quest(output, "lab", "Quest", "Throwable_Decoy")
    assert list(tmp_path.iterdir()) == []


def test_cli_writes_a_new_quest_and_refuses_a_second_write(tmp_path):
    output = tmp_path / "new quest.xml"
    command = [
        sys.executable, str(ROOT / "tools/generate_item_equip_rule.py"),
        "--map", "dluma_api_lab", "--quest", "Quest_Trial",
        "--item", "Throwable_Decoy", "--output", str(output),
    ]
    first = subprocess.run(command, capture_output=True, text=True, timeout=20)
    assert first.returncode == 0, first.stderr
    assert ET.parse(output).getroot().find("Quest").get("name") == "Quest_Trial"
    before = output.read_bytes()
    second = subprocess.run(command, capture_output=True, text=True, timeout=20)
    assert second.returncode != 0 and "Could not create item-equip quest" in second.stderr
    assert output.read_bytes() == before
