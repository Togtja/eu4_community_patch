# speed5_frame_interval

Fewer frames drawn during a game day at speed 5.

At speed 5, `CGameState::RenderFrameIfNeeded` draws an extra frame every `gGameSpeedRenderInterval[4]` (0.05 s)
inside a long tick. The patch writes that table entry once at load (default 0.25 s); speeds 1-4 are untouched.
`input_draw = 1` also hooks `RenderFrameIfNeeded` to draw at once when a key, click or wheel event is queued
(`SDL_PeepEvents`, at most one such frame every 10 ms).

- Results: identical to vanilla (drawing cadence only). Default on; on in multiplayer.
- From EU4Perf (neonbones52); the input idea is from Bellows' `frame_pacing`.
