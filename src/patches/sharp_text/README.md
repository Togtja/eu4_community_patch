# sharp_text

Sharp text when the game's GUI scale (video settings) is 1.1 or more. The unpatched game stretches its text, which
makes it soft.

For each font the game loads, its own or a mod's, the patch writes a copy with letters 2 to 4 times as large (the scale
rounded up) into `<data folder>/fonts`, and has the game load that one. The game's fonts have two unused members for this:
the path of a scaled version, and a factor on all its sizes. So text keeps its size and place.
Text on buttons is drawn into a texture first; that texture is made larger by the same factor.

- At a scale like 1.6 the game's text shader would leave out whole columns of these letters: the patch has it sample
  smoothly.
- The larger letters are made from the font's own (`src/core/FontSheet.cpp`), so they are sharper, not more detailed.
  With [choose_font](../choose_font/README.md) they are drawn in another typeface instead, also without a GUI scale.
- Fonts taller than 60 pixels (names on the map) stay as they are.
- Results: interface only. Default on; on in multiplayer.
