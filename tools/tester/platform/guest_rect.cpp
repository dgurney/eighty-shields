#include "platform/guest_rect.h"
#include "civ3/guest/override.h"
#include "civ3/guest/jgl_override.h"

namespace platform::rect {
bool clear(rc::Cpu& c, uint32_t out) {
	return civ3::platform_import(c, civ3::imports::SetRectEmpty, {out}) != 0;
}

bool equal(rc::Cpu& c, uint32_t a, uint32_t b) {
	return civ3::platform_import(c, jgl::imports::EqualRect, {a, b}) != 0;
}

bool intersect(rc::Cpu& c, uint32_t out, uint32_t a, uint32_t b) {
	return civ3::platform_import(c, civ3::imports::IntersectRect, {out, a, b}) != 0;
}

bool unite(rc::Cpu& c, uint32_t out, uint32_t a, uint32_t b) {
	return civ3::platform_import(c, civ3::imports::UnionRect, {out, a, b}) != 0;
}

bool offset(rc::Cpu& c, uint32_t out, uint32_t dx, uint32_t dy) {
	return civ3::platform_import(c, civ3::imports::OffsetRect, {out, dx, dy}) != 0;
}

bool inflate(rc::Cpu& c, uint32_t out, uint32_t dx, uint32_t dy) {
	return civ3::platform_import(c, civ3::imports::InflateRect, {out, dx, dy}) != 0;
}

bool contains(rc::Cpu& c, uint32_t area, uint32_t x, uint32_t y) {
	return civ3::platform_import(c, civ3::imports::PtInRect, {area, x, y}) != 0;
}

bool empty(rc::Cpu& c, uint32_t area) { return civ3::platform_import(c, civ3::imports::IsRectEmpty, {area}) != 0; }

} // namespace platform::rect
