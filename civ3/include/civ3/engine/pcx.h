// The engine's PCX decoders and its surface (docs/re/engine.md, "PCX images"
// and "The engine's surface"): the file's header, and the engine's surface
// that the pixels are decoded into and the PCX reader reads files into,
// which holds one of jgl's surfaces (docs/re/jgl.md, 2.4).
#pragma once

#include "civ3/engine/flc.h"
#include "civ3/view.h"

namespace civ3 {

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
	CIV3_FIELD(manufacturer) CIV3_FIELD(version) CIV3_FIELD(encoding) CIV3_FIELD(bits_per_pixel) CIV3_FIELD(xmin)
	CIV3_FIELD(ymin) CIV3_FIELD(xmax) CIV3_FIELD(ymax) CIV3_FIELD(planes) CIV3_FIELD(bytes_per_line)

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

// The engine's surface (vtable Steam 0x0068e2cc, GOG 0x006711d0), 0x2b8
// bytes, which holds one of jgl's surfaces and is what the decoders and the
// dotted lines draw into, and what the PCX reader reads a file into; its
// methods are thiscall. jgl's surface keeps it as its owner, and jgl's
// destructor clears its `jgl_surface` (docs/re/jgl.md, 2.3).
struct SurfaceLayout {
	uint32_t vtable;                   // 0x00, slots below
	uint32_t jgl_surface;              // 0x04, or null; jgl_surface's slots below
	uint32_t jgl_flags;                // 0x08, which the jgl surface is made with; 1 once one is made
	// Hooks, cdecl, which the surface's own code never sets: one
	// that the text drawing (Steam 0x00611fe0) calls with (text, x, y,
	// length) and whose result, if not 0, it returns instead of drawing,
	// and one that the paragraph drawing (Steam 0x00611400) calls with each
	// paragraph's (text, kind) before it draws it.
	uint32_t draw_text_hook;           // 0x0c
	uint32_t paragraph_hook;           // 0x10
	// Wrapped text: the indent of the lines after the first, which the
	// surface's own code never sets; what is left of it to apply, taken from `indent`
	// as a text starts and cleared after its first line; and the count of
	// lines that the last wrapped text took.
	int32_t indent;                    // 0x14
	int32_t pending_indent;            // 0x18
	uint32_t lines;                    // 0x1c
	uint32_t kind;                     // 0x20, surface_init's fifth argument
	uint32_t unused_24;                // 0x24, cleared by the constructor and release; nothing in the engine reads it
	// Whether the OpenGL renderer (Steam 0x0064e220) has set the pixel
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
	uint32_t dropdown_arrow;           // 0x54
	uint32_t unused_58;                // 0x58
	// A font for each style (surface_set_font), the first the default font,
	// and for each style, which the constructor and release set: the text's
	// colour (0, and -1 for the others, which use the first style's), its
	// shadow's (-1, none) and the shadow's offset (2, 2). A colour is an
	// index into the palette, or with bit 31 an RGB colour.
	uint32_t fonts[4];                 // 0x5c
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
	uint32_t link_spots[0x18];         // 0xb4
	int32_t link_targets[0x28];        // 0x114
	uint32_t link_names[0x28];         // 0x1b4, which release frees
	// The drop-downs' spots, of their text and of their arrows, of at
	// most 20 (surface_reset_dropdowns), and their count.
	uint32_t dropdown_spots[0x18];     // 0x254, as link_spots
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
	CIV3_FIELD(vtable) CIV3_FIELD(jgl_surface) CIV3_FIELD(jgl_flags) CIV3_FIELD(draw_text_hook)
	CIV3_FIELD(paragraph_hook) CIV3_FIELD(indent) CIV3_FIELD(pending_indent) CIV3_FIELD(lines) CIV3_FIELD(kind)
	CIV3_FIELD(unused_24) CIV3_FIELD(pixel_format_set) CIV3_FIELD(unused_2c) CIV3_FIELD(draw_style)
	CIV3_FIELD(wrap_style) CIV3_FIELD(measure_style) CIV3_FIELD(tag) CIV3_FIELD(markup) CIV3_FIELD(dropdown)
	CIV3_FIELD(wrap_dropdown) CIV3_FIELD(measure_dropdown) CIV3_FIELD(draw_dropdown) CIV3_FIELD(dropdown_arrow)
	CIV3_FIELD(unused_58) CIV3_FIELD(fonts) CIV3_FIELD(text_colors) CIV3_FIELD(shadow_colors) CIV3_FIELD(shadow_dx)
	CIV3_FIELD(shadow_dy) CIV3_FIELD(own_palette) CIV3_FIELD(link_count) CIV3_FIELD(link_targets)
	CIV3_FIELD(link_names) CIV3_FIELD(dropdown_count)

