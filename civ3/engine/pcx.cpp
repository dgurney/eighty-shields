// The engine's PCX decoders (docs/re/engine.md, "PCX images"): the front end
// that skips the files' optional prefix and picks a decoder, the decoders of
// 8-bit PCX files into the engine's 8-bit or 16-bit surfaces, and the
// dotted lines that the engine draws on those surfaces.
//
// They work on jgl's surfaces and palettes through their vtables, and call
// small methods of the engine's that stay recompiled, whose code runs on the
// same stack, so every function keeps the original's frame and the registers
// its callees see (override.h, civ3::push). Steam's are compiled without
// optimisation, each in a frame of its own (civ3::enter_frame) that holds its
// locals; GOG's compiler kept them in registers and inlined the small
// methods, strlen and memcpy and memset: the code keeps each release's.

#include "civ3/engine/pcx.h"
#include "civ3/override.h"

#include <utility>

namespace {

using civ3::pop;
using civ3::push;

uint8_t rd8(const rc::Cpu& c, uint32_t a) { return rc::rd8(c.mem, a); }
uint16_t rd16(const rc::Cpu& c, uint32_t a) { return rc::rd16(c.mem, a); }
uint32_t rd32(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
void wr8(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr8(c.mem, a, static_cast<uint8_t>(v)); }
void wr16(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr16(c.mem, a, static_cast<uint16_t>(v)); }
void wr32(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }

// A register with its low byte, its second byte or its low word replaced,
// as `mov cl, ...`, `mov ah, ...` or `mov cx, ...` leave it.
uint32_t low8(uint32_t r, uint32_t v) { return (r & ~0xFFu) | (v & 0xFF); }
uint32_t high8(uint32_t r, uint32_t v) { return (r & ~0xFF00u) | (v & 0xFF) << 8; }
uint32_t low16(uint32_t r, uint32_t v) { return (r & ~0xFFFFu) | (v & 0xFFFF); }

// The palette's index of entry i of the palette that the 8-bit decoder
// loads, i % 256 as MSVC computes it: negative for a negative i.
uint32_t entry_index(uint32_t i) {
	uint32_t k = i & 0x800000FFu;
	if (static_cast<int32_t>(k) < 0) k = ((k - 1) | 0xFFFFFF00u) + 1;
	return k;
}

// The dotted lines' loop: every other pixel of the n from `p` set, `step`
// bytes apart, n / 2 of them, which for n of 1 is none and wraps the count
// around, as the original's `dec ecx; jnz` (or `loop`) does: it then writes
// on until it faults. Leaves ecx 0.
void dotted(rc::Cpu& c, uint32_t p, uint32_t n, uint32_t step, uint32_t value, bool words) {
	uint32_t k = n >> 1;
	do {
		if (words) wr16(c, p, value);
		else wr8(c, p, value);
		p += step;
	} while (--k);
	c.ecx = 0;
}

using civ3::Clip;
using civ3::PcxHeader;
using civ3::PixelFormat;
using civ3::Surface;
namespace jgl_surface = civ3::jgl_surface;
namespace jgl_palette = civ3::jgl_palette;

// A side of a clip RECT, for the code that the lines share.
using Side = int32_t (*)(const Clip&);
namespace side {
constexpr Side left = [](const Clip& r) { return r.left().get(); };
constexpr Side top = [](const Clip& r) { return r.top().get(); };
constexpr Side right = [](const Clip& r) { return r.right().get(); };
constexpr Side bottom = [](const Clip& r) { return r.bottom().get(); };
} // namespace side

} // namespace

CIV3_RECOMPILED(screen_depth);
CIV3_HAND_WRITTEN(surface_create);
CIV3_RECOMPILED(palette_construct);
CIV3_RECOMPILED(palette_destruct);
CIV3_RECOMPILED(palette_assign);
CIV3_RECOMPILED(palette_set_quads);
CIV3_RECOMPILED(surface_set_palette);
CIV3_RECOMPILED(fill16);
CIV3_RECOMPILED(pcx_decode16_unwind);
CIV3_HAND_WRITTEN(pcx_decode16);
CIV3_HAND_WRITTEN(pcx_decode8);
CIV3_HAND_WRITTEN(strncmp);

#ifdef CIV3_RELEASE_STEAM

CIV3_RECOMPILED(default_palette_get);
CIV3_RECOMPILED(surface_format);
CIV3_RECOMPILED(surface_clip);
CIV3_RECOMPILED(surface_pitch);
CIV3_RECOMPILED(surface_lock8);
CIV3_RECOMPILED(surface_lock16);
CIV3_RECOMPILED(surface_unlock);
CIV3_RECOMPILED(surface_pixel8);
CIV3_RECOMPILED(surface_pixel16);
CIV3_RECOMPILED(palette_lut555);
CIV3_RECOMPILED(palette_lut565);
CIV3_HAND_WRITTEN(strlen);
CIV3_HAND_WRITTEN(memcpy);
CIV3_HAND_WRITTEN(memset);

namespace {

// Steam's methods start alike: the frame, and `this` in its first local.
uint32_t enter_method(rc::Cpu& c, uint32_t locals) {
	const uint32_t self = c.ecx;
	const uint32_t frame = civ3::enter_frame(c, locals);
	wr32(c, frame - 4, self);
	return frame;
}

// And end alike: `pop edi; pop esi; pop ebx` from below the `saved` bytes
// under ebp, then the frame left. The saved registers are popped rather
// than kept: decode8 can write palette entries over them, and the front
// end, which calls it, then restores its caller's own.
void leave_method(rc::Cpu& c, uint32_t saved) {
	c.ebx = rd32(c, c.ebp - saved - 4);
	c.esi = rd32(c, c.ebp - saved - 8);
	c.edi = rd32(c, c.ebp - saved - 0xc);
	civ3::leave_frame(c);
}

// The prefix the decoders skip, as each of the three functions does it:
// strlen and strncmp of its copy of the string, and if the data starts with
// it, the data and its size in their argument slots past it and its NUL
// (`ret` the offsets of the four calls). Returns the data.
uint32_t skip_prefix(rc::Cpu& c, uint32_t frame, uint32_t magic, uint32_t self, const uint32_t (&ret)[4]) {
	const uint32_t at_data = frame + 8, at_size = frame + 0xc;
	const uint32_t len = civ3::call(c, civ3_strlen, {magic}, self + ret[0]);
	c.eax = rd32(c, at_data);
	if (civ3::call(c, civ3_strncmp, {c.eax, magic, len}, self + ret[1]) == 0) {
		const uint32_t n = civ3::call(c, civ3_strlen, {magic}, self + ret[2]);
		c.ecx = rd32(c, at_data);
		c.edx = c.ecx + n + 1;
		wr32(c, at_data, c.edx);
		c.eax = civ3::call(c, civ3_strlen, {magic}, self + ret[3]) + 1;
		c.ecx = rd32(c, at_size) - c.eax;
		wr32(c, at_size, c.ecx);
	}
	return rd32(c, at_data);
}

// The header copied into the frame at `to` from the data, whose pointer the
// original keeps in `at_p`, as memcpy (`ret` its call's offset).
void copy_header(rc::Cpu& c, uint32_t data, uint32_t at_p, uint32_t to, uint32_t ret) {
	c.edx = data;
	wr32(c, at_p, data);
	c.eax = data;
	c.ecx = to;
	civ3::call(c, civ3_memcpy, {to, data, PcxHeader::size}, ret);
}

// The jgl surface's clip RECT, through the engine's method.
Clip clip_of(rc::Cpu& c, uint32_t self, uint32_t ret) {
	c.ecx = self;
	return {c, civ3::call(c, civ3_surface_clip, {}, ret)};
}

} // namespace

// decode(data, size, palette, first, count): the PCX file in `data` decoded
// into the surface, which it makes of the image's size: into 16 bits when the
// surface has a delegate and the screen is not 8 bits deep, else into 8 bits
// (the decoders below). Returns 3 without data, 0x17 for a file not of 8 bits
// a pixel, or the decoder's result.
CIV3_THISCALL(pcx_decode, 5) {
	constexpr uint32_t self = civ3::entries::pcx_decode;
	const uint32_t surface = c.ecx;
	const uint32_t frame = enter_method(c, 0xcc);
	uint32_t r;
	if (!rd32(c, frame + 8)) {
		r = 3;
	} else {
		const uint32_t data = skip_prefix(c, frame, civ3::globals::pcx_magic, self, {0x29, 0x3b, 0x4c, 0x63});
		copy_header(c, data, frame - 0x88, frame - 0x84, self + 0x92);
		const uint32_t bits = PcxHeader(c, frame - 0x84).bits_per_pixel();
		c.edx = low8(c.edx, bits);
		wr8(c, frame - 0x8c, bits);
		if (bits != 8) {
			r = 0x17;
		} else {
			c.eax = surface;
			c.edx = rd32(c, surface);
			const bool sixteen = civ3::call_virtual(c, surface, Surface::delegate, {}, self + 0xb7) &&
			                     civ3::call(c, civ3_screen_depth, {}, self + 0xc0) != 8;
			const std::initializer_list<uint32_t> args = {rd32(c, frame + 8), rd32(c, frame + 0xc),
			                                              rd32(c, frame + 0x10), rd32(c, frame + 0x14),
			                                              rd32(c, frame + 0x18)};
			c.ecx = surface;
			if (sixteen) {
				c.eax = rd32(c, frame + 8);
				c.edx = rd32(c, frame + 0xc);
				r = civ3::call(c, civ3_pcx_decode16, args, self + 0xff);
			} else {
				c.eax = rd32(c, frame + 0xc);
				c.edx = rd32(c, frame + 0x10);
				r = civ3::call(c, civ3_pcx_decode8, args, self + 0xe1);
			}
		}
	}
	leave_method(c, 0xcc);
	return r;
}

// decode16(data, size, palette, first, count): the run-length coded pixels
// converted through the lookup table of a palette that the decoder
// constructs for itself, which has no jgl palette and so no table (null, as
// it gives it). `first` is added to each pixel before the lookup. The
// surface is made of the image's size with 16 bits; a line's bytes (the
// planes times the bytes a plane's line has, times the pixels a byte holds)
// are written, the rest of the surface's line skipped. Returns 3 for a file
// that is not 8-bit PCX (or one before version 4 with a palette asked for),
// the surface's error, 7 if its pixels cannot be had, or 0.
CIV3_THISCALL(pcx_decode16, 5) {
	constexpr uint32_t self = civ3::entries::pcx_decode16;
	const uint32_t surface = c.ecx;
	push(c, c.ebp);
	c.ebp = c.esp;
	const uint32_t frame = c.ebp;
	// The exception registration of the local palette's destructor, with the
	// try level 0 while it lives.
	const uint32_t try_level = frame - 4;
	push(c, 0xFFFFFFFFu);
	push(c, civ3::entries::pcx_decode16_unwind);
	c.eax = rd32(c, c.fs_base);
	push(c, c.eax);
	wr32(c, c.fs_base, c.esp);
	c.esp -= 0x170;
	push(c, c.ebx);
	push(c, c.esi);
	push(c, c.edi);
	wr32(c, frame - 0x10, surface);
	const uint32_t palette = frame - 0x114, at_table = frame - 0x118, at_p = frame - 0xb0, at_width = frame - 0xb4,
	               at_height = frame - 0xb8, at_line = frame - 0x98, at_left = frame - 0x9c, at_x = frame - 0xa0,
	               at_dst = frame - 0xac, at_count = frame - 0xa4, at_byte = frame - 0xa8;
	const PcxHeader header(c, frame - 0x90);
	c.ecx = palette;
	civ3::call(c, civ3_palette_construct, {}, self + 0x2f);
	wr32(c, try_level, 0);
	// The palette destroyed with the result in `at`, which is returned.
	auto done = [&](uint32_t at, uint32_t r, uint32_t ret) {
		wr32(c, at, r);
		wr32(c, try_level, 0xFFFFFFFFu);
		c.ecx = palette;
		civ3::call(c, civ3_palette_destruct, {}, self + ret);
		c.eax = rd32(c, at);
		c.ecx = rd32(c, frame - 0xc);
		wr32(c, c.fs_base, c.ecx);
		leave_method(c, 0x17c);
		return c.eax;
	};
	if (!rd32(c, frame + 8)) return done(frame - 0x120, 3, 0x58);
	c.eax = rd32(c, frame + 0xc);
	c.ecx = rd32(c, frame + 8);
	c.edx = c.ecx + c.eax - PcxHeader::palette_bytes;
	wr32(c, at_p, c.edx);
	c.ecx = surface;
	const uint32_t format = civ3::call(c, civ3_surface_format, {}, self + 0x7e);
	c.ecx = palette;
	if (!PixelFormat(c, format).rgb565()) wr32(c, at_table, civ3::call(c, civ3_palette_lut555, {}, self + 0x8f));
	else wr32(c, at_table, civ3::call(c, civ3_palette_lut565, {}, self + 0xa2));
	uint32_t p = skip_prefix(c, frame, civ3::globals::pcx_magic16, self, {0xb2, 0xc4, 0xd5, 0xec});
	copy_header(c, p, at_p, header.addr, self + 0x11b);
	p += PcxHeader::size;
	c.edx = p;
	wr32(c, at_p, p);
	c.eax = header.manufacturer();
	if (c.eax == PcxHeader::zsoft) c.ecx = header.encoding();
	if (c.eax != PcxHeader::zsoft || c.ecx != PcxHeader::rle) return done(frame - 0x124, 3, 0x16d);
	c.edx = header.version();
	if (c.edx < PcxHeader::palette_version && rd32(c, frame + 0x10)) return done(frame - 0x128, 3, 0x1ab);
	c.ecx = header.xmin();
	c.eax = header.xmax() - c.ecx + 1;
	wr32(c, at_width, c.eax);
	c.eax = header.ymin();
	c.edx = header.ymax() - c.eax + 1;
	wr32(c, at_height, c.edx);
	const uint32_t height = c.edx;
	c.edx = rd32(c, at_width);
	c.ecx = surface;
	const uint32_t made = civ3::call(c, civ3_surface_create, {c.edx, height, 16}, self + 0x212);
	wr32(c, frame - 0xbc, made);
	if (made) return done(frame - 0x12c, made, 0x23f);
	c.edx = header.planes();
	c.ecx = header.bits_per_pixel();
	c.eax = 1u << (c.ecx & 31);
	c.edx *= c.eax;
	wr32(c, frame - 0x94, c.edx);
	if (c.edx != 0x100) return done(frame - 0x130, 3, 0x297);
	// planes << bits is 256, so bits is not 0.
	c.esi = header.bits_per_pixel();
	c.edx = 8 % c.esi;
	c.eax = 8 / c.esi;
	const uint32_t line = header.planes() * header.bytes_per_line() * c.eax;
	wr32(c, at_line, line);
	c.eax = line * height;
	wr32(c, at_left, c.eax);
	wr32(c, at_x, 0);
	c.ecx = surface;
	wr32(c, at_dst, civ3::call(c, civ3_surface_lock16, {}, self + 0x2f9));
	if (!c.eax) return done(frame - 0x134, 7, 0x324);
	while (rd32(c, at_left)) {
		uint32_t b = rd8(c, p++);
		wr8(c, at_byte, b);
		wr32(c, at_p, p);
		if ((b & PcxHeader::run) == PcxHeader::run) {
			wr8(c, at_count, b & PcxHeader::run_count);
			b = rd8(c, p++);
			wr8(c, at_byte, b);
			wr32(c, at_p, p);
		} else {
			wr8(c, at_count, 1);
		}
		b = (b + rd8(c, frame + 0x14)) & 0xFF;
		wr8(c, at_byte, b);
		const uint32_t table = rd32(c, at_table);
		const uint32_t pixel = rd16(c, table + 2 * b);
		wr16(c, frame - 0x11c, pixel);
		const uint32_t count = rd8(c, at_count);
		const uint32_t dst = rd32(c, at_dst);
		c.eax = dst;
		c.ecx = count;
		c.edx = low16(table, pixel);
		civ3::call(c, civ3_fill16, {dst, c.edx, count}, self + 0x3fb);
		wr32(c, at_dst, dst + 2 * count);
		const uint32_t x = rd32(c, at_x) + count;
		wr32(c, at_x, x);
		c.ecx = rd32(c, at_left) - count;
		wr32(c, at_left, c.ecx);
		c.eax = count;
		c.edx = x;
		if (static_cast<int32_t>(x) < static_cast<int32_t>(line)) continue;
		// The rest of the surface's line skipped. A run's pixels past the
		// line's end, in the padding or the next line (which writes over
		// them), are not counted: they are added back to what is left.
		c.ecx = surface;
		c.eax = civ3::call(c, civ3_surface_pitch, {}, self + 0x462) - x;
		c.ecx = rd32(c, at_dst);
		c.edx = c.ecx + 2 * c.eax;
		wr32(c, at_dst, c.edx);
		c.eax = line - x;
		c.ecx = rd32(c, at_left) - c.eax;
		wr32(c, at_left, c.ecx);
		wr32(c, at_x, 0);
	}
	c.ecx = surface;
	civ3::call(c, civ3_surface_unlock, {1}, self + 0x4aa);
	if (const uint32_t to = rd32(c, frame + 0x10)) {
		c.edx = palette;
		c.ecx = to;
		civ3::call(c, civ3_palette_assign, {palette}, self + 0x4e3);
		return done(frame - 0x13c, 0, 0x4ff);
	}
	return done(frame - 0x138, 0, 0x4cc);
}

// decode8(data, size, palette, first, count): as decode16, into a surface of
// 8 bits, each pixel plus `first`. With a palette, the file's 256 colours
// (its last 0x300 bytes) are loaded into it as entries `first` to `first` +
// `count` (those past 255 wrap around, negative ones are written before the
// table), which the surface then takes.
CIV3_THISCALL(pcx_decode8, 5) {
	constexpr uint32_t self = civ3::entries::pcx_decode8;
	const uint32_t surface = c.ecx;
	const uint32_t frame = enter_method(c, 0x520);
	const uint32_t at_p = frame - 0xa4, at_line = frame - 0x8c, at_left = frame - 0x90, at_x = frame - 0x94,
	               at_dst = frame - 0xa0, at_count = frame - 0x98, at_byte = frame - 0x9c, quads = frame - 0x4b8,
	               info = frame - 0x4e0;
	const PcxHeader header(c, frame - 0x84);
	// Palette entries -27 to -29 are written over the saved registers.
	auto done = [&](uint32_t r) {
		leave_method(c, 0x520);
		return r;
	};
	if (!rd32(c, frame + 8)) return done(3);
	uint32_t p = skip_prefix(c, frame, civ3::globals::pcx_magic8, self, {0x29, 0x3b, 0x4c, 0x63});
	copy_header(c, p, at_p, header.addr, self + 0x92);
	p += PcxHeader::size;
	c.edx = p;
	wr32(c, at_p, p);
	c.eax = header.manufacturer();
	if (c.eax != PcxHeader::zsoft) return done(3);
	c.ecx = header.encoding();
	if (c.ecx != PcxHeader::rle) return done(3);
	c.edx = header.version();
	if (c.edx < PcxHeader::palette_version && rd32(c, frame + 0x10)) return done(3);
	c.ecx = header.xmin();
	c.eax = header.xmax() - c.ecx + 1;
	const uint32_t width = c.eax;
	wr32(c, frame - 0xa8, width);
	c.eax = header.ymin();
	c.edx = header.ymax() - c.eax + 1;
	const uint32_t height = c.edx;
	wr32(c, frame - 0xac, height);
	c.edx = width;
	c.ecx = surface;
	const uint32_t made = civ3::call(c, civ3_surface_create, {width, height, 8}, self + 0x143);
	wr32(c, frame - 0xb0, made);
	if (made) return done(made);
	c.ecx = header.bits_per_pixel();
	c.edx = 1u << (c.ecx & 31);
	c.eax = header.planes() * c.edx;
	wr32(c, frame - 0x88, c.eax);
	if (c.eax != 0x100) return done(3);
	c.esi = header.bits_per_pixel();
	c.edx = 8 % c.esi;
	c.eax = 8 / c.esi;
	const uint32_t line = header.planes() * header.bytes_per_line() * c.eax;
	c.ecx = line;
	wr32(c, at_line, line);
	c.eax = line * height;
	wr32(c, at_left, c.eax);
	wr32(c, at_x, 0);
	c.ecx = surface;
	wr32(c, at_dst, civ3::call(c, civ3_surface_lock8, {}, self + 0x1ee));
	if (!c.eax) return done(7);
	while (rd32(c, at_left)) {
		uint32_t b = rd8(c, p++);
		wr8(c, at_byte, b);
		wr32(c, at_p, p);
		if ((b & PcxHeader::run) == PcxHeader::run) {
			wr8(c, at_count, b & PcxHeader::run_count);
			b = rd8(c, p++);
			wr8(c, at_byte, b);
			wr32(c, at_p, p);
		} else {
			wr8(c, at_count, 1);
		}
		b = (b + rd8(c, frame + 0x14)) & 0xFF;
		wr8(c, at_byte, b);
		const uint32_t count = rd8(c, at_count);
		const uint32_t dst = rd32(c, at_dst);
		c.eax = dst;
		c.ecx = count;
		c.edx = b;
		civ3::call(c, civ3_memset, {dst, b, count}, self + 0x2bb);
		wr32(c, at_dst, dst + count);
		const uint32_t x = rd32(c, at_x) + count;
		wr32(c, at_x, x);
		c.eax = rd32(c, at_left) - count;
		wr32(c, at_left, c.eax);
		c.ecx = x;
		c.edx = count;
		if (static_cast<int32_t>(x) < static_cast<int32_t>(line)) continue;
		c.ecx = surface;
		c.eax = civ3::call(c, civ3_surface_pitch, {}, self + 0x321) - x;
		c.edx = rd32(c, at_dst) + c.eax;
		wr32(c, at_dst, c.edx);
		c.eax = line - x;
		c.ecx = rd32(c, at_left) - c.eax;
		wr32(c, at_left, c.ecx);
		wr32(c, at_x, 0);
	}
	c.ecx = surface;
	civ3::call(c, civ3_surface_unlock, {1}, self + 0x368);
	c.edx = rd32(c, frame + 0xc);
	c.eax = rd32(c, frame + 8);
	c.ecx = c.eax + c.edx - PcxHeader::palette_bytes;
	wr32(c, at_p, c.ecx);
	p = c.ecx;
	const uint32_t first = rd32(c, frame + 0x14);
	c.edx = first;
	wr32(c, frame - 0xb4, first);
	for (uint32_t i = first;; ++i) {
		c.ecx = rd32(c, frame + 0x18) + first;
		if (static_cast<int32_t>(i) >= static_cast<int32_t>(c.ecx)) break;
		const uint32_t k = entry_index(i);
		wr32(c, frame - 0xb8, k);
		// An RGBQUAD: blue, green, red and 0.
		wr8(c, quads + 4 * k + 2, rd8(c, p));
		wr8(c, quads + 4 * k + 1, rd8(c, p + 1));
		wr8(c, quads + 4 * k + 0, rd8(c, p + 2));
		p += 3;
		wr32(c, at_p, p);
		wr8(c, quads + 4 * k + 3, 0);
		c.eax = i + 1;
		c.edx = p;
		wr32(c, frame - 0xb4, c.eax);
	}
	const uint32_t palette = rd32(c, frame + 0x10);
	if (!palette) return done(0);
	c.eax = info;
	c.ecx = palette;
	c.edx = first;
	civ3::call(c, civ3_palette_set_quads, {info, first, rd32(c, frame + 0x18)}, self + 0x463);
	c.ecx = surface;
	civ3::call(c, civ3_surface_set_palette, {palette}, self + 0x46f);
	return done(0);
}

namespace {

// The colour of the 16-bit lines: with bit 31 clear, a palette index that
// the default palette converts, through the lookup table of the surface's
// format (none for another format, which draws nothing); else the pixel in
// its low word. `ret` gives the calls' offsets: the default palette, the
// format, and the two tables. `at_palette` and `at_format` are the locals
// the original keeps them in. Returns whether to draw.
bool line_colour(rc::Cpu& c, uint32_t surface, uint32_t at_colour, uint32_t at_palette,
                 uint32_t at_format, uint32_t self, const uint32_t (&ret)[4]) {
	c.ecx = rd32(c, at_colour) & 0x80000000u;
	if (!c.ecx) {
		wr32(c, at_palette, 0);
		const uint32_t palette = civ3::call(c, civ3_default_palette_get, {}, self + ret[0]);
		wr32(c, at_palette, palette);
		if (palette) {
			c.ecx = surface;
			c.edx = PixelFormat(c, civ3::call(c, civ3_surface_format, {}, self + ret[1])).rgb565();
			wr32(c, at_format, c.edx);
			if (c.edx > 1) return false;
			c.ecx = palette;
			const uint32_t table = c.edx ? civ3::call(c, civ3_palette_lut565, {}, self + ret[3])
			                             : civ3::call(c, civ3_palette_lut555, {}, self + ret[2]);
			c.ecx = rd32(c, at_colour) & 0xFF;
			c.edx = rd16(c, table + 2 * c.ecx);
			wr32(c, at_colour, c.edx);
		}
	}
	c.eax = rd32(c, at_colour) & 0xFFFF;
	wr32(c, at_colour, c.eax);
	return true;
}

// The two ends of a line in their argument slots in order, swapped with
// three xors through memory as the original does.
void order(rc::Cpu& c, uint32_t at_a, uint32_t at_b) {
	c.ecx = rd32(c, at_a);
	if (static_cast<int32_t>(c.ecx) <= static_cast<int32_t>(rd32(c, at_b))) return;
	c.edx = rd32(c, at_a) ^ rd32(c, at_b);
	wr32(c, at_a, c.edx);
	c.eax = rd32(c, at_b) ^ rd32(c, at_a);
	wr32(c, at_b, c.eax);
	c.ecx = rd32(c, at_a) ^ rd32(c, at_b);
	wr32(c, at_a, c.ecx);
}

// What the lines share: the line's position across it in bounds of the
// clip RECT's two sides `lo` and `hi`, the line not empty,
// its ends ordered and clipped to the RECT's other sides `from` and `to`.
// `ret` gives the clip calls' offsets, eight of them, and `colour` runs
// between the empty test and the ordering (the 16-bit lines' conversion).
// Returns whether to draw.
template <class Colour>
bool clip_line(rc::Cpu& c, uint32_t surface, uint32_t at_across, Side lo, Side hi, uint32_t at_a, uint32_t at_b,
               Side from, Side to, uint32_t self, const uint32_t (&ret)[8],
               Colour colour) {
	c.eax = surface;
	if (!Surface(c, surface).jgl_surface()) return false;
	Clip clip = clip_of(c, surface, self + ret[0]);
	c.ecx = rd32(c, at_across);
	if (static_cast<int32_t>(c.ecx) < lo(clip)) return false;
	clip = clip_of(c, surface, self + ret[1]);
	c.edx = rd32(c, at_across);
	if (static_cast<int32_t>(c.edx) >= hi(clip)) return false;
	c.eax = rd32(c, at_a);
	if (c.eax == rd32(c, at_b)) return false;
	if (!colour()) return false;
	order(c, at_a, at_b);
	clip = clip_of(c, surface, self + ret[2]);
	c.edx = rd32(c, at_a);
	if (static_cast<int32_t>(c.edx) >= to(clip)) return false;
	clip = clip_of(c, surface, self + ret[3]);
	c.ecx = rd32(c, at_b);
	if (static_cast<int32_t>(c.ecx) < from(clip)) return false;
	clip = clip_of(c, surface, self + ret[4]);
	c.edx = rd32(c, at_a);
	if (static_cast<int32_t>(c.edx) < from(clip)) {
		clip = clip_of(c, surface, self + ret[5]);
		c.eax = static_cast<uint32_t>(from(clip));
		wr32(c, at_a, c.eax);
	}
	clip = clip_of(c, surface, self + ret[6]);
	c.ecx = rd32(c, at_b);
	if (static_cast<int32_t>(c.ecx) >= to(clip)) {
		clip = clip_of(c, surface, self + ret[7]);
		c.edx = static_cast<uint32_t>(to(clip)) - 1;
		wr32(c, at_b, c.edx);
	}
	return true;
}

// A line's pixels: the address of its first from `pixel` (x, y), then the
// dotted loop over its ends' span, `step` pixels apart (for a vertical line
// the pitch's, from `pitch`, which the original keeps in `at_pitch`), and
// the surface unlocked. `ret` gives the calls' offsets: the pixel, the
// pitch (or 0) and the unlock.
void draw_line(rc::Cpu& c, uint32_t surface, uint32_t frame, uint32_t x, uint32_t y, uint32_t at_a, uint32_t at_b,
               uint32_t at_colour, rc::HostFn pixel, uint32_t at_pitch, uint32_t self, const uint32_t (&ret)[3],
               bool words) {
	c.eax = y;
	c.ecx = x;
	c.ecx = surface;
	const uint32_t p = civ3::call(c, pixel, {x, y}, self + ret[0]);
	wr32(c, frame - 8, p);
	if (!p) return;
	uint32_t step = words ? 4 : 2;
	if (ret[1]) {
		c.ecx = surface;
		const uint32_t pitch = civ3::call(c, civ3_surface_pitch, {}, self + ret[1]);
		wr32(c, at_pitch, pitch);
		step = pitch << (words ? 2 : 1);
		c.ebx = step;
	}
	push(c, c.edi);
	const uint32_t colour = rd32(c, at_colour);
	c.eax = words ? low16(c.eax, colour) : high8(c.eax, colour);
	dotted(c, p, rd32(c, at_b) - rd32(c, at_a) + 1, step, colour, words);
	c.edi = pop(c);
	c.ecx = surface;
	civ3::call(c, civ3_surface_unlock, {1}, self + ret[2]);
}

} // namespace

// The dotted lines: every other pixel of the line between a and b (either
// way round) from its lower end, half its pixels rounded down, drawn in the
// colour and clipped to the jgl surface's clip RECT. A line whose clipped
// ends are the same pixel wraps its count around and writes on until it
// faults, as the original does.
//
// hline16(x1, x2, y, colour): the 16-bit lines take a palette index, or a
// pixel with bit 31 set (docs/re/jgl.md, 2.4).
CIV3_THISCALL(dotted_hline16, 4) {
	constexpr uint32_t self = civ3::entries::dotted_hline16;
	const uint32_t surface = c.ecx;
	const uint32_t frame = enter_method(c, 0x50);
	const uint32_t at_x1 = frame + 8, at_x2 = frame + 0xc, at_y = frame + 0x10, at_colour = frame + 0x14;
	if (clip_line(c, surface, at_y, side::top, side::bottom, at_x1, at_x2, side::left, side::right, self,
	              {0x22, 0x32, 0xfd, 0x10d, 0x11e, 0x12d, 0x13a, 0x14a}, [&] {
		              return line_colour(c, surface, at_colour, frame - 0xc, frame - 0x10, self,
		                                 {0x65, 0x76, 0x92, 0xae});
	              }))
		draw_line(c, surface, frame, rd32(c, at_x1), rd32(c, at_y), at_x1, at_x2, at_colour, civ3_surface_pixel16, 0,
		          self, {0x163, 0, 0x193}, true);
	leave_method(c, 0x50);
	return c.eax;
}

// vline16(x, y1, y2, colour), as hline16.
CIV3_THISCALL(dotted_vline16, 4) {
	constexpr uint32_t self = civ3::entries::dotted_vline16;
	const uint32_t surface = c.ecx;
	const uint32_t frame = enter_method(c, 0x54);
	const uint32_t at_x = frame + 8, at_y1 = frame + 0xc, at_y2 = frame + 0x10, at_colour = frame + 0x14;
	if (clip_line(c, surface, at_x, side::left, side::right, at_y1, at_y2, side::top, side::bottom, self,
	              {0x22, 0x31, 0xfc, 0x10c, 0x121, 0x131, 0x13f, 0x14f}, [&] {
		              return line_colour(c, surface, at_colour, frame - 0x10, frame - 0x14, self,
		                                 {0x64, 0x75, 0x91, 0xad});
	              }))
		draw_line(c, surface, frame, rd32(c, at_x), rd32(c, at_y1), at_y1, at_y2, at_colour, civ3_surface_pixel16,
		          frame - 0xc, self, {0x168, 0x17b, 0x1a8}, true);
	leave_method(c, 0x54);
	return c.eax;
}

// hline8(x1, x2, y, colour): the 8-bit lines take the palette index in the
// colour's low byte.
CIV3_THISCALL(dotted_hline8, 4) {
	constexpr uint32_t self = civ3::entries::dotted_hline8;
	const uint32_t surface = c.ecx;
	const uint32_t frame = enter_method(c, 0x48);
	const uint32_t at_x1 = frame + 8, at_x2 = frame + 0xc, at_y = frame + 0x10, at_colour = frame + 0x14;
	if (clip_line(c, surface, at_y, side::top, side::bottom, at_x1, at_x2, side::left, side::right, self,
	              {0x22, 0x32, 0x77, 0x87, 0x98, 0xa7, 0xb4, 0xc4}, [] { return true; }))
		draw_line(c, surface, frame, rd32(c, at_x1), rd32(c, at_y), at_x1, at_x2, at_colour, civ3_surface_pixel8, 0,
		          self, {0xdd, 0, 0x10a}, false);
	leave_method(c, 0x48);
	return c.eax;
}

// vline8(x, y1, y2, colour), as hline8.
CIV3_THISCALL(dotted_vline8, 4) {
	constexpr uint32_t self = civ3::entries::dotted_vline8;
	const uint32_t surface = c.ecx;
	const uint32_t frame = enter_method(c, 0x4c);
	const uint32_t at_x = frame + 8, at_y1 = frame + 0xc, at_y2 = frame + 0x10, at_colour = frame + 0x14;
	if (clip_line(c, surface, at_x, side::left, side::right, at_y1, at_y2, side::top, side::bottom, self,
	              {0x22, 0x31, 0x76, 0x86, 0x9b, 0xab, 0xb9, 0xc9}, [] { return true; }))
		draw_line(c, surface, frame, rd32(c, at_x), rd32(c, at_y1), at_y1, at_y2, at_colour, civ3_surface_pixel8,
		          frame - 0xc, self, {0xe2, 0xf5, 0x11e}, false);
	leave_method(c, 0x4c);
	return c.eax;
}

#else

namespace {

// `or ecx, -1; repne scasb` over the string at `s` (with al 0), then `not
// ecx; dec ecx`: edi past its NUL, ecx its length.
void scan(rc::Cpu& c, uint32_t s) {
	const auto n = static_cast<uint32_t>(std::strlen(civ3::ptr(c, s)));
	c.edi = s + n + 1;
	c.ecx = n;
}

// `rep movsd` of the header into the frame at `to`, which leaves esi and edi
// past it and ecx 0.
void copy_header(rc::Cpu& c, uint32_t from, uint32_t to) {
	for (uint32_t k = 0; k < PcxHeader::size; k += 4) wr32(c, to + k, rd32(c, from + k));
	c.esi = from + PcxHeader::size;
	c.edi = to + PcxHeader::size;
	c.ecx = 0;
}

// GOG's inlined calls of the engine's methods that call jgl's object at +4
// of `holder`: `mov ecx, [holder+4]`, and without one eax 0, else the slot
// through the vtable, which the original loads into eax or edx
// (`vtable_in_eax`).
uint32_t vcall(rc::Cpu& c, uint32_t holder, uint32_t slot, bool vtable_in_eax, std::initializer_list<uint32_t> args,
               uint32_t ret) {
	c.ecx = rd32(c, holder + 4);
	if (!c.ecx) return c.eax = 0;
	const uint32_t vtable = rd32(c, c.ecx);
	(vtable_in_eax ? c.eax : c.edx) = vtable;
	return civ3::call_thiscall(c, rd32(c, vtable + slot), c.ecx, args, ret);
}

// The lines' `if (jgl) jgl->unlock(1)`, inlined, which leaves eax alone
// without a jgl surface.
void unlock(rc::Cpu& c, uint32_t surface, bool vtable_in_eax, uint32_t ret) {
	c.ecx = rd32(c, surface + 4);
	if (c.ecx) vcall(c, surface, jgl_surface::unlock, vtable_in_eax, {1}, ret);
}

// The lookup of a 16-bit line's palette index `index` in the default
// palette, as GOG's lines inline it with the palette in `palette`: through
// the table of the surface's format, or none for another format (false).
// Leaves the pixel in ecx.
bool lookup(rc::Cpu& c, uint32_t surface, uint32_t palette, uint32_t index, uint32_t self, const uint32_t (&ret)[3]) {
	c.eax = PixelFormat(c, vcall(c, surface, jgl_surface::format, true, {}, self + ret[0])).rgb565();
	if (c.eax) {
		if (--c.eax) return false;
		vcall(c, palette, jgl_palette::lut565, false, {}, self + ret[1]);
	} else {
		vcall(c, palette, jgl_palette::lut555, false, {}, self + ret[2]);
	}
	c.ecx = rd16(c, c.eax + 2 * (index & 0xFF));
	return true;
}

} // namespace

// decode(data, size, palette, first, count), as Steam's (above), with strlen
// and memcpy inlined.
CIV3_THISCALL(pcx_decode, 5) {
	constexpr uint32_t self = civ3::entries::pcx_decode;
	const uint32_t entry = c.esp, surface = c.ecx, magic = civ3::globals::pcx_magic;
	c.esp -= 0x84;
	push(c, c.ebx);
	c.ebx = rd32(c, entry + 4);
	push(c, c.ebp);
	push(c, c.esi);
	wr32(c, entry - 0x84, surface);
	auto done = [&](uint32_t r) {
		c.esi = pop(c);
		c.ebp = pop(c);
		c.ebx = pop(c);
		c.esp = entry;
		return r;
	};
	if (!c.ebx) return done(3);
	push(c, c.edi);
	c.eax = 0;
	scan(c, magic);
	const uint32_t same = civ3::call(c, civ3_strncmp, {c.ebx, magic, c.ecx}, self + 0x45);
	c.ebp = rd32(c, entry + 8);
	if (!same) {
		scan(c, magic);
		c.ebx += c.ecx + 1;
		scan(c, magic);
		c.eax = 0xFFFFFFFFu - c.ecx;
		c.ebp += c.eax;
	}
	const uint32_t header = entry - PcxHeader::size;
	copy_header(c, c.ebx, header);
	const uint32_t bits = PcxHeader(c, header).bits_per_pixel();
	c.eax = low8(c.eax, bits);
	c.edi = pop(c);
	if (bits != 8) return done(0x17);
	c.esi = surface;
	c.ecx = surface;
	c.edx = rd32(c, surface);
	const bool sixteen = civ3::call_indirect(c, rd32(c, c.edx + Surface::delegate), {}, self + 0xaa) &&
	                     civ3::call(c, civ3_screen_depth, {}, self + 0xb3) != 8;
	c.eax = rd32(c, entry + 0x14);
	c.ecx = rd32(c, entry + 0x10);
	c.edx = rd32(c, entry + 0xc);
	const std::initializer_list<uint32_t> args = {c.ebx, c.ebp, c.edx, c.ecx, c.eax};
	c.ecx = c.esi;
	if (sixteen) return done(civ3::call(c, civ3_pcx_decode16, args, self + 0xd9));
	return done(civ3::call(c, civ3_pcx_decode8, args, self + 0x106));
}

// decode16(data, size, palette, first, count), as Steam's (above), with its
// variables in registers and the surface's methods inlined.
CIV3_THISCALL(pcx_decode16, 5) {
	constexpr uint32_t self = civ3::entries::pcx_decode16;
	const uint32_t entry = c.esp, surface = c.ecx, magic = civ3::globals::pcx_magic16;
	const uint32_t try_level = entry - 4, palette = entry - 0xe4, at_this = entry - 0xec, at_table = entry - 0xf8,
	               at_p = entry - 0xf4, at_left = entry - 0xfc, at_count = entry - 0xf0, at_byte = entry - 0xe8;
	const PcxHeader header(c, entry - 0x8c);
	push(c, 0xFFFFFFFFu);
	push(c, civ3::entries::pcx_decode16_unwind);
	c.eax = rd32(c, c.fs_base);
	push(c, c.eax);
	wr32(c, c.fs_base, c.esp);
	c.esp -= 0xf0;
	push(c, c.ebx);
	push(c, c.ebp);
	push(c, c.esi);
	c.ebp = surface;
	push(c, c.edi);
	c.ecx = palette;
	wr32(c, at_this, surface);
	civ3::call(c, civ3_palette_construct, {}, self + 0x2e);
	c.ebx = rd32(c, entry + 4);
	c.esi = 0;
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
		c.ecx = palette;
		wr32(c, try_level, 0xFFFFFFFFu);
		civ3::call(c, civ3_palette_destruct, {}, self + ret);
	};
	auto fail = [&](uint32_t r, uint32_t ret) {
		destroy(ret);
		return done(r);
	};
	if (!c.ebx) return fail(3, 0x2f8);
	const uint32_t format = vcall(c, surface, jgl_surface::format, true, {}, self + 0x55);
	const bool rgb565 = PixelFormat(c, format).rgb565() != 0;
	c.ecx = rd32(c, palette + 4);
	if (!c.ecx) wr32(c, at_table, c.esi);
	else if (rgb565) {
		c.eax = rd32(c, c.ecx);
		wr32(c, at_table, civ3::call_thiscall(c, rd32(c, c.eax + jgl_palette::lut565), c.ecx, {}, self + 0x7c));
	} else {
		c.edx = rd32(c, c.ecx);
		wr32(c, at_table, civ3::call_thiscall(c, rd32(c, c.edx + jgl_palette::lut555), c.ecx, {}, self + 0x6d));
	}
	c.eax = 0;
	scan(c, magic);
	if (!civ3::call(c, civ3_strncmp, {c.ebx, magic, c.ecx}, self + 0xa1)) {
		scan(c, magic);
		c.ebx += c.ecx + 1;
	}
	copy_header(c, c.ebx, header.addr);
	c.ebx += PcxHeader::size;
	c.eax = low8(c.eax, header.manufacturer());
	wr32(c, at_p, c.ebx);
	if (header.manufacturer() != PcxHeader::zsoft || header.encoding() != PcxHeader::rle) return fail(3, 0x2f8);
	if (header.version() < PcxHeader::palette_version) {
		c.eax = rd32(c, entry + 0xc);
		if (c.eax) return fail(3, 0x2f8);
	}
	c.ecx = header.xmin();
	c.eax = header.xmax() - c.ecx + 1;
	c.edx = header.ymin();
	c.ebx = header.ymax() - c.edx + 1;
	c.ecx = c.ebp;
	c.esi = civ3::call(c, civ3_surface_create, {c.eax, c.ebx, 16}, self + 0x14d);
	if (c.esi) {
		destroy(0x167);
		return done(c.esi);
	}
	c.ecx = header.bits_per_pixel();
	c.esi = header.planes();
	c.eax = (1u << (c.ecx & 31)) * c.esi;
	if (c.eax != 0x100) return fail(3, 0x2f8);
	// planes << bits is 256, so bits is not 0.
	c.edx = 8 % c.ecx;
	c.eax = 8 / c.ecx;
	c.ecx = Surface(c, c.ebp).jgl_surface();
	c.edi = c.eax;
	c.eax = header.bytes_per_line();
	c.edi = c.edi * c.eax * c.esi;
	c.esi = c.edi * c.ebx;
	c.ebx = 0;
	wr32(c, at_left, c.esi);
	if (!c.ecx) return fail(7, 0x1ea);
	c.edx = rd32(c, c.ecx);
	c.ebp = civ3::call_thiscall(c, rd32(c, c.edx + jgl_surface::bits16), c.ecx, {}, self + 0x1d0);
	if (!c.ebp) return fail(7, 0x1ea);
	// ebx the pixels written of the line, edi the line's, ebp where the next
	// go.
	if (c.esi) {
		do {
			c.esi = rd32(c, at_p);
			c.eax = low8(c.eax, rd8(c, c.esi++));
			c.ecx = low8(c.ecx, c.eax & PcxHeader::run);
			wr32(c, at_p, c.esi);
			if ((c.ecx & 0xFF) == PcxHeader::run) {
				c.eax = low8(c.eax, c.eax & PcxHeader::run_count);
				c.esi++;
				wr8(c, at_count, c.eax);
				c.eax = low8(c.eax, rd8(c, c.esi - 1));
				wr32(c, at_p, c.esi);
			} else {
				wr8(c, at_count, 1);
			}
			c.ecx = low8(c.ecx, rd8(c, entry + 0x10));
			c.esi = rd32(c, at_count) & 0xFF;
			c.eax = low8(c.eax, c.eax + c.ecx);
			wr8(c, at_byte, c.eax);
			c.eax = rd32(c, at_table);
			c.edx = rd32(c, at_byte) & 0xFF;
			c.eax = low16(c.eax, rd16(c, c.eax + 2 * c.edx));
			civ3::call(c, civ3_fill16, {c.ebp, c.eax, c.esi}, self + 0x257);
			c.ecx = rd32(c, at_left);
			c.ebx += c.esi;
			c.ecx -= c.esi;
			c.ebp += 2 * c.esi;
			wr32(c, at_left, c.ecx);
			if (static_cast<int32_t>(c.ebx) >= static_cast<int32_t>(c.edi)) {
				// The rest of the surface's line, and of the image's.
				vcall(c, rd32(c, at_this), jgl_surface::pitch, false, {}, self + 0x281);
				c.eax -= c.ebx;
				c.ebx -= c.edi;
				c.ebp += 2 * c.eax;
				c.eax = rd32(c, at_left) + c.ebx;
				c.ebx = 0;
				wr32(c, at_left, c.eax);
			}
			c.eax = rd32(c, at_left);
		} while (c.eax);
	}
	c.eax = rd32(c, at_this);
	c.ecx = Surface(c, c.eax).jgl_surface();
	if (c.ecx) {
		c.edx = rd32(c, c.ecx);
		civ3::call_thiscall(c, rd32(c, c.edx + jgl_surface::unlock), c.ecx, {1}, self + 0x2b7);
	}
	c.ecx = rd32(c, entry + 0xc);
	if (c.ecx) {
		c.eax = palette;
		civ3::call(c, civ3_palette_assign, {palette}, self + 0x2cc);
	}
	return fail(0, 0x2e0);
}

