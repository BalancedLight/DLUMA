# DLUMA API Lab (local Workshop QA)

Use only with the new Editor-authored **DLUMAApiLab** project and its unique
`dluma_api_lab` map. This package is inert on other maps. It tests real
Player APIs, not campaign progress or a replacement Skills screen.

1. In the Editor, create a project called DLUMAApiLab. Clear **Use example
   map** and enter dluma_api_lab. Save and build the map with a valid spawn.
2. Copy `main.lua`, `magic_page.lua`, `magic_overlay.lua`, and `mod.dluma.json` into
   `data/scripts/lua/project/probe.api.lab` under that project. From the
   repository root, run `python tools/validate_mod_package.py lock <package>`
   and `python tools/validate_mod_package.py validate <package> --require-lock`.
3. Run the lab using the current DLUMA Player build and a disposable local
   save. Enable the package and approve its read and mod-storage access.
   Watch the active `dluma.log` for `API_LAB` records.

| Check | How to run it | Pass evidence |
| --- | --- | --- |
| Map and spawn | Start the lab and wait for the player to spawn. | Exact map name and live generation, finite player coordinates, and a valid living health sample. Walk and re-enter if comparing spawn positions. |
| Pause-aware timer | Press F8, pause with Escape promptly, wait at least 10 seconds, then resume. | No timer completion during the pause; the probe sees both edges and completes after resume. A short or absent pause is inconclusive. |
| Lua skill action | First spawn runs it on an empty lab slot; F9 can repeat it. | A declined callback does not spend points; a successful purchase invokes its callback once; a second purchase at max rank does not invoke it. |
| Storage | After a successful skill probe, exit and reopen **the same lab** without pressing F9 again. | Startup reads rank 1 and one point from the test mod's own slot. This is a storage round trip, not restoration of a campaign skill. |
| Custom-tree XP | First boot seeds the dedicated lab XP slot; restart Player on the same map and profile. | `PASS custom-tree-xp` records level 2 and 15 carried XP after earning/removal and keeps a second tree untouched. A distinct Player process must report `PASS custom-tree-xp-reload` with 135 XP remaining. |
| Custom skill toggles | Start the lab with the current Lua helper. | A disabled custom node blocks unlock, enabling lets it unlock once, and disable/re-enable preserves its acquired rank. |
| Custom unlock override | Start the lab with the current Lua helper. | A veto spends no points, a sibling keeps the shared default, and clearing the override restores the default. |
| Position after movement | Press F5, walk on level ground, then press F5 again. | A fresh read shows at least 0.5 world units of displacement and the first copied sample stays unchanged. |
| Magic skill use earns XP | On a fresh Lab profile with the custom HUD staged, press F6 three times. | The authored Spark icon appears beside the bar. XP reads 25 after an enabled use, 25 after a disabled attempt, and 50 after re-enabling. Rank stays at 1 and points stay at 0. |
| Optional Magic Rank panel | Press F11 after the first three F6 presses. Try Page Down, then press F6 twice more, press Page Down again, and close with F11. | Ward starts locked at zero points. Two more uses fill the XP bar and award one point. Page Down learns Ward once and spends that point. Closing the panel preserves both ranks and Level 2. |
| Headless registered skill tree | On a fresh Lab profile, press F4 once during gameplay, then press F4 again with the custom HUD staged. Restart Player on the same Lab profile. | First press logs `PASS headless-registry-earn` with level 2, 25 XP, no points, both ranks at 1, one use and unlock callback, and ordered use/unlock notifications, before any HUD binding is created. Second press logs `DRAW headless-registry-hud` and shows two segments without changing those values or callback counts. A new Player process logs `PASS headless-registry-reload` with the same state. |
| Combined custom skill save | Start Player twice on the same lab profile without editing the package between runs. | The first launch writes one record; the second restores level 2, 45 XP, two points and rank 2. The HUD shows four filled segments again. |
| Continue selection and slot reset | Press F1 once in the disposable Lab. | The later of two test slots is recommended; resetting it leaves the other intact and refreshes Continue. Both test records are cleaned up. |
| Marker facing | Walk a few metres from the Lab spawn, press F2, turn toward the spawn without walking, and press F2 again. | Exact `MapStart` resolves, distance stays steady, and the facing result changes. |
| Custom skill purchase preview | Press F3 three times on a fresh lab launch. | The first, second, then third HUD cell lights up by itself: locked, affordable without spending, then learned after spending. |
| Native Skills menu purchase | Use the separate Agility overlay and the one-point fixture. | The native menu spends one point on the inert test node. Native Lua dispatch is still not connected. |
| Stock Agility rank readback | Use the one-point fixture with a fresh disposable Lab save. Wait for the initial rank log, buy Dodge in Skills, close the menu, and press F10. Restart Player on the same Lab save and check the new initial log. | The first process logs `Dodge=0 Slide=0`, then `PASS stock-skill-rank-purchase` with `Dodge=1 Slide=0`. The new process logs `Dodge=1 Slide=0` after restart. Confirm the normal purchase in the menu and compare both process logs. |
| Skills screen diagnostic | With the Lab active, open the native Skills menu and press F13. | `OBSERVED skills-xui-document`, `skills-xui-children`, and `skills-xui-control` records report the two screen registrations, first page of child IDs, and visibility or error for the stock tabs and both Magic controls. A record is a diagnostic observation, not a live rendering or navigation pass. |

