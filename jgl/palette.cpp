// jgl.dll's palette object (jgl/include/jgl/palette.h): its slots, its
// serial number, and the 16-bit pixels of its entries.

#include "jgl/crt.h"
#include "jgl/object.h"
#include "platform/display.h"
#include "platform/timer.h"
#include "civ3/guest/jgl_override.h"
#include "jgl/palette.h"
#include "civ3/guest/bytes.h"

namespace jgl::palette {
uint32_t update_tables(rc::Cpu&, Palette self);
void destruct(rc::Cpu& c, Palette self);
Palette delete_object(rc::Cpu& c, Palette self, uint32_t flags);
uint32_t invalidate(rc::Cpu&, Palette self);
uint32_t reset(rc::Cpu& c, Palette self);
uint32_t animate(rc::Cpu& c, Palette self);
uint32_t get_entries(rc::Cpu& c, Palette self, civ3::gaddr<uint8_t> out, uint32_t first, int32_t count);
uint32_t set_entries(rc::Cpu& c, Palette self, civ3::gaddr<const uint8_t> in, uint32_t first, int32_t count);
civ3::gaddr<uint16_t> rgb555_table(rc::Cpu&, Palette self);
civ3::gaddr<uint16_t> rgb565_table(rc::Cpu&, Palette self);
civ3::gaddr<uint8_t> entry_rgb(rc::Cpu& c, Palette self, uint32_t index);
}

JGL_NATIVE(thiscall, jgl::palette::update_tables, palette_update_tables);
JGL_NATIVE(thiscall, jgl::palette::destruct, palette_object_destruct);
JGL_NATIVE(thiscall, jgl::palette::delete_object, palette_object_delete);
JGL_NATIVE(thiscall, jgl::palette::invalidate, palette_invalidate);
JGL_NATIVE(thiscall, jgl::palette::reset, palette_reset);
JGL_NATIVE(thiscall, jgl::palette::animate, palette_animate);
JGL_NATIVE(thiscall, jgl::palette::get_entries, palette_get_entries);
JGL_NATIVE(thiscall, jgl::palette::set_entries, palette_set_entries);
JGL_NATIVE(thiscall, jgl::palette::rgb555_table, palette_rgb555_table);
JGL_NATIVE(thiscall, jgl::palette::rgb565_table, palette_rgb565_table);
JGL_NATIVE(thiscall, jgl::palette::entry_rgb, palette_entry_rgb);

