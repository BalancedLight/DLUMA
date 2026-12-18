# Combat API

**Player support is pending.** The combat service validates requests, manages
subscriptions and resolves hits. A Player provider still needs to supply
verified actors, visibility, hit delivery and projectile contacts. Until then,
the capabilities report unavailable. Declaring access does not enable them.

The intended first version is limited to single-player, an active project or
map, and hostile infected visible from the effect origin. It excludes global
mods and campaign gameplay. Declare the elevated `combat.write` access in the
mod manifest and obtain the normal player approval. Operations and callbacks
run on the game thread. HUD and audio are independent of combat and do not
establish whether a hit occurred.

## Requesting a hit

Use `dluma.capability(id).ready` to check each operation independently.

| Capability | ID | Request |
| --- | --- | --- |
| `combat.deal_damage` | 75 | An owned target handle, a nonzero direction vector, health damage and physics damage |
| `combat.radial_damage` | 76 | An origin, radius, center and edge damage values and knockdown radius |
| `combat.projectile_impact` | 77 | One exact projectile name and one callback per owner |

The resolver normalizes directions and accepts finite damage values from
0 through 10,000. Direct hits require at least one positive amount. The
radial resolver supports up to 64 actors within a radius greater than zero
and at most 64 meters. The provider must reject an incomplete candidate list.
Damage falls off linearly from the center values to the edge values. A
positive physics amount requests knockdown inside the configured inner radius
and stagger outside it. The host must verify each actor and line of sight
before submitting both amounts in a single hit.

## Consuming an impact

Use a projectile name of at most 96 UTF-8 bytes. Call `start()` after map
activation and `stop()` when disabling the feature. The example assumes
the projectile itself has no native damage to avoid a second hit.

```lua
local subscription

local function start()
    if subscription then return true end

    local token, err = dluma.combat.on_projectile_impact(
        "example_projectile", function(ctx, impact)
            local result, hit_err = dluma.combat.radial_damage({
                origin = impact.position,
                radius = 3.0,
                health_damage = 10.0,
                physics_damage = 15.0,
                edge_health_damage = 0.0,
                edge_physics_damage = 0.0,
                knockdown_radius = 1.0,
                impact_id = impact.impact_id,
            })
            if not result then
                dluma.log("warn", "Combat unavailable (" .. hit_err.code .. ")")
                return
            end
            dluma.log("info", string.format(
                "Affected %d, blocked %d, failed %d, uncertain %d",
                result.affected, result.blocked, result.failed, result.uncertain))
            -- Never automatically retry a failed or uncertain damage request.
        end)
    if not token then return nil, err end
    subscription = token
    return true
end

local function stop()
    if not subscription then return true end
    local ok, err = dluma.combat.off(subscription)
    if not ok then return nil, err end
    subscription = nil
    return true
end

return { start = start, stop = stop }
```

An impact contains `impact_id`, `map_generation`, `projectile`, `position`,
`direction`, and an optional `target` handle. Supply the nonzero `impact_id`
inside that callback only. The receipt permits one submission with the exact
reported target for a direct hit or the exact impact position for a splash.
The service consumes the receipt before submission, including a submission
with an uncertain outcome. A second use is denied. Subscriptions
retire on map unload. A project mod must clear its saved token and
subscribe again when a new map is ready. `stop()` removes a live subscription
early and reports cancellation failure to its caller.

Outside a callback, omit `impact_id` or pass zero for a standalone request.
Results report `affected`, `blocked`, `failed` and `uncertain` counts.
Do not automatically retry. A partial result can include hits that already
occurred. See the generated
[API reference](API_REFERENCE.md) for the C, C++, C#, and Lua contracts.