// decode8(data, size, palette, first, count), as Steam's (above), with its
// variables in registers, the surface's methods and memset inlined.
CIV3_THISCALL(pcx_decode8, 5) {
	constexpr uint32_t self = civ3::entries::pcx_decode8;
	const uint32_t entry = c.esp, surface = c.ecx, magic = civ3::globals::pcx_magic8;
	const uint32_t at_this = entry - 0x4b8, at_p = entry - 0x4b4, at_dst = entry - 0x4b0, at_count = entry - 0x4ac,
	               at_x = entry - 0x4bc, at_left = entry - 0x4c0, quads = entry - 0x400, info = entry - 0x428;
	const PcxHeader header(c, entry - 0x4a8);
	c.esp -= 0x4c0;
	push(c, c.ebx);
	push(c, c.ebp);
	c.ebp = rd32(c, entry + 4);
	c.ebx = surface;
	push(c, c.esi);
	push(c, c.edi);
	wr32(c, at_this, surface);
	auto done = [&](uint32_t r) {
		c.eax = r;
		c.edi = pop(c);
		c.esi = pop(c);
		c.ebp = pop(c);
		c.ebx = pop(c);
		c.esp = entry;
		return r;
	};
	if (!c.ebp) return done(3);
	c.eax = 0;
	scan(c, magic);
	if (!civ3::call(c, civ3_strncmp, {c.ebp, magic, c.ecx}, self + 0x3a)) {
		scan(c, magic);
		c.edx = 0xFFFFFFFFu;
		c.eax = c.ecx + c.ebp + 1;
		wr32(c, entry + 4, c.eax);
		c.eax = 0;
		scan(c, magic);
		c.eax = rd32(c, entry + 8);
		c.ebp = rd32(c, entry + 4);
		c.edx -= c.ecx;
		c.eax += c.edx;
		wr32(c, entry + 8, c.eax);
	}
	copy_header(c, c.ebp, header.addr);
	c.ebp += PcxHeader::size;
	c.eax = low8(c.eax, header.manufacturer());
	wr32(c, at_p, c.ebp);
	if (header.manufacturer() != PcxHeader::zsoft || header.encoding() != PcxHeader::rle) return done(3);
	if (header.version() < PcxHeader::palette_version) {
		c.eax = rd32(c, entry + 0xc);
		if (c.eax) return done(3);
	}
	c.eax = header.ymin();
	c.ecx = header.xmin();
	c.esi = header.ymax() - c.eax + 1;
	c.edx = header.xmax() - c.ecx + 1;
	c.ecx = c.ebx;
	if (civ3::call(c, civ3_surface_create, {c.edx, c.esi, 8}, self + 0x100)) return done(c.eax);
	c.ecx = header.bits_per_pixel();
	c.edi = header.planes();
	c.eax = (1u << (c.ecx & 31)) * c.edi;
	if (c.eax != 0x100) return done(3);
	wr32(c, at_x, 0);
	c.edx = 8 % c.ecx;
	c.eax = 8 / c.ecx;
	c.ecx = header.bytes_per_line();
	c.ebp = c.eax * c.ecx * c.edi;
	c.edi = c.ebp;
	c.ecx = Surface(c, c.ebx).jgl_surface();
	c.edi *= c.esi;
	wr32(c, at_left, c.edi);
	if (!c.ecx) return done(7);
	c.edx = rd32(c, c.ecx);
	c.ebx = civ3::call_thiscall(c, rd32(c, c.edx + jgl_surface::bits8), c.ecx, {}, self + 0x168);
	wr32(c, at_dst, c.ebx);
	if (!c.ebx) return done(7);
	// ebp the line's pixels, ebx where the next go.
	if (c.edi) {
		do {
			c.esi = rd32(c, at_p);
			c.edx = low8(c.edx, rd8(c, c.esi++));
			c.eax = low8(c.eax, c.edx & PcxHeader::run);
			wr32(c, at_p, c.esi);
			if ((c.eax & 0xFF) == PcxHeader::run) {
				c.edx = low8(c.edx, c.edx & PcxHeader::run_count);
				c.esi++;
				wr8(c, at_count, c.edx);
				c.edx = low8(c.edx, rd8(c, c.esi - 1));
				wr32(c, at_p, c.esi);
			} else {
				wr8(c, at_count, 1);
			}
			c.eax = low8(c.eax, rd8(c, entry + 0x10) + c.edx);
			c.esi = rd32(c, at_count) & 0xFF;
			c.edi = c.ebx;
			c.eax &= 0xFF;
			// memset inlined: the byte in all of eax, `rep stosd` and `rep
			// stosb`.
			c.ebx = high8(low8(c.ebx, c.eax), c.eax);
			c.ecx = c.esi;
			c.edx = c.ecx;
			c.eax = (c.ebx & 0xFFFF) << 16 | (c.ebx & 0xFFFF);
			c.ebx = rd32(c, at_dst);
			for (uint32_t k = c.ecx >> 2; k; --k, c.edi += 4) wr32(c, c.edi, c.eax);
			c.ebx += c.esi;
			wr32(c, at_dst, c.ebx);
			for (uint32_t k = c.edx & 3; k; --k) wr8(c, c.edi++, c.eax);
			c.ecx = 0;
			c.edi = rd32(c, at_x) + c.esi;
			c.ecx = rd32(c, at_left) - c.esi;
			wr32(c, at_x, c.edi);
			wr32(c, at_left, c.ecx);
			if (static_cast<int32_t>(c.edi) >= static_cast<int32_t>(c.ebp)) {
				c.eax = rd32(c, at_this);
				vcall(c, c.eax, jgl_surface::pitch, false, {}, self + 0x220);
				c.eax -= c.edi;
				c.edi -= c.ebp;
				c.ebx += c.eax;
				c.eax = rd32(c, at_left) + c.edi;
				wr32(c, at_dst, c.ebx);
				wr32(c, at_left, c.eax);
				wr32(c, at_x, 0);
			}
			c.eax = rd32(c, at_left);
		} while (c.eax);
	}
	c.eax = rd32(c, at_this);
	c.ecx = Surface(c, c.eax).jgl_surface();
	if (c.ecx) {
		c.edx = rd32(c, c.ecx);
		civ3::call_thiscall(c, rd32(c, c.edx + jgl_surface::unlock), c.ecx, {1}, self + 0x25e);
	}
	c.ebp = rd32(c, entry + 0x10);
	c.edx = rd32(c, entry + 0x14);
	c.eax = rd32(c, entry + 4);
	c.ecx = rd32(c, entry + 8);
	c.edi = c.edx + c.ebp;
	c.esi = c.ebp;
	c.ecx = c.eax + c.ecx - PcxHeader::palette_bytes;
	while (static_cast<int32_t>(c.esi) < static_cast<int32_t>(c.edi)) {
		c.eax = entry_index(c.esi);
		// An RGBQUAD: blue, green, red and 0.
		c.ebx = low8(c.ebx, rd8(c, c.ecx++));
		wr8(c, quads + 4 * c.eax + 2, c.ebx);
		c.ebx = low8(c.ebx, rd8(c, c.ecx++));
		wr8(c, quads + 4 * c.eax + 1, c.ebx);
		c.ebx = low8(c.ebx, rd8(c, c.ecx++));
		c.esi++;
		wr8(c, quads + 4 * c.eax, c.ebx);
		wr8(c, quads + 4 * c.eax + 3, 0);
	}
	c.esi = rd32(c, entry + 0xc);
	if (!c.esi) return done(0);
	const uint32_t count = c.edx;
	c.edx = info;
	c.ecx = c.esi;
	civ3::call(c, civ3_palette_set_quads, {info, c.ebp, count}, self + 0x2f0);
	c.ecx = rd32(c, at_this);
	civ3::call(c, civ3_surface_set_palette, {c.esi}, self + 0x2fa);
	return done(0);
}

