// jgl.dll's palette object (jgl/include/jgl/palette.h): its slots, its
// serial number, and the 16-bit pixels of its entries.

#include "jgl/override.h"
#include "jgl/palette.h"

JGL_HAND_WRITTEN(object_construct);
JGL_HAND_WRITTEN(object_destruct);
JGL_RECOMPILED(crt_operator_delete);
JGL_HAND_WRITTEN(palette_object_destruct);
JGL_HAND_WRITTEN(palette_base_destruct);
JGL_HAND_WRITTEN(palette_invalidate);
JGL_HAND_WRITTEN(palette_update_tables);

namespace {

using jgl::Palette;
using jgl::PaletteEntry;

uint32_t virtual_call(rc::Cpu& c, uint32_t self, uint32_t slot, std::initializer_list<uint32_t> args = {}) {
	return civ3::call_virtual(c, self, slot, args);
}

// An entry's flags: the system palette's colours are not collapsed, nor the
// rest, which can also be animated; the two pairs of explicit entries name
// the system palette's indices in their red.
constexpr uint8_t no_collapse = 4;
constexpr uint8_t reserved_no_collapse = 5;
constexpr uint8_t explicit_index = 2;

void set(PaletteEntry e, uint8_t red, uint8_t green, uint8_t blue, uint8_t flags) {
	e.red() = red;
	e.green() = green;
	e.blue() = blue;
	e.flags() = flags;
}

} // namespace

// Rebuilds the tables of 16-bit pixels from the entries, unless they were
// built for the palette's serial number already: the top five bits of red,
// green and blue (the top six of green for RGB565).
JGL_THISCALL(palette_update_tables, 0) {
	const Palette palette(c, c.ecx);
	const uint32_t serial = palette.serial();
	if (palette.tables_serial() == serial) return 0;
	palette.tables_serial() = serial;
	for (uint32_t i = 0; i < 256; ++i) {
		const PaletteEntry e = palette.entries()[i];
		const uint32_t red = e.red(), green = e.green(), blue = e.blue();
		palette.rgb555()[i] = static_cast<uint16_t>((red >> 3) << 10 | (green >> 3) << 5 | blue >> 3);
		palette.rgb565()[i] = static_cast<uint16_t>((red >> 3) << 11 | (green >> 2) << 5 | blue >> 3);
	}
	return 0;
}

namespace jgl::palette {

// The C runtime's rand() as jgl.dll has it on a seed of its own
// (0x10001580): the seed stepped, and its bits 16 to 30 as a fraction, on
// the x87; then that fraction of `n` (its low 16 bits), cut by _ftol
// (0x100015b0, which the serial number's draw calls).
uint32_t random_below(rc::Cpu& c, civ3::gaddr<uint32_t> seed, uint32_t n) {
	const uint32_t s = rc::rd32(c.mem, seed.addr) * 0x41c64e6du + 0x3039u;
	rc::wr32(c.mem, seed.addr, s);
	rc::fpush(c, static_cast<double>(static_cast<int32_t>(s >> 16 & 0x7fff)));
	rc::farith(c, 0, rc::ldf64(c.mem, globals::random_scale), '*', false);
	rc::fpush(c, static_cast<double>(static_cast<int32_t>(n & 0xffff)));
	rc::farith(c, 1, FST(0), '*', false);
	rc::fpop(c);
	const int64_t r = rc::fist_trunc<int64_t>(c, FST(0));
	rc::fpop(c);
	c.edx = static_cast<uint32_t>(static_cast<uint64_t>(r) >> 32);
	return static_cast<uint32_t>(r);
}

// A new serial number for the palette, after a change of its entries, and
// its tables rebuilt: drawn from the performance counter, whose query
// advances the deterministic mode's virtual clock, so it is called as the
// original calls it, once for each change. Never 0.
uint32_t renew(rc::Cpu& c, Palette palette) {
	// The seed is the original's local, which the draw steps in place.
	const uint32_t seed = c.esp - 4;
	palette.serial() = 0;
	civ3::import_at(c, 4, imports::QueryPerformanceCounter, {palette.addr + 0x818});
	rc::wr32(c.mem, seed, palette.counter_low());
	if (palette.serial() == 0) {
		uint32_t serial;
		do {
			serial = civ3::direct_at<random_below>(c, 4, civ3::gaddr<uint32_t>(seed), 0xffffu) & 0xffff;
			palette.serial() = serial;
		} while (serial == 0);
	}
	civ3::call_method(c, jgl_palette_update_tables, palette.addr);
	return c.eax;
}

} // namespace jgl::palette

