// On-screen prompts that name the controls, rewritten for this port's layout (sfz_controls.cpp) as
// the game binds each message file (028e5ce4). Messages are found by name; only the HUD guides and
// the pause Controls screens name buttons. Button pictures are the game's own ([8003:n]), and words
// are spelled with the letters of the message's own font. WWHD_SFZ_RETAIL=1 leaves them alone.
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "../runtime.h"
#include "sfz_prompts.h"

extern "C" void f_028E5CE4_orig(Cpu* c);

namespace {

using Words = std::vector<uint16_t>;
constexpr uint16_t kSpace = 0x8001, kIcon = 0x8003, kEnd = 0x8000, kAnim = 0x800C, kAnimEnd = 0x800D;

// Recipes. {n} is button picture n (1 A, 2 B, 4 Y, 5 X, 6 L, 7 R, 8 ZL, 20 left stick click, 21
// right stick, 29 right stick click); {down} and {up} are the D-pad moving; * keeps the original
// from its last colon on. "n>m" swaps one picture, "gyro>21" swaps the GamePad-tilting picture.
struct Rule {
    int n;
    const char* recipe;
};
const Rule kGuides[] = {  // HUD_MESS_GUIDE_n, and n + 100.. 400 (the game's other GamePad wordings)
    {0, "{29}*"},        {2, "{4}*"},        {3, "{1}*"},           {4, "{5}*"},
    {5, "{2}*"},         {6, "8>{20}"},      {8, "Ascend {4}  {1} Descend"},
    {9, "{down}*"},      {10, "8>{20}"},     {11, "{1}*"},          {12, "{4}*"},
    {13, "{6}{6} {7}{7}*"}, {14, "{down}*"}, {19, "3>{down}"},      {21, "gyro>{21}"},
    {22, "{up}*"},       {23, "8>{20}"},     {25, "{4}*"},          {27, "{8}*"},
    {29, "{6} {7}*"},
};
const Rule kPause[] = {  // PAU_CONTROLS_n
    {3, "Bomb"},           {6, "{4} Boost"},       {7, "{1} Brake"},       {9, "{down} Transform"},
    {13, "Aim"},           {15, "Click: Target view"}, {19, "{6} Tilt"}, {20, "Click: Target view"},
    {60, "{5}"},           {61, "{2}"},            {62, "{6}{6} {7}{7}"},  {63, "{5}"},
    {64, "{2}"},           {106, "{4} Dash"},      {107, "{1} Hover"},     {113, "{20} Sidestep"},
    {114, "{6} {7} Turn"}, {160, "8>{20}"},        {161, "{5}"},           {162, "{6}{6} {7}{7}"},
    {164, "{5}"},          {165, "{6} {7}"},       {203, "{20} Top-down view"},
    {206, "{4} Ascend"},   {207, "{1} Descend"},   {209, "{down} Lower Direct-i"},
    {214, "{6} {7} Turn"}, {261, "8>{20}"},        {262, "3>{down}"},      {309, "{down} Reel in Direct-i"},
    {312, "{6} {7} Turn"}, {361, "3>{down}"},      {460, "{6}{6} {7}{7}"}, {461, "gyro>{21}"},
    {462, "3>{down}"},     {561, "gyro>{21}"},     {760, "{5}"},           {761, "{2}"},
    {762, "{6}{6} {7}{7}"}, {763, "{5}"},          {764, "{2}"},           {860, "{5}"},
    {861, "{2}"},          {862, "{6}{6} {7}{7}"}, {863, "{5}"},           {864, "{2}"},
};

// Tutorial and radio subtitles that name a control in words (the voice still says the old one).
// The game's own words are not kept here: each line is composed from the player's line. <> is the
// whole of that line, <a-b> its words a to b (from 0), <a-> from a on; the rest is ours.
// Each keeps at most as many lines as the game's.
struct Line {
    const char* name;
    const char* text;
};
const Line kSubtitles[] = {
    {"PEPPY_TRAINING_010", "Press the {ZR} to\n<>"},
    {"PEPPY_TRAINING_040", "The {X} works for\n<>"},
    {"PEPPY_TRAINING_041", "<>\n{B} <2->"},
    {"NAUS_TRAINING_033", "Press the {ZR} to fire\n<>"},
    {"PEPPY_TRAINING_004", "Press the {Y}\n<>"},
    {"PEPPY_TRAINING_005", "Press the {A}\n<>"},
    {"PEPPY_TRAINING_008", "Press up on the D-pad for cockpit view\n<>"},
    {"PEPPY_TRAINING_009", "Use the Right Stick\n<>"},
    {"PEPPY_TRAINING_011", "Click the Right Stick\n<>"},
    {"PEPPY_TRAINING_014", "Click and hold the Left Stick for target\n<>"},
    {"PEPPY_TRAINING_015", "<>\n<0-3>."},
    {"PEPPY_TRAINING_021", "Press up on the D-pad\n<>"},
    {"PEPPY_TRAINING_031", "<>\nwith the {Y} and {A}."},
    {"PEPPY_TRAINING_038", "<0-3> one press\nof a button."},
    {"PEPPY_TRAINING_039", "<0-0> Just press it!\nNo need to flick."},
    {"NAUS_TRAINING_005", "Press down on the D-pad to switch between\n<>"},
    {"NAUS_TRAINING_007", "Press the {Y} <5->"},
    {"NAUS_TRAINING_008", "Press the {A} <5->"},
    {"NAUS_TRAINING_010", "Click and hold the Left Stick to\n<>"},
    {"NAUS_TRAINING_011", "Press {y} to ascend or {a} to descend,\nand {L} or {R} to turn."},
    {"NAUS_TRAINING_014", "Press down on the D-pad <4->"},
    {"NAUS_TRAINING_018", "<>\npress the {Y} <5->"},
    {"NAUS_TRAINING_025", "Press the {ZL}\n<2->"},
    {"NAUS_TRAINING_027", "Using the cockpit view while\nin <1->"},
    {"NAUS_TRAINING_032", "Use the Right Stick\n<>"},
    {"NAUS_TRAINING_034", "<0-5>\nclick the Right Stick <6->"},
    {"NAUS_TRAINING_035", "Click and hold the Left Stick to lock on to a\n<>"},
    {"NAUS_AREA3_003", "Press {y} to ascend or {a} to descend,\nand {L} or {R} to turn."},
    {"NAUS_AREA3_005", "Press down on the D-pad <4->"},
    {"NAUS_AREA3_020", "Click and hold the Left Stick to\n<>"},
    {"NAUS_SECTOR_ALPHA_005", "Press the {Y} <5->"},
    {"NAUS_SECTOR_ALPHA_006", "Press the {A} <5->"},
    {"HUD_MESS_ORDER_000", "Aim with the Right Stick <5->\n<>"},
};

// "{Y}" -> "Y Button", "X Button", "Square Button"; "{y}" is the same without "Button"
std::string named(const char* text) {
    const int style = sfz::button_style();
    const auto faces = sfz::face_places();
    static const char* const xbox[] = {"A", "B", "X", "Y"};
    static const char* const ps[] = {"Cross", "Circle", "Square", "Triangle"};
    static const char* const tokens[] = {"A", "B", "X", "Y", "L", "R", "ZL", "ZR"};
    static const char* const others[2][4] = {{"LB", "RB", "LT", "RT"}, {"L1", "R1", "L2", "R2"}};
    std::string source = text;
    if (style == 3) {  // sticks and D-pad by their keys
        static const char* const swaps[][2] = {
            {"Click and hold the Left Stick", "Hold the Right Mouse Button"},
            {"Click the Right Stick", "Click the Middle Button"},
            {"click the Right Stick", "click the Middle Button"},
            {"with the Right Stick", "with the Mouse"},
            {"Use the Right Stick", "Use the Mouse"},
            {"Press up on the D-pad", "Press the V Key"},
            {"Press down on the D-pad", "Press the T Key"},
        };
        for (const auto& s : swaps)
            if (const size_t at = source.find(s[0]); at != std::string::npos) source.replace(at, strlen(s[0]), s[1]);
    }
    static const char* const keys[8] = {"Ctrl Key", "R Key", "Space Bar", "Shift Key", "Q Key", "E Key",
                                        "F Key", "Left Mouse Button"};
    static const char* const bare_keys[8] = {"Ctrl", "R", "Space", "Shift", "Q", "E", "F", "Left Mouse"};
    std::string out;
    for (const char* p = source.c_str(); *p; p++) {
        const char* close = *p == '{' ? strchr(p, '}') : nullptr;
        if (!close) {
            out += *p;
            continue;
        }
        std::string token(p + 1, close);
        const bool bare = token == "a" || token == "y";
        if (bare) token = char(token[0] - 32);
        for (int i = 0; i < 8; i++) {
            if (token != tokens[i]) continue;
            if (style == 3) {
                out += bare || token == "L" || token == "R" ? bare_keys[i] : keys[i];
                continue;
            }
            std::string name = tokens[i];
            if (style && i < 4) name = style == 1 ? xbox[faces[i]] : ps[faces[i]];
            if (style && i >= 4) name = others[style - 1][i - 4];
            out += name;
            if (!bare && token != "L" && token != "R") out += " Button";
        }
        p = close;
    }
    return out;
}

struct File {
    uint32_t base, symbols, symbol_count;

