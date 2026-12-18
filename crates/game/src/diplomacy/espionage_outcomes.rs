//! Espionage mission outcomes, embassy establishment, and spy capture
//! handling.

use civ3_base::text::until_nul;
use civ3_base::x86::{bit, divide_error};
use civ3_engine::graphics::snippets::text_param_string;

use crate::city::{City, CityRef};
use crate::diplomacy::espionage_missions::{city_name, record_of};
use crate::interface::{NoticeAction, Popup, PopupEnd, PopupKind, PopupPicture};
use crate::map::Civ3World;
use crate::map::map::neighbor_offset;
use crate::map::occupancy::count_units_at;
use crate::net::multiplayer::is_multiplayer;
use crate::player::player_names::leader_title;
use crate::player::{Espionage, Leader};
use crate::state::game::player_is_human;
use crate::state::{Cx, GameState, scenario};

const STR_ESPIONAGE_CAUGHT_EXPOSING_SPY: &[u8] = b"ESPIONAGE_CAUGHT_EXPOSING_MOLE";
const STR_ESPIONAGE_CAUGHT_EXPOSING_SPY_SUCCESS: &[u8] = b"ESPIONAGE_CAUGHT_EXPOSING_MOLE_SUCCESS";
const STR_ESPIONAGE_CAUGHT_SABOTAGING: &[u8] = b"ESPIONAGE_CAUGHT_SABOTAGING";
const STR_ESPIONAGE_CAUGHT_SABOTAGING_SUCCESS: &[u8] = b"ESPIONAGE_CAUGHT_SABOTAGING_SUCCESS";
const STR_ESPIONAGE_CAUGHT_SPY: &[u8] = b"ESPIONAGE_CAUGHT_MOLE";
const STR_ESPIONAGE_CAUGHT_STEALING_MAP: &[u8] = b"ESPIONAGE_CAUGHT_STEALING_MAP";
const STR_ESPIONAGE_CAUGHT_STEALING_PLANS: &[u8] = b"ESPIONAGE_CAUGHT_STEALING_PLANS";
const STR_ESPIONAGE_CAUGHT_STEALING_PLANS_SUCCESS: &[u8] =
	b"ESPIONAGE_CAUGHT_STEALING_PLANS_SUCCESS";
const STR_ESPIONAGE_CAUGHT_STEALING_TECH: &[u8] = b"ESPIONAGE_CAUGHT_STEALING_TECH";
const STR_ESPIONAGE_EMBASSY_SUCCESS: &[u8] = b"ESPIONAGE_MISSION_ESTABLISH_EMBASSY_SUCCESS";
const STR_ESPIONAGE_EXPOSE_SPY_FAILURE: &[u8] = b"ESPIONAGE_MISSION_EXPOSE_MOLE_FAILURE";
const STR_ESPIONAGE_EXPOSE_SPY_SUCCESS: &[u8] = b"ESPIONAGE_MISSION_EXPOSE_MOLE_SUCCESS";
const STR_ESPIONAGE_EXPOSED: &[u8] = b"_EXPOSED";
const STR_ESPIONAGE_FOREIGN_EMBASSY: &[u8] = b"ESPIONAGE_FOREIGN_EMBASSY_ESTABLISHED";
const STR_ESPIONAGE_INVESTIGATION_SUCCESS: &[u8] = b"ESPIONAGE_MISSION_INVESTIGATE_CITY_SUCCESS";
const STR_ESPIONAGE_MISSED_EXPOSING_SPY: &[u8] = b"ESPIONAGE_MISSED_EXPOSING_MOLE";
const STR_ESPIONAGE_MISSED_PROPAGANDA: &[u8] = b"ESPIONAGE_MISSED_PROPAGANDA";
const STR_ESPIONAGE_MISSED_PROPAGANDA_LOST_CITY: &[u8] = b"ESPIONAGE_MISSED_PROPAGANDA_LOST_CITY";
const STR_ESPIONAGE_MISSED_SABOTAGING: &[u8] = b"ESPIONAGE_MISSED_SABOTAGING";
const STR_ESPIONAGE_MISSED_STEALING_PLANS: &[u8] = b"ESPIONAGE_MISSED_STEALING_PLANS";
const STR_ESPIONAGE_PLANT_SPY_FAILURE: &[u8] = b"ESPIONAGE_MISSION_PLANT_MOLE_FAILURE";
const STR_ESPIONAGE_PLANT_SPY_SUCCESS: &[u8] = b"ESPIONAGE_MISSION_PLANT_MOLE_SUCCESS";
const STR_ESPIONAGE_PROPAGANDA_FAILURE: &[u8] = b"ESPIONAGE_MISSION_INITIATE_PROPAGANDA_FAILURE";
const STR_ESPIONAGE_PROPAGANDA_SUCCESS: &[u8] = b"ESPIONAGE_MISSION_INITIATE_PROPAGANDA_SUCCESS";
const STR_ESPIONAGE_SABOTAGE_FAILURE: &[u8] = b"ESPIONAGE_MISSION_SABOTAGE_PRODUCTION_FAILURE";
const STR_ESPIONAGE_SABOTAGE_SUCCESS: &[u8] = b"ESPIONAGE_MISSION_SABOTAGE_PRODUCTION_SUCCESS";
const STR_ESPIONAGE_STEAL_MAP_CAUGHT: &[u8] = b"ESPIONAGE_MISSION_STEAL_WORLD_MAP_FAILURE_CAUGHT";
const STR_ESPIONAGE_STEAL_MAP_FAILURE: &[u8] = b"ESPIONAGE_MISSION_STEAL_WORLD_MAP_FAILURE";
const STR_ESPIONAGE_STEAL_MAP_SUCCESS: &[u8] = b"ESPIONAGE_MISSION_STEAL_WORLD_MAP_SUCCESS";
const STR_ESPIONAGE_STEAL_PLANS_FAILURE: &[u8] = b"ESPIONAGE_MISSION_STEAL_PLANS_FAILURE";
const STR_ESPIONAGE_STEAL_PLANS_SUCCESS: &[u8] = b"ESPIONAGE_MISSION_STEAL_PLANS_SUCCESS";
const STR_ESPIONAGE_STEAL_TECH_CAUGHT: &[u8] = b"ESPIONAGE_MISSION_STEAL_TECH_FAILURE_CAUGHT";
const STR_ESPIONAGE_STEAL_TECH_FAILURE: &[u8] = b"ESPIONAGE_MISSION_STEAL_TECH_FAILURE";
const STR_ESPIONAGE_STEAL_TECH_SUCCESS: &[u8] = b"ESPIONAGE_MISSION_STEAL_TECH_SUCCESS";
const STR_ESPIONAGE_STEAL_TECH_UNABLE: &[u8] = b"ESPIONAGE_MISSION_STEAL_TECH_UNABLE";

