//! The AI player's choices that its vtable holds: whether it takes a city
//! whose people go over to it and whether it razes one it captures, whether
//! a deal between two AIs ends, its rates, its espionage, the unit it would
//! disband first, its landmasses' threats and target cities, and its units'
//! standing orders.

use civ3_base::x86::{bit, checked_div};

use crate::biq::unit_type::UnitPrototype;
use crate::city::city_queries::building_defence_bonus_on;
use crate::city::{City, CityRef};
use crate::espionage::mission;
use crate::game::clamp_int;
use crate::map::map::{city_at, neighbor_offset};
use crate::map::map_queries::{military_owner_at, nearest_city, river_defence_bonus};
use crate::map::occupancy::{count_units_at, count_units_in_stack, units_on};
use crate::net::civ3_peer::Civ3Peer;
use crate::net::multiplayer::is_multiplayer;
use crate::player::{Espionage, Leader, OfferNodeRef};
use crate::state::game::player_in_game;
use crate::state::{Cx, GameState, find_city, find_unit, player, player_mut, scenario};
use crate::unit::{Unit, UnitRef};

// The deal items that ai_cancel_deal_with_ai weighs (as ai_diplomacy.rs): a treaty of
// a pact, an alliance, an embargo, and the two kinds of resources.
const ITEM_TREATY: i32 = 0;
const ITEM_ALLIANCE: i32 = 1;
const ITEM_EMBARGO: i32 = 2;
const ITEM_STRATEGIC: i32 = 5;
const ITEM_LUXURY: i32 = 6;
const TREATY_PACT: i32 = 1;
// The BLDG characteristic of a wonder.
const BUILDING_WONDER: u32 = 4;
// The game's flags under which the AI's targets weigh the units of
// filters 0x12 and 0x13 and the tiles of a victory location.
const REGICIDE: u32 = 0x800;
const MASS_REGICIDE: u32 = 0x1000;
const VICTORY_POINT_GAMES: u32 = 0x22000;
const FLAG_GAMES: u32 = 0x24000;
// The last two flags distinguish a preferred target from the fallback.
const LANDMASS_THREATENED: i32 = 1;
const LANDMASS_TARGET: i32 = 2;
const LANDMASS_WEAKEST: i32 = 4;
// The tiles of a city's area, its own among them.
const CITY_AREA: i32 = 21;
// The bound of each of the two draws that weigh a city's foreign citizens.
const FOREIGN_DRAW: u32 = 15;
// Maximum passes through the second run of standing orders.
const ORDER_PASSES: i32 = 15;

/// An entry of one of a player's arrays by landmass (landmass_flags to
/// cities_on_landmass), or `none` where the landmass is past the array or
/// the player has none. The original indexes them unchecked; past the array
/// it reads the heap after it.
pub(crate) fn landmass_entry(array: Option<&[i32]>, land: i32, none: i32) -> i32 {
	array
		.and_then(|entries| entries.get(land as u32 as usize))
		.copied()
		.unwrap_or(none)
}

/// The same entry to write, none where the original writes past the array.
pub(crate) fn landmass_entry_mut(array: Option<&mut [i32]>, land: i32) -> Option<&mut i32> {
	array.and_then(|entries| entries.get_mut(land as u32 as usize))
}

/// A wonder of the city as `player` sees it: one that works for it (of its
/// government or none, and not made obsolete by a tech it has), one that no
/// longer does that it built, or one that another built.
#[derive(Clone, Copy, PartialEq, Eq)]
enum Wonder {
	Absent,
	Working,
	Ours,
	Theirs,
}

fn wonder_of(gs: &GameState, player_slot: i32, city: CityRef, building_id: i32) -> Wonder {
	let building = scenario::building(gs, building_id);
	if building.characteristics & BUILDING_WONDER != BUILDING_WONDER {
		return Wonder::Absent;
	}
	if !City::has_improvement(gs, city, building_id, false) {
		return Wonder::Absent;
	}
	let owner = player(gs, player_slot as u32);
	if (building.required_government == -1 || building.required_government == owner.government)
		&& (building.obsolete_by == -1 || !Leader::has_tech(gs, player_slot, building.obsolete_by))
	{
		return Wonder::Working;
	}
	// A city without its buildings' entries (one the heap could not give)
	// holds no builder.
	let civ = gs.cities[city]
		.buildings
		.entries
		.as_deref()
		.and_then(|entries| entries.get(building_id as u32 as usize))
		.map_or(-1, |entry| entry.civ);
	if civ == owner.id {
		Wonder::Ours
	} else {
		Wonder::Theirs
	}
}

fn counts(w: Wonder) -> bool {
	w == Wonder::Working || w == Wonder::Ours
}

