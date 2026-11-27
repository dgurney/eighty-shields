// What the main screen's menu of a tile carries out
// (civ3/include/civ3/ui/main_screen.h): the units of a transport's tile or of
// a tile woken, the tile's idle units fortified, and a city abandoned.

#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/engine/files.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/labels.h"
#include "civ3/ui/source_literals.h"
#include "civ3/ui/advisor_espionage.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_whichicon, "WHICHICON");

} // namespace source_literals
} // namespace

#include "platform/timer.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/unit.h"
#include "civ3/net/mp_queries.h"
#include "civ3/net/mp_screens.h"
#include "civ3/net/senders.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/popup.h"

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

bool multiplayer(rc::Cpu& c, uint32_t depth) { return static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c,
	depth)) != 0; }

constexpr int32_t no_orders = 0, fortified = 1;
// A unit's message of its move, the network game's code of the menu's
// actions, and its fortification's animation.
constexpr uint32_t moved_code = 0x42d, fortify_animation = 7;

// The unit's transport or army, by the unit list.
Unit container_of(rc::Cpu& c, Unit u) { return find_unit(the_unit_list(c), u.container()); }

// Whether a network battle holds the unit: its opponent is still a unit, or
// a battle goes on at its tile.
bool in_battle(rc::Cpu& c, uint32_t depth, Unit u) {
	if (find_unit(the_unit_list(c), u.opponent())) return true;
	return direct_at<net::check_current_combat>(c, depth, the_mp_object(c), u.x(), u.y());
}

// The units of a tile walked from its first, the walk's cursor at `next`,
// until `each` says to stop.
template <class Each> void walk(rc::Cpu& c, gaddr<int32_t> next, int32_t first, Each each) {
	const IdList units = the_unit_list(c);
	for (int32_t id = first; id != -1; id = units::Stack{c, next}.after())
		if (const Unit u = find_unit(units, id)) {
			if (!each(u)) return;
		}
}

// The first unit of the tile (x, y), the cursor at `next`, or -1 off the map.
int32_t first_unit(rc::Cpu& c, uint32_t depth, gaddr<int32_t> next, int32_t x, int32_t y) {
	if (!direct_at<map::in_bounds>(c, depth, the_map(c), x, y)) return -1;
	return units::Stack{c, next}.first(direct_at<map::tile_at>(c, depth, x, y), depth);
}

} // namespace

void main_screen_wake_transported(rc::Cpu& c, MainScreen self, int32_t transport) {
	int32_t transport_slot_storage = transport;
	// The units loaded on the transport's tile (any loaded unit there, not
	// only the transport's), but in armies, woken; the walk's cursor in the
	// argument's slot, as the original has it.
	constexpr uint32_t depth = 4;
	const gaddr<int32_t> next = civ3::local_view<int32_t>(transport_slot_storage).ptr();
	const Unit t = find_unit(the_unit_list(c), transport);
	if (!t) return;
	const int32_t first = civ3::direct_at<civ3::map::first_unit_at>(c, depth, t.x(), t.y(),
		next);
	walk(c, next, first, [&](Unit u) {
		const auto loaded = [&] {
			if (!u.state() || u.container() == -1) return false;
			const Unit in = container_of(c, u);
			return in && !direct_at<units::has_ability>(c, depth + 4, in, 0x12);
		};
		if (multiplayer(c, depth + 4)) {
			if (loaded()) civ3::direct_at<civ3::units::activate>(c, depth + 4, u);
		} else if (u.owner() == self.screen_player() && loaded()) {
			civ3::direct_at<civ3::units::select>(c, depth + 4, u);
		}
		return true;
	});
}

void main_screen_wake_all(rc::Cpu& c, MainScreen self, int32_t of) {
	int32_t of_slot_storage = of;
	// The tile's units with orders outside transports and armies woken; in a
	// network game each sent, and the walk stops at a unit a battle holds.
	constexpr uint32_t depth = 0xc;
	const gaddr<int32_t> next = civ3::local_view<int32_t>(of_slot_storage).ptr();
	const Unit unit = find_unit(the_unit_list(c), of);
	if (!unit) return;
	const int32_t first = first_unit(c, depth + 4, next, unit.x(), unit.y());
	walk(c, next, first, [&](Unit u) {
		if (multiplayer(c, depth)) {
			if (!u.state() || u.container() != -1) return true;
			if (in_battle(c, depth, u)) return false;
			civ3::direct_at<civ3::units::activate>(c, depth, u);
			direct_at<net::send_unit_moved>(c, depth, the_mp_object(c), u, u.id() + moved_code);
		} else if (u.owner() == self.screen_player() && u.state() && u.container() == -1) {
			civ3::direct_at<civ3::units::select>(c, depth, u);
		}
		return true;
	});
}

