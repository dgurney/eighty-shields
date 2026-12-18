//! Espionage mission setup, cost/level selection, UI prompts, and AI
//! mission choice.
//!
//! An espionage object is a player's diplomat's (slot 0) or spy's (1), named
//! by its player and slot as `Leader::espionage_record` takes them.

use crate::biq::building::Building;
use crate::biq::tech::Tech;
use civ3_base::crt::strings::write_decimal;
use civ3_base::literals::source::{STR_CLOSE_PAREN, STR_NOTENOUGHGOLD, STR_OPEN_PAREN, STR_SPACE};
use civ3_base::x86::{bit, checked_div};
use civ3_engine::graphics::snippets::{text_param_int, text_param_string};

use crate::city::city_culture::opinion;
use crate::city::{City, CityRef};
use crate::espionage::{EspionageMissionDetails, mission};
use crate::interface::{Popup, PopupEnd, PopupKind, Screen};
use crate::labels;
use crate::map::map_queries::nearest_city;
use crate::net::multiplayer::is_multiplayer;
use crate::player::{Espionage, Leader};
use crate::state::game::player_is_human;
use crate::state::{Cx, GameState, scenario};

const ESPIONAGE_GOVERNMENT_CHANCE: [i32; 4] = [-30, 0, 10, 25];
const ESPIONAGE_LEVEL_CHANCE: [i32; 3] = [-20, 0, 10];
const ESPIONAGE_LEVEL_COST: [i32; 3] = [100, 150, 200];
const STR_ESPIONAGE_EXPOSURE_IMMUNE: &[u8] = b"ESPIONAGE_MISSION_EXPOSE_MOLE_IMMUNE";
const STR_ESPIONAGE_INVESTIGATION_IMMUNE: &[u8] = b"ESPIONAGE_MISSION_INVESTIGATE_CITY_IMMUNE";
const STR_ESPIONAGE_NO_CIVS_WITHOUT_SPIES: &[u8] = b"ESPIONAGE_NO_CIVS_WITHOUT_MOLES";
const STR_ESPIONAGE_NO_EMBASSIES: &[u8] = b"ESPIONAGE_NO_EMBASSIES_AT_THIS_TIME";
const STR_ESPIONAGE_PROPAGANDA_IMMUNE: &[u8] = b"ESPIONAGE_MISSION_INITIATE_PROPAGANDA_IMMUNE";
const STR_ESPIONAGE_SABOTAGE_IMMUNE: &[u8] = b"ESPIONAGE_MISSION_SABOTAGE_PRODUCTION_IMMUNE";
const STR_ESPIONAGE_SAFETY_LEVEL: &[u8] = b"ESPIONAGE_SAFETY_LEVEL";
const STR_ESPIONAGE_START_EMBASSY: &[u8] = b"ESPIONAGE_START_MISSION_ESTABLISH_EMBASSY";
const STR_ESPIONAGE_START_EXPOSURE: &[u8] = b"ESPIONAGE_START_MISSION_EXPOSE_MOLE";
const STR_ESPIONAGE_START_INVESTIGATION: &[u8] = b"ESPIONAGE_START_MISSION_INVESTIGATE_CITY";
const STR_ESPIONAGE_START_PLANTING: &[u8] = b"ESPIONAGE_START_MISSION_PLANT_MOLE";
const STR_ESPIONAGE_START_PROPAGANDA: &[u8] = b"ESPIONAGE_START_MISSION_INITIATE_PROPAGANDA";
const STR_ESPIONAGE_START_SABOTAGE: &[u8] = b"ESPIONAGE_START_MISSION_SABOTAGE_PRODUCTION";
const STR_ESPIONAGE_STEAL_MAP_IMMUNE: &[u8] = b"ESPIONAGE_MISSION_STEAL_WORLD_MAP_IMMUNE";
const STR_ESPIONAGE_STEAL_PLANS_IMMUNE: &[u8] = b"ESPIONAGE_MISSION_STEAL_PLANS_IMMUNE";
const STR_ESPIONAGE_STEAL_TECH_IMMUNE: &[u8] = b"ESPIONAGE_MISSION_STEAL_TECH_IMMUNE";

const NONE: i32 = -1;
const DIPLOMAT_CHANCE: i32 = 60;
const SPY_CHANCE: i32 = 75;
const MOST_CHANCE: i32 = 95;
const LEVEL_PERCENT: [i32; 3] = [100, 150, 200];
// The level an AI takes.
const AI_LEVEL: i32 = 1;
// The chances the starts set up without a level: an embassy's and an
// investigation's, a spy's planting.
const SURE: i32 = 100;
const PLANTING_CHANCE: i32 = 50;
// The draw by which the AI chooses a mission, by its mood toward the
// target; draws 0 to 9 name one.
const MOOD_DRAWS: [u32; 5] = [200_000, 20_000, 2_000, 200, 20];
// The treasury's split when a mission is paid.
const SPLIT_NONE: u32 = 0xd431;
const SPLIT_NONE_OFFSET: i32 = 0x8235;
const SPLIT_OFFSET: i32 = 0x3039;
// The kinds of espionage object.
const KIND_DIPLOMAT: i32 = 1;
const KIND_SPY: i32 = 2;

