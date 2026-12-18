"""Build a private API Lab overlay for one pre-existing Runner menu button."""
import argparse
import codecs
import copy
import hashlib
import json
import re
from pathlib import Path
import sys
import xml.etree.ElementTree as ET
from xml.parsers import expat
import zipfile

from inspect_stock_skills import CATALOG, PAUSE, SKILLS, inspect, named_descendant, read_asset, scene, source_files, xml
from dluma_mod_package import PackageError, validate_lock, validate_manifest, write_lock

COMMON = "data/skills/common_skills.xml"
SKILL_ID = "DLUMAApiLabRunnerSlot7"
TIER = 7
ORIGINAL_POSITION = "713.999939,461.999969,0.000000"
GRID_POSITION = "480.000000,273.000000,0.000000"
LAB_CATALOG = "data/locale/En/loader_texts_all.scr"
ACTION_MOD_ID = "example.skills-purchase-trial"
ACTION_TRIAL = Path(__file__).resolve().parents[1] / "examples/skills-purchase-trial"


def prepare_purchase_setup(data):
    """Stage the authored level that grants one point in the isolated lab."""
    if b"/*" in data or b"\0" in data:
        raise ValueError("Cannot identify an unambiguous Runner level in this setup")
    matches = list(re.finditer(
        rb'^[ \t]*Level[ \t]*\([ \t]*([0-9]+)[ \t]*,[ \t]*"Runner"[ \t]*\)[ \t]*;[ \t]*\r?$',
        data, re.MULTILINE,
    ))
    if len(matches) != 1 or matches[0][1] != b"1":
        raise ValueError("Expected exactly one authored level-1 Runner statement")
    start, end = matches[0].span(1)
    return data[:start] + b"2" + data[end:]


def properties_offsets(data):
    parser = expat.ParserCreate()
    starts, spans = [], []
    def start(tag, _):
        if tag == "Properties":
            starts.append(parser.CurrentByteIndex)
    def end(tag):
        if tag == "Properties":
            spans.append((starts.pop(), parser.CurrentByteIndex))
    parser.StartElementHandler = start
    parser.EndElementHandler = end
    parser.Parse(data, True)
    return sorted(spans)


