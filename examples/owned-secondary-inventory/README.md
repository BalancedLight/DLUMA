# Owned secondary inventory

This console example runs an in-process inventory store and its reservation
controller. It is independent of the game. Start it from the repository root
with Lua 5.4.

```powershell
lua examples/owned-secondary-inventory/main.lua
```

Enter one command per line. Item IDs and payloads are single words. `give`
prints the assigned instance ID, which can be passed to `equip`.

```text
give knife 1 damage137
equip 4 <instance-id>
claim wand unlimited
checkpoint training
use 4
continue training 1
release
inspect
quit
```

The other commands are `move <from-slot> <to-slot>`, `drop <slot>`,
`unequip <slot>`, `upgrade <item-id>`, and `use <slot>`. A claim reserves
slot 4 and keeps its displaced item for release. The host sends each command
to the store before any inventory mutation.

The stdin integration test runs the command interface with a deterministic
sequence. Set `DLUMA_TEST_LUA` to a Lua 5.4 interpreter and run
`python -m pytest tests/test_owned_inventory_host.py -q`.
