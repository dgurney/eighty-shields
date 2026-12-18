//! A player's government: the turns of anarchy a revolution takes, the
//! revolution and the choice of a government after it, the change of
//! government with its cities' resettlement, war weariness, and the golden
//! and scientific ages with the cities' and units' upkeep of a turn.

use crate::biq::civilization::GameRace;
use civ3_base::literals::source::STR_CHANGE_GOVERNMENT;
use civ3_base::x86::{bit, checked_div, checked_rem};
use civ3_engine::graphics::snippets::text_param_string;

use crate::biq::unit_type::UnitPrototype;
use crate::city::{City, CityRef};
use crate::interface::{NoticeAction, Popup, PopupKind};
use crate::map::map_queries::military_owner_at;
use crate::net::multiplayer::is_multiplayer;
use crate::player::Leader;
use crate::player::player_queries::{knows, owner_seen_by};
use crate::replay::ReplaySystem;
use crate::source_literals::STR_SUMMARY_GOLDEN_AGE;
use crate::state::{Cx, GameState, find_city, game, map, player, scenario};
use crate::unit::{Unit, UnitRef};

const STR_REVOLUTION: &[u8] = b"REVOLUTION";
const STR_SUMMARY_END_SCIENCE_AGE: &[u8] = b"SUMMARY_END_SCIENCE_AGE";
const STR_SUMMARY_SCIENCE_AGE: &[u8] = b"SUMMARY_SCIENCE_AGE";

const NONE: u32 = 0xFFFF_FFFF;
// Religious civilizations always get the minimum. The others roll for
// extra turns and add a penalty for exceeding the optimal city count.
const LEAST_ANARCHY: i32 = 2;
const MOST_FOR_CITIES: i32 = 3;
const ANARCHY_DRAW: u32 = 3;
// A city's sizes of the resettlement's levels.
const RESETTLE_LARGE: i32 = 3;
const RESETTLE_MEDIUM: i32 = 2;
const RESETTLE_SMALL: i32 = 1;
// The popup's flags of the choice of a government.
const POPUP_FLAGS_GOVERNMENT: u32 = 0x40;
// The network's pending message (the mp object's 0x2064 on), of a person's
// choice of a government.
const PENDING_CHOOSE_GOVERNMENT: u32 = 2;
const WEARINESS_FLOOR: i32 = 30;
const MOBILIZED: i32 = 1;
// The war declared on the invader's behalf: the reason's offset of the
// player for whom.
const WAR_REASON_OFFSET: i32 = 2;
// A scientific age's turns, the replay's event of a golden age.
const SCIENCE_AGE_TURNS: i32 = 20;
const REPLAY_GOLDEN_AGE: u8 = 0xe;

fn popup_flag(gs: &GameState) -> u32 {
	if is_multiplayer(gs) {
		Popup::NONBLOCKING
	} else {
		0
	}
}

fn id_of(gs: &GameState, player: i32) -> i32 {
	gs.players[player as usize].id
}

/// Each city of the player's, by the list's last slot as each call leaves
/// it.
fn each_city(cx: &mut Cx<'_>, id: i32, mut f: impl FnMut(&mut Cx<'_>, CityRef)) {
	let mut i = 0;
	while i <= cx.gs.city_list.last {
		if let Some(city) = find_city(cx.gs, i)
			&& i32::from(cx.gs.cities[city].owner) == id
		{
			f(cx, city);
		}
		i += 1;
	}
}

fn summary(cx: &mut Cx<'_>, key: &[u8]) {
	cx.ui.notice(cx.gs, cx.es, key, NoticeAction::None);
}

/// The territory of a place, as the original inlines tile_at's index.
fn territory(gs: &GameState, x: i32, y: i32) -> i32 {
	i32::from(gs.tiles[map::tile_at(gs, x, y)].territory())
}

