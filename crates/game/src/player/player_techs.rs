//! What a new tech does for a player: the tech given and what follows from
//! it, the cities' works and builds it changes, a new era with its free
//! techs, and the barbarians' uprising at an era's second player.

use civ3_base::literals::source::STR_WRITING;
use civ3_base::x86::{bit, checked_div, checked_rem};
use civ3_engine::flc::Sprite;
use civ3_engine::graphics::snippets::{text_param_link, text_param_string};
use civ3_engine::state::EngineState;

use crate::audio_policy::{initialize_map_music, map_music_next_track, play_sound_effect};
use crate::biq::building::Building;
use crate::biq::leader::Leader;
use crate::biq::worker_job::WorkerJob;
use crate::city::city_queries::continent_tiles;
use crate::city::{City, knows_job_tech};
use crate::engine::graphics::unit_art::UnitArtRules;
use crate::interface::{NoticeAction, Popup, PopupKind};
use crate::map::map::neighbor_offset;
use crate::map::{Map, Tile, wrap_coord};
use crate::net::multiplayer::is_multiplayer;
use crate::object_lifetimes::heap_array;
use crate::player::Player;
use crate::player::player_names::leader_title;
use crate::player::player_queries::tech_mask;
use crate::replay::Replay;
use crate::scenario::Scenario;
use crate::state::{Cx, GameState, find_city, map, scenario};
use crate::trade_net::TradeNet;
use crate::unit::UnitRef;
use civ3_engine::unit_art::UnitArt;

const STR_ACHIEVED: &[u8] = b"ACHIEVED_";
const STR_NEWSCILEADER: &[u8] = b"NEWSCILEADER";
const STR_SUMMARY_BARBARIAN_EXPLOSION_CITY: &[u8] = b"SUMMARY_BARBARIAN_EXPLOSION_CITY";
const STR_SUMMARY_REVEAL_MAP: &[u8] = b"SUMMARY_REVEAL_MAP";
const STR_SUMMARY_WONDER_OBSOLETE: &[u8] = b"SUMMARY_WONDER_OBSOLETE";
const STR_TECH_FREE: &[u8] = b"TECH_FREE";

const NONE: u32 = 0xFFFF_FFFF;
// TECH flags: the contact's offer of the diplomats' screen (WRITING), two
// that change the trade network's connections [guess: roads and
// harbours], a free tech to the first to learn it, and the map revealed.
const TECH_WRITING: u32 = 1;
const TECH_CONNECTIONS: u32 = 0x2000 | 0x4000;
const TECH_FREE: u32 = 0x200000;
const TECH_REVEAL_MAP: u32 = 0x400000;
// Game::flags of a score kept (the wonders' and techs' points) and of
// scientific leaders.
const SCORE_RULES: u32 = 0x26000;
const SCIENCE_LEADERS: u32 = 0x40000;
// The game's victory conditions' points of an advance (Game::unknown_340).
const ADVANCE_POINTS: usize = 7;
// A scientific leader's chance in 100, more for a scientific civilization
// (trait 3), and the replay's event of one.
const LEADER_CHANCE: i32 = 3;
const SCIENTIFIC_LEADER_CHANCE: i32 = 5;
const TRAIT_SCIENTIFIC: i32 = 3;
const REPLAY_LEADER: u8 = 0xd;
// The civilopedia's kind of a tech's links.
const LINK_TECH: i32 = 6;
// The network's pending message (the mp object's 0x2064 on): its kind of
// the diplomats' offer.
const PENDING_WRITING: u32 = 1;
// A city's tile's flags set once the railroad's tech is known, a city's
// order of a unit, and the sound of a new era.
const TILE_FLAGS_KIND: i32 = 0;
const TILE_FLAGS_MASK: u32 = 3;
const ORDER_UNIT: i32 = City::UNIT;
const SOUND_NEW_ERA: u32 = 0x36;
// The palace's upgrade of each era, and the eras.
const ERA_PALACE: [u32; 4] = [1, 2, 4, 8];
const LAST_ERA: i32 = 3;
// A sea's size above which it is no lake.
const LAKE_TILES: i32 = 20;
// TECH flags of a tech that an era's end does not need.
const TECH_OPTIONAL: u32 = 0x20000;

fn id_of(gs: &GameState, player: i32) -> i32 {
	gs.players[player as usize].id
}

