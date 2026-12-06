//! Espionage mission setup, cost/level selection, UI prompts, and AI
//! mission choice.
//!
//! An espionage object is a player's diplomat's (slot 0) or spy's (1), named
//! by its player and slot as `Player::espionage_record` takes them.

use civ3_base::crt::strings::write_decimal;
use civ3_base::literals::source::{str_close_paren, str_notenoughgold, str_open_paren, str_space};
use civ3_base::x86::{bit, checked_div};
use civ3_base::{literal, string};
use civ3_engine::graphics::snippets::{text_param_int, text_param_string};

use crate::city::city_culture::opinion;
use crate::city::{City, CityRef};
use crate::espionage::{EspionageChoice, mission};
use crate::interface::{Popup, PopupEnd, PopupKind, Screen};
use crate::labels;
use crate::map::map_queries::nearest_city;
use crate::net::multiplayer::is_multiplayer;
use crate::player::{Espionage, Player};
use crate::state::game::player_is_human;
use crate::state::{Cx, GameState, scenario};

literal!(espionage_government_chance: [i32; 4] = [-30, 0, 10, 25]);
literal!(espionage_level_chance: [i32; 3] = [-20, 0, 10]);
literal!(espionage_level_cost: [i32; 3] = [100, 150, 200]);
string!(str_espionage_exposure_immune = b"ESPIONAGE_MISSION_EXPOSE_MOLE_IMMUNE");
string!(str_espionage_investigation_immune = b"ESPIONAGE_MISSION_INVESTIGATE_CITY_IMMUNE");
string!(str_espionage_no_civs_without_spies = b"ESPIONAGE_NO_CIVS_WITHOUT_MOLES");
string!(str_espionage_no_embassies = b"ESPIONAGE_NO_EMBASSIES_AT_THIS_TIME");
string!(str_espionage_propaganda_immune = b"ESPIONAGE_MISSION_INITIATE_PROPAGANDA_IMMUNE");
string!(str_espionage_sabotage_immune = b"ESPIONAGE_MISSION_SABOTAGE_PRODUCTION_IMMUNE");
string!(str_espionage_safety_level = b"ESPIONAGE_SAFETY_LEVEL");
string!(str_espionage_start_embassy = b"ESPIONAGE_START_MISSION_ESTABLISH_EMBASSY");
string!(str_espionage_start_exposure = b"ESPIONAGE_START_MISSION_EXPOSE_MOLE");
string!(str_espionage_start_investigation = b"ESPIONAGE_START_MISSION_INVESTIGATE_CITY");
string!(str_espionage_start_planting = b"ESPIONAGE_START_MISSION_PLANT_MOLE");
string!(str_espionage_start_propaganda = b"ESPIONAGE_START_MISSION_INITIATE_PROPAGANDA");
string!(str_espionage_start_sabotage = b"ESPIONAGE_START_MISSION_SABOTAGE_PRODUCTION");
string!(str_espionage_steal_map_immune = b"ESPIONAGE_MISSION_STEAL_WORLD_MAP_IMMUNE");
string!(str_espionage_steal_plans_immune = b"ESPIONAGE_MISSION_STEAL_PLANS_IMMUNE");
string!(str_espionage_steal_tech_immune = b"ESPIONAGE_MISSION_STEAL_TECH_IMMUNE");

const none: u32 = 0xFFFF_FFFF;
const diplomat_chance: i32 = 60;
const spy_chance: i32 = 75;
const most_chance: i32 = 95;
const level_percent: [i32; 3] = [100, 150, 200];
// The level an AI takes.
const ai_level: i32 = 1;
// The chances the starts set up without a level: an embassy's and an
// investigation's, a spy's planting.
const sure: i32 = 100;
const planting_chance: i32 = 50;
// The draw by which the AI chooses a mission, by its mood toward the
// target; draws 0 to 9 name one.
const mood_draws: [u32; 5] = [200_000, 20_000, 2_000, 200, 20];
// The treasury's split when a mission is paid.
const split_none: u32 = 0xd431;
const split_none_offset: i32 = 0x8235;
const split_offset: i32 = 0x3039;
// The relation of spies caught, which halves the AI's draw.
const relation_spies_caught: u32 = 4;
// The kinds of espionage object.
const kind_diplomat: i32 = 1;
const kind_spy: i32 = 2;

fn at(i: i32) -> usize {
	i as usize
}