fn at(i: i32) -> usize {
	i as usize
}

/// The diplomat's (slot 0) or the spy's (1) espionage of a player.
pub(crate) fn record_of(gs: &GameState, player: i32, slot: i32) -> &Espionage {
	let leader = &gs.players[at(player)];
	if slot == 0 {
		&leader.diplomat_espionage
	} else {
		&leader.spy_espionage
	}
}

pub(crate) fn record_of_mut(gs: &mut GameState, player: i32, slot: i32) -> &mut Espionage {
	gs.players[at(player)].espionage_record(slot)
}

fn city_at(gs: &GameState, id: i32) -> Option<CityRef> {
	gs.city_list.object(id)
}

fn capital(gs: &GameState, player: i32) -> i32 {
	gs.players[at(player)].capital
}

/// The name of a city, empty for none: a player without a capital, or a
/// mission's city that is no more, where the original reads through null.
pub(crate) fn city_name(gs: &GameState, city: Option<CityRef>) -> Vec<u8> {
	city.map_or_else(Vec::new, |c| gs.cities[c].name.view().to_vec())
}

/// Whether `player`'s government is immune to a mission.
fn immune(gs: &GameState, player: i32, mission_id: i32) -> bool {
	scenario::government(gs, gs.players[at(player)].government).immune_to == mission_id
}

fn espionage(gs: &GameState, mission_id: i32) -> &crate::biq::espionage::EspionageMission {
	scenario::record(gs.scenario.espionage.as_deref(), mission_id)
}

fn treasury(gs: &GameState, player: i32) -> i32 {
	gs.players[at(player)].gold_rest + gs.players[at(player)].gold_key
}

/// An entry of one of the levels' tables. An index past the table, which
/// another machine's message or an edited scenario's GOVT record gives,
/// takes the nearest level's, where the original reads past it.
fn table(at: &[i32], i: i32) -> i32 {
	at[i.clamp(0, at.len() as i32 - 1) as usize]
}

fn text_param(cx: &mut Cx<'_>, index: u32, text: &[u8]) {
	text_param_string(cx.es, index, text, NONE, NONE);
}

/// The game's popup with a text, shown.
fn tell(cx: &mut Cx<'_>, popup: &mut Popup, text: &[u8]) {
	popup.text(cx, text, NONE, None, 0);
	popup.show(cx);
}

/// A start's message that the target offers nothing, on the game's popup:
/// its capital's name and its adjective.
fn tell_immune(cx: &mut Cx<'_>, popup: &mut Popup, target: i32, text: &[u8]) {
	let name = city_name(cx.gs, city_at(cx.gs, capital(cx.gs, target)));
	text_param(cx, 0, &name);
	let adjective = Leader::civ_adjective(cx.gs, target);
	text_param(cx, 1, &adjective);
	tell(cx, popup, text);
}

/// The game's temporary string, appended to as the original inlines strcat:
/// "name (cost Gold)".
fn choice_text(cx: &mut Cx<'_>, player: i32, slot: i32, name: &[u8], mission_id: i32, city: i32) {
	cx.es.temp_append(name);
	cx.es.temp_append(STR_SPACE.get());
	cx.es.temp_append(STR_OPEN_PAREN.get());
	let mut digits = [0u8; 16];
	write_decimal(
		&mut digits,
		Espionage::mission_cost(cx.gs, player, slot, mission_id, city),
	);
	cx.es.temp_append(civ3_base::text::until_nul(&digits));
	cx.es.temp_append(STR_SPACE.get());
	let gold = crate::state::labels::get(cx.gs, cx.es, labels::GOLD)
		.unwrap_or_default()
		.to_vec();
	cx.es.temp_append(&gold);
	cx.es.temp_append(STR_CLOSE_PAREN.get());
}

fn clear_temp(cx: &mut Cx<'_>) {
	cx.es.temp_str.data_mut()[0] = 0;
}

fn temp_text(cx: &Cx<'_>) -> Vec<u8> {
	cx.es.temp_str.view().to_vec()
}

/// The mission set up and carried out, or in a network game a person's
/// sent to the host.
fn go(
	cx: &mut Cx<'_>,
	player: i32,
	slot: i32,
	chance: i32,
	city: i32,
	cost: i32,
	mission_id: i32,
) -> bool {
	let (owner, kind) = {
		let agent = record_of(cx.gs, player, slot);
		(agent.owner, agent.kind)
	};
	if is_multiplayer(cx.gs) && player_is_human(cx.gs, cx.gs.players[at(owner)].id) {
		cx.ui
			.send_espionage_mission(cx.gs, cx.es, chance, city, NONE, cost, mission_id, kind);
		return true;
	}
	Espionage::set_mission_parameters(cx.gs, player, slot, chance, city, -1, cost, mission_id);
	Espionage::continue_mission(cx, player, slot);
	true
}

