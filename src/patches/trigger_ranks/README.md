# trigger_ranks

`CTriggerDataBase::OptimizeTriggers` without copying every trigger tree.

`CTriggerOptimizer::GetProfileGuidedRank` copies a trigger's whole subtree to look it up in the profile, but on this
build only childless triggers can ever match. The hook answers from an index of the profile's childless keys instead.
A start-up self-test checks it against the game's lookup.

- Results: identical. Default on; on in multiplayer.
- Idea from EU4Perf's `startup_triggers` (neonbones52); a smaller implementation after the Linux analysis.
