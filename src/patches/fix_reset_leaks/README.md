# fix_reset_leaks

Frees what the world reset (exit to menu, loading a save) leaves of the old campaign.

Hooks destructors and the reset path to delete objects the game forgets: idea group tables, estate values, battles,
history characters, rebel factions, leaders, AI army agents, texture click masks, trade node definitions,
centre-of-trade modifiers and text box pan gestures. Each fix was checked with heaptrack and
`tools/test/menu_roundtrip.sh`.

- Results: memory only (on the 1720 save, 10.8 MB to about 0.14 MB per exit). Default on; on in multiplayer. Always
  on while `menu_no_restart` is.
- Several follow Hamweard's findings on Windows.
- Windows: the same fixes; shared (merged) deleting destructors are checked by the entry's vtable, the reset's window is
  the old game state's deletion inside `ResetGame`, and old trade node definitions go at the next reset. Six exits in
  one process: about 2 MB per exit instead of 18 MB.