// hline16(x1, x2, y, colour), as Steam's (above), with the surface's and the
// palette's methods inlined.
CIV3_THISCALL(dotted_hline16, 4) {
	constexpr uint32_t self = civ3::entries::dotted_hline16;
	const uint32_t entry = c.esp;
	push(c, c.ebp);
	c.ebp = c.esp;
	const uint32_t at_x1 = entry + 4, at_x2 = entry + 8, at_y = entry + 0xc, at_colour = entry + 0x10;
	push(c, c.ebx);
	c.ebx = c.ecx;
	push(c, c.esi);
	push(c, c.edi);
	const uint32_t surface = c.ebx;
	auto done = [&] {
		c.edi = pop(c);
		c.esi = pop(c);
		c.ebx = pop(c);
		c.ebp = pop(c);
		return c.eax;
	};
	auto clip = [&](bool in_eax, uint32_t ret) {
		return Clip(c, vcall(c, surface, jgl_surface::clip, in_eax, {}, self + ret));
	};
	if (!Surface(c, surface).jgl_surface()) {
		c.ecx = 0;
		return done();
	}
	Clip r = clip(true, 0x1b);
	c.esi = rd32(c, at_y);
	c.ecx = static_cast<uint32_t>(r.top().get());
	if (static_cast<int32_t>(c.esi) < static_cast<int32_t>(c.ecx)) return done();
	r = clip(false, 0x38);
	if (static_cast<int32_t>(c.esi) >= r.bottom().get()) return done();
	c.eax = rd32(c, at_x1);
	c.ecx = rd32(c, at_x2);
	if (c.eax == c.ecx) return done();
	c.esi = rd32(c, at_colour);
	if (static_cast<int32_t>(c.esi) >= 0) {
		c.edi = rd32(c, civ3::globals::default_palette);
		if (c.edi) {
			if (!lookup(c, surface, c.edi, c.esi, self, {0x73, 0x92, 0xa0})) return done();
			c.eax = rd32(c, at_x1);
			c.esi = c.ecx;
			c.ecx = rd32(c, at_x2);
		}
	}
	c.esi &= 0xFFFF;
	wr32(c, at_colour, c.esi);
	if (static_cast<int32_t>(c.eax) > static_cast<int32_t>(c.ecx)) {
		std::swap(c.eax, c.ecx);
		wr32(c, at_x2, c.ecx);
		wr32(c, at_x1, c.eax);
	}
	r = clip(false, 0xe0);
	c.ecx = rd32(c, at_x1);
	c.edx = static_cast<uint32_t>(r.right().get());
	if (static_cast<int32_t>(c.ecx) >= static_cast<int32_t>(c.edx)) return done();
	r = clip(false, 0x101);
	c.ecx = rd32(c, at_x2);
	c.edx = static_cast<uint32_t>(r.left().get());
	if (static_cast<int32_t>(c.ecx) < static_cast<int32_t>(c.edx)) return done();
	r = clip(false, 0x121);
	c.ecx = rd32(c, at_x1);
	c.edx = static_cast<uint32_t>(r.left().get());
	if (static_cast<int32_t>(c.ecx) < static_cast<int32_t>(c.edx)) {
		r = clip(false, 0x13d);
		c.eax = static_cast<uint32_t>(r.left().get());
		wr32(c, at_x1, c.eax);
	}
	r = clip(false, 0x155);
	c.ecx = rd32(c, at_x2);
	c.edx = static_cast<uint32_t>(r.right().get());
	if (static_cast<int32_t>(c.ecx) >= static_cast<int32_t>(c.edx)) {
		r = clip(false, 0x172);
		c.eax = static_cast<uint32_t>(r.right().get()) - 1;
		wr32(c, at_x2, c.eax);
	}
	c.ecx = Surface(c, surface).jgl_surface();
	if (!c.ecx) return done();
	c.eax = rd32(c, at_y);
	c.edx = rd32(c, c.ecx);
	c.eax = rd32(c, at_x1);
	const uint32_t p = civ3::call_thiscall(c, rd32(c, c.edx + jgl_surface::pixel16), c.ecx, {c.eax, rd32(c, at_y)},
	                                       self + 0x191);
	wr32(c, at_y, p);
	if (!p) return done();
	push(c, c.edi);
	const uint32_t colour = rd32(c, at_colour);
	c.eax = low16(c.eax, colour);
	dotted(c, p, rd32(c, at_x2) - rd32(c, at_x1) + 1, 4, colour, true);
	c.edi = pop(c);
	unlock(c, surface, false, self + 0x1c1);
	return done();
}

