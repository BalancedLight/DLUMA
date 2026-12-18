# Building DLUMA

The supported release build uses MSVC and produces a complete Workshop package. Build on x64 Windows with:

- Visual Studio C++ tools with the **v145** toolset, MSBuild, MASM, and a Windows SDK.
- Python 3.11 or newer available as `python`.
- .NET SDK **10.0.400** or a newer stable .NET 10 SDK feature band, as selected by `global.json`.

The visual quest editor restores the pinned Nodify package through NuGet. The Editor appearance helper also restores the pinned .NET Framework 4.0 reference assemblies for compilation. A clean build may need network access for these restores; the reference assemblies are not included in the package.

The runtime packager maintains its own versioned cache under `build/dotnet-runtime`.
It copies the pinned .NET and Windows Desktop runtimes from a complete installed
version, or downloads Microsoft's archives and verifies their SHA-512 checksums.
Visual Studio updates do not need to retain that runtime patch. Subsequent builds
reuse the cache without downloading it. GitHub Actions uses the same preparation:

```bat
python tools/build_managed_runtime.py --prepare-runtime
```

An explicit `--dotnet-root` remains available for controlled offline sources.

## Build the complete package

From the repository root in an x64 Visual Studio Native Tools command prompt:

```bat
build_windows_msvc.bat Release Offline
```

A `git archive` source export includes its commit revision in `tools/.git_archival.txt` via Git export substitution. Builds from that archive display the recorded revision; source archives without valid revision metadata display it as unavailable. A checkout uses its own Git HEAD. The archive revision identifies the exported commit and does not attest to changes made after extraction.

Use `Debug` instead of `Release` for a debug build. The optional `Offline` argument disables automatic local deployment even if local deployment settings exist. A normal checkout builds into repository-local output directories.

Ordinary MSVC builds reuse native objects. Use Visual Studio's Clean or Rebuild after removing or renaming a source file if the object manifest reports stale files. Full native directory cleanup is limited to the default intermediate and output directories. Custom native directories must be dedicated to the build and separate from each other and the package directories.

Packaging starts with fresh staging directories under `build/` for the package, quest graph, Editor Wiki, Editor Git and Editor theme. These paths are fixed per configuration. Overlapping paths and reparse points are rejected before cleanup. Use `/p:DlumaSkipPackage=true` with MSBuild for a native-only build that leaves staging untouched.

You can also open `DLUMA.sln` in Visual Studio and build `Release | x64` or `Debug | x64`.

The loader displays `0.7.0pre`. Package filenames use `0.7.0` for compatibility with existing installers and nightly update clients.

The package includes:

```text
build/package/Release/
  DLUMA (0.7.0).mod
  dluma.pak
  dluma_lua54.dll
  dluma_discord_presence.dll
  LICENSE
  THIRD_PARTY_NOTICES.md
  LICENSE_LUA_5.4.8.txt
  dluma_runtime/
```

`dluma_runtime/` contains the managed bootstrap and SDK, visual quest editor, Editor Wiki, Editor Git, Editor appearance helpers, Editor and Player splash artwork, pinned .NET and Windows Desktop runtime, runtime manifest, dependency notices, and release diagnostics. Distribute the complete package rather than copying only the `.mod` file.

## Optional local deployment

Copy `DLUMA.local.props.example` to the ignored `DLUMA.local.props`. Set the Workshop and Developer Tools destination properties to existing `mods` directories on your machine. Set `DlumaAutoDeployLocal` to `true` only when you want successful builds to install the package there.

For a one-off local installation:

```bat
msbuild DLUMA.vcxproj /t:DeployLocal /p:Configuration=Release /p:Platform=x64
```

The deploy target validates the package and requires both configured destinations to exist. Keep local paths and Workshop item IDs in ignored local configuration. Building or deploying does not start Player.

`INSTALL_LOCAL_DEVTOOLS.bat` accepts the path to a local Developer Tools Workshop directory and installs the complete Release package into a DLUMA project there.

## Release archive

After building Release, prepare the distributable archive and checksums:

```bat
python tools/prepare_release.py --package-dir build/package/Release --output-dir release
```

The output includes `DLUMA-0.7.0.zip` and `SHA256SUMS`. The archive retains licenses and third-party notices and omits README files. Release builds also create or refresh `release/workshop/content/mods/`. Existing upload metadata is preserved. See [Workshop publishing](WORKSHOP.md) for upload metadata and the publishing process.

## Editing the embedded Lua standard library

Edit `src/dlw_lua54_stdlib.lua` as UTF-8 text without a BOM. The Lua helper
still loads it from the helper binary with an explicit byte count, not from
a file at runtime. Regenerate and track the byte include along with the Lua:

```sh
python tools/generate_lua54_stdlib.py
python tools/generate_lua54_stdlib.py --check
```

The generator preserves source bytes and adds one C storage NUL outside
the Lua length. The MSVC and Clang helper build wrappers check the
generated include before compiling. Numeric bytes avoid a large
concatenated C string and do not use the compiler's execution encoding.
On a Linux checkout with a local C compiler, run
`python3 tests/run_lua_stdlib_packaging_offline.py` for deterministic output,
byte/length equality and a real helper bootstrap beyond 64 KiB.

## Check a change

Run the checks relevant to the components you changed:

```bat
python tools/generate_api.py --check
python tools/generate_editor_theme.py --check
python tools/validate_localization.py
python tools/verify_pe.py --json "bin/x64/Release/DLUMA (0.7.0).mod"
python tools/verify_package_manifest.py --package-dir build/package/Release --mod-name "DLUMA (0.7.0).mod" --require-complete
dotnet build sdk/dotnet/Dluma.Managed.slnx -c Release
```

The native build wrapper also runs the existing native mod core checks. UI changes need a menu check in Player or Developer Tools; package and API checks do not exercise the game UI.

The Clang wrapper writes development binaries to `bin/clang/x64/<Configuration>/` to keep MSVC outputs separate. Use the MSVC path above to produce a release package.
