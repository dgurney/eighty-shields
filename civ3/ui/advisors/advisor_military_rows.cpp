// The military advisor's unit rows (civ3/include/civ3/ui/advisor_military.h):
// MSVC 6's vector<UnitRow> and the row's copy and assignment, whose
// vector<int> the rows' operations copy as its operator= does.

#include "civ3/ui/advisor_military.h"
#include "civ3/game/int_vector.h"
#include "civ3/game/scenario.h"
#include "civ3/game/unit.h"

#include "civ3/crt/runtime.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/override.h"
#include "civ3/game/state.h"

namespace civ3::ui {

namespace {

constexpr uint32_t row_size = UnitRow::size;
// The original counts a vector<int> with a signed shift and a
// vector<UnitRow> with a signed division, of whole elements alike, and gives
// a null vector size zero.
int32_t int_count(biq::IntVector vector) {
	return vector.first() ? vector.last().get().elements_since(vector.first().get()) : 0;
}
int32_t int_capacity(biq::IntVector vector) {
	return vector.first() ? vector.end().get().elements_since(vector.first().get()) : 0;
}
int32_t row_count(UnitRows vector) {
	return vector.first() ? vector.last().get().elements_since(vector.first().get()) : 0;
}

gaddr<void> allocate(int32_t n, uint32_t each) {
	return civ3::crt::operator_new(static_cast<uint32_t>(n < 0 ? 0 : n) * each);
}

// The ints from `from` to `to` copied to `at`, constructing (a null array
// writes nothing) or assigning; where they end.
gaddr<int32_t> construct_ints(gaddr<int32_t> from, gaddr<int32_t> to, gaddr<int32_t> at) {
	for (; from != to; from = from.plus(1), at = at.plus(1))
		if (at) deref(at) = deref(from).get();
	return at;
}
gaddr<int32_t> assign_ints(gaddr<int32_t> from, gaddr<int32_t> to, gaddr<int32_t> at) {
	for (; from != to; from = from.plus(1), at = at.plus(1)) deref(at) = deref(from).get();
	return at;
}

// vector<int>'s operator=: over its own ints where they suffice, else into
// a new array, the old one freed first.
void assign_vector(biq::IntVector self, biq::IntVector other) {
	if (self == other) return;
	const uint32_t n = static_cast<uint32_t>(int_count(other));
	const gaddr<int32_t> from = other.first().get(), to = other.last().get();
	const gaddr<int32_t> first = self.first().get();
	const auto set_last = [&] { self.last().set(other.first().get() ? first.plus(int_count(other)) : first); };
	if (n <= static_cast<uint32_t>(int_count(self))) {
		assign_ints(from, to, first);
		set_last();
	} else if (n <= static_cast<uint32_t>(int_capacity(self))) {
		const gaddr<int32_t> mid = from.plus(int_count(self));
		assign_ints(from, mid, first);
		construct_ints(mid, to, self.last().get());
		set_last();
	} else {
		civ3::crt::operator_delete(first);
		const gaddr<int32_t> block = allocate(int_count(other), 4).as<int32_t>();
		self.first().set(block);
		const gaddr<int32_t> end = construct_ints(other.first().get(), other.last().get(), block);
		self.last().set(end);
		self.end().set(end);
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
void assign_row(UnitRow to, UnitRow from) {
	assign_vector(to.as<biq::IntVector>(), from.as<biq::IntVector>());
	copy_fields(to, from);
}

void destroy_rows(gaddr<UnitRow> first, gaddr<UnitRow> last) {
	for (; first != last; first = first.plus(1))
		civ3::units::int_vector_destruct(civ3::cast<biq::IntVector>(first));
}

} // namespace

UnitRow unit_row_make(UnitRow self) {
	// The allocator's byte, an empty class's that nothing reads: the
	// original's is its `this`'s top byte, read back from its push
	// (dead-copies.toml's 0x00577877).
	self.allocator() = 0;

	self.first().set(nullptr);
	self.end().set(nullptr);
	self.last().set(nullptr);
	self.count() = 0;
	self.listed() = 0;
	self.type() = -1;
	return self;
}

void unit_row_reset(UnitRow self) {
	self.last().set(self.first().get());
	self.count() = 0;
	self.listed() = 0;
	self.type() = -1;
}

void unit_row_copy(UnitRow to, UnitRow from) {
	if (!to) return;
	// The allocator's byte, which the rows' blank row takes from a byte of
	// its frame that nothing set (unit_rows_reset).
	to.allocator() = from.allocator().get();

	const biq::IntVector into = to.as<biq::IntVector>(), source = from.as<biq::IntVector>();
	const gaddr<int32_t> block = allocate(int_count(source), 4).as<int32_t>();
	into.first().set(block);
	const gaddr<int32_t> end = construct_ints(source.first().get(), source.last().get(), block);
	into.last().set(end);
	into.end().set(end);
	copy_fields(to, from);
}

UnitRow unit_row_assign(UnitRow self, UnitRow other) {
	assign_row(self, other);
	return self;
}

int32_t unit_rows_size(UnitRows self) { return row_count(self); }

void unit_rows_destroy(UnitRows, gaddr<UnitRow> first, gaddr<UnitRow> last) { destroy_rows(first, last); }

gaddr<UnitRow> unit_rows_copy(UnitRows, gaddr<UnitRow> first, gaddr<UnitRow> last, gaddr<UnitRow> to) {
	for (; first != last; first = first.plus(1), to = to.plus(1)) unit_row_copy(UnitRow(to), UnitRow(first));
	return to;
}

void unit_rows_fill_n(UnitRows, gaddr<UnitRow> to, uint32_t n, UnitRow value) {
	for (; n != 0; --n, to = to.plus(1)) unit_row_copy(UnitRow(to), value);
}

void unit_rows_fill(gaddr<UnitRow> first, gaddr<UnitRow> last, UnitRow value) {
	for (; first != last; first = first.plus(1)) assign_row(UnitRow(first), value);
}

gaddr<UnitRow> unit_rows_copy_backward(gaddr<UnitRow> first, gaddr<UnitRow> last, gaddr<UnitRow> to) {
	while (last != first) {
		last = last.plus(-1);
		to = to.plus(-1);
		assign_row(UnitRow(to), UnitRow(last));
	}
	return to;
}

gaddr<UnitRow> unit_rows_erase(UnitRows self, gaddr<UnitRow> first, gaddr<UnitRow> last) {
	const gaddr<UnitRow> end = self.last().get();
	gaddr<UnitRow> to = first;
	for (gaddr<UnitRow> from = last; from != end; from = from.plus(1), to = to.plus(1))
		assign_row(UnitRow(to), UnitRow(from));
	destroy_rows(to, self.last().get());
	self.last().set(to);
	return first;
}

void unit_rows_insert(UnitRows self, gaddr<UnitRow> at, uint32_t n, UnitRow value) {
	const gaddr<UnitRow> last = self.last().get();
	if (static_cast<uint32_t>(self.end().get().elements_since(last)) < n) {
		// Into a new array of the count and the more of it and n.
		const gaddr<UnitRow> first = self.first().get();
		const int32_t size = row_count(self);
		const uint32_t more = first && n < static_cast<uint32_t>(size) ? static_cast<uint32_t>(size) : n;
		const int32_t total = size + static_cast<int32_t>(more);
		const gaddr<UnitRow> block = allocate(total, row_size).as<UnitRow>();
		gaddr<UnitRow> to = block;
		for (gaddr<UnitRow> from = first; from != at; from = from.plus(1), to = to.plus(1))
			unit_row_copy(UnitRow(to), UnitRow(from));
		gaddr<UnitRow> fill = to;
		for (uint32_t k = n; k != 0; --k, fill = fill.plus(1)) unit_row_copy(UnitRow(fill), value);
		for (gaddr<UnitRow> from = at, end = self.last().get(); from != end; from = from.plus(1))
			unit_row_copy(UnitRow(to.plus(static_cast<int32_t>(n)).plus(from.elements_since(at))), UnitRow(from));
		destroy_rows(self.first().get(), self.last().get());
		civ3::crt::operator_delete(self.first().get());
		self.end().set(block.plus(total));
		const int32_t old = row_count(self);
		self.first().set(block);
		self.last().set(block.plus(static_cast<int32_t>(n + static_cast<uint32_t>(old))));
		return;
	}
	if (n <= static_cast<uint32_t>(last.elements_since(at))) {
		if (n == 0) return;
		// The last n rows moved on into new rows, the others back over
		// them, and n copies of the value in their place.
		unit_rows_copy(self, last.plus(-static_cast<int32_t>(n)), last, last);
		unit_rows_copy_backward(at, self.last().get().plus(-static_cast<int32_t>(n)), self.last().get());
		unit_rows_fill(at, at.plus(static_cast<int32_t>(n)), value);
		self.last().set(self.last().get().plus(static_cast<int32_t>(n)));
		return;
	}
	unit_rows_copy(self, at, last, at.plus(static_cast<int32_t>(n)));
	const gaddr<UnitRow> end = self.last().get();
	unit_rows_fill_n(self, end, n - static_cast<uint32_t>(end.elements_since(at)), value);
	unit_rows_fill(at, self.last().get(), value);
	self.last().set(self.last().get().plus(static_cast<int32_t>(n)));
}

void unit_rows_resize(UnitRows self, uint32_t n, UnitRow value) {
	const int32_t size = row_count(self);
	if (static_cast<uint32_t>(size) < n) {
		const gaddr<UnitRow> last = self.last().get();
		const uint32_t more = n - static_cast<uint32_t>(size);
		if (static_cast<uint32_t>(self.end().get().elements_since(last)) < more) {
			const gaddr<UnitRow> first = self.first().get();
			const uint32_t grow = first && more < static_cast<uint32_t>(row_count(self)) ? static_cast<uint32_t>(row_count(self)) : more;
			const int32_t total = unit_rows_size(self) + static_cast<int32_t>(grow);
			const gaddr<UnitRow> block = allocate(total, row_size).as<UnitRow>();
			const gaddr<UnitRow> to = unit_rows_copy(self, self.first().get(), last, block);
			unit_rows_fill_n(self, to, more, value);
			unit_rows_copy(self, last, self.last().get(), to.plus(static_cast<int32_t>(more)));
			destroy_rows(self.first().get(), self.last().get());
			civ3::crt::operator_delete(self.first().get());
			self.end().set(block.plus(total));
			const int32_t old = unit_rows_size(self);
			self.first().set(block);
			self.last().set(block.plus(static_cast<int32_t>(static_cast<uint32_t>(old) + more)));
			return;
		}
		// The rows after the end are none: n new rows there.
		unit_rows_fill_n(self, last, more, value);
		self.last().set(self.last().get().plus(static_cast<int32_t>(more)));
		return;
	}
	if (self.first().get() && n < static_cast<uint32_t>(row_count(self))) {
		const gaddr<UnitRow> first = self.first().get().plus(static_cast<int32_t>(n));
		destroy_rows(first, self.last().get());
		self.last().set(first);
	}
}

void unit_rows_free(UnitRows self) {
	destroy_rows(self.first().get(), self.last().get());
	civ3::crt::operator_delete(self.first().get());
	self.first().set(nullptr);
	self.last().set(nullptr);
	self.end().set(nullptr);
}

void unit_rows_reset(UnitRows self) {
	// The empty row that the table grows with, where the original's frame has
	// it; the calls go below the frame.
	civ3::storage_t<UnitRow> blank_storage{};
	const UnitRow blank = civ3::local_view<UnitRow>(blank_storage);
	self.row_count() = 0;
	self.player() = -1;
	const gaddr<UnitRow> first = self.first().get();
	destroy_rows(first, self.last().get());
	self.last().set(first);
	// Its allocator's byte, which the rows it makes copy: the original's is a
	// byte of its frame that nothing set, and nothing reads it.
	blank.allocator() = 0;
	blank.first().set(nullptr);
	blank.last().set(nullptr);
	blank.end().set(nullptr);
	civ3::int_vector::erase(blank.as<civ3::biq::IntVector>(), gaddr<int32_t>(nullptr), gaddr<int32_t>(nullptr));
	blank.count() = 0;
	blank.listed() = 0;
	blank.type() = -1;
	const uint32_t types = the_scenario().unit_type_count().get();
	if (static_cast<uint32_t>(row_count(self)) < types) {
		civ3::ui::unit_rows_insert(self, self.last().get(), types - static_cast<uint32_t>(row_count(self)), blank);
	} else if (self.first().get() && types < static_cast<uint32_t>(row_count(self))) {
		civ3::ui::unit_rows_erase(self, self.first().get().plus(static_cast<int32_t>(types)), self.last().get());
	}
	civ3::crt::operator_delete(blank.first().get());
	self.listed() = 0;
}

} // namespace civ3::ui