An approved older DLUMA build can run the existing read/timer checks, but it
will report the skill session as blocked if it lacks the new helper.
`START`, `READY`, `BLOCKED`, `PENDING`, and `INCONCLUSIVE` are not passes.
A report without actual Player logs is not a live verification.
The headless registry trial uses the dedicated `lab-headless-registry-v1` mod
storage slot. It preserves an occupied slot unless its schema and payload match
the trial. Use a fresh disposable Lab profile to repeat the first-press test.
The rank probe records the first successful sample on each map load. F10 retries
the initial sample if it was unavailable, or records a later sample. A `START`
or `OBSERVED` record alone does not prove a purchase or persistence. Use a fresh
fixture when the initial Dodge or Slide rank is already nonzero.

For the Dodge test, stage the one-point `default_player_setup.scr` with
`--lab-player-setup` and use it in a disposable copy of the Lab. The test uses
the normal stock catalog. A custom DLUMA chapter slot and mod storage cover
DLUMA records only. Use an isolated native Player save for the purchase and
reuse that save for the restart check.

With the one-point fixture, Player spent the point on Dodge and Lua read
`Dodge=1 Slide=0`. A clean Quit followed by starting Player on the same
Lab returned `Dodge=0 Slide=0`. The Lab's own Lua skill save restored in
that run. A separate trial reached an authored checkpoint after buying
Dodge. Player still read `Dodge=1 Slide=0` before Quit, and the checkpoint
and Quit produced no Workshop save. Stock rank persistence remains
unverified.

## Stock Skills prototype (experimental)

The API Lab can stage one inert skill in the existing Runner tree. The
generator adds no tab, no Lua dispatcher, and no gameplay effect. It enables
the dormant G_7 button, fills the unused right-navigation edge on Look Back,
and leaves the rest of the XUI structurally identical. It only appends the
new definition after the original skill catalog bytes.

    python tools/stage_stock_skills_lab.py "<local Data0.pak>" "<new staging folder>" --base-pack "<private base dluma.pak>"

The source inputs are your own installed stock assets. The output contains
game-derived content and is for private lab use only. Do not commit the
generated files, put them in the game data directory, or use them with a
campaign save. Use the generated startup pack with a separate lab loader
directory and the disposable lab map. Do not leave loose copies of the two
generated assets in the Workshop project: those can shadow the pack.
After editing the Lua probe regenerate and validate its mod package lock
before launch, as described above.

Acceptance: enter the API Lab in the same Development Player build, open
Skills then Agility, and confirm the existing Runner screen loads and the
test button can be focused from Look Back. Confirm its displayed identity
before attempting to buy it. Native registration, purchase routing and
Lua dispatch are separate checks. A booted map and passing Lua startup
checks are not proof that the menu loaded either overlay.

## Custom XP gameplay HUD prototype

