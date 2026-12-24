# Fonts

Built into the library for [choose_font](../src/patches/choose_font/README.md), a medium and a bold weight each, with only
the letters the game's text can have (Windows-1252). All under the SIL Open Font License 1.1.

| Files | Font | Cut |
|---|---|---|
| `NotoSerifCondensed-*` | Noto Serif 2.015, <https://github.com/notofonts/latin-greek-cyrillic> | wdth 66, wght 500 and 680 |
| `NotoSansCondensed-*` | Noto Sans 2.015, <https://github.com/notofonts/latin-greek-cyrillic> | wdth 75, wght 500 and 680 |
| `FiraSansCondensed-*` | Fira Sans Condensed 4.203, <https://github.com/google/fonts/tree/main/ofl/firasanscondensed> | Medium, SemiBold |

Made with [fonttools](https://github.com/fonttools/fonttools) from the variable fonts, Fira Sans from its static ones:

```
fonttools varLib.instancer NotoSerif.ttf wdth=66 wght=500 -o medium.ttf
pyftsubset medium.ttf --unicodes=<Windows-1252> --layout-features=kern --no-hinting --notdef-outline \
  --name-IDs=0,1,2,4,5,6,13,14 --output-file=NotoSerifCondensed-Medium.ttf
```

One more font: its files here and in `CMakeLists.txt`, a line in `kTypefaces` (`src/core/FontSheet.cpp`), and its licence
in `THIRD_PARTY_NOTICES.txt`.
