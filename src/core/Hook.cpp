#include "core/Hook.h"

#include <Zydis/Zydis.h>

#include <cstdint>
#include <limits>
#include <ranges>
#include <safetyhook.hpp>

#include "core/Log.h"

namespace eu4cp {

namespace {
using safetyhook::InlineHook;

constexpr size_t kJumpSize = 5; // what a detour overwrites: jmp rel32

const char* Describe(const InlineHook::Error& error) {
    using Error = InlineHook::Error;
    switch (error.type) {
        case Error::BAD_ALLOCATION: return "no memory near the function";
        case Error::FAILED_TO_DECODE_INSTRUCTION: return "an instruction could not be decoded";
        case Error::SHORT_JUMP_IN_TRAMPOLINE: return "a short jump at the start";
        case Error::IP_RELATIVE_INSTRUCTION_OUT_OF_RANGE: return "what an instruction refers to is out of range";
        case Error::UNSUPPORTED_INSTRUCTION_IN_TRAMPOLINE: return "an instruction that cannot be moved";
        case Error::FAILED_TO_UNPROTECT: return "the code could not be made writable";
        case Error::NOT_ENOUGH_SPACE: return "not enough space";
    }
    return "unknown error";
}

// Whether the function ends before the jump does, so that the jump would overwrite what comes after it. Padding may be
// overwritten. SafetyHook does not check this.
bool TooShort(const uint8_t* code) {
    ZydisDecoder decoder;
    ZydisDecoderInit(&decoder, ZYDIS_MACHINE_MODE_LONG_64, ZYDIS_STACK_WIDTH_64);
    bool ended = false;
    for (size_t at = 0; at < kJumpSize;) {
        if (ended) {
            if (code[at] != 0x90 && code[at] != 0xCC)
                return true;
            ++at;
            continue;
        }
        ZydisDecodedInstruction instruction;
        if (!ZYAN_SUCCESS(
                ZydisDecoderDecodeInstruction(&decoder, nullptr, code + at, ZYDIS_MAX_INSTRUCTION_LENGTH, &instruction)))
            return false; // SafetyHook reports it
        ended = instruction.meta.category == ZYDIS_CATEGORY_RET || instruction.meta.category == ZYDIS_CATEGORY_UNCOND_BR;
        at += instruction.length;
    }
    return false;
}

// Without memory within reach of a 5 byte jump SafetyHook uses one of 14 bytes, which TooShort does not cover.
bool WithinJump(const void* from, const void* to) {
    const auto distance = reinterpret_cast<intptr_t>(to) - reinterpret_cast<intptr_t>(from);
    return distance > std::numeric_limits<int32_t>::min() && distance < std::numeric_limits<int32_t>::max();
}
} // namespace

struct HookSet::Hooks {
    std::vector<InlineHook> list;
};

HookSet::HookSet() : hooks_(std::make_unique<Hooks>()) {}

HookSet::~HookSet() {
    // Installed hooks stay for the life of the process; only unused ones are released.
    if (installed_)
        (void)hooks_.release(); // NOLINT(bugprone-unused-return-value)
}

bool HookSet::AddRaw(void* target, void* detour, void** original, const char* name) {
    if (!ok_)
        return false;
    ok_ = false;
    if (!target) {
        log::Error("hook {}: target address missing", name);
        return false;
    }
    if (TooShort(static_cast<const uint8_t*>(target))) {
        log::Error("hook {} at {}: the function is too short", name, target);
        return false;
    }
    auto hook = InlineHook::create(target, detour, InlineHook::StartDisabled);
    if (!hook) {
        log::Error("hook {} at {}: {}", name, target, Describe(hook.error()));
        return false;
    }
    if (!WithinJump(target, hook->original<void*>())) {
        log::Error("hook {} at {}: no memory near the function", name, target);
        return false;
    }
    *original = hook->original<void*>();
    hooks_->list.push_back(std::move(*hook));
    names_.emplace_back(name);
    ok_ = true;
    return true;
}

bool HookSet::Install() {
    if (!ok_ || installed_)
        return false;
    for (size_t i = 0; i < hooks_->list.size(); ++i) {
        const auto enabled = hooks_->list[i].enable();
        if (enabled)
            continue;
        log::Error("hook {}: {}", names_[i], Describe(enabled.error()));
        for (InlineHook& hook : hooks_->list | std::views::take(i) | std::views::reverse)
            if (const auto disabled = hook.disable(); !disabled) {
                log::Error("hook: one stays on: {}", Describe(disabled.error()));
                installed_ = true; // it still needs what the destructor would free
            }
        ok_ = false;
        return false;
    }
    installed_ = !hooks_->list.empty(); // a patch that only writes data has nothing to install
    return true;
}

} // namespace eu4cp
