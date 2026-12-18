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
	STR_LINK_CLOSE, STR_LINK_EQUALS, STR_LINK_OPEN, STR_WE_CONVERT_CITY,
	STR_WE_CONVERT_CITY_WITH_WONDER,
};
use civ3_base::x86::{bit, checked_div};
use civ3_engine::graphics::snippets::{text_param_int, text_param_string};
use civ3_engine::unit_art::UnitArt;

use crate::audio_policy::play_city_sound;
use crate::biq::building::Building;
use crate::biq::unit_type::UnitPrototype;
use crate::city::city_queries::continent_tiles;
use crate::city::{Citizen, CitizenRef, City, CityPlague, CityRef, entry_at, knows_job_tech};
use crate::engine::dataio::DataIOBase;
use crate::interface::{Popup, PopupKind};
use crate::map::map::{city_at, neighbor_offset};
use crate::map::occupancy::count_units_at;
use crate::map::{Civ3World, Tile};
use crate::net::multiplayer::is_multiplayer;
use crate::player::Leader;
use crate::player::player_economy::split_treasury;
use crate::player::player_names::leader_title;
use crate::replay::ReplaySystem;
use crate::source_literals::STR_RESISTANCEENDS;
use crate::state::game::player_is_human;
use crate::state::{Cx, GameState, find_city, find_unit, map, player, scenario};
use crate::unit::{Unit, UnitRef};

const STR_BARBARIAN_CAPTURE_CITY_GOLD: &[u8] = b"BARBARIAN_CAPTURE_CITY_GOLD";
const STR_BARBARIAN_CAPTURE_CITY_POPULATION: &[u8] = b"BARBARIAN_CAPTURE_CITY_POPULATION";
const STR_BARBARIAN_CAPTURE_CITY_PRODUCTION: &[u8] = b"BARBARIAN_CAPTURE_CITY_PRODUCTION";
const STR_BARBARIAN_DESTROY_WALLS: &[u8] = b"BARBARIAN_DESTROY_WALLS";
const STR_CITY_LOST_WITH_WONDER: &[u8] = b"CITY_LOST_WITH_WONDER";
const STR_CITY_RAZED_WITH_WONDER: &[u8] = b"CITY_RAZED_WITH_WONDER";
const STR_DESTROYEDSPACESHIP: &[u8] = b"DESTROYEDSPACESHIP";
const STR_LOSTSPACESHIP: &[u8] = b"LOSTSPACESHIP";
const STR_RESISTERS: &[u8] = b"RESISTERS";
const STR_SEIZE_CITY_WITH_WONDER: &[u8] = b"SEIZE_CITY_WITH_WONDER";
const STR_THEY_CAPTURE_CITY_GOLD: &[u8] = b"THEY_CAPTURE_CITY_GOLD";
const STR_THEY_CONVERT_CITY: &[u8] = b"THEY_CONVERT_CITY";
const STR_THEY_CONVERT_CITY_WITH_WONDER: &[u8] = b"THEY_CONVERT_CITY_WITH_WONDER";
const STR_THEY_DESTROY_CITY_GOLD: &[u8] = b"THEY_DESTROY_CITY_GOLD";
const STR_THEY_RAZE_CITY_GOLD: &[u8] = b"THEY_RAZE_CITY_GOLD";
const STR_THEY_REFUSED_TO_CONVERT_CITY: &[u8] = b"THEY_REFUSED_TO_CONVERT_CITY";
const STR_WE_CAPTURE_CITY_GOLD: &[u8] = b"WE_CAPTURE_CITY_GOLD";
const STR_WE_DESTROY_CITY_GOLD: &[u8] = b"WE_DESTROY_CITY_GOLD";

// The barbarians' raid: the shields up to which it takes a citizen or gold
// rather than the production, and the sound of a raid (play_city_sound's
// 0; its 1 to 3 are a riot's).
const RAID_SHIELDS: i32 = 10;
const RAID_SOUND: u32 = 0;
// The city's levels (City::size_level): a town, a city.
const TOWN: i32 = 0;
const CITY_LEVEL: i32 = 1;
// Victory conditions give points per citizen captured and a limit on cities lost.
const SCORE_GAMES: u32 = 0x26000;
const ELIMINATION_GAMES: u32 = 0x400;
const CITY_POINTS: usize = 8;
const CITIES_TO_ELIMINATE: usize = 0;
// A captured city counts as sixteen attacks in diplomatic relations.
const TAKEN_WEIGHT: i32 = 0x10;
// The network object's pending message of a city converted: its kind, the
// city's id, the taker, the loser and -1; the kinds of a city with a wonder
// and of one without.
const PENDING_WONDER: u32 = 0x1000;
const PENDING_PLAIN: u32 = 0x800;
// The BLDG flags a change of owner asks: the palace's (removed with the
// capital), and the small wonders' (removed); and the chance in 4 of a
// building's survival lost to a city taken by force without its taker's
// citizens.
const PALACE: u32 = Building::CENTER_OF_EMPIRE;
const SMALL_WONDER: u32 = Building::SMALL_WONDER;
const SACKED: u32 = 4;
// The city's status bits a change of owner clears [guess: what they are].
const STATUS_CLEARED: u32 = 0x1f;
// The turns of grace from the culture flip of a city taken by force, and of
// one that changed hands otherwise.
const GRACE_TAKEN: i32 = 1;
const GRACE_OTHER: i32 = 10;
// The replay's kind of a city taken.
const REPLAY_TAKEN: u8 = 4;
// The city's animation kind that a change of owner leaves [guess: what it
// is], and CTPG's byte that keeps it.
const KEPT_ANIMATION: i32 = 0xb;
// The 288 tiles around a city that the new capital counts.
const CAPITAL_TILES: i32 = 0x121;
// The roads of a city's tile.
const ROAD: u32 = 1;
const ROAD_AND_RAILROAD: u32 = 3;
const RAILROAD_JOB: i32 = 4;
// The class of sea units, and the seas a ship flees to its capital on
// (more tiles than this).
const SEA: i32 = UnitPrototype::SEA;
const SMALL_SEA: i32 = 0x14;
// count_units_at's filter of the units a new capital counts [guess].
const CAPITAL_UNITS: u32 = 4;
// The city order's kinds (City's order types).
const ORDER_IMPROVEMENT: i32 = 1;
const ORDER_UNIT: i32 = 2;