/// The starts on a player, the embassy's and the spy's planting: a person
/// on the screen whose target is itself chooses among the players a filter
/// passes ("no embassies", or "no civilizations without spies", where none
/// does), at their capitals' cost; the mission runs against the capital at a
/// set chance.
fn start_on_player(
	cx: &mut Cx<'_>,
	player: i32,
	slot: i32,
	target: i32,
	mission_id: i32,
	chance: i32,
	prompt: &[u8],
	nothing: &[u8],
	filter: impl Fn(&GameState, i32) -> bool,
) -> bool {
	let owner = record_of(cx.gs, player, slot).owner;
	let target = if owner == cx.ui.screen_player() && target == owner {
		let mut popup = Popup::new(cx, PopupKind::Own);
		popup.text(cx, prompt, NONE, None, Popup::CANCEL);
		let mut any = false;
		for j in 1..Leader::COUNT as i32 {
			let q = &cx.gs.players[at(j)];
			if j == owner || cx.gs.game.active_players & bit(q.id) == 0 || q.capital == -1 {
				continue;
			}
			if cx.gs.players[at(owner)].contact[at(j)] & 1 == 0 || !filter(cx.gs, j) {
				continue;
			}
			if scenario::government(cx.gs, q.government).immune_to == mission_id {
				continue;
			}
			any = true;
			clear_temp(cx);
			let name = Leader::civ_formal_name(cx, j);
			let city = cx.gs.players[at(j)].capital;
			choice_text(cx, player, slot, &name, mission_id, city);
			let text = temp_text(cx);
			popup.add_choice(cx, &text, j);
		}
		let chosen = if any {
			popup.show(cx)
		} else {
			let mut form = Popup::new(cx, PopupKind::Shared);
			tell(cx, &mut form, nothing);
			form.release(cx);
			-1
		};
		popup.end(cx, PopupEnd::Destruct);
		popup.release(cx);
		chosen
	} else {
		target
	};
	if target < 0 {
		return false;
	}
	let city = capital(cx.gs, target);
	let cost = Espionage::mission_cost(cx.gs, player, slot, mission_id, city);
	go(cx, player, slot, chance, city, cost, mission_id)
}

/// Start a theft mission (tech, world map, or plans) against `target`'s
/// capital.
fn start_theft(
	cx: &mut Cx<'_>,
	player: i32,
	slot: i32,
	target: i32,
	choice: Option<EspionageMissionDetails>,
	mission_id: i32,
	immune_text: &[u8],
) -> bool {
	let mut popup = Popup::new(cx, PopupKind::Shared);
	let started = theft(
		cx,
		&mut popup,
		player,
		slot,
		target,
		choice,
		mission_id,
		immune_text,
	);
	popup.release(cx);
	started
}

/// The body of start_theft, with its game popup.
fn theft(
	cx: &mut Cx<'_>,
	popup: &mut Popup,
	player: i32,
	slot: i32,
	target: i32,
	choice: Option<EspionageMissionDetails>,
	mission_id: i32,
	immune_text: &[u8],
) -> bool {
	let owner = record_of(cx.gs, player, slot).owner;
	if owner == cx.ui.screen_player() && immune(cx.gs, target, mission_id) {
		tell_immune(cx, popup, target, immune_text);
		return false;
	}
	let city = capital(cx.gs, target);
	let Some((cost, chance)) = Espionage::safety_level(cx, player, slot, mission_id, city, choice)
	else {
		return false;
	};
	let city = capital(cx.gs, target);
	go(cx, player, slot, chance, city, cost, mission_id)
}

