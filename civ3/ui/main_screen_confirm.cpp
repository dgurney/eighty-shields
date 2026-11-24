// The main screen's commands that ask the screen player first or show what
// they did (civ3/include/civ3/ui/main_screen.h): the fortification, the
// confirmations of a disband, a sacrifice and an upgrade, and the founding
// of a city with the name the player gives it.

#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/engine/files.h"
#include "civ3/engine/native/files.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/game/audio.h"
#include "civ3/game/native/dates.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/scenario.h"
#include "civ3/ui/animator.h"
#include "civ3/source_literals.h"
#include "civ3/ui/source_literals.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_disband, "DISBAND");
CIV3_STRING(str_disband_noncom, "DISBAND_NONCOM");
CIV3_STRING(str_sacrifice, "SACRIFICE");
CIV3_STRING(str_upgrade, "UPGRADE");

} // namespace source_literals
} // namespace

#include "platform/timer.h"
#include "civ3/game/animation_queue.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/unit.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/popup.h"


namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
constexpr uint32_t none = 0xffffffffu;

biq::UnitType type_of(rc::Cpu& c, int32_t type) {
	return civ3::the_scenario(c).unit_types()[u32(type)];
}

// The unit's own name, or its type's.
uint32_t name_of(rc::Cpu& c, Unit u) { return u.name().bytes()[0] ? u.name().addr : type_of(c, u.type()).name().addr; }

// A game popup on the stack, popup_at below the entry esp, where the
// originals have it; their calls go below their frames (`depth`).
constexpr uint32_t popup_at = 0x26c0, depth = 0x26cc;

// Its destructor as each original inlines it: its lists' arena parts only
// (the disband's and the upgrade's) or whole (the sacrifice's), and the
// buttons' members but where an upgrade calls their destructors.
constexpr GamePopupInlines disband_inlines{Inline::once, Inline::once, Inline::once, Inline::once, Inline::once};
constexpr GamePopupInlines sacrifice_inlines{Inline::once, Inline::whole, Inline::whole, Inline::once, Inline::once};
constexpr GamePopupInlines upgraded_inlines{Inline::once, Inline::once, Inline::once, Inline::once, Inline::none};
constexpr GamePopupInlines not_upgraded_inlines{Inline::once, Inline::once, Inline::once, Inline::none, Inline::none};

void set_text(rc::Cpu& c, uint32_t popup, uint32_t key) {
	Popup(c, popup).set_script_text_at(c, depth, civ3::script_path(c).addr, key, none, 0, 0, 0);
}

} // namespace

void main_screen_fortify(rc::Cpu& c, MainScreen self, Unit u) {
	constexpr int32_t fortify_kind = 7, facing = 3;
	const Animation a = u.animation();
	if (!civ3::direct<civ3::ui::main_screen_tile_on_screen>(c, civ3::MainScreen(c, self.addr),
		u.x(), u.y(), 0, 0)) {
		if (a.holds_art()) {
			a.direction() = facing;
			a.queued_kind() = fortify_kind;
		}
	} else if (a.holds_art()) {
		a.direction() = facing;
		if (!civ3::direct<civ3::net::is_multiplayer>(c)) {
			u.unknown_1dc() = 1;
			civ3::direct<civ3::ui::animator_play_unit>(c, civ3::Animator(c, self.animator().addr),
				civ3::Unit(c, u.addr), fortify_kind, 0);
			u.unknown_1dc() = 0;
		} else {
			// The other players see it through the network game's queue.
			mp::queue_animation(c, u.id(), fortify_kind, -1, platform::timer::milliseconds(c));
		}
	}
	direct<units::set_state>(c, u, Unit::fortified);
}

