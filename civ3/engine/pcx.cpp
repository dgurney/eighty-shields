// The engine's PCX decoders: the front end
// that skips the files' optional prefix and picks a decoder, the decoders of
// 8-bit PCX files into the engine's 8-bit or 16-bit surfaces, and the
// dotted lines that the engine draws on those surfaces.
//
// They work on jgl's surfaces and palettes through their vtables, and call
// small methods of the engine's. The compiler inlined
// the small methods, strlen, memcpy and memset. The lines return nothing,
// but each path returns what the original leaves in eax: its last call's
// result or the value it compared last.

#include "civ3/guest/bytes.h"
#include "civ3/engine/native/pcx.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/source_literals.h"
#include "civ3/guest/engine_media.h"
#include "civ3/guest/frame.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(pcx_magic16, "monkey sweats on a tuesday");
CIV3_STRING(pcx_magic8, "monkey sweats on a tuesday");

} // namespace source_literals
} // namespace

#include "civ3/engine/pcx.h"

#include <cstring>
#include <utility>

namespace {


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
// and blue, as blue, green, red and 0.
void load_quads(rc::Cpu& c, uint32_t quads, uint32_t p, uint32_t first, uint32_t count) {
	for (uint32_t i = first; sgn(i) < sgn(first + count); ++i, p += 3) {
		const uint32_t q = quads + 4 * entry_index(i);
		civ3::Bytes(c, q + 2).at<uint8_t>(0).set(static_cast<uint8_t>(civ3::Bytes(c, p).at<uint8_t>(0).get()));
		civ3::Bytes(c, q + 1).at<uint8_t>(0).set(static_cast<uint8_t>(civ3::Bytes(c, p + 1).at<uint8_t>(0).get()));
		civ3::Bytes(c, q).at<uint8_t>(0).set(static_cast<uint8_t>(civ3::Bytes(c, p + 2).at<uint8_t>(0).get()));
		civ3::Bytes(c, q + 3).at<uint8_t>(0).set(static_cast<uint8_t>(0));
	}
}

// The dotted lines' loop: every other pixel of the n from `p` set, `step`
// bytes apart, n / 2 of them, which for n of 1 is none and wraps the count
// around, as the original's `dec ecx; jnz` (or `loop`) does: it then writes
// on until it faults.
void dotted(rc::Cpu& c, uint32_t p, uint32_t n, uint32_t step, uint32_t value, bool words) {
	uint32_t k = n >> 1;
	do {
		if (words) civ3::Bytes(c, p).at<uint16_t>(0).set(static_cast<uint16_t>(value));
		else civ3::Bytes(c, p).at<uint8_t>(0).set(static_cast<uint8_t>(value));
		p += step;
	} while (--k);
}

using civ3::call_method;
using civ3::Clip;
using civ3::method_at;
using civ3::PcxHeader;
using civ3::Surface;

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
	uint32_t b = civ3::Bytes(c, p++).at<uint8_t>(0).get(), count = 1;
	if ((b & PcxHeader::run) == PcxHeader::run) {
		count = b & PcxHeader::run_count;
		b = civ3::Bytes(c, p++).at<uint8_t>(0).get();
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

CIV3_HAND_WRITTEN(screen_depth);
CIV3_HAND_WRITTEN(surface_create);
CIV3_HAND_WRITTEN(palette_construct);
CIV3_HAND_WRITTEN(palette_destruct);
CIV3_HAND_WRITTEN(palette_assign);
CIV3_HAND_WRITTEN(palette_set_quads);
CIV3_HAND_WRITTEN(surface_set_palette);
CIV3_HAND_WRITTEN(fill16);
CIV3_HAND_WRITTEN(pcx_decode16);
CIV3_HAND_WRITTEN(pcx_decode8);


namespace {

// A register with its second byte or its low word replaced, as `mov ah,
// ...` or `mov ax, ...` leave it.
uint32_t high8(uint32_t r, uint32_t v) { return (r & ~0xFF00u) | (v & 0xFF) << 8; }
uint32_t low16(uint32_t r, uint32_t v) { return (r & ~0xFFFFu) | (v & 0xFFFF); }

// The data past the prefix and its NUL if it starts with it, as strncmp of
// the prefix's length finds.
uint32_t past_prefix(rc::Cpu& c, std::string_view magic, uint32_t data) {
	const auto* text = reinterpret_cast<const char*>(civ3::Bytes(c, data).contiguous_data());
	return std::strncmp(text, magic.data(), magic.size()) ? data : data + static_cast<uint32_t>(magic.size()) + 1;
}

// The header copied into the frame at `to` (`rep movsd`).
PcxHeader copy_header(rc::Cpu& c, uint32_t to, uint32_t data) {
	civ3::Bytes(c, to).copy(civ3::Bytes(c, data), PcxHeader::size);
	return PcxHeader(c, to);
}


} // namespace

// decode(data, size, palette, first, count): the PCX file in `data` decoded
// into the surface, which it makes of the image's size: into 16 bits when the
// surface has a delegate and the screen is not 8 bits deep, else into 8 bits
// (the decoders below). Returns 3 without data, 0x17 for a file not of 8 bits
// a pixel, or the decoder's result. strlen and memcpy are inlined. It gives
// its caller its ebx, ebp and esi back, but
// passes on the edi a decoder returns with (decode8's below).
uint32_t civ3::engine::pcx_decode(rc::Cpu& c, uint32_t surface, uint32_t data, uint32_t size, uint32_t palette, uint32_t first, uint32_t count) {
	if (!data) return 3;
	const uint32_t past = past_prefix(c, ::civ3::source_literals::pcx_magic.get(), data);
	size -= past - data;
	data = past;
	if (PcxHeader(c, data).bits_per_pixel() != 8) return 0x17;
	const bool sixteen =
		Surface(c, surface).delegated_surface(c) && civ3::call(c, civ3_screen_depth) != 8;
	const civ3::media_abi::PcxCaller own(c);
	const uint32_t r =
	    sixteen ? civ3::direct<civ3::engine::pcx_decode16>(c, surface, data, size, palette, first, count)
	            : civ3::direct<civ3::engine::pcx_decode8>(c, surface, data, size, palette, first, count);
	own.restore(c);
	return r;
}
CIV3_ADAPTER(pcx_decode, civ3::engine::pcx_decode);

// decode16(data, size, palette, first, count): the run-length coded pixels
// converted through the lookup table of a palette that the decoder
// constructs for itself, which has no jgl palette and so no table (null, as
// it gives it). `first` is added to each pixel before the lookup. The
// surface is made of the image's size with 16 bits; a line's bytes are
// written, the rest of the surface's line skipped. Returns 3 for a file
// that is not 8-bit PCX (or one before version 4 with a palette asked for),
// the surface's error, 7 if its pixels cannot be had, or 0. The palette
// given, if any, is assigned the local one. The surface's methods are
// inlined.
uint32_t civ3::engine::pcx_decode16(rc::Cpu& c, uint32_t surface, uint32_t data, uint32_t, uint32_t to, uint32_t first, uint32_t) {
	// The local palette and the header's copy, and the calls below them.
	constexpr uint32_t depth = 0xe4;
	const civ3::Frame frame(c);
	const uint32_t palette = frame.local<Palette>(depth).addr;
	const uint32_t header_at = frame.local<PcxHeader>(0x8c).addr;
	method_at(c, depth, civ3_palette_construct, palette);
	const uint32_t r = [&]() -> uint32_t {
		if (!data) return 3;
		// The original asks the surface's format (slot 0xe4) whether it is
		// RGB565 to pick the palette's table; it never is
		// (jgl/include/jgl/surface.h, SurfaceFormat), so the table is RGB555's.
		if (const auto graphics = civ3::drawing_surface(c, Surface(c, surface))) graphics.format_at(c, depth);
		const auto graphics_palette = civ3::drawing_palette(c, Palette(c, palette));
		const uint32_t table = graphics_palette ? graphics_palette.lut555_at(c, depth) : 0;
		data = past_prefix(c, ::source_literals::pcx_magic16.get(), data);
		const PcxHeader h = copy_header(c, header_at, data);
		if (!readable(h, to)) return 3;
		const uint32_t height = height_of(h);
		if (const uint32_t error = civ3::direct_at<civ3::engine::surface_create>(c, depth,
			civ3::Surface(c, surface), width_of(h), height, 16))
			return error;
		if (!of_256_colours(h)) return 3;
		const uint32_t line = line_of(h);
		const auto graphics = civ3::drawing_surface(c, Surface(c, surface));
		if (!graphics) return 7;
		const uint32_t dst = graphics.bits16_at(c, depth);
		if (!dst) return 7;
		decode_runs(
		    c, data + PcxHeader::size, dst, line, line * height, first, 2,
		    [&](uint32_t at, uint32_t b, uint32_t n) {
			    civ3::call_at(c, depth, civ3_fill16, {at, civ3::Bytes(c, table + 2 * b).at<uint16_t>(0).get(), n});
		    },
		    [&] {
			    const auto current = civ3::drawing_surface(c, Surface(c, surface));
			    return current ? current.pitch_at(c, depth) : 0;
		    });
		if (const auto current = civ3::drawing_surface(c, Surface(c, surface))) current.unlock_at(c, depth, 1);
		if (to) method_at(c, depth, civ3_palette_assign, to, {palette});
		return 0;
	}();
	method_at(c, depth, civ3_palette_destruct, palette);
	return r;
}
CIV3_ADAPTER(pcx_decode16, civ3::engine::pcx_decode16);

// decode8(data, size, palette, first, count): as decode16, into a surface of
// 8 bits, each pixel plus `first`. The file's 256 colours (its last 0x300
// bytes) are loaded as entries `first` to `first` + `count` (those past 255
// wrap around, negative ones are written before the table) into RGBQUADs
// after a BITMAPINFOHEADER, which with a palette are loaded into it, which
// the surface then takes. The surface's methods and memset are inlined.
uint32_t civ3::engine::pcx_decode8(rc::Cpu& c, uint32_t surface, uint32_t data, uint32_t size, uint32_t palette, uint32_t first, uint32_t count) {
	// The original saves ebx, ebp, esi and edi where palette entries -49 to
	// -52 write over them, and returns with what is there; entry -46 writes
	// over its copy of `this`, which it reads back. The calls are below them.
	constexpr uint32_t depth = 0x4d0;
	const civ3::Frame frame(c);
	const civ3::media_abi::PcxPaletteSpill saved(c);
	const civ3::Local<uint32_t> receiver = frame.local<uint32_t>(0x4b8);
	receiver.set(surface);
	const uint32_t header_at = frame.local<PcxHeader>(0x4a8).addr;
	const uint32_t info = frame.local<uint8_t[0x428]>(0x428).addr;
	const uint32_t quads = frame.local<uint32_t[256]>(0x400).addr;
	const uint32_t r = [&]() -> uint32_t {
		if (!data) return 3;
		const uint32_t past = past_prefix(c, ::source_literals::pcx_magic8.get(), data);
		size -= past - data;
		data = past;
		const PcxHeader h = copy_header(c, header_at, data);
		if (!readable(h, palette)) return 3;
		const uint32_t height = height_of(h);
		if (const uint32_t error = civ3::direct_at<civ3::engine::surface_create>(c, depth,
			civ3::Surface(c, surface), width_of(h), height, 8))
			return error;
		if (!of_256_colours(h)) return 3;
		const uint32_t line = line_of(h);
		const auto graphics = civ3::drawing_surface(c, Surface(c, surface));
		if (!graphics) return 7;
		const uint32_t dst = graphics.bits8_at(c, depth);
		if (!dst) return 7;
		decode_runs(
		    c, data + PcxHeader::size, dst, line, line * height, first, 1,
		    [&](uint32_t at, uint32_t b, uint32_t n) { civ3::Bytes(c, at).fill(static_cast<int>(b), n); },
		    [&] {
			    const auto current = civ3::drawing_surface(c, Surface(c, surface));
			    return current ? current.pitch_at(c, depth) : 0;
		    });
		if (const auto current = civ3::drawing_surface(c, Surface(c, surface))) current.unlock_at(c, depth, 1);
		load_quads(c, quads, data + size - PcxHeader::palette_bytes, first, count);
		if (!palette) return 0;
		method_at(c, depth, civ3_palette_set_quads, palette, {info, first, count});
		method_at(c, depth, civ3_surface_set_palette, receiver.get(), {palette});
		return 0;
	}();
	saved.restore(c);
	return r;
}
CIV3_ADAPTER(pcx_decode8, civ3::engine::pcx_decode8);

namespace {

// The lines: the line between `a` and `b` at `across` along `axis` of the
// clip RECT, in 16 bits (`words`) or 8. A 16-bit line takes a palette index,
// which the default palette converts through the lookup table of the
// surface's format (none for another format, which draws nothing), or a
// pixel with bit 31 set; an 8-bit line the palette
// index in the colour's low byte. The surface's and the palette's methods
// are inlined: they call jgl's surface, or have 0 without one.
uint32_t dotted_line(rc::Cpu& c, Surface surface, uint32_t across, uint32_t a, uint32_t b, uint32_t colour, const Axis& axis,
                     bool words) {
	const bool down = &axis == &vertical;
	if (!surface.jgl_surface()) return civ3::media_abi::last_result(c);
	auto graphics = [&] { return civ3::drawing_surface(c, surface); };
	auto clip = [&] {
		const auto current = graphics();
		return current ? current.clip(c) : Clip(c, 0);
	};
	Clip r = clip();
	if (sgn(across) < axis.lo(r)) return r.addr;
	r = clip();
	if (sgn(across) >= axis.hi(r)) return r.addr;
	// The 8-bit lines compare the ends in other registers.
	if (a == b) return words ? a : r.addr;
	if (words) {
		if (sgn(colour) >= 0) {
			if (const civ3::Palette palette = *civ3::default_palette_ptr(c)) {
				// The surface's format (slot 0xe4) is RGB555, never RGB565 or
				// another, whose tables the original also picks from
				// (jgl/include/jgl/surface.h, SurfaceFormat).
				if (const auto current = graphics()) current.format(c);
				const auto colors = civ3::drawing_palette(c, palette);
				const uint32_t table = colors ? colors.lut555(c) : 0;
				colour = civ3::Bytes(c, table + 2 * (colour & 0xFF)).at<uint16_t>(0).get();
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
	// From here on, what the original leaves in eax.
	r = clip();
	uint32_t eax = r.addr;
	if (sgn(b) >= axis.to(r)) eax = b = static_cast<uint32_t>(axis.to(clip())) - 1;
	const auto j = graphics();
	if (!j) return eax;
	const uint32_t x = down ? across : a, y = down ? a : across;
	eax = words ? j.pixel16(c, x, y) : j.pixel8(c, x, y);
	const uint32_t p = eax;
	if (!p) return 0;
	uint32_t step = words ? 4 : 2;
	if (down) {
		const auto current = graphics();
		const uint32_t pitch = current ? current.pitch(c) : 0;
		if (surface.jgl_surface()) eax = pitch;
		step = pitch << (words ? 2 : 1);
	}
	dotted(c, p, b - a + 1, step, colour, words);
	eax = words ? low16(eax, colour) : high8(eax, colour);
	if (const auto current = graphics()) return current.unlock(c, 1);
	return eax;
}

} // namespace

// The dotted lines: every other pixel of the line between a and b (either
// way round) from its lower end, half its pixels rounded down, drawn in the
// colour and clipped to the jgl surface's clip RECT. A line whose clipped
// ends are the same pixel wraps its count around and writes on until it
// faults, as the original does.
//
// hline16(x1, x2, y, colour), vline16(x, y1, y2, colour), hline8(x1, x2, y,
// colour) and vline8(x, y1, y2, colour).
uint32_t civ3::engine::dotted_hline16(rc::Cpu& c, civ3::Surface surface, uint32_t left, uint32_t right, uint32_t y, uint32_t colour) { return dotted_line(c, surface, y, left, right, colour, horizontal, true); }
CIV3_ADAPTER(dotted_hline16, civ3::engine::dotted_hline16);
uint32_t civ3::engine::dotted_vline16(rc::Cpu& c, civ3::Surface surface, uint32_t x, uint32_t top, uint32_t bottom, uint32_t colour) { return dotted_line(c, surface, x, top, bottom, colour, vertical, true); }
CIV3_ADAPTER(dotted_vline16, civ3::engine::dotted_vline16);
uint32_t civ3::engine::dotted_hline8(rc::Cpu& c, civ3::Surface surface, uint32_t left, uint32_t right, uint32_t y, uint32_t colour) { return dotted_line(c, surface, y, left, right, colour, horizontal, false); }
CIV3_ADAPTER(dotted_hline8, civ3::engine::dotted_hline8);
uint32_t civ3::engine::dotted_vline8(rc::Cpu& c, civ3::Surface surface, uint32_t x, uint32_t top, uint32_t bottom, uint32_t colour) { return dotted_line(c, surface, x, top, bottom, colour, vertical, false); }
CIV3_ADAPTER(dotted_vline8, civ3::engine::dotted_vline8);

