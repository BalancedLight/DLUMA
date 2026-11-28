# Custom-map chapters

A custom map can record a restartable quest stage in DLUMA’s local save directory. The map author defines where each chapter begins and which actors, encounters, and other map state must be set up there. Chapter saves store the reached stage and its display name. The player’s campaign inventory, XP, and Steam save slots are outside this format.

## Author a chapter

Add an entry to the map’s stock invoke table in `data/quests/<map>/<map>_invoke.scr`. The first argument is a stable, unique chapter key, the second is the quest, and the third is its restartable entry phase.

```text
!QuestStage(s, s, s)
QuestStage("arrival", "Expedition", "CampEntry")
QuestStage("crossing", "Expedition", "BridgeEntry")
```

Give each entry an appropriate native debug spawn and make its setup work in a freshly loaded map. In the same quest, after reaching the new chapter, place a map-owned save marker.

```text
,call-mod <<Record bridge chapter>> -mod=dluma.chapters -handler=save -arguments={"checkpoint":"crossing","chapter":"The Crossing"} -wait=0
```

Compile the quest in the DLUMA-enabled Editor. Include the compiled quest XML, the matching generated binding sidecar, and the invoke table with the map. The optional `chapter` text is a display label. The order of the invoke entries defines progression in the default slot. Replaying an earlier stage preserves the furthest chapter in that version of the map.

## Check authored wiring before opening Player

From the DLUMA source directory, run:

```powershell
python tools/custom_map_save.py preflight --project "D:\Maps\Expedition" --map expedition
```

The report joins the selected map's compiled `dluma.chapters:save` markers
to the stock `QuestStage` entries they save. It shows the actual reached
phase and the possibly different restart phase in native invoke order.
An **entry only** row has no built-in save marker. That is normal for an
initial spawn entry; if you intended to save that chapter, add and compile
a `call-mod` marker. Stale XML or PXSL, an orphan binding sidecar, a mismatched
checkpoint key, or an absent or ambiguous phase produce an error.

Preflight reads the authoring files only. It never reads or writes a saved
slot, starts a process, or validates spawn/encounter behavior. Run it against
the source tree where the current sidecars were compiled; sidecars record
file paths and fingerprints. It cannot detect a running mod registering its
own `dluma.chapters:save` route, which takes precedence over the built-in writer.
A passing report still needs a disposable Player chapter-and-retry test.

## Continue a map

On Windows, run `python tools/custom_map_session.py` from the DLUMA source directory to open the chapter controls. Select the project directory, map, Player executable and DLUMA module. Start the map from this window to enable **Retry saved chapter**. If you die, switch back to the chapter controls and choose Retry. The controller checks the save, closes the Player it started, and opens a fresh Player at that chapter. **Continue saved chapter** also works on a later day after both programs have closed.

For command-line use, run these commands from the DLUMA source directory. Substitute the project directory, map name, Developer Tools Player executable and DLUMA module from your installation.

```powershell
python tools/custom_map_save.py status --project "D:\Maps\Expedition" --map expedition
python tools/custom_map_save.py resume --project "D:\Maps\Expedition" --map expedition --player "D:\Game\DevTools\DyingLightPlayer.exe" --loader "D:\Mods\DLUMA.mod"
```

Resume starts a fresh Player process at the saved stock invoke stage. Close an existing Player session before resuming. Test the chapter’s spawn, objective, encounter setup and ability to continue. Maps that need previously collected items or puzzle state must reconstruct those as part of their chapter setup.

Saves are scoped to the Windows user, project directory, map, DLUMA save profile and slot under `%LOCALAPPDATA%\DLUMA\CustomMapSaves`. Select a profile and slot in the controls or pass `--profile` and `--slot` on the command line. Each defaults to `default` and accepts 1–24 ASCII letters, digits, underscores or hyphens. These identifiers select independent local chapter progress.

Moving or copying a project gives it a different save identity. Changing the invoke table or compiled quest XML invalidates the old content fingerprint. An incompatible or damaged file is preserved and the resume command reports the reason.

## Check Retry without closing Player

In the chapter controls, **Check saved chapter** only reads the project,
map, profile and slot in the fields. **Check Retry** instead checks the
profile and slot captured when this window started its current Player.
It verifies a readable, compatible bookmark and one uniquely identified
window of that owned Player, and reports a conflicting game/Editor
session or missing bookmark when applicable. The check never signals
Player or starts a replacement.

The result describes the current bookmark and window, not a reservation
or a successful restart. Retry checks again when clicked; the new
process and the map's chapter setup still have to succeed.

## What is restored

A retry closes the owned Player normally and launches a fresh session at the recorded chapter. Unrecorded changes to the previous session’s inventory, world, and encounter do not transfer to the new process. For an authored second chapter to be recoverable, it must establish its own valid initial state.

Chapter playtests should compare the inventory and progression shown before and after a restart as well as the spawn, objective and encounter. The chapter entry can grant its authored starting items. Items picked up and XP earned in the old Player session are outside the bookmark. An outfit change uses the appearance API and leaves character identity to the game. Debug character switching is outside the supported chapter workflow.

Chapter bookmarks support standalone map progress. No native character-transition backend is connected. Selecting a DLUMA profile does not identify a live game character, and a checkpoint never authorizes replacing a character archive or replaying an older world snapshot. A future integration needs a common authoritative map, save and profile identity and a durable exclusion mechanism before allowing chapter writes or retry during character recovery. See [the character transition contract](api/CHARACTER_TRANSITIONS.md).