/// A person on the screen's choice of one of the target's cities that it
/// has explored and that are not its own, whose government is not immune:
/// "name (cost Gold)" with `costs` (the cost of the city by its id, or by
/// its slot with `by_slot`, as the propaganda's list asks), else the name
/// alone. None where there is none (the "immune" message), else the popup's
/// answer, below 0 where the choice is cancelled.
fn choose_city(
	cx: &mut Cx<'_>,
	player: i32,
	slot: i32,
	target: i32,
	mission_id: i32,
	costs: bool,
	by_slot: bool,
	prompt: &[u8],
	immune_text: &[u8],
) -> Option<i32> {
	let owner = record_of(cx.gs, player, slot).owner;
	let mut popup = Popup::new(cx, PopupKind::Own);
	let name = city_name(cx.gs, city_at(cx.gs, capital(cx.gs, target)));
	text_param(cx, 0, &name);
	popup.text(cx, prompt, NONE, None, Popup::CANCEL);
	let mut any = false;
	for slot_id in 0..=cx.gs.city_list.last {
		let Some(city) = city_at(cx.gs, slot_id) else {
			continue;
		};
		let city_data = &cx.gs.cities[city];
		let city_owner = i32::from(city_data.owner);
		if city_owner == owner || city_owner != target {
			continue;
		}
		let map = &cx.gs.scenario.map;
		let index = (((map.width >> 1) as u32)
			.wrapping_mul(i32::from(city_data.y) as u32)
			.wrapping_add(u32::from(city_data.x as u16) >> 1)
			& 0xFFFF) as i32;
		let tile = &cx.gs.tiles[map.tile(cx.gs, index)];
		if tile.explored & bit(cx.gs.players[at(owner)].id) == 0 {
			continue;
		}
		if immune(cx.gs, city_owner, mission_id) {
			continue;
		}
		any = true;
		let (name, city_id) = (city_data.name.view().to_vec(), city_data.id);
		if costs {
			clear_temp(cx);
			choice_text(
				cx,
				player,
				slot,
				&name,
				mission_id,
				if by_slot { slot_id } else { city_id },
			);
			let text = temp_text(cx);
			popup.add_choice(cx, &text, slot_id);
		} else {
			popup.add_choice(cx, &name, slot_id);
		}
	}
	let chosen = if any {
		Some(popup.show(cx))
	} else {
		let mut form = Popup::new(cx, PopupKind::Shared);
		tell_immune(cx, &mut form, target, immune_text);
		form.release(cx);
		None
	};
	popup.end(cx, PopupEnd::Destruct);
	popup.release(cx);
	chosen
}

impl Espionage {
	pub fn mission_cost(
		gs: &mut GameState,
		player: i32,
		slot: i32,
		mission_id: i32,
		city: i32,
	) -> i32 {
		let owner = record_of(gs, player, slot).owner;
		let Some(city_ref) = city_at(gs, city) else {
			return 0;
		};
		let size = gs.cities[city_ref].population.size;
		let city_owner = i32::from(gs.cities[city_ref].owner);
		let base_cost = |gs: &GameState| espionage(gs, mission_id).base_cost;
		let mut base = match mission_id {
			mission::ESTABLISH_EMBASSY => base_cost(gs) + size,
			mission::INVESTIGATE_CITY => base_cost(gs) * size,
			mission::STEAL_TECH => {
				let world = gs.scenario.map.world.world_size;
				let rate = scenario::record(gs.scenario.world_sizes.as_deref(), world).tech_rate;
				(gs.players[at(city_owner)].tech_count * rate * base_cost(gs)) / 100
			}
			mission::STEAL_WORLD_MAP => {
				let map = &gs.scenario.map;
				(map.width + map.height) / 2 * base_cost(gs)
			}
			mission::PLANT_SPY | mission::EXPOSE_SPY => base_cost(gs),
			mission::STEAL_PLANS => gs.players[at(city_owner)].unit_count * base_cost(gs),
			mission::PROPAGANDA => {
				let base_price = base_cost(gs) * size;
				let culture = |other: i32| gs.players[at(other)].culture.total;
				let treasuries = checked_div(
					base_price / 2 * treasury(gs, city_owner),
					treasury(gs, owner),
					"Espionage::mission_cost",
				);
				let cultures = checked_div(
					culture(city_owner) * base_price,
					culture(owner),
					"Espionage::mission_cost",
				);
				cultures + base_price + treasuries
			}
			mission::SABOTAGE_PRODUCTION => base_cost(gs) * gs.cities[city_ref].shields,
			_ => 0,
		};
		let (x, y) = (
			i32::from(gs.cities[city_ref].x),
			i32::from(gs.cities[city_ref].y),
		);
		nearest_city(gs, x, y, owner, NONE, NONE, NONE, None);
		let most = gs.scenario.rules.city_level_max_size;
		let level = if size > most[1] {
			2
		} else {
			i32::from(size > most[0])
		};
		base += (level + 1) * gs.nearest_city_distance;
		let natives = City::count_citizens_of_race(gs, city_ref, gs.players[at(owner)].race);
		checked_div(
			(size * 2 - natives + 1) * base,
			gs.cities[city_ref].population.size * 2 + 1,
			"Espionage::mission_cost",
		)
	}