/// A city's defence as the AI sees it: the strength of the land units in it
/// that `player` sees, not in armies, by the defence bonuses of its river and its
/// buildings, in percent.
fn defence_of(gs: &GameState, player_slot: i32, city: CityRef) -> i32 {
	let x = i32::from(gs.cities[city].x);
	let y = i32::from(gs.cities[city].y);
	let id = player(gs, player_slot as u32).id;
	let map = &gs.scenario.map;
	let on_map = map.in_bounds(x, y);
	let tile = &gs.tiles[map.tile_at(gs, x, y)];
	let mut strength: i32 = 0;
	if on_map {
		for u in units_on(gs, tile) {
			if scenario::unit_type(gs, gs.units[u].r#type).unit_class == UnitPrototype::LAND
				&& Unit::containing_army(gs, u).is_none()
				&& Unit::is_visible_to(gs, u, id, 1)
			{
				strength = strength.wrapping_add(Unit::defender_strength(gs, u));
			}
		}
	}
	let mut bonus = river_defence_bonus(gs, -1, -1, x, y);
	if tile.has_river() {
		bonus += gs.scenario.rules.river_defence_bonus / 2;
	}
	let buildings = building_defence_bonus_on(gs, tile, i32::from(gs.cities[city].owner), on_map);
	((buildings + bonus + 100) as u32).wrapping_mul(strength as u32) as i32 / 100
}

/// The reserve of gold above which it spends: `city_count << shift`, and
/// 1000 over its wonders of small flag 8.
fn gold_above(gs: &GameState, player_slot: i32, shift: u32) -> bool {
	let mut reserve = ((player(gs, player_slot as u32).city_count as u32) << shift) as i32;
	let wonders = Leader::count_wonders_with_small_flag(gs, player_slot, 8, None);
	if wonders > 0 {
		reserve += 1000 / wonders;
	}
	let q = player(gs, player_slot as u32);
	q.gold_key + q.gold_rest > reserve
}

/// The rates ai_rate_upkeep moves a tenth at a time.
#[derive(Clone, Copy)]
enum Rate {
	Luxury,
	Science,
	Tax,
}

fn rate(gs: &mut GameState, player: i32, r: Rate) -> &mut i32 {
	let leader = player_mut(gs, player as u32);
	match r {
		Rate::Luxury => &mut leader.luxury_rate,
		Rate::Science => &mut leader.science_rate,
		Rate::Tax => &mut leader.tax_rate,
	}
}

/// An espionage record's kind (its slot 0, the diplomat's; else the spy's).
fn espionage_kind(gs: &GameState, player_slot: i32, slot: i32) -> i32 {
	let q = player(gs, player_slot as u32);
	let e: &Espionage = if slot == 0 {
		&q.diplomat_espionage
	} else {
		&q.spy_espionage
	};
	e.kind
}

/// The node after one of a list's, none for none.
fn next_of(
	gs: &GameState,
	owner: i32,
	other: i32,
	node: Option<OfferNodeRef>,
) -> Option<OfferNodeRef> {
	let list = &player(gs, owner as u32).active_deals[other as usize];
	node.and_then(|n| list.nodes.get(n)).and_then(|n| n.next)
}

fn item_of(gs: &GameState, owner: i32, other: i32, node: OfferNodeRef) -> Option<[i32; 3]> {
	player(gs, owner as u32).active_deals[other as usize]
		.nodes
		.get(node)
		.map(|n| n.item)
}

impl Leader {
	/// Its slot 0x14: whether it takes a city whose people would go over to
	/// it. It does from an enemy, with a wonder that works for it or that it
	/// built, with people of its race, or while it has fewer than twice the
	/// cities it is best off with.
	pub fn ai_convert_city(gs: &mut GameState, player: i32, city: CityRef) -> bool {
		let owner = gs.cities[city].owner;
		if crate::state::player(gs, player as u32).at_war[usize::from(owner)] != 0 {
			return true;
		}
		for building_id in 0..gs.scenario.building_count {
			if counts(wonder_of(gs, player, city, building_id)) {
				return true;
			}
		}
		let race = crate::state::player(gs, player as u32).race;
		if City::count_citizens_of_race(gs, city, race) > 0 {
			return true;
		}
		let best = Leader::optimal_city_count(gs, player);
		crate::state::player(gs, player as u32).city_count < best + best
	}

	/// Its slot 0x2c: its rates set a tenth at a time, each step recomputing
	/// its economy, toward science while it has a tech to research (none: a
	/// tenth of science, toward luxury instead). Science first rises to two
	/// tenths at more than one war, three at one and four at none, from
	/// luxury before taxes. Without expenses, taxes go to the boosted rate;
	/// with a treasury above 32 a city (and 1000 over its wonders of small
	/// flag 8) and income to spare, a tenth of taxes goes to it, for science
	/// only where its research takes more than the RULE's least turns; while
	/// it loses money, the boosted rate (science only above the floor of its
	/// wars) goes back to taxes. With science boosted, luxury then moves a
	/// tenth toward its government's war weariness's toll (a step per war of
	/// weariness above 30, 60 and 120, more under one of high weariness, at
	/// most four), to science or else taxes, or from taxes where it has money
	/// to spare, else from science above the toll and the floor of its wars.
	pub fn ai_rate_upkeep(gs: &mut GameState, player: i32) {
		let government = crate::state::player(gs, player as u32).government;
		let cap = scenario::government(gs, government).rate_cap;
		let recompute = |gs: &mut GameState| Leader::all_base_compute(gs, player);
		let income = |gs: &mut GameState| Leader::net_gold_per_turn(gs, player);
		// The least science of its wars.
		let war_floor = |gs: &mut GameState| {
			let wars = Leader::num_civs_at_war_with(gs, player, true);
			if wars > 1 {
				2
			} else if wars == 1 {
				3
			} else {
				4
			}
		};
		// Gold above the reserve it keeps: 32 a city, and 1000 over its
		// wonders.
		let rich = |gs: &GameState| gold_above(gs, player, 5);
		// A tenth from one rate to another.
		let shift = |gs: &mut GameState, to: Rate, from: Rate| {
			*rate(gs, player, to) += 1;
			recompute(gs);
			*rate(gs, player, from) -= 1;
			recompute(gs);
		};
		let rates = |gs: &GameState| {
			let q = crate::state::player(gs, player as u32);
			(q.luxury_rate, q.science_rate, q.tax_rate)
		};

		let science = crate::state::player(gs, player as u32).research != gs.scenario.tech_count;
		let boosted = if science { Rate::Science } else { Rate::Luxury };
		if !science {
			crate::state::player_mut(gs, player as u32).science_rate = 1;
			recompute(gs);
		} else {
			while rates(gs).1 < war_floor(gs) && rates(gs).1 < cap {
				if rates(gs).0 > 0 {
					shift(gs, Rate::Science, Rate::Luxury);
				} else if rates(gs).2 > 0 {
					shift(gs, Rate::Science, Rate::Tax);
				}
			}
		}

		if Leader::treasury_expenses_per_turn(gs, player) == 0 {
			while rates(gs).2 > 0 && *rate(gs, player, boosted) < cap {
				shift(gs, boosted, Rate::Tax);
			}
		} else if rich(gs) && {
			let gained = income(gs);
			let q = crate::state::player(gs, player as u32);
			gained + q.gold_rest + q.gold_key > 0
		} {
			if income(gs) > 0
				&& rates(gs).2 > 0
				&& *rate(gs, player, boosted) < cap
				&& (!science || {
					let research = crate::state::player(gs, player as u32).research;
					Leader::tech_turns_left(gs, player, research, false)
						> gs.scenario.rules.min_research_turns
				}) {
				shift(gs, boosted, Rate::Tax);
			}
		} else if income(gs) < 0 {
			loop {
				let floor = if science { war_floor(gs) } else { 0 };
				if *rate(gs, player, boosted) <= floor || rates(gs).2 >= cap {
					break;
				}
				shift(gs, Rate::Tax, boosted);
				if income(gs) >= 0 {
					break;
				}
			}
		}
		if !science {
			return;
		}

		let mut toll = 0;
		let kind = scenario::government(gs, government).war_weariness;
		if kind != 0 {
			let high = i32::from(kind == 2);
			for other in 1..Leader::COUNT as i32 {
				let at_war = crate::state::player(gs, player as u32).at_war[other as usize] != 0;
				if !player_in_game(gs, crate::state::player(gs, other as u32).id) || !at_war {
					continue;
				}
				let w =
					crate::state::player(gs, player as u32).war_weariness_by_player[other as usize];
				if w > 120 {
					toll += 2 + high;
				} else if w > 60 {
					toll += 1 + high;
				} else if w > 30 {
					toll += high;
				}
			}
			if toll > 4 {
				toll = 4;
			}
		}
		let luxury = rates(gs).0;
		if luxury > toll {
			if rates(gs).1 < cap {
				shift(gs, Rate::Science, Rate::Luxury);
			} else if rates(gs).2 < cap {
				shift(gs, Rate::Tax, Rate::Luxury);
			}
			return;
		}
		if luxury == toll || luxury >= cap {
			return;
		}
		if rich(gs) && income(gs) > 0 {
			if rates(gs).2 > 0 {
				shift(gs, Rate::Luxury, Rate::Tax);
			}
			return;
		}
		let sci = rates(gs).1;
		if sci > toll && sci > war_floor(gs) {
			shift(gs, Rate::Luxury, Rate::Science);
		}
	}

	/// Its slot 0x38: whether a deal between two AIs whose turn has passed
	/// ends, by the items of `theirs`, the other's side (its header's count of
	/// items, then the items), and of `mine`. A pact ends where the other is
	/// at war with a third player in the game that it is not at war with, or
	/// where it is at war with none; an alliance always; an embargo once it
	/// is no longer at war with its target; a resource it receives once it
	/// uses it [guess: has its own]. And a resource it gives once it no
	/// longer imports it [guess: has it]. `theirs` is a node of other's list
	/// toward it, `mine` of its list toward other.
	///
	/// A header whose count runs past its list's items (a corrupt save's)
	/// ends its walk at the list's end, where the original reads through
	/// the null after the last.
	pub fn ai_cancel_deal_with_ai(
		gs: &mut GameState,
		player: i32,
		theirs: OfferNodeRef,
		mine: OfferNodeRef,
		other: i32,
	) -> u8 {
		let Some(header) = item_of(gs, other, player, theirs) else {
			return 0;
		};
		let count = header[1];
		let mut node = next_of(gs, other, player, Some(theirs));
		for _ in 0..count {
			let Some(n) = node.and_then(|n| item_of(gs, other, player, n)) else {
				break;
			};
			let arg = n[1];
			match n[0] {
				ITEM_TREATY => {
					if arg == TREATY_PACT {
						for other_player in 1..Leader::COUNT as i32 {
							if player_in_game(gs, crate::state::player(gs, other_player as u32).id)
								&& other_player != crate::state::player(gs, player as u32).id
								&& other_player != other
								&& crate::state::player(gs, other as u32).at_war
									[other_player as usize]
									!= 0
								&& crate::state::player(gs, player as u32).at_war
									[other_player as usize]
									== 0
							{
								return 1;
							}
						}
						if Leader::num_civs_at_war_with(gs, player, true) == 0 {
							return 1;
						}
					}
				}
				ITEM_ALLIANCE => return 1,
				ITEM_EMBARGO => {
					// A target past the 32 (a corrupt save's) is at war with
					// no one.
					let at_war = crate::state::player(gs, player as u32)
						.at_war
						.get(arg as u32 as usize)
						.is_some_and(|&w| w != 0);
					if !at_war {
						return 1;
					}
				}
				ITEM_STRATEGIC | ITEM_LUXURY
					if player_mut(gs, player as u32).has_local_resource(arg) =>
				{
					return 1;
				}
				_ => {}
			}
			node = next_of(gs, other, player, node);
		}
		let Some(header) = item_of(gs, player, other, mine) else {
			return 0;
		};
		let given = header[1];
		let mut node = next_of(gs, player, other, Some(mine));
		for _ in 0..given {
			let Some(n) = node.and_then(|n| item_of(gs, player, other, n)) else {
				break;
			};
			if (n[0] == ITEM_STRATEGIC || n[0] == ITEM_LUXURY)
				&& !Leader::has_resource(gs, player, n[1])
			{
				return 1;
			}
			node = next_of(gs, player, other, node);
		}
		0
	}

	/// Its slot 0x30: its espionage toward each player in the game it has
	/// contact with. At peace and with a diplomat that can act and gold above
	/// 16 a city (and 1000 over its wonders of small flag 8), it sets up an
	/// embassy where it has none, the other has a capital and its diplomats
	/// may (with a person, one draw in 64), and with a person's where it has
	/// one, a mission (ai_pick_espionage_mission) with gold above 64 a city. Toward a
	/// person, with a spy that can act and gold above 32 a city, it plants a
	/// spy where it has none, a failed attempt no longer blocks it, the other has a
	/// capital and its spies may, on one draw in 16 (4 at war), and where it
	/// has one, a mission with gold above 64 a city.
	pub fn ai_espionage_upkeep(cx: &mut Cx<'_>, player: i32) {
		let above = |gs: &GameState, shift: u32| gold_above(gs, player, shift);
		let may = |gs: &GameState, m: i32, slot: i32| {
			scenario::record(gs.scenario.espionage.as_deref(), m).performed_by
				& espionage_kind(gs, player, slot)
				!= 0
		};
		let draw = |gs: &mut GameState, n: u32| gs.game.random.draw(n) & 0xFFFF;
		let human = |gs: &GameState, other: i32| {
			gs.game.human_players & bit(crate::state::player(gs, other as u32).id) != 0
		};
		let can_act = |gs: &GameState, slot: i32| Espionage::is_available(gs, player, slot) != 0;
		let (diplomat, spy) = (0, 1);
		for other in 1..Leader::COUNT as i32 {
			let qu = other as usize;
			if !player_in_game(cx.gs, crate::state::player(cx.gs, other as u32).id)
				|| crate::state::player(cx.gs, player as u32).contact[qu] & Leader::HAS_CONTACT == 0
			{
				continue;
			}
			if crate::state::player(cx.gs, player as u32).at_war[qu] == 0
				&& can_act(cx.gs, diplomat)
				&& above(cx.gs, 4)
			{
				if crate::state::player(cx.gs, player as u32).embassy[qu] == 0
					&& crate::state::player(cx.gs, other as u32).capital != -1
					&& may(cx.gs, mission::ESTABLISH_EMBASSY, diplomat)
					&& (!human(cx.gs, other) || draw(cx.gs, 0x40) == 0)
				{
					Espionage::start_mission(
						cx,
						player,
						diplomat,
						mission::ESTABLISH_EMBASSY,
						other,
						None,
					);
				}
				let me = crate::state::player(cx.gs, player as u32);
				if human(cx.gs, other)
					&& me.embassy[qu] != 0
					&& me.at_war[qu] == 0
					&& above(cx.gs, 6)
				{
					Leader::ai_pick_espionage_mission(cx, player, diplomat, other);
				}
			}
			if !human(cx.gs, other) || !can_act(cx.gs, spy) || !above(cx.gs, 5) {
				continue;
			}
			if crate::state::player(cx.gs, player as u32).spy[qu] == 0 {
				let at_war = crate::state::player(cx.gs, player as u32).at_war[qu] != 0;
				if crate::state::player(cx.gs, player as u32).spy_planting_failed[qu] == 0
					&& crate::state::player(cx.gs, other as u32).capital != -1
					&& may(cx.gs, mission::PLANT_SPY, spy)
					&& draw(cx.gs, if at_war { 4 } else { 16 }) == 0
				{
					Espionage::start_mission(cx, player, spy, mission::PLANT_SPY, other, None);
				}
				if crate::state::player(cx.gs, player as u32).spy[qu] == 0 {
					continue;
				}
			}
			if above(cx.gs, 6) {
				Leader::ai_pick_espionage_mission(cx, player, spy, other);
			}
		}
	}

	/// Its slot 0x18: whether it razes a city it captures. Never its owner's
	/// last city or the last of the two players' on its landmass, one whose
	/// area has a tradable resource that its capital lacks, one with a wonder
	/// that works for it or that it built, or one of whose people at least
	/// half are of its race. It razes one with a wonder that no longer works
	/// that another built, and one whose culture is more the owner's and half
	/// of whose people are of the owner's race where the owner has more than
	/// twice its culture or the owner's people outnumber its own by two
	/// draws. Any other it razes once it has twice the cities it is best off
	/// with.
	pub fn ai_raze_city(gs: &mut GameState, player: i32, city: CityRef) -> bool {
		let (x0, y0) = (i32::from(gs.cities[city].x), i32::from(gs.cities[city].y));
		let owner = i32::from(gs.cities[city].owner);
		let land = i32::from(gs.tiles[gs.scenario.map.tile_at(gs, x0, y0)].continent());
		if crate::state::player(gs, owner as u32).city_count == 1 {
			return false;
		}
		let owner_on_land = landmass_entry(
			crate::state::player(gs, owner as u32)
				.cities_on_landmass
				.as_deref(),
			land,
			0,
		);
		let ours_on_land = landmass_entry(
			crate::state::player(gs, player as u32)
				.cities_on_landmass
				.as_deref(),
			land,
			0,
		);
		if owner_on_land + ours_on_land == 1 {
			return false;
		}

		let capital = gs
			.city_list
			.object(crate::state::player(gs, player as u32).capital);
		if let Some(capital) = capital {
			for n in 0..CITY_AREA {
				let (dx, dy) = neighbor_offset(n);
				let map = &gs.scenario.map;
				let x = map.wrap_x(x0 + dx);
				let y = map.wrap_y(y0 + dy);
				if x < 0 || x >= map.width || y < 0 || y >= map.height {
					continue;
				}
				let good = gs.tiles[map.tile_at(gs, x, y)].resource();
				if good == -1 {
					continue;
				}
				if !scenario::resource(gs, good).is_tradable() {
					continue;
				}
				if !City::has_resource(gs, capital, good) {
					return false;
				}
			}
		}

		let wonders = |gs: &GameState, stop: &dyn Fn(Wonder) -> bool| {
			(0..gs.scenario.building_count).any(|b| stop(wonder_of(gs, player, city, b)))
		};
		if wonders(gs, &counts) {
			return false;
		}
		let race = crate::state::player(gs, player as u32).race;
		let size = gs.cities[city].population.size;
		if City::count_citizens_of_race(gs, city, race) >= (size + 1) / 2 {
			return false;
		}
		if wonders(gs, &|w| w == Wonder::Theirs) {
			return true;
		}

		let id = crate::state::player(gs, player as u32).id;
		if gs.cities[city].culture[owner as usize] > gs.cities[city].culture[id as usize] {
			let owner_race = crate::state::player(gs, owner as u32).race;
			if City::count_citizens_of_race(gs, city, owner_race) >= (size + 1) / 2 {
				let culture = crate::state::player(gs, player as u32).culture.total;
				if crate::state::player(gs, owner as u32).culture.total > culture + culture {
					return true;
				}
				let a = gs.game.random.draw(FOREIGN_DRAW) & 0xFFFF;
				let b = gs.game.random.draw(FOREIGN_DRAW) & 0xFFFF;
				let ours = City::count_citizens_of_race(gs, city, race);
				let theirs = City::count_citizens_of_race(gs, city, owner_race);
				if (theirs as u32).wrapping_sub(ours as u32) as i32 >= a + b {
					return true;
				}
			}
		}
		let best = Leader::optimal_city_count(gs, player);
		crate::state::player(gs, player as u32).city_count >= best + best
	}

	/// Its slot 0x44: its landmasses' bits (landmass_flags). Each with its
	/// cities is threatened where an enemy at war with it holds a tile of its
	/// territory there (map_military_owner_at). With `targets`, its targets
	/// are chosen anew: where it has cities or units of offence there, the
	/// city it would attack (ai_calculate_offensive_target, bit 2), else its foes' weakest
	/// city (ai_least_defended_city, bit 4), in target_city_by_landmass; and its foes'
	/// weakest city again in weakest_target_by_landmass.
	pub fn ai_update_strategy(gs: &mut GameState, player: i32, targets: bool) {
		let me = &gs.players[player as usize];
		let id = me.id;
		let mut lands: Vec<_> = (0..gs.scenario.map.continent_count())
			.map(|land| {
				let cities = landmass_entry(me.cities_on_landmass.as_deref(), land, 0);
				LandStrategy {
					offensive: cities != 0,
					check_threats: cities > 0,
					..Default::default()
				}
			})
			.collect();
		let mut unchecked = lands.iter().filter(|l| l.check_threats).count();
		for i in 0..i32::from(gs.scenario.map.tile_count) {
			if unchecked == 0 {
				break;
			}
			let map = &gs.scenario.map;
			let tile = &gs.tiles[map.tile_unchecked(i)];
			if i32::from(tile.territory()) != id || !tile.has_units() {
				continue;
			}
			let Some(land) = lands.get_mut(tile.continent() as usize) else {
				continue;
			};
			if !land.check_threats {
				continue;
			}
			let at = map.tile_coords(i, "Leader::ai_update_strategy");
			let holder = military_owner_at(gs, at.x, at.y, id, true);
			if holder != -1
				&& holder != id
				&& gs.players[player as usize].at_war[holder as usize] != 0
			{
				land.threatened = true;
				land.check_threats = false;
				unchecked -= 1;
			}
		}

		if targets {
			// A capture can refresh every player's strategy. Group units
			// once per player and visit enemy cities in slot order, keeping
			// the first city on a tie for either target.
			for (land, u) in own_units(gs, player) {
				if let Some(plan) = lands.get_mut(land as usize) {
					plan.add_unit(gs, u);
				}
			}
			for (land, city) in enemy_cities(gs, player) {
				if let Some(plan) = lands.get_mut(land as usize) {
					plan.consider(gs, player, city);
				}
			}
		}
		let me = &mut gs.players[player as usize];
		for (land, plan) in lands.iter().enumerate() {
			let land = land as i32;
			let mut bits =
				landmass_entry(me.landmass_flags.as_deref(), land, 0) & !LANDMASS_THREATENED;
			if plan.threatened {
				bits |= LANDMASS_THREATENED;
			}
			if targets {
				bits &= !(LANDMASS_TARGET | LANDMASS_WEAKEST);
				let (target, flag) = if plan.offensive {
					(plan.target, LANDMASS_TARGET)
				} else {
					(plan.weakest, LANDMASS_WEAKEST)
				};
				if target != -1 {
					bits |= flag;
				}
				if let Some(entry) =
					landmass_entry_mut(me.target_city_by_landmass.as_deref_mut(), land)
				{
					*entry = target;
				}
				if let Some(entry) =
					landmass_entry_mut(me.weakest_target_by_landmass.as_deref_mut(), land)
				{
					*entry = plan.weakest;
				}
			}
			if let Some(entry) = landmass_entry_mut(me.landmass_flags.as_deref_mut(), land) {
				*entry = bits;
			}
		}
	}

	/// Its slot 0x34: the unit it would disband first, the one of the highest
	/// score of its units of its own race (not in an army, carrying none,
	/// escorting only in a city, of neither ability 0x1d nor 0xd); none
	/// without one. A unit's worth (10000; 625 for offence, 312 on a landmass
	/// of bit 0 of landmass_flags) falls for a defender that its city needs (its
	/// capital's, the city's best defender while it has no more of them than
	/// it wants, and by the defenders on its tile, the fewer the more, and
	/// with an enemy near), a landmass of that bit, and its type's strategies
	/// (some by its counts of units of strategies 10, 12 and 13); it rises
	/// with a fighter's experience. The score is the worth over the type's
	/// population cost plus one (a sixteenth for a named unit), the distance
	/// to its nearest city (a quarter for a fighter at sea or on a landmass of
	/// bit 1), one, and 500 over its cost but for the battle-created type;
	/// doubled on a landmass without its cities, but for a type of strategy 13
	/// or a unit at sea.
	pub fn ai_pick_unit_to_disband(gs: &mut GameState, player: i32) -> Option<UnitRef> {
		let mut best = 0;
		let mut chosen = None;
		let mut id = 0;
		while id <= gs.unit_list.last {
			let at = id;
			id += 1;
			let Some(unit) = find_unit(gs, at) else {
				continue;
			};
			let pid = crate::state::player(gs, player as u32).id;
			if gs.units[unit].owner != pid {
				continue;
			}
			if Unit::containing_army(gs, unit).is_some() || Unit::has_cargo(gs, unit) {
				continue;
			}
			if gs.units[unit].race != crate::state::player(gs, player as u32).race {
				continue;
			}
			let (ux, uy) = (gs.units[unit].x, gs.units[unit].y);
			let tile = |gs: &GameState| gs.scenario.map.tile_at(gs, ux, uy);
			if gs.units[unit].protected_unit() != -1 && !gs.tiles[tile(gs)].has_city() {
				continue;
			}
			if Unit::has_ability(gs, unit, 0x1d) || Unit::has_ability(gs, unit, 0xd) {
				continue;
			}
			let land = i32::from(gs.tiles[tile(gs)].continent());
			let landmass_bits = |gs: &GameState| {
				landmass_entry(
					crate::state::player(gs, player as u32)
						.landmass_flags
						.as_deref(),
					land,
					0,
				)
			};
			let utype = gs.units[unit].r#type;

			let mut keep_value: i32 = 10000;
			if scenario::unit_type(gs, utype).ai_strategies & 1 != 0 {
				keep_value = if landmass_bits(gs) & 1 != 0 { 312 } else { 625 };
			}
			if scenario::unit_type(gs, utype).ai_strategies & 2 != 0 {
				if let Some(city) = city_at(gs, ux, uy) {
					let (city_id, city_owner) = (gs.cities[city].id, gs.cities[city].owner);
					if city_id == crate::state::player(gs, u32::from(city_owner)).capital {
						keep_value /= 2;
					}
					let defender = City::ai_best_defensive_land_unit(gs, city, false, false);
					if utype == defender {
						let (cx_, cy_) =
							(i32::from(gs.cities[city].x), i32::from(gs.cities[city].y));
						let have = count_units_at(gs, cx_, cy_, 1, defender, -1, -1);
						if have <= City::ai_min_defenders(gs, city) {
							keep_value /= 8;
						}
					}
					let guards = count_units_in_stack(gs, Some(unit), 3, 1, -1, -1);
					let enemy_nearby = |gs: &mut GameState| {
						let mut found = 0;
						let (cx_, cy_) =
							(i32::from(gs.cities[city].x), i32::from(gs.cities[city].y));
						Leader::ai_check_for_enemy(
							gs, player, cx_ as u32, cy_ as u32, true, true, false, false, false,
							0x31, &mut found,
						) as u8
							!= 0
					};
					if guards <= 1 {
						keep_value /= 256;
					} else if guards == 2 || enemy_nearby(gs) {
						keep_value /= 64;
					} else if guards == 3 {
						keep_value /= 16;
					} else if guards == 4 {
						keep_value /= 8;
					} else if guards == 5 {
						keep_value /= 4;
					} else if guards == 6 {
						keep_value /= 2;
					}
				} else {
					keep_value /= 16;
				}
				if landmass_bits(gs) & 1 != 0 {
					keep_value /= 2;
				}
			}
			let s = scenario::unit_type(gs, utype).ai_strategies;
			let has = |k: u32| (s >> k) & 1 != 0;
			if has(2) {
				keep_value /= 2;
			}
			if has(4) {
				keep_value /= 128;
			}
			if has(5) {
				keep_value /= 2;
			}
			if has(6) {
				keep_value /= 4;
			}
			if has(7) {
				keep_value /= 8;
			}
			if has(8) {
				keep_value /= 16;
			}
			if has(9) {
				keep_value /= 2;
			}
			if has(10) {
				let n = crate::state::player(gs, player as u32).units_by_strategy[10];
				keep_value /= if n > 2 {
					8
				} else if n > 1 {
					16
				} else {
					32
				};
			}
			if has(11) {
				keep_value /= 32;
			}
			if has(12) {
				let cities = crate::state::player(gs, player as u32).city_count;
				let n = i32::from(crate::state::player(gs, player as u32).units_by_strategy[12]);
				let above = |k: u32| n > ((cities as u32).wrapping_mul(k) as i32) / 6 + 1;
				if !above(6) {
					keep_value /= if above(5) {
						2
					} else if above(4) {
						4
					} else if above(3) {
						8
					} else if above(2) {
						16
					} else if above(1) {
						32
					} else {
						64
					};
				}
			}
			if has(13) {
				let n = crate::state::player(gs, player as u32).units_by_strategy[13];
				keep_value /= if n < 2 {
					64
				} else if n < 4 {
					32
				} else if n < 8 {
					16
				} else {
					8
				};
			}
			if has(14) {
				keep_value /= 256;
			}
			if has(15) {
				keep_value /= 64;
			}
			if has(16) {
				keep_value /= 64;
			}
			if has(17) {
				keep_value /= 16;
			}
			let fighter = |gs: &mut GameState| {
				Unit::attack_strength(gs, unit) > 0 || Unit::defence_strength(gs, unit) > 0
			};
			if fighter(gs) {
				match gs.units[unit].experience {
					0 => keep_value = keep_value + keep_value,
					2 => keep_value /= 2,
					3 => keep_value /= 4,
					_ => {}
				}
			}
			let mut worth = checked_div(
				keep_value,
				scenario::unit_type(gs, utype).population_cost + 1,
				"Leader::ai_pick_unit_to_disband",
			);
			if !gs.units[unit].name.view().is_empty() {
				worth /= 16;
			}
			let pid = crate::state::player(gs, player as u32).id;
			nearest_city(gs, ux, uy, pid, -1, -1, -1, None);
			let mut score = gs.nearest_city_distance;
			let at_sea = |gs: &GameState| gs.tiles[tile(gs)].is_water();
			if fighter(gs) && (at_sea(gs) || landmass_bits(gs) & 2 != 0) {
				score /= 4;
			}
			score = score + worth + 1;
			if utype != gs.scenario.rules.battle_created_unit {
				score += checked_div(
					500,
					Leader::unit_cost(gs, player, utype, false),
					"Leader::ai_pick_unit_to_disband",
				);
			}
			if !at_sea(gs)
				&& !has(13)
				&& landmass_entry(
					crate::state::player(gs, player as u32)
						.cities_on_landmass
						.as_deref(),
					land,
					0,
				) == 0
			{
				score += score;
			}
			if score > best {
				best = score;
				chosen = Some(unit);
			}
		}
		chosen
	}

	/// Its slot 0x4c: the weakest city on a landmass of the players it is at
	/// war with or plots war against (contact bit 0x20), by the strength of
	/// the land units in it that it sees (not in armies) and the defence
	/// bonuses of its river and buildings; its id, or -1 for none.
	pub fn ai_least_defended_city(gs: &GameState, player: i32, landmass: i32) -> i32 {
		let mut plan = LandStrategy::default();
		for (land, city) in enemy_cities(gs, player) {
			if land == landmass {
				plan.consider(gs, player, city);
			}
		}
		plan.weakest
	}

	/// Player vtable slot 0x60: its units' standing orders, those with moves
	/// left that a network game is not busy with. With `jobs` it carries out
	/// the workers' jobs (states first_job to last_job, Unit::take_turn_slot);
	/// without, it runs passes 0 to 14 of the others' orders
	/// (Unit::standing_orders_slot), but for a person's units not automated
	/// that have no orders, are fortified, or are on air superiority.
	pub fn ai_move_units(cx: &mut Cx<'_>, player: i32, jobs: bool) {
		let moves_left = |gs: &GameState, unit: UnitRef| {
			let used = gs.units[unit].moves_used;
			Unit::max_move_points(gs, unit) - used
		};
		let busy = |gs: &mut GameState, unit: UnitRef| {
			if !is_multiplayer(gs) {
				return false;
			}
			let id = gs.units[unit].id;
			Civ3Peer::is_in_combat(gs, id) as u8 != 0
		};
		let job = |orders: i32| (Unit::FIRST_JOB..=Unit::LAST_JOB).contains(&orders);
		if jobs {
			let mut id = 0;
			while id <= cx.gs.unit_list.last {
				let at = id;
				id += 1;
				let Some(unit) = find_unit(cx.gs, at) else {
					continue;
				};
				if cx.gs.units[unit].owner != crate::state::player(cx.gs, player as u32).id {
					continue;
				}
				if clamp_int(moves_left(cx.gs, unit), 0, 9999) <= 0 {
					continue;
				}
				if busy(cx.gs, unit) {
					continue;
				}
				if job(cx.gs.units[unit].orders) {
					Unit::ai_take_turn(cx, unit);
				}
			}
			return;
		}
		let nested = cx.gs.order_index.is_some();
		cx.gs.order_index.get_or_insert_default();
		for pass in 0..ORDER_PASSES {
			let mut id = 0;
			while id <= cx.gs.unit_list.last {
				let at = id;
				id += 1;
				let Some(unit) = find_unit(cx.gs, at) else {
					continue;
				};
				if cx.gs.units[unit].owner != crate::state::player(cx.gs, player as u32).id {
					continue;
				}
				if moves_left(cx.gs, unit) <= 0 {
					continue;
				}
				if job(cx.gs.units[unit].orders) || busy(cx.gs, unit) {
					continue;
				}
				let owner = cx.gs.units[unit].owner;
				if cx.gs.game.human_players & bit(crate::state::player(cx.gs, owner as u32).id) != 0
					&& cx.gs.units[unit].automated == 0
				{
					let orders = cx.gs.units[unit].orders;
					if orders == Unit::NO_ORDERS
						|| orders == Unit::FORTIFIED
						|| orders == Unit::AIR_SUPERIORITY
					{
						continue;
					}
				}
				Unit::ai_single_move(cx, unit, pass);
			}
		}
		if !nested {
			cx.gs.order_index = None;
		}
	}

	/// The city it would attack on a landmass (0x00443f80), of the players it
	/// is at war with or plots war against: the one whose value most
	/// outweighs its defence. The value is its units' attack on the landmass
	/// by their hit points over their distance (doubled where the steps sum
	/// to one), raised by a tradable resource in the city's area (an eighth
	/// each) and a wonder that works for it (a quarter each), and by the
	/// game's flags: units of filter 0x12 in it (0x800: half, 0x1000: a
	/// quarter each up to four), a tile of victory_location (0x22000:
	/// doubled), units of filter 0x13 (0x24000: doubled). The defence is
	/// defence_of in elite hit points, rounded and at least one, or itself
	/// where none; the value is over it plus three. Its id, or -1 for none.
	pub fn ai_calculate_offensive_target(gs: &GameState, player: i32, landmass: i32) -> i32 {
		let mut plan = LandStrategy {
			offensive: true,
			..Default::default()
		};
		for (land, u) in own_units(gs, player) {
			if land == landmass {
				plan.add_unit(gs, u);
			}
		}
		for (land, city) in enemy_cities(gs, player) {
			if land == landmass {
				plan.consider(gs, player, city);
			}
		}
		plan.target
	}
}

fn own_units(gs: &GameState, player_slot: i32) -> impl Iterator<Item = (i32, UnitRef)> + '_ {
	let id = player(gs, player_slot as u32).id;
	(0..=gs.unit_list.last).filter_map(move |i| {
		let unit_ref = find_unit(gs, i)?;
		let unit = &gs.units[unit_ref];
		if unit.owner != id {
			return None;
		}
		let tile = gs.scenario.map.tile_at(gs, unit.x, unit.y);
		Some((i32::from(gs.tiles[tile].continent()), unit_ref))
	})
}

