# choose_font

A row "Font" in the game's own accessibility settings: the typeface of the interface's text. The default, Noto Serif, has
small letters a fifth taller than the game's Garamond at the same width. The others are Noto Sans, Fira Sans
([fonts](../../../fonts/README.md)) and the game's own. At every GUI scale, 1 included; Apply changes it at once.

- Uses [sharp_text](../sharp_text/README.md), which it turns on, to replace the fonts as the game loads them,
  and to load them again after Apply (`SwitchTypeface`).
- Same text width on average, same baseline, colour and shadow, so windows keep their layout (`RedrawFont` in
  `src/core/FontSheet.cpp`).
- Fonts of a mod with another typeface or alphabet stay as they are (then there is no row). So do the names on the map.
- The row is added to whichever `interface/settings.gui` the game reads, a mod's too.
- Off: no row, and the game's own typeface.
- Results: interface only. Default on; on in multiplayer.
