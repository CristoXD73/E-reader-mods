#pragma once

class GfxRenderer;

// The edge of the screen gives way where a side button is pressed, as on an iPhone. Every pass of the main loop.
namespace buttondent {
void tick(GfxRenderer& renderer);
// As if the button was held for a moment; for trying it from the PC. left: the button on the left.
void press(bool left);
}  // namespace buttondent