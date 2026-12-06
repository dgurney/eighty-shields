//! The taking of a city: a player's capture of a city (C3X's
//! Leader_capture_city), the barbarians' raid that takes its place, the
//! change of owner (C3X's Leader_do_capture_city), a city razed by its
//! taker, the loser's new capital and lost spaceship, the citizens'
//! resistance and the city's animation off the map. The original moves the
//! link's constant strings into place inline.
//!
//! The locals whose addresses go to callees are locals here: the city
//! order's type and id, the change of owner's copy of the city's CTPG, a
//! sea's direction and neighbor_offset's offsets.

use civ3_base::literals::source::{
	str_link_close, str_link_equals, str_link_open, str_we_convert_city,
	str_we_convert_city_with_wonder,
};
use civ3_base::string;
use civ3_base::x86::{bit, checked_div};
use civ3_engine::graphics::snippets::{text_param_int, text_param_string};
use civ3_engine::unit_art::UnitArt;

use crate::audio_policy::play_city_sound;
use crate::biq::building::Building;
use crate::biq::unit_type::UnitType;
use crate::city::city_queries::continent_tiles;
use crate::city::{Citizen, CitizenRef, City, CityRef, entry_at, knows_job_tech};
use crate::interface::{Popup, PopupKind};
use crate::map::map::{city_at, neighbor_offset};
use crate::map::occupancy::count_units_at;
use crate::map::{Map, Tile};
use crate::net::multiplayer::is_multiplayer;
use crate::player::Player;
use crate::player::player_economy::split_treasury;
use crate::player::player_names::leader_title;
use crate::replay::Replay;
use crate::source_literals::str_resistanceends;
use crate::state::game::player_is_human;
use crate::state::{Cx, GameState, find_city, find_unit, map, player, scenario};
use crate::unit::{Unit, UnitRef};

string!(str_barbarian_capture_city_gold = b"BARBARIAN_CAPTURE_CITY_GOLD");
string!(str_barbarian_capture_city_population = b"BARBARIAN_CAPTURE_CITY_POPULATION");
string!(str_barbarian_capture_city_production = b"BARBARIAN_CAPTURE_CITY_PRODUCTION");
string!(str_barbarian_destroy_walls = b"BARBARIAN_DESTROY_WALLS");
string!(str_city_lost_with_wonder = b"CITY_LOST_WITH_WONDER");
string!(str_city_razed_with_wonder = b"CITY_RAZED_WITH_WONDER");
string!(str_destroyedspaceship = b"DESTROYEDSPACESHIP");
string!(str_lostspaceship = b"LOSTSPACESHIP");
string!(str_resisters = b"RESISTERS");
string!(str_seize_city_with_wonder = b"SEIZE_CITY_WITH_WONDER");
string!(str_they_capture_city_gold = b"THEY_CAPTURE_CITY_GOLD");
string!(str_they_convert_city = b"THEY_CONVERT_CITY");
string!(str_they_convert_city_with_wonder = b"THEY_CONVERT_CITY_WITH_WONDER");
string!(str_they_destroy_city_gold = b"THEY_DESTROY_CITY_GOLD");
string!(str_they_raze_city_gold = b"THEY_RAZE_CITY_GOLD");
string!(str_they_refused_to_convert_city = b"THEY_REFUSED_TO_CONVERT_CITY");
string!(str_we_capture_city_gold = b"WE_CAPTURE_CITY_GOLD");
string!(str_we_destroy_city_gold = b"WE_DESTROY_CITY_GOLD");

const none: u32 = 0xFFFF_FFFF;
// The barbarians' raid: the shields up to which it takes a citizen or gold
// rather than the production, and the sound of a raid (play_city_sound's
// 0; its 1 to 3 are a riot's).
const raid_shields: i32 = 10;
const raid_sound: u32 = 0;
// The city's levels (City::size_level): a town, a city.
const town: i32 = 0;
const city_level: i32 = 1;
// The unit types' special actions that double the gold taken [guess: which
// actions].
const plunders: u32 = 0x1008_0000;
// The game's flags of the score of cities taken and of the end of a player
// who loses as many cities as unknown_340[0] [guess: which modes], and
// unknown_340's points of a citizen taken and that count.
const score_games: u32 = 0x26000;
const elimination_games: u32 = 0x400;
const city_points: usize = 8;
const cities_to_eliminate: usize = 0;
// A player's relations with another (Player::relations) that a capture
// counts [guess: what they mean]: 13 and 14 the cities taken by force, 15 a
// conversion refused; and what a capture adds to them.
const taken_13: u32 = 13;
const taken_14: u32 = 14;
const refused: u32 = 15;
const taken_weight: i32 = 0x10;
// The network object's pending message of a city converted: its kind, the
// city's id, the taker, the loser and -1; the kinds of a city with a wonder
// and of one without.
const pending_wonder: u32 = 0x1000;
const pending_plain: u32 = 0x800;
// The BLDG flags a change of owner asks: the palace's (removed with the
// capital), and the small wonders' (removed); and the chance in 4 of a
// building's survival lost to a city taken by force without its taker's
// citizens.
const palace: u32 = Building::center_of_empire;
const small_wonder: u32 = Building::small_wonder;
const sacked: u32 = 4;
// The city's status bits a change of owner clears [guess: what they are].
const status_cleared: u32 = 0x1f;
// The turns of grace from the culture flip of a city taken by force, and of
// one that changed hands otherwise.
const grace_taken: i32 = 1;
const grace_other: i32 = 10;
// The replay's kind of a city taken.
const replay_taken: u8 = 4;
// The city's animation kind that a change of owner leaves [guess: what it
// is], and CTPG's byte that keeps it.
const kept_animation: i32 = 0xb;
// The tiles around a city that the change of owner's refresh looks at, and
// the 288 the new capital counts.
const area_tiles: i32 = 21;
const capital_tiles: i32 = 0x121;
// The roads of a city's tile.
const road: u32 = 1;
const road_and_railroad: u32 = 3;
const railroad_job: i32 = 4;
// The class of sea units, and the seas a ship flees to its capital on
// (more tiles than this).
const sea: i32 = UnitType::sea;
const small_sea: i32 = 0x14;
// count_units_at's filter of the units a new capital counts [guess].
const capital_units: u32 = 4;
// The orders (Unit::State) of a unit of the loser's sent home.
const no_orders: i32 = 0;
// The city order's kinds (City's order types).
const order_improvement: i32 = 1;
const order_unit: i32 = 2;

