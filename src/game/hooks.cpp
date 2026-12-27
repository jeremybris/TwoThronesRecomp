// Hooks for default.xbe. A strong definition replaces the recompiled function at that address, for example:
//
// #include "xdk/hle.h"
//
// X86_EXTERN_FUNC(__imp__sub_00012345);
// X86_FUNC(sub_00012345) {
//     __imp__sub_00012345(ctx, base);  // the original
// }

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "../common/wide.h"
#include "app/app.h"
#include "core/log.h"
#include "xdk/hle.h"

using namespace kernel;

// [[hook]] at 0x2ACD1 in config/game.toml: where the movie player checks whether to use the video overlay (4:3 mode).
// True jumps to the texture path, which the widescreen mode always takes.
bool NoMovieOverlay(X86Context&, uint8_t*) { return true; }

// ---- the game's time step follows the real frame time (after the Warrior Within port)
// sub_000DB340 runs once a frame and sets the engine's time step (0x937EF8, microseconds; 0x5F0758, seconds). In
// menus the step is measured. During play the game sets 0x921D0C and the step is fixed instead: 1 / (the float at
// 0x92A5C4, the screen's 60, as an integer, halved), so 1/30 s whatever the frame took, and the game would run as
// many times faster as the PC draws more than 30 frames a second. Here that float is set before each call so the
// fixed step is the time the last frame took: a whole number of frames a second (all that code can express), the
// rounding carried to the next frame. With that the game no longer needs the console's 30 frames a second, so the
// runtime's hold on it is lifted and the frame rate limit of the settings decides. POP3_FIXED_STEP=1 leaves the
// console's step and pace.
namespace {

// true for the frame that begins a new 1/30 s of game time: every frame at the console's pace
bool g_picture_tick = true;
// how many frames the game draws where the console drew one: 1 at the console's pace or below it
float g_frames_per_console_frame = 1;
// XBE_PERF: frames, and how often the picture block ran and was held, in the last second
uint32_t g_picture_frames = 0, g_picture_ran = 0, g_picture_held = 0;

void StepPictureClock() {
    static float time = 0;
    float step;
    std::memcpy(&step, HostPtr(0x5F0758), 4);  // the step just set, in seconds
    if (!(step > 0)) step = 0;
    constexpr float kPicture = 1.0f / 30;
    time += std::min(step, kPicture);
    g_picture_tick = time >= kPicture - 1e-4f;
    if (g_picture_tick) time = std::max(time - kPicture, 0.0f);
    static const bool perf = std::getenv("XBE_PERF") != nullptr;
    if (!perf) return;
    using clock = std::chrono::steady_clock;
    static clock::time_point at = clock::now();
    g_picture_frames++;
    if (clock::now() - at < std::chrono::seconds(1)) return;
    at = clock::now();
    if (g_picture_ran || g_picture_held)
        LOGI("game: particle pictures in %u frames: turned for %u particles, held for %u", g_picture_frames,
             g_picture_ran, g_picture_held);
    g_picture_frames = g_picture_ran = g_picture_held = 0;
}

}  // namespace

X86_EXTERN_FUNC(__imp__sub_000DB340);
X86_FUNC(sub_000DB340) {
    static const bool fixed = std::getenv("POP3_FIXED_STEP") != nullptr;
    if (fixed) return __imp__sub_000DB340(ctx, base);
    using clock = std::chrono::steady_clock;
    static clock::time_point last{};
    static double smooth = 1.0 / 30, carry = 0;
    const clock::time_point now = clock::now();
    double took = last.time_since_epoch().count() ? std::chrono::duration<double>(now - last).count() : 1.0 / 30;
    last = now;
    took = std::min(std::max(took, 1.0 / 1000), 1.0 / 15);  // a slow frame slows the game, as on the console
    // the measured time wobbles by a fraction of a millisecond around the screen's steady frames: smoothed, or the
    // motion would wobble with it; a real change of rate is taken at once
    if (std::fabs(took - smooth) > smooth * 0.4) smooth = took;
    else smooth += (took - smooth) * 0.1;
    const double want = smooth + carry * 0.05;
    const double rate = std::min(std::max(std::round(1.0 / want), 15.0), 1000.0);
    carry = std::min(std::max(carry + took - 1.0 / rate, -0.1), 0.1);
    g_frames_per_console_frame = float(std::max(rate / 30, 1.0));
    app::FreeTitleRate();
    uint32_t screen = R32(0x92A5C4);
    const float twice = float(rate * 2);
    std::memcpy(HostPtr(0x92A5C4), &twice, 4);
    LOG_FIRST(1, "game: the time step follows the frame time (first: 1/%.0f s)", rate);
    __imp__sub_000DB340(ctx, base);
    W32(0x92A5C4, screen);
    StepPictureClock();
}

