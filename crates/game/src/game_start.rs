//! The start of a new game: the game reset, every player started anew,
//! then the players of the game matched with the map's start locations
//! and their civilizations, the seafaring ones moved to the coast, each
//! one started at its place, and their colours, alliances and embassies.
//!
//! The civilizations left to chance are drawn on the C runtime's rand, in
//! the original's order. The debug printf of a player left without one, an
//! empty function, is not called. The players' numbers in the progress
//! dialog's texts are formatted on the host: the original's _itoa buffer
//! in its frame is read by nothing else.

use civ3_base::crt::strings::write_decimal;
use civ3_base::literals::source::{
	STR_COMMA_SPACE, STR_ELLIPSIS, STR_LINK_CLOSE, STR_LINK_EQUALS, STR_LINK_OPEN, STR_SPACE,
	STR_START_LOC_ERROR,
};
use civ3_base::text::until_nul;
use civ3_base::x86::{bit, divide_error};
use civ3_engine::graphics::snippets::text_param_string;
use civ3_window::input;

use crate::biq::civilization::GameRace;
use crate::biq::flavor::GameFlavor;
use crate::biq::leader::LeaderInfo;
use crate::dates::append_current_date;
use crate::engine::dataio::BlockOwner;
use crate::game::GameDate;
use crate::interface::{Popup, PopupKind};
use crate::labels;
use crate::map::Civ3World;
use crate::net::mp_player;
use crate::net::multiplayer::is_multiplayer;
use crate::new_game::{CustomLeaderInfo, reset_game};
use crate::player::player_names::leader_title;
use crate::player::{CustomText, Leader};
use crate::save::save::remove_autosaves;
use crate::scenario::Scenario;
use crate::state::{Cx, GameState, scenario};

const STR_DAWN_OF_MAN: &[u8] = b"DAWN_OF_MAN";
const STR_DAWN_OF_MAN_BARE: &[u8] = b"DAWN_OF_MAN_BARE";
const STR_DAWN_OF_MAN_NO_BONUS: &[u8] = b"DAWN_OF_MAN_NO_BONUS";
const STR_DAWN_OF_MAN_NO_TECHS: &[u8] = b"DAWN_OF_MAN_NO_TECHS";
const STR_DAWN_OF_SCENARIO: &[u8] = b"DAWN_OF_SCENARIO";
const STR_GCON_STRENGTHS: &[u8] = b"GCON_Strengths";

// The save format a new game is written in (0x00593f00).
const CURRENT_SAVE_MAJOR: i32 = 0x18;
const CURRENT_SAVE_MINOR: i32 = 0xa;

// The text labels of the progress dialog's steps.
const LABEL_STARTING: u32 = labels::INITIALIZING_GAME;
const LABEL_CLEARING: u32 = labels::INITIALIZING_PLAYERS;
const LABEL_PLAYERS: u32 = labels::CUSTOMIZING_PLAYERS;
const LABEL_CIVILIZATIONS: u32 = labels::CONFIGURING_BARBARIANS;
const LABEL_PLACING: u32 = labels::CONFIGURING_HUMAN;
const LABEL_PLAYER: u32 = labels::CONFIGURING_AI;
const LABEL_RELATIONS: u32 = labels::ASSIGNING_COLORS;

// The Game::flags bit by which a random civilization goes first to one of
// the culture group of a player on the same landmass: the player setup's
// "Culturally Linked Start Loc." rule.
const CULTURE_NEIGHBOURS: u32 = 1 << 6;
// The largest sea beside a start location that makes it coastal.
const COASTAL_SEA: i32 = 20;
// What a war between two alliances of the scenario sets of each side's
// relations with the other.
const ALLIANCE_WAR_COOLDOWN: i32 = 1_000_000;
const ALLIANCE_WAR_WEARINESS: i32 = 0x78;
// Contact bits set by scenario alliances.
const CONTACT_MET: u32 = 1;
const CONTACT_ALLIED: u32 = 3;

fn at(i: i32) -> usize {
	i as usize
}

fn race(gs: &GameState, index: i32) -> &GameRace {
	scenario::civilization(gs, index)
}

/// A player's civilization's record, none for a player that has no race:
/// one the start left without a civilization (no start location, or none to
/// give it), whose -1 the original indexes the RACE array with.
fn race_of(gs: &GameState, player: i32) -> Option<&GameRace> {
	let race = gs.players[at(player)].race;
	gs.scenario
		.civilizations
		.as_deref()
		.and_then(|records| usize::try_from(race).ok().and_then(|r| records.get(r)))
}

/// A LEAD record by a player's slot (the barbarians' slot 0 is the one
/// before the array). A slot past the records, or the barbarians', has
/// none, where the original reads past or before the array.
fn leader_of(gs: &GameState, slot: i32) -> Option<&LeaderInfo> {
	let index = usize::try_from(slot - 1).ok()?;
	gs.scenario.leaders.as_deref()?.get(index)
}

