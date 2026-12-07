// speed5_frame_interval - ported from EU4Perf by neonbones52 (https://github.com/neonbones52/eu4patch, GPL-3.0).
//
// The game: inside a game day, CGameState::RenderFrameIfNeeded draws an extra frame whenever more than
// gGameSpeedRenderInterval[speed] * vFrameTimeFactor seconds have passed since the last one. The table is
// {0.02, 0.02, 0.02, 0.02, 0.05}, indexed by speed - 1 (CGameState+0x1dd8, clamped to 0..4 by SetGamespeed), so the
// long monthly tick at speed 5 stops to draw a frame every 0.05 s.
//
// The patch: sets the speed-5 entry to [speed5_frame_interval] seconds (default 0.25). Linux 1.37.5: the table is
// plain .data, read only by RenderFrameIfNeeded and written by nothing (no static initialiser), so one write at load
// time is the whole patch. Speeds 1-4 are untouched. Only the drawing cadence changes; the simulation does not.

#include <cmath>

#include "core/Log.h"
#include "patches/Patches.h"

namespace eu4cp::frame_interval {
namespace {

constexpr int kSpeed5 = 4;
constexpr float kVanillaSpeed5 = 0.05f;

}  // namespace

void DeclareOptions(Config& config) {
  config.Declare("speed5_frame_interval", "seconds", "0.25",
                 "seconds between in-between frames during a tick at speed 5 (vanilla 0.05; 0.02 to 1.0)");
}

bool Install(PatchContext& ctx) {
  float* table = ctx.game.As<float>(GameVar::gGameSpeedRenderInterval);
  // The vanilla value proves the address is the table we expect.
  if (table[kSpeed5] != kVanillaSpeed5) {
    log::Error("speed5_frame_interval: table holds {} at speed 5, expected {}; not changed", table[kSpeed5],
               kVanillaSpeed5);
    return false;
  }
  double seconds = ctx.config.GetDouble("speed5_frame_interval", "seconds");
  if (!std::isfinite(seconds) || seconds < 0.02 || seconds > 1.0) {
    log::Warn("speed5_frame_interval: seconds = {} out of range 0.02..1.0; using 0.25", seconds);
    seconds = 0.25;
  }
  table[kSpeed5] = float(seconds);
  log::Info("speed5_frame_interval: speed 5 frame interval {} s -> {} s", kVanillaSpeed5, table[kSpeed5]);
  return true;
}

}  // namespace eu4cp::frame_interval