fn network(gs: &GameState) -> u32 {
	if is_multiplayer(gs) {
		Popup::not_now
	} else {
		0
	}
}

fn relation(gs: &mut GameState, p: i32, other: i32, k: u32) -> &mut i32 {
	&mut gs.players[p as usize].relations[other as usize][k as usize]
}

fn text_param(cx: &mut Cx<'_>, index: u32, text: &[u8]) {
	text_param_string(cx.es, index, text, none as i32, none as i32);
}

fn int_param(cx: &mut Cx<'_>, index: u32, value: i32) {
	text_param_int(cx.es, index, value);
}

/// The leader's title of a player of its government and gender, as the
/// original inlines Player::leader_gender.
fn ruler_title(cx: &mut Cx<'_>, p: i32) -> Vec<u8> {
	let pl = player(cx.gs, p as u32);
	let gender = if pl.custom_leader_name.data()[0] != 0 {
		pl.custom_gender
	} else {
		scenario::civilization(cx.gs, pl.race).leader_gender
	};
	let government = pl.government;
	leader_title(cx, government, gender).to_vec()
}

/// The noun of its civilization, as the original inlines Player::civ_noun.
fn noun(cx: &mut Cx<'_>, p: i32) -> Vec<u8> {
	let pl = player(cx.gs, p as u32);
	if pl.custom_noun.data()[0] != 0 {
		return pl.custom_noun.view().to_vec();
	}
	scenario::civilization(cx.gs, pl.race)
		.get_noun(cx.es)
		.to_vec()
}

/// The adjective of its civilization, as the original inlines
/// Player::civ_adjective.
fn adjective(gs: &GameState, p: i32) -> Vec<u8> {
	let pl = player(gs, p as u32);
	if pl.custom_adjective.data()[0] != 0 {
		return pl.custom_adjective.view().to_vec();
	}
	scenario::civilization(gs, pl.race).get_adjective().to_vec()
}

/// A raiding barbarian's tribe: the first RACE record's city names, 0x18
/// bytes each.
fn tribe_name(gs: &GameState, u: UnitRef) -> Vec<u8> {
	let civ = scenario::civilization(gs, 0);
	scenario::record(&civ.city_names, gs.units[u].barbarian_tribe)
		.text
		.view()
		.to_vec()
}

/// The popup's text (the original reaches its text slot through the
/// virtual method, Popup::form_set_text or Popup::set_text_key alike).
fn popup_text(cx: &mut Cx<'_>, popup: &mut Popup, key: &[u8]) {
	let flag = network(cx.gs);
	popup.text(cx, key, none as i32, None, flag);
}

fn city_name(gs: &GameState, city: CityRef) -> Vec<u8> {
	gs.cities[city].name.view().to_vec()
}

/// The city's great wonders as a link in the temporary string, the text's
/// fourth parameter: each wonder's link starts the string anew, so only the
/// last one's is in it. Whether it has one.
fn wonders_param(cx: &mut Cx<'_>, city: CityRef) -> bool {
	let mut any = false;
	let mut b = 0;
	while b < cx.gs.scenario.building_count {
		let at = b;
		b += 1;
		let bldg = scenario::building(cx.gs, at);
		if bldg.characteristics & 0xff & Building::wonder != Building::wonder {
			continue;
		}
		if !City::has_improvement(cx.gs, city, at, false) {
			continue;
		}
		let bldg = scenario::building(cx.gs, at);
		let t = &mut cx.es.temp_str;
		t.data_mut()[0] = 0;
		t.append(str_link_open.get());
		t.append(bldg.name.view());
		t.append(str_link_equals.get());
		t.append(bldg.civilopedia.view());
		t.append(str_link_close.get());
		any = true;
	}
	if any {
		let text = cx.es.temp_str.view().to_vec();
		text_param(cx, 3, &text);
	}
	any
}

/// The loser's count of cities lost, and its end checked: in the game of
/// elimination it is out with as many as the game's count.
fn count_loss(cx: &mut Cx<'_>, loser: i32, landmass: i32, taker: i32) {
	let gs = &mut *cx.gs;
	gs.players[loser as usize].cities_lost += 1;
	let out = gs.game.flags & elimination_games != 0
		&& gs.players[loser as usize].cities_lost >= gs.game.unknown_340[cities_to_eliminate];
	Player::check_elimination(cx, loser, landmass, taker, out);
}

impl Citizen {
	/// The citizen under a player: of another race, the player's race and
	/// the turn as its owner's; of its own, its resistance ended and no other
	/// owner.
	pub fn set_owner(cx: &mut Cx<'_>, citizen: CitizenRef, player: i32) {
		let race = crate::state::player(cx.gs, player as u32).race;
		if race != cx.gs.citizens[citizen].race {
			let turn = cx.gs.game.turn;
			let z = &mut cx.gs.citizens[citizen];
			z.owner_race = race;
			z.owner_turn = turn;
			return;
		}
		Citizen::set_resisting(cx, citizen, false);
		let z = &mut cx.gs.citizens[citizen];
		z.owner_race = -1;
		z.owner_turn = -1;
	}

	/// Its resistance begun or ended, with its city's tiles and specialists,
	/// and RESISTANCEENDS to the city's owner on the screen once none
	/// resists. The flag is compared and stored as the byte it is.
	pub fn set_resisting(cx: &mut Cx<'_>, citizen: CitizenRef, resisting: bool) {
		if cx.gs.citizens[citizen].status == resisting as u8 {
			return;
		}
		let Some(city) = find_city(cx.gs, cx.gs.citizens[citizen].city_id) else {
			return;
		};
		let gs = &mut *cx.gs;
		gs.citizens[citizen].status = resisting as u8;
		City::assign_citizens(gs, city, 0);
		let worker = gs.scenario.default_citizen;
		let z = &gs.citizens[citizen];
		if z.status != 0 {
			if z.worker_type != worker {
				let index = z.index;
				City::reset_specialists(gs, city, 1, index);
			} else {
				let tile = i32::from(z.tile);
				City::stop_working_tile(gs, city, tile);
			}
			City::assign_citizens(gs, city, 0);
			gs.citizens[citizen].mood = Citizen::resisting;
			return;
		}
		gs.citizens[citizen].mood = if z.worker_type == worker {
			Citizen::content
		} else {
			Citizen::specialist
		};
		if i32::from(gs.cities[city].owner) != cx.ui.screen_player() {
			return;
		}
		if City::resisting_citizens(cx.gs, city, none as i32) as u32 != 0 {
			return;
		}
		let name = city_name(cx.gs, city);
		text_param(cx, 0, &name);
		let c = &cx.gs.cities[city];
		let (x, y) = (i32::from(c.x), i32::from(c.y));
		cx.ui
			.map_message(cx.gs, cx.es, x, y, str_resistanceends.get(), 1);
	}
}