// vline16(x, y1, y2, colour), as hline16.
CIV3_THISCALL(dotted_vline16, 4) {
	constexpr uint32_t self = civ3::entries::dotted_vline16;
	const uint32_t entry = c.esp;
	push(c, c.ebp);
	c.ebp = c.esp;
	const uint32_t at_x = entry + 4, at_y1 = entry + 8, at_y2 = entry + 0xc, at_colour = entry + 0x10,
	               at_p = c.ebp - 4;
	push(c, c.ecx);
	push(c, c.ebx);
	push(c, c.esi);
	c.esi = c.ecx;
	push(c, c.edi);
	const uint32_t surface = c.esi;
	auto done = [&] {
		c.edi = pop(c);
		c.esi = pop(c);
		c.ebx = pop(c);
		c.esp = c.ebp;
		c.ebp = pop(c);
		return c.eax;
	};
	auto clip = [&](bool in_eax, uint32_t ret) {
		return Clip(c, vcall(c, surface, jgl_surface::clip, in_eax, {}, self + ret));
	};
	if (!Surface(c, surface).jgl_surface()) {
		c.ecx = 0;
		return done();
	}
	Clip r = clip(true, 0x1c);
	c.edi = rd32(c, at_x);
	c.ecx = static_cast<uint32_t>(r.left().get());
	if (static_cast<int32_t>(c.edi) < static_cast<int32_t>(c.ecx)) return done();
	r = clip(false, 0x38);
	if (static_cast<int32_t>(c.edi) >= r.right().get()) return done();
	c.eax = rd32(c, at_y1);
	c.ecx = rd32(c, at_y2);
	if (c.eax == c.ecx) return done();
	c.edi = rd32(c, at_colour);
	if (static_cast<int32_t>(c.edi) >= 0) {
		c.ebx = rd32(c, civ3::globals::default_palette);
		if (c.ebx) {
			if (!lookup(c, surface, c.ebx, c.edi, self, {0x73, 0x92, 0xa0})) return done();
			c.eax = rd32(c, at_y1);
			c.edi = c.ecx;
			c.ecx = rd32(c, at_y2);
		}
	}
	c.edi &= 0xFFFF;
	wr32(c, at_colour, c.edi);
	if (static_cast<int32_t>(c.eax) > static_cast<int32_t>(c.ecx)) {
		std::swap(c.eax, c.ecx);
		wr32(c, at_y2, c.ecx);
		wr32(c, at_y1, c.eax);
	}
	r = clip(false, 0xe0);
	c.ecx = rd32(c, at_y1);
	c.edx = static_cast<uint32_t>(r.bottom().get());
	if (static_cast<int32_t>(c.ecx) >= static_cast<int32_t>(c.edx)) return done();
	r = clip(false, 0x101);
	c.ecx = rd32(c, at_y2);
	c.edx = static_cast<uint32_t>(r.top().get());
	if (static_cast<int32_t>(c.ecx) < static_cast<int32_t>(c.edx)) return done();
	r = clip(false, 0x122);
	c.ecx = rd32(c, at_y1);
	c.edx = static_cast<uint32_t>(r.top().get());
	if (static_cast<int32_t>(c.ecx) < static_cast<int32_t>(c.edx)) {
		r = clip(false, 0x13f);
		c.eax = static_cast<uint32_t>(r.top().get());
		wr32(c, at_y1, c.eax);
	}
	r = clip(false, 0x158);
	c.ecx = rd32(c, at_y2);
	c.edx = static_cast<uint32_t>(r.bottom().get());
	if (static_cast<int32_t>(c.ecx) >= static_cast<int32_t>(c.edx)) {
		r = clip(false, 0x175);
		c.eax = static_cast<uint32_t>(r.bottom().get()) - 1;
		wr32(c, at_y2, c.eax);
	}
	c.ecx = Surface(c, surface).jgl_surface();
	if (!c.ecx) return done();
	c.eax = rd32(c, at_y1);
	c.edx = rd32(c, c.ecx);
	c.eax = rd32(c, at_x);
	const uint32_t p = civ3::call_thiscall(c, rd32(c, c.edx + jgl_surface::pixel16), c.ecx, {c.eax, rd32(c, at_y1)},
	                                       self + 0x194);
	wr32(c, at_p, p);
	if (!p) return done();
	c.ecx = Surface(c, surface).jgl_surface();
	if (c.ecx) {
		c.edx = rd32(c, c.ecx);
		wr32(c, at_x, civ3::call_thiscall(c, rd32(c, c.edx + jgl_surface::pitch), c.ecx, {}, self + 0x1aa));
	} else {
		wr32(c, at_x, 0);
	}
	push(c, c.edi);
	const uint32_t colour = rd32(c, at_colour);
	c.eax = low16(c.eax, colour);
	c.ebx = rd32(c, at_x) << 2;
	dotted(c, rd32(c, at_p), rd32(c, at_y2) - rd32(c, at_y1) + 1, c.ebx, colour, true);
	c.edi = pop(c);
	unlock(c, surface, true, self + 0x1e4);
	return done();
}

