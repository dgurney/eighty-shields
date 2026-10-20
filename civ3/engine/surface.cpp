// The engine's surface (docs/re/engine.md, "The engine's surface"): the
// object that holds one of jgl's surfaces, which the PCX decoders and most of
// the engine's drawing work on, with its constructor, destructors and
// release, the making of its jgl surface, and the PCX reader, through which
// the game loads most of its art: the file mapped whole and decoded into the
// surface, with the palette that the reader's flags pick.
//
// They call jgl's object and surfaces, the palettes and the mapped file
// through their vtables, and methods of the engine's that stay recompiled,
// whose code runs on the same stack, so every function keeps the original's
// frame and the registers its callees see (override.h, civ3::push). Steam's
// are compiled without optimisation, each in a frame of its own
// (civ3::enter_frame) that holds its locals; GOG's compiler kept them in
// registers and inlined the base's constructor, the default font, the mapped
// file's size and view, the palettes' deleting destructor, the reader's
// string functions and the palette list's `add` but for the template's: the
// code keeps each release's.

#include "civ3/engine/pcx.h"
#include "civ3/override.h"

namespace {

using civ3::pop;
using civ3::push;

uint8_t rd8(const rc::Cpu& c, uint32_t a) { return rc::rd8(c.mem, a); }
uint32_t rd32(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
void wr8(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr8(c.mem, a, static_cast<uint8_t>(v)); }
void wr32(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }

using civ3::MappedFile;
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

} // namespace

CIV3_HAND_WRITTEN(operator_new);
CIV3_HAND_WRITTEN(operator_delete);
CIV3_HAND_WRITTEN(mapped_file_open);
CIV3_HAND_WRITTEN(pcx_decode);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(surface_release);
CIV3_HAND_WRITTEN(surface_init);
CIV3_RECOMPILED(table_construct);
CIV3_RECOMPILED(table_destruct);
CIV3_RECOMPILED(surface_reset_links);
CIV3_RECOMPILED(surface_reset_dropdowns);
CIV3_RECOMPILED(surface_set_font);
CIV3_RECOMPILED(mapped_file_construct);
CIV3_RECOMPILED(mapped_file_destruct);
CIV3_RECOMPILED(palette_construct);

#ifdef CIV3_RELEASE_STEAM

CIV3_RECOMPILED(surface_base_construct);
CIV3_RECOMPILED(default_font_get);
CIV3_RECOMPILED(mapped_file_size);
CIV3_RECOMPILED(mapped_file_view);
CIV3_RECOMPILED(palette_delete);
CIV3_RECOMPILED(palette_list_add);
CIV3_HAND_WRITTEN(heap_free);
CIV3_HAND_WRITTEN(string_clear);
CIV3_HAND_WRITTEN(string_append);
CIV3_HAND_WRITTEN(strlen);

namespace {

// Steam's methods start alike: the frame, and `this` in its first local.
uint32_t enter_method(rc::Cpu& c, uint32_t locals) {
	const uint32_t self = c.ecx;
	const uint32_t frame = civ3::enter_frame(c, locals);
	wr32(c, frame - 4, self);
	return frame;
}

// Those with an exception registration, whose try level is at ebp - 4, have
// it before their locals, and `this` in the first local after it.
uint32_t enter_registered(rc::Cpu& c, uint32_t handler, uint32_t locals) {
	const uint32_t self = c.ecx;
	push(c, c.ebp);
	c.ebp = c.esp;
	push(c, 0xFFFFFFFFu);
	push(c, handler);
	c.eax = rd32(c, c.fs_base);
	push(c, c.eax);
	wr32(c, c.fs_base, c.esp);
	c.esp -= locals;
	push(c, c.ebx);
	push(c, c.esi);
	push(c, c.edi);
	wr32(c, c.ebp - 0x10, self);
	return c.ebp;
}

// And end alike: `pop edi; pop esi; pop ebx` from below the `saved` bytes
// under ebp, then the frame left; a registered one first puts the
// registration it found back into fs:[0], through ecx.
void leave_method(rc::Cpu& c, uint32_t saved) {
	c.ebx = rd32(c, c.ebp - saved - 4);
	c.esi = rd32(c, c.ebp - saved - 8);
	c.edi = rd32(c, c.ebp - saved - 0xc);
	civ3::leave_frame(c);
}
void leave_registered(rc::Cpu& c, uint32_t locals) {
	c.ecx = rd32(c, c.ebp - 0xc);
	wr32(c, c.fs_base, c.ecx);
	leave_method(c, 0xc + locals);
}

// A virtual call of jgl's object, which the original loads into ecx, with
// its vtable in edx.
uint32_t call_jgl(rc::Cpu& c, uint32_t slot, std::initializer_list<uint32_t> args, uint32_t ret) {
	const uint32_t jgl = rd32(c, civ3::globals::jgl);
	c.edx = rd32(c, jgl);
	c.ecx = jgl;
	return civ3::call_virtual(c, jgl, slot, args, ret);
}

// A virtual call of the surface's jgl surface, which the original loads into
// ecx and eax, with its vtable in edx.
uint32_t call_jgl_surface(rc::Cpu& c, const Surface& s, uint32_t slot, std::initializer_list<uint32_t> args,
                          uint32_t ret) {
	const uint32_t jgl = s.jgl_surface();
	c.ecx = c.eax = jgl;
	c.edx = rd32(c, jgl);
	return civ3::call_virtual(c, jgl, slot, args, ret);
}

} // namespace

// The constructor: the base's, the two tables', and the fields cleared, the
// default font the first.
CIV3_THISCALL(surface_construct, 0) {
	constexpr uint32_t self = civ3::entries::surface_construct;
	const Surface s(c, c.ecx);
	const uint32_t frame = enter_registered(c, civ3::entries::surface_construct_unwind, 0x48);
	const uint32_t try_level = frame - 4;
	c.ecx = s.addr;
	civ3::call(c, civ3_surface_base_construct, {}, self + 0x29);
	c.ecx = s.addr + Surface::link_spots_at;
	civ3::call(c, civ3_table_construct, {}, self + 0x37);
	wr32(c, try_level, 0);
	c.ecx = s.addr + Surface::dropdown_spots_at;
	civ3::call(c, civ3_table_construct, {}, self + 0x4c);
	wr8(c, try_level, 1);
	s.vtable() = civ3::globals::surface_vtable;
	s.jgl_surface() = 0;
	for (uint32_t i = 0; i < 0x28; ++i) {
		s.link_names()[i] = 0;
		s.link_targets()[i] = -2;
	}
	wr32(c, frame - 0x14, 0x28);
	s.own_palette() = nullptr;
	s.jgl_flags() = 0;
	reset_fields(c, s);
	s.dropdown_arrow() = 0;
	s.unused_58() = 0;
	c.eax = c.ecx = c.edx = s.addr;
	s.fonts()[0] = civ3::call(c, civ3_default_font_get, {}, self + 0x182);
	wr32(c, try_level, 0xFFFFFFFFu);
	c.eax = c.edx = s.addr;
	leave_registered(c, 0x48);
	return s.addr;
}

// The scalar deleting destructor: the destructor, and the block freed with
// operator delete if `flags` has bit 0.
CIV3_THISCALL(surface_delete, 1) {
	const uint32_t s = c.ecx;
	const uint32_t frame = enter_method(c, 0x44);
	civ3::call(c, civ3_surface_destruct, {}, civ3::entries::surface_delete + 0x14);
	c.eax = rd32(c, frame + 8) & 1;
	if (c.eax) {
		c.ecx = s;
		civ3::call(c, civ3_operator_delete, {s}, civ3::entries::surface_delete + 0x27);
	}
	c.eax = s;
	leave_method(c, 0x44);
	return s;
}

// The destructor: release, and the tables' destructors.
CIV3_THISCALL(surface_destruct, 0) {
	constexpr uint32_t self = civ3::entries::surface_destruct;
	const Surface s(c, c.ecx);
	const uint32_t frame = enter_registered(c, civ3::entries::surface_destruct_unwind, 0x44);
	const uint32_t try_level = frame - 4;
	c.eax = s.addr;
	s.vtable() = civ3::globals::surface_vtable;
	wr32(c, try_level, 1);
	c.ecx = s.addr;
	civ3::call(c, civ3_surface_release, {}, self + 0x39);
	wr8(c, try_level, 0);
	c.ecx = s.addr + Surface::dropdown_spots_at;
	civ3::call(c, civ3_table_destruct, {}, self + 0x4b);
	wr32(c, try_level, 0xFFFFFFFFu);
	c.ecx = s.addr + Surface::link_spots_at;
	const uint32_t r = civ3::call(c, civ3_table_destruct, {}, self + 0x60);
	leave_registered(c, 0x44);
	return r;
}

// release(): the jgl surface destroyed through jgl's object (whose
// destructor clears `jgl_surface`), the own palette deleted unless
// surface_create is making a jgl surface, the links' names freed, and the
// fields cleared, but for `jgl_flags`, the table's and those only the
// constructor clears.
CIV3_THISCALL(surface_release, 0) {
	constexpr uint32_t self = civ3::entries::surface_release;
	const Surface s(c, c.ecx);
	const uint32_t frame = enter_method(c, 0x54);
	c.eax = s.addr;
	if (const uint32_t jgl = s.jgl_surface()) {
		c.eax = rd32(c, civ3::globals::jgl);
		call_jgl(c, jgl_object::destroy_surface, {jgl}, self + 0x2f);
	}
	if (!rd32(c, civ3::globals::surface_creating)) {
		c.eax = s.addr;
		if (const uint32_t palette = s.own_palette().get()) {
			// `delete p`, through two temporaries.
			c.ecx = s.addr;
			wr32(c, frame - 0x10, palette);
			wr32(c, frame - 0xc, palette);
			c.eax = c.ecx = c.edx = palette;
			wr32(c, frame - 0x14, civ3::call(c, civ3_palette_delete, {1}, self + 0x66));
			c.ecx = s.addr;
			s.own_palette() = nullptr;
		}
	}
	for (uint32_t i = 0; i < 0x28; ++i) {
		wr32(c, frame - 8, i);
		if (const uint32_t block = s.link_names()[i]) {
			c.eax = s.addr;
			c.ecx = block;
			c.edx = i;
			civ3::call(c, civ3_heap_free, {block}, self + 0xba);
			s.link_names()[i] = 0;
		}
		s.link_targets()[i] = -2;
	}
	wr32(c, frame - 8, 0x28);
	reset_fields(c, s);
	c.eax = c.ecx = c.edx = s.addr;
	s.fonts()[0] = civ3::call(c, civ3_default_font_get, {}, self + 0x187);
	c.eax = c.ecx = c.edx = s.addr;
	leave_method(c, 0x54);
	return s.addr;
}

// init(width, height, bits, flags, kind, unused): the surface released, and
// a jgl surface made of it through jgl's object (with `flags`, or 1 if
// neither they nor the surface's are given) and created of that size and
// bits. Returns 0, the tables reset and the fonts set, or the jgl surface's
// error, the surface released again.
CIV3_THISCALL(surface_init, 6) {
	constexpr uint32_t self = civ3::entries::surface_init;
	const Surface s(c, c.ecx);
	const uint32_t frame = enter_method(c, 0x48);
	const uint32_t width = rd32(c, frame + 8), height = rd32(c, frame + 0xc), bits = rd32(c, frame + 0x10),
	               flags = rd32(c, frame + 0x14), kind = rd32(c, frame + 0x18);
	auto done = [&](uint32_t r) {
		c.eax = r;
		leave_method(c, 0x48);
		return r;
	};
	civ3::call(c, civ3_surface_release, {}, self + 0x14);
	if (!flags) {
		c.eax = s.addr;
		if (!s.jgl_flags()) {
			c.ecx = s.addr;
			s.jgl_flags() = 1;
		}
	} else {
		c.edx = s.addr;
		c.eax = flags;
		s.jgl_flags() = flags;
	}
	c.eax = s.addr;
	const uint32_t jgl = call_jgl(c, jgl_object::new_surface, {s.addr, s.jgl_flags()}, self + 0x54);
	c.ecx = s.addr;
	s.jgl_surface() = jgl;
	const uint32_t r = call_jgl_surface(c, s, jgl_surface::create, {width, height, bits, s.jgl_flags()}, self + 0x7e);
	wr32(c, frame - 8, r);
	c.ecx = s.addr;
	if (r) {
		civ3::call(c, civ3_surface_release, {}, self + 0x8f);
		return done(r);
	}
	civ3::call(c, civ3_surface_reset_links, {}, self + 0x9c);
	c.ecx = s.addr;
	civ3::call(c, civ3_surface_reset_dropdowns, {}, self + 0xa4);
	// set_font's last three arguments are pushed before the default font is
	// asked for.
	push(c, 0);
	push(c, 0);
	push(c, 0);
	const uint32_t font = civ3::call(c, civ3_default_font_get, {}, self + 0xaf);
	c.ecx = s.addr;
	civ3::call(c, civ3_surface_set_font, {font}, self + 0xb8);
	c.esp += 0xc;
	c.eax = s.addr;
	c.ecx = kind;
	s.kind() = kind;
	return done(Surface::ok);
}

// create(width, height, bits): a jgl surface of the size and bits, made by
// init with the surface's kind, or by the delegate, if the surface has one,
// as a surface of flags 1. surface_creating is set meanwhile. Returns init's
// or the delegate's result.
CIV3_THISCALL(surface_create, 3) {
	constexpr uint32_t self = civ3::entries::surface_create;
	const Surface s(c, c.ecx);
	const uint32_t frame = enter_method(c, 0x4c);
	const uint32_t width = rd32(c, frame + 8), height = rd32(c, frame + 0xc), bits = rd32(c, frame + 0x10);
	wr32(c, civ3::globals::surface_creating, 1);
	auto delegate = [&](uint32_t ret) {
		c.eax = c.ecx = s.addr;
		c.edx = s.vtable();
		return civ3::call_virtual(c, s.addr, Surface::delegate, {}, self + ret);
	};
	uint32_t r;
	if (delegate(0x21)) {
		// The delegate's arguments are pushed before it is asked for.
		c.eax = bits;
		push(c, bits);
		push(c, 1);
		c.ecx = height;
		push(c, height);
		c.edx = width;
		push(c, width);
		const uint32_t other = delegate(0x3e);
		wr32(c, frame - 0xc, other);
		c.eax = c.ecx = other;
		c.edx = rd32(c, other);
		r = civ3::call_virtual(c, other, Surface::delegate_create, {}, self + 0x4c);
	} else {
		c.eax = height;
		c.ecx = s.addr;
		c.edx = bits;
		r = civ3::call(c, civ3_surface_init, {width, height, bits, 0, s.kind(), 0}, self + 0x7d);
	}
	wr32(c, frame - 8, r);
	wr32(c, civ3::globals::surface_creating, 0);
	c.eax = r;
	leave_method(c, 0x4c);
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
// cannot be mapped, or the decoder's result.
CIV3_THISCALL(pcx_read, 5) {
	constexpr uint32_t self = civ3::entries::pcx_read;
	const Surface s(c, c.ecx);
	const uint32_t frame = enter_registered(c, civ3::entries::pcx_read_unwind, 0x190);
	const uint32_t try_level = frame - 4, file = frame - 0x24, name = frame - 0x12c;
	const uint32_t path = rd32(c, frame + 8), palette_at = frame + 0xc, flags = rd32(c, frame + 0x18);
	c.ecx = file;
	civ3::call(c, civ3_mapped_file_construct, {}, self + 0x2c);
	wr32(c, try_level, 0);
	// The mapped file destroyed, with the result in `at`, which is returned.
	auto done = [&](uint32_t at, uint32_t r, uint32_t ret) {
		wr32(c, at, r);
		wr32(c, try_level, 0xFFFFFFFFu);
		c.ecx = file;
		civ3::call(c, civ3_mapped_file_destruct, {}, self + ret);
		c.eax = rd32(c, at);
		leave_registered(c, 0x190);
		return c.eax;
	};
	if (!path) return done(frame - 0x134, Surface::bad_argument, 0x52);
	c.eax = flags & Surface::own_palette_mode;
	if (c.eax) {
		if (rd32(c, palette_at)) return done(frame - 0x138, Surface::bad_argument, 0x8a);
		c.ecx = s.addr;
		if (!s.own_palette()) {
			const uint32_t block = civ3::call(c, civ3_operator_new, {Palette::size}, self + 0xac);
			wr32(c, frame - 0x140, block);
			wr8(c, try_level, 1);
			uint32_t made = 0;
			if (block) {
				c.ecx = block;
				made = civ3::call(c, civ3_palette_construct, {}, self + 0xcd);
			}
			wr32(c, frame - 0x158, made);
			c.edx = made;
			wr32(c, frame - 0x13c, made);
			wr8(c, try_level, 0);
			c.eax = s.addr;
			c.ecx = made;
			s.own_palette().set(made);
			c.edx = s.addr;
			if (!made) return done(frame - 0x144, Surface::out_of_memory, 0x123);
		}
		c.eax = s.addr;
		const uint32_t palette = s.own_palette().get();
		wr32(c, palette_at, palette);
		c.ecx = c.edx = palette;
		c.eax = rd32(c, palette);
		civ3::call_virtual(c, palette, Palette::make, {}, self + 0x144);
	} else if ((c.ecx = flags & Surface::from_list)) {
		c.edx = s.addr;
		if (const uint32_t own = s.own_palette().get()) {
			// `delete p`, through two temporaries.
			c.eax = s.addr;
			wr32(c, frame - 0x14c, own);
			wr32(c, frame - 0x148, own);
			c.ecx = c.edx = own;
			wr32(c, frame - 0x15c, civ3::call(c, civ3_palette_delete, {1}, self + 0x190));
			c.eax = s.addr;
			s.own_palette() = nullptr;
		}
		c.ecx = civ3::globals::palette_list;
		const uint32_t palette = civ3::call(c, civ3_palette_list_add, {0}, self + 0x1bb);
		wr32(c, palette_at, palette);
		c.ecx = palette;
		c.edx = rd32(c, palette);
		civ3::call_virtual(c, palette, Palette::make, {}, self + 0x1c8);
		c.eax = palette;
		wr32(c, civ3::globals::pcx_list_palette, palette);
	} else {
		c.ecx = flags & 3;
	}

	c.edx = name;
	civ3::call(c, civ3_string_clear, {name}, self + 0x1ef);
	c.eax = path;
	c.ecx = name;
	civ3::call(c, civ3_string_append, {name, path}, self + 0x202);
	c.edx = path;
	const uint32_t len = civ3::call(c, civ3_strlen, {path}, self + 0x20e);
	// The search for the dot goes back from the end, its place in a local;
	// it never looks at the first byte.
	uint32_t p = name + len;
	while (p != name && rd8(c, p) != '.') --p;
	wr32(c, frame - 0x130, p);
	c.eax = p;
	c.ecx = c.edx = name;
	if (p == name) civ3::call(c, civ3_string_append, {name, civ3::globals::str_pcx}, self + 0x26e);
	c.eax = name;
	c.ecx = file;
	if (!civ3::call(c, civ3_mapped_file_open, {name, MappedFile::sequential}, self + 0x282))
		return done(frame - 0x150, Surface::not_found, 0x29f);

	// decode(view, size, palette, first, count): the last three are pushed
	// before the size and the view are asked for.
	c.ecx = rd32(c, frame + 0x14);
	push(c, c.ecx);
	c.edx = rd32(c, frame + 0x10);
	push(c, c.edx);
	c.eax = rd32(c, palette_at);
	push(c, c.eax);
	c.ecx = file;
	push(c, civ3::call(c, civ3_mapped_file_size, {}, self + 0x2be));
	c.ecx = file;
	push(c, civ3::call(c, civ3_mapped_file_view, {}, self + 0x2c7));
	c.ecx = s.addr;
	const uint32_t r = civ3::call(c, civ3_pcx_decode, {}, self + 0x2d0);
	c.esp += 0x14;
	wr32(c, frame - 0x28, r);
	if (!r) {
		c.ecx = flags & Surface::own_palette_mode;
		if (c.ecx) {
			c.edx = rd32(c, palette_at);
			c.eax = Palette(c, c.edx).jgl_palette();
			call_jgl_surface(c, s, jgl_surface::set_palette, {c.eax}, self + 0x2fe);
		} else if ((c.eax = flags & Surface::from_list)) {
			c.ecx = rd32(c, palette_at);
			c.edx = Palette(c, c.ecx).jgl_palette();
			call_jgl_surface(c, s, jgl_surface::set_palette, {c.edx}, self + 0x325);
		} else if ((c.eax = flags & 3)) {
			c.ecx = rd32(c, civ3::globals::pcx_list_palette);
			c.edx = Palette(c, c.ecx).jgl_palette();
			call_jgl_surface(c, s, jgl_surface::set_palette, {c.edx}, self + 0x34f);
		}
	}
	c.eax = r;
	return done(frame - 0x154, r, 0x367);
}

#else

CIV3_RECOMPILED(palette_destruct);
CIV3_RECOMPILED(palette_list_template_add);
CIV3_HAND_WRITTEN(free);

namespace {

// `repne scasb` for the NUL, from edi with ecx -1: edi past it, and ecx
// counted down by the bytes it read.
void scan(rc::Cpu& c) {
	const uint32_t start = c.edi;
	while (rd8(c, c.edi++)) {
	}
	c.ecx = 0xFFFFFFFFu - (c.edi - start);
}

// A virtual call through the vtable in edx of the object in ecx.
uint32_t vcall(rc::Cpu& c, uint32_t slot, std::initializer_list<uint32_t> args, uint32_t ret) {
	c.edx = rd32(c, c.ecx);
	return civ3::call_thiscall(c, rd32(c, c.edx + slot), c.ecx, args, ret);
}

// The palette in `reg` deleted, its destructor and operator delete inlined.
void delete_palette(rc::Cpu& c, uint32_t palette, uint32_t ret) {
	c.ecx = palette;
	civ3::call(c, civ3_palette_destruct, {}, ret);
	civ3::call(c, civ3_operator_delete, {palette}, ret + 6);
}

} // namespace

// The constructor, as Steam's (above), the base's inlined, with `this` in
// esi and 0 in ebx.
CIV3_THISCALL(surface_construct, 0) {
	constexpr uint32_t self = civ3::entries::surface_construct;
	const uint32_t entry = c.esp, try_level = entry - 4;
	const Surface s(c, c.ecx);
	push(c, 0xFFFFFFFFu);
	push(c, civ3::entries::surface_construct_unwind);
	c.eax = rd32(c, c.fs_base);
	push(c, c.eax);
	wr32(c, c.fs_base, c.esp);
	push(c, c.ecx);
	push(c, c.ebx);
	push(c, c.esi);
	c.esi = s.addr;
	c.ebx = 0;
	wr32(c, entry - 0x10, s.addr);
	c.ecx = s.addr + Surface::link_spots_at;
	s.vtable() = civ3::globals::surface_base_vtable;
	s.jgl_surface() = 0;
	civ3::call(c, civ3_table_construct, {}, self + 0x34);
	c.ecx = s.addr + Surface::dropdown_spots_at;
	wr32(c, try_level, 0);
	civ3::call(c, civ3_table_construct, {}, self + 0x43);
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
	c.edx = rd32(c, civ3::globals::default_font);
	s.fonts()[0] = c.edx;
	c.ecx = rd32(c, entry - 0xc);
	c.eax = s.addr;
	c.esi = pop(c);
	c.ebx = pop(c);
	wr32(c, c.fs_base, c.ecx);
	c.esp = entry;
	return s.addr;
}

// The scalar deleting destructor, as Steam's (above).
CIV3_THISCALL(surface_delete, 1) {
	const uint32_t s = c.ecx;
	push(c, c.esi);
	c.esi = s;
	civ3::call(c, civ3_surface_destruct, {}, civ3::entries::surface_delete + 0x8);
	if (rd8(c, c.esp + 8) & 1) civ3::call(c, civ3_operator_delete, {s}, civ3::entries::surface_delete + 0x15);
	c.eax = s;
	c.esi = pop(c);
	return s;
}

// The destructor, as Steam's (above).
CIV3_THISCALL(surface_destruct, 0) {
	constexpr uint32_t self = civ3::entries::surface_destruct;
	const uint32_t entry = c.esp, try_level = entry - 4;
	const Surface s(c, c.ecx);
	push(c, 0xFFFFFFFFu);
	push(c, civ3::entries::surface_destruct_unwind);
	c.eax = rd32(c, c.fs_base);
	push(c, c.eax);
	wr32(c, c.fs_base, c.esp);
	push(c, c.ecx);
	push(c, c.esi);
	c.esi = s.addr;
	wr32(c, entry - 0x10, s.addr);
	s.vtable() = civ3::globals::surface_vtable;
	wr32(c, try_level, 1);
	civ3::call(c, civ3_surface_release, {}, self + 0x30);
	c.ecx = s.addr + Surface::dropdown_spots_at;
	wr8(c, try_level, 0);
	civ3::call(c, civ3_table_destruct, {}, self + 0x40);
	c.ecx = s.addr + Surface::link_spots_at;
	wr32(c, try_level, 0xFFFFFFFFu);
	const uint32_t r = civ3::call(c, civ3_table_destruct, {}, self + 0x53);
	c.ecx = rd32(c, entry - 0xc);
	c.esi = pop(c);
	wr32(c, c.fs_base, c.ecx);
	c.esp = entry;
	return r;
}

// release(), as Steam's (above), with the palette's deleting destructor and
// the heap's free inlined, `this` in esi, 0 in ebx and the links' names in
// edi.
CIV3_THISCALL(surface_release, 0) {
	constexpr uint32_t self = civ3::entries::surface_release;
	const Surface s(c, c.ecx);
	push(c, c.ebx);
	push(c, c.ebp);
	push(c, c.esi);
	c.esi = s.addr;
	c.ebx = 0;
	push(c, c.edi);
	c.eax = s.jgl_surface();
	if (c.eax) {
		c.ecx = rd32(c, civ3::globals::jgl);
		vcall(c, jgl_object::destroy_surface, {c.eax}, self + 0x1e);
	}
	if (!rd32(c, civ3::globals::surface_creating)) {
		c.edi = s.own_palette().get();
		if (c.edi) {
			delete_palette(c, c.edi, self + 0x37);
			s.own_palette() = nullptr;
		}
	}
	c.edi = s.addr + static_cast<uint32_t>(offsetof(civ3::SurfaceLayout, link_names));
	for (c.ebp = 0x28; c.ebp; --c.ebp, c.edi += 4) {
		c.eax = rd32(c, c.edi);
		if (c.eax) {
			civ3::call(c, civ3_free, {c.eax}, self + 0x5d);
			wr32(c, c.edi, 0);
		}
		wr32(c, c.edi - 0xa0, 0xFFFFFFFEu);
	}
	reset_fields(c, s);
	c.edx = rd32(c, civ3::globals::default_font);
	s.fonts()[0] = c.edx;
	c.eax = 0xFFFFFFFFu;
	c.ecx = 2;
	c.edi = pop(c);
	c.esi = pop(c);
	c.ebp = pop(c);
	c.ebx = pop(c);
	return c.eax;
}

// init(width, height, bits, flags, kind, unused), as Steam's (above), with
// `this` in esi and the jgl surface's result in edi.
CIV3_THISCALL(surface_init, 6) {
	constexpr uint32_t self = civ3::entries::surface_init;
	const uint32_t entry = c.esp;
	const uint32_t width = A(0), height = A(1), bits = A(2), flags = A(3), kind = A(4);
	const Surface s(c, c.ecx);
	push(c, c.esi);
	push(c, c.edi);
	c.esi = s.addr;
	auto done = [&](uint32_t r) {
		c.eax = r;
		c.edi = pop(c);
		c.esi = pop(c);
		c.esp = entry;
		return r;
	};
	civ3::call(c, civ3_surface_release, {}, self + 0x9);
	c.eax = flags;
	if (!c.eax) {
		c.eax = s.jgl_flags();
		if (!c.eax) s.jgl_flags() = 1;
	} else {
		s.jgl_flags() = c.eax;
	}
	c.ecx = rd32(c, civ3::globals::jgl);
	c.edx = s.jgl_flags();
	c.eax = rd32(c, c.ecx);
	const uint32_t jgl =
	    civ3::call_thiscall(c, rd32(c, c.eax + jgl_object::new_surface), c.ecx, {s.addr, c.edx}, self + 0x34);
	c.ecx = s.jgl_flags();
	s.jgl_surface() = jgl;
	c.edx = rd32(c, jgl);
	c.ecx = jgl;
	c.edi = civ3::call_thiscall(c, rd32(c, c.edx + jgl_surface::create), jgl, {width, height, bits, s.jgl_flags()},
	                            self + 0x51);
	c.ecx = s.addr;
	if (c.edi) {
		civ3::call(c, civ3_surface_release, {}, self + 0x5e);
		return done(c.edi);
	}
	civ3::call(c, civ3_surface_reset_links, {}, self + 0x6a);
	c.ecx = s.addr;
	civ3::call(c, civ3_surface_reset_dropdowns, {}, self + 0x71);
	c.edx = rd32(c, civ3::globals::default_font);
	c.ecx = s.addr;
	civ3::call(c, civ3_surface_set_font, {c.edx, 0, 0, 0}, self + 0x85);
	c.eax = kind;
	s.kind() = kind;
	return done(Surface::ok);
}

// create(width, height, bits), as Steam's (above), but that the delegate is
// asked for before its arguments are pushed.
CIV3_THISCALL(surface_create, 3) {
	constexpr uint32_t self = civ3::entries::surface_create;
	const uint32_t entry = c.esp;
	const uint32_t width = A(0), height = A(1), bits = A(2);
	const Surface s(c, c.ecx);
	push(c, c.esi);
	c.esi = s.addr;
	wr32(c, civ3::globals::surface_creating, 1);
	c.eax = s.vtable();
	uint32_t r;
	if (civ3::call_thiscall(c, rd32(c, c.eax + Surface::delegate), s.addr, {}, self + 0x12)) {
		c.edx = s.vtable();
		const uint32_t other =
		    civ3::call_thiscall(c, rd32(c, c.edx + Surface::delegate), s.addr, {}, self + 0x1d);
		c.edx = rd32(c, other);
		c.ecx = other;
		r = civ3::call_thiscall(c, rd32(c, c.edx + Surface::delegate_create), other, {width, height, 1, bits},
		                        self + 0x35);
	} else {
		c.edx = width;
		c.eax = bits;
		c.ecx = s.addr;
		r = civ3::call(c, civ3_surface_init, {width, height, bits, 0, s.kind(), 0}, self + 0x61);
	}
	wr32(c, civ3::globals::surface_creating, 0);
	c.esi = pop(c);
	c.esp = entry;
	return r;
}

// read(path, palette, first, count, flags), as Steam's (above), with `this`
// in ebx and the palette in ebp, the mapped file's size and view inlined,
// and strcat and the name's search as string instructions.
CIV3_THISCALL(pcx_read, 5) {
	constexpr uint32_t self = civ3::entries::pcx_read;
	const uint32_t entry = c.esp;
	const uint32_t try_level = entry - 4, file = entry - 0x124, name = entry - 0x110, own_mode = entry - 0x128;
	const uint32_t path_at = entry + 4, palette_at = entry + 8, flags_at = entry + 0x14;
	const Surface s(c, c.ecx);
	push(c, 0xFFFFFFFFu);
	push(c, civ3::entries::pcx_read_unwind);
	c.eax = rd32(c, c.fs_base);
	push(c, c.eax);
	wr32(c, c.fs_base, c.esp);
	c.esp -= 0x120;
	push(c, c.ebx);
	push(c, c.ebp);
	push(c, c.esi);
	c.ebx = s.addr;
	push(c, c.edi);
	c.ecx = file;
	civ3::call(c, civ3_mapped_file_construct, {}, self + 0x2a);
	c.edi = rd32(c, path_at);
	c.ebp = 0;
	wr32(c, try_level, 0);
	auto done = [&](uint32_t r) {
		c.eax = r;
		c.ecx = rd32(c, entry - 0xc);
		c.edi = pop(c);
		c.esi = pop(c);
		c.ebp = pop(c);
		c.ebx = pop(c);
		wr32(c, c.fs_base, c.ecx);
		c.esp = entry;
		return r;
	};
	auto destroy = [&](uint32_t ret) {
		c.ecx = file;
		wr32(c, try_level, 0xFFFFFFFFu);
		civ3::call(c, civ3_mapped_file_destruct, {}, self + ret);
	};
	auto fail = [&](uint32_t r, uint32_t ret) {
		destroy(ret);
		return done(r);
	};
	if (!c.edi) return fail(Surface::bad_argument, 0x71);
	c.eax = rd32(c, flags_at);
	c.ecx = c.eax & Surface::own_palette_mode;
	wr32(c, own_mode, c.ecx);
	if (c.ecx) {
		if (rd32(c, palette_at)) return fail(Surface::bad_argument, 0x71);
		if (!s.own_palette()) {
			civ3::call(c, civ3_operator_new, {Palette::size}, self + 0x8a);
			wr32(c, entry - 0x12c, c.eax);
			wr8(c, try_level, 1);
			if (c.eax) {
				c.ecx = c.eax;
				civ3::call(c, civ3_palette_construct, {}, self + 0xa4);
			}
			wr8(c, try_level, 0);
			s.own_palette().set(c.eax);
			if (!c.eax) return fail(Surface::out_of_memory, 0xce);
		}
		c.ebp = c.ecx = s.own_palette().get();
		c.eax = rd32(c, c.ebp);
		civ3::call_thiscall(c, rd32(c, c.eax + Palette::make), c.ebp, {}, self + 0xe5);
	} else if (c.eax & Surface::from_list) {
		c.esi = s.own_palette().get();
		if (c.esi) {
			delete_palette(c, c.esi, self + 0xfc);
			s.own_palette() = nullptr;
		}
		// The palette list's add, but for the template's.
		const PaletteList list(c, civ3::globals::palette_list);
		c.ecx = list.addr;
		list.made() = nullptr;
		civ3::call(c, civ3_palette_list_template_add, {0}, self + 0x11c);
		c.ebp = c.ecx = list.made().get();
		vcall(c, Palette::make, {}, self + 0x129);
		wr32(c, civ3::globals::pcx_list_palette, c.ebp);
	} else if (!(c.eax & 3)) {
		c.ebp = rd32(c, palette_at);
	}

	// strcat(name, path) of an empty name.
	c.ecx = 0xFFFFFFFFu;
	c.eax = 0;
	wr8(c, name, 0);
	c.edx = name;
	scan(c);
	c.ecx = ~c.ecx;
	c.edi -= c.ecx;
	c.eax = c.ecx;
	c.esi = c.edi;
	c.edi = c.edx;
	c.edx = c.eax;
	c.ecx = 0xFFFFFFFFu;
	c.eax = 0;
	scan(c);
	--c.edi;
	for (uint32_t k = c.edx >> 2; k; --k, c.esi += 4, c.edi += 4) wr32(c, c.edi, rd32(c, c.esi));
	for (uint32_t k = c.edx & 3; k; --k) wr8(c, c.edi++, rd8(c, c.esi++));
	c.ecx = 0;
	// The name's length, and the search for the dot back from its end.
	c.edi = rd32(c, path_at);
	c.ecx = 0xFFFFFFFFu;
	scan(c);
	c.ecx = ~c.ecx - 1;
	c.eax = name + c.ecx;
	c.ecx = name;
	bool extension = true;
	if (c.eax != c.ecx) {
		for (;;) {
			if (rd8(c, c.eax) == '.') {
				c.ecx = name;
				extension = false;
				break;
			}
			--c.eax;
			c.edx = name;
			if (c.eax == c.edx) break;
		}
	}
	if (extension) {
		// strcat(name, ".pcx"), its five bytes as a dword and a byte.
		c.edi = name;
		c.ecx = 0xFFFFFFFFu;
		c.eax = 0;
		c.edx = rd32(c, civ3::globals::str_pcx);
		scan(c);
		c.eax = rd8(c, civ3::globals::str_pcx + 4);
		--c.edi;
		wr32(c, c.edi, c.edx);
		wr8(c, c.edi + 4, c.eax);
	}
	c.ecx = file;
	if (!civ3::call(c, civ3_mapped_file_open, {name, MappedFile::sequential}, self + 0x1cd))
		return fail(Surface::not_found, 0x1e5);

	// decode(view, size, palette, first, count): the last three are pushed
	// before the file's size is asked for.
	const MappedFile mapped(c, file);
	c.edx = rd32(c, entry + 0x10);
	c.eax = rd32(c, entry + 0xc);
	c.ecx = mapped.handle();
	c.esi = mapped.view().get();
	push(c, c.edx);
	push(c, c.eax);
	push(c, c.ebp);
	push(c, civ3::call_import(c, civ3::imports::GetFileSize, {c.ecx, 0}, self + 0x20e));
	push(c, c.esi);
	c.ecx = s.addr;
	c.esi = civ3::call(c, civ3_pcx_decode, {}, self + 0x217);
	c.esp += 0x14;
	if (!c.esi) {
		c.eax = rd32(c, own_mode);
		bool set = true;
		if (c.eax) {
			c.eax = Palette(c, c.ebp).jgl_palette();
		} else {
			c.eax = rd8(c, flags_at);
			if (c.eax & Surface::from_list) c.eax = Palette(c, c.ebp).jgl_palette();
			else if (!(c.eax & 3)) set = false;
			else c.eax = Palette(c, rd32(c, civ3::globals::pcx_list_palette)).jgl_palette();
		}
		if (set) {
			c.ecx = s.jgl_surface();
			vcall(c, jgl_surface::set_palette, {c.eax}, self + 0x252);
		}
	}
	destroy(0x266);
	return done(c.esi);
}

#endif
