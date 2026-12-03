# DLUMA API Lab (local Workshop QA)

Use only with the new Editor-authored **DLUMAApiLab** project and its unique
`dluma_api_lab` map. This package is inert on other maps. It tests real
Player APIs, not campaign progress or a replacement Skills screen.

1. In the Editor, create a project called DLUMAApiLab. Clear **Use example
   map** and enter dluma_api_lab. Save and build the map with a valid spawn.
2. Copy just `main.lua` and `mod.dluma.json` into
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
| Skill use earns XP | With the custom HUD staged, press F6 three times. | Enabled use gives 25 XP; disabled use leaves it at 25; enabled again reaches 50. Neither use spends points or changes rank. |
| Custom level-up and purchase | With the custom HUD staged, press F4 on a fresh lab launch. | A custom skill use reaches level 2, keeps 25 carryover XP (two segments), and earns one point that unlocks another custom skill. |
| Combined custom skill save | Start Player twice on the same lab profile without editing the package between runs. | The first launch writes one record; the second restores level 2, 45 XP, two points and rank 2. The HUD shows four filled segments again. |
| Continue selection and slot reset | Press F1 once in the disposable Lab. | The later of two test slots is recommended; resetting it leaves the other intact and refreshes Continue. Both test records are cleaned up. |
| Marker facing | Walk a few metres from the Lab spawn, press F2, turn toward the spawn without walking, and press F2 again. | Exact `MapStart` resolves, distance stays steady, and the facing result changes. |
| Custom skill purchase preview | Press F3 three times on a fresh lab launch. | The first, second, then third HUD cell lights up by itself: locked, affordable without spending, then learned after spending. |
| Native Skills menu purchase | Use the separate Agility overlay and the one-point fixture. | The native menu spends one point on the inert test node. Native Lua dispatch is still not connected. |

An approved older DLUMA build can run the existing read/timer checks, but it
will report the skill session as blocked if it lacks the new helper.
`START`, `READY`, `BLOCKED`, `PENDING`, and `INCONCLUSIVE` are not passes.
A report without actual Player logs is not a live verification.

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
`ApiLabXP` group into your gameplay HUD scene, or use the private
staging helper with the locally installed stock HUD:

    python tools/stage_xp_bar_lab.py "<local Data0.pak>" --output "<new scratch folder>/hud.xui"

Without `--output` this only validates the merge in memory. The generated
HUD contains stock game data; keep it out of source control and put it
only at `data/menu/hud/hud.xui` in the disposable API Lab. Re-lock the
updated Lua/manifest and use a build with `bind_xp_bar`.

Press F7 on the lab map to cycle through **25%, 70%, 30%, and 0%**. Look
for 2, 6, 2, and 0 purple segments above the bottom center. The
lab rounds to whole segments so it works without opacity writes. The
`DRAW custom-xp-hud` log confirms the API accepted the visibility writes, not that
the UI rendered it. Reopen the map to check that it starts hidden and
the same sequence can repeat. This is a gameplay HUD test, not an
insertion into the native Skills menu or a stock skill override.
