//! A player's government: the turns of anarchy a revolution takes, the
//! revolution and the choice of a government after it, the change of
//! government with its cities' resettlement, war weariness, and the golden
//! and scientific ages with the cities' and units' upkeep of a turn.

use civ3_base::literals::source::str_change_government;
use civ3_base::string;
use civ3_base::x86::{bit, checked_div, checked_rem};
use civ3_engine::graphics::snippets::text_param_string;

use crate::biq::unit_type::UnitType;
use crate::city::{City, CityRef};
use crate::interface::{NoticeAction, Popup, PopupKind};
use crate::map::map_queries::military_owner_at;
use crate::net::multiplayer::is_multiplayer;
use crate::player::Player;
use crate::player::player_queries::{knows, owner_seen_by};
use crate::replay::Replay;
use crate::source_literals::str_summary_golden_age;
use crate::state::{Cx, GameState, find_city, game, map, player, scenario};
use crate::unit::{Unit, UnitRef};

string!(str_revolution = b"REVOLUTION");
string!(str_summary_end_science_age = b"SUMMARY_END_SCIENCE_AGE");
string!(str_summary_science_age = b"SUMMARY_SCIENCE_AGE");

const none: u32 = 0xFFFF_FFFF;
// The civilizations' trait whose revolutions are of the least anarchy
// [guess: religious], and its turns; the draws of the rest, and the most
// that its cities over the optimal number add.
const trait_short_anarchy: i32 = 4;
const least_anarchy: i32 = 2;
const most_for_cities: i32 = 3;
const anarchy_draw: u32 = 3;
// A city's sizes of the resettlement's levels.
const resettle_large: i32 = 3;
const resettle_medium: i32 = 2;
const resettle_small: i32 = 1;
// The popup's flags of the choice of a government.
const popup_flags_government: u32 = 0x40;
// The network's pending message (the mp object's 0x2064 on), of a person's
// choice of a government.
const pending_choose_government: u32 = 2;
// A player's relation that adds to the war weariness [guess: the war's
// losses of a turn], the weariness below which it does not fall in a war,
// and a mobilized player's [guess: mobilization's value].
const relation_weariness: usize = 14;
const weariness_floor: i32 = 30;
const mobilized: i32 = 1;
// Treaties of others with whom a war is shared [guess: a military alliance
// and a mutual protection pact].
const treaty_1: u32 = 1;
const treaty_4: u32 = 4;
// The war declared on the invader's behalf: the reason's offset of the
// player for whom.
const war_reason_offset: i32 = 2;
// A scientific age's turns, the replay's event of a golden age.
const science_age_turns: i32 = 20;
const replay_golden_age: u8 = 0xe;