/// Whether a unit counts in a war's weariness: one with an attack, a
/// defence, a bombard without ability 3, or else unit_has_military_ability's
/// (ability 0x10, or a bombard with ability 3), as the original tests them.
fn military(gs: &GameState, unit: UnitRef) -> bool {
	if Unit::attack_strength(gs, unit) > 0 {
		return true;
	}
	if Unit::defence_strength(gs, unit) > 0 {
		return true;
	}
	let t = scenario::unit_type(gs, gs.units[unit].r#type);
	if t.bombard_strength > 0 && !Unit::has_ability(gs, unit, UnitPrototype::CRUISE_MISSILE as i32)
	{
		return true;
	}
	Unit::has_military_ability(gs, unit)
}

impl City {
	/// The citizens a government that forces resettlement takes from a city
	/// of its player's (cdecl): 3 above the second level's largest size, 2
	/// above the first's, else 1, and none that would leave it with none.
	pub fn force_resettlement(cx: &mut Cx<'_>, city: CityRef) {
		let size = cx.gs.cities[city].population.size;
		let level_max = |k: usize| cx.gs.scenario.rules.city_level_max_size[k];
		let most = if size > level_max(1) {
			RESETTLE_LARGE
		} else if size > level_max(0) {
			RESETTLE_MEDIUM
		} else {
			RESETTLE_SMALL
		};
		if let Some(lose) = (RESETTLE_SMALL..=most).rev().find(|&lose| size > lose) {
			City::decrease_population(cx, city, lose, -1, false);
		}
	}
}

impl Leader {
	/// Its government set. The old government is read before the new one
	/// is set, as the resettlement asks whether they differ; then its
	/// improvements without building, its upkeep and its cities anew.
	pub fn set_government_type(cx: &mut Cx<'_>, player: i32, government: i32) {
		let leader = &mut cx.gs.players[player as usize];
		let old = leader.government;
		leader.government = government;
		let id = leader.id;
		if old != government && scenario::government(cx.gs, government).force_resettlement != 0 {
			each_city(cx, id, City::force_resettlement);
		}
		Leader::update_free_buildings(cx.gs, player);
		Leader::recompute_all_maintenance(cx.gs, player);
		each_city(cx, id, |cx, city| City::city_yield(cx.gs, city));
	}

	/// The choice of a government after anarchy. The AI's is its vtable's;
	/// the person's, on the game's popup, of the governments but anarchy
	/// whose tech it knows or that need none (a tech of the count's index,
	/// which no one knows, rules one out). In a network game the network
	/// asks instead.
	pub fn transition_government_type(cx: &mut Cx<'_>, player: i32) {
		let mut popup = Popup::new(cx, PopupKind::Shared);
		transition_government_type(cx, &mut popup, player);
		popup.release(cx);
	}

	/// A revolution into anarchy, of the turns anarchy_length gives; one of
	/// a turn or none chooses at once.
	pub fn revolution(cx: &mut Cx<'_>, player: i32) {
		let mut popup = Popup::new(cx, PopupKind::Shared);
		revolution(cx, &mut popup, player);
		popup.release(cx);
	}

	/// The weariness of its wars: the mean over the players in the game it
	/// has contact with (0 for none) of its weariness toward those it is at
	/// war with.
	pub fn average_at_war_counter(gs: &GameState, player: i32) -> i32 {
		let leader = &gs.players[player as usize];
		let (mut sum, mut count) = (0, 0);
		for other in 1..Leader::COUNT as usize {
			if !game::player_in_game(gs, gs.players[other].id) || leader.contact[other] & 1 == 0 {
				continue;
			}
			count += 1;
			if leader.at_war[other] != 0 {
				sum += leader.war_weariness_by_player[other];
			}
		}
		if count > 0 { sum / count } else { 0 }
	}

	/// Toward each player in the game: at war, the weariness grows by both
	/// sides' losses [guess], by one for a military unit of its in the
	/// other's territory, else falls by one above 30 unless a military unit
	/// of the other's that it sees is in its territory, and grows by one
	/// mobilized; at peace, unless mobilized, it falls by a twentieth. Then
	/// each military unit it sees of a player at war with it in its
	/// territory has the players of its alliances [guess] at peace with that
	/// player declare war.
	pub fn diplomacy_upkeep(cx: &mut Cx<'_>, player: i32) {
		let player_index = player as usize;
		for other_player in 1..Leader::COUNT as usize {
			if !game::player_in_game(cx.gs, cx.gs.players[other_player].id) {
				continue;
			}
			let leader = &mut cx.gs.players[player_index];
			if leader.at_war[other_player] == 0 {
				if leader.mobilized != MOBILIZED && leader.war_weariness_by_player[other_player] > 0
				{
					leader.war_weariness_by_player[other_player] =
						(leader.war_weariness_by_player[other_player] * 19) / 20;
				}
				continue;
			}
			let (mut theirs_entered, mut ours_seen) = (false, false);
			let mut weariness = leader.war_weariness_by_player[other_player];
			weariness += leader.relations[other_player][Leader::AGGRESSION_NOW as usize];
			let id = leader.id;
			let other =
				cx.gs.players[other_player].relations[id as usize][Leader::AGGRESSION_NOW as usize];
			weariness += other;
			let gs = &*cx.gs;
			for i in 0..=gs.unit_list.last {
				let Some(unit_ref) = gs.unit_list.object(i) else {
					continue;
				};
				if !military(gs, unit_ref) {
					continue;
				}
				let (owner, x, y) = {
					let unit = &gs.units[unit_ref];
					(unit.owner, unit.x, unit.y)
				};
				if owner == id && territory(gs, x, y) == other_player as i32 {
					theirs_entered = true;
				}
				let seen = owner_seen_by(gs, id, unit_ref);
				if seen == other_player as i32
					&& Unit::is_visible_to(gs, unit_ref, id, 1)
					&& territory(gs, x, y) == id
				{
					ours_seen = true;
				}
			}
			if theirs_entered {
				weariness += 1;
			} else if !ours_seen && weariness > WEARINESS_FLOOR {
				weariness -= 1;
			}
			let leader = &mut cx.gs.players[player_index];
			if leader.mobilized == MOBILIZED {
				weariness += 1;
			}
			leader.war_weariness_by_player[other_player] = weariness;
		}
		for t in 0..i32::from(cx.gs.scenario.map.tile_count) {
			let half = cx.gs.scenario.map.width >> 1;
			let y = checked_div(t, half, "Leader::diplomacy_upkeep");
			let x = (y & 1) + checked_rem(t, half, "Leader::diplomacy_upkeep") * 2;
			let id = id_of(cx.gs, player);
			if territory(cx.gs, x, y) != id {
				continue;
			}
			let invader = military_owner_at(cx.gs, x & 0xFFFF, y & 0xFFFF, id, true);
			if invader <= 0 || cx.gs.players[player_index].at_war[invader as usize] == 0 {
				continue;
			}
			for third_player in 1..Leader::COUNT as i32 {
				let ally_id = cx.gs.players[third_player as usize].id;
				let id = id_of(cx.gs, player);
				if third_player == id
					|| third_player == invader
					|| !game::player_in_game(cx.gs, ally_id)
				{
					continue;
				}
				let treaty = cx.gs.players[player_index].treaties[third_player as usize];
				if treaty & (Leader::TREATY_LOCKED_ALLIANCE | Leader::TREATY_PACT) == 0
					|| cx.gs.players[third_player as usize].at_war[invader as usize] != 0
				{
					continue;
				}
				Leader::declare_war(cx, third_player, invader, id + WAR_REASON_OFFSET);
			}
		}
	}

	/// A golden age of the RULE's turns, none for 0, from this turn: its
	/// cities anew, the person's summary, and the replay's event at its
	/// capital.
	pub fn trigger_golden_age(cx: &mut Cx<'_>, player: i32) {
		let turns = cx.gs.scenario.rules.golden_age_turns;
		if turns == 0 {
			return;
		}
		let turn = cx.gs.game.turn;
		let leader = &mut cx.gs.players[player as usize];
		leader.golden_age_end = turns + turn;
		let id = leader.id;
		each_city(cx, id, |cx, city| City::city_yield(cx.gs, city));
		if id_of(cx.gs, player) == cx.ui.screen_player() {
			summary(cx, STR_SUMMARY_GOLDEN_AGE);
		}
		let capital = find_city(cx.gs, cx.gs.players[player as usize].capital);
		if let Some(capital) = capital {
			let city_data = &cx.gs.cities[capital];
			let (x, y) = (i32::from(city_data.x), i32::from(city_data.y));
			let id = id_of(cx.gs, player);
			ReplaySystem::log_replay_event(
				cx.gs,
				REPLAY_GOLDEN_AGE,
				i32::from(id as u8),
				x,
				y,
				None,
				0,
			);
		}
	}

	/// A scientific age of 20 turns from this one (`start`), with the
	/// person's summary, or its end.
	pub fn trigger_age_of_science(cx: &mut Cx<'_>, player: i32, start: bool) {
		let turn = cx.gs.game.turn;
		let leader = &mut cx.gs.players[player as usize];
		if !start {
			leader.age_flags &= !1;
			return;
		}
		leader.age_flags |= 1;
		leader.science_age_end = turn + SCIENCE_AGE_TURNS;
		if leader.id == cx.ui.screen_player() {
			summary(cx, STR_SUMMARY_SCIENCE_AGE);
		}
	}

	/// Each of its cities' upkeep, a turn off the loss of its capital, the
	/// end of a scientific age past its turn (the flag cleared whether or
	/// not it was set), and its airbases' airlifts of the turn cleared.
	pub fn city_upkeep(cx: &mut Cx<'_>, player: i32) {
		let id = id_of(cx.gs, player);
		each_city(cx, id, City::base_upkeep);
		let leader = &mut cx.gs.players[player as usize];
		if leader.capital_loss_turns > 0 {
			leader.capital_loss_turns -= 1;
		}
		Leader::age_of_science_upkeep(cx, player);
		let id = id_of(cx.gs, player);
		for i in 0..=cx.gs.airbase_list.last {
			if let Some(b) = cx.gs.airbase_list.object(i)
				&& i32::from(cx.gs.map_buildings[b].owner()) == id
			{
				cx.gs.map_buildings[b].reset_airlift();
			}
		}
	}
	fn age_of_science_upkeep(cx: &mut Cx<'_>, player: i32) {
		if !Leader::is_age_of_science_active(cx.gs, player) {
			let leader = &cx.gs.players[player as usize];
			if leader.age_flags & 1 != 0 && leader.id == cx.ui.screen_player() {
				summary(cx, STR_SUMMARY_END_SCIENCE_AGE);
			}
			Leader::trigger_age_of_science(cx, player, false);
		}
	}
}

/// The turns of anarchy of a player's revolution, by its id (stdcall; the
/// original's callers pass the governments' leader titles in ecx, which it
/// does not read). The original calls the optimal number twice where the
/// quotient is at most 3 and reads the city count again for the second.
pub fn anarchy_length(gs: &mut GameState, id: i32) -> i32 {
	let race = player(gs, id as u32).race;
	if scenario::civilization(gs, race).has_civ_bonus(GameRace::RELIGIOUS) {
		return LEAST_ANARCHY;
	}
	let mut turns = (gs.game.random.draw(ANARCHY_DRAW) & 0xFFFF) + LEAST_ANARCHY;
	turns += gs.game.random.draw(ANARCHY_DRAW) & 0xFFFF;
	let for_cities = |gs: &mut GameState| {
		let count = player(gs, id as u32).city_count;
		let optimal = Leader::optimal_city_count(gs, id);
		checked_div(count * 3, optimal, "player_anarchy_length")
	};
	turns += if for_cities(gs) > MOST_FOR_CITIES {
		MOST_FOR_CITIES
	} else {
		for_cities(gs)
	};
	if game::player_is_human(gs, player(gs, id as u32).id) {
		return turns;
	}
	let most = scenario::difficulty(gs, gs.game.difficulty).max_government_transition;
	if most != 0 && most < turns {
		most
	} else {
		turns
	}
}

/// The body of Leader::transition_government_type, with the game's popup.
fn transition_government_type(cx: &mut Cx<'_>, popup: &mut Popup, player: i32) {
	let id = id_of(cx.gs, player);
	if !game::player_is_human(cx.gs, id) {
		let g = Leader::ai_best_government(cx.gs, player);
		if g != -1 {
			Leader::set_government_type(cx, player, g);
		}
		return;
	}
	if id != cx.ui.screen_player() {
		return;
	}
	if is_multiplayer(cx.gs) {
		let deferred_owner = &mut cx.gs.mp_peer;
		deferred_owner.deferred_popup = PENDING_CHOOSE_GOVERNMENT;
		deferred_owner.deferred_args = [NONE as i32; 4];
		return;
	}
	popup.text(cx, STR_CHANGE_GOVERNMENT, -1, None, POPUP_FLAGS_GOVERNMENT);
	let mut choices = 0;
	for gov in 0..cx.gs.scenario.government_count {
		if gov == cx.gs.scenario.transition_government {
			continue;
		}
		let tech = scenario::government(cx.gs, gov).required_tech;
		if tech != -1 && (tech == cx.gs.scenario.tech_count || !knows(cx.gs, bit(id), tech)) {
			continue;
		}
		let name = scenario::government(cx.gs, gov).name.view().to_vec();
		popup.add_choice(cx, &name, gov);
		choices += 1;
	}
	if choices == 0 {
		return;
	}
	let answer = popup.show(cx);
	if answer >= 0 {
		Leader::set_government_type(cx, player, answer);
	}
}

/// The body of Leader::revolution, with the game's popup. The choice
/// is called from the entry esp, as the original's tail jump to it is.
fn revolution(cx: &mut Cx<'_>, popup: &mut Popup, player: i32) {
	let old = cx.gs.players[player as usize].government;
	let anarchy = cx.gs.scenario.transition_government;
	if anarchy == -1 || old == anarchy {
		return;
	}
	Leader::set_government_type(cx, player, anarchy);
	let id = id_of(cx.gs, player);
	let turns = anarchy_length(cx.gs, id);
	if turns <= 1 {
		Leader::transition_government_type(cx, player);
		return;
	}
	cx.gs.players[player as usize].anarchy_turns = turns;
	if id_of(cx.gs, player) != cx.ui.screen_player() {
		return;
	}
	let name = scenario::government(cx.gs, old).name.view().to_vec();
	text_param_string(cx.es, 0, &name, NONE as i32, NONE as i32);
	let flag = popup_flag(cx.gs);
	popup.text(cx, STR_REVOLUTION, -1, None, flag);
	popup.show(cx);
}
