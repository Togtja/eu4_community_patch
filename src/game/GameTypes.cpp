#include "game/GameTypes.h"

#include <cstdint>
#include <cstdlib>
#include <new>

namespace eu4cp::game {
namespace {

using NewFn       = void* (*)(size_t size);
using DeleteFn    = void (*)(void* block, size_t size);
NewFn g_new       = nullptr;
DeleteFn g_delete = nullptr;

} // namespace

bool BindHeap(const GameBinding& game) {
#ifdef _WIN32
    if (!game.Has(GameFn::Game_OperatorNewArray) || !game.Has(GameFn::Game_OperatorDeleteSized))
        return false;
    // operator new[] and operator delete(void*, size_t) both end in the game's malloc and free.
    g_new    = reinterpret_cast<NewFn>(game.Get(GameFn::Game_OperatorNewArray));
    g_delete = reinterpret_cast<DeleteFn>(game.Get(GameFn::Game_OperatorDeleteSized));
#else
    (void)game;
#endif
    return true;
}

void* Allocate(size_t size) {
#ifdef _WIN32
    void* block = g_new ? g_new(size) : nullptr;
    if (block)
        std::memset(block, 0, size);
    return block;
#else
    return std::calloc(1, size);
#endif
}

void Deallocate(void* block, size_t size) {
#ifdef _WIN32
    if (block && g_delete)
        g_delete(block, size);
#else
    (void)size;
    std::free(block);
#endif
}

#ifdef _WIN32
void GameString::Free() {
    if (capacity <= 15)
        return;
    size_t bytes = capacity + 1;
    void* block  = ptr;
    if (bytes >= 0x1000) {
        block = reinterpret_cast<void**>(ptr)[-1];
        bytes += 0x27;
    }
    Deallocate(block, bytes);
    capacity   = 15;
    size       = 0;
    inline_[0] = 0;
}

void GameString::MoveFrom(GameString& other) {
    Free();
    std::memcpy(static_cast<void*>(this), &other, sizeof(GameString));
    other.capacity   = 15;
    other.size       = 0;
    other.inline_[0] = 0;
}

void GameString::Assign(const std::string& text) {
    Free();
    size = text.size();
    if (size <= 15) {
        std::memcpy(inline_, text.c_str(), size + 1);
        capacity = 15;
        return;
    }
    // MSVC's _Allocate: a block of 4 KB or more is aligned to 32 bytes, its start kept just before the text.
    const size_t bytes = size + 1;
    char* text_        = nullptr;
    if (bytes >= 0x1000) {
        auto* block = static_cast<char*>(Allocate(bytes + 0x27));
        if (!block) {
            size = 0;
            return;
        }
        text_ = reinterpret_cast<char*>((reinterpret_cast<uintptr_t>(block) + 0x27) & ~uintptr_t(0x1f));
        reinterpret_cast<void**>(text_)[-1] = block;
    }
    else {
        text_ = static_cast<char*>(Allocate(bytes));
        if (!text_) {
            size = 0;
            return;
        }
    }
    std::memcpy(text_, text.c_str(), bytes);
    ptr      = text_;
    capacity = size;
}

GameName::GameName(const std::string& text) {
    size = text.size();
    if (size <= 15) {
        std::memcpy(inline_, text.c_str(), size + 1);
        capacity = 15;
    }
    else {
        ptr      = const_cast<char*>(text.c_str());
        capacity = size;
    }
}

namespace {
void* CallbackCopy(const CallbackImpl* self, void* where) {
    return new (where) CallbackImpl(*self);
}
void* CallbackMove(CallbackImpl* self, void* where) {
    return new (where) CallbackImpl(*self);
}
void CallbackCall(const CallbackImpl* self) {
    self->fn();
}
const void* CallbackType(const CallbackImpl*) { // the target's type_info: only std::function::target asks for it
    static const void* const none[4] = {};
    return none;
}
void CallbackDelete(CallbackImpl*, bool) {} // always in its owner's storage: nothing to free
const void* CallbackGet(const CallbackImpl* self) {
    return &self->fn;
}
} // namespace

const void* const kCallbackVtable[6] = {reinterpret_cast<const void*>(&CallbackCopy),
                                        reinterpret_cast<const void*>(&CallbackMove),
                                        reinterpret_cast<const void*>(&CallbackCall),
                                        reinterpret_cast<const void*>(&CallbackType),
                                        reinterpret_cast<const void*>(&CallbackDelete),
                                        reinterpret_cast<const void*>(&CallbackGet)};
#else
void GameString::Free() {
    if (data != inline_)
        std::free(data);
    data       = inline_;
    size       = 0;
    inline_[0] = 0;
}

void GameString::Assign(const std::string& text) {
    Free();
    size = text.size();
    if (size < sizeof(inline_)) {
        std::memcpy(inline_, text.c_str(), size + 1);
        return;
    }
    auto* heap = static_cast<char*>(std::malloc(size + 1));
    if (!heap) {
        size = 0;
        return;
    }
    std::memcpy(heap, text.c_str(), size + 1);
    data = heap;
    std::memcpy(inline_, &size, sizeof(size_t)); // the capacity
}

// Both are libstdc++ strings, allocated with malloc.
void GameString::MoveFrom(GameString& other) {
    Free();
    if (other.data == other.inline_) {
        std::memcpy(inline_, other.inline_, sizeof(inline_));
        data = inline_;
    }
    else {
        data = other.data;
        std::memcpy(inline_, other.inline_, sizeof(size_t)); // the capacity
    }
    size             = other.size;
    other.data       = other.inline_;
    other.size       = 0;
    other.inline_[0] = 0;
}
#endif

} // namespace eu4cp::game
