// The main screen's tiles to redraw: the bounds of the tiles changed, and
// the list of tiles to redraw with its insert (an MSVC 6 vector of the
// places' x and y words).

#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/ui/map_view.h"
#include "civ3/crt/runtime.h"
#include "civ3/guest/override.h"
#include "civ3/ui/main_screen.h"

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// The places' size, and their destructor's words.
constexpr uint32_t place = 4;
constexpr uint16_t gone = 0xffff;

// A place constructed at `to` (the new expression's null test), and the
// dword of the one at `at`.
void construct(civ3::gaddr<civ3::Point16> to, uint32_t v) {
	if (to) civ3::deref(to.as<uint32_t>()).set(v);
}
uint32_t word(civ3::gaddr<civ3::Point16> at) { return civ3::deref(at.as<uint32_t>()).get(); }

// The places from `from` to `to`, as the original divides their unsigned
// difference, and a pointer `k` places on, as it adds k * 4.
uint32_t between(civ3::gaddr<civ3::Point16> to, civ3::gaddr<civ3::Point16> from) {
	return (civ3::Bytes(to) - civ3::Bytes(from)) / place;
}
civ3::gaddr<civ3::Point16> on(civ3::gaddr<civ3::Point16> p, uint32_t k) { return p.plus(static_cast<int32_t>(k)); }

} // namespace

namespace civ3::ui {

// Each bound becomes x or y where it is -1 (none yet), else the lesser or
// the greater.
void main_screen_extend_dirty(MainScreen self, int32_t x, int32_t y) {
	const civ3::Array<civ3::Field<int32_t>, 4> area = self.dirty_area();
	const auto extend = [&](uint32_t k, int32_t v, bool least) {
		const int32_t now = area[k];
		area[k] = now == -1 ? v : least ? (v < now ? v : now) : (v > now ? v : now);
	};
	extend(0, x, true);
	extend(1, x, false);
	extend(2, y, true);
	extend(3, y, false);
}

// The place's words go to the x argument's slot, whose address the insert
// takes.
void main_screen_redraw_tile(MainScreen self, int32_t x, int32_t y) {
	Point16::Layout coordinates{};
	const Point16 value = native_view<Point16>(coordinates);
	value.x() = static_cast<uint16_t>(x);
	value.y() = static_cast<uint16_t>(y);
	const MapRedrawList list = self.map_list();
	place_vector_insert(list, list.last().get(), 1u, value.ptr().as<uint32_t>());
}

void place_vector_insert(MapRedrawList vector, gaddr<Point16> position, uint32_t n, gaddr<uint32_t> value) {
	const gaddr<Point16> first = vector.first().get(), last = vector.last().get();
	const auto x = [&] { return deref(value).get(); };
	if (between(vector.end().get(), last) < n) {
		const uint32_t size = first ? between(last, first) : 0;
		const uint32_t more = first && n < between(last, first) ? between(last, first) : n;
		const int32_t length = static_cast<int32_t>(size + more);
		const gaddr<Point16> block = crt::operator_new(u32(length < 0 ? 0 : length) * place).as<Point16>();
		gaddr<Point16> to = block;
		for (gaddr<Point16> from = first; from != position; from = on(from, 1), to = on(to, 1)) construct(to, word(from));
		{
			gaddr<Point16> at = to;
			for (uint32_t k = 0; k < n; ++k, at = on(at, 1)) construct(at, x());
		}
		gaddr<Point16> at = on(to, n);
		for (gaddr<Point16> from = position; from != vector.last().get(); from = on(from, 1), at = on(at, 1))
			construct(at, word(from));
		for (gaddr<Point16> p = vector.first().get(); p != vector.last().get(); p = on(p, 1)) {
			const Point16 point(p);
			point.x() = gone;
			point.y() = gone;
		}
		crt::operator_delete(vector.first().get());
		vector.end() = on(block, u32(length));
		const gaddr<Point16> old_first = vector.first().get();
		const uint32_t kept = old_first ? between(vector.last().get(), old_first) + n : n;
		vector.first() = block;
		vector.last() = on(block, kept);
		return;
	}
	if (between(last, position) < n) {
		for (gaddr<Point16> from = position, to = on(position, n); from != last; from = on(from, 1), to = on(to, 1))
			construct(to, word(from));
		gaddr<Point16> at = vector.last().get();
		for (uint32_t k = n - between(vector.last().get(), position); k; --k, at = on(at, 1)) construct(at, x());
		for (gaddr<Point16> p = position; p != vector.last().get(); p = on(p, 1)) deref(p.as<uint32_t>()).set(x());
		vector.last() = on(vector.last().get(), n);
		return;
	}
	if (!n) return;
	for (gaddr<Point16> from = on(last, 0u - n), to = last; from != last; from = on(from, 1), to = on(to, 1))
		construct(to, word(from));
	for (gaddr<Point16> from = on(vector.last().get(), 0u - n), to = vector.last().get(); from != position;) {
		from = on(from, 0u - 1);
		to = on(to, 0u - 1);
		deref(to.as<uint32_t>()).set(word(from));
	}
	for (gaddr<Point16> p = position; p != on(position, n); p = on(p, 1)) deref(p.as<uint32_t>()).set(x());
	vector.last() = on(vector.last().get(), n);
}

} // namespace civ3::ui

