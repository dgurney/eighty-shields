#pragma once

#include "civ3/engine/pcx.h"
#include "civ3/engine/flc.h"
#include "civ3/guest/native.h"
#include "civ3/engine/regions.h"

// The engine's drawing objects.
namespace civ3 {

struct BitmapQuadLayout {
	uint8_t blue, green, red, reserved;
};
static_assert(sizeof(BitmapQuadLayout) == 4);
struct BitmapQuad : View<BitmapQuad, BitmapQuadLayout> {
	using View::View;
	CIV3_FIELDS(blue, green, red, reserved)
};

struct BitmapInfoLayout {
	uint8_t header[40];
	embed<BitmapQuad> colors[256];
};
static_assert(offsetof(BitmapInfoLayout, colors) == 40);
struct BitmapInfo : View<BitmapInfo, BitmapInfoLayout> {
	using View::View;
	CIV3_FIELDS(colors)
};

struct JglFont : View<JglFont, JglObjectLayout> {
	using View::View;
	CIV3_VIRTUAL(create_file, 4, uint32_t(gaddr<const char>, gaddr<const char>, uint32_t, uint32_t))
	CIV3_VIRTUAL(create, 8, uint32_t(gaddr<const char>, uint32_t, uint32_t))
	CIV3_VIRTUAL(text_width, 0x10, uint32_t(gaddr<const char>, uint32_t))
};

struct DrawingFontLayout {
	vptr vtable;
	gaddr<JglFont> jgl_font;
	int32_t extra_height;              // -1 uses line_height, otherwise baseline_height + this
	int32_t line_height;               // tmHeight + tmExternalLeading
	int32_t baseline_height;           // tmAscent - tmInternalLeading
	int32_t internal_leading;
	int32_t ascent;
	int32_t descent;
};
// Original DrawingFontLayout.jgl_font = 4.
// Original DrawingFontLayout.extra_height = 8.
// Original DrawingFontLayout.line_height = 12.
// Original DrawingFontLayout.baseline_height = 16.
struct DrawingFont : View<DrawingFont, DrawingFontLayout> {
	using View::View;
	CIV3_VIRTUAL(delete_fonts, 0, void(uint32_t))
	CIV3_FIELDS(vtable, jgl_font, extra_height, line_height, baseline_height, internal_leading, ascent, descent)
};

} // namespace civ3

namespace civ3 {
CIV3_GLOBAL(primary_palette, palette_primary, Palette);
CIV3_GLOBAL(secondary_palette, palette_secondary, Palette);

struct PaletteListItemLayout {
	vptr vbtable;
	gaddr<Palette> palette;
	embed<ArenaVirtualBase> base;
};
// Original PaletteListItemLayout.palette = 4.
// Original PaletteListItemLayout.base = 8.
struct PaletteListItem : View<PaletteListItem,PaletteListItemLayout> {
	using View::View;
	static PaletteListItem from_arena_base(ArenaVirtualBase base) {
		return civ3::containing<PaletteListItem>(base, static_cast<uint32_t>(offsetof(PaletteListItemLayout, base)));
	}
	CIV3_FIELDS(vbtable,palette,base)
};
} // namespace civ3

namespace civ3 {
struct DrawingFontTableLayout {
	vptr vtable;
	int32_t count;
	int32_t step;
	int32_t maximum;
	int32_t minimum;
	gaddr<DrawingFont> fonts;
};
struct DrawingFontTable : View<DrawingFontTable,DrawingFontTableLayout> {
	using View::View;
	CIV3_FIELDS(vtable,count,step,maximum,minimum,fonts)
};
} // namespace civ3

namespace civ3 {
struct LineRendererLayout {
	vptr vtable;
	uint8_t nt_dib_order, active;
	uint8_t pad[2];
	uint32_t context;
	uint32_t mode;
	float rgba[4];
};
// Original LineRendererLayout.context = 8.
struct LineRenderer : View<LineRenderer,LineRendererLayout> {
	using View::View;
	CIV3_FIELDS(vtable,nt_dib_order,active,context,mode,rgba)
};

CIV3_GLOBAL(the_line_renderer, opengl_renderer, LineRenderer);
CIV3_GLOBAL(resource_shade, resource_shade, gaddr<uint16_t>);
} // namespace civ3