impl City {
	/// Its citizens under `taker`, which took it from `loser`: `involuntary`
	/// (and not `converted`) those that resist the taker, which the screen
	/// player hears of as the owner (RESISTERS); else the loser's nationals
	/// take the taker's race.
	pub fn capture_citizens(
		cx: &mut Cx<'_>,
		city: CityRef,
		taker: i32,
		loser: i32,
		involuntary: bool,
		converted: bool,
	) {
		let mut popup = Popup::new(cx, PopupKind::shared);
		let mut resisting = 0;
		let mut i = 0;
		while i <= cx.gs.cities[city].citizens.last {
			let at = i;
			i += 1;
			let Some(z) = cx.gs.cities[city].citizens.object(at) else {
				continue;
			};
			Citizen::set_owner(cx, z, taker);
			if involuntary {
				if !converted && Citizen::update_resistance(cx, z, true) != 0 {
					resisting += 1;
				}
			} else if cx.gs.citizens[z].race == player(cx.gs, loser as u32).race {
				let turn = cx.gs.game.turn;
				let c = &mut cx.gs.citizens[z];
				c.race = c.owner_race;
				c.race_turn = turn;
				c.owner_race = -1;
				c.owner_turn = -1;
			}
		}
		if cx.ui.screen_player() == i32::from(cx.gs.cities[city].owner) && resisting > 0 {
			int_param(cx, 0, resisting);
			let owner = i32::from(cx.gs.cities[city].owner);
			let government = player(cx.gs, owner as u32).government;
			let gender = Player::leader_gender(cx.gs, owner) as u32;
			let title = leader_title(cx, government, gender as i32).to_vec();
			text_param(cx, 0, &title);
			let name = city_name(cx.gs, city);
			text_param(cx, 1, &name);
			popup_text(cx, &mut popup, str_resisters.get());
			popup.show(cx);
		}
		popup.release(cx);
	}

	/// Its animation off the map, and its id cleared: with `force`, or for
	/// any but a kind 0xb with CTPG's byte set.
	pub fn release_animation(cx: &mut Cx<'_>, city: CityRef, force: bool) {
		let c = &mut cx.gs.cities[city];
		let kind = c.animation_id;
		if kind == 0 {
			return;
		}
		if !force && kind == kept_animation && c.ctpg.infected != 0 {
			return;
		}
		UnitArt::release_animation(cx.es, &mut c.animation);
		c.animation_id = 0;
	}
}

impl Player {
	/// Its taking of cities. A city taken by it (C3X's Leader_capture_city),
	/// by `u` (none for a culture flip or a propaganda's): the barbarians
	/// (player 0) raid it instead, its walls, gold, a citizen or its
	/// production, and their unit leaves; else, `involuntary`, its gold shared
	/// out, the city destroyed for a lone citizen of its owner's, or razed as
	/// the taker chooses (the AI by its razes_captured_city), else kept;
	/// `converted` (a culture flip), a person asked whether to take it, the AI
	/// by its accepts_converted_city. True for the barbarians (player 0),
	/// whether or not they raided it; false where it changed hands or went.
	///
	/// A city id past the network's flags of the cities is flagged in none.
	pub fn capture_city(
		cx: &mut Cx<'_>,
		player: i32,
		city: CityRef,
		u: Option<UnitRef>,
		involuntary: bool,
		converted: bool,
	) -> bool {
		let mut popup = Popup::new(cx, PopupKind::shared);
		let taken = capture_city(cx, &mut popup, player, city, u, involuntary, converted);
		popup.release(cx);
		taken
	}

	/// The change of owner (C3X's Leader_do_capture_city): its capital's and
	/// spaceship's loss, buildings, units, counts and roads, its fields anew,
	/// its culture, its citizens' resistance, the replay, and the loser's end
	/// checked. False.
	///
	/// A landmass or a building past the players' counts is counted in
	/// none.
	pub fn do_capture_city(
		cx: &mut Cx<'_>,
		player: i32,
		city: CityRef,
		involuntary: bool,
		converted: bool,
	) -> bool {
		let mut direction = 0;
		let (mut dx, mut dy) = (0, 0);

		// The city's CTPG is kept through the change and put back after it.
		let saved = cx.gs.cities[city].ctpg.clone();
		let p = player as usize;
		let p_id = cx.gs.players[p].id;
		let c = &cx.gs.cities[city];
		let owner = i32::from(c.owner);
		let o = owner as usize;
		let level = c.culture_level;
		let landmass = i32::from(
			cx.gs.tiles[map::tile_at(cx.gs, i32::from(c.x), i32::from(c.y))].get_landmass(),
		);
		let has = |gs: &GameState, b: i32| City::has_improvement(gs, city, b, false);
		let remove = |cx: &mut Cx<'_>, b: i32| City::add_or_remove_improvement(cx, city, b, 0, 0);
		let unprotected = |gs: &GameState, b: i32| City::has_unprotected_improvement(gs, city, b);
		let each_building = |cx: &mut Cx<'_>, f: &mut dyn FnMut(&mut Cx<'_>, i32)| {
			let mut b = 0;
			while b < cx.gs.scenario.building_count {
				f(cx, b);
				b += 1;
			}
		};