fn network(gs: &GameState) -> u32 {
	if is_multiplayer(gs) {
		Popup::NONBLOCKING
	} else {
		0
	}
}

fn relation(gs: &mut GameState, player: i32, other: i32, k: u32) -> &mut i32 {
	&mut gs.players[player as usize].relations[other as usize][k as usize]
}

fn text_param(cx: &mut Cx<'_>, index: u32, text: &[u8]) {
	text_param_string(cx.es, index, text, -1, -1);
}

fn int_param(cx: &mut Cx<'_>, index: u32, value: i32) {
	text_param_int(cx.es, index, value);
}

/// The leader's title of a player of its government and gender, as the
/// original inlines Leader::leader_gender.
fn ruler_title(cx: &mut Cx<'_>, player_slot: i32) -> Vec<u8> {
	let pl = player(cx.gs, player_slot as u32);
	let gender = if pl.custom_leader_name.data()[0] != 0 {
		pl.custom_gender
	} else {
		scenario::civilization(cx.gs, pl.race).leader_gender
	};
	let government = pl.government;
	leader_title(cx, government, gender).to_vec()
}

/// The noun of its civilization, as the original inlines Leader::civ_noun.
fn noun(cx: &mut Cx<'_>, player_slot: i32) -> Vec<u8> {
	let pl = player(cx.gs, player_slot as u32);
	if pl.custom_noun.data()[0] != 0 {
		return pl.custom_noun.view().to_vec();
	}
	scenario::civilization(cx.gs, pl.race).noun(cx.es).to_vec()
}

/// The adjective of its civilization, as the original inlines
/// Leader::civ_adjective.
fn adjective(gs: &GameState, player_slot: i32) -> Vec<u8> {
	let pl = player(gs, player_slot as u32);
	if pl.custom_adjective.data()[0] != 0 {
		return pl.custom_adjective.view().to_vec();
	}
	scenario::civilization(gs, pl.race).adjective().to_vec()
}

/// A raiding barbarian's tribe: the first RACE record's city names, 0x18
/// bytes each.
fn tribe_name(gs: &GameState, unit: UnitRef) -> Vec<u8> {
	let civ = scenario::civilization(gs, 0);
	scenario::record(civ.city_names.as_deref(), gs.units[unit].barbarian_tribe)
		.text
		.view()
		.to_vec()
}

/// The popup's text (the original reaches its text slot through the
/// virtual method, Popup::form_set_text or Popup::set_text_key alike).
fn popup_text(cx: &mut Cx<'_>, popup: &mut Popup, key: &[u8]) {
	let flag = network(cx.gs);
	popup.text(cx, key, -1, None, flag);
}

fn city_name(gs: &GameState, city: CityRef) -> Vec<u8> {
	gs.cities[city].name.view().to_vec()
}

/// The city's great wonders as a link in the temporary string, the text's
/// fourth parameter: each wonder's link starts the string anew, so only the
/// last one's is in it. Whether it has one.
fn wonders_param(cx: &mut Cx<'_>, city: CityRef) -> bool {
	let mut any = false;
	for building_id in 0..cx.gs.scenario.building_count {
		let bldg = scenario::building(cx.gs, building_id);
		if bldg.characteristics & 0xff & Building::WONDER != Building::WONDER
			|| !City::has_improvement(cx.gs, city, building_id, false)
		{
			continue;
		}
		let t = &mut cx.es.temp_str;
		t.data_mut()[0] = 0;
		t.append(STR_LINK_OPEN);
		t.append(bldg.name.view());
		t.append(STR_LINK_EQUALS);
		t.append(bldg.civilopedia.view());
		t.append(STR_LINK_CLOSE);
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
	let out = gs.game.flags & ELIMINATION_GAMES != 0
		&& gs.players[loser as usize].cities_lost
			>= gs.game.victory_conditions[CITIES_TO_ELIMINATE];
	Leader::check_elimination(cx, loser, landmass, taker, out);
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
		if cx.gs.citizens[citizen].status == u8::from(resisting) {
			return;
		}
		let Some(city) = find_city(cx.gs, cx.gs.citizens[citizen].city_id) else {
			return;
		};
		let gs = &mut *cx.gs;
		gs.citizens[citizen].status = u8::from(resisting);
		City::ai_employ_citizens(gs, city, false);
		let worker = gs.scenario.default_citizen;
		let z = &gs.citizens[citizen];
		if z.status != 0 {
			if z.worker_type == worker {
				let tile = i32::from(z.tile);
				City::remove_working_tile(gs, city, tile);
			} else {
				let index = z.index;
				City::decrement_specialists(gs, city, 1, index);
			}
			City::ai_employ_citizens(gs, city, false);
			gs.citizens[citizen].mood = Citizen::RESISTING;
			return;
		}
		gs.citizens[citizen].mood = if z.worker_type == worker {
			Citizen::CONTENT
		} else {
			Citizen::SPECIALIST
		};
		if i32::from(gs.cities[city].owner) != cx.ui.screen_player() {
			return;
		}
		if City::num_resisters(cx.gs, city, -1) != 0 {
			return;
		}
		let name = city_name(cx.gs, city);
		text_param(cx, 0, &name);
		let city_data = &cx.gs.cities[city];
		let (x, y) = (i32::from(city_data.x), i32::from(city_data.y));
		cx.ui.map_message(cx.gs, cx.es, x, y, STR_RESISTANCEENDS, 1);
	}
}

