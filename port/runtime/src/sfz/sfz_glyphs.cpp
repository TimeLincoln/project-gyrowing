// Button pictures for the player's controller. The game keeps every button picture in one atlas
// (ui_core, texture 79C096FA, RGBA8, 256x512, tile mode 4); the face, shoulder, trigger and +/-
// pictures in it are replaced when the style is Xbox or PlayStation, with Kenney's CC0 art
// (glyph_art.h, made by tools/glyphs.py). Buttons go by position, so the
// picture for a Wii U button shows whatever is bound to it (input_map).
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include <imgui.h>

#include "../gfx/renderer.h"
#include "../input_map.h"
#include "../overlay/hostui.h"
#include "../runtime.h"
#include "glyph_art.h"
#include "sfz_input.h"
#include "sfz_prompts.h"

extern "C" void f_028FD738_orig(Cpu* c);

namespace {

enum Style { kAuto, kWiiU, kXbox, kPlayStation, kKeyboard, kStyles };
const char* const kStyleIds[] = {"auto", "wiiu", "xbox", "playstation", "keyboard"};
std::atomic<int> g_choice{kAuto};

constexpr uint32_t kAtlas = 0x79C096FA, kWidth = 256, kHeight = 512;
uint32_t g_atlas = 0, g_bytes = 0;  // guest address of the tiled pixels
int g_drawn = kWiiU;
std::array<int, 4> g_drawn_faces{};

// Latte 2D thin tiling, 32 bits a texel, 2 pipes and 4 banks
uint32_t texel(uint32_t x, uint32_t y) {
    const uint32_t element = (x & 1) | (x & 2) | (y & 1) << 2 | (x & 4) << 1 | (y & 2) << 3 | (y & 4) << 3;
    const uint32_t pipe = ((x >> 3) ^ (y >> 3)) & 1;
    const uint32_t bank = (((y >> 5) ^ (x >> 3)) & 1) | ((((y >> 4) ^ (x >> 4)) & 1) << 1);
    const uint32_t total = element * 4 + ((((x / 32) + (y / 16) * (kWidth / 32)) * 2048) >> 3);
    return (bank << 9) | (pipe << 8) | (total & 255) | ((total & ~255u) << 3);
}

// the atlas's pictures, and what each stands for
enum What { kFaceA, kFaceB, kFaceX, kFaceY, kL, kR, kZL, kZR, kPlus, kMinus };
struct Picture {
    What what;
    int x, y, w, h;
};
constexpr Picture kPictures[] = {
    {kFaceB, 64, 372, 32, 32}, {kFaceA, 164, 416, 32, 32}, {kFaceY, 120, 420, 32, 32},
    {kFaceX, 64, 408, 32, 32}, {kL, 128, 0, 53, 27},       {kR, 64, 48, 58, 29},
    {kR, 64, 88, 58, 28},      {kZL, 124, 88, 40, 40},     {kZL, 120, 296, 34, 50},
    {kZR, 124, 48, 40, 40},    {kZR, 64, 284, 34, 50},     {kPlus, 204, 372, 32, 32},
    {kMinus, 0, 400, 32, 32},
};
// the stick and D-pad pictures, redrawn only for the keyboard and mouse
constexpr Picture kKeyOnly[] = {
    {kFaceA, 0, 248, 36, 36},    {kFaceA, 208, 88, 36, 46},   {kFaceA, 64, 244, 36, 36},
    {kFaceA, 164, 208, 36, 46},  {kFaceA, 204, 336, 34, 34},  {kFaceA, 0, 328, 34, 34},
    {kFaceA, 164, 256, 36, 36},  {kFaceA, 204, 248, 36, 36},  {kFaceA, 184, 0, 36, 52},
    {kFaceA, 164, 160, 36, 46},  {kFaceA, 204, 160, 36, 36},  {kFaceA, 0, 288, 36, 36},
    {kFaceA, 120, 200, 36, 52},  {kFaceA, 64, 0, 60, 36},     {kFaceA, 0, 48, 60, 36},   {kFaceA, 168, 88, 36, 46},
    {kFaceA, 164, 344, 34, 34},  // D-pad right: bomb
};
std::vector<uint32_t> g_original[std::size(kPictures) + std::size(kKeyOnly)];  // RGBA as stored

const Picture& picture(size_t i) {
    return i < std::size(kPictures) ? kPictures[i] : kKeyOnly[i - std::size(kPictures)];
}

void draw_art(const Picture& p, const uint32_t* art) {
    for (int y = 0; y < p.h; y++)
        for (int x = 0; x < p.w; x++) st32(g_atlas + texel(p.x + x, p.y + y), art[y * p.w + x]);
}

// which physical face button is bound to each Wii U one: 0 bottom, 1 right, 2 left, 3 top
std::array<int, 4> bound_faces() {
    std::array<int, 4> at{};
    for (int i = 0; i < 4; i++) at[i] = std::clamp(input_map::face_input(input_map::kA + i) - input_map::kPadA, 0, 3);
    return at;
}

void restore(size_t i) {
    const Picture& p = picture(i);
    draw_art(p, g_original[i].data());
}

void paint(int style) {
    const std::array<int, 4> faces = bound_faces();
    for (size_t i = 0; i < std::size(kPictures) + std::size(kKeyOnly); i++) {
        const Picture& p = picture(i);
        if (style == kKeyboard)
            draw_art(p, glyph_art::kKeys[i]);
        else if (style == kWiiU || i >= std::size(kPictures))
            restore(i);
        else {
            // the face pictures by where the bound button is; the rest in kPictures' order
            const size_t art = p.what <= kFaceY ? size_t(faces[p.what]) : i;
            draw_art(p, glyph_art::kArt[style == kPlayStation][art]);
        }
    }
    g_drawn = style;
    g_drawn_faces = faces;
    // the game would tell the GPU the same after writing a texture
    render::invalidate(0x42, g_atlas, g_bytes);
    LOG("[sfz] button pictures: %s", kStyleIds[style]);
}

int effective() {
    const int choice = g_choice;
    if (choice != kAuto) return choice;
    if (sfz::keyboard_last()) return kKeyboard;
    switch (input_map::pad_family()) {
    case input_map::PadFamily::kXbox: return kXbox;
    case input_map::PadFamily::kPlayStation: return kPlayStation;
    default: return kWiiU;
    }
}

}  // namespace

