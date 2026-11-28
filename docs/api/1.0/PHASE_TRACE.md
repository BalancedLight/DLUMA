# See whether an authored phase callback arrived

`mod:track_phase(ctx, "provider.mod:handler-id")` keeps one detached
receipt for the latest matching phase observer event delivered in the
current map. Use it for encounter diagnostics, such as telling an
authored PXSL handler that actually fired from a quest log or cinematic
that only appears to have advanced.

Use the exact existing provider/handler contract, a current map callback
context, and a package with `quest.phase.observe`. The existing
`quests.phase_handlers` native adapter must be ready for the current
Player build. Tracking uses the normal observer and two map lifecycle
subscriptions. There is no polling or native quest mutation.

```lua
local mod = dluma.mod()
local intro
mod:on_map_load(function(ctx)
    local err
    intro, err = mod:track_phase(ctx, "example.quest:start_intro")
    if not intro then dluma.log("warn", "Phase trace: " .. err.code) end
end)

-- Call from the mod's own diagnostics action after testing the phase.
local function describe_intro()
    if not intro then return "Trace unavailable" end
    local receipt = intro:latest()
    if not receipt then return "No receipt: " .. intro:status() end
    return ("%s / %s (event %d)"):format(
        receipt.quest_id, receipt.phase_id, receipt.sequence)
end
return mod
```

- `trace:latest()` returns a fresh copy of scalar receipt fields, or
  `nil` until a matching event arrives. The copy contains
  `contract_id`, `quest_id`, `phase_id`, `provider`, `handler`,
  `binding_hash`, `sequence`, `wait`, `completion`, `local_peer`,
  `map_generation`, `runtime_kind`, and `shared_context`. It does not
  retain arguments or native handles.
- `trace:status()` returns `waiting`, `observed`, `scope_ended`,
  or `cancelled`. A map unload or generation change clears the receipt
  and retires subscriptions, even when the map name is unchanged.
  Start a new trace for the new map.
- `trace:cancel()` releases the subscriptions and clears the receipt
  early. It returns false if already stopped, or `nil, error` if
  native observer removal could not finish; a stopped trace ignores
  further deliveries.
- Both existing Lua phase observer/provider payloads also expose the
  copied metadata fields `map_generation`, `runtime_kind` (1 for a Lua
  provider, 2 for the non-Lua route), and `shared_context` (no authored
  binding hash in this event). Shared dispatch can omit quest and phase
  IDs, so those may be empty. The separate mod-handler callback schema
  is unchanged.

A receipt means the selected observer delivered an event after
registration. It does **not** report the game's currently active quest,
prove any action succeeded, or imply that a phase completed.
`completion` is the existing configured dispatch mode, not a finished
flag. No receipt can also mean you started tracing late or the current
phase has no observed contract.
