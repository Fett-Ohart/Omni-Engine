// The TyraX Omni start animation (resources/boot-logo/tyrax-omni.*), built
// into a PC program so there is no file to go missing.
//
// Call it once from Game::init(), before the slow work. Any key, mouse button
// or controller button skips it. TYRA_PC_NO_LOGO=1 leaves it out.
#pragma once

#include <tyra>

namespace BootAnimation {

void play(Tyra::Engine* engine);

}  // namespace BootAnimation
