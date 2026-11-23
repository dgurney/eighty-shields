// The military advisor's unit rows (civ3/include/civ3/ui/advisor_military.h):
// MSVC 6's vector<UnitRow> and the row's copy and assignment, whose
// vector<int> the rows' operations copy as its operator= does.

#include "civ3/ui/advisor_military.h"

#include "civ3/crt/runtime.h"
#include "civ3/guest/override.h"

CIV3_HAND_WRITTEN(int_vector_destruct);
CIV3_HAND_WRITTEN(int_vector_erase);
CIV3_HAND_WRITTEN(operator_delete);
CIV3_HAND_WRITTEN(operator_new);
CIV3_HAND_WRITTEN(unit_rows_erase);
CIV3_HAND_WRITTEN(unit_rows_insert);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t i32(uint32_t v) { return static_cast<int32_t>(v); }

constexpr uint32_t row_size = UnitRow::size;
// A vector's first, last and end, after its allocator's byte.
constexpr uint32_t first_at = 4, last_at = 8, end_at = 0xc;

uint32_t rd(rc::Cpu& c, uint32_t at) { return rc::rd32(c.mem, at); }
void wr(rc::Cpu& c, uint32_t at, uint32_t v) { rc::wr32(c.mem, at, v); }

// A vector's count of ints, and of rows, as its size() divides: by a shift
// and by a signed division; 0 without an array.
int32_t int_count(rc::Cpu& c, uint32_t v, uint32_t to = last_at) {
	return rd(c, v + first_at) ? i32(rd(c, v + to) - rd(c, v + first_at)) >> 2 : 0;
}
int32_t row_count(rc::Cpu& c, uint32_t v, uint32_t to = last_at) {
	return rd(c, v + first_at) ? i32(rd(c, v + to) - rd(c, v + first_at)) / i32(row_size) : 0;
}

uint32_t allocate(rc::Cpu& c, int32_t n, uint32_t each) {
	return call(c, civ3_operator_new, {u32(n < 0 ? 0 : n) * each});
}

// The ints from `from` to `to` copied to `at`, constructing (a null array
// writes nothing) or assigning; where they end.
uint32_t construct_ints(rc::Cpu& c, uint32_t from, uint32_t to, uint32_t at) {
	for (; from != to; from += 4, at += 4)
		if (at) wr(c, at, rd(c, from));
	return at;
}
uint32_t assign_ints(rc::Cpu& c, uint32_t from, uint32_t to, uint32_t at) {
	for (; from != to; from += 4, at += 4) wr(c, at, rd(c, from));
	return at;
}

// vector<int>'s operator=: over its own ints where they suffice, else into
// a new array, the old one freed first.
void assign_vector(rc::Cpu& c, uint32_t self, uint32_t other) {
	if (self == other) return;
	const uint32_t n = u32(int_count(c, other));
	const uint32_t from = rd(c, other + first_at), to = rd(c, other + last_at);
	const uint32_t first = rd(c, self + first_at);
	const auto set_last = [&] { wr(c, self + last_at, rd(c, other + first_at) ? first + u32(int_count(c, other)) * 4 : first); };
	if (n <= u32(int_count(c, self))) {
		assign_ints(c, from, to, first);
		set_last();
	} else if (n <= u32(int_count(c, self, end_at))) {
		const uint32_t mid = from + u32(int_count(c, self)) * 4;
		assign_ints(c, from, mid, first);
		construct_ints(c, mid, to, rd(c, self + last_at));
		set_last();
	} else {
		call(c, civ3_operator_delete, {first});
		const uint32_t block = allocate(c, int_count(c, other), 4);
		wr(c, self + first_at, block);
		const uint32_t end = construct_ints(c, rd(c, other + first_at), rd(c, other + last_at), block);
		wr(c, self + last_at, end);
		wr(c, self + end_at, end);
	}
}

