// The engine's surface: the object that holds one of jgl's surfaces, which
// the PCX decoders and most of the engine's drawing work on, with its
// constructor, destructors and release, the making of its jgl surface, and
// the PCX reader, through which the game loads most of its art: the file
// mapped whole and decoded into the surface, with the palette that the
// reader's flags pick.
//
// They call jgl's object and surfaces, the palettes and the mapped file
// through their vtables, and methods of the engine's.
// The compiler inlined the base's constructor, the default font, the
// mapped file's size and view, the palettes' deleting destructor, the
// reader's string functions and the palette list's `add` but for the
// template's.

#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/pcx.h"
#include "civ3/engine/files.h"
#include "civ3/engine/native/surface_drawing.h"
#include "civ3/ui/regions.h"
#include "civ3/source_literals.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/pcx.h"
#include "civ3/guest/override.h"

#include <cstring>

namespace {


using civ3::call_method;
using civ3::MappedFile;
using civ3::method_at;
using civ3::Palette;
using civ3::PaletteList;
using civ3::Surface;
namespace jgl_object = civ3::jgl_object;
namespace jgl_surface = civ3::jgl_surface;

// What the constructor and release write to the fields after `jgl_flags`,
// but for the first font and those that only the constructor clears, which
// the code writes itself.
void reset_fields(rc::Cpu& c, const Surface& s) {
	s.draw_text_hook() = 0;
	s.paragraph_hook() = 0;
	s.indent() = 0;
	s.pending_indent() = 0;
	s.lines() = 0;
	s.kind() = 0;
	s.unused_24() = 0;
	s.pixel_format_set() = 0;
	s.unused_2c() = -1;
	s.draw_style() = 0;
	s.wrap_style() = 0;
	s.measure_style() = 0;
	s.tag() = 0;
	s.markup() = civ3::surface_markup(c).get();
	s.dropdown() = -1;
	s.wrap_dropdown() = 0;
	s.measure_dropdown() = 0;
	s.draw_dropdown() = 0;
	for (uint32_t k = 0; k < 4; ++k) {
		if (k) s.fonts()[k] = 0;
		s.text_colors()[k] = k ? -1 : 0;
		s.shadow_colors()[k] = -1;
		s.shadow_dx()[k] = 2;
		s.shadow_dy()[k] = 2;
	}
}

// What the constructor writes, but for the tables, which their constructors
// make, and the first font.
void construct_fields(rc::Cpu& c, const Surface& s) {
	s.vtable() = CIV3_VTABLE(surface_vtable).addr;
	s.jgl_surface() = 0;
	for (uint32_t i = 0; i < 0x28; ++i) {
		s.link_names()[i] = 0;
		s.link_targets()[i] = -2;
	}
	s.own_palette() = nullptr;
	s.jgl_flags() = 0;
	reset_fields(c, s);
	s.dropdown_arrow() = 0;
	s.unused_58() = 0;
}

// The flags that init makes the jgl surface with: its own, or the surface's,
// or 1 if neither is given.
uint32_t jgl_flags(const Surface& s, uint32_t flags) {
	if (flags) s.jgl_flags() = flags;
	else if (!s.jgl_flags()) s.jgl_flags() = 1;
	return s.jgl_flags();
}

// The reader's search for the extension's dot, back from the end of the
// name's `length` bytes: it never looks at the first byte, so a name whose
// only dot is first gets the extension too.
bool has_extension(const rc::Cpu& c, uint32_t name, uint32_t length) {
	for (uint32_t p = name + length; p != name; --p)
		if (civ3::Bytes(c, p).at<uint8_t>(0).get() == '.') return true;
	return false;
}

} // namespace

CIV3_HAND_WRITTEN(pcx_decode);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(surface_release);
CIV3_HAND_WRITTEN(surface_init);
CIV3_HAND_WRITTEN(table_construct);
CIV3_HAND_WRITTEN(table_destruct);
CIV3_HAND_WRITTEN(surface_reset_links);
CIV3_HAND_WRITTEN(surface_reset_dropdowns);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(palette_construct);


CIV3_HAND_WRITTEN(palette_destruct);
CIV3_HAND_WRITTEN(palette_list_add);

namespace {

// The palette deleted, its destructor and operator delete inlined, from
// `depth` below the caller's entry.
void delete_palette(rc::Cpu& c, uint32_t depth, uint32_t palette) {
	method_at(c, depth, civ3_palette_destruct, palette);
	civ3::direct_at<civ3::crt::operator_delete>(c, depth, palette);
}

} // namespace