/// The diplomat's (slot 0) or the spy's (1) espionage of a player.
pub(crate) fn record_of(gs: &GameState, player: i32, slot: i32) -> &Espionage {
	let p = &gs.players[at(player)];
	if slot == 0 {
		&p.diplomat_espionage
	} else {
		&p.spy_espionage
	}
}

pub(crate) fn record_of_mut(gs: &mut GameState, player: i32, slot: i32) -> &mut Espionage {
	gs.players[at(player)].espionage_record(slot)
}

fn city_at(gs: &GameState, id: i32) -> Option<CityRef> {
	gs.city_list.object(id)
}

fn capital(gs: &GameState, q: i32) -> i32 {
	gs.players[at(q)].capital
}

/// The name of a city, empty for none: a player without a capital, or a
/// mission's city that is no more, where the original reads through null.
pub(crate) fn city_name(gs: &GameState, city: Option<CityRef>) -> Vec<u8> {
	city.map_or_else(Vec::new, |c| gs.cities[c].name.view().to_vec())
}

/// Whether player q's government is immune to a mission.
fn immune(gs: &GameState, q: i32, m: i32) -> bool {
	scenario::government(gs, gs.players[at(q)].government).immune_to == m
}

fn espionage(gs: &GameState, m: i32) -> &crate::biq::espionage::Espionage {
	scenario::record(&gs.scenario.espionage, m)
}

fn treasury(gs: &GameState, q: i32) -> i32 {
	gs.players[at(q)].gold_rest + gs.players[at(q)].gold_key
}

/// An entry of one of the levels' tables. An index past the table, which
/// another machine's message or an edited scenario's GOVT record gives,
/// takes the nearest level's, where the original reads past it.
fn table(at: &[i32], i: i32) -> i32 {
	at[i.clamp(0, at.len() as i32 - 1) as usize]
}

fn text_param(cx: &mut Cx<'_>, index: u32, text: &[u8]) {
	text_param_string(cx.es, index, text, none as i32, none as i32);
}

/// The game's popup with a text, shown.
fn tell(cx: &mut Cx<'_>, popup: &mut Popup, text: &[u8]) {
	popup.text(cx, text, none as i32, None, 0);
	popup.show(cx);
}

/// A start's message that the target offers nothing, on the game's popup:
/// its capital's name and its adjective.
fn tell_immune(cx: &mut Cx<'_>, popup: &mut Popup, target: i32, text: &[u8]) {
	let name = city_name(cx.gs, city_at(cx.gs, capital(cx.gs, target)));
	text_param(cx, 0, &name);
	let adjective = Player::civ_adjective(cx.gs, target);
	text_param(cx, 1, &adjective);
	tell(cx, popup, text);
}

/// The game's temporary string, appended to as the original inlines strcat:
/// "name (cost Gold)".
fn choice_text(cx: &mut Cx<'_>, player: i32, slot: i32, name: &[u8], m: i32, city: i32) {
	cx.es.temp_append(name);
	cx.es.temp_append(str_space.get());
	cx.es.temp_append(str_open_paren.get());
	let mut digits = [0u8; 16];
	write_decimal(
		&mut digits,
		Espionage::mission_cost(cx.gs, player, slot, m, city),
	);
	cx.es.temp_append(civ3_base::text::until_nul(&digits));
	cx.es.temp_append(str_space.get());
	let gold = crate::state::labels::get(cx.gs, cx.es, labels::gold)
		.unwrap_or_default()
		.to_vec();
	cx.es.temp_append(&gold);
	cx.es.temp_append(str_close_paren.get());
}

fn clear_temp(cx: &mut Cx<'_>) {
	cx.es.temp_str.data_mut()[0] = 0;
}

fn temp_text(cx: &Cx<'_>) -> Vec<u8> {
	cx.es.temp_str.view().to_vec()
}

