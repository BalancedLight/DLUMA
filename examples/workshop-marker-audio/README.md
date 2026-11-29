# Workshop quest sound at a named marker

This project-scope Player example resolves a placed map object and requests
one positional cue from a quest phase. It doesn't need precomputed XYZ or
a separate handler for every sound. It does not load audio banks or add a
new DLUMA API.

1. Place a unique indexed model object named `WorkshopBellMarker` where
   you want the sound to originate. Use another unique object named
   `WorkshopGateMarker` for the second [example action](quest.pxsl), or
   enter your own names. These are model objects in the compiled map, not
   editor-only gizmos, sensor IDs, or quest text.
2. Substitute a **registered cue key** already available in your map's
   audio banks for `Workshop_Bell` and `Workshop_Gate`. No audio assets
   are bundled. Do not supply a file path.
3. In a disposable Workshop project, place `main.lua` and
   `mod.dluma.json` in `data/scripts/lua/project/example.workshop.marker.audio/`.
   Follow the [normal manifest and lock steps](../../docs/MODDING.md).
   The manifest declares `world.query`, `audio.play` and `quest.phase.handle`.
   In your quest, add a [Call Mod action](quest.pxsl) to an existing phase,
   compile it and keep the generated XML and adjacent `.dlumaq.json`
   together. These action fragments aren't a complete quest.

The `play-at-marker` handler takes `marker` (exact, case-sensitive name),
`cue` (loaded event identifier), and optional `volume` (gain 0–2; default
1). It always requests the existing `ModelObject` class filter; this is
the native inheritance filter, so a qualified derived type can match.
Duplicate names remain ambiguous even when only one duplicate has the
expected class. A missing or wrong-class object skips playback, not the
rest of the quest. `-wait=0` doesn't wait for sound.

The handler reads the current map and marker anew for each action, then
copies only the validated XYZ into [the existing positional
API](../../docs/api/1.0/POSITIONAL_AUDIO.md). Nothing is cached across
reload or queued for retry. The cue uses its authored mixer route; the
example has no bus override, looping, player-position fallback, or 2D
fallback. An accepted submission is not proof that anyone heard the
sound. Playback depends on the qualified Player profile, cue and loaded
banks; no new timing or pause behavior is promised.

Run `bash tests/run_positional_audio_offline.sh` or the companion
`tests\run_positional_audio_offline.bat` to exercise the shipped Lua
handler against the compiled bridge with a fake native host. The fixture
does not compile a stock Workshop quest or hear in-game audio.
