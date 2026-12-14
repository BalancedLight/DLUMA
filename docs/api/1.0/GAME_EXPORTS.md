# Experimental game exports

Private Developer Mode builds can expose `actions.game_exports` when launched
with `DLUMA_GAME_EXPORT_DIAGNOSTIC=1`. A project or
map mod must list `world.write` in its `mod.dluma.json` `access` array. The
Player's local Lua policy must also grant `world_write` under
`[lua_local_permissions]`. New profiles default to `world_write=1` and the
loader honors an explicit `world_write=0`. Calls run on the validated
Developer Tools Player game-frame callback. Retail and Editor playtest are
outside the first enabled scope.

```lua
local version, err = dluma.actions.call_game_export(
    "engine", "?GetEngineVersion@@YAHXZ", "i32")
if version == nil then
    dluma.log("warn", err.code)
end
```

Supply an exact export name and the actual Windows x64 scalar signature for
the build. The optional fourth argument is a list of up to four `{type,value}`
entries. Argument types are `bool`, `i32`, `u32`, `i64`, `u64`, `f32`, and
`f64`, in any combination. The return type can use any scalar type, or `void`. Lua carries
`u64` bits in a signed 64-bit integer.

The C and managed requests use module 1 for game and 2 for engine, scalar
type IDs 0 through 7 in the order `void`, `bool`, `i32`, `u32`, `i64`, `u64`,
`f32`, `f64`, and the argument type IDs as ASCII digits. The four word fields
carry the matching scalar bits. The result includes the return bits, outcome,
reason, and fault code. A native fault after entry is uncertain. The function
may already have changed state and callers must not retry automatically.

The resolver selects an export from an already admitted game or engine
module. It excludes forwarded exports, data exports, member receivers, raw
pointers, aggregates and varargs. It checks whether the declared shape can be
called, while the mod author supplies the actual signature and semantic
preconditions. A bad declaration can still crash or corrupt the game.

`dluma.actions.infection_flashback()` is a separate named operation. Its
general actor-backed route remains unavailable pending a safe actor-owned
callback across respawn and map teardown. A stock `InfectionFlashback()`
instruction inside a supported boss scenario already uses the verified boss
callback path. This experimental export API does not turn the internal
flashback implementation into an export.
