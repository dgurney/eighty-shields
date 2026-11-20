// Drawing contexts, bitmaps and clip regions are handles the game keeps.
// Bitmap info, pixels, colour tables and strings live in guest memory.
#pragma once
#include <cstdint>
namespace rc { struct Cpu; }
namespace platform::surface {
uint32_t create_context(rc::Cpu& c);
uint32_t delete_context(rc::Cpu& c, uint32_t context);
uint32_t remove(rc::Cpu& c, uint32_t object);
uint32_t stock(rc::Cpu& c, uint32_t index);
uint32_t select(rc::Cpu& c, uint32_t context, uint32_t object);
uint32_t background_mode(rc::Cpu& c, uint32_t context, uint32_t mode);
uint32_t text_color(rc::Cpu& c, uint32_t context, uint32_t color);
uint32_t text_alignment(rc::Cpu& c, uint32_t context, uint32_t align);
uint32_t create_bitmap(rc::Cpu& c, uint32_t context, uint32_t info, uint32_t usage, uint32_t pixels);
uint32_t set_colors(rc::Cpu& c, uint32_t context, uint32_t first, uint32_t count, uint32_t colors);
uint32_t stretch(rc::Cpu& c, uint32_t destination, uint32_t x, uint32_t y, uint32_t width, uint32_t height, uint32_t source, uint32_t sx, uint32_t sy, uint32_t sw, uint32_t sh);
uint32_t create_region(rc::Cpu& c, uint32_t rect);
uint32_t select_clip(rc::Cpu& c, uint32_t context, uint32_t region);
uint32_t palette(rc::Cpu& c, uint32_t context, uint32_t selected);
uint32_t draw_text(rc::Cpu& c, uint32_t context, uint32_t x, uint32_t y, uint32_t text, uint32_t count);
struct Attachment {
	uint32_t bitmap;
	uint32_t previous;
};

// The drawable bitmap and the object to restore before releasing its context.
inline Attachment attach(rc::Cpu& c, uint32_t context, uint32_t info, uint32_t pixels) {
	const uint32_t bitmap = create_bitmap(c, context, info, 0, pixels);
	return {bitmap, bitmap ? select(c, context, bitmap) : 0};
}

inline void prepare_text(rc::Cpu& c, uint32_t context) {
	background_mode(c, context, 1); // transparent
	text_alignment(c, context, 24); // baseline
}
} // namespace platform::surface
