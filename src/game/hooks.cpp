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
}