fn popup_flag(gs: &GameState) -> u32 {
	if is_multiplayer(gs) {
		Popup::not_now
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
	cx.ui.notice(cx.gs, cx.es, key, NoticeAction::none);
}

/// The territory of a place, as the original inlines tile_at's index.
fn territory(gs: &GameState, x: i32, y: i32) -> i32 {
	(u32::from(gs.tiles[map::tile_at(gs, x, y)].get_territory()) & 0xFF) as i32
}

/// Whether a unit counts in a war's weariness: one with an attack, a
/// defence, a bombard without ability 3, or else unit_has_military_ability's
/// (ability 0x10, or a bombard with ability 3), as the original tests them.
fn military(gs: &mut GameState, u: UnitRef) -> bool {
	if Unit::attack_strength(gs, u) > 0 {
		return true;
	}
	if Unit::defence_strength(gs, u) > 0 {
		return true;
	}
	let t = scenario::unit_type(gs, gs.units[u].r#type);
	if t.bombard_strength > 0 && !Unit::has_ability(gs, u, UnitType::cruise_missile as i32) {
		return true;
	}
	Unit::has_military_ability(gs, u)
}

impl City {
	/// The citizens a government that forces resettlement takes from a city
	/// of its player's (cdecl): 3 above the second level's largest size, 2
	/// above the first's, else 1, and none that would leave it with none.
	pub fn force_resettlement(cx: &mut Cx<'_>, city: CityRef) {
		let size = cx.gs.cities[city].population.size;
		let level_max = |k: usize| cx.gs.scenario.rules.city_level_max_size[k];
		let most = if size > level_max(1) {
			resettle_large
		} else if size > level_max(0) {
			resettle_medium
		} else {
			resettle_small
		};
		let mut lose = most;
		while lose >= resettle_small {
			if size > lose {
				City::remove_population(cx, city, lose, -1, false);
				return;
			}
			lose -= 1;
		}
	}
}

impl Player {
	/// Its government set. The old government is read before the new one
	/// is set, as the resettlement asks whether they differ; then its
	/// improvements without building, its upkeep and its cities anew.
	pub fn set_government(cx: &mut Cx<'_>, player: i32, government: i32) {
		let p = &mut cx.gs.players[player as usize];
		let old = p.government;
		p.government = government;
		let id = p.id;
		if old != government && scenario::government(cx.gs, government).force_resettlement != 0 {
			each_city(cx, id, |cx, city| City::force_resettlement(cx, city));
		}
		Player::recompute_auto_improvements(cx.gs, player);
		Player::recompute_maintenance(cx.gs, player);
		each_city(cx, id, |cx, city| {
			City::recompute_yields_and_happiness(cx.gs, city)
		});
	}

	/// The choice of a government after anarchy. The AI's is its vtable's;
	/// the person's, on the game's popup, of the governments but anarchy
	/// whose tech it knows or that need none (a tech of the count's index,
	/// which no one knows, rules one out). In a network game the network
	/// asks instead.
	pub fn choose_government(cx: &mut Cx<'_>, player: i32) {
		let mut popup = Popup::new(cx, PopupKind::shared);
		choose_government(cx, &mut popup, player);
		popup.release(cx);
	}

	/// A revolution into anarchy, of the turns anarchy_length gives; one of
	/// a turn or none chooses at once.
	pub fn start_revolution(cx: &mut Cx<'_>, player: i32) {
		let mut popup = Popup::new(cx, PopupKind::shared);
		start_revolution(cx, &mut popup, player);
		popup.release(cx);
	}

	/// The weariness of its wars: the mean over the players in the game it
	/// has contact with (0 for none) of its weariness toward those it is at
	/// war with.
	pub fn war_weariness(gs: &mut GameState, player: i32) -> i32 {
		let p = &gs.players[player as usize];
		let (mut sum, mut count) = (0, 0);
		for q in 1..Player::count as usize {
			if !game::player_in_game(gs, gs.players[q].id) || p.contact[q] & 1 == 0 {
				continue;
			}
			count += 1;
			if p.at_war[q] != 0 {
				sum += p.unknown_cb0[q];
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
	pub fn update_war_weariness(cx: &mut Cx<'_>, player: i32) {
		let pl = player as usize;
		for q in 1..Player::count as usize {
			if !game::player_in_game(cx.gs, cx.gs.players[q].id) {
				continue;
			}
			let p = &mut cx.gs.players[pl];
			if p.at_war[q] == 0 {
				if p.mobilized != mobilized && p.unknown_cb0[q] > 0 {
					p.unknown_cb0[q] = (p.unknown_cb0[q] * 19) / 20;
				}
				continue;
			}
			let (mut theirs_entered, mut ours_seen) = (false, false);
			let mut weariness = p.unknown_cb0[q];
			weariness += p.relations[q][relation_weariness];
			let id = p.id;
			let other = cx.gs.players[q].relations[id as usize][relation_weariness];
			weariness += other;
			let mut i = 0;
			while i <= cx.gs.unit_list.last {
				let u = cx.gs.unit_list.object(i);
				i += 1;
				let Some(u) = u else {
					continue;
				};
				if !military(cx.gs, u) {
					continue;
				}
				let (owner, x, y) = {
					let unit = &cx.gs.units[u];
					(unit.owner, unit.x, unit.y)
				};
				if owner == id && territory(cx.gs, x, y) == q as i32 {
					theirs_entered = true;
				}
				let seen = owner_seen_by(cx.gs, id, u);
				if seen == q as i32
					&& Unit::is_visible_to(cx.gs, u, id, 1)
					&& territory(cx.gs, x, y) == id
				{
					ours_seen = true;
				}
			}
			if theirs_entered {
				weariness += 1;
			} else if !ours_seen && weariness > weariness_floor {
				weariness -= 1;
			}
			let p = &mut cx.gs.players[pl];
			if p.mobilized == mobilized {
				weariness += 1;
			}
			p.unknown_cb0[q] = weariness;
		}
		let mut t = 0;
		while t < i32::from(cx.gs.scenario.map.tile_count) {
			let half = cx.gs.scenario.map.width >> 1;
			let y = checked_div(t, half, "Player::update_war_weariness");
			let x = (y & 1) + checked_rem(t, half, "Player::update_war_weariness") * 2;
			t += 1;
			let id = id_of(cx.gs, player);
			if territory(cx.gs, x, y) != id {
				continue;
			}
			let invader = military_owner_at(
				cx.gs,
				(x as u32 & 0xFFFF) as i32,
				(y as u32 & 0xFFFF) as i32,
				id,
				true,
			);
			if invader <= 0 || cx.gs.players[pl].at_war[invader as usize] == 0 {
				continue;
			}
			for r in 1..Player::count as i32 {
				let ally_id = cx.gs.players[r as usize].id;
				let id = id_of(cx.gs, player);
				if r == id || r == invader || !game::player_in_game(cx.gs, ally_id) {
					continue;
				}
				let treaty = cx.gs.players[pl].treaties[r as usize];
				if treaty & treaty_4 == 0 && treaty & treaty_1 == 0 {
					continue;
				}
				if cx.gs.players[r as usize].at_war[invader as usize] != 0 {
					continue;
				}
				Player::declare_war(cx, r, invader, id + war_reason_offset);
			}
		}
	}

	/// A golden age of the RULE's turns, none for 0, from this turn: its
	/// cities anew, the person's summary, and the replay's event at its
	/// capital.
	pub fn start_golden_age(cx: &mut Cx<'_>, player: i32) {
		let turns = cx.gs.scenario.rules.golden_age_turns;
		if turns == 0 {
			return;
		}
		let turn = cx.gs.game.turn;
		let p = &mut cx.gs.players[player as usize];
		p.golden_age_end = turns + turn;
		let id = p.id;
		each_city(cx, id, |cx, city| {
			City::recompute_yields_and_happiness(cx.gs, city)
		});
		if id_of(cx.gs, player) == cx.ui.screen_player() {
			summary(cx, str_summary_golden_age.get());
		}
		let capital = find_city(cx.gs, cx.gs.players[player as usize].capital);
		if let Some(capital) = capital {
			let c = &cx.gs.cities[capital];
			let (x, y) = (i32::from(c.x), i32::from(c.y));
			let id = id_of(cx.gs, player);
			Replay::add(cx.gs, replay_golden_age, i32::from(id as u8), x, y, None, 0);
		}
	}

	/// A scientific age of 20 turns from this one (`start`), with the
	/// person's summary, or its end.
	pub fn set_science_age(cx: &mut Cx<'_>, player: i32, start: bool) {
		let turn = cx.gs.game.turn;
		let p = &mut cx.gs.players[player as usize];
		if !start {
			p.age_flags &= !1;
			return;
		}
		p.age_flags |= 1;
		p.science_age_end = turn + science_age_turns;
		if p.id == cx.ui.screen_player() {
			summary(cx, str_summary_science_age.get());
		}
	}

	/// Each of its cities' upkeep, a turn off the loss of its capital, the
	/// end of a scientific age past its turn (the flag cleared whether or
	/// not it was set), and its airbases' airlifts of the turn cleared.
	pub fn update_cities_and_units(cx: &mut Cx<'_>, player: i32) {
		let id = id_of(cx.gs, player);
		each_city(cx, id, |cx, city| City::do_upkeep(cx, city));
		let turn = cx.gs.game.turn;
		let p = &mut cx.gs.players[player as usize];
		if p.capital_loss_turns > 0 {
			p.capital_loss_turns -= 1;
		}
		let age = p.age_flags & 1 != 0;
		if !age || turn > p.science_age_end {
			if age && p.id == cx.ui.screen_player() {
				summary(cx, str_summary_end_science_age.get());
			}
			let p = &mut cx.gs.players[player as usize];
			p.age_flags &= !1;
		}
		let id = id_of(cx.gs, player);
		let mut i = 0;
		while i <= cx.gs.airbase_list.last {
			if let Some(b) = cx.gs.airbase_list.object(i)
				&& i32::from(cx.gs.map_buildings[b].owner()) == id
			{
				cx.gs.map_buildings[b].reset_airlift();
			}
			i += 1;
		}
	}
}

/// The turns of anarchy of a player's revolution, by its id (stdcall; the
/// original's callers pass the governments' leader titles in ecx, which it
/// does not read). The original calls the optimal number twice where the
/// quotient is at most 3 and reads the city count again for the second.
pub fn anarchy_length(gs: &mut GameState, id: i32) -> i32 {
	let race = player(gs, id as u32).race;
	if scenario::civilization(gs, race).has_trait(trait_short_anarchy) as u8 != 0 {
		return least_anarchy;
	}
	let mut turns = (gs.game.random.draw(anarchy_draw) & 0xFFFF) + least_anarchy;
	turns += gs.game.random.draw(anarchy_draw) & 0xFFFF;
	let for_cities = |gs: &mut GameState| {
		let count = player(gs, id as u32).city_count;
		let optimal = Player::optimal_city_count(gs, id);
		checked_div(count * 3, optimal, "player_anarchy_length")
	};
	let mut extra = for_cities(gs);
	if extra > most_for_cities {
		extra = most_for_cities;
	} else {
		extra = for_cities(gs);
	}
	turns += extra;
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

/// The body of Player::choose_government, with the game's popup.
fn choose_government(cx: &mut Cx<'_>, popup: &mut Popup, player: i32) {
	let id = id_of(cx.gs, player);
	if !game::player_is_human(cx.gs, id) {
		let g = Player::best_government(cx.gs, player);
		if g != -1 {
			Player::set_government(cx, player, g);
		}
		return;
	}
	if id != cx.ui.screen_player() {
		return;
	}
	if is_multiplayer(cx.gs) {
		let deferred_owner = &mut cx.gs.mp_object;
		deferred_owner.deferred_popup = pending_choose_government;
		for k in 1..5 {
			deferred_owner.deferred_args[k - 1] = none as i32;
		}
		return;
	}
	popup.text(
		cx,
		str_change_government.get(),
		-1,
		None,
		popup_flags_government,
	);
	let mut choices = 0;
	let mut g = 0;
	while g < cx.gs.scenario.government_count {
		let gov = g;
		g += 1;
		if gov == cx.gs.scenario.transition_government {
			continue;
		}
		let tech = scenario::government(cx.gs, gov).required_tech;
		if tech != -1 {
			if tech == cx.gs.scenario.tech_count {
				continue;
			}
			if !knows(cx.gs, bit(id), tech) {
				continue;
			}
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
		Player::set_government(cx, player, answer);
	}
}

/// The body of Player::start_revolution, with the game's popup. The choice
/// is called from the entry esp, as the original's tail jump to it is.
fn start_revolution(cx: &mut Cx<'_>, popup: &mut Popup, player: i32) {
	let old = cx.gs.players[player as usize].government;
	let anarchy = cx.gs.scenario.transition_government;
	if anarchy == -1 || old == anarchy {
		return;
	}
	Player::set_government(cx, player, anarchy);
	let id = id_of(cx.gs, player);
	let turns = anarchy_length(cx.gs, id);
	if turns <= 1 {
		Player::choose_government(cx, player);
		return;
	}
	cx.gs.players[player as usize].anarchy_turns = turns;
	if id_of(cx.gs, player) != cx.ui.screen_player() {
		return;
	}
	let name = scenario::government(cx.gs, old).name.view().to_vec();
	text_param_string(cx.es, 0, &name, none as i32, none as i32);
	let flag = popup_flag(cx.gs);
	popup.text(cx, str_revolution.get(), -1, None, flag);
	popup.show(cx);
}