/// The mission set up and carried out, or in a network game a person's
/// sent to the host.
fn go(cx: &mut Cx<'_>, player: i32, slot: i32, chance: i32, city: i32, cost: i32, m: i32) -> bool {
	let (owner, kind) = {
		let e = record_of(cx.gs, player, slot);
		(e.owner, e.kind)
	};
	if is_multiplayer(cx.gs) && player_is_human(cx.gs, cx.gs.players[at(owner)].id) {
		cx.ui
			.send_espionage(cx.gs, cx.es, chance, city, none as i32, cost, m, kind);
		return true;
	}
	Espionage::set_up(cx.gs, player, slot, chance, city, -1, cost, m);
	Espionage::carry_out(cx, player, slot);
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
	mut target: i32,
	m: i32,
	chance: i32,
	prompt: &[u8],
	nothing: &[u8],
	filter: impl Fn(&GameState, i32) -> bool,
) -> bool {
	let owner = record_of(cx.gs, player, slot).owner;
	if owner == cx.ui.screen_player() && target == owner {
		let mut popup = Popup::new(cx, PopupKind::own);
		popup.text(cx, prompt, none as i32, None, Popup::cancel);
		let mut count = 0;
		for j in 1..Player::count as i32 {
			let q = &cx.gs.players[at(j)];
			if j == owner || cx.gs.game.player_bits & bit(q.id) == 0 || q.capital == -1 {
				continue;
			}
			if cx.gs.players[at(owner)].contact[at(j)] & 1 == 0 || !filter(cx.gs, j) {
				continue;
			}
			if scenario::government(cx.gs, q.government).immune_to == m {
				continue;
			}
			count += 1;
			clear_temp(cx);
			let name = Player::civ_formal_name(cx, j);
			let city = cx.gs.players[at(j)].capital;
			choice_text(cx, player, slot, &name, m, city);
			let text = temp_text(cx);
			popup.add_choice(cx, &text, j);
		}
		if count == 0 {
			let mut form = Popup::new(cx, PopupKind::shared);
			tell(cx, &mut form, nothing);
			form.release(cx);
			target = -1;
		} else {
			target = popup.show(cx);
		}
		popup.end(cx, PopupEnd::destruct);
		popup.release(cx);
	}
	if target < 0 {
		return false;
	}
	let city = capital(cx.gs, target);
	let cost = Espionage::mission_cost(cx.gs, player, slot, m, city);
	go(cx, player, slot, chance, city, cost, m)
}

/// Start a theft mission (tech, world map, or plans) against `target`'s
/// capital.
fn start_theft(
	cx: &mut Cx<'_>,
	player: i32,
	slot: i32,
	target: i32,
	choice: Option<&mut EspionageChoice>,
	m: i32,
	immune_text: &[u8],
) -> bool {
	let mut popup = Popup::new(cx, PopupKind::shared);
	let started = theft(cx, &mut popup, player, slot, target, choice, m, immune_text);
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
	choice: Option<&mut EspionageChoice>,
	m: i32,
	immune_text: &[u8],
) -> bool {
	let owner = record_of(cx.gs, player, slot).owner;
	if owner == cx.ui.screen_player() && immune(cx.gs, target, m) {
		tell_immune(cx, popup, target, immune_text);
		return false;
	}
	let mut cost = 0;
	let mut chance = 0;
	let city = capital(cx.gs, target);
	if Espionage::choose_level(cx, player, slot, m, city, &mut cost, &mut chance, choice) < 0 {
		return false;
	}
	let city = capital(cx.gs, target);
	go(cx, player, slot, chance, city, cost, m)
}

/// A person on the screen's choice of one of the target's cities that it
/// has explored and that are not its own, whose government is not immune:
/// "name (cost Gold)" with `costs` (the cost of the city by its id, or by
/// its slot with `by_slot`, as the propaganda's list asks), else the name
/// alone. -1 where there is none (the "immune" message) or the choice is
/// cancelled; `found` says which.
fn choose_city(
	cx: &mut Cx<'_>,
	player: i32,
	slot: i32,
	target: i32,
	m: i32,
	costs: bool,
	by_slot: bool,
	prompt: &[u8],
	immune_text: &[u8],
	found: &mut bool,
) -> i32 {
	let owner = record_of(cx.gs, player, slot).owner;
	let mut popup = Popup::new(cx, PopupKind::own);
	let name = city_name(cx.gs, city_at(cx.gs, capital(cx.gs, target)));
	text_param(cx, 0, &name);
	popup.text(cx, prompt, none as i32, None, Popup::cancel);
	let mut count = 0;
	let mut id = 0;
	while id <= cx.gs.city_list.last {
		let slot_id = id;
		id += 1;
		let Some(city) = city_at(cx.gs, slot_id) else {
			continue;
		};
		let c = &cx.gs.cities[city];
		let city_owner = i32::from(c.owner);
		if city_owner == owner || city_owner != target {
			continue;
		}
		let map = &cx.gs.scenario.map;
		let index = (((map.width >> 1) as u32)
			.wrapping_mul(i32::from(c.y) as u32)
			.wrapping_add(u32::from(c.x as u16) >> 1)
			& 0xFFFF) as i32;
		let tile = &cx.gs.tiles[map.tile(cx.gs, index)];
		if tile.explored & bit(cx.gs.players[at(owner)].id) == 0 {
			continue;
		}
		if immune(cx.gs, city_owner, m) {
			continue;
		}
		count += 1;
		let (name, city_id) = (c.name.view().to_vec(), c.id);
		if costs {
			clear_temp(cx);
			choice_text(
				cx,
				player,
				slot,
				&name,
				m,
				if by_slot { slot_id } else { city_id },
			);
			let text = temp_text(cx);
			popup.add_choice(cx, &text, slot_id);
		} else {
			popup.add_choice(cx, &name, slot_id);
		}
	}
	let mut chosen = -1;
	*found = count != 0;
	if !*found {
		let mut form = Popup::new(cx, PopupKind::shared);
		tell_immune(cx, &mut form, target, immune_text);
		form.release(cx);
	} else {
		chosen = popup.show(cx);
	}
	popup.end(cx, PopupEnd::destruct);
	popup.release(cx);
	chosen
}