/// The same by a player's id: one less where it is not below 0.
fn leader_by_id(gs: &GameState, id: i32) -> Option<&LeaderInfo> {
	if id >= 0 {
		leader_of(gs, id)
	} else {
		leader_of(gs, id + 1)
	}
}

fn scenario_players(scenario: &Scenario) -> bool {
	scenario.leader_count > 0 && scenario.first_human_player > -1
}

/// The civilization a player of the game was given (`civs`), for the
/// players other than the barbarians and the screen player, in their order.
fn civ_index(i: i32, screen: i32) -> usize {
	(i as u32)
		.wrapping_sub(1)
		.wrapping_sub(u32::from(i >= screen)) as i32 as usize
}

fn seafaring(gs: &GameState, civ: i32) -> bool {
	race(gs, civ).has_civ_bonus(GameRace::SEAFARING)
}

fn playable(gs: &GameState, civ: i32) -> bool {
	gs.scenario.game_setup.is_playable(civ)
}

fn in_play(gs: &GameState, civ: i32) -> bool {
	race(gs, civ).is_active_race(gs) != 0
}

fn landmass_at(gs: &GameState, location: i32) -> i16 {
	let map = &gs.scenario.map;
	gs.tiles[map.tile(gs, location)].continent()
}

/// The progress dialog's step with the text of a label (cleared, then the
/// label appended, as the original's strcat).
fn label_text(cx: &mut Cx<'_>, label: u32) {
	cx.es.temp_str.data_mut()[0] = 0;
	let value = crate::state::labels::get(cx.gs, cx.es, label)
		.unwrap_or_default()
		.to_vec();
	cx.es.temp_str.assign(&value);
}

fn log_progress(cx: &mut Cx<'_>, flag: u32, text: &[u8]) {
	cx.ui.progress(cx.gs, cx.es, flag, text);
}

fn log_label(cx: &mut Cx<'_>, label: u32, flag: u32) {
	label_text(cx, label);
	let text = cx.es.temp_str.view().to_vec();
	log_progress(cx, flag, &text);
}

/// A player's step: the label, the image's " ", its number, the image's
/// "...".
fn log_player(cx: &mut Cx<'_>, i: i32) {
	label_text(cx, LABEL_PLAYER);
	let number = i.to_string();
	cx.es.temp_str.append(STR_SPACE.get());
	cx.es.temp_str.append(number.as_bytes());
	cx.es.temp_str.append(STR_ELLIPSIS);
	let text = cx.es.temp_str.view().to_vec();
	log_progress(cx, 1, &text);
}

fn start(cx: &mut Cx<'_>, i: i32, civ: i32) {
	Leader::setup_player(cx, i, civ);
}

fn error(cx: &mut Cx<'_>) {
	cx.ui.error(cx.gs, cx.es, STR_START_LOC_ERROR, 1);
}

/// A civilization by a draw of the C runtime's rand: the offset of the
/// first one looked at, of the RACE count less one (none for a count of 1
/// in its low word, without a draw).
fn draw(cx: &mut Cx<'_>, civ_count: i32) -> i32 {
	let n = (civ_count - 1) as u32 & 0xffff;
	if n == 0 {
		return 0;
	}
	let r = cx.es.rand.rand() as i32;
	(r % n as i32) & 0xffff
}

/// A random civilization for the player in slot i, at the start location
/// `at`: with Game::flags' culture_neighbours, first one of the culture
/// group of another player of the game whose start location is on the same
/// landmass; else the first one in a drawn order that is playable and not in
/// play yet. -1 for none.
///
/// The game's bug, kept: the other players have no race until they start,
/// after every choice, so the culturally linked choice never finds their
/// culture, and only its draw is left. The original compares the culture
/// group of the RACE array's record before the first (reading stale heap
/// memory): in random-map games that yields no group, the same, and in a
/// scenario it can be the American group, which brings in the Americas'
/// civilizations. The network game's start (0x005a1b20) compares the
/// civilizations chosen in its lobby, as the option was meant to.
fn random_civ(cx: &mut Cx<'_>, i: i32, count: i32, placed: &[u8; 32]) -> i32 {
	let civ_count = cx.gs.scenario.civilization_count;
	if cx.gs.game.flags & CULTURE_NEIGHBOURS != 0 {
		let r = draw(cx, civ_count);
		for t in 1..civ_count {
			let civ = (r + t) % (civ_count - 1) + 1;
			let gs = &*cx.gs;
			if !playable(gs, civ) || in_play(gs, civ) || count < 1 {
				continue;
			}
			for k in 1..=count {
				if k == i || placed[at(k)] == 0 {
					continue;
				}
				let other = gs.players[at(k)].race;
				if other < 0 || race(gs, other).culture_group != race(gs, civ).culture_group {
					continue;
				}
				let map = &gs.scenario.map;
				let here = landmass_at(gs, map.start_locations[at(i)]);
				let there = landmass_at(gs, map.start_locations[at(k)]);
				if there == here {
					return civ;
				}
			}
		}
	}
	let r = draw(cx, civ_count);
	for t in 1..civ_count {
		let civ = (t + r) % (civ_count - 1) + 1;
		if playable(cx.gs, civ) && !in_play(cx.gs, civ) {
			return civ;
		}
	}
	-1
}