const NONE: i32 = -1;
const EMBASSY_PICTURE_KIND: i32 = 2;
// The draws: of 100 against the chance, and the second's thresholds.
const PERCENT: u32 = 100;
const THEFT_SUCCEEDS: i32 = 80;
const PLANS_EXPOSED: i32 = 10;
const SABOTAGE_EXPOSED: i32 = 20;
const EXPOSURE_EXPOSED: i32 = 10;
// The tiles that an investigation and an embassy reveal (neighbor_offset's
// first 21) around a city.
const REVEALED: i32 = 21;
// The kind of espionage object whose capture loses its spy in the victim.
const KIND_SPY: i32 = 2;
// The contact bit that stolen plans set (the other's units seen [guess]),
// and the network's kind of that change.
const CONTACT_PLANS: u32 = 0x40;
const MP_CONTACT_PLANS: i32 = 0x40;
// Propaganda: what each unit in the city, the capital and an improvement
// of flag 0x80 take off the chance, what the city's status 2 takes off and
// status 1 adds, what a citizen of the spy's race adds, the chance's most,
// and the share of the citizens it must win.
const PER_UNIT: i32 = 5;
const CAPITAL_PENALTY: i32 = 40;
const IMPROVEMENT_PENALTY: i32 = 20;
const STATUS_EFFECT: i32 = 10;
const OWN_RACE: i32 = 20;
const PROPAGANDA_MOST: i32 = 95;
const PROPAGANDA_SHARE: i32 = 75;
const UNIT_FILTER: u32 = 4;
const PROPAGANDA_FLAG: u32 = 0x80;
// The science advisor, on which a person chooses the tech it steals.
const SCIENCE_ADVISOR: i32 = 5;
// The labels that a theft gives a person's science advisor.
const ORDER_IMPROVEMENT: i32 = 1;
const ORDER_UNIT: i32 = 2;

fn at(i: i32) -> usize {
	i as usize
}

fn city_at(gs: &GameState, id: i32) -> Option<CityRef> {
	gs.city_list.object(id)
}

/// The name of `player`'s capital; where it has none the original reads it
/// of no city.
fn capital_name(gs: &GameState, player: i32) -> Vec<u8> {
	city_name(gs, city_at(gs, gs.players[at(player)].capital))
}

fn draw(gs: &mut GameState, limit: u32) -> i32 {
	gs.game.random.draw(limit) & 0xFFFF
}

/// The game's temporary string, set, as the original inlines strcpy's and
/// strcat's.
fn set_key(cx: &mut Cx<'_>, s: &[u8]) {
	cx.es.temp_str.data_mut()[0] = 0;
	cx.es.temp_append(s);
}

fn text(cx: &mut Cx<'_>, index: u32, s: &[u8]) {
	text_param_string(cx.es, index, s, NONE, NONE);
}

fn government_title(cx: &mut Cx<'_>, player: i32) -> Vec<u8> {
	let government = cx.gs.players[at(player)].government;
	let gender = Leader::leader_gender(cx.gs, player);
	leader_title(cx, government, gender).to_vec()
}

fn tell(cx: &mut Cx<'_>, popup: &mut Popup, key: &[u8]) {
	popup.text(cx, key, NONE, None, 0);
	popup.show(cx);
}

fn summary(cx: &mut Cx<'_>, key: &[u8]) {
	cx.ui.notice(cx.gs, cx.es, key, NoticeAction::None);
}