void main_screen_fortify_all(rc::Cpu& c, MainScreen self, int32_t of) {
	int32_t of_slot_storage = of;
	// The tile's idle units fortified; in a network game each one's
	// animation and move sent, the selected one selected again, and the walk
	// stops at a unit a battle holds.
	constexpr uint32_t depth = 0xc;
	const gaddr<int32_t> next = civ3::local_view<int32_t>(of_slot_storage).ptr();
	const Unit unit = find_unit(the_unit_list(c), of);
	if (!unit) return;
	const int32_t first = first_unit(c, depth, next, unit.x(), unit.y());
	walk(c, next, first, [&](Unit u) {
		if (multiplayer(c, depth)) {
			if (u.state() != no_orders) return true;
			if (in_battle(c, depth, u)) return false;
			// The animation's time, taken with -1 already pushed as its last
			// argument, as the original has it.
			const uint32_t now = civ3::platform_at<platform::timer::milliseconds>(c, depth + 4);
			direct_at<net::queue_animation>(c, depth, the_mp_object(c), u, fortify_animation, -1, uint8_t{0}, -1, -1, -1,
			                                uint8_t{0}, now, -1);
			civ3::direct_at<civ3::units::set_state>(c, depth, u, fortified);
			direct_at<net::send_unit_moved>(c, depth, the_mp_object(c), u, u.id() + moved_code);
			if (u == civ3::the_main_screen(c).current_unit().get())
				civ3::direct_at<civ3::ui::main_screen_select_unit>(c, depth,
					civ3::the_main_screen(c), civ3::Unit::none(c), 0);
		} else if (u.owner() == self.screen_player() && u.state() == no_orders) {
			civ3::direct_at<civ3::units::set_state>(c, depth, u, fortified);
		}
		return true;
	});
}

void main_screen_abandon_city(rc::Cpu& c, MainScreen self, int32_t id, int32_t by) {
	constexpr uint32_t depth = 0x18;
	const City city = find_city(the_city_list(c), id);
	if (!city) return;
	// The player of the most of its citizens' race (the last of a tie)
	// counts the abandonment against the abandoning player.
	const Game game = the_game(c);
	int32_t most = 0, people = 0;
	for (int32_t k = 1; k < 32; ++k) {
		const Player p = player(c, u32(k));
		if (!(game.player_bits() & 1u << (u32(p.id()) & 31))) continue;
		const int32_t n = direct_at<cities::count_citizens_of_race>(c, depth, city, p.race().get());
		if (n >= most) {
			most = n;
			people = k;
		}
	}
	if (people != by) player(c, u32(people)).relations()[u32(by)][Player::abandoned_cities] += 1;
	const int32_t x = city.x(), y = city.y();
	civ3::direct_at<civ3::cities::raze>(c, depth, city, int32_t{city.owner()}, false);
	// The map drawn anew where the screen's player sees the tile.
	if (!civ3::direct_at<civ3::ui::main_screen_tile_on_screen>(c, depth,
		self, x, y, 0, 0)) return;
	const auto tile = [&] {
		const uint32_t index = (u32((the_map(c).width() >> 1) * y) + ((u32(x) & 0xffff) >> 1)) & 0xffff;
		return civ3::direct_at<civ3::map::tile>(c, depth, the_map(c),
			static_cast<int32_t>(index));
	};
	const uint32_t a = tile().visible()[0];
	const uint32_t b = tile().visible()[1];
	const uint32_t d = tile().visible()[2];
	const uint32_t recon = tile().visible_by_recon();
	const uint32_t seen = u32(player(c, u32(self.screen_player())).id());
	if (((recon | d) | b | a) & 1u << (seen & 31)) civ3::cast<Animator>(c, self.animator()).map_redraw() = 1;
}

namespace {

CIV3_GLOBAL(espionage_screen_surface, espionage_screen, Surface);

// A city box's icons (City::hud_icons' kinds): the spy's, the capital's
// and the embassy's; the mouse's buttons of an action on one.
constexpr int32_t spy_icon = 0, capital_icon = 1, embassy_icon = 2, left_button = 0, right_button = 2;
// The labels of the icons' choices: the espionage's and the embassy's, of
// the screen's player's own city and of another's (Text\labels.txt).
constexpr uint32_t espionage_own = 0x2ec, embassy_own = 0x2f0, espionage_other = 0x2f4, embassy_other = 0x2f8;

constexpr GamePopupInlines icon_inlines{Inline::once, Inline::whole, Inline::whole, Inline::once, Inline::once};

} // namespace

