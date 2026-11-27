// The right-click menu's units (civ3/include/civ3/ui/main_screen.h,
// MenuUnitItem): an item made of a unit, its copy, and their order in the
// menu.

#include "civ3/engine/files.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/labels.h"
#include "civ3/game/scenario.h"
#include "civ3/source_literals.h"
#include "civ3/ui/source_literals.h"
#include "civ3/crt/runtime.h"
#include "civ3/crt/strings.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/experience.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/unit.h"
#include "civ3/guest/override.h"
#include "civ3/ui/main_screen.h"

#include "civ3/engine/native/text_fields.h"
#include "civ3/game/clamp.h"
#include "civ3/guest/bytes.h"

namespace civ3::ui {

namespace {

CIV3_GLOBAL(menu_items, menu_unit_items, MenuUnitItems);

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

biq::UnitType type_of(int32_t type) {
	return civ3::the_scenario().unit_types()[u32(type)];
}

// The unit's army or transport, by the unit list's look-up, or none.
Unit container_of(Unit u) { return Unit(the_unit_list().object(u.container()).as<Unit>()); }

gaddr<char> name_of(Unit u) { return u.name().bytes()[0] ? u.name().ptr() : type_of(u.type()).name().ptr(); }

// strcmp's sign of two guest strings.
int32_t compare_text(gaddr<char> a, gaddr<char> b) {
	const Bytes left(a), right(b);
	for (uint32_t i = 0;; ++i) {
		const uint8_t x = left.at<uint8_t>(i), y = right.at<uint8_t>(i);
		if (x != y) return x < y ? -1 : 1;
		if (!x) return 0;
	}
}

// The debug bits (Game::debug_bits) that a network game clears, and the one
// that shows everything (as unit_move.cpp's).
constexpr uint32_t network_cleared = 0x0c, reveal_all = 0x08;

// Text appended to the temporary string, as strcat does.
void append(gaddr<const char> text) {
	const Bytes buffer = civ3::bytes_of(civ3::temp_str()), source(text);
	uint32_t end = static_cast<uint32_t>(buffer.str().size());
	for (uint32_t i = 0;; ++i, ++end) {
		const uint8_t b = source.at<uint8_t>(i);
		buffer.at<uint8_t>(end) = b;
		if (!b) break;
	}
}

gaddr<char> label(uint32_t at) {
	return engine::text_buffer_check_ptr(the_text_buffer(), text_labels()[at / sizeof(uint32_t)].get());
}

} // namespace

uint32_t unit_is_military_leader(Unit u) {
	// A leader's type (ability 0x13), of the unit or its army's type, and the
	// leader's kind.
	const int32_t army = units::army_type(u);
	bool leader;
	if (army != -1)
		leader = biq::unit_type::has_ability(type_of(u.type()), 0x13) ||
		         biq::unit_type::has_ability(type_of(army), 0x13);
	else
		leader = biq::unit_type::has_ability(type_of(u.type()), 0x13);
	return leader && (u.leader_kind() & Unit::military_leader) ? 1 : 0;
}

void menu_unit_item_construct(MenuUnitItem self, Unit u) {
	self.unit() = u;
	self.depth() = 0;
	self.in_army() = 0;
	self.colored() = 0;
	self.idle() = 1;
	if (!u) return;
	if (units::has_ability(u, 0xd)) self.colored() = 1;
	self.idle() = u.state() == 0;
	// The containers it is in, one in another, and whether one is an army
	// (ability 0x12).
	for (Unit in = container_of(u); in; in = container_of(in)) {
		if (units::has_ability(in, 0x12)) self.in_army() = 1;
		self.depth() += 1;
	}
}

MenuUnitItem menu_unit_item_assign(MenuUnitItem self, MenuUnitItem from) {
	self.unit() = from.unit().get();
	self.depth() = from.depth().get();
	self.in_army() = from.in_army().get();
	self.colored() = from.colored().get();
	self.idle() = from.idle().get();
	return self;
}

uint8_t menu_units_before(Unit first, Unit second) {
	Unit a = first, b = second;
	// main_screen_open_right_click_menu builds items from the unit list.
	// menu_unit_item_before handles the blank item before comparing units.
	// Great leaders first, military then scientific, then the units of
	// ability 0xd [guess: the item drawn coloured]; units in containers by
	// their outermost ones that differ, a container before what it holds.
	for (;;) {
		if (unit_is_military_leader(b)) return 1;
		if (unit_is_military_leader(a)) return 0;
		if (civ3::units::is_scientific_leader(b)) return 1;
		if (civ3::units::is_scientific_leader(a)) return 0;
		if (units::has_ability(b, 0xd)) return 1;
		if (units::has_ability(a, 0xd)) return 0;
		const Unit outer_a = container_of(a), outer_b = container_of(b);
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
	const int32_t class_a = type_of(a.type()).unit_class(), class_b = type_of(b.type()).unit_class();
	if (class_a != class_b) {
		if (class_b == 2) return 1;
		if (class_a == 2) return 0;
		if (class_b == 0) return 1;
		if (class_a == 0) return 0;
		if (class_b == 1) return 1;
		if (class_a == 1) return 0;
		return b.id() > a.id();
	}
	const int32_t by_name = compare_text(name_of(b), name_of(a));
	if (by_name > 0) return 0;
	if (by_name < 0) return 1;
	if (b.experience() > a.experience()) return 1;
	{
		const int32_t carried_a = units::carried_count(a);
		if (units::carried_count(b) > carried_a) return 1;
	}
	const int32_t carried_a = units::carried_count(a);
	if (units::carried_count(b) < carried_a) return 0;
	return b.id() > a.id();
}

uint8_t menu_unit_item_before(MenuUnitItem self, MenuUnitItem other) {
	if (!self.unit()) return 1;
	if (!other.unit()) return 0;
	return menu_units_before(*self.unit(), *other.unit());
}

namespace {

// An item's fields copied: its padding is nothing's. The original copies it
// with the dword at 8, from a blank item of its caller's frame that nothing
// set (main_screen_open_right_click_menu's).
void copy_item(MenuUnitItem to, MenuUnitItem from) {
	to.unit() = from.unit().get();
	to.depth() = from.depth().get();
	to.in_army() = from.in_army().get();
	to.colored() = from.colored().get();
	to.idle() = from.idle().get();
}

uint32_t item_count(MenuUnitItems v) {
	return v.first() ? static_cast<uint32_t>(v.last().get().elements_since(v.first().get())) : 0;
}

} // namespace

MenuUnitItems menu_unit_items_construct(MenuUnitItems self) {
	// Room for 0x400 items, as the original's insert of that many into the
	// empty list makes, each of no unit.
	constexpr uint32_t n = 0x400;
	// The list's allocator (an empty class's byte) and each item's padding
	// after `idle`, which the original copies from bytes of its frame that
	// nothing set (the allocator's and its inserted item's): nothing reads
	// them, and the shadow check is told of them.

	self.allocator() = 0;

	self.first().set(nullptr);
	self.last() = nullptr;
	self.end() = nullptr;
	const gaddr<MenuUnitItem> room = crt::operator_new(n * MenuUnitItem::size).as<MenuUnitItem>();
	for (uint32_t k = 0; k < n; ++k) {
		const MenuUnitItem item(room.plus(static_cast<int32_t>(k)));
		item.unit() = nullptr;
		item.depth() = 0;
		item.in_army() = 0;
		item.colored() = 0;
		item.idle() = 1;

	}
	// The old room freed, which an empty list has none of.
	crt::operator_delete(self.first().get());
	self.first().set(room);
	self.last() = room.plus(static_cast<int32_t>(n));
	self.end() = self.last().get();
	return self;
}

uint32_t menu_unit_items_destroy() {
	const MenuUnitItems self = menu_items();
	crt::operator_delete(self.first().get());
	self.first().set(nullptr);
	self.last() = nullptr;
	self.end() = nullptr;
	return 0;
}

gaddr<MenuUnitItem> menu_unit_items_erase(MenuUnitItems self, gaddr<MenuUnitItem> from, gaddr<MenuUnitItem> to) {
	gaddr<MenuUnitItem> at = from;
	for (gaddr<MenuUnitItem> k = to; k != self.last(); k = k.plus(1), at = at.plus(1))
		copy_item(MenuUnitItem(at), MenuUnitItem(k));
	self.last() = at;
	return from;
}

void menu_unit_items_resize(MenuUnitItems self, uint32_t n, MenuUnitItem value) {
	const uint32_t size = item_count(self);
	if (n <= size) {
		if (self.first() && n < size) self.last() = self.first()[n];
		return;
	}
	const uint32_t more = n - size;
	gaddr<MenuUnitItem> at = self.last();
	if (static_cast<uint32_t>(self.end().get().elements_since(self.last())) < more) {
		// Grown to its size plus the larger of its size and the items added.
		const uint32_t grown = size + (self.first() && size > more ? size : more);
		const gaddr<MenuUnitItem> room =
			crt::operator_new(static_cast<int32_t>(grown) < 0 ? 0 : grown * MenuUnitItem::size).as<MenuUnitItem>();
		at = room;
		for (gaddr<MenuUnitItem> k = self.first().get(); k != self.last(); k = k.plus(1), at = at.plus(1)) {
			copy_item(MenuUnitItem(at), MenuUnitItem(k));

		}
		crt::operator_delete(self.first().get());
		self.first().set(room);
		self.end() = room.plus(static_cast<int32_t>(grown));
	}
	for (uint32_t k = 0; k < more; ++k, at = at.plus(1)) {
		copy_item(MenuUnitItem(at), value);

	}
	self.last() = at;
}

void menu_unit_item_write_text(MenuUnitItem self) {
	uint8_t digits_storage[0x104]{};
	// The item's line in the temporary string: indented by its depth; for
	// the screen player's unit its orders' label (not in an army) and its
	// race's adjective where another player's; for another's its owner, a
	// barbarian's its tribe; then its experience, its hit points (not in an
	// army), its name, its container's, and its strengths and moves. The
	// frame's number text is where the original has it; its calls go at
	// their depths in it, which change as it pushes and pops ebp.
	const gaddr<char> digits = civ3::local_view<uint8_t[0x104]>(digits_storage).ptr().as<char>();
	const auto number = [&](int32_t v) {
		crt::write_decimal(digits.as<char>(), v);
		append(digits);
	};
	civ3::temp_str().bytes()[0] = 0;
	for (int32_t k = 0; k < self.depth(); ++k) append(::civ3::source_literals::str_indent.ptr());
	const Unit u(self.unit());
	const int32_t screen = civ3::the_main_screen().screen_player().get();
	const auto army = [&]() { return civ3::units::containing_army(u) != 0; };
	const auto multiplayer = [&]() { return static_cast<uint8_t>(civ3::net::is_multiplayer()) != 0; };
	const Game game = the_game();
	if (u.owner() == screen) {
		if (!army()) append(label(u.state() == Unit::fortified ? 0x400 : 0x3fc));
		if (u.race() != player(u32(static_cast<uint32_t>(civ3::the_main_screen().screen_player().get()))).race()) {
			const biq::Civilization civ = civ3::the_scenario().civilizations()[u32(u.race())];
			const uint32_t of = static_cast<uint32_t>(civ3::biq::civilization::player(civ));
			append(::civ3::source_literals::str_space.ptr());
			append(::civ3::source_literals::str_open_paren.ptr());
			append(civ3::players::civ_adjective(player(of)));
			append(::civ3::source_literals::str_close_paren.ptr());
		}
	} else if (u.owner() == 0) {
		const biq::Civilization barbarians = civ3::the_scenario().civilizations()[0];
		append(barbarians.city_names()[u32(u.barbarian_tribe())].text().ptr());
	} else {
		// A unit of ability 0x11 [guess: one that hides its owner] shows its
		// owner only where the debug bits reveal all, which a network game
		// clears.
		bool shown = true;
		if (civ3::units::has_ability(u, 0x11) && screen != -1 && screen != 0) {
			if (multiplayer()) game.debug_bits() = game.debug_bits() & ~network_cleared;
			shown = (game.debug_bits() & reveal_all) == reveal_all;
		}
		if (shown) {
			// Where the screen player sees the tile, the label before it. The
			// four masks are kept in the frame where the original keeps them.
			const int32_t x = u.x(), y = u.y();

			civ3::storage_t<uint32_t> v2_storage{};
			civ3::storage_t<uint32_t> v1_storage{};
			civ3::storage_t<uint32_t> v0_storage{};
			Local<uint32_t> v0 = civ3::local_view<uint32_t>(v0_storage), v1 = civ3::local_view<uint32_t>(v1_storage),
			    v2 = civ3::local_view<uint32_t>(v2_storage);
			v0 = civ3::map::tile_at(x, y).visible()[0];
			v1 = civ3::map::tile_at(x, y).visible()[1];
			v2 = civ3::map::tile_at(x, y).visible()[2];
			const uint32_t recon = civ3::map::tile_at(x, y).visible_by_recon();
			const uint32_t bit = 1u << (player(u32(screen)).id() & 0x1f);
			if ((recon | v2.get() | v1.get() | v0.get()) & bit) {
				append(label(0x404));
				append(::civ3::source_literals::str_space.ptr());
			}
			append(civ3::players::civ_formal_name(player(u32(u.owner()))));
			append(::civ3::source_literals::str_comma.ptr());
		}
	}
	append(::civ3::source_literals::str_space.ptr());
	if (civ3::units::attack_strength(u) > 0 ||
	    civ3::units::defence_strength(u) > 0) {
		append(civ3::the_scenario().experience()[u32(u.experience())].name().ptr());
		if (u.status() & Unit::made_leader) append(::civ3::source_literals::str_star.ptr());
		append(::civ3::source_literals::str_space.ptr());
		if (!army()) {
			append(::civ3::source_literals::str_open_paren.ptr());
			// The clamp's bounds are pushed before the hit points are asked.
			const int32_t most = civ3::units::max_hit_points(u);
			const int32_t left = clamp_int(most - u.damage(), 0, 9999);
			number(left);
			append(::civ3::source_literals::str_slash.ptr());
			number(civ3::units::max_hit_points(u));
			append(::civ3::source_literals::str_close_paren.ptr());
			append(::civ3::source_literals::str_space.ptr());
		}
	}
	append(name_of(u));
	append(::civ3::source_literals::str_space.ptr());
	if (const Unit in = container_of(u)) {
		append(label(0x304));
		append(::civ3::source_literals::str_space.ptr());
		append(name_of(in));
		append(::civ3::source_literals::str_space.ptr());
	}
	append(::civ3::source_literals::str_open_paren.ptr());
	number(civ3::units::attack_strength(u));
	const biq::UnitType type = type_of(u.type());
	if (type.bombard_strength() > 0) {
		append(::civ3::source_literals::str_open_paren.ptr());
		number(type.bombard_strength());
		append(::civ3::source_literals::str_close_paren.ptr());
	}
	append(::civ3::source_literals::str_dot.ptr());
	number(civ3::units::defence_strength(u));
	// Its moves, but for an immobile unit or one in an army: those left of
	// the screen player's, and its most, in whole moves.
	if (!civ3::units::has_ability(u, static_cast<int32_t>(biq::UnitType::immobile)) && !army()) {
		append(::civ3::source_literals::str_dot.ptr());
		if (u.owner() == civ3::the_main_screen().screen_player().get()) {
			const int32_t used = u.moves_used();
			const int32_t left = civ3::units::max_move_points(u) - used;
			const int32_t now = left < 0 ? 0 : left > 9999 ? 9999 : left;
			const int32_t rate = static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario().rules().road_movement_rate().get()));
			number((rate + now - 1) / rate);
			append(::civ3::source_literals::str_slash.ptr());
		}
		const int32_t rate = static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario().rules().road_movement_rate().get()));
		number(civ3::units::max_move_points(u) / rate);
	}
	append(::civ3::source_literals::str_close_paren.ptr());
	// The debug bits cleared again where the game turned out to be a network
	// one between two asks [guess: a leftover of an inlined check].
	if (!multiplayer() && multiplayer()) game.debug_bits() = game.debug_bits() & ~network_cleared;
}

} // namespace civ3::ui

