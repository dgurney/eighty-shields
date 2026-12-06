//! A city's civil disorder and its celebration each turn, and the
//! tutorial's lesson of disorder.

use civ3_base::string;
use civ3_engine::graphics::snippets::text_param_string;
use civ3_engine::unit_art::UnitArt;

use crate::audio_policy::{play_city_sound, play_sound_effect};
use crate::biq::building::Building;
use crate::city::{Citizen, City, CityRef};
use crate::interface::{Popup, PopupKind};
use crate::net::multiplayer::is_multiplayer;
use crate::player::Player;
use crate::scenario::Scenario;
use crate::state::{Cx, GameState, player, scenario};
use crate::tutorial::Tutorial;

string!(str_civil_disorder = b"CIVIL_DISORDER");
string!(str_civil_disorder_intensifies = b"CIVIL_DISORDER_INTENSIFIES");
string!(str_civil_disorder_over = b"CIVIL_DISORDER_OVER");
string!(str_we_love_king = b"WELOVEKING");
string!(str_we_love_king_over = b"WELOVEKINGOVER");

const none: u32 = 0xFFFF_FFFF;
// The city's animations of disorder and of its celebration (fireworks),
// and the sound of a celebration.
const disorder_animation: i32 = 1;
const celebration_animation: i32 = 2;
const celebration_sound: u32 = 0x10;
// What disorder may take from a city: not a wonder, small wonder, the
// palace or a building that lets the city grow (Building::allows_city_level_2
// and _3).
const spared_flags: u32 =
	Building::center_of_empire | Building::allows_city_level_2 | Building::allows_city_level_3;
// The preference that reports disorder in its own report rather than the
// map's messages (Game::preferences' 0x40000).
const disorder_reports: u32 = 0x40000;
// More draws than its size that disorder makes for a building to destroy.
const extra_draws: i32 = 20;

fn draw(gs: &mut GameState, range: i32) -> i32 {
	gs.game.random.draw(range as u32) & 0xffff
}

fn text(cx: &mut Cx<'_>, i: u32, s: &[u8]) {
	text_param_string(cx.es, i, s, none as i32, none as i32);
}

fn city_name(gs: &GameState, city: CityRef) -> Vec<u8> {
	gs.cities[city].name.view().to_vec()
}

/// Its animation released and none.
fn release(cx: &mut Cx<'_>, city: CityRef) {
	UnitArt::release_animation(cx.es, &mut cx.gs.cities[city].animation);
	cx.gs.cities[city].animation_id = 0;
}

fn city_place(gs: &GameState, city: CityRef) -> (i32, i32) {
	let c = &gs.cities[city];
	(i32::from(c.x), i32::from(c.y))
}

impl Tutorial {
	/// Its lesson of a city in disorder (0x005b1830, TUT_CIVIL_DISORDER of
	/// text\tutorial.txt) the first time: with the city's name, its popup
	/// shown where it runs; whether it was the first time.
	pub fn disorder_lesson(cx: &mut Cx<'_>, city: CityRef) -> bool {
		if cx.gs.tutorial.given[Tutorial::civil_disorder as usize] != 0 {
			return false;
		}
		let name = city_name(cx.gs, city);
		text(cx, 0, &name);
		if cx.gs.tutorial.on != 0 {
			let file = cx.gs.tutorial_file;
			let path = Scenario::resolve(cx, file.get(), true).to_vec();
			let mut popup = Popup::new(cx, PopupKind::tutorial_lesson);
			let key = cx.gs.tutorial_key_civil_disorder;
			popup.text_from(cx, &path, key.get(), -1, None, 0);
			popup.show(cx);
			popup.release(cx);
		}
		cx.gs.tutorial.given[Tutorial::civil_disorder as usize] += 1;
		true
	}
}

