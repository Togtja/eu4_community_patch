# fix_subject_modifier_leak

Frees the per-subject modifiers an overlord's modifier recalculation leaks.

`CalcModifiersFromSubjects` allocates a `CStaticModifier` per subject and keeps it in a vector whose destructor frees
the storage but not the elements. The hook deletes them at the start of `~CCountryModifiers`.

- Results: memory only (about 2 MB per game year). Default on; on in multiplayer.
- Found by Hamweard.
