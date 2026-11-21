# Offline additive appearance composition

`tools/compose_appearance_packs.py` combines selected appearance contributions with
an existing `playerappearances.scr` into a **new staging file**. This is an authoring
step, not runtime pack loading, installation, or proof that a stash displays an outfit.
It does not change saves or original scripts.

```json
{
  "schema": "dluma.appearances.v1",
  "id": "example.outfits",
  "appearances": [{
    "character": "PlayerMan1",
    "name": "example.outfits.first",
    "id": 1000,
    "head": "CustomHead",
    "body": "CustomOutfit",
    "mesh_fpp": "custom_fpp.msh",
    "mesh_tpp": "custom_tpp.msh",
    "skin": "default",
    "image": "custom_outfit_icon",
    "category": 0
  }]
}
```

IDs in examples are illustrative, not a reserved allocation. Choose explicit stable
numeric IDs unused by **all** loaded stock/DLC/project contributions. The tool never
renumbers IDs when packs are reordered or removed. Names must start with the pack ID
plus a dot. Meshes, skins, localization keys and image aliases must already exist in
the target project's assets; this tool does not bundle or validate those resources.

```powershell
python tools/compose_appearance_packs.py --base baseline/playerappearances.scr --pack first.json --pack second.json --reserved-source baseline/playerappearances_dlc.scr --out staging/playerappearances.scr
```

Create the staging directory first. Pass each additional loaded DLC appearance
script with `--reserved-source` so its names and numeric IDs are checked too. Duplicate
IDs/names, unknown fields, ambiguous character blocks and invalid resource strings
are errors. Existing output files are never overwritten. A successful run prints
input/output SHA-256 provenance and explicitly marks live verification false.

The supported contribution is a simple mesh/skin/image appearance, unlocked at
Status level 1 using the existing script format. Special perks, attachable sets,
custom unlock conditions and default-appearance replacement are deliberately not
accepted as arbitrary injected script. Stock text and its existing unlocks remain.

To disable a pack, regenerate from the **original baseline**, omitting that pack.
Do not feed the prior composed output back as the baseline. Removing an equipped
outfit has not been live-qualified: select a stock outfit first and test on a
disposable save. Automatic runtime composition, asset packaging, live stash behavior
and save-safe disable/reload still require implementation and acceptance.