namespace platform::movie { struct Playback; }
namespace civ3 {
struct MoviePlayerLayout {
	vptr vtable;
	uint32_t window;
	platform::movie::Playback* playback;
};
struct MoviePlayer : View<MoviePlayer,MoviePlayerLayout> {
	using View::View;
	CIV3_FIELDS(vtable, window)
};
} // namespace civ3

namespace civ3::engine {

civ3::Palette palette_construct(civ3::Palette p);
void palette_assign(Palette unused_self, Palette unused_arg_0);
void palette_release(civ3::Palette p);
uint32_t palette_make(civ3::Palette p);
uint32_t palette_present(civ3::Palette p);
uint32_t surface_set_palette(civ3::Surface s, civ3::Palette p);

void palette_destruct(Palette p);

uint32_t palette_set_quads(Palette p, BitmapInfo info, uint32_t first, uint32_t count);
uint32_t surface_set_font(Surface s, DrawingFont font, DrawingFont braces, DrawingFont brackets, DrawingFont link);
uint32_t surface_set_clip(Surface s, Clip clip);
uint32_t surface_set_clip_size(Surface s, uint32_t x, uint32_t y, uint32_t width, uint32_t height);

void surface_draw_line(Surface s, uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, uint32_t colour);

void surface_hline(Surface s, uint32_t left, uint32_t right, uint32_t y, uint32_t colour);

void surface_vline(Surface s, uint32_t x, uint32_t top, uint32_t bottom, uint32_t colour);

void surface_dotted_hline(Surface s, uint32_t left, uint32_t right, uint32_t y, uint32_t colour);

void surface_dotted_vline(Surface s, uint32_t x, uint32_t top, uint32_t bottom, uint32_t colour);

void surface_set_style0(Surface s, uint32_t colour, uint32_t shadow, uint32_t dx, uint32_t dy);
void surface_set_style_braces(Surface s, uint32_t colour, uint32_t shadow, uint32_t dx, uint32_t dy);
void surface_set_style_brackets(Surface s, uint32_t colour, uint32_t shadow, uint32_t dx, uint32_t dy);
void surface_set_style1(Surface s, uint32_t colour, uint32_t shadow, uint32_t dx, uint32_t dy);
uint32_t surface_set_transparent(Surface s, uint32_t colour, uint32_t mode);
uint32_t surface_fill_rect(Surface s, Clip rect, uint32_t colour);
uint32_t surface_fill(Surface s, uint32_t x, uint32_t y, uint32_t width, uint32_t height, uint32_t colour);
void surface_clear(Surface s, uint32_t colour);
uint32_t surface_fill_pattern(Surface s, Clip rect, Surface pattern, uint32_t percent, gaddr<const uint8_t> lookup);
uint8_t surface_pixel_format_set(Surface s);
uint8_t surface_set_pixel_format_set(Surface s, uint8_t format_set);

} // namespace civ3::engine

namespace civ3::engine {

uint32_t color_red_byte(int32_t pixel);
uint32_t color_green_byte(int32_t pixel);

uint32_t parse_engine_number(gaddr<char> text);
gaddr<const char> find_character_back(gaddr<const char> first, gaddr<const char> last, uint8_t ch);
uint32_t integer_square_root(int32_t value);
void fill16(gaddr<uint8_t> dest, uint16_t word, uint32_t count);
uint32_t parse_binary(gaddr<const char> text);
uint32_t parse_hexadecimal(gaddr<const char> text);

void swap_dwords(gaddr<uint32_t> first, gaddr<uint32_t> second);
void font_set_default(DrawingFont font);
UiRect rect_set(UiRect rect, uint32_t x, uint32_t y, uint32_t width, uint32_t height);
uint32_t color_from_rgb(uint32_t red, uint32_t green, uint32_t blue);
} // namespace civ3::engine

namespace civ3::engine {

civ3::LineRenderer opengl_construct(civ3::LineRenderer line);
void opengl_close(civ3::LineRenderer line);
void opengl_set_color(civ3::LineRenderer line, uint32_t pixel);
void opengl_stipple_on(LineRenderer line);
void opengl_stipple_off(LineRenderer line);

void opengl_destruct(LineRenderer line);
LineRenderer opengl_delete(LineRenderer line, uint32_t flags);
uint32_t opengl_init(LineRenderer line, Surface surface);
void opengl_configure(LineRenderer unused_self);
void opengl_draw_line(LineRenderer line, int32_t x1, int32_t y1, int32_t x2, int32_t y2);
void opengl_set_opacity(LineRenderer line, uint8_t opacity);
void opengl_set_line_width(LineRenderer line, int32_t width);

} // namespace civ3::engine