impl Espionage {
	pub fn mission_cost(gs: &mut GameState, player: i32, slot: i32, m: i32, city: i32) -> i32 {
		let owner = record_of(gs, player, slot).owner;
		let Some(c) = city_at(gs, city) else {
			return 0;
		};
		let size = gs.cities[c].population.size;
		let city_owner = i32::from(gs.cities[c].owner);
		let base_cost = |gs: &GameState| espionage(gs, m).base_cost;
		let mut base = 0;
		match m {
			mission::establish_embassy => base = base_cost(gs) + size,
			mission::investigate_city => base = base_cost(gs) * size,
			mission::steal_tech => {
				let world = gs.scenario.map.world.world_size;
				let rate = scenario::record(&gs.scenario.world_sizes, world).tech_rate;
				base = (gs.players[at(city_owner)].tech_count * rate * base_cost(gs)) / 100;
			}
			mission::steal_world_map => {
				let map = &gs.scenario.map;
				base = (map.width + map.height) / 2 * base_cost(gs);
			}
			mission::plant_spy => base = base_cost(gs),
			mission::steal_plans => base = gs.players[at(city_owner)].unit_count * base_cost(gs),
			mission::propaganda => {
				let v = base_cost(gs) * size;
				let culture = |q: i32| gs.players[at(q)].culture.total;
				let treasuries = checked_div(
					v / 2 * treasury(gs, city_owner),
					treasury(gs, owner),
					"Espionage::mission_cost",
				);
				let cultures = checked_div(
					culture(city_owner) * v,
					culture(owner),
					"Espionage::mission_cost",
				);
				base = cultures + v + treasuries;
			}
			mission::sabotage_production => base = base_cost(gs) * gs.cities[c].shields,
			mission::expose_spy => base = base_cost(gs),
			_ => {}
		}
		let (x, y) = (i32::from(gs.cities[c].x), i32::from(gs.cities[c].y));
		nearest_city(gs, x, y, owner, none as i32, none as i32, none as i32, None);
		let most = gs.scenario.rules.city_level_max_size;
		let level = if size > most[1] {
			2
		} else if size > most[0] {
			1
		} else {
			0
		};
		base += (level + 1) * gs.nearest_city_distance;
		let natives = City::count_citizens_of_race(gs, c, gs.players[at(owner)].race);
		checked_div(
			(size * 2 - natives + 1) * base,
			gs.cities[c].population.size * 2 + 1,
			"Espionage::mission_cost",
		)
	}

	/// Choose cost/safety level (0..2, or -1 if cancelled) and write
	/// resulting cost and chance.
	pub fn choose_level(
		cx: &mut Cx<'_>,
		player: i32,
		slot: i32,
		mission: i32,
		city: i32,
		cost: &mut i32,
		chance: &mut i32,
		choice: Option<&mut EspionageChoice>,
	) -> i32 {
		let m = mission;
		let (owner, kind) = {
			let e = record_of(cx.gs, player, slot);
			(e.owner, e.kind)
		};
		let full = Espionage::mission_cost(cx.gs, player, slot, m, city);
		let base = if kind == kind_diplomat {
			diplomat_chance
		} else {
			spy_chance
		};
		let mut level = ai_level;
		if player_is_human(cx.gs, cx.gs.players[at(owner)].id) {
			if let Some(choice) = choice {
				level = choice.level;
				if level < 0 {
					return level;
				}
			} else {
				if owner != cx.ui.screen_player() {
					return -1;
				}
				// The original's code holds the percentages rather than the
				// table.
				for k in 0..3 {
					text_param_int(cx.es, k, (level_percent[k as usize] * full) / 100);
				}
				let mut popup = Popup::new(cx, PopupKind::own);
				// The original calls the base popup's text slot directly.
				popup.base_text(cx, str_espionage_safety_level.get(), 0);
				level = popup.show(cx);
				popup.end(cx, PopupEnd::destruct);
				popup.release(cx);
				if level < 0 {
					return level;
				}
			}
		}
		*cost = (table(espionage_level_cost.get(), level) * full) / 100;
		let sum = table(espionage_level_chance.get(), level) + base;
		*chance = sum.clamp(0, most_chance);
		level
	}

