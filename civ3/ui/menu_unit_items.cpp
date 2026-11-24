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

biq::UnitType type_of(rc::Cpu& c, int32_t type) {
	return civ3::the_scenario(c).unit_types()[u32(type)];
}

// The unit's army or transport, by the unit list's look-up, or none.
Unit container_of(rc::Cpu& c, Unit u) { return Unit(c, the_unit_list(c).object(u.container())); }

uint32_t name_of(rc::Cpu& c, Unit u) { return u.name().bytes()[0] ? u.name().addr : type_of(c, u.type()).name().addr; }

// strcmp's sign of two guest strings.
int32_t compare_text(const rc::Cpu& c, uint32_t a, uint32_t b) {
	const Bytes left(c, a), right(c, b);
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
void append(rc::Cpu& c, uint32_t text) {
	const Bytes buffer(c, civ3::temp_str(c).addr), source(c, text);
	uint32_t end = static_cast<uint32_t>(buffer.str().size());
	for (uint32_t i = 0;; ++i, ++end) {
		const uint8_t b = source.at<uint8_t>(i);
		buffer.at<uint8_t>(end) = b;
		if (!b) break;
	}
}

uint32_t label(rc::Cpu& c, uint32_t depth, uint32_t at) {
	return direct_at<engine::text_buffer_check_ptr>(c, depth, the_text_buffer(c), text_labels(c)[at / sizeof(uint32_t)].get()).addr;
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
		if (civ3::direct<civ3::units::is_scientific_leader>(c, civ3::Unit(c, b.addr))) return 1;
		if (civ3::direct<civ3::units::is_scientific_leader>(c, civ3::Unit(c, a.addr))) return 0;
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

// An item's fields copied: its padding is nothing's. The original copies it
// with the dword at 8, from a blank item of its caller's frame that nothing
// set (main_screen_open_right_click_menu's).
constexpr uint32_t padding_at = 0xb;
void copy_item(MenuUnitItem to, MenuUnitItem from) {
	to.unit() = from.unit().get();
	to.depth() = from.depth().get();
	to.in_army() = from.in_army().get();
	to.colored() = from.colored().get();
	to.idle() = from.idle().get();
}

uint32_t item_count(MenuUnitItems v) { return v.first() ? (v.last() - v.first().get()) / MenuUnitItem::size : 0; }

} // namespace

MenuUnitItems menu_unit_items_construct(rc::Cpu& c, MenuUnitItems self) {
	// Room for 0x400 items, as the original's insert of that many into the
	// empty list makes, each of no unit.
	constexpr uint32_t n = 0x400;
	// The list's allocator (an empty class's byte) and each item's padding
	// after `idle`, which the original copies from bytes of its frame that
	// nothing set (the allocator's and its inserted item's): nothing reads
	// them, and the shadow check is told of them.
	constexpr uint32_t padding = 0xb;
	self.allocator() = 0;
	dead_stack_copied(c, self.addr, 1);
	self.first().set(0);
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
		dead_stack_copied(c, item.addr + padding, 1);
	}
	// The old room freed, which an empty list has none of.
	direct<crt::operator_delete>(c, gaddr<void>(self.first().get()));
	self.first().set(room);
	self.last() = room + n * MenuUnitItem::size;
	self.end() = self.last().get();
	return self;
}

uint32_t menu_unit_items_destroy(rc::Cpu& c) {
	const MenuUnitItems self = menu_items(c);
	direct<crt::operator_delete>(c, gaddr<void>(self.first().get()));
	self.first().set(0);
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
		if (self.first() && n < size) self.last() = self.first()[n].addr;
		return;
	}
	const uint32_t more = n - size;
	uint32_t at = self.last();
	if ((self.end() - self.last()) / MenuUnitItem::size < more) {
		// Grown to its size plus the larger of its size and the items added.
		const uint32_t grown = size + (self.first() && size > more ? size : more);
		const uint32_t room = direct<crt::operator_new>(c, static_cast<int32_t>(grown) < 0 ? 0 : grown * MenuUnitItem::size).addr;
		at = room;
		for (uint32_t k = self.first().get(); k != self.last(); k += MenuUnitItem::size, at += MenuUnitItem::size) {
			copy_item(MenuUnitItem(c, at), MenuUnitItem(c, k));
			civ3::dead_stack_copied(c, at + padding_at, 1);
		}
		direct<crt::operator_delete>(c, gaddr<void>(self.first().get()));
		self.first().set(room);
		self.end() = room + grown * MenuUnitItem::size;
	}
	for (uint32_t k = 0; k < more; ++k, at += MenuUnitItem::size) {
		copy_item(MenuUnitItem(c, at), value);
		civ3::dead_stack_copied(c, at + padding_at, 1);
	}
	self.last() = at;
}

