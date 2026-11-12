// The right-click menu's units (civ3/include/civ3/ui/main_screen.h,
// MenuUnitItem): an item made of a unit, its copy, and their order in the
// menu.

#include "civ3/crt/runtime.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/id_list.h"
#include "civ3/game/unit.h"
#include "civ3/override.h"
#include "civ3/ui/main_screen.h"

CIV3_RECOMPILED(unit_is_scientific_leader);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

biq::UnitType type_of(rc::Cpu& c, int32_t type) {
	return Ptr<biq::UnitType>(c.mem, globals::scenario_unit_types)[u32(type)];
}

// The unit's army or transport, by the unit list's look-up, or none.
Unit container_of(rc::Cpu& c, Unit u) { return Unit(c, the_unit_list(c).object(u.container())); }

uint32_t name_of(rc::Cpu& c, Unit u) { return rc::rd8(c.mem, u.name().addr) ? u.name().addr : type_of(c, u.type()).name().addr; }

// strcmp's sign of two guest strings.
int32_t compare_text(const rc::Cpu& c, uint32_t a, uint32_t b) {
	for (;; ++a, ++b) {
		const uint8_t x = rc::rd8(c.mem, a), y = rc::rd8(c.mem, b);
		if (x != y) return x < y ? -1 : 1;
		if (!x) return 0;
	}
}

} // namespace

uint32_t unit_is_military_leader(rc::Cpu& c, Unit u) {
	// A leader's type (ability 0x13), of the unit or its army's type, and the
	// leader's kind.
	const int32_t army = direct<units::army_type>(c, u);
	bool leader;
	if (army != -1)
		leader = direct<biq::unit_type::has_ability>(c, type_of(c, u.type()), 0x13) ||
		         direct<biq::unit_type::has_ability>(c, type_of(c, army), 0x13);
	else
		leader = direct<biq::unit_type::has_ability>(c, type_of(c, u.type()), 0x13);
	return leader && (u.leader_kind() & Unit::military_leader) ? 1 : 0;
}

void menu_unit_item_construct(rc::Cpu& c, MenuUnitItem self, Unit u) {
	self.unit() = u.addr;
	self.depth() = 0;
	self.in_army() = 0;
	self.colored() = 0;
	self.idle() = 1;
	if (!u) return;
	if (direct<units::has_ability>(c, u, 0xd)) self.colored() = 1;
	self.idle() = u.state() == 0;
	// The containers it is in, one in another, and whether one is an army
	// (ability 0x12).
	for (Unit in = container_of(c, u); in; in = container_of(c, in)) {
		if (direct<units::has_ability>(c, in, 0x12)) self.in_army() = 1;
		self.depth() += 1;
	}
}

uint32_t menu_unit_item_assign(rc::Cpu&, MenuUnitItem self, MenuUnitItem from) {
	self.unit() = from.unit().get();
	self.depth() = from.depth().get();
	self.in_army() = from.in_army().get();
	self.colored() = from.colored().get();
	self.idle() = from.idle().get();
	return self.addr;
}

uint8_t menu_units_before(rc::Cpu& c, uint32_t first, uint32_t second) {
	Unit a(c, first), b(c, second);
	// Great leaders first, military then scientific, then the units of
	// ability 0xd [guess: the item drawn coloured]; units in containers by
	// their outermost ones that differ, a container before what it holds.
	for (;;) {
		if (a.addr == 1) return 1;
		if (b.addr == 1) return 0;
		if (direct<unit_is_military_leader>(c, b)) return 1;
		if (direct<unit_is_military_leader>(c, a)) return 0;
		if (static_cast<uint8_t>(call_method(c, civ3_unit_is_scientific_leader, b.addr))) return 1;
		if (static_cast<uint8_t>(call_method(c, civ3_unit_is_scientific_leader, a.addr))) return 0;
		if (direct<units::has_ability>(c, b, 0xd)) return 1;
		if (direct<units::has_ability>(c, a, 0xd)) return 0;
		const Unit outer_a = container_of(c, a), outer_b = container_of(c, b);
		if (outer_b) {
			if (outer_a) {
				if (outer_a == outer_b) break;
				b = outer_b;
				a = outer_a;
			} else {
				if (outer_b == a) return 0;
				b = outer_b;
			}
		} else {
			if (!outer_a) break;
			if (outer_a == b) return 1;
			a = outer_a;
		}
	}
	// Of one container or none: by class, sea before air before land
	// [guess: 1 and 0], then by name, experience, units carried and id.
	const int32_t class_a = type_of(c, a.type()).unit_class(), class_b = type_of(c, b.type()).unit_class();
	if (class_a != class_b) {
		if (class_b == 2) return 1;
		if (class_a == 2) return 0;
		if (class_b == 0) return 1;
		if (class_a == 0) return 0;
		if (class_b == 1) return 1;
		if (class_a == 1) return 0;
		return b.id() > a.id();
	}
	const int32_t by_name = compare_text(c, name_of(c, b), name_of(c, a));
	if (by_name > 0) return 0;
	if (by_name < 0) return 1;
	if (b.experience() > a.experience()) return 1;
	{
		const int32_t carried_a = direct<units::carried_count>(c, a);
		if (direct<units::carried_count>(c, b) > carried_a) return 1;
	}
	const int32_t carried_a = direct<units::carried_count>(c, a);
	if (direct<units::carried_count>(c, b) < carried_a) return 0;
	return b.id() > a.id();
}

