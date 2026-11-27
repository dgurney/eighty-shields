#include "platform/rect_storage.h"

namespace platform::rect {
bool clear(Storage out) {
	out.set({});
	return true;
}

bool equal(Storage a, Storage b) {
	return a.get() == b.get();
}

bool intersect(Storage out, Storage a, Storage b) {
	const Rect result = a.get().intersect(b.get());
	out.set(result);
	return !result.empty();
}

bool unite(Storage out, Storage a, Storage b) {
	const Rect result = a.get().united(b.get());
	out.set(result);
	return !result.empty();
}

bool offset(Storage out, uint32_t dx, uint32_t dy) {
	out.set(out.get().offset(dx, dy));
	return true;
}

bool inflate(Storage out, uint32_t dx, uint32_t dy) {
	out.set(out.get().inflated(dx, dy));
	return true;
}

bool contains(Storage area, int32_t x, int32_t y) {
	return area.get().contains(x, y);
}

bool empty(Storage area) { return area.get().empty(); }

} // namespace platform::rect