void menu_unit_item_write_text(rc::Cpu& c, MenuUnitItem self) {
	// The item's line in the temporary string: indented by its depth; for
	// the screen player's unit its orders' label (not in an army) and its
	// race's adjective where another player's; for another's its owner, a
	// barbarian's its tribe; then its experience, its hit points (not in an
	// army), its name, its container's, and its strengths and moves. The
	// frame's number text is where the original has it; its calls go at
	// their depths in it, which change as it pushes and pops ebp.
	constexpr uint32_t depth = 0x6c, later = 0x68;
	const uint32_t digits = Frame(c).local<uint8_t>(0x50).addr;
	const auto number = [&](int32_t v) {
		crt::write_decimal(c, digits, v);
		append(c, digits);
	};
	civ3::temp_str(c).bytes()[0] = 0;
	for (int32_t k = 0; k < self.depth(); ++k) append(c, ::civ3::source_literals::str_indent.ptr().addr);
	const Unit u(c, self.unit());
	const int32_t screen = civ3::the_main_screen(c).screen_player().get();
	const auto army = [&](uint32_t at) { return civ3::direct_at<civ3::units::containing_army>(c, at,
		civ3::Unit(c, u.addr)).addr != 0; };
	const auto multiplayer = [&](uint32_t at) { return static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c,
		at)) != 0; };
	const Game game = the_game(c);
	if (u.owner() == screen) {
		if (!army(depth)) append(c, label(c, depth, u.state() == Unit::fortified ? 0x400 : 0x3fc));
		if (u.race() != player(c, u32(static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get()))).race()) {
			const biq::Civilization civ = civ3::the_scenario(c).civilizations()[u32(u.race())];
			const uint32_t of = static_cast<uint32_t>(civ3::direct_at<civ3::biq::civilization::player>(c, depth,
				civ3::biq::Civilization(c, civ.addr)));
			append(c, ::civ3::source_literals::str_space.ptr().addr);
			append(c, ::civ3::source_literals::str_open_paren.ptr().addr);
			append(c, civ3::direct_at<civ3::players::civ_adjective>(c, depth, civ3::Player(c, player(c, of).addr)).addr);
			append(c, ::civ3::source_literals::str_close_paren.ptr().addr);
		}
	} else if (u.owner() == 0) {
		const biq::Civilization barbarians = civ3::the_scenario(c).civilizations()[0];
		append(c, barbarians.city_names()[u32(u.barbarian_tribe())].text().addr);
	} else {
		// A unit of ability 0x11 [guess: one that hides its owner] shows its
		// owner only where the debug bits reveal all, which a network game
		// clears.
		bool shown = true;
		if (civ3::direct_at<civ3::units::has_ability>(c, depth, civ3::Unit(c, u.addr), 0x11) && screen != -1 && screen != 0) {
			if (multiplayer(depth)) game.debug_bits() = game.debug_bits() & ~network_cleared;
			shown = (game.debug_bits() & reveal_all) == reveal_all;
		}
		if (shown) {
			// Where the screen player sees the tile, the label before it. The
			// four masks are kept in the frame where the original keeps them.
			const int32_t x = u.x(), y = u.y();
			const Frame frame(c);
			Local<uint32_t> v0 = frame.local<uint32_t>(0x54), v1 = frame.local<uint32_t>(0x58),
			    v2 = frame.local<uint32_t>(0x5c);
			v0 = Tile(c, civ3::direct_at<civ3::map::tile_at>(c, depth, x, y).addr).visible()[0];
			v1 = Tile(c, civ3::direct_at<civ3::map::tile_at>(c, depth + 8, x, y).addr).visible()[1];
			v2 = Tile(c, civ3::direct_at<civ3::map::tile_at>(c, depth + 0x10, x, y).addr).visible()[2];
			const uint32_t recon = Tile(c, civ3::direct_at<civ3::map::tile_at>(c, depth + 0x18, x, y).addr).visible_by_recon();
			const uint32_t bit = 1u << (player(c, u32(screen)).id() & 0x1f);
			if ((recon | v2.get() | v1.get() | v0.get()) & bit) {
				append(c, label(c, depth, 0x404));
				append(c, ::civ3::source_literals::str_space.ptr().addr);
			}
			append(c, civ3::direct_at<civ3::players::civ_formal_name>(c, depth,
				civ3::Player(c, player(c, u32(u.owner())).addr)).addr);
			append(c, ::civ3::source_literals::str_comma.ptr().addr);
		}
	}
	append(c, ::civ3::source_literals::str_space.ptr().addr);
	if (civ3::direct_at<civ3::units::attack_strength>(c, depth, civ3::Unit(c, u.addr)) > 0 ||
	    civ3::direct_at<civ3::units::defence_strength>(c, depth, civ3::Unit(c, u.addr)) > 0) {
		append(c, civ3::the_scenario(c).experience()[u32(u.experience())].name().addr);
		if (u.status() & Unit::made_leader) append(c, ::civ3::source_literals::str_star.ptr().addr);
		append(c, ::civ3::source_literals::str_space.ptr().addr);
		if (!army(depth)) {
			append(c, ::civ3::source_literals::str_open_paren.ptr().addr);
			// The clamp's bounds are pushed before the hit points are asked.
			const int32_t most = civ3::direct_at<civ3::units::max_hit_points>(c, depth + 8,
				civ3::Unit(c, u.addr));
			const int32_t left = direct_at<clamp_int>(c, depth, most - u.damage(), 0, 9999);
			number(left);
			append(c, ::civ3::source_literals::str_slash.ptr().addr);
			number(civ3::direct_at<civ3::units::max_hit_points>(c, depth,
				civ3::Unit(c, u.addr)));
			append(c, ::civ3::source_literals::str_close_paren.ptr().addr);
			append(c, ::civ3::source_literals::str_space.ptr().addr);
		}
	}
	append(c, name_of(c, u));
	append(c, ::civ3::source_literals::str_space.ptr().addr);
	if (const Unit in = container_of(c, u)) {
		append(c, label(c, depth, 0x304));
		append(c, ::civ3::source_literals::str_space.ptr().addr);
		append(c, name_of(c, in));
		append(c, ::civ3::source_literals::str_space.ptr().addr);
	}
	append(c, ::civ3::source_literals::str_open_paren.ptr().addr);
	number(civ3::direct_at<civ3::units::attack_strength>(c, depth, civ3::Unit(c, u.addr)));
	const biq::UnitType type = type_of(c, u.type());
	if (type.bombard_strength() > 0) {
		append(c, ::civ3::source_literals::str_open_paren.ptr().addr);
		number(type.bombard_strength());
		append(c, ::civ3::source_literals::str_close_paren.ptr().addr);
	}
	append(c, ::civ3::source_literals::str_dot.ptr().addr);
	number(civ3::direct_at<civ3::units::defence_strength>(c, later, civ3::Unit(c, u.addr)));
	// Its moves, but for an immobile unit or one in an army: those left of
	// the screen player's, and its most, in whole moves.
	if (!civ3::direct_at<civ3::units::has_ability>(c, later, civ3::Unit(c, u.addr),
		static_cast<int32_t>(biq::UnitType::immobile)) && !army(later)) {
		append(c, ::civ3::source_literals::str_dot.ptr().addr);
		if (u.owner() == civ3::the_main_screen(c).screen_player().get()) {
			const int32_t used = u.moves_used();
			const int32_t left = civ3::direct_at<civ3::units::max_move_points>(c, later,
				civ3::Unit(c, u.addr)) - used;
			const int32_t now = left < 0 ? 0 : left > 9999 ? 9999 : left;
			const int32_t rate = static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario(c).rules().road_movement_rate().get()));
			number((rate + now - 1) / rate);
			append(c, ::civ3::source_literals::str_slash.ptr().addr);
		}
		const int32_t rate = static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario(c).rules().road_movement_rate().get()));
		number(civ3::direct_at<civ3::units::max_move_points>(c, later, civ3::Unit(c, u.addr)) / rate);
	}
	append(c, ::civ3::source_literals::str_close_paren.ptr().addr);
	// The debug bits cleared again where the game turned out to be a network
	// one between two asks [guess: a leftover of an inlined check].
	if (!multiplayer(later) && multiplayer(0x5c)) game.debug_bits() = game.debug_bits() & ~network_cleared;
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
CIV3_ADAPTER(menu_unit_item_write_text, civ3::ui::menu_unit_item_write_text);
