"""Compare an exact copy of the stock Skills scene against its authored skill files."""
import argparse
from collections import Counter, defaultdict
import json
from pathlib import Path
import re
import sys
import xml.etree.ElementTree as ET
import zipfile

PAUSE = "data/menu/scr/menubackgroundgameplaytabs.xui"
SKILLS = "data/menu/scr/menuskills.xui"
CATALOG = "data/skills/skills_sources.scr"
MAX_BYTES = 8 * 1024 * 1024
TREE_CATEGORIES = ("status", "runner", "fighter", "driver", "legend")


def source_files(source):
    uncommented = re.sub(r"/\*.*?\*/|//[^\n]*", "", source, flags=re.S)
    rows = re.findall(r'\bScript\s*\(\s*"([^"]+)"\s*\)\s*;', uncommented, re.I)
    if (not rows or len(rows) != len(re.findall(r"\bScript\s*\(", uncommented, re.I))
            or any(not re.fullmatch(r"[a-zA-Z0-9_-]+\.xml", name, re.I) for name in rows)
            or len(rows) != len({name.casefold() for name in rows})):
        raise ValueError("Expected unique local XML filenames in skills_sources.scr")
    return rows


def xml(raw, skill_fragment=False):
    if len(raw) > MAX_BYTES:
        raise ValueError("Asset exceeds inspection size limit")
    text = raw.decode("utf-8-sig")
    if skill_fragment:
        # Techland accepts consecutive skill elements and comments with long
        # runs of hyphens; standard XML requires a root and valid comments.
        text = re.sub(r"<!--.*?-->", "", text, flags=re.S)
        text = re.sub(r"^\s*<\?xml[^?]*\?>", "", text, count=1)
        text = "<root>" + text + "</root>"
    if re.search(r"<!\s*(?:DOCTYPE|ENTITY)\b", text, re.I):
        raise ValueError("DTD/entity declarations are not supported")
    return ET.fromstring(text)


def ident(node):
    return node.findtext("Properties/Id") or ""


def scene(data, identity, class_override=None):
    roots = xml(data).findall("XuiScene")
    if (len(roots) != 1 or ident(roots[0]) != identity
            or roots[0].findtext("Properties/ClassOverride") != (class_override or identity)):
        raise ValueError(f"Expected one stock {identity} scene")
    return roots[0]


def named_descendant(node, key):
    matches = [child for child in node.iter() if ident(child) == key]
    if len(matches) != 1:
        raise ValueError(f"Missing or ambiguous stock group {key}")
    return matches[0]


def inspect(pause, skills, definitions):
    outer = scene(pause, "MenuBackgroundTab", "MenuBackgroundGameplayTab")
    inner = scene(skills, "MenuSkills")
    tabs = named_descendant(outer, "tabs")
    skills_tabs = named_descendant(inner, "G_Tabs")
    outer_ids = [
        ident(group) for group in tabs.iter()
        if re.fullmatch(r"G_\d+", ident(group))
        and any(ident(child) == "B_Btn" for child in group)
    ]
    if len(outer_ids) != len(set(outer_ids)):
        raise ValueError("Ambiguous outer pause tab slots")
    declared = defaultdict(lambda: defaultdict(list))
    for name, asset in definitions.items():
        for entry in xml(asset, skill_fragment=True).iter("skill"):
            cat, tier, key = entry.get("cat"), entry.get("tier"), entry.get("id")
            if cat not in TREE_CATEGORIES or tier is None:
                continue
            if not key or not re.fullmatch(r"\d{1,6}", tier, flags=re.ASCII):
                raise ValueError(f"Invalid skill ID or tier in {name}")
            declared[cat][int(tier)].append(key)
    parents = {child: parent for parent in inner.iter() for child in parent}
    trees = {}
    for category in TREE_CATEGORIES:
        label = category.capitalize()
        section_name = f"G_{label}"
        panel_name = f"G_{label}Skills"
        # Synthetic/partial layouts may omit a category. Missing trees are
        # reported by omission, never treated as empty candidate lists.
        if not any(ident(n) == section_name for n in skills_tabs.iter()):
            continue
        section = named_descendant(skills_tabs, section_name)
        panel = named_descendant(section, panel_name)
        buttons = [
            node for node in panel.iter()
            if node.findtext("Properties/ClassOverride") == "UIButton"
            and re.fullmatch(r"G_\d{1,6}", ident(node), flags=re.ASCII)
        ]
        slots = Counter(int(ident(node)[2:]) for node in buttons)
        defs = declared[category]
        chain = []
        element = panel
        while element is not None:
            if ident(element):
                chain.append(ident(element))
            element = parents.get(element)
        nav = ("NavUp", "NavDown", "NavLeft", "NavRight")
        candidates = {}
        for button in buttons:
            tier = int(ident(button)[2:])
            if slots[tier] != 1 or tier in defs:
                continue
            props = button.find("Properties")
            candidates[str(tier)] = {
                "id": ident(button),
                "visual": props.findtext("Visual"),
                "authored_flags": {
                    key: props.findtext(key)
                    for key in ("Show", "Enabled", "CanFocus", "MouseSetsFocus")
                    if props.find(key) is not None
                },
                "outgoing_navigation": {
                    key: props.findtext(key) for key in nav if props.find(key) is not None
                },
                "incoming_navigation": sorted({
                    ident(other) for other in buttons if other is not button
                    and any(other.findtext(f"Properties/{key}") == ident(button) for key in nav)
                }),
            }
        trees[category] = {
            "selector": "/".join(reversed(chain)),
            "declared_on_authored_button": {str(i): defs[i] for i in sorted(defs) if slots[i] == 1},
            "authored_unclaimed": sorted(i for i, count in slots.items() if count == 1 and i not in defs),
            "candidate_details": candidates,
            "ambiguous_button_ids": sorted(i for i, count in slots.items() if count > 1),
            "ambiguous_definitions": {str(i): defs[i] for i in sorted(defs) if len(defs[i]) > 1},
            "declared_without_button": {str(i): defs[i] for i in sorted(defs) if not slots[i]},
        }
    return {"pause_tab_slots": outer_ids, "skill_trees": trees, "live_verified": False}