JGL_ADAPTER(random_below, jgl::palette::random_below);
JGL_ADAPTER(palette_renew, jgl::palette::renew);

// The constructor (0x1003cee0, of graphsy slot 0x78): of `holder`'s, with no
// entries and no serial number.
JGL_THISCALL(palette_object_construct, 1) {
	const Palette palette(c, c.ecx);
	civ3::call_method(c, jgl_object_construct, palette.addr);
	palette.vtable() = jgl::globals::palette_vtable;
	palette.holder() = A(0);
	rc::wr32(c.mem, palette.addr + 8, 0); // the LOGPALETTE's version and count
	palette.serial() = 0;
	palette.tables_serial() = 0;
	return palette.addr;
}

// The destructor: the holder's pointer to it cleared, then the base's.
JGL_THISCALL(palette_object_destruct, 0) {
	const Palette palette(c, c.ecx);
	palette.vtable() = jgl::globals::palette_vtable;
	if (const uint32_t holder = palette.holder()) rc::wr32(c.mem, holder + 4, 0);
	civ3::call_method(c, jgl_palette_invalidate, palette.addr);
	palette.vtable() = jgl::globals::palette_base_vtable;
	civ3::call_method(c, jgl_object_destruct, palette.addr);
	return c.eax;
}

// Slot 0x00: destroyed, and freed for bit 0 of `flags`.
JGL_THISCALL(palette_object_delete, 1) {
	const uint32_t self = c.ecx;
	civ3::call_method(c, jgl_palette_object_destruct, self);
	if (A(0) & 1) civ3::call(c, jgl_crt_operator_delete, {self});
	return self;
}

// The abstract base's destructor and deleting destructor (vtable 0x1006895c).
JGL_THISCALL(palette_base_destruct, 0) {
	rc::wr32(c.mem, c.ecx, jgl::globals::palette_base_vtable);
	civ3::call_method(c, jgl_object_destruct, c.ecx);
	return c.eax;
}

JGL_THISCALL(palette_base_delete, 1) {
	const uint32_t self = c.ecx;
	civ3::call_method(c, jgl_palette_base_destruct, self);
	if (A(0) & 1) civ3::call(c, jgl_crt_operator_delete, {self});
	return self;
}

// Slot 0x08: no serial number, so that the next tables are built afresh.
JGL_THISCALL(palette_invalidate, 0) {
	const Palette palette(c, c.ecx);
	palette.serial() = 0;
	palette.tables_serial() = 0;
	return 0;
}

// Slot 0x04: the default palette, as a Windows palette that the system's
// twenty colours bracket: those (the first and last ten, swapped from the
// system's RGBQUADs), a grey ramp in between, and in entries 8, 9, 246 and
// 247 the explicit system indices that the original writes over them.
JGL_THISCALL(palette_reset, 0) {
	const Palette palette(c, c.ecx);
	virtual_call(c, palette.addr, jgl::palette_slot::invalidate);
	for (uint32_t k = 0; k < 10; ++k) {
		const uint32_t first = jgl::globals::system_colours_first + 4 * k, last = jgl::globals::system_colours_last + 4 * k;
		set(palette.entries()[k], rc::rd8(c.mem, first + 2), rc::rd8(c.mem, first + 1), rc::rd8(c.mem, first),
		    no_collapse);
		set(palette.entries()[246 + k], rc::rd8(c.mem, last + 2), rc::rd8(c.mem, last + 1), rc::rd8(c.mem, last),
		    no_collapse);
	}
	for (uint32_t i = 10; i < 246; ++i) {
		const uint8_t v = static_cast<uint8_t>(i);
		set(palette.entries()[i], v, v, v, reserved_no_collapse);
	}
	for (uint32_t k = 0; k < 2; ++k) {
		set(palette.entries()[8 + k], static_cast<uint8_t>(8 + k), 0, 0, explicit_index);
		set(palette.entries()[246 + k], static_cast<uint8_t>(k - 0xb), 0, 0, explicit_index);
	}
	civ3::direct<jgl::palette::renew>(c, palette);
	return 0;
}