// The constructor: the base's (inlined), the two tables', and the fields
// cleared, the default font the first.
civ3::Surface civ3::engine::surface_construct(rc::Cpu& c, const civ3::Surface s) {
	s.vtable() = CIV3_VTABLE(surface_base_vtable).addr;
	s.jgl_surface() = 0;
	civ3::direct<civ3::ui::table_construct>(c, civ3::RegionMap(c, s.addr + Surface::link_spots_at));
	civ3::direct<civ3::ui::table_construct>(c, civ3::RegionMap(c, s.addr + Surface::dropdown_spots_at));
	construct_fields(c, s);
	s.fonts()[0] = civ3::default_font_ptr(c).get();
	return s;
}
CIV3_ADAPTER(surface_construct, civ3::engine::surface_construct);

// The scalar deleting destructor: the destructor, and the block freed with
// operator delete if `flags` has bit 0.
uint32_t civ3::engine::surface_delete(rc::Cpu& c, uint32_t s, uint32_t flags) {
	civ3::direct<civ3::engine::surface_destruct>(c, civ3::Surface(c, s));
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, s);
	return s;
}
CIV3_ADAPTER(surface_delete, civ3::engine::surface_delete);

// The destructor: release, and the tables' destructors.
uint32_t civ3::engine::surface_destruct(rc::Cpu& c, const civ3::Surface s) {
	s.vtable() = CIV3_VTABLE(surface_vtable).addr;
	civ3::direct<civ3::engine::surface_release>(c, civ3::Surface(c, s.addr));
	civ3::direct<civ3::ui::table_destruct>(c, civ3::RegionMap(c, s.addr + Surface::dropdown_spots_at));
	return (civ3::direct<civ3::ui::table_destruct>(c, civ3::RegionMap(c, s.addr + Surface::link_spots_at)), civ3::previous_result(c));
}
CIV3_ADAPTER(surface_destruct, civ3::engine::surface_destruct);

// release(): the jgl surface destroyed through jgl's object (whose
// destructor clears `jgl_surface`), the own palette deleted unless
// surface_create is making a jgl surface, the links' names freed, and the
// fields cleared, but for `jgl_flags`, the table's and those only the
// constructor clears. The palette's deleting destructor and the heap's free
// are inlined. Returns the -1 that the original's fields take.
uint32_t civ3::engine::surface_release(rc::Cpu& c, const civ3::Surface s) {
	if (const uint32_t jgl = s.jgl_surface()) jgl_object_ptr(c)->destroy_surface(c, jgl);
	if (!civ3::surface_creating(c).get()) {
		if (const uint32_t palette = s.own_palette().get()) {
			delete_palette(c, 0, palette);
			s.own_palette() = nullptr;
		}
	}
	for (uint32_t i = 0; i < 0x28; ++i) {
		if (const uint32_t block = s.link_names()[i]) {
			civ3::direct<civ3::crt::free>(c, block);
			s.link_names()[i] = 0;
		}
		s.link_targets()[i] = -2;
	}
	reset_fields(c, s);
	s.fonts()[0] = civ3::default_font_ptr(c).get();
	return 0xFFFFFFFFu;
}
CIV3_ADAPTER(surface_release, civ3::engine::surface_release);

// init(width, height, bits, flags, kind, unused): the surface released, and
// a jgl surface made of it through jgl's object (with `flags`, or 1 if
// neither they nor the surface's are given) and created of that size and
// bits. Returns 0, the tables reset and the fonts set, or the jgl surface's
// error, the surface released again.
uint32_t civ3::engine::surface_init(rc::Cpu& c, civ3::Surface s, uint32_t width, uint32_t height, uint32_t bits, uint32_t flags, uint32_t kind, uint32_t) {
	civ3::direct<civ3::engine::surface_release>(c, civ3::Surface(c, s.addr));
	s.jgl_surface() = jgl_object_ptr(c)->make_surface(c, s, jgl_flags(s, flags));
	if (const uint32_t r = drawing_surface(c, s).create(c, width, height, bits, s.jgl_flags())) {
		civ3::direct<civ3::engine::surface_release>(c, civ3::Surface(c, s.addr));
		return r;
	}
	civ3::direct<civ3::engine::surface_reset_links>(c, civ3::Surface(c, s.addr));
	civ3::direct<civ3::engine::surface_reset_dropdowns>(c, civ3::Surface(c, s.addr));
	call_method(c, civ3_surface_set_font, s.addr, {civ3::default_font_ptr(c).get(), 0, 0, 0});
	s.kind() = kind;
	return Surface::ok;
}
CIV3_ADAPTER(surface_init, civ3::engine::surface_init);

// create(width, height, bits): a jgl surface of the size and bits, made by
// init with the surface's kind, or by the delegate, if the surface has one,
// as a surface of flags 1. surface_creating is set meanwhile. Returns init's
// or the delegate's result.
uint32_t civ3::engine::surface_create(rc::Cpu& c, civ3::Surface s, uint32_t width, uint32_t height, uint32_t bits) {
	civ3::surface_creating(c) = 1;
	uint32_t r;
	if (s.delegated_surface(c)) {
		r = s.delegated_surface(c).create_delegated(c, width, height, 1, bits);
	} else {
		r = civ3::direct<civ3::engine::surface_init>(c, civ3::Surface(c, s.addr), width, height, bits, 0, s.kind(),
			0);
	}
	civ3::surface_creating(c) = 0;
	return r;
}
CIV3_ADAPTER(surface_create, civ3::engine::surface_create);