		// The capital: the spaceship lost, the loser's new capital, the
		// palace gone.
		if cx.gs.cities[city].id == crate::state::player(cx.gs, owner as u32).capital {
			Player::lose_spaceship(cx, owner, p_id);
			cx.gs.players[o].capital_taker = p_id;
			cx.gs.players[o].capital_loss_turns = 1;
			Player::choose_capital(cx, owner, Some(city));
			each_building(cx, &mut |cx, b| {
				if has(cx.gs, b) && scenario::building(cx.gs, b).flags & palace != 0 {
					remove(cx, b);
				}
			});
		}
		// The buildings of culture go, and by force without the taker's
		// citizens a building in 4 more; the small wonders.
		each_building(cx, &mut |cx, b| {
			if unprotected(cx.gs, b) && scenario::building(cx.gs, b).culture > 0 {
				remove(cx, b);
			}
		});
		let race = cx.gs.players[p].race;
		if involuntary && !converted && City::count_citizens_of_race(cx.gs, city, race) as u32 == 0
		{
			each_building(cx, &mut |cx, b| {
				if !unprotected(cx.gs, b) {
					return;
				}
				if cx.gs.game.random.draw(sacked) & 0xffff == 0 {
					remove(cx, b);
				}
			});
		}
		each_building(cx, &mut |cx, b| {
			if has(cx.gs, b)
				&& scenario::building(cx.gs, b).characteristics & 0xff & small_wonder
					== small_wonder
			{
				remove(cx, b);
			}
		});

		// The players' cities by landmass that it was [guess: their targets].
		let gs = &mut *cx.gs;
		let id = gs.cities[city].id;
		for k in 1..Player::count as usize {
			if gs.game.player_bits & bit(gs.players[k].id) == 0 {
				continue;
			}
			let q = &mut gs.players[k];
			if let Some(at) = entry_at(&mut q.unknown_1608, landmass)
				&& *at == id
			{
				*at = -1;
			}
			if let Some(at) = entry_at(&mut q.unknown_160c, landmass)
				&& *at == id
			{
				*at = -1;
			}
		}
		// The units it was the city of wake.
		let mut i = 0;
		while i <= cx.gs.unit_list.last {
			if let Some(u) = find_unit(cx.gs, i)
				&& cx.gs.units[u].ai_city == cx.gs.cities[city].id
			{
				Unit::wake(cx, u);
			}
			i += 1;
		}
		City::set_production(cx, city, 0, -1, 0);

		// The counts of its buildings, cities and cities by landmass, and its
		// owner.
		let mut b = 0;
		while b < cx.gs.scenario.building_count {
			if has(cx.gs, b) {
				let gs = &mut *cx.gs;
				if let Some(lost) = entry_at(&mut gs.players[o].building_counts, b)
					&& *lost > 0
				{
					*lost -= 1;
				}
				if let Some(n) = entry_at(&mut gs.players[p].building_counts, b) {
					*n += 1;
				}
			}
			b += 1;
		}
		let gs = &mut *cx.gs;
		gs.players[o].city_count -= 1;
		gs.players[p].city_count += 1;
		if let Some(n) = entry_at(&mut gs.players[o].cities_on_landmass, landmass) {
			*n -= 1;
		}
		if let Some(n) = entry_at(&mut gs.players[p].cities_on_landmass, landmass) {
			*n += 1;
		}
		gs.cities[city].owner = p_id as u8;

		// Its tile's roads, with the railroad where the taker knows its tech.
		let c = &gs.cities[city];
		let (x, y) = (i32::from(c.x), i32::from(c.y));
		let m = &gs.scenario.map;
		let index = ((((m.width >> 1) as u32).wrapping_mul(y as u32)) + ((x as u32 & 0xffff) >> 1))
			& 0xffff;
		let t = m.tile(gs, index as i32);
		if gs.tiles[t].road_bonus(gs) != 0 {
			let railroad = knows_job_tech(gs, player, railroad_job);
			Tile::set_flags(
				cx,
				t,
				0,
				if railroad { road_and_railroad } else { road },
				x,
				y,
			);
		}

		// The loser's units there: by force they go; else they go home to its
		// capital, ships of a small sea to the sea near the city, and those
		// left go.
		let mut i = 0;
		while i <= cx.gs.unit_list.last {
			let at = i;
			i += 1;
			let Some(u) = find_unit(cx.gs, at) else {
				continue;
			};
			let (unit, c) = (&cx.gs.units[u], &cx.gs.cities[city]);
			if unit.x != i32::from(c.x) || unit.y != i32::from(c.y) || unit.owner != owner {
				continue;
			}
			if Unit::containing_army(cx.gs, u).is_some() {
				continue;
			}
			if involuntary {
				Unit::despawn(cx, u, p_id, false, false, false, false, false, false);
				continue;
			}
			let capital = find_city(cx.gs, crate::state::player(cx.gs, owner as u32).capital);
			if let Some(capital) = capital {
				Unit::set_state(cx, u, no_orders);
				let mut home = true;
				if scenario::unit_type(cx.gs, cx.gs.units[u].r#type).unit_class == sea {
					let s = City::largest_adjacent_sea(cx.gs, capital);
					if s == -1 || continent_tiles(cx.gs, s) <= small_sea {
						home = false;
						let c = &cx.gs.cities[city];
						let (cx_, cy_) = (i32::from(c.x), i32::from(c.y));
						Map::sea_direction(cx.gs, cx_, cy_, owner, Some(&mut direction), None);
						let dir = direction;
						if dir != 0 {
							neighbor_offset(dir, &mut dx, &mut dy);
							let m = &cx.gs.scenario.map;
							let nx = m.wrap_x(cx_ + dx);
							let ny = m.wrap_y(cy_ + dy);
							if nx >= 0 && nx < m.width && ny >= 0 && ny < m.height {
								Unit::r#move(cx, u, nx, ny);
							}
						}
					}
				}
				if home {
					let k = &cx.gs.cities[capital];
					let (kx, ky) = (i32::from(k.x), i32::from(k.y));
					Unit::r#move(cx, u, kx, ky);
				}
			}
			let (unit, c) = (&cx.gs.units[u], &cx.gs.cities[city]);
			if unit.x == i32::from(c.x) && unit.y == i32::from(c.y) {
				Unit::despawn(cx, u, owner, false, false, false, false, false, false);
			}
		}
		if is_multiplayer(cx.gs) {
			let id = cx.gs.cities[city].id;
			cx.ui.send_city(cx.gs, cx.es, id, 0);
		}