/// The original copies the custom names, gender, and trailing marker as one block.
fn copy_leader(gs: &mut GameState, leader: &CustomLeaderInfo, slot: i32) {
	let player_data = &mut gs.players[at(slot)];
	player_data.custom_leader_name = leader.leader_name;
	player_data.custom_leader_title = leader.leader_title;
	player_data.custom_formal_name = leader.formal_name;
	player_data.custom_noun = leader.noun;
	player_data.custom_adjective = leader.adjective;
	player_data.custom_gender = leader.gender;
	player_data.custom_leader_marker = leader.custom_leader_marker;
}

/// A hotseat player's custom leader from its network record: the name, and
/// the other texts and the gender where they are set.
fn copy_mp_leader(cx: &mut Cx<'_>, i: i32) {
	let record = cx.ui.mp_player_record(i as u32).clone();
	let leader = &mut cx.gs.players[at(i)];
	leader.copy_custom_text(CustomText::LeaderName, record.name.view());
	if record.adjective.data()[0] != 0 {
		leader.copy_custom_text(CustomText::Adjective, record.adjective.view());
	}
	if record.formal_name.data()[0] != 0 {
		leader.copy_custom_text(CustomText::FormalName, record.formal_name.view());
	}
	let gender = record.gender;
	if gender != 0 {
		leader.custom_gender = gender;
	}
	if record.noun.data()[0] != 0 {
		leader.copy_custom_text(CustomText::Noun, record.noun.view());
	}
	if record.title.data()[0] != 0 {
		leader.copy_custom_text(CustomText::LeaderTitle, record.title.view());
	}
}

/// A seafaring player's start location swapped with the first coastal one
/// of the slots 1 to `last` not yet taken, where its own is not coastal.
fn move_to_coast(gs: &mut GameState, i: i32, last: i32, coastal: &mut [i32; 32]) {
	if coastal[at(i)] == 1 {
		coastal[at(i)] = 0;
		return;
	}
	for k in 1..=last {
		if coastal[at(k)] != 1 {
			continue;
		}
		let locations = &mut gs.scenario.map.start_locations;
		let mine = locations[at(i)];
		locations[at(i)] = locations[at(k)];
		locations[at(k)] = mine;
		coastal[at(k)] = 0;
		return;
	}
}

/// The players' colours (Leader::colour): a scenario's LEAD record's
/// where it has custom civilization data, then each civilization's default
/// colour, its unique one where that is taken, or the default's taker moved
/// to its own unique colour, then the first free one.
fn choose_colours(gs: &mut GameState, count: i32) {
	let mut used = 0u32;
	let mut fixed = 0u32;
	let mut clash = 0u32;
	let mut unresolved = 0u32;
	if scenario_players(&gs.scenario) && count >= 0 {
		for i in 1..=count {
			let Some(r) = leader_of(gs, i) else {
				continue;
			};
			if r.custom_civ_data == 0 {
				continue;
			}
			let colour = r.color;
			if used & bit(colour) != 0 {
				continue;
			}
			gs.players[at(i)].colour = colour;
			fixed |= bit(i);
			used |= bit(colour);
		}
	}
	for i in 0..=count {
		if fixed & bit(i) != 0 {
			continue;
		}
		let Some(civ) = race_of(gs, i) else {
			continue;
		};
		let colour = civ.default_colour;
		if used & bit(colour) != 0 {
			clash |= bit(i);
		} else {
			used |= bit(colour);
			gs.players[at(i)].colour = colour;
		}
	}
	if clash != 0 {
		for i in 0..=count {
			if clash & bit(i) == 0 {
				continue;
			}
			let Some(own) = race_of(gs, i) else {
				continue;
			};
			let (unique, default) = (own.unique_colour, own.default_colour);
			if used & bit(unique) == 0 {
				gs.players[at(i)].colour = unique;
				used |= bit(unique);
				continue;
			}
			// The player that took its default colour, or itself.
			let mut j = 0;
			while j < i && (clash & bit(j) != 0 || gs.players[at(j)].colour != default) {
				j += 1;
			}
			let Some(theirs) = race_of(gs, j).map(|civ| civ.unique_colour) else {
				unresolved |= bit(i);
				continue;
			};
			if used & bit(theirs) != 0 || fixed & bit(j) != 0 {
				unresolved |= bit(i);
				continue;
			}
			gs.players[at(i)].colour = unique;
			gs.players[at(j)].colour = theirs;
			used |= bit(theirs);
		}
	}
	if unresolved == 0 {
		return;
	}
	for i in 0..=count {
		if unresolved & bit(i) == 0 {
			continue;
		}
		for colour in 0..32 {
			if used & bit(colour) != 0 {
				continue;
			}
			unresolved &= !bit(i);
			gs.players[at(i)].colour = colour;
			used |= bit(colour);
			break;
		}
	}
}