fn text_param(es: &mut EngineState, i: u32, text: &[u8]) {
	text_param_string(es, i, text, NONE as i32, NONE as i32);
}

fn summary(cx: &mut Cx<'_>, key: &[u8]) {
	cx.ui.notice(cx.gs, cx.es, key, NoticeAction::None);
}

/// A unit's name: its own, else its type's.
fn unit_name(gs: &GameState, u: UnitRef) -> Vec<u8> {
	let unit = &gs.units[u];
	if unit.name.data()[0] != 0 {
		unit.name.view().to_vec()
	} else {
		scenario::unit_type(gs, unit.r#type).name.view().to_vec()
	}
}

/// A tech to a player, by the network in a network game but for `local`.
fn give(
	cx: &mut Cx<'_>,
	player: i32,
	t: i32,
	researched: u32,
	silent: u32,
	era_check: u32,
	local: bool,
) {
	if is_multiplayer(cx.gs) && !local {
		let id = id_of(cx.gs, player);
		cx.ui.unlock_technology(
			cx.gs,
			cx.es,
			id,
			t,
			researched as u8,
			silent as u8,
			era_check as u8,
		);
	} else {
		Player::unlock_technology(cx, player, t, researched, silent, era_check);
	}
}

/// A player's LEAD record by its id less one (the barbarians' -1): none
/// where the scenario has no record for it, where the original reads before
/// or past the records.
pub(crate) fn leader_at(gs: &GameState, lead: i32) -> Option<&Leader> {
	gs.scenario
		.leaders
		.as_deref()?
		.get(lead as u32 as usize)
		.filter(|_| lead < gs.scenario.leader_count)
}

/// A LEAD record's start tech at `j`, none past its list.
pub(crate) fn leader_tech(leader: &Leader, j: i32) -> Option<i32> {
	leader
		.start_techs
		.as_deref()?
		.get(j as u32 as usize)
		.copied()
}

impl Player {
	/// What a new tech does, whose flags are tested by their low bytes and
	/// passed on whole as the original does: the tech given (`researched`:
	/// by its research; `silent`: told of only by research; `era_check`:
	/// then the eras it opens), with what follows from it. The future tech
	/// (the tech count) counts one more and leaves the research at none;
	/// another tech it lacks goes into the game's mask of who knows it. What
	/// the person learns other than by research and not silently it is told
	/// of (TECH_FREE). Then its cities and trade, the score, a scientific
	/// leader to the first to learn it, the eras, the next research, the
	/// governments it allows, the wonders it makes obsolete, its contacts'
	/// diplomats, the revealed map, the achievement, and the free tech of
	/// Philosophy's kind. The popup's picture is a sprite of the frame's.
	pub fn unlock_technology(
		cx: &mut Cx<'_>,
		player: i32,
		tech: i32,
		researched: u32,
		silent: u32,
		era_check: u32,
	) {
		let picture = cx.es.sprites.insert(Sprite::default());
		let mut popup = Popup::new(cx, PopupKind::Shared);
		unlock_technology(
			cx, &mut popup, picture, player, tech, researched, silent, era_check,
		);
		popup.drop_picture(cx, picture);
		if let Some(mut sprite) = cx.es.sprites.remove(picture) {
			sprite.release(cx.es);
		}
		popup.release(cx);
	}

	/// Where it knows the railroad's tech, each of its cities' tiles has
	/// flags set; and each city building a unit builds the type it upgrades
	/// to, if any.
	pub fn after_new_tech(cx: &mut Cx<'_>, player: i32) {
		let knows = knows_job_tech(cx.gs, player, WorkerJob::RAILROAD);
		let id = id_of(cx.gs, player);
		let mut i = 0;
		while i <= cx.gs.city_list.last {
			let city = find_city(cx.gs, i);
			i += 1;
			let Some(city) = city else {
				continue;
			};
			if i32::from(cx.gs.cities[city].owner) != id {
				continue;
			}
			if knows {
				let (x, y) = (
					i32::from(cx.gs.cities[city].x),
					i32::from(cx.gs.cities[city].y),
				);
				let t = map::tile_at(cx.gs, x, y);
				Tile::set_flags(cx, t, TILE_FLAGS_KIND, TILE_FLAGS_MASK, x, y);
			}
			let order = cx.gs.cities[city].order;
			if order.r#type != ORDER_UNIT {
				continue;
			}
			let upgrade = City::upgrade_type(cx.gs, city, order.id);
			if upgrade != -1 {
				City::set_production(cx, city, ORDER_UNIT, upgrade, 0);
			}
		}
	}

	/// Whether it enters the next era: none of the techs of its era or
	/// before that the era needs (not TECH flag 0x20000) is left that it
	/// lacks and could reach (player_tech_reachable of each prerequisite).
	/// The first in the game to enter it earns its palace's upgrade of the
	/// era; the era is counted up to the last.
	pub fn advance_era(cx: &mut Cx<'_>, player: i32) -> bool {
		// The original asks for the game's popup here, and uses nothing of
		// it.
		Popup::new(cx, PopupKind::Shared).release(cx);
		let gs = &mut *cx.gs;
		let pl = player as usize;
		let id = gs.players[pl].id;
		let mut done = true;
		let mut t = 0;
		while t < gs.scenario.tech_count && done {
			let tech = t;
			t += 1;
			let record = scenario::tech(gs, tech);
			let era = record.era;
			if era == -1
				|| era > gs.players[pl].era
				|| record.flags & TECH_OPTIONAL != 0
				|| tech == -1
				|| (tech != gs.scenario.tech_count && tech_mask(gs, tech) & bit(id) != 0)
			{
				continue;
			}
			if Player::has_tech(gs, player, tech) {
				done = false;
				continue;
			}
			if scenario::tech(gs, tech).era == -1 && !Player::has_tech(gs, player, tech) {
				continue;
			}
			let mut reachable = true;
			let mut k = 0;
			while k < 4 && reachable {
				let pre = scenario::tech(gs, tech).prerequisites[k];
				reachable = Player::tech_reachable(gs, player, pre) as u8 != 0;
				k += 1;
			}
			if reachable {
				done = false;
			}
		}
		if !done {
			return false;
		}
		let mut ahead = true;
		for q in 0..Player::COUNT as usize {
			if gs.game.player_bits & bit(gs.players[q].id) != 0
				&& gs.players[q].era > gs.players[pl].era
			{
				ahead = false;
			}
		}
		let era = gs.players[pl].era;
		if ahead && era as u32 <= LAST_ERA as u32 {
			gs.palaces[id as usize].earn_upgrade(ERA_PALACE[era as usize]);
		}
		if era >= LAST_ERA {
			return false;
		}
		gs.players[pl].era = era + 1;
		true
	}

	/// The screen player's music and the era's splash; the era's free techs
	/// (`local`: given here in a network game too), of its LEAD record in a
	/// scenario that has them, else its civilization's; a scientific
	/// civilization's tech of the era; the barbarians' uprising where it is
	/// the second player in the era; and its units' art.
	pub fn enter_new_era(cx: &mut Cx<'_>, player: i32, silent: u32, local: u32) {
		let local = local as u8 != 0;
		let pl = player as usize;
		if id_of(cx.gs, player) == cx.ui.screen_player() {
			let (id, era) = (cx.gs.players[pl].id, cx.gs.players[pl].era);
			initialize_map_music(cx, id as u32, era as u32, 1);
			map_music_next_track(cx);
			if !cx.ui.in_diplomacy() && !is_multiplayer(cx.gs) && cx.gs.game.turn > 0 {
				play_sound_effect(cx, SOUND_NEW_ERA);
				let era = cx.gs.players[pl].era;
				cx.ui.era_splash(cx.gs, cx.es, era);
			}
		}
		let era_tech = |cx: &mut Cx<'_>, t: i32| {
			if scenario::tech(cx.gs, t).era == cx.gs.players[pl].era {
				give(cx, player, t, 0, silent, 0, local);
			}
		};
		let id = id_of(cx.gs, player);
		let lead = if id >= 0 { id - 1 } else { id };
		let scenario = &cx.gs.scenario;
		let custom = scenario.leader_count > 0
			&& scenario.first_human_player > -1
			&& leader_at(cx.gs, lead).is_some_and(|l| l.custom_civ_data != 0);
		if custom {
			let mut i = 0;
			while let Some(l) = leader_at(cx.gs, lead)
				&& i < l.start_tech_count
			{
				if let Some(t) = leader_tech(l, i) {
					era_tech(cx, t);
				}
				i += 1;
			}
		} else {
			for k in 0..4 {
				let race = cx.gs.players[pl].race;
				let t = scenario::civilization(cx.gs, race).get_free_tech(k);
				if t > -1 {
					era_tech(cx, t);
				}
			}
		}
		let race = cx.gs.players[pl].race;
		if scenario::civilization(cx.gs, race).has_trait(TRAIT_SCIENTIFIC) as u8 != 0 {
			let t = Player::era_free_tech(cx.gs, player, true);
			if t != -1 {
				give(cx, player, t, 0, silent, 0, local);
			}
		}
		if cx.gs.game.turn > 0 {
			let mut in_era = 0;
			for q in 1..Player::COUNT as usize {
				let other = &cx.gs.players[q];
				if cx.gs.game.player_bits & bit(other.id) != 0 && other.era == cx.gs.players[pl].era
				{
					in_era += 1;
				}
			}
			if in_era == 2 {
				Player::barbarian_uprising(cx, 0);
			}
		}
		let mut i = 0;
		while i <= cx.gs.unit_list.last {
			if let Some(u) = cx.gs.unit_list.object(i)
				&& cx.gs.units[u].owner == id_of(cx.gs, player)
			{
				UnitArt::refresh_unit(cx, u);
			}
			i += 1;
		}
	}

	/// A tech it lacks below the count, of its era or before (`this_era`: of
	/// its era alone), whose prerequisites it knows (or that have none),
	/// drawn at random among them by the game's random number; -1 for none,
	/// or where the list's allocation fails.
	pub fn era_free_tech(gs: &mut GameState, player: i32, this_era: bool) -> i32 {
		let count = gs.scenario.tech_count;
		let Some(mut list) = heap_array::<i32>(count as u32, 4) else {
			return -1;
		};
		let (id, own_era) = (id_of(gs, player), gs.players[player as usize].era);
		let mut n = 0;
		for t in 0..count {
			if t == -1 || t == count || tech_mask(gs, t) & bit(id) != 0 || t >= count {
				continue;
			}
			let era = scenario::tech(gs, t).era;
			if era > own_era || era == -1 {
				continue;
			}
			let mut ready = true;
			let mut k = 0;
			while k < 4 && ready {
				let pre = scenario::tech(gs, t).prerequisites[k];
				ready = pre == -1 || (pre != count && tech_mask(gs, pre) & bit(id) != 0);
				k += 1;
			}
			if !ready || (this_era && era != own_era) {
				continue;
			}
			list[n] = t;
			n += 1;
		}
		let mut chosen = -1;
		if n > 0 {
			let k = gs.game.random.draw(n as u32) & 0xFFFF;
			chosen = list[k as usize];
		}
		chosen
	}

	/// The barbarians' uprising (on the barbarians' player): new camps up to
	/// one fewer than the players in the game, then at each camp the
	/// activity times 8 of the advanced barbarian unit, and one of the sea
	/// unit on a sea beside it that is no lake; where there were camps, the
	/// screen's player hears of it in a city of its own
	/// (SUMMARY_BARBARIAN_EXPLOSION_CITY).
	pub fn barbarian_uprising(cx: &mut Cx<'_>, player: i32) {
		let id = id_of(cx.gs, player);
		if id != 0 || cx.gs.scenario.map.world.barbarian_activity <= 0 {
			return;
		}
		let mut camps = 0;
		for i in 0..i32::from(cx.gs.scenario.map.tile_count) {
			let t = cx.gs.scenario.map.tile(cx.gs, i);
			if cx.gs.tiles[t].has_camp(0) != 0 {
				camps += 1;
			}
		}
		let players = |gs: &GameState| gs.game.player_bits.count_ones() as i32;
		let mut k = 0;
		while k < players(cx.gs) - camps - 1 {
			Player::place_barbarian_camp(cx, player);
			k += 1;
		}
		let mut erupted = 0;
		let spawn = |cx: &mut Cx<'_>, r#type: i32, x: i32, y: i32, camp: crate::map::TileRef| {
			let tribe = cx.gs.tiles[camp].get_barbarian_tribe() as i16;
			let u = Player::spawn_unit(
				cx,
				player,
				r#type,
				x,
				y,
				i32::from(tribe),
				NONE as i32,
				0,
				0,
				NONE as i32,
			);
			if let Some(u) = u {
				cx.gs.units[u].experience = 0;
			}
		};
		let mut i = 0;
		while i < i32::from(cx.gs.scenario.map.tile_count) {
			let half = cx.gs.scenario.map.width >> 1;
			let y = checked_div(i & 0xFFFF, half, "Player::barbarian_uprising");
			let x = (y & 1) + checked_rem(i & 0xFFFF, half, "Player::barbarian_uprising") * 2;
			i += 1;
			if cx.gs.tiles[map::tile_at(cx.gs, x, y)].has_camp(0) == 0 {
				continue;
			}
			erupted += 1;
			let (camp_x, camp_y) = (x & 0xFFFF, y & 0xFFFF);
			let mut k = 0;
			while k < cx.gs.scenario.map.world.barbarian_activity * 8 {
				let r#type = cx.gs.scenario.rules.advanced_barbarian;
				let camp = map::tile_at(cx.gs, x, y);
				spawn(cx, r#type, camp_x, camp_y, camp);
				k += 1;
			}
			let mut direction = 0;
			if !Map::sea_direction(cx.gs, camp_x, camp_y, id, Some(&mut direction), None)
				|| direction == 0
			{
				continue;
			}
			let (mut dy, mut dx) = (0, 0);
			neighbor_offset(direction, &mut dx, &mut dy);
			let m = &cx.gs.scenario.map;
			let nx = wrap_coord(camp_x + dx, m.width, m.wrap_flags & Map::WRAPS_X != 0);
			let ny = wrap_coord(camp_y + dy, m.height, m.wrap_flags & Map::WRAPS_Y != 0);
			let landmass = cx.gs.tiles[map::tile_at(cx.gs, nx, ny)].get_landmass();
			if continent_tiles(cx.gs, i32::from(landmass)) <= LAKE_TILES {
				continue;
			}
			let r#type = cx.gs.scenario.rules.barbarian_sea_unit;
			let camp = map::tile_at(cx.gs, x, y);
			spawn(cx, r#type, nx, ny, camp);
		}
		if erupted <= 0 || cx.ui.in_diplomacy() {
			return;
		}
		let screen = cx.ui.screen_player();
		let mut tribe = 0;
		let Some(city) = Player::city_for_message(cx.gs, screen, NONE as i32, &mut tribe) else {
			return;
		};
		let name = cx.gs.cities[city].name.view().to_vec();
		text_param(cx.es, 0, &name);
		summary(cx, STR_SUMMARY_BARBARIAN_EXPLOSION_CITY);
	}
}

