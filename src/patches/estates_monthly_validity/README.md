# estates_monthly_validity

Estates are added or removed on the country's own day of the month only.

On other days, `CEstateType::IsValidForCountry` called from the daily `CCountry::UpdateEstates` answers "valid when
the country already has it", so the add/remove step does nothing. Other callers (reforms, tag changes) still re-check
at once.

- Results: an estate can appear or go away up to a month later.
- Gameplay patch: off by default; in multiplayer only with `multiplayer = 1`.
- From EU4Perf (neonbones52).
