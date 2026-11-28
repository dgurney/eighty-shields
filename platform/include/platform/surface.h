// Drawing surfaces: the game's pictures of 8 or 16 bits a pixel, which its
// own code draws into, copied between surfaces and to the game's window, and
// written on in the fonts of platform/text.h.
//
// A surface is a number, as the game keeps it in a 32-bit field: 0 for none.
// Each surface made has a number of its own, never given again, so a
// destroyed one stays unknown.
#pragma once
#include "platform/rect.h"
#include "platform/text.h"

#include <cstdint>
#include <span>
#include <string_view>

namespace platform::surface {

using Handle = uint32_t;

// A surface of `width` x `height` pixels of `bpp` (8 or 16) bits, its rows
// from the top and each of whole 4-byte words, all 0. An 8-bit one has the
// colour table `colors` (0x00RRGGBB, as many as it gives up to 256); 16-bit
// pixels are RGB555. Drawing reaches all of it, and its text is black in the
// system font. Its pixels, which the game draws into, live as long as it does.
// None where there is no memory for it.
struct Created {
	Handle surface = 0;
	uint8_t* pixels = nullptr;
};
Created create(int32_t width, int32_t height, uint32_t bpp, std::span<const uint32_t> colors);
void destroy(Handle surface);

// Drawing on the surface (copies to it, text) limited to `clip` within it;
// reset_clip: all of it.
void set_clip(Handle surface, const Rect& clip);
void reset_clip(Handle surface);
// An 8-bit surface's colour table from its first entry; a 16-bit surface has
// none.
void set_palette(Handle surface, std::span<const uint32_t> colors);

// `from` of `source` copied to `to` of `destination`, as far as its clip
// allows, stretched where the sizes differ: shrinking keeps the bitwise AND
// of the pixels it drops (Windows' BLACKONWHITE), growing repeats them. A
// surface copied onto itself copies as if through a copy of the source. An
// axis whose extents are both negative is copied in order; opposite signs
// (a mirrored copy) are fatal, as the game never asks for one.
void blit(Handle destination, Rect to, Handle source, Rect from);

// `area` of the window copied from `source` at (source_x, source_y), as far
// as the window's client area is on the screen and, while the window is
// painted, within the area being painted; then the frame presented and the
// copy charged its modelled cost. Nothing for no window.
void present(uint32_t window, Handle source, const Rect& area, int32_t source_x, int32_t source_y);

// A text colour: red, green and blue, or (`indexed`) an entry of an 8-bit
// surface's colour table, entry 0 for an index past the table's end. On a
// 16-bit surface an indexed colour is black, whatever the index, as Windows
// draws a DIBINDEX colour on a surface without a colour table.
struct Color {
	uint8_t red = 0, green = 0, blue = 0;
	bool indexed = false;
	uint16_t index = 0;
};
// The surface's text in `font`; a font that does not exist leaves the
// surface's font as it was.
void set_font(Handle surface, text::Font font);
void set_text_color(Handle surface, Color color);
// `text` (code page 1252) drawn over what is there, its baseline's left end
// at (x, y). Nothing where the surface's font no longer exists.
void draw_text(Handle surface, int32_t x, int32_t y, std::string_view text);

} // namespace platform::surface