// A row's fields after its vector.
void copy_fields(rc::Cpu& c, uint32_t to, uint32_t from) {
	wr(c, to + UnitRow::count_at, rd(c, from + UnitRow::count_at));
	wr(c, to + UnitRow::type_at, rd(c, from + UnitRow::type_at));
	rc::wr8(c.mem, to + UnitRow::listed_at, rc::rd8(c.mem, from + UnitRow::listed_at));
}

// What the original reaches through vector<int>::operator= (0x0052e080) and
// the row's own copy of it.
void assign_row(rc::Cpu& c, uint32_t to, uint32_t from) {
	assign_vector(c, to, from);
	copy_fields(c, to, from);
}

void destroy_rows(rc::Cpu& c, uint32_t first, uint32_t last) {
	for (; first != last; first += row_size) call_method(c, civ3_int_vector_destruct, first);
}

} // namespace

UnitRow unit_row_make(rc::Cpu& c, UnitRow self) {
	const uint32_t r = self.addr;
	// The allocator's byte, an empty class's that nothing reads: the
	// original's is its `this`'s top byte, read back from its push
	// (dead-copies.toml's 0x00577877).
	rc::wr8(c.mem, r, 0);
	civ3::dead_stack_copied(c, r, 1);
	wr(c, r + first_at, 0);
	wr(c, r + end_at, 0);
	wr(c, r + last_at, 0);
	wr(c, r + UnitRow::count_at, 0);
	rc::wr8(c.mem, r + UnitRow::listed_at, 0);
	wr(c, r + UnitRow::type_at, u32(-1));
	return self;
}

void unit_row_reset(rc::Cpu& c, UnitRow self) {
	const uint32_t r = self.addr;
	wr(c, r + last_at, rd(c, r + first_at));
	wr(c, r + UnitRow::count_at, 0);
	rc::wr8(c.mem, r + UnitRow::listed_at, 0);
	wr(c, r + UnitRow::type_at, u32(-1));
}

void unit_row_copy(rc::Cpu& c, uint32_t to, uint32_t from) {
	if (!to) return;
	// The allocator's byte, which the rows' blank row takes from a byte of
	// its frame that nothing set (unit_rows_reset).
	rc::wr8(c.mem, to, rc::rd8(c.mem, from));
	civ3::dead_stack_copied(c, to, 1);
	const uint32_t block = allocate(c, int_count(c, from), 4);
	wr(c, to + first_at, block);
	const uint32_t end = construct_ints(c, rd(c, from + first_at), rd(c, from + last_at), block);
	wr(c, to + last_at, end);
	wr(c, to + end_at, end);
	copy_fields(c, to, from);
}

uint32_t unit_row_assign(rc::Cpu& c, UnitRow self, uint32_t other) {
	assign_row(c, self.addr, other);
	return self.addr;
}

int32_t unit_rows_size(rc::Cpu& c, uint32_t self) { return row_count(c, self); }

void unit_rows_destroy(rc::Cpu& c, uint32_t, uint32_t first, uint32_t last) { destroy_rows(c, first, last); }

uint32_t unit_rows_copy(rc::Cpu& c, uint32_t, uint32_t first, uint32_t last, uint32_t to) {
	for (; first != last; first += row_size, to += row_size) unit_row_copy(c, to, first);
	return to;
}

void unit_rows_fill_n(rc::Cpu& c, uint32_t, uint32_t to, uint32_t n, uint32_t value) {
	for (; n != 0; --n, to += row_size) unit_row_copy(c, to, value);
}

void unit_rows_fill(rc::Cpu& c, uint32_t first, uint32_t last, uint32_t value) {
	for (; first != last; first += row_size) assign_row(c, first, value);
}

uint32_t unit_rows_copy_backward(rc::Cpu& c, uint32_t first, uint32_t last, uint32_t to) {
	while (last != first) {
		last -= row_size;
		to -= row_size;
		assign_row(c, to, last);
	}
	return to;
}

