#pragma once

#include "civ3/exe_names.h"
#include "civ3/engine/flc.h"
#include "civ3/classes.h"
#include "civ3/engine/regions.h"
#include "civ3/by_value.h"

// The engine's PCX decoders and its surface: the file's header, and the
// engine's surface that the pixels are decoded into and the PCX reader reads
// files into, which holds one of jgl's surfaces.
#include "jgl/font.h"
#include "jgl/graphsy.h"
#include "jgl/palette.h"
#include "jgl/sprite.h"
#include "jgl/surface.h"

namespace civ3 {

// jgl's objects as the engine calls them: the graphics system, its surfaces,
// palettes, sprites and fonts, and their rectangles and pixel formats.
using JglObject = jgl::Graphsy;
using JglSurface = jgl::Surface;
using JglPalette = jgl::Palette;
using JglSprite = jgl::Sprite;
using JglFont = jgl::Font;
using Clip = jgl::Rect;
using PixelFormat = jgl::SurfaceFormat;

struct Window;
struct NameList;
struct SurfaceFrame;

// ZSoft's PCX header, 128 bytes, as far as the decoders read it.
#pragma pack(push, 1)
struct PcxHeader {
	uint8_t manufacturer;              // 0x00, PcxHeader::zsoft
	uint8_t version;                   // 0x01, 5 for a 256-colour palette at the end
	uint8_t encoding;                  // 0x02, PcxHeader::rle
	uint8_t bits_per_pixel;            // 0x03, 8 for the decoders' files
	uint16_t xmin;                     // 0x04
	uint16_t ymin;                     // 0x06
	uint16_t xmax;                     // 0x08
	uint16_t ymax;                     // 0x0a
	uint8_t pad0[0x41 - 0x0c];         // 0x0c, resolution and the 16-colour palette
	uint8_t planes;                    // 0x41
	uint16_t bytes_per_line;           // 0x42, of a plane, even
	uint8_t pad1[0x80 - 0x44];         // 0x44
	CIV3_FIELDS(manufacturer, version, encoding, bits_per_pixel, xmin, ymin, xmax, ymax, planes, bytes_per_line)

