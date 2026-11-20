// A unit's escorters (civ3/include/civ3/game/unit.h): the record of their
// ids, its vtable's methods, the escortee each escorter follows, and the
// unit's destructors, which take the record down with it.
//
// The ids are a std::vector<int> whose free slots hold -1; its size is
// taken as the original takes it, a vector whose last is below its first
// giving a huge one. Where it grows, the 0 it grows by is a local whose
// address the vector's insert takes, at the original's place in the frame.

#include "civ3/crt/runtime.h"
#include "civ3/engine/animation.h"
#include "civ3/game/map.h"
#include "civ3/game/unit.h"
#include "civ3/override.h"

CIV3_HAND_WRITTEN(dataio_set_block);
CIV3_HAND_WRITTEN(dataio_record_size);
CIV3_HAND_WRITTEN(dataio_read);
CIV3_HAND_WRITTEN(dataio_write);
CIV3_HAND_WRITTEN(dataio_destruct);
CIV3_HAND_WRITTEN(int_vector_insert);
CIV3_HAND_WRITTEN(method_noop_2);
CIV3_HAND_WRITTEN(int_copy);
CIV3_HAND_WRITTEN(animator_forget_unit);
CIV3_HAND_WRITTEN(unit_animation_release);
CIV3_HAND_WRITTEN(animation_destruct);

namespace {

using civ3::IdList;
using civ3::Map;
using civ3::Unit;
using civ3::UnitEscorters;
using rc::Cpu;

constexpr int32_t free_slot = -1;
// The free slots a reset leaves.
constexpr uint32_t reset_slots = 10;
// The distance of a new escorter that has no unit, against which a farther
// one is replaced.
constexpr int32_t no_distance = 50000;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

uint32_t size_of(const UnitEscorters& e) {
	const uint32_t first = e.first().get();
	return first ? u32(static_cast<int32_t>(e.last().get() - first) >> 2) : 0;
}
int32_t id_at(const Cpu& c, const UnitEscorters& e, uint32_t i) {
	return static_cast<int32_t>(rc::rd32(c.mem, e.first().get() + 4 * i));
}
void set_id(Cpu& c, const UnitEscorters& e, uint32_t i, int32_t id) {
	rc::wr32(c.mem, e.first().get() + 4 * i, u32(id));
}
// The count the record saves, the vector's size as it is now.
void recount(const UnitEscorters& e) { e.count() = static_cast<int32_t>(size_of(e)); }

Unit unit(const Cpu& c, int32_t id) { return civ3::find_unit(civ3::the_unit_list(c), id); }

// The vector grown to n with 0s from the local `zero` (depth bytes below the
// entry esp, its calls below it), or cut to n: the elements after n moved
// down over the ones dropped, by the original's inline copy or, with
// `by_calls`, its calls of the int copy and the vector's destroy.
void resize(Cpu& c, uint32_t depth, const UnitEscorters& e, uint32_t n, bool by_calls) {
	const uint32_t vector = e.allocator().addr, zero = c.esp - depth;
	const uint32_t size = size_of(e);
	if (size < n) {
		rc::wr32(c.mem, zero, 0);
		civ3::method_at(c, depth, civ3_int_vector_insert, vector, {e.last().get(), n - size, zero});
		return;
	}
	if (!e.first().get() || n >= size) return;
	const uint32_t to = e.first().get() + 4 * n, last = e.last().get();
	if (!by_calls) {
		// The tail after n is the empty range [last, last): nothing moves.
		e.last().set(to);
		return;
	}
	const uint32_t end = civ3::call_at(c, depth, civ3_int_copy, {last, last, to});
	civ3::method_at(c, depth, civ3_method_noop_2, vector, {end, last});
	e.last().set(end);
}

// Ten free slots, as the constructor and a read leave them.
void reset(Cpu& c, uint32_t depth, const UnitEscorters& e, bool by_calls) {
	resize(c, depth, e, reset_slots, by_calls);
	for (uint32_t i = 0; i < reset_slots; ++i) set_id(c, e, i, free_slot);
	recount(e);
}

void set_block(Cpu& c, const UnitEscorters& e) {
	e.io().set_block(c, e.addr + offsetof(UnitEscorters::Layout, unknown_1c),
	                 e.addr + offsetof(UnitEscorters::Layout, count), 4);
}

int32_t magnitude(int32_t v) { return v < 0 ? static_cast<int32_t>(0u - u32(v)) : v; }

} // namespace

