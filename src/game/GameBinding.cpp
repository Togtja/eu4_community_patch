#include "game/GameBinding.h"

#include <iterator>

namespace eu4cp {
namespace {

struct FnInfo {
    const char* id;
    const char* signature;
};

constexpr FnInfo kFunctions[] = {
#define EU4CP_GAME_FN(id, signature) {#id, signature},
#include "game/GameFunctions.inc"
#undef EU4CP_GAME_FN
};
static_assert(std::size(kFunctions) == size_t(GameFn::Count));

struct VarInfo {
    const char* id;
    size_t size;
    const char* declaration;
};

constexpr VarInfo kVariables[] = {
#define EU4CP_GAME_VAR(id, size, declaration) {#id, size, declaration},
#include "game/GameVariables.inc"
#undef EU4CP_GAME_VAR
};
static_assert(std::size(kVariables) == size_t(GameVar::Count));

constexpr const char* kFields[] = {
#define EU4CP_GAME_FIELD(id, description) #id,
#include "game/GameFields.inc"
#undef EU4CP_GAME_FIELD
};
static_assert(std::size(kFields) == size_t(GameField::Count));

} // namespace

const char* GameFieldId(GameField field) {
    return kFields[size_t(field)];
}
const char* GameFnId(GameFn fn) {
    return kFunctions[size_t(fn)].id;
}
const char* GameFnSignature(GameFn fn) {
    return kFunctions[size_t(fn)].signature;
}
const char* GameVarId(GameVar var) {
    return kVariables[size_t(var)].id;
}
const char* GameVarDeclaration(GameVar var) {
    return kVariables[size_t(var)].declaration;
}
size_t GameVarSize(GameVar var) {
    return kVariables[size_t(var)].size;
}

} // namespace eu4cp
