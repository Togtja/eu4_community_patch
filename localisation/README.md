# Translating the settings window

The patch's in-game settings window (Settings → Game → **Community Patch**) takes all of its text
from the files in this folder, in the game's own localisation format.

To add a language:

1. Copy `eu4cp_l_english.yml` to `eu4cp_l_<language>.yml`, using the game's language name:
   `french`, `german` or `spanish` (the languages EU4 ships), or the one a language mod uses
   (for example `polish` or `russian`).
2. Change the first line `l_english:` to `l_<language>:`.
3. Translate only the text between the quotes. Keep the keys on the left (`EU4CP_NAME_measure:0`)
   and the codes inside the text: `\n` (new line), `§Y ... §!` (yellow), `§G` (green), `§R` (red).
4. Keep the file UTF-8 **with** a byte-order mark (the game needs it; copying the English file
   keeps it).
5. Build (`cmake --build build`): the files are copied next to the library and the patch installs
   them at the next start. `eu4cp_tests` checks that every language has the same keys as English.

A key missing from a language shows as the key itself in the game, so a partial translation still
works; the test lists what is missing.

To try a translation without building, put the file in
`~/.local/share/Paradox Interactive/Europa Universalis IV/eu4cp/ui/localisation/` and start the game
(files the patch ships are rewritten at every start; other files there are left alone).