uint32_t unit_rows_erase(rc::Cpu& c, uint32_t self, uint32_t first, uint32_t last) {
	const uint32_t end = rd(c, self + last_at);
	uint32_t to = first;
	for (uint32_t from = last; from != end; from += row_size, to += row_size) assign_row(c, to, from);
	destroy_rows(c, to, rd(c, self + last_at));
	wr(c, self + last_at, to);
	return first;
}

void unit_rows_insert(rc::Cpu& c, uint32_t self, uint32_t at, uint32_t n, uint32_t value) {
	const uint32_t last = rd(c, self + last_at);
	if (u32(i32(rd(c, self + end_at) - last) / i32(row_size)) < n) {
		// Into a new array of the count and the more of it and n.
		const uint32_t first = rd(c, self + first_at);
		const int32_t size = row_count(c, self);
		const uint32_t more = first && n < u32(size) ? u32(size) : n;
		const int32_t total = size + i32(more);
		const uint32_t block = allocate(c, total, row_size);
		uint32_t to = block;
		for (uint32_t from = first; from != at; from += row_size, to += row_size) unit_row_copy(c, to, from);
		uint32_t fill = to;
		for (uint32_t k = n; k != 0; --k, fill += row_size) unit_row_copy(c, fill, value);
		for (uint32_t from = at, end = rd(c, self + last_at); from != end; from += row_size)
			unit_row_copy(c, to + n * row_size + (from - at), from);
		destroy_rows(c, rd(c, self + first_at), rd(c, self + last_at));
		call(c, civ3_operator_delete, {rd(c, self + first_at)});
		wr(c, self + end_at, block + u32(total) * row_size);
		const int32_t old = row_count(c, self);
		wr(c, self + first_at, block);
		wr(c, self + last_at, block + (n + u32(old)) * row_size);
		return;
	}
	if (n <= u32(i32(last - at) / i32(row_size))) {
		if (n == 0) return;
		// The last n rows moved on into new rows, the others back over
		// them, and n copies of the value in their place.
		unit_rows_copy(c, self, last - n * row_size, last, last);
		unit_rows_copy_backward(c, at, rd(c, self + last_at) - n * row_size, rd(c, self + last_at));
		unit_rows_fill(c, at, at + n * row_size, value);
		wr(c, self + last_at, rd(c, self + last_at) + n * row_size);
		return;
	}
	unit_rows_copy(c, self, at, last, at + n * row_size);
	const uint32_t end = rd(c, self + last_at);
	unit_rows_fill_n(c, self, end, n - u32(i32(end - at) / i32(row_size)), value);
	unit_rows_fill(c, at, rd(c, self + last_at), value);
	wr(c, self + last_at, rd(c, self + last_at) + n * row_size);
}

void unit_rows_resize(rc::Cpu& c, uint32_t self, uint32_t n, uint32_t value) {
	const int32_t size = row_count(c, self);
	if (u32(size) < n) {
		const uint32_t last = rd(c, self + last_at);
		const uint32_t more = n - u32(size);
		if (u32(i32(rd(c, self + end_at) - last) / i32(row_size)) < more) {
			const uint32_t first = rd(c, self + first_at);
			const uint32_t grow = first && more < u32(row_count(c, self)) ? u32(row_count(c, self)) : more;
			const int32_t total = unit_rows_size(c, self) + i32(grow);
			const uint32_t block = allocate(c, total, row_size);
			const uint32_t to = unit_rows_copy(c, self, rd(c, self + first_at), last, block);
			unit_rows_fill_n(c, self, to, more, value);
			unit_rows_copy(c, self, last, rd(c, self + last_at), to + more * row_size);
			destroy_rows(c, rd(c, self + first_at), rd(c, self + last_at));
			call(c, civ3_operator_delete, {rd(c, self + first_at)});
			wr(c, self + end_at, block + u32(total) * row_size);
			const int32_t old = unit_rows_size(c, self);
			wr(c, self + first_at, block);
			wr(c, self + last_at, block + (u32(old) + more) * row_size);
			return;
		}
		// The rows after the end are none: n new rows there.
		unit_rows_fill_n(c, self, last, more, value);
		wr(c, self + last_at, rd(c, self + last_at) + more * row_size);
		return;
	}
	if (rd(c, self + first_at) && n < u32(row_count(c, self))) {
		const uint32_t first = rd(c, self + first_at) + n * row_size;
		destroy_rows(c, first, rd(c, self + last_at));
		wr(c, self + last_at, first);
	}
}

