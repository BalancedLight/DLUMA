"""Validate named XUI controls and print a Lua table for a segmented XP bar."""
import argparse
import re
import xml.etree.ElementTree as ET
from pathlib import Path

MAX_BYTES = 8 * 1024 * 1024
ID = re.compile(r"[A-Za-z0-9_.-]{1,96}\Z")


class XuiTreeBuilder(ET.TreeBuilder):
    def doctype(self, name, pubid, system):
        raise ValueError("DOCTYPE is not supported in an authored XUI file")


def child_with_id(parent, identifier):
    matches = [
        node for node in parent
        if (node.findtext("Properties/Id") or "").casefold() == identifier.casefold()
    ]
    if len(matches) > 1:
        raise ValueError(f"ambiguous direct child: {identifier}")
    if not matches or matches[0].findtext("Properties/Id") != identifier:
        raise ValueError(f"control not found (check exact ID and parent): {identifier}")
    return matches[0]


def paths_for_bar(data, group, fills):
    """Resolve an exact scene-relative group and ordered, direct fill IDs."""
    if len(data) > MAX_BYTES:
        raise ValueError("XUI exceeds the 8 MiB size limit")
    group_parts = group.split("/")
    if not 1 <= len(fills) <= 128 or not 1 <= len(group_parts) <= 12:
        raise ValueError("provide 1 to 128 fill IDs and a group path at most 12 levels deep")
    if not all(ID.fullmatch(s) and s not in (".", "..") for s in [*group_parts, *fills]):
        raise ValueError("use simple exact control IDs and separate group ancestors with /")
    if len({name.casefold() for name in fills}) != len(fills):
        raise ValueError("duplicate fill ID")
    root = ET.fromstring(data, parser=ET.XMLParser(target=XuiTreeBuilder()))
    scenes = root.findall("XuiScene")
    if root.tag != "XuiCanvas" or len(scenes) != 1:
        raise ValueError("expected an XuiCanvas with one XuiScene")
    node = scenes[0]
    for part in group_parts:
        node = child_with_id(node, part)
    for fill in fills:
        if len(group) + len(fill) + 1 > 255:
            raise ValueError(f"control path exceeds 255 characters: {fill}")
        child_with_id(node, fill)
    return [f"{group}/{fill}" for fill in fills]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("file", type=Path)
    parser.add_argument("--group", required=True, help="Exact scene-relative group path")
    parser.add_argument("--fill", nargs="+", required=True, help="Direct fill IDs in visual fill order")
    args = parser.parse_args()
    try:
        with args.file.open("rb") as xui:
            paths = paths_for_bar(xui.read(MAX_BYTES + 1), args.group, args.fill)
    except (OSError, ET.ParseError, ValueError) as error:
        parser.exit(1, f"XP bar: {error}\n")
    print("local controls = {")
    for path in paths:
        print(f'    "{path}",')
    print("}")


if __name__ == "__main__":
    main()