/// The spy's leader as the victim learns of it: the title, name and noun.
fn spy_texts(cx: &mut Cx<'_>, spy: i32) {
	let title = government_title(cx, spy);
	text(cx, 0, &title);
	let name = Leader::leader_name(cx, spy);
	text(cx, 1, &name);
	let noun = Leader::civ_noun(cx, spy);
	text(cx, 2, &noun);
}

fn owner_of(gs: &GameState, city: CityRef) -> i32 {
	i32::from(gs.cities[city].owner)
}

fn city_text(gs: &GameState, city: CityRef) -> Vec<u8> {
	gs.cities[city].name.view().to_vec()
}

/// The mission's owner, kind, city and chance.
struct Mission {
	owner: i32,
	kind: i32,
	city: i32,
	chance: i32,
}

fn mission_of(gs: &GameState, player: i32, slot: i32) -> Mission {
	let e = record_of(gs, player, slot);
	Mission {
		owner: e.owner,
		kind: e.kind,
		city: e.city,
		chance: i32::from(e.chance),
	}
}

/// The incident of e's spy caught by the city's owner.
fn caught(cx: &mut Cx<'_>, mission: &Mission, city: CityRef) {
	let victim = owner_of(cx.gs, city);
	Leader::international_incident_by(cx, victim, mission.owner, mission.kind == KIND_SPY);
}

/// The thefts of a tech and of the world map caught: the incident, then the
/// spy's person told on the screen of the capital, the city, the victim's
/// leader's title and name, or the victim's person told in the log.
fn theft_caught(
	cx: &mut Cx<'_>,
	mission: &Mission,
	city: CityRef,
	popup: &mut Popup,
	told: &[u8],
	logged: &[u8],
) {
	caught(cx, mission, city);
	let owner = owner_of(cx.gs, city);
	if mission.owner == cx.ui.screen_player() {
		let name = capital_name(cx.gs, owner);
		text(cx, 0, &name);
		let name = city_text(cx.gs, city);
		text(cx, 1, &name);
		let title = Leader::leader_title(cx, owner);
		text(cx, 2, &title);
		let name = Leader::leader_name(cx, owner);
		text(cx, 3, &name);
		tell(cx, popup, told);
	} else if owner == cx.ui.screen_player() {
		spy_texts(cx, mission.owner);
		summary(cx, logged);
	}
}

fn reveal_around(
	cx: &mut Cx<'_>,
	player: i32,
	x: i32,
	y: i32,
	wrap: impl Fn(&Civ3World, i32, i32) -> (i32, i32),
) {
	for n in 0..REVEALED {
		let (dx, dy) = neighbor_offset(n);
		let map = &cx.gs.scenario.map;
		let (nx, ny) = wrap(map, x + dx, y + dy);
		if nx < 0 || nx >= map.width || ny < 0 || ny >= map.height {
			continue;
		}
		Leader::reveal_tile(cx, player, nx, ny);
	}
}

/// The thefts' and the sabotage's key, the expose's suffix, and the
/// exposure's draw: the second key a success may end with. Whether it is
/// exposed.
fn key_exposed(cx: &mut Cx<'_>, mission: &Mission, below: i32) -> bool {
	let exposed = draw(cx.gs, PERCENT) < below;
	if exposed && mission.owner == cx.ui.screen_player() {
		cx.es.temp_append(STR_ESPIONAGE_EXPOSED);
	}
	exposed
}

fn temp_text(cx: &Cx<'_>) -> Vec<u8> {
	cx.es.temp_str.view().to_vec()
}

impl Espionage {
	/// Embassies both ways. The spy's person sees the city on a popup of
	/// its own with the embassy's picture, then the city; the other's is
	/// told in the log. A failure is silent.
	pub fn do_mission_establish_embassy(cx: &mut Cx<'_>, player: i32, slot: i32) {
		let mission = mission_of(cx.gs, player, slot);
		let Some(city) = city_at(cx.gs, mission.city) else {
			return;
		};
		if draw(cx.gs, PERCENT) >= mission.chance {
			return;
		}
		let owner = owner_of(cx.gs, city);
		Leader::establish_embassy(cx, mission.owner, owner);
		let owner = owner_of(cx.gs, city);
		Leader::establish_embassy(cx, owner, mission.owner);
		if mission.owner == cx.ui.screen_player() {
			let mut popup = Popup::new(cx, PopupKind::Own);
			let title = government_title(cx, mission.owner);
			text(cx, 0, &title);
			let adjective = Leader::civ_adjective(cx.gs, owner_of(cx.gs, city));
			text(cx, 1, &adjective);
			let most = cx.gs.scenario.rules.city_level_max_size;
			let size = cx.gs.cities[city].population.size;
			let level = if size > most[1] {
				2
			} else {
				usize::from(size > most[0])
			};
			let name = cx.gs.scenario.rules.city_level_names[level].view().to_vec();
			text(cx, 2, &name);
			let name = city_text(cx.gs, city);
			text(cx, 3, &name);
			popup.text(cx, STR_ESPIONAGE_EMBASSY_SUCCESS, -1, None, 0);
			popup.picture(cx, PopupPicture::Embassy, 0, EMBASSY_PICTURE_KIND);
			popup.show(cx);
			City::zoom_to(cx, city, 0);
			popup.end(cx, PopupEnd::Destroy);
			popup.release(cx);
			return;
		}
		let owner = owner_of(cx.gs, city);
		if owner != cx.ui.screen_player() {
			return;
		}
		let title = government_title(cx, owner);
		text(cx, 0, &title);
		let name = Leader::leader_name(cx, mission.owner);
		text(cx, 1, &name);
		let noun = Leader::civ_noun(cx, mission.owner);
		text(cx, 2, &noun);
		summary(cx, STR_ESPIONAGE_FOREIGN_EMBASSY);
	}

