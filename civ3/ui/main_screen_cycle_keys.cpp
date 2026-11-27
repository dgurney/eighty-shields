// The main screen's keys that cycle through the cities and units, move a
// group, quit and mobilize (civ3/include/civ3/ui/main_screen.h).

#include "civ3/guest/code.h"
#include "civ3/guest/frame.h"
#include "civ3/engine/audio.h"
#include "civ3/ui/front_end.h"
#include "civ3/engine/native/timer.h"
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

int32_t screen_player(const rc::Cpu& c) { return civ3::the_main_screen(c).screen_player(); }

// The next index of a list of `last` + 1 round from i, forward or back.
int32_t next_index(int32_t i, int32_t last, bool back) {
	if (!back) return i == last ? 0 : i + 1;
	return i == 0 ? last : i - 1;
}

// A game popup on the stack at the originals' place, and their calls'
// depths below their frames.


// The text slot of the popup's class, which these originals call through
// the class's vtable's dword rather than the popup's.
void set_text(rc::Cpu& c, uint32_t depth, Popup popup, gaddr<const char> key, int32_t choice) {
	const auto text = class_method<int32_t(Popup, gaddr<const char>, gaddr<const char>, int32_t,
	                                       uint32_t, uint32_t, uint32_t)>(
	    c, CIV3_VTABLE(popup_vtable), Popup::text_slot);
	text.at(c, depth, popup, script_path(c).ptr(), key, choice, 0, 0, 0);
}

constexpr GamePopupInlines quit_inlines{Inline::once, Inline::whole, Inline::whole, Inline::once, Inline::once};
constexpr GamePopupInlines mobilization_inlines{Inline::once, Inline::once, Inline::whole, Inline::once, Inline::once};

} // namespace

void main_screen_zoom_key(rc::Cpu& c, MainScreen self, uint32_t back, int32_t filter) {
	const IdList cities = the_city_list(c);
	auto zoom = last_zoom_city(c);
	// From the city the key went to last, while it is the screen player's;
	// else from the nearest of the player's to the middle of the screen,
	// which counts itself.
	int32_t start = zoom, i;
	bool from_nearest = false;
	City found(c, 0);
	const City last_city = start != -1 ? find_city(cities, start) : City::none(c);
	if (last_city && last_city.owner() == screen_player(c)) {
		i = next_index(start, cities.last(), back);
	} else {
		int32_t x = (self.screen_tile_left() + self.screen_tile_right()) / 2;
		const int32_t y = (self.screen_tile_top() + self.screen_tile_bottom()) / 2;
		if ((x & 1) != (y & 1)) {
			if (x & 1) --x;
			if (y & 1) ++x;
		}
		found = direct<map::nearest_city>(c, x, y, screen_player(c), -1, -1, -1, City::none(c));
		if (!found) return;
		start = found.id();
		zoom = start;
		from_nearest = true;
		i = start;
	}
	if (i < 0) return;
	// Round the list once: the next city of the screen player's, of any
	// state or (filter 1) in disorder.
	for (;;) {
		City city(c, 0);
		if (i == start) {
			if (!from_nearest) return;
			from_nearest = false;
			city = found;
		} else {
			city = find_city(cities, i);
		}
		if (city && city.owner() == screen_player(c) && (filter == 0 || (filter == 1 && (city.status() & 1)))) {
			direct<main_screen_center_on>(c, self, int32_t{city.x()}, int32_t{city.y()}, 0, 0, uint8_t{0});
			zoom = i;
			civ3::cast<Animator>(c, self.animator()).map_redraw() = 1;
			return;
		}
		i = next_index(i, cities.last(), back);
		if (i < 0) return;
	}
}

