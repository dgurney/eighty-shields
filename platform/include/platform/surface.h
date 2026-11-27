// Drawing contexts, bitmaps and clip regions are handles the game keeps.
// Bitmap info, pixels, colour tables and strings live in guest memory.
#pragma once
#include "platform/rect.h"

#include <cstdint>
#include <span>
namespace rc { struct Cpu; }
namespace platform::surface {
struct BitmapInfoHeader {
	uint32_t size;
	int32_t width;
	int32_t height; // below 0: rows top down
	uint16_t planes;
	uint16_t bit_count;
	uint32_t compression;
	uint32_t size_image;
	int32_t x_pels_per_meter;
	int32_t y_pels_per_meter;
	uint32_t colours_used;
	uint32_t colours_important;
};

uint32_t create_context(rc::Cpu& c);
uint32_t delete_context(rc::Cpu& c, uint32_t context);
uint32_t remove(rc::Cpu& c, uint32_t object);
uint32_t stock(rc::Cpu& c, uint32_t index);
uint32_t select(rc::Cpu& c, uint32_t context, uint32_t object);
uint32_t background_mode(rc::Cpu& c, uint32_t context, uint32_t mode);
uint32_t text_color(rc::Cpu& c, uint32_t context, uint32_t color);
uint32_t text_alignment(rc::Cpu& c, uint32_t context, uint32_t align);
uint32_t set_colors(rc::Cpu& c, uint32_t context, uint32_t first, std::span<const uint32_t> colors);
uint32_t stretch(rc::Cpu& c, uint32_t destination, uint32_t x, uint32_t y, uint32_t width, uint32_t height, uint32_t source, uint32_t sx, uint32_t sy, uint32_t sw, uint32_t sh);
uint32_t create_region(rc::Cpu& c, Rect rect);
uint32_t select_clip(rc::Cpu& c, uint32_t context, uint32_t region);
uint32_t palette(rc::Cpu& c, uint32_t context, uint32_t selected);
uint32_t draw_text(rc::Cpu& c, uint32_t context, uint32_t x, uint32_t y, const char* text, uint32_t count);
struct Attachment {
	uint32_t bitmap;
	uint32_t previous;
	uint8_t* pixels;
};

// The drawable bitmap and the object to restore before releasing its context.
Attachment attach(rc::Cpu& c, uint32_t context, const BitmapInfoHeader& info, std::span<const uint32_t> colors);

inline void prepare_text(rc::Cpu& c, uint32_t context) {
	background_mode(c, context, 1); // transparent
	text_alignment(c, context, 24); // baseline
}
} // namespace platform::surface
