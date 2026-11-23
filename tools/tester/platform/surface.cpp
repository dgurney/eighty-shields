#include "civ3/guest/jgl_override.h"
#include "platform/surface.h"

namespace platform::surface {
uint32_t create_context(rc::Cpu& c) {
	return civ3::platform_import(c, jgl::imports::CreateCompatibleDC, {0});
}
uint32_t delete_context(rc::Cpu& c, uint32_t context) {
	return civ3::platform_import(c, jgl::imports::DeleteDC, {context});
}
uint32_t remove(rc::Cpu& c, uint32_t object) {
	return civ3::platform_import(c, jgl::imports::DeleteObject, {object});
}
uint32_t stock(rc::Cpu& c, uint32_t index) {
	return civ3::platform_import(c, jgl::imports::GetStockObject, {index});
}
uint32_t select(rc::Cpu& c, uint32_t context, uint32_t object) {
	return civ3::platform_import(c, jgl::imports::SelectObject, {context, object});
}
uint32_t background_mode(rc::Cpu& c, uint32_t context, uint32_t mode) {
	return civ3::platform_import(c, jgl::imports::SetBkMode, {context, mode});
}
uint32_t text_color(rc::Cpu& c, uint32_t context, uint32_t color) {
	return civ3::platform_import(c, jgl::imports::SetTextColor, {context, color});
}
uint32_t text_alignment(rc::Cpu& c, uint32_t context, uint32_t align) {
	return civ3::platform_import(c, jgl::imports::SetTextAlign, {context, align});
}
uint32_t create_bitmap(rc::Cpu& c, uint32_t context, uint32_t info, uint32_t usage, uint32_t pixels) {
	return civ3::platform_import(c, jgl::imports::CreateDIBSection, {context, info, usage, pixels, 0, 0});
}
uint32_t set_colors(rc::Cpu& c, uint32_t context, uint32_t first, uint32_t count, uint32_t colors) {
	return civ3::platform_import(c, jgl::imports::SetDIBColorTable, {context, first, count, colors});
}
uint32_t stretch(rc::Cpu& c, uint32_t destination, uint32_t x, uint32_t y, uint32_t width, uint32_t height, uint32_t source, uint32_t sx, uint32_t sy, uint32_t sw, uint32_t sh) {
	return civ3::platform_import(c, jgl::imports::StretchBlt, {destination, x, y, width, height, source, sx, sy, sw, sh, 0xcc0020});
}
uint32_t create_region(rc::Cpu& c, uint32_t rect) {
	return civ3::platform_import(c, jgl::imports::CreateRectRgnIndirect, {rect});
}
uint32_t select_clip(rc::Cpu& c, uint32_t context, uint32_t region) {
	return civ3::platform_import(c, jgl::imports::SelectClipRgn, {context, region});
}
uint32_t palette(rc::Cpu& c, uint32_t context, uint32_t selected) {
	return civ3::platform_import(c, jgl::imports::SelectPalette, {context, selected, 0});
}
uint32_t draw_text(rc::Cpu& c, uint32_t context, uint32_t x, uint32_t y, uint32_t text, uint32_t count) {
	return civ3::platform_import(c, jgl::imports::TextOutA, {context, x, y, text, count});
}
} // namespace platform::surface
