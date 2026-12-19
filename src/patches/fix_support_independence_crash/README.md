# fix_support_independence_crash

Fixes a use-after-free when a subject's overlord is annexed.

`CDependency::OnDisable` walks the subject's list of independence supporters while `RefreshKnowledge(subject)` frees
and rebuilds that list. The hook holds back that refresh inside the loop (recognised by return address) and runs it
once when `OnDisable` returns. Reproduced and tested with the `support_annex` autotest scenario.

- Results: the crash is fixed, and the loop no longer skips or repeats supporters.
- On by default in single player; in multiplayer only with `multiplayer = 1`, so every player runs it.
- Windows: `CCountry::UpdateCasusBellis` is inlined there, so the fix calls what it forwards to (`CCountryCasusBellis::UpdateCasusBellis` on the country's `+0x23c8`).
