# modifiers_fast

A faster `CModifier::operator+=` with the same result.

Replaces `operator+=` (and the `AddValue` loop it runs) with code that skips empty dense slots and uses an index for
sparse targets. It adds in the game's order, so the floating-point results are bit for bit the same. A start-up
self-test compares it with the game's own function on generated modifiers.

- Results: identical to vanilla. Default on; on in multiplayer.
- Idea from EU4Perf (neonbones52) and EU4 Performance Accelerator (nsYW); written for the Linux build.