/// The scenario's alliances: players of one alliance allied, those of two
/// alliances at war at war with each other, their deals cancelled.
fn set_alliances(gs: &mut GameState, count: i32) {
	for o in 0..=count {
		let setup = &gs.scenario.game_setup;
		if setup.playable_civ_count <= 0 {
			break;
		}
		let a = setup.civ_alliance(gs.players[at(o)].race);
		if a == 0 {
			continue;
		}
		for k in 0..=count {
			if k == o {
				continue;
			}
			let setup = &gs.scenario.game_setup;
			let b = setup.civ_alliance(gs.players[at(k)].race);
			if a == b {
				let leader = &mut gs.players[at(o)];
				leader.treaties[at(k)] |= Leader::TREATY_LOCKED_ALLIANCE;
				leader.contact[at(k)] |= CONTACT_ALLIED;
				continue;
			}
			// An alliance past the table's five, which only an edited
			// scenario gives, is at war with none, where the original reads
			// past the table.
			let at_war = usize::try_from(a)
				.ok()
				.and_then(|a| setup.alliance_wars.get(a))
				.zip(usize::try_from(b).ok())
				.and_then(|(row, b)| row.get(b))
				.copied()
				.unwrap_or(0);
			if at_war == 0 {
				continue;
			}
			// Its first relation with the other, of the 19 a player has.
			let leader = &mut gs.players[at(o)];
			leader.relations[at(k)][Leader::WARS_DECLARED_ON_US as usize] += 1;
			leader.at_war[at(k)] = 1;
			leader.contact[at(k)] |= CONTACT_MET;
			leader.war_peace_cooldown[at(k)] = ALLIANCE_WAR_COOLDOWN;
			leader.active_deals[at(k)].clear();
			leader.war_weariness_by_player[at(k)] += ALLIANCE_WAR_WEARINESS;
		}
	}
}

/// The embassies of the scenario's players whose LEAD records start with
/// them, with each other. The barbarians have no LEAD record, where the
/// original reads the one before the array.
fn set_embassies(cx: &mut Cx<'_>, count: i32) {
	if !scenario_players(&cx.gs.scenario) || count < 0 {
		return;
	}
	let starts_with =
		|gs: &GameState, id: i32| leader_by_id(gs, id).is_some_and(|r| r.start_embassies != 0);
	for o in 0..=count {
		if cx.gs.scenario.game_setup.playable_civ_count <= 0 {
			break;
		}
		if !starts_with(cx.gs, cx.gs.players[at(o)].id) {
			continue;
		}
		for k in 0..=count {
			if k == o {
				continue;
			}
			if !starts_with(cx.gs, cx.gs.players[at(k)].id) {
				continue;
			}
			cx.gs.players[at(k)].contact[at(o)] |= CONTACT_MET;
			Leader::establish_embassy(cx, k, o);
			Leader::establish_embassy(cx, o, k);
		}
	}
}

