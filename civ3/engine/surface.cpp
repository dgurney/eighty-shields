// The engine's surface: the object that holds one of jgl's surfaces, which
// the PCX decoders and most of the engine's drawing work on, with its
// constructor, destructors and release, the making of its jgl surface, and
// the PCX reader, through which the game loads most of its art: the file
// mapped whole and decoded into the surface, with the palette that the
// reader's flags pick.
//
// They call jgl's object and surfaces, the palettes and the mapped file
// through their vtables, and methods of the engine's that stay recompiled.
// The compiler inlined the base's constructor, the default font, the
// mapped file's size and view, the palettes' deleting destructor, the
// reader's string functions and the palette list's `add` but for the
// template's.

#include "civ3/crt/runtime.h"
#include "civ3/engine/pcx.h"
#include "civ3/override.h"

#include <cstring>

namespace {

uint8_t rd8(const rc::Cpu& c, uint32_t a) { return rc::rd8(c.mem, a); }
uint32_t rd32(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
void wr32(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }

using civ3::call_method;
using civ3::call_virtual;
using civ3::MappedFile;
using civ3::method_at;
using civ3::Palette;
using civ3::PaletteList;
using civ3::Surface;
using civ3::virtual_at;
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
	s.markup() = rd32(c, civ3::globals::surface_markup);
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
	s.vtable() = civ3::globals::surface_vtable;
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

// A virtual call of jgl's object.
uint32_t call_jgl(rc::Cpu& c, uint32_t slot, std::initializer_list<uint32_t> args) {
	return call_virtual(c, rd32(c, civ3::globals::jgl), slot, args);
}

// The reader's search for the extension's dot, back from the end of the
// name's `length` bytes: it never looks at the first byte, so a name whose
// only dot is first gets the extension too.
bool has_extension(const rc::Cpu& c, uint32_t name, uint32_t length) {
	for (uint32_t p = name + length; p != name; --p)
		if (rd8(c, p) == '.') return true;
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
CIV3_THISCALL(surface_construct, 0) {
	const Surface s(c, c.ecx);
	s.vtable() = civ3::globals::surface_base_vtable;
	s.jgl_surface() = 0;
	call_method(c, civ3_table_construct, s.addr + Surface::link_spots_at);
	call_method(c, civ3_table_construct, s.addr + Surface::dropdown_spots_at);
	construct_fields(c, s);
	s.fonts()[0] = rd32(c, civ3::globals::default_font);
	return s.addr;
}

// The scalar deleting destructor: the destructor, and the block freed with
// operator delete if `flags` has bit 0.
CIV3_THISCALL(surface_delete, 1) {
	const uint32_t s = c.ecx, flags = A(0);
	call_method(c, civ3_surface_destruct, s);
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, s);
	return s;
}

// The destructor: release, and the tables' destructors.
CIV3_THISCALL(surface_destruct, 0) {
	const Surface s(c, c.ecx);
	s.vtable() = civ3::globals::surface_vtable;
	call_method(c, civ3_surface_release, s.addr);
	call_method(c, civ3_table_destruct, s.addr + Surface::dropdown_spots_at);
	return call_method(c, civ3_table_destruct, s.addr + Surface::link_spots_at);
}

// release(): the jgl surface destroyed through jgl's object (whose
// destructor clears `jgl_surface`), the own palette deleted unless
// surface_create is making a jgl surface, the links' names freed, and the
// fields cleared, but for `jgl_flags`, the table's and those only the
// constructor clears. The palette's deleting destructor and the heap's free
// are inlined. Returns the -1 that the original's fields take.
CIV3_THISCALL(surface_release, 0) {
	const Surface s(c, c.ecx);
	if (const uint32_t jgl = s.jgl_surface()) call_jgl(c, jgl_object::destroy_surface, {jgl});
	if (!rd32(c, civ3::globals::surface_creating)) {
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
	s.fonts()[0] = rd32(c, civ3::globals::default_font);
	return 0xFFFFFFFFu;
}

// init(width, height, bits, flags, kind, unused): the surface released, and
// a jgl surface made of it through jgl's object (with `flags`, or 1 if
// neither they nor the surface's are given) and created of that size and
// bits. Returns 0, the tables reset and the fonts set, or the jgl surface's
// error, the surface released again.
CIV3_THISCALL(surface_init, 6) {
	const Surface s(c, c.ecx);
	const uint32_t width = A(0), height = A(1), bits = A(2), flags = A(3), kind = A(4);
	call_method(c, civ3_surface_release, s.addr);
	s.jgl_surface() = call_jgl(c, jgl_object::new_surface, {s.addr, jgl_flags(s, flags)});
	if (const uint32_t r = call_virtual(c, s.jgl_surface(), jgl_surface::create, {width, height, bits, s.jgl_flags()})) {
		call_method(c, civ3_surface_release, s.addr);
		return r;
	}
	call_method(c, civ3_surface_reset_links, s.addr);
	call_method(c, civ3_surface_reset_dropdowns, s.addr);
	call_method(c, civ3_surface_set_font, s.addr, {rd32(c, civ3::globals::default_font), 0, 0, 0});
	s.kind() = kind;
	return Surface::ok;
}

// create(width, height, bits): a jgl surface of the size and bits, made by
// init with the surface's kind, or by the delegate, if the surface has one,
// as a surface of flags 1. surface_creating is set meanwhile. Returns init's
// or the delegate's result.
CIV3_THISCALL(surface_create, 3) {
	const Surface s(c, c.ecx);
	const uint32_t width = A(0), height = A(1), bits = A(2);
	wr32(c, civ3::globals::surface_creating, 1);
	uint32_t r;
	if (call_virtual(c, s.addr, Surface::delegate)) {
		const uint32_t other = call_virtual(c, s.addr, Surface::delegate);
		r = call_virtual(c, other, Surface::delegate_create, {width, height, 1, bits});
	} else {
		r = call_method(c, civ3_surface_init, s.addr, {width, height, bits, 0, s.kind(), 0});
	}
	wr32(c, civ3::globals::surface_creating, 0);
	return r;
}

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
CIV3_THISCALL(pcx_read, 5) {
	const Surface s(c, c.ecx);
	const uint32_t path = A(0), given = A(1), first = A(2), count = A(3), flags = A(4);
	// The mapped file and the name, and the calls below them.
	constexpr uint32_t depth = 0x124;
	const uint32_t file = c.esp - depth, name = c.esp - 0x110;
	method_at(c, depth, civ3_mapped_file_construct, file);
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
			virtual_at(c, depth, palette, Palette::make);
		} else if (flags & Surface::from_list) {
			if (const uint32_t own = s.own_palette().get()) {
				delete_palette(c, depth, own);
				s.own_palette() = nullptr;
			}
			// The palette list's add, but for the template's.
			const PaletteList list(c, civ3::globals::palette_list);
			list.made() = nullptr;
			method_at(c, depth, civ3_palette_list_add, list.addr, {0});
			palette = list.made().get();
			virtual_at(c, depth, palette, Palette::make);
			wr32(c, civ3::globals::pcx_list_palette, palette);
		}
		// strcat(name, path) of an empty name, and ".pcx" after it without a
		// dot.
		const auto length = static_cast<uint32_t>(std::strlen(civ3::ptr(c, path)));
		std::memcpy(civ3::ptr(c, name), civ3::ptr(c, path), length + 1);
		if (!has_extension(c, name, length))
			std::memcpy(civ3::ptr(c, name + length), civ3::ptr(c, civ3::globals::str_pcx), 5);
		if (!method_at(c, depth, civ3_mapped_file_open, file, {name, MappedFile::sequential}))
			return Surface::not_found;
		const MappedFile mapped(c, file);
		const uint32_t view = mapped.view().get();
		// GetFileSize of the file that open measured.
		const uint32_t size = mapped.file_size();
		const uint32_t decoded = method_at(c, depth, civ3_pcx_decode, s.addr, {view, size, palette, first, count});
		if (!decoded && flags & (Surface::own_palette_mode | Surface::from_list))
			virtual_at(c, depth, s.jgl_surface(), jgl_surface::set_palette, {Palette(c, palette).jgl_palette()});
		return decoded;
	}();
	method_at(c, depth, civ3_mapped_file_destruct, file);
	return r;
}


// The surface's width: its jgl surface's, or 0 without one.
CIV3_THISCALL(surface_width, 0) {
	const civ3::Surface surface(c, c.ecx);
	if (!surface.jgl_surface()) return 0;
	return civ3::call_virtual(c, surface.jgl_surface(), civ3::jgl_surface::width);
}

// surface_bits16(): its jgl surface's 16-bit pixels (bits16, a tail call),
// or null for a surface without one.
CIV3_THISCALL(surface_bits16, 0) {
	const uint32_t jgl_surface = rc::rd32(c.mem, c.ecx + 4);
	if (!jgl_surface) return 0;
	return civ3::virtual_at(c, 0, jgl_surface, civ3::jgl_surface::bits16);
}
