# borderless_fullscreen

Makes the borderless window (`borderless=yes`) a fullscreen window, so the desktop's taskbar or panel is not drawn
over it.

Hooks SDL's `SDL_CreateWindow_REAL` and adds `SDL_WINDOW_FULLSCREEN_DESKTOP` to a borderless window that is not
fullscreen. The video mode stays the desktop's, as with borderless; the game uses this mode itself in its fullscreen
toggle. It also sets SDL's `SDL_VIDEO_MINIMIZE_ON_FOCUS_LOSS` hint to 0, so the window does not minimise when
another window or screen takes the focus (alt-tab), as a borderless window did not.

- Linux only: Windows already treats a borderless window the size of the screen as fullscreen, so the patch is not
  built into the Windows patch list.
- Results: window only. Default on; on in multiplayer.