/// The start of a new game (0x005a0050): the game's lists reset
/// (reset), the autosaves removed, every player started anew, then the
/// players of `count` (the barbarians aside) matched with the map's start
/// locations and their civilizations (`civs`, the screen player's own
/// `screen_civ`), and each one's start (players::start). The screen player
/// takes `leader`. `hotseat`: an offline multiplayer game. Outside one, the
/// screen player's first turn is to take eightyshields.ini's starting rates.
pub fn setup_game(
	cx: &mut Cx<'_>,
	count: i32,
	civs: &mut [i32],
	screen_civ: i32,
	leader: CustomLeaderInfo,
	hotseat: bool,
) {
	cx.gs.scenario.keep_played_size();
	let mut count = count;
	let saved = input::cursor();
	input::set_cursor(input::cursor::WAIT);
	cx.gs.save_major = CURRENT_SAVE_MAJOR;
	cx.gs.save_minor = CURRENT_SAVE_MINOR;
	let started = !cx.ui.busy();
	if started {
		cx.ui.progress_begin(cx.gs, cx.es, (count + 5) as u32);
	}
	log_label(cx, LABEL_STARTING, 0);

	let civ_count = cx.gs.scenario.civilization_count;
	if count > civ_count - 1 {
		count = civ_count - 1;
	}
	if count + 1 > 32 {
		count = 31;
	}
	if hotseat && count > 8 {
		count = 8;
	}

	reset_game(cx);
	remove_autosaves(cx);
	log_label(cx, LABEL_CLEARING, 1);
	for i in 0..Leader::COUNT as i32 {
		start(cx, i, -1);
	}
	log_label(cx, LABEL_PLAYERS, 1);
	if !hotseat {
		let screen = cx.ui.screen_player();
		copy_leader(cx.gs, &leader, screen);
	}
	// A scenario's players with custom civilization data take their LEAD
	// record's leader name, and gender where the name is set.
	if scenario_players(&cx.gs.scenario) && !hotseat && count >= 0 {
		for i in 1..=count {
			if i == cx.ui.screen_player() {
				continue;
			}
			let Some(r) = leader_of(cx.gs, i) else {
				continue;
			};
			if r.custom_civ_data == 0 {
				continue;
			}
			let (name, gender) = (r.name.view().to_vec(), r.gender);
			let player_data = &mut cx.gs.players[at(i)];
			player_data.copy_custom_text(CustomText::LeaderName, &name);
			if player_data.custom_leader_name.data()[0] != 0 {
				player_data.custom_gender = gender;
			}
		}
	}
	cx.gs.game.is_offline_mp = u8::from(hotseat);
	if !hotseat {
		cx.gs.game.is_pbem = 0;
	}
	log_label(cx, LABEL_CIVILIZATIONS, 1);
	cx.gs.game.active_players |= 1;
	cx.gs.set_civ_in_play(0, true);
	start(cx, 0, 0);

	// Which players of the game have a start location and a civilization.
	let mut placed = [0u8; 32];
	let start_at = |gs: &GameState, i: i32| gs.scenario.map.start_locations[at(i)];
	let record = |cx: &mut Cx<'_>, i: i32| cx.ui.mp_player_record(i as u32).clone();
	if hotseat {
		// The people first (the last of them is the screen player), then
		// the AIs of a chosen civilization, then those of a random one.
		for i in 1..=count {
			if !record(cx, i).human() {
				continue;
			}
			cx.ui.set_screen_player(i);
			if start_at(cx.gs, i) < 0 {
				error(cx);
				continue;
			}
			let civ = record(cx, i).civ;
			if civ == -1 {
				continue;
			}
			cx.gs.game.human_players |= bit(i);
			placed[at(i)] = 1;
			cx.gs.set_civ_in_play(civ, true);
			copy_mp_leader(cx, i);
		}
		for i in 1..=count {
			let player_record = record(cx, i);
			if player_record.kind != mp_player::AI
				|| placed[at(i)] != 0
				|| start_at(cx.gs, i) < 0
				|| player_record.civ == civ_count
			{
				continue;
			}
			placed[at(i)] = 1;
			cx.gs.set_civ_in_play(player_record.civ, true);
		}
		for i in 1..=count {
			let player_record = record(cx, i);
			if player_record.kind != mp_player::AI || placed[at(i)] != 0 || start_at(cx.gs, i) < 0 {
				continue;
			}
			if player_record.civ != civ_count {
				continue;
			}
			let civ = random_civ(cx, i, count, &placed);
			cx.ui.mp_player_record(i as u32).civ = civ;
			if civ == -1 {
				continue;
			}
			cx.gs.set_civ_in_play(civ, true);
			placed[at(i)] = 1;
		}
	} else {
		// The screen player is the scenario's first person, else player 1.
		let first = if scenario_players(&cx.gs.scenario) {
			cx.gs.scenario.first_human_player + 1
		} else {
			1
		};
		cx.ui.set_screen_player(first);
		let screen = cx.ui.screen_player();
		if start_at(cx.gs, screen) < 0 {
			error(cx);
		} else if screen_civ != -1 {
			placed[at(screen)] = 1;
			cx.gs.game.human_players |= bit(screen);
			cx.gs.set_civ_in_play(screen_civ, true);
			copy_leader(cx.gs, &leader, screen);
		}
		for i in 1..=count {
			let screen = cx.ui.screen_player();
			if i == screen || placed[at(i)] != 0 || start_at(cx.gs, i) < 0 {
				continue;
			}
			let civ = civs[civ_index(i, screen)];
			if civ == civ_count {
				continue;
			}
			placed[at(i)] = 1;
			cx.gs.set_civ_in_play(civ, true);
		}
		for i in 1..=count {
			let screen = cx.ui.screen_player();
			if i == screen || placed[at(i)] != 0 || start_at(cx.gs, i) < 0 {
				continue;
			}
			let slot = civ_index(i, screen);
			if civs[slot] != civ_count {
				continue;
			}
			let civ = random_civ(cx, i, count, &placed);
			civs[slot] = civ;
			if civ == -1 {
				continue;
			}
			cx.gs.set_civ_in_play(civ, true);
			placed[at(i)] = 1;
		}
	}

	// The start locations beside a sea of more than 20 tiles, then, where
	// the scenario has no SLOC records, the seafaring civilizations moved
	// to them.
	let mut coastal = [0i32; 32];
	for k in 1..32 {
		let location = start_at(cx.gs, k);
		if location < 0 {
			continue;
		}
		let half = cx.gs.scenario.map.width >> 1;
		if half == 0 {
			divide_error("game_start_players");
		}
		let index = (location as u32 & 0xffff) as i32;
		let y = index / half;
		let x = (y & 1) + (index % half) * 2;
		let sea = Civ3World::largest_adjacent_sea(
			cx.gs,
			(x as u32 & 0xffff) as i32,
			(y as u32 & 0xffff) as i32,
		);
		if sea != -1 {
			let continents = cx
				.gs
				.scenario
				.map
				.continents
				.as_deref()
				.expect("the map's landmasses, which its seas are");
			if cx.gs.continents[continents[at(sea)]].tile_count > COASTAL_SEA {
				coastal[at(k)] = 1;
			}
		}
	}
	if cx.gs.scenario.start_location_count == 0 {
		if !hotseat {
			for i in 1..=count {
				let screen = cx.ui.screen_player();
				let civ = if i == screen {
					screen_civ
				} else {
					civs[civ_index(i, screen)]
				};
				if civ < 0 || civ >= civ_count || !seafaring(cx.gs, civ) {
					continue;
				}
				if start_at(cx.gs, i) < 0 {
					continue;
				}
				move_to_coast(cx.gs, i, count, &mut coastal);
			}
		} else {
			// The people keep a coastal start location of their own; then
			// everyone's is swapped for one of the first eight slots'.
			for i in 0..=count {
				let player_record = record(cx, i);
				if !player_record.human() {
					continue;
				}
				let civ = player_record.civ;
				if civ == 0 || civ == -1 || !seafaring(cx.gs, civ) {
					continue;
				}
				if start_at(cx.gs, i) >= 0 && coastal[at(i)] == 1 {
					coastal[at(i)] = 0;
				}
			}
			for i in 0..=count {
				let player_record = record(cx, i);
				let kind = player_record.kind;
				if kind != mp_player::REMOTE && kind != mp_player::PERSON && kind != mp_player::AI {
					continue;
				}
				let civ = player_record.civ;
				if civ == 0 || civ == -1 || !seafaring(cx.gs, civ) {
					continue;
				}
				if start_at(cx.gs, i) < 0 {
					continue;
				}
				move_to_coast(cx.gs, i, 8, &mut coastal);
			}
		}
	}

	// Each player started at its place: the screen player first (in a
	// hotseat game the people), then the others.
	log_label(cx, LABEL_PLACING, 1);
	if hotseat {
		for i in 0..=count {
			if !record(cx, i).human() {
				continue;
			}
			cx.ui.set_screen_player(i);
			let civ = record(cx, i).civ;
			if start_at(cx.gs, i) < 0 || civ == -1 {
				continue;
			}
			cx.gs.game.active_players |= bit(i);
			start(cx, i, civ);
		}
		for i in 1..=count {
			let player_record = record(cx, i);
			if player_record.kind != mp_player::AI || placed[at(i)] == 0 || start_at(cx.gs, i) < 0 {
				continue;
			}
			if player_record.civ == civ_count {
				continue;
			}
			log_player(cx, i);
			cx.gs.game.active_players |= bit(i);
			let civ = record(cx, i).civ;
			start(cx, i, civ);
		}
	} else {
		let screen = cx.ui.screen_player();
		if start_at(cx.gs, screen) >= 0 && screen_civ != -1 {
			cx.gs.game.active_players |= bit(screen);
			start(cx, screen, screen_civ);
		}
		for i in 1..=count {
			let screen = cx.ui.screen_player();
			if i == screen || placed[at(i)] == 0 || start_at(cx.gs, i) < 0 {
				continue;
			}
			if civs[civ_index(i, screen)] == civ_count {
				continue;
			}
			log_player(cx, i);
			cx.gs.game.active_players |= bit(i);
			let screen = cx.ui.screen_player();
			let civ = civs[civ_index(i, screen)];
			start(cx, i, civ);
		}
	}
	cx.gs.game.last_player = cx.gs.game.active_players.count_ones() as i32 - 1;
	log_label(cx, LABEL_RELATIONS, 1);
	choose_colours(cx.gs, count);
	set_alliances(cx.gs, count);
	set_embassies(cx, count);
	log_progress(cx, 1, b"");
	// A hotseat or play-by-email game's people share this machine or its
	// game, so the machine's settings are no one person's.
	let person = if hotseat {
		0
	} else {
		bit(cx.ui.screen_player())
	};
	cx.ui.set_start_rates_pending(person);

	if started {
		cx.ui.end_busy(cx.gs, cx.es);
	}
	input::set_cursor(saved);
}