	/// The 21 tiles around the city revealed to the spy; its person sees the
	/// city. A failure is silent.
	pub fn do_mission_investigate_city(cx: &mut Cx<'_>, player: i32, slot: i32) {
		let mut popup = Popup::new(cx, PopupKind::Shared);
		investigation(cx, &mut popup, player, slot);
		popup.release(cx);
	}

	/// At a second draw under 80 a tech the city's owner knows and the spy
	/// does not (one whose era is not -1): an AI takes the one it values
	/// most (player_best_tech_from), a person on the screen picks it on the
	/// science advisor, which offers the techs of the victim's era as the
	/// spy's. Without one, the spy's person is told it was unable.
	pub fn do_mission_steal_tech(cx: &mut Cx<'_>, player: i32, slot: i32) {
		let mut popup = Popup::new(cx, PopupKind::Shared);
		tech_theft(cx, &mut popup, player, slot);
		popup.release(cx);
	}

	/// At a second draw under 80 the city's owner's map revealed to the spy.
	pub fn do_mission_steal_world_map(cx: &mut Cx<'_>, player: i32, slot: i32) {
		let mut popup = Popup::new(cx, PopupKind::Shared);
		map_theft(cx, &mut popup, player, slot);
		popup.release(cx);
	}

	/// A spy planted (the owner's capital revealed to it), unless one was
	/// caught there before (spy_planting_failed, which the player's turn clears at
	/// one draw in 3): then, as on a failure, the incident and spy_planting_failed
	/// set.
	pub fn do_mission_plant_mole(cx: &mut Cx<'_>, player: i32, slot: i32) {
		let mut popup = Popup::new(cx, PopupKind::Shared);
		planting(cx, &mut popup, player, slot);
		popup.release(cx);
	}

	/// A success shows the spy the city's owner's units (contact bit 0x40,
	/// which a network game sends where a person is either), and is exposed
	/// at a second draw under 10; a failure is always exposed. Exposed, the
	/// incident; the victim's person told in the log either way. The spy's
	/// person is told on the screen, the key built in temp_str.
	pub fn do_mission_steal_plans(cx: &mut Cx<'_>, player: i32, slot: i32) {
		let mut popup = Popup::new(cx, PopupKind::Shared);
		plans_theft(cx, &mut popup, player, slot);
		popup.release(cx);
	}

	/// Each of the city's citizens draws against the chance, less 5 for
	/// each of its units, 40 in the capital, 20 for an improvement of flag
	/// 0x80, 10 for status 2, plus 10 for status 1 and the bribery modifier
	/// of the spy's government against the owner's, plus 20 for one of the
	/// spy's race, at most 95. With three in four won the spy captures the
	/// city; then, or lost, the city's unhappiness from propaganda is at
	/// least the citizens won.
	pub fn do_mission_initiate_propaganda(cx: &mut Cx<'_>, player: i32, slot: i32) {
		let mut popup = Popup::new(cx, PopupKind::Shared);
		propaganda(cx, &mut popup, player, slot);
		popup.release(cx);
	}

	/// A success halves the city's shields, but no further than the cost of
	/// its order (city_order_cost, asked again where that is less), and is
	/// exposed at a second draw under 20; a failure is always exposed. The
	/// spy's person learns what the city built.
	pub fn do_mission_sabotage_production(cx: &mut Cx<'_>, player: i32, slot: i32) {
		let mut popup = Popup::new(cx, PopupKind::Shared);
		sabotage(cx, &mut popup, player, slot);
		popup.release(cx);
	}

	/// Where the city's owner has a spy in the spy's player, a success loses
	/// it and is exposed at a second draw under 10; a failure, or no spy, is
	/// always exposed. Nothing without the spy's own capital.
	pub fn do_mission_expose_mole(cx: &mut Cx<'_>, player: i32, slot: i32) {
		let mut popup = Popup::new(cx, PopupKind::Shared);
		exposure(cx, &mut popup, player, slot);
		popup.release(cx);
	}
}

