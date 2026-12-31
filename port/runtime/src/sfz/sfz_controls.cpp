// The control layout of this port, applied where the game reads the pad for the player's vehicle
// (025017a8, PlayerInputMgr). Buttons are moved by rewriting the pad record for that one call and
// then restoring it, so menus keep the game's own buttons. Boost, brake and tilt have no action of
// their own in the game, only an axis, so the game's stick read (024ff1ec) takes that axis from
// the buttons instead. WWHD_SFZ_RETAIL=1 turns it off; WWHD_SFZ_PADLOG=1 logs each change.
//
//   ZL bomb            ZR part way: rapid fire; all the way: hold, release to fire
//   L / R tilt (twice: barrel roll)      Y boost   A brake   X somersault   B U-turn
//   right stick aim, click for gyro aim
//   left stick move, click for target view          D-pad down: transform, up: switch view
//   right stick click: re-centre the aim           D-pad left: gyro aim on and off
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "../input.h"
#include "../input_map.h"
#include "../motion/motion.h"
#include "../runtime.h"
#include "sfz_input.h"

extern "C" void f_025017A8_orig(Cpu* c);
extern "C" void f_023A2938_orig(Cpu* c);
extern "C" void f_023A2C5C_orig(Cpu* c);
extern std::atomic<uint64_t> g_sfz_steps;

namespace {

extern "C" void f_024FF1EC_orig(Cpu* c);

// button bits of the engine's pad record (027af204)
enum : uint32_t {
    kDpadLeft = 1, kDpadDown = 4, kDpadUp = 8, eMinus = 0x200,
    eA = 0x10, eB = 0x20, eX = 0x40, eY = 0x80, eL = 0x400, eZL = 0x800, eStickL = 0x1000,
    eR = 0x2000, eZR = 0x4000, eStickR = 0x8000,
    // the left stick as buttons is 0x10000..0x80000; the right stick:
    eRLeft = 0x100000, eRRight = 0x200000, eRDown = 0x400000, eRUp = 0x800000,
};
constexpr uint32_t kRecords = 0x1017D8B0, kRecordSize = 0x130;
constexpr float kStickScale = 0.001f;  // the record's sticks run to +-1000 (024ff1ec)
constexpr uint32_t kRightX = 0x18, kRightY = 0x1C, kTriggerL = 0x20, kTriggerR = 0x24;

constexpr float kHalf = 0.15f, kFull = 0.95f;  // ZR travel
constexpr uint32_t kRapidPeriod = 8;           // updates per shot while part way (4 held, 4 not)

// the record 024ef93c picks: the first of the five whose controller type is the GamePad's
uint32_t pad_record() {
    for (uint32_t i = 0; i < 5; i++)
        if (!ld32(kRecords + i * kRecordSize + 0x2C)) return kRecords + i * kRecordSize;
    return kRecords;
}

struct Trigger {
    bool pulled_fully = false;  // until ZR is let go, no rapid fire after a full pull
    uint32_t tick = 0;
    bool update(float travel, bool digital) {
        if (travel < kHalf) {
            pulled_fully = false;
            tick = 0;
            return digital;  // keys, and pads whose triggers are switches
        }
        if (travel >= kFull) {
            pulled_fully = true;
            return true;
        }
        return !pulled_fully && tick++ % kRapidPeriod < kRapidPeriod / 2;
    }
};

// Aim: the right stick's position is the reticle's position, so letting go recentres it, and full
// deflection reaches the edge of the picture. Between the dead zone and full deflection the reach
// grows on a curve, so small pushes make small moves. WWHD_SFZ_STICK=deadzone,curve tunes both
// (curve 1 is linear, higher is finer near the centre). The game keeps its motion aim as two 16-bit angles
// (0x10000 a turn) in PlayerInputMgr. With gyro aim on, the stick adds to what the game made of the
// motion; with it off, the stick is all. The angles at the edges were worked out from captures:
// 25 degrees moved the reticle 138 of 640 pixels sideways, 15 degrees 81 of 360 up.
// WWHD_SFZ_AIM=pitch,yaw overrides them (degrees).
constexpr uint32_t kAimPitch = 0x1E8, kAimYaw = 0x1EA;
constexpr float kFullStick = 0.95f;  // worn sticks do not quite reach 1
constexpr float kFollow = 0.25f;     // part of the remaining distance the reticle covers each update
constexpr int64_t kSpringDelay = 150;  // ms at rest before the reticle springs back: a stick crossing
                                       // the centre to change direction does not start it
// In cockpit view the right stick and the mouse aim as moving the GamePad does: the view turns
// where pushed and stays there. In the chase view the reticle sits where the stick is held and
// comes back to the middle when it is let go; the mouse leaves it where it is.
constexpr uint32_t kViews = 0x101E5B30, kViewsSwapped = 0x1000;  // the cockpit on the TV (02761ec4)
constexpr float kTurnYaw = 90.0f, kTurnPitch = 60.0f;           // stick: degrees a second at full tilt
constexpr float kTopPitch = 80.0f;                              // short of straight up and down
float g_turn_x = 0, g_turn_y = 0;                               // degrees turned, right and up
std::atomic<float> g_over_x{0}, g_over_y{0};                    // mouse travel not yet turned, in edges
std::atomic<bool> g_cockpit{false};
std::atomic<bool> g_stick_aim{false};  // the chase view's reticle is the stick's, not the mouse's
std::atomic<int64_t> g_chase_ms{0};  // when a chase camera last ran: none means a cockpit screen
std::atomic<bool> g_order{false};  // "sight your teammates" is showing: turn all the way, any view


// the mouse's share of the aim, -1..1 to the edges: it stays where it is left
std::atomic<float> g_mouse_x{0}, g_mouse_y{0};
void centre_aim() {
    g_mouse_x = 0;
    g_mouse_y = 0;
    g_over_x = 0;
    g_over_y = 0;
    g_turn_x = 0;
    g_turn_y = 0;
}
std::atomic<int64_t> g_flight_ms{-100000};
std::atomic<bool> g_keyboard{true};

int64_t now_ms() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

struct Aim {
    int16_t gyro_pitch = 0, gyro_yaw = 0;  // the game's own angles, without the stick's

