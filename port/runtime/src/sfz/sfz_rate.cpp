// Star Fox Zero: the shared runtime asks a game for its presentation rate. The game paces itself
// (swap interval 0 or 1, docs/feature-spec.md), so for now nothing here changes it. The names are
// Super Mario 3D World's, which the runtime calls directly.
#include <atomic>
#include "sm3dw/interp_sm3dw.h"

std::atomic<uint64_t> g_sfz_steps{0};  // player input updates, counted by sfz_controls.cpp

namespace sm3dw_interp {
int fps() { return 60; }
void set_fps(int) {}
int vsync_rate() { return 1; }
uint64_t logic_steps() { return g_sfz_steps.load(); }
}  // namespace sm3dw_interp
