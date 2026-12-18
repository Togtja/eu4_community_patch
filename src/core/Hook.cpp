#include "core/Hook.h"

#include <funchook.h>

#include "core/Log.h"

namespace eu4cp {

HookSet::HookSet() : handle_(funchook_create()) {
    if (!handle_) {
        ok_ = false;
        log::Error("hook: funchook_create failed");
    }
}

HookSet::~HookSet() {
    // Installed hooks stay for the life of the process; only an unused handle is released.
    if (handle_ && !installed_)
        funchook_destroy(handle_);
}

bool HookSet::AddRaw(void* target, void* detour, void** original, const char* name) {
    if (!ok_)
        return false;
    if (!target) {
        log::Error("hook {}: target address missing", name);
        ok_ = false;
        return false;
    }
    void* fn = target;
    if (const int rv = funchook_prepare(handle_, &fn, detour); rv != FUNCHOOK_ERROR_SUCCESS) {
        log::Error("hook {} at {}: {}", name, target, funchook_error_message(handle_));
        ok_ = false;
        return false;
    }
    *original = fn;
    names_.emplace_back(name);
    return true;
}

bool HookSet::Install() {
    if (!ok_ || installed_)
        return false;
    if (names_.empty())
        return true; // a patch that only writes data has nothing to install
    if (const int rv = funchook_install(handle_, 0); rv != FUNCHOOK_ERROR_SUCCESS) {
        log::Error("hook install: {}", funchook_error_message(handle_));
        ok_ = false;
        return false;
    }
    installed_ = true;
    return true;
}

} // namespace eu4cp
