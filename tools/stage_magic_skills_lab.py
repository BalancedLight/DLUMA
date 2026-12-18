"""Stage a hidden, project-owned Magic page in a private Skills XUI copy."""
import argparse
import hashlib
import json
import math
from pathlib import Path
import re
import shutil
import xml.etree.ElementTree as ET
from xml.parsers import expat
import zipfile

SKILLS = "data/menu/scr/menuskills.xui"
TEMPLATE = Path(__file__).resolve().parents[1] / "examples/api-lab/magic-skills-controls.xui"
MAX_BYTES = 8 * 1024 * 1024
MAGIC_LEFT = r"..\..\G_Legend\G_Inner\B_Btn"
LEGEND_RIGHT = r"..\..\ApiLabMagicEntry\G_Inner\B_Btn"


def layout_plan(driver_visible):
    """Return proposed overview group rectangles in G_Tabs coordinates."""
    groups = ["G_Status", "G_Runner", "G_Fighter"]
    if driver_visible:
        groups.append("G_Driver")
    groups += ["G_Legend", "ApiLabMagicEntry"]
    width, stride = (160, 172) if driver_visible else (192, 208)
    return [{"id": name, "x": index * stride, "width": width,
             "previous": groups[index - 1] if index else None,
             "next": groups[index + 1] if index + 1 < len(groups) else None}
            for index, name in enumerate(groups)]


def parse(data):
    if len(data) > MAX_BYTES or re.search(br"<!\s*(?:DOCTYPE|ENTITY)\b", data, re.I):
        raise ValueError("Unsupported XUI document")
    return ET.fromstring(data)


def stock_layout(stock):
    root = parse(stock)
    scenes = root.findall("XuiScene")
    if len(scenes) != 1 or scenes[0].findtext("Properties/Id") != "MenuSkills":
        raise ValueError("Expected one MenuSkills scene")
    screens = [node for node in scenes[0].findall("AdvGroup")
               if node.findtext("Properties/Id") == "screen"]
    if len(screens) != 1:
        raise ValueError("Expected one screen group")
    tabs = [node for node in screens[0].findall("AdvGroup")
            if node.findtext("Properties/Id") == "G_Tabs"]
    if len(tabs) != 1:
        raise ValueError("Expected one G_Tabs group")
    tabs = tabs[0]
    width = float(tabs.findtext("Properties/Width", "0"))
    frames = [node.findtext("Name") for node in tabs.findall("Timelines/NamedFrames/NamedFrame")]
    if width != 1024 or "Layout4" not in frames or "Layout5" not in frames:
        raise ValueError("Expected the stock four/five-tab layout")
    groups = {}
    for name in ("G_Status", "G_Runner", "G_Fighter", "G_Driver", "G_Legend"):
        matches = [node for node in tabs.findall("AdvGroup") if node.findtext("Properties/Id") == name]
        if len(matches) != 1:
            raise ValueError(f"Missing or ambiguous stock tab {name}")
        node = matches[0]
        inner = [child for child in node.findall("AdvGroup")
                 if child.findtext("Properties/Id") == "G_Inner"]
        buttons = [] if len(inner) != 1 else [child for child in inner[0].findall("AdvButton")
                                               if child.findtext("Properties/Id") == "B_Btn"]
        if len(buttons) != 1:
            raise ValueError(f"Missing or ambiguous stock focus control {name}")
        if len(buttons[0].findall("Properties/NavRight")) > 1:
            raise ValueError(f"Ambiguous stock right navigation {name}")
        position = [float(part) for part in node.findtext("Properties/Position", "0,0,0").split(",")]
        group_width = float(node.findtext("Properties/Width", "0"))
        if len(position) != 3 or not all(math.isfinite(value) for value in position) \
                or not math.isfinite(group_width) or group_width <= 0:
            raise ValueError(f"Invalid stock group geometry {name}")
        groups[name] = {"position": position, "width": group_width,
                        "shown": node.findtext("Properties/Show", "true") != "false",
                        "button": f"{name}/G_Inner/B_Btn",
                        "button_position": buttons[0].findtext("Properties/Position", "0,0,0"),
                        "nav_left": buttons[0].findtext("Properties/NavLeft"),
                        "nav_right": buttons[0].findtext("Properties/NavRight")}
    return {"width": width, "frames": frames, "groups": groups}


