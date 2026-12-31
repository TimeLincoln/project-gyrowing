// Cheats, a tab of the settings menu (F1). Nothing is on until chosen, and the switches are not
// saved; "Unlock all" writes the game's save through the game's own functions.
// WWHD_SFZ_CHEATS=unlock,health,twin|hyper,retro|black presets them (tests).
#include <atomic>
#include <cstdlib>
#include <cstring>

#include <imgui.h>

#include "../overlay/extensions.h"
#include "../runtime.h"
#include "sfz_cheats.h"

extern "C" void f_024F65E8_orig(Cpu* c);
extern "C" void f_024F6934_orig(Cpu* c);
extern "C" void f_024ECA24_orig(Cpu* c);

namespace {

std::atomic<bool> g_health{false};
std::atomic<int> g_laser{0};  // 0 the game's own, 1 twin, 2 the second upgrade
std::atomic<int> g_ship{0};   // 0 the game's own, 1 Retro Arwing, 2 Black Arwing
std::atomic<bool> g_unlock{false}, g_unlocked{false};

constexpr uint32_t kSave = 0x10151B18, kStages = 29, kSaveFlags = 30;

// stage clear and complete on both routes, every medal, every notice flag; then the game saves
void unlock_all(Cpu* c) {
    for (uint32_t stage = 0; stage < kStages; stage++) {
        for (uint32_t route = 0; route < 2; route++) {
            guest_call(c, 0x02590108, {stage, route});  // onMissionClearBit
            guest_call(c, 0x02590168, {stage, route});  // onMissionCompleteBit
        }
        const uint32_t medals = guest_call(c, 0x025FB128, {stage}) & 0xFF;
        if (medals && medals <= 16) guest_call(c, 0x025902A0, {stage, (1u << medals) - 1});
    }
    for (uint32_t flag = 0; flag < kSaveFlags; flag++) guest_call(c, 0x025905E4, {flag});
    guest_call(c, 0x0258FFE4, {});  // write savesystem.sav
    LOG("[cheats] unlocked all (save %08X, stage 0 record %02X %02X)", kSave, ld8(kSave + 0x40),
        ld8(kSave + 0x41));
}

void draw() {
    bool health = g_health;
    if (ImGui::Checkbox("Infinite health", &health)) g_health = health;

    int laser = g_laser;
    ImGui::SeparatorText("Lasers");
    ImGui::RadioButton("As picked up", &laser, 0);
    ImGui::SameLine();
    ImGui::RadioButton("Twin laser", &laser, 1);
    ImGui::SameLine();
    ImGui::RadioButton("Second upgrade", &laser, 2);
    g_laser = laser;

    int ship = g_ship;
    ImGui::SeparatorText("Arwing");
    ImGui::RadioButton("Standard", &ship, 0);
    ImGui::SameLine();
    ImGui::RadioButton("Retro Arwing", &ship, 1);
    ImGui::SameLine();
    ImGui::RadioButton("Black Arwing", &ship, 2);
    g_ship = ship;
    ImGui::TextWrapped("A new Arwing choice shows from the next mission start.");

    ImGui::SeparatorText("Save data");
    static bool confirm = false;
    if (!confirm) {
        if (ImGui::Button("Unlock all missions and medals")) confirm = true;
    } else {
        ImGui::TextWrapped("This changes your save file and cannot be undone here.");
        if (ImGui::Button("Unlock and save")) g_unlock = true, confirm = false;
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) confirm = false;
    }
    if (g_unlocked) ImGui::TextUnformatted("Unlocked. Reopen the map to see it.");
}

}  // namespace

namespace sfz {

void register_cheats() {
    if (const char* e = getenv("WWHD_SFZ_CHEATS")) {
        g_unlock = strstr(e, "unlock") != nullptr;
        g_health = strstr(e, "health") != nullptr;
        g_laser = strstr(e, "hyper") ? 2 : strstr(e, "twin") ? 1 : 0;
        g_ship = strstr(e, "black") ? 2 : strstr(e, "retro") ? 1 : 0;
    }
    overlay::ext::add_tab({"cheats", "Cheats", draw, {}});
}

// on the game's thread, at each GamePad read: runs a requested unlock once the save can be written
void cheats_tick(Cpu* c) {
    if (!g_unlock) return;
    const Cpu saved = *c;
    // the game's own test before it writes save data (02590070)
    if (guest_call(c, 0x02590070, {0, 3}) & 0xFF) {
        g_unlock = false;
        unlock_all(c);
        g_unlocked = true;
    }
    *c = saved;
}

}  // namespace sfz

// PlayerMgr's laser level, read by every user of it; the stored level is left as the game has it
extern "C" void hook_024F65E8(Cpu* c) {
    const int level = g_laser;
    const uint32_t mgr = c->r[3];
    if (!level) {
        f_024F65E8_orig(c);
        return;
    }
    const uint8_t own = ld8(mgr + 0x30);
    st8(mgr + 0x30, uint8_t(level));
    f_024F65E8_orig(c);
    st8(mgr + 0x30, own);
}

// damage to the player: reports it as ignored
extern "C" void hook_024F6934(Cpu* c) {
    if (g_health) {
        c->r[3] = 0;
        return;
    }
    f_024F6934_orig(c);
}

// which Arwing the player flies (set by amiibo; players report all 70 medals also unlock these)
extern "C" void hook_024ECA24(Cpu* c) {
    if (const int ship = g_ship) {
        c->r[3] = uint32_t(ship);
        return;
    }
    f_024ECA24_orig(c);
}
