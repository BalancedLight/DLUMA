# Disposable appearance probe

This project-scoped Lua probe inspects the Player appearance service and, only
when an authored quest action invokes it, requests one of two appearances. It
writes no settings or mod storage. It requires a DLUMA build with the appearance
API, Python 3 to create a package lock, and an Editor-authored playable project.
An unavailable capability or a denied request is logged as such; this example is
not evidence that the API is available on a particular build.

## Prepare a disposable project and save

1. Back up the Player saves and settings using your usual backup method. Use a
   separate disposable save for this test. Keep the backup outside the game's
   save directory, and confirm you can identify it before continuing.
2. Make a disposable copy of a project that already supplies the Mesmer
   outfit. The copy must contain the `PlayerMan1` appearance
   `mesmer_normal` (native ID 176), its required resources, and a playable map.
   The stock `PlayerMan1` `Training` appearance has native ID 1. This repository
   does not provide the project or its game-derived assets. Disable any other
   installed copy that claims the same map identity while the copy is active.
3. In the copy, install this package under
   `data/scripts/lua/project/example.appearance-probe/`. From the repository
   root, where `<copy>` is the disposable project directory, run:

   ```powershell
   $probe = Join-Path '<copy>' 'data/scripts/lua/project/example.appearance-probe'
   if (Test-Path -LiteralPath $probe) { throw 'Probe destination already exists' }
   New-Item -ItemType Directory -Path $probe | Out-Null
   Copy-Item -LiteralPath 'examples/appearance-probe/package/main.lua','examples/appearance-probe/package/mod.dluma.json' -Destination $probe
   python tools/validate_mod_package.py lock $probe
   if ($LASTEXITCODE -ne 0) { throw 'Lock creation failed' }
   python tools/validate_mod_package.py validate $probe --require-lock
   if ($LASTEXITCODE -ne 0) { throw 'Package validation failed' }
   ```

4. In a quest in the **copy**, place the individual actions from
   [quest.pxsl](quest.pxsl) in separately triggered phases. Start with only the
   `inspect` action in an explicitly triggered phase. Add `mesmer` and
   `training` in separately triggered phases only when ready to test writes;
   do not place them in automatic startup or exit phases. Use **Compile
   (F7)** with the copied quest active in the DLUMA-enabled Editor. Confirm
   each authored action appears in the adjacent `.dlumaq.json` and package
   the sidecar together with the compiled XML.
   Build/export the copy using the Editor's normal project workflow. A source
   fragment alone does not execute and compilation does not prove runtime behavior.
5. Start a **local solo** Player session on the copied project and disposable
   save with content isolation **off**. Enable and approve Appearance Probe if
   prompted, including the requested read, write, and quest handler access.
   Project packages are discovered when the map activates; re-enter the map
   after changing the package and regenerating its lock.

## Run and interpret the test

Watch the active Player runtime's `dluma.log` for `APPEARANCE_PROBE` lines.
Trigger `inspect` first: it requests offset 0 with `include_unavailable=true`
and logs both the list and current state. Rows report character, name, native
ID, head/body keys, selectable flag and numeric reason. Compare `Training` ID 1
and `mesmer_normal` ID 176 when present. The list response includes revision,
next offset and has-more fields. To continue a multi-page inspection, author an
inspect action whose JSON uses the returned `next_offset` and `revision`, for
example `{"offset":32,"revision":123}` with the actual returned values. A
stale revision or unavailable result is an error, not an empty successful list.

Record the initial `get_appearance` fields, especially `selected_name`, before
any request. Trigger `mesmer` once, inspect the result and game appearance,
then trigger `training` once and inspect again. Each set handler defaults to one
request; `repeat_count` can be set from 1 through 3 in its JSON to exercise
repeat requests. Requests stop on the first error. There is no timer, automatic
restore, or mutation at load. `training` explicitly requests the stock training
appearance; it is a convenient test restore only if that was the original
selection. If the baseline differs, restore it using the game's normal controls
or the backed-up disposable save/settings after closing Player. Never assume the
probe restored a different baseline.

A logged successful set is the API's native request/processing result, including
its `changed` field. The subsequent `get_appearance` reports copied selection,
resolution, ID, accessory and pending state. Neither result alone proves that
the character rendered as expected or that any save persisted correctly. Observe
the visual result separately, and inspect save/reload behavior only on the
disposable save. Real Player visual and persistence acceptance remains pending
until recorded in a qualified live run. Missing handlers, unavailable gates,
errors, unexpected IDs, or missing log lines are not passes.

## Record lifecycle and preservation

Use `verify-selection` after each observed game event. The sample checks expect
`mesmer_normal`. Edit the expected name for a stock control run. A
`selection_check ... matched=true` line confirms the selected and processed
names at that sample. Record the actual respawn, destination map, or checkpoint
reload beside its line. Keep the probe installed in each destination map's
active project scope. Trigger the check after the game has resumed control.

Capture first-person arms and the live third-person actor at the same
locations for stock, Mesmer, and the restored outfit. The Stash preview
can confirm the menu entry. It cannot verify the live actor. If using a
separate camera mod, qualify and authorize it for the exact test build first.

Seed the disposable character with identifiable equipped gear, at least one
backpack item and nonzero XP. Record inventory, equipped gear, quickslots and
visible XP at the start, after selection, after each lifecycle check and after
restoration. Keep the comparison interval free of pickups, combat rewards or
other progression events. Stock UI evidence covers the values it shows.
Qualify a read-only snapshot separately if exact values are hidden.

## Cleanup

Close Player and Editor. Restore the backed-up saves and settings if changed;
verify the intended original files before replacing them. Remove only the
`example.appearance-probe` package and authored quest changes from the disposable
copy, or discard that copy and its disposable save. Re-enable any original
project disabled for the test. This does not modify the original Mesmerized
project and does not require shipping its content.