def stage_insertions(stock, template):
    stock_layout(stock)
    root = parse(stock)
    scenes = root.findall("XuiScene")
    if (root.tag != "XuiCanvas" or len(scenes) != 1
            or scenes[0].findtext("Properties/Id") != "MenuSkills"
            or scenes[0].findtext("Properties/ClassOverride") != "MenuSkills"):
        raise ValueError("Expected one MenuSkills scene")
    groups = scenes[0].findall("AdvGroup")
    targets = [index for index, group in enumerate(groups)
               if group.findtext("Properties/Id") == "screen"]
    if len(targets) != 1 or len(groups[targets[0]].findall("Timelines")) != 1:
        raise ValueError("Expected one screen group with one direct timeline")
    screen = groups[targets[0]]
    tab_groups = screen.findall("AdvGroup")
    tab_indices = [index for index, group in enumerate(tab_groups)
                   if group.findtext("Properties/Id") == "G_Tabs"]
    if len(tab_indices) != 1 or len(tab_groups[tab_indices[0]].findall("Timelines")) != 1:
        raise ValueError("Expected one G_Tabs group with one direct timeline")
    timelines = tab_groups[tab_indices[0]].find("Timelines")
    frame_rows = [(node.findtext("Name"), node.findtext("Time"))
                  for node in timelines.findall("NamedFrames/NamedFrame")]
    if frame_rows != [("Layout4", "0"), ("Layout5", "1")]:
        raise ValueError("Expected unmodified Layout4 and Layout5 frames")
    expected_tracks = {
        "G_Status": ["Width", "Position"], "G_Runner": ["Width", "Position"],
        "G_Fighter": ["Position", "Width"], "G_Legend": ["Width", "Position"],
        "G_Driver": ["Position", "Width", "Show"],
    }
    tracks = timelines.findall("Timeline")
    if len(tracks) != len(expected_tracks):
        raise ValueError("Unexpected stock timeline count")
    seen = set()
    for track in tracks:
        name = track.findtext("Id")
        props = [node.text for node in track.findall("TimelineProp")]
        keys = track.findall("KeyFrame")
        if (name in seen or name not in expected_tracks or props != expected_tracks[name]
                or [key.findtext("Time") for key in keys] != ["0", "1"]
                or any(len(key.findall("Prop")) != len(props) for key in keys)):
            raise ValueError("Unexpected stock timeline structure")
        seen.add(name)
    if any((item.text or "").casefold() in {"apilabmagicpage", "apilabmagicentry"}
           for item in root.iter("Id")):
        raise ValueError("Magic page or entry already exists")

    authored = parse(template)
    authored_groups = authored.findall("XuiScene/AdvGroup")
    groups_by_id = {group.findtext("Properties/Id"): group for group in authored_groups}
    if len(authored_groups) != 2 or set(groups_by_id) != {"ApiLabMagicPage", "ApiLabMagicEntry"}:
        raise ValueError("Expected one Magic page and one overview entry")
    page, entry = groups_by_id["ApiLabMagicPage"], groups_by_id["ApiLabMagicEntry"]
    if page.findtext("Properties/Show") != "false" or entry.findtext("Properties/Show") != "false":
        raise ValueError("Magic page and entry must start hidden")
    inners = [node for node in entry.findall("AdvGroup") if node.findtext("Properties/Id") == "G_Inner"]
    buttons = list(entry.iter("AdvButton"))
    if (len(inners) != 1 or len(buttons) != 1 or buttons[0] not in list(inners[0])
            or buttons[0].findtext("Properties/Id") != "B_Btn"
            or buttons[0].findtext("Properties/NavLeft") != MAGIC_LEFT
            or buttons[0].findtext("Properties/CanFocus") != "true"
            or buttons[0].find("Properties/NavRight") is not None):
        raise ValueError("Expected one Magic entry focus button linked to Legend")
    controls = [node for node in page if node.tag == "AdvGroup"]
    direct = {node.findtext("Properties/Id"): node for node in controls}
    if len(controls) != 3 or set(direct) != {"MagicSpark", "MagicXP", "WardIcon"}:
        raise ValueError("Magic page controls are incomplete")
    texts = [node.findtext("Properties/Id") for node in page if node.tag == "MyText"]
    expected_texts = {"MagicTitle", "MagicLevel", "MagicXPText", "MagicPoints",
                      "SparkLabel", "WardLabel", "WardRank"}
    if len(texts) != len(expected_texts) or set(texts) != expected_texts:
        raise ValueError("Magic page progression text controls are incomplete")
    buttons = [node for node in page if node.tag == "AdvButton"]
    if (len(buttons) != 1 or buttons[0].findtext("Properties/Id") != "WardPurchase"
            or buttons[0].findtext("Properties/CanFocus") != "true"):
        raise ValueError("Expected the authored Ward purchase control")
    fills = [node.findtext("Properties/Id") for node in direct["MagicXP"]
             if node.tag == "IUIAARectangle"]
    if fills != ["Track", *(f"Fill{i:02d}" for i in range(1, 9))]:
        raise ValueError("Magic XP controls do not match the binding")

    parser = expat.ParserCreate()
    stack, offsets = [], {}
    group_index = -1
    current_group = None
    child_index = -1
    current_child = None
    track_index = -1

    def start(name, _attrs):
        nonlocal group_index, current_group, child_index, current_child, track_index
        if stack == ["XuiCanvas", "XuiScene"] and name == "AdvGroup":
            group_index += 1
            current_group = group_index
            child_index = -1
        if (stack == ["XuiCanvas", "XuiScene", "AdvGroup"]
                and current_group == targets[0] and name == "AdvGroup"):
            child_index += 1
            current_child = child_index
        if (stack == ["XuiCanvas", "XuiScene", "AdvGroup"]
                and current_group == targets[0] and name == "Timelines"):
            offsets["page"] = parser.CurrentByteIndex
        if (stack == ["XuiCanvas", "XuiScene", "AdvGroup", "AdvGroup"]
                and current_group == targets[0] and current_child == tab_indices[0]
                and name == "Timelines"):
            offsets["entry"] = parser.CurrentByteIndex
        if (stack == ["XuiCanvas", "XuiScene", "AdvGroup", "AdvGroup", "Timelines"]
                and current_group == targets[0] and current_child == tab_indices[0]
                and name == "Timeline"):
            track_index += 1
        stack.append(name)

    def end(name):
        prefix = ["XuiCanvas", "XuiScene", "AdvGroup", "AdvGroup", "Timelines"]
        if current_group == targets[0] and current_child == tab_indices[0]:
            if stack == prefix + ["NamedFrames"] and name == "NamedFrames":
                offsets["frames"] = parser.CurrentByteIndex
            elif stack == prefix + ["Timeline"] and name == "Timeline":
                offsets[f"track:{track_index}"] = parser.CurrentByteIndex
            elif stack == prefix and name == "Timelines":
                offsets["newtrack"] = parser.CurrentByteIndex
        stack.pop()

    parser.StartElementHandler = start
    parser.EndElementHandler = end
    parser.Parse(stock, True)
    wanted = {"page", "entry", "frames", "newtrack"} | {f"track:{i}" for i in range(len(tracks))}
    if set(offsets) != wanted or any(
            not stock[offsets[key]:].startswith(b"<Timelines") for key in ("page", "entry")):
        raise ValueError("Cannot locate the timeline insertion points")
    insertions = []
    for key, node, label in (("page", page, "ApiLabMagicPage"),
                             ("entry", entry, "ApiLabMagicEntry")):
        value = ET.tostring(node, encoding="utf-8").rstrip()
        insertions.append((offsets[key], value + f"\n<!-- End {label} -->\n".encode("ascii")))
    def marked(value):
        return b"<!-- ApiLabMagicTimelineBegin -->" + value + b"<!-- ApiLabMagicTimelineEnd -->\n"
    frames = (b"<NamedFrame><Name>MagicDriverHidden</Name><Time>2</Time><Command>stop</Command></NamedFrame>"
              b"<NamedFrame><Name>MagicDriverVisible</Name><Time>3</Time><Command>stop</Command></NamedFrame>")
    insertions.append((offsets["frames"], marked(frames)))
    layouts = [{row["id"]: row for row in layout_plan(visible)} for visible in (False, True)]
    def keyframe(time, values):
        content = f"<KeyFrame><Time>{time}</Time><Interpolation>0</Interpolation>"
        content += "".join(f"<Prop>{value}</Prop>" for value in values)
        return (content + "</KeyFrame>").encode("ascii")
    for index, track in enumerate(tracks):
        name = track.findtext("Id")
        props = expected_tracks[name]
        new_keys = b""
        for time, layout in enumerate(layouts, 2):
            row = layout.get(name)
            # Driver remains hidden at its stock position in the five-card view.
            if row is None:
                row = {"x": 520, "width": 192}
            values = {"Position": f"{row['x']},0,0", "Width": str(row["width"]),
                      "Show": "true" if name in layout else "false"}
            new_keys += keyframe(time, [values[prop] for prop in props])
        insertions.append((offsets[f"track:{index}"], marked(new_keys)))
    magic_track = b"<Timeline><Id>ApiLabMagicEntry</Id><TimelineProp>Width</TimelineProp><TimelineProp>Position</TimelineProp><TimelineProp>Show</TimelineProp>"
    for time in range(4):
        row = layouts[0 if time < 3 else 1]["ApiLabMagicEntry"]
        magic_track += keyframe(time, [row["width"], f"{row['x']},0,0", "true" if time >= 2 else "false"])
    magic_track += b"</Timeline>"
    insertions.append((offsets["newtrack"], marked(magic_track)))
    result = stock
    for offset, insertion in sorted(insertions, reverse=True):
        result = result[:offset] + insertion + result[offset:]
    parse(result)
    return result, sorted(insertions)


