// Lines drawn into the pixels of a surface, as the game's line object draws
// them: antialiased, alpha-blended, and optionally dashed. A pen holds its own
// colour, width and dash; nothing is current in the platform, so every call
// names its pen. Every call with pen 0 does nothing.
//
// A pen is a number, as the game keeps it in a 32-bit field.
#pragma once

#include "platform/surface.h"

#include <cstdint>

namespace platform::lines {

using Pen = uint32_t;

// Marks the surface as one pens can be opened on, which must be one of 16
// bits a pixel.
void prepare(surface::Handle surface);
// A pen on the surface: white, opaque, one pixel wide and solid. 0 if the
// surface was never prepared; pens otherwise count up from 0x00010000.
Pen open(surface::Handle surface);
void close(Pen pen);

// Channels in [0, 1].
void color(Pen pen, float red, float green, float blue, float alpha);
void width(Pen pen, float width);
// Dashed: 5 pixels off, 5 on, and so on, restarting for every line.
void dashed(Pen pen, bool dashed);

// A line between two pixel corners of the surface, x to the right and y down
// from its top-left corner: (x, y) is the corner shared by pixels x - 1 and x
// of rows y - 1 and y.
void line(Pen pen, int32_t x1, int32_t y1, int32_t x2, int32_t y2);

} // namespace platform::lines
