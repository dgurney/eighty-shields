// GDI32: device contexts, DIB sections, blits, regions, palettes, stock
// objects. Text is in gdi_text.cpp.
//
// The game renders in software into DIB sections whose pixels live in guest
// memory, and presents by blitting to its window DC; window DCs draw into the
// virtual display's screen buffer (display.h).

#include "platform/surface.h"
#include "hle/gdi.h"

#if defined(__x86_64__) && !defined(_WIN32)
#include <immintrin.h>
#endif

#include "hle/autotest.h"
#include "platform/clock.h"
#include "hle/config.h"
#include "hle/display.h"
#include "hle/objects.h"
#include "hle/user.h"
#include "platform/display.h"
#include "platform/window.h"

#include <chrono>
#include <cstring>
#include <map>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

namespace hle::gdi {

namespace {

std::mutex g_lock;
std::unordered_map<uint32_t, std::shared_ptr<Object>> g_objects;
uint32_t g_next = 0x04010000;
std::map<uint32_t, uint32_t> g_window_dcs; // hwnd -> hdc
// GetStockObject's objects that the game asks for (BLACK_BRUSH, SYSTEM_FONT)
// or gets back (DEFAULT_PALETTE from SelectPalette).
uint32_t g_stock[16] = {};
uint32_t g_default_bitmap = 0; // the 1x1 monochrome bitmap of new memory DCs

constexpr uint32_t SRCCOPY = 0x00CC0020;

void make_stock() {
	static std::once_flag once;
	std::call_once(once, [] {
		auto brush = std::make_shared<Brush>();
		brush->stock = true;
		g_stock[4] = new_object(brush); // BLACK_BRUSH
		auto font = std::make_shared<Font>();
		font->lf.height = -16;
		font->lf.face = "System";
		font->stock = true;
		g_stock[13] = new_object(font); // SYSTEM_FONT
		auto pal = std::make_shared<Palette>();
		pal->stock = true;
		g_stock[15] = new_object(pal); // DEFAULT_PALETTE
		auto bmp = std::make_shared<Bitmap>();
		bmp->width = bmp->height = 1;
		bmp->bpp = 1;
		bmp->stock = true;
		g_default_bitmap = new_object(bmp);
	});
}

} // namespace

uint32_t new_object(std::shared_ptr<Object> obj) {
	std::lock_guard lk(g_lock);
	const uint32_t h = g_next;
	g_next += 4;
	g_objects[h] = std::move(obj);
	return h;
}

std::shared_ptr<Object> get_object(uint32_t h) {
	std::lock_guard lk(g_lock);
	auto it = g_objects.find(h);
	return it == g_objects.end() ? nullptr : it->second;
}

#ifdef CIV3_SHADOW
std::string describe() {
	std::lock_guard lk(g_lock);
	const std::map<uint32_t, std::shared_ptr<Object>> objects(g_objects.begin(), g_objects.end());
	std::string out;
	char b[160];
	for (const auto& [h, o] : objects) {
		std::snprintf(b, sizeof b, "%s %08x", o->kind(), h);
		out += b;
		if (const auto dc = as<DC>(o)) {
			std::snprintf(b, sizeof b, " window %08x bitmap %08x font %08x palette %08x text %08x %d %u clip %d", dc->hwnd,
			              dc->hbitmap, dc->hfont, dc->hpalette, dc->text_color, dc->bk_mode, dc->text_align, dc->has_clip);
			out += b;
		}
		out += "\n";
	}
	return out;
}
#endif

Rect read_rect(uint32_t p) {
	return {static_cast<int32_t>(rd32(p)), static_cast<int32_t>(rd32(p + 4)), static_cast<int32_t>(rd32(p + 8)),
	        static_cast<int32_t>(rd32(p + 12))};
}
void write_rect(uint32_t p, const Rect& r) {
	wr32(p, static_cast<uint32_t>(r.left));
	wr32(p + 4, static_cast<uint32_t>(r.top));
	wr32(p + 8, static_cast<uint32_t>(r.right));
	wr32(p + 12, static_cast<uint32_t>(r.bottom));
}

uint32_t window_dc(uint32_t hwnd) {
	make_stock();
	{
		std::lock_guard lk(g_lock);
		if (auto it = g_window_dcs.find(hwnd); it != g_window_dcs.end()) return it->second;
	}
	auto dc = std::make_shared<DC>();
	dc->hwnd = hwnd;
	dc->hfont = g_stock[13];
	const uint32_t h = new_object(dc);
	std::lock_guard lk(g_lock);
	g_window_dcs[hwnd] = h;
	return h;
}

void release_window(uint32_t hwnd) {
	std::lock_guard lk(g_lock);
	g_window_dcs.erase(hwnd);
}

bool surface_of(const DC& dc, Surface* s) {
	*s = Surface{};
	Rect bounds;
	if (dc.hwnd) {
		user::WindowInfo wi;
		if (!user::window_info(dc.hwnd, &wi)) return false;
		const auto mode = display::current_mode();
		s->screen = true;
		s->origin_x = wi.x;
		s->origin_y = wi.y;
		// Client area clipped to the screen, in DC coordinates.
		bounds = Rect{0, 0, wi.width, wi.height}.intersect(
			Rect{-wi.x, -wi.y, static_cast<int32_t>(mode.width) - wi.x, static_cast<int32_t>(mode.height) - wi.y});
		s->width = static_cast<int32_t>(mode.width);
		s->height = static_cast<int32_t>(mode.height);
	} else {
		if (!dc.bitmap || dc.bitmap->bpp < 8) return false;
		s->bitmap = dc.bitmap;
		s->width = dc.bitmap->width;
		s->height = dc.bitmap->height;
		bounds = {0, 0, s->width, s->height};
	}
	if (dc.has_clip) bounds = bounds.intersect(dc.clip);
	if (dc.paint_clip) bounds = bounds.intersect(dc.paint_rect);
	s->clip = bounds;
	return true;
}

namespace {

// Pixel x of a row of bitmap b (8 or 16 bpp), in 0x00RRGGBB.
uint32_t pixel(const Bitmap& b, const uint8_t* row, int32_t x) {
	if (b.bpp == 8) return b.colors[row[x]];
	return rgb555_to_rgb(static_cast<uint16_t>(row[2 * x] | (row[2 * x + 1] << 8)));
}

} // namespace

uint32_t read_pixel(const Surface& s, int32_t x, int32_t y) {
	if (s.screen) {
		const int32_t sx = x + s.origin_x, sy = y + s.origin_y;
		if (sx < 0 || sy < 0 || sx >= s.width || sy >= s.height) return 0;
		return display::screen()[static_cast<size_t>(sy) * display::screen_pitch() + sx] & 0xFFFFFF;
	}
	return pixel(*s.bitmap, s.bitmap->row(y), x);
}

uint8_t nearest_index(const Bitmap& b, uint32_t cr) {
	if (is_dibindex(cr)) return (cr & 0xFFFF) < 256 ? static_cast<uint8_t>(cr) : 0; // out of range: pixel 0, as in GDI
	if ((cr >> 24) == 0x01) return static_cast<uint8_t>(cr & 0xFF);                    // PALETTEINDEX
	const uint32_t rgb = colorref_to_rgb(cr);
	int best = 0;
	uint32_t best_d = UINT32_MAX;
	for (int i = 0; i < 256; ++i) {
		const uint32_t c = b.colors[i];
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
	if (s.screen) {
		const int32_t sx = x + s.origin_x, sy = y + s.origin_y;
		if (sx < 0 || sy < 0 || sx >= s.width || sy >= s.height) return;
		display::screen()[static_cast<size_t>(sy) * display::screen_pitch() + sx] = rgb;
		return;
	}
	const Bitmap& b = *s.bitmap;
	uint8_t* row = b.row(y);
	if (b.bpp == 8) {
		row[x] = nearest_index(b, colorref_to_rgb(rgb)); // rgb->colorref is symmetric
		return;
	}
	const uint16_t p = rgb_to_rgb555(rgb);
	row[2 * x] = static_cast<uint8_t>(p);
	row[2 * x + 1] = static_cast<uint8_t>(p >> 8);
}

void screen_damage(const Surface& s, const Rect& r) {
	if (!s.screen || r.empty()) return;
	display::damage(r.left + s.origin_x, r.top + s.origin_y, r.width(), r.height());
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

// Copies (possibly stretching) src rect to dst rect, clipped to the dst
// surface's clip. Rects are in each DC's own coordinates.
void blit(const Surface& dst, Rect drect, const Surface& src, Rect srect) {
	const int32_t dw = drect.width(), dh = drect.height();
	const int32_t sw = srect.width(), sh = srect.height();
	if (dw < 0 || dh < 0 || sw < 0 || sh < 0)
		rc::fatal("blit with mirroring extents (%dx%d from %dx%d) not implemented", dw, dh, sw, sh);
	const Rect clipped = drect.intersect(dst.clip);
	if (clipped.empty()) return;

	// GDI copies between overlapping parts of one bitmap as if through a
	// temporary copy; the exe's screen shake blits a surface onto itself.
	const bool same = !src.screen && src.bitmap == dst.bitmap;
	std::vector<uint8_t> copy;
	const int32_t copy_top = std::max(srect.top, 0);
	if (same) {
		const Bitmap& b = *src.bitmap;
		for (int32_t y = copy_top; y < std::min(srect.bottom, b.height); ++y)
			copy.insert(copy.end(), b.row(y), b.row(y) + b.stride);
	}
	auto src_row = [&](int32_t sy) {
		return same ? copy.data() + static_cast<size_t>(sy - copy_top) * src.bitmap->stride : src.bitmap->row(sy);
	};

	if (sw == dw && sh == dh && !src.screen) {
		const Bitmap& sb = *src.bitmap;
		const int32_t off = srect.left - drect.left;
		const int32_t x0 = std::max(clipped.left, -off), x1 = std::min(clipped.right, sb.width - off);
		for (int32_t y = clipped.top; y < clipped.bottom && x0 < x1; ++y) {
			const int32_t sy = srect.top + (y - drect.top);
			if (sy < 0 || sy >= sb.height) continue;
			const uint8_t* srow = src_row(sy);
			if (dst.screen) {
				const int32_t ty = y + dst.origin_y;
				if (ty < 0 || ty >= dst.height) continue;
				// Every frame the game shows goes through here: clip to the
				// screen once per row.
				uint32_t* out = display::screen() + static_cast<size_t>(ty) * display::screen_pitch();
				const int32_t lo = std::max(x0 + off, off - dst.origin_x), hi = std::min(x1 + off, dst.width - dst.origin_x + off);
				const int32_t shift = dst.origin_x - off; // source x -> screen x
				if (sb.bpp == 8) {
					for (int32_t x = lo; x < hi; ++x) out[x + shift] = sb.colors[srow[x]];
				} else if (lo < hi) {
					rgb555_row(srow + 2 * lo, out + lo + shift, hi - lo);
				}
				continue;
			}
			const Bitmap& db = *dst.bitmap;
			if (db.bpp == sb.bpp) {
				const uint32_t bytes = db.bpp / 8;
				std::memcpy(db.row(y) + x0 * bytes, srow + (x0 + off) * bytes, static_cast<size_t>(x1 - x0) * bytes);
				continue;
			}
			for (int32_t x = x0; x < x1; ++x) write_pixel(dst, x, y, pixel(sb, srow, x + off));
		}
		screen_damage(dst, clipped);
		return;
	}

	auto src_xy = [&](int32_t dx, int32_t dy, int32_t* sx, int32_t* sy) {
		*sx = srect.left + static_cast<int32_t>(static_cast<int64_t>(dx - drect.left) * sw / dw);
		*sy = srect.top + static_cast<int32_t>(static_cast<int64_t>(dy - drect.top) * sh / dh);
	};
	auto src_pixel = [&](int32_t x, int32_t y) { return src.screen ? read_pixel(src, x, y) : pixel(*src.bitmap, src_row(y), x); };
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
	screen_damage(dst, clipped);
}

} // namespace

// ------------------------------------------------------------- DCs

uint32_t new_memory_dc() {
	make_stock();
	auto dc = std::make_shared<DC>();
	dc->hbitmap = g_default_bitmap;
	dc->hfont = g_stock[13];
	return new_object(dc);
}

bool delete_dc(uint32_t hdc) {
	std::lock_guard lk(g_lock);
	return g_objects.erase(hdc) != 0;
}

bool delete_object(uint32_t h) {
	auto o = get_object(h);
	if (!o) return false;
	if (o->stock) return true;
	std::lock_guard lk(g_lock);
	g_objects.erase(h);
	return true;
}

uint32_t stock_object(uint32_t i) {
	make_stock();
	if (i >= std::size(g_stock) || !g_stock[i]) rc::fatal("GetStockObject(%u) not implemented", i);
	return g_stock[i];
}

HLE_API("gdi32", CreateCompatibleDC, 1) { return platform::surface::create_context(c); }
HLE_API("gdi32", DeleteDC, 1) { return platform::surface::delete_context(c, A(0)); }
HLE_API("gdi32", DeleteObject, 1) { return platform::surface::remove(c, A(0)); }
HLE_API("gdi32", GetStockObject, 1) { return platform::surface::stock(c, A(0)); }

HLE_API("gdi32", SelectObject, 2) { return platform::surface::select(c, A(0), A(1)); }

uint32_t set_bk_mode(uint32_t hdc, int32_t mode) {
	auto dc = get<DC>(hdc);
	if (!dc) return 0;
	const int32_t prev = dc->bk_mode;
	dc->bk_mode = mode;
	return static_cast<uint32_t>(prev);
}

HLE_API("gdi32", SetBkMode, 2) { return platform::surface::background_mode(c, A(0), A(1)); }

HLE_API("gdi32", SetTextColor, 2) { return platform::surface::text_color(c, A(0), A(1)); }

HLE_API("gdi32", SetTextAlign, 2) { return platform::surface::text_alignment(c, A(0), A(1)); }

// ---------------------------------------------------------- bitmaps

HLE_API("gdi32", CreateDIBSection, 6) { return platform::surface::create_bitmap(c, A(0), A(1), A(2), A(3)); }

HLE_API("gdi32", SetDIBColorTable, 4) { return platform::surface::set_colors(c, A(0), A(1), A(2), A(3)); }

// ------------------------------------------------------------- blits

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
// waiting: the real BitBlt dispatched no messages.
namespace {
void charge_window_blit(const Surface& ds, const Rect& r) {
	static uint64_t deadline_us = 0;
	const Rect c = r.intersect(ds.clip);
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

// A copy without stretching: BitBlt's, and the platform's presentation in
// the window (platform::window::present, below).
bool copy(uint32_t hdst, Rect drect, uint32_t hsrc, Rect srect) {
	auto dst = get<DC>(hdst);
	auto src = get<DC>(hsrc);
	Surface ds, ss;
	if (!dst || !src || !surface_of(*dst, &ds) || !surface_of(*src, &ss)) return false;
	order(drect, srect);
	blit(ds, drect, ss, srect);
	if (ds.screen) {
		display::present();
		charge_window_blit(ds, drect);
	}
	return true;
}
} // namespace

// The game only copies (SRCCOPY).
HLE_API("gdi32", BitBlt, 9) {
	if (A(8) != SRCCOPY) rc::fatal("BitBlt raster operation %08x not implemented", A(8));
	const Rect area{static_cast<int32_t>(A(1)), static_cast<int32_t>(A(2)), static_cast<int32_t>(A(1) + A(3)),
	                static_cast<int32_t>(A(2) + A(4))};
	return platform::window::present(c, A(0), area, A(5), static_cast<int32_t>(A(6)), static_cast<int32_t>(A(7))) ? 1 : 0;
}

HLE_API("gdi32", StretchBlt, 11) {
	if (A(10) != SRCCOPY) rc::fatal("StretchBlt raster operation %08x not implemented", A(10));
	return platform::surface::stretch(c, A(0), A(1), A(2), A(3), A(4), A(5), A(6), A(7), A(8), A(9));
}

// ----------------------------------------------------------- regions

HLE_API("gdi32", CreateRectRgnIndirect, 1) { return platform::surface::create_region(c, A(0)); }

HLE_API("gdi32", SelectClipRgn, 2) { return platform::surface::select_clip(c, A(0), A(1)); }

// ---------------------------------------------------------- palettes

uint32_t select_palette(uint32_t hdc, uint32_t palette) {
	auto dc = get<DC>(hdc);
	if (!dc) return 0;
	const uint32_t prev = dc->hpalette;
	dc->hpalette = palette;
	return prev ? prev : g_stock[15];
}

HLE_API("gdi32", CreatePalette, 1) { return platform::display::make_palette(c, A(0)); }
HLE_API("gdi32", SelectPalette, 3) { return platform::surface::palette(c, A(0), A(1)); }
HLE_API("gdi32", RealizePalette, 1) { return 0; }
HLE_API("gdi32", AnimatePalette, 4) { return platform::display::animate_palette(c, A(0), A(1), A(2), A(3)); }

} // namespace hle::gdi

namespace platform::window {

bool present(rc::Cpu&, uint32_t dc, const Rect& area, uint32_t source, int32_t source_x, int32_t source_y) {
	return hle::gdi::copy(dc, area, source, {source_x, source_y, source_x + area.width(), source_y + area.height()});
}

} // namespace platform::window

namespace platform::display {

// The LOGPALETTE's entries change no pixel of the 16-bit display.
uint32_t make_palette(rc::Cpu&, uint32_t) { return hle::gdi::new_object(std::make_shared<hle::gdi::Palette>()); }
bool delete_palette(rc::Cpu&, uint32_t palette) { return hle::gdi::delete_object(palette); }

// The virtual display uses the DIB's colour table for indexed pixels.
uint32_t animate_palette(rc::Cpu&, uint32_t, uint32_t, uint32_t, uint32_t) { return 1; }

} // namespace platform::display

namespace platform::surface {
using namespace hle;
using namespace hle::gdi;

uint32_t create_context(rc::Cpu&) {
	return new_memory_dc();
}

uint32_t delete_context(rc::Cpu&, uint32_t context) {
	return delete_dc(context) ? 1 : 0;
}

uint32_t remove(rc::Cpu&, uint32_t object) {
	return delete_object(object) ? 1 : 0;
}

uint32_t stock(rc::Cpu&, uint32_t index) {
	return stock_object(index);
}

uint32_t select(rc::Cpu&, uint32_t context, uint32_t object) {
	auto dc = get<DC>(context);
	auto obj = get_object(object);
	if (!dc || !obj) return 0;
	uint32_t prev = 0;
	if (auto bmp = as<Bitmap>(obj)) {
		if (dc->hwnd) return 0;
		prev = dc->hbitmap;
		dc->hbitmap = object;
		dc->bitmap = bmp->bpp >= 8 ? bmp : nullptr;
	} else if (as<Font>(obj)) {
		prev = dc->hfont;
		dc->hfont = object;
	} else if (auto rgn = as<Region>(obj)) {
		dc->has_clip = true;
		dc->clip = rgn->rect;
		return 2; // SIMPLEREGION
	} else {
		RC_DEBUG("SelectObject of %s", obj->kind());
	}
	return prev;
}

uint32_t background_mode(rc::Cpu&, uint32_t context, uint32_t mode) {
	return set_bk_mode(context, static_cast<int32_t>(mode));
}

uint32_t text_color(rc::Cpu&, uint32_t context, uint32_t color) {
	auto dc = get<DC>(context);
	if (!dc) return 0xFFFFFFFF;
	const uint32_t prev = dc->text_color;
	dc->text_color = color;
	return prev;
}

uint32_t text_alignment(rc::Cpu&, uint32_t context, uint32_t align) {
	auto dc = get<DC>(context);
	if (!dc) return 0xFFFFFFFF; // GDI_ERROR
	const uint32_t prev = dc->text_align;
	dc->text_align = align;
	return prev;
}

uint32_t create_bitmap(rc::Cpu&, uint32_t context, uint32_t info, uint32_t usage, uint32_t pixels) {
	const uint32_t bmi = info, bits_out = pixels;
	const int32_t w = static_cast<int32_t>(rd32(bmi + 4));
	const int32_t h = static_cast<int32_t>(rd32(bmi + 8));
	const uint32_t bpp = rd16(bmi + 14), compression = rd32(bmi + 16);
	// jgl creates BI_RGB sections of 8 bpp and of the display's depth, which
	// the game keeps at 16 bpp. Its LoadPNG would ask for 24, but the exe
	// never names a PNG file.
	if ((bpp != 8 && bpp != 16) || compression != 0)
		rc::fatal("CreateDIBSection(%u bpp, compression %u) not implemented", bpp, compression);
	if (w <= 0 || h == 0) {
		set_last_error(ERROR_INVALID_PARAMETER);
		return 0;
	}
	auto b = std::make_shared<Bitmap>();
	b->width = w;
	b->height = h < 0 ? -h : h;
	b->top_down = h < 0;
	b->bpp = bpp;
	b->stride = ((static_cast<uint32_t>(w) * bpp + 31) / 32) * 4;
	b->bits = galloc(b->stride * static_cast<uint32_t>(b->height), true);
	if (bpp <= 8 && usage == 0) { // DIB_RGB_COLORS
		const uint32_t ncolors = rd32(bmi + 32) ? rd32(bmi + 32) : (1u << bpp);
		const uint32_t table = bmi + rd32(bmi);
		for (uint32_t i = 0; i < ncolors && i < 256; ++i) {
			const uint32_t q = rd32(table + 4 * i);
			b->colors[i] = q & 0xFFFFFF; // RGBQUAD is B,G,R,0 = 0x00RRGGBB little-endian
		}
	}
	wrnz32(bits_out, b->bits);
	RC_DEBUG("CreateDIBSection %dx%d %u bpp at %08x", w, h, bpp, b->bits);
	return new_object(b);
}

uint32_t set_colors(rc::Cpu&, uint32_t context, uint32_t first, uint32_t count, uint32_t colors) {
	auto dc = get<DC>(context);
	if (!dc || !dc->bitmap || dc->bitmap->bpp > 8) return 0;
	const uint32_t start = first, n = count, table = colors;
	uint32_t i = 0;
	for (; i < n && start + i < 256; ++i) dc->bitmap->colors[start + i] = rd32(table + 4 * i) & 0xFFFFFF;
	return i;
}

uint32_t stretch(rc::Cpu&, uint32_t destination, uint32_t x, uint32_t y, uint32_t width, uint32_t height, uint32_t source, uint32_t sx, uint32_t sy, uint32_t sw, uint32_t sh) {
	const Rect dst{int32_t(x), int32_t(y), int32_t(x + width), int32_t(y + height)};
	const Rect src{int32_t(sx), int32_t(sy), int32_t(sx + sw), int32_t(sy + sh)};
	return hle::gdi::copy(destination, dst, source, src);
}

uint32_t create_region(rc::Cpu&, uint32_t rect) {
	auto r = std::make_shared<Region>();
	r->rect = read_rect(rect);
	return new_object(r);
}

uint32_t select_clip(rc::Cpu&, uint32_t context, uint32_t region) {
	auto dc = get<DC>(context);
	if (!dc) return 0;
	if (!region) {
		dc->has_clip = false;
		return 1; // NULLREGION
	}
	auto r = get<Region>(region);
	if (!r) return 0;
	dc->has_clip = true;
	dc->clip = r->rect;
	return r->rect.empty() ? 1 : 2;
}

uint32_t palette(rc::Cpu&, uint32_t context, uint32_t selected) {
	return select_palette(context, selected);
}

} // namespace platform::surface
