# Screen-scoped actions on native buttons

This standalone Windows example uses DLUMA's embedded Lua library and two Win32 windows. **Preview upgrade** in Loadout prepares a one-point Repair purchase. **Confirm upgrade** in Journal consumes that ticket. Both buttons have the authored ID `apply`. Their screen IDs select different actions. The console prints the action name, screen, activation serial and result.

From the repository root on Windows with Python and the Visual Studio x64 C++ tools installed, run

```powershell
python examples/ui-actions-host/build.py
& ./build/verification/ui-actions-owned-host/ui-actions-host.exe
```

Click **Preview upgrade**, then **Confirm upgrade**. Close Loadout with its title-bar Close button. In Journal, click **Reopen Loadout**. The reopened window uses the same authored control ID for **Show details**. Click the checkbox once, then press Space while it has focus. It turns on and off. The console records the same owner generation, two successive activation serials and one change per activation. **Other** increments its own counter independently. Close both windows to exit.

Run the automated native control check with

```powershell
& ./build/verification/ui-actions-owned-host/ui-actions-host.exe --verify
```

The check drives Win32 button messages and checks `BN_CLICKED` delivery. It verifies one preview, one confirmation and one grant. While Loadout is closed, a new binding returns `not_ready` and Journal remains available. After reopening, the check calls the retired listener with its original generation and requires an explicit `false`. It then verifies the new checkbox value, activation counts and unrelated button before exiting with code 0. This example runs independently of Player. [Lua API and producer contract](../../docs/api/1.0/UI_ACTIONS.md)