	pub fn set_up(
		gs: &mut GameState,
		player: i32,
		slot: i32,
		chance: i32,
		city: i32,
		unknown_34: i32,
		cost: i32,
		mission: i32,
	) {
		let (owner, kind) = {
			let e = record_of(gs, player, slot);
			(e.owner, e.kind)
		};
		let mut extra = chance;
		if kind == kind_diplomat || kind == kind_spy {
			let g = scenario::government(gs, gs.players[at(owner)].government);
			let level = if kind == kind_diplomat {
				g.diplomat_level
			} else {
				g.spy_level
			};
			extra = table(espionage_government_chance.get(), level);
		}
		let sum = extra + chance;
		// A city that is no more, or a player's capital where it has none,
		// has no owner, where the original reads through null.
		let city_owner = city_at(gs, city).map_or(-1, |c| i32::from(gs.cities[c].owner));
		let e = record_of_mut(gs, player, slot);
		e.chance = sum.clamp(0, sure) as u8;
		e.city = city;
		e.city_owner = city_owner;
		e.unknown_34 = unknown_34;
		e.cost = cost;
		e.mission = mission;
	}

	pub fn carry_out(cx: &mut Cx<'_>, player: i32, slot: i32) {
		let mut popup = Popup::new(cx, PopupKind::shared);
		carry_out_mission(cx, &mut popup, player, slot);
		popup.release(cx);
	}

	/// Mission starters (return whether the mission proceeded).
	pub fn start(
		cx: &mut Cx<'_>,
		player: i32,
		slot: i32,
		mission: i32,
		target: i32,
		choice: Option<&mut EspionageChoice>,
	) -> bool {
		match mission {
			mission::establish_embassy => {
				Espionage::start_embassy(cx, player, slot, target, choice)
			}
			mission::investigate_city => {
				Espionage::start_investigation(cx, player, slot, target, choice)
			}
			mission::steal_tech => Espionage::start_tech_theft(cx, player, slot, target, choice),
			mission::steal_world_map => {
				Espionage::start_map_theft(cx, player, slot, target, choice)
			}
			mission::plant_spy => Espionage::start_planting(cx, player, slot, target, choice),
			mission::steal_plans => Espionage::start_plans_theft(cx, player, slot, target, choice),
			mission::propaganda => Espionage::start_propaganda(cx, player, slot, target, choice),
			mission::sabotage_production => {
				Espionage::start_sabotage(cx, player, slot, target, choice)
			}
			mission::expose_spy => Espionage::start_exposure(cx, player, slot, target, choice),
			_ => false,
		}
	}

	/// Against a player at peace without an embassy.
	pub fn start_embassy(
		cx: &mut Cx<'_>,
		player: i32,
		slot: i32,
		target: i32,
		choice: Option<&mut EspionageChoice>,
	) -> bool {
		let owner = record_of(cx.gs, player, slot).owner;
		start_on_player(
			cx,
			player,
			slot,
			target,
			mission::establish_embassy,
			sure,
			str_espionage_start_embassy.get(),
			str_espionage_no_embassies.get(),
			|gs, j| {
				gs.players[at(owner)].at_war[at(j)] == 0
					&& gs.players[at(owner)].embassy[at(j)] == 0
			},
		)
	}

