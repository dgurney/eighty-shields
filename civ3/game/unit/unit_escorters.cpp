// A unit's escorters (civ3/include/civ3/game/unit.h): the record of their
// ids, its vtable's methods, the escortee each escorter follows, and the
// unit's destructors, which take the record down with it.
//
// The ids are a std::vector<int> whose free slots hold -1; its size is
// taken as the original takes it, a vector whose last is below its first
// giving a huge one. Where it grows, the 0 it grows by is a local whose
// address the vector's insert takes, at the original's place in the frame.

#include "civ3/engine/saved_fields.h"
#include "civ3/raw.h"
#include "civ3/game/interface.h"
#include "civ3/engine/state.h"
#include "civ3/engine/unit_art.h"
#include "civ3/game/int_vector.h"
#include "civ3/guest/global.h"
#include "civ3/game/folded_methods.h"
#include "civ3/engine/animation.h"
#include "civ3/engine/dataio.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/map.h"
#include "civ3/game/unit.h"
#include "civ3/guest/override.h"
#include "civ3/game/state.h"

namespace {

using civ3::IdList;
using civ3::Map;
using civ3::Unit;
using civ3::UnitEscorters;
constexpr int32_t free_slot = -1;
// The free slots a reset leaves.
constexpr uint32_t reset_slots = 10;
// The distance of a new escorter that has no unit, against which a farther
// one is replaced.
constexpr int32_t no_distance = 50000;

uint32_t size_of(UnitEscorters* e) {
	int32_t* const first = e->first();
	return first ? static_cast<uint32_t>(static_cast<int32_t>(reinterpret_cast<uint8_t*>(e->last()) - reinterpret_cast<uint8_t*>(first)) >> 2) : 0;
}
int32_t id_at(UnitEscorters* e, uint32_t i) {
	return e->first()[static_cast<int32_t>(i)];
}
void set_id(UnitEscorters* e, uint32_t i, int32_t id) {
	e->first()[static_cast<int32_t>(i)] = id;
}
// The count the record saves, the vector's size as it is now.
void recount(UnitEscorters* e) { e->count = static_cast<int32_t>(size_of(e)); }

// The vector grown to n with 0s from the local `zero` (depth bytes below the
// entry esp, its calls below it), or cut to n: the elements after n moved
// down over the ones dropped, by the original's inline copy or, with
// `by_calls`, its calls of the int copy and the vector's destroy.
void resize(UnitEscorters* e, uint32_t n, bool by_calls) {
	civ3::biq::IntVector* ids = &e->ids;
	int32_t zero{};
	const uint32_t size = size_of(e);
	if (size < n) {
		zero = 0;
		ids->insert(e->last(), n - size, &zero);
		return;
	}
	if (!e->first() || n >= size) return;
	int32_t* const to = (e->first() + static_cast<int32_t>(n)), *last = e->last();
	if (!by_calls) {
		// The tail after n is the empty range [last, last): nothing moves.
		e->last() = to;
		return;
	}
	int32_t* const end = civ3::int_vector::copy(last, last, to);
	civ3::game::method_noop_2(end, last);
	e->last() = end;
}

// Ten free slots, as the constructor and a read leave them.
void reset(UnitEscorters* e, bool by_calls) {
	resize(e, reset_slots, by_calls);
	for (uint32_t i = 0; i < reset_slots; ++i) set_id(e, i, free_slot);
	recount(e);
}

constexpr auto escorter_block = CIV3_SAVED(UnitEscorters, unknown_1c, count);

} // namespace

// The id is not added twice; it takes the first free slot, else one more.
// The zero to grow by is a local 4 below the entry esp.
bool civ3::UnitEscorters::add(int32_t id) {
	UnitEscorters* e = this;
	for (uint32_t i = 0; e->first() && i < size_of(e); ++i)
		if (id_at(e, i) == id) return false;
	uint32_t k = 0;
	for (; e->first() && k < size_of(e); ++k) {
		if (id_at(e, k) == free_slot) {
			set_id(e, k, id);
			recount(e);
			return true;
		}
	}
	resize(e, size_of(e) + 1, true);
	set_id(e, k, id);
	recount(e);
	return true;
}

// The zero to grow by is a local 4 below the entry esp.
void civ3::UnitEscorters::reset() {
	UnitEscorters* e = this;
	::reset(e, false);
}

