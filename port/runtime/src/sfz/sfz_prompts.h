#pragma once
#include <array>
namespace sfz {
void load_prompt_style();  // at start-up
void prompts_tick();       // on the game's thread
void draw_prompt_style();  // the setting, in the settings menu
int button_style();        // 0 Wii U, 1 Xbox, 2 PlayStation, 3 keyboard and mouse
std::array<int, 4> face_places();  // for Wii U A, B, X, Y: 0 bottom, 1 right, 2 left, 3 top
}  // namespace sfz