	/// Only a person on the screen investigates; with the screen's choice,
	/// its city.
	pub fn start_investigation(
		cx: &mut Cx<'_>,
		player: i32,
		slot: i32,
		target: i32,
		choice: Option<&mut EspionageChoice>,
	) -> bool {
		let owner = record_of(cx.gs, player, slot).owner;
		let mut id = -1;
		let mut chose = true;
		if owner == cx.ui.screen_player() {
			if let Some(choice) = choice {
				id = choice.city;
			} else {
				id = choose_city(
					cx,
					player,
					slot,
					target,
					mission::investigate_city,
					true,
					false,
					str_espionage_start_investigation.get(),
					str_espionage_investigation_immune.get(),
					&mut chose,
				);
			}
		}
		if !chose
			|| !player_is_human(cx.gs, cx.gs.players[at(owner)].id)
			|| owner != cx.ui.screen_player()
			|| id < 0
		{
			return false;
		}
		let cost = Espionage::mission_cost(cx.gs, player, slot, mission::investigate_city, id);
		go(cx, player, slot, sure, id, cost, mission::investigate_city)
	}

	pub fn start_tech_theft(
		cx: &mut Cx<'_>,
		player: i32,
		slot: i32,
		target: i32,
		choice: Option<&mut EspionageChoice>,
	) -> bool {
		start_theft(
			cx,
			player,
			slot,
			target,
			choice,
			mission::steal_tech,
			str_espionage_steal_tech_immune.get(),
		)
	}

	pub fn start_map_theft(
		cx: &mut Cx<'_>,
		player: i32,
		slot: i32,
		target: i32,
		choice: Option<&mut EspionageChoice>,
	) -> bool {
		start_theft(
			cx,
			player,
			slot,
			target,
			choice,
			mission::steal_world_map,
			str_espionage_steal_map_immune.get(),
		)
	}

	/// Against a player it has no spy in.
	pub fn start_planting(
		cx: &mut Cx<'_>,
		player: i32,
		slot: i32,
		target: i32,
		choice: Option<&mut EspionageChoice>,
	) -> bool {
		let owner = record_of(cx.gs, player, slot).owner;
		start_on_player(
			cx,
			player,
			slot,
			target,
			mission::plant_spy,
			planting_chance,
			str_espionage_start_planting.get(),
			str_espionage_no_civs_without_spies.get(),
			|gs, j| gs.players[at(owner)].spy[at(j)] == 0,
		)
	}

	pub fn start_plans_theft(
		cx: &mut Cx<'_>,
		player: i32,
		slot: i32,
		target: i32,
		choice: Option<&mut EspionageChoice>,
	) -> bool {
		start_theft(
			cx,
			player,
			slot,
			target,
			choice,
			mission::steal_plans,
			str_espionage_steal_plans_immune.get(),
		)
	}

	/// An AI's city is its own choice (player_ai_propaganda_target); a
	/// person on the screen's, the screen's or the popup's. The chance is the
	/// scenario's culture opinion of the target's culture against its own,
	/// at no level.
	pub fn start_propaganda(
		cx: &mut Cx<'_>,
		player: i32,
		slot: i32,
		target: i32,
		choice: Option<&mut EspionageChoice>,
	) -> bool {
		let owner = record_of(cx.gs, player, slot).owner;
		let id;
		if !player_is_human(cx.gs, cx.gs.players[at(owner)].id) {
			id = Player::ai_propaganda_target(cx.gs, owner, target);
		} else {
			if owner != cx.ui.screen_player() {
				return false;
			}
			if let Some(choice) = choice {
				id = choice.city;
			} else {
				let mut found = false;
				id = choose_city(
					cx,
					player,
					slot,
					target,
					mission::propaganda,
					true,
					true,
					str_espionage_start_propaganda.get(),
					str_espionage_propaganda_immune.get(),
					&mut found,
				);
			}
		}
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
		let cost = Espionage::mission_cost(cx.gs, player, slot, mission::propaganda, id);
		let culture_total = |gs: &GameState, q: i32| gs.players[at(q)].culture.total;
		let unused = cx.gs.unknown_00a2a7e8;
		let (mine, theirs) = (
			culture_total(cx.gs, owner),
			culture_total(cx.gs, city_owner),
		);
		let level = opinion(cx.gs, unused, mine, theirs);
		let chance = scenario::record(&cx.gs.scenario.cultures, level).propaganda_chance;
		go(cx, player, slot, chance, id, cost, mission::propaganda)
	}

