<div align="center">
  <img
    src="https://github.com/user-attachments/assets/bd4a9c71-4258-4ac1-9e4d-018e259f7106"
    alt="Creating mods header"
    width="1200"
  />

# Creating a DLUMA mod

</div>

DLUMA API 1.0 is shared by Lua, C#, C, and C++ mods. Choose the language that suits your project, then use the same catalog-defined operations, configuration, ownership, and lifecycle concepts.

Start with a complete example:

- [`NativeModExample`](../examples/native-mods/NativeModExample/): a small C native mod using the public SDK.
- [`ThirdPerson`](../examples/native-mods/ThirdPerson/): a complete C++ mod with configuration, saved settings, a native game adapter, and package staging.

The creator application under `workbench/` can also create a project from a language template.

## Build the native examples

From the generic example directory in an x64 Visual Studio tools prompt:

```bat
build_native_mod_example_msvc.bat Release
```

From the Third Person directory:

```bat
build_thirdperson_msvc.bat Release
```

Each example's README describes its outputs and installation. Third Person includes its SDK snapshot and package tools so it can be built separately from the loader repository.

## Package layout

Every API mod directory contains `mod.dluma.json` and `mod.dluma.lock.json`. A mod with configurable settings also supplies `config.dluma.json`.

```text
data/scripts/lua/global/<mod-id>/
mods/csharp/global/<mod-id>/
mods/native/global/<mod-id>/
```

Project-scoped mods use `project` in place of `global`. Map-scoped mods use `maps/<map-name>/<mod-id>` after the language root. The manifest's language, scope, map, and ID must agree with its package directory.

Use a stable ID for your mod. Keep source, build output, and package inputs separate so every release can be staged from a clean checkout.

## Entry points and API versions

- C and C++ include the generated SDK and export `DLUMANativeMod_GetApiV2`.
- C# references `Dluma.Managed.Sdk` and implements `IDlumaMod`.
- Lua starts with `local mod = dluma.mod()`.

DLUMA 0.6.0pre provides API 1.0. Installation tools and loader version queries report the numeric version `0.6.0`. Use the [API reference](api/1.0/API_REFERENCE.md) and [capability matrix](api/1.0/CAPABILITY_MATRIX.md) to choose operations and handle capabilities that are unavailable on the active game build.

## Validate and package

Run the package tool against the final mod directory after all binaries and companion files have been staged:

```bat
python tools/validate_mod_package.py lock "path/to/mod-directory"
python tools/validate_mod_package.py validate "path/to/mod-directory" --require-lock
python tools/validate_mod_package.py package "path/to/mod-directory" --out "build/MyMod.zip"
```

These commands are run from the loader repository root. The lock records the package's manifest, files, sizes, and hashes. Rebuild it whenever package content changes. Keep the ZIP output outside the mod directory.

Native and C# mods require player approval and a restart. A project- or map-scoped native mod for Player can set `required` to `true` in its manifest. This applies to every map in the owning project for project scope, or to the named map for map scope. If the mod is unavailable, DLUMA asks the player to enable it in Mods and restart. The player can also continue with their current mods. Updates to approved content may require approval again. Package manifests should describe the mod clearly and declare the access it uses; full-trust native and managed code must still be treated as part of the game process.

## Load project RPacks in DevTools

Place a plain-text `DLuma_RPacks.scr` in the project root, next to `data/`. Add one
`RPack` declaration per archive. For example:

```cpp
RPack("data/example_project_models_pc.rpack");
RPack("data/animations/example_project_motions_pc.rpack");
```

Select the project in Dying Light Developer Tools and open a saved map with
**Document > Open map**. On supported ChromEd builds, DLUMA registers the
declared packs before the scene opens. A matching saved map opened through
**Document > Recents** can use the same registration path. **Refresh > Refresh
File System** remains available for refreshing the asset catalog.

Use the Asset Browser's **meshes** category for packed meshes and **Attributes
> Anims** on a selected scene model for its authored sequences. A correctly
authored loose mesh can use a packed animation bank; you don't have to pack its
mesh, textures, or materials with the animations. The compiled model, bank,
and sequence names still need to match.

This workflow is for DevTools. It does not establish equivalent startup
behavior in Dying Light Player.

Use forward-slash paths beginning with lowercase `data/`. Keep archive and
resource names unique across project and stock packs. Archive names that differ
only in case or a trailing `_pc` count as duplicates. An invalid declaration or
duplicate archive name rejects the manifest. A missing archive is reported in
the loader log, and other valid entries can still load.

DLUMA treats pack registration as process-wide. Restart DevTools to change
an already processed pack list or switch to another project's packs. The
normal file-system refresh remains available throughout.

## Custom-map chapters

Authors can bind a reached quest phase to a restartable stock invoke stage. The map defines the spawn and encounter setup for each chapter. [Authoring and testing chapters](CUSTOM_MAP_CHAPTERS.md)

## Reloading during development

The loader watches for changes to global Lua packages and refreshes their discovery while the game is running. A changed global package must satisfy its existing approval and lock checks before the game thread starts its replacement Lua state. If the replacement needs approval, approve the new package in Mods.

Project and map Lua packages are discovered when their map context activates. Rebuild the package lock after an edit, then re-enter the map to load it. A changed manifest or lock replaces the project Lua state on reconciliation, including when only an imported module changed. Saving the file during play does not restart the active project or map Lua state.

XUI document changes apply through a supported document swap and restore transaction. Restore an active replacement before editing its source, then submit a new swap. The loader does not watch XUI files for live edits.

## Migrate an older mod

Use [the migration guide](api/1.0/BREAKING_CHANGES.md) to replace the old DLW SDK and package names. Preserve your stable mod ID, rebuild against the DLUMA SDK, regenerate the package lock, and check the mod in Player before releasing an update.

## Custom main-menu ticker

Add an optional `news` block to your `custommenu.json` to queue messages in the existing news ticker on that custom menu.

```json
"news": {
  "entries": [
    { "text": "Welcome to %COLOR(f28c18)my custom menu%COLOR(RESET)!" },
    { "string": "example_menu_news_event", "text": "The weekend event is live." }
  ]
}
```

List up to 32 entries in display order. Literal `text` must be a single nonblank line of at most 512 UTF-8 bytes. `string` names a key already loaded into the game’s localization catalog. Use `text` as a fallback if the key is unavailable. Entries with neither a resolved key nor fallback text are skipped. The `news` block itself does not load localization files.

By default, custom entries follow the regular DLUMA and Techland messages. Set `"overrideBaseMessages": true` inside `news` to replace those regular messages while keeping seasonal, new-mod, and developer-mode notices. An empty list or a list with no usable messages keeps the defaults. The custom-menu XUI must retain the stock `G_NewsFeed` and `T_Message` controls.
