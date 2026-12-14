# Player appearance

DLUMA exposes the current local player's loaded outfit catalog on the qualified
Developer Tools Player, including a validated Editor playtest handoff. An appearance key combines the case-sensitive
character and outfit names from `PlayerAppearances.scr`. The native ID is useful
for inspecting a saved selection. Use the key in mod configuration and quests.

```lua
local page, err = dluma.player.list_appearances({include_unavailable = true})
if page then
    for _, row in ipairs(page.rows) do
        dluma.log(row.character .. "/" .. row.name .. " " .. tostring(row.selectable))
    end
end

local outfit = assert(dluma.player.get_appearance())
local result, problem = dluma.player.set_appearance({
    character = outfit.character,
    name = "Training",
})
if not result then dluma.log("Appearance request: " .. tostring(problem.code)) end
```

- `list_appearances` returns up to 32 copied rows with `character`, `name`,
  `native_id`, `head_key`, `body_key`, `selectable`, and `reason`. The label
  fields contain stock wardrobe label components. The Stash uses the body
  component to construct its `Outfit_` localization key. An empty component
  means the loaded registry supplied no label. To continue paging, pass
  `offset = page.next_offset` and `revision = page.revision`, keeping the same
  `include_unavailable` choice. A stale revision requires starting from offset 0.
- `get_appearance` returns `selected_name`, `resolved_name`, `native_id`,
  `accessory_index`, `pending`, and the active `character`. The selected name
  reflects native player state. The resolved name is the last selection the
  appearance module processed. An unresolved or ambiguous ID has no name.
- `set_appearance` requests the stock selection, using the Stash's accessory
  default when changing outfits. Success returns `{changed = ...}`. The current
  key succeeds without a new native write when it is selectable in the solo
  session. The request uses the same appearance state and processing route as
  the Stash. An accepted request confirms native selection readback. Rendering
  and persistence depend on the game's subsequent processing and save lifecycle.

Use these operations on the authoritative game frame. Reads require
`player.read` and selection requires `world.write`. Selection is gated to a
qualified solo session. A locked or mode-restricted outfit is refused before
calling the native setter. Keys with duplicate names or numeric IDs are
ambiguous. An `uncertain` result requires readback before retrying.

C and C++ use the appearance operations on `DlumaPlayerV1` and a caller-owned
UTF-8 buffer for each copied JSON result. On `DLUMA_STATUS_INSUFFICIENT_BUFFER`,
allocate the reported `required` size, including the terminating NUL, and try
the read again. C# exposes `ListAppearances`, `GetAppearance`, and
`SetAppearance` through `context.Player`.

The `reason` field in native and managed results and list rows uses these
values. Lua returns the corresponding `err.code` on a failed operation.

| Value | Code | Meaning |
| --- | --- | --- |
| 0 | `none` | The operation succeeded or the catalog entry is selectable. |
| 1 | `not_ready` | The local player or appearance state was unavailable on this frame. |
| 2 | `malformed_key` | A character or outfit key was empty, too long, or invalid UTF-8. |
| 3 | `not_found` | The outfit key was absent from the active character's catalog. |
| 4 | `wrong_character` | The requested character differs from the live character. |
| 5 | `ambiguous` | Multiple definitions share an outfit key or native ID. |
| 6 | `locked` | The loaded definition is absent from the active unlock list. |
| 7 | `unavailable_entry` | The corresponding outfit is unavailable in the active game state. |
| 8 | `unsupported_session` | The selection path requires a local solo session. |
| 9 | `stale_catalog` | The catalog changed. Start paging again at offset 0. |
| 10 | `uncertain` | DLUMA entered the native setter and could not confirm the outcome. Read the selection before retrying. |

The API can also return ordinary loader errors for permission, capability,
thread, or buffer failures. The setter logs the requested key when valid, the
outcome, and the numeric reason in the DLUMA runtime log. For scoped project
and map Lua, the log keeps the first ordinary refusal per case-sensitive
character, outfit and reason, then suppresses identical repeats in that
owner and map generation. The last eight different entries are remembered; a
new key always logs, even at capacity. Invalid, unprintable keys are logged
without their raw values, as before. New maps and reloaded owners start a new
history. Each Lua call still returns its own error. Successful selections,
`uncertain` outcomes, explicit `dluma.log` calls, and other API scopes are
unchanged. This affects only diagnostics; handle `err.retryable` and don't
turn a nonretryable refusal into an update loop.

The [disposable probe](../../../examples/appearance-probe/README.md) includes
quest actions that use the existing `call-mod` bridge. Put the phase name
inside `<< >>` and write the mod ID, handler ID, and JSON arguments directly.
This action selects Mesmer when the quest phase reaches it.

```text
,call-mod <<Change appearance to mesmer>> -mod=example.appearance-probe -handler=mesmer -arguments={"repeat_count":1} -wait=0
```

Compile the complete quest and package its binding sidecar beside the compiled
XML. The handler requires `quest.phase.handle` as well as the permissions for
its API calls. Use the game's render and save behavior to verify the result.
