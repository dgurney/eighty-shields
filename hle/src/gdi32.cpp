#include "hle/hle.h"
#include "platform/surface.h"
#include "platform/window.h"
#include "platform/display.h"

namespace hle {

HLE_API("gdi32", CreateCompatibleDC, 1) { return platform::surface::create_context(c); }

HLE_API("gdi32", DeleteDC, 1) { return platform::surface::delete_context(c, A(0)); }

HLE_API("gdi32", DeleteObject, 1) { return platform::surface::remove(c, A(0)); }

HLE_API("gdi32", GetStockObject, 1) { return platform::surface::stock(c, A(0)); }

HLE_API("gdi32", SelectObject, 2) { return platform::surface::select(c, A(0), A(1)); }

HLE_API("gdi32", SetBkMode, 2) { return platform::surface::background_mode(c, A(0), A(1)); }

HLE_API("gdi32", SetTextColor, 2) { return platform::surface::text_color(c, A(0), A(1)); }

HLE_API("gdi32", SetTextAlign, 2) { return platform::surface::text_alignment(c, A(0), A(1)); }

HLE_API("gdi32", CreateDIBSection, 6) { return platform::surface::create_bitmap(c, A(0), A(1), A(2), A(3)); }

HLE_API("gdi32", SetDIBColorTable, 4) { return platform::surface::set_colors(c, A(0), A(1), A(2), A(3)); }

HLE_API("gdi32", BitBlt, 9) {
	if (A(8) != 0x00cc0020) rc::fatal("BitBlt raster operation %08x not implemented", A(8));
	const platform::Rect area{static_cast<int32_t>(A(1)), static_cast<int32_t>(A(2)), static_cast<int32_t>(A(1) + A(3)),
	                static_cast<int32_t>(A(2) + A(4))};
	return platform::window::present(c, A(0), area, A(5), static_cast<int32_t>(A(6)), static_cast<int32_t>(A(7))) ? 1 : 0;
}

HLE_API("gdi32", StretchBlt, 11) {
	if (A(10) != 0x00cc0020) rc::fatal("StretchBlt raster operation %08x not implemented", A(10));
	return platform::surface::stretch(c, A(0), A(1), A(2), A(3), A(4), A(5), A(6), A(7), A(8), A(9));
}

HLE_API("gdi32", CreateRectRgnIndirect, 1) { return platform::surface::create_region(c, A(0)); }

HLE_API("gdi32", SelectClipRgn, 2) { return platform::surface::select_clip(c, A(0), A(1)); }

HLE_API("gdi32", CreatePalette, 1) { return platform::display::make_palette(c, A(0)); }

HLE_API("gdi32", SelectPalette, 3) { return platform::surface::palette(c, A(0), A(1)); }

HLE_API("gdi32", RealizePalette, 1) { return 0; }

HLE_API("gdi32", AnimatePalette, 4) { return platform::display::animate_palette(c, A(0), A(1), A(2), A(3)); }

} // namespace hle
