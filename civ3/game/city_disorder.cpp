// A city's civil disorder and its celebration each turn
// (civ3/include/civ3/game/city.h), and the tutorial's lesson of disorder
// (civ3/include/civ3/game/tutorial.h).

#include "civ3/game/biq/building.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/paths.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/game/scenario.h"
#include "civ3/game/tutorial.h"
#include "civ3/override.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/popup.h"

CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(text_param_string);
CIV3_HAND_WRITTEN(play_city_sound);
CIV3_HAND_WRITTEN(main_screen_map_message);
CIV3_HAND_WRITTEN(main_screen_disorder_report);
CIV3_HAND_WRITTEN(main_screen_redraw_explored_tile);
CIV3_RECOMPILED(unit_animation_release);
CIV3_HAND_WRITTEN(popup_show);
CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(window_refresh);
CIV3_HAND_WRITTEN(window_move);
CIV3_HAND_WRITTEN(rand);
CIV3_HAND_WRITTEN(play_sound_effect);

namespace {

using civ3::Citizen;
using civ3::City;
using civ3::Field;
using rc::Cpu;

constexpr uint32_t none = 0xFFFFFFFFu;
// The city's animations of disorder and of its celebration (fireworks),
// and the sound of a celebration.
constexpr int32_t disorder_animation = 1, celebration_animation = 2;
constexpr uint32_t celebration_sound = 0x10;
// What disorder may take from a city: not a wonder, small wonder, the
// palace or a building that lets the city grow (Building::allows_city_level_2
// and _3).
constexpr uint32_t spared_flags = civ3::biq::Building::center_of_empire | civ3::biq::Building::allows_city_level_2 |
                                  civ3::biq::Building::allows_city_level_3;
// The preference that reports disorder in its own report rather than the
// map's messages (Game::preferences' 0x40000).
constexpr uint32_t disorder_reports = 0x40000;
// More draws than its size that disorder makes for a building to destroy.
constexpr int32_t extra_draws = 20;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t screen_player(const Cpu& c) { return Field<int32_t>(c.mem, civ3::globals::screen_player); }
int32_t draw(Cpu& c, uint32_t depth, int32_t range) {
	return direct_at<civ3::random::draw>(c, depth, civ3::the_game(c).random(), u32(range)) & 0xffff;
}

} // namespace

namespace civ3::tutorial {

// The tutorial's lesson of a city in disorder (TUT_CIVIL_DISORDER of
// text\tutorial.txt) the first time: with the city's name, its popup shown
// where it runs; whether it was the first time.
bool disorder_lesson(rc::Cpu& c, Tutorial self, City city) {
	constexpr uint32_t depth = 0xc;
	if (self.given()[Tutorial::civil_disorder]) return false;
	call_at(c, depth - 4, civ3_text_param_string, {0, city.name().addr, none, none});
	if (self.on()) {
		const uint32_t file = rc::rd32(c.mem, globals::tutorial_file);
		const gaddr<char> path = direct_at<paths::scenario_resolve>(c, depth, the_scenario(c), gaddr<const char>(file), true);
		const uint32_t popup = self.addr + Tutorial::popup_at;
		virtual_at(c, depth, popup, Popup::text_slot,
		           {path.addr, rc::rd32(c.mem, globals::tutorial_key_civil_disorder), none, 0, 0, 0});
		method_at(c, depth, civ3_popup_show, popup, {0, 0});
	}
	self.given()[Tutorial::civil_disorder] += 1;
	return true;
}

bool city_screen_lessons(rc::Cpu& c, Tutorial self) {
	if (self.given()[Tutorial::first_city_management]) return false;
	const CityForm form(c, globals::city_form);
	const uint32_t popup = self.addr + Tutorial::popup_at;
	// A lesson: its text from text\tutorial.txt shown where the tutorial
	// runs, while its flag of what shows is set; `before` what it does
	// before the show.
	const auto lesson = [&](auto before) {
		if (!self.on()) return;
		const uint32_t file = rc::rd32(c.mem, globals::tutorial_file);
		const gaddr<char> path = direct<paths::scenario_resolve>(c, the_scenario(c), gaddr<const char>(file), true);
		before(path);
		direct<ui::popup_show>(c, Popup(c, popup), 0, 0);
	};
	const auto text = [&](uint32_t key) {
		return [&, key](gaddr<char> path) {
			direct<ui::popup_set_text_key>(c, Popup(c, popup), gaddr<const char>(path.addr), gaddr<const char>(key), -1, 0, 0u);
		};
	};
	// The screen drawn anew after a lesson: refreshed where it shows, and its
	// citizens.
	const auto redraw = [&] {
		if (call_method(c, civ3_window_shown, form.addr)) call_method(c, civ3_window_refresh, form.addr);
		direct<ui::city_form_draw_citizens>(c, form);
	};
	const uint32_t first = rc::rd32(c.mem, globals::tutorial_key_first_city_management);
	lesson(text(first));
	self.showing()[0] = 1;
	self.given()[Tutorial::first_city_management] += 1;
	self.city_lessons_given() = 1;
	const uint32_t button = rc::rd32(c.mem, globals::tutorial_key_production_button);
	lesson(text(button));
	self.showing()[0] = 0;
	self.given()[Tutorial::production_button] += 1;
	redraw();
	self.showing()[1] = 1;
	const uint32_t shields = rc::rd32(c.mem, globals::tutorial_key_shields);
	lesson([&](gaddr<char> path) {
		text(shields)(path);
		const Popup p(c, popup);
		call_method(c, civ3_window_move, self.addr + 0x2208, {static_cast<uint32_t>(p.want_x().get()), static_cast<uint32_t>(p.want_y().get())});
		p.flags() |= 1;
	});
	self.showing()[1] = 0;
	self.given()[Tutorial::shields] += 1;
	redraw();
	self.showing()[2] = 1;
	const uint32_t citizens = rc::rd32(c.mem, globals::tutorial_key_citizens);
	lesson([&](gaddr<char> path) {
		direct<ui::popup_form_set_text>(c, Popup(c, popup), gaddr<const char>(path.addr), gaddr<const char>(citizens), -1,
		                                0, 0u, 0);
	});
	self.showing()[2] = 0;
	self.given()[Tutorial::citizens] += 1;
	redraw();
	return true;
}

} // namespace civ3::tutorial

