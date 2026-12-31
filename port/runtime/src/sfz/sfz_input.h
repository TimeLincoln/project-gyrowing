// What the host input side and this port's controls share (sfz_controls.cpp).
#pragma once
namespace sfz {
bool flight_active();                      // the player's vehicle read the pad just now
void add_mouse(float dx, float dy);        // mouse motion while captured, in pixels
void note_device(bool keyboard);           // the last device the player used
bool keyboard_last();
}  // namespace sfz