    // before the game's update: give it back its own angles
    void before(uint32_t mgr) {
        st16(mgr + kAimPitch, uint16_t(gyro_pitch));
        st16(mgr + kAimYaw, uint16_t(gyro_yaw));
    }

    void after(uint32_t mgr, float sx, float sy, bool gyro) {
        static float pitch = 26.0f, yaw = 44.0f;
        static const bool set = [] {
            const char* e = getenv("WWHD_SFZ_AIM");
            return e && sscanf(e, "%f,%f", &pitch, &yaw) == 2;
        }();
        (void)set;
        static float dead = 0.08f, curve = 2.0f;
        static const bool tuned = [] {
            const char* e = getenv("WWHD_SFZ_STICK");
            return e && sscanf(e, "%f,%f", &dead, &curve) == 2;
        }();
        (void)tuned;
        const float length = std::hypot(sx, sy);
        // Some training screens show the cockpit without swapping the views, with no chase camera.
        const bool cockpit = (ld32(kViews) & kViewsSwapped) != 0 || g_order || now_ms() - g_chase_ms > 500;
        static int64_t then = 0;
        const int64_t now = now_ms();
        const float seconds = std::clamp(float(now - then) / 1000.0f, 0.0f, 0.05f);  // a pause turns nothing
        then = now;
        float over_x = g_over_x.exchange(0), over_y = g_over_y.exchange(0);
        g_cockpit = cockpit;
        float push_x = 0, push_y = 0;  // the stick's speed, -1..1
        if (length > dead) {
            const float reach = std::pow(std::min((length - dead) / (kFullStick - dead), 1.0f), curve);
            push_x = sx / length * reach;
            push_y = sy / length * reach;
        }
        if (cockpit) {
            // a reticle left off centre in the chase view becomes a turn
            over_x += g_mouse_x.exchange(0);
            over_y += g_mouse_y.exchange(0);
            g_turn_x = std::remainder(g_turn_x + push_x * kTurnYaw * seconds + over_x * yaw, 360.0f);
            g_turn_y = std::clamp(g_turn_y + push_y * kTurnPitch * seconds + over_y * pitch, -kTopPitch, kTopPitch);
        } else {
            g_turn_x = g_turn_y = 0;
            static int64_t pushed = 0;  // when the stick was last off centre
            if (length > dead) {
                g_stick_aim = true;
                pushed = now;
            }
            if (g_stick_aim && (length > dead || now - pushed >= kSpringDelay)) {
                // the stick moves in a circle, the picture is a rectangle: stretch so corners are reached
                const float most = std::max(std::fabs(push_x), std::fabs(push_y));
                const float stretch = most ? std::hypot(push_x, push_y) / most : 0.0f;
                const float to_x = std::clamp(push_x * stretch, -1.0f, 1.0f);
                const float to_y = std::clamp(push_y * stretch, -1.0f, 1.0f);
                g_mouse_x = g_mouse_x + (to_x - g_mouse_x) * kFollow;
                g_mouse_y = g_mouse_y + (to_y - g_mouse_y) * kFollow;
                if (length <= dead && std::fabs(g_mouse_x) < 0.002f && std::fabs(g_mouse_y) < 0.002f) {
                    g_mouse_x = 0;
                    g_mouse_y = 0;
                    g_stick_aim = false;
                }
            }
        }
        const float x = g_mouse_x, y = g_mouse_y;  // the reticle, -1..1 to the edges
        gyro_pitch = gyro ? int16_t(ld16(mgr + kAimPitch)) : 0;
        gyro_yaw = gyro ? int16_t(ld16(mgr + kAimYaw)) : 0;
        constexpr float kPerDegree = 65536.0f / 360.0f;
        const float up = gyro_pitch / kPerDegree + y * pitch + g_turn_y;
        const float left = gyro_yaw / kPerDegree - x * yaw - g_turn_x;
        // The cockpit view goes all the way round, as with the GamePad. The chase view's reticle
        // stops at the edges of the picture, motion and stick together.
        const float top = cockpit ? kTopPitch : pitch;
        const float side_up = std::clamp(up, -top, top);
        const float side_left = cockpit ? std::remainder(left, 360.0f) : std::clamp(left, -yaw, yaw);
        st16(mgr + kAimPitch, uint16_t(int32_t(side_up * kPerDegree)));
        st16(mgr + kAimYaw, uint16_t(int32_t(side_left * kPerDegree)));  // positive is left
    }
};

// D-pad left: gyro aim on and off
bool toggle_gyro() {  // true when it has just been switched on
    motion::Settings m = motion::settings();
    m.source = m.source == motion::kOff ? motion::kController : motion::kOff;
    motion::set_settings(m);
    LOG("[sfz] gyro aim %s", m.source == motion::kOff ? "off" : "on");
    return m.source != motion::kOff;
}

// while the player's input update runs: the record it reads, and the tilt and boost/brake axis
uint32_t flight_record = 0;
float tilt = 0, thrust = 0;

uint32_t translate(uint32_t in, bool fire) {
    uint32_t out = in & ~(eA | eB | eX | eY | eL | eZL | eStickL | eR | eZR | eStickR |
                          eRLeft | eRRight | eRDown | eRUp | kDpadDown | kDpadUp | kDpadLeft);
    out |= in & (eB | eX);
    if (in & eZL) out |= eR;            // bomb
    if (in & eStickL) out |= eZL;       // target view
    if (in & kDpadDown) out |= eA;      // transform
    if (in & kDpadUp) out |= eMinus;     // switch between the chase and cockpit views
    if (fire) out |= eZR;
    return out;
}

}  // namespace

