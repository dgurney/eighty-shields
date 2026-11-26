// The engine's PCX decoders and its surface: the file's header, and the
// engine's surface that the pixels are decoded into and the PCX reader reads
// files into, which holds one of jgl's surfaces.
#pragma once

#include "civ3/guest/virtual.h"
#include "civ3/guest/override.h"

#include "civ3/engine/flc.h"
#include "civ3/guest/view.h"
#include "civ3/guest/virtual.h"
#include "civ3/ui/regions.h"

namespace civ3 {

struct Window;

// ZSoft's PCX header, 128 bytes, as far as the decoders read it.
#pragma pack(push, 1)
struct PcxHeaderLayout {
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
};
#pragma pack(pop)
static_assert(offsetof(PcxHeaderLayout, version) == 0x01);
static_assert(offsetof(PcxHeaderLayout, encoding) == 0x02);
static_assert(offsetof(PcxHeaderLayout, bits_per_pixel) == 0x03);
static_assert(offsetof(PcxHeaderLayout, xmin) == 0x04);
static_assert(offsetof(PcxHeaderLayout, ymin) == 0x06);
static_assert(offsetof(PcxHeaderLayout, xmax) == 0x08);
static_assert(offsetof(PcxHeaderLayout, ymax) == 0x0a);
static_assert(offsetof(PcxHeaderLayout, planes) == 0x41);
static_assert(offsetof(PcxHeaderLayout, bytes_per_line) == 0x42);
static_assert(sizeof(PcxHeaderLayout) == 0x80);

struct PcxHeader : View<PcxHeader, PcxHeaderLayout> {
	using View::View;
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

// The engine's surface (vtable 0x006711d0), 0x2b8
// bytes, which holds one of jgl's surfaces and is what the decoders and the
// dotted lines draw into, and what the PCX reader reads a file into; its
// methods are thiscall. jgl's surface keeps it as its owner, and jgl's
// destructor clears its `jgl_surface`.
struct SurfaceLayout {
	vptr vtable;                       // 0x00, slots below
	gaddr<struct JglSurface> jgl_surface; // 0x04, or null; jgl_surface's slots below
	uint32_t jgl_flags;                // 0x08, which the jgl surface is made with; 1 once one is made
	// Hooks, cdecl, which the surface's own code never sets: one that the
	// text drawing calls with (text, x, y, length) and whose result, if not
	// 0, it returns instead of drawing, and one that the paragraph drawing
	// calls with each paragraph's (node id, kind) before it draws it.
	Code<uint32_t(gaddr<const char>, int32_t, int32_t, int32_t)> draw_text_hook; // 0x0c
	Code<void(int32_t, uint32_t)> paragraph_hook; // 0x10
	// Wrapped text: the indent of the lines after the first, which the
	// surface's own code never sets; what is left of it to apply, taken from `indent`
	// as a text starts and cleared after its first line; and the count of
	// lines that the last wrapped text took.
	int32_t indent;                    // 0x14
	int32_t pending_indent;            // 0x18
	uint32_t lines;                    // 0x1c
	uint32_t kind;                     // 0x20, surface_init's fifth argument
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
	gaddr<struct Sprite> dropdown_arrow; // 0x54
	uint32_t unused_58;                // 0x58
	// A font for each style (surface_set_font), the first the default font,
	// and for each style, which the constructor and release set: the text's
	// colour (0, and -1 for the others, which use the first style's), its
	// shadow's (-1, none) and the shadow's offset (2, 2). A colour is an
	// index into the palette, or with bit 31 an RGB colour.
	gaddr<DrawingFont> fonts[4];       // 0x5c
	int32_t text_colors[4];            // 0x6c
	int32_t shadow_colors[4];          // 0x7c
	int32_t shadow_dx[4];              // 0x8c
	int32_t shadow_dy[4];              // 0x9c
	gaddr<Palette> own_palette;        // 0xac, that the reader made, or null
	// The hypertext links of the text drawn last, of at most 0x28, which
	// surface_reset_links forgets: their count, the spots where they were
	// drawn (a table, table_construct, of entries of 0x20 bytes: the
	// link's index and its rectangle), and each one's target: a number, or
	// -1 for a name, which is copied into a block of the heap (-2 for none).
	uint32_t link_count;               // 0xb0
	embed<RegionMap> link_spots;         // 0xb4
	int32_t link_targets[0x28];        // 0x114
	gaddr<char> link_names[0x28];      // 0x1b4, which release frees
	// The drop-downs' spots, of their text and of their arrows, of at
	// most 20 (surface_reset_dropdowns), and their count.
	embed<RegionMap> dropdown_spots;     // 0x254, as link_spots
	uint32_t dropdown_count;           // 0x2b4
};
static_assert(offsetof(SurfaceLayout, jgl_surface) == 0x04);
static_assert(offsetof(SurfaceLayout, jgl_flags) == 0x08);
static_assert(offsetof(SurfaceLayout, draw_text_hook) == 0x0c);
static_assert(offsetof(SurfaceLayout, paragraph_hook) == 0x10);
static_assert(offsetof(SurfaceLayout, indent) == 0x14);
static_assert(offsetof(SurfaceLayout, pending_indent) == 0x18);
static_assert(offsetof(SurfaceLayout, lines) == 0x1c);
static_assert(offsetof(SurfaceLayout, kind) == 0x20);
static_assert(offsetof(SurfaceLayout, unused_24) == 0x24);
static_assert(offsetof(SurfaceLayout, pixel_format_set) == 0x28);
static_assert(offsetof(SurfaceLayout, unused_2c) == 0x2c);
static_assert(offsetof(SurfaceLayout, draw_style) == 0x30);
static_assert(offsetof(SurfaceLayout, wrap_style) == 0x34);
static_assert(offsetof(SurfaceLayout, measure_style) == 0x38);
static_assert(offsetof(SurfaceLayout, tag) == 0x3c);
static_assert(offsetof(SurfaceLayout, markup) == 0x40);
static_assert(offsetof(SurfaceLayout, dropdown) == 0x44);
static_assert(offsetof(SurfaceLayout, wrap_dropdown) == 0x48);
static_assert(offsetof(SurfaceLayout, measure_dropdown) == 0x4c);
static_assert(offsetof(SurfaceLayout, draw_dropdown) == 0x50);
static_assert(offsetof(SurfaceLayout, dropdown_arrow) == 0x54);
static_assert(offsetof(SurfaceLayout, unused_58) == 0x58);
static_assert(offsetof(SurfaceLayout, fonts) == 0x5c);
static_assert(offsetof(SurfaceLayout, text_colors) == 0x6c);
static_assert(offsetof(SurfaceLayout, shadow_colors) == 0x7c);
static_assert(offsetof(SurfaceLayout, shadow_dx) == 0x8c);
static_assert(offsetof(SurfaceLayout, shadow_dy) == 0x9c);
static_assert(offsetof(SurfaceLayout, own_palette) == 0xac);
static_assert(offsetof(SurfaceLayout, link_count) == 0xb0);
static_assert(offsetof(SurfaceLayout, link_spots) == 0xb4);
static_assert(offsetof(SurfaceLayout, link_targets) == 0x114);
static_assert(offsetof(SurfaceLayout, link_names) == 0x1b4);
static_assert(offsetof(SurfaceLayout, dropdown_spots) == 0x254);
static_assert(offsetof(SurfaceLayout, dropdown_count) == 0x2b4);
static_assert(sizeof(SurfaceLayout) == 0x2b8);

struct Surface : View<Surface, SurfaceLayout> {
	using View::View;
	VptrField vfptr() const { return vtable(); }
	CIV3_FIELDS(vtable, jgl_surface, jgl_flags, draw_text_hook, paragraph_hook, indent, pending_indent, lines, kind,
	            unused_24, pixel_format_set, unused_2c, draw_style, wrap_style, measure_style, tag, markup,
	            dropdown, wrap_dropdown, measure_dropdown, draw_dropdown, dropdown_arrow, unused_58, fonts,
	            text_colors, shadow_colors, shadow_dx, shadow_dy, own_palette, link_count, link_spots, link_targets, link_names, dropdown_spots,
	            dropdown_count)