	pub fn start_sabotage(
		cx: &mut Cx<'_>,
		player: i32,
		slot: i32,
		target: i32,
		mut choice: Option<&mut EspionageChoice>,
	) -> bool {
		let owner = record_of(cx.gs, player, slot).owner;
		let mut id = -1;
		let mut chose = true;
		if owner == cx.ui.screen_player() {
			if let Some(choice) = choice.as_deref_mut() {
				id = choice.city;
			} else {
				id = choose_city(
					cx,
					player,
					slot,
					target,
					mission::sabotage_production,
					false,
					false,
					str_espionage_start_sabotage.get(),
					str_espionage_sabotage_immune.get(),
					&mut chose,
				);
			}
			if !chose {
				return false;
			}
		}
		if !player_is_human(cx.gs, cx.gs.players[at(owner)].id) {
			id = Player::ai_sabotage_target(cx.gs, owner, target);
		} else if owner != cx.ui.screen_player() {
			return false;
		}
		if id < 0 {
			return false;
		}
		let mut cost = 0;
		let mut chance = 0;
		if Espionage::choose_level(
			cx,
			player,
			slot,
			mission::sabotage_production,
			id,
			&mut cost,
			&mut chance,
			choice,
		) < 0
		{
			return false;
		}
		go(
			cx,
			player,
			slot,
			chance,
			id,
			cost,
			mission::sabotage_production,
		)
	}

	/// A person on the screen whose target is itself chooses among the
	/// players in the game it has contact with whose government is not
	/// immune, by name. Against the capital, at a level.
	pub fn start_exposure(
		cx: &mut Cx<'_>,
		player: i32,
		slot: i32,
		mut target: i32,
		choice: Option<&mut EspionageChoice>,
	) -> bool {
		let owner = record_of(cx.gs, player, slot).owner;
		if owner == cx.ui.screen_player() && target == owner {
			let mut popup = Popup::new(cx, PopupKind::own);
			popup.text(
				cx,
				str_espionage_start_exposure.get(),
				none as i32,
				None,
				Popup::cancel,
			);
			let mut count = 0;
			for j in 1..Player::count as i32 {
				let q = &cx.gs.players[at(j)];
				if j == owner || cx.gs.game.player_bits & bit(q.id) == 0 {
					continue;
				}
				if cx.gs.players[at(owner)].contact[at(j)] & 1 == 0 {
					continue;
				}
				if scenario::government(cx.gs, q.government).immune_to == mission::expose_spy {
					continue;
				}
				count += 1;
				let name = Player::civ_formal_name(cx, j);
				popup.add_choice(cx, &name, j);
			}
			if count == 0 {
				let mut form = Popup::new(cx, PopupKind::shared);
				tell_immune(cx, &mut form, target, str_espionage_exposure_immune.get());
				form.release(cx);
				target = -1;
			} else {
				target = popup.show(cx);
			}
			popup.end(cx, PopupEnd::destruct);
			popup.release(cx);
		}
		if target < 0 {
			return false;
		}
		let mut cost = 0;
		let mut chance = 0;
		let city = capital(cx.gs, target);
		if Espionage::choose_level(
			cx,
			player,
			slot,
			mission::expose_spy,
			city,
			&mut cost,
			&mut chance,
			choice,
		) < 0
		{
			return false;
		}
		let city = capital(cx.gs, target);
		go(cx, player, slot, chance, city, cost, mission::expose_spy)
	}

	/// Whether e's kind of agent may run mission m against player q: one the
	/// ESPN record lets it run, and for the embassy and the planting the
	/// screen's own player (which the screen gives where there is none yet);
	/// else another, for a diplomat one it has an embassy with and isn't at
	/// war with, for a spy one it has a spy planted with.
	pub fn can_run(gs: &GameState, player: i32, slot: i32, m: i32, q: i32) -> bool {
		let e = record_of(gs, player, slot);
		let kind = espionage(gs, m).performed_by as u32 & e.kind as u32;
		if kind == 0 {
			return false;
		}
		let owner = e.owner;
		if m == mission::establish_embassy || m == mission::plant_spy {
			return q == owner;
		}
		if q == owner {
			return false;
		}
		let actor = &gs.players[at(owner)];
		let other = q as u32;
		if kind == 1 && actor.embassy[other as i32 as usize] != 0 && !actor.is_at_war_with(other) {
			return true;
		}
		kind == 2 && actor.spy[other as i32 as usize] != 0
	}

	/// The diplomat's and the spy's can_run_mission (slot 0x14): the
	/// diplomat acts for an owner with a capital and a tech of flag 1
	/// [guess: Writing], the spy for one with a small wonder of flag 0x80
	/// (the intelligence agency); neither under the scenario's transition
	/// government (anarchy).
	pub fn spy_can_run_mission(gs: &GameState, player: i32, slot: i32) -> u8 {
		let owner = record_of(gs, player, slot).owner;
		if Player::count_wonders_with_small_flag(gs, owner, 0x80, None) <= 0 {
			return 0;
		}
		u8::from(gs.players[at(owner)].government != gs.scenario.transition_government)
	}