namespace civ3::cities {

// Its disorder's turn, by whether fewer of its citizens are happy than
// unhappy (the tutorial's lesson the first time, where it runs and the game
// is not a network game's):
// - it goes on: where a draw below 100 is under the rule's chance (the one
//   the file has as the hurry's turn penalty) and the city is not its
//   owner's capital, a city larger than a town's or a city's size, or one
//   that draws under twice the chance, draws up to its size and 20 more
//   buildings; the first it has that disorder may take is destroyed
//   (CIVIL_DISORDER_INTENSIFIES). Else the screen's player hears it go on
//   (CIVIL_DISORDER).
// - it ends: its disorder's animation released (CIVIL_DISORDER_OVER).
// - it starts: its animation of disorder set up, with the report or the map's
//   message where the screen's player owns it (CIVIL_DISORDER).
// The screen's player's messages come with one of three riot sounds.
void disorder(rc::Cpu& c, City city) {
	constexpr uint32_t depth = 0x14;
	int32_t happy = 0, unhappy = 0;
	const IdList citizens = city.citizens();
	for (int32_t i = 0; i <= citizens.last(); ++i) {
		const uint32_t z = direct_at<id_list::object>(c, depth, citizens, i);
		if (z && Citizen(c, z).mood() == Citizen::happy) ++happy;
	}
	for (int32_t i = 0; i <= citizens.last(); ++i) {
		const uint32_t z = direct_at<id_list::object>(c, depth, citizens, i);
		if (z && Citizen(c, z).mood() == Citizen::unhappy) ++unhappy;
	}
	const bool rioting = happy < unhappy;
	if (rioting && !static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer)) && rc::rd8(c.mem, globals::tutorial_on))
		direct_at<tutorial::disorder_lesson>(c, depth, the_tutorial(c), city);
	const bool screens = int32_t{city.owner()} == screen_player(c);
	const auto x = u32(int32_t{city.x()}), y = u32(int32_t{city.y()});
	const auto message = [&](uint32_t key) {
		method_at(c, depth, civ3_main_screen_map_message, globals::main_screen, {x, y, key, 1});
	};
	// The riot's sound: one of three as rand gives them.
	const auto riot_sound = [&] {
		const int32_t r = (static_cast<int32_t>(call_at(c, depth, civ3_rand)) % 3) & 0xffff;
		call_at(c, depth, civ3_play_city_sound, {u32(r + 1)});
	};
	const auto release = [&] {
		method_at(c, depth, civ3_unit_animation_release, globals::unit_art, {city.animation().addr});
		city.animation_id() = 0;
	};
	const auto redraw = [&] { method_at(c, depth, civ3_main_screen_redraw_explored_tile, globals::main_screen, {x, y}); };
	if (city.status() & City::civil_disorder) {
		if (rioting) {
			const biq::Rules rules = the_scenario(c).rules();
			const int32_t chance = rules.riot_chance();
			const int32_t size = city.population().size();
			if (draw(c, depth, 100) < chance && city.id() != player(c, city.owner()).capital() &&
			    (size > rules.city_level_max_size()[1] || size > rules.city_level_max_size()[0] ||
			     draw(c, depth, 100) < 2 * rules.riot_chance())) {
				const Ptr<biq::Building> buildings(c.mem, globals::scenario_buildings);
				const int32_t draws = size + extra_draws;
				for (int32_t k = 0; k <= draws; ++k) {
					const int32_t b = draw(c, depth, the_scenario(c).building_count());
					if (!direct_at<has_improvement>(c, depth, city, b, false)) continue;
					const biq::Building building = buildings[u32(b)];
					if (building.characteristics() & (biq::Building::wonder | biq::Building::small_wonder)) continue;
					if (building.flags() & spared_flags) continue;
					direct_at<add_or_remove_improvement>(c, depth, city, b, 0u, 0u);
					if (!screens) return;
					call_at(c, depth, civ3_text_param_string, {0, city.name().addr, none, none});
					call_at(c, depth, civ3_text_param_string, {1, building.name().addr, none, none});
					call_at(c, depth, civ3_play_city_sound, {0});
					message(globals::str_civil_disorder_intensifies);
					return;
				}
			}
			if (!screens) return;
			call_at(c, depth, civ3_text_param_string, {0, city.name().addr, none, none});
			riot_sound();
			message(globals::str_civil_disorder);
			return;
		}
		city.status() &= ~City::civil_disorder;
		if (city.animation_id() == disorder_animation) release();
		if (screens) {
			call_at(c, depth, civ3_text_param_string, {0, city.name().addr, none, none});
			message(globals::str_civil_disorder_over);
		}
		redraw();
		return;
	}
	if (!rioting) return;
	if (city.animation_id()) release();
	direct_at<animation_setup>(c, depth, city, disorder_animation, true, 5u);
	city.status() |= City::civil_disorder;
	if (screens) {
		call_at(c, depth, civ3_text_param_string, {0, city.name().addr, none, none});
		riot_sound();
		if (the_game(c).preferences() & disorder_reports)
			method_at(c, depth, civ3_main_screen_disorder_report, globals::main_screen, {city.addr, 1});
		else
			message(globals::str_civil_disorder);
	}
	redraw();
}

