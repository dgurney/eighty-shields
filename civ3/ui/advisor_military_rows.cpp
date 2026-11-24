// The military advisor's unit rows (civ3/include/civ3/ui/advisor_military.h):
// MSVC 6's vector<UnitRow> and the row's copy and assignment, whose
// vector<int> the rows' operations copy as its operator= does.

#include "civ3/ui/advisor_military.h"
#include "civ3/game/int_vector.h"
#include "civ3/game/unit.h"

#include "civ3/crt/runtime.h"
#include "civ3/guest/bytes.h"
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
// The original uses a signed shift for vector<int> and a signed division
// for vector<UnitRow>, and gives a null vector size zero.
int32_t int_count(biq::IntVector vector) {
	return vector.first() ? i32(vector.last().get() - vector.first().get()) >> 2 : 0;
}
int32_t int_capacity(biq::IntVector vector) {
	return vector.first() ? i32(vector.end().get() - vector.first().get()) >> 2 : 0;
}
int32_t row_count(UnitRows vector) {
	return vector.first() ? i32(vector.last().get() - vector.first().get()) / i32(row_size) : 0;
}

uint32_t allocate(rc::Cpu& c, int32_t n, uint32_t each) {
	return civ3::direct<civ3::crt::operator_new>(c, u32(n < 0 ? 0 : n) * each).addr;
}

// The ints from `from` to `to` copied to `at`, constructing (a null array
// writes nothing) or assigning; where they end.
uint32_t construct_ints(rc::Cpu& c, uint32_t from, uint32_t to, uint32_t at) {
	for (; from != to; from += 4, at += 4)
		if (at) Bytes(c, at).at<uint32_t>(0) = Bytes(c, from).at<uint32_t>(0).get();
	return at;
}
uint32_t assign_ints(rc::Cpu& c, uint32_t from, uint32_t to, uint32_t at) {
	for (; from != to; from += 4, at += 4) Bytes(c, at).at<uint32_t>(0) = Bytes(c, from).at<uint32_t>(0).get();
	return at;
}

// vector<int>'s operator=: over its own ints where they suffice, else into
// a new array, the old one freed first.
void assign_vector(rc::Cpu& c, uint32_t self, uint32_t other) {
	if (self == other) return;
	const uint32_t n = u32(int_count(biq::IntVector(c, other)));
	const uint32_t from = biq::IntVector(c, other).first().get(), to = biq::IntVector(c, other).last().get();
	const uint32_t first = biq::IntVector(c, self).first().get();
	const auto set_last = [&] { biq::IntVector(c, self).last().set(biq::IntVector(c, other).first().get() ? first + u32(int_count(biq::IntVector(c, other))) * 4 : first); };
	if (n <= u32(int_count(biq::IntVector(c, self)))) {
		assign_ints(c, from, to, first);
		set_last();
	} else if (n <= u32(int_capacity(biq::IntVector(c, self)))) {
		const uint32_t mid = from + u32(int_count(biq::IntVector(c, self))) * 4;
		assign_ints(c, from, mid, first);
		construct_ints(c, mid, to, biq::IntVector(c, self).last().get());
		set_last();
	} else {
		civ3::direct<civ3::crt::operator_delete>(c, first);
		const uint32_t block = allocate(c, int_count(biq::IntVector(c, other)), 4);
		biq::IntVector(c, self).first().set(block);
		const uint32_t end = construct_ints(c, biq::IntVector(c, other).first().get(), biq::IntVector(c, other).last().get(), block);
		biq::IntVector(c, self).last().set(end);
		biq::IntVector(c, self).end().set(end);
	}
}

// A row's fields after its vector.
void copy_fields(UnitRow to, UnitRow from) {
	to.count() = from.count().get();
	to.type() = from.type().get();
	to.listed() = from.listed().get();
}

// What the original reaches through vector<int>::operator= (0x0052e080) and
// the row's own copy of it.
void assign_row(rc::Cpu& c, uint32_t to, uint32_t from) {
	assign_vector(c, to, from);
	copy_fields(UnitRow(c, to), UnitRow(c, from));
}

void destroy_rows(rc::Cpu& c, uint32_t first, uint32_t last) {
	for (; first != last; first += row_size) civ3::direct<civ3::units::int_vector_destruct>(c,
		civ3::biq::IntVector(c, first));
}

} // namespace

