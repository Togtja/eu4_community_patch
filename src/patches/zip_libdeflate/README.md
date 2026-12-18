# zip_libdeflate

Zip entries (DLC music, assets) inflated by libdeflate in one go.

Hooks PhysFS's `ZIP_read`. On the first read of a deflated entry from its start, it reads all the compressed bytes and
inflates them with libdeflate, straight into the caller's buffer or into a shadow copy the next reads are served from.
Any failure hands the read back to the game. A start-up self-test reads files both ways and compares them.

- Results: identical (same bytes). Default on; on in multiplayer.
- Ported from EU4Perf's `startup_zip` (neonbones52).
