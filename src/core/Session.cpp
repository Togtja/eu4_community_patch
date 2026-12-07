#include "core/Session.h"

#include <deque>
#include <mutex>

#include "core/Log.h"

namespace eu4cp::session {
namespace {

std::mutex g_lock;
std::deque<Gate>* g_gates = nullptr;  // deque: gate addresses stay valid; allocated once, never freed
bool g_multiplayerMode = false;
std::atomic<Kind> g_kind{Kind::None};

}  // namespace

bool GateOpen(Kind kind, bool single, bool multi, bool multiplayerMode, bool handshakeOk) {
  switch (kind) {
    case Kind::Single: return single;
    case Kind::Multi: return multiplayerMode && multi && handshakeOk;
    case Kind::None: return false;
  }
  return false;
}

void SetMultiplayerMode(bool on) {
  std::lock_guard lock(g_lock);
  g_multiplayerMode = on;
}

Gate* AddGate(const std::string& key, bool single, bool multi) {
  std::lock_guard lock(g_lock);
  if (!g_gates) g_gates = new std::deque<Gate>();
  Gate& g = g_gates->emplace_back();
  g.key = key;
  g.single = single;
  g.multi = multi;
  return &g;
}

bool HandshakeOk() { return false; }

void StartGame(bool multiplayer) {
  std::lock_guard lock(g_lock);
  const Kind kind = multiplayer ? Kind::Multi : Kind::Single;
  g_kind = kind;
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
    why = " (the multiplayer check of other players' patch settings is not implemented yet)";
  log::Info("session: {} game started; simulation patches on: {}; off: {}{}",
            multiplayer ? "multiplayer" : "single player", open.empty() ? "none" : open,
            closed.empty() ? "none" : closed, why);
}

Kind Current() { return g_kind.load(std::memory_order_relaxed); }

}  // namespace eu4cp::session