void main_screen_bracket_key(rc::Cpu& c, MainScreen self, uint32_t back, int32_t filter) {
	if (!self.current_unit()) return;
	const IdList units = the_unit_list(c);
	const int32_t start = Unit(c, self.current_unit()).id();
	// Round the list once: the next of the screen player's units that can
	// move, of any type or (filter 1) the selected one's.
	for (int32_t i = next_index(start, units.last(), back); i != start; i = next_index(i, units.last(), back)) {
		const Unit u = find_unit(units, i);
		if (!u || u.owner() != screen_player(c) || !direct<units::can_move>(c, u)) continue;
		if (filter == 0 || (filter == 1 && u.type() == Unit(c, self.current_unit()).type())) {
			direct<main_screen_select_unit>(c, self, u, 0u);
			return;
		}
	}
}

uint8_t main_screen_group_move(rc::Cpu& c, MainScreen self, Unit u, uint8_t ctrl) {
	// The group's go-to, or its air units' rebase, issued with the joining
	// flags set.
	const int32_t unit_class = civ3::the_scenario(c).unit_types()[u32(u.type())].unit_class();
	self.joining() = 1;
	self.joining_ctrl() = ctrl;
	const uint8_t done = direct<main_screen_issue_command>(c, self, unit_class == 2 ? 0x30000008u : 0x10u, u);
	self.joining() = 0;
	return done;
}

void main_screen_cancel(rc::Cpu& c, MainScreen self) {
	constexpr uint32_t depth = 0x26d0;
	civ3::storage_t<civ3::GamePopup> popup_storage{};
	const Popup popup = civ3::local_view<civ3::GamePopup>(popup_storage).popup();
	construct_game_popup(c, depth, popup.as<GamePopup>());
	set_text(c, depth, popup, ::source_literals::str_reallyquit.ptr(), none);
	if (static_cast<uint32_t>(civ3::direct_at<civ3::ui::popup_show>(c, depth, popup, 0, 0))) {
		direct_at<close_popups>(c, depth, false);
		civ3::quit_game(c) = 1;
		civ3::direct_at<civ3::engine::timer_stop>(c, depth,
			self.turn_timer());
		if (const SoundProxy music = *map_music_proxy(c)) music.stop_at(c, depth);
	}
	destruct_game_popup<quit_inlines>(c, depth, popup.as<GamePopup>());
}

void main_screen_m_key(rc::Cpu& c, MainScreen self) {
	// Mobilization, which a tech of flag 0x20 allows, but in anarchy or
	// already mobilized [guess: 1 for mobilized].
	const Player p = player(c, u32(self.screen_player()));
	if (p.government() == the_scenario(c).transition_government() || p.mobilized() == 1) return;
	if (!direct<players::knows_tech_with_flags>(c, p, 0x20u)) return;
	constexpr uint32_t depth = 0x26cc;
	civ3::storage_t<civ3::GamePopup> popup_storage{};
	const Popup popup = civ3::local_view<civ3::GamePopup>(popup_storage).popup();
	construct_game_popup(c, depth, popup.as<GamePopup>());
	set_text(c, depth, popup, ::source_literals::str_changemobilization.ptr(), player(c, u32(self.screen_player())).mobilized().get());
	const int32_t chosen = civ3::direct_at<civ3::ui::popup_show>(c, depth,
		popup, 0, 0);
	if (civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) {
		if (chosen)
			direct_at<net::send_mobilization>(c, depth, the_mp_object(c), self.screen_player(), chosen);
	} else if (chosen) {
		const Player q = player(c, u32(self.screen_player()));
		q.mobilized() = chosen;
		direct_at<players::recompute_gains>(c, depth, q);
	}
	destruct_game_popup<mobilization_inlines>(c, depth, popup.as<GamePopup>());
}

} // namespace civ3::ui

CIV3_ADAPTER(main_screen_zoom_key, civ3::ui::main_screen_zoom_key);
CIV3_ADAPTER(main_screen_bracket_key, civ3::ui::main_screen_bracket_key);
CIV3_ADAPTER(main_screen_group_move, civ3::ui::main_screen_group_move);
CIV3_ADAPTER(main_screen_cancel, civ3::ui::main_screen_cancel);
CIV3_ADAPTER(main_screen_m_key, civ3::ui::main_screen_m_key);