fn investigation(cx: &mut Cx<'_>, popup: &mut Popup, player: i32, slot: i32) {
	let mission = mission_of(cx.gs, player, slot);
	let Some(city) = city_at(cx.gs, mission.city) else {
		return;
	};
	if draw(cx.gs, PERCENT) >= mission.chance {
		return;
	}
	let (x, y) = (
		i32::from(cx.gs.cities[city].x),
		i32::from(cx.gs.cities[city].y),
	);
	reveal_around(cx, mission.owner, x, y, |map, x, y| {
		let nx = map.wrap_x(x);
		(nx, map.wrap_y(y))
	});
	if mission.owner != cx.ui.screen_player() {
		return;
	}
	let name = capital_name(cx.gs, owner_of(cx.gs, city));
	text(cx, 0, &name);
	let name = city_text(cx.gs, city);
	text(cx, 1, &name);
	tell(cx, popup, STR_ESPIONAGE_INVESTIGATION_SUCCESS);
	City::zoom_to(cx, city, 0);
}

fn tech_theft(cx: &mut Cx<'_>, popup: &mut Popup, player: i32, slot: i32) {
	let mission = mission_of(cx.gs, player, slot);
	let Some(city) = city_at(cx.gs, mission.city) else {
		return;
	};
	if draw(cx.gs, PERCENT) >= mission.chance {
		theft_caught(
			cx,
			&mission,
			city,
			popup,
			STR_ESPIONAGE_STEAL_TECH_CAUGHT,
			STR_ESPIONAGE_CAUGHT_STEALING_TECH,
		);
		return;
	}
	let victim = owner_of(cx.gs, city);
	if draw(cx.gs, PERCENT) >= THEFT_SUCCEEDS {
		if mission.owner != cx.ui.screen_player() {
			return;
		}
		let name = capital_name(cx.gs, victim);
		text(cx, 0, &name);
		let name = city_text(cx.gs, city);
		text(cx, 1, &name);
		tell(cx, popup, STR_ESPIONAGE_STEAL_TECH_FAILURE);
		return;
	}
	let found = (0..cx.gs.scenario.tech_count).any(|tech| {
		Leader::has_tech(cx.gs, victim, tech)
			&& !Leader::has_tech(cx.gs, mission.owner, tech)
			&& scenario::tech(cx.gs, tech).era != -1
	});
	if !found {
		if mission.owner != cx.ui.screen_player() {
			return;
		}
		let name = capital_name(cx.gs, victim);
		text(cx, 0, &name);
		let noun = Leader::civ_noun(cx, victim);
		text(cx, 1, &noun);
		let title = government_title(cx, mission.owner);
		text(cx, 2, &title);
		tell(cx, popup, STR_ESPIONAGE_STEAL_TECH_UNABLE);
		return;
	}
	if mission.owner == cx.ui.screen_player() {
		let name = capital_name(cx.gs, victim);
		text(cx, 0, &name);
		let noun = Leader::civ_noun(cx, victim);
		text(cx, 1, &noun);
		tell(cx, popup, STR_ESPIONAGE_STEAL_TECH_SUCCESS);
	}
	if !player_is_human(cx.gs, cx.gs.players[at(mission.owner)].id) {
		let tech = Leader::ai_pick_tech_to_steal(cx.gs, mission.owner, victim);
		if tech == -1 {
			return;
		}
		if is_multiplayer(cx.gs) {
			cx.ui
				.send_tech_achieved(cx.gs, cx.es, mission.owner, tech, 0, 1, 1);
		} else {
			Leader::tech_achieved(cx, mission.owner, tech, false, 1, true);
		}
		return;
	}
	if mission.owner != cx.ui.screen_player() {
		return;
	}
	let kept = cx.gs.players[at(victim)].era;
	cx.gs.players[at(victim)].era = cx.gs.players[at(mission.owner)].era;
	cx.ui.set_tech_tree_theft(mission.owner, victim);
	cx.gs.advisor_city = Some(city);
	cx.ui.open_advisor(cx.gs, cx.es, SCIENCE_ADVISOR);
	// The city's owner after the advisor, which the network's messages it
	// pumps may have changed; a city they ended keeps the victim's, where
	// the original reads the freed city.
	let owner = cx
		.gs
		.cities
		.get(city)
		.map_or(victim, |c| i32::from(c.owner));
	cx.gs.players[at(owner)].era = kept;
}

fn map_theft(cx: &mut Cx<'_>, popup: &mut Popup, player: i32, slot: i32) {
	let mission = mission_of(cx.gs, player, slot);
	let Some(city) = city_at(cx.gs, mission.city) else {
		return;
	};
	if draw(cx.gs, PERCENT) >= mission.chance {
		theft_caught(
			cx,
			&mission,
			city,
			popup,
			STR_ESPIONAGE_STEAL_MAP_CAUGHT,
			STR_ESPIONAGE_CAUGHT_STEALING_MAP,
		);
		return;
	}
	if draw(cx.gs, PERCENT) >= THEFT_SUCCEEDS {
		if mission.owner != cx.ui.screen_player() {
			return;
		}
		let name = capital_name(cx.gs, owner_of(cx.gs, city));
		text(cx, 0, &name);
		let name = city_text(cx.gs, city);
		text(cx, 1, &name);
		tell(cx, popup, STR_ESPIONAGE_STEAL_MAP_FAILURE);
		return;
	}
	Leader::share_map_with(cx, owner_of(cx.gs, city), mission.owner, false);
	if mission.owner != cx.ui.screen_player() {
		return;
	}
	let owner = owner_of(cx.gs, city);
	let name = capital_name(cx.gs, owner);
	text(cx, 0, &name);
	let noun = Leader::civ_noun(cx, owner);
	text(cx, 1, &noun);
	tell(cx, popup, STR_ESPIONAGE_STEAL_MAP_SUCCESS);
}