		// The taker's first city is its capital, with the palace.
		if cx.gs.players[p].city_count == 1 {
			Player::set_capital(cx, player, Some(city));
			let mut b = 0;
			while b < cx.gs.scenario.building_count {
				if scenario::building(cx.gs, b).flags & palace != 0 {
					City::add_or_remove_improvement(cx, city, b, 1, 0);
					break;
				}
				b += 1;
			}
		}
		Player::recompute_auto_improvements(cx.gs, player);
		Player::recompute_auto_improvements(cx.gs, owner);

		// Its fields anew: no food, no shields toward its new order, its
		// grace, the unhappiness of the draft and of rushing halved by force
		// but between people, its status bits, propaganda and CTPG.
		let gs = &mut *cx.gs;
		gs.cities[city].food = 0;
		let cost = City::order_cost(gs, city);
		gs.cities[city].shields = if cost > 0 {
			0
		} else {
			City::order_cost(gs, city)
		};
		City::set_flip_grace(
			gs,
			city,
			if involuntary && !converted {
				grace_taken
			} else {
				grace_other
			},
		);
		let owner_id = crate::state::player(gs, owner as u32).id;
		if involuntary && (!player_is_human(gs, p_id) || !player_is_human(gs, owner_id)) {
			let c = &mut gs.cities[city];
			c.draft_unhappy_turns /= 2;
			c.rush_unhappy_turns /= 2;
		}
		let c = &mut gs.cities[city];
		c.status &= !status_cleared;
		c.propaganda_unhappy = 0;
		// The original restores the saved DataIO fields and CTPG values while
		// retaining the city's vtable (player_do_capture_city at 0x00564800).
		let io = &mut c.ctpg.io;
		io.last_error = saved.io.last_error;
		io.fourcc = saved.io.fourcc;
		io.size = saved.io.size;
		io.reserved = saved.io.reserved;
		io.block_begin = saved.io.block_begin;
		io.block_end = saved.io.block_end;
		c.ctpg.unknown_1c = saved.unknown_1c;
		c.ctpg.unknown_20 = saved.unknown_20;
		c.ctpg.year = saved.year;
		c.ctpg.infected = saved.infected;
		c.ctpg.losses = saved.losses;
		City::release_animation(cx, city, false);

		// Its governor, a network game's person's left to the network.
		let now = i32::from(cx.gs.cities[city].owner);
		let now_id = crate::state::player(cx.gs, now as u32).id;
		if is_multiplayer(cx.gs) && player_is_human(cx.gs, now_id) {
			let screen = cx.ui.screen_player();
			if now == screen {
				let id = cx.gs.cities[city].id;
				cx.ui.send_city_owner(cx.gs, cx.es, id, screen);
			}
		} else {
			City::set_default_governor(cx.gs, city);
		}
		// Its culture: the loser's, with the GAME section's rule, else its own
		// income anew.
		if cx.gs.scenario.game_setup.retain_culture != 0 {
			let c = &mut cx.gs.cities[city];
			let kept = c.culture[o];
			c.culture[usize::from(c.owner)] = if kept > 0 { kept } else { 0 };
		} else {
			City::recompute_culture_income(cx.gs, city);
		}
		City::recompute_cultural_level(cx, city, true, false, false);
		let government = cx.gs.players[p].government;
		if scenario::government(cx.gs, government).force_resettlement != 0 {
			City::force_resettlement(cx, city);
		}
		City::capture_citizens(cx, city, p_id, owner, involuntary, converted);
		City::recompute_yields_and_happiness(cx.gs, city);
		Player::recompute_maintenance(cx.gs, player);
		Player::recompute_maintenance(cx.gs, owner);
		City::assign_citizens(cx.gs, city, 0);
		City::ai_set_production(cx, city, 0);
		let c = &cx.gs.cities[city];
		let (rx, ry, name) = (
			i32::from(c.x as i16),
			i32::from(c.y as i16),
			c.name.view().to_vec(),
		);
		Replay::add(cx.gs, replay_taken, p_id, rx, ry, Some(&name), 0);

		// A defender for a converted city, or one that changed hands between
		// AIs; the taker on the screen sees a city taken by force.
		let owner_id = crate::state::player(cx.gs, owner as u32).id;
		if converted
			|| (!involuntary && !player_is_human(cx.gs, p_id) && !player_is_human(cx.gs, owner_id))
		{
			let r#type = City::best_defender(cx.gs, city, 0, 1) as u32;
			let c = &cx.gs.cities[city];
			let (x, y) = (i32::from(c.x), i32::from(c.y));
			Player::spawn_unit(
				cx,
				player,
				r#type as i32,
				x,
				y,
				none as i32,
				none as i32,
				0,
				0,
				none as i32,
			);
		}
		if involuntary && p_id == cx.ui.screen_player() && !is_multiplayer(cx.gs) {
			City::zoom_to(cx, city, 0);
		}

		// The map around it refreshed: the original looks for a tile of the
		// area that the screen player sees, but its index is the flag, which is
		// not 0 past the last tile, so the refresh always comes.
		for k in 0..area_tiles {
			neighbor_offset(k, &mut dx, &mut dy);
			let m = &cx.gs.scenario.map;
			let c = &cx.gs.cities[city];
			let nx = i32::from(c.x) + dx;
			let ny = i32::from(c.y) + dy;
			let wrap = |v: i32, size: i32, wraps: u32| {
				if m.wrap_flags & wraps == 0 {
					v
				} else if v < 0 {
					v + size
				} else if v >= size {
					v - size
				} else {
					v
				}
			};
			let wx = wrap(nx, m.width, Map::wraps_x);
			let wy = wrap(ny, m.height, Map::wraps_y);
			if wx < 0 || wx >= m.width || wy < 0 || wy >= m.height {
				continue;
			}
			let at = ((((m.width >> 1) as u32).wrapping_mul(wy as u32))
				+ ((wx as u32 & 0xffff) >> 1))
				& 0xffff;
			let viewer = crate::state::player(cx.gs, cx.ui.screen_player() as u32).id;
			if cx.gs.tiles[m.tile(cx.gs, at as i32)].explored & bit(viewer) != 0 {
				break;
			}
		}
		let c = &cx.gs.cities[city];
		let (x, y) = (i32::from(c.x), i32::from(c.y));
		cx.ui.refresh_map(cx.gs, cx.es, x, y, level);
		cx.ui.redraw_map();