namespace sfz {
bool flight_active() { return now_ms() - g_flight_ms < 300; }

void add_mouse(float dx, float dy) {
    static const float edge = [] {  // pixels of mouse travel from the middle to the edge
        const char* e = getenv("WWHD_SFZ_MOUSE");
        return e && atof(e) > 0 ? float(atof(e)) : 500.0f;
    }();
    if (g_cockpit) {
        g_over_x = g_over_x + dx / edge;
        g_over_y = g_over_y - dy / edge;
        return;
    }
    g_stick_aim = false;
    g_mouse_x = std::clamp(g_mouse_x + dx / edge, -1.0f, 1.0f);
    g_mouse_y = std::clamp(g_mouse_y - dy / edge, -1.0f, 1.0f);
}

void note_device(bool keyboard) { g_keyboard = keyboard; }
bool keyboard_last() { return g_keyboard; }
}  // namespace sfz

// the HUD's order message: shown while +0x1b0 is not zero
extern "C" void hook_023A2938(Cpu* c) {
    const bool on = ld32(c->r[3] + 0x1B0) != 0;
    if (on != g_order.exchange(on)) LOG("[sfz] sighting order %s", on ? "shown" : "gone");
    f_023A2938_orig(c);
}

// its owner going away
extern "C" void hook_023A2C5C(Cpu* c) {
    g_order = false;
    f_023A2C5C_orig(c);
}

// r4 receives the stick at r5, filtered
extern "C" void hook_024FF1EC(Cpu* c) {
    const uint32_t out = c->r[4], stick = c->r[5];
    f_024FF1EC_orig(c);
    if (flight_record && stick == flight_record + kRightX) {
        stf32(out + 0, tilt);
        stf32(out + 4, thrust);
    }
}

