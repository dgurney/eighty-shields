//! Espionage mission outcomes, embassy establishment, and spy capture
//! handling.

use civ3_base::string;
use civ3_base::text::until_nul;
use civ3_base::x86::{bit, divide_error};
use civ3_engine::graphics::snippets::text_param_string;

use crate::city::{City, CityRef};
use crate::diplomacy::espionage_missions::{city_name, record_of};
use crate::interface::{NoticeAction, Popup, PopupEnd, PopupKind, PopupPicture};
use crate::map::Map;
use crate::map::map::neighbor_offset;
use crate::map::occupancy::count_units_at;
use crate::net::multiplayer::is_multiplayer;
use crate::player::player_names::leader_title;
use crate::player::{Espionage, Player};
use crate::state::game::player_is_human;
use crate::state::{Cx, GameState, scenario};

string!(str_espionage_caught_exposing_spy = b"ESPIONAGE_CAUGHT_EXPOSING_MOLE");
string!(str_espionage_caught_exposing_spy_success = b"ESPIONAGE_CAUGHT_EXPOSING_MOLE_SUCCESS");
string!(str_espionage_caught_sabotaging = b"ESPIONAGE_CAUGHT_SABOTAGING");
string!(str_espionage_caught_sabotaging_success = b"ESPIONAGE_CAUGHT_SABOTAGING_SUCCESS");
string!(str_espionage_caught_spy = b"ESPIONAGE_CAUGHT_MOLE");
string!(str_espionage_caught_stealing_map = b"ESPIONAGE_CAUGHT_STEALING_MAP");
string!(str_espionage_caught_stealing_plans = b"ESPIONAGE_CAUGHT_STEALING_PLANS");
string!(str_espionage_caught_stealing_plans_success = b"ESPIONAGE_CAUGHT_STEALING_PLANS_SUCCESS");
string!(str_espionage_caught_stealing_tech = b"ESPIONAGE_CAUGHT_STEALING_TECH");
string!(str_espionage_embassy_success = b"ESPIONAGE_MISSION_ESTABLISH_EMBASSY_SUCCESS");
string!(str_espionage_expose_spy_failure = b"ESPIONAGE_MISSION_EXPOSE_MOLE_FAILURE");
string!(str_espionage_expose_spy_success = b"ESPIONAGE_MISSION_EXPOSE_MOLE_SUCCESS");
string!(str_espionage_exposed = b"_EXPOSED");
string!(str_espionage_foreign_embassy = b"ESPIONAGE_FOREIGN_EMBASSY_ESTABLISHED");
string!(str_espionage_investigation_success = b"ESPIONAGE_MISSION_INVESTIGATE_CITY_SUCCESS");
string!(str_espionage_missed_exposing_spy = b"ESPIONAGE_MISSED_EXPOSING_MOLE");
string!(str_espionage_missed_propaganda = b"ESPIONAGE_MISSED_PROPAGANDA");
string!(str_espionage_missed_propaganda_lost_city = b"ESPIONAGE_MISSED_PROPAGANDA_LOST_CITY");
string!(str_espionage_missed_sabotaging = b"ESPIONAGE_MISSED_SABOTAGING");
string!(str_espionage_missed_stealing_plans = b"ESPIONAGE_MISSED_STEALING_PLANS");
string!(str_espionage_plant_spy_failure = b"ESPIONAGE_MISSION_PLANT_MOLE_FAILURE");
string!(str_espionage_plant_spy_success = b"ESPIONAGE_MISSION_PLANT_MOLE_SUCCESS");
string!(str_espionage_propaganda_failure = b"ESPIONAGE_MISSION_INITIATE_PROPAGANDA_FAILURE");
string!(str_espionage_propaganda_success = b"ESPIONAGE_MISSION_INITIATE_PROPAGANDA_SUCCESS");
string!(str_espionage_sabotage_failure = b"ESPIONAGE_MISSION_SABOTAGE_PRODUCTION_FAILURE");
string!(str_espionage_sabotage_success = b"ESPIONAGE_MISSION_SABOTAGE_PRODUCTION_SUCCESS");
string!(str_espionage_steal_map_caught = b"ESPIONAGE_MISSION_STEAL_WORLD_MAP_FAILURE_CAUGHT");
string!(str_espionage_steal_map_failure = b"ESPIONAGE_MISSION_STEAL_WORLD_MAP_FAILURE");
string!(str_espionage_steal_map_success = b"ESPIONAGE_MISSION_STEAL_WORLD_MAP_SUCCESS");
string!(str_espionage_steal_plans_failure = b"ESPIONAGE_MISSION_STEAL_PLANS_FAILURE");
string!(str_espionage_steal_plans_success = b"ESPIONAGE_MISSION_STEAL_PLANS_SUCCESS");
string!(str_espionage_steal_tech_caught = b"ESPIONAGE_MISSION_STEAL_TECH_FAILURE_CAUGHT");
string!(str_espionage_steal_tech_failure = b"ESPIONAGE_MISSION_STEAL_TECH_FAILURE");
string!(str_espionage_steal_tech_success = b"ESPIONAGE_MISSION_STEAL_TECH_SUCCESS");
string!(str_espionage_steal_tech_unable = b"ESPIONAGE_MISSION_STEAL_TECH_UNABLE");