    uint16_t ch(uint16_t word) const { return word < symbol_count ? ld16(symbols + word * 8 + 2) : 0; }
    uint16_t font(uint16_t word) const { return ld16(symbols + word * 8); }
    int find(uint16_t wanted_font, char c) const {
        for (uint32_t i = 0; i < symbol_count; i++)
            if (ch(uint16_t(i)) == uint8_t(c) && font(uint16_t(i)) == wanted_font) return int(i);
        return -1;
    }
};

// the recipe as message words; false if the font lacks a letter
bool build(const File& f, const Words& old, const char* recipe, Words& out) {
    uint16_t font = 0, space = 0xC;
    for (size_t i = 0; i + 1 < old.size(); i += 2) {
        if (old[i] < kEnd && old[i] < f.symbol_count) font = f.font(old[i]);
        if (old[i] == kSpace) space = old[i + 1];
    }
    auto icon = [&](int n) { out.insert(out.end(), {kIcon, uint16_t(n)}); };
    for (const char* p = recipe; *p; p++) {
        if (*p == '{') {
            const bool down = !strncmp(p, "{down}", 6), up = !strncmp(p, "{up}", 4);
            if (down || up) {  // the game's own D-pad animation; a key does not move
                out.insert(out.end(), {kAnim, 0});
                icon(sfz::button_style() == 3 ? (down ? 32 : 31) : 30);
                icon(down ? 32 : 31);
                out.insert(out.end(), {kAnimEnd, 0});
            } else
                icon(sfz::button_style() == 3 && atoi(p + 1) == 20 ? 29 : atoi(p + 1));
            p = strchr(p, '}');
        } else if (*p == '*') {
            size_t colon = old.size();
            for (size_t i = 0; i + 1 < old.size(); i += 2)
                if (old[i] < kEnd && f.ch(old[i]) == ':') colon = i;
            if (colon == old.size()) return false;
            out.insert(out.end(), old.begin() + colon, old.end());
        } else if (*p == ' ') {
            out.insert(out.end(), {kSpace, space});
        } else {
            int word = f.find(font, *p);
            // a font has only the letters its own file used: the subtitles' has no capital M
            if (word < 0 && isalpha(uint8_t(*p))) word = f.find(font, char(*p ^ 0x20));
            if (word < 0) return false;
            out.insert(out.end(), {uint16_t(word), 0});
        }
    }
    return true;
}

// a message line's words as text
std::string spelled_out(const File& f, const Words& words) {
    std::string out;
    for (size_t i = 0; i + 1 < words.size(); i += 2) {
        if (words[i] == kSpace) out += ' ';
        else if (words[i] < kEnd) out += char(f.ch(words[i]));
    }
    return out;
}

// the <> parts of one template line, from the player's line; false if it has no such word
bool compose(const std::string& pattern, const std::string& line, std::string& out) {
    std::vector<std::string> words;
    for (size_t at = 0; at < line.size();) {
        const size_t end = std::min(line.find(' ', at), line.size());
        if (end > at) words.push_back(line.substr(at, end - at));
        at = end + 1;
    }
    for (size_t i = 0; i < pattern.size(); i++) {
        if (pattern[i] != '<') {
            out += pattern[i];
            continue;
        }
        const size_t close = pattern.find('>', i);
        if (pattern[i + 1] == '>') {
            out += line;
        } else {
            unsigned from = 0, to = 0;
            const int got = sscanf(pattern.c_str() + i + 1, "%u-%u", &from, &to);
            if (got < 2) to = unsigned(words.size()) - 1;
            if (got < 1 || from > to || to >= words.size()) return false;
            for (unsigned w = from; w <= to; w++) out += (w > from ? " " : "") + words[w];
        }
        i = close;
    }
    return true;
}

// a line's words as the game shipped them, also when it has been rewritten already
struct Original {
    uint32_t ours;
    Words words;
};
std::map<uint32_t, Original> g_originals;  // by the line's address

Words line_words(uint32_t base, uint32_t line) {
    const uint32_t length = ld32(line + 8), text = base + ld32(line);
    const auto kept = g_originals.find(line);
    if (kept != g_originals.end() && kept->second.ours == text) return kept->second.words;
    Words words;
    if (length && length <= 512) {
        words.resize(length - 1);  // without the end mark
        for (uint32_t k = 0; k + 1 < length; k++) words[k] = ld16(text + k * 2);
    }
    return words;
}

bool rewrite(const File& f, const Words& old, const char* recipe, Words& out) {
    const char* arrow = strchr(recipe, '>');
    if (!arrow) return build(f, old, recipe, out);
    Words with;
    if (!build(f, old, arrow + 1, with)) return false;
    const bool gyro = !strncmp(recipe, "gyro", 4);
    bool changed = false;
    for (size_t i = 0; i + 1 < old.size(); i += 2) {
        if (gyro && old[i] == kAnim) {
            size_t end = i;
            bool pad = false;
            for (; end + 1 < old.size() && old[end] != kAnimEnd; end += 2) pad |= old[end] == kIcon && old[end + 1] == 250;
            if (pad) {
                out.insert(out.end(), with.begin(), with.end());
                changed = true;
                i = end;
                continue;
            }
        }
        if (!gyro && old[i] == kIcon && old[i + 1] == atoi(recipe)) {
            out.insert(out.end(), with.begin(), with.end());
            changed = true;
            continue;
        }
        out.insert(out.end(), {old[i], old[i + 1]});
    }
    return changed;
}

const char* recipe_for(const char* name) {
    int n;
    if (sfz::button_style() == 3 && sscanf(name, "PAU_CONTROLS_%d", &n) == 1) {  // keyboard and mouse labels
        if (n == 11) return "WASD Move";
        if (n == 15 || n == 20) return "Right click: Target view";
    }
    if (sfz::button_style() == 3 && sscanf(name, "HUD_MESS_GUIDE_%d", &n) == 1 && n < 500) {
        if (n % 100 == 0) return "Middle click*";  // recalibrate (the right click picture is target view's)
    }
    if (sscanf(name, "HUD_MESS_GUIDE_%d", &n) == 1 && n < 500) {
        for (const Rule& r : kGuides)
            if (r.n == n % 100) return r.recipe;
    } else if (sscanf(name, "PAU_CONTROLS_%d", &n) == 1) {
        for (const Rule& r : kPause)
            if (r.n == n) return r.recipe;
    }
    return nullptr;
}

// puts a line's new words in guest memory and points the line at them
void store(uint32_t base, uint32_t line, const Words& words) {
    static std::map<Words, uint32_t> stored;  // once each
    uint32_t& at = stored[words];
    if (!at) {
        at = mem::runtime_alloc(uint32_t(words.size()) * 2, 4);
        for (size_t i = 0; i < words.size(); i++) st16(at + uint32_t(i) * 2, words[i]);
    }
    g_originals[line] = {at, line_words(base, line)};
    st32(line, at - base);  // offsets are from the file; the sum wraps as the game adds it
    st32(line + 8, uint32_t(words.size()));
    st32(line + 12, uint32_t(words.size()));
}

// header: messages, count, symbols, count, four words, events, count
void apply(uint32_t base) {
    static const bool trace = getenv("WWHD_SFZ_PROMPTLOG") != nullptr;
    const uint32_t messages = base + ld32(base), count = ld32(base + 4);
    const File f{base, base + ld32(base + 8), ld32(base + 12)};
    const uint32_t events = base + ld32(base + 32), event_count = ld32(base + 36);
    if (count > 4000 || event_count > 4000 || f.symbol_count > 4000) return;
    std::map<uint32_t, std::string> names;
    for (uint32_t i = 0; i < event_count; i++) {
        const uint32_t e = events + i * 40;
        char name[33] = {};
        for (int k = 0; k < 32; k++) name[k] = char(ld8(e + 8 + k));
        names[ld32(e)] = name;
    }
    int done = 0;
    for (uint32_t m = 0; m < count; m++) {
        const uint32_t msg = messages + m * 16;
        const auto name = names.find(ld32(msg + 12));
        if (name == names.end() || ld32(msg + 4) != 1) continue;
        const char* recipe = recipe_for(name->second.c_str());
        const char* subtitle = nullptr;
        for (const Line& l : kSubtitles)
            if (name->second == l.name) subtitle = l.text;
        if (!recipe && !subtitle) continue;
        const uint32_t paragraph = base + ld32(msg);
        const uint32_t lines = ld32(paragraph + 4), first = base + ld32(paragraph);
        if (!lines || lines > 8) continue;

        std::vector<std::string> wanted;  // one recipe per line
        for (const char* p = subtitle ? subtitle : recipe;;) {
            const char* nl = strchr(p, '\n');
            wanted.emplace_back(p, nl ? size_t(nl - p) : strlen(p));
            if (!nl) break;
            p = nl + 1;
        }
        if (subtitle) {
            bool good = wanted.size() <= lines;
            for (size_t i = 0; good && i < wanted.size(); i++) {
                std::string text;
                good = compose(wanted[i], spelled_out(f, line_words(base, first + uint32_t(i) * 24)), text);
                wanted[i] = named(text.c_str());
            }
            if (!good) continue;
        }
        // a HUD or pause recipe is for a one-line message
        if (wanted.size() > lines || (!subtitle && lines != 1)) continue;

        std::vector<Words> built;
        bool changed = false;
        for (size_t i = 0; i < wanted.size(); i++) {
            const uint32_t line = first + uint32_t(i) * 24;
            const Words old = line_words(base, line);
            if (old.empty()) break;
            Words now;
            if (!rewrite(f, old, wanted[i].c_str(), now)) break;
            changed |= now != old;
            now.push_back(kEnd);
            built.push_back(std::move(now));
        }
        if (built.size() != wanted.size()) {
            if (trace) LOG("[sfz] prompt %s kept: not rewritable in its font", name->second.c_str());
            continue;
        }
        if (!changed && lines == wanted.size()) continue;
        for (size_t i = 0; i < built.size(); i++) store(base, first + uint32_t(i) * 24, built[i]);
        st32(paragraph + 4, uint32_t(built.size()));
        if (trace) {
            std::string text;
            for (const Words& w : built) text += (text.empty() ? "" : " / ") + spelled_out(f, w);
            LOG("[sfz] prompt %s: %s", name->second.c_str(), text.c_str());
        }
        done++;
    }
    if (done) LOG("[sfz] %d control prompts rewritten", done);
}

}  // namespace

// binds a message file: r4 is the .mcd
extern "C" void hook_028E5CE4(Cpu* c) {
    static const bool retail = getenv("WWHD_SFZ_RETAIL") != nullptr;
    if (!retail && c->r[4]) apply(c->r[4]);
    f_028E5CE4_orig(c);
}