	static constexpr uint32_t size = 0x80;
	static constexpr uint8_t zsoft = 0x0a, rle = 1;
	// The versions from which a file has the palette of 256 colours, which
	// the decoders read from the file's last 0x300 bytes.
	static constexpr uint8_t palette_version = 4;
	static constexpr uint32_t palette_bytes = 0x300;
	// A byte with both top bits is a run of its low six bits' count of the
	// byte after it.
	static constexpr uint8_t run = 0xc0, run_count = 0x3f;
};
#pragma pack(pop)
static_assert(offsetof(PcxHeader, version) == 0x01);
static_assert(offsetof(PcxHeader, encoding) == 0x02);
static_assert(offsetof(PcxHeader, bits_per_pixel) == 0x03);
static_assert(offsetof(PcxHeader, xmin) == 0x04);
static_assert(offsetof(PcxHeader, ymin) == 0x06);
static_assert(offsetof(PcxHeader, xmax) == 0x08);
static_assert(offsetof(PcxHeader, ymax) == 0x0a);
static_assert(offsetof(PcxHeader, planes) == 0x41);
static_assert(offsetof(PcxHeader, bytes_per_line) == 0x42);
static_assert(sizeof(PcxHeader) == 0x80);

// The engine's surface (vtable 0x006711d0), 0x2b8
// bytes, which holds one of jgl's surfaces and is what the decoders and the
// dotted lines draw into, and what the PCX reader reads a file into; its
// methods are thiscall. jgl's surface keeps it as its owner, and jgl's
// destructor clears its `jgl_surface`.
struct Surface {
	virtual Vtable surface_class() const;
	virtual Window* delegate_window();
	// The scalar deleting destructor used for a form's owned background.
	virtual void delete_owned(uint32_t);
	virtual uint32_t make(int32_t, int32_t, int32_t, uint32_t);
	virtual uint32_t release();
	Vtable surface_vtable() const { return surface_class(); }
	JglSurface* jgl_surface; // 0x04, or null; jgl_surface's slots below
	uint32_t jgl_flags;                // 0x08, which the jgl surface is made with; 1 once one is made
	// Hooks, cdecl, which the surface's own code never sets: one that the
	// text drawing calls with (text, x, y, length) and whose result, if not
	// 0, it returns instead of drawing, and one that the paragraph drawing
	// calls with each paragraph's (node id, kind) before it draws it.
	uint32_t (*draw_text_hook)(const char*, int32_t, int32_t, int32_t); // 0x0c
	void (*paragraph_hook)(int32_t, uint32_t); // 0x10
	// Wrapped text: the indent of the lines after the first, which the
	// surface's own code never sets; what is left of it to apply, taken from `indent`
	// as a text starts and cleared after its first line; and the count of
	// lines that the last wrapped text took.
	int32_t indent;                    // 0x14
	int32_t pending_indent;            // 0x18
	uint32_t lines;                    // 0x1c
	uint32_t kind;                     // 0x20, Surface::init's fifth argument
	uint32_t unused_24;                // 0x24, cleared by the constructor and release; nothing in the engine reads it
	// Whether the OpenGL renderer (0x0062b1a0) has set the pixel
	// format of the window's DC that the jgl surface gives it, which it
	// does once.
	uint8_t pixel_format_set;          // 0x28
	uint8_t pad0[3];                   // 0x29
	int32_t unused_2c;                 // 0x2c, -1 from the constructor and release; nothing in the engine reads it
	// The markup that text is read with if `markup` is set, by drawing,
	// finding where a line wraps and measuring, each with a style of its
	// own: 1 after `{` and 2 after `[` (`}` and `]` back to 0), 3 in a
	// link (`$LINK<`, `$DROPLINK`), and doubled brackets for themselves.
	// The tag being read, which they share: 1 in `$LINK<`, 2 in its
	// target, up to `>`. The index of the drop-down being drawn, the digit
	// after `$DROPDOWN` or `$DROPLINK` (-1 from the constructor and
	// release), and the state of one that each of the three is in: 1 in
	// it, 2 at its closing `~`.
	uint32_t draw_style;               // 0x30
	uint32_t wrap_style;               // 0x34
	uint32_t measure_style;            // 0x38
	uint32_t tag;                      // 0x3c
	uint32_t markup;                   // 0x40, surface_markup from the constructor and release
	int32_t dropdown;                  // 0x44
	uint32_t wrap_dropdown;            // 0x48
	uint32_t measure_dropdown;         // 0x4c
	uint32_t draw_dropdown;            // 0x50
	// The sprite that the end of a drop-down is drawn with, or null, which
	// the surface's own code never sets; the constructor clears it and the
	// next field, which nothing in the engine reads.
	struct Sprite* dropdown_arrow; // 0x54
	uint32_t unused_58;                // 0x58
	// A font for each style (Surface::set_font), the first the default font,
	// and for each style, which the constructor and release set: the text's
	// colour (0, and -1 for the others, which use the first style's), its
	// shadow's (-1, none) and the shadow's offset (2, 2). A colour is an
	// index into the palette, or with bit 31 an RGB colour.
	DrawingFont* fonts[4];       // 0x5c
	int32_t text_colors[4];            // 0x6c
	int32_t shadow_colors[4];          // 0x7c
	int32_t shadow_dx[4];              // 0x8c
	int32_t shadow_dy[4];              // 0x9c
	Palette* own_palette;        // 0xac, that the reader made, or null
	// The hypertext links of the text drawn last, of at most 0x28, which
	// Surface::reset_links forgets: their count, the spots where they were
	// drawn (a table, table_construct, of entries of 0x20 bytes: the
	// link's index and its rectangle), and each one's target: a number, or
	// -1 for a name, which is copied into a block of the heap (-2 for none).
	uint32_t link_count;               // 0xb0
	RegionMap link_spots;         // 0xb4
	int32_t link_targets[0x28];        // 0x114
	char* link_names[0x28];      // 0x1b4, which release frees
	// The drop-downs' spots, of their text and of their arrows, of at
	// most 20 (Surface::reset_dropdowns), and their count.
	RegionMap dropdown_spots;     // 0x254, as link_spots
	uint32_t dropdown_count;           // 0x2b4
	CIV3_FIELDS(surface_vtable, jgl_surface, jgl_flags, draw_text_hook, paragraph_hook, indent, pending_indent, lines, kind,
	            unused_24, pixel_format_set, unused_2c, draw_style, wrap_style, measure_style, tag, markup,
	            dropdown, wrap_dropdown, measure_dropdown, draw_dropdown, dropdown_arrow, unused_58, fonts,
	            text_colors, shadow_colors, shadow_dx, shadow_dy, own_palette, link_count, link_spots, link_targets, link_names, dropdown_spots,
	            dropdown_count)

