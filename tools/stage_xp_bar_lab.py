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
    if any(x.text == "ApiLabXP" for x in root.iter("Id")):
        raise ValueError("HUD already contains the lab meter")
    template_root = ET.fromstring(template)
    panel = template_root.find("XuiScene/AdvGroup")
    if panel is None or panel.findtext("Properties/Id") != "ApiLabXP":
        raise ValueError("Missing lab meter template")
    if [r.findtext("Properties/Id") for r in panel.findall("IUIAARectangle")] != [
        "Track", *(f"Fill{i:02d}" for i in range(1, 9))
    ]:
        raise ValueError("Template controls do not match the Lua binding")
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
    insert = ET.tostring(panel, encoding="utf-8", xml_declaration=False).rstrip() + b"\r\n"
    data = stock[:offset] + insert + stock[offset:]
    scene = ET.fromstring(data).find("XuiScene")
    direct = [p for p in scene.findall("AdvGroup") if p.findtext("Properties/Id") == "ApiLabXP"]
    if len(direct) != 1 or direct[0].findtext("Properties/Show") != "false":
        raise ValueError("Lab meter must be a single hidden scene child")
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
    print(f"PASS: {HUD} has one hidden ApiLabXP group and eight fill controls; "
          f"preserved {len(stock)} stock bytes")


if __name__ == "__main__":
    main()