// The Dawn of Man popup's text parameters, and the label "and" between a
// list's last two.
const NONE: u32 = 0xffff_ffff;
const PARAM_LEADER: u32 = 0;
const PARAM_TITLE: u32 = 1;
const PARAM_RESEARCHER: u32 = 2;
const PARAM_TECHS: u32 = 3;
const PARAM_TRAITS: u32 = 4;
const PARAM_DATE: u32 = 5;
const PARAM_ADJECTIVE: u32 = 6;
const LABEL_AND: u32 = 0x510;
// The free techs' shortest list: the leader's own where the scenario has
// players and the screen player's (its slot less one) is custom, else
// four of its civilization's; the list shows four at most.
const DEFAULT_FREE_TECHS: i32 = 4;
const MOST_LISTED: usize = 4;
// The first turn's date, 4000 BC in years, whose title is none.
const FIRST_YEAR: i32 = -4000;

/// A list's separator after an item, `left` the items still to come:
/// " and " before the last, ", " before the others.
fn separate(cx: &mut Cx<'_>, left: i32) {
	if left == 1 {
		cx.es.temp_append(STR_SPACE.get());
		let and = crate::state::labels::get(cx.gs, cx.es, LABEL_AND)
			.unwrap_or_default()
			.to_vec();
		cx.es.temp_append(&and);
		cx.es.temp_append(STR_SPACE.get());
	} else if left != 0 {
		cx.es.temp_append(STR_COMMA_SPACE);
	}
}