	Surface();
	virtual ~Surface();

	static const uint32_t size;
	// The vtable's slots: 0 (width, height, bits, flags), which is
	// Surface::init's with a kind of 0; 1 Surface::create (width, height,
	// bits); 2 release (); 3 the scalar deleting destructor (flags); and 4
	// (): the window containing this surface. The standalone Surface
	// returns null (0x005f9930), and Form's thunk subtracts the member's
	// offset (0x00416080). Surface::create delegates to the window's resize.
	static constexpr uint32_t delegate_slot = 0x10;
	// The reader's flags: the palette is the surface's own (`own_palette`;
	// it must be given none), or a new one of the engine's palette list;
	// otherwise the palette it is given, or none. With either, the jgl
	// surface takes the palette's jgl palette once the file is decoded.
	static constexpr uint32_t own_palette_mode = 1, from_list = 2;

	// What Surface::init and the reader return, besides jgl's and the
	// decoders' errors.
	enum Error : uint32_t {
		ok = 0,
		bad_argument = 3,    // no path, or a palette given with own_palette_mode
		out_of_memory = 4,   // the own palette not made
		not_found = 6,       // the file not mapped
	};

	uint32_t set_palette(civ3::Palette* p);
	uint32_t set_font(DrawingFont* font, DrawingFont* braces, DrawingFont* brackets, DrawingFont* link);
	uint32_t set_clip(Clip* clip);
	uint32_t set_clip_size(uint32_t x, uint32_t y, uint32_t width, uint32_t height);
	void draw_line(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, uint32_t colour);
	void hline(uint32_t left, uint32_t right, uint32_t y, uint32_t colour);
	void vline(uint32_t x, uint32_t top, uint32_t bottom, uint32_t colour);
	void dotted_hline(uint32_t left, uint32_t right, uint32_t y, uint32_t colour);
	void dotted_vline(uint32_t x, uint32_t top, uint32_t bottom, uint32_t colour);
	void set_style0(uint32_t colour, uint32_t shadow, uint32_t dx, uint32_t dy);
	void set_style_braces(uint32_t colour, uint32_t shadow, uint32_t dx, uint32_t dy);
	void set_style_brackets(uint32_t colour, uint32_t shadow, uint32_t dx, uint32_t dy);
	void set_style1(uint32_t colour, uint32_t shadow, uint32_t dx, uint32_t dy);
	uint32_t set_transparent(uint32_t colour, uint32_t mode);
	uint32_t fill_rect(Clip* rect, uint32_t colour);
	uint32_t fill(uint32_t x, uint32_t y, uint32_t width, uint32_t height, uint32_t colour);
	void clear(uint32_t colour);
	uint32_t fill_pattern(Clip* rect, Surface* pattern, uint32_t percent, const uint8_t* lookup);
	uint8_t format_set();
	uint8_t set_pixel_format_set(uint8_t format_set);
	uint32_t release_surface();
	uint32_t pixel_width();
	uint32_t init(uint32_t width, uint32_t height, uint32_t bits, uint32_t flags, uint32_t kind, uint32_t unused_arg_5);
	uint32_t create(uint32_t width, uint32_t height, uint32_t bits);
	uint32_t read_pcx(const char* path, Palette* given, uint32_t first, uint32_t count, uint32_t flags);
	unsigned short* bits16();
	void reset_links();
	void reset_dropdowns();
	uint32_t copy_at(civ3::Surface* onto, uint32_t x, uint32_t y);
	uint32_t copy_keyed(civ3::Surface* onto, uint32_t x, uint32_t y, uint32_t key);
	uint32_t copy_blended(civ3::Surface* onto, uint32_t x, uint32_t y, uint32_t alpha);
	uint32_t copy_filtered(civ3::Surface* onto, uint32_t x, uint32_t y, uint32_t filter);
	uint32_t copy_shaded(civ3::Surface* onto, uint32_t x, uint32_t y, uint32_t shade);
	uint32_t copy_area(Surface* onto, uint32_t x, uint32_t y, uint32_t to_x, uint32_t to_y, uint32_t w, uint32_t h);
	uint32_t copy_same_area(civ3::Surface* onto, uint32_t x, uint32_t y, uint32_t width, uint32_t height);
	uint32_t copy_same_rect(civ3::Surface* onto, civ3::Clip* rectangle);
	uint32_t copy_scaled(civ3::Surface* onto, uint32_t x, uint32_t y, uint32_t width, uint32_t height, uint32_t to_x, uint32_t to_y, uint32_t to_width, uint32_t to_height);
	uint32_t copy_rects(civ3::Surface* onto, civ3::Clip* from, civ3::Clip* to);
	uint32_t outline(uint32_t left, uint32_t top, uint32_t right, uint32_t bottom, uint32_t colour);
	uint32_t replace_colour(uint32_t x, uint32_t y, uint32_t width, uint32_t height, uint32_t from, uint32_t to);
	void draw_frame_at(uint32_t x, uint32_t y, uint32_t right, uint32_t bottom, uint32_t light, uint32_t dark);
	uint32_t draw_frame_rect(civ3::Clip* r, uint32_t light, uint32_t dark);
	void draw_dotted_frame(uint32_t x, uint32_t y, uint32_t right, uint32_t bottom, uint32_t color);
	uint32_t draw_dotted_frame_rect(civ3::Clip* r, uint32_t colour);
	uint8_t* pixel_address(uint32_t x, uint32_t y);
	uint32_t get_pixel(uint32_t x, uint32_t y);
	uint32_t tile_masked(Surface* source, uint32_t origin_x, uint32_t origin_y, uint32_t x, uint32_t y, uint32_t width, uint32_t height, uint32_t key);
	uint32_t tile(Surface* source, uint32_t origin_x, uint32_t origin_y, uint32_t x, uint32_t y, uint32_t width, uint32_t height);
	uint32_t tile_sprite(Sprite* source, uint32_t origin_x, uint32_t origin_y, uint32_t x, uint32_t y, uint32_t width, uint32_t height);

