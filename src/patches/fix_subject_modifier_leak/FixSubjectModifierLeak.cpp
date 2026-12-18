// fix_subject_modifier_leak: frees the modifier each subject gives its overlord, which the game never frees.
//
// Each recalculation of a country's modifiers (CCountryModifiers::Calculate, every day for some countries) rebuilds the
// object in place: destructor, then constructor. For each subject, CalcModifiersFromSubjects allocates a new
// CStaticModifier (operator new(0x170)), adds it to the country's total modifier (+8, operator+=, which keeps its address
// in _Added) and keeps it in the std::vector<CStaticModifier*> at +0x6110. The destructor frees that vector's storage but
// not the modifiers in it, so every recalculation of an overlord loses one modifier per subject: about 2 MB per game
// year without mods (Hamweard's heap tracer, Windows; the same code on Linux).
//
// The patch deletes them at the start of the destructor, through their deleting destructor (vtable slot 1, as the game
// deletes a modifier). Nothing else points to them: the vector is only written by CalcModifiersFromSubjects, the
// constructor, the destructor and CCountryModifiers::operator= (whose one caller, CCountry::ClearCachedData, assigns a
// freshly built, empty set); the only other pointer is the total modifier's _Added list, which this destructor ends
// too, and copies of a CModifier start with an empty _Added (CModifier(const CModifier&) = default construction +
// operator=, which does not copy it). An element whose vtable is not CStaticModifier's is left alone.
//
// Not covered: the operator= path (Hamweard frees those too, about 40 a campaign). There the destination's total
// modifier keeps its old _Added list, which CModifier::operator= does not touch, so deleting them would leave it pointing
// at freed memory.
//
// Memory only: the game computes exactly what it did, so this is not a gameplay change.

#include <atomic>
#include <cstdint>

#include "core/Log.h"
#include "patches/Patches.h"

namespace eu4cp::fix_subject_modifier_leak {
namespace {

using DestructorFn                 = void (*)(void* modifiers);
DestructorFn g_destructor          = nullptr;
int32_t g_vectorOffset             = 0;
const void* g_staticModifierVtable = nullptr; // vtable for CStaticModifier + 0x10 (the object's vtable pointer)
std::atomic<uint64_t> g_freed{0};
std::atomic<uint64_t> g_skipped{0};

void DestructorDetour(void* modifiers) {
    auto* base     = static_cast<char*>(modifiers);
    void** begin   = *reinterpret_cast<void***>(base + g_vectorOffset);
    void** end     = *reinterpret_cast<void***>(base + g_vectorOffset + 8);
    uint64_t freed = 0, skipped = 0;
    for (void** p = begin; p && p != end; ++p) {
        void* modifier = *p;
        if (!modifier)
            continue;
        if (*static_cast<const void* const*>(modifier) != g_staticModifierVtable) {
            ++skipped;
            continue;
        }
        *p             = nullptr;
        using DeleteFn = void (*)(void*);
        (*static_cast<DeleteFn* const*>(modifier))[1](modifier); // ~CStaticModifier() [deleting]
        ++freed;
    }
    if (freed)
        g_freed.fetch_add(freed, std::memory_order_relaxed);
    if (skipped)
        g_skipped.fetch_add(skipped, std::memory_order_relaxed);
    g_destructor(modifiers);
}

} // namespace

bool Install(PatchContext& ctx) {
    const auto& g          = ctx.game;
    g_vectorOffset         = g.Offset(GameField::CCountryModifiers_SubjectModifiers);
    g_staticModifierVtable = static_cast<const char*>(g.Get(GameVar::CStaticModifier_vtable)) + 0x10;
    ctx.hooks.Add(g.Get(GameFn::CCountryModifiers_Destructor),
                  &DestructorDetour,
                  &g_destructor,
                  "CCountryModifiers::~CCountryModifiers");
    return ctx.hooks.Ok();
}

void Report() {
    log::Info("fix_subject_modifier_leak: {} subject modifiers freed so far ({} with an unexpected type left alone)",
              g_freed.load(),
              g_skipped.load());
}

} // namespace eu4cp::fix_subject_modifier_leak