fn param(cx: &mut Cx<'_>, k: u32, text: &[u8]) {
	text_param_string(cx.es, k, text, NONE as i32, NONE as i32);
}

fn temp_text(cx: &Cx<'_>) -> Vec<u8> {
	cx.es.temp_str.view().to_vec()
}

/// The Dawn of Man popup at startup or when reopening the scenario
/// introduction from the map. It includes the date, leader's title, era's
/// researcher, its civilization's traits and the free techs (four at most,
/// a list of links each: the first four, each later one taking the place of
/// the first kept one that costs the screen player less, by
/// player_tech_cost), and the script's DAWN_OF_MAN entry of what it has (a
/// scenario's DAWN_OF_SCENARIO, with the civilization's adjective and noun,
/// in scenario mode), "only OK" in a network game; its title
/// the scenario's or the era's (none at 4000 BC).
pub fn show_game_introduction(cx: &mut Cx<'_>) {
	let mut popup = Popup::new(cx, PopupKind::Shared);
	dawn_of_man(cx, &mut popup);
	popup.release(cx);
}

/// The body of show_game_introduction, with its game popup.
fn dawn_of_man(cx: &mut Cx<'_>, popup: &mut Popup) {
	if cx.gs.game.human_players as i32 <= 0 {
		return;
	}
	let screen_player = cx.ui.screen_player();
	cx.es.temp_str.data_mut()[0] = 0;
	append_current_date(cx);
	let date = temp_text(cx);
	param(cx, PARAM_DATE, &date);
	let name = Leader::leader_name(cx, screen_player);
	param(cx, PARAM_LEADER, &name);
	{
		let government = cx.gs.players[at(screen_player)].government;
		let gender = Leader::leader_gender(cx.gs, screen_player);
		let title = leader_title(cx, government, gender).to_vec();
		param(cx, PARAM_TITLE, &title);
	}
	let era = cx.gs.players[at(screen_player)].era;
	let researcher = Scenario::wise_men_name(cx, era as u32).to_vec();
	param(cx, PARAM_RESEARCHER, &researcher);
	let civ_index = cx.gs.players[at(screen_player)].race;
	let has_civ_bonus = |gs: &GameState, t: i32| race(gs, civ_index).has_civ_bonus(t);
	let mut traits = 0;
	for t in 0..8 {
		if has_civ_bonus(cx.gs, t) {
			traits += 1;
		}
	}
	cx.es.temp_str.data_mut()[0] = 0;
	let mut any_trait = false;
	let mut t = 0;
	while t < 8 && traits != 0 {
		let r#trait = t;
		t += 1;
		if !has_civ_bonus(cx.gs, r#trait) {
			continue;
		}
		cx.es.temp_append(STR_LINK_OPEN);
		any_trait = true;
		GameFlavor::append_trait_name(cx, r#trait);
		cx.es.temp_append(STR_LINK_EQUALS);
		cx.es.temp_append(STR_GCON_STRENGTHS);
		cx.es.temp_append(STR_LINK_CLOSE);
		traits -= 1;
		separate(cx, traits);
	}
	if any_trait {
		let text = temp_text(cx);
		param(cx, PARAM_TRAITS, &text);
	}

	// The leader's slot: its index less one, as the scenario's LEAD records
	// count the barbarians' out. A slot past the records has none of its
	// own.
	let slot = if screen_player >= 0 {
		screen_player - 1
	} else {
		screen_player
	};
	let own_slot = |gs: &GameState| -> Option<usize> {
		if !scenario_players(&gs.scenario) {
			return None;
		}
		let index = usize::try_from(slot).ok()?;
		let r = gs.scenario.leaders.as_deref()?.get(index)?;
		(r.custom_civ_data != 0).then_some(index)
	};
	let own = own_slot(cx.gs);
	fn own_record(gs: &GameState, index: usize) -> &LeaderInfo {
		&gs.scenario
			.leaders
			.as_deref()
			.expect("the LEAD records of a scenario with players")[index]
	}
	let free_techs = own.map_or(DEFAULT_FREE_TECHS, |index| {
		own_record(cx.gs, index).start_tech_count
	});
	let free_tech = |gs: &GameState, k: i32| -> i32 {
		match own {
			Some(index) => *scenario::record(own_record(gs, index).start_techs.as_deref(), k),
			None => race(gs, civ_index).free_tech(k),
		}
	};
	let mut listed = 0;
	for k in 0..free_techs {
		if free_tech(cx.gs, k) > -1 {
			listed += 1;
		}
	}
	if listed >= MOST_LISTED as i32 {
		listed = MOST_LISTED as i32;
	}
	cx.es.temp_str.data_mut()[0] = 0;
	let mut any_tech = false;
	let mut kept = [(-1i32, 0i32); MOST_LISTED];
	for k in 0..free_techs {
		let tech = free_tech(cx.gs, k);
		if tech <= -1 {
			continue;
		}
		let cost = Leader::tech_cost(cx.gs, screen_player, tech, true);
		if let Some(e) = kept.iter_mut().find(|e| e.0 == -1) {
			*e = (tech, cost);
			continue;
		}
		if let Some(e) = kept.iter_mut().find(|e| e.1 < cost) {
			*e = (tech, cost);
		}
	}
	let mut digits = [0u8; 16];
	let mut k = 0;
	while k < MOST_LISTED && listed > 0 {
		let tech = kept[k].0;
		k += 1;
		if tech == -1 {
			continue;
		}
		cx.es.temp_append(STR_LINK_OPEN);
		any_tech = true;
		let name = scenario::tech(cx.gs, tech).name.view().to_vec();
		cx.es.temp_append(&name);
		cx.es.temp_append(STR_LINK_EQUALS);
		write_decimal(&mut digits, cx.ui.civilopedia_link(tech, 6));
		cx.es.temp_append(until_nul(&digits));
		cx.es.temp_append(STR_LINK_CLOSE);
		listed -= 1;
		separate(cx, listed);
	}
	if any_tech {
		let text = temp_text(cx);
		param(cx, PARAM_TECHS, &text);
	}

	let scenario_intro = cx.gs.scenario.game_setup.is_scenario != 0;
	let key = if scenario_intro {
		let adjective = race(cx.gs, civ_index).adjective().to_vec();
		param(cx, PARAM_ADJECTIVE, &adjective);
		let noun = scenario::civilization(cx.gs, civ_index)
			.noun(cx.es)
			.to_vec();
		param(cx, PARAM_RESEARCHER, &noun);
		STR_DAWN_OF_SCENARIO
	} else if !any_tech {
		if any_trait {
			STR_DAWN_OF_MAN_NO_TECHS
		} else {
			STR_DAWN_OF_MAN_BARE
		}
	} else if any_trait {
		STR_DAWN_OF_MAN
	} else {
		STR_DAWN_OF_MAN_NO_BONUS
	};
	let flags = if is_multiplayer(cx.gs) { 0x4000 } else { 0 };
	popup.text(cx, key, NONE as i32, None, flags);
	if scenario_intro {
		let title = cx.gs.scenario.version.title.view().to_vec();
		popup.title(cx, &title);
	} else {
		let mut date = GameDate::new(cx.gs, BlockOwner::Frame, 0);
		let turn = cx.gs.game.turn;
		date.set_turn(cx.gs, turn);
		if date.unit != 0 || date.year == 0 || date.year != FIRST_YEAR {
			let era = cx.gs.players[at(screen_player)].era;
			let name = scenario::record(cx.gs.scenario.eras.as_deref(), era)
				.name
				.view()
				.to_vec();
			popup.title(cx, &name);
		}
	}
	popup.show(cx);
}

/// The save format set to the current one, which a new game is written in
/// (setup_game inlines it).
pub fn save_version_reset(gs: &mut GameState) {
	gs.save_major = CURRENT_SAVE_MAJOR;
	gs.save_minor = CURRENT_SAVE_MINOR;
}

impl GameFlavor {
	/// append_trait_name(trait): the trait's name (its label, through the
	/// text buffer's check) appended to the temporary string. Its callers'
	/// ecx is the scenario's flavours, which it does not read.
	pub fn append_trait_name(cx: &mut Cx<'_>, r#trait: i32) {
		let label = labels::TRAITS.wrapping_add((r#trait as u32).wrapping_mul(4));
		let name = crate::state::labels::get(cx.gs, cx.es, label)
			.unwrap_or_default()
			.to_vec();
		cx.es.temp_append(&name);
	}
}

#[cfg(test)]
pub(crate) mod tests {
	use crate::state::GameState;

	/// Exposes start-up colour and alliance selection for diplomacy tests.
	pub(crate) fn choose_colours(gs: &mut GameState, count: i32) {
		super::choose_colours(gs, count);
	}

	pub(crate) fn set_alliances(gs: &mut GameState, count: i32) {
		super::set_alliances(gs, count);
	}
}