	static constexpr uint32_t size = 0x2b8;
	static constexpr uint32_t link_spots_at = 0xb4, dropdown_spots_at = 0x254;
	// The vtable's slots: 0 (width, height, bits, flags), which is
	// surface_init's with a kind of 0; 1 surface_create (width, height,
	// bits); 2 release (); 3 the scalar deleting destructor (flags); and 4
	// (): the window containing this surface. The standalone Surface
	// returns null (0x005f9930), and Form's thunk subtracts the member's
	// offset (0x00416080). surface_create delegates to the window's resize.
	static constexpr uint32_t delegate_slot = 0x10;
	CIV3_VIRTUAL(delegate_window, delegate_slot, gaddr<Window>())
	// The reader's flags: the palette is the surface's own (`own_palette`;
	// it must be given none), or a new one of the engine's palette list;
	// otherwise the palette it is given, or none. With either, the jgl
	// surface takes the palette's jgl palette once the file is decoded.
	static constexpr uint32_t own_palette_mode = 1, from_list = 2;

	// What surface_init and the reader return, besides jgl's and the
	// decoders' errors.
	enum Error : uint32_t {
		ok = 0,
		bad_argument = 3,    // no path, or a palette given with own_palette_mode
		out_of_memory = 4,   // the own palette not made
		not_found = 6,       // the file not mapped
	};
	// The scalar deleting destructor used for a form's owned background.
	CIV3_VIRTUAL(delete_owned, 0x0c, void(uint32_t))
};

// The vtable slots of jgl's object, which the global
// `jgl` points to, that the surface's methods call, thiscall: a new jgl
// surface of an owner (owner, flags), and the destruction of one (surface).
// Its IsRGB565 (slot 0xb4), which the originals ask before most colours, is
// `xor eax,eax; ret`: every surface is RGB555 (jgl/include/jgl/surface.h,
// SurfaceFormat), so the hand-written code takes RGB555's colours and asks
// it nothing.
namespace jgl_object {
inline constexpr uint32_t window = 0x20;      // (): the game's window (an HWND), which keys are posted to
inline constexpr uint32_t instance = 0x24;    // (): the game's module (an HINSTANCE), as a window's GWL_HINSTANCE gives it [likely]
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
inline constexpr uint32_t clear_colour = 0xc0; // (): the colour that form_clear, surface_clear and form_fill_area fill with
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

// The clip RECT that jgl_surface::clip gives, and the pixel format that
// jgl_surface::format gives (jgl::SurfaceFormat, jgl/include/jgl/surface.h).
struct ClipLayout {
	int32_t left, top, right, bottom;
};
static_assert(sizeof(ClipLayout) == 0x10);
struct Clip : View<Clip, ClipLayout> {
	using View::View;
	CIV3_FIELDS(left, top, right, bottom)
};

struct PixelFormatLayout {
	static constexpr bool partial = true;

