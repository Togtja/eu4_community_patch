#pragma once
// Function detours (SafetyHook; works on Linux and Windows x86-64).
// One HookSet per patch: its hooks are installed together or not at all, so a patch never runs half-installed.

#include <memory>
#include <string>
#include <vector>

namespace eu4cp {

class HookSet {
public:
    HookSet();
    ~HookSet();
    HookSet(const HookSet&)            = delete;
    HookSet& operator=(const HookSet&) = delete;

    // Prepares a detour of `target`. On success `*original` receives a callable trampoline to the original code.
    // Errors are logged; the first error makes Install() refuse.
    template<class Fn>
    bool Add(void* target, Fn detour, Fn* original, const char* name) {
        return AddRaw(target, reinterpret_cast<void*>(detour), reinterpret_cast<void**>(original), name);
    }
    bool AddRaw(void* target, void* detour, void** original, const char* name);

    // Switches the detours on; if one fails, those before it are switched off again.
    bool Install();
    bool Ok() const { return ok_; }
    size_t Count() const { return names_.size(); }

private:
    struct Hooks; // SafetyHook's, known to Hook.cpp only
    std::unique_ptr<Hooks> hooks_;
    bool ok_        = true;
    bool installed_ = false;
    std::vector<std::string> names_;
};

} // namespace eu4cp
