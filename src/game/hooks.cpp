// Hooks for default.xbe. A strong definition replaces the recompiled function at that address, for example:
//
// #include "xdk/hle.h"
//
// X86_EXTERN_FUNC(__imp__sub_00012345);
// X86_FUNC(sub_00012345) {
//     __imp__sub_00012345(ctx, base);  // the original
// }

#include "xdk/hle.h"

// [[hook]] at 0x2ACD1 in config/game.toml: where the movie player checks whether to use the video overlay (4:3 mode).
// True jumps to the texture path, which the widescreen mode always takes.
bool NoMovieOverlay(X86Context&, uint8_t*) { return true; }