impl City {
	/// Its citizens under `taker`, which took it from `loser`: `involuntary`
	/// (and not `converted`) those that resist the taker, which the screen
	/// player hears of as the owner (RESISTERS); else the loser's nationals
	/// take the taker's race.
	pub fn conquer_citizens(
		cx: &mut Cx<'_>,
		city: CityRef,
		taker: i32,
		loser: i32,
		involuntary: bool,
		converted: bool,
	) {
		let mut popup = Popup::new(cx, PopupKind::Shared);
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
				if !converted && Citizen::update_resistance(cx, z, true) {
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
			let gender = Leader::leader_gender(cx.gs, owner);
			let title = leader_title(cx, government, gender).to_vec();
			text_param(cx, 0, &title);
			let name = city_name(cx.gs, city);
			text_param(cx, 1, &name);
			popup_text(cx, &mut popup, STR_RESISTERS);
			popup.show(cx);
		}
		popup.release(cx);
	}

	/// Its animation off the map, and its id cleared: with `force`, or for
	/// any but a kind 0xb with CTPG's byte set.
	pub fn remove_animation(cx: &mut Cx<'_>, city: CityRef, force: bool) {
		let city_data = &mut cx.gs.cities[city];
		let kind = city_data.animation_id;
		if kind == 0 {
			return;
		}
		if !force && kind == KEPT_ANIMATION && city_data.plague.infected != 0 {
			return;
		}
		UnitArt::release_animation(cx.es, &mut city_data.animation);
		city_data.animation_id = 0;
	}
}

