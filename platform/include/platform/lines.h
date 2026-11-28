// Lines drawn into the pixels of a drawing context's bitmap, as the game's line
// object draws them: antialiased, alpha-blended, and optionally dashed. A pen
// holds its own colour, width and dash; nothing is current in the platform, so
// every call names its pen. Every call with pen 0 does nothing.
//
// Drawing contexts are guest values (uint32_t handles), as the game keeps them.
#pragma once

#include <cstdint>

namespace platform::lines {

// Marks the bitmap behind the drawing context as one pens can be opened on. The
// bitmap must be a top-down 16-bit RGB555 DIB.
void prepare(uint32_t dc);
// A pen on the drawing context's bitmap: white, opaque, one pixel wide and
// solid. 0 if the context was never prepared; handles otherwise count up
// from 0x00010000.
uint32_t open(uint32_t dc);
void close(uint32_t pen);

// Channels in [0, 1].
void color(uint32_t pen, float red, float green, float blue, float alpha);
void width(uint32_t pen, float width);
// Dashed: 5 pixels off, 5 on, and so on, restarting for every line.
void dashed(uint32_t pen, bool dashed);

// A line between two pixel corners of the bitmap, x to the right and y down
// from its top-left corner: (x, y) is the corner shared by pixels x - 1 and x
// of rows y - 1 and y.
void line(uint32_t pen, int32_t x1, int32_t y1, int32_t x2, int32_t y2);

} // namespace platform::lines