const none: u32 = 0xFFFF_FFFF;
const embassy_picture_kind: i32 = 2;
// The draws: of 100 against the chance, and the second's thresholds.
const percent: u32 = 100;
const theft_succeeds: i32 = 80;
const plans_exposed: i32 = 10;
const sabotage_exposed: i32 = 20;
const exposure_exposed: i32 = 10;
// The tiles that an investigation and an embassy reveal (neighbor_offset's
// first 21) around a city.
const revealed: i32 = 21;
// The kind of espionage object whose capture loses its spy in the victim.
const kind_spy: i32 = 2;
// The contact bit that stolen plans set (the other's units seen [guess]),
// and the network's kind of that change.
const contact_plans: u32 = 0x40;
const mp_contact_plans: i32 = 0x40;
// Propaganda: what each unit in the city, the capital and an improvement
// of flag 0x80 take off the chance, what the city's status 2 takes off and
// status 1 adds, what a citizen of the spy's race adds, the chance's most,
// and the share of the citizens it must win.
const per_unit: i32 = 5;
const capital_penalty: i32 = 40;
const improvement_penalty: i32 = 20;
const status_effect: i32 = 10;
const own_race: i32 = 20;
const propaganda_most: i32 = 95;
const propaganda_share: i32 = 75;
const unit_filter: u32 = 4;
const propaganda_flag: u32 = 0x80;
// The science advisor, on which a person chooses the tech it steals.
const science_advisor: i32 = 5;
// The relation of spies caught.
const relation_spies_caught: u32 = 4;
// The labels that a theft gives a person's science advisor.
const order_improvement: i32 = 1;
const order_unit: i32 = 2;

fn at(i: i32) -> usize {
	i as usize
}

fn city_at(gs: &GameState, id: i32) -> Option<CityRef> {
	gs.city_list.object(id)
}

/// The name of player q's capital; where it has none the original reads it
/// of no city.
fn capital_name(gs: &GameState, q: i32) -> Vec<u8> {
	city_name(gs, city_at(gs, gs.players[at(q)].capital))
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
	text_param_string(cx.es, index, s, none as i32, none as i32);
}

fn government_title(cx: &mut Cx<'_>, q: i32) -> Vec<u8> {
	let government = cx.gs.players[at(q)].government;
	let gender = Player::leader_gender(cx.gs, q);
	leader_title(cx, government, gender).to_vec()
}

fn tell(cx: &mut Cx<'_>, popup: &mut Popup, key: &[u8]) {
	popup.text(cx, key, none as i32, None, 0);
	popup.show(cx);
}

fn summary(cx: &mut Cx<'_>, key: &[u8]) {
	cx.ui.notice(cx.gs, cx.es, key, NoticeAction::none);
}

