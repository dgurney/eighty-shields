// GDI objects: device contexts, DIB sections, fonts, regions, palettes.
#pragma once

#include "platform/host/guest.h"
#include "platform/rect.h"

#include <array>
#include <memory>
#include <string>

namespace platform::host::gdi {

using Rect = platform::Rect;

Rect read_rect(uint32_t p);
void write_rect(uint32_t p, const Rect& r);

struct Object {
	virtual ~Object() = default;
	virtual const char* kind() const = 0;
	bool stock = false;
};

struct Bitmap : Object {
	int32_t width = 0, height = 0; // height > 0 (orientation in top_down)
	bool top_down = true;
	uint32_t bpp = 0;
	uint32_t bits = 0;   // guest address of the pixels
	uint32_t stride = 0; // bytes per row
	std::array<uint32_t, 256> colors{}; // 0x00RRGGBB colour table (<= 8 bpp)
	~Bitmap() override { gfree(bits); }
	static constexpr char kKind[] = "bitmap";
	const char* kind() const override { return kKind; }
	uint8_t* row(int32_t y) const { return rc::mem() + bits + static_cast<uint32_t>((top_down ? y : height - 1 - y) * static_cast<int64_t>(stride)); }
};

struct LogFont {
	int32_t height = 0, width = 0, escapement = 0, orientation = 0, weight = 0;
	uint8_t italic = 0, underline = 0, strikeout = 0, charset = 0, out_precision = 0, clip_precision = 0,
	        quality = 0, pitch_family = 0;
	std::string face;
};

struct FontImpl; // FreeType-backed rasteriser, see gdi_text.cpp
struct Font : Object {
	LogFont lf;
	std::shared_ptr<FontImpl> impl;
	static constexpr char kKind[] = "font";
	const char* kind() const override { return kKind; }
};

struct Brush : Object {
	uint32_t color = 0; // COLORREF
	static constexpr char kKind[] = "brush";
	const char* kind() const override { return kKind; }
};

struct Region : Object {
	Rect rect;
	static constexpr char kKind[] = "region";
	const char* kind() const override { return kKind; }
};

// Palettes have no effect on the game's 16-bpp display.
struct Palette : Object {
	static constexpr char kKind[] = "palette";
	const char* kind() const override { return kKind; }
};

struct DC : Object {
	uint32_t hwnd = 0; // window DC if non-zero
	uint32_t hbitmap = 0;
	std::shared_ptr<Bitmap> bitmap;
	uint32_t hfont = 0, hpalette = 0;
	uint32_t text_color = 0;           // COLORREF
	int32_t bk_mode = 2;               // OPAQUE
	uint32_t text_align = 0;
	bool has_clip = false;
	Rect clip;                         // in DC coordinates
	bool paint_clip = false;           // BeginPaint update rectangle
	Rect paint_rect;
	int32_t pixel_format = 0;
	static constexpr char kKind[] = "dc";
	const char* kind() const override { return kKind; }
};

uint32_t new_object(std::shared_ptr<Object> obj);
std::shared_ptr<Object> get_object(uint32_t h);
// Checked downcast by kind. Each kind's tag has one address, so this is a
// pointer comparison; dynamic_cast compares type names on macOS and costs
// more than many GDI calls themselves.
template <class T> std::shared_ptr<T> as(const std::shared_ptr<Object>& o) {
	return o && o->kind() == T::kKind ? std::static_pointer_cast<T>(o) : nullptr;
}
template <class T> std::shared_ptr<T> get(uint32_t h) { return as<T>(get_object(h)); }

// The (CS_OWNDC) DC of a window, created on first use.
uint32_t window_dc(uint32_t hwnd);
void release_window(uint32_t hwnd);

// What the platform's window, display and text functions (platform/window.h,
// display.h, text.h) share with the Win32 functions: a stock object
// (GetStockObject's), a new memory DC (CreateCompatibleDC's) and its
// deletion, an object's deletion (DeleteObject's), a DC's background mode
// and palette (SetBkMode's, SelectPalette's), each as those functions
// return it.
uint32_t stock_object(uint32_t index);
uint32_t new_memory_dc();
bool delete_dc(uint32_t hdc);
bool delete_object(uint32_t h);
uint32_t set_bk_mode(uint32_t hdc, int32_t mode);
uint32_t select_palette(uint32_t hdc, uint32_t palette);

#ifdef CIV3_SHADOW
// What the shadow check (civ3/state/shadow.cpp) compares of GDI's state, a
// line per object: its handle and kind, and a DC's selections.
std::string describe();
#endif

// Drawing surface behind a DC: a bitmap, or the display screen for window DCs.
struct Surface {
	bool screen = false;
	int32_t width = 0, height = 0;
	int32_t origin_x = 0, origin_y = 0; // window position on the screen
	std::shared_ptr<Bitmap> bitmap;
	Rect clip; // effective clip in DC coordinates
};
bool surface_of(const DC& dc, Surface* out);

// Pixel access in 0x00RRGGBB for any surface format.
uint32_t read_pixel(const Surface& s, int32_t x, int32_t y);
void write_pixel(const Surface& s, int32_t x, int32_t y, uint32_t rgb);
// Index for 8-bpp targets, from a COLORREF (handles DIBINDEX/PALETTEINDEX).
uint8_t nearest_index(const Bitmap& b, uint32_t colorref);
void screen_damage(const Surface& s, const Rect& r);

inline uint32_t rgb555_to_rgb(uint16_t p) {
	const uint32_t r = (p >> 10) & 31, g = (p >> 5) & 31, b = p & 31;
	return (((r << 3) | (r >> 2)) << 16) | (((g << 3) | (g >> 2)) << 8) | ((b << 3) | (b >> 2));
}
inline uint16_t rgb_to_rgb555(uint32_t c) {
	return static_cast<uint16_t>((((c >> 19) & 31) << 10) | (((c >> 11) & 31) << 5) | ((c >> 3) & 31));
}
inline uint32_t colorref_to_rgb(uint32_t cr) { return ((cr & 0xFF) << 16) | (cr & 0xFF00) | ((cr >> 16) & 0xFF); }
inline bool is_dibindex(uint32_t cr) { return (cr >> 16) == 0x10FF; }
// 0x00RRGGBB of a COLORREF on a target without a colour table (16 bpp, the
// screen). There a DIBINDEX selects pixel 0, black, whatever the index. jgl's
// surface slot 44 sets DIBINDEX text colours on the game's 16-bpp DIBs, and
// Windows draws that text black (Wine's DIB tests, hashed on Windows, cover it).
inline uint32_t direct_rgb(uint32_t cr) { return is_dibindex(cr) ? 0 : colorref_to_rgb(cr); }

uint32_t write_font_resource(const std::string& fot, const std::string& ttf);
bool add_font_resource(const std::string& name);
} // namespace platform::host::gdi
