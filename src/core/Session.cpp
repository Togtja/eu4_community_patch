#include "core/Session.h"

#include <algorithm>
#include <cstring>
#include <deque>
#include <mutex>
#include <utility>

#include "core/Log.h"
#include "core/SettingsCode.h"

namespace eu4cp::session {
namespace {

std::mutex g_lock;
std::deque<Gate>* g_gates = nullptr; // deque: gate addresses stay valid; allocated once, never freed
bool g_multiplayerMode    = false;
std::atomic<Kind> g_kind{Kind::None};
std::string* g_agreed             = nullptr; // the session's fingerprint, empty without one; allocated once, never freed
std::optional<Refusal>* g_refusal = nullptr; // allocated once, never freed

constexpr char kTag[] = "+eu4cp-";

} // namespace

bool GateOpen(Kind kind, bool single, bool agreed, bool handshakeOk) {
    switch (kind) {
        case Kind::Single: return single;
        case Kind::Multi: return agreed && handshakeOk;
        case Kind::None: return false;
    }
    return false;
}

void SetMultiplayerMode(bool on) {
    std::scoped_lock lock(g_lock);
    g_multiplayerMode = on;
}

Gate* AddGate(const std::string& key, bool single, bool multi) {
    std::scoped_lock lock(g_lock);
    if (!g_gates)
        g_gates = new std::deque<Gate>();
    Gate& g  = g_gates->emplace_back();
    g.key    = key;
    g.single = single;
    g.multi  = multi;
    return &g;
}

void SetGate(Gate* gate, bool single, bool multi) {
    std::scoped_lock lock(g_lock);
    gate->single = single;
    gate->multi  = multi;
    if (g_kind == Kind::Single)
        gate->active.store(single, std::memory_order_relaxed);
}

namespace {
std::string FingerprintLocked() {
    return kTag + std::string(EU4CP_VERSION) + "-" + code::Multiplayer([](const std::string&, const std::string& key) {
               if (key == "enabled")
                   return g_multiplayerMode;
               return g_gates && std::ranges::any_of(*g_gates, [&](const Gate& g) { return g.multi && g.key == key; });
           });
}
} // namespace

std::string Fingerprint() {
    std::scoped_lock lock(g_lock);
    return FingerprintLocked();
}

std::string AgreeOnSwitches() {
    std::scoped_lock lock(g_lock);
    if (!g_agreed)
        g_agreed = new std::string();
    if (g_kind == Kind::Multi)
        return *g_agreed;
    *g_agreed = g_multiplayerMode ? FingerprintLocked() : std::string();
    if (g_gates)
        for (Gate& g : *g_gates)
            g.agreed = g_multiplayerMode && g.multi;
    return *g_agreed;
}

std::optional<Refusal> CompareVersions(const GameVersion& host, const GameVersion& own) {
    // Splits "<exe checksum>+eu4cp-<version>-<code>".
    const auto split = [](const std::string& text, std::string& version, std::string& code) {
        const auto tag = text.find(kTag);
        if (tag == std::string::npos)
            return text;
        const std::string rest = text.substr(tag + std::strlen(kTag));
        const auto dash        = rest.rfind('-');
        version                = rest.substr(0, dash);
        code                   = dash == std::string::npos ? "" : rest.substr(dash + 1);
        return text.substr(0, tag);
    };
    Refusal r;
    const std::string hostExe = split(host.exeChecksum, r.hostVersion, r.hostCode);
    const std::string ownExe  = split(own.exeChecksum, r.ownVersion, r.ownCode);
    if (host.name != own.name || host.dataChecksum != own.dataChecksum || hostExe != ownExe)
        return std::nullopt;
    if (r.hostVersion == r.ownVersion && r.hostCode == r.ownCode)
        return std::nullopt;
    return r;
}

void SetRefusal(Refusal refusal) {
    std::scoped_lock lock(g_lock);
    if (!g_refusal)
        g_refusal = new std::optional<Refusal>();
    *g_refusal = std::move(refusal);
}

std::optional<Refusal> TakeRefusal() {
    std::scoped_lock lock(g_lock);
    return g_refusal ? std::exchange(*g_refusal, std::nullopt) : std::nullopt;
}

bool HandshakeOk() {
    std::scoped_lock lock(g_lock);
    return g_agreed && !g_agreed->empty();
}

void StartGame(bool multiplayer) {
    std::scoped_lock lock(g_lock);
    const Kind kind      = multiplayer ? Kind::Multi : Kind::Single;
    g_kind               = kind;
    const bool handshake = multiplayer && g_agreed && !g_agreed->empty();
    std::string open, closed;
    if (g_gates) {
        for (Gate& g : *g_gates) {
            const bool on = GateOpen(kind, g.single, g.agreed, handshake);
            g.active.store(on, std::memory_order_relaxed);
            std::string& list = on ? open : closed;
            list += (list.empty() ? "" : ", ") + g.key;
        }
    }
    std::string why;
    if (handshake)
        why = " (every player joined with the same eu4cp fingerprint " + *g_agreed + ")";
    else if (multiplayer && !g_multiplayerMode)
        why = " (multiplayer = 0: the game stays compatible with players without the patch)";
    else if (multiplayer)
        why = " (the session's version carries no eu4cp fingerprint, so other players' settings were not checked)";
    log::Info("session: {} game started; simulation patches on: {}; off: {}{}",
              multiplayer ? "multiplayer" : "single player",
              open.empty() ? "none" : open,
              closed.empty() ? "none" : closed,
              why);
}

void EndGame() {
    std::scoped_lock lock(g_lock);
    g_kind = Kind::None;
    if (g_gates)
        for (Gate& g : *g_gates)
            g.active.store(false, std::memory_order_relaxed);
}

Kind Current() {
    return g_kind.load(std::memory_order_relaxed);
}

} // namespace eu4cp::session