/// The spy's leader as the victim learns of it: the title, name and noun.
fn spy_texts(cx: &mut Cx<'_>, spy: i32) {
	let title = government_title(cx, spy);
	text(cx, 0, &title);
	let name = Player::leader_name(cx, spy);
	text(cx, 1, &name);
	let noun = Player::civ_noun(cx, spy);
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
fn caught(cx: &mut Cx<'_>, e: &Mission, city: CityRef) {
	let victim = owner_of(cx.gs, city);
	Player::spy_caught(cx, victim, e.owner, e.kind == kind_spy);
}

/// The thefts of a tech and of the world map caught: the incident, then the
/// spy's person told on the screen of the capital, the city, the victim's
/// leader's title and name, or the victim's person told in the log.
fn theft_caught(
	cx: &mut Cx<'_>,
	e: &Mission,
	city: CityRef,
	popup: &mut Popup,
	told: &[u8],
	logged: &[u8],
) {
	caught(cx, e, city);
	let owner = owner_of(cx.gs, city);
	if e.owner == cx.ui.screen_player() {
		let name = capital_name(cx.gs, owner);
		text(cx, 0, &name);
		let name = city_text(cx.gs, city);
		text(cx, 1, &name);
		let title = Player::leader_title(cx, owner);
		text(cx, 2, &title);
		let name = Player::leader_name(cx, owner);
		text(cx, 3, &name);
		tell(cx, popup, told);
	} else if owner == cx.ui.screen_player() {
		spy_texts(cx, e.owner);
		summary(cx, logged);
	}
}

fn reveal_around(
	cx: &mut Cx<'_>,
	p: i32,
	x: i32,
	y: i32,
	dx: &mut i32,
	dy: &mut i32,
	wrap: impl Fn(&Map, i32, i32) -> (i32, i32),
) {
	for n in 0..revealed {
		neighbor_offset(n, dx, dy);
		let map = &cx.gs.scenario.map;
		let (nx, ny) = wrap(map, x + *dx, y + *dy);
		if nx < 0 || nx >= map.width || ny < 0 || ny >= map.height {
			continue;
		}
		Player::reveal_tile(cx, p, nx, ny);
	}
}

/// The thefts' and the sabotage's key, the expose's suffix, and the
/// exposure's draw: the second key a success may end with.
fn key_exposed(cx: &mut Cx<'_>, e: &Mission, below: i32, exposed: &mut bool) {
	*exposed = draw(cx.gs, percent) < below;
	if *exposed && e.owner == cx.ui.screen_player() {
		cx.es.temp_append(str_espionage_exposed.get());
	}
}

fn temp_text(cx: &Cx<'_>) -> Vec<u8> {
	cx.es.temp_str.view().to_vec()
}

impl Espionage {
	/// Embassies both ways. The spy's person sees the city on a popup of
	/// its own with the embassy's picture, then the city; the other's is
	/// told in the log. A failure is silent.
	pub fn establish_embassy(cx: &mut Cx<'_>, player: i32, slot: i32) {
		let e = mission_of(cx.gs, player, slot);
		let Some(city) = city_at(cx.gs, e.city) else {
			return;
		};
		if draw(cx.gs, percent) >= e.chance {
			return;
		}
		let owner = owner_of(cx.gs, city);
		Player::establish_embassy(cx, e.owner, owner);
		let owner = owner_of(cx.gs, city);
		Player::establish_embassy(cx, owner, e.owner);
		if e.owner == cx.ui.screen_player() {
			let mut popup = Popup::new(cx, PopupKind::own);
			let title = government_title(cx, e.owner);
			text(cx, 0, &title);
			let adjective = Player::civ_adjective(cx.gs, owner_of(cx.gs, city));
			text(cx, 1, &adjective);
			let most = cx.gs.scenario.rules.city_level_max_size;
			let size = cx.gs.cities[city].population.size;
			let level = if size > most[1] {
				2
			} else if size > most[0] {
				1
			} else {
				0
			};
			let name = cx.gs.scenario.rules.city_level_names[level].view().to_vec();
			text(cx, 2, &name);
			let name = city_text(cx.gs, city);
			text(cx, 3, &name);
			popup.text(cx, str_espionage_embassy_success.get(), -1, None, 0);
			popup.picture(cx, PopupPicture::embassy, 0, embassy_picture_kind);
			popup.show(cx);
			City::zoom_to(cx, city, 0);
			popup.end(cx, PopupEnd::destroy);
			popup.release(cx);
			return;
		}
		let owner = owner_of(cx.gs, city);
		if owner != cx.ui.screen_player() {
			return;
		}
		let title = government_title(cx, owner);
		text(cx, 0, &title);
		let name = Player::leader_name(cx, e.owner);
		text(cx, 1, &name);
		let noun = Player::civ_noun(cx, e.owner);
		text(cx, 2, &noun);
		summary(cx, str_espionage_foreign_embassy.get());
	}

	/// The 21 tiles around the city revealed to the spy; its person sees the
	/// city. A failure is silent.
	pub fn investigate_city(cx: &mut Cx<'_>, player: i32, slot: i32) {
		let mut popup = Popup::new(cx, PopupKind::shared);
		investigation(cx, &mut popup, player, slot);
		popup.release(cx);
	}

	/// At a second draw under 80 a tech the city's owner knows and the spy
	/// does not (one whose era is not -1): an AI takes the one it values
	/// most (player_best_tech_from), a person on the screen picks it on the
	/// science advisor, which offers the techs of the victim's era as the
	/// spy's. Without one, the spy's person is told it was unable.
	pub fn steal_tech(cx: &mut Cx<'_>, player: i32, slot: i32) {
		let mut popup = Popup::new(cx, PopupKind::shared);
		tech_theft(cx, &mut popup, player, slot);
		popup.release(cx);
	}

	/// At a second draw under 80 the city's owner's map revealed to the spy.
	pub fn steal_world_map(cx: &mut Cx<'_>, player: i32, slot: i32) {
		let mut popup = Popup::new(cx, PopupKind::shared);
		map_theft(cx, &mut popup, player, slot);
		popup.release(cx);
	}

	/// A spy planted (the owner's capital revealed to it), unless one was
	/// caught there before (unknown_d90, which the player's turn clears at
	/// one draw in 3): then, as on a failure, the incident and unknown_d90
	/// set.
	pub fn plant_spy(cx: &mut Cx<'_>, player: i32, slot: i32) {
		let mut popup = Popup::new(cx, PopupKind::shared);
		planting(cx, &mut popup, player, slot);
		popup.release(cx);
	}

	/// A success shows the spy the city's owner's units (contact bit 0x40,
	/// which a network game sends where a person is either), and is exposed
	/// at a second draw under 10; a failure is always exposed. Exposed, the
	/// incident; the victim's person told in the log either way. The spy's
	/// person is told on the screen, the key built in temp_str.
	pub fn steal_plans(cx: &mut Cx<'_>, player: i32, slot: i32) {
		let mut popup = Popup::new(cx, PopupKind::shared);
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
	pub fn spread_propaganda(cx: &mut Cx<'_>, player: i32, slot: i32) {
		let mut popup = Popup::new(cx, PopupKind::shared);
		propaganda(cx, &mut popup, player, slot);
		popup.release(cx);
	}

	/// A success halves the city's shields, but no further than the cost of
	/// its order (city_order_cost, asked again where that is less), and is
	/// exposed at a second draw under 20; a failure is always exposed. The
	/// spy's person learns what the city built.
	pub fn sabotage_production(cx: &mut Cx<'_>, player: i32, slot: i32) {
		let mut popup = Popup::new(cx, PopupKind::shared);
		sabotage(cx, &mut popup, player, slot);
		popup.release(cx);
	}

	/// Where the city's owner has a spy in the spy's player, a success loses
	/// it and is exposed at a second draw under 10; a failure, or no spy, is
	/// always exposed. Nothing without the spy's own capital.
	pub fn expose_spy(cx: &mut Cx<'_>, player: i32, slot: i32) {
		let mut popup = Popup::new(cx, PopupKind::shared);
		exposure(cx, &mut popup, player, slot);
		popup.release(cx);
	}
}

fn investigation(cx: &mut Cx<'_>, popup: &mut Popup, player: i32, slot: i32) {
	let mut result_storage = 0;
	let mut result_value = 0;
	let e = mission_of(cx.gs, player, slot);
	let Some(city) = city_at(cx.gs, e.city) else {
		return;
	};
	if draw(cx.gs, percent) >= e.chance {
		return;
	}
	let (x, y) = (
		i32::from(cx.gs.cities[city].x),
		i32::from(cx.gs.cities[city].y),
	);
	reveal_around(
		cx,
		e.owner,
		x,
		y,
		&mut result_storage,
		&mut result_value,
		|map, x, y| {
			let nx = map.wrap_x(x);
			(nx, map.wrap_y(y))
		},
	);
	if e.owner != cx.ui.screen_player() {
		return;
	}
	let name = capital_name(cx.gs, owner_of(cx.gs, city));
	text(cx, 0, &name);
	let name = city_text(cx.gs, city);
	text(cx, 1, &name);
	tell(cx, popup, str_espionage_investigation_success.get());
	City::zoom_to(cx, city, 0);
}

fn tech_theft(cx: &mut Cx<'_>, popup: &mut Popup, player: i32, slot: i32) {
	let e = mission_of(cx.gs, player, slot);
	let Some(city) = city_at(cx.gs, e.city) else {
		return;
	};
	if draw(cx.gs, percent) >= e.chance {
		theft_caught(
			cx,
			&e,
			city,
			popup,
			str_espionage_steal_tech_caught.get(),
			str_espionage_caught_stealing_tech.get(),
		);
		return;
	}
	let victim = owner_of(cx.gs, city);
	if draw(cx.gs, percent) >= theft_succeeds {
		if e.owner != cx.ui.screen_player() {
			return;
		}
		let name = capital_name(cx.gs, victim);
		text(cx, 0, &name);
		let name = city_text(cx.gs, city);
		text(cx, 1, &name);
		tell(cx, popup, str_espionage_steal_tech_failure.get());
		return;
	}
	let mut found = false;
	let techs = cx.gs.scenario.tech_count;
	let mut t = 0;
	while t < techs && !found {
		let tech = t;
		t += 1;
		if !Player::has_tech(cx.gs, victim, tech) {
			continue;
		}
		if Player::has_tech(cx.gs, e.owner, tech) {
			continue;
		}
		if scenario::tech(cx.gs, tech).era != -1 {
			found = true;
		}
	}
	if !found {
		if e.owner != cx.ui.screen_player() {
			return;
		}
		let name = capital_name(cx.gs, victim);
		text(cx, 0, &name);
		let noun = Player::civ_noun(cx, victim);
		text(cx, 1, &noun);
		let title = government_title(cx, e.owner);
		text(cx, 2, &title);
		tell(cx, popup, str_espionage_steal_tech_unable.get());
		return;
	}
	if e.owner == cx.ui.screen_player() {
		let name = capital_name(cx.gs, victim);
		text(cx, 0, &name);
		let noun = Player::civ_noun(cx, victim);
		text(cx, 1, &noun);
		tell(cx, popup, str_espionage_steal_tech_success.get());
	}
	if !player_is_human(cx.gs, cx.gs.players[at(e.owner)].id) {
		let tech = Player::best_tech_from(cx.gs, e.owner, victim);
		if tech == -1 {
			return;
		}
		if is_multiplayer(cx.gs) {
			cx.ui
				.unlock_technology(cx.gs, cx.es, e.owner, tech, 0, 1, 1);
		} else {
			Player::unlock_technology(cx, e.owner, tech, 0, 1, 1);
		}
		return;
	}
	if e.owner != cx.ui.screen_player() {
		return;
	}
	let kept = cx.gs.players[at(victim)].era;
	cx.gs.players[at(victim)].era = cx.gs.players[at(e.owner)].era;
	cx.ui.set_tech_tree_theft(e.owner, victim);
	cx.gs.advisor_city = Some(city);
	cx.ui.open_advisor(cx.gs, cx.es, science_advisor);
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
	let e = mission_of(cx.gs, player, slot);
	let Some(city) = city_at(cx.gs, e.city) else {
		return;
	};
	if draw(cx.gs, percent) >= e.chance {
		theft_caught(
			cx,
			&e,
			city,
			popup,
			str_espionage_steal_map_caught.get(),
			str_espionage_caught_stealing_map.get(),
		);
		return;
	}
	if draw(cx.gs, percent) >= theft_succeeds {
		if e.owner != cx.ui.screen_player() {
			return;
		}
		let name = capital_name(cx.gs, owner_of(cx.gs, city));
		text(cx, 0, &name);
		let name = city_text(cx.gs, city);
		text(cx, 1, &name);
		tell(cx, popup, str_espionage_steal_map_failure.get());
		return;
	}
	Player::reveal_map(cx, owner_of(cx.gs, city), e.owner, false);
	if e.owner != cx.ui.screen_player() {
		return;
	}
	let owner = owner_of(cx.gs, city);
	let name = capital_name(cx.gs, owner);
	text(cx, 0, &name);
	let noun = Player::civ_noun(cx, owner);
	text(cx, 1, &noun);
	tell(cx, popup, str_espionage_steal_map_success.get());
}

fn planting(cx: &mut Cx<'_>, popup: &mut Popup, player: i32, slot: i32) {
	let e = mission_of(cx.gs, player, slot);
	let Some(city) = city_at(cx.gs, e.city) else {
		return;
	};
	let victim = owner_of(cx.gs, city);
	let was_caught = cx.gs.players[at(e.owner)].unknown_d90[at(victim)];
	if was_caught == 0 && draw(cx.gs, percent) < e.chance {
		let owner = owner_of(cx.gs, city);
		cx.gs.players[at(e.owner)].spy[at(owner)] = 1;
		if let Some(capital) = city_at(cx.gs, cx.gs.players[at(owner)].capital) {
			let (x, y) = (cx.gs.cities[capital].x, cx.gs.cities[capital].y);
			Player::reveal_tile(cx, e.owner, i32::from(x), i32::from(y));
		}
		if e.owner != cx.ui.screen_player() {
			return;
		}
		let name = city_text(cx.gs, city);
		text(cx, 0, &name);
		tell(cx, popup, str_espionage_plant_spy_success.get());
		return;
	}
	caught(cx, &e, city);
	cx.gs.players[at(e.owner)].unknown_d90[at(victim)] = 1;
	let owner = owner_of(cx.gs, city);
	if e.owner == cx.ui.screen_player() {
		let name = city_text(cx.gs, city);
		text(cx, 0, &name);
		let title = Player::leader_title(cx, owner);
		text(cx, 1, &title);
		let name = Player::leader_name(cx, owner);
		text(cx, 2, &name);
		tell(cx, popup, str_espionage_plant_spy_failure.get());
	} else if owner == cx.ui.screen_player() {
		spy_texts(cx, e.owner);
		summary(cx, str_espionage_caught_spy.get());
	}
}

fn plans_theft(cx: &mut Cx<'_>, popup: &mut Popup, player: i32, slot: i32) {
	let e = mission_of(cx.gs, player, slot);
	let Some(city) = city_at(cx.gs, e.city) else {
		return;
	};
	let screen = e.owner == cx.ui.screen_player();
	if screen {
		let owner = owner_of(cx.gs, city);
		let name = city_text(cx.gs, city);
		text(cx, 0, &name);
		let title = Player::leader_title(cx, owner);
		text(cx, 1, &title);
		let name = Player::leader_name(cx, owner);
		text(cx, 2, &name);
	}
	let succeeded = draw(cx.gs, percent) < e.chance;
	let mut exposed = true;
	if succeeded {
		if e.owner == cx.ui.screen_player() {
			cx.es.temp_str.data_mut()[0] = 0;
			let mut pronoun = [0u8; 0x18];
			Player::leader_pronoun(cx, owner_of(cx.gs, city), &mut pronoun, 0x18);
			text(cx, 3, until_nul(&pronoun));
			cx.es.temp_append(str_espionage_steal_plans_success.get());
		}
		key_exposed(cx, &e, plans_exposed, &mut exposed);
		let victim = owner_of(cx.gs, city);
		if is_multiplayer(cx.gs)
			&& (player_is_human(cx.gs, cx.gs.players[at(e.owner)].id)
				|| player_is_human(cx.gs, cx.gs.players[at(victim)].id))
		{
			cx.ui
				.send_diplomacy(cx.gs, cx.es, e.owner, victim, mp_contact_plans, 0);
		} else {
			cx.gs.players[at(e.owner)].contact[at(victim)] |= contact_plans;
		}
	} else if e.owner == cx.ui.screen_player() {
		set_key(cx, str_espionage_steal_plans_failure.get());
	}
	if exposed {
		if owner_of(cx.gs, city) == cx.ui.screen_player() {
			spy_texts(cx, e.owner);
			summary(
				cx,
				if succeeded {
					str_espionage_caught_stealing_plans_success.get()
				} else {
					str_espionage_caught_stealing_plans.get()
				},
			);
		}
		caught(cx, &e, city);
	} else if owner_of(cx.gs, city) == cx.ui.screen_player() {
		summary(cx, str_espionage_missed_stealing_plans.get());
	}
	if e.owner == cx.ui.screen_player() {
		let key = temp_text(cx);
		tell(cx, popup, &key);
	}
}

fn propaganda(cx: &mut Cx<'_>, popup: &mut Popup, player: i32, slot: i32) {
	let e = mission_of(cx.gs, player, slot);
	let Some(city) = city_at(cx.gs, e.city) else {
		return;
	};
	let (x, y) = (
		i32::from(cx.gs.cities[city].x),
		i32::from(cx.gs.cities[city].y),
	);
	let mut base = -per_unit * count_units_at(cx.gs, x, y, unit_filter, -1, 0, -1);
	let owner = owner_of(cx.gs, city);
	if cx.gs.cities[city].id == cx.gs.players[at(owner)].capital {
		base -= capital_penalty;
	}
	if City::count_improvements_with_flag(cx.gs, city, propaganda_flag) as u32 != 0 {
		base -= improvement_penalty;
	}
	let status = cx.gs.cities[city].status;
	if status & 2 == 2 {
		base -= status_effect;
	}
	if status & 1 == 1 {
		base += status_effect;
	}
	let spy_government = cx.gs.players[at(e.owner)].government;
	let relations = &scenario::government(cx.gs, spy_government).relations;
	base += scenario::record(relations, cx.gs.players[at(owner)].government).bribery_modifier;
	let mut won = 0;
	let spy_race = cx.gs.players[at(e.owner)].race;
	let mut i = 0;
	while i <= cx.gs.cities[city].citizens.last {
		let at_slot = i;
		i += 1;
		let Some(z) = cx.gs.cities[city].citizens.object(at_slot) else {
			continue;
		};
		let mut chance = e.chance + base;
		if cx.gs.citizens[z].race == spy_race {
			chance += own_race;
		}
		chance = chance.clamp(0, propaganda_most);
		if draw(cx.gs, percent) < chance {
			won += 1;
		}
	}
	let size = cx.gs.cities[city].population.size;
	if size == 0 || (won * 100 == i32::MIN && size == -1) {
		divide_error("Espionage::spread_propaganda");
	}
	let captured = (won * 100) / size >= propaganda_share;
	let unhappy = |gs: &mut GameState| {
		let c = &mut gs.cities[city];
		c.propaganda_unhappy = c.propaganda_unhappy.max(won);
		City::recompute_happiness(gs, city);
	};
	if captured {
		Player::capture_city(cx, e.owner, city, None, true, true);
		if owner_of(cx.gs, city) != e.owner {
			unhappy(cx.gs);
		}
	} else {
		unhappy(cx.gs);
	}
	if e.owner == cx.ui.screen_player() {
		let name = city_text(cx.gs, city);
		text(cx, 0, &name);
		let name = capital_name(cx.gs, owner_of(cx.gs, city));
		text(cx, 1, &name);
		tell(
			cx,
			popup,
			if captured {
				str_espionage_propaganda_success.get()
			} else {
				str_espionage_propaganda_failure.get()
			},
		);
	} else if owner_of(cx.gs, city) == cx.ui.screen_player() {
		let name = city_text(cx.gs, city);
		text(cx, 0, &name);
		summary(
			cx,
			if captured {
				str_espionage_missed_propaganda_lost_city.get()
			} else {
				str_espionage_missed_propaganda.get()
			},
		);
	}
}

fn sabotage(cx: &mut Cx<'_>, popup: &mut Popup, player: i32, slot: i32) {
	let e = mission_of(cx.gs, player, slot);
	let Some(city) = city_at(cx.gs, e.city) else {
		return;
	};
	if e.owner == cx.ui.screen_player() {
		let name = city_text(cx.gs, city);
		text(cx, 0, &name);
		let name = capital_name(cx.gs, owner_of(cx.gs, city));
		text(cx, 4, &name);
	}
	let succeeded = draw(cx.gs, percent) < e.chance;
	let mut exposed = true;
	if succeeded {
		if e.owner == cx.ui.screen_player() {
			set_key(cx, str_espionage_sabotage_success.get());
			let order = cx.gs.cities[city].order;
			let id = order.id;
			if order.r#type == order_improvement {
				let name = scenario::building(cx.gs, id).name.view().to_vec();
				text(cx, 1, &name);
			} else if order.r#type == order_unit {
				let name = scenario::unit_type(cx.gs, id).name.view().to_vec();
				text(cx, 1, &name);
			}
		}
		key_exposed(cx, &e, sabotage_exposed, &mut exposed);
		let half = cx.gs.cities[city].shields / 2;
		let cost = City::order_cost(cx.gs, city);
		let shields = if half < cost {
			half
		} else {
			City::order_cost(cx.gs, city)
		};
		cx.gs.cities[city].shields = shields;
	} else if e.owner == cx.ui.screen_player() {
		set_key(cx, str_espionage_sabotage_failure.get());
	}
	if exposed {
		let owner = owner_of(cx.gs, city);
		if e.owner == cx.ui.screen_player() {
			let title = Player::leader_title(cx, owner);
			text(cx, 2, &title);
			let name = Player::leader_name(cx, owner);
			text(cx, 3, &name);
		} else if owner == cx.ui.screen_player() {
			spy_texts(cx, e.owner);
			let name = city_text(cx.gs, city);
			text(cx, 3, &name);
			summary(
				cx,
				if succeeded {
					str_espionage_caught_sabotaging_success.get()
				} else {
					str_espionage_caught_sabotaging.get()
				},
			);
		}
		caught(cx, &e, city);
	} else if owner_of(cx.gs, city) == cx.ui.screen_player() {
		let name = city_text(cx.gs, city);
		text(cx, 0, &name);
		summary(cx, str_espionage_missed_sabotaging.get());
	}
	if e.owner == cx.ui.screen_player() {
		let key = temp_text(cx);
		tell(cx, popup, &key);
	}
}