// Its celebration's turn: it celebrates while it has at least the rule's
// population, no unhappy citizens, more happy than content ones, none
// resisting, and no less food than it eats. As it starts, fireworks where
// the screen's player has explored its tile (WELOVEKING, with a sound), and
// as it ends (WELOVEKINGOVER), told the screen's player in a game that is
// not a network game's.
void celebration(rc::Cpu& c, City city) {
	constexpr uint32_t depth = 0x14;
	const IdList citizens = city.citizens();
	const auto count = [&](auto pick) {
		int32_t n = 0;
		for (int32_t i = 0; i <= citizens.last(); ++i) {
			const uint32_t z = direct_at<id_list::object>(c, depth, citizens, i);
			if (z && pick(Citizen(c, z))) ++n;
		}
		return n;
	};
	const auto mood = [](int32_t m) { return [m](Citizen z) { return z.mood() == m; }; };
	const bool celebrates = [&] {
		if (city.population().size() < the_scenario(c).rules().love_king_min_population()) return false;
		if (count(mood(Citizen::unhappy))) return false;
		const int32_t happy = count(mood(Citizen::happy));
		if (happy <= count(mood(Citizen::content))) return false;
		if (count([](Citizen z) { return z.status() != 0; })) return false;
		return city.yields()[City::food_surplus] >= 0;
	}();
	const auto tell = [&](uint32_t key) {
		if (int32_t{city.owner()} != screen_player(c) || static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer)))
			return false;
		const gaddr<char> title = direct_at<players::leader_title>(c, depth, player(c, city.owner()));
		call_at(c, depth, civ3_text_param_string, {0, title.addr, none, none});
		method_at(c, depth, civ3_main_screen_map_message, globals::main_screen,
		          {u32(int32_t{city.x()}), u32(int32_t{city.y()}), key, 1});
		return true;
	};
	const auto release = [&] {
		method_at(c, depth, civ3_unit_animation_release, globals::unit_art, {city.animation().addr});
		city.animation_id() = 0;
	};
	if (celebrates) {
		if (city.status() & City::celebrating) return;
		if (city.animation_id()) release();
		const Map map = the_map(c);
		const int32_t index = static_cast<int32_t>((u32(map.width() >> 1) * u32(int32_t{city.y()}) + (u32(city.x() & 0xffff) >> 1)) & 0xffff);
		const uint32_t seen = 1u << (Field<int32_t>(c.mem, globals::players_id + u32(screen_player(c)) * sizeof(Player::Layout)) & 31);
		if (direct_at<map::tile>(c, depth, map, index).explored() & seen)
			direct_at<animation_setup>(c, depth, city, celebration_animation, true, 5u);
		city.status() |= City::celebrating;
		if (tell(globals::str_we_love_king)) call_at(c, depth, civ3_play_sound_effect, {celebration_sound});
		return;
	}
	if (!(city.status() & City::celebrating)) return;
	if (city.animation_id() == celebration_animation) release();
	city.status() &= ~City::celebrating;
	tell(globals::str_we_love_king_over);
}

} // namespace civ3::cities

CIV3_ADAPTER(city_celebration, civ3::cities::celebration);
CIV3_ADAPTER(tutorial_city_screen_lessons, civ3::tutorial::city_screen_lessons);
CIV3_ADAPTER(tutorial_disorder_lesson, civ3::tutorial::disorder_lesson);
CIV3_ADAPTER(city_disorder, civ3::cities::disorder);
