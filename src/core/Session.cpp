#include "core/Session.h"

#include <algorithm>
#include <deque>
#include <mutex>

#include "core/Log.h"
#include "core/Sha256.h"

namespace eu4cp::session {
namespace {

std::mutex g_lock;
std::deque<Gate>* g_gates = nullptr; // deque: gate addresses stay valid; allocated once, never freed
bool g_multiplayerMode    = false;
std::atomic<Kind> g_kind{Kind::None};
std::atomic<bool> g_stamped{false};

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

std::string FingerprintText(const std::string& version, const std::vector<std::string>& multiKeysOn) {
    std::vector<std::string> keys = multiKeysOn;
    std::ranges::sort(keys);
    std::string text = "eu4cp " + version + ";";
    for (const std::string& k : keys)
        text += k + ";";
    return text;
}

std::string Fingerprint() {
    std::vector<std::string> on;
    {
        std::scoped_lock lock(g_lock);
        if (g_gates)
            for (const Gate& g : *g_gates)
                if (g.multi)
                    on.push_back(g.key);
    }
    const std::string text = FingerprintText(EU4CP_VERSION, on);
    Sha256 sha;
    sha.Update(text.data(), text.size());
    return "+eu4cp-" + Sha256::Hex(sha.Final()).substr(0, 12);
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
