# Script-owned progress slots for Workshop maps

These helpers give a Workshop script named save records. A record can tell
your script which checkpoint or chapter to restore. DLUMA does not restore
the quest, teleport a player, load a map, or write Dying Light's campaign saves.
Bind your own checkpoint and restoration logic to the saved identifiers.

Declare `"scope": "map"` or `"scope": "project"`, `"hosts": ["player"]`, and
`"access": ["storage.mod"]` in the existing `mod.dluma.json`. No other
permission is needed. Global scripts cannot use these helpers. Slots belong
to the calling script's existing host storage identity, not to its display
name, the map generation, or the current campaign save. Different projects
and separate scripts do not share them. Keep one project-scope script in
charge if you need one progress bank across multiple maps.

| Lua function | Result |
| --- | --- |
| `dluma.std.progress_list()` | Sorted array of saved slot IDs; empty array if none. |
| `dluma.std.progress_summaries()` | Sorted array of copied `{id, version, checkpoint}` rows from one bank read; empty array if none. |
| `dluma.std.progress_resume_choice(version, ordered_checkpoints)` | One copied `{id, version, checkpoint, rank}` recommendation; `nil, nil` if no compatible slot. |
| `dluma.std.progress_load(slot)` | Copy of `{version, checkpoint, data}`; `nil, nil` if absent. |
| `dluma.std.progress_save(slot, record)` | `true` after storage accepts the replacement. |
| `dluma.std.progress_reset(slot)` | `true` after removing that slot or if it was already absent. |

The bank holds up to eight slots. IDs are 1 to 32 lowercase ASCII letters,
digits, underscores or hyphens and start with a letter or digit. Pass a
positive integer `version` (up to 2,147,483,647) to identify **your record
schema**, and a nonempty 1 to 64 byte UTF-8 `checkpoint` string with no control
characters. Optional `data` is a NUL-free UTF-8 string, up to 1,024 bytes; it
defaults to an empty string. The helper does not interpret your checkpoint
or data and does not auto-migrate schemas. Success returns only the documented
result; failures return `nil, error` without requiring you to parse logs.

Use `progress_summaries()` when opening a Continue or Load menu. Rows are
sorted by slot ID, with no payload data or timestamps. An empty array means
no saved slots; a denied read, unknown format, or malformed record returns
`nil, error`, not an empty or partial list. The whole bank is validated once
per snapshot, including stored payloads. Call `progress_load(row.id)` only
when the player chooses a slot and use that new result for restoration.

Production storage writes the sorted slot bank as one scalar through its
existing atomic replacement path, not a separate manifest and payload.
A failed read, malformed bank or unsupported format does not clear or replace
it. Reset requires an explicit ID and goes through the same checks; it is not
a recovery tool for a corrupt bank. Treat a storage error differently from
an empty slot. Don't save every frame.

**Identity limitation:** local storage is scoped to DLUMA's installation
and script identity, not the player campaign profile. Renaming or moving
a script/source or changing its modern manifest or lock hash can produce a
different identity and thus an empty-looking bank. The old bank is not
deleted or auto-imported. Keep the verified package identity stable for
reload tests. Before updating a published map, account for this limitation
rather than promising saves will follow all package updates.

## Example

The [Workshop checkpoint example](../../../examples/workshop-checkpoint/README.md)
wires named quest handlers to record slots, suggest a menu selection, and
restore only an explicitly selected slot into author-owned Lua state.

At an authored checkpoint event:

```lua
local ok, err = dluma.std.progress_save("slot-1", {
    version = 1,
    checkpoint = "after_bridge",
    data = "route=west",
})
if not ok then
    dluma.log("warn", "Checkpoint not saved: " .. err.code)
end
```

When deciding which authored checkpoint to restore:

```lua
local saved, err = dluma.std.progress_load("slot-1")
if err then
    dluma.log("warn", "Progress unavailable: " .. err.code)
    return
end
if saved and saved.version == 1 and saved.checkpoint == "after_bridge" then
    -- Apply this checkpoint via your own map script; this API only stores it.
elseif not saved then
    -- No saved slot; begin at the normal start without overwriting anything.
end
```

To build the entries for a Load menu without loading each slot separately:

```lua
local slots, err = dluma.std.progress_summaries()
if not slots then
    dluma.log("warn", "Can't list saved slots: " .. err.code)
    return
end
local menu_rows = {}
for _, slot in ipairs(slots) do
    menu_rows[#menu_rows + 1] = {
        id = slot.id,
        label = slot.checkpoint, -- Or look up a display title for this checkpoint.
        compatible = slot.version == 1,
    }
end
-- Give menu_rows to your menu. No rows means Continue can be hidden.
```

### Recommend a slot for Continue

Choose a schema version and the checkpoint IDs from earliest to furthest.
The order must be a dense list of 1 to 64 distinct IDs using the same
UTF-8 and 64-byte rules as saved checkpoints. A recommendation comes from
one read of the current script's bank. It excludes unknown checkpoints and
slots from any other schema version; ties choose the lexically smaller
slot ID. `rank` is the 1-based position in the list, not a timestamp or
the native quest phase.

```lua
local choice, err = dluma.std.progress_resume_choice(1, {
    "arrival", "after_bridge", "courtyard",
})
if err then
    dluma.log("warn", "Continue unavailable: " .. err.code)
elseif choice then
    -- Preselect choice.id in your own menu. Reload that slot with
    -- progress_load(choice.id) and recheck it after the player chooses.
    dluma.log("info", "Continue from " .. choice.checkpoint)
end
```

No eligible slot returns `nil, nil`; a denied read, invalid order, or
malformed or unsupported bank returns `nil, error`. Do not order
mutually exclusive checkpoints unless your map defines how they compare.
This is a read-only recommendation. It does not load a save or affect
the game's Continue/Retry menu.

For a reset confirmation in a menu, keep the complete, unmodified record
from `progress_load(slot)` when prompting. On confirmation, pass it to
`progress_reset_if_unchanged(slot, record)`. If the slot is missing or any
field changed, the call returns `nil, error` with `progress_slot_changed`
and writes nothing. Refresh the menu and ask again. This checks the saved
record in the calling script's bank; it is not a cross-process lock.

For an explicit "delete save" action, call
`dluma.std.progress_reset("slot-1")`, then refresh from
`dluma.std.progress_list()` only if reset succeeds. For a disposable Player
smoke test, keep one authored package stable, save a slot, leave and re-enter
the map, show the same record, and reset it explicitly. Use a second test
project with the same slot name to demonstrate isolation.
