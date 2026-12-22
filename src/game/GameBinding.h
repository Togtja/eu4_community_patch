#pragma once
// The game's addresses, as the patches see them. Filled per platform by ResolveBinding(); patches never look up
// symbols or signatures themselves.

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace eu4cp {

enum class GameFn : uint16_t {
#define EU4CP_GAME_FN(id, signature) id,
#include "game/GameFunctions.inc"
#undef EU4CP_GAME_FN
    Count
};

enum class GameVar : uint16_t {
#define EU4CP_GAME_VAR(id, size, declaration) id,
#include "game/GameVariables.inc"
#undef EU4CP_GAME_VAR
    Count
};

enum class GameField : uint16_t {
#define EU4CP_GAME_FIELD(id, description) id,
#include "game/GameFields.inc"
#undef EU4CP_GAME_FIELD
    Count
};

const char* GameFnId(GameFn fn);
const char* GameFnSignature(GameFn fn);
const char* GameVarId(GameVar var);
const char* GameVarDeclaration(GameVar var);
size_t GameVarSize(GameVar var);
const char* GameFieldId(GameField field);

struct GameBinding {
    std::array<void*, size_t(GameFn::Count)> functions{};
    std::array<void*, size_t(GameVar::Count)> variables{};
    std::array<int32_t, size_t(GameField::Count)> fields = [] {
        std::array<int32_t, size_t(GameField::Count)> a{};
        a.fill(-1);
        return a;
    }();

    void* Get(GameFn fn) const { return functions[size_t(fn)]; }
    bool Has(GameFn fn) const { return Get(fn) != nullptr; }
    void* Get(GameVar var) const { return variables[size_t(var)]; }
    bool Has(GameVar var) const { return Get(var) != nullptr; }
    template<class T>
    T* As(GameVar var) const {
        return static_cast<T*>(Get(var));
    }
    int32_t Offset(GameField field) const { return fields[size_t(field)]; }
    bool Has(GameField field) const { return Offset(field) >= 0; }
};

// Implemented by the platform layer. Fills what it can and logs each id it cannot resolve; returns the number of
// resolved functions and variables.
// store: the known build's (KnownBuilds.inc); the Windows binding takes the Steam build's own rows for "steam".
size_t ResolveBinding(GameBinding& binding, std::string_view store);

} // namespace eu4cp
