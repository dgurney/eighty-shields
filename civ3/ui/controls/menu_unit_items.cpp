// The right-click menu's units (civ3/include/civ3/ui/main_screen.h,
// MenuUnitItem): an item made of a unit, its copy, and their order in the
// menu.

#include "civ3/engine/files.h"
#include "civ3/engine/state.h"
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
#include "civ3/exe_names.h"
#include "civ3/ui/main_screen.h"

#include "civ3/engine/text.h"
#include "civ3/game/clamp.h"
#include "civ3/ui/state.h"
#include "civ3/game/state.h"
#include "civ3/text.h"

namespace civ3::ui {

namespace {

// The unit's army or transport, by the unit list's look-up, or none.
Unit* container_of(Unit* u) { return static_cast<Unit*>(the_unit_list().object(u->container)); }

char* name_of(Unit* u) { return u->name[0] ? u->name.ptr() : civ3::scenario::unit_type(civ3::game_state, u->type)->name.ptr(); }

// strcmp's sign of two guest strings.
int32_t compare_text(char* a, char* b) {
	const char* const left = a;
	const char* const right = b;
	for (uint32_t i = 0;; ++i) {
		const uint8_t x = static_cast<uint8_t>(left[i]), y = static_cast<uint8_t>(right[i]);
		if (x != y) return x < y ? -1 : 1;
		if (!x) return 0;
	}
}

// The debug bits (Game::debug_bits) that a network game clears, and the one
// that shows everything (as unit_move.cpp's).
constexpr uint32_t network_cleared = 0x0c, reveal_all = 0x08;

} // namespace

uint32_t unit_is_military_leader(Unit* u) {
	// A leader's type (ability 0x13), of the unit or its army's type, and the
	// leader's kind.
	const int32_t army = u->army_type(civ3::game_state);
	bool leader;
	if (army != -1)
		leader = civ3::scenario::unit_type(civ3::game_state, u->type)->has_ability(0x13) ||
		         civ3::scenario::unit_type(civ3::game_state, army)->has_ability(0x13);
	else
		leader = civ3::scenario::unit_type(civ3::game_state, u->type)->has_ability(0x13);
	return leader && (u->leader_kind & Unit::military_leader) ? 1 : 0;
}

void menu_unit_item_construct(MenuUnitItem* self, Unit* u) {
	self->unit = u;
	self->depth = 0;
	self->in_army = 0;
	self->colored = 0;
	self->idle = 1;
	if (!u) return;
	if (u->has_ability(civ3::game_state, 0xd)) self->colored = 1;
	self->idle = u->state == 0;
	// The containers it is in, one in another, and whether one is an army
	// (ability 0x12).
	for (Unit* in = container_of(u); in; in = container_of(in)) {
		if (in->has_ability(civ3::game_state, 0x12)) self->in_army = 1;
		self->depth += 1;
	}
}

} // namespace civ3::ui

civ3::MenuUnitItem* civ3::MenuUnitItem::assign(MenuUnitItem* from) {
	MenuUnitItem* self = this;
	self->unit = from->unit;
	self->depth = from->depth;
	self->in_army = from->in_army;
	self->colored = from->colored;
	self->idle = from->idle;
	return self;
}

