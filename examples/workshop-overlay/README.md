# Workshop quest overlay example

A project-scope Lua example for an existing Workshop map. It shows or hides
one exact HUD leaf, or shows it and starts a named XUI frame. It does not
replace your HUD, add an opacity writer, or drive a Lua animation timer.

## Set up your authored control

1. Open your project's existing `HUD.xui`. Under a visible
   `WorkshopEffects/OverlayGroup` (or your own parents), use a childless
   HUD image with ID `I_Overlay`. Give it your own image asset and set its
   authored visibility to hidden. The image should have nonzero opacity for
   the static show. Alternatively, use an equivalent supported leaf you
   already authored.
2. If you want playback, author a timeline with the named start frame
   `ShowOverlay` on that leaf or its supported XUI template. A timeline
   attached only to a parent group is not the leaf's timeline. Add a stop
   frame for a one-shot effect if needed. Rebuild the project's assets with
   the existing Workshop workflow.
3. Adjust `screen`, `path` and `frame` at the top of [main.lua](main.lua)
   to match your actual control. Keep the leading slash and the full
   case-sensitive ancestry. Another `I_Overlay` under a different parent
   is not used. Duplicates at any one step in the same ancestry are rejected.
4. For a disposable project, place `main.lua` and `mod.dluma.json`
   under `data/scripts/lua/project/example.workshop.overlay/`. Follow the
   [normal Lua manifest and lock steps](../../docs/MODDING.md). This sample
   requires `ui.overlay` and `quest.phase.handle`, not `world.write`.

## Wire the existing quest

Use the four [Call Mod action fragments](quest.pxsl) in separate existing
quest phases or branches. These are not a complete quest. Compile your quest
as usual and keep the generated XML and adjacent `.dlumaq.json` together.
The sample uses asynchronous `-wait=0`; don't make story progression wait
for visual playback.

- `show-static` makes the leaf visible without touching its timeline.
- `play` requests visibility first, then starts the named frame. Supported
  standalone Developer Tools Player builds can accept this on a supported
  leaf; an accepted result is not proof the effect was rendered. The game
  owns timing and pause behavior. This script neither waits nor queues retries.
- `hide` sets the sample's visibility rule to hidden; it does not stop a
  native timeline. Keep other HUD state management separate.
- `release` removes only the sample's visibility override and restores the
  normal visibility policy. It is safe to call twice. Use it on the ordinary
  quest exit; DLUMA automatically retires these rules on map/script exit.

Missing or ambiguous selectors and unsupported or uncertain playback log
the refusal and return without throwing. If the sample already owned a
visibility rule, it attempts to release only that rule. It does not retry
the timeline or try a fuzzy name; if releasing is unavailable it logs that
separately. The authored hidden baseline and any other mod's rules still
apply. Choosing `show-static` in another phase is an explicit fallback.
Showing a leaf cannot reveal a hidden parent.

Run `bash tests/run_xui_inspect_offline.sh` from the repository to exercise
the exact shipping Lua file. The compiled Lua bridge dispatches the named
quest events against a fake HUD host and checks their paths, operations,
fallbacks, and lifecycle. The fixture does not compile the stock PXSL,
load authored XUI assets, or observe rendered effects in Player.
