#pragma once

#include <cstddef>
#include <cstdint>

// What the panel shows, in its four real greys: two bits a point, in two planes laid out like the frame. The frame itself
// has only black and white, and the greys pass through it on their way to the panel. Kept for the picture of the screen
// that the phone and the PC get. Only touched while the screen is locked.
namespace seengreys {

void begin(bool absolute, size_t rowBytes, size_t rows);  // greys are about to come
void plane(bool low, const uint8_t* points, size_t y, size_t count, size_t rowBytes, size_t rows);
void done(const uint8_t* frame, bool inverted);  // they are on the panel, and the frame is black and white again
void gone();                                      // the whole panel was drawn in black and white
void part(const uint8_t* frame, bool inverted, size_t x, size_t y, size_t width, size_t height);  // only this part was

// Null when there are no greys. low + 2 * high: 0 black, 1 dark, 2 light, 3 white.
const uint8_t* low();
const uint8_t* high();

}  // namespace seengreys