void main_screen_box_action(rc::Cpu& c, MainScreen, City, int32_t icon, int32_t button) {
	// The right button opens the icon's Civilopedia page; the left the
	// espionage screen, but on the capital's icon.
	if (button == right_button) {
		if (icon == embassy_icon)
			civ3::direct_at<civ3::ui::civilopedia_open>(c, 0, civ3::the_civilopedia(c),
				::civ3::source_literals::str_gcon_embassies.ptr(), 1);
		else if (icon == spy_icon)
			civ3::direct_at<civ3::ui::civilopedia_open>(c, 0, civ3::the_civilopedia(c),
				::civ3::source_literals::str_gcon_espionage.ptr(), 1);
	} else if (button == left_button && icon != -1 && icon != capital_icon) {
		civ3::direct_at<civ3::ui::espionage_screen_open>(c, 0, espionage_screen_surface(c).as<civ3::ui::EspionageState>(),
			static_cast<int32_t>(0xffffffff));
	}
}

void city_espionage_menu(rc::Cpu& c, City self) {
	// The box's icons but the capital's: one acted on at once; of more, the
	// one the screen's player chooses in a popup, on the stack where the
	// original has it.
	constexpr uint32_t depth = 0x26e0;
	int32_t n = 0, icon = -1;
	for (uint32_t k = 0; k < 3; ++k) {
		const int32_t kind = self.hud_icons()[3 * k];
		if (kind > -1 && kind != capital_icon) {
			++n;
			icon = kind;
		}
	}
	if (!n) return;
	if (n > 1) {
		civ3::storage_t<civ3::GamePopup> popup_storage{};
		const Popup popup = civ3::local_view<civ3::GamePopup>(popup_storage).popup();
		construct_game_popup(c, depth, popup.as<GamePopup>());
		const Popup form = popup;
		const auto set_text = class_method<int32_t(Popup, gaddr<const char>, gaddr<const char>, int32_t,
		                                           uint32_t, uint32_t, uint32_t)>(
		    c, CIV3_VTABLE(popup_vtable), Popup::text_slot);
		set_text.at(c, depth, form, script_path(c).ptr(), ::source_literals::str_whichicon.ptr(), -1, 0, 0, 0);
		const bool own = int32_t{self.owner()} == civ3::the_main_screen(c).screen_player();
		for (uint32_t k = 0; k < 3; ++k) {
			const int32_t kind = self.hud_icons()[3 * k];
			if (kind <= -1 || kind == capital_icon) continue;
			civ3::temp_str(c).bytes()[0] = 0;
			if (kind == spy_icon || kind == embassy_icon) {
				const uint32_t label = kind == spy_icon ? (own ? espionage_own : espionage_other) : (own ? embassy_own : embassy_other);
				const gaddr<const char> entry = text_labels(c)[label / sizeof(uint32_t)].get();
				const gaddr<char> text = direct_at<engine::text_buffer_check_ptr>(c, depth, the_text_buffer(c), entry);
				civ3::bytes_of(temp_str(c)).strcat(Bytes(c, text));
			}
			direct_at<popup_add_choice>(c, depth, form.choices(), temp_str(c).ptr(), kind);
		}
		icon = civ3::direct_at<civ3::ui::popup_show>(c, depth, popup, 0, 0);
		destruct_game_popup<icon_inlines>(c, depth, popup.as<GamePopup>());
	}
	if (icon != -1)
		civ3::direct_at<civ3::ui::main_screen_box_action>(c, depth, civ3::the_main_screen(c),
			self, icon, left_button);
}

} // namespace civ3::ui

CIV3_ADAPTER(main_screen_wake_transported, civ3::ui::main_screen_wake_transported);
CIV3_ADAPTER(main_screen_wake_all, civ3::ui::main_screen_wake_all);
CIV3_ADAPTER(main_screen_fortify_all, civ3::ui::main_screen_fortify_all);
CIV3_ADAPTER(main_screen_abandon_city, civ3::ui::main_screen_abandon_city);
CIV3_ADAPTER(main_screen_box_action, civ3::ui::main_screen_box_action);
CIV3_ADAPTER(city_espionage_menu, civ3::ui::city_espionage_menu);