// read(path, palette, first, count, flags): the PCX file at `path` (".pcx"
// added if its name has no dot) mapped and decoded into the surface, which
// the decoder makes of the image's size (pcx.cpp), with the file's colours
// `first` to `first + count - 1` loaded into the palette: with
// Surface::own_palette_mode the surface's own (made once, and no palette may
// be given), with Surface::from_list a new one of the engine's palette list
// (the own one deleted), otherwise `palette`. With either mode the jgl
// surface then takes the palette. Returns 3 without a path or with a palette
// given in own mode, 4 if the own palette cannot be made, 6 if the file
// cannot be mapped, or the decoder's result. The mapped file's size and
// view, strcat and the name's search are inlined.
uint32_t civ3::engine::pcx_read(rc::Cpu& c, civ3::Surface s, uint32_t path, uint32_t given, uint32_t first, uint32_t count, uint32_t flags) {
	// The mapped file and the name, and the calls below them.
	constexpr uint32_t depth = 0x124;
	const civ3::Frame frame(c);
	const MappedFile mapped = frame.local<MappedFile>(depth);
	const uint32_t name = frame.local<char[0x110]>(0x110).addr;
	civ3::direct_at<civ3::engine::mapped_file_construct>(c, depth, mapped);
	const uint32_t r = [&]() -> uint32_t {
		if (!path) return Surface::bad_argument;
		uint32_t palette = given;
		if (flags & Surface::own_palette_mode) {
			if (given) return Surface::bad_argument;
			if (!s.own_palette()) {
				const uint32_t block = civ3::direct_at<civ3::crt::operator_new>(c, depth, Palette::size).addr;
				s.own_palette().set(block ? method_at(c, depth, civ3_palette_construct, block) : 0);
				if (!s.own_palette()) return Surface::out_of_memory;
			}
			palette = s.own_palette().get();
			Palette(c, palette).make_palette_at(c, depth);
		} else if (flags & Surface::from_list) {
			if (const uint32_t own = s.own_palette().get()) {
				delete_palette(c, depth, own);
				s.own_palette() = nullptr;
			}
			// The palette list's add, but for the template's.
			const PaletteList list = civ3::the_palette_list(c);
			list.made() = nullptr;
			method_at(c, depth, civ3_palette_list_add, list.addr, {0});
			palette = list.made().get();
			Palette(c, palette).make_palette_at(c, depth);
			civ3::pcx_list_palette_ptr(c).set(palette);
		}
		// strcat(name, path) of an empty name, and ".pcx" after it without a
		// dot.
		const auto length = static_cast<uint32_t>(civ3::Bytes(c, path).str().size());
		civ3::Bytes(c, name).copy(civ3::Bytes(c, path), length + 1);
		if (!has_extension(c, name, length))
			civ3::Bytes(c, name + length).strcpy(::civ3::source_literals::str_pcx.get());
		if (!civ3::direct_at<civ3::engine::mapped_file_open>(c, depth, mapped, name,
			MappedFile::sequential).addr)
			return Surface::not_found;
		const uint32_t view = mapped.view().get();
		// GetFileSize of the file that open measured.
		const uint32_t size = mapped.file_size();
		const uint32_t decoded = civ3::direct_at<civ3::engine::pcx_decode>(c, depth, s.addr, view, size, palette,
			first, count);
		if (!decoded && flags & (Surface::own_palette_mode | Surface::from_list))
			drawing_surface(c, s).set_palette_at(c, depth, Palette(c, palette).jgl_palette());
		return decoded;
	}();
	civ3::direct_at<civ3::engine::mapped_file_destruct>(c, depth, mapped);
	return r;
}
CIV3_ADAPTER(pcx_read, civ3::engine::pcx_read);


// The surface's width: its jgl surface's, or 0 without one.
uint32_t civ3::engine::surface_width(rc::Cpu& c, const civ3::Surface surface) {
	if (!surface.jgl_surface()) return 0;
	return drawing_surface(c, surface).width(c);
}
CIV3_ADAPTER(surface_width, civ3::engine::surface_width);

// surface_bits16(): its jgl surface's 16-bit pixels (bits16, a tail call),
// or null for a surface without one.
uint32_t civ3::engine::surface_bits16(rc::Cpu& c, civ3::Surface surface) {
	const JglSurface graphics = drawing_surface(c, surface);
	return graphics ? graphics.bits16(c) : 0;
}
CIV3_ADAPTER(surface_bits16, civ3::engine::surface_bits16);
