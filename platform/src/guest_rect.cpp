#include "platform/guest_rect.h"
#include "rc/guest.h"

namespace platform::rect {
namespace {
Rect read(rc::Cpu& c, uint32_t at) {
	return {int32_t(rc::rd32(c.mem, at)), int32_t(rc::rd32(c.mem, at + 4)),
	        int32_t(rc::rd32(c.mem, at + 8)), int32_t(rc::rd32(c.mem, at + 12))};
}
void write(rc::Cpu& c, uint32_t at, Rect r) {
	rc::wr32(c.mem, at, r.left);
	rc::wr32(c.mem, at + 4, r.top);
	rc::wr32(c.mem, at + 8, r.right);
	rc::wr32(c.mem, at + 12, r.bottom);
}
} // namespace

bool clear(rc::Cpu& c, uint32_t out) {
	write(c, out, {});
	return true;
}

bool equal(rc::Cpu& c, uint32_t a, uint32_t b) {
	return read(c, a) == read(c, b);
}

bool intersect(rc::Cpu& c, uint32_t out, uint32_t a, uint32_t b) {
	const Rect result = read(c, a).intersect(read(c, b));
	write(c, out, result);
	return !result.empty();
}

bool unite(rc::Cpu& c, uint32_t out, uint32_t a, uint32_t b) {
	const Rect result = read(c, a).united(read(c, b));
	write(c, out, result);
	return !result.empty();
}

bool offset(rc::Cpu& c, uint32_t out, uint32_t dx, uint32_t dy) {
	write(c, out, read(c, out).offset(dx, dy));
	return true;
}

bool inflate(rc::Cpu& c, uint32_t out, uint32_t dx, uint32_t dy) {
	write(c, out, read(c, out).inflated(dx, dy));
	return true;
}

bool contains(rc::Cpu& c, uint32_t area, uint32_t x, uint32_t y) {
	return read(c, area).contains(static_cast<int32_t>(x), static_cast<int32_t>(y));
}

bool empty(rc::Cpu& c, uint32_t area) { return read(c, area).empty(); }

} // namespace platform::rect
