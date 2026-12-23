# Pictures

The icon in the main menu that shows the patch is running: `eu4cp_menu_icon.svg`, and `eu4cp_update_icon.svg` when a newer
version is out. The build puts them into the library, which draws them for the game at start (`src/core/Svg.h`), so changing
a file and building again is all it takes. Keep them square, with text turned into paths. The current ones are placeholders.

`eu4cp_workshop.svg` is the companion mod's picture on the Workshop; `tools/release/package_mod.sh` makes it a PNG. Its letters
are outlines of the font [Cinzel](https://github.com/NDISCOVER/Cinzel) (SIL Open Font License).
