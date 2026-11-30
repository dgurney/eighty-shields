#pragma once

#include "civ3/engine/pcx.h"
#include "civ3/engine/flc.h"
#include "civ3/guest/native.h"
#include "civ3/engine/regions.h"

// The engine's drawing objects.
namespace civ3 {

struct BitmapQuad {
	uint8_t blue, green, red, reserved;
	CIV3_FIELDS(blue, green, red, reserved)
};
static_assert(sizeof(BitmapQuad) == 4);

struct BitmapInfo {
	uint8_t header[40];
	BitmapQuad colors[256];
	CIV3_FIELDS(colors)
};
static_assert(offsetof(BitmapInfo, colors) == 40);

struct DrawingFont {
	virtual Vtable class_vtable() const;
	Vtable vtable() const { return class_vtable(); }
	JglFont* jgl_font;
	int32_t extra_height;              // -1 uses line_height, otherwise baseline_height + this
	int32_t line_height;               // tmHeight + tmExternalLeading
	int32_t baseline_height;           // tmAscent - tmInternalLeading
	int32_t internal_leading;
	int32_t ascent;
	int32_t descent;
	virtual void delete_fonts(uint32_t);
	CIV3_FIELDS(vtable, jgl_font, extra_height, line_height, baseline_height, internal_leading, ascent, descent)

	void release();
	uint32_t text_width(const char* text);
	uint32_t text_width_n(const char* text, int32_t count);
	uint32_t create(const char* name, uint32_t size, uint32_t style);
	uint32_t create_file(const char* path, const char* name, uint32_t size, uint32_t style);
	const char* wrap_text(const char* text, int32_t* available, uint32_t length);
	void* vector_deleting_destructor(uint32_t flags);
};
// Original DrawingFont.jgl_font = 4.
// Original DrawingFont.extra_height = 8.
// Original DrawingFont.line_height = 12.
// Original DrawingFont.baseline_height = 16.

} // namespace civ3

namespace civ3 {
struct DrawingFontTable {
	virtual Vtable class_vtable() const;
	Vtable vtable() const { return class_vtable(); }
	int32_t count;
	int32_t step;
	int32_t maximum;
	int32_t minimum;
	DrawingFont* fonts;
	CIV3_FIELDS(vtable,count,step,maximum,minimum,fonts)

	void release();
	DrawingFont* get(int32_t size, int32_t style);
	DrawingFontTable* scalar_deleting_destructor(uint32_t flags);
	uint32_t create(const char* path, const char* name, int32_t low, int32_t high, int32_t step);
};

} // namespace civ3

namespace civ3 {
struct LineRenderer {
	virtual Vtable class_vtable() const;
	Vtable vtable() const { return class_vtable(); }
	uint8_t nt_dib_order, active;
	uint8_t pad[2];
	uint32_t context;
	uint32_t mode;
	Float<float> rgba[4];
	CIV3_FIELDS(vtable,nt_dib_order,active,context,mode,rgba)

	void close();
	void set_color(uint32_t pixel);
	void stipple_on();
	void stipple_off();
	void destruct();
	LineRenderer* scalar_deleting_destructor(uint32_t flags);
	uint32_t init(Surface* surface);
	void configure();
	void draw_line(int32_t x1, int32_t y1, int32_t x2, int32_t y2);
	void set_opacity(uint8_t opacity);
	void set_line_width(int32_t width);
};
// Original LineRenderer.context = 8.

} // namespace civ3

namespace platform::movie { struct Playback; }
namespace civ3 {
struct MoviePlayer {
	virtual Vtable class_vtable() const;
	Vtable vtable() const { return class_vtable(); }
	uint32_t window;
	platform::movie::Playback* playback;
	CIV3_FIELDS(vtable, window)

	civ3::MoviePlayer* scalar_deleting_destructor(uint32_t flags);
	void destruct();
	uint32_t play(const char* path, int32_t x, int32_t y, void* sound);
	uint32_t frame();
};

} // namespace civ3

namespace civ3::engine {

civ3::Palette* palette_construct(civ3::Palette* p);

} // namespace civ3::engine

namespace civ3::engine {

uint32_t color_red_byte(int32_t pixel);
uint32_t color_green_byte(int32_t pixel);

uint32_t parse_engine_number(char* text);
const char* find_character_back(const char* first, const char* last, uint8_t ch);
uint32_t integer_square_root(int32_t value);
void fill16(uint8_t* dest, uint16_t word, uint32_t count);
uint32_t parse_binary(const char* text);
uint32_t parse_hexadecimal(const char* text);

void swap_dwords(uint32_t* first, uint32_t* second);
void font_set_default(DrawingFont* font);
UiRect* rect_set(UiRect* rect, uint32_t x, uint32_t y, uint32_t width, uint32_t height);
uint32_t color_from_rgb(uint32_t red, uint32_t green, uint32_t blue);
} // namespace civ3::engine

namespace civ3::engine {

civ3::LineRenderer* opengl_construct(civ3::LineRenderer* line);

} // namespace civ3::engine

namespace civ3::engine {

civ3::Surface* surface_construct(civ3::Surface* s);
void surface_destruct(civ3::Surface* s);


} // namespace civ3::engine

namespace civ3::engine {

} // namespace civ3::engine

namespace civ3::engine {

} // namespace civ3::engine
