# menu_no_restart

"Exit to main menu" without restarting the process.

Makes `CApplication::CanRestart` return false (one byte, checked before it is written), so the game takes its own
in-process path. Then it fixes what that path gets wrong: a dangling game state pointer, leftover commands, and state
the reset keeps (console and tutorial switches, AI strength caches, the null ruler, heir and consort that effects on a
country without one write into, the last campaign's achievements, the ironman cloud save flag, and the Continue save,
which is worked out again as at start-up). Console commands that leave changes behind lock multiplayer until a
restart; the Multiplayer button says why and offers one. `ConsoleCommands.inc` lists how each command is handled.

- Results: a continued game matches a fresh start (`tools/test/menu_roundtrip.sh`). Default off.
- Turns on `fix_reset_leaks`, whatever its setting: each exit would otherwise keep about 18 MB.
- Windows: that build has no in-process path (compiled out), so the patch hooks `CApplication::Restart` at the exit and
  runs the Linux path's steps itself (inlined ones written out), and `CGameSetup::Back` takes its restart flags back.
  Multiplayer keeps the restart.
- Findings from Hamweard and EU4 Menu Patch.