int32_t civ3::UnitEscorters::next(int32_t* cursor, bool restart) {
	UnitEscorters* e = this;
	int32_t& at = (*cursor);
	if (restart) at = -1;
	for (uint32_t i = static_cast<uint32_t>(at) + 1; e->first() && i < size_of(e); ++i) {
		if (id_at(e, i) != free_slot) {
			at = static_cast<int32_t>(i);
			return id_at(e, i);
		}
	}
	at = -1;
	return -1;
}

// Whether a slot holds an id: the unit escorts any (0x005b21b0).
bool civ3::UnitEscorters::any() {
	UnitEscorters* e = this;
	for (uint32_t i = 0; e->first() && i < size_of(e); ++i)
		if (id_at(e, i) != free_slot) return true;
	return false;
}

void civ3::UnitEscorters::destruct() {
	UnitEscorters* e = this;
	crt::operator_delete(static_cast<void*>(e->first()));
	e->first() = 0;
	e->last() = 0;
	e->end() = 0;
	civ3::engine::dataio_destruct(static_cast<civ3::DataIO*>(e));
}

civ3::DataIO* civ3::UnitEscorters::delete_this(uint32_t a0) {
	UnitEscorters* e = this;
	int32_t flags = static_cast<int32_t>(a0);
	e->destruct();
	if (flags & 1) crt::operator_delete(e);
	return e;
}

// The IDLS record: unknown_1c and the count, then that many ids.
uint32_t civ3::UnitEscorters::record_size() {
	UnitEscorters* e = this;
	e->set_block(e, escorter_block);
	const uint32_t n = civ3::engine::dataio_record_size(static_cast<civ3::DataIO*>(e));
	const int32_t count = e->count;
	return count > 0 ? n + 4 * static_cast<uint32_t>(count) : n;
}

// The vector is sized to the record's count, then the ids copied from after
// it. The zero to grow by is a local 4 below the entry esp.
uint32_t civ3::UnitEscorters::read(void* a0) {
	UnitEscorters* e = this;
	uint8_t* bytes = static_cast<uint8_t*>(a0);
	uint32_t n = read_saved_record(e, e, escorter_block, civ3::raw_bytes(bytes));
	resize(e, static_cast<uint32_t>(e->count), false);
	for (int32_t i = 0; i < e->count; ++i, n += 4) set_id(e, static_cast<uint32_t>(i), civ3::load<int32_t>(civ3::raw_bytes(bytes) + n));
	return n;
}

uint32_t civ3::UnitEscorters::write(void* a0) {
	UnitEscorters* e = this;
	uint8_t* bytes = static_cast<uint8_t*>(a0);
	uint32_t n = write_saved_record(e, e, escorter_block, civ3::raw_bytes(bytes));
	for (int32_t i = 0; i < e->count; ++i, n += 4) civ3::store(civ3::raw_bytes(bytes) + n, id_at(e, static_cast<uint32_t>(i)));
	return n;
}

bool civ3::Unit::has_escorters() {
	Unit* u = this;
	UnitEscorters* e = &u->escorters;
	for (uint32_t i = 0; e->first() && i < size_of(e); ++i)
		if (e->first()[static_cast<int32_t>(i)] != free_slot) return true;
	return false;
}

