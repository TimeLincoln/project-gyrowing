// One screen, one speaker output: sounds the game plays only on the GamePad go to the TV instead.
//
// The game gives every sound event a mask of the outputs that hear it (its event table, sorted by
// name hash, 0x18 bytes an entry, mask at +8: 2 TV, 4 GamePad; 027c4414 reads it, 027c4ed0 and
// 026b6e40 pick the output from it). Many GamePad events have no TV version (radio voices, menu and
// vehicle sounds). Others are GamePad copies of a TV sound, posted as NAME_DRC beside NAME or
// NAME_TV: those stay on the GamePad, which is not played, so nothing sounds twice.
// The cockpit hum is such a GamePad sound, looping for as long as the game wants it (02515088); on
// one screen it is wanted only while that screen shows the cockpit.
// WWHD_SFZ_SNDLOG=1 logs each event moved and each change of the hum's view.
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <string>
#include <unordered_set>

#include "../runtime.h"

extern "C" void f_027C4414_orig(Cpu* c);
extern "C" void f_029E2D50_orig(Cpu* c);
extern "C" void f_02515088_orig(Cpu* c);

namespace {

constexpr uint32_t kTable = 0x10112508, kEntries = 0x1011250C, kEntrySize = 0x18;
constexpr uint32_t kTv = 2, kGamePad = 4;
// set while the two views are swapped, the cockpit on the TV (02761ec4)
constexpr uint32_t kViews = 0x101E5B30, kViewsSwapped = 0x1000;
constexpr uint32_t kPlayer = 0x10107280, kCockpit = 0x28;  // 02515088 hums while this is above 0

std::mutex g_mu;
std::unordered_set<uint32_t> g_copies;  // hashes of events that have a TV version

uint32_t fnv(const std::string& name) {  // 029e2d50
    uint32_t h = 2166136261u;
    for (char ch : name) h = (h * 16777619u) ^ uint8_t(ch >= 'A' && ch <= 'Z' ? ch + 32 : ch);
    return h;
}

bool heard_on_tv(uint32_t hash) {
    const uint32_t table = ld32(kTable), entries = ld32(kEntries);
    if (!table || !entries) return false;
    int low = 0, high = int(ld32(table + 0xC)) - 1;
    while (low <= high) {
        const int mid = (low + high) / 2;
        const uint32_t entry = entries + mid * kEntrySize, at = ld32(entry);
        if (at == hash) return (ld32(entry + 8) & kTv) != 0;
        if (at < hash) low = mid + 1;
        else high = mid - 1;
    }
    return false;
}

}  // namespace

// an event name (r3) on its way to the table: note the GamePad copies
extern "C" void hook_029E2D50(Cpu* c) {
    const uint32_t at = c->r[3];
    f_029E2D50_orig(c);
    if (!at) return;
    std::string name;
    for (uint32_t i = 0; i < 0x100; i++) {
        const char ch = char(ld8(at + i));
        if (!ch) break;
        name += ch;
    }
    const size_t drc = name.find("_DRC");
    if (drc == std::string::npos) return;
    std::string plain = name, tv = name;
    plain.erase(drc, 4);
    tv.replace(drc, 4, "_TV");
    if (heard_on_tv(fnv(plain)) || heard_on_tv(fnv(tv))) {
        std::lock_guard<std::mutex> lock(g_mu);
        g_copies.insert(c->r[3]);
    }
}

// the output mask of the event at table index r3
extern "C" void hook_027C4414(Cpu* c) {
    static const bool log = getenv("WWHD_SFZ_SNDLOG") != nullptr;
    const int index = int(c->r[3]);
    f_027C4414_orig(c);
    const uint32_t mask = c->r[3];
    if ((mask & (kTv | kGamePad)) != kGamePad) return;
    const uint32_t hash = ld32(ld32(kEntries) + index * kEntrySize);
    {
        std::lock_guard<std::mutex> lock(g_mu);
        if (g_copies.count(hash)) return;
    }
    c->r[3] = (mask & ~kGamePad) | kTv;
    if (log) LOG("[sfz] sound %08X moved to the TV", hash);
}

extern "C" void hook_02515088(Cpu* c) {
    static const bool log = getenv("WWHD_SFZ_SNDLOG") != nullptr;
    const uint32_t player = ld32(kPlayer);
    const bool swapped = (ld32(kViews) & kViewsSwapped) != 0;
    if (log) {
        static int last = -1;
        if (int(swapped) != last) LOG("[sfz] cockpit on the TV: %d", int(swapped));
        last = swapped;
    }
    if (swapped || !player) {
        f_02515088_orig(c);
        return;
    }
    const uint16_t cockpit = ld16(player + kCockpit);
    st16(player + kCockpit, 0);
    f_02515088_orig(c);
    st16(player + kCockpit, cockpit);
}