fn planting(cx: &mut Cx<'_>, popup: &mut Popup, player: i32, slot: i32) {
	let mission = mission_of(cx.gs, player, slot);
	let Some(city) = city_at(cx.gs, mission.city) else {
		return;
	};
	let victim = owner_of(cx.gs, city);
	let was_caught = cx.gs.players[at(mission.owner)].spy_planting_failed[at(victim)];
	if was_caught == 0 && draw(cx.gs, PERCENT) < mission.chance {
		let owner = owner_of(cx.gs, city);
		cx.gs.players[at(mission.owner)].spy[at(owner)] = 1;
		if let Some(capital) = city_at(cx.gs, cx.gs.players[at(owner)].capital) {
			let (x, y) = (cx.gs.cities[capital].x, cx.gs.cities[capital].y);
			Leader::reveal_tile(cx, mission.owner, i32::from(x), i32::from(y));
		}
		if mission.owner != cx.ui.screen_player() {
			return;
		}
		let name = city_text(cx.gs, city);
		text(cx, 0, &name);
		tell(cx, popup, STR_ESPIONAGE_PLANT_SPY_SUCCESS);
		return;
	}
	caught(cx, &mission, city);
	cx.gs.players[at(mission.owner)].spy_planting_failed[at(victim)] = 1;
	let owner = owner_of(cx.gs, city);
	if mission.owner == cx.ui.screen_player() {
		let name = city_text(cx.gs, city);
		text(cx, 0, &name);
		let title = Leader::leader_title(cx, owner);
		text(cx, 1, &title);
		let name = Leader::leader_name(cx, owner);
		text(cx, 2, &name);
		tell(cx, popup, STR_ESPIONAGE_PLANT_SPY_FAILURE);
	} else if owner == cx.ui.screen_player() {
		spy_texts(cx, mission.owner);
		summary(cx, STR_ESPIONAGE_CAUGHT_SPY);
	}
}

fn plans_theft(cx: &mut Cx<'_>, popup: &mut Popup, player: i32, slot: i32) {
	let mission = mission_of(cx.gs, player, slot);
	let Some(city) = city_at(cx.gs, mission.city) else {
		return;
	};
	let screen = mission.owner == cx.ui.screen_player();
	if screen {
		let owner = owner_of(cx.gs, city);
		let name = city_text(cx.gs, city);
		text(cx, 0, &name);
		let title = Leader::leader_title(cx, owner);
		text(cx, 1, &title);
		let name = Leader::leader_name(cx, owner);
		text(cx, 2, &name);
	}
	let succeeded = draw(cx.gs, PERCENT) < mission.chance;
	let exposed = if succeeded {
		if mission.owner == cx.ui.screen_player() {
			cx.es.temp_str.data_mut()[0] = 0;
			let mut pronoun = [0u8; 0x18];
			Leader::leader_pronoun(cx, owner_of(cx.gs, city), &mut pronoun, 0x18);
			text(cx, 3, until_nul(&pronoun));
			cx.es.temp_append(STR_ESPIONAGE_STEAL_PLANS_SUCCESS);
		}
		let exposed = key_exposed(cx, &mission, PLANS_EXPOSED);
		let victim = owner_of(cx.gs, city);
		if is_multiplayer(cx.gs)
			&& (player_is_human(cx.gs, cx.gs.players[at(mission.owner)].id)
				|| player_is_human(cx.gs, cx.gs.players[at(victim)].id))
		{
			cx.ui
				.send_set_history(cx.gs, cx.es, mission.owner, victim, MP_CONTACT_PLANS, 0);
		} else {
			cx.gs.players[at(mission.owner)].contact[at(victim)] |= CONTACT_PLANS;
		}
		exposed
	} else {
		if mission.owner == cx.ui.screen_player() {
			set_key(cx, STR_ESPIONAGE_STEAL_PLANS_FAILURE);
		}
		true
	};
	if exposed {
		if owner_of(cx.gs, city) == cx.ui.screen_player() {
			spy_texts(cx, mission.owner);
			summary(
				cx,
				if succeeded {
					STR_ESPIONAGE_CAUGHT_STEALING_PLANS_SUCCESS
				} else {
					STR_ESPIONAGE_CAUGHT_STEALING_PLANS
				},
			);
		}
		caught(cx, &mission, city);
	} else if owner_of(cx.gs, city) == cx.ui.screen_player() {
		summary(cx, STR_ESPIONAGE_MISSED_STEALING_PLANS);
	}
	if mission.owner == cx.ui.screen_player() {
		let key = temp_text(cx);
		tell(cx, popup, &key);
	}
}