def merge(stock, template):
    return stage_insertions(stock, template)[0]


def navigation_delta(stock, result):
    """Describe one conditional focus edge; do not change the stock document."""
    layout = stock_layout(stock)
    original = layout["groups"]["G_Legend"]["nav_right"]
    return {
        "schema": "dluma.magic-skills-navigation-delta.v1",
        "original_sha256": hashlib.sha256(stock).hexdigest(),
        "result_sha256": hashlib.sha256(result).hexdigest(),
        "target": "G_Tabs/G_Legend/G_Inner/B_Btn",
        "property": "NavRight",
        "when_magic_visible": LEGEND_RIGHT,
        "when_magic_hidden": {"present": original is not None, "value": original},
        "frames": [
            {"driver_visible": False, "magic_visible": False, "id": "Layout4"},
            {"driver_visible": True, "magic_visible": False, "id": "Layout5"},
            {"driver_visible": False, "magic_visible": True, "id": "MagicDriverHidden"},
            {"driver_visible": True, "magic_visible": True, "id": "MagicDriverVisible"},
        ],
    }


def stage_private_pack(base_path, destination, skills):
    """Append only the authored Skills variant to a new copy of the base pack."""
    with base_path.open("rb") as source:
        with zipfile.ZipFile(source) as base:
            names = [name.replace("\\", "/").casefold() for name in base.namelist()]
            if len(names) != len(set(names)) or SKILLS in names:
                raise ValueError("Ambiguous or occupied private Skills pack entry")
        source.seek(0)
        with destination.open("xb+") as output:
            shutil.copyfileobj(source, output)
            with zipfile.ZipFile(output, "a", compression=zipfile.ZIP_DEFLATED) as staged:
                staged.writestr(SKILLS, skills)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("data0", type=Path, help="Local stock Data0.pak")
    parser.add_argument("--output", type=Path, help="New private scratch XUI; omit to validate only")
    parser.add_argument("--layout", action="store_true", help="Print stock geometry and proposed five/six-card rectangles")
    parser.add_argument("--delta", type=Path, help="New private XUI insertion and conditional navigation delta JSON")
    parser.add_argument("--base-pack", type=Path, help="Clean DLUMA startup pack to read")
    parser.add_argument("--private-pack", type=Path, help="New private startup pack to write")
    args = parser.parse_args()
    if (args.base_pack is None) != (args.private_pack is None):
        parser.error("--base-pack and --private-pack must be used together")
    try:
        with zipfile.ZipFile(args.data0) as pack:
            stock = pack.read(SKILLS)
            result, insertions = stage_insertions(stock, TEMPLATE.read_bytes())
        if args.output:
            with args.output.open("xb") as output:
                output.write(result)
        if args.delta:
            delta = navigation_delta(stock, result)
            delta["insertions"] = [{"byte_offset": offset, "utf8": value.decode("utf-8")}
                                   for offset, value in insertions]
            with args.delta.open("xb") as output:
                output.write((json.dumps(delta, indent=2) + "\n").encode("utf-8"))
        if args.base_pack:
            stage_private_pack(args.base_pack, args.private_pack, result)
    except (OSError, KeyError, ValueError, ET.ParseError, expat.ExpatError, zipfile.BadZipFile) as error:
        parser.exit(1, f"Magic Skills lab: {error}\n")
    print("PASS: hidden Magic entry and page staged; stock bytes preserved")
    if args.layout:
        print(json.dumps({"stock": stock_layout(stock),
                          "driver_hidden": layout_plan(False),
                          "driver_visible": layout_plan(True)}, indent=2))


if __name__ == "__main__":
    main()
