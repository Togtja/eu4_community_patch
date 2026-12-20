# save_numbers

Numbers in binary saves written without the text round trip.

In a binary save each number goes through `CToken(int|unsigned|CFixedPoint)` (sprintf), then `CWriter::Write` (atoi,
`StringToFixedPoint`). The hooks keep the value with the token and write the same 6 bytes directly; tokens written to
text files keep the game's path. `verify = 1` compares each number with the game's result.

On Windows the int constructors are inlined at each call, so the hooks take `CWriter::Write(CFixedPoint)` and the
`CArray<short>` list writer as a whole instead, next to the fixed-point constructor and `CWriter::Write(CToken)`. In a
text save those two skip printf as well. Autosave under Wine (Ryzen 5800U): ironman ~504 -> 309 ms, normal ~540 -> 423
ms.

- Results: identical save bytes. Default on; on in multiplayer.
- Idea from EU4Perf (neonbones52); on Linux it hooks the token constructors. EU4Perf patches the same two Windows callers.
