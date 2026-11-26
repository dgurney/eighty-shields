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

gaddr<void> allocate(rc::Cpu& c, int32_t n, uint32_t each) {
	return civ3::direct<civ3::crt::operator_new>(c, u32(n < 0 ? 0 : n) * each);
}

// The ints from `from` to `to` copied to `at`, constructing (a null array
// writes nothing) or assigning; where they end.
gaddr<int32_t> construct_ints(rc::Cpu& c, gaddr<int32_t> from, gaddr<int32_t> to, gaddr<int32_t> at) {
	for (; from != to; from = from.plus(1), at = at.plus(1))
		if (at) deref(c, at) = deref(c, from).get();
	return at;
}
gaddr<int32_t> assign_ints(rc::Cpu& c, gaddr<int32_t> from, gaddr<int32_t> to, gaddr<int32_t> at) {
	for (; from != to; from = from.plus(1), at = at.plus(1)) deref(c, at) = deref(c, from).get();
	return at;
}

// vector<int>'s operator=: over its own ints where they suffice, else into
// a new array, the old one freed first.
void assign_vector(rc::Cpu& c, biq::IntVector self, biq::IntVector other) {
	if (self == other) return;
	const uint32_t n = u32(int_count(other));
	const gaddr<int32_t> from = other.first().get(), to = other.last().get();
	const gaddr<int32_t> first = self.first().get();
	const auto set_last = [&] { self.last().set(other.first().get() ? first.plus(int_count(other)) : first); };
	if (n <= u32(int_count(self))) {
		assign_ints(c, from, to, first);
		set_last();
	} else if (n <= u32(int_capacity(self))) {
		const gaddr<int32_t> mid = from.plus(int_count(self));
		assign_ints(c, from, mid, first);
		construct_ints(c, mid, to, self.last().get());
		set_last();
	} else {
		civ3::direct<civ3::crt::operator_delete>(c, first);
		const gaddr<int32_t> block = allocate(c, int_count(other), 4).as<int32_t>();
		self.first().set(block);
		const gaddr<int32_t> end = construct_ints(c, other.first().get(), other.last().get(), block);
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
void assign_row(rc::Cpu& c, UnitRow to, UnitRow from) {
	assign_vector(c, to.as<biq::IntVector>(), from.as<biq::IntVector>());
	copy_fields(to, from);
}

void destroy_rows(rc::Cpu& c, gaddr<UnitRow> first, gaddr<UnitRow> last) {
	for (; first != last; first = first.plus(1))
		civ3::direct<civ3::units::int_vector_destruct>(c, civ3::cast<biq::IntVector>(c, first));
}

} // namespace

UnitRow unit_row_make(rc::Cpu& c, UnitRow self) {
	// The allocator's byte, an empty class's that nothing reads: the
	// original's is its `this`'s top byte, read back from its push
	// (dead-copies.toml's 0x00577877).
	self.allocator() = 0;
	civ3::dead_stack_copied(c, self.ptr(), 1);
	self.first().set(nullptr);
	self.end().set(nullptr);
	self.last().set(nullptr);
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

void unit_row_copy(rc::Cpu& c, UnitRow to, UnitRow from) {
	if (!to) return;
	// The allocator's byte, which the rows' blank row takes from a byte of
	// its frame that nothing set (unit_rows_reset).
	to.allocator() = from.allocator().get();
	civ3::dead_stack_copied(c, to.ptr(), 1);
	const biq::IntVector into = to.as<biq::IntVector>(), source = from.as<biq::IntVector>();
	const gaddr<int32_t> block = allocate(c, int_count(source), 4).as<int32_t>();
	into.first().set(block);
	const gaddr<int32_t> end = construct_ints(c, source.first().get(), source.last().get(), block);
	into.last().set(end);
	into.end().set(end);
	copy_fields(to, from);
}

UnitRow unit_row_assign(rc::Cpu& c, UnitRow self, UnitRow other) {
	assign_row(c, self, other);
	return self;
}

int32_t unit_rows_size(rc::Cpu&, UnitRows self) { return row_count(self); }

void unit_rows_destroy(rc::Cpu& c, UnitRows, gaddr<UnitRow> first, gaddr<UnitRow> last) { destroy_rows(c, first, last); }

gaddr<UnitRow> unit_rows_copy(rc::Cpu& c, UnitRows, gaddr<UnitRow> first, gaddr<UnitRow> last, gaddr<UnitRow> to) {
	for (; first != last; first = first.plus(1), to = to.plus(1)) unit_row_copy(c, UnitRow(c, to), UnitRow(c, first));
	return to;
}

void unit_rows_fill_n(rc::Cpu& c, UnitRows, gaddr<UnitRow> to, uint32_t n, UnitRow value) {
	for (; n != 0; --n, to = to.plus(1)) unit_row_copy(c, UnitRow(c, to), value);
}

void unit_rows_fill(rc::Cpu& c, gaddr<UnitRow> first, gaddr<UnitRow> last, UnitRow value) {
	for (; first != last; first = first.plus(1)) assign_row(c, UnitRow(c, first), value);
}

gaddr<UnitRow> unit_rows_copy_backward(rc::Cpu& c, gaddr<UnitRow> first, gaddr<UnitRow> last, gaddr<UnitRow> to) {
	while (last != first) {
		last = last.plus(-1);
		to = to.plus(-1);
		assign_row(c, UnitRow(c, to), UnitRow(c, last));
	}
	return to;
}

gaddr<UnitRow> unit_rows_erase(rc::Cpu& c, UnitRows self, gaddr<UnitRow> first, gaddr<UnitRow> last) {
	const gaddr<UnitRow> end = self.last().get();
	gaddr<UnitRow> to = first;
	for (gaddr<UnitRow> from = last; from != end; from = from.plus(1), to = to.plus(1))
		assign_row(c, UnitRow(c, to), UnitRow(c, from));
	destroy_rows(c, to, self.last().get());
	self.last().set(to);
	return first;
}

void unit_rows_insert(rc::Cpu& c, UnitRows self, gaddr<UnitRow> at, uint32_t n, UnitRow value) {
	const gaddr<UnitRow> last = self.last().get();
	if (u32(self.end().get().elements_since(last)) < n) {
		// Into a new array of the count and the more of it and n.
		const gaddr<UnitRow> first = self.first().get();
		const int32_t size = row_count(self);
		const uint32_t more = first && n < u32(size) ? u32(size) : n;
		const int32_t total = size + i32(more);
		const gaddr<UnitRow> block = allocate(c, total, row_size).as<UnitRow>();
		gaddr<UnitRow> to = block;
		for (gaddr<UnitRow> from = first; from != at; from = from.plus(1), to = to.plus(1))
			unit_row_copy(c, UnitRow(c, to), UnitRow(c, from));
		gaddr<UnitRow> fill = to;
		for (uint32_t k = n; k != 0; --k, fill = fill.plus(1)) unit_row_copy(c, UnitRow(c, fill), value);
		for (gaddr<UnitRow> from = at, end = self.last().get(); from != end; from = from.plus(1))
			unit_row_copy(c, UnitRow(c, to.plus(i32(n)).plus(from.elements_since(at))), UnitRow(c, from));
		destroy_rows(c, self.first().get(), self.last().get());
		civ3::direct<civ3::crt::operator_delete>(c, self.first().get());
		self.end().set(block.plus(total));
		const int32_t old = row_count(self);
		self.first().set(block);
		self.last().set(block.plus(i32(n + u32(old))));
		return;
	}
	if (n <= u32(last.elements_since(at))) {
		if (n == 0) return;
		// The last n rows moved on into new rows, the others back over
		// them, and n copies of the value in their place.
		unit_rows_copy(c, self, last.plus(-i32(n)), last, last);
		unit_rows_copy_backward(c, at, self.last().get().plus(-i32(n)), self.last().get());
		unit_rows_fill(c, at, at.plus(i32(n)), value);
		self.last().set(self.last().get().plus(i32(n)));
		return;
	}
	unit_rows_copy(c, self, at, last, at.plus(i32(n)));
	const gaddr<UnitRow> end = self.last().get();
	unit_rows_fill_n(c, self, end, n - u32(end.elements_since(at)), value);
	unit_rows_fill(c, at, self.last().get(), value);
	self.last().set(self.last().get().plus(i32(n)));
}

void unit_rows_resize(rc::Cpu& c, UnitRows self, uint32_t n, UnitRow value) {
	const int32_t size = row_count(self);
	if (u32(size) < n) {
		const gaddr<UnitRow> last = self.last().get();
		const uint32_t more = n - u32(size);
		if (u32(self.end().get().elements_since(last)) < more) {
			const gaddr<UnitRow> first = self.first().get();
			const uint32_t grow = first && more < u32(row_count(self)) ? u32(row_count(self)) : more;
			const int32_t total = unit_rows_size(c, self) + i32(grow);
			const gaddr<UnitRow> block = allocate(c, total, row_size).as<UnitRow>();
			const gaddr<UnitRow> to = unit_rows_copy(c, self, self.first().get(), last, block);
			unit_rows_fill_n(c, self, to, more, value);
			unit_rows_copy(c, self, last, self.last().get(), to.plus(i32(more)));
			destroy_rows(c, self.first().get(), self.last().get());
			civ3::direct<civ3::crt::operator_delete>(c, self.first().get());
			self.end().set(block.plus(total));
			const int32_t old = unit_rows_size(c, self);
			self.first().set(block);
			self.last().set(block.plus(i32(u32(old) + more)));
			return;
		}
		// The rows after the end are none: n new rows there.
		unit_rows_fill_n(c, self, last, more, value);
		self.last().set(self.last().get().plus(i32(more)));
		return;
	}
	if (self.first().get() && n < u32(row_count(self))) {
		const gaddr<UnitRow> first = self.first().get().plus(i32(n));
		destroy_rows(c, first, self.last().get());
		self.last().set(first);
	}
}

void unit_rows_free(rc::Cpu& c, UnitRows self) {
	destroy_rows(c, self.first().get(), self.last().get());
	civ3::direct<civ3::crt::operator_delete>(c, self.first().get());
	self.first().set(nullptr);
	self.last().set(nullptr);
	self.end().set(nullptr);
}

void unit_rows_reset(rc::Cpu& c, UnitRows self) {
	// The empty row that the table grows with, where the original's frame has
	// it; the calls go below the frame.
	constexpr uint32_t depth = 0x40;
	const UnitRow blank = Frame(c).local<UnitRow>(0x2c);
	self.row_count() = 0;
	self.player() = -1;
	const gaddr<UnitRow> first = self.first().get();
	destroy_rows(c, first, self.last().get());
	self.last().set(first);
	// Its allocator's byte, which the rows it makes copy: the original's is a
	// byte of its frame that nothing set, and nothing reads it.
	blank.allocator() = 0;
	blank.first().set(nullptr);
	blank.last().set(nullptr);
	blank.end().set(nullptr);
	civ3::direct_at<civ3::int_vector::erase>(c, depth, blank.as<civ3::biq::IntVector>(), gaddr<int32_t>(nullptr),
		gaddr<int32_t>(nullptr));
	blank.count() = 0;
	blank.listed() = 0;
	blank.type() = -1;
	const uint32_t types = the_scenario(c).unit_type_count().get();
	if (u32(row_count(self)) < types) {
		civ3::direct_at<civ3::ui::unit_rows_insert>(c, depth, self, self.last().get(), types - u32(row_count(self)),
			blank);
	} else if (self.first().get() && types < u32(row_count(self))) {
		civ3::direct_at<civ3::ui::unit_rows_erase>(c, depth, self, self.first().get().plus(i32(types)),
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