def read_asset(asset_root, member):
    if isinstance(asset_root, Path):
        target = asset_root / member
        with target.open("rb") as stream:
            result = stream.read(MAX_BYTES + 1)
    else:
        matches = [item for item in asset_root.infolist() if item.filename.casefold() == member.casefold()]
        if len(matches) != 1 or matches[0].file_size > MAX_BYTES:
            raise ValueError(f"Missing, ambiguous or oversized archive asset: {member}")
        result = asset_root.read(matches[0])
    if len(result) > MAX_BYTES:
        raise ValueError(f"Oversized asset: {member}")
    return result


def skill_catalog(definitions):
    """Return authoring IDs, not the skills a player has acquired."""
    rows, seen = [], set()
    for name, asset in sorted(definitions.items(), key=lambda pair: pair[0].casefold()):
        for entry in xml(asset, skill_fragment=True).iter("skill"):
            key, category = entry.get("id", ""), entry.get("cat", "")
            if not re.fullmatch(r"[A-Za-z0-9_]{1,128}", key) or not re.fullmatch(
                r"[A-Za-z0-9_]{1,64}", category
            ):
                raise ValueError(f"Invalid skill ID or category in {name}")
            if key.casefold() in seen:
                raise ValueError(f"Duplicate skill ID: {key}")
            seen.add(key.casefold())
            row = {"id": key, "category": category, "source": name}
            for attribute, field in (
                ("tier", "tier"), ("max_level", "max_level"), ("skill_points", "point_cost")
            ):
                value = entry.get(attribute)
                if value is not None:
                    if not re.fullmatch(r"[0-9]{1,6}", value):
                        raise ValueError(f"Invalid {attribute} for {key}")
                    row[field] = int(value)
            for attribute, field in (("skill_points_type", "point_pool"), ("auto_install", "auto_install")):
                value = entry.get(attribute)
                if value is not None:
                    row[field] = value
            rows.append(row)
    return {"scope": "authored_definitions", "live_verified": False, "count": len(rows), "skills": rows}


def inspect_assets(asset_root, catalog=False):
    source = read_asset(asset_root, CATALOG).decode("utf-8-sig")
    files = {name: read_asset(asset_root, f"data/skills/{name}") for name in source_files(source)}
    if catalog:
        return skill_catalog(files)
    return inspect(read_asset(asset_root, PAUSE), read_asset(asset_root, SKILLS), files)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=Path, help="Local Data0.pak or extracted root containing data/")
    parser.add_argument("--catalog", action="store_true",
                        help="List authored stock IDs and declared fields only; not player ownership")
    args = parser.parse_args()
    try:
        if args.input.is_dir():
            result = inspect_assets(args.input, catalog=args.catalog)
        else:
            with zipfile.ZipFile(args.input) as archive:
                result = inspect_assets(archive, catalog=args.catalog)
    except (OSError, ValueError, ET.ParseError, zipfile.BadZipFile) as exc:
        print(f"Stock Skills audit: {exc}", file=sys.stderr)
        return 1
    print(json.dumps(result, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