fn enemy_cities(gs: &GameState, player_slot: i32) -> impl Iterator<Item = (i32, CityRef)> + '_ {
	let me = player(gs, player_slot as u32);
	(0..=gs.city_list.last).filter_map(move |i| {
		let city = find_city(gs, i)?;
		let city_data = &gs.cities[city];
		let owner = usize::from(city_data.owner);
		if me.at_war[owner] == 0 && me.contact[owner] & Leader::WAR_PLOTTED == 0 {
			return None;
		}
		let tile = gs
			.scenario
			.map
			.tile_at(gs, i32::from(city_data.x), i32::from(city_data.y));
		Some((i32::from(gs.tiles[tile].continent()), city))
	})
}

struct LandStrategy {
	offensive: bool,
	check_threats: bool,
	threatened: bool,
	forces: Vec<(i32, i32, i32)>,
	best_score: i32,
	target: i32,
	least_defence: i32,
	weakest: i32,
}

impl Default for LandStrategy {
	fn default() -> Self {
		Self {
			offensive: false,
			check_threats: false,
			threatened: false,
			forces: Vec::new(),
			best_score: 0,
			target: -1,
			least_defence: i32::MAX,
			weakest: -1,
		}
	}
}

impl LandStrategy {
	fn add_unit(&mut self, gs: &GameState, unit_ref: UnitRef) {
		let unit = &gs.units[unit_ref];
		let kind = scenario::unit_type(gs, unit.r#type);
		// Strategy decides whether to seek a target. Every land unit
		// outside an army contributes to the score, regardless of strategy.
		self.offensive |= kind.ai_strategies & 1 != 0;
		if kind.unit_class == UnitPrototype::LAND && Unit::containing_army(gs, unit_ref).is_none() {
			let hp = clamp_int(Unit::max_hit_points(gs, unit_ref) - unit.damage, 0, 9999);
			let attack = Unit::attack_strength(gs, unit_ref).wrapping_mul(hp);
			if attack != 0 {
				self.forces.push((unit.x, unit.y, attack));
			}
		}
	}

	fn consider(&mut self, gs: &GameState, player: i32, city: CityRef) {
		let defence = defence_of(gs, player, city);
		if defence < self.least_defence {
			self.least_defence = defence;
			self.weakest = gs.cities[city].id;
		}
		if self.offensive {
			let score = self.score(gs, player, city, defence);
			if score > self.best_score {
				self.best_score = score;
				self.target = gs.cities[city].id;
			}
		}
	}

	fn score(&self, gs: &GameState, player_slot: i32, city: CityRef, mut defence: i32) -> i32 {
		let (cx_, cy_) = (i32::from(gs.cities[city].x), i32::from(gs.cities[city].y));
		let pid = player(gs, player_slot as u32).id;
		let mut value: i32 = 0;
		for &(ux, uy, attack) in &self.forces {
			if ux == cx_ && uy == cy_ {
				continue;
			}
			let map = &gs.scenario.map;
			let distance = map.distance(ux, uy, cx_, cy_);
			let steps = map.distance_sum(ux, uy, cx_, cy_);
			let reach = checked_div(
				(attack as u32).wrapping_mul(100) as i32,
				distance,
				"Leader::ai_calculate_offensive_target",
			);
			value = value.wrapping_add(
				(if steps == 1 { 2u32 } else { 1 }).wrapping_mul(reach as u32) as i32,
			);
		}
		{
			let map = &gs.scenario.map;
			for n in 0..CITY_AREA {
				let (dx, dy) = neighbor_offset(n);
				let x = map.wrap_x(cx_ + dx);
				let y = map.wrap_y(cy_ + dy);
				if x < 0 || x >= map.width || y < 0 || y >= map.height {
					continue;
				}
				let good = gs.tiles[map.tile_at(gs, x, y)].resource();
				if good == -1 {
					continue;
				}
				if scenario::resource(gs, good).is_tradable() {
					value = (value as u32).wrapping_mul(9) as i32 / 8;
				}
			}
		}
		for building_id in 0..gs.scenario.building_count {
			let building = scenario::building(gs, building_id);
			if building.characteristics & BUILDING_WONDER != BUILDING_WONDER {
				continue;
			}
			let (required_government, obsolete_by) =
				(building.required_government, building.obsolete_by);
			if !City::has_improvement(gs, city, building_id, false) {
				continue;
			}
			if required_government != -1
				&& required_government != crate::state::player(gs, player_slot as u32).government
			{
				continue;
			}
			if obsolete_by == -1 || !Leader::has_tech(gs, player_slot, obsolete_by) {
				value = (value as u32).wrapping_mul(5) as i32 / 4;
			}
		}
		let here = |gs: &GameState, filter: u32| count_units_at(gs, cx_, cy_, filter, pid, -1, -1);
		let flags = gs.game.flags;
		if flags & REGICIDE != 0 {
			if here(gs, 0x12) > 0 {
				value = (value as u32).wrapping_mul(3) as i32 / 2;
			}
		} else if flags & MASS_REGICIDE != 0 {
			let n = here(gs, 0x12);
			if n > 0 {
				value = ((n.min(4) + 4) as u32).wrapping_mul(value as u32) as i32 / 4;
			}
		}
		if gs.game.flags & VICTORY_POINT_GAMES != 0
			&& gs.tiles[gs.scenario.map.tile_at(gs, cx_, cy_)].has_victory_location()
		{
			value = value.wrapping_add(value);
		}
		if gs.game.flags & FLAG_GAMES != 0 && here(gs, 0x13) > 0 {
			value = value.wrapping_add(value);
		}

		if defence > 0 {
			let elite = scenario::record(gs.scenario.experience.as_deref(), 3).base_hit_points;
			let rounded = checked_div(
				elite / 2 + defence,
				elite,
				"Leader::ai_calculate_offensive_target",
			);
			defence = if rounded >= 1 { rounded } else { 1 };
		}
		checked_div(value, defence + 3, "Leader::ai_calculate_offensive_target")
	}
}