	/// The cost and chance of the mission at a level of safety (0 to 2): the
	/// choice's, an AI's, or a person on the screen's from a popup. None where
	/// the level is cancelled (below 0), or for a person not on the screen
	/// without a choice.
	pub fn safety_level(
		cx: &mut Cx<'_>,
		player: i32,
		slot: i32,
		mission: i32,
		city: i32,
		choice: Option<EspionageMissionDetails>,
	) -> Option<(i32, i32)> {
		let m = mission;
		let (owner, kind) = {
			let agent = record_of(cx.gs, player, slot);
			(agent.owner, agent.kind)
		};
		let full = Espionage::mission_cost(cx.gs, player, slot, m, city);
		let base = if kind == KIND_DIPLOMAT {
			DIPLOMAT_CHANCE
		} else {
			SPY_CHANCE
		};
		let mut level = AI_LEVEL;
		if player_is_human(cx.gs, cx.gs.players[at(owner)].id) {
			if let Some(choice) = choice {
				level = choice.level;
				if level < 0 {
					return None;
				}
			} else {
				if owner != cx.ui.screen_player() {
					return None;
				}
				// The original's code holds the percentages rather than the
				// table.
				for k in 0..3 {
					text_param_int(cx.es, k, (LEVEL_PERCENT[k as usize] * full) / 100);
				}
				let mut popup = Popup::new(cx, PopupKind::Own);
				// The original calls the base popup's text slot directly.
				popup.base_text(cx, STR_ESPIONAGE_SAFETY_LEVEL, 0);
				level = popup.show(cx);
				popup.end(cx, PopupEnd::Destruct);
				popup.release(cx);
				if level < 0 {
					return None;
				}
			}
		}
		let cost = (table(&ESPIONAGE_LEVEL_COST, level) * full) / 100;
		let sum = table(&ESPIONAGE_LEVEL_CHANCE, level) + base;
		Some((cost, sum.clamp(0, MOST_CHANCE)))
	}

	pub fn set_mission_parameters(
		gs: &mut GameState,
		player: i32,
		slot: i32,
		chance: i32,
		city: i32,
		reserved_mission_arg: i32,
		cost: i32,
		mission: i32,
	) {
		let (owner, kind) = {
			let agent = record_of(gs, player, slot);
			(agent.owner, agent.kind)
		};
		let extra = if kind == KIND_DIPLOMAT || kind == KIND_SPY {
			let g = scenario::government(gs, gs.players[at(owner)].government);
			let level = if kind == KIND_DIPLOMAT {
				g.diplomat_level
			} else {
				g.spy_level
			};
			table(&ESPIONAGE_GOVERNMENT_CHANCE, level)
		} else {
			chance
		};
		let sum = extra + chance;
		// A city that is no more, or a player's capital where it has none,
		// has no owner, where the original reads through null.
		let city_owner = city_at(gs, city).map_or(-1, |c| i32::from(gs.cities[c].owner));
		let e = record_of_mut(gs, player, slot);
		e.chance = sum.clamp(0, SURE) as u8;
		e.city = city;
		e.city_owner = city_owner;
		e.reserved_mission_arg = reserved_mission_arg;
		e.cost = cost;
		e.mission = mission;
	}

	pub fn continue_mission(cx: &mut Cx<'_>, player: i32, slot: i32) {
		let mut popup = Popup::new(cx, PopupKind::Shared);
		continue_mission_with_popup(cx, &mut popup, player, slot);
		popup.release(cx);
	}

	/// Mission starters (return whether the mission proceeded).
	pub fn start_mission(
		cx: &mut Cx<'_>,
		player: i32,
		slot: i32,
		mission: i32,
		target: i32,
		choice: Option<EspionageMissionDetails>,
	) -> bool {
		match mission {
			mission::ESTABLISH_EMBASSY => {
				Espionage::start_mission_establish_embassy(cx, player, slot, target)
			}
			mission::INVESTIGATE_CITY => {
				Espionage::start_mission_investigate_city(cx, player, slot, target, choice)
			}
			mission::STEAL_TECH => {
				Espionage::start_mission_steal_tech(cx, player, slot, target, choice)
			}
			mission::STEAL_WORLD_MAP => {
				Espionage::start_mission_steal_world_map(cx, player, slot, target, choice)
			}
			mission::PLANT_SPY => Espionage::start_mission_plant_mole(cx, player, slot, target),
			mission::STEAL_PLANS => {
				Espionage::start_mission_steal_plans(cx, player, slot, target, choice)
			}
			mission::PROPAGANDA => {
				Espionage::start_mission_initiate_propaganda(cx, player, slot, target, choice)
			}
			mission::SABOTAGE_PRODUCTION => {
				Espionage::start_mission_sabotage_production(cx, player, slot, target, choice)
			}
			mission::EXPOSE_SPY => {
				Espionage::start_mission_expose_mole(cx, player, slot, target, choice)
			}
			_ => false,
		}
	}

	/// Against a player at peace without an embassy.
	pub fn start_mission_establish_embassy(
		cx: &mut Cx<'_>,
		player: i32,
		slot: i32,
		target: i32,
	) -> bool {
		let owner = record_of(cx.gs, player, slot).owner;
		start_on_player(
			cx,
			player,
			slot,
			target,
			mission::ESTABLISH_EMBASSY,
			SURE,
			STR_ESPIONAGE_START_EMBASSY,
			STR_ESPIONAGE_NO_EMBASSIES,
			|gs, j| {
				gs.players[at(owner)].at_war[at(j)] == 0
					&& gs.players[at(owner)].embassy[at(j)] == 0
			},
		)
	}

