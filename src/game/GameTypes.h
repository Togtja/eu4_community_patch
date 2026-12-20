#pragma once
// The game's own C++ types, laid out as the game's C++ library lays them out: libstdc++ on Linux (the same as the
// patch's own), MSVC on Windows (the patch is built with MinGW, whose std::string and std::function differ). For
// patches that pass strings and callbacks to game functions or take strings from them.

#include <cstddef>
#include <cstring>
#include <functional>
#include <string>

#include "game/GameBinding.h"

namespace eu4cp::game {

// The game's heap, for what the game frees or what the patch frees for it. Windows needs Game_OperatorNewArray and
// Game_OperatorDeleteSized (false when they are missing); Linux uses malloc and free, as the game's operator new and
// delete do.
bool BindHeap(const GameBinding& game);
void* Allocate(size_t size); // zero-filled
void Deallocate(void* block, size_t size);

#ifdef _WIN32
// CString is an MSVC std::string: a 16-byte buffer or a pointer, then size and capacity (15: the buffer). A string
// the game made is freed as MSVC frees it: operator delete(block, capacity + 1), where a block of 4 KB or more starts
// at the address stored just before the text and is 0x27 bytes longer (its alignment).
struct GameString {
    union {
        char inline_[16];
        char* ptr;
    };
    size_t size;
    size_t capacity;
    const char* Data() const { return capacity > 15 ? ptr : inline_; }
    std::string Text() const { return std::string(Data(), size); }
    void Free();
    // Takes the other's text (an MSVC string holds no pointer to itself, so its bytes move as they are).
    void MoveFrom(GameString& other);
    // Replaces the text, in the game's heap as MSVC allocates it (what Free gives back).
    void Assign(const std::string& text);
};
static_assert(sizeof(GameString) == 0x20);

// A CString for a game function that only reads it (a name): points at the text of a std::string that outlives the
// call, or holds a short one in its buffer.
struct GameName : GameString {
    explicit GameName(const std::string& text);
};

// MSVC's std::function<void()>: 64 bytes, the implementation object (a _Func_base: _Copy, _Move, _Do_call,
// _Target_type, _Delete_this, _Get) in its storage, a pointer to it in the last 8 bytes. A game function that keeps a
// callback copies it with _Copy into its own storage and destroys its copy with _Delete_this(false).
struct CallbackImpl {
    const void* const* vtable;
    void (*fn)();
};
extern const void* const kCallbackVtable[6];
struct GameCallback {
    union {
        CallbackImpl local;
        void* storage[7];
    };
    const CallbackImpl* impl;
    explicit GameCallback(void (*fn)()) : local{kCallbackVtable, fn}, impl(&local) {}
};
static_assert(sizeof(GameCallback) == 0x40);
#else
// CString is a libstdc++ std::string (pointer, size, then the inline buffer).
struct GameString {
    char* data;
    size_t size;
    char inline_[16];
    const char* Data() const { return data; }
    std::string Text() const { return std::string(data, size); }
    void Free();
    void MoveFrom(GameString& other);
    void Assign(const std::string& text); // malloc'd, as the game's own strings
};
using GameName     = std::string; // the game's own type here
using GameCallback = std::function<void()>;
#endif

} // namespace eu4cp::game
