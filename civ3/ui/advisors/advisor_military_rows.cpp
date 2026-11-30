// The military advisor's unit rows (civ3/include/civ3/ui/advisor_military.h):
// MSVC 6's vector<UnitRow> and the row's copy and assignment, whose
// vector<int> the rows' operations copy as its operator= does.

#include "civ3/ui/advisor_military.h"
#include "civ3/game/int_vector.h"
#include "civ3/game/scenario.h"
#include "civ3/game/unit.h"

#include "civ3/crt/runtime.h"
#include "civ3/guest/global.h"
#include "civ3/guest/override.h"
#include "civ3/game/state.h"

namespace civ3::ui {

namespace {

constexpr uint32_t row_size = UnitRow::size;
// The original counts a vector<int> with a signed shift and a
// vector<UnitRow> with a signed division, of whole elements alike, and gives
// a null vector size zero.
int32_t int_count(biq::IntVector* vector) {
	return vector->first ? static_cast<int32_t>(vector->last - vector->first) : 0;
}
int32_t int_capacity(biq::IntVector* vector) {
	return vector->first ? static_cast<int32_t>(vector->end - vector->first) : 0;
}
int32_t row_count(UnitRows* vector) {
	return vector->first ? static_cast<int32_t>(vector->last - vector->first) : 0;
}

void* allocate(int32_t n, uint32_t each) {
	return civ3::crt::operator_new(static_cast<uint32_t>(n < 0 ? 0 : n) * each);
}

// The ints from `from` to `to` copied to `at`, constructing (a null array
// writes nothing) or assigning; where they end.
int32_t* construct_ints(int32_t* from, int32_t* to, int32_t* at) {
	for (; from != to; from = (from + 1), at = (at + 1))
		if (at) (*at) = (*from);
	return at;
}
int32_t* assign_ints(int32_t* from, int32_t* to, int32_t* at) {
	for (; from != to; from = (from + 1), at = (at + 1)) (*at) = (*from);
	return at;
}

// vector<int>'s operator=: over its own ints where they suffice, else into
// a new array, the old one freed first.
void assign_vector(biq::IntVector* self, biq::IntVector* other) {
	if (self == other) return;
	const uint32_t n = static_cast<uint32_t>(int_count(other));
	int32_t* const from = other->first, *to = other->last;
	int32_t* const first = self->first;
	const auto set_last = [&] { self->last = other->first ? (first + int_count(other)) : first; };
	if (n <= static_cast<uint32_t>(int_count(self))) {
		assign_ints(from, to, first);
		set_last();
	} else if (n <= static_cast<uint32_t>(int_capacity(self))) {
		int32_t* const mid = (from + int_count(self));
		assign_ints(from, mid, first);
		construct_ints(mid, to, self->last);
		set_last();
	} else {
		civ3::crt::operator_delete(first);
		int32_t* const block = static_cast<int32_t*>(allocate(int_count(other), 4));
		self->first = block;
		int32_t* const end = construct_ints(other->first, other->last, block);
		self->last = end;
		self->end = end;
	}
}

// A row's fields after its vector.
void copy_fields(UnitRow* to, UnitRow* from) {
	to->count = from->count;
	to->type = from->type;
	to->listed = from->listed;
}

// What the original reaches through vector<int>::operator= (0x0052e080) and
// the row's own copy of it.
void assign_row(UnitRow* to, UnitRow* from) {
	assign_vector(reinterpret_cast<biq::IntVector*>(to), reinterpret_cast<biq::IntVector*>(from));
	copy_fields(to, from);
}

void destroy_rows(UnitRow* first, UnitRow* last) {
	for (; first != last; first = (first + 1))
		civ3::units::int_vector_destruct(reinterpret_cast<biq::IntVector*>(first));
}

} // namespace

UnitRow* unit_row_make(UnitRow* self) {
	// The allocator's byte, an empty class's that nothing reads: the
	// original's is its `this`'s top byte, read back from its push
	// (dead-copies.toml's 0x00577877).
	self->allocator = 0;

	self->first = nullptr;
	self->end = nullptr;
	self->last = nullptr;
	self->count = 0;
	self->listed = 0;
	self->type = -1;
	return self;
}

void unit_row_reset(UnitRow* self) {
	self->last = self->first;
	self->count = 0;
	self->listed = 0;
	self->type = -1;
}

void unit_row_copy(UnitRow* to, UnitRow* from) {
	if (!to) return;
	// The allocator's byte, which the rows' blank row takes from a byte of
	// its frame that nothing set (unit_rows_reset).
	to->allocator = from->allocator;

	biq::IntVector *into = reinterpret_cast<biq::IntVector*>(to), *source = reinterpret_cast<biq::IntVector*>(from);
	int32_t* const block = static_cast<int32_t*>(allocate(int_count(source), 4));
	into->first = block;
	int32_t* const end = construct_ints(source->first, source->last, block);
	into->last = end;
	into->end = end;
	copy_fields(to, from);
}

UnitRow* unit_row_assign(UnitRow* self, UnitRow* other) {
	assign_row(self, other);
	return self;
}

int32_t unit_rows_size(UnitRows* self) { return row_count(self); }

void unit_rows_destroy(UnitRows*, UnitRow* first, UnitRow* last) { destroy_rows(first, last); }

UnitRow* unit_rows_copy(UnitRows*, UnitRow* first, UnitRow* last, UnitRow* to) {
	for (; first != last; first = (first + 1), to = (to + 1)) unit_row_copy(static_cast<UnitRow*>(to), static_cast<UnitRow*>(first));
	return to;
}

void unit_rows_fill_n(UnitRows*, UnitRow* to, uint32_t n, UnitRow* value) {
	for (; n != 0; --n, to = (to + 1)) unit_row_copy(static_cast<UnitRow*>(to), value);
}

void unit_rows_fill(UnitRow* first, UnitRow* last, UnitRow* value) {
	for (; first != last; first = (first + 1)) assign_row(static_cast<UnitRow*>(first), value);
}

UnitRow* unit_rows_copy_backward(UnitRow* first, UnitRow* last, UnitRow* to) {
	while (last != first) {
		last = (last + -1);
		to = (to + -1);
		assign_row(static_cast<UnitRow*>(to), static_cast<UnitRow*>(last));
	}
	return to;
}

UnitRow* unit_rows_erase(UnitRows* self, UnitRow* first, UnitRow* last) {
	UnitRow* end = self->last;
	UnitRow* to = first;
	for (UnitRow* from = last; from != end; from = (from + 1), to = (to + 1))
		assign_row(static_cast<UnitRow*>(to), static_cast<UnitRow*>(from));
	destroy_rows(to, self->last);
	self->last = to;
	return first;
}

void unit_rows_insert(UnitRows* self, UnitRow* at, uint32_t n, UnitRow* value) {
	UnitRow* last = self->last;
	if (static_cast<uint32_t>(static_cast<int32_t>(self->end - last)) < n) {
		// Into a new array of the count and the more of it and n.
		UnitRow* first = self->first;
		const int32_t size = row_count(self);
		const uint32_t more = first && n < static_cast<uint32_t>(size) ? static_cast<uint32_t>(size) : n;
		const int32_t total = size + static_cast<int32_t>(more);
		UnitRow* block = static_cast<UnitRow*>(allocate(total, row_size));
		UnitRow* to = block;
		for (UnitRow* from = first; from != at; from = (from + 1), to = (to + 1))
			unit_row_copy(static_cast<UnitRow*>(to), static_cast<UnitRow*>(from));
		UnitRow* fill = to;
		for (uint32_t k = n; k != 0; --k, fill = (fill + 1)) unit_row_copy(static_cast<UnitRow*>(fill), value);
		for (UnitRow* from = at, *end = self->last; from != end; from = (from + 1))
			unit_row_copy((to + static_cast<int32_t>(n)) + static_cast<int32_t>(from - at), static_cast<UnitRow*>(from));
		destroy_rows(self->first, self->last);
		civ3::crt::operator_delete(self->first);
		self->end = (block + total);
		const int32_t old = row_count(self);
		self->first = block;
		self->last = (block + static_cast<int32_t>(n + static_cast<uint32_t>(old)));
		return;
	}
	if (n <= static_cast<uint32_t>(static_cast<int32_t>(last - at))) {
		if (n == 0) return;
		// The last n rows moved on into new rows, the others back over
		// them, and n copies of the value in their place.
		unit_rows_copy(self, (last + -static_cast<int32_t>(n)), last, last);
		unit_rows_copy_backward(at, (self->last + -static_cast<int32_t>(n)), self->last);
		unit_rows_fill(at, (at + static_cast<int32_t>(n)), value);
		self->last = (self->last + static_cast<int32_t>(n));
		return;
	}
	unit_rows_copy(self, at, last, (at + static_cast<int32_t>(n)));
	UnitRow* end = self->last;
	unit_rows_fill_n(self, end, n - static_cast<uint32_t>(static_cast<int32_t>(end - at)), value);
	unit_rows_fill(at, self->last, value);
	self->last = (self->last + static_cast<int32_t>(n));
}

void unit_rows_resize(UnitRows* self, uint32_t n, UnitRow* value) {
	const int32_t size = row_count(self);
	if (static_cast<uint32_t>(size) < n) {
		UnitRow* last = self->last;
		const uint32_t more = n - static_cast<uint32_t>(size);
		if (static_cast<uint32_t>(static_cast<int32_t>(self->end - last)) < more) {
			UnitRow* first = self->first;
			const uint32_t grow = first && more < static_cast<uint32_t>(row_count(self)) ? static_cast<uint32_t>(row_count(self)) : more;
			const int32_t total = unit_rows_size(self) + static_cast<int32_t>(grow);
			UnitRow* block = static_cast<UnitRow*>(allocate(total, row_size));
			UnitRow* to = unit_rows_copy(self, self->first, last, block);
			unit_rows_fill_n(self, to, more, value);
			unit_rows_copy(self, last, self->last, (to + static_cast<int32_t>(more)));
			destroy_rows(self->first, self->last);
			civ3::crt::operator_delete(self->first);
			self->end = (block + total);
			const int32_t old = unit_rows_size(self);
			self->first = block;
			self->last = (block + static_cast<int32_t>(static_cast<uint32_t>(old) + more));
			return;
		}
		// The rows after the end are none: n new rows there.
		unit_rows_fill_n(self, last, more, value);
		self->last = (self->last + static_cast<int32_t>(more));
		return;
	}
	if (self->first && n < static_cast<uint32_t>(row_count(self))) {
		UnitRow* first = (self->first + static_cast<int32_t>(n));
		destroy_rows(first, self->last);
		self->last = first;
	}
}

void unit_rows_free(UnitRows* self) {
	destroy_rows(self->first, self->last);
	civ3::crt::operator_delete(self->first);
	self->first = nullptr;
	self->last = nullptr;
	self->end = nullptr;
}

void unit_rows_reset(UnitRows* self) {
	// The empty row that the table grows with, where the original's frame has
	// it; the calls go below the frame.
	UnitRow blank_storage{};
	UnitRow* blank = &blank_storage;
	self->row_count = 0;
	self->player = -1;
	UnitRow* first = self->first;
	destroy_rows(first, self->last);
	self->last = first;
	// Its allocator's byte, which the rows it makes copy: the original's is a
	// byte of its frame that nothing set, and nothing reads it.
	blank->allocator = 0;
	blank->first = nullptr;
	blank->last = nullptr;
	blank->end = nullptr;
	civ3::int_vector::erase(reinterpret_cast<civ3::biq::IntVector*>(blank), static_cast<int32_t*>(nullptr), static_cast<int32_t*>(nullptr));
	blank->count = 0;
	blank->listed = 0;
	blank->type = -1;
	const uint32_t types = the_scenario().unit_type_count;
	if (static_cast<uint32_t>(row_count(self)) < types) {
		civ3::ui::unit_rows_insert(self, self->last, types - static_cast<uint32_t>(row_count(self)), blank);
	} else if (self->first && types < static_cast<uint32_t>(row_count(self))) {
		civ3::ui::unit_rows_erase(self, (self->first + static_cast<int32_t>(types)), self->last);
	}
	civ3::crt::operator_delete(blank->first);
	self->listed = 0;
}

} // namespace civ3::ui

