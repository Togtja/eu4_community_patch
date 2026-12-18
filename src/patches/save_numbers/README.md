# save_numbers

Numbers in binary saves written without the text round trip.

In a binary save each number goes through `CToken(int|unsigned|CFixedPoint)` (sprintf), then `CWriter::Write` (atoi,
`StringToFixedPoint`). The hooks keep the value with the token and write the same 6 bytes directly; tokens written to
text files keep the game's path. `verify = 1` compares each number with the game's result.

- Results: identical save bytes. Default on; on in multiplayer.
- Idea from EU4Perf (neonbones52); on Linux it hooks the token constructors.