// ---- ropes and chains (after the Warrior Within port)
// Object modifier type 0x14: links of a fixed length, moved by sub_00074DA0 once a frame. Amounts in it were set for
// 30 frames a second:
// - a rope that hangs free takes a whole 1/30 s step every frame (sub_00075C70 sets 0x921C0C, for which sub_00076370
//   ignores the time step it is given): it moved as many times too fast as there are frames to the console's one;
// - the damping (+0x20, a share of the speed) is taken off once a frame, so a swinging rope stopped too soon;
// - the pull that keeps the end below the prince's hands straight is multiplied by the time step (0x5AAA14 is its
//   strength), and the step comes in again when the pull moves the rope: the end whipped about, hardly held;
// - a push (sub_0041A5D0) is a force that lasts one frame, so a short frame made it weak.
// Each is set here for the frames there are. At 30 frames a second or fewer nothing changes. The rate counts, not the
// time step, which the game also shortens for slow motion: that stays as on the console.
namespace {

void SetFloat(uint32_t va, float v) { std::memcpy(HostPtr(va), &v, 4); }

float GetFloat(uint32_t va) {
    float v;
    std::memcpy(&v, HostPtr(va), 4);
    return v;
}

}  // namespace

X86_EXTERN_FUNC(__imp__sub_00074DA0);
X86_FUNC(sub_00074DA0) {
    constexpr uint32_t kPull = 0x5AAA14;
    const float frames = g_frames_per_console_frame;
    const uint32_t rope = R32(R32(ctx.esp + 4) + 0xC);
    if (frames <= 1 || !rope) return __imp__sub_00074DA0(ctx, base);
    const float damping = GetFloat(rope + 0x20), pull = GetFloat(kPull);
    if (damping > 0 && damping < 1) SetFloat(rope + 0x20, 1 - std::pow(1 - damping, 1 / frames));
    SetFloat(kPull, pull * frames);
    LOG_FIRST(1, "game: ropes set for %.1f frames to the console's one (damping %.3f)", frames, damping);
    __imp__sub_00074DA0(ctx, base);
    SetFloat(rope + 0x20, damping);
    SetFloat(kPull, pull);
}

// moves the links by the step in xmm2, or by 1/30 s when 0x921C0C is set
X86_EXTERN_FUNC(__imp__sub_00076370);
X86_FUNC(sub_00076370) {
    constexpr uint32_t kWholeStep = 0x921C0C;
    const float frames = g_frames_per_console_frame;
    if (frames > 1 && R32(kWholeStep)) {
        W32(kWholeStep, 0);
        ctx.xmm[2].f[0] = 1 / (30 * frames);
    }
    __imp__sub_00076370(ctx, base);
}

// pushes the rope of the object in eax by the vector at [esp+4], scaled for the call and put back
X86_EXTERN_FUNC(__imp__sub_0041A5D0);
X86_FUNC(sub_0041A5D0) {
    // Three callers push once, as the prince starts to sway the rope. The fourth (it returns to 0x33ECA4) gives a small
    // push in a random direction every 11 frames while he hangs on it: more frames bring more of them, and pushes in
    // random directions add up as the square root of their number.
    const float frames = g_frames_per_console_frame;
    const float scale = R32(ctx.esp) == 0x33ECA4 ? std::sqrt(frames) : frames;
    const uint32_t push = R32(ctx.esp + 4);
    float was[3];
    std::memcpy(was, HostPtr(push), sizeof(was));
    for (uint32_t i = 0; i < 3; i++) SetFloat(push + i * 4, was[i] * scale);
    __imp__sub_0041A5D0(ctx, base);
    std::memcpy(HostPtr(push), was, sizeof(was));
}

// ---- particle sprites change picture 30 times a second (after the Warrior Within port)
// The particle update (sub_0042E0B0) moves each particle by the time that passed, but turns a sprite to the next
// picture of its sheet by calls: a count per particle rises each call, and at the emitter's delay the picture
// changes, at once with no delay. That was 30 calls a second; here it is one a frame, and the flames of the title
// screen ran through their pictures several times too fast. The [[hook]] sits at the head of that block (0x42E57C)
// and skips it (to 0x42E6CE) except on the frames that begin a new 1/30 s of game time, where it runs as on the
// console. POP3_FAST_PICTURES=1 leaves the block alone (test aid).
bool ParticlePictureHeld(X86Context&, uint8_t*) {
    static const bool off = std::getenv("POP3_FAST_PICTURES") != nullptr;
    const bool held = !off && !g_picture_tick;
    (held ? g_picture_held : g_picture_ran)++;
    return held;
}

// ---- the features shared by the three ports (src/common/extras.h, src/common/wide.h)
namespace extras {
static bool Centred(uint32_t slot) { return (slot >= 0x19 && slot <= 0x1D) || slot == 0x30 || slot == 0x31 || slot == 0x55; }
const Game kGame = {
    .view = 0x922164, .cam = 0xE0, .held = 0x921D34, .playing = 0x92171C, .loop = 0x599DC0,
    .slots = 0x5A, .centred = Centred, .stretched = false, .edge = 270, .margin = 10, .stick_from = 0.45f,
};
const WideGame kWide = {.flag = 0x92A5C8, .shapes = 0x5A2620, .hud_angle = 0x586004, .hud_scale = 0x586000};
}  // namespace extras

