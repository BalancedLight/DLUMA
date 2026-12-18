# Throwable cast audio (Workshop content)

Use the inventory SCR **for the carried throwable**. `ThrowEndSound` assigns a
one-shot to the native toss path; no keyboard callback, delay, polling, or
stock animation edit is needed. The exact field was verified in Windows DevTools
Player on a rechargeable throwable with a separate projectile definition,
with normal spin-up preserved. Other throwable types, cancellation paths,
and network replication were not exhaustively tested.

```text
ThrowEndSound("my_mod_cast.wav");
```

The name is the game cue alias, not a disk path. Put the corresponding
`my_mod_cast` entry in an authored sound bank that the active map loads.
Use a short one-shot for the cast. Keep charge/hold and denial cues separate.
If the throwable declares `AnotherItemToThrow`, the cast still goes on the
**carried** definition. `ThrowFlySound` on the spawned item is a separate
positional route; hearing a cast cue with a long tail does not prove that
anything follows the projectile.

Generate a new SCR for review and ordinary content packaging:

```powershell
python tools/generate_throwable_audio.py --input Inventory_Gen_workshop.scr --item MyCarriedThrowable --cast my_mod_cast.wav --output Inventory_Gen_workshop.review.scr
```

The authoring helper edits only the named throwable and creates a new file.
It refuses duplicate definitions and a conflicting existing cue unless you
pass `--replace`. It does not mount the bank, deploy the SCR, or add a
Lua/C#/C gameplay hook. Confirm one cue after a held cast, normal spin-up,
and no cast cue for a cancelled/denied use on your own item and build.