UnitRow unit_row_make(rc::Cpu& c, UnitRow self) {
	// The allocator's byte, an empty class's that nothing reads: the
	// original's is its `this`'s top byte, read back from its push
	// (dead-copies.toml's 0x00577877).
	self.allocator() = 0;
	civ3::dead_stack_copied(c, self.addr, 1);
	self.first().set(0);
	self.end().set(0);
	self.last().set(0);
	self.count() = 0;
	self.listed() = 0;
	self.type() = -1;
	return self;
}

void unit_row_reset(rc::Cpu&, UnitRow self) {
	self.last().set(self.first().get());
	self.count() = 0;
	self.listed() = 0;
	self.type() = -1;
}

void unit_row_copy(rc::Cpu& c, uint32_t to, uint32_t from) {
	if (!to) return;
	// The allocator's byte, which the rows' blank row takes from a byte of
	// its frame that nothing set (unit_rows_reset).
	UnitRow(c, to).allocator() = UnitRow(c, from).allocator().get();
	civ3::dead_stack_copied(c, to, 1);
	const uint32_t block = allocate(c, int_count(biq::IntVector(c, from)), 4);
	biq::IntVector(c, to).first().set(block);
	const uint32_t end = construct_ints(c, biq::IntVector(c, from).first().get(), biq::IntVector(c, from).last().get(), block);
	biq::IntVector(c, to).last().set(end);
	biq::IntVector(c, to).end().set(end);
	copy_fields(UnitRow(c, to), UnitRow(c, from));
}

uint32_t unit_row_assign(rc::Cpu& c, UnitRow self, uint32_t other) {
	assign_row(c, self.addr, other);
	return self.addr;
}

int32_t unit_rows_size(rc::Cpu& c, uint32_t self) { return row_count(UnitRows(c, self)); }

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
	const uint32_t end = UnitRows(c, self).last().get();
	uint32_t to = first;
	for (uint32_t from = last; from != end; from += row_size, to += row_size) assign_row(c, to, from);
	destroy_rows(c, to, UnitRows(c, self).last().get());
	UnitRows(c, self).last().set(to);
	return first;
}

void unit_rows_insert(rc::Cpu& c, uint32_t self, uint32_t at, uint32_t n, uint32_t value) {
	const uint32_t last = UnitRows(c, self).last().get();
	if (u32(i32(UnitRows(c, self).end().get() - last) / i32(row_size)) < n) {
		// Into a new array of the count and the more of it and n.
		const uint32_t first = UnitRows(c, self).first().get();
		const int32_t size = row_count(UnitRows(c, self));
		const uint32_t more = first && n < u32(size) ? u32(size) : n;
		const int32_t total = size + i32(more);
		const uint32_t block = allocate(c, total, row_size);
		uint32_t to = block;
		for (uint32_t from = first; from != at; from += row_size, to += row_size) unit_row_copy(c, to, from);
		uint32_t fill = to;
		for (uint32_t k = n; k != 0; --k, fill += row_size) unit_row_copy(c, fill, value);
		for (uint32_t from = at, end = UnitRows(c, self).last().get(); from != end; from += row_size)
			unit_row_copy(c, to + n * row_size + (from - at), from);
		destroy_rows(c, UnitRows(c, self).first().get(), UnitRows(c, self).last().get());
		civ3::direct<civ3::crt::operator_delete>(c, UnitRows(c, self).first().get());
		UnitRows(c, self).end().set(block + u32(total) * row_size);
		const int32_t old = row_count(UnitRows(c, self));
		UnitRows(c, self).first().set(block);
		UnitRows(c, self).last().set(block + (n + u32(old)) * row_size);
		return;
	}
	if (n <= u32(i32(last - at) / i32(row_size))) {
		if (n == 0) return;
		// The last n rows moved on into new rows, the others back over
		// them, and n copies of the value in their place.
		unit_rows_copy(c, self, last - n * row_size, last, last);
		unit_rows_copy_backward(c, at, UnitRows(c, self).last().get() - n * row_size, UnitRows(c, self).last().get());
		unit_rows_fill(c, at, at + n * row_size, value);
		UnitRows(c, self).last().set(UnitRows(c, self).last().get() + n * row_size);
		return;
	}
	unit_rows_copy(c, self, at, last, at + n * row_size);
	const uint32_t end = UnitRows(c, self).last().get();
	unit_rows_fill_n(c, self, end, n - u32(i32(end - at) / i32(row_size)), value);
	unit_rows_fill(c, at, UnitRows(c, self).last().get(), value);
	UnitRows(c, self).last().set(UnitRows(c, self).last().get() + n * row_size);
}

