// The engine's PCX decoders: the front end
// that skips the files' optional prefix and picks a decoder, the decoders of
// 8-bit PCX files into the engine's 8-bit or 16-bit surfaces, and the
// dotted lines that the engine draws on those surfaces.
//
// They work on jgl's surfaces and palettes through their vtables, and call
// small methods of the engine's. The compiler inlined
// the small methods, strlen, memcpy and memset.

#include "civ3/guest/bytes.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/drawing_helpers.h"
#include "civ3/engine/native/engine_statics.h"
#include "civ3/engine/native/pcx.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/source_literals.h"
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

using civ3::gaddr;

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
void load_quads(rc::Cpu& c, gaddr<uint32_t> quads, gaddr<const uint8_t> p, uint32_t first, uint32_t count) {
	for (uint32_t i = first; sgn(i) < sgn(first + count); ++i, p += 3) {
		const gaddr<uint8_t> q = quads.as<uint8_t>() + static_cast<int32_t>(4 * entry_index(i));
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
void dotted(rc::Cpu& c, gaddr<uint8_t> p, uint32_t n, uint32_t step, uint32_t value, bool words) {
	uint32_t k = n >> 1;
	do {
		if (words) civ3::Bytes(c, p).at<uint16_t>(0).set(static_cast<uint16_t>(value));
		else civ3::Bytes(c, p).at<uint8_t>(0).set(static_cast<uint8_t>(value));
		p += static_cast<int32_t>(step);
	} while (--k);
}

using civ3::Clip;
using civ3::PcxHeader;
using civ3::Surface;

// The header's checks, which both decoders make alike: a file of 8-bit RLE
// PCX, and of version 4 or later (which has the palette) if a palette is
// asked for; then 256 colours, planes << bits, so that bits is not 0 in the
// line's division.
bool readable(const PcxHeader& h, civ3::Palette palette) {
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
Run next_run(const rc::Cpu& c, gaddr<const uint8_t>& p) {
	uint32_t b = civ3::Bytes(c, p).at<uint8_t>(0).get(), count = 1;
	p += 1;
	if ((b & PcxHeader::run) == PcxHeader::run) {
		count = b & PcxHeader::run_count;
		b = civ3::Bytes(c, p).at<uint8_t>(0).get();
		p += 1;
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
gaddr<uint8_t> decode_runs(rc::Cpu& c, gaddr<const uint8_t> p, gaddr<uint8_t> dst, uint32_t line, uint32_t left, uint32_t first,
                           uint32_t bytes, Put put, Pitch pitch) {
	uint32_t x = 0;
	while (left) {
		const auto [b, count] = next_run(c, p);
		put(dst, (b + first) & 0xFF, count);
		dst += static_cast<int32_t>(bytes * count);
		x += count;
		left -= count;
		if (sgn(x) < sgn(line)) continue;
		dst += static_cast<int32_t>(bytes * (pitch() - x));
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


namespace {

// The data past the prefix and its NUL if it starts with it, as strncmp of
// the prefix's length finds.
PcxHeader past_prefix(rc::Cpu& c, std::string_view magic, PcxHeader data) {
	const auto* text = reinterpret_cast<const char*>(civ3::bytes_of(data).contiguous_data());
	if (std::strncmp(text, magic.data(), magic.size())) return data;
	return PcxHeader(c, (civ3::bytes_of(data) + static_cast<uint32_t>(magic.size()) + 1).ptr<PcxHeader>());
}
// The file's bytes `at` bytes past the start of `data`.
gaddr<const uint8_t> bytes_past(PcxHeader data, uint32_t at) { return (civ3::bytes_of(data) + at).ptr<const uint8_t>(); }

// The header copied into the frame at `to` (`rep movsd`).
PcxHeader copy_header(rc::Cpu&, PcxHeader to, PcxHeader data) {
	civ3::bytes_of(to).copy(civ3::bytes_of(data), PcxHeader::size);
	return to;
}


} // namespace

// decode(data, size, palette, first, count): the PCX file in `data` decoded
// into the surface, which it makes of the image's size: into 16 bits when the
// surface is part of a window and the screen is not 8 bits deep, else into
// 8 bits. Returns 3 without data, 0x17 for a file not of 8 bits a pixel, or
// the decoder's result. At its only caller (0x005fca32),
// 0x005fca37 uses the decoder result and 0x005fca8f restores EDI from
// the caller's own frame.
uint32_t civ3::engine::pcx_decode(rc::Cpu& c, Surface surface, PcxHeader data, uint32_t size, civ3::Palette palette, uint32_t first, uint32_t count) {
	if (!data) return 3;
	const PcxHeader past = past_prefix(c, ::civ3::source_literals::pcx_magic.get(), data);
	size -= civ3::bytes_of(past) - civ3::bytes_of(data);
	data = past;
	if (data.bits_per_pixel() != 8) return 0x17;
	const bool sixteen =
		surface.delegate_window(c) && civ3::direct<civ3::engine::screen_depth>(c) != 8;
	return sixteen ? civ3::direct<civ3::engine::pcx_decode16>(c, surface, data, size, palette, first, count)
	               : civ3::direct<civ3::engine::pcx_decode8>(c, surface, data, size, palette, first, count);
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
uint32_t civ3::engine::pcx_decode16(rc::Cpu& c, Surface surface, PcxHeader data, uint32_t, civ3::Palette to, uint32_t first, uint32_t) {
	// The local palette and the header's copy, and the calls below them.
	constexpr uint32_t depth = 0xe4;
	const civ3::Frame frame(c);
	const civ3::Palette palette = frame.local<Palette>(depth);
	const civ3::PcxHeader header_at = frame.local<PcxHeader>(0x8c);
	civ3::direct_at<civ3::engine::palette_construct>(c, depth, palette);
	const uint32_t r = [&]() -> uint32_t {
		if (!data) return 3;
		// The original asks the surface's format (slot 0xe4) whether it is
		// RGB565 to pick the palette's table; it never is
		// (jgl/include/jgl/surface.h, SurfaceFormat), so the table is RGB555's.
		if (const auto graphics = civ3::drawing_surface(c, surface)) graphics.format_at(c, depth);
		const auto graphics_palette = civ3::drawing_palette(c, palette);
		const gaddr<const uint16_t> table = graphics_palette ? graphics_palette.lut555_at(c, depth) : nullptr;
		data = past_prefix(c, ::source_literals::pcx_magic16.get(), data);
		const PcxHeader h = copy_header(c, header_at, data);
		if (!readable(h, to)) return 3;
		const uint32_t height = height_of(h);
		if (const uint32_t error = civ3::direct_at<civ3::engine::surface_create>(c, depth,
			surface, width_of(h), height, 16))
			return error;
		if (!of_256_colours(h)) return 3;
		const uint32_t line = line_of(h);
		const auto graphics = civ3::drawing_surface(c, surface);
		if (!graphics) return 7;
		const gaddr<uint16_t> dst = graphics.bits16_at(c, depth);
		if (!dst) return 7;
		decode_runs(
		    c, bytes_past(data, PcxHeader::size), dst.as<uint8_t>(), line, line * height, first, 2,
		    [&](gaddr<uint8_t> at, uint32_t b, uint32_t n) {
			    const uint16_t word = civ3::Bytes(c, table.as<const uint8_t>() + static_cast<int32_t>(2 * b)).at<uint16_t>(0);
			    civ3::direct_at<civ3::engine::fill16>(c, depth, at, word, n);
		    },
		    [&] {
			    const auto current = civ3::drawing_surface(c, surface);
			    return current ? current.pitch_at(c, depth) : 0;
		    });
		if (const auto current = civ3::drawing_surface(c, surface)) current.unlock_at(c, depth, 1);
		if (to) civ3::direct_at<civ3::engine::palette_assign>(c, depth, to, palette);
		return 0;
	}();
	civ3::direct_at<civ3::engine::palette_destruct>(c, depth, palette);
	return r;
}
CIV3_ADAPTER(pcx_decode16, civ3::engine::pcx_decode16);

// decode8(data, size, palette, first, count): as decode16, into a surface of
// 8 bits, each pixel plus `first`. The file's 256 colours (its last 0x300
// bytes) are loaded as entries `first` to `first` + `count` (those past 255
// wrap around, negative ones are written before the table) into RGBQUADs
// after a BITMAPINFOHEADER, which with a palette are loaded into it, which
// the surface then takes. The surface's methods and memset are inlined.
uint32_t civ3::engine::pcx_decode8(rc::Cpu& c, Surface surface, PcxHeader data, uint32_t size, civ3::Palette palette, uint32_t first, uint32_t count) {
	// 0x0062fd1d writes negative indices into this frame. When it writes
	// entry -46, 0x0062fd70 reads that value as the surface receiver.
	// Entries -49 to -52 also overlap saved registers. The palette reader
	// (0x005fc0b0) reads those entries after the decoder has written them.
	// 0x00600326 restores ESI, EBP and EBX before returning to pcx_read,
	// which restores its own EDI at 0x005fca8f.
	constexpr uint32_t depth = 0x4d0;
	const civ3::Frame frame(c);
	const civ3::Ptr<Surface> receiver = frame.local<gaddr<Surface>>(0x4b8);
	receiver.set(surface);
	const civ3::PcxHeader header_at = frame.local<PcxHeader>(0x4a8);
	const civ3::BitmapInfo info = BitmapInfo(c, frame.local<uint8_t[0x428]>(0x428).ptr().as<BitmapInfo>());
	const gaddr<uint32_t> quads = frame.local<uint32_t[256]>(0x400).ptr();
	if (!data) return 3;
	const PcxHeader past = past_prefix(c, ::source_literals::pcx_magic8.get(), data);
	size -= civ3::bytes_of(past) - civ3::bytes_of(data);
	data = past;
	const PcxHeader h = copy_header(c, header_at, data);
	if (!readable(h, palette)) return 3;
	const uint32_t height = height_of(h);
	if (const uint32_t error = civ3::direct_at<civ3::engine::surface_create>(c, depth,
		surface, width_of(h), height, 8))
		return error;
	if (!of_256_colours(h)) return 3;
	const uint32_t line = line_of(h);
	const auto graphics = civ3::drawing_surface(c, surface);
	if (!graphics) return 7;
	const gaddr<uint8_t> dst = graphics.bits8_at(c, depth);
	if (!dst) return 7;
	decode_runs(
	    c, bytes_past(data, PcxHeader::size), dst, line, line * height, first, 1,
	    [&](gaddr<uint8_t> at, uint32_t b, uint32_t n) { civ3::Bytes(c, at).fill(static_cast<int>(b), n); },
	    [&] {
		    const auto current = civ3::drawing_surface(c, surface);
		    return current ? current.pitch_at(c, depth) : 0;
	    });
	if (const auto current = civ3::drawing_surface(c, surface)) current.unlock_at(c, depth, 1);
	load_quads(c, quads, bytes_past(data, size - PcxHeader::palette_bytes), first, count);
	if (!palette) return 0;
	civ3::direct_at<civ3::engine::palette_set_quads>(c, depth, palette, info,
		first, count);
	civ3::direct_at<civ3::engine::surface_set_palette>(c, depth, *receiver,
		palette);
	return 0;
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
void dotted_line(rc::Cpu& c, Surface surface, uint32_t across, uint32_t a, uint32_t b, uint32_t colour, const Axis& axis,
                     bool words) {
	const bool down = &axis == &vertical;
	if (!surface.jgl_surface()) return;
	auto graphics = [&] { return civ3::drawing_surface(c, surface); };
	auto clip = [&] {
		const auto current = graphics();
		return current ? current.clip(c) : Clip::none(c);
	};
	Clip r = clip();
	if (sgn(across) < axis.lo(r)) return;
	r = clip();
	if (sgn(across) >= axis.hi(r)) return;
	if (a == b) return;
	if (words) {
		if (sgn(colour) >= 0) {
			if (const civ3::Palette palette = *civ3::default_palette_ptr(c)) {
				// The surface's format (slot 0xe4) is RGB555, never RGB565 or
				// another, whose tables the original also picks from
				// (jgl/include/jgl/surface.h, SurfaceFormat).
				if (const auto current = graphics()) current.format(c);
				const auto colors = civ3::drawing_palette(c, palette);
				const gaddr<const uint16_t> table = colors ? colors.lut555(c) : nullptr;
				colour = civ3::Bytes(c, table.as<const uint8_t>() + static_cast<int32_t>(2 * (colour & 0xFF))).at<uint16_t>(0).get();
			}
		}
		colour &= 0xFFFF;
	}
	if (sgn(a) > sgn(b)) std::swap(a, b);
	r = clip();
	if (sgn(a) >= axis.to(r)) return;
	r = clip();
	if (sgn(b) < axis.from(r)) return;
	r = clip();
	if (sgn(a) < axis.from(r)) a = static_cast<uint32_t>(axis.from(clip()));
	r = clip();
	if (sgn(b) >= axis.to(r)) b = static_cast<uint32_t>(axis.to(clip())) - 1;
	const auto j = graphics();
	if (!j) return;
	const uint32_t x = down ? across : a, y = down ? a : across;
	const gaddr<uint8_t> p = words ? j.pixel16(c, x, y).as<uint8_t>() : j.pixel8(c, x, y);
	if (!p) return;
	uint32_t step = words ? 4 : 2;
	if (down) {
		const auto current = graphics();
		const uint32_t pitch = current ? current.pitch(c) : 0;
		step = pitch << (words ? 2 : 1);
	}
	dotted(c, p, b - a + 1, step, colour, words);
	if (const auto current = graphics()) current.unlock(c, 1);
}

} // namespace

// The dispatchers at 0x00600160 and 0x006001c0 return from these calls
// without testing EAX. The frame drawer at 0x00600aa0 uses the calls for
// their pixels. The lines draw every other pixel from the lower end,
// rounded down and clipped to the jgl surface's clip RECT. A line whose clipped
// ends are the same pixel wraps its count around and writes on until it
// faults, as the original does.
//
// hline16(x1, x2, y, colour), vline16(x, y1, y2, colour), hline8(x1, x2, y,
// colour) and vline8(x, y1, y2, colour).
void civ3::engine::dotted_hline16(rc::Cpu& c, civ3::Surface surface, uint32_t left, uint32_t right, uint32_t y, uint32_t colour) {
	dotted_line(c, surface, y, left, right, colour, horizontal, true);
}
CIV3_ADAPTER(dotted_hline16, civ3::engine::dotted_hline16);
void civ3::engine::dotted_vline16(rc::Cpu& c, civ3::Surface surface, uint32_t x, uint32_t top, uint32_t bottom, uint32_t colour) {
	dotted_line(c, surface, x, top, bottom, colour, vertical, true);
}
CIV3_ADAPTER(dotted_vline16, civ3::engine::dotted_vline16);
void civ3::engine::dotted_hline8(rc::Cpu& c, civ3::Surface surface, uint32_t left, uint32_t right, uint32_t y, uint32_t colour) {
	dotted_line(c, surface, y, left, right, colour, horizontal, false);
}
CIV3_ADAPTER(dotted_hline8, civ3::engine::dotted_hline8);
void civ3::engine::dotted_vline8(rc::Cpu& c, civ3::Surface surface, uint32_t x, uint32_t top, uint32_t bottom, uint32_t colour) {
	dotted_line(c, surface, x, top, bottom, colour, vertical, false);
}
CIV3_ADAPTER(dotted_vline8, civ3::engine::dotted_vline8);

