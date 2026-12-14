# Check authored PXSL routes without regenerating files

Use `--check-routes` after a quest compile, especially after moving a
project or renaming a quest phase, handler or provider. It compares the
selected PXSL and existing compiled XML with the adjacent generated
`.dlumaq.json`:

```powershell
python tools/dluma_quest_phase_authoring.py --project-root "D:\Maps\Expedition" --source "D:\Maps\Expedition\data\quests\expedition\finale.pxsl" --output "D:\Maps\Expedition\data\quests\expedition\finale_quest.xml" --check-routes
```

Example:

```text
line 2: Arena / on_entry -> map.mod:start [mod, stock_timed_wait, wait=0.25s]
Checked 1 authored route(s). Static wiring only; this does not prove live dispatch.
```

The check verifies source and output identity, hashes and binding hashes.
Each authored directive must resolve to exactly one compiled wait guard
with matching phase name, source line and timing for all four party sizes.
The existing sidecar must then match that exact quest/phase, dispatch kind
(`mod`, `lua`, `native`), provider, handler, timing/completion and arguments.
Diagnostics identify the offending route or fields, without printing
argument values. Missing or extra sidecar routes are errors.

Run against the real package locations recorded at compile time. If you
used a custom alias, pass the same `--aliases` inventory and `--stock-edf`
files used during compile. The checker cannot infer undocumented aliases.
An ordinary stock quest with no recognized custom directive and no
sidecar has zero DLUMA routes.

This is not `--validate-existing-output`, which may write a sidecar.
`--check-routes` never compiles, rewrites, or deletes anything. It runs no
mod code and does not certify native loading, effective dependencies or
runtime registration, game phase reachability, actor identity, or the
effect of an invoked handler.