fn exposure(cx: &mut Cx<'_>, popup: &mut Popup, player: i32, slot: i32) {
	let e = mission_of(cx.gs, player, slot);
	let city = city_at(cx.gs, e.city);
	let own = city_at(cx.gs, cx.gs.players[at(e.owner)].capital);
	let (Some(city), Some(own)) = (city, own) else {
		return;
	};
	if e.owner == cx.ui.screen_player() {
		let owner = owner_of(cx.gs, city);
		let name = city_text(cx.gs, own);
		text(cx, 0, &name);
		let title = Player::leader_title(cx, owner);
		text(cx, 1, &title);
		let name = Player::leader_name(cx, owner);
		text(cx, 2, &name);
	}
	let failed = draw(cx.gs, percent) >= e.chance;
	let victim = owner_of(cx.gs, city);
	let has_spy = cx.gs.players[at(victim)].spy[at(e.owner)] != 0;
	let succeeded = has_spy && !failed;
	let mut exposed = true;
	if succeeded {
		if e.owner == cx.ui.screen_player() {
			set_key(cx, str_espionage_expose_spy_success.get());
		}
		key_exposed(cx, &e, exposure_exposed, &mut exposed);
		cx.gs.players[at(victim)].spy[at(e.owner)] = 0;
	} else if e.owner == cx.ui.screen_player() {
		set_key(cx, str_espionage_expose_spy_failure.get());
	}
	if exposed {
		if owner_of(cx.gs, city) == cx.ui.screen_player() {
			spy_texts(cx, e.owner);
			let name = city_text(cx.gs, own);
			text(cx, 3, &name);
			summary(
				cx,
				if succeeded {
					str_espionage_caught_exposing_spy_success.get()
				} else {
					str_espionage_caught_exposing_spy.get()
				},
			);
		}
		caught(cx, &e, city);
	} else if owner_of(cx.gs, city) == cx.ui.screen_player() {
		let name = city_text(cx.gs, own);
		text(cx, 0, &name);
		summary(cx, str_espionage_missed_exposing_spy.get());
	}
	if e.owner == cx.ui.screen_player() {
		let key = temp_text(cx);
		tell(cx, popup, &key);
	}
}

