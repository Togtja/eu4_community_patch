# sharp_pictures

Clean pictures when the game's GUI scale (video settings) is above 1: icons, frames, flags and buttons.

The game draws most of them by taking the nearest pixel, so at 1.3 or 1.6 some rows and columns come out twice as wide as
others, and edges look jagged. This patch has the interface's shaders sample smoothly and then sharpen. It also removes
the pale lines the game's scale puts around some pictures, such as the Holy Roman Empire's reforms.

- It rewrites the text of the shaders (`gfx/FX/*.shader`, [Shaders.h](../../core/Shaders.h)) that the interface files name,
  whether the game's or a mod's, and mounts the result in front. So it works for all pictures, those of mods too.
- The shaders do not count for the checksum.
- Cost on an integrated Radeon at 3200x1800, without a frame limit: about 1% of the frames in the main menu, 5% with two
  large windows open.
- Text has its own patch, `sharp_text`; the shader for the words on buttons stays as it is. The map is drawn as before.
- The result is kept in `<data folder>/sharp_pictures`, and made again when a shader changes.
- Results: interface only. Default on; on in multiplayer. Acts at the start of the game.