uint8_t main_screen_confirm_disband(rc::Cpu& c, MainScreen self, Unit u) {
	if (u.owner() != self.screen_player()) return 0;
	const uint32_t popup = civ3::Frame(c).local<civ3::GamePopup>(popup_at).addr;
	construct_game_popup(c, depth, GamePopup(c, popup));
	civ3::direct_at<civ3::engine::text_param_string>(c, depth, 0, name_of(c, u), static_cast<int32_t>(none),
		static_cast<int32_t>(none));
	// A unit that fights, bombards (and is no ability 3's [guess: a unit
	// that only bombards]) or is of ability 0x10 [guess] is disbanded; else
	// a non-combatant's text.
	const auto key = [&] {
		const auto has = [&](int32_t ability) { return direct_at<units::has_ability>(c, depth, u, ability); };
		if (direct_at<units::attack_strength>(c, depth, u) > 0 || direct_at<units::defence_strength>(c, depth, u) > 0)
			return ::source_literals::str_disband.ptr().addr;
		if (type_of(c, u.type()).bombard_strength() > 0 && !has(3)) return ::source_literals::str_disband.ptr().addr;
		if (has(0x10)) return ::source_literals::str_disband.ptr().addr;
		if (type_of(c, u.type()).bombard_strength() > 0 && has(3)) return ::source_literals::str_disband.ptr().addr;
		return ::source_literals::str_disband_noncom.ptr().addr;
	};
	set_text(c, popup, key());
	const bool chosen = static_cast<uint32_t>(civ3::direct_at<civ3::ui::popup_show>(c, depth, civ3::Popup(c, popup), 0, 0)) == 0;
	destruct_game_popup<disband_inlines>(c, depth, GamePopup(c, popup));
	return chosen;
}

uint8_t main_screen_confirm_sacrifice(rc::Cpu& c, MainScreen self, Unit u) {
	if (u.owner() != self.screen_player()) return 0;
	const uint32_t popup = civ3::Frame(c).local<civ3::GamePopup>(popup_at).addr;
	construct_game_popup(c, depth, GamePopup(c, popup));
	civ3::direct_at<civ3::game::play_sound_effect>(c, depth, 0x31);
	civ3::direct_at<civ3::engine::text_param_string>(c, depth, 0, name_of(c, u), static_cast<int32_t>(none),
		static_cast<int32_t>(none));
	direct_at<engine::text_param_int>(c, depth, 1, direct_at<units::sacrifice_culture>(c, depth, u));
	set_text(c, popup, ::source_literals::str_sacrifice.ptr().addr);
	const bool chosen = static_cast<uint32_t>(civ3::direct_at<civ3::ui::popup_show>(c, depth, civ3::Popup(c, popup), 0, 0)) == 0;
	civ3::direct_at<civ3::game::play_sound_effect>(c, depth, chosen ? 0x33u : 0x32u);
	destruct_game_popup<sacrifice_inlines>(c, depth, GamePopup(c, popup));
	return chosen;
}

uint8_t main_screen_confirm_upgrade(rc::Cpu& c, MainScreen, Unit u) {
	const uint32_t popup = civ3::Frame(c).local<civ3::GamePopup>(popup_at).addr;
	construct_game_popup(c, depth, GamePopup(c, popup));
	civ3::direct_at<civ3::engine::text_param_string>(c, depth, 0, type_of(c, u.type()).name().addr,
		static_cast<int32_t>(none), static_cast<int32_t>(none));
	const int32_t to = direct_at<units::upgrade_type>(c, depth, u);
	civ3::direct_at<civ3::engine::text_param_string>(c, depth, 1, type_of(c, to).name().addr,
		static_cast<int32_t>(none), static_cast<int32_t>(none));
	direct_at<engine::text_param_int>(c, depth, 0, direct_at<units::upgrade_cost>(c, depth, u));
	set_text(c, popup, ::source_literals::str_upgrade.ptr().addr);
	if (static_cast<uint32_t>(civ3::direct_at<civ3::ui::popup_show>(c, depth, civ3::Popup(c, popup), 0, 0)) == 1) {
		destruct_game_popup<upgraded_inlines>(c, depth, GamePopup(c, popup));
		return 0;
	}
	destruct_game_popup<not_upgraded_inlines>(c, depth, GamePopup(c, popup));
	return 1;
}