	/// Only a person on the screen investigates; with the screen's choice,
	/// its city.
	pub fn start_mission_investigate_city(
		cx: &mut Cx<'_>,
		player: i32,
		slot: i32,
		target: i32,
		choice: Option<EspionageMissionDetails>,
	) -> bool {
		let owner = record_of(cx.gs, player, slot).owner;
		let id = if owner == cx.ui.screen_player() {
			match choice {
				Some(choice) => choice.city,
				None => choose_city(
					cx,
					player,
					slot,
					target,
					mission::INVESTIGATE_CITY,
					true,
					false,
					STR_ESPIONAGE_START_INVESTIGATION,
					STR_ESPIONAGE_INVESTIGATION_IMMUNE,
				)
				.unwrap_or(-1),
			}
		} else {
			-1
		};
		if !player_is_human(cx.gs, cx.gs.players[at(owner)].id)
			|| owner != cx.ui.screen_player()
			|| id < 0
		{
			return false;
		}
		let cost = Espionage::mission_cost(cx.gs, player, slot, mission::INVESTIGATE_CITY, id);
		go(cx, player, slot, SURE, id, cost, mission::INVESTIGATE_CITY)
	}

	pub fn start_mission_steal_tech(
		cx: &mut Cx<'_>,
		player: i32,
		slot: i32,
		target: i32,
		choice: Option<EspionageMissionDetails>,
	) -> bool {
		start_theft(
			cx,
			player,
			slot,
			target,
			choice,
			mission::STEAL_TECH,
			STR_ESPIONAGE_STEAL_TECH_IMMUNE,
		)
	}

	pub fn start_mission_steal_world_map(
		cx: &mut Cx<'_>,
		player: i32,
		slot: i32,
		target: i32,
		choice: Option<EspionageMissionDetails>,
	) -> bool {
		start_theft(
			cx,
			player,
			slot,
			target,
			choice,
			mission::STEAL_WORLD_MAP,
			STR_ESPIONAGE_STEAL_MAP_IMMUNE,
		)
	}

	/// Against a player it has no spy in.
	pub fn start_mission_plant_mole(cx: &mut Cx<'_>, player: i32, slot: i32, target: i32) -> bool {
		let owner = record_of(cx.gs, player, slot).owner;
		start_on_player(
			cx,
			player,
			slot,
			target,
			mission::PLANT_SPY,
			PLANTING_CHANCE,
			STR_ESPIONAGE_START_PLANTING,
			STR_ESPIONAGE_NO_CIVS_WITHOUT_SPIES,
			|gs, j| gs.players[at(owner)].spy[at(j)] == 0,
		)
	}

	pub fn start_mission_steal_plans(
		cx: &mut Cx<'_>,
		player: i32,
		slot: i32,
		target: i32,
		choice: Option<EspionageMissionDetails>,
	) -> bool {
		start_theft(
			cx,
			player,
			slot,
			target,
			choice,
			mission::STEAL_PLANS,
			STR_ESPIONAGE_STEAL_PLANS_IMMUNE,
		)
	}

	/// An AI's city is its own choice (player_ai_propaganda_target); a
	/// person on the screen's, the screen's or the popup's. The chance is the
	/// scenario's culture opinion of the target's culture against its own,
	/// at no level.
	pub fn start_mission_initiate_propaganda(
		cx: &mut Cx<'_>,
		player: i32,
		slot: i32,
		target: i32,
		choice: Option<EspionageMissionDetails>,
	) -> bool {
		let owner = record_of(cx.gs, player, slot).owner;
		let id = if !player_is_human(cx.gs, cx.gs.players[at(owner)].id) {
			Leader::ai_pick_city_to_initiate_propaganda(cx.gs, owner, target)
		} else {
			if owner != cx.ui.screen_player() {
				return false;
			}
			match choice {
				Some(choice) => choice.city,
				None => choose_city(
					cx,
					player,
					slot,
					target,
					mission::PROPAGANDA,
					true,
					true,
					STR_ESPIONAGE_START_PROPAGANDA,
					STR_ESPIONAGE_PROPAGANDA_IMMUNE,
				)
				.unwrap_or(-1),
			}
		};
		if id < 0 {
			return false;
		}
		// A chosen city that is no more, which another machine's message
		// can name, starts nothing, where the original reads its owner
		// through null.
		let Some(city) = city_at(cx.gs, id) else {
			return false;
		};
		let city_owner = i32::from(cx.gs.cities[city].owner);
		let cost = Espionage::mission_cost(cx.gs, player, slot, mission::PROPAGANDA, id);
		let culture_total = |gs: &GameState, other: i32| gs.players[at(other)].culture.total;
		let (mine, theirs) = (
			culture_total(cx.gs, owner),
			culture_total(cx.gs, city_owner),
		);
		let level = opinion(cx.gs, mine, theirs);
		let chance = scenario::record(cx.gs.scenario.cultures.as_deref(), level).propaganda_chance;
		go(cx, player, slot, chance, id, cost, mission::PROPAGANDA)
	}

