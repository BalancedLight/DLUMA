"""Prepare the private API Lab gameplay HUD from an installed Data0.pak."""
import argparse
from pathlib import Path
from xml.parsers import expat
import xml.etree.ElementTree as ET
import zipfile

HUD = "data/menu/hud/hud.xui"
TEMPLATE = Path(__file__).resolve().parents[1] / "examples/api-lab/xp-bar-controls.xui"


def merge(stock, template):
    root = ET.fromstring(stock)
    scenes = root.findall("XuiScene")
    if len(scenes) != 1 or scenes[0].findtext("Properties/Id") != "HUD_DI":
        raise ValueError("Unexpected gameplay HUD scene")
    names = ("ApiLabXP", "ApiLabMagicOverlay")
    if any((x.text or "").casefold() in {name.casefold() for name in names}
           for x in root.iter("Id")):
        raise ValueError("HUD already contains an API Lab group")
    template_root = ET.fromstring(template)
    panels = template_root.findall("XuiScene/AdvGroup")
    if [panel.findtext("Properties/Id") for panel in panels] != list(names):
        raise ValueError("Expected both API Lab HUD groups")
    panel, overlay = panels
    if any(group.findtext("Properties/Show") != "false" for group in panels):
        raise ValueError("API Lab HUD groups must start hidden")
    if [r.findtext("Properties/Id") for r in panel.findall("IUIAARectangle")] != [
        "Track", *(f"Fill{i:02d}" for i in range(1, 9))
    ]:
        raise ValueError("Template controls do not match the Lua binding")
    def child(parent, name):
        matches = [node for node in parent if node.findtext("Properties/Id") == name]
        if len(matches) != 1:
            raise ValueError(f"Missing or ambiguous overlay control {name}")
        return matches[0]
    for group, controls in (("Spark", ("Icon", "Active", "Disabled")),
                            ("Ward", ("Icon", "Locked", "Available", "Learned")),
                            ("Points", ("Zero", "One"))):
        parent = child(overlay, group)
        for control in controls:
            child(parent, control)
    xp = child(overlay, "XP")
    for i in range(1, 9):
        child(xp, f"Fill{i:02d}")
    # Keep the stock document byte-for-byte intact outside the insert.
    parser = expat.ParserCreate()
    tags, offsets = [], []
    def on_end(name):
        if tags == ["XuiCanvas", "XuiScene"]:
            offsets.append(parser.CurrentByteIndex)
        tags.pop()
    parser.StartElementHandler = lambda name, attr: tags.append(name)
    parser.EndElementHandler = on_end
    parser.Parse(stock, True)
    if len(offsets) != 1 or not stock[offsets[0]:].startswith(b"</XuiScene>"):
        raise ValueError("Did not find the top-level HUD scene end")
    offset = offsets[0]
    insert = b"\n".join(ET.tostring(group, encoding="utf-8", xml_declaration=False).rstrip()
                       for group in panels) + b"\n<!-- End API Lab HUD -->\n"
    data = stock[:offset] + insert + stock[offset:]
    scene = ET.fromstring(data).find("XuiScene")
    for name in names:
        direct = [p for p in scene.findall("AdvGroup") if p.findtext("Properties/Id") == name]
        if len(direct) != 1 or direct[0].findtext("Properties/Show") != "false":
            raise ValueError("API Lab groups must be unique hidden scene children")
    return data


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("data0", type=Path)
    parser.add_argument("--output", type=Path, help="New private scratch HUD file; omit to validate only")
    args = parser.parse_args()
    with zipfile.ZipFile(args.data0) as pack:
        stock = pack.read(HUD)
    data = merge(stock, TEMPLATE.read_bytes())
    if args.output:
        with args.output.open("xb") as out:
            out.write(data)
    print(f"PASS: {HUD} has hidden ApiLabXP and ApiLabMagicOverlay groups; "
          f"preserved {len(stock)} stock bytes")


if __name__ == "__main__":
    main()
