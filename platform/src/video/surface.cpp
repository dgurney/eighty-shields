// Surfaces (platform/surface.h): the game's 8- and 16-bit pictures, the copies
// between them, and their presentation in the game's window, which draws into
// the virtual display's screen buffer (host/display.h). Text is in text.cpp.

#include "surface_internal.h"

#include "handles.h"

#include "platform/clock.h"
#include "platform/host/autotest.h"
#include "platform/host/config.h"
#include "platform/host/display.h"
#include "platform/host/game_window.h"
#include "platform/log.h"

#if defined(__x86_64__) && !defined(_WIN32)
#include <immintrin.h>
#endif

#include <algorithm>
#include <chrono>
#include <cstring>
#include <new>
#include <thread>
#include <utility>
#include <vector>

namespace platform::surface {

namespace {

namespace display = platform::host::display;
namespace autotest = platform::host::autotest;
using platform::host::config;

// The numbers count from where the original's handles did, so that a number
// in a log reads as one.
video::Handles<Surface> g_surfaces{0x04010000};

// Pixel x of a row of the surface, in 0x00RRGGBB.
uint32_t pixel(const Surface& s, const uint8_t* row, int32_t x) {
	if (s.bpp == 8) return s.colors[row[x]];
	return rgb555_to_rgb(static_cast<uint16_t>(row[2 * x] | (row[2 * x + 1] << 8)));
}

} // namespace

Surface* find(Handle surface) { return g_surfaces.find(surface); }

uint32_t read_pixel(const Surface& s, int32_t x, int32_t y) { return pixel(s, s.row(y), x); }

uint8_t nearest_index(const Surface& s, uint32_t rgb) {
	int best = 0;
	uint32_t best_d = UINT32_MAX;
	for (int i = 0; i < 256; ++i) {
		const uint32_t c = s.colors[i];
		const int dr = static_cast<int>((c >> 16) & 255) - static_cast<int>((rgb >> 16) & 255);
		const int dg = static_cast<int>((c >> 8) & 255) - static_cast<int>((rgb >> 8) & 255);
		const int db = static_cast<int>(c & 255) - static_cast<int>(rgb & 255);
		const uint32_t d = static_cast<uint32_t>(dr * dr + dg * dg + db * db);
		if (d < best_d) {
			best_d = d;
			best = i;
		}
	}
	return static_cast<uint8_t>(best);
}

void write_pixel(const Surface& s, int32_t x, int32_t y, uint32_t rgb) {
	uint8_t* row = s.row(y);
	if (s.bpp == 8) {
		row[x] = nearest_index(s, rgb);
		return;
	}
	const uint16_t p = rgb_to_rgb555(rgb);
	row[2 * x] = static_cast<uint8_t>(p);
	row[2 * x + 1] = static_cast<uint8_t>(p >> 8);
}

namespace {

// A row of rgb555 pixels to the screen's format. The game's window blits are
// most of what the platform costs a played session: without AVX2 the plain loop,
// as -O2 doesn't vectorise it.
void rgb555_row_plain(const uint8_t* in, uint32_t* out, int32_t n) {
	for (int32_t x = 0; x < n; ++x)
		out[x] = rgb555_to_rgb(static_cast<uint16_t>(in[2 * x] | (in[2 * x + 1] << 8)));
}
#if defined(__x86_64__) && !defined(_WIN32)
[[gnu::target("avx2")]] void rgb555_row_avx2(const uint8_t* in, uint32_t* out, int32_t n) {
	const __m256i five = _mm256_set1_epi32(31);
	int32_t x = 0;
	for (; x + 8 <= n; x += 8) {
		const __m256i p = _mm256_cvtepu16_epi32(_mm_loadu_si128(reinterpret_cast<const __m128i*>(in + 2 * x)));
		const __m256i r = _mm256_and_si256(_mm256_srli_epi32(p, 10), five);
		const __m256i g = _mm256_and_si256(_mm256_srli_epi32(p, 5), five);
		const __m256i b = _mm256_and_si256(p, five);
		// Each channel widens to eight bits with its top bits repeated below.
		const __m256i r8 = _mm256_or_si256(_mm256_slli_epi32(r, 3), _mm256_srli_epi32(r, 2));
		const __m256i g8 = _mm256_or_si256(_mm256_slli_epi32(g, 3), _mm256_srli_epi32(g, 2));
		const __m256i b8 = _mm256_or_si256(_mm256_slli_epi32(b, 3), _mm256_srli_epi32(b, 2));
		const __m256i rgb = _mm256_or_si256(_mm256_or_si256(_mm256_slli_epi32(r8, 16), _mm256_slli_epi32(g8, 8)), b8);
		_mm256_storeu_si256(reinterpret_cast<__m256i*>(out + x), rgb);
	}
	rgb555_row_plain(in + 2 * x, out + x, n - x);
}
[[gnu::target("avx512f,avx512bw,avx512vl,avx2")]] void rgb555_row_avx512(const uint8_t* in, uint32_t* out, int32_t n) {
	const __m512i five = _mm512_set1_epi32(31);
	int32_t x = 0;
	for (; x + 16 <= n; x += 16) {
		const __m512i p = _mm512_cvtepu16_epi32(_mm256_loadu_si256(reinterpret_cast<const __m256i*>(in + 2 * x)));
		const __m512i r = _mm512_and_si512(_mm512_srli_epi32(p, 10), five);
		const __m512i g = _mm512_and_si512(_mm512_srli_epi32(p, 5), five);
		const __m512i b = _mm512_and_si512(p, five);
		const __m512i r8 = _mm512_or_si512(_mm512_slli_epi32(r, 3), _mm512_srli_epi32(r, 2));
		const __m512i g8 = _mm512_or_si512(_mm512_slli_epi32(g, 3), _mm512_srli_epi32(g, 2));
		const __m512i b8 = _mm512_or_si512(_mm512_slli_epi32(b, 3), _mm512_srli_epi32(b, 2));
		const __m512i rgb = _mm512_or_si512(_mm512_or_si512(_mm512_slli_epi32(r8, 16), _mm512_slli_epi32(g8, 8)), b8);
		_mm512_storeu_si512(out + x, rgb);
	}
	rgb555_row_avx2(in + 2 * x, out + x, n - x);
}
const auto rgb555_row = __builtin_cpu_supports("avx512bw") && __builtin_cpu_supports("avx512vl") ? rgb555_row_avx512
                        : __builtin_cpu_supports("avx2")                                         ? rgb555_row_avx2
                                                                                                 : rgb555_row_plain;
#else
const auto rgb555_row = rgb555_row_plain;
#endif

// While no window shows the screen (headless playback), a present's 16-bit
// rows wait in their own format and are converted only when something reads
// the screen, as most frames are drawn over before anything does. A row holds
// one waiting span; a present beside or over it widens it, and one apart from
// it converts it first. Anything else that writes the screen reads it first
// (display::screen), so what waits is always newer than the screen beneath.
struct Waiting {
	struct Span {
		int32_t lo = 0, hi = 0;
	};
	uint32_t width = 0;
	std::vector<uint8_t> pixels; // width 16-bit pixels a row
	std::vector<Span> rows;
	bool any = false;
} g_waiting;

void convert_row(size_t y) {
	Waiting::Span& span = g_waiting.rows[y];
	if (span.lo == span.hi) return;
	rgb555_row(g_waiting.pixels.data() + (y * g_waiting.width + span.lo) * 2,
	           display::screen_without_waiting() + y * display::screen_pitch() + span.lo, span.hi - span.lo);
	span = {};
}

// Row y's pixels from x to x + n, in rgb555, presented to the screen.
void present_row(int32_t y, int32_t x, const uint8_t* in, int32_t n) {
	if (display::shows_screen()) {
		rgb555_row(in, display::screen_without_waiting() + static_cast<size_t>(y) * display::screen_pitch() + x, n);
		return;
	}
	if (g_waiting.rows.empty()) {
		const display::Mode mode = display::current_mode();
		g_waiting.width = mode.width;
		g_waiting.pixels.resize(static_cast<size_t>(mode.width) * mode.height * 2);
		g_waiting.rows.resize(mode.height);
	}
	Waiting::Span& span = g_waiting.rows[y];
	if (span.lo != span.hi && (x > span.hi || x + n < span.lo)) convert_row(y);
	std::memcpy(g_waiting.pixels.data() + (static_cast<size_t>(y) * g_waiting.width + x) * 2, in, static_cast<size_t>(n) * 2);
	span = span.lo == span.hi ? Waiting::Span{x, x + n} : Waiting::Span{std::min(span.lo, x), std::max(span.hi, x + n)};
	g_waiting.any = true;
}

// A copy's two rects with each axis whose extents are both negative put in
// order, as GDI copies them; blit takes them so. Only opposite signs mirror,
// which the game never asks for. The tutorial's pointer at the city screen's
// citizens restores a box from beside the popup's middle to their middle,
// right to left where they are left of it (0x005b1cd9).
void order(Rect& d, Rect& s) {
	if (d.width() < 0 && s.width() < 0) {
		std::swap(d.left, d.right);
		std::swap(s.left, s.right);
	}
	if (d.height() < 0 && s.height() < 0) {
		std::swap(d.top, d.bottom);
		std::swap(s.top, s.bottom);
	}
}

// Copies (possibly stretching) `srect` of `src` to `drect` of `dst`, clipped
// to the destination's clip.
void copy(const Surface& dst, Rect drect, const Surface& src, Rect srect) {
	const int32_t dw = drect.width(), dh = drect.height();
	const int32_t sw = srect.width(), sh = srect.height();
	if (dw < 0 || dh < 0 || sw < 0 || sh < 0)
		platform::fatal("blit with mirroring extents (%dx%d from %dx%d) not implemented", dw, dh, sw, sh);
	const Rect clipped = drect.intersect(dst.clip);
	if (clipped.empty()) return;

	// A copy between overlapping parts of one surface copies as if through a
	// temporary copy, as Windows' did; the exe's screen shake copies a
	// surface onto itself.
	const bool same = &src == &dst;
	std::vector<uint8_t> rows;
	const int32_t copy_top = std::max(srect.top, 0);
	if (same) {
		for (int32_t y = copy_top; y < std::min(srect.bottom, src.height); ++y)
			rows.insert(rows.end(), src.row(y), src.row(y) + src.stride);
	}
	auto src_row = [&](int32_t sy) {
		return same ? rows.data() + static_cast<size_t>(sy - copy_top) * src.stride : src.row(sy);
	};

	if (sw == dw && sh == dh) {
		const int32_t off = srect.left - drect.left;
		const int32_t x0 = std::max(clipped.left, -off), x1 = std::min(clipped.right, src.width - off);
		for (int32_t y = clipped.top; y < clipped.bottom && x0 < x1; ++y) {
			const int32_t sy = srect.top + (y - drect.top);
			if (sy < 0 || sy >= src.height) continue;
			const uint8_t* srow = src_row(sy);
			if (dst.bpp == src.bpp) {
				const uint32_t bytes = dst.bpp / 8;
				std::memcpy(dst.row(y) + x0 * bytes, srow + (x0 + off) * bytes, static_cast<size_t>(x1 - x0) * bytes);
				continue;
			}
			for (int32_t x = x0; x < x1; ++x) write_pixel(dst, x, y, pixel(src, srow, x + off));
		}
		return;
	}

	auto src_xy = [&](int32_t dx, int32_t dy, int32_t* sx, int32_t* sy) {
		*sx = srect.left + static_cast<int32_t>(static_cast<int64_t>(dx - drect.left) * sw / dw);
		*sy = srect.top + static_cast<int32_t>(static_cast<int64_t>(dy - drect.top) * sh / dh);
	};
	auto src_pixel = [&](int32_t x, int32_t y) { return pixel(src, src_row(y), x); };
	for (int32_t y = clipped.top; y < clipped.bottom; ++y) {
		for (int32_t x = clipped.left; x < clipped.right; ++x) {
			int32_t sx, sy;
			src_xy(x, y, &sx, &sy);
			if (sx < 0 || sy < 0 || sx >= src.width || sy >= src.height) continue;
			uint32_t c;
			if (sw > dw || sh > dh) {
				// BLACKONWHITE, the stretch mode jgl leaves: eliminated pixels are ANDed together.
				int32_t ex, ey;
				src_xy(x + 1, y + 1, &ex, &ey);
				ex = std::max(ex, sx + 1);
				ey = std::max(ey, sy + 1);
				c = 0xFFFFFF;
				for (int32_t yy = sy; yy < ey && yy < src.height; ++yy)
					for (int32_t xx = sx; xx < ex && xx < src.width; ++xx) c &= src_pixel(xx, yy);
			} else {
				c = src_pixel(sx, sy);
			}
			write_pixel(dst, x, y, c);
		}
	}
}

// A blit to the window took the original milliseconds, and some of the game's
// loops count on it: the unit animation loop (0x004f00f0) stops after
// 400 passes of one full-window blit each, which on a host where that blit is
// free ends the animation early. So the blit pays a modelled cost: 1/UpdateRate
// seconds for the whole screen, in proportion to the area copied, so screens
// that flush many small rects are not charged a frame for each. The work done
// since the previous blit counts towards it: a pass of such a loop takes the
// longer of its work and the cost, not their sum. The frame is presented
// before the wait and the cost is charged whether or not it was shown, so a
// hidden window and the offscreen tests run as a visible one does; the test
// harness does not count it as work. No host events are handled while
// waiting: the original's copy to the window (BitBlt) dispatched no messages.
void charge_window_blit(const Rect& clip, const Rect& r) {
	static uint64_t deadline_us = 0;
	const Rect c = r.intersect(clip);
	const display::Mode m = display::current_mode();
	if (c.empty() || !m.width || !m.height) return;
	const uint64_t area = static_cast<uint64_t>(c.width()) * static_cast<uint64_t>(c.height());
	const uint64_t cost_us = std::min<uint64_t>(area, uint64_t{m.width} * m.height) * 1000000 /
	                         (uint64_t{m.width} * m.height * static_cast<uint64_t>(config().update_rate));
	const uint64_t now = platform::clock::now_us();
	deadline_us = std::max(deadline_us + cost_us, now);
	if (platform::clock::deterministic()) {
		platform::clock::advance_us(deadline_us - now);
		autotest::charged(deadline_us - now);
		return;
	}
	// Small charges are left owing until they add up to something worth a
	// sleep, which on some hosts takes a millisecond however short it is.
	if (deadline_us - now < 1000) return;
	std::this_thread::sleep_for(std::chrono::microseconds(deadline_us - now));
	autotest::charged(platform::clock::now_us() - now);
}

} // namespace

Created create(int32_t width, int32_t height, uint32_t bpp, std::span<const uint32_t> colors) {
	// jgl makes surfaces of 8 bits and of the display's depth, which the game
	// keeps at 16. Its LoadPNG would ask for 24, but the exe never names a PNG
	// file.
	if (bpp != 8 && bpp != 16) platform::fatal("surface of %u bits a pixel not implemented", bpp);
	if (width <= 0 || height <= 0) return {};
	auto s = std::make_unique<Surface>();
	s->width = width;
	s->height = height;
	s->bpp = bpp;
	const uint64_t stride = (static_cast<uint64_t>(width) * bpp + 31) / 32 * 4;
	if (stride > UINT32_MAX || stride * static_cast<uint64_t>(height) > SIZE_MAX) return {};
	s->stride = static_cast<uint32_t>(stride);
	s->pixels.reset(new (std::nothrow) uint8_t[static_cast<size_t>(stride) * static_cast<size_t>(height)]{});
	if (!s->pixels) return {};
	if (bpp == 8) {
		const size_t count = std::min(colors.size(), s->colors.size());
		for (size_t i = 0; i < count; ++i) s->colors[i] = colors[i] & 0xffffff;
	}
	s->clip = {0, 0, width, height};
	s->font = text::system_font();
	uint8_t* const pixels = s->pixels.get();
	return {g_surfaces.add(std::move(s)), pixels};
}

void destroy(Handle surface) { g_surfaces.remove(surface); }

void convert_waiting_rows() {
	if (!g_waiting.any) return;
	for (size_t y = 0; y < g_waiting.rows.size(); ++y) convert_row(y);
	g_waiting.any = false;
}

void forget_waiting_rows() {
	g_waiting.rows.clear();
	g_waiting.any = false;
}

void set_clip(Handle surface, const Rect& clip) {
	if (Surface* s = find(surface)) s->clip = Rect{0, 0, s->width, s->height}.intersect(clip);
}

void reset_clip(Handle surface) {
	if (Surface* s = find(surface)) s->clip = {0, 0, s->width, s->height};
}

void set_palette(Handle surface, std::span<const uint32_t> colors) {
	Surface* s = find(surface);
	if (!s || s->bpp != 8) return;
	const size_t count = std::min(colors.size(), s->colors.size());
	for (size_t i = 0; i < count; ++i) s->colors[i] = colors[i] & 0xffffff;
}

void blit(Handle destination, Rect to, Handle source, Rect from) {
	const Surface* dst = find(destination);
	const Surface* src = find(source);
	if (!dst || !src) return;
	order(to, from);
	copy(*dst, to, *src, from);
}

void present(Handle source, const Rect& area, int32_t source_x, int32_t source_y) {
	const Surface* src = find(source);
	const std::optional<platform::host::game_window::Placement> placed = platform::host::game_window::placement();
	if (!src || !placed) return;
	struct {
		int32_t x, y;
	} const wi{placed->frame.left, placed->frame.top};
	const display::Mode mode = display::current_mode();
	const int32_t screen_w = static_cast<int32_t>(mode.width), screen_h = static_cast<int32_t>(mode.height);
	// The client area within the screen, in the window's coordinates.
	Rect clip = Rect{0, 0, placed->frame.width(), placed->frame.height()}.intersect(
	    Rect{-wi.x, -wi.y, screen_w - wi.x, screen_h - wi.y});
	if (placed->painting) clip = clip.intersect(*placed->painting);
	if (const Rect clipped = area.intersect(clip); !clipped.empty()) {
		const int32_t off = source_x - area.left; // window x -> source x
		const int32_t x0 = std::max(clipped.left, -off), x1 = std::min(clipped.right, src->width - off);
		for (int32_t y = clipped.top; y < clipped.bottom && x0 < x1; ++y) {
			const int32_t sy = source_y + (y - area.top);
			if (sy < 0 || sy >= src->height) continue;
			const int32_t ty = y + wi.y;
			if (ty < 0 || ty >= screen_h) continue;
			// Every frame the game shows goes through here: clip to the
			// screen once per row.
			const uint8_t* srow = src->row(sy);
			const int32_t lo = std::max(x0 + off, off - wi.x), hi = std::min(x1 + off, screen_w - wi.x + off);
			const int32_t shift = wi.x - off; // source x -> screen x
			if (src->bpp == 8) {
				uint32_t* out = display::screen() + static_cast<size_t>(ty) * display::screen_pitch();
				for (int32_t x = lo; x < hi; ++x) out[x + shift] = src->colors[srow[x]];
			} else if (lo < hi) {
				present_row(ty, lo + shift, srow + 2 * lo, hi - lo);
			}
		}
		display::damage(clipped.left + wi.x, clipped.top + wi.y, clipped.width(), clipped.height());
	}
	display::present();
	charge_window_blit(clip, area);
}

} // namespace platform::surface
