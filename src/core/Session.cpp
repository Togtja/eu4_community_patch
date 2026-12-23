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
std::atomic<bool> g_stamped{false};
std::optional<Refusal>* g_refusal = nullptr; // allocated once, never freed

constexpr char kTag[] = "+eu4cp-";

} // namespace

bool GateOpen(Kind kind, bool single, bool multi, bool multiplayerMode, bool handshakeOk) {
    switch (kind) {
        case Kind::Single: return single;
        case Kind::Multi: return multiplayerMode && multi && handshakeOk;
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

std::string Fingerprint() {
    std::scoped_lock lock(g_lock);
    return kTag + std::string(EU4CP_VERSION) + "-" + code::Multiplayer([](const std::string&, const std::string& key) {
               if (key == "enabled")
                   return g_multiplayerMode;
               return g_gates && std::ranges::any_of(*g_gates, [&](const Gate& g) { return g.multi && g.key == key; });
           });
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

void SessionVersionStamped() {
    g_stamped.store(true);
}

bool HandshakeOk() {
    return g_stamped.load();
}

void StartGame(bool multiplayer) {
    // Before the lock: Fingerprint() takes it too.
    const std::string fingerprint = multiplayer ? Fingerprint() : std::string();
    std::scoped_lock lock(g_lock);
    const Kind kind      = multiplayer ? Kind::Multi : Kind::Single;
    g_kind               = kind;
    const bool handshake = multiplayer && g_multiplayerMode && HandshakeOk();
    std::string open, closed;
    if (g_gates) {
        for (Gate& g : *g_gates) {
            const bool on = GateOpen(kind, g.single, g.multi, g_multiplayerMode, handshake);
            g.active.store(on, std::memory_order_relaxed);
            std::string& list = on ? open : closed;
            list += (list.empty() ? "" : ", ") + g.key;
        }
    }
    std::string why;
    if (multiplayer && !g_multiplayerMode)
        why = " (multiplayer = 0: the game stays compatible with players without the patch)";
    else if (multiplayer && !handshake)
        why = " (the session's version carries no eu4cp fingerprint, so other players' settings were not checked)";
    else if (multiplayer)
        why = " (every player joined with the same eu4cp fingerprint " + fingerprint + ")";
    log::Info("session: {} game started; simulation patches on: {}; off: {}{}",
              multiplayer ? "multiplayer" : "single player",
              open.empty() ? "none" : open,
              closed.empty() ? "none" : closed,
              why);
}

Kind Current() {
    return g_kind.load(std::memory_order_relaxed);
}

} // namespace eu4cp::session