	uint32_t decode_pcx(PcxHeader* data, uint32_t size, Palette* palette, uint32_t first, uint32_t count);
	uint32_t decode_pcx16(PcxHeader* data, uint32_t unused_arg_1, Palette* to, uint32_t first, uint32_t unused_arg_4);
	uint32_t decode_pcx8(PcxHeader* data, uint32_t size, civ3::Palette* palette, uint32_t first, uint32_t count);
	void dotted_hline16(uint32_t left, uint32_t right, uint32_t y, uint32_t colour);
	void dotted_vline16(uint32_t x, uint32_t top, uint32_t bottom, uint32_t colour);
	void dotted_hline8(uint32_t left, uint32_t right, uint32_t y, uint32_t colour);
	void dotted_vline8(uint32_t x, uint32_t top, uint32_t bottom, uint32_t colour);

	uint32_t baseline_height();
	uint32_t line_height();
	uint32_t draw_text(const char* text, uint32_t x, uint32_t y, int32_t length);
	uint32_t draw_text_centered(const char* text, uint32_t x, uint32_t y, uint32_t width, int32_t length);
	uint32_t draw_text_centered_at(const char* text, uint32_t x, uint32_t y, int32_t length);
	uint32_t draw_text_right_in_width(const char* text, uint32_t x, uint32_t y, uint32_t width, int32_t length);
	uint32_t draw_text_right(const char* text, uint32_t x, uint32_t y, int32_t length);
	uint32_t draw_text_left_in_rect(const char* text, Clip* rect, int32_t length);
	uint32_t draw_text_right_in_rect(const char* text, Clip* rect, int32_t length);
	uint32_t draw_text_at(DrawingFont* font, const char* text, uint32_t x, uint32_t y, int32_t length);
	uint32_t draw_text_left_rect_with_font(DrawingFont* font, const char* text, Clip* rect, int32_t length);
	uint32_t draw_text_centered_in(DrawingFont* font, const char* text, uint32_t x, uint32_t y, uint32_t width, int32_t length);
	uint32_t draw_text_rect_with_font(DrawingFont* font, const char* text, Clip* rect, int32_t length);
	uint32_t draw_text_area_with_font(DrawingFont* font, const char* text, uint32_t x, uint32_t y, uint32_t width, uint32_t height, int32_t length);
	uint32_t draw_text_centered_at_with_font(DrawingFont* font, const char* text, uint32_t x, uint32_t y, int32_t length);
	uint32_t draw_text_right_width_with_font(DrawingFont* font, const char* text, uint32_t x, uint32_t y, uint32_t width, int32_t length);
	uint32_t draw_text_right_with_font(DrawingFont* font, const char* text, uint32_t x, uint32_t y, int32_t length);
	uint32_t draw_text_right_rect_with_font(DrawingFont* font, const char* text, Clip* rect, int32_t length);
	uint32_t draw_wrapped_text_with_font(DrawingFont* font, const char* text, Clip* rect);
	uint32_t draw_text_lines(DrawingFont* font, const char* text, int32_t x, int32_t y, int32_t width);
	uint32_t draw_text_fit_rect_with_font(DrawingFont* font, const char* text, Clip* rect);
	uint32_t end_text_measure();
	uint32_t end_text_flow();
	uint32_t draw_text_in(const char* text, uint32_t x, uint32_t y, uint32_t width, uint32_t height, int32_t length);
	uint32_t draw_text_in_rect(const char* text, Clip* rect, int32_t length);
	uint32_t draw_wrapped_text(const char* text, Clip* rect, const char** lines, uint32_t* count_out);
	uint32_t draw_wrapped_at(const char* text, int32_t x, int32_t y, int32_t width);
	uint32_t draw_text_fit(const char* text, int32_t x, int32_t y, int32_t width);
	uint32_t draw_text_fit_in_rect(const char* text, Clip* rect);
	uint32_t draw_wrapped_right(const char* text, int32_t x, int32_t y, int32_t width);
	uint32_t begin_text_measure(const char* text, int32_t width);
	uint32_t append_text_measure(const char* text);
	uint32_t begin_text_flow(const char* text, int32_t x, int32_t y, int32_t width);
	uint32_t append_text_flow(const char* text);
	uint32_t draw_paragraphs(NameList* list, uint32_t x, int32_t y, uint32_t width, uint32_t flags);
	uint32_t add_dropdown_spot(int32_t id, int32_t detail, int32_t x, int32_t y, int32_t width, int32_t height);
	uint32_t text_width(const char* text);
	uint32_t text_width_n(const char* text, uint32_t length);
	const char* wrap_text(const char* text, int32_t* available, uint32_t length);
	uint32_t wrap(const char* text, int32_t width, const char** lines, uint32_t* count_out);
	uint32_t draw_plain_text(const char* text, int32_t x, int32_t y, int32_t length);
	uint32_t render_text_run(const char* text, int32_t x, int32_t y, int32_t length);

