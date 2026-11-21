# XUI keybind test

This example uses the loader's existing **Mods > XUI Keybind Test > Configure**
menu. It needs a build containing the Lua key-event producer and the live HUD
visibility API. It does not replace any HUD assets or write game saves.

Configure the toggle key (default F8), first and second element IDs or ancestry
paths, and the loaded XUI screen (default HUD.xui). The defaults are radar and
health. Leave the menus, then press the key once to hide the first element and
show the second. Press again to remove this mod's rules and restore normal
visibility. Configure a different key and confirm the old key no longer works.
For duplicate IDs, use the complete parent/child path from the XUI tree.

Changes to these preferences apply immediately. Loading edited Lua source is
not hotloading; that requires a separate reload mechanism. This example is not
a general document swap test. It changes visibility rules for two elements in
an already-loaded screen. Other mods and game logic can also affect visibility.

## Install in a private test profile

Stage these three files under
`data/scripts/lua/global/example.xui.keybind/`, then run:

```
python tools/validate_mod_package.py lock <package-folder>
python tools/validate_mod_package.py validate <package-folder> --require-lock
```

Enable this mod with `ui.overlay` and `configuration.read` access.
Keep the ordinary profile backed up, and test without other HUD modifiers.
Look for `XUI keybind:` in the log. A rejected target is reported rather than
claimed as a successful change. On map unload or mod unload, the example
removes its rules. The HUD service also owns final lifecycle cleanup.

## Mod author key events

Declare a `type: keybind` integer preference in `config.dluma.json`, read it
with `dluma.configuration.get`, and register `mod:on_key(tostring(virtual_key), callback)`.
The callback receives `(context, pressed)` on the game thread. `pressed` is
true on key-down and false on release; held keys do not repeat. Keep the token
and use `mod:off(token)` when rebinding. `on_config_changed` supports live
rebinding without restarting the script.

The first implementation samples Win32 virtual keys 1..254, including mouse
buttons. It uses the high bit of GetAsyncKeyState, so very short taps between
frames can be missed. It suppresses fresh presses outside the host foreground,
without a map, in known loader/settings screens, and while entering a map.
Suppression releases an already-held action once and requires release before
rearming. Arbitrary custom pause screens and text-entry capture still need
live verification. Controller inputs and key chords are not included.

## Verification

The isolated runtime object compiles with MSVC. The edge-state test covers
press, hold, release, suppressed press, and held-key rearming (12 assertions).
The Lua mock test covers toggle/restore, live rebind, stale-key removal,
configuration change cleanup, map unload, partial failure, invalid selectors,
and unsubscribe on unload (10 scenarios). Package validation passes.
This is not a live game verification or an installed-build claim.
