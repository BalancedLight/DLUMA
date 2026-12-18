# Dying Light startup artwork

- `splash_player.png` is packaged and checksummed as
  `dluma_runtime/player/startup.png`. The existing Dying Light Player
  startup coordinator presents it in a separate layered window at a nominal
  1200x736, fitting the monitor without clipping. The window has its own
  UI thread and taskbar entry. It stays on top during loading and yields to
  Player dialogs. It opens without taking keyboard focus. Click the artwork
  to focus it, drag to move it, or use the taskbar to restore it. Transparent
  pixels let clicks through. It uses the same Windows GUI font as the normal Player
  loading status. Missing or invalid art falls back to the stock bitmap
  without changing startup.
- `splash_game.png` is source-only for possible future main-game support.
  It is not included in the runtime package and is not used by the loader.
- The Developer Tools Editor retains its separate
  [startup animation](../editor-splash/README.md).

The artwork is not MIT-licensed with the code. See
[third-party notices](../../THIRD_PARTY_NOTICES.md) before redistribution.
