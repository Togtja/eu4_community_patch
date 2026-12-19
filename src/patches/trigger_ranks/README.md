# trigger_ranks

`CTriggerDataBase::OptimizeTriggers` without copying every trigger tree.

`CTriggerOptimizer::GetProfileGuidedRank` copies a trigger's whole subtree to look it up in the profile. What it can
find differs by build, because `STriggerNode`'s `==` comes from the standard library's `unordered_set ==`:

- Linux (libstdc++): children are compared as `unique_ptr`s, so only childless triggers ever match. The hook answers
  from an index of the profile's childless keys.
- Windows (MSVC): children are compared deeply. The hook numbers each distinct tree (token plus its children's
  numbers, as EU4Perf does) and looks the number up. `OptimizeTriggers` is inlined into `InitGame` there, so the
  per-call tables live for `InitGame`.

A start-up self-test checks it against the game's lookup; `verify = 1` compares every real lookup.

- Results: identical. Default on; on in multiplayer.
- From EU4Perf's `startup_triggers` (neonbones52): the Windows numbering; the Linux index after the Linux analysis.