impl Leader {
	/// Its taking of cities. A city taken by it (C3X's Leader_capture_city),
	/// by `unit` (none for a culture flip or a propaganda's): the barbarians
	/// (player 0) raid it instead, its walls, gold, a citizen or its
	/// production, and their unit leaves; else, `involuntary`, its gold shared
	/// out, the city destroyed for a lone citizen of its owner's, or razed as
	/// the taker chooses (the AI by its ai_raze_city), else kept;
	/// `converted` (a culture flip), a person asked whether to take it, the AI
	/// by its ai_convert_city. True for the barbarians (player 0),
	/// whether or not they raided it; false where it changed hands or went.
	///
	/// A city id past the network's flags of the cities is flagged in none.
	pub fn acquire_city(
		cx: &mut Cx<'_>,
		player: i32,
		city: CityRef,
		unit: Option<UnitRef>,
		involuntary: bool,
		converted: bool,
	) -> bool {
		let mut popup = Popup::new(cx, PopupKind::Shared);
		let taken = acquire_city(cx, &mut popup, player, city, unit, involuntary, converted);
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
	pub fn do_post_acquire_city(
		cx: &mut Cx<'_>,
		player: i32,
		city: CityRef,
		involuntary: bool,
		converted: bool,
	) -> bool {
		// The city's CTPG is kept through the change and put back after it.
		let saved = cx.gs.cities[city].plague.clone();
		let player_index = player as usize;
		let p_id = cx.gs.players[player_index].id;
		let city_data = &cx.gs.cities[city];
		let owner = i32::from(city_data.owner);
		let owner_index = owner as usize;
		let level = city_data.culture_level;
		let landmass = i32::from(
			cx.gs.tiles[map::tile_at(cx.gs, i32::from(city_data.x), i32::from(city_data.y))]
				.continent(),
		);
		let has = |gs: &GameState, b: i32| City::has_improvement(gs, city, b, false);
		let remove = |cx: &mut Cx<'_>, b: i32| City::add_or_remove_improvement(cx, city, b, 0, 0);
		let unprotected = |gs: &GameState, b: i32| City::has_unprotected_improvement(gs, city, b);
		let each_building = |cx: &mut Cx<'_>, f: &mut dyn FnMut(&mut Cx<'_>, i32)| {
			for building_id in 0..cx.gs.scenario.building_count {
				f(cx, building_id);
			}
		};

		// The capital: the spaceship lost, the loser's new capital, the
		// palace gone.
		if cx.gs.cities[city].id == crate::state::player(cx.gs, owner as u32).capital {
			Leader::lose_spaceship(cx, owner, p_id);
			cx.gs.players[owner_index].capital_taker = p_id;
			cx.gs.players[owner_index].capital_loss_turns = 1;
			Leader::ai_find_new_capital(cx, owner, Some(city));
			each_building(cx, &mut |cx, b| {
				if has(cx.gs, b) && scenario::building(cx.gs, b).flags & PALACE != 0 {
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
		let race = cx.gs.players[player_index].race;
		if involuntary && !converted && City::count_citizens_of_race(cx.gs, city, race) == 0 {
			each_building(cx, &mut |cx, b| {
				if !unprotected(cx.gs, b) {
					return;
				}
				if cx.gs.game.random.draw(SACKED) & 0xffff == 0 {
					remove(cx, b);
				}
			});
		}
		each_building(cx, &mut |cx, b| {
			if has(cx.gs, b)
				&& scenario::building(cx.gs, b).characteristics & 0xff & SMALL_WONDER
					== SMALL_WONDER
			{
				remove(cx, b);
			}
		});

		// The players' cities by landmass that it was [guess: their targets].
		let gs = &mut *cx.gs;
		let id = gs.cities[city].id;
		for k in 1..Leader::COUNT as usize {
			if gs.game.active_players & bit(gs.players[k].id) == 0 {
				continue;
			}
			let q = &mut gs.players[k];
			if let Some(at) = entry_at(&mut q.target_city_by_landmass, landmass)
				&& *at == id
			{
				*at = -1;
			}
			if let Some(at) = entry_at(&mut q.weakest_target_by_landmass, landmass)
				&& *at == id
			{
				*at = -1;
			}
		}
		// The units it was the city of wake.
		let mut i = 0;
		while i <= cx.gs.unit_list.last {
			if let Some(unit_ref) = find_unit(cx.gs, i)
				&& cx.gs.units[unit_ref].worker_city_id == cx.gs.cities[city].id
			{
				Unit::wake(cx, unit_ref);
			}
			i += 1;
		}
		City::set_production(cx, city, 0, -1, 0);

		// The counts of its buildings, cities and cities by landmass, and its
		// owner.
		let gs = &mut *cx.gs;
		for building_id in 0..gs.scenario.building_count {
			if has(gs, building_id) {
				if let Some(lost) =
					entry_at(&mut gs.players[owner_index].building_counts, building_id)
					&& *lost > 0
				{
					*lost -= 1;
				}
				if let Some(n) =
					entry_at(&mut gs.players[player_index].building_counts, building_id)
				{
					*n += 1;
				}
			}
		}
		gs.players[owner_index].city_count -= 1;
		gs.players[player_index].city_count += 1;
		if let Some(n) = entry_at(&mut gs.players[owner_index].cities_on_landmass, landmass) {
			*n -= 1;
		}
		if let Some(n) = entry_at(&mut gs.players[player_index].cities_on_landmass, landmass) {
			*n += 1;
		}
		gs.cities[city].owner = p_id as u8;

		// Its tile's roads, with the railroad where the taker knows its tech.
		let city_data = &gs.cities[city];
		let (x, y) = (i32::from(city_data.x), i32::from(city_data.y));
		let map = &gs.scenario.map;
		let index = ((((map.width >> 1) as u32).wrapping_mul(y as u32))
			+ ((x as u32 & 0xffff) >> 1))
			& 0xffff;
		let tile = map.tile(gs, index as i32);
		if gs.tiles[tile].road_bonus(gs) != 0 {
			let railroad = knows_job_tech(gs, player, RAILROAD_JOB);
			Tile::set_flags(
				cx,
				tile,
				0,
				if railroad { ROAD_AND_RAILROAD } else { ROAD },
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
			let Some(unit_ref) = find_unit(cx.gs, at) else {
				continue;
			};
			let (unit, city_data) = (&cx.gs.units[unit_ref], &cx.gs.cities[city]);
			if unit.x != i32::from(city_data.x)
				|| unit.y != i32::from(city_data.y)
				|| unit.owner != owner
			{
				continue;
			}
			if Unit::containing_army(cx.gs, unit_ref).is_some() {
				continue;
			}
			if involuntary {
				Unit::kill(cx, unit_ref, p_id, false, false, false, false, false, false);
				continue;
			}
			let capital = find_city(cx.gs, crate::state::player(cx.gs, owner as u32).capital);
			if let Some(capital) = capital {
				Unit::set_orders(cx, unit_ref, Unit::NO_ORDERS);
				let mut home = true;
				if scenario::unit_type(cx.gs, cx.gs.units[unit_ref].r#type).unit_class == SEA {
					let s = City::largest_adjacent_sea(cx.gs, capital);
					if s == -1 || continent_tiles(cx.gs, s) <= SMALL_SEA {
						home = false;
						let city_data = &cx.gs.cities[city];
						let (x, y) = (i32::from(city_data.x), i32::from(city_data.y));
						let mut direction = 0;
						Civ3World::sea_direction(cx.gs, x, y, owner, Some(&mut direction), None);
						if direction != 0 {
							let (dx, dy) = neighbor_offset(direction);
							let map = &cx.gs.scenario.map;
							let nx = map.wrap_x(x + dx);
							let ny = map.wrap_y(y + dy);
							if (0..map.width).contains(&nx) && (0..map.height).contains(&ny) {
								Unit::r#move(cx, unit_ref, nx, ny);
							}
						}
					}
				}
				if home {
					let k = &cx.gs.cities[capital];
					let (kx, ky) = (i32::from(k.x), i32::from(k.y));
					Unit::r#move(cx, unit_ref, kx, ky);
				}
			}
			let (unit, city_data) = (&cx.gs.units[unit_ref], &cx.gs.cities[city]);
			if unit.x == i32::from(city_data.x) && unit.y == i32::from(city_data.y) {
				Unit::kill(
					cx, unit_ref, owner, false, false, false, false, false, false,
				);
			}
		}
		if is_multiplayer(cx.gs) {
			let id = cx.gs.cities[city].id;
			cx.ui.send_city_upkeep(cx.gs, cx.es, id, 0);
		}

		// The taker's first city is its capital, with the palace.
		if cx.gs.players[player_index].city_count == 1 {
			Leader::move_capital_city(cx, player, Some(city));
			if let Some(palace) = palace(cx.gs) {
				City::add_or_remove_improvement(cx, city, palace, 1, 0);
			}
		}
		Leader::update_free_buildings(cx.gs, player);
		Leader::update_free_buildings(cx.gs, owner);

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
				GRACE_TAKEN
			} else {
				GRACE_OTHER
			},
		);
		let owner_id = crate::state::player(gs, owner as u32).id;
		if involuntary && (!player_is_human(gs, p_id) || !player_is_human(gs, owner_id)) {
			let city_data = &mut gs.cities[city];
			city_data.draft_unhappy_turns /= 2;
			city_data.rush_unhappy_turns /= 2;
		}
		let city_data = &mut gs.cities[city];
		city_data.status &= !STATUS_CLEARED;
		city_data.propaganda_unhappy = 0;
		// The original restores the saved DataIO fields and CTPG values while
		// retaining the city's vtable (player_do_capture_city at 0x00564800).
		city_data.plague = CityPlague {
			io: DataIOBase {
				vtable: city_data.plague.io.vtable,
				..saved.io
			},
			..saved
		};
		City::remove_animation(cx, city, false);

		// Its governor, a network game's person's left to the network.
		let now = i32::from(cx.gs.cities[city].owner);
		let now_id = crate::state::player(cx.gs, now as u32).id;
		if is_multiplayer(cx.gs) && player_is_human(cx.gs, now_id) {
			let screen = cx.ui.screen_player();
			if now == screen {
				let id = cx.gs.cities[city].id;
				cx.ui.send_governor_settings(cx.gs, cx.es, id, screen);
			}
		} else {
			City::set_default_governor(cx.gs, city);
		}
		// Its culture: the loser's, with the GAME section's rule, else its own
		// income anew.
		if cx.gs.scenario.game_setup.retain_culture != 0 {
			let city_data = &mut cx.gs.cities[city];
			city_data.culture[usize::from(city_data.owner)] = city_data.culture[owner_index].max(0);
		} else {
			City::recompute_culture(cx.gs, city);
		}
		City::recompute_borders(cx, city, true, false, false);
		let government = cx.gs.players[player_index].government;
		if scenario::government(cx.gs, government).force_resettlement != 0 {
			City::force_resettlement(cx, city);
		}
		City::conquer_citizens(cx, city, p_id, owner, involuntary, converted);
		City::city_yield(cx.gs, city);
		Leader::recompute_all_maintenance(cx.gs, player);
		Leader::recompute_all_maintenance(cx.gs, owner);
		City::ai_employ_citizens(cx.gs, city, false);
		City::ai_base_reset(cx, city, false);
		let city_data = &cx.gs.cities[city];
		let (rx, ry, name) = (
			i32::from(city_data.x),
			i32::from(city_data.y),
			city_data.name.view().to_vec(),
		);
		ReplaySystem::log_replay_event(cx.gs, REPLAY_TAKEN, p_id, rx, ry, Some(&name), 0);

		// A defender for a converted city, or one that changed hands between
		// AIs; the taker on the screen sees a city taken by force.
		let owner_id = crate::state::player(cx.gs, owner as u32).id;
		if converted
			|| (!involuntary && !player_is_human(cx.gs, p_id) && !player_is_human(cx.gs, owner_id))
		{
			let r#type = City::ai_best_defensive_land_unit(cx.gs, city, false, true);
			let city_data = &cx.gs.cities[city];
			let (x, y) = (i32::from(city_data.x), i32::from(city_data.y));
			Leader::spawn_unit(cx, player, r#type, x, y, -1, -1, 0, 0, -1);
		}
		if involuntary && p_id == cx.ui.screen_player() && !is_multiplayer(cx.gs) {
			City::zoom_to(cx, city, 0);
		}

		// The map around it refreshed: the original first looks for a tile
		// of the area that the screen player sees, but tests the search's
		// flag rather than its index, so the refresh always comes.
		let city_data = &cx.gs.cities[city];
		let (x, y) = (i32::from(city_data.x), i32::from(city_data.y));
		cx.ui.refresh_map(cx.gs, cx.es, x, y, level);
		cx.ui.redraw_map();

		count_loss(cx, owner, landmass, p_id);
		for k in 1..Leader::COUNT {
			let q_id = crate::state::player(cx.gs, k).id;
			if cx.gs.game.active_players & bit(q_id) != 0 {
				Leader::ai_update_strategy(cx.gs, k as i32, true);
			}
		}
		false
	}

	/// A city it takes razed: a count of the owner's toward it, half the
	/// city's citizens its slaves (RULE's captured unit of the owner's race),
	/// and the city razed.
	pub fn raze_city(cx: &mut Cx<'_>, player: i32, city: CityRef) {
		let p_id = cx.gs.players[player as usize].id;
		let owner = usize::from(cx.gs.cities[city].owner);
		cx.gs.players[owner].relations[p_id as usize][Leader::ABANDONED_CITIES as usize] += 1;
		for _ in 0..cx.gs.cities[city].population.size / 2 {
			let captured = cx.gs.scenario.rules.captured_unit;
			let city_data = &cx.gs.cities[city];
			let (x, y) = (i32::from(city_data.x), i32::from(city_data.y));
			let race = crate::state::player(cx.gs, u32::from(city_data.owner)).race;
			Leader::spawn_unit(cx, player, captured, x, y, -1, -1, 0, 0, race);
		}
		City::raze(cx, city, p_id, false);
	}

	/// Its new capital once `lost` is gone: the city of its others with the
	/// most citizens, units and citizens of its race, and cities of its
	/// among the 288 tiles around, with the palace; none without a city.
	pub fn ai_find_new_capital(cx: &mut Cx<'_>, player: i32, lost: Option<CityRef>) {
		let mut best = None;
		let mut most = 0;
		let gs = &mut *cx.gs;
		let p_id = gs.players[player as usize].id;
		for at in 0..=gs.city_list.last {
			let Some(city) = find_city(gs, at) else {
				continue;
			};
			if Some(city) == lost || i32::from(gs.cities[city].owner) != p_id {
				continue;
			}
			let race = gs.players[player as usize].race;
			let city_data = &gs.cities[city];
			let (x0, y0) = (i32::from(city_data.x), i32::from(city_data.y));
			let mut score = city_data.population.size;
			score += count_units_at(gs, x0, y0, CAPITAL_UNITS, -1, 0, -1);
			score += City::count_citizens_of_race(gs, city, race) * 2;
			for k in 1..CAPITAL_TILES {
				let (dx, dy) = neighbor_offset(k);
				let map = &gs.scenario.map;
				let mut x = x0 + dx;
				if map.wrap_flags & Civ3World::WRAPS_X != 0 {
					x = if x < 0 {
						x + map.width
					} else if x >= map.width {
						x - map.width
					} else {
						x
					};
				}
				let mut y = y0 + dy;
				if map.wrap_flags & Civ3World::WRAPS_Y != 0 {
					y = if y < 0 {
						y + map.height
					} else if y >= map.height {
						y - map.height
					} else {
						y
					};
				}
				if !(0..map.width).contains(&x) || !(0..map.height).contains(&y) {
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
			Leader::move_capital_city(cx, player, None);
			return;
		};
		Leader::move_capital_city(cx, player, Some(best));
		if let Some(palace) = palace(cx.gs) {
			City::add_or_remove_improvement(cx, best, palace, 1, 0);
		}
	}

	/// Its spaceship's parts lost to `taker`, and the message of it to
	/// either of them on the screen.
	pub fn lose_spaceship(cx: &mut Cx<'_>, player: i32, taker: i32) {
		let mut popup = Popup::new(cx, PopupKind::Shared);
		lose_spaceship(cx, &mut popup, player, taker);
		popup.release(cx);
	}
}

/// The first building that is a palace.
fn palace(gs: &GameState) -> Option<i32> {
	(0..gs.scenario.building_count).find(|&b| scenario::building(gs, b).flags & PALACE != 0)
}

/// The body of Leader::lose_spaceship, with the game's popup.
fn lose_spaceship(cx: &mut Cx<'_>, popup: &mut Popup, player: i32, taker: i32) {
	let mut lost = false;
	let gs = &mut *cx.gs;
	for k in 0..gs.scenario.rules.spaceship_part_count {
		if let Some(part) = entry_at(&mut gs.players[player as usize].spaceship_parts, k)
			&& *part > 0
		{
			*part = 0;
			lost = true;
		}
	}
	if !lost {
		return;
	}
	let screen = cx.ui.screen_player();
	if cx.gs.players[player as usize].id == screen {
		let noun = noun(cx, taker);
		text_param(cx, 0, &noun);
		popup_text(cx, popup, STR_LOSTSPACESHIP);
	} else if taker == screen {
		let adjective = adjective(cx.gs, player);
		text_param(cx, 0, &adjective);
		popup_text(cx, popup, STR_DESTROYEDSPACESHIP);
	} else {
		return;
	}
	popup.show(cx);
}

/// The body of Leader::acquire_city, with the game's popup.
fn acquire_city(
	cx: &mut Cx<'_>,
	popup: &mut Popup,
	player: i32,
	city: CityRef,
	unit: Option<UnitRef>,
	involuntary: bool,
	converted: bool,
) -> bool {
	let player_index = player as usize;
	let p_id = cx.gs.players[player_index].id;
	let city_data = &cx.gs.cities[city];
	let owner = i32::from(city_data.owner);
	let landmass = i32::from(
		cx.gs.tiles[map::tile_at(cx.gs, i32::from(city_data.x), i32::from(city_data.y))]
			.continent(),
	);
	let level = city_data.culture_level;
	let loser = owner;
	let screen = |cx: &Cx<'_>| cx.ui.screen_player();

	if p_id == 0 {
		let Some(unit) = unit else {
			return true;
		};
		let count_owners = |gs: &GameState| {
			City::count_citizens_of_race(gs, city, crate::state::player(gs, owner as u32).race)
		};
		let owner_gold = |gs: &GameState| {
			let owner_data = crate::state::player(gs, owner as u32);
			owner_data.gold_rest + owner_data.gold_key
		};
		if City::size_level(cx.gs, city) <= TOWN && City::bombard_defence(cx.gs, city) > 0 {
			// The walls go.
			let b = City::bombard_building(cx, city, None);
			if b != -1 && owner == screen(cx) {
				let title = ruler_title(cx, loser);
				text_param(cx, 0, &title);
				let name = city_name(cx.gs, city);
				text_param(cx, 1, &name);
				let tribe = tribe_name(cx.gs, unit);
				text_param(cx, 2, &tribe);
				let building = scenario::building(cx.gs, b).name.view().to_vec();
				text_param(cx, 3, &building);
				play_city_sound(cx, RAID_SOUND);
				popup_text(cx, popup, STR_BARBARIAN_DESTROY_WALLS);
				popup.show(cx);
			}
		} else if cx.gs.cities[city].shields > RAID_SHIELDS
			|| (count_owners(cx.gs) <= 1 && owner_gold(cx.gs) == 0)
		{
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
				let tribe = tribe_name(cx.gs, unit);
				text_param(cx, 1, &tribe);
				let order = cx.gs.cities[city].order;
				if order.r#type == ORDER_IMPROVEMENT {
					let name = scenario::building(cx.gs, order.id).name.view().to_vec();
					text_param(cx, 2, &name);
				} else if order.r#type == ORDER_UNIT {
					let name = scenario::unit_type(cx.gs, order.id).name.view().to_vec();
					text_param(cx, 2, &name);
				}
				popup_text(cx, popup, STR_BARBARIAN_CAPTURE_CITY_PRODUCTION);
				play_city_sound(cx, RAID_SOUND);
				popup.show(cx);
			}
		} else if count_owners(cx.gs) > 1 {
			// A citizen.
			let race = crate::state::player(cx.gs, owner as u32).race;
			City::decrease_population(cx, city, 1, race, false);
			if owner == screen(cx) {
				let name = city_name(cx.gs, city);
				text_param(cx, 0, &name);
				let tribe = tribe_name(cx.gs, unit);
				text_param(cx, 1, &tribe);
				popup_text(cx, popup, STR_BARBARIAN_CAPTURE_CITY_POPULATION);
				play_city_sound(cx, RAID_SOUND);
				popup.show(cx);
			}
		} else {
			// The gold of a city of its owner's: at least 1 of what there is.
			let gold = owner_gold(cx.gs);
			let cities = crate::state::player(cx.gs, owner as u32).city_count;
			let taken = match checked_div(gold, cities, "Leader::acquire_city") {
				0 => gold.min(1),
				taken => taken,
			};
			let total = gold - taken;
			let owner_data = &mut cx.gs.players[owner as usize];
			(owner_data.gold_key, owner_data.gold_rest) = split_treasury(total);
			if owner == screen(cx) {
				let name = city_name(cx.gs, city);
				text_param(cx, 0, &name);
				let tribe = tribe_name(cx.gs, unit);
				text_param(cx, 1, &tribe);
				int_param(cx, 0, taken);
				popup_text(cx, popup, STR_BARBARIAN_CAPTURE_CITY_GOLD);
				play_city_sound(cx, RAID_SOUND);
				popup.show(cx);
			}
		}
		Unit::kill(cx, unit, 0, false, false, false, false, false, false);
		return true;
	}

	if is_multiplayer(cx.gs) {
		let id = cx.gs.cities[city].id;
		if let Some(listed) = crate::trash_array::object(&cx.gs.city_list, id) {
			let listed_id = cx.gs.cities[listed].id;
			if let Some(flag) = cx.gs.mp_peer.city_flags.get_mut(listed_id as u32 as usize) {
				*flag = 1;
			}
		}
		cx.ui.forget_city(cx.gs, cx.es, id);
	}

	if converted {
		// The city's people go over to the taker: a person is asked, unless
		// in a network game, where the answer is a pending message; the AI
		// asks its ai_convert_city.
		let wonders = wonders_param(cx, city);
		if p_id == screen(cx) {
			if is_multiplayer(cx.gs) {
				let id = cx.gs.cities[city].id;
				let mp = &mut cx.gs.mp_peer;
				mp.deferred_popup = if wonders {
					PENDING_WONDER
				} else {
					PENDING_PLAIN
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
				STR_WE_CONVERT_CITY_WITH_WONDER
			} else {
				STR_WE_CONVERT_CITY
			};
			popup_text(cx, popup, key);
			if popup.show(cx) == 1 {
				*relation(cx.gs, loser, p_id, Leader::CITY_CONVERSIONS_REFUSED) += 1;
				return false;
			}
			return Leader::do_post_acquire_city(cx, player, city, involuntary, converted);
		}
		if !player_is_human(cx.gs, p_id) && !Leader::ai_convert_city(cx.gs, player, city) {
			if owner == screen(cx) {
				let title = ruler_title(cx, loser);
				text_param(cx, 0, &title);
				let name = city_name(cx.gs, city);
				text_param(cx, 1, &name);
				let adjective = adjective(cx.gs, player);
				text_param(cx, 2, &adjective);
				let noun = noun(cx, player);
				text_param(cx, 3, &noun);
				popup_text(cx, popup, STR_THEY_REFUSED_TO_CONVERT_CITY);
				popup.show(cx);
			}
			*relation(cx.gs, loser, p_id, Leader::CITY_CONVERSIONS_REFUSED) += 1;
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
				STR_THEY_CONVERT_CITY_WITH_WONDER
			} else {
				STR_THEY_CONVERT_CITY
			};
			popup_text(cx, popup, key);
			popup.show(cx);
		}
		return Leader::do_post_acquire_city(cx, player, city, involuntary, converted);
	}
	if !involuntary {
		return Leader::do_post_acquire_city(cx, player, city, involuntary, converted);
	}

	// Taken by force: the loser's counts of it, the score, and the gold.
	let gs = &mut *cx.gs;
	if p_id != 0 && crate::state::player(gs, owner as u32).id != 0 && owner != p_id {
		*relation(gs, loser, p_id, Leader::AGGRESSION) += TAKEN_WEIGHT;
		let was = *relation(gs, loser, p_id, Leader::AGGRESSION_NOW);
		gs.players[loser as usize].set_relation(
			p_id as u32,
			Leader::AGGRESSION_NOW,
			was + TAKEN_WEIGHT,
		);
	}
	if gs.game.flags & SCORE_GAMES != 0 {
		let points = gs.game.victory_conditions[CITY_POINTS] * gs.cities[city].population.size;
		gs.players[player_index].victory_points[0] += points;
		gs.players[player_index].victory_points_by_source[3] += points;
	}
	// Collateral Damage doubles the captor's share without charging the
	// loser twice. Taking the last city always transfers the whole treasury.
	let (taken, bonus) = if crate::state::player(gs, owner as u32).city_count == 1 {
		(gs.players[loser as usize].treasury(), 0)
	} else {
		let cities = crate::state::player(gs, owner as u32).city_count;
		let mut taken = checked_div(
			gs.players[loser as usize].treasury(),
			cities,
			"Leader::acquire_city",
		);
		let at = City::size_level(gs, city);
		if at == TOWN {
			taken /= 2;
		} else if at == CITY_LEVEL {
			taken = (taken * 3) / 4;
		}
		let plunders = unit.is_some_and(|u| {
			scenario::unit_type(gs, gs.units[u].r#type).actions
				[UnitPrototype::SPECIAL_ACTIONS as usize]
				& UnitPrototype::COLLATERAL_DAMAGE_ACTION
				!= 0
		});
		(taken, if plunders { taken } else { 0 })
	};
	let pl = &mut gs.players[player_index];
	let total = pl.gold_rest + bonus + taken + pl.gold_key;
	pl.set_treasury(total);
	let total = gs.players[loser as usize].treasury() - taken;
	gs.players[loser as usize].set_treasury(total);

	// A city of none of the taker's citizens and none of its culture: a lone
	// citizen of the loser's in a city of the first cultural level is
	// destroyed with it, else the city loses a citizen.
	let race = gs.players[player_index].race;
	if City::count_citizens_of_race(gs, city, race) == 0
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
					popup_text(cx, popup, STR_WE_DESTROY_CITY_GOLD);
					popup.show(cx);
				} else if owner == screen(cx) {
					let title = ruler_title(cx, loser);
					text_param(cx, 0, &title);
					let name = city_name(cx.gs, city);
					text_param(cx, 1, &name);
					let noun = noun(cx, player);
					text_param(cx, 2, &noun);
					int_param(cx, 0, taken);
					popup_text(cx, popup, STR_THEY_DESTROY_CITY_GOLD);
					popup.show(cx);
				}
				City::raze(cx, city, p_id, false);
				count_loss(cx, loser, landmass, p_id);
				return false;
			}
		} else {
			if p_id != 0 && crate::state::player(gs, owner as u32).id != 0 && owner != p_id {
				*relation(gs, loser, p_id, Leader::AGGRESSION) += 1;
				*relation(gs, loser, p_id, Leader::AGGRESSION_NOW) += 1;
			}
			City::decrease_population(cx, city, 1, -1, false);
		}
	}

