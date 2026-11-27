#include "civ3/guest/code.h"
#include "civ3/guest/frame.h"
#include "civ3/engine/audio.h"
#include "civ3/ui/front_end.h"
#include "civ3/engine/timer.h"
#include "civ3/guest/override.h"
#include "civ3/net/multiplayer.h"

namespace {
namespace source_literals {

CIV3_STRING(str_changemobilization, "CHANGEMOBILIZATION");
CIV3_STRING(str_reallyquit, "REALLYQUIT");

} // namespace source_literals
} // namespace

#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/map_queries.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/game/unit.h"
#include "civ3/net/senders.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/popup.h"

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
constexpr int32_t none = -1;
CIV3_GLOBAL(map_music_proxy, map_music, gaddr<SoundProxy>);

int32_t screen_player() { return civ3::the_main_screen().screen_player(); }

int32_t next_index(int32_t i, int32_t last, bool back) {
	if (!back) return i == last ? 0 : i + 1;
	return i == 0 ? last : i - 1;
}

// Calls Popup's class vtable directly rather than virtual dispatch.
void set_text(Popup popup, gaddr<const char> key, int32_t choice) {
	const auto text = class_method<int32_t(Popup, gaddr<const char>, gaddr<const char>, int32_t,
	                                       uint32_t, uint32_t, uint32_t)>(CIV3_VTABLE(popup_vtable), Popup::text_slot);
	text(popup, script_path().ptr(), key, choice, 0, 0, 0);
}

} // namespace

void main_screen_zoom_key(MainScreen self, uint32_t back, int32_t filter) {
	const IdList cities = the_city_list();
	auto zoom = last_zoom_city();
	// Start after the last zoomed city if still ours, else from the nearest city to screen center.
	int32_t start = zoom, i;
	bool from_nearest = false;
	City found(0);
	const City last_city = start != -1 ? find_city(cities, start) : City::none();
	if (last_city && last_city.owner() == screen_player()) {
		i = next_index(start, cities.last(), back);
	} else {
		int32_t x = (self.screen_tile_left() + self.screen_tile_right()) / 2;
		const int32_t y = (self.screen_tile_top() + self.screen_tile_bottom()) / 2;
		if ((x & 1) != (y & 1)) {
			if (x & 1) --x;
			if (y & 1) ++x;
		}
		found = map::nearest_city(x, y, screen_player(), -1, -1, -1, City::none());
		if (!found) return;
		start = found.id();
		zoom = start;
		from_nearest = true;
		i = start;
	}
	if (i < 0) return;
	// Filter 0: any owned city; filter 1: cities in disorder.
	for (;;) {
		City city(0);
		if (i == start) {
			if (!from_nearest) return;
			from_nearest = false;
			city = found;
		} else {
			city = find_city(cities, i);
		}
		if (city && city.owner() == screen_player() && (filter == 0 || (filter == 1 && (city.status() & 1)))) {
			main_screen_center_on(self, int32_t{city.x()}, int32_t{city.y()}, 0, 0, uint8_t{0});
			zoom = i;
			civ3::cast<Animator>(self.animator()).map_redraw() = 1;
			return;
		}
		i = next_index(i, cities.last(), back);
		if (i < 0) return;
	}
}

void main_screen_bracket_key(MainScreen self, uint32_t back, int32_t filter) {
	if (!self.current_unit()) return;
	const IdList units = the_unit_list();
	const int32_t start = Unit(self.current_unit()).id();
	// Filter 0: any movable owned unit; filter 1: same type as selected.
	for (int32_t i = next_index(start, units.last(), back); i != start; i = next_index(i, units.last(), back)) {
		const Unit u = find_unit(units, i);
		if (!u || u.owner() != screen_player() || !units::can_move(u)) continue;
		if (filter == 0 || (filter == 1 && u.type() == Unit(self.current_unit()).type())) {
			main_screen_select_unit(self, u, 0u);
			return;
		}
	}
}

uint8_t main_screen_group_move(MainScreen self, Unit u, uint8_t ctrl) {
	const int32_t unit_class = civ3::the_scenario().unit_types()[u32(u.type())].unit_class();
	self.joining() = 1;
	self.joining_ctrl() = ctrl;
	const uint8_t done = main_screen_issue_command(self, unit_class == 2 ? 0x30000008u : 0x10u, u);
	self.joining() = 0;
	return done;
}

void main_screen_cancel(MainScreen self) {
	civ3::storage_t<civ3::GamePopup> popup_storage{};
	const Popup popup = civ3::local_view<civ3::GamePopup>(popup_storage).popup();
	construct_game_popup(popup.as<GamePopup>());
	set_text(popup, ::source_literals::str_reallyquit.ptr(), none);
	if (static_cast<uint32_t>(civ3::ui::popup_show(popup, 0, 0))) {
		close_popups(false);
		civ3::quit_game() = 1;
		civ3::engine::timer_stop(self.turn_timer());
		if (const SoundProxy music = *map_music_proxy()) music.stop();
	}
	game_popup_destruct(popup.as<GamePopup>());
}

void main_screen_m_key(MainScreen self) {
	// Mobilization requires a tech with flag 0x20 and is disallowed in anarchy or when already mobilized.
	const Player p = player(u32(self.screen_player()));
	if (p.government() == the_scenario().transition_government() || p.mobilized() == 1) return;
	if (!players::knows_tech_with_flags(p, 0x20u)) return;
	civ3::storage_t<civ3::GamePopup> popup_storage{};
	const Popup popup = civ3::local_view<civ3::GamePopup>(popup_storage).popup();
	construct_game_popup(popup.as<GamePopup>());
	set_text(popup, ::source_literals::str_changemobilization.ptr(), player(u32(self.screen_player())).mobilized().get());
	const int32_t chosen = civ3::ui::popup_show(popup, 0, 0);
	if (civ3::net::is_multiplayer()) {
		if (chosen)
			net::send_mobilization(the_mp_object(), self.screen_player(), chosen);
	} else if (chosen) {
		const Player q = player(u32(self.screen_player()));
		q.mobilized() = chosen;
		players::recompute_gains(q);
	}
	game_popup_destruct(popup.as<GamePopup>());
}

} // namespace civ3::ui