	pub fn diplomat_can_run_mission(gs: &GameState, player: i32, slot: i32) -> u8 {
		let owner = record_of(gs, player, slot).owner;
		if gs.players[at(owner)].capital == -1 {
			return 0;
		}
		if !Player::knows_tech_with_flags(gs, owner, 1) {
			return 0;
		}
		u8::from(gs.players[at(owner)].government != gs.scenario.transition_government)
	}
}

/// The body of carry_out, with its game popup.
fn carry_out_mission(cx: &mut Cx<'_>, popup: &mut Popup, player: i32, slot: i32) {
	let (owner, city, cost, m) = {
		let e = record_of(cx.gs, player, slot);
		(e.owner, e.city, e.cost, e.mission)
	};
	if city_at(cx.gs, city).is_none() {
		return;
	}
	if treasury(cx.gs, owner) < cost {
		if owner != cx.ui.screen_player() {
			return;
		}
		tell(cx, popup, str_notenoughgold.get());
		return;
	}
	let total = (treasury(cx.gs, owner) - cost).max(0);
	let time = civ3_core::timer::milliseconds();
	let key = if total > 0 {
		(time % total as u32) as i32 - split_offset
	} else {
		(time % split_none) as i32 - split_none_offset
	};
	cx.gs.players[at(owner)].gold_key = key;
	cx.gs.players[at(owner)].gold_rest = total - key;
	match m {
		mission::establish_embassy => Espionage::establish_embassy(cx, player, slot),
		mission::investigate_city => Espionage::investigate_city(cx, player, slot),
		mission::steal_tech => Espionage::steal_tech(cx, player, slot),
		mission::steal_world_map => Espionage::steal_world_map(cx, player, slot),
		mission::plant_spy => Espionage::plant_spy(cx, player, slot),
		mission::steal_plans => Espionage::steal_plans(cx, player, slot),
		mission::propaganda => Espionage::spread_propaganda(cx, player, slot),
		mission::sabotage_production => Espionage::sabotage_production(cx, player, slot),
		mission::expose_spy => Espionage::expose_spy(cx, player, slot),
		_ => {}
	}
	cx.ui.refresh(cx.gs, cx.es, Screen::main_gui);
}

impl Player {
	/// A mission of its espionage record `slot` (0 the diplomat's, 1 the
	/// spy's) toward q.
	pub fn choose_espionage(cx: &mut Cx<'_>, player: i32, slot: i32, q: i32) {
		let mood = Player::mood_toward(cx.gs, player, q, 0);
		let mut n = if (mood as u32) < 5 {
			mood_draws[mood as usize]
		} else {
			0
		};
		let p = &cx.gs.players[at(player)];
		if p.at_war[at(q)] != 0 || p.relations[at(q)][relation_spies_caught as usize] > 0 {
			n = (n as i32 / 2) as u32;
		}
		let draw = cx.gs.game.random.draw(n) & 0xFFFF;
		let kind = record_of(cx.gs, player, slot).kind;
		let may =
			|gs: &GameState, m: i32| kind & espionage(gs, m).performed_by != 0 && !immune(gs, q, m);
		let start = |cx: &mut Cx<'_>, m: i32| {
			Espionage::start(cx, player, slot, m, q, None);
		};
		match draw {
			0 | 1 => {
				if may(cx.gs, mission::steal_tech)
					&& cx.gs.players[at(player)].tech_count < cx.gs.players[at(q)].tech_count
				{
					start(cx, mission::steal_tech);
				}
			}
			2 => {
				if may(cx.gs, mission::steal_world_map)
					&& Player::map_value(cx.gs, player, q, false) > 0
				{
					start(cx, mission::steal_world_map);
				}
			}
			3 => {
				if may(cx.gs, mission::steal_plans) {
					start(cx, mission::steal_plans);
				}
			}
			4 | 5 => {
				if may(cx.gs, mission::propaganda) {
					start(cx, mission::propaganda);
				}
			}
			6 | 7 => {
				if may(cx.gs, mission::sabotage_production) {
					start(cx, mission::sabotage_production);
				}
			}
			8 | 9 => {
				if may(cx.gs, mission::expose_spy)
					&& cx.gs.players[at(q)].spy[at(cx.gs.players[at(player)].id)] != 0
				{
					start(cx, mission::expose_spy);
				}
			}
			_ => {}
		}
	}
}