		count_loss(cx, owner, landmass, p_id);
		for k in 1..Player::count {
			let q_id = crate::state::player(cx.gs, k).id;
			if cx.gs.game.player_bits & bit(q_id) != 0 {
				Player::recompute_landmasses(cx.gs, k as i32, true);
			}
		}
		false
	}

	/// A city it takes razed: a count of the owner's toward it, half the
	/// city's citizens its slaves (RULE's captured unit of the owner's race),
	/// and the city razed.
	pub fn raze_captured_city(cx: &mut Cx<'_>, player: i32, city: CityRef) {
		let p_id = cx.gs.players[player as usize].id;
		let owner = usize::from(cx.gs.cities[city].owner);
		cx.gs.players[owner].relations[p_id as usize][Player::abandoned_cities as usize] += 1;
		let mut n = cx.gs.cities[city].population.size / 2;
		while n > 0 {
			let captured = cx.gs.scenario.rules.captured_unit;
			let c = &cx.gs.cities[city];
			let (x, y) = (i32::from(c.x), i32::from(c.y));
			let race = crate::state::player(cx.gs, u32::from(c.owner)).race;
			Player::spawn_unit(
				cx,
				player,
				captured,
				x,
				y,
				none as i32,
				none as i32,
				0,
				0,
				race,
			);
			n -= 1;
		}
		City::raze(cx, city, p_id, false);
	}

	/// Its new capital once `lost` is gone: the city of its others with the
	/// most citizens, units and citizens of its race, and cities of its
	/// among the 288 tiles around, with the palace; none without a city.
	pub fn choose_capital(cx: &mut Cx<'_>, player: i32, lost: Option<CityRef>) {
		let (mut dx, mut dy) = (0, 0);
		let mut best = None;
		let mut most = 0;
		let gs = &mut *cx.gs;
		let p_id = gs.players[player as usize].id;
		let mut i = 0;
		while i <= gs.city_list.last {
			let at = i;
			i += 1;
			let Some(city) = find_city(gs, at) else {
				continue;
			};
			if Some(city) == lost || i32::from(gs.cities[city].owner) != p_id {
				continue;
			}
			let race = gs.players[player as usize].race;
			let c = &gs.cities[city];
			let (x0, y0) = (i32::from(c.x), i32::from(c.y));
			let mut score = c.population.size;
			score += count_units_at(gs, x0, y0, capital_units, -1, 0, -1);
			score += City::count_citizens_of_race(gs, city, race) * 2;
			for k in 1..capital_tiles {
				neighbor_offset(k, &mut dx, &mut dy);
				let m = &gs.scenario.map;
				let mut x = x0 + dx;
				if m.wrap_flags & Map::wraps_x != 0 {
					x = if x < 0 {
						x + m.width
					} else if x >= m.width {
						x - m.width
					} else {
						x
					};
				}
				let mut y = y0 + dy;
				if m.wrap_flags & Map::wraps_y != 0 {
					y = if y < 0 {
						y + m.height
					} else if y >= m.height {
						y - m.height
					} else {
						y
					};
				}
				if x < 0 || x >= m.width || y < 0 || y >= m.height {
					continue;
				}
				let Some(near) = city_at(gs, x, y) else {
					continue;
				};
				if Some(near) == lost || i32::from(gs.cities[near].owner) != p_id {
					continue;
				}
				score += City::size_level(gs, near) + 1;
			}
			if score > most {
				most = score;
				best = Some(city);
			}
		}
		let Some(best) = best else {
			Player::set_capital(cx, player, None);
			return;
		};
		Player::set_capital(cx, player, Some(best));
		let mut b = 0;
		while b < cx.gs.scenario.building_count {
			if scenario::building(cx.gs, b).flags & palace != 0 {
				City::add_or_remove_improvement(cx, best, b, 1, 0);
				return;
			}
			b += 1;
		}
	}

	/// Its spaceship's parts lost to `taker`, and the message of it to
	/// either of them on the screen.
	pub fn lose_spaceship(cx: &mut Cx<'_>, player: i32, taker: i32) {
		let mut popup = Popup::new(cx, PopupKind::shared);
		lose_spaceship(cx, &mut popup, player, taker);
		popup.release(cx);
	}
}

/// The body of Player::lose_spaceship, with the game's popup.
fn lose_spaceship(cx: &mut Cx<'_>, popup: &mut Popup, player: i32, taker: i32) {
	let mut lost = false;
	let gs = &mut *cx.gs;
	let mut k = 0;
	while k < gs.scenario.rules.spaceship_part_count {
		if let Some(part) = entry_at(&mut gs.players[player as usize].spaceship_parts, k)
			&& *part > 0
		{
			*part = 0;
			lost = true;
		}
		k += 1;
	}
	if !lost {
		return;
	}
	let screen = cx.ui.screen_player();
	if cx.gs.players[player as usize].id == screen {
		let noun = noun(cx, taker);
		text_param(cx, 0, &noun);
		popup_text(cx, popup, str_lostspaceship.get());
	} else if taker == screen {
		let adjective = adjective(cx.gs, player);
		text_param(cx, 0, &adjective);
		popup_text(cx, popup, str_destroyedspaceship.get());
	} else {
		return;
	}
	popup.show(cx);
}