/// The body of Player::unlock_technology, with the game's popup and the
/// frame's picture.
#[allow(clippy::too_many_arguments)]
fn unlock_technology(
	cx: &mut Cx<'_>,
	popup: &mut Popup,
	picture: civ3_engine::flc::SpriteRef,
	player: i32,
	t: i32,
	researched_arg: u32,
	silent_arg: u32,
	era_check: u32,
) {
	let researched = researched_arg as u8 != 0;
	let silent = silent_arg as u8 != 0;
	let pl = player as usize;
	let mut free_tech = false;
	if t < 0 {
		return;
	}
	if t == cx.gs.scenario.tech_count {
		let p = &mut cx.gs.players[pl];
		p.research_bulbs = 0;
		p.research_turns = 0;
		p.future_techs += 1;
		return;
	}
	let id = id_of(cx.gs, player);
	if t == -1 || tech_mask(cx.gs, t) & bit(id) != 0 {
		return;
	}
	// A tech past the game's masks goes into none.
	let mask = tech_mask(cx.gs, t);
	if let Some(known) = cx
		.gs
		.game
		.per_tech_1
		.as_mut()
		.and_then(|masks| masks.get_mut(t as u32 as usize))
	{
		*known = (mask | bit(id)) as i32;
	}
	cx.gs.players[pl].tech_count += 1;
	let screen = id_of(cx.gs, player) == cx.ui.screen_player();
	if screen && !researched && !silent {
		let p = &cx.gs.players[pl];
		let gender = if p.custom_leader_name.data()[0] != 0 {
			p.custom_gender
		} else {
			scenario::civilization(cx.gs, p.race).leader_gender
		};
		let government = p.government;
		let title = leader_title(cx, government, gender).to_vec();
		text_param(cx.es, 0, &title);
		let era = cx.gs.players[pl].era;
		let researcher = Scenario::researcher_name(cx, era as u32).to_vec();
		text_param(cx.es, 1, &researcher);
		let link = cx.ui.civilopedia_link(t, LINK_TECH);
		let name = scenario::tech(cx.gs, t).name.view().to_vec();
		text_param_link(cx.es, 0, &name, link);
		let flag = if is_multiplayer(cx.gs) {
			Popup::NOT_NOW
		} else {
			0
		};
		popup.text(cx, STR_TECH_FREE, NONE as i32, None, flag);
		cx.ui.tech_picture(cx.gs, cx.es, t, picture);
		popup.sprite_picture(cx, picture, t);
		popup.show(cx);
	}
	Player::after_new_tech(cx, player);
	Player::recompute_auto_improvements(cx.gs, player);
	let game = &cx.gs.game;
	if game.turn > 0 && game.flags & SCORE_RULES != 0 {
		let points = game.unknown_340[ADVANCE_POINTS];
		let cost = scenario::tech(cx.gs, t).cost;
		let p = &mut cx.gs.players[pl];
		p.victory_points[0] = cost * points + p.victory_points[0];
		p.unknown_15b8[2] = cost * points + p.unknown_15b8[2];
	}
	if scenario::tech(cx.gs, t).flags & TECH_CONNECTIONS != 0 {
		TradeNet::recompute_city_connections(cx, 0);
	}
	let mut g = 0;
	while g < cx.gs.scenario.resource_count {
		if scenario::resource(cx.gs, g).required_tech != t {
			g += 1;
			continue;
		}
		let id = id_of(cx.gs, player);
		TradeNet::recompute_player_connections(cx, id, true, false, NONE as i32);
		TradeNet::recompute_resources(cx, silent_arg as u8 != 0);
		let mut i = 0;
		while i <= cx.gs.city_list.last {
			if let Some(city) = find_city(cx.gs, i)
				&& i32::from(cx.gs.cities[city].owner) == id_of(cx.gs, player)
			{
				City::recompute_yields_and_happiness(cx.gs, city);
			}
			i += 1;
		}
		break;
	}
	// The first to learn it.
	let mut first = true;
	let mut q = 1;
	while q < Player::COUNT as usize && first {
		let other = cx.gs.players[q].id;
		if other != id_of(cx.gs, player)
			&& t != cx.gs.scenario.tech_count
			&& tech_mask(cx.gs, t) & bit(other) != 0
		{
			first = false;
		}
		q += 1;
	}
	if first {
		free_tech = scenario::tech(cx.gs, t).flags & TECH_FREE != 0;
		let game = &cx.gs.game;
		if researched && game.turn > 0 && game.flags & SCIENCE_LEADERS != 0 {
			let r#type = cx.gs.scenario.rules.battle_created_unit;
			let race = cx.gs.players[pl].race;
			let chance =
				if scenario::civilization(cx.gs, race).has_trait(TRAIT_SCIENTIFIC) as u8 != 0 {
					SCIENTIFIC_LEADER_CHANCE
				} else {
					LEADER_CHANCE
				};
			let capital = find_city(cx.gs, cx.gs.players[pl].capital);
			if (cx.gs.game.random.draw(100) & 0xFFFF) < chance
				&& let Some(capital) = capital
			{
				let (x, y) = (
					i32::from(cx.gs.cities[capital].x),
					i32::from(cx.gs.cities[capital].y),
				);
				let u = Player::spawn_unit(
					cx,
					player,
					r#type,
					x,
					y,
					NONE as i32,
					NONE as i32,
					1,
					2,
					NONE as i32,
				);
				if let Some(u) = u {
					if cx.ui.screen_player() == id_of(cx.gs, player) {
						let name = unit_name(cx.gs, u);
						text_param(cx.es, 0, &name);
						let (ux, uy) = (cx.gs.units[u].x, cx.gs.units[u].y);
						cx.ui.map_message(cx.gs, cx.es, ux, uy, STR_NEWSCILEADER, 0);
					}
					let unit = &cx.gs.units[u];
					let (owner, ux, uy) = (unit.owner as u8, unit.x as i16, unit.y as i16);
					let name = unit_name(cx.gs, u);
					Replay::add(
						cx.gs,
						REPLAY_LEADER,
						i32::from(owner),
						i32::from(ux),
						i32::from(uy),
						Some(&name),
						0,
					);
				}
			}
		}
	}
	if era_check as u8 != 0 {
		while Player::advance_era(cx, player) {
			Player::enter_new_era(cx, player, silent_arg, 0);
		}
	}
	if cx.gs.players[pl].research == t {
		let next = Player::choose_next_research(cx, player, researched_arg);
		let p = &mut cx.gs.players[pl];
		if next != p.research {
			p.research = next;
			p.research_bulbs = 0;
			p.research_turns = 0;
		}
		if is_multiplayer(cx.gs) && id_of(cx.gs, player) == cx.ui.screen_player() {
			let research = cx.gs.players[pl].research;
			cx.ui.send_research(cx.gs, cx.es, research);
		}
	}
	// What the screen's player hears of, but while the diplomacy screen is
	// open.
	let told = |cx: &Cx<'_>| {
		id_of(cx.gs, player) == cx.ui.screen_player()
			&& !cx.ui.in_diplomacy()
			&& (researched || !silent)
	};
	if cx.gs.game.human_players & bit(id_of(cx.gs, player)) != 0 {
		if told(cx) && !is_multiplayer(cx.gs) {
			cx.ui.new_government_available(cx.gs, cx.es, t);
		}
	} else {
		let mut g = 0;
		while g < cx.gs.scenario.government_count {
			if scenario::government(cx.gs, g).required_tech == t {
				Player::update_government(cx, player);
				break;
			}
			g += 1;
		}
	}
	if told(cx) {
		let mut b = 0;
		while b < cx.gs.scenario.building_count {
			let building = b;
			b += 1;
			let bldg = scenario::building(cx.gs, building);
			if bldg.characteristics & Building::WONDER == 0 || bldg.obsolete_by != t {
				continue;
			}
			let Some(city) = find_city(cx.gs, cx.gs.game.wonder_city(building)) else {
				continue;
			};
			if i32::from(cx.gs.cities[city].owner) != id_of(cx.gs, player) {
				continue;
			}
			let tech_name = scenario::tech(cx.gs, t).name.view().to_vec();
			text_param(cx.es, 0, &tech_name);
			let name = scenario::building(cx.gs, building).name.view().to_vec();
			text_param(cx.es, 1, &name);
			summary(cx, STR_SUMMARY_WONDER_OBSOLETE);
		}
		if scenario::tech(cx.gs, t).flags & TECH_WRITING != 0 {
			let screen = cx.ui.screen_player();
			if Player::contact_count(cx.gs, screen) > 0 {
				if is_multiplayer(cx.gs) {
					let deferred_owner = &mut cx.gs.mp_object;
					deferred_owner.deferred_popup = PENDING_WRITING;
					for k in 1..5 {
						deferred_owner.deferred_args[k - 1] = NONE as i32;
					}
				} else {
					popup.text(cx, STR_WRITING, -1, None, 0);
					if popup.show(cx) == 0 {
						cx.ui.open_espionage(cx.gs, cx.es, NONE as i32);
					}
				}
			}
		}
	}
	if scenario::tech(cx.gs, t).flags & TECH_REVEAL_MAP != 0 {
		Map::reveal(cx, true);
		if told(cx) {
			let name = scenario::tech(cx.gs, t).name.view().to_vec();
			text_param(cx.es, 0, &name);
			summary(cx, STR_SUMMARY_REVEAL_MAP);
		}
	}
	if !is_multiplayer(cx.gs) && !is_multiplayer(cx.gs) && cx.gs.tutorial.on != 0 && told(cx) {
		cx.es.temp_str.data_mut()[0] = 0;
		cx.es.temp_append(STR_ACHIEVED);
		let entry = scenario::tech(cx.gs, t).civilopedia.view().to_vec();
		cx.es.temp_append(&entry);
		let text = cx.es.temp_str.view().to_vec();
		cx.ui.notice(cx.gs, cx.es, &text, NoticeAction::None);
	}
	if free_tech {
		let mut next = cx.gs.players[pl].research;
		if next == -1 {
			next = Player::choose_research(cx.gs, player, 1);
		}
		if next != -1 {
			give(cx, player, next, 1, 1, 1, false);
		}
	}
}