fn propaganda(cx: &mut Cx<'_>, popup: &mut Popup, player: i32, slot: i32) {
	let mission = mission_of(cx.gs, player, slot);
	let Some(city) = city_at(cx.gs, mission.city) else {
		return;
	};
	let (x, y) = (
		i32::from(cx.gs.cities[city].x),
		i32::from(cx.gs.cities[city].y),
	);
	let mut base = -PER_UNIT * count_units_at(cx.gs, x, y, UNIT_FILTER, -1, 0, -1);
	let owner = owner_of(cx.gs, city);
	if cx.gs.cities[city].id == cx.gs.players[at(owner)].capital {
		base -= CAPITAL_PENALTY;
	}
	if City::count_improvements_with_flag(cx.gs, city, PROPAGANDA_FLAG) != 0 {
		base -= IMPROVEMENT_PENALTY;
	}
	let status = cx.gs.cities[city].status;
	if status & 2 == 2 {
		base -= STATUS_EFFECT;
	}
	if status & 1 == 1 {
		base += STATUS_EFFECT;
	}
	let spy_government = cx.gs.players[at(mission.owner)].government;
	let relations = &scenario::government(cx.gs, spy_government).relations;
	base += scenario::record(relations.as_deref(), cx.gs.players[at(owner)].government)
		.bribery_modifier;
	let mut won = 0;
	let spy_race = cx.gs.players[at(mission.owner)].race;
	for at_slot in 0..=cx.gs.cities[city].citizens.last {
		let Some(z) = cx.gs.cities[city].citizens.object(at_slot) else {
			continue;
		};
		let mut chance = mission.chance + base;
		if cx.gs.citizens[z].race == spy_race {
			chance += OWN_RACE;
		}
		chance = chance.clamp(0, PROPAGANDA_MOST);
		if draw(cx.gs, PERCENT) < chance {
			won += 1;
		}
	}
	let size = cx.gs.cities[city].population.size;
	if size == 0 || (won * 100 == i32::MIN && size == -1) {
		divide_error("Espionage::do_mission_initiate_propaganda");
	}
	let captured = (won * 100) / size >= PROPAGANDA_SHARE;
	let unhappy = |gs: &mut GameState| {
		let city_data = &mut gs.cities[city];
		city_data.propaganda_unhappy = city_data.propaganda_unhappy.max(won);
		City::recompute_happiness(gs, city);
	};
	if captured {
		Leader::acquire_city(cx, mission.owner, city, None, true, true);
		if owner_of(cx.gs, city) != mission.owner {
			unhappy(cx.gs);
		}
	} else {
		unhappy(cx.gs);
	}
	if mission.owner == cx.ui.screen_player() {
		let name = city_text(cx.gs, city);
		text(cx, 0, &name);
		let name = capital_name(cx.gs, owner_of(cx.gs, city));
		text(cx, 1, &name);
		tell(
			cx,
			popup,
			if captured {
				STR_ESPIONAGE_PROPAGANDA_SUCCESS
			} else {
				STR_ESPIONAGE_PROPAGANDA_FAILURE
			},
		);
	} else if owner_of(cx.gs, city) == cx.ui.screen_player() {
		let name = city_text(cx.gs, city);
		text(cx, 0, &name);
		summary(
			cx,
			if captured {
				STR_ESPIONAGE_MISSED_PROPAGANDA_LOST_CITY
			} else {
				STR_ESPIONAGE_MISSED_PROPAGANDA
			},
		);
	}
}

fn sabotage(cx: &mut Cx<'_>, popup: &mut Popup, player: i32, slot: i32) {
	let mission = mission_of(cx.gs, player, slot);
	let Some(city) = city_at(cx.gs, mission.city) else {
		return;
	};
	if mission.owner == cx.ui.screen_player() {
		let name = city_text(cx.gs, city);
		text(cx, 0, &name);
		let name = capital_name(cx.gs, owner_of(cx.gs, city));
		text(cx, 4, &name);
	}
	let succeeded = draw(cx.gs, PERCENT) < mission.chance;
	let exposed = if succeeded {
		if mission.owner == cx.ui.screen_player() {
			set_key(cx, STR_ESPIONAGE_SABOTAGE_SUCCESS);
			let order = cx.gs.cities[city].order;
			let id = order.id;
			let name = match order.r#type {
				ORDER_IMPROVEMENT => Some(scenario::building(cx.gs, id).name.view().to_vec()),
				ORDER_UNIT => Some(scenario::unit_type(cx.gs, id).name.view().to_vec()),
				_ => None,
			};
			if let Some(name) = name {
				text(cx, 1, &name);
			}
		}
		let exposed = key_exposed(cx, &mission, SABOTAGE_EXPOSED);
		let half = cx.gs.cities[city].shields / 2;
		let cost = City::order_cost(cx.gs, city);
		let shields = if half < cost {
			half
		} else {
			City::order_cost(cx.gs, city)
		};
		cx.gs.cities[city].shields = shields;
		exposed
	} else {
		if mission.owner == cx.ui.screen_player() {
			set_key(cx, STR_ESPIONAGE_SABOTAGE_FAILURE);
		}
		true
	};
	if exposed {
		let owner = owner_of(cx.gs, city);
		if mission.owner == cx.ui.screen_player() {
			let title = Leader::leader_title(cx, owner);
			text(cx, 2, &title);
			let name = Leader::leader_name(cx, owner);
			text(cx, 3, &name);
		} else if owner == cx.ui.screen_player() {
			spy_texts(cx, mission.owner);
			let name = city_text(cx.gs, city);
			text(cx, 3, &name);
			summary(
				cx,
				if succeeded {
					STR_ESPIONAGE_CAUGHT_SABOTAGING_SUCCESS
				} else {
					STR_ESPIONAGE_CAUGHT_SABOTAGING
				},
			);
		}
		caught(cx, &mission, city);
	} else if owner_of(cx.gs, city) == cx.ui.screen_player() {
		let name = city_text(cx.gs, city);
		text(cx, 0, &name);
		summary(cx, STR_ESPIONAGE_MISSED_SABOTAGING);
	}
	if mission.owner == cx.ui.screen_player() {
		let key = temp_text(cx);
		tell(cx, popup, &key);
	}
}

