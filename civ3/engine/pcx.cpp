// The engine's PCX decoders (docs/re/engine.md, "PCX images"): the front end
// that skips the files' optional prefix and picks a decoder, the decoders of
// 8-bit PCX files into the engine's 8-bit or 16-bit surfaces, and the
// dotted lines that the engine draws on those surfaces.
//
// They work on jgl's surfaces and palettes through their vtables, and call
// small methods of the engine's that stay recompiled, whose code runs on the
// same stack. Of the originals' frames they leave only what later code reads
// (tools/recomp/data/kept.json), and they call at the originals' depths with
// the registers that their callees save there as the originals hold them.
// Steam's are compiled without optimisation, each in a frame of its own
// whose ebp its callees save; GOG's compiler kept their variables in
// registers and inlined the small methods, strlen, memcpy and memset. The
// lines return nothing, but each path returns what the original leaves in
// eax: its last call's result or the value it compared last.

#include "civ3/engine/pcx.h"
#include "civ3/override.h"

#include <cstring>
#include <utility>

namespace {

uint8_t rd8(const rc::Cpu& c, uint32_t a) { return rc::rd8(c.mem, a); }
uint16_t rd16(const rc::Cpu& c, uint32_t a) { return rc::rd16(c.mem, a); }
uint32_t rd32(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
void wr8(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr8(c.mem, a, static_cast<uint8_t>(v)); }
void wr16(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr16(c.mem, a, static_cast<uint16_t>(v)); }

int32_t sgn(uint32_t v) { return static_cast<int32_t>(v); }

// The palette's index of entry i of the palette that the 8-bit decoder
// loads, i % 256 as MSVC computes it: negative for a negative i.
uint32_t entry_index(uint32_t i) {
	uint32_t k = i & 0x800000FFu;
	if (sgn(k) < 0) k = ((k - 1) | 0xFFFFFF00u) + 1;
	return k;
}

// The colours the 8-bit decoder loads into its RGBQUADs at `quads`: entries
// `first` to `first` + `count` from the file's 0x300 bytes at `p`, red, green
// and blue, as blue, green, red and 0. Returns the last byte read, which
// GOG's leaves in bl.
uint32_t load_quads(rc::Cpu& c, uint32_t quads, uint32_t p, uint32_t first, uint32_t count, uint32_t last) {
	for (uint32_t i = first; sgn(i) < sgn(first + count); ++i, p += 3) {
		const uint32_t q = quads + 4 * entry_index(i);
		wr8(c, q + 2, rd8(c, p));
		wr8(c, q + 1, rd8(c, p + 1));
		wr8(c, q, last = rd8(c, p + 2));
		wr8(c, q + 3, 0);
	}
	return last;
}

// The dotted lines' loop: every other pixel of the n from `p` set, `step`
// bytes apart, n / 2 of them, which for n of 1 is none and wraps the count
// around, as the original's `dec ecx; jnz` (or `loop`) does: it then writes
// on until it faults.
void dotted(rc::Cpu& c, uint32_t p, uint32_t n, uint32_t step, uint32_t value, bool words) {
	uint32_t k = n >> 1;
	do {
		if (words) wr16(c, p, value);
		else wr8(c, p, value);
		p += step;
	} while (--k);
}

using civ3::method_at;
using civ3::virtual_at;
using civ3::Clip;
using civ3::PcxHeader;
using civ3::PixelFormat;
using civ3::Surface;
namespace jgl_surface = civ3::jgl_surface;
namespace jgl_palette = civ3::jgl_palette;

// The header's checks, which both decoders make alike: a file of 8-bit RLE
// PCX, and of version 4 or later (which has the palette) if a palette is
// asked for; then 256 colours, planes << bits, so that bits is not 0 in the
// line's division.
bool readable(const PcxHeader& h, uint32_t palette) {
	const uint32_t manufacturer = h.manufacturer(), encoding = h.encoding(), version = h.version();
	return manufacturer == PcxHeader::zsoft && encoding == PcxHeader::rle &&
	       (version >= PcxHeader::palette_version || !palette);
}
bool of_256_colours(const PcxHeader& h) {
	const uint32_t planes = h.planes(), bits = h.bits_per_pixel();
	return planes * (1u << (bits & 31)) == 0x100;
}
// The image's size, and the bytes of its line: the planes times the bytes a
// plane's line has, times the pixels a byte holds.
uint32_t width_of(const PcxHeader& h) {
	const uint32_t lo = h.xmin(), hi = h.xmax();
	return hi - lo + 1;
}
uint32_t height_of(const PcxHeader& h) {
	const uint32_t lo = h.ymin(), hi = h.ymax();
	return hi - lo + 1;
}
uint32_t line_of(const PcxHeader& h) {
	const uint32_t planes = h.planes(), bytes = h.bytes_per_line(), bits = h.bits_per_pixel();
	return planes * bytes * (8 / bits);
}

// The next run of the run-length coded pixels at `p`, which it moves past:
// its byte and its count.
struct Run {
	uint32_t byte, count;
};
Run next_run(const rc::Cpu& c, uint32_t& p) {
	uint32_t b = rd8(c, p++), count = 1;
	if ((b & PcxHeader::run) == PcxHeader::run) {
		count = b & PcxHeader::run_count;
		b = rd8(c, p++);
	}
	return {b, count};
}

// The decoders' loop over the run-length coded pixels from `p`: each run of a
// byte plus `first` given to `put` (where, the byte and its count) at the
// next pixel, `bytes` a pixel, and at the line's end the rest of the
// surface's line skipped, through `pitch`. A run's pixels past the line's
// end, in the padding or the next line (which writes over them), are not
// counted: they are added back to the pixels left. Returns where the next
// pixel goes.
template <class Put, class Pitch>
uint32_t decode_runs(rc::Cpu& c, uint32_t p, uint32_t dst, uint32_t line, uint32_t left, uint32_t first, uint32_t bytes,
                     Put put, Pitch pitch) {
	uint32_t x = 0;
	while (left) {
		const auto [b, count] = next_run(c, p);
		put(dst, (b + first) & 0xFF, count);
		dst += bytes * count;
		x += count;
		left -= count;
		if (sgn(x) < sgn(line)) continue;
		dst += bytes * (pitch() - x);
		left += x - line;
		x = 0;
	}
	return dst;
}

// The sides of the clip RECT that a line is clipped by: across it, `lo` and
// `hi`; along it, `from` and `to`.
using Side = int32_t (*)(const Clip&);
struct Axis {
	Side lo, hi, from, to;
};
constexpr Side left = [](const Clip& r) { return r.left().get(); };
constexpr Side top = [](const Clip& r) { return r.top().get(); };
constexpr Side right = [](const Clip& r) { return r.right().get(); };
constexpr Side bottom = [](const Clip& r) { return r.bottom().get(); };
constexpr Axis horizontal{top, bottom, left, right};
constexpr Axis vertical{left, right, top, bottom};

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

// Steam's functions start with `push ebp; mov ebp, esp`, and their callees,
// compiled alike, save that ebp (civ3::frame_pointer). Their locals and the
// ebx, esi and edi they save below them put their calls `locals` + 0x10
// bytes below the entry esp, or 0xc more with an exception registration.

// The prefix the decoders skip: if the data starts with it, the data and
// its size past it and its NUL. The original asks strlen for its length each
// time it uses it.
void skip_prefix(rc::Cpu& c, uint32_t depth, uint32_t magic, uint32_t& data, uint32_t& size) {
	const uint32_t n = civ3::call_at(c, depth, civ3_strlen, {magic});
	if (civ3::call_at(c, depth, civ3_strncmp, {data, magic, n})) return;
	data += civ3::call_at(c, depth, civ3_strlen, {magic}) + 1;
	size -= civ3::call_at(c, depth, civ3_strlen, {magic}) + 1;
}

// The header copied into the frame at `to`, where memcpy writes it.
PcxHeader copy_header(rc::Cpu& c, uint32_t depth, uint32_t to, uint32_t data) {
	civ3::call_at(c, depth, civ3_memcpy, {to, data, PcxHeader::size});
	return PcxHeader(c, to);
}

} // namespace

// decode(data, size, palette, first, count): the PCX file in `data` decoded
// into the surface, which it makes of the image's size: into 16 bits when the
// surface has a delegate and the screen is not 8 bits deep, else into 8 bits
// (the decoders below). Returns 3 without data, 0x17 for a file not of 8 bits
// a pixel, or the decoder's result.
CIV3_THISCALL(pcx_decode, 5) {
	constexpr uint32_t self = civ3::entries::pcx_decode;
	constexpr uint32_t depth = 0xdc;
	const uint32_t surface = c.ecx, palette = A(2), first = A(3), count = A(4);
	uint32_t data = A(0), size = A(1);
	if (!data) return 3;
	const civ3::Holding ebp = civ3::frame_pointer(c);
	// The decoder may return with other ebx, esi and edi (decode8 below);
	// the original gives its caller's back from its own frame.
	const civ3::Holding ebx(c, &rc::Cpu::ebx, c.ebx), esi(c, &rc::Cpu::esi, c.esi), edi(c, &rc::Cpu::edi, c.edi);
	skip_prefix(c, depth, civ3::globals::pcx_magic, data, size);
	if (copy_header(c, depth, c.esp - 0x88, data).bits_per_pixel() != 8) return 0x17;
	const bool sixteen = virtual_at(c, depth, surface, Surface::delegate) &&
	                     civ3::call_at(c, depth, civ3_screen_depth) != 8;
	// Later code reads the return address of the decoder's call.
	const std::initializer_list<uint32_t> args = {data, size, palette, first, count};
	if (sixteen) return method_at(c, depth, civ3_pcx_decode16, surface, args, self + 0xff);
	return method_at(c, depth, civ3_pcx_decode8, surface, args, self + 0xe1);
}

// decode16(data, size, palette, first, count): the run-length coded pixels
// converted through the lookup table of a palette that the decoder
// constructs for itself, which has no jgl palette and so no table (null, as
// it gives it). `first` is added to each pixel before the lookup. The
// surface is made of the image's size with 16 bits; a line's bytes are
// written, the rest of the surface's line skipped. Returns 3 for a file
// that is not 8-bit PCX (or one before version 4 with a palette asked for),
// the surface's error, 7 if its pixels cannot be had, or 0. The palette
// given, if any, is assigned the local one.
CIV3_THISCALL(pcx_decode16, 5) {
	constexpr uint32_t depth = 0x18c;
	const uint32_t surface = c.ecx, to = A(2), first = A(3);
	uint32_t data = A(0), size = A(1);
	const civ3::Holding ebp = civ3::frame_pointer(c);
	const civ3::Registration registration(c, c.esp - 0x10, civ3::entries::pcx_decode16_unwind);
	// The callees save esi, the caller's until the original sets it to the
	// header's bits a pixel, the palette's destructor among them.
	const civ3::Holding esi(c, &rc::Cpu::esi, c.esi);
	// The local palette and the header's copy, whose addresses the original
	// passes on.
	const uint32_t palette = c.esp - 0x118, header_at = c.esp - 0x94;
	method_at(c, depth, civ3_palette_construct, palette);
	const uint32_t r = [&]() -> uint32_t {
		if (!data) return 3;
		const PixelFormat format(c, method_at(c, depth, civ3_surface_format, surface));
		const uint32_t table =
		    method_at(c, depth, format.rgb565() ? civ3_palette_lut565 : civ3_palette_lut555, palette);
		skip_prefix(c, depth, civ3::globals::pcx_magic16, data, size);
		const PcxHeader h = copy_header(c, depth, header_at, data);
		if (!readable(h, to)) return 3;
		const uint32_t height = height_of(h);
		if (const uint32_t error = method_at(c, depth, civ3_surface_create, surface, {width_of(h), height, 16}))
			return error;
		if (!of_256_colours(h)) return 3;
		c.esi = h.bits_per_pixel();
		const uint32_t line = line_of(h);
		const uint32_t dst = method_at(c, depth, civ3_surface_lock16, surface);
		if (!dst) return 7;
		decode_runs(
		    c, data + PcxHeader::size, dst, line, line * height, first, 2,
		    [&](uint32_t at, uint32_t b, uint32_t count) {
			    civ3::call_at(c, depth, civ3_fill16, {at, rd16(c, table + 2 * b), count});
		    },
		    [&] { return method_at(c, depth, civ3_surface_pitch, surface); });
		method_at(c, depth, civ3_surface_unlock, surface, {1});
		if (to) method_at(c, depth, civ3_palette_assign, to, {palette});
		return 0;
	}();
	method_at(c, depth, civ3_palette_destruct, palette);
	return r;
}

// decode8(data, size, palette, first, count): as decode16, into a surface of
// 8 bits, each pixel plus `first`. The file's 256 colours (its last 0x300
// bytes) are loaded as entries `first` to `first` + `count` (those past 255
// wrap around, negative ones are written before the table) into RGBQUADs
// after a BITMAPINFOHEADER, which with a palette are loaded into it, which
// the surface then takes.
CIV3_THISCALL(pcx_decode8, 5) {
	constexpr uint32_t depth = 0x530;
	const uint32_t surface = c.ecx, palette = A(2), first = A(3), count = A(4);
	uint32_t data = A(0), size = A(1);
	const civ3::Holding ebp = civ3::frame_pointer(c);
	// The original restores ebx, esi and edi from where it saved them, which
	// palette entries -27 to -29 write over: it returns with what they write.
	constexpr int32_t saved = -0x528;
	civ3::leave(c, saved, c.ebx);
	civ3::leave(c, saved - 4, c.esi);
	civ3::leave(c, saved - 8, c.edi);
	// The BITMAPINFO of the colours, which the original passes on, and the
	// header's copy.
	const uint32_t info = c.esp - 0x4e4, quads = c.esp - 0x4bc, header_at = c.esp - 0x88;
	const uint32_t r = [&]() -> uint32_t {
		if (!data) return 3;
		skip_prefix(c, depth, civ3::globals::pcx_magic8, data, size);
		const PcxHeader h = copy_header(c, depth, header_at, data);
		if (!readable(h, palette)) return 3;
		const uint32_t width = width_of(h), height = height_of(h);
		if (const uint32_t error = method_at(c, depth, civ3_surface_create, surface, {width, height, 8}))
			return error;
		if (!of_256_colours(h)) return 3;
		// It sets esi to the header's bits a pixel, which its callees save.
		c.esi = h.bits_per_pixel();
		const uint32_t line = line_of(h);
		const uint32_t dst = method_at(c, depth, civ3_surface_lock8, surface);
		if (!dst) return 7;
		decode_runs(
		    c, data + PcxHeader::size, dst, line, line * height, first, 1,
		    [&](uint32_t at, uint32_t b, uint32_t n) { civ3::call_at(c, depth, civ3_memset, {at, b, n}); },
		    [&] { return method_at(c, depth, civ3_surface_pitch, surface); });
		method_at(c, depth, civ3_surface_unlock, surface, {1});
		load_quads(c, quads, data + size - PcxHeader::palette_bytes, first, count, 0);
		if (!palette) return 0;
		// The palette's load reads entries past 255 from the locals after the
		// table: the last entry's index and the entry after it, the surface's
		// creation's result, the height and the width.
		if (sgn(first) < sgn(first + count)) {
			civ3::leave(c, -0xbc, entry_index(first + count - 1));
			civ3::leave(c, -0xb8, first + count);
		} else {
			civ3::leave(c, -0xb8, first);
		}
		civ3::leave(c, -0xb4, 0);
		civ3::leave(c, -0xb0, height);
		civ3::leave(c, -0xac, width);
		method_at(c, depth, civ3_palette_set_quads, palette, {info, first, count});
		method_at(c, depth, civ3_surface_set_palette, surface, {palette});
		return 0;
	}();
	c.ebx = rd32(c, c.esp + saved);
	c.esi = rd32(c, c.esp + saved - 4);
	c.edi = rd32(c, c.esp + saved - 8);
	return r;
}

namespace {

// Steam's lines, of `locals` bytes of locals: the line between `a` and `b`
// at `across` along `axis` of the clip RECT, in 16 bits (`words`) or 8, its
// first pixel's address from `pixel`. A 16-bit line takes a palette index,
// which the default palette converts through the lookup table of the
// surface's format (none for another format, which draws nothing), or a
// pixel with bit 31 set (docs/re/jgl.md, 2.4); an 8-bit line the palette
// index in the colour's low byte. The original asks the surface for its clip
// RECT before each of its reads of it.
uint32_t steam_line(rc::Cpu& c, uint32_t locals, uint32_t across, uint32_t a, uint32_t b, uint32_t colour,
                    const Axis& axis, bool words, rc::HostFn pixel) {
	const uint32_t surface = c.ecx, depth = locals + 0x10;
	const civ3::Holding ebp = civ3::frame_pointer(c);
	if (!Surface(c, surface).jgl_surface()) return surface;
	auto clip = [&] { return Clip(c, method_at(c, depth, civ3_surface_clip, surface)); };
	Clip r = clip();
	if (sgn(across) < axis.lo(r)) return r.addr;
	r = clip();
	if (sgn(across) >= axis.hi(r)) return r.addr;
	if (a == b) return a;
	if (words) {
		if (!(colour & 0x80000000u)) {
			if (const uint32_t palette = civ3::call_at(c, depth, civ3_default_palette_get)) {
				const PixelFormat format(c, method_at(c, depth, civ3_surface_format, surface));
				const uint32_t rgb565 = format.rgb565();
				if (rgb565 > 1) return format.addr;
				const uint32_t table =
				    method_at(c, depth, rgb565 ? civ3_palette_lut565 : civ3_palette_lut555, palette);
				colour = rd16(c, table + 2 * (colour & 0xFF));
			}
		}
		colour &= 0xFFFF;
	}
	if (sgn(a) > sgn(b)) std::swap(a, b);
	r = clip();
	if (sgn(a) >= axis.to(r)) return r.addr;
	r = clip();
	if (sgn(b) < axis.from(r)) return r.addr;
	r = clip();
	if (sgn(a) < axis.from(r)) a = static_cast<uint32_t>(axis.from(clip()));
	r = clip();
	if (sgn(b) >= axis.to(r)) b = static_cast<uint32_t>(axis.to(clip())) - 1;
	const bool down = &axis == &vertical;
	const uint32_t p = method_at(c, depth, pixel, surface, {down ? across : a, down ? a : across});
	if (!p) return 0;
	// Every other pixel; a vertical line steps by its pitch's, which the
	// original leaves in ebx, where the unlock saves it.
	const uint32_t step = (down ? method_at(c, depth, civ3_surface_pitch, surface) : 1) << (words ? 2 : 1);
	const civ3::Holding ebx(c, &rc::Cpu::ebx, down ? step : c.ebx);
	dotted(c, p, b - a + 1, step, colour, words);
	return method_at(c, depth, civ3_surface_unlock, surface, {1});
}

} // namespace

// The dotted lines: every other pixel of the line between a and b (either
// way round) from its lower end, half its pixels rounded down, drawn in the
// colour and clipped to the jgl surface's clip RECT. A line whose clipped
// ends are the same pixel wraps its count around and writes on until it
// faults, as the original does.
//
// hline16(x1, x2, y, colour) and vline16(x, y1, y2, colour).
CIV3_THISCALL(dotted_hline16, 4) {
	return steam_line(c, 0x50, A(2), A(0), A(1), A(3), horizontal, true, civ3_surface_pixel16);
}
CIV3_THISCALL(dotted_vline16, 4) {
	return steam_line(c, 0x54, A(0), A(1), A(2), A(3), vertical, true, civ3_surface_pixel16);
}

// hline8(x1, x2, y, colour) and vline8(x, y1, y2, colour).
CIV3_THISCALL(dotted_hline8, 4) {
	return steam_line(c, 0x48, A(2), A(0), A(1), A(3), horizontal, false, civ3_surface_pixel8);
}
CIV3_THISCALL(dotted_vline8, 4) {
	return steam_line(c, 0x4c, A(0), A(1), A(2), A(3), vertical, false, civ3_surface_pixel8);
}

#else

namespace {

// A register with its low byte, its second byte or its low word replaced,
// as `mov bl, ...`, `mov ah, ...` or `mov ax, ...` leave it.
uint32_t low8(uint32_t r, uint32_t v) { return (r & ~0xFFu) | (v & 0xFF); }
uint32_t high8(uint32_t r, uint32_t v) { return (r & ~0xFF00u) | (v & 0xFF) << 8; }
uint32_t low16(uint32_t r, uint32_t v) { return (r & ~0xFFFFu) | (v & 0xFFFF); }

// The prefix's length, as `repne scasb` counts it, which leaves edi past its
// NUL.
uint32_t prefix_length(const rc::Cpu& c, uint32_t magic) {
	return static_cast<uint32_t>(std::strlen(civ3::ptr(c, magic)));
}

// Whether the data starts with the prefix, strncmp of its length called at
// `depth` with the registers that strncmp saves: the original holds the data
// in `data_in`, and edi is past the prefix's NUL.
bool prefixed(rc::Cpu& c, uint32_t depth, uint32_t magic, uint32_t data, uint32_t rc::Cpu::*data_in) {
	const uint32_t n = prefix_length(c, magic);
	c.*data_in = data;
	c.edi = magic + n + 1;
	return civ3::call_at(c, depth, civ3_strncmp, {data, magic, n}) == 0;
}

// The header copied into the frame at `to` (`rep movsd`), where later code
// reads it.
PcxHeader copy_header(rc::Cpu& c, uint32_t to, uint32_t data) {
	std::memcpy(civ3::ptr(c, to), civ3::ptr(c, data), PcxHeader::size);
	return PcxHeader(c, to);
}

// GOG's inlined methods of the engine's that call a jgl object at +4 of
// `holder`: without one, 0.
uint32_t jgl_at(rc::Cpu& c, uint32_t depth, uint32_t holder, uint32_t slot, std::initializer_list<uint32_t> args = {}) {
	const uint32_t jgl = rd32(c, holder + 4);
	return jgl ? virtual_at(c, depth, jgl, slot, args) : 0;
}

} // namespace

// decode(data, size, palette, first, count), as Steam's (above), with strlen
// and memcpy inlined.
CIV3_THISCALL(pcx_decode, 5) {
	const uint32_t surface = c.ecx, magic = civ3::globals::pcx_magic, palette = A(2), first = A(3), count = A(4);
	uint32_t data = A(0), size = A(1);
	if (!data) return 3;
	// It holds the data in ebx, which strncmp saves, then the size in ebp and
	// the surface in esi, which screen_depth's callee and the decoders save,
	// and gives its caller's back from its frame. Its locals and those three
	// are above the prefix's test.
	const civ3::Holding ebx(c, &rc::Cpu::ebx, data), ebp(c, &rc::Cpu::ebp, c.ebp), esi(c, &rc::Cpu::esi, c.esi);
	uint32_t bits;
	{
		// It saves edi only for the test and the header's copy, so it passes
		// on the edi a decoder returns with (decode8's below).
		const civ3::Holding edi(c, &rc::Cpu::edi, c.edi);
		if (prefixed(c, 0x94, magic, data, &rc::Cpu::ebx)) {
			const uint32_t n = prefix_length(c, magic) + 1;
			data += n;
			size -= n;
		}
		bits = copy_header(c, c.esp - PcxHeader::size, data).bits_per_pixel();
	}
	if (bits != 8) return 0x17;
	c.ebx = data;
	c.ebp = size;
	c.esi = surface;
	const bool sixteen =
	    virtual_at(c, 0x90, surface, Surface::delegate) && civ3::call_at(c, 0x90, civ3_screen_depth) != 8;
	return method_at(c, 0x90, sixteen ? civ3_pcx_decode16 : civ3_pcx_decode8, surface,
	                 {data, size, palette, first, count});
}

// decode16(data, size, palette, first, count), as Steam's (above), with the
// surface's methods inlined. The local palette's table is null without its
// jgl palette.
CIV3_THISCALL(pcx_decode16, 5) {
	constexpr uint32_t depth = 0x10c;
	const uint32_t surface = c.ecx, magic = civ3::globals::pcx_magic16, to = A(2), first = A(3);
	uint32_t data = A(0);
	const civ3::Registration registration(c, c.esp - 0xc, civ3::entries::pcx_decode16_unwind);
	// It holds the surface in ebp, and its callees save the four registers,
	// which it sets as it goes, the palette's destructor among them.
	const civ3::Holding ebp(c, &rc::Cpu::ebp, surface), ebx(c, &rc::Cpu::ebx, c.ebx), esi(c, &rc::Cpu::esi, c.esi),
		edi(c, &rc::Cpu::edi, c.edi);
	// The local palette and the header's copy.
	const uint32_t palette = c.esp - 0xe4, header_at = c.esp - 0x8c;
	method_at(c, depth, civ3_palette_construct, palette);
	const uint32_t r = [&]() -> uint32_t {
		// The data in ebx and 0 in esi.
		c.ebx = data;
		c.esi = 0;
		if (!data) return 3;
		const bool rgb565 = PixelFormat(c, jgl_at(c, depth, surface, jgl_surface::format)).rgb565() != 0;
		const uint32_t table = jgl_at(c, depth, palette, rgb565 ? jgl_palette::lut565 : jgl_palette::lut555);
		if (prefixed(c, depth, magic, data, &rc::Cpu::ebx)) data += prefix_length(c, magic) + 1;
		const PcxHeader h = copy_header(c, header_at, data);
		// Then the pixels in ebx, and esi and edi past the header's copy.
		c.ebx = c.esi = data + PcxHeader::size;
		c.edi = header_at + PcxHeader::size;
		if (!readable(h, to)) return 3;
		// And the height in ebx, then the error in esi.
		const uint32_t height = height_of(h);
		c.ebx = height;
		c.esi = method_at(c, depth, civ3_surface_create, surface, {width_of(h), height, 16});
		if (c.esi) return c.esi;
		c.esi = h.planes();
		if (!of_256_colours(h)) return 3;
		// The line's pixels in edi, those left in esi and the line's written
		// in ebx; and the pixels, then where the next go, in ebp.
		const uint32_t line = line_of(h);
		uint32_t left = line * height, x = 0;
		c.edi = line;
		c.esi = left;
		c.ebx = 0;
		const uint32_t jgl = Surface(c, surface).jgl_surface();
		if (!jgl) return 7;
		uint32_t dst = c.ebp = virtual_at(c, depth, jgl, jgl_surface::bits16);
		if (!dst) return 7;
		// The runs, as decode_runs's, with the run's count in esi.
		uint32_t p = data + PcxHeader::size;
		while (left) {
			const auto [b, n] = next_run(c, p);
			c.esi = n;
			civ3::call_at(c, depth, civ3_fill16, {dst, rd16(c, table + 2 * ((b + first) & 0xFF)), n});
			x += n;
			left -= n;
			dst += 2 * n;
			c.ebx = x;
			c.ebp = dst;
			if (sgn(x) < sgn(line)) continue;
			dst += 2 * (jgl_at(c, depth, surface, jgl_surface::pitch) - x);
			left += x - line;
			x = 0;
			c.ebx = 0;
			c.ebp = dst;
		}
		jgl_at(c, depth, surface, jgl_surface::unlock, {1});
		if (to) method_at(c, depth, civ3_palette_assign, to, {palette});
		return 0;
	}();
	method_at(c, depth, civ3_palette_destruct, palette);
	return r;
}

// decode8(data, size, palette, first, count), as Steam's (above), with the
// surface's methods and memset inlined.
CIV3_THISCALL(pcx_decode8, 5) {
	constexpr uint32_t depth = 0x4d0;
	const uint32_t surface = c.ecx, magic = civ3::globals::pcx_magic8, palette = A(2), first = A(3), count = A(4);
	uint32_t data = A(0), size = A(1);
	// The original saves ebx, ebp, esi and edi where palette entries -49 to
	// -52 write over them, and returns with what is there; entry -46 writes
	// over its copy of `this`, which it reads back. Later code reads the
	// pixels left and where the next go, the header's copy and the colours.
	constexpr int32_t saved = -0x4c4, at_this = -0x4b8, at_left = -0x4c0, at_dst = -0x4b0;
	civ3::leave(c, saved, c.ebx);
	civ3::leave(c, saved - 4, c.ebp);
	civ3::leave(c, saved - 8, c.esi);
	civ3::leave(c, saved - 12, c.edi);
	civ3::leave(c, at_this, surface);
	const uint32_t header_at = c.esp - 0x4a8, info = c.esp - 0x428, quads = c.esp - 0x400;
	const uint32_t r = [&]() -> uint32_t {
		if (!data) return 3;
		// It holds the surface in ebx and the data in ebp, which strncmp saves.
		c.ebx = surface;
		if (prefixed(c, depth, magic, data, &rc::Cpu::ebp)) {
			const uint32_t n = prefix_length(c, magic) + 1;
			data += n;
			size -= n;
		}
		const PcxHeader h = copy_header(c, header_at, data);
		if (!readable(h, palette)) return 3;
		const uint32_t height = height_of(h);
		// surface_create's callees save the pixels in ebp, the height in esi
		// and edi past the header's copy.
		c.ebp = data + PcxHeader::size;
		c.esi = height;
		c.edi = header_at + PcxHeader::size;
		if (const uint32_t error = method_at(c, depth, civ3_surface_create, surface, {width_of(h), height, 8}))
			return error;
		if (!of_256_colours(h)) return 3;
		const uint32_t line = line_of(h);
		uint32_t left = line * height;
		civ3::leave(c, at_left, left);
		const uint32_t jgl = Surface(c, surface).jgl_surface();
		if (!jgl) return 7;
		// The surface's methods save the line's pixels in ebp and the pixels
		// left in edi, then in the loop ebx, edi and esi as it leaves them.
		c.ebp = line;
		c.edi = left;
		uint32_t dst = virtual_at(c, depth, jgl, jgl_surface::bits8);
		civ3::leave(c, at_dst, dst);
		if (!dst) return 7;
		c.ebx = dst;
		// The runs, as decode_runs's (and memset's), with where the next pixel
		// goes in ebx, the pixels of the line in edi, less the line's once it
		// ends, and the run's count in esi.
		uint32_t p = data + PcxHeader::size, x = 0;
		while (left) {
			const auto [b, n] = next_run(c, p);
			std::memset(civ3::ptr(c, dst), static_cast<int>((b + first) & 0xFF), n);
			dst += n;
			x += n;
			left -= n;
			c.ebx = dst;
			c.edi = x;
			c.esi = n;
			if (sgn(x) < sgn(line)) continue;
			dst += jgl_at(c, depth, surface, jgl_surface::pitch) - x;
			c.ebx = dst;
			c.edi = x - line;
			left += x - line;
			x = 0;
		}
		civ3::leave(c, at_dst, dst);
		civ3::leave(c, at_left, 0);
		jgl_at(c, depth, surface, jgl_surface::unlock, {1});
		// The palette's load saves the four registers: where the next pixel
		// goes with the last colour byte in bl, the palette, and the entries'
		// end and first.
		c.ebp = first;
		c.edi = first + count;
		c.ebx = low8(dst, load_quads(c, quads, data + size - PcxHeader::palette_bytes, first, count, dst));
		if (!palette) return 0;
		c.esi = palette;
		method_at(c, depth, civ3_palette_set_quads, palette, {info, first, count});
		method_at(c, depth, civ3_surface_set_palette, rd32(c, c.esp + at_this), {palette});
		return 0;
	}();
	c.ebx = rd32(c, c.esp + saved);
	c.ebp = rd32(c, c.esp + saved - 4);
	c.esi = rd32(c, c.esp + saved - 8);
	c.edi = rd32(c, c.esp + saved - 12);
	return r;
}

namespace {

// The registers that GOG's lines keep their variables in, which their
// callees save (jgl's pixel method among them): the surface; where the line
// is across the clip RECT, then its colour (16 bits) or its lower end (8
// bits); and the default palette (16 bits) or the upper end before it is
// clipped (8 bits), then the vertical lines' step.
struct LineRegisters {
	uint32_t rc::Cpu::*surface, rc::Cpu::*value, rc::Cpu::*other;
};
constexpr LineRegisters hline16_registers{&rc::Cpu::ebx, &rc::Cpu::esi, &rc::Cpu::edi};
constexpr LineRegisters line_registers{&rc::Cpu::esi, &rc::Cpu::edi, &rc::Cpu::ebx};

// GOG's lines, as Steam's (above), with the surface's and the palette's
// methods inlined: they call jgl's surface, or have 0 without one, and the
// vertical ones push `this` besides the registers they save. Their frame
// pointer is in ebp too.
uint32_t gog_line(rc::Cpu& c, uint32_t across, uint32_t a, uint32_t b, uint32_t colour, const Axis& axis, bool words,
                  const LineRegisters& regs) {
	const uint32_t surface = c.ecx;
	const bool down = &axis == &vertical;
	const uint32_t depth = down ? 0x14 : 0x10;
	const civ3::Holding ebp = civ3::frame_pointer(c), held_surface(c, regs.surface, surface),
		value(c, regs.value, c.*regs.value), other(c, regs.other, c.*regs.other);
	if (!Surface(c, surface).jgl_surface()) return c.eax;
	auto jgl = [&](uint32_t slot, std::initializer_list<uint32_t> args = {}) {
		return jgl_at(c, depth, surface, slot, args);
	};
	auto clip = [&] { return Clip(c, jgl(jgl_surface::clip)); };
	Clip r = clip();
	c.*regs.value = across;
	if (sgn(across) < axis.lo(r)) return r.addr;
	r = clip();
	if (sgn(across) >= axis.hi(r)) return r.addr;
	if (!words) {
		c.*regs.value = a;
		c.*regs.other = b;
	}
	// The 8-bit lines compare the ends in other registers.
	if (a == b) return words ? a : r.addr;
	if (words) {
		c.*regs.value = colour;
		if (sgn(colour) >= 0) {
			const uint32_t palette = rd32(c, civ3::globals::default_palette);
			c.*regs.other = palette;
			if (palette) {
				const uint32_t rgb565 = PixelFormat(c, jgl(jgl_surface::format)).rgb565();
				if (rgb565 > 1) return rgb565 - 1;
				const uint32_t table = jgl_at(c, depth, palette, rgb565 ? jgl_palette::lut565 : jgl_palette::lut555);
				colour = rd16(c, table + 2 * (colour & 0xFF));
			}
		}
		colour &= 0xFFFF;
		c.*regs.value = colour;
	}
	if (sgn(a) > sgn(b)) {
		std::swap(a, b);
		if (!words) {
			c.*regs.value = a;
			c.*regs.other = b;
		}
	}
	r = clip();
	if (sgn(a) >= axis.to(r)) return r.addr;
	r = clip();
	if (sgn(b) < axis.from(r)) return r.addr;
	r = clip();
	if (sgn(a) < axis.from(r)) {
		a = static_cast<uint32_t>(axis.from(clip()));
		if (!words) c.*regs.value = a;
	}
	// From here on, what the original leaves in eax.
	r = clip();
	uint32_t eax = r.addr;
	if (sgn(b) >= axis.to(r)) eax = b = static_cast<uint32_t>(axis.to(clip())) - 1;
	const uint32_t j = Surface(c, surface).jgl_surface();
	if (!j) return eax;
	eax = virtual_at(c, depth, j, words ? jgl_surface::pixel16 : jgl_surface::pixel8,
	                 {down ? across : a, down ? a : across});
	const uint32_t p = eax;
	if (!p) return 0;
	uint32_t step = words ? 4 : 2;
	if (down) {
		const uint32_t pitch = jgl(jgl_surface::pitch);
		if (Surface(c, surface).jgl_surface()) eax = pitch;
		step = pitch << (words ? 2 : 1);
		c.*regs.other = step;
	}
	dotted(c, p, b - a + 1, step, colour, words);
	eax = words ? low16(eax, colour) : high8(eax, colour);
	return Surface(c, surface).jgl_surface() ? jgl(jgl_surface::unlock, {1}) : eax;
}

} // namespace

// hline16(x1, x2, y, colour), vline16(x, y1, y2, colour), hline8(x1, x2, y,
// colour) and vline8(x, y1, y2, colour), as Steam's (above).
CIV3_THISCALL(dotted_hline16, 4) {
	return gog_line(c, A(2), A(0), A(1), A(3), horizontal, true, hline16_registers);
}
CIV3_THISCALL(dotted_vline16, 4) { return gog_line(c, A(0), A(1), A(2), A(3), vertical, true, line_registers); }
CIV3_THISCALL(dotted_hline8, 4) { return gog_line(c, A(2), A(0), A(1), A(3), horizontal, false, line_registers); }
CIV3_THISCALL(dotted_vline8, 4) { return gog_line(c, A(0), A(1), A(2), A(3), vertical, false, line_registers); }

#endif