/// The body of Player::capture_city, with the game's popup.
fn capture_city(
	cx: &mut Cx<'_>,
	popup: &mut Popup,
	player: i32,
	city: CityRef,
	u: Option<UnitRef>,
	involuntary: bool,
	converted: bool,
) -> bool {
	let (mut order_type, mut order_id) = (0, 0);
	let mut bonus = 0;
	let p = player as usize;
	let p_id = cx.gs.players[p].id;
	let c = &cx.gs.cities[city];
	let owner = i32::from(c.owner);
	let landmass =
		i32::from(cx.gs.tiles[map::tile_at(cx.gs, i32::from(c.x), i32::from(c.y))].get_landmass());
	let level = c.culture_level;
	let loser = owner;
	let screen = |cx: &Cx<'_>| cx.ui.screen_player();

	if p_id == 0 {
		let Some(u) = u else {
			return true;
		};
		let count_owners = |gs: &GameState| {
			City::count_citizens_of_race(gs, city, crate::state::player(gs, owner as u32).race)
		};
		let owner_gold = |gs: &GameState| {
			let o = crate::state::player(gs, owner as u32);
			o.gold_rest + o.gold_key
		};
		let mut production = false;
		if City::size_level(cx.gs, city) <= town && City::bombard_defence(cx.gs, city) > 0 {
			// The walls go.
			let b = City::bombard_building(cx, city, None);
			if b != -1 && owner == screen(cx) {
				let title = ruler_title(cx, loser);
				text_param(cx, 0, &title);
				let name = city_name(cx.gs, city);
				text_param(cx, 1, &name);
				let tribe = tribe_name(cx.gs, u);
				text_param(cx, 2, &tribe);
				let building = scenario::building(cx.gs, b).name.view().to_vec();
				text_param(cx, 3, &building);
				play_city_sound(cx, raid_sound);
				popup_text(cx, popup, str_barbarian_destroy_walls.get());
				popup.show(cx);
			}
		} else if cx.gs.cities[city].shields > raid_shields
			|| (count_owners(cx.gs) <= 1 && owner_gold(cx.gs) == 0)
		{
			production = true;
		} else if count_owners(cx.gs) > 1 {
			// A citizen.
			let race = crate::state::player(cx.gs, owner as u32).race;
			City::remove_population(cx, city, 1, race, false);
			if owner == screen(cx) {
				let name = city_name(cx.gs, city);
				text_param(cx, 0, &name);
				let tribe = tribe_name(cx.gs, u);
				text_param(cx, 1, &tribe);
				popup_text(cx, popup, str_barbarian_capture_city_population.get());
				play_city_sound(cx, raid_sound);
				popup.show(cx);
			}
		} else {
			// The gold of a city of its owner's: at least 1 of what there is.
			let gold = owner_gold(cx.gs);
			let cities = crate::state::player(cx.gs, owner as u32).city_count;
			let mut taken = checked_div(gold, cities, "Player::capture_city");
			if taken == 0 {
				taken = if owner_gold(cx.gs) > 1 {
					1
				} else {
					owner_gold(cx.gs)
				};
			}
			let total = owner_gold(cx.gs) - taken;
			let o = &mut cx.gs.players[owner as usize];
			split_treasury(&mut o.gold_key, &mut o.gold_rest, total);
			if owner == screen(cx) {
				let name = city_name(cx.gs, city);
				text_param(cx, 0, &name);
				let tribe = tribe_name(cx.gs, u);
				text_param(cx, 1, &tribe);
				int_param(cx, 0, taken);
				popup_text(cx, popup, str_barbarian_capture_city_gold.get());
				play_city_sound(cx, raid_sound);
				popup.show(cx);
			}
		}
		if production {
			// The production: the shields, or what an order with none costs.
			let cost = City::order_cost(cx.gs, city);
			cx.gs.cities[city].shields = if cost > 0 {
				0
			} else {
				City::order_cost(cx.gs, city)
			};
			if owner == screen(cx) {
				let name = city_name(cx.gs, city);
				text_param(cx, 0, &name);
				let tribe = tribe_name(cx.gs, u);
				text_param(cx, 1, &tribe);
				cx.gs.cities[city].get_order(Some(&mut order_type), Some(&mut order_id));
				let (r#type, id) = (order_type, order_id);
				if r#type == order_improvement {
					let name = scenario::building(cx.gs, id).name.view().to_vec();
					text_param(cx, 2, &name);
				} else if r#type == order_unit {
					let name = scenario::unit_type(cx.gs, id).name.view().to_vec();
					text_param(cx, 2, &name);
				}
				popup_text(cx, popup, str_barbarian_capture_city_production.get());
				play_city_sound(cx, raid_sound);
				popup.show(cx);
			}
		}
		Unit::despawn(cx, u, 0, false, false, false, false, false, false);
		return true;
	}

	if is_multiplayer(cx.gs) {
		let id = cx.gs.cities[city].id;
		if let Some(listed) = crate::id_list::object(&cx.gs.city_list, id) {
			let listed_id = cx.gs.cities[listed].id;
			if let Some(flag) = cx
				.gs
				.mp_object
				.city_flags
				.get_mut(listed_id as u32 as usize)
			{
				*flag = 1;
			}
		}
		cx.ui.forget_city(cx.gs, cx.es, id);
	}

	if converted {
		// The city's people go over to the taker: a person is asked, unless
		// in a network game, where the answer is a pending message; the AI
		// asks its accepts_converted_city.
		let wonders = wonders_param(cx, city);
		if p_id == screen(cx) {
			if is_multiplayer(cx.gs) {
				let id = cx.gs.cities[city].id;
				let mp = &mut cx.gs.mp_object;
				mp.deferred_popup = if wonders {
					pending_wonder
				} else {
					pending_plain
				};
				mp.deferred_args[2] = owner;
				mp.deferred_args[1] = p_id;
				mp.deferred_args[0] = id;
				mp.deferred_args[3] = -1;
				return false;
			}
			let title = ruler_title(cx, player);
			text_param(cx, 0, &title);
			let name = city_name(cx.gs, city);
			text_param(cx, 1, &name);
			let key = if wonders {
				str_we_convert_city_with_wonder.get()
			} else {
				str_we_convert_city.get()
			};
			popup_text(cx, popup, key);
			if popup.show(cx) == 1 {
				*relation(cx.gs, loser, p_id, refused) += 1;
				return false;
			}
			return Player::do_capture_city(cx, player, city, involuntary, converted);
		}
		if !player_is_human(cx.gs, p_id) && Player::accepts_converted_city(cx.gs, player, city) == 0
		{
			if owner == screen(cx) {
				let title = ruler_title(cx, loser);
				text_param(cx, 0, &title);
				let name = city_name(cx.gs, city);
				text_param(cx, 1, &name);
				let adjective = adjective(cx.gs, player);
				text_param(cx, 2, &adjective);
				let noun = noun(cx, player);
				text_param(cx, 3, &noun);
				popup_text(cx, popup, str_they_refused_to_convert_city.get());
				popup.show(cx);
			}
			*relation(cx.gs, loser, p_id, refused) += 1;
			return false;
		}
		if player_is_human(cx.gs, p_id) && is_multiplayer(cx.gs) {
			return false;
		}
		if owner == screen(cx) {
			let title = ruler_title(cx, loser);
			text_param(cx, 0, &title);
			let name = city_name(cx.gs, city);
			text_param(cx, 1, &name);
			let noun = noun(cx, player);
			text_param(cx, 2, &noun);
			let key = if wonders {
				str_they_convert_city_with_wonder.get()
			} else {
				str_they_convert_city.get()
			};
			popup_text(cx, popup, key);
			popup.show(cx);
		}
		return Player::do_capture_city(cx, player, city, involuntary, converted);
	}
	if !involuntary {
		return Player::do_capture_city(cx, player, city, involuntary, converted);
	}

	// Taken by force: the loser's counts of it, the score, and the gold.
	let gs = &mut *cx.gs;
	if p_id != 0 && crate::state::player(gs, owner as u32).id != 0 && owner != p_id {
		*relation(gs, loser, p_id, taken_13) += taken_weight;
		let was = *relation(gs, loser, p_id, taken_14);
		gs.players[loser as usize].set_relation(p_id as u32, taken_14, was + taken_weight);
	}
	if gs.game.flags & score_games != 0 {
		let points = gs.game.unknown_340[city_points] * gs.cities[city].population.size;
		gs.players[p].victory_points[0] += points;
		let points = gs.game.unknown_340[city_points] * gs.cities[city].population.size;
		gs.players[p].unknown_15b8[3] += points;
	}
	// All of the gold of a last city, else a share by its level, twice that
	// for a unit that plunders.
	let taken = if crate::state::player(gs, owner as u32).city_count == 1 {
		gs.players[loser as usize].treasury()
	} else {
		let cities = crate::state::player(gs, owner as u32).city_count;
		let mut taken = checked_div(
			gs.players[loser as usize].treasury(),
			cities,
			"Player::capture_city",
		);
		let at = City::size_level(gs, city);
		if at == town {
			taken /= 2;
		} else if at == city_level {
			taken = (taken * 3) / 4;
		}
		if let Some(u) = u
			&& scenario::unit_type(gs, gs.units[u].r#type).actions
				[UnitType::special_actions as usize]
				& plunders
				!= 0
		{
			bonus = taken;
		}
		taken
	};
	let pl = &mut gs.players[p];
	let total = pl.gold_rest + bonus + taken + pl.gold_key;
	pl.set_treasury(total);
	let total = gs.players[loser as usize].treasury() - taken;
	gs.players[loser as usize].set_treasury(total);

	// A city of none of the taker's citizens and none of its culture: a lone
	// citizen of the loser's in a city of the first cultural level is
	// destroyed with it, else the city loses a citizen.
	let race = gs.players[p].race;
	if City::count_citizens_of_race(gs, city, race) as u32 == 0
		&& gs.cities[city].culture[p_id as usize] == 0
	{
		if gs.cities[city].population.size == 1 {
			let loser_race = crate::state::player(gs, owner as u32).race;
			if City::count_citizens_of_race(gs, city, loser_race) == 1 && level == 1 {
				if p_id == screen(cx) {
					let title = ruler_title(cx, player);
					text_param(cx, 0, &title);
					let name = city_name(cx.gs, city);
					text_param(cx, 1, &name);
					int_param(cx, 0, bonus + taken);
					popup_text(cx, popup, str_we_destroy_city_gold.get());
					popup.show(cx);
				} else if owner == screen(cx) {
					let title = ruler_title(cx, loser);
					text_param(cx, 0, &title);
					let name = city_name(cx.gs, city);
					text_param(cx, 1, &name);
					let noun = noun(cx, player);
					text_param(cx, 2, &noun);
					int_param(cx, 0, taken);
					popup_text(cx, popup, str_they_destroy_city_gold.get());
					popup.show(cx);
				}
				City::raze(cx, city, p_id, false);
				count_loss(cx, loser, landmass, p_id);
				return false;
			}
		} else {
			if p_id != 0 && crate::state::player(gs, owner as u32).id != 0 && owner != p_id {
				*relation(gs, loser, p_id, taken_13) += 1;
				*relation(gs, loser, p_id, taken_14) += 1;
			}
			City::remove_population(cx, city, 1, -1, false);
		}
	}

	// Kept or razed: a person on the screen chooses, the AI by its
	// razes_captured_city.
	let wonders = wonders_param(cx, city);
	if p_id == screen(cx) && !is_multiplayer(cx.gs) {
		let title = ruler_title(cx, player);
		text_param(cx, 0, &title);
		let name = city_name(cx.gs, city);
		text_param(cx, 1, &name);
		int_param(cx, 0, bonus + taken);
		let key = if wonders {
			str_seize_city_with_wonder.get()
		} else {
			str_we_capture_city_gold.get()
		};
		popup_text(cx, popup, key);
		if popup.show(cx) != 1 {
			return Player::do_capture_city(cx, player, city, involuntary, converted);
		}
		Player::raze_captured_city(cx, player, city);
		count_loss(cx, loser, landmass, p_id);
		return false;
	}
	if !player_is_human(cx.gs, p_id) && Player::razes_captured_city(cx.gs, player, city) != 0 {
		if owner == screen(cx) {
			let title = ruler_title(cx, loser);
			text_param(cx, 0, &title);
			let name = city_name(cx.gs, city);
			text_param(cx, 1, &name);
			let noun = noun(cx, player);
			text_param(cx, 2, &noun);
			int_param(cx, 0, taken);
			let key = if wonders {
				str_city_razed_with_wonder.get()
			} else {
				str_they_raze_city_gold.get()
			};
			popup_text(cx, popup, key);
			popup.show(cx);
		}
		Player::raze_captured_city(cx, player, city);
		count_loss(cx, loser, landmass, p_id);
		return false;
	}
	if owner == screen(cx) {
		let title = ruler_title(cx, loser);
		text_param(cx, 0, &title);
		let name = city_name(cx.gs, city);
		text_param(cx, 1, &name);
		let noun = noun(cx, player);
		text_param(cx, 2, &noun);
		int_param(cx, 0, taken);
		let key = if wonders {
			str_city_lost_with_wonder.get()
		} else {
			str_they_capture_city_gold.get()
		};
		popup_text(cx, popup, key);
		popup.show(cx);
	}
	Player::do_capture_city(cx, player, city, involuntary, converted)
}
