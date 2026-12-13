# DLUMA: Dying Light Universal Mod Assistant

DLUMA is a Windows mod loader and creator toolkit for Dying Light Player and Developer Tools (ChromEd). Players can manage and configure mods in game. Mod authors get a shared API for Lua, C#, C, and C++, along with SDKs, working examples, and packaging tools.

**Status:** This branch documents the 0.5.1 release line. For 0.6 work in progress, see [the preview branch](https://github.com/BalancedLight/DLUMA/tree/0.6.0preview). Support varies by game build, host, and API operation. Check the [capability matrix](docs/api/1.0/CAPABILITY_MATRIX.md) before building around a feature.

## Play with DLUMA

1. Subscribe to [DLUMA on Steam Workshop](https://steamcommunity.com/sharedfiles/filedetails/?id=3828409607) and let Steam download the complete package.
2. Start the DLUMA Workshop project in Dying Light Player and accept the first-launch notice.
3. Open **Mods** from the main menu to inspect, enable, or configure a mod. Restart Player after enabling or updating native or C# mods.

Only enable native or C# mods you trust: they run with the game's access. Lua mods run in DLUMA's sandbox. See [installation, updates, and troubleshooting](docs/USING_DLUMA.md) for manual installs, settings, and logs.

## Make a mod or map

| I want to… | Start here |
| --- | --- |
| Build and package my first mod | [Modding guide](docs/MODDING.md) and [working examples](examples/) |
| Look up an API or check which host implements it | [API 1.0](docs/api/1.0/README.md) and [capability matrix](docs/api/1.0/CAPABILITY_MATRIX.md) |
| Read about the preview project RPack loader | [RPack guide on the preview branch](https://github.com/BalancedLight/DLUMA/blob/0.6.0preview/docs/MODDING.md#load-project-rpacks-in-devtools) |
| Use the editor integrations | [Editor panels](docs/EDITOR_PANELS.md) and [editor source control](docs/EDITOR_SOURCE_CONTROL.md) |
| Publish or update a Workshop item | [Workshop publishing guide](docs/WORKSHOP.md) |
| Browse optional main-menu features | [Seasonal menu presentation](docs/SEASONAL_PRESENTATION.md) |

The API catalog in [`api/catalog/`](api/catalog/) is the source for the generated SDKs. Start with [C](sdk/c/dluma_api.h), [C++](sdk/cpp/dluma.hpp), the [managed SDK](sdk/dotnet/Dluma.Managed.Sdk/), or the [Lua entry point and examples](docs/api/1.0/README.md#entry-points).

## Build from source

From an x64 Native Tools command prompt:

```bat
build_windows_msvc.bat Release Offline
```

The output is in `build/package/Release/`. See [Building DLUMA](docs/BUILDING.md) for prerequisites, build options, and verification, and [architecture](docs/ARCHITECTURE.md) for where things live.

## Contribute

Bug fixes, features, tests, docs, examples, and small improvements are all welcome, whether human-written, AI-assisted, or AI-generated. See [Contributing](CONTRIBUTING.md) for what to include and how to keep the docs current.

DLUMA is [MIT licensed](LICENSE). Bundled dependencies retain their own [licenses and notices](THIRD_PARTY_NOTICES.md).