def build_overlay(pause, original, definitions):
    findings = inspect(pause, original, definitions)["skill_trees"].get("runner", {})
    candidate = findings.get("candidate_details", {}).get(str(TIER))
    existing = findings.get("declared_on_authored_button", {}).get("8")
    if (not candidate or not existing or len(existing) != 1 or candidate["id"] != "G_7"
            or candidate["visual"] != "SkillButtonBigV"
            or candidate["incoming_navigation"]
            or candidate["authored_flags"] != {"Show": "false", "Enabled": "false"}):
        raise ValueError("The stock Runner slot does not match the lab fixture")
    common = definitions.get("common_skills.xml")
    if common is None:
        raise ValueError("Missing common_skills.xml")
    if any(skill.get("id", "").casefold() == SKILL_ID.casefold()
           for item in definitions.values() for skill in xml(item, True).iter("skill")):
        raise ValueError("The lab skill ID is already declared")

    inner = scene(original, "MenuSkills")
    panel = named_descendant(named_descendant(inner, "G_Runner"), "G_RunnerSkills")
    target = named_descendant(panel, "G_7").find("Properties")
    neighbor = named_descendant(panel, "G_8").find("Properties")
    if target.findtext("NavLeft") != "G_10" or neighbor.find("NavRight") is not None:
        raise ValueError("The navigation edge is no longer available")
    if target.findtext("Position") != ORIGINAL_POSITION:
        raise ValueError("Unexpected lab slot anchor")
    # Place the button one column to the right of Look Back, within Adept.
    x, y, _ = map(float, GRID_POSITION.split(","))
    for sibling in panel.findall("./*/Properties"):
        sibling_id = sibling.findtext("Id", "")
        position = sibling.findtext("Position")
        if sibling is target or not sibling_id.startswith("G_") or not position:
            continue
        px, py, _ = map(float, position.split(","))
        if abs(px - x) < 52 and abs(py - y) < 52:
            raise ValueError("The lab grid position is occupied")
    fields = {
        target: ((b"<Show>false</Show>", b"<Show>true</Show>"),
                 (b"<Enabled>false</Enabled>", b"<Enabled>true</Enabled>"),
                 (b"<NavLeft>G_10</NavLeft>", b"<NavLeft>G_8</NavLeft>"),
                 (f"<Position>{ORIGINAL_POSITION}</Position>".encode("ascii"),
                  f"<Position>{GRID_POSITION}</Position>".encode("ascii"))),
        neighbor: (),
    }
    root = xml(original)
    main = root.find("XuiScene")
    all_props = list(root.iter("Properties"))
    body_props = list(inner.iter("Properties"))
    main_props = list(main.iter("Properties"))
    spans = properties_offsets(original)
    if len(all_props) != len(spans) or len(body_props) != len(main_props):
        raise ValueError("The stock document's Properties structure is ambiguous")
    edits = []
    for props, changes in fields.items():
        twin = main_props[body_props.index(props)]
        start, end = spans[all_props.index(twin)]
        block = original[start:end]
        if not block.startswith(b"<Properties>"):
            raise ValueError("Unexpected native property block")
        for old, new in changes:
            if block.count(old) != 1:
                raise ValueError("Expected an exact enabled/navigation field in the stock file")
            block = block.replace(old, new)
        if props is neighbor:
            newline = b"\r\n" if b"\r\n" in block else b"\n"
            block += b"<NavRight>G_7</NavRight>" + newline
        edits.append((start, end, block))
    patched = original
    for start, end, block in sorted(edits, reverse=True):
        patched = patched[:start] + block + patched[end:]

    # Verify the full parsed tree becomes equivalent when just
    # the five allowed field changes are reversed in the modified document.
    checked = xml(patched)
    new_panel = named_descendant(named_descendant(checked, "G_Runner"), "G_RunnerSkills")
    new_target = named_descendant(new_panel, "G_7").find("Properties")
    new_neighbor = named_descendant(new_panel, "G_8").find("Properties")
    for name, old, new in (("Show", "false", "true"), ("Enabled", "false", "true"),
                           ("NavLeft", "G_10", "G_8"),
                           ("Position", ORIGINAL_POSITION, GRID_POSITION)):
        field = new_target.find(name)
        if field is None or field.text != new:
            raise ValueError(f"Generated field {name} did not round trip")
        field.text = old
    edge = new_neighbor.find("NavRight")
    if edge is None or edge.text != "G_7":
        raise ValueError("Added focus edge did not round trip")
    new_neighbor.remove(edge)
    if ET.canonicalize(ET.tostring(root, encoding="unicode"), strip_text=True) != \
       ET.canonicalize(ET.tostring(checked, encoding="unicode"), strip_text=True):
        raise ValueError("Unrelated Skills controls changed")

    # An inert, map-lab-only definition; deliberately no stock gameplay effects.
    stock_def = (
        f'<skill id="{SKILL_ID}" cat="runner" tier="7" max_level="1" '
        f'desc_params="lookback;P;M:{SKILL_ID}" skill_points="1" skill_points_type="Runner">\n'
        '    <level_req type="Runner" value="1"/>\n'
        '</skill>\n'
    ).encode("ascii")
    patched_common = common + b"\n" + stock_def
    after = inspect(pause, patched, {**definitions, "common_skills.xml": patched_common})
    if after["skill_trees"]["runner"]["declared_on_authored_button"].get("7") != [SKILL_ID]:
        raise ValueError("Generated catalog does not bind exactly one lab skill")
    return {SKILLS: patched, COMMON: patched_common}


def build_startup_pack(base, destination, overlay):
    """Build the private startup test pack without modifying the input pack."""
    if set(overlay) != {SKILLS, COMMON}:
        raise ValueError("Unexpected lab pack overlay")
    members = base.infolist()
    names = [member.filename.casefold() for member in members]
    if len(set(names)) != len(names) or set(overlay).intersection(names):
        raise ValueError("Ambiguous or occupied lab pack entry")
    catalog = read_asset(base, LAB_CATALOG)
    encoding = ("utf-16-le" if catalog.startswith(codecs.BOM_UTF16_LE) else
                "utf-16-be" if catalog.startswith(codecs.BOM_UTF16_BE) else "utf-8")
    if SKILL_ID.casefold() in catalog.decode(encoding).casefold():
        raise ValueError("The test skill is already localized")
    strings = (
        f'\r\nString("Skill_{SKILL_ID}", "Lab: Second Wind")\r\n'
        f'String("SkillDesc_{SKILL_ID}", "API Lab test skill. No gameplay effect.")\r\n'
    ).encode(encoding)
    with zipfile.ZipFile(destination, "w", compression=zipfile.ZIP_DEFLATED) as rebuilt:
        rebuilt.comment = base.comment
        for member in members:
            contents = base.read(member)
            if member.filename.casefold() == LAB_CATALOG.casefold():
                contents += strings
            rebuilt.writestr(copy.copy(member), contents)
        for name, contents in overlay.items():
            rebuilt.writestr(name, contents)


