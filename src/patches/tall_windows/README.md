# tall_windows

Windows with lists use the height of a screen larger than 1080p, so they show more at once. At 2560x1440 the peace window
lists 16 provinces instead of 5, and the Holy Roman Empire's shows all of its princes and free cities.

- Windows set up by hand: peace offer, war overview, load game, save game, estate privileges, reorganise units, ledger,
  trade node, army and fleet, country history.
- Any other window grows by itself if it has a place of its own on the screen, a list across a good part of it and an even
  background behind that: the Holy Roman Empire, the build menu, province search, ironman saves, parliament. Nothing in the
  code names these, so it works with a mod's layout of them, and with a mod's own windows. It never gets more than twice as
  high, and leaves room for the bars at the top and bottom of the screen.
- Left alone: events, and windows whose few entries fit already (`kLeave`); the message settings, because the menu's
  ornaments show through their picture. The tabs of the country window use the height without this patch.

- Before the game reads its interface files, the patch makes these windows taller in a copy
  ([GuiLayout.h](../../core/GuiLayout.h)) and mounts that in front of the game's and the mods' files: the list grows, what
  is below it moves down, and the background picture gets more of its own rows.
- It starts from the file the game would have read, so a mod's own version of a window grows too. A window whose
  background has no even part to repeat stays as it is; the log says which.
- The copy is kept in `<data folder>/tall_windows`, and made again when a file, the resolution or the scale changes.
- Which windows are worth it comes from [Proper 2K UI](https://steamcommunity.com/sharedfiles/filedetails/?id=3290499798).
- Results: interface only. Default on; on in multiplayer. Acts at the start of the game.
