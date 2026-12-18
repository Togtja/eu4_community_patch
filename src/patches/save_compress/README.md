# save_compress

A save's large zip entries compressed on several threads.

Hooks `CZipArchive::WriteDeflateCompressed`. Entries over 1 MB are split into 1 MB pieces, deflated in parallel with
the game's zlib (level 3) and joined into one raw deflate stream; the CRC-32s are combined. The save's checksum is
computed before compression, so it is unaffected. `verify = 1` lets the game write the save and checks that the
patch's output inflates to the same bytes.

- Results: same save content; the compressed bytes differ from vanilla's, and the saves load in unpatched games.
  Default on; on in multiplayer.
- Idea from EU4 Performance Accelerator (nsYW) and EU4Perf (neonbones52).
