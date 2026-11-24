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

using rc::Cpu;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// The places' size, and their destructor's words.
constexpr uint32_t place = 4;
constexpr uint16_t gone = 0xffff;

// A place constructed at `to` (the new expression's null test).
void construct(Cpu& c, uint32_t to, uint32_t v) {
	if (to) civ3::deref(c, civ3::gaddr<uint32_t>(to)).set(v);
}

} // namespace

namespace civ3::ui {

// Each bound becomes x or y where it is -1 (none yet), else the lesser or
// the greater.
void main_screen_extend_dirty(Cpu&, MainScreen self, int32_t x, int32_t y) {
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
void main_screen_redraw_tile(Cpu& c, MainScreen self, int32_t x, int32_t y) {
	const Point16 value = Frame(c).arg<Point16>(0);
	value.x() = static_cast<uint16_t>(x);
	value.y() = static_cast<uint16_t>(y);
	const MapRedrawList list = self.map_list();
	direct<place_vector_insert>(c, list, list.last(), 1u, value.addr);
}

void place_vector_insert(Cpu& c, MapRedrawList vector, uint32_t position, uint32_t n, gaddr<uint32_t> value) {
	const uint32_t first = vector.first().get(), last = vector.last().get();
	const auto x = [&] { return deref(c, value).get(); };
	if ((vector.end().get() - last) / place < n) {
		const uint32_t size = first ? (last - first) / place : 0;
		const uint32_t more = first && n < (last - first) / place ? (last - first) / place : n;
		const int32_t length = static_cast<int32_t>(size + more);
		const uint32_t block = direct<crt::operator_new>(c, u32(length < 0 ? 0 : length) * place).addr;
		uint32_t to = block;
		for (uint32_t from = first; from != position; from += place, to += place) construct(c, to, deref(c, gaddr<uint32_t>(from)).get());
		for (uint32_t k = 0, at = to; k < n; ++k, at += place) construct(c, at, x());
		uint32_t at = to + n * place;
		for (uint32_t from = position; from != vector.last().get(); from += place, at += place)
			construct(c, at, deref(c, gaddr<uint32_t>(from)).get());
		for (uint32_t p = vector.first().get(); p != vector.last().get(); p += place) {
			const Point16 point(c, p);
			point.x() = gone;
			point.y() = gone;
		}
		direct<crt::operator_delete>(c, gaddr<void>(vector.first().get()));
		vector.end() = block + u32(length) * place;
		const uint32_t old_first = vector.first().get();
		const uint32_t kept = old_first ? (vector.last().get() - old_first) / place + n : n;
		vector.first() = block;
		vector.last() = block + kept * place;
		return;
	}
	if ((last - position) / place < n) {
		const uint32_t shift = n * place;
		for (uint32_t from = position, to = position + shift; from != last; from += place, to += place)
			construct(c, to, deref(c, gaddr<uint32_t>(from)).get());
		uint32_t at = vector.last().get();
		for (uint32_t k = n - (vector.last().get() - position) / place; k; --k, at += place) construct(c, at, x());
		for (uint32_t p = position; p != vector.last().get(); p += place) deref(c, gaddr<uint32_t>(p)).set(x());
		vector.last() = vector.last().get() + shift;
		return;
	}
	if (!n) return;
	const uint32_t shift = n * place;
	for (uint32_t from = last - shift, to = last; from != last; from += place, to += place)
		construct(c, to, deref(c, gaddr<uint32_t>(from)).get());
	for (uint32_t from = vector.last().get() - shift, to = vector.last().get(); from != position;) {
		from -= place;
		to -= place;
		deref(c, gaddr<uint32_t>(to)).set(deref(c, gaddr<uint32_t>(from)).get());
	}
	for (uint32_t p = position; p != position + shift; p += place) deref(c, gaddr<uint32_t>(p)).set(x());
	vector.last() = vector.last().get() + shift;
}

} // namespace civ3::ui

CIV3_ADAPTER(main_screen_extend_dirty, civ3::ui::main_screen_extend_dirty);
CIV3_ADAPTER(main_screen_redraw_tile, civ3::ui::main_screen_redraw_tile);
CIV3_ADAPTER(place_vector_insert, civ3::ui::place_vector_insert);