// binds a texture file: r4 the .wta, r5 the .wtp
extern "C" void hook_028FD738(Cpu* c) {
    const uint32_t wta = c->r[4], wtp = c->r[5];
    if (wta && wtp && ld32(wta) == 0x00425457) {
        const uint32_t count = ld32(wta + 8), offsets = wta + ld32(wta + 12), sizes = wta + ld32(wta + 16),
                       ids = wta + ld32(wta + 24);
        for (uint32_t i = 0; i < count && count < 64; i++) {
            if (ld32(ids + i * 4) != kAtlas) continue;
            g_atlas = wtp + ld32(offsets + i * 4);
            g_bytes = ld32(sizes + i * 4);
            for (size_t k = 0; k < std::size(g_original); k++) {
                const Picture& p = picture(k);
                g_original[k].resize(size_t(p.w) * p.h);
                for (int y = 0; y < p.h; y++)
                    for (int x = 0; x < p.w; x++) g_original[k][y * p.w + x] = ld32(g_atlas + texel(p.x + x, p.y + y));
            }
            g_drawn = kWiiU;
            if (effective() != kWiiU) paint(effective());
        }
    }
    f_028FD738_orig(c);
}

namespace sfz {

void load_prompt_style() {
    std::string saved;
    if (const char* e = getenv("WWHD_SFZ_STYLE"))
        saved = e;
    else
        hostui::get("sfzPromptStyle", saved);
    for (int i = 0; i < kStyles; i++)
        if (saved == kStyleIds[i]) g_choice = i;
}

// on the game's thread: repaints when the style, the controller or the face bindings changed
void prompts_tick() {
    if (!g_atlas) return;
    const int style = effective();
    if (style != g_drawn || ((style == kXbox || style == kPlayStation) && bound_faces() != g_drawn_faces)) paint(style);
}

int button_style() { return effective() - kWiiU; }  // 3: keyboard and mouse
std::array<int, 4> face_places() { return bound_faces(); }

void draw_prompt_style() {
    static const char* const names[] = {"Automatic", "Wii U", "Xbox", "PlayStation", "Keyboard and mouse"};
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Button prompts");
    ImGui::PushID("sfzprompts");
    for (int i = 0; i < kStyles; i++) {
        ImGui::SameLine();
        if (ImGui::RadioButton(names[i], g_choice == i)) {
            g_choice = i;
            hostui::post([i] { hostui::set("sfzPromptStyle", kStyleIds[i]); });
        }
    }
    ImGui::PopID();
    ImGui::TextDisabled("Subtitles that name a button follow from the next mission start.");
}

}  // namespace sfz