namespace civ3::units {

// The id is not added twice; it takes the first free slot, else one more.
// The zero to grow by is a local 4 below the entry esp.
bool escorters_add(rc::Cpu& c, UnitEscorters e, int32_t id) {
	for (uint32_t i = 0; e.first().get() && i < size_of(e); ++i)
		if (id_at(c, e, i) == id) return false;
	uint32_t k = 0;
	for (; e.first().get() && k < size_of(e); ++k) {
		if (id_at(c, e, k) == free_slot) {
			set_id(c, e, k, id);
			recount(e);
			return true;
		}
	}
	resize(c, 4, e, size_of(e) + 1, true);
	set_id(c, e, k, id);
	recount(e);
	return true;
}

// The zero to grow by is a local 4 below the entry esp.
void escorters_reset(rc::Cpu& c, UnitEscorters e) { reset(c, 4, e, false); }

int32_t escorters_next(rc::Cpu& c, UnitEscorters e, gaddr<int32_t> cursor, bool restart) {
	Field<int32_t> at(c.mem, cursor.addr);
	if (restart) at = -1;
	for (uint32_t i = u32(at) + 1; e.first().get() && i < size_of(e); ++i) {
		if (id_at(c, e, i) != free_slot) {
			at = static_cast<int32_t>(i);
			return id_at(c, e, i);
		}
	}
	at = -1;
	return -1;
}

// Whether a slot holds an id: the unit escorts any (0x005b21b0).
bool escorters_any(rc::Cpu& c, UnitEscorters e) {
	for (uint32_t i = 0; e.first().get() && i < size_of(e); ++i)
		if (id_at(c, e, i) != free_slot) return true;
	return false;
}

void escorters_destruct(rc::Cpu& c, UnitEscorters e) {
	e.io().vtable() = globals::unit_escorters_vtable;
	direct<crt::operator_delete>(c, gaddr<void>(e.first().get()));
	e.first().set(0);
	e.last().set(0);
	e.end().set(0);
	call_method(c, civ3_dataio_destruct, e.addr);
}

uint32_t escorters_delete(rc::Cpu& c, UnitEscorters e, int32_t flags) {
	direct<escorters_destruct>(c, e);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(e.addr));
	return e.addr;
}

// The IDLS record: unknown_1c and the count, then that many ids.
uint32_t escorters_record_size(rc::Cpu& c, UnitEscorters e) {
	set_block(c, e);
	const uint32_t n = call_method(c, civ3_dataio_record_size, e.addr);
	const int32_t count = e.count();
	return count > 0 ? n + 4 * u32(count) : n;
}

// The vector is sized to the record's count, then the ids copied from after
// it. The zero to grow by is a local 4 below the entry esp.
uint32_t escorters_read(rc::Cpu& c, UnitEscorters e, uint32_t bytes) {
	set_block(c, e);
	uint32_t n = call_method(c, civ3_dataio_read, e.addr, {bytes});
	resize(c, 4, e, u32(e.count()), false);
	for (int32_t i = 0; i < e.count(); ++i, n += 4) set_id(c, e, u32(i), static_cast<int32_t>(rc::rd32(c.mem, bytes + n)));
	return n;
}

uint32_t escorters_write(rc::Cpu& c, UnitEscorters e, uint32_t bytes) {
	set_block(c, e);
	uint32_t n = call_method(c, civ3_dataio_write, e.addr, {bytes});
	for (int32_t i = 0; i < e.count(); ++i, n += 4) rc::wr32(c.mem, bytes + n, u32(id_at(c, e, u32(i))));
	return n;
}

bool has_escorters(rc::Cpu&, Unit u) {
	const UnitEscorters e = u.escorters();
	for (uint32_t i = 0; e.first().get() && i < size_of(e); ++i)
		if (static_cast<int32_t>(rc::rd32(e.mem, e.first().get() + 4 * i)) != free_slot) return true;
	return false;
}

// Where it has the escorters it wants (the vtable's escorts_needed), the
// new one takes the place of the farthest that is farther than the new one
// (50000 for an id of no unit), which is let go and fortified; none such,
// no place. The distances to its escorters are map_distance's, inlined.
bool add_escorter(rc::Cpu& c, Unit u, int32_t id) {
	if (id == -1) return false;
	const Map map = the_map(c);
	const Unit added = unit(c, id);
	const int32_t new_distance = added ? direct<map::distance>(c, map, added.x(), added.y(), u.x(), u.y()) : no_distance;
	const UnitEscorters e = u.escorters();
	int32_t farthest = -1, farthest_distance = 0, escorters = 0;
	for (uint32_t i = 0; e.first().get() && i < size_of(e); ++i) {
		const int32_t other = id_at(c, e, i);
		if (other == free_slot) continue;
		const Unit v = unit(c, other);
		if (!v) continue;
		++escorters;
		int32_t dx = magnitude(static_cast<int32_t>(u32(v.x()) - u32(u.x())));
		if ((map.wrap_flags() & Map::wraps_x) && dx > map.width() / 2) dx = static_cast<int32_t>(u32(map.width()) - u32(dx));
		dx = magnitude(dx);
		const int32_t dy = magnitude(direct<map::distance_y>(c, map, v.y(), u.y()));
		const int32_t longer = dx > dy ? dx : dy, shorter = dx < dy ? dx : dy;
		const int32_t half = static_cast<int32_t>(u32(static_cast<int32_t>(u32(dy) + u32(dx)) / 2) - u32(shorter) + 1) / 2;
		const auto d = static_cast<int32_t>(u32(longer) - u32(half));
		if (new_distance < d && d > farthest_distance) {
			farthest_distance = d;
			farthest = static_cast<int32_t>(i);
		}
	}
	if (escorters >= static_cast<int32_t>(u.call_virtual(c, Unit::escorts_needed))) {
		if (farthest == -1) return false;
		const Unit dropped = unit(c, id_at(c, e, u32(farthest)));
		direct<set_escortee>(c, dropped, -1);
		direct<set_state>(c, dropped, Unit::fortified);
	}
	return direct<escorters_add>(c, e, id);
}