// Slot 0x0c: the global Windows palette's entries 10 to 245 animated to
// these, where there is one (graphsy's, 0x1003d220).
JGL_THISCALL(palette_animate, 0) {
	if (const uint32_t hpalette = rc::rd32(c.mem, jgl::globals::global_hpalette))
		return civ3::call_import(c, jgl::imports::AnimatePalette, {hpalette, 10, 0xec, c.ecx + 0x34});
	return rc::rd32(c.mem, jgl::globals::global_hpalette);
}

// Slot 0x10: `count` entries from `first` copied out as RGB triples.
JGL_THISCALL(palette_get_entries, 3) {
	const Palette palette(c, c.ecx);
	uint32_t out = A(0);
	const uint32_t first = A(1);
	for (int32_t n = static_cast<int32_t>(A(2)), k = 0; n > 0; --n, ++k, out += 3) {
		const PaletteEntry e = palette.entries()[first + static_cast<uint32_t>(k)];
		rc::wr8(c.mem, out, e.red());
		rc::wr8(c.mem, out + 1, e.green());
		rc::wr8(c.mem, out + 2, e.blue());
	}
	return 0;
}

// Slot 0x14: `count` entries from `first` set from RGB triples, and a new
// serial number.
JGL_THISCALL(palette_set_entries, 3) {
	const Palette palette(c, c.ecx);
	uint32_t in = A(0);
	const uint32_t first = A(1);
	for (int32_t n = static_cast<int32_t>(A(2)), k = 0; n > 0; --n, ++k, in += 3) {
		const PaletteEntry e = palette.entries()[first + static_cast<uint32_t>(k)];
		e.red() = rc::rd8(c.mem, in);
		e.green() = rc::rd8(c.mem, in + 1);
		e.blue() = rc::rd8(c.mem, in + 2);
	}
	civ3::direct<jgl::palette::renew>(c, palette);
	return 0;
}

// Slots 0x18 and 0x1c: the tables of 16-bit pixels.
JGL_THISCALL(palette_rgb555_table, 0) { return c.ecx + 0x40c; }
JGL_THISCALL(palette_rgb565_table, 0) { return c.ecx + 0x60c; }

// Slot 0x20: an entry's red, green and blue, in jgl's static triple, which
// the caller reads through the address it returns.
JGL_THISCALL(palette_entry_rgb, 1) {
	const PaletteEntry e = Palette(c, c.ecx).entries()[A(0)];
	rc::wr8(c.mem, jgl::globals::entry_rgb, e.red());
	rc::wr8(c.mem, jgl::globals::entry_rgb + 1, e.green());
	rc::wr8(c.mem, jgl::globals::entry_rgb + 2, e.blue());
	return jgl::globals::entry_rgb;
}

// Each entry's red, green and blue as an RGBQUAD's (blue, green, red, 0).
void jgl::palette::colour_table(rc::Cpu& c, Palette palette, civ3::gaddr<void> quads) {
	for (uint32_t i = 0; i < 256; ++i) {
		const PaletteEntry e = palette.entries()[i];
		const uint32_t quad = static_cast<uint32_t>(e.blue()) | static_cast<uint32_t>(e.green()) << 8 |
		                      static_cast<uint32_t>(e.red()) << 16;
		rc::wr32(c.mem, quads.addr + 4 * i, quad);
	}
}

JGL_ADAPTER(palette_colour_table, jgl::palette::colour_table);