void unit_rows_free(rc::Cpu& c, uint32_t self) {
	destroy_rows(c, rd(c, self + first_at), rd(c, self + last_at));
	call(c, civ3_operator_delete, {rd(c, self + first_at)});
	wr(c, self + first_at, 0);
	wr(c, self + last_at, 0);
	wr(c, self + end_at, 0);
}

void unit_rows_reset(rc::Cpu& c, UnitRows self) {
	// The empty row that the table grows with, where the original's frame has
	// it; the calls go below the frame.
	constexpr uint32_t depth = 0x40;
	const uint32_t blank = c.esp - 0x2c;
	const uint32_t r = self.addr;
	self.row_count() = 0;
	self.player() = -1;
	const uint32_t first = rd(c, r + first_at);
	destroy_rows(c, first, rd(c, r + last_at));
	wr(c, r + last_at, first);
	// Its allocator's byte, which the rows it makes copy: the original's is a
	// byte of its frame that nothing set, and nothing reads it.
	rc::wr8(c.mem, blank, 0);
	wr(c, blank + first_at, 0);
	wr(c, blank + last_at, 0);
	wr(c, blank + end_at, 0);
	method_at(c, depth, civ3_int_vector_erase, blank, {0, 0});
	wr(c, blank + UnitRow::count_at, 0);
	rc::wr8(c.mem, blank + UnitRow::listed_at, 0);
	wr(c, blank + UnitRow::type_at, u32(-1));
	const uint32_t types = rd(c, globals::scenario_unit_type_count);
	if (u32(row_count(c, r)) < types) {
		method_at(c, depth, civ3_unit_rows_insert, r, {rd(c, r + last_at), types - u32(row_count(c, r)), blank});
	} else if (rd(c, r + first_at) && types < u32(row_count(c, r))) {
		method_at(c, depth, civ3_unit_rows_erase, r, {rd(c, r + first_at) + types * row_size, rd(c, r + last_at)});
	}
	call_at(c, depth, civ3_operator_delete, {rd(c, blank + first_at)});
	self.listed() = 0;
}

} // namespace civ3::ui

CIV3_ADAPTER(unit_row_make, civ3::ui::unit_row_make);
CIV3_ADAPTER(unit_row_reset, civ3::ui::unit_row_reset);
CIV3_ADAPTER(unit_row_copy, civ3::ui::unit_row_copy);
CIV3_ADAPTER(unit_row_assign, civ3::ui::unit_row_assign);
CIV3_ADAPTER(unit_rows_size, civ3::ui::unit_rows_size);
CIV3_ADAPTER(unit_rows_destroy, civ3::ui::unit_rows_destroy);
CIV3_ADAPTER(unit_rows_copy, civ3::ui::unit_rows_copy);
CIV3_ADAPTER(unit_rows_fill_n, civ3::ui::unit_rows_fill_n);
CIV3_ADAPTER(unit_rows_fill, civ3::ui::unit_rows_fill);
CIV3_ADAPTER(unit_rows_copy_backward, civ3::ui::unit_rows_copy_backward);
CIV3_ADAPTER(unit_rows_erase, civ3::ui::unit_rows_erase);
CIV3_ADAPTER(unit_rows_insert, civ3::ui::unit_rows_insert);
CIV3_ADAPTER(unit_rows_resize, civ3::ui::unit_rows_resize);
CIV3_ADAPTER(unit_rows_free, civ3::ui::unit_rows_free);
CIV3_ADAPTER(unit_rows_reset, civ3::ui::unit_rows_reset);