	uint32_t draw_sprite_frame(Clip* rect, SurfaceFrame* frame);

	uint32_t slot_init(uint32_t width, uint32_t height, uint32_t bits, uint32_t flags);
	uint32_t slot_create(uint32_t width, uint32_t height, uint32_t bits);
};
inline constexpr uint32_t Surface::size = sizeof(Surface);

// Vtable slots of jgl's global object. IsRGB565 always returns 0 (all surfaces are RGB555).
namespace jgl_object {
inline constexpr uint32_t window = 0x20;      // (): the game's window, none where it is not open
inline constexpr uint32_t instance = 0x24;    // (): the game's module
inline constexpr uint32_t new_surface = 0x7c;
inline constexpr uint32_t destroy_surface = 0x8c;
inline constexpr uint32_t is_rgb565 = 0xb4;   // (): 1 for RGB565, 0 for RGB555
} // namespace jgl_object

// The vtable slots of jgl's surfaces that the decoders
// and the lines call, all thiscall.
namespace jgl_surface {
inline constexpr uint32_t create = 0x04;      // (width, height, bits, flags, which jgl ignores): 0, or an error
inline constexpr uint32_t lock = 0x10;        // (): the pixels, locked once more, or null for a surface without them
inline constexpr uint32_t pixel8 = 0x14;      // (x, y): the pixel's address
inline constexpr uint32_t bits8 = 0x18;       // (): the pixels, locked
inline constexpr uint32_t pixel16 = 0x1c;     // (x, y), as pixel8
inline constexpr uint32_t bits16 = 0x20;      // (), as bits8
inline constexpr uint32_t unlock = 0x24;      // (1), after the caller has written them
inline constexpr uint32_t tint = 0x48;        // (RECT or null, colour, percent): the pixels mixed with the colour
// The text's slots: the font that TextOutA draws with
// (a font's jgl font, or null), the system font back, the colour as a
// palette index (DIBINDEX) or as RGB bytes, and the text drawn with its
// baseline's left end at (x, y).
inline constexpr uint32_t select_font = 0xa8;   // (jgl font)
inline constexpr uint32_t deselect_font = 0xac; // ()
inline constexpr uint32_t text_index = 0xb0;    // (index)
inline constexpr uint32_t text_rgb = 0xb4;      // (red, green, blue)
inline constexpr uint32_t text_out = 0xb8;      // (x, y, text, length)
inline constexpr uint32_t clear_colour = 0xc0; // (): the colour that Form::clear, Surface::clear and Form::fill_area fill with
inline constexpr uint32_t reset_clip = 0xc4;  // (): the clip its whole size
inline constexpr uint32_t get_clip = 0xc8;    // (RECT): the clip copied out
inline constexpr uint32_t clip = 0xcc;        // (): the clip RECT
// Its rectangle, as the callers use it: copied out to a RECT (a form's
// whole surface put on the screen, a list's row's frame), and its RECT,
// whose right less its left the production queue's title is centred in.
inline constexpr uint32_t get_bounds = 0xd0;  // (RECT)
inline constexpr uint32_t bounds = 0xd4;      // (): the RECT
inline constexpr uint32_t width = 0xd8;       // ()
inline constexpr uint32_t height = 0xdc;      // ()
inline constexpr uint32_t pitch = 0xe0;       // (): in pixels
inline constexpr uint32_t format = 0xe4;      // (): its pixel format, the bits at +0 and the colour format at +4
inline constexpr uint32_t set_palette = 0xec; // (jgl palette)
} // namespace jgl_surface

static_assert(sizeof(Clip) == 0x10);

static_assert(offsetof(PixelFormat, rgb565) == 0x04);

inline JglSurface* drawing_surface(Surface* surface) { return surface->jgl_surface; }

// jgl's palette's lookup tables of 256 pixels, which
// the 16-bit decoder and lines convert palette indices through.
namespace jgl_palette {
inline constexpr uint32_t lut555 = 0x18;      // ()
inline constexpr uint32_t lut565 = 0x1c;      // (): RGB565's, which no surface takes
} // namespace jgl_palette

inline JglPalette* drawing_palette(Palette* palette) { return palette->jgl_palette; }

} // namespace civ3

namespace civ3::engine {

uint32_t pcx_image_size(const char* path, uint32_t* width, uint32_t* height);

} // namespace civ3::engine