fn exposure(cx: &mut Cx<'_>, popup: &mut Popup, player: i32, slot: i32) {
	let mission = mission_of(cx.gs, player, slot);
	let city = city_at(cx.gs, mission.city);
	let own = city_at(cx.gs, cx.gs.players[at(mission.owner)].capital);
	let (Some(city), Some(own)) = (city, own) else {
		return;
	};
	if mission.owner == cx.ui.screen_player() {
		let owner = owner_of(cx.gs, city);
		let name = city_text(cx.gs, own);
		text(cx, 0, &name);
		let title = Leader::leader_title(cx, owner);
		text(cx, 1, &title);
		let name = Leader::leader_name(cx, owner);
		text(cx, 2, &name);
	}
	let failed = draw(cx.gs, PERCENT) >= mission.chance;
	let victim = owner_of(cx.gs, city);
	let has_spy = cx.gs.players[at(victim)].spy[at(mission.owner)] != 0;
	let succeeded = has_spy && !failed;
	let exposed = if succeeded {
		if mission.owner == cx.ui.screen_player() {
			set_key(cx, STR_ESPIONAGE_EXPOSE_SPY_SUCCESS);
		}
		let exposed = key_exposed(cx, &mission, EXPOSURE_EXPOSED);
		cx.gs.players[at(victim)].spy[at(mission.owner)] = 0;
		exposed
	} else {
		if mission.owner == cx.ui.screen_player() {
			set_key(cx, STR_ESPIONAGE_EXPOSE_SPY_FAILURE);
		}
		true
	};
	if exposed {
		if owner_of(cx.gs, city) == cx.ui.screen_player() {
			spy_texts(cx, mission.owner);
			let name = city_text(cx.gs, own);
			text(cx, 3, &name);
			summary(
				cx,
				if succeeded {
					STR_ESPIONAGE_CAUGHT_EXPOSING_SPY_SUCCESS
				} else {
					STR_ESPIONAGE_CAUGHT_EXPOSING_SPY
				},
			);
		}
		caught(cx, &mission, city);
	} else if owner_of(cx.gs, city) == cx.ui.screen_player() {
		let name = city_text(cx.gs, own);
		text(cx, 0, &name);
		summary(cx, STR_ESPIONAGE_MISSED_EXPOSING_SPY);
	}
	if mission.owner == cx.ui.screen_player() {
		let key = temp_text(cx);
		tell(cx, popup, &key);
	}
}

impl Leader {
	pub fn establish_embassy(cx: &mut Cx<'_>, player: i32, other: i32) -> bool {
		cx.gs.players[at(player)].embassy[at(other)] = 1;
		let Some(capital) = city_at(cx.gs, cx.gs.players[at(other)].capital) else {
			return false;
		};
		let (x, y) = (
			i32::from(cx.gs.cities[capital].x),
			i32::from(cx.gs.cities[capital].y),
		);
		reveal_around(cx, player, x, y, |map, mut x, mut y| {
			let wraps = map.wrap_flags;
			if wraps & Civ3World::WRAPS_X != 0 {
				x = if x < 0 {
					x + map.width
				} else if x >= map.width {
					x - map.width
				} else {
					x
				};
			}
			if wraps & Civ3World::WRAPS_Y != 0 {
				y = if y < 0 {
					y + map.height
				} else if y >= map.height {
					y - map.height
				} else {
					y
				};
			}
			(x, y)
		});
		true
	}

	/// The victim's count of spies caught; a spy (`by_spy`, of kind 2) is
	/// lost in it; an AI victim declares war where its slot
	/// ai_is_pissed_off_at returns true.
	pub fn international_incident_by(cx: &mut Cx<'_>, player: i32, spy: i32, by_spy: bool) {
		let victim = player;
		let id = cx.gs.players[at(victim)].id;
		cx.gs.players[at(victim)].relations[at(spy)][Leader::SPIES_CAUGHT as usize] += 1;
		if by_spy {
			cx.gs.players[at(spy)].spy[at(id)] = 0;
		}
		if cx.gs.game.human_players & bit(id) != 0 {
			return;
		}
		if Leader::ai_is_pissed_off_at(cx.gs, victim, spy) {
			Leader::declare_war(cx, victim, spy, 0);
		}
	}
}