	static constexpr uint32_t size = 0x2b8;
	static constexpr uint32_t link_spots_at = 0xb4, dropdown_spots_at = 0x254;
	// The vtable's slots: 0 (width, height, bits, flags), which is
	// surface_init's with a kind of 0; 1 surface_create (width, height,
	// bits); 2 release (); 3 the scalar deleting destructor (flags); and 4
	// (): another surface that this one stands for, or null (none for the
	// engine's surface itself). The decoders decode into 16 bits only
	// through one, and surface_create has it make the jgl surface, through
	// its slot 3 (width, height, 1, bits).
	static constexpr uint32_t delegate = 0x10, delegate_create = 0x0c;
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
};

// The vtable slots of jgl's object (docs/re/jgl.md, 2.2), which the global
// `jgl` points to, that the surface's methods call, thiscall: a new jgl
// surface of an owner (owner, flags), and the destruction of one (surface).
namespace jgl_object {
inline constexpr uint32_t new_surface = 0x7c;
inline constexpr uint32_t destroy_surface = 0x8c;
} // namespace jgl_object

// The vtable slots of jgl's surfaces (docs/re/jgl.md, 2.4) that the decoders
// and the lines call, all thiscall.
namespace jgl_surface {
inline constexpr uint32_t create = 0x04;      // (width, height, bits, flags, which jgl ignores): 0, or an error
inline constexpr uint32_t pixel8 = 0x14;      // (x, y): the pixel's address
inline constexpr uint32_t bits8 = 0x18;       // (): the pixels, locked
inline constexpr uint32_t pixel16 = 0x1c;     // (x, y), as pixel8
inline constexpr uint32_t bits16 = 0x20;      // (), as bits8
inline constexpr uint32_t unlock = 0x24;      // (1), after the caller has written them
inline constexpr uint32_t clip = 0xcc;        // (): the clip RECT
inline constexpr uint32_t pitch = 0xe0;       // (): in pixels
inline constexpr uint32_t format = 0xe4;      // (): its pixel format, the bits at +0 and the colour format at +4
inline constexpr uint32_t set_palette = 0xec; // (jgl palette)
} // namespace jgl_surface

// The clip RECT that jgl_surface::clip gives, and the pixel format that
// jgl_surface::format gives: 0 for RGB555, 1 for RGB565.
struct ClipLayout {
	int32_t left, top, right, bottom;
};
static_assert(sizeof(ClipLayout) == 0x10);
struct Clip : View<Clip, ClipLayout> {
	using View::View;
	CIV3_FIELD(left) CIV3_FIELD(top) CIV3_FIELD(right) CIV3_FIELD(bottom)
};

struct PixelFormatLayout {
	static constexpr bool partial = true;

	uint32_t bits;                     // 0x00
	uint32_t rgb565;                   // 0x04, 0 for RGB555, 1 for RGB565
};
static_assert(offsetof(PixelFormatLayout, rgb565) == 0x04);
struct PixelFormat : View<PixelFormat, PixelFormatLayout> {
	using View::View;
	CIV3_FIELD(bits) CIV3_FIELD(rgb565)
};

// jgl's palette's lookup tables of 256 pixels (docs/re/jgl.md, 2.6), which
// the 16-bit decoder and lines convert palette indices through.
namespace jgl_palette {
inline constexpr uint32_t lut555 = 0x18;      // ()
inline constexpr uint32_t lut565 = 0x1c;      // ()
} // namespace jgl_palette

// The exception registration of a function with objects to destroy, at `at`
// in its frame: the previous registration, the function's handler and its
// state, -1 for none. It is linked into fs:[0] while it lives, as code that
// the function calls links its own registrations to it and saves the link in
// its frame. Guest exceptions are never dispatched (docs/ARCHITECTURE.md,
// "Exceptions"), so nothing reads the state that the original updates as
// its objects are made and destroyed, but where later code reads it below
// the stack (`state`).
class Registration {
public:
	Registration(rc::Cpu& c, uint32_t at, uint32_t handler) : c_(c), at_(at), previous_(rc::rd32(c.mem, c.fs_base)) {
		rc::wr32(c.mem, at, previous_);
		rc::wr32(c.mem, at + 4, handler);
		state(0xFFFFFFFFu);
		rc::wr32(c.mem, c.fs_base, at);
	}
	~Registration() { rc::wr32(c_.mem, c_.fs_base, previous_); }
	Registration(const Registration&) = delete;
	Registration& operator=(const Registration&) = delete;

	void state(uint32_t s) const { rc::wr32(c_.mem, at_ + 8, s); }

private:
	rc::Cpu& c_;
	uint32_t at_, previous_;
};

// The method at byte offset `slot` of the vtable of the guest object `self`,
// called `depth` bytes below the entry esp (civ3::call_at).
inline uint32_t virtual_at(rc::Cpu& c, uint32_t depth, uint32_t self, uint32_t slot,
                           std::initializer_list<uint32_t> args = {}) {
	c.ecx = self;
	return call_indirect_at(c, depth, rc::rd32(c.mem, rc::rd32(c.mem, self) + slot), args);
}

// The recompiled or hand-written method `fn` of `self`, called the same way.
inline uint32_t method_at(rc::Cpu& c, uint32_t depth, rc::HostFn fn, uint32_t self,
                          std::initializer_list<uint32_t> args = {}, uint32_t ret = rc::return_to_host) {
	c.ecx = self;
	return call_at(c, depth, fn, args, ret);
}

// The caller's ebx, esi, edi and ebp, given back at the end of the scope:
// GOG's functions keep their variables in them, and the code sets them as
// the original holds them where its callees save them below the stack.
struct CalleeSaved {
	rc::Cpu& c;
	const uint32_t ebx, esi, edi, ebp;
	explicit CalleeSaved(rc::Cpu& c) : c(c), ebx(c.ebx), esi(c.esi), edi(c.edi), ebp(c.ebp) {}
	~CalleeSaved() {
		c.ebx = ebx;
		c.esi = esi;
		c.edi = edi;
		c.ebp = ebp;
	}
	CalleeSaved(const CalleeSaved&) = delete;
	CalleeSaved& operator=(const CalleeSaved&) = delete;
};

} // namespace civ3
