# Workshop checkpoint example

A project-scope Lua mod for Dying Light Developer Tools Player. The example
separates recording a checkpoint, suggesting a save for a menu, and restoring
the slot the player explicitly selects. Restore updates two sample Lua fields:
the resumed checkpoint and the author's left/right route. No part of this
example loads a quest, teleports the player, changes an engine checkpoint,
writes campaign saves, or hooks the game's Continue/Retry.

When authoring a test project, use `main.lua` and `mod.dluma.json` under
`data/scripts/lua/project/example.workshop.checkpoint/`. Follow the
[manifest lock and validation steps](../../docs/MODDING.md) in that project's
package folder. Keep the script and package identity stable when checking
whether saved slots survive a map reload. The manifest uses `storage.mod`
for progress and `quest.phase.handle` for named quest callbacks.

## Try the handlers

Add individual actions to separate authored test phases or choices in an
existing PXSL quest using DLUMA's Call Mod blocks. Compile the quest and keep
its compiled XML and binding sidecar together. These are action fragments,
not a complete quest:

```text
,call-mod <<record_arrival>> -mod=example.workshop.checkpoint -handler=record -arguments={"slot":"slot-a","checkpoint":"arrival","route":"left"} -wait=0
,call-mod <<record_bridge>> -mod=example.workshop.checkpoint -handler=record -arguments={"slot":"slot-z","checkpoint":"after_bridge","route":"right"} -wait=0
,call-mod <<suggest_slot>> -mod=example.workshop.checkpoint -handler=suggest -arguments={} -wait=0
,call-mod <<show_applied_state>> -mod=example.workshop.checkpoint -handler=state -arguments={} -wait=0
,call-mod <<restore_chosen_slot>> -mod=example.workshop.checkpoint -handler=restore -arguments={"slot":"slot-a"} -wait=0
```

With a fresh bank, record both slots, ask for a suggestion, and then check
the applied state. The log should report `suggestion=slot-z at after_bridge`
but `applied=none`. Run the explicit restore action to see
`applied=arrival/left`, proving the player's choice wins over the
recommendation. An empty, incompatible, or unreadable slot leaves the
current applied state unchanged. Loading the map clears only the applied
in-memory state, not the saved slots.

For your own project, call `record` from a checkpoint you have actually
reached. Build a menu from `progress_summaries()` if you need every slot.
Keep choosing a slot separate from applying it: `restore` reloads and
validates the explicit slot, then runs only the state logic your project
owns. Document what your chapter does and does not reconstruct.

Run `tests/run_custom_map_progress_offline.bat` (Windows MSVC) or
`tests/run_custom_map_progress_offline.sh` from the repository to exercise
this exact Lua file with compiled DLUMA and fake storage/quest events.
That verifies the sample logic, not stock quest compilation or Player behavior.