	pub fn start_mission_sabotage_production(
		cx: &mut Cx<'_>,
		player: i32,
		slot: i32,
		target: i32,
		choice: Option<EspionageMissionDetails>,
	) -> bool {
		let owner = record_of(cx.gs, player, slot).owner;
		let mut id = -1;
		if owner == cx.ui.screen_player() {
			id = match choice {
				Some(choice) => choice.city,
				None => {
					let Some(chosen) = choose_city(
						cx,
						player,
						slot,
						target,
						mission::SABOTAGE_PRODUCTION,
						false,
						false,
						STR_ESPIONAGE_START_SABOTAGE,
						STR_ESPIONAGE_SABOTAGE_IMMUNE,
					) else {
						return false;
					};
					chosen
				}
			};
		}
		if !player_is_human(cx.gs, cx.gs.players[at(owner)].id) {
			id = Leader::ai_pick_city_to_sabotage_production(cx.gs, target);
		} else if owner != cx.ui.screen_player() {
			return false;
		}
		if id < 0 {
			return false;
		}
		let Some((cost, chance)) =
			Espionage::safety_level(cx, player, slot, mission::SABOTAGE_PRODUCTION, id, choice)
		else {
			return false;
		};
		go(
			cx,
			player,
			slot,
			chance,
			id,
			cost,
			mission::SABOTAGE_PRODUCTION,
		)
	}

	/// A person on the screen whose target is itself chooses among the
	/// players in the game it has contact with whose government is not
	/// immune, by name. Against the capital, at a level.
	pub fn start_mission_expose_mole(
		cx: &mut Cx<'_>,
		player: i32,
		slot: i32,
		target: i32,
		choice: Option<EspionageMissionDetails>,
	) -> bool {
		let owner = record_of(cx.gs, player, slot).owner;
		let target = if owner == cx.ui.screen_player() && target == owner {
			let mut popup = Popup::new(cx, PopupKind::Own);
			popup.text(cx, STR_ESPIONAGE_START_EXPOSURE, NONE, None, Popup::CANCEL);
			let mut any = false;
			for j in 1..Leader::COUNT as i32 {
				let q = &cx.gs.players[at(j)];
				if j == owner || cx.gs.game.active_players & bit(q.id) == 0 {
					continue;
				}
				if cx.gs.players[at(owner)].contact[at(j)] & 1 == 0 {
					continue;
				}
				if scenario::government(cx.gs, q.government).immune_to == mission::EXPOSE_SPY {
					continue;
				}
				any = true;
				let name = Leader::civ_formal_name(cx, j);
				popup.add_choice(cx, &name, j);
			}
			let chosen = if any {
				popup.show(cx)
			} else {
				let mut form = Popup::new(cx, PopupKind::Shared);
				tell_immune(cx, &mut form, target, STR_ESPIONAGE_EXPOSURE_IMMUNE);
				form.release(cx);
				-1
			};
			popup.end(cx, PopupEnd::Destruct);
			popup.release(cx);
			chosen
		} else {
			target
		};
		if target < 0 {
			return false;
		}
		let city = capital(cx.gs, target);
		let Some((cost, chance)) =
			Espionage::safety_level(cx, player, slot, mission::EXPOSE_SPY, city, choice)
		else {
			return false;
		};
		let city = capital(cx.gs, target);
		go(cx, player, slot, chance, city, cost, mission::EXPOSE_SPY)
	}

	/// Whether this agent can run the mission against `other`: one the
	/// ESPN record lets it run, and for the embassy and the planting the
	/// screen's own player (which the screen gives where there is none yet);
	/// else another, for a diplomat one it has an embassy with and isn't at
	/// war with, for a spy one it has a spy planted with.
	pub fn can_perform_mission(
		gs: &GameState,
		player: i32,
		slot: i32,
		mission_id: i32,
		other: i32,
	) -> bool {
		let agent = record_of(gs, player, slot);
		let kind = espionage(gs, mission_id).performed_by as u32 & agent.kind as u32;
		if kind == 0 {
			return false;
		}
		let owner = agent.owner;
		if mission_id == mission::ESTABLISH_EMBASSY || mission_id == mission::PLANT_SPY {
			return other == owner;
		}
		if other == owner {
			return false;
		}
		let actor = &gs.players[at(owner)];
		if kind == 1 && actor.embassy[at(other)] != 0 && !actor.is_at_war_with(other as u32) {
			return true;
		}
		kind == 2 && actor.spy[at(other)] != 0
	}

	/// `Spy::isAvailable` requires an Intelligence Agency or its equivalent.
	/// Neither spies nor diplomats can act in the transition government.
	pub fn spy_is_available(gs: &GameState, player: i32, slot: i32) -> bool {
		let owner = record_of(gs, player, slot).owner;
		Leader::count_wonders_with_small_flag(gs, owner, Building::ALLOWS_SPY_MISSIONS, None) > 0
			&& gs.players[at(owner)].government != gs.scenario.transition_government
	}