// hline8(x1, x2, y, colour), as Steam's (above), with the surface's methods
// inlined.
CIV3_THISCALL(dotted_hline8, 4) {
	constexpr uint32_t self = civ3::entries::dotted_hline8;
	const uint32_t entry = c.esp;
	push(c, c.ebp);
	c.ebp = c.esp;
	const uint32_t at_x1 = entry + 4, at_x2 = entry + 8, at_y = entry + 0xc, at_colour = entry + 0x10;
	push(c, c.ebx);
	push(c, c.esi);
	c.esi = c.ecx;
	push(c, c.edi);
	const uint32_t surface = c.esi;
	auto done = [&] {
		c.edi = pop(c);
		c.esi = pop(c);
		c.ebx = pop(c);
		c.ebp = pop(c);
		return c.eax;
	};
	auto clip = [&](bool in_eax, uint32_t ret) {
		return Clip(c, vcall(c, surface, jgl_surface::clip, in_eax, {}, self + ret));
	};
	if (!Surface(c, surface).jgl_surface()) {
		c.ecx = 0;
		return done();
	}
	Clip r = clip(true, 0x1b);
	c.edi = rd32(c, at_y);
	c.ecx = static_cast<uint32_t>(r.top().get());
	if (static_cast<int32_t>(c.edi) < static_cast<int32_t>(c.ecx)) return done();
	r = clip(false, 0x38);
	if (static_cast<int32_t>(c.edi) >= r.bottom().get()) return done();
	c.edi = rd32(c, at_x1);
	c.ebx = rd32(c, at_x2);
	if (c.edi == c.ebx) return done();
	if (static_cast<int32_t>(c.edi) > static_cast<int32_t>(c.ebx)) {
		std::swap(c.edi, c.ebx);
		wr32(c, at_x2, c.ebx);
		wr32(c, at_x1, c.edi);
	}
	r = clip(true, 0x70);
	if (static_cast<int32_t>(c.edi) >= r.right().get()) return done();
	r = clip(false, 0x8c);
	if (static_cast<int32_t>(c.ebx) < r.left().get()) return done();
	r = clip(true, 0xa7);
	if (static_cast<int32_t>(c.edi) < r.left().get()) {
		r = clip(false, 0xbe);
		c.edi = static_cast<uint32_t>(r.left().get());
		wr32(c, at_x1, c.edi);
	}
	r = clip(true, 0xd6);
	if (static_cast<int32_t>(c.ebx) >= r.right().get()) {
		r = clip(false, 0xee);
		c.eax = static_cast<uint32_t>(r.right().get()) - 1;
		wr32(c, at_x2, c.eax);
	}
	c.ecx = Surface(c, surface).jgl_surface();
	if (!c.ecx) return done();
	c.eax = rd32(c, at_y);
	c.edx = rd32(c, c.ecx);
	const uint32_t p = civ3::call_thiscall(c, rd32(c, c.edx + jgl_surface::pixel8), c.ecx, {c.edi, c.eax},
	                                       self + 0x10a);
	wr32(c, at_y, p);
	if (!p) return done();
	push(c, c.edi);
	const uint32_t colour = rd32(c, at_colour);
	c.eax = high8(c.eax, colour);
	dotted(c, p, rd32(c, at_x2) - rd32(c, at_x1) + 1, 2, colour, false);
	c.edi = pop(c);
	unlock(c, surface, false, self + 0x137);
	return done();
}

