# menu_intro

The main menu's intro shortened or skipped.

Scales `NDefines::NFrontend::TIME_FROZEN`, `GUI_START_MOVE_TIME` and `FADE_IN_DONE_TIME` in memory after each
`NDefines::LoadDefines`. The default scale is 0, no intro; the fade stays at 1 ms because it is a divisor. Only the
main menu reads these; `defines.lua` and the checksum are untouched.

- Results: identical gameplay. Default on.