	// Kept or razed: a person on the screen chooses, the AI by its
	// ai_raze_city.
	let wonders = wonders_param(cx, city);
	if p_id == screen(cx) && !is_multiplayer(cx.gs) {
		let title = ruler_title(cx, player);
		text_param(cx, 0, &title);
		let name = city_name(cx.gs, city);
		text_param(cx, 1, &name);
		int_param(cx, 0, bonus + taken);
		let key = if wonders {
			STR_SEIZE_CITY_WITH_WONDER
		} else {
			STR_WE_CAPTURE_CITY_GOLD
		};
		popup_text(cx, popup, key);
		if popup.show(cx) != 1 {
			return Leader::do_post_acquire_city(cx, player, city, involuntary, converted);
		}
		Leader::raze_city(cx, player, city);
		count_loss(cx, loser, landmass, p_id);
		return false;
	}
	if !player_is_human(cx.gs, p_id) && Leader::ai_raze_city(cx.gs, player, city) {
		if owner == screen(cx) {
			let title = ruler_title(cx, loser);
			text_param(cx, 0, &title);
			let name = city_name(cx.gs, city);
			text_param(cx, 1, &name);
			let noun = noun(cx, player);
			text_param(cx, 2, &noun);
			int_param(cx, 0, taken);
			let key = if wonders {
				STR_CITY_RAZED_WITH_WONDER
			} else {
				STR_THEY_RAZE_CITY_GOLD
			};
			popup_text(cx, popup, key);
			popup.show(cx);
		}
		Leader::raze_city(cx, player, city);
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
			STR_CITY_LOST_WITH_WONDER
		} else {
			STR_THEY_CAPTURE_CITY_GOLD
		};
		popup_text(cx, popup, key);
		popup.show(cx);
	}
	Leader::do_post_acquire_city(cx, player, city, involuntary, converted)
}
