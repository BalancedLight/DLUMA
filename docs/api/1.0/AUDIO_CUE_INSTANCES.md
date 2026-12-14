# Companion audio cue instances

The existing `dluma.audio.cue.play` returns an opaque token for that play
request. Keep the token you want to stop; don't key a stop by cue name. Calls
require the existing `audio.play` permission and ready `audio.stem` capability
on the game frame with an approved companion bank. This is the existing 2D
music-route cue path; it is not positional playback and is not a general way
to stop stock music or another mod's effects.

```lua
-- In your game-frame handler. bank is your open companion bank token.
local cue = dluma.audio.cue
local opening = assert(cue.play(bank, "Phase4_Sting"))
local second  = assert(cue.play(bank, "Phase4_Sting"))

-- Later, from the same mod and current map:
local stopped, err = cue.stop(opening, 150) -- fade only the opening instance
if not stopped then return nil, err end
-- Keep second if you want to manage it later.
```

A play token belongs to the requesting mod owner and generation. A foreign
owner or one recreated with the same ID cannot stop it. Stop requests a fade
of 0–60,000 ms and retires the script token on acceptance; it does not wait for
the fade to finish. Treat stale tokens as expired, especially after replacing
the map or leaving the session. Open and play again from the new map's own
handler instead of caching old tokens.

Naturally finished one-shots do not have to be manually stopped to reuse the
mod's 16 concurrent cue slots. At that quota a new play checks the caller's
own exact existing tokens. It reclaims only instances the existing adapter
reports as finished or already retired. Live or unavailable instances keep
their slots; a full live allocation still reports the usual limit, and no
checks are run on every frame. A past play token can therefore be stale after
another play reuses its slot. Reclaiming slots never calls StopWave, and it
does not change other mods, the music sequencer, stock sensor music, or global
engine playback limits.

## What to verify in Player once it is available

Use an approved copied companion bank with a cue long enough to overlap:
play it twice, record both tokens, fade the first, and confirm the second
continues (both retained channel playback state and audible output). Repeat
with a second approved mod to check foreign tokens. Play a short cue
sequentially more than 16 times, allowing each to finish without calling
`cue.state` or `cue.stop`. Leave/reenter the map and confirm old tokens fail
and fresh bank/cue tokens work. The offline fixture proves exact service
dispatch with distinct adapter handles, not that a particular stock engine
build will return distinct native handles for every cue or that the player
can hear the mix.