impl Player {
	pub fn establish_embassy(cx: &mut Cx<'_>, player: i32, q: i32) -> bool {
		let mut dx_storage = 0;
		let mut dy_storage = 0;
		cx.gs.players[at(player)].embassy[at(q)] = 1;
		let Some(capital) = city_at(cx.gs, cx.gs.players[at(q)].capital) else {
			return false;
		};
		let (x, y) = (
			i32::from(cx.gs.cities[capital].x),
			i32::from(cx.gs.cities[capital].y),
		);
		reveal_around(
			cx,
			player,
			x,
			y,
			&mut dx_storage,
			&mut dy_storage,
			|map, mut x, mut y| {
				let wraps = map.wrap_flags;
				if wraps & Map::wraps_x != 0 {
					x = if x < 0 {
						x + map.width
					} else if x >= map.width {
						x - map.width
					} else {
						x
					};
				}
				if wraps & Map::wraps_y != 0 {
					y = if y < 0 {
						y + map.height
					} else if y >= map.height {
						y - map.height
					} else {
						y
					};
				}
				(x, y)
			},
		);
		true
	}

	/// The victim's count of spies caught; a spy (`by_spy`, of kind 2) is
	/// lost in it; an AI victim declares war where its slot
	/// roll_to_declare_war says.
	pub fn spy_caught(cx: &mut Cx<'_>, player: i32, spy: i32, by_spy: bool) {
		let victim = player;
		let id = cx.gs.players[at(victim)].id;
		cx.gs.players[at(victim)].relations[at(spy)][relation_spies_caught as usize] += 1;
		if by_spy {
			cx.gs.players[at(spy)].spy[at(id)] = 0;
		}
		if cx.gs.game.human_players & bit(id) != 0 {
			return;
		}
		if Player::roll_to_declare_war(cx.gs, victim, spy) != 0 {
			Player::declare_war(cx, victim, spy, 0);
		}
	}
}