	uint32_t bits;                     // 0x00
	uint32_t rgb565;                   // 0x04, 0: RGB555, as every surface is
};
static_assert(offsetof(PixelFormatLayout, rgb565) == 0x04);
struct PixelFormat : View<PixelFormat, PixelFormatLayout> {
	using View::View;
	CIV3_FIELDS(bits, rgb565)
};

// The drawing interfaces owned by jgl. Civ3 uses their vtables so the
// same paths work with either implementation of jgl.
struct JglFont;
struct JglObjectLayout { vptr vtable; };
struct JglObject : View<JglObject, JglObjectLayout> {
	using View::View;
	CIV3_VIRTUAL(window_handle, jgl_object::window, uint32_t())
	CIV3_VIRTUAL(make_font, 0x74, gaddr<JglFont>(gaddr<gaddr<JglFont>>))
	CIV3_VIRTUAL(destroy_font, 0x88, void(gaddr<JglFont>))
	CIV3_VIRTUAL(is_rgb565, jgl_object::is_rgb565, uint32_t())
	CIV3_VIRTUAL(initialize_fonts, 0xb8, uint32_t())
	CIV3_VIRTUAL(shutdown_fonts, 0xbc, void())
	// Slots 0x6c and 0x70 save and restore the display mode around movie playback.
	CIV3_VIRTUAL(set_movie_mode, 0x6c, uint32_t(int32_t, int32_t))
	CIV3_VIRTUAL(restore_movie_mode, 0x70, void())
	CIV3_VIRTUAL(make_palette, 0x78, gaddr<struct JglPalette>(Palette))
	CIV3_VIRTUAL(make_sprite, 0x80, gaddr<JglSprite>(gaddr<gaddr<JglSprite>>, uint32_t))
	CIV3_VIRTUAL(destroy_palette, 0x90, void(gaddr<JglPalette>))
	CIV3_VIRTUAL(destroy_sprite, 0x94, void(gaddr<JglSprite>))
	CIV3_VIRTUAL(get_sprite_scale, 0xa0, void(gaddr<uint32_t>, gaddr<uint32_t>, gaddr<uint32_t>))
	CIV3_VIRTUAL(init_global_palette, 0xc0, uint32_t(Palette, Palette))
	CIV3_VIRTUAL(release_global_palette, 0xc4, uint32_t())
	CIV3_VIRTUAL(make_surface, jgl_object::new_surface, gaddr<struct JglSurface>(Surface, uint32_t))
	CIV3_VIRTUAL(destroy_surface, jgl_object::destroy_surface, uint32_t(struct JglSurface))
	CIV3_VIRTUAL(set_sprite_scale, 0x9c, uint32_t(uint32_t, uint32_t, uint32_t))
	CIV3_VIRTUAL(screen_width, 0xa8, int32_t())
};
CIV3_GLOBAL(jgl_object_ptr, jgl, gaddr<JglObject>);

struct JglSurface : View<JglSurface, JglObjectLayout> {
	using View::View;
	CIV3_VIRTUAL(create, jgl_surface::create, uint32_t(uint32_t, uint32_t, uint32_t, uint32_t))
	CIV3_VIRTUAL(lock, jgl_surface::lock, gaddr<uint8_t>())
	CIV3_VIRTUAL(pixel8, jgl_surface::pixel8, gaddr<uint8_t>(uint32_t, uint32_t))
	CIV3_VIRTUAL(pixel16, jgl_surface::pixel16, gaddr<uint16_t>(uint32_t, uint32_t))
	CIV3_VIRTUAL(bits8, jgl_surface::bits8, gaddr<uint8_t>())
	CIV3_VIRTUAL(bits16, jgl_surface::bits16, gaddr<uint16_t>())
	CIV3_VIRTUAL(unlock, jgl_surface::unlock, uint32_t(uint32_t))
	CIV3_VIRTUAL(device_context, 0x28, uint32_t())
	CIV3_VIRTUAL(set_clip, 0x34, uint32_t(Clip))
	CIV3_VIRTUAL(fill, 0x44, uint32_t(Clip, uint32_t))
	CIV3_VIRTUAL(tint, jgl_surface::tint, uint32_t(Clip, int32_t, int32_t))
	CIV3_VIRTUAL(shade, 0x54, uint32_t(Clip, gaddr<JglSurface>, int32_t, gaddr<const uint16_t>))
	CIV3_VIRTUAL(line, 0x64, void(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t))
	CIV3_VIRTUAL(copy_bounds, jgl_surface::get_bounds, void(Clip))
	CIV3_VIRTUAL(bounds, jgl_surface::bounds, Clip())
	CIV3_VIRTUAL(colour_key, 0xc0, uint32_t())
	CIV3_VIRTUAL(palette, 0xe8, gaddr<struct JglPalette>())
	CIV3_VIRTUAL(copy_masked_area, 0x38, uint32_t(JglSurface, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t))
	CIV3_VIRTUAL(copy_rects, 0x40, uint32_t(JglSurface, Clip, Clip))
	CIV3_VIRTUAL(replace_colour, 0x58, uint32_t(Clip, uint32_t, uint32_t))
	CIV3_VIRTUAL(outline, 0x5c, uint32_t(Clip, uint32_t))
	CIV3_VIRTUAL(copy_at, 0x84, uint32_t(JglSurface, uint32_t, uint32_t))
	CIV3_VIRTUAL(copy_keyed, 0x88, uint32_t(JglSurface, uint32_t, uint32_t, uint32_t))
	CIV3_VIRTUAL(copy_blended, 0x90, uint32_t(JglSurface, uint32_t, uint32_t, uint32_t))
	CIV3_VIRTUAL(copy_shaded, 0xa0, uint32_t(JglSurface, uint32_t, uint32_t, uint32_t))
	CIV3_VIRTUAL(copy_filtered, 0xa4, uint32_t(JglSurface, uint32_t, uint32_t, uint32_t))
	CIV3_VIRTUAL(select_font, jgl_surface::select_font, void(gaddr<gaddr<JglFont>>))
	CIV3_VIRTUAL(deselect_font, jgl_surface::deselect_font, void())
	CIV3_VIRTUAL(set_text_index, jgl_surface::text_index, void(uint32_t))
	CIV3_VIRTUAL(set_text_rgb, jgl_surface::text_rgb, void(uint32_t, uint32_t, uint32_t))
	CIV3_VIRTUAL(text_out, jgl_surface::text_out, void(uint32_t, uint32_t, gaddr<const char>, uint32_t))
	CIV3_VIRTUAL(get_clip, jgl_surface::get_clip, uint32_t(Clip))
	CIV3_VIRTUAL(clip, jgl_surface::clip, Clip())
	// The JGL surface table reaches 0x10002640 and 0x100026a0.
	CIV3_VIRTUAL(reset_clip, jgl_surface::reset_clip, uint32_t())
	// jgl_surface_width and jgl_surface_height at 0x100026b0 and 0x100026c0.
	CIV3_VIRTUAL(width, jgl_surface::width, int32_t())
	CIV3_VIRTUAL(height, jgl_surface::height, int32_t())
	CIV3_VIRTUAL(pitch, jgl_surface::pitch, uint32_t())
	CIV3_VIRTUAL(format, jgl_surface::format, PixelFormat())
	CIV3_VIRTUAL(set_palette, jgl_surface::set_palette, uint32_t(gaddr<JglPalette>))
};

inline JglSurface drawing_surface(const rc::Cpu& c, Surface surface) { return {c, surface.jgl_surface()}; }
CIV3_GLOBAL(default_palette_ptr, default_palette, gaddr<Palette>);
CIV3_GLOBAL(default_font_ptr, default_font, gaddr<struct DrawingFont>);
CIV3_GLOBAL_INIT(surface_markup, surface_markup, uint32_t, 1);
CIV3_GLOBAL(surface_creating, surface_creating, uint32_t);
CIV3_GLOBAL(pcx_list_palette_ptr, pcx_list_palette, gaddr<Palette>);

// jgl's palette's lookup tables of 256 pixels, which
// the 16-bit decoder and lines convert palette indices through.
namespace jgl_palette {
inline constexpr uint32_t lut555 = 0x18;      // ()
inline constexpr uint32_t lut565 = 0x1c;      // (): RGB565's, which no surface takes
} // namespace jgl_palette

struct JglPalette : View<JglPalette, JglObjectLayout> {
	using View::View;
	CIV3_VIRTUAL(initialize, 0x04, void())
	CIV3_VIRTUAL(present, 0x0c, void())
	CIV3_VIRTUAL(get_entries, Palette::jgl_get, uint32_t(gaddr<uint8_t>, uint32_t, uint32_t))
	CIV3_VIRTUAL(set_entries, Palette::jgl_set, uint32_t(gaddr<const uint8_t>, uint32_t, uint32_t))
	CIV3_VIRTUAL(lut555, jgl_palette::lut555, gaddr<const uint16_t>())
	CIV3_VIRTUAL(lut565, jgl_palette::lut565, gaddr<const uint16_t>())
	CIV3_VIRTUAL(entry_colour, 0x20, gaddr<uint8_t>(uint32_t))
};

inline JglPalette drawing_palette(const rc::Cpu& c, Palette palette) { return {c, palette.jgl_palette()}; }

} // namespace civ3