void unit_rows_resize(rc::Cpu& c, uint32_t self, uint32_t n, uint32_t value) {
	const int32_t size = row_count(UnitRows(c, self));
	if (u32(size) < n) {
		const uint32_t last = UnitRows(c, self).last().get();
		const uint32_t more = n - u32(size);
		if (u32(i32(UnitRows(c, self).end().get() - last) / i32(row_size)) < more) {
			const uint32_t first = UnitRows(c, self).first().get();
			const uint32_t grow = first && more < u32(row_count(UnitRows(c, self))) ? u32(row_count(UnitRows(c, self))) : more;
			const int32_t total = unit_rows_size(c, self) + i32(grow);
			const uint32_t block = allocate(c, total, row_size);
			const uint32_t to = unit_rows_copy(c, self, UnitRows(c, self).first().get(), last, block);
			unit_rows_fill_n(c, self, to, more, value);
			unit_rows_copy(c, self, last, UnitRows(c, self).last().get(), to + more * row_size);
			destroy_rows(c, UnitRows(c, self).first().get(), UnitRows(c, self).last().get());
			civ3::direct<civ3::crt::operator_delete>(c, UnitRows(c, self).first().get());
			UnitRows(c, self).end().set(block + u32(total) * row_size);
			const int32_t old = unit_rows_size(c, self);
			UnitRows(c, self).first().set(block);
			UnitRows(c, self).last().set(block + (u32(old) + more) * row_size);
			return;
		}
		// The rows after the end are none: n new rows there.
		unit_rows_fill_n(c, self, last, more, value);
		UnitRows(c, self).last().set(UnitRows(c, self).last().get() + more * row_size);
		return;
	}
	if (UnitRows(c, self).first().get() && n < u32(row_count(UnitRows(c, self)))) {
		const uint32_t first = UnitRows(c, self).first().get() + n * row_size;
		destroy_rows(c, first, UnitRows(c, self).last().get());
		UnitRows(c, self).last().set(first);
	}
}

void unit_rows_free(rc::Cpu& c, uint32_t self) {
	destroy_rows(c, UnitRows(c, self).first().get(), UnitRows(c, self).last().get());
	civ3::direct<civ3::crt::operator_delete>(c, UnitRows(c, self).first().get());
	UnitRows(c, self).first().set(0);
	UnitRows(c, self).last().set(0);
	UnitRows(c, self).end().set(0);
}

void unit_rows_reset(rc::Cpu& c, UnitRows self) {
	// The empty row that the table grows with, where the original's frame has
	// it; the calls go below the frame.
	constexpr uint32_t depth = 0x40;
	const UnitRow blank = Frame(c).local<UnitRow>(0x2c);
	self.row_count() = 0;
	self.player() = -1;
	const uint32_t first = self.first().get();
	destroy_rows(c, first, self.last().get());
	self.last().set(first);
	// Its allocator's byte, which the rows it makes copy: the original's is a
	// byte of its frame that nothing set, and nothing reads it.
	blank.allocator() = 0;
	blank.first().set(0);
	blank.last().set(0);
	blank.end().set(0);
	civ3::direct_at<civ3::int_vector::erase>(c, depth, civ3::biq::IntVector(c, blank.addr), 0, 0);
	blank.count() = 0;
	blank.listed() = 0;
	blank.type() = -1;
	const uint32_t types = the_scenario(c).unit_type_count().get();
	if (u32(row_count(self)) < types) {
		civ3::direct_at<civ3::ui::unit_rows_insert>(c, depth, self.addr, self.last().get(), types - u32(row_count(self)),
			blank.addr);
	} else if (self.first().get() && types < u32(row_count(self))) {
		civ3::direct_at<civ3::ui::unit_rows_erase>(c, depth, self.addr, self.first().get() + types * row_size,
			self.last().get());
	}
	civ3::direct_at<civ3::crt::operator_delete>(c, depth, blank.first().get());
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