// vline8(x, y1, y2, colour), as hline8.
CIV3_THISCALL(dotted_vline8, 4) {
	constexpr uint32_t self = civ3::entries::dotted_vline8;
	const uint32_t entry = c.esp;
	push(c, c.ebp);
	c.ebp = c.esp;
	const uint32_t at_x = entry + 4, at_y1 = entry + 8, at_y2 = entry + 0xc, at_colour = entry + 0x10,
	               at_p = c.ebp - 4;
	push(c, c.ecx);
	push(c, c.ebx);
	push(c, c.esi);
	c.esi = c.ecx;
	push(c, c.edi);
	const uint32_t surface = c.esi;
	auto done = [&] {
		c.edi = pop(c);
		c.esi = pop(c);
		c.ebx = pop(c);
		c.esp = c.ebp;
		c.ebp = pop(c);
		return c.eax;
	};
	auto clip = [&](bool in_eax, uint32_t ret) {
		return Clip(c, vcall(c, surface, jgl_surface::clip, in_eax, {}, self + ret));
	};
	if (!Surface(c, surface).jgl_surface()) {
		c.ecx = 0;
		return done();
	}
	Clip r = clip(true, 0x1c);
	c.edi = rd32(c, at_x);
	c.ecx = static_cast<uint32_t>(r.left().get());
	if (static_cast<int32_t>(c.edi) < static_cast<int32_t>(c.ecx)) return done();
	r = clip(false, 0x38);
	if (static_cast<int32_t>(c.edi) >= r.right().get()) return done();
	c.edi = rd32(c, at_y1);
	c.ebx = rd32(c, at_y2);
	if (c.edi == c.ebx) return done();
	if (static_cast<int32_t>(c.edi) > static_cast<int32_t>(c.ebx)) {
		std::swap(c.edi, c.ebx);
		wr32(c, at_y2, c.ebx);
		wr32(c, at_y1, c.edi);
	}
	r = clip(true, 0x70);
	if (static_cast<int32_t>(c.edi) >= r.bottom().get()) return done();
	r = clip(false, 0x8c);
	if (static_cast<int32_t>(c.ebx) < r.top().get()) return done();
	r = clip(true, 0xa8);
	if (static_cast<int32_t>(c.edi) < r.top().get()) {
		r = clip(false, 0xc0);
		c.edi = static_cast<uint32_t>(r.top().get());
		wr32(c, at_y1, c.edi);
	}
	r = clip(true, 0xd9);
	if (static_cast<int32_t>(c.ebx) >= r.bottom().get()) {
		r = clip(false, 0xf1);
		c.eax = static_cast<uint32_t>(r.bottom().get()) - 1;
		wr32(c, at_y2, c.eax);
	}
	c.ecx = Surface(c, surface).jgl_surface();
	if (!c.ecx) return done();
	c.eax = rd32(c, at_x);
	c.edx = rd32(c, c.ecx);
	const uint32_t p = civ3::call_thiscall(c, rd32(c, c.edx + jgl_surface::pixel8), c.ecx, {c.eax, c.edi},
	                                       self + 0x10d);
	wr32(c, at_p, p);
	if (!p) return done();
	c.ecx = Surface(c, surface).jgl_surface();
	if (c.ecx) {
		c.edx = rd32(c, c.ecx);
		wr32(c, at_x, civ3::call_thiscall(c, rd32(c, c.edx + jgl_surface::pitch), c.ecx, {}, self + 0x123));
	} else {
		wr32(c, at_x, 0);
	}
	push(c, c.edi);
	const uint32_t colour = rd32(c, at_colour);
	c.eax = high8(c.eax, colour);
	c.ebx = rd32(c, at_x) << 1;
	dotted(c, rd32(c, at_p), rd32(c, at_y2) - rd32(c, at_y1) + 1, c.ebx, colour, false);
	c.edi = pop(c);
	unlock(c, surface, true, self + 0x159);
	return done();
}

#endif