// sub_00048330 sets a view up for drawing: the camera at edi is copied into the view, then its projection is set
X86_EXTERN_FUNC(__imp__sub_00048330);
X86_FUNC(sub_00048330) { extras::SetUpView(ctx, base, ctx.edi, __imp__sub_00048330); }
// the projection, the camera at [esp+4], and the culling planes, the camera in esi
X86_EXTERN_FUNC(__imp__sub_000C8DA0);
X86_FUNC(sub_000C8DA0) { extras::Project(ctx, base, __imp__sub_000C8DA0); }
X86_EXTERN_FUNC(__imp__sub_00424FB0);
X86_FUNC(sub_00424FB0) { extras::Planes(ctx, base, __imp__sub_00424FB0); }

// sub_0001F0F0 runs once a frame while a film plays, and asks sub_000D8540 (button in ecx, pad in edx) whether A or
// Start was pressed, or B in the films seen from the game's extras. With "Hold to skip films" the answer is whether
// one was held long enough.
X86_EXTERN_FUNC(__imp__sub_0001F0F0);
X86_FUNC(sub_0001F0F0) {
    extras::MovieFrame();
    __imp__sub_0001F0F0(ctx, base);
}
X86_EXTERN_FUNC(__imp__sub_000D8540);
X86_FUNC(sub_000D8540) {
    const uint32_t asked_from = R32(ctx.esp);
    if (extras::g_hold_to_skip && (asked_from == 0x1F314 || asked_from == 0x1F324 || asked_from == 0x1F34C)) {
        Return(ctx, extras::SkipAnswer() ? 1 : 0, 0);
        return;
    }
    __imp__sub_000D8540(ctx, base);
}

// sub_00444E20 draws the HUD: 90 elements at +0x14 of the group in its first argument, all with the opacity at +0x10,
// which the game moves to fade the HUD in and out. For the call it is scaled by the opacity of the settings.
uint32_t g_hud_opacity = 100;  // %, 100 the game's own
X86_EXTERN_FUNC(__imp__sub_00444E20);
X86_FUNC(sub_00444E20) {
    const uint32_t group = R32(ctx.esp + 4);
    if (!group) return __imp__sub_00444E20(ctx, base);
    const uint32_t was = R32(group + 0x10), percent = std::min(g_hud_opacity, 100u);
    if (percent < 100) {
        float own;
        std::memcpy(&own, &was, 4);
        own = std::clamp(own, 0.0f, 1.0f) * float(percent) / 100.0f;
        std::memcpy(HostPtr(group + 0x10), &own, 4);
    }
    extras::DrawHud(ctx, 0x442C80);
    if (percent < 100) W32(group + 0x10, was);
}

// the level is loaded, and the main thread waits for the loading screen's thread to end
X86_EXTERN_FUNC(__imp__sub_000C2520);
X86_FUNC(sub_000C2520) { extras::LoadingDone(ctx, base, __imp__sub_000C2520); }

// a stick as the scripts read it, -1 to 1 across and up, to [esi]
X86_EXTERN_FUNC(__imp__sub_000D7BC0);
X86_FUNC(sub_000D7BC0) { extras::StickValue(ctx, base, ctx.esi, 0x5DE5DC, __imp__sub_000D7BC0); }

// sub_002CCD90 takes its argument off what is left of a weapon and says whether it is worn out. A mod that makes weapons
// last (game_info.cpp) has it take nothing.
extern bool g_weapons_last;
X86_EXTERN_FUNC(__imp__sub_002CCD90);
X86_FUNC(sub_002CCD90) {
    if (g_weapons_last) {
        W32(ctx.esp + 4, 0);
        LOG_FIRST(3, "mods: a weapon struck and took no wear");
    }
    __imp__sub_002CCD90(ctx, base);
}

// Finishing moves cut enemies apart, but not on a European console (0x599EE8, its region: 1 there, else 0) and never
// enemies of kinds 4 and 8. "Restore enemy dismemberment" (game_info.cpp) has it so for all of them everywhere: these
// stand where the built-in scripts do what the mod's versions do otherwise, by [[hook]] in config/game.toml. The mod's
// one change that is not to a script, which of a guard's movements count, comes from its file.
extern bool g_dismember;
bool DismemberEax(X86Context& ctx, uint8_t*) {  // the region, read to eax
    if (g_dismember) ctx.eax = 0;
    return g_dismember;
}
bool DismemberEsi(X86Context& ctx, uint8_t*) {  // the region, read to esi
    if (g_dismember) ctx.esi = 0;
    return g_dismember;
}
bool DismemberKind4(X86Context& ctx, uint8_t*) {  // edi: the kind left whole, for the whole function
    if (g_dismember) ctx.edi = ~0u;
    return g_dismember;
}
bool DismemberKind8(X86Context&, uint8_t*) { return g_dismember; }  // past the test for the kind left whole
void DismemberSides(X86Context& ctx, uint8_t*) {  // two arguments, just pushed, the other way round
    if (g_dismember) {
        const uint32_t first = R32(ctx.esp);
        W32(ctx.esp, R32(ctx.esp + 4));
        W32(ctx.esp + 4, first);
    }
}
void DismemberLog(X86Context&, uint8_t*) { LOG_FIRST(8, "an enemy is cut apart"); }  // where the part cut off is made
