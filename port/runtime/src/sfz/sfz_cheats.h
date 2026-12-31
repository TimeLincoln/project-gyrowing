#pragma once
struct Cpu;
namespace sfz {
void register_cheats();  // at start-up, before the overlay's first frame
void cheats_tick(Cpu* c);
}  // namespace sfz