namespace {

JGL_GLOBAL(rgb_result, entry_rgb, uint8_t[3]);

using jgl::Palette;
using jgl::PaletteEntry;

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
uint32_t jgl::palette::update_tables(rc::Cpu&, Palette self) {
	const Palette palette = self;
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

namespace {

// 1/32768, the scale of the draws' fractions.
JGL_LITERAL(random_scale, double, 1.0 / 32768);

} // namespace

// The C runtime's rand() as jgl.dll has it on a seed of its own
// (0x10001580): the seed stepped, and its bits 16 to 30 as a fraction, on
// the x87; then that fraction of `n` (its low 16 bits), cut by _ftol
// (0x100015b0, which the serial number's draw calls).
uint32_t random_below(rc::Cpu& c, civ3::gaddr<uint32_t> seed, uint32_t n) {
	civ3::Local<uint32_t> value = civ3::deref(c, seed);
	const uint32_t s = value.get() * 0x41c64e6du + 0x3039u;
	value = s;
	const double scale = random_scale;
	const double v = (static_cast<double>(static_cast<int32_t>(s >> 16 & 0x7fff)) * scale) *
	                 static_cast<double>(static_cast<int32_t>(n & 0xffff));
	return static_cast<uint32_t>(civ3::ftol(v));
}

// A new serial number for the palette, after a change of its entries, and
// its tables rebuilt: drawn from the performance counter, whose query
// advances the deterministic mode's virtual clock, so it is called as the
// original calls it, once for each change. Never 0.
uint32_t renew(rc::Cpu& c, Palette palette) {
	// The seed is the original's local, which the draw steps in place.
	civ3::storage_t<uint32_t> seed_storage{};
	civ3::Local<uint32_t> seed = civ3::local_view<uint32_t>(seed_storage);
	palette.serial() = 0;
	const uint64_t ticks = static_cast<uint64_t>(platform::timer::counter(c));
	palette.counter_low() = static_cast<uint32_t>(ticks);
	palette.counter_high() = static_cast<uint32_t>(ticks >> 32);
	seed = palette.counter_low().get();
	if (palette.serial() == 0) {
		uint32_t serial;
		do {
			serial = civ3::direct_at<random_below>(c, 4, seed.ptr(), 0xffffu) & 0xffff;
			palette.serial() = serial;
		} while (serial == 0);
	}
	return civ3::direct<jgl::palette::update_tables>(c, palette);
}

} // namespace jgl::palette

JGL_ADAPTER(random_below, jgl::palette::random_below);
JGL_ADAPTER(palette_renew, jgl::palette::renew);

// The constructor (0x1003cee0, of graphsy slot 0x78): of `holder`'s, with no
// entries and no serial number.
Palette jgl::palette::construct(rc::Cpu& c, Palette self, PaletteHolder holder) {
	const Palette palette = self;
	civ3::direct<jgl::object::construct>(c, palette.as<Object>());
	palette.vtable() = JGL_VTABLE(palette_vtable);
	palette.holder() = holder;
	palette.version() = 0;
	palette.count() = 0;
	palette.serial() = 0;
	palette.tables_serial() = 0;
	return palette;
}

// The destructor: the holder's pointer to it cleared, then the base's. The
// original stores its abstract base's vtable (0x1006895c) before the base's
// destructor, which stores its own over it before anything reads it.
void jgl::palette::destruct(rc::Cpu& c, Palette self) {
	const Palette palette = self;
	palette.vtable() = JGL_VTABLE(palette_vtable);
	if (const PaletteHolder holder = *palette.holder()) holder.palette() = nullptr;
	civ3::direct<jgl::palette::invalidate>(c, palette);
	civ3::direct<jgl::object::destruct>(c, palette.as<Object>());
}

// Slot 0x00: destroyed, and freed for bit 0 of `flags`.
Palette jgl::palette::delete_object(rc::Cpu& c, Palette self, uint32_t flags) {
	civ3::direct<jgl::palette::destruct>(c, self);
	if (flags & 1) civ3::direct<jgl::crt::operator_delete>(c, self.ptr());
	return self;
}

// Slot 0x08: no serial number, so that the next tables are built afresh.
uint32_t jgl::palette::invalidate(rc::Cpu&, Palette self) {
	const Palette palette = self;
	palette.serial() = 0;
	palette.tables_serial() = 0;
	return 0;
}

// Slot 0x04: the default palette, as a Windows palette that the system's
// twenty colours bracket: those (the first and last ten, swapped from the
// system's RGBQUADs), a grey ramp in between, and in entries 8, 9, 246 and
// 247 the explicit system indices that the original writes over them.
uint32_t jgl::palette::reset(rc::Cpu& c, Palette self) {
	const Palette palette = self;
	palette.invalidate(c);
	for (uint32_t k = 0; k < 10; ++k) {
		const jgl::Rgbquad first = jgl::system_colours_first.get()[k], last = jgl::system_colours_last.get()[k];
		set(palette.entries()[k], first.red, first.green, first.blue, no_collapse);
		set(palette.entries()[246 + k], last.red, last.green, last.blue, no_collapse);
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
uint32_t jgl::palette::animate(rc::Cpu& c, Palette self) {
	if (const uint32_t hpalette = global_hpalette(c))
		return platform::display::animate_palette(c, hpalette, 10, std::as_bytes(std::span(self.native().entries).subspan(10, 0xec)));
	return global_hpalette(c);
}

// Slot 0x10: `count` entries from `first` copied out as RGB triples.
uint32_t jgl::palette::get_entries(rc::Cpu& c, Palette self, civ3::gaddr<uint8_t> out, uint32_t first, int32_t count) {
	const Palette palette = self;
	civ3::Bytes triples(c, out);
	for (int32_t n = count, k = 0; n > 0; --n, ++k, triples = triples + 3) {
		const PaletteEntry e = palette.entries()[first + static_cast<uint32_t>(k)];
		triples.at<uint8_t>(0) = e.red().get();
		triples.at<uint8_t>(1) = e.green().get();
		triples.at<uint8_t>(2) = e.blue().get();
	}
	return 0;
}

// Slot 0x14: `count` entries from `first` set from RGB triples, and a new
// serial number.
uint32_t jgl::palette::set_entries(rc::Cpu& c, Palette self, civ3::gaddr<const uint8_t> in, uint32_t first, int32_t count) {
	const Palette palette = self;
	civ3::Bytes triples(c, in);
	for (int32_t n = count, k = 0; n > 0; --n, ++k, triples = triples + 3) {
		const PaletteEntry e = palette.entries()[first + static_cast<uint32_t>(k)];
		e.red() = triples.at<uint8_t>(0).get();
		e.green() = triples.at<uint8_t>(1).get();
		e.blue() = triples.at<uint8_t>(2).get();
	}
	civ3::direct<jgl::palette::renew>(c, palette);
	return 0;
}

// Slots 0x18 and 0x1c: the tables of 16-bit pixels.
civ3::gaddr<uint16_t> jgl::palette::rgb555_table(rc::Cpu&, Palette self) { return self.rgb555().ptr(); }
civ3::gaddr<uint16_t> jgl::palette::rgb565_table(rc::Cpu&, Palette self) { return self.rgb565().ptr(); }

// Slot 0x20: an entry's red, green and blue, in jgl's static triple, which
// the caller reads through the address it returns.
civ3::gaddr<uint8_t> jgl::palette::entry_rgb(rc::Cpu& c, Palette self, uint32_t index) {
	const PaletteEntry e = self.entries()[index];
	const civ3::Array<civ3::Field<uint8_t>, 3> rgb = rgb_result(c);
	rgb[0] = e.red().get();
	rgb[1] = e.green().get();
	rgb[2] = e.blue().get();
	return rgb.ptr();
}

// Each entry's red, green and blue as an RGBQUAD's (blue, green, red, 0).
void jgl::palette::colour_table(rc::Cpu& c, Palette palette, civ3::gaddr<void> quads) {
	for (uint32_t i = 0; i < 256; ++i) {
		const PaletteEntry e = palette.entries()[i];
		const uint32_t quad = static_cast<uint32_t>(e.blue()) | static_cast<uint32_t>(e.green()) << 8 |
		                      static_cast<uint32_t>(e.red()) << 16;
		civ3::Bytes(c, quads).at<uint32_t>(4 * i) = quad;
	}
}

JGL_ADAPTER(palette_colour_table, jgl::palette::colour_table);

JGL_ADAPTER(palette_update_tables, jgl::palette::update_tables);
JGL_ADAPTER(palette_object_construct, jgl::palette::construct);
JGL_ADAPTER(palette_object_destruct, jgl::palette::destruct);
JGL_ADAPTER(palette_object_delete, jgl::palette::delete_object);
JGL_ADAPTER(palette_invalidate, jgl::palette::invalidate);
JGL_ADAPTER(palette_reset, jgl::palette::reset);
JGL_ADAPTER(palette_animate, jgl::palette::animate);
JGL_ADAPTER(palette_get_entries, jgl::palette::get_entries);
JGL_ADAPTER(palette_set_entries, jgl::palette::set_entries);
JGL_ADAPTER(palette_rgb555_table, jgl::palette::rgb555_table);
JGL_ADAPTER(palette_rgb565_table, jgl::palette::rgb565_table);
JGL_ADAPTER(palette_entry_rgb, jgl::palette::entry_rgb);
