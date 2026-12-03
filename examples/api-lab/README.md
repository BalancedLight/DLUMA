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
| Native Skills menu | Not connected. | Never count F9 as a native purchase or a stock menu pass. |

An approved older DLUMA build can run the existing read/timer checks, but it
will report the skill session as blocked if it lacks the new helper.
`START`, `READY`, `BLOCKED`, `PENDING`, and `INCONCLUSIVE` are not passes.
A report without actual Player logs is not a live verification.