namespace civ3::engine {

civ3::Surface surface_construct(civ3::Surface s);
void surface_destruct(civ3::Surface s);
uint32_t surface_release(civ3::Surface s);
uint32_t surface_width(civ3::Surface surface);

Surface surface_delete(civ3::Surface s, uint32_t flags);
uint32_t surface_init(civ3::Surface s, uint32_t width, uint32_t height, uint32_t bits, uint32_t flags, uint32_t kind, uint32_t unused_arg_5);
uint32_t surface_create(civ3::Surface s, uint32_t width, uint32_t height, uint32_t bits);
uint32_t pcx_read(civ3::Surface s, gaddr<const char> path, Palette given, uint32_t first, uint32_t count, uint32_t flags);
gaddr<unsigned short> surface_bits16(civ3::Surface surface);

} // namespace civ3::engine

namespace civ3::engine {

void surface_reset_links(civ3::Surface s);
void surface_reset_dropdowns(civ3::Surface s);

uint32_t surface_copy_at(civ3::Surface source, civ3::Surface onto, uint32_t x, uint32_t y);
uint32_t surface_copy_keyed(civ3::Surface source, civ3::Surface onto, uint32_t x, uint32_t y, uint32_t key);
uint32_t surface_copy_blended(civ3::Surface source, civ3::Surface onto, uint32_t x, uint32_t y, uint32_t alpha);
uint32_t surface_copy_filtered(civ3::Surface source, civ3::Surface onto, uint32_t x, uint32_t y, uint32_t filter);
uint32_t surface_copy_shaded(civ3::Surface source, civ3::Surface onto, uint32_t x, uint32_t y, uint32_t shade);
uint32_t surface_copy_area(Surface self, Surface onto, uint32_t x, uint32_t y, uint32_t to_x, uint32_t to_y, uint32_t w, uint32_t h);
uint32_t surface_copy_same_area(civ3::Surface s, civ3::Surface onto, uint32_t x, uint32_t y, uint32_t width, uint32_t height);
uint32_t surface_copy_same_rect(civ3::Surface s, civ3::Surface onto, civ3::Clip rectangle);
uint32_t surface_copy_scaled(civ3::Surface s, civ3::Surface onto, uint32_t x, uint32_t y, uint32_t width, uint32_t height, uint32_t to_x, uint32_t to_y, uint32_t to_width, uint32_t to_height);
uint32_t surface_copy_rects(civ3::Surface s, civ3::Surface onto, civ3::Clip from, civ3::Clip to);
uint32_t surface_outline(civ3::Surface s, uint32_t left, uint32_t top, uint32_t right, uint32_t bottom, uint32_t colour);
uint32_t surface_replace_colour(civ3::Surface s, uint32_t x, uint32_t y, uint32_t width, uint32_t height, uint32_t from, uint32_t to);
void surface_draw_frame(Surface self, uint32_t x, uint32_t y, uint32_t right, uint32_t bottom, uint32_t light, uint32_t dark);
uint32_t surface_draw_frame_rect(Surface self, civ3::Clip r, uint32_t light, uint32_t dark);
void surface_draw_dotted_frame(Surface self, uint32_t x, uint32_t y, uint32_t right, uint32_t bottom, uint32_t color);
uint32_t surface_draw_dotted_frame_rect(Surface self, civ3::Clip r, uint32_t colour);
gaddr<uint8_t> surface_pixel_address(civ3::Surface s, uint32_t x, uint32_t y);
uint32_t surface_get_pixel(civ3::Surface s, uint32_t x, uint32_t y);

} // namespace civ3::engine

namespace civ3::engine {

uint32_t surface_tile_masked(Surface self, Surface source, uint32_t origin_x, uint32_t origin_y, uint32_t x, uint32_t y, uint32_t width, uint32_t height, uint32_t key);
uint32_t surface_tile(Surface self, Surface source, uint32_t origin_x, uint32_t origin_y, uint32_t x, uint32_t y, uint32_t width, uint32_t height);
uint32_t surface_tile_sprite(Surface self, Sprite source, uint32_t origin_x, uint32_t origin_y, uint32_t x, uint32_t y, uint32_t width, uint32_t height);

} // namespace civ3::engine