// It leaves its escortee's escorters (its slot freed, where it is in them
// at all) and escorts the new one where that takes it.
void set_escortee(rc::Cpu& c, Unit u, int32_t id) {
	if (u.escortee() == id) return;
	if (const Unit old = unit(c, u.escortee())) {
		const UnitEscorters e = old.escorters();
		const int32_t self = u.id();
		uint32_t i = 0;
		while (e.first().get() && i < size_of(e) && id_at(c, e, i) != self) ++i;
		if (e.first().get() && i < size_of(e)) {
			set_id(c, e, i, free_slot);
			recount(e);
		}
	}
	u.escortee() = -1;
	if (const Unit escortee = unit(c, id))
		if (direct<add_escorter>(c, escortee, u.id())) u.escortee() = id;
}

// Each escorter is let go, then the slots reset as the vector's calls cut
// them. The zero to grow by is a local 4 below the entry esp.
void release_escorters(rc::Cpu& c, Unit u) {
	const UnitEscorters e = u.escorters();
	for (uint32_t i = 0; e.first().get() && i < size_of(e); ++i) {
		const int32_t other = id_at(c, e, i);
		if (other == free_slot) continue;
		if (const Unit v = unit(c, other)) direct<set_escortee>(c, v, -1);
	}
	reset(c, 4, e, true);
}

// The base's destructor: the animator forgets it, its animation goes, then
// its escorters' record and the DataIO's.
void base_destruct(rc::Cpu& c, Unit u) {
	u.io().vtable() = globals::unit_base_vtable;
	u.item_vtable() = globals::unit_base_item_vtable;
	call_method(c, civ3_animator_forget_unit, globals::animator, {u.addr});
	call_method(c, civ3_unit_animation_release, globals::unit_art, {u.animation().addr});
	u.unknown_1dc() = 0;
	call_method(c, civ3_animation_destruct, u.animation().addr);
	const UnitEscorters e = u.escorters();
	e.io().vtable() = globals::unit_escorters_vtable;
	direct<crt::operator_delete>(c, gaddr<void>(e.first().get()));
	e.first().set(0);
	e.last().set(0);
	e.end().set(0);
	call_method(c, civ3_dataio_destruct, e.addr);
	u.item_vtable() = globals::list_item_vtable;
	call_method(c, civ3_dataio_destruct, u.addr);
}

uint32_t base_delete(rc::Cpu& c, Unit u, int32_t flags) {
	direct<base_destruct>(c, u);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(u.addr));
	return u.addr;
}

// The base item vtable's slot 0, for the list item's place in the unit.
uint32_t base_delete_from_item(rc::Cpu& c, uint32_t item, int32_t flags) {
	return direct<base_delete>(c, Unit(c, item - IdList::item_base), flags);
}

void destruct(rc::Cpu& c, Unit u) {
	u.io().vtable() = globals::unit_vtable;
	u.item_vtable() = globals::unit_item_vtable;
	direct<base_destruct>(c, u);
}

uint32_t delete_unit(rc::Cpu& c, Unit u, int32_t flags) {
	direct<destruct>(c, u);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(u.addr));
	return u.addr;
}

} // namespace civ3::units

CIV3_ADAPTER(unit_escorters_add, civ3::units::escorters_add);
CIV3_ADAPTER(unit_escorters_reset, civ3::units::escorters_reset);
CIV3_ADAPTER(unit_escorters_next, civ3::units::escorters_next);
CIV3_ADAPTER(unit_escorters_any, civ3::units::escorters_any);
CIV3_ADAPTER(unit_escorters_destruct, civ3::units::escorters_destruct);
CIV3_ADAPTER(unit_escorters_delete, civ3::units::escorters_delete);
CIV3_ADAPTER(unit_escorters_record_size, civ3::units::escorters_record_size);
CIV3_ADAPTER(unit_escorters_read, civ3::units::escorters_read);
CIV3_ADAPTER(unit_escorters_write, civ3::units::escorters_write);
CIV3_ADAPTER(unit_has_escorters, civ3::units::has_escorters);
CIV3_ADAPTER(unit_add_escorter, civ3::units::add_escorter);
CIV3_ADAPTER(unit_set_escortee, civ3::units::set_escortee);
CIV3_ADAPTER(unit_release_escorters, civ3::units::release_escorters);
CIV3_ADAPTER(unit_base_destruct, civ3::units::base_destruct);
CIV3_ADAPTER(unit_base_delete, civ3::units::base_delete);
CIV3_ADAPTER(unit_base_delete_from_item, civ3::units::base_delete_from_item);
CIV3_ADAPTER(unit_destruct, civ3::units::destruct);
CIV3_ADAPTER(unit_delete, civ3::units::delete_unit);