	/// `Diplomat::isAvailable` requires a capital and the technology flag
	/// that Writing supplies in the standard rules.
	pub fn diplomat_is_available(gs: &GameState, player: i32, slot: i32) -> bool {
		let owner = record_of(gs, player, slot).owner;
		gs.players[at(owner)].capital != -1
			&& Leader::has_tech_flag(gs, owner, Tech::ENABLES_DIPLOMATS)
			&& gs.players[at(owner)].government != gs.scenario.transition_government
	}
}

/// The mission continues with the popup shared by its outcomes.
fn continue_mission_with_popup(cx: &mut Cx<'_>, popup: &mut Popup, player: i32, slot: i32) {
	let (owner, city, cost, m) = {
		let agent = record_of(cx.gs, player, slot);
		(agent.owner, agent.city, agent.cost, agent.mission)
	};
	if city_at(cx.gs, city).is_none() {
		return;
	}
	if treasury(cx.gs, owner) < cost {
		if owner != cx.ui.screen_player() {
			return;
		}
		tell(cx, popup, STR_NOTENOUGHGOLD);
		return;
	}
	let total = (treasury(cx.gs, owner) - cost).max(0);
	let time = civ3_core::timer::milliseconds();
	let key = if total > 0 {
		(time % total as u32) as i32 - SPLIT_OFFSET
	} else {
		(time % SPLIT_NONE) as i32 - SPLIT_NONE_OFFSET
	};
	cx.gs.players[at(owner)].gold_key = key;
	cx.gs.players[at(owner)].gold_rest = total - key;
	match m {
		mission::ESTABLISH_EMBASSY => Espionage::do_mission_establish_embassy(cx, player, slot),
		mission::INVESTIGATE_CITY => Espionage::do_mission_investigate_city(cx, player, slot),
		mission::STEAL_TECH => Espionage::do_mission_steal_tech(cx, player, slot),
		mission::STEAL_WORLD_MAP => Espionage::do_mission_steal_world_map(cx, player, slot),
		mission::PLANT_SPY => Espionage::do_mission_plant_mole(cx, player, slot),
		mission::STEAL_PLANS => Espionage::do_mission_steal_plans(cx, player, slot),
		mission::PROPAGANDA => Espionage::do_mission_initiate_propaganda(cx, player, slot),
		mission::SABOTAGE_PRODUCTION => Espionage::do_mission_sabotage_production(cx, player, slot),
		mission::EXPOSE_SPY => Espionage::do_mission_expose_mole(cx, player, slot),
		_ => {}
	}
	cx.ui.refresh(cx.gs, cx.es, Screen::GameInterface);
}

impl Leader {
	/// A mission of its espionage record `slot` (0 the diplomat's, 1 the
	/// spy's) toward `other`.
	pub fn ai_pick_espionage_mission(cx: &mut Cx<'_>, player: i32, slot: i32, other: i32) {
		let mood = Leader::ai_anger_at_level(cx.gs, player, other, false);
		let mut n = MOOD_DRAWS.get(mood as u32 as usize).copied().unwrap_or(0);
		let leader = &cx.gs.players[at(player)];
		if leader.at_war[at(other)] != 0
			|| leader.relations[at(other)][Leader::SPIES_CAUGHT as usize] > 0
		{
			n = (n as i32 / 2) as u32;
		}
		let draw = cx.gs.game.random.draw(n) & 0xFFFF;
		let kind = record_of(cx.gs, player, slot).kind;
		let may = |gs: &GameState, mission_id: i32| {
			kind & espionage(gs, mission_id).performed_by != 0 && !immune(gs, other, mission_id)
		};
		let start = |cx: &mut Cx<'_>, mission_id: i32| {
			Espionage::start_mission(cx, player, slot, mission_id, other, None);
		};
		match draw {
			0 | 1
				if may(cx.gs, mission::STEAL_TECH)
					&& cx.gs.players[at(player)].tech_count
						< cx.gs.players[at(other)].tech_count =>
			{
				start(cx, mission::STEAL_TECH);
			}
			2 if may(cx.gs, mission::STEAL_WORLD_MAP)
				&& Leader::ai_map_value(cx.gs, player, other, false) > 0 =>
			{
				start(cx, mission::STEAL_WORLD_MAP);
			}
			3 if may(cx.gs, mission::STEAL_PLANS) => start(cx, mission::STEAL_PLANS),
			4 | 5 if may(cx.gs, mission::PROPAGANDA) => start(cx, mission::PROPAGANDA),
			6 | 7 if may(cx.gs, mission::SABOTAGE_PRODUCTION) => {
				start(cx, mission::SABOTAGE_PRODUCTION);
			}
			8 | 9
				if may(cx.gs, mission::EXPOSE_SPY)
					&& cx.gs.players[at(other)].spy[at(cx.gs.players[at(player)].id)] != 0 =>
			{
				start(cx, mission::EXPOSE_SPY);
			}
			_ => {}
		}
	}
}