def stage_action_proof(output, source=ACTION_TRIAL):
    """Copy and lock the isolated project mod without modifying its source."""
    originals = {name: (source / name).read_bytes() for name in ("mod.dluma.json", "main.lua")}
    package = output / "action-proof/data/scripts/lua/project" / ACTION_MOD_ID
    package.mkdir(parents=True)
    for name, data in originals.items():
        with (package / name).open("xb") as stream:
            stream.write(data)
    manifest, _ = validate_manifest(package)
    if (manifest["id"] != ACTION_MOD_ID or manifest["scope"] != "project"
            or manifest["language"] != "lua" or manifest["entry"] != "main.lua"):
        raise PackageError("the staged action proof manifest does not match the lab project")
    write_lock(package)
    validate_lock(package)
    if any((package / name).read_bytes() != data for name, data in originals.items()):
        raise PackageError("the staged action proof differs from the authored source")
    return {"native_skill_id": SKILL_ID, "mod_id": ACTION_MOD_ID,
            "package": package.relative_to(output).as_posix(),
            "sha256": {name: hashlib.sha256(data).hexdigest() for name, data in originals.items()}}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=Path, help="Local stock Data0.pak")
    parser.add_argument("output", type=Path, help="New staging directory, not a live game directory")
    parser.add_argument("--base-pack", type=Path, help="Stock DLUMA pack for a lab-only startup pack")
    parser.add_argument("--lab-player-setup", type=Path,
                        help="Read the disposable Lab setup and stage a separate one-point fixture")
    parser.add_argument("--action-proof", action="store_true",
                        help="also stage the locked, isolated Lab purchase action project")
    args = parser.parse_args()
    try:
        with zipfile.ZipFile(args.input) as package:
            listed = source_files(read_asset(package, CATALOG).decode("utf-8-sig"))
            definitions = {name: read_asset(package, f"data/skills/{name}") for name in listed}
            original = read_asset(package, SKILLS)
            output = build_overlay(read_asset(package, PAUSE), original, definitions)
        setup = args.lab_player_setup.read_bytes() if args.lab_player_setup else None
        trial = prepare_purchase_setup(setup) if setup is not None else None
        args.output.mkdir()
        if trial is not None:
            (args.output / "lab-purchase-player-setup.scr").write_bytes(trial)
        for path, data in output.items():
            target = args.output / path
            target.parent.mkdir(parents=True, exist_ok=True)
            with target.open("xb") as stream:
                stream.write(data)
        if args.base_pack:
            with zipfile.ZipFile(args.base_pack) as base, (args.output / "dluma.pak").open("xb") as dest:
                build_startup_pack(base, dest, output)
        action_proof = stage_action_proof(args.output) if args.action_proof else None
        metadata = {
            "map": "dluma_api_lab",
            "skill": SKILL_ID,
            "tier": TIER,
            "live_verified": False,
            "purchase_setup": None if trial is None else {
                "input_sha256": hashlib.sha256(setup).hexdigest(),
                "staged_sha256": hashlib.sha256(trial).hexdigest(),
                "expected_native_agility_points": 1,
            },
            "inputs": {SKILLS: hashlib.sha256(original).hexdigest(),
                       COMMON: hashlib.sha256(definitions["common_skills.xml"]).hexdigest()},
            "outputs": {path: hashlib.sha256(data).hexdigest() for path, data in output.items()},
        }
        if action_proof is not None:
            metadata["action_proof"] = action_proof
        (args.output / "stock-skills-lab.json").write_text(json.dumps(
            metadata, indent=2) + "\n", encoding="utf-8")
    except (OSError, ValueError, ET.ParseError, expat.ExpatError, zipfile.BadZipFile) as exc:
        print(f"Stock Skills lab overlay: {exc}", file=sys.stderr)
        return 1
    print(f"Staged private lab overlay at {args.output} (not installed, not live-verified)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
