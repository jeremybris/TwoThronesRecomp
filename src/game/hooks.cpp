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
    app::FreeTitleRate();
    uint32_t screen = R32(0x92A5C4);
    const float twice = float(rate * 2);
    std::memcpy(HostPtr(0x92A5C4), &twice, 4);
    LOG_FIRST(1, "game: the time step follows the frame time (first: 1/%.0f s)", rate);
    __imp__sub_000DB340(ctx, base);
    W32(0x92A5C4, screen);
    StepPictureClock();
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
