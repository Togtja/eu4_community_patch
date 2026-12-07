// Game globals the patches read or write, by a platform-neutral id.
// EU4CP_GAME_VAR(id, size in bytes, readable declaration)
// The size is checked against the platform's symbol or signature, so a wrong match is refused.

EU4CP_GAME_VAR(gGameSpeedRenderInterval, 20, "float gGameSpeedRenderInterval[5] (seconds between frames in a tick, by speed)")
