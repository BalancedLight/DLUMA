# Using DLUMA

DLUMA runs in Dying Light Player and integrates with Developer Tools. Use the complete package for your release; its helper libraries, content pack, and runtime folder belong beside the loader module.

## Install and start

1. Subscribe to the DLUMA item in Dying Light's Steam Workshop and let Steam finish downloading it, or extract the complete release archive into a DLUMA project's `mods` folder.
2. Start the DLUMA Workshop project in Player. For local development, install the package into the local project's `mods` directory as described in [Building DLUMA](BUILDING.md).
3. Read the first-launch message. **Yes** continues; **No** exits Player. Acceptance is remembered for your Windows account.
4. Open **Mods** from the main menu to review discovered mods.

For a manual update, close Player first. Move the previous version's
`DLUMA (version).mod` and `dluma_runtime` folder to a backup outside the
project's `mods` folder, then extract the new archive into `mods`. From the
backup, copy the `mod_config`, `mod_data`, `markers`, and `crashes` folders if
present. Also copy `global_mods.ini`, `native_mods.ini`,
`custom_main_menu_activation.ini`, and `startup_recovery.ini` if present.
Place them inside the new `dluma_runtime` folder. Keep the backup until you
have checked the update. Leave `dluma.ini` and unrelated mods in place.

## Enable and configure mods

Select a mod to view its source, version, access requirements, and configuration. Choose **Enable** to approve it. Native DLL and C# mods run as part of the game process, so enable them only when you trust their author and source.

Native and C# changes take effect on the next launch. An update that changes a mod's package may require approval again. Keep the complete package together; editing its executable files or manifest invalidates its package lock.

Use a mod's configuration screen to change its supported settings. An option's description explains what it does and whether a restart is required.

For text settings and log searches, use the on-screen keyboard to edit the value and select **Save**. **Keyboard** focuses the QWERTY grid. **Shift** and **Symbols** provide additional characters; **Clear** empties the current value. On a controller, X deletes a character, Y inserts a space, and left trigger toggles Shift.

To use a physical keyboard, select **Type text** and type directly in the game. Ctrl+V pastes clipboard text, Enter saves the value, and Escape cancels. When a controller is connected, **Type text** first tries Steam's gamepad keyboard; if it is unavailable, the on-screen keyboard remains available. **Paste** also appends clipboard text directly to the current value; use **Clear** first to replace it.

**Browse** opens a Windows folder picker for Workshop roots and a file picker for mod text settings such as WAD and SoundFont paths. Select the location, then choose **Save**. Cancel leaves the value unchanged. The on-screen character grid remains available for controller input and when a Windows dialog cannot be used.

## Loader settings

To enable new and updated global mods automatically at startup, turn on **Automatically enable mods** in Options and accept the security warning. This is off by default. Mods you disable yourself stay disabled, and newly discovered mods still appear in the main-menu ticker.

Open **Options → DLUMA** to change loader settings. General options include presence integration and Developer Mode. The Game Fixes category contains the built-in fixes available for the current host.

Project and map permissions default to on. A permission still has to be declared by the mod, and existing settings you turned off stay off. Permission changes apply after a restart. These settings govern Lua and the matching DLUMA SDK calls in project and map native mods. Native mods still need their usual package approval.

Before starting a custom map, DLUMA checks for disabled permissions and required native mods that are unavailable. The warning lists the required mods to enable in **Mods** before restarting Player, along with any disabled permissions. Choose **Yes** to play with your current settings or **No** to stay in the menu. If DLUMA cannot finish checking the selected project, it tells you before asking whether to play anyway.

In the supported Developer Tools Player, leaving **DLUMA** after saving a restart-required setting opens **Restart required**. Press **Enter** to choose **OK** and return to Options. Restart Player when you are ready to apply the change. Acknowledging the notice keeps the current session running.

Developer Mode exposes additional options and Lua limits. Its startup changes, such as developer keys, require a restart. **Reset custom project on exit** is visible only when Developer Mode is enabled.

**Enable nightly updates** checks GitHub in the background when Player starts. DLUMA performs the check, commit comparison and download itself, and supports the prompt in compatible custom menus as well as the stock menu. It is off by default. When an update is available, DLUMA shows its commit and asks whether to download it. After accepting, keep Player open until the download-ready message appears. Close Player and Developer Tools to apply the verified package; your settings, logs, and other mods are retained. Leave Player closed until installation finishes. A small native launcher runs the offline installation script; it contains no .NET runtime. The current status is shown with the Nightly updates setting, and the next startup logs the installation result.

Turning nightly updates off offers to restore the stable package saved before the first nightly update. Restoration also runs after Player closes. Steam may replace local nightly files when it updates or restores the Workshop subscription.

## Continue a custom map

Maps with authored chapters can keep progress in separate DLUMA profiles and slots. The chapter controls can start a fresh Player at the last saved entry. [Custom-map chapters](CUSTOM_MAP_CHAPTERS.md)

For optional menu outfits, props, and date testing, see [Seasonal main-menu presentation](SEASONAL_PRESENTATION.md).

## Troubleshooting

If a problem starts after enabling or updating a mod, disable that mod and restart Player. Check the mod's version requirements and any dependencies. Keep a copy of the steps that reproduce the problem and the relevant log or crash report.

Runtime files, logs, and crash reports are stored in the loader's `dluma_runtime` directory. The creator application's **Open logs** command can help locate a log. First-launch acknowledgement is stored separately in your Windows user profile.

The Windows crash dialog follows your light or dark app theme. **Open Log Folder** opens the folder containing the DLUMA crash-info log; **Open Dump Folder** opens the expected Chrome crash-dump folder. A button is disabled if its folder does not exist. The crash details remain available as selectable text.

When reporting a problem, include the DLUMA version, Player or Editor version, installed mods, and reproduction steps. Remove private paths or account details from shared logs.

### Editor stalls while editing EDS groups

DLUMA reduces repeated drive-root `.dmt` checks in the stock Material Editor's
scene-list refresh. The two display passes share a temporary snapshot of the
local drive root. Nested assets and direct material open, save, and
source-control operations keep the stock lookup. If DLUMA cannot recognize the
Material Editor or take a snapshot, it keeps stock behavior.

For comparison, launch the Editor with `DLUMA_EDITOR_MATERIAL_REFRESH=off` in its
environment. This setting does not affect Player or retail Dying Light.