impl City {
	/// Its civil disorder's turn (0x004bdff0), by whether fewer of its
	/// citizens are happy than unhappy (the tutorial's lesson the first time,
	/// where it runs and the game is not a network game's):
	/// - it goes on: where a draw below 100 is under the rules' riot chance
	/// and the city is not its owner's capital, a city larger than a town's
	/// or a city's size, or one that draws under twice the chance, draws up
	/// to its size and 20 more buildings; the first it has that disorder
	/// may take is destroyed (CIVIL_DISORDER_INTENSIFIES). Else the
	/// screen's player hears it go on (CIVIL_DISORDER).
	/// - it ends: its disorder's animation released (CIVIL_DISORDER_OVER).
	/// - it starts: its animation of disorder set up, with the report or
	/// the map's message where the screen's player owns it
	/// (CIVIL_DISORDER).
	///
	/// The screen's player's messages come with one of three riot sounds.
	pub fn disorder(cx: &mut Cx<'_>, city: CityRef) {
		let happy = City::citizens_in_mood(cx.gs, city, Citizen::happy);
		let unhappy = City::citizens_in_mood(cx.gs, city, Citizen::unhappy);
		let rioting = happy < unhappy;
		if rioting && !is_multiplayer(cx.gs) && cx.gs.tutorial.on != 0 {
			Tutorial::disorder_lesson(cx, city);
		}
		let screens = i32::from(cx.gs.cities[city].owner) == cx.ui.screen_player();
		let (x, y) = city_place(cx.gs, city);
		let message = |cx: &mut Cx<'_>, key: &[u8]| {
			cx.ui.map_message(cx.gs, cx.es, x, y, key, 1);
		};
		// The riot's sound: one of three as rand gives them.
		let riot_sound = |cx: &mut Cx<'_>| {
			let r = (cx.es.rand.rand() as i32 % 3) & 0xffff;
			play_city_sound(cx, (r + 1) as u32);
		};
		let redraw = |cx: &mut Cx<'_>| cx.ui.redraw_explored_tile(cx.gs, cx.es, x, y);
		if cx.gs.cities[city].status & City::civil_disorder != 0 {
			if rioting {
				let chance = cx.gs.scenario.rules.riot_chance;
				let size = cx.gs.cities[city].population.size;
				let capital = player(cx.gs, u32::from(cx.gs.cities[city].owner)).capital;
				let rules_max = cx.gs.scenario.rules.city_level_max_size;
				if draw(cx.gs, 100) < chance
					&& cx.gs.cities[city].id != capital
					&& (size > rules_max[1]
						|| size > rules_max[0]
						|| draw(cx.gs, 100) < 2 * cx.gs.scenario.rules.riot_chance)
				{
					let draws = size + extra_draws;
					for _ in 0..=draws {
						let count = cx.gs.scenario.building_count;
						let b = draw(cx.gs, count);
						if !City::has_improvement(cx.gs, city, b, false) {
							continue;
						}
						let building = scenario::building(cx.gs, b);
						if building.characteristics & (Building::wonder | Building::small_wonder)
							!= 0
						{
							continue;
						}
						if building.flags & spared_flags != 0 {
							continue;
						}
						City::add_or_remove_improvement(cx, city, b, 0, 0);
						if !screens {
							return;
						}
						let name = city_name(cx.gs, city);
						text(cx, 0, &name);
						let building = scenario::building(cx.gs, b).name.view().to_vec();
						text(cx, 1, &building);
						play_city_sound(cx, 0);
						message(cx, str_civil_disorder_intensifies.get());
						return;
					}
				}
				if !screens {
					return;
				}
				let name = city_name(cx.gs, city);
				text(cx, 0, &name);
				riot_sound(cx);
				message(cx, str_civil_disorder.get());
				return;
			}
			cx.gs.cities[city].status &= !City::civil_disorder;
			if cx.gs.cities[city].animation_id == disorder_animation {
				release(cx, city);
			}
			if screens {
				let name = city_name(cx.gs, city);
				text(cx, 0, &name);
				message(cx, str_civil_disorder_over.get());
			}
			redraw(cx);
			return;
		}
		if !rioting {
			return;
		}
		if cx.gs.cities[city].animation_id != 0 {
			release(cx, city);
		}
		City::animation_setup(cx, city, disorder_animation, true, 5);
		cx.gs.cities[city].status |= City::civil_disorder;
		if screens {
			let name = city_name(cx.gs, city);
			text(cx, 0, &name);
			riot_sound(cx);
			if cx.gs.game.preferences & disorder_reports != 0 {
				cx.ui.disorder_report(cx.gs, cx.es, city, true);
			} else {
				message(cx, str_civil_disorder.get());
			}
		}
		redraw(cx);
	}

	/// Its celebration's turn (0x004be440): it celebrates while it has at
	/// least the rule's population, no unhappy citizens, more happy than
	/// content ones, none resisting, and no less food than it eats. As it
	/// starts, fireworks where the screen's player has explored its tile
	/// (WELOVEKING, with a sound), and as it ends (WELOVEKINGOVER), told the
	/// screen's player in a game that is not a network game's.
	pub fn celebration(cx: &mut Cx<'_>, city: CityRef) {
		let gs = &*cx.gs;
		let celebrates = (|| {
			if gs.cities[city].population.size < gs.scenario.rules.love_king_min_population {
				return false;
			}
			if City::citizens_in_mood(gs, city, Citizen::unhappy) != 0 {
				return false;
			}
			let happy = City::citizens_in_mood(gs, city, Citizen::happy);
			if happy <= City::citizens_in_mood(gs, city, Citizen::content) {
				return false;
			}
			if City::resisting_citizens(gs, city, -1) != 0 {
				return false;
			}
			gs.cities[city].yields[City::food_surplus as usize] >= 0
		})();
		let tell = |cx: &mut Cx<'_>, key: &[u8]| {
			let owner = i32::from(cx.gs.cities[city].owner);
			if owner != cx.ui.screen_player() || is_multiplayer(cx.gs) {
				return false;
			}
			let title = Player::leader_title(cx, owner);
			text(cx, 0, &title);
			let (x, y) = city_place(cx.gs, city);
			cx.ui.map_message(cx.gs, cx.es, x, y, key, 1);
			true
		};
		if celebrates {
			if cx.gs.cities[city].status & City::celebrating != 0 {
				return;
			}
			if cx.gs.cities[city].animation_id != 0 {
				release(cx, city);
			}
			let gs = &*cx.gs;
			let m = &gs.scenario.map;
			let (x, y) = city_place(gs, city);
			let index = ((((m.width >> 1) as u32).wrapping_mul(y as u32))
				+ ((x as u32 & 0xffff) >> 1))
				& 0xffff;
			let seen = 1u32 << (player(gs, cx.ui.screen_player() as u32).id as u32 & 31);
			if gs.tiles[m.tile(gs, index as i32)].explored & seen != 0 {
				City::animation_setup(cx, city, celebration_animation, true, 5);
			}
			cx.gs.cities[city].status |= City::celebrating;
			if tell(cx, str_we_love_king.get()) {
				play_sound_effect(cx, celebration_sound);
			}
			return;
		}
		if cx.gs.cities[city].status & City::celebrating == 0 {
			return;
		}
		if cx.gs.cities[city].animation_id == celebration_animation {
			release(cx, city);
		}
		cx.gs.cities[city].status &= !City::celebrating;
		tell(cx, str_we_love_king_over.get());
	}
}