void main_screen_found_city(rc::Cpu& c, MainScreen self) {
	// The name, and the player's next one that the popup offers, where the
	// original has them: the callees write them.
	constexpr uint32_t depth = 0x27f4;
	const uint32_t name = civ3::Frame(c).local<char[0x100]>(0x27c0).addr, offered = civ3::Frame(c).local<uint32_t>(0x27d8).addr, popup = civ3::Frame(c).local<civ3::GamePopup>(popup_at).addr;
	Bytes(c, name).at<int8_t>(0) = 0;
	const Unit u(c, self.current_unit());
	if (u.owner() == self.screen_player()) {
		construct_game_popup(c, depth, GamePopup(c, popup));
		for (;;) {
			const Popup form(c, direct_at<get_popup_form>(c, depth).addr);
			direct_at<players::next_city_name>(c, depth, player(c, u32(self.screen_player())), gaddr<char>(offered), City(c, 0));
			if (civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) {
				// A network game's city takes the offered name.
				Bytes(c, entered_text(c).addr).strcpy(Bytes(c, offered));
			} else {
				direct_at<popup_set_text_key>(c, depth, form, gaddr<const char>(civ3::script_path(c).addr),
				                              gaddr<const char>(::civ3::source_literals::str_newcity.ptr().addr), 0x17, static_cast<int32_t>(offered), 0x44u);
				if (static_cast<uint32_t>(civ3::direct_at<civ3::ui::popup_show>(c, depth, civ3::Popup(c, form.addr), 0, 0))) {
					destroy_game_popup(c, depth, GamePopup(c, popup));
					return;
				}
			}
			Bytes(c, name).strcpy(Bytes(c, entered_text(c).addr));
			civ3::direct_at<civ3::engine::string_trim>(c, depth, name);
			// A name that is not empty and no city's of the list.
			bool ok = Bytes(c, name).at<int8_t>(0).get() != 0;
			const IdList cities = the_city_list(c);
			for (int32_t id = 0; ok && id <= cities.last(); ++id) {
				const City city = find_city(cities, id);
				if (city && Bytes(c, city.name().addr).str() == Bytes(c, name).str()) ok = false;
			}
			if (ok) break;
			set_text(c, popup, ::civ3::source_literals::str_bad_city_name.ptr().addr);
			civ3::direct_at<civ3::ui::popup_show>(c, depth, civ3::Popup(c, popup), 0, 0);
		}
		destroy_game_popup(c, depth, GamePopup(c, popup));
	}
	const City city = direct_at<units::found_city>(c, depth, u, gaddr<const char>(name), -1);
	if (!city) return;
	civ3::temp_str(c).bytes()[0] = 0;
	civ3::direct_at<civ3::game::date_append_text>(c, depth);
	civ3::direct_at<civ3::engine::text_param_string>(c, depth, 0, city.name().addr, static_cast<int32_t>(none),
		static_cast<int32_t>(none));
	civ3::direct_at<civ3::engine::text_param_string>(c, depth, 1, civ3::temp_str(c).addr,
		static_cast<int32_t>(none), static_cast<int32_t>(none));
	const MainScreen screen = the_main_screen(c);
	direct_at<main_screen_map_message>(c, depth, screen, int32_t{city.x()}, int32_t{city.y()},
	                                   gaddr<const char>(::civ3::source_literals::str_settlement_founded.ptr().addr), 1);
	direct_at<cities::zoom_to>(c, depth, city, 0);
	if (!civ3::direct_at<civ3::ui::main_screen_tile_on_screen>(c, depth,
		civ3::MainScreen(c, screen.addr), city.x(), city.y(), 0, 0))
		return;
	const Tile tile = direct_at<map::tile_at>(c, depth, city.x(), city.y());
	const uint32_t seer = u32(player(c, u32(civ3::the_main_screen(c).screen_player())).id());
	if (tile.explored() & 1u << (seer & 31)) civ3::the_animator(c).map_redraw() = 1;
}

} // namespace civ3::ui

CIV3_ADAPTER(main_screen_fortify, civ3::ui::main_screen_fortify);
CIV3_ADAPTER(main_screen_confirm_disband, civ3::ui::main_screen_confirm_disband);
CIV3_ADAPTER(main_screen_confirm_sacrifice, civ3::ui::main_screen_confirm_sacrifice);
CIV3_ADAPTER(main_screen_confirm_upgrade, civ3::ui::main_screen_confirm_upgrade);
CIV3_ADAPTER(main_screen_found_city, civ3::ui::main_screen_found_city);