extern "C" void hook_025017A8(Cpu* c) {
    static const bool retail = getenv("WWHD_SFZ_RETAIL") != nullptr;
    static const bool log = getenv("WWHD_SFZ_PADLOG") != nullptr;
    const uint32_t record = pad_record();
    if (retail || !ld32(record + 0x28)) {
        f_025017A8_orig(c);
        return;
    }
    const uint32_t mgr = c->r[3];
    g_sfz_steps++;
    // a new flight starts with the reticle in the middle
    if (now_ms() - g_flight_ms > 2000) {
        centre_aim();
    }
    g_flight_ms = now_ms();
    uint32_t saved[10];
    for (uint32_t i = 0; i < 10; i++) saved[i] = ld32(record + i * 4);

    float host[input_map::kPadCount] = {};
    input::host_controller_values(host);
    static Trigger trigger;
    static uint32_t last = 0;
    const uint32_t in = saved[0];
    const float aim_x = ldf32(record + kRightX) * kStickScale, aim_y = ldf32(record + kRightY) * kStickScale;
    const uint32_t out = translate(in, trigger.update(host[input_map::kPadRT], (in & eZR) != 0));
    tilt = float((in & eR) != 0) - float((in & eL) != 0);
    thrust = float((in & eA) != 0) - float((in & eY) != 0);  // the axis: + brakes, - boosts

    // right stick click: the aim back to the middle, motion aim recalibrated (the game's Y, 027af204)
    static bool clicked = false;
    const bool recentre = (in & eStickR) && !clicked;
    clicked = (in & eStickR) != 0;
    if (recentre) centre_aim();
    // D-pad left: gyro aim on and off; switching on centres it on how the controller is held now
    static bool left = false;
    const bool recalibrate = (in & kDpadLeft) && !left && toggle_gyro();
    left = (in & kDpadLeft) != 0;
    const uint32_t extra = recalibrate || recentre ? eY : 0;
    st32(record + 0x00, out | extra);
    st32(record + 0x04, (out & ~last) | extra);  // pressed
    st32(record + 0x08, last & ~out);  // released
    stf32(record + kRightX, 0);  // the right stick is aim, the game gets none of it
    stf32(record + kRightY, 0);
    stf32(record + kTriggerL, (out & eZL) ? 1.0f : 0.0f);
    stf32(record + kTriggerR, (out & eZR) ? 1.0f : 0.0f);
    static Aim aim;
    aim.before(mgr);
    flight_record = record;
    f_025017A8_orig(c);
    flight_record = 0;
    for (uint32_t i = 0; i < 10; i++) st32(record + i * 4, saved[i]);
    aim.after(mgr, aim_x, aim_y, motion::settings().source != motion::kOff);

    if (log) {
        static uint32_t last_in = 0;
        if (in != last_in || out != last)
            LOG("[sfz] pad %08X -> %08X tilt %.0f thrust %.0f; game has %.2f %.2f, actions %08X", in, out, tilt, thrust,
                ldf32(mgr + 0x34), ldf32(mgr + 0x38), ld32(mgr + 0x40));
        last_in = in;
    }
    if (log) {
        static uint32_t calls = 0;
        if (calls++ % 120 == 0)
            LOG("[sfz] aim angles %d %d %d", int16_t(ld16(mgr + 0x1E8)), int16_t(ld16(mgr + 0x1EA)), int16_t(ld16(mgr + 0x1EC)));
    }
    last = out;
}

// the chase cameras' updates: only note that one is running
#define SFZ_CHASE_CAMERA(a) \
    extern "C" void f_##a##_orig(Cpu* c); \
    extern "C" void hook_##a(Cpu* c) { g_chase_ms = now_ms(); f_##a##_orig(c); }
SFZ_CHASE_CAMERA(0217DDC4)
SFZ_CHASE_CAMERA(0218170C)
SFZ_CHASE_CAMERA(02183348)
SFZ_CHASE_CAMERA(02184998)
SFZ_CHASE_CAMERA(02189E18)
SFZ_CHASE_CAMERA(0218BC6C)
SFZ_CHASE_CAMERA(0218EA5C)
SFZ_CHASE_CAMERA(0218FCCC)
SFZ_CHASE_CAMERA(02191618)
SFZ_CHASE_CAMERA(02192424)
SFZ_CHASE_CAMERA(02193EB0)
