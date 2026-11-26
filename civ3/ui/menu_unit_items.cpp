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
Unit container_of(rc::Cpu& c, Unit u) { return Unit(c, the_unit_list(c).object(u.container()).as<Unit>()); }

gaddr<char> name_of(rc::Cpu& c, Unit u) { return u.name().bytes()[0] ? u.name().ptr() : type_of(c, u.type()).name().ptr(); }

// strcmp's sign of two guest strings.
int32_t compare_text(const rc::Cpu& c, gaddr<char> a, gaddr<char> b) {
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
void append(rc::Cpu& c, gaddr<const char> text) {
	const Bytes buffer = civ3::bytes_of(civ3::temp_str(c)), source(c, text);
	uint32_t end = static_cast<uint32_t>(buffer.str().size());
	for (uint32_t i = 0;; ++i, ++end) {
		const uint8_t b = source.at<uint8_t>(i);
		buffer.at<uint8_t>(end) = b;
		if (!b) break;
	}
}

gaddr<char> label(rc::Cpu& c, uint32_t depth, uint32_t at) {
	return direct_at<engine::text_buffer_check_ptr>(c, depth, the_text_buffer(c), text_labels(c)[at / sizeof(uint32_t)].get());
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
	self.unit() = u;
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

MenuUnitItem menu_unit_item_assign(rc::Cpu&, MenuUnitItem self, MenuUnitItem from) {
	self.unit() = from.unit().get();
	self.depth() = from.depth().get();
	self.in_army() = from.in_army().get();
	self.colored() = from.colored().get();
	self.idle() = from.idle().get();
	return self;
}

uint8_t menu_units_before(rc::Cpu& c, Unit first, Unit second) {
	Unit a = first, b = second;
	// The marker the sort passes for an item past the units, at address 1.
	const Bytes marker = Bytes(c, gaddr<void>(nullptr)) + 1;
	// Great leaders first, military then scientific, then the units of
	// ability 0xd [guess: the item drawn coloured]; units in containers by
	// their outermost ones that differ, a container before what it holds.
	for (;;) {
		if (civ3::bytes_of(a) == marker) return 1;
		if (civ3::bytes_of(b) == marker) return 0;
		if (direct<unit_is_military_leader>(c, b)) return 1;
		if (direct<unit_is_military_leader>(c, a)) return 0;
		if (civ3::direct<civ3::units::is_scientific_leader>(c, b)) return 1;
		if (civ3::direct<civ3::units::is_scientific_leader>(c, a)) return 0;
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
	return direct<menu_units_before>(c, *self.unit(), *other.unit());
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

uint32_t item_count(MenuUnitItems v) {
	return v.first() ? static_cast<uint32_t>(v.last().get().elements_since(v.first().get())) : 0;
}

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
	dead_stack_copied(c, self.ptr(), 1);
	self.first().set(nullptr);
	self.last() = nullptr;
	self.end() = nullptr;
	const gaddr<MenuUnitItem> room = direct<crt::operator_new>(c, n * MenuUnitItem::size).as<MenuUnitItem>();
	for (uint32_t k = 0; k < n; ++k) {
		const MenuUnitItem item(c, room.plus(static_cast<int32_t>(k)));
		item.unit() = nullptr;
		item.depth() = 0;
		item.in_army() = 0;
		item.colored() = 0;
		item.idle() = 1;
		dead_stack_copied(c, (civ3::bytes_of(item) + padding).ptr(), 1);
	}
	// The old room freed, which an empty list has none of.
	direct<crt::operator_delete>(c, self.first().get());
	self.first().set(room);
	self.last() = room.plus(static_cast<int32_t>(n));
	self.end() = self.last().get();
	return self;
}

uint32_t menu_unit_items_destroy(rc::Cpu& c) {
	const MenuUnitItems self = menu_items(c);
	direct<crt::operator_delete>(c, self.first().get());
	self.first().set(nullptr);
	self.last() = nullptr;
	self.end() = nullptr;
	return 0;
}

gaddr<MenuUnitItem> menu_unit_items_erase(rc::Cpu& c, MenuUnitItems self, gaddr<MenuUnitItem> from,
                                          gaddr<MenuUnitItem> to) {
	gaddr<MenuUnitItem> at = from;
	for (gaddr<MenuUnitItem> k = to; k != self.last(); k = k.plus(1), at = at.plus(1))
		copy_item(MenuUnitItem(c, at), MenuUnitItem(c, k));
	self.last() = at;
	return from;
}

void menu_unit_items_resize(rc::Cpu& c, MenuUnitItems self, uint32_t n, MenuUnitItem value) {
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
			direct<crt::operator_new>(c, static_cast<int32_t>(grown) < 0 ? 0 : grown * MenuUnitItem::size).as<MenuUnitItem>();
		at = room;
		for (gaddr<MenuUnitItem> k = self.first().get(); k != self.last(); k = k.plus(1), at = at.plus(1)) {
			copy_item(MenuUnitItem(c, at), MenuUnitItem(c, k));
			civ3::dead_stack_copied(c, (Bytes(c, at) + padding_at).ptr(), 1);
		}
		direct<crt::operator_delete>(c, self.first().get());
		self.first().set(room);
		self.end() = room.plus(static_cast<int32_t>(grown));
	}
	for (uint32_t k = 0; k < more; ++k, at = at.plus(1)) {
		copy_item(MenuUnitItem(c, at), value);
		civ3::dead_stack_copied(c, (Bytes(c, at) + padding_at).ptr(), 1);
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
	const gaddr<char> digits = Frame(c).local<uint8_t>(0x50).ptr().as<char>();
	const auto number = [&](int32_t v) {
		crt::write_decimal(c, digits.as<char>(), v);
		append(c, digits);
	};
	civ3::temp_str(c).bytes()[0] = 0;
	for (int32_t k = 0; k < self.depth(); ++k) append(c, ::civ3::source_literals::str_indent.ptr());
	const Unit u(c, self.unit());
	const int32_t screen = civ3::the_main_screen(c).screen_player().get();
	const auto army = [&](uint32_t at) { return civ3::direct_at<civ3::units::containing_army>(c, at,
		u) != 0; };
	const auto multiplayer = [&](uint32_t at) { return static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c,
		at)) != 0; };
	const Game game = the_game(c);
	if (u.owner() == screen) {
		if (!army(depth)) append(c, label(c, depth, u.state() == Unit::fortified ? 0x400 : 0x3fc));
		if (u.race() != player(c, u32(static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get()))).race()) {
			const biq::Civilization civ = civ3::the_scenario(c).civilizations()[u32(u.race())];
			const uint32_t of = static_cast<uint32_t>(civ3::direct_at<civ3::biq::civilization::player>(c, depth,
				civ));
			append(c, ::civ3::source_literals::str_space.ptr());
			append(c, ::civ3::source_literals::str_open_paren.ptr());
			append(c, civ3::direct_at<civ3::players::civ_adjective>(c, depth, player(c, of)));
			append(c, ::civ3::source_literals::str_close_paren.ptr());
		}
	} else if (u.owner() == 0) {
		const biq::Civilization barbarians = civ3::the_scenario(c).civilizations()[0];
		append(c, barbarians.city_names()[u32(u.barbarian_tribe())].text().ptr());
	} else {
		// A unit of ability 0x11 [guess: one that hides its owner] shows its
		// owner only where the debug bits reveal all, which a network game
		// clears.
		bool shown = true;
		if (civ3::direct_at<civ3::units::has_ability>(c, depth, u, 0x11) && screen != -1 && screen != 0) {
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
			v0 = civ3::direct_at<civ3::map::tile_at>(c, depth, x, y).visible()[0];
			v1 = civ3::direct_at<civ3::map::tile_at>(c, depth + 8, x, y).visible()[1];
			v2 = civ3::direct_at<civ3::map::tile_at>(c, depth + 0x10, x, y).visible()[2];
			const uint32_t recon = civ3::direct_at<civ3::map::tile_at>(c, depth + 0x18, x, y).visible_by_recon();
			const uint32_t bit = 1u << (player(c, u32(screen)).id() & 0x1f);
			if ((recon | v2.get() | v1.get() | v0.get()) & bit) {
				append(c, label(c, depth, 0x404));
				append(c, ::civ3::source_literals::str_space.ptr());
			}
			append(c, civ3::direct_at<civ3::players::civ_formal_name>(c, depth,
				player(c, u32(u.owner()))));
			append(c, ::civ3::source_literals::str_comma.ptr());
		}
	}
	append(c, ::civ3::source_literals::str_space.ptr());
	if (civ3::direct_at<civ3::units::attack_strength>(c, depth, u) > 0 ||
	    civ3::direct_at<civ3::units::defence_strength>(c, depth, u) > 0) {
		append(c, civ3::the_scenario(c).experience()[u32(u.experience())].name().ptr());
		if (u.status() & Unit::made_leader) append(c, ::civ3::source_literals::str_star.ptr());
		append(c, ::civ3::source_literals::str_space.ptr());
		if (!army(depth)) {
			append(c, ::civ3::source_literals::str_open_paren.ptr());
			// The clamp's bounds are pushed before the hit points are asked.
			const int32_t most = civ3::direct_at<civ3::units::max_hit_points>(c, depth + 8,
				u);
			const int32_t left = direct_at<clamp_int>(c, depth, most - u.damage(), 0, 9999);
			number(left);
			append(c, ::civ3::source_literals::str_slash.ptr());
			number(civ3::direct_at<civ3::units::max_hit_points>(c, depth,
				u));
			append(c, ::civ3::source_literals::str_close_paren.ptr());
			append(c, ::civ3::source_literals::str_space.ptr());
		}
	}
	append(c, name_of(c, u));
	append(c, ::civ3::source_literals::str_space.ptr());
	if (const Unit in = container_of(c, u)) {
		append(c, label(c, depth, 0x304));
		append(c, ::civ3::source_literals::str_space.ptr());
		append(c, name_of(c, in));
		append(c, ::civ3::source_literals::str_space.ptr());
	}
	append(c, ::civ3::source_literals::str_open_paren.ptr());
	number(civ3::direct_at<civ3::units::attack_strength>(c, depth, u));
	const biq::UnitType type = type_of(c, u.type());
	if (type.bombard_strength() > 0) {
		append(c, ::civ3::source_literals::str_open_paren.ptr());
		number(type.bombard_strength());
		append(c, ::civ3::source_literals::str_close_paren.ptr());
	}
	append(c, ::civ3::source_literals::str_dot.ptr());
	number(civ3::direct_at<civ3::units::defence_strength>(c, later, u));
	// Its moves, but for an immobile unit or one in an army: those left of
	// the screen player's, and its most, in whole moves.
	if (!civ3::direct_at<civ3::units::has_ability>(c, later, u,
		static_cast<int32_t>(biq::UnitType::immobile)) && !army(later)) {
		append(c, ::civ3::source_literals::str_dot.ptr());
		if (u.owner() == civ3::the_main_screen(c).screen_player().get()) {
			const int32_t used = u.moves_used();
			const int32_t left = civ3::direct_at<civ3::units::max_move_points>(c, later,
				u) - used;
			const int32_t now = left < 0 ? 0 : left > 9999 ? 9999 : left;
			const int32_t rate = static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario(c).rules().road_movement_rate().get()));
			number((rate + now - 1) / rate);
			append(c, ::civ3::source_literals::str_slash.ptr());
		}
		const int32_t rate = static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario(c).rules().road_movement_rate().get()));
		number(civ3::direct_at<civ3::units::max_move_points>(c, later, u) / rate);
	}
	append(c, ::civ3::source_literals::str_close_paren.ptr());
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
