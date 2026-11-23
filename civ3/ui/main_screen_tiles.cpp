// The main screen's tiles to redraw: the bounds of the tiles changed, and
// the list of tiles to redraw with its insert (an MSVC 6 vector of the
// places' x and y words).

#include "civ3/crt/runtime.h"
#include "civ3/guest/override.h"
#include "civ3/ui/main_screen.h"

namespace {

using rc::Cpu;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// The vector's fields: its first place, its last and the end of its block.
constexpr uint32_t first_at = 4, last_at = 8, end_at = 0xc;
// The places' size, and their destructor's words.
constexpr uint32_t place = 4;
constexpr uint16_t gone = 0xffff;

uint32_t get(const Cpu& c, uint32_t vector, uint32_t at) { return rc::rd32(c.mem, vector + at); }

// A place constructed at `to` (the new expression's null test).
void construct(Cpu& c, uint32_t to, uint32_t v) {
	if (to) rc::wr32(c.mem, to, v);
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
	const uint32_t value = c.esp + 4;
	rc::wr16(c.mem, value, static_cast<uint16_t>(x));
	rc::wr16(c.mem, value + 2, static_cast<uint16_t>(y));
	const uint32_t list = self.addr + static_cast<uint32_t>(offsetof(MainScreen::Layout, map_list));
	direct<place_vector_insert>(c, list, get(c, list, last_at), 1u, gaddr<uint32_t>(value));
}

void place_vector_insert(Cpu& c, uint32_t vector, uint32_t position, uint32_t n, gaddr<uint32_t> value) {
	const uint32_t first = get(c, vector, first_at), last = get(c, vector, last_at);
	const auto x = [&] { return rc::rd32(c.mem, value.addr); };
	if ((get(c, vector, end_at) - last) / place < n) {
		const uint32_t size = first ? (last - first) / place : 0;
		const uint32_t more = first && n < (last - first) / place ? (last - first) / place : n;
		const int32_t length = static_cast<int32_t>(size + more);
		const uint32_t block = direct<crt::operator_new>(c, u32(length < 0 ? 0 : length) * place).addr;
		uint32_t to = block;
		for (uint32_t from = first; from != position; from += place, to += place) construct(c, to, rc::rd32(c.mem, from));
		for (uint32_t k = 0, at = to; k < n; ++k, at += place) construct(c, at, x());
		uint32_t at = to + n * place;
		for (uint32_t from = position; from != get(c, vector, last_at); from += place, at += place)
			construct(c, at, rc::rd32(c.mem, from));
		for (uint32_t p = get(c, vector, first_at); p != get(c, vector, last_at); p += place) {
			rc::wr16(c.mem, p, gone);
			rc::wr16(c.mem, p + 2, gone);
		}
		direct<crt::operator_delete>(c, gaddr<void>(get(c, vector, first_at)));
		rc::wr32(c.mem, vector + end_at, block + u32(length) * place);
		const uint32_t old_first = get(c, vector, first_at);
		const uint32_t kept = old_first ? (get(c, vector, last_at) - old_first) / place + n : n;
		rc::wr32(c.mem, vector + first_at, block);
		rc::wr32(c.mem, vector + last_at, block + kept * place);
		return;
	}
	if ((last - position) / place < n) {
		const uint32_t shift = n * place;
		for (uint32_t from = position, to = position + shift; from != last; from += place, to += place)
			construct(c, to, rc::rd32(c.mem, from));
		uint32_t at = get(c, vector, last_at);
		for (uint32_t k = n - (get(c, vector, last_at) - position) / place; k; --k, at += place) construct(c, at, x());
		for (uint32_t p = position; p != get(c, vector, last_at); p += place) rc::wr32(c.mem, p, x());
		rc::wr32(c.mem, vector + last_at, get(c, vector, last_at) + shift);
		return;
	}
	if (!n) return;
	const uint32_t shift = n * place;
	for (uint32_t from = last - shift, to = last; from != last; from += place, to += place)
		construct(c, to, rc::rd32(c.mem, from));
	for (uint32_t from = get(c, vector, last_at) - shift, to = get(c, vector, last_at); from != position;) {
		from -= place;
		to -= place;
		rc::wr32(c.mem, to, rc::rd32(c.mem, from));
	}
	for (uint32_t p = position; p != position + shift; p += place) rc::wr32(c.mem, p, x());
	rc::wr32(c.mem, vector + last_at, get(c, vector, last_at) + shift);
}

} // namespace civ3::ui

CIV3_ADAPTER(main_screen_extend_dirty, civ3::ui::main_screen_extend_dirty);
CIV3_ADAPTER(main_screen_redraw_tile, civ3::ui::main_screen_redraw_tile);
CIV3_ADAPTER(place_vector_insert, civ3::ui::place_vector_insert);