uint8_t menu_unit_item_before(rc::Cpu& c, MenuUnitItem self, MenuUnitItem other) {
	if (!self.unit()) return 1;
	if (!other.unit()) return 0;
	return direct<menu_units_before>(c, self.unit().get(), other.unit().get());
}

namespace {

// An item's fields copied: its padding (0xb) is nothing's.
void copy_item(MenuUnitItem to, MenuUnitItem from) {
	to.unit() = from.unit().get();
	to.depth() = from.depth().get();
	to.in_army() = from.in_army().get();
	to.colored() = from.colored().get();
	to.idle() = from.idle().get();
}

uint32_t item_count(MenuUnitItems v) { return v.first() ? (v.last() - v.first()) / MenuUnitItem::size : 0; }

} // namespace

MenuUnitItems menu_unit_items_construct(rc::Cpu& c, MenuUnitItems self) {
	// Room for 0x400 items, as the original's insert of that many into the
	// empty list makes, each of no unit.
	constexpr uint32_t n = 0x400;
	self.allocator() = 0;
	self.first() = 0;
	self.last() = 0;
	self.end() = 0;
	const uint32_t room = direct<crt::operator_new>(c, n * MenuUnitItem::size).addr;
	for (uint32_t k = 0; k < n; ++k) {
		const MenuUnitItem item(c, room + k * MenuUnitItem::size);
		item.unit() = 0;
		item.depth() = 0;
		item.in_army() = 0;
		item.colored() = 0;
		item.idle() = 1;
	}
	// The old room freed, which an empty list has none of.
	direct<crt::operator_delete>(c, gaddr<void>(self.first().get()));
	self.first() = room;
	self.last() = room + n * MenuUnitItem::size;
	self.end() = self.last().get();
	return self;
}

uint32_t menu_unit_items_destroy(rc::Cpu& c) {
	const MenuUnitItems self(c, globals::menu_unit_items);
	direct<crt::operator_delete>(c, gaddr<void>(self.first().get()));
	self.first() = 0;
	self.last() = 0;
	self.end() = 0;
	return 0;
}

uint32_t menu_unit_items_erase(rc::Cpu& c, MenuUnitItems self, uint32_t from, uint32_t to) {
	uint32_t at = from;
	for (uint32_t k = to; k != self.last(); k += MenuUnitItem::size, at += MenuUnitItem::size)
		copy_item(MenuUnitItem(c, at), MenuUnitItem(c, k));
	self.last() = at;
	return from;
}

void menu_unit_items_resize(rc::Cpu& c, MenuUnitItems self, uint32_t n, MenuUnitItem value) {
	const uint32_t size = item_count(self);
	if (n <= size) {
		if (self.first() && n < size) self.last() = self.first() + n * MenuUnitItem::size;
		return;
	}
	const uint32_t more = n - size;
	uint32_t at = self.last();
	if ((self.end() - self.last()) / MenuUnitItem::size < more) {
		// Grown to its size plus the larger of its size and the items added.
		const uint32_t grown = size + (self.first() && size > more ? size : more);
		const uint32_t room = direct<crt::operator_new>(c, static_cast<int32_t>(grown) < 0 ? 0 : grown * MenuUnitItem::size).addr;
		at = room;
		for (uint32_t k = self.first(); k != self.last(); k += MenuUnitItem::size, at += MenuUnitItem::size)
			copy_item(MenuUnitItem(c, at), MenuUnitItem(c, k));
		direct<crt::operator_delete>(c, gaddr<void>(self.first().get()));
		self.first() = room;
		self.end() = room + grown * MenuUnitItem::size;
	}
	for (uint32_t k = 0; k < more; ++k, at += MenuUnitItem::size) copy_item(MenuUnitItem(c, at), value);
	self.last() = at;
}

} // namespace civ3::ui

CIV3_ADAPTER(unit_is_military_leader, civ3::ui::unit_is_military_leader);
CIV3_ADAPTER(menu_unit_item_construct, civ3::ui::menu_unit_item_construct);
CIV3_ADAPTER(menu_unit_item_assign, civ3::ui::menu_unit_item_assign);
CIV3_ADAPTER(menu_units_before, civ3::ui::menu_units_before);
CIV3_ADAPTER(menu_unit_item_before, civ3::ui::menu_unit_item_before);
CIV3_ADAPTER(menu_unit_items_construct, civ3::ui::menu_unit_items_construct);
CIV3_ADAPTER(menu_unit_items_destroy, civ3::ui::menu_unit_items_destroy);
CIV3_ADAPTER(menu_unit_items_erase, civ3::ui::menu_unit_items_erase);
CIV3_ADAPTER(menu_unit_items_resize, civ3::ui::menu_unit_items_resize);