// Where it has the escorters it wants (the vtable's escorts_needed), the
// new one takes the place of the farthest that is farther than the new one
// (50000 for an id of no unit), which is let go and fortified; none such,
// no place. The distances to its escorters are map_distance's, inlined.
bool civ3::Unit::add_escorter(int32_t id) {
	Unit* u = this;
	if (id == -1) return false;
	Map* map = &the_map();
	Unit* added = civ3::find_unit(id);
	const int32_t new_distance = added ? map->distance(added->x, added->y, u->x, u->y) : no_distance;
	UnitEscorters* e = &u->escorters;
	int32_t farthest = -1, farthest_distance = 0, escorters = 0;
	for (uint32_t i = 0; e->first() && i < size_of(e); ++i) {
		const int32_t other = id_at(e, i);
		if (other == free_slot) continue;
		Unit* v = civ3::find_unit(other);
		if (!v) continue;
		++escorters;
		int32_t dx = civ3::wrapping_abs(static_cast<int32_t>(static_cast<uint32_t>(v->x) - static_cast<uint32_t>(u->x)));
		if ((map->wrap_flags & Map::wraps_x) && dx > map->width / 2) dx = static_cast<int32_t>(static_cast<uint32_t>(map->width) - static_cast<uint32_t>(dx));
		dx = civ3::wrapping_abs(dx);
		const int32_t dy = civ3::wrapping_abs(map->distance_y(v->y, u->y));
		const int32_t longer = dx > dy ? dx : dy, shorter = dx < dy ? dx : dy;
		const int32_t half = static_cast<int32_t>(static_cast<uint32_t>(static_cast<int32_t>(static_cast<uint32_t>(dy) + static_cast<uint32_t>(dx)) / 2) - static_cast<uint32_t>(shorter) + 1) / 2;
		const auto d = static_cast<int32_t>(static_cast<uint32_t>(longer) - static_cast<uint32_t>(half));
		if (new_distance < d && d > farthest_distance) {
			farthest_distance = d;
			farthest = static_cast<int32_t>(i);
		}
	}
	if (escorters >= static_cast<int32_t>(u->escorts_needed())) {
		if (farthest == -1) return false;
		Unit* dropped = civ3::find_unit(id_at(e, static_cast<uint32_t>(farthest)));
		dropped->set_escortee(-1);
		dropped->set_state(Unit::fortified);
	}
	return e->add(id);
}

// It leaves its escortee's escorters (its slot freed, where it is in them
// at all) and escorts the new one where that takes it.
void civ3::Unit::set_escortee(int32_t id) {
	Unit* u = this;
	if (u->escortee == id) return;
	if (Unit* old = civ3::find_unit(u->escortee)) {
		UnitEscorters* e = &old->escorters;
		const int32_t self = u->id;
		uint32_t i = 0;
		while (e->first() && i < size_of(e) && id_at(e, i) != self) ++i;
		if (e->first() && i < size_of(e)) {
			set_id(e, i, free_slot);
			recount(e);
		}
	}
	u->escortee = -1;
	if (Unit* escortee = civ3::find_unit(id))
		if (escortee->add_escorter(u->id)) u->escortee = id;
}

// Each escorter is let go, then the slots reset as the vector's calls cut
// them. The zero to grow by is a local 4 below the entry esp.
void civ3::Unit::release_escorters() {
	Unit* u = this;
	UnitEscorters* e = &u->escorters;
	for (uint32_t i = 0; e->first() && i < size_of(e); ++i) {
		const int32_t other = id_at(e, i);
		if (other == free_slot) continue;
		if (Unit* v = civ3::find_unit(other)) v->set_escortee(-1);
	}
	reset(e, true);
}

// The base's destructor: the animator forgets it, its animation goes, then
// its escorters' record and the DataIO's.
void civ3::Unit::base_destruct() {
	Unit* u = this;
	civ3::game::the_interface().forget_unit(u);
	civ3::engine::unit_animation_release(&civ3::the_unit_art(), &u->animation);
	u->unknown_1dc = 0;
	civ3::engine::animation_destruct(&u->animation);
	UnitEscorters* e = &u->escorters;
	crt::operator_delete(static_cast<void*>(e->first()));
	e->first() = 0;
	e->last() = 0;
	e->end() = 0;
	civ3::engine::dataio_destruct(static_cast<civ3::DataIO*>(e));
	civ3::engine::dataio_destruct(static_cast<civ3::DataIO*>(u));
}

civ3::DataIO* civ3::UnitBase::delete_this(uint32_t a0) {
	Unit* u = static_cast<civ3::Unit*>(this);
	int32_t flags = static_cast<int32_t>(a0);
	u->base_destruct();
	if (flags & 1) crt::operator_delete(u);
	return u;
}

// The base item vtable's slot 0, for the list item's place in the unit.
void civ3::UnitBase::delete_with(uint32_t a0) {
	civ3::IdItem* item = this;
	int32_t flags = static_cast<int32_t>(a0);
	static_cast<Unit*>(item)->UnitBase::delete_this(flags);
}

void civ3::Unit::destruct() {
	Unit* u = this;
	u->base_destruct();
}

civ3::DataIO* civ3::Unit::delete_this(uint32_t a0) {
	Unit* u = this;
	int32_t flags = static_cast<int32_t>(a0);
	u->destruct();
	if (flags & 1) crt::operator_delete(u);
	return u;
}

