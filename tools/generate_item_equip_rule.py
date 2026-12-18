#!/usr/bin/env python3
"""Generate a standalone Workshop quest for a named item-equip restriction."""

from __future__ import annotations

import argparse
import os
from pathlib import Path
import re
import sys
import xml.etree.ElementTree as ET


MAP_NAME = re.compile(r"[A-Za-z0-9_-]{1,64}", re.ASCII)
MAX_ID_BYTES = 127


def _identifier(value: str, label: str) -> str:
    if not isinstance(value, str) or not value or value != value.strip():
        raise ValueError(f"{label} must be a nonempty name without surrounding whitespace")
    try:
        size = len(value.encode("utf-8"))
    except UnicodeEncodeError as exc:
        raise ValueError(f"{label} must be valid UTF-8 text") from exc
    if size > MAX_ID_BYTES or any(
        ord(char) < 32 or 0x7F <= ord(char) <= 0x9F or ord(char) in (0xFFFE, 0xFFFF)
        for char in value
    ):
        raise ValueError(f"{label} must be at most {MAX_ID_BYTES} UTF-8 bytes with no control characters")
    return value


def generate_quest(map_name: str, quest_id: str, item_id: str) -> bytes:
    """Return a complete quest XML document for an author-declared item.

    The quest starts at ReadyItemEquip. Once started, an existing DLUMA
    quest transition can select BlockItemEquip or AllowItemEquip. The
    restrictions apply to the named item definition in the current player.
    """
    if not isinstance(map_name, str) or not MAP_NAME.fullmatch(map_name):
        raise ValueError("map name must contain 1-64 ASCII letters, digits, underscores, or hyphens")
    quest_id = _identifier(quest_id, "quest ID")
    item_id = _identifier(item_id, "item ID")

    root = ET.Element("QuestsDefinitions", {"level": map_name})
    quest = ET.SubElement(root, "Quest", {"name": quest_id, "final": "true"})
    for begin, operation, hold in (
        ("ReadyItemEquip", None, "HoldItemEquipReady"),
        ("BlockItemEquip", "block_item", "HoldItemEquipBlocked"),
        ("AllowItemEquip", "unblock_item", "HoldItemEquipAllowed"),
    ):
        block = ET.SubElement(quest, "Phase", {"type": "AND", "name": "_"})
        path = ET.SubElement(block, "Path")
        ET.SubElement(path, "Phase", {
            "type": "wait guard", "name": begin,
            "time": "0", "time2p": "0", "time3p": "0", "time4p": "0",
        })
        if operation:
            ET.SubElement(path, "Phase", {
                "type": "player control", "name": "_", operation: item_id,
            })
        ET.SubElement(path, "Phase", {"type": "semaphore", "name": hold})

    ET.indent(root, space="  ")
    return ET.tostring(root, encoding="utf-8", xml_declaration=True) + b"\n"


def write_quest(output: Path, map_name: str, quest_id: str, item_id: str) -> None:
    """Write a new quest without replacing an existing destination."""
    document = generate_quest(map_name, quest_id, item_id)
    output = Path(output)
    with output.open("xb") as stream:
        try:
            stream.write(document)
            stream.flush()
            os.fsync(stream.fileno())
        except OSError:
            # Remove a partial output only while the path still identifies
            # the file this call created.
            try:
                same_file = os.path.samestat(os.fstat(stream.fileno()), output.stat())
            except OSError:
                same_file = False
            stream.close()
            if same_file:
                output.unlink(missing_ok=True)
            raise


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--map", required=True, dest="map_name", help="Workshop map name")
    parser.add_argument("--quest", required=True, help="new quest ID")
    parser.add_argument("--item", required=True, help="authored inventory item ID")
    parser.add_argument("--output", required=True, type=Path, help="new quest XML file")
    args = parser.parse_args()
    try:
        write_quest(args.output, args.map_name, args.quest, args.item)
    except (OSError, ValueError) as exc:
        print(f"Could not create item-equip quest: {exc}", file=sys.stderr)
        return 1
    print(f"Created {args.output}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