namespace civ3::ui {

uint8_t menu_units_before(Unit* first, Unit* second) {
	Unit* a = first, *b = second;
	// MainScreen::open_right_click_menu builds items from the unit list.
	// MenuUnitItem::before handles the blank item before comparing units.
	// Great leaders first, military then scientific, then the units of
	// ability 0xd [guess: the item drawn coloured]; units in containers by
	// their outermost ones that differ, a container before what it holds.
	for (;;) {
		if (unit_is_military_leader(b)) return 1;
		if (unit_is_military_leader(a)) return 0;
		if (b->is_scientific_leader(civ3::game_state)) return 1;
		if (a->is_scientific_leader(civ3::game_state)) return 0;
		if (b->has_ability(civ3::game_state, 0xd)) return 1;
		if (a->has_ability(civ3::game_state, 0xd)) return 0;
		Unit* outer_a = container_of(a), *outer_b = container_of(b);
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
	const int32_t class_a = civ3::scenario::unit_type(civ3::game_state, a->type)->unit_class, class_b = civ3::scenario::unit_type(civ3::game_state, b->type)->unit_class;
	if (class_a != class_b) {
		if (class_b == 2) return 1;
		if (class_a == 2) return 0;
		if (class_b == 0) return 1;
		if (class_a == 0) return 0;
		if (class_b == 1) return 1;
		if (class_a == 1) return 0;
		return b->id > a->id;
	}
	const int32_t by_name = compare_text(name_of(b), name_of(a));
	if (by_name > 0) return 0;
	if (by_name < 0) return 1;
	if (b->experience > a->experience) return 1;
	{
		const int32_t carried_a = a->carried_count(civ3::game_state);
		if (b->carried_count(civ3::game_state) > carried_a) return 1;
	}
	const int32_t carried_a = a->carried_count(civ3::game_state);
	if (b->carried_count(civ3::game_state) < carried_a) return 0;
	return b->id > a->id;
}

} // namespace civ3::ui

uint8_t civ3::MenuUnitItem::before(MenuUnitItem* other) {
	MenuUnitItem* self = this;
	if (!self->unit) return 1;
	if (!other->unit) return 0;
	return ui::menu_units_before(self->unit, other->unit);
}

namespace civ3::ui {

namespace {

// An item's fields copied: its padding is nothing's. The original copies it
// with the dword at 8, from a blank item of its caller's frame that nothing
// set (MainScreen::open_right_click_menu's).
void copy_item(MenuUnitItem* to, MenuUnitItem* from) {
	to->unit = from->unit;
	to->depth = from->depth;
	to->in_army = from->in_army;
	to->colored = from->colored;
	to->idle = from->idle;
}

uint32_t item_count(MenuUnitItems* v) {
	return v->first ? static_cast<uint32_t>(static_cast<int32_t>(v->last - v->first)) : 0;
}

} // namespace

uint32_t menu_unit_items_destroy() {
	std::destroy_at(&the_menu_unit_items());
	return 0;
}

} // namespace civ3::ui

civ3::MenuUnitItems::MenuUnitItems() {
	MenuUnitItems* self = this;
	// Room for 0x400 items, as the original's insert of that many into the
	// empty list makes, each of no unit.
	constexpr uint32_t n = 0x400;
	// The list's allocator (an empty class's byte) and each item's padding
	// after `idle`, which the original copies from bytes of its frame that
	// nothing set (the allocator's and its inserted item's): nothing reads
	// them, and the shadow check is told of them.
	self->allocator = 0;
	self->first = nullptr;
	self->last = nullptr;
	self->end = nullptr;
	MenuUnitItem* room = static_cast<MenuUnitItem*>(crt::operator_new(n * MenuUnitItem::size));
	for (uint32_t k = 0; k < n; ++k) {
		MenuUnitItem* item((room + static_cast<int32_t>(k)));
		item->unit = nullptr;
		item->depth = 0;
		item->in_army = 0;
		item->colored = 0;
		item->idle = 1;
	}
	// The old room freed, which an empty list has none of.
	crt::operator_delete(self->first);
	self->first = room;
	self->last = (room + static_cast<int32_t>(n));
	self->end = self->last;
}

civ3::MenuUnitItems::~MenuUnitItems() {
	MenuUnitItems* self = this;
	crt::operator_delete(self->first);
	self->first = nullptr;
	self->last = nullptr;
	self->end = nullptr;
}

civ3::MenuUnitItem* civ3::MenuUnitItems::erase(MenuUnitItem* from, MenuUnitItem* to) {
	MenuUnitItems* self = this;
	MenuUnitItem* at = from;
	for (MenuUnitItem* k = to; k != self->last; k = (k + 1), at = (at + 1))
		ui::copy_item(static_cast<MenuUnitItem*>(at), static_cast<MenuUnitItem*>(k));
	self->last = at;
	return from;
}

void civ3::MenuUnitItems::resize(uint32_t n, MenuUnitItem* value) {
	MenuUnitItems* self = this;
	const uint32_t size = ui::item_count(self);
	if (n <= size) {
		if (self->first && n < size) self->last = &self->first[static_cast<int32_t>(n)];
		return;
	}
	const uint32_t more = n - size;
	MenuUnitItem* at = self->last;
	if (static_cast<uint32_t>(static_cast<int32_t>(self->end - self->last)) < more) {
		// Grown to its size plus the larger of its size and the items added.
		const uint32_t grown = size + (self->first && size > more ? size : more);
		MenuUnitItem* room =
			static_cast<MenuUnitItem*>(crt::operator_new(static_cast<int32_t>(grown) < 0 ? 0 : grown * MenuUnitItem::size));
		at = room;
		for (MenuUnitItem* k = self->first; k != self->last; k = (k + 1), at = (at + 1)) {
			ui::copy_item(static_cast<MenuUnitItem*>(at), static_cast<MenuUnitItem*>(k));

		}
		crt::operator_delete(self->first);
		self->first = room;
		self->end = (room + static_cast<int32_t>(grown));
	}
	for (uint32_t k = 0; k < more; ++k, at = (at + 1)) {
		ui::copy_item(static_cast<MenuUnitItem*>(at), value);

	}
	self->last = at;
}

// 0x004e7e30
void civ3::MenuUnitItem::write_text() {
	MenuUnitItem* self = this;
	civ3::FixedString<0x104> digits_storage{};
	// The item's line in the temporary string: indented by its depth; for
	// the screen player's unit its orders' label (not in an army) and its
	// race's adjective where another player's; for another's its owner, a
	// barbarian's its tribe; then its experience, its hit points (not in an
	// army), its name, its container's, and its strengths and moves. The
	// frame's number text is where the original has it; its calls go at
	// their depths in it, which change as it pushes and pops ebp.
	char* const digits = digits_storage.ptr();
	const auto number = [&](int32_t v) {
		crt::write_decimal(static_cast<char*>(digits), v);
		temp_append(digits);
	};
	civ3::temp_str()[0] = 0;
	for (int32_t k = 0; k < self->depth; ++k) temp_append(::civ3::source_literals::str_indent.ptr());
	Unit* u(self->unit);
	const int32_t screen = civ3::the_main_screen().screen_player;
	const auto army = [&]() { return u->containing_army(civ3::game_state) != 0; };
Game* game = &the_game();
	if (u->owner == screen) {
		if (!army()) temp_append(civ3::labels::get(civ3::game_state, u->state == Unit::fortified ? 0x400 : 0x3fc));
		if (u->race != player(civ3::game_state, static_cast<uint32_t>(civ3::the_main_screen().screen_player))->race) {
			biq::Civilization* civ = &civ3::the_scenario().civilizations[u->race];
			const uint32_t of = static_cast<uint32_t>(civ->player(civ3::game_state));
			temp_append(::civ3::source_literals::str_space.ptr());
			temp_append(::civ3::source_literals::str_open_paren.ptr());
			temp_append(player(civ3::game_state, of)->civ_adjective(civ3::game_state));
			temp_append(::civ3::source_literals::str_close_paren.ptr());
		}
	} else if (u->owner == 0) {
		biq::Civilization* barbarians = &civ3::the_scenario().civilizations[0];
		temp_append(barbarians->city_names[u->barbarian_tribe].text.ptr());
	} else {
		// A unit of ability 0x11 [guess: one that hides its owner] shows its
		// owner only where the debug bits reveal all, which a network game
		// clears.
		bool shown = true;
		if (u->has_ability(civ3::game_state, 0x11) && screen != -1 && screen != 0) {
			if (civ3::net::is_multiplayer()) game->debug_bits = game->debug_bits & ~ui::network_cleared;
			shown = (game->debug_bits & ui::reveal_all) == ui::reveal_all;
		}
		if (shown) {
			// Where the screen player sees the tile, the label before it. The
			// four masks are kept in the frame where the original keeps them.
			const int32_t x = u->x, y = u->y;

			uint32_t v2_storage{};
			uint32_t v1_storage{};
			uint32_t v0_storage{};
			uint32_t& v0 = v0_storage, &v1 = v1_storage,
			    &v2 = v2_storage;
			v0 = civ3::map::tile_at(civ3::game_state, x, y)->visible[0];
			v1 = civ3::map::tile_at(civ3::game_state, x, y)->visible[1];
			v2 = civ3::map::tile_at(civ3::game_state, x, y)->visible[2];
			const uint32_t recon = civ3::map::tile_at(civ3::game_state, x, y)->visible_by_recon;
			const uint32_t bit = 1u << (player(civ3::game_state, screen)->id & 0x1f);
			if ((recon | v2 | v1 | v0) & bit) {
				temp_append(civ3::labels::get(civ3::game_state, 0x404));
				temp_append(::civ3::source_literals::str_space.ptr());
			}
			temp_append(player(civ3::game_state, u->owner)->civ_formal_name(civ3::game_state));
			temp_append(::civ3::source_literals::str_comma.ptr());
		}
	}
	temp_append(::civ3::source_literals::str_space.ptr());
	if (u->attack_strength(civ3::game_state) > 0 ||
	    u->defence_strength(civ3::game_state) > 0) {
		temp_append(civ3::the_scenario().experience[u->experience].name.ptr());
		if (u->status & Unit::made_leader) temp_append(::civ3::source_literals::str_star.ptr());
		temp_append(::civ3::source_literals::str_space.ptr());
		if (!army()) {
			temp_append(::civ3::source_literals::str_open_paren.ptr());
			// The clamp's bounds are pushed before the hit points are asked.
			const int32_t most = u->max_hit_points(civ3::game_state);
			const int32_t left = clamp_int(most - u->damage, 0, 9999);
			number(left);
			temp_append(::civ3::source_literals::str_slash.ptr());
			number(u->max_hit_points(civ3::game_state));
			temp_append(::civ3::source_literals::str_close_paren.ptr());
			temp_append(::civ3::source_literals::str_space.ptr());
		}
	}
	temp_append(ui::name_of(u));
	temp_append(::civ3::source_literals::str_space.ptr());
	if (Unit* in = ui::container_of(u)) {
		temp_append(civ3::labels::get(civ3::game_state, 0x304));
		temp_append(::civ3::source_literals::str_space.ptr());
		temp_append(ui::name_of(in));
		temp_append(::civ3::source_literals::str_space.ptr());
	}
	temp_append(::civ3::source_literals::str_open_paren.ptr());
	number(u->attack_strength(civ3::game_state));
	biq::UnitType* type = civ3::scenario::unit_type(civ3::game_state, u->type);
	if (type->bombard_strength > 0) {
		temp_append(::civ3::source_literals::str_open_paren.ptr());
		number(type->bombard_strength);
		temp_append(::civ3::source_literals::str_close_paren.ptr());
	}
	temp_append(::civ3::source_literals::str_dot.ptr());
	number(u->defence_strength(civ3::game_state));
	// Its moves, but for an immobile unit or one in an army: those left of
	// the screen player's, and its most, in whole moves.
	if (!u->has_ability(civ3::game_state, static_cast<int32_t>(biq::UnitType::immobile)) && !army()) {
		temp_append(::civ3::source_literals::str_dot.ptr());
		if (u->owner == civ3::the_main_screen().screen_player) {
			const int32_t used = u->moves_used;
			const int32_t left = u->max_move_points(civ3::game_state) - used;
			const int32_t now = left < 0 ? 0 : left > 9999 ? 9999 : left;
			const int32_t rate = static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario().rules.road_movement_rate));
			number((rate + now - 1) / rate);
			temp_append(::civ3::source_literals::str_slash.ptr());
		}
		const int32_t rate = static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario().rules.road_movement_rate));
		number(u->max_move_points(civ3::game_state) / rate);
	}
	temp_append(::civ3::source_literals::str_close_paren.ptr());
	// The debug bits cleared again where the game turned out to be a network
	// one between two asks [guess: a leftover of an inlined check].
	if (!civ3::net::is_multiplayer() && civ3::net::is_multiplayer()) game->debug_bits = game->debug_bits & ~ui::network_cleared;
}

