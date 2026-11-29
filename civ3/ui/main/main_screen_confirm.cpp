#include "civ3/guest/bytes.h"
#include "civ3/engine/state.h"
#include "civ3/guest/frame.h"
#include "civ3/engine/files.h"
#include "civ3/engine/snippets.h"
#include "civ3/game/audio.h"
#include "civ3/game/dates.h"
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
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

namespace civ3::ui {

namespace {

constexpr uint32_t none = 0xffffffffu;

gaddr<char> name_of(Unit u) { return u.name().bytes()[0] ? u.name().ptr() : civ3::scenario::unit_type(u.type()).name().ptr(); }

void set_text(Popup popup, gaddr<const char> key) {
	popup.set_script_text(civ3::script_path().ptr(), key, none, 0, 0, 0);
}

} // namespace

void main_screen_fortify(MainScreen self, Unit u) {
	constexpr int32_t fortify_kind = 7, facing = 3;
	const Animation a = u.animation();
	if (!civ3::ui::main_screen_tile_on_screen(self, u.x(), u.y(), 0, 0)) {
		if (a.holds_art()) {
			a.direction() = facing;
			a.queued_kind() = fortify_kind;
		}
	} else if (a.holds_art()) {
		a.direction() = facing;
		if (!civ3::net::is_multiplayer()) {
			u.unknown_1dc() = 1;
			civ3::ui::animator_play_unit(civ3::cast<civ3::Animator>(self.animator()), u, fortify_kind, 0);
			u.unknown_1dc() = 0;
		} else {
			// Other players see it via the multiplayer animation queue.
			mp::queue_animation(u.id(), fortify_kind, -1, platform::timer::milliseconds());
		}
	}
	units::set_state(u, Unit::fortified);
}

uint8_t main_screen_confirm_disband(MainScreen self, Unit u) {
	if (u.owner() != self.screen_player()) return 0;
	civ3::storage_t<civ3::GamePopup> popup_storage{};
	const GamePopup popup = civ3::local_view<civ3::GamePopup>(popup_storage);
	construct_game_popup(popup);
	civ3::engine::text_param_string(0, name_of(u), static_cast<int32_t>(none), static_cast<int32_t>(none));
	// Combat, bombard, and ability-0x10 units use DISBAND; others use DISBAND_NONCOM.
	const auto key = [&] {
		const auto has = [&](int32_t ability) { return units::has_ability(u, ability); };
		if (units::attack_strength(u) > 0 || units::defence_strength(u) > 0)
			return ::source_literals::str_disband.ptr();
		if (civ3::scenario::unit_type(u.type()).bombard_strength() > 0 && !has(3)) return ::source_literals::str_disband.ptr();
		if (has(0x10)) return ::source_literals::str_disband.ptr();
		if (civ3::scenario::unit_type(u.type()).bombard_strength() > 0 && has(3)) return ::source_literals::str_disband.ptr();
		return ::source_literals::str_disband_noncom.ptr();
	};
	set_text(popup.as<Popup>(), key());
	const bool chosen = static_cast<uint32_t>(civ3::ui::popup_show(popup.as<civ3::Popup>(), 0, 0)) == 0;
	game_popup_destruct(popup);
	return chosen;
}

uint8_t main_screen_confirm_sacrifice(MainScreen self, Unit u) {
	if (u.owner() != self.screen_player()) return 0;
	civ3::storage_t<civ3::GamePopup> popup_storage{};
	const GamePopup popup = civ3::local_view<civ3::GamePopup>(popup_storage);
	construct_game_popup(popup);
	civ3::game::play_sound_effect(0x31);
	civ3::engine::text_param_string(0, name_of(u), static_cast<int32_t>(none), static_cast<int32_t>(none));
	engine::text_param_int(1, units::sacrifice_culture(u));
	set_text(popup.as<Popup>(), ::source_literals::str_sacrifice.ptr());
	const bool chosen = static_cast<uint32_t>(civ3::ui::popup_show(popup.as<civ3::Popup>(), 0, 0)) == 0;
	civ3::game::play_sound_effect(chosen ? 0x33u : 0x32u);
	game_popup_destruct(popup);
	return chosen;
}

uint8_t main_screen_confirm_upgrade(MainScreen, Unit u) {
	civ3::storage_t<civ3::GamePopup> popup_storage{};
	const Popup popup = civ3::local_view<civ3::GamePopup>(popup_storage).popup();
	construct_game_popup(popup.as<GamePopup>());
	civ3::engine::text_param_string(0, civ3::scenario::unit_type(u.type()).name().ptr(), static_cast<int32_t>(none), static_cast<int32_t>(none));
	const int32_t to = units::upgrade_type(u);
	civ3::engine::text_param_string(1, civ3::scenario::unit_type(to).name().ptr(), static_cast<int32_t>(none), static_cast<int32_t>(none));
	engine::text_param_int(0, units::upgrade_cost(u));
	set_text(popup, ::source_literals::str_upgrade.ptr());
	if (static_cast<uint32_t>(civ3::ui::popup_show(popup, 0, 0)) == 1) {
		game_popup_destruct(popup.as<GamePopup>());
		return 0;
	}
	game_popup_destruct(popup.as<GamePopup>());
	return 1;
}

void main_screen_found_city(MainScreen self) {
	uint8_t offered_storage[0x104]{};
	civ3::storage_t<char[0x100]> name_storage{};
	const gaddr<char> name = civ3::local_view<char[0x100]>(name_storage).ptr();
	const gaddr<char> offered = civ3::local_view<uint8_t[0x104]>(offered_storage).ptr().as<char>();
	civ3::storage_t<civ3::GamePopup> popup_storage{};
	const GamePopup popup = civ3::local_view<civ3::GamePopup>(popup_storage);
	Bytes(name).at<int8_t>(0) = 0;
	const Unit u(self.current_unit());
	if (u.owner() == self.screen_player()) {
		construct_game_popup(popup);
		for (;;) {
			const Popup form = Popup(get_popup_form());
			players::next_city_name(player(self.screen_player()), offered, City::none());
			if (civ3::net::is_multiplayer()) {
				// Multiplayer automatically uses the suggested city name.
				Bytes(snippet_state::entered_text()[0].ptr()).strcpy(Bytes(offered));
			} else {
				popup_set_text_key(form, civ3::script_path().ptr().as<const char>(), ::civ3::source_literals::str_newcity.ptr().as<const char>(), 0x17, offered, 0x44u);
				if (static_cast<uint32_t>(civ3::ui::popup_show(form, 0, 0))) {
					destroy_game_popup(popup);
					return;
				}
			}
			Bytes(name).strcpy(civ3::bytes_of(snippet_state::entered_text()));
			civ3::engine::string_trim(name);
			// Reject empty or duplicate city names.
			bool ok = Bytes(name).at<int8_t>(0).get() != 0;
			const IdList cities = the_city_list();
			for (int32_t id = 0; ok && id <= cities.last(); ++id) {
				const City city = find_city(cities, id);
				if (city && civ3::bytes_of(city.name()).str() == Bytes(name).str()) ok = false;
			}
			if (ok) break;
			set_text(popup.as<Popup>(), ::civ3::source_literals::str_bad_city_name.ptr());
			civ3::ui::popup_show(popup.as<civ3::Popup>(), 0, 0);
		}
		destroy_game_popup(popup);
	}
	const City city = units::found_city(u, gaddr<const char>(name), -1);
	if (!city) return;
	civ3::temp_str().bytes()[0] = 0;
	civ3::game::date_append_text();
	civ3::engine::text_param_string(0, city.name().ptr(), static_cast<int32_t>(none), static_cast<int32_t>(none));
	civ3::engine::text_param_string(1, civ3::temp_str().ptr(), static_cast<int32_t>(none), static_cast<int32_t>(none));
	const MainScreen screen = the_main_screen();
	main_screen_map_message(screen, int32_t{city.x()}, int32_t{city.y()}, ::civ3::source_literals::str_settlement_founded.ptr().as<const char>(), 1);
	cities::zoom_to(city, 0);
	if (!civ3::ui::main_screen_tile_on_screen(screen, city.x(), city.y(), 0, 0))
		return;
	const Tile tile = map::tile_at(city.x(), city.y());
	const uint32_t seer = static_cast<uint32_t>(player(civ3::the_main_screen().screen_player()).id());
	if (tile.explored() & 1u << (seer & 31)) civ3::the_animator().map_redraw() = 1;
}

} // namespace civ3::ui