The XUI Editor source is `xp-bar-controls.xui`. Copy the hidden
`ApiLabXP` and `ApiLabMagicOverlay` groups into your gameplay HUD scene, or use the private
staging helper with the locally installed stock HUD:

    python tools/stage_xp_bar_lab.py "<local Data0.pak>" --output "<new scratch folder>/hud.xui"

Without `--output` this only validates the merge in memory. The generated
HUD contains stock game data; keep it out of source control and put it
only at `data/menu/hud/hud.xui` in the disposable API Lab. Re-lock the
updated Lua/manifest and use a build with `bind_xp_bar`.

The compact meter includes a project-authored `MagicSpark` icon. F6 creates or
loads the mod-owned Magic tree through the skill registry and uses Spark. Gameplay
continues if the HUD is absent. F11 toggles a Magic Rank panel with authored
Spark and Ward icons, the same XP bar, and purchase availability. Once the
tree earns a point, Page Down spends it to learn Ward while the panel is open.
The panel listener marks the view dirty, and the Lab redraws it after the
registry finishes dispatching callbacks. Spark uses and Ward purchases save the
committed state in the Lab's `lab-magic-registry-v1` slot. Open the panel with F11
after restarting the same Lab to read the saved state before using a skill.
Use a build with `new_skill_registry`.

The first three F6 presses with an empty Magic slot produced 25, 25, and 50 XP
in Player. The final HUD
showed the Spark icon and four lit segments. Dodge and Slide both read
rank 0 before and after the sequence, and the stock Skills overview still
showed one Agility point afterward.

In the panel trial, Ward showed Locked at 50 XP and zero points. After
two more Spark uses it showed Available at level 2 with one point and a
full bar. Page Down changed it to Learned and spent the point once.
Closing and reopening the panel preserved both learned ranks and zero
unspent Magic points.
After learning Ward, restart Player on the same Lab profile and press F11.
The restored panel should show both skills learned and no unspent points.
The first use of Spark after a reload continues the saved progression.

Press F7 on the lab map to cycle through **25%, 70%, 30%, and 0%**. Look
for 2, 6, 2, and 0 purple segments above the bottom center. The lab rounds
to whole segments. The `DRAW custom-xp-hud` log records accepted visibility
writes. Confirm the rendering in Player, then reopen the map and verify
the bar starts hidden and the sequence can repeat.

## Hidden Magic Skills page prototype

`magic-skills-controls.xui` contains a hidden Magic Rank overview card and a
separate page with the project-authored Spark icon and an eight-segment XP bar
for the same `lab:magic` tree used by F6. To validate a private copy of the
stock Skills document without writing a file, run:

    python tools/stage_magic_skills_lab.py "<local Data0.pak>"

Add `--output "<new private scratch folder>/menuskills.xui"` to write a
separate copy. It contains game-derived data and belongs in ignored local
staging. The overview card is inserted inside `G_Tabs`, and the separate
`screen/ApiLabMagicPage` group starts hidden beside the existing stock groups.
Add `--delta "<new private scratch folder>/skills-delta.json"` to record the
authored byte insertions and conditional Legend focus link.
The Spark icon is `MagicSpark`, and the ordered XP
fills are `MagicXP/Fill01` through `MagicXP/Fill08`. The F6 probe connects
the same progression to these controls through `magic_page.lua` when the
registered `MenuSkills.xui` page can be resolved. A `PENDING magic-skills-page`
record means the page could not be resolved at that point. The driver resets
its own visibility overrides when the map unloads. The staging helper preserves
the stock bytes outside its insertion.

Player validation and the native hooks for selection, navigation, and purchase
remain pending.

Pass `--layout` to print the stock group positions, widths, focus control paths,
and existing navigation edges alongside the two Magic layouts. The staging
helper appends `MagicDriverHidden` at time 2 and `MagicDriverVisible` at time 3
to the `G_Tabs` timeline. The first uses 192-pixel groups at 208-pixel intervals.
The second uses 160-pixel groups at 172-pixel intervals. These rectangles fit
the 1024-pixel parent. The stock `Layout4` and `Layout5` frames remain intact,
and both keep the Magic entry hidden. A future adapter must select the new
frame, account for inner artwork and button geometry, install and restore focus
edges, and return to the stock frame on exit. The frames have not been verified
in Player.
