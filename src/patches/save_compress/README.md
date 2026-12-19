# save_compress

A save's large zip entries compressed on several threads.

Hooks `CZipArchive::WriteDeflateCompressed`. Entries over 1 MB are split into 1 MB pieces, deflated in parallel with
the game's zlib (level 3) and joined into one raw deflate stream; the CRC-32s are combined. The save's checksum is
computed before compression, so it is unaffected. `verify = 1` lets the game write the save and checks that the
patch's output inflates to the same bytes.

On Windows the game has no `deflateSetDictionary` (the linker dropped it), so the pieces are not primed with the
32 KB before them: still one valid stream, about 0.9% larger. One of the four `AddFile` calls is inlined into the save
task there, so its direct `WriteDeflateCompressed` call counts as a save part too.

- Results: same save content; the compressed bytes differ from vanilla's, and the saves load in unpatched games.
  Default on; on in multiplayer.
- Idea from EU4 Performance Accelerator (nsYW) and EU4Perf (neonbones52).
