// The main screen's tiles to redraw: the bounds of the tiles changed, and
// the list of tiles to redraw with its insert (an MSVC 6 vector of the
// places' x and y words).

#include "civ3/guest/global.h"
#include "civ3/ui/map_view.h"
#include "civ3/crt/runtime.h"
#include "civ3/guest/override.h"
#include "civ3/ui/main_screen.h"

namespace {

// The places' size, and their destructor's words.
constexpr uint32_t place = 4;
constexpr uint16_t gone = 0xffff;

// A place constructed at `to` (the new expression's null test), and the
// dword of the one at `at`.
void construct(civ3::Point16* to, uint32_t v) {
	if (to) std::memcpy(to, &v, sizeof v);
}
uint32_t word(civ3::Point16* at) {
	uint32_t v;
	std::memcpy(&v, at, sizeof v);
	return v;
}

// The places from `from` to `to`, as the original divides their unsigned
// difference, and a pointer `k` places on, as it adds k * 4.
uint32_t between(civ3::Point16* to, civ3::Point16* from) {
	return static_cast<uint32_t>(reinterpret_cast<uint8_t*>(to) - reinterpret_cast<uint8_t*>(from)) / place;
}
civ3::Point16* on(civ3::Point16* p, uint32_t k) { return (p + static_cast<int32_t>(k)); }

} // namespace

// Each bound becomes x or y where it is -1 (none yet), else the lesser or
// the greater.
void civ3::MainScreen::extend_dirty(int32_t x, int32_t y) {
	MainScreen* self = this;
	auto& area = self->dirty_area;
	const auto extend = [&](uint32_t k, int32_t v, bool least) {
		const int32_t now = area[static_cast<int32_t>(k)];
		area[static_cast<int32_t>(k)] = now == -1 ? v : least ? (v < now ? v : now) : (v > now ? v : now);
	};
	extend(0, x, true);
	extend(1, x, false);
	extend(2, y, true);
	extend(3, y, false);
}

// The place's words go to the x argument's slot, whose address the insert
// takes.
void civ3::MainScreen::redraw_tile(int32_t x, int32_t y) {
	MainScreen* self = this;
	Point16 coordinates{};
	Point16* value = native_view<Point16>(coordinates);
	value->x = static_cast<uint16_t>(x);
	value->y = static_cast<uint16_t>(y);
	MapRedrawList* list = &self->map_list;
	ui::place_vector_insert(list, list->last, 1u, reinterpret_cast<uint32_t*>(value));
}

namespace civ3::ui {

void place_vector_insert(MapRedrawList* vector, Point16* position, uint32_t n, uint32_t* value) {
	Point16* first = vector->first, *last = vector->last;
	const auto x = [&] { return (*value); };
	if (between(vector->end, last) < n) {
		const uint32_t size = first ? between(last, first) : 0;
		const uint32_t more = first && n < between(last, first) ? between(last, first) : n;
		const int32_t length = static_cast<int32_t>(size + more);
		Point16* block = static_cast<Point16*>(crt::operator_new(static_cast<uint32_t>(length < 0 ? 0 : length) * place));
		Point16* to = block;
		for (Point16* from = first; from != position; from = on(from, 1), to = on(to, 1)) construct(to, word(from));
		{
			Point16* at = to;
			for (uint32_t k = 0; k < n; ++k, at = on(at, 1)) construct(at, x());
		}
		Point16* at = on(to, n);
		for (Point16* from = position; from != vector->last; from = on(from, 1), at = on(at, 1))
			construct(at, word(from));
		for (Point16* p = vector->first; p != vector->last; p = on(p, 1)) {
			Point16* point(p);
			point->x = gone;
			point->y = gone;
		}
		crt::operator_delete(vector->first);
		vector->end = on(block, static_cast<uint32_t>(length));
		Point16* old_first = vector->first;
		const uint32_t kept = old_first ? between(vector->last, old_first) + n : n;
		vector->first = block;
		vector->last = on(block, kept);
		return;
	}
	if (between(last, position) < n) {
		for (Point16* from = position, *to = on(position, n); from != last; from = on(from, 1), to = on(to, 1))
			construct(to, word(from));
		Point16* at = vector->last;
		for (uint32_t k = n - between(vector->last, position); k; --k, at = on(at, 1)) construct(at, x());
		for (Point16* p = position; p != vector->last; p = on(p, 1)) construct(p, x());
		vector->last = on(vector->last, n);
		return;
	}
	if (!n) return;
	for (Point16* from = on(last, 0u - n), *to = last; from != last; from = on(from, 1), to = on(to, 1))
		construct(to, word(from));
	for (Point16* from = on(vector->last, 0u - n), *to = vector->last; from != position;) {
		from = on(from, 0u - 1);
		to = on(to, 0u - 1);
		construct(to, word(from));
	}
	for (Point16* p = position; p != on(position, n); p = on(p, 1)) construct(p, x());
	vector->last = on(vector->last, n);
}

} // namespace civ3::ui

