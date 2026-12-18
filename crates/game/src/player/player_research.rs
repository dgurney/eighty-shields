//! A player's research: the science of its cities, a tech's cost and the
//! turns to it, whether it may research a tech, the research of a turn and
//! the Great Library's techs.

use civ3_base::FixedString;
use civ3_base::crt::strings::write_decimal;
use civ3_base::literals::source::{STR_CLOSE_PAREN, STR_DASH_DASH, STR_OPEN_PAREN, STR_SPACE};
use civ3_base::text::cstr;
use civ3_base::x86::{bit, checked_div, ftol};
use civ3_engine::flc::Sprite;
use civ3_engine::graphics::snippets::{text_param_link, text_param_string};
use civ3_engine::state::EngineState;

use crate::audio_policy::update_build_music;
use crate::city::{City, TradeBenefit};
use crate::constants::FLOAT_1_25;
use crate::interface::{Popup, PopupKind};
use crate::labels;
use crate::net::multiplayer::is_multiplayer;
use crate::player::player_names::custom_text;
use crate::player::player_names::leader_title;
use crate::player::player_queries::{cities_of, knows};
use crate::player::{CustomText, Leader};
use crate::scenario::Scenario;
use crate::state::{Cx, GameState, find_city, player, scenario};

const STR_TECH_ACQUIRED_ONE_SOURCE: &[u8] = b"TECH_ACQUIRED_ONE_SOURCE";
const STR_TECH_ACQUIRED_TWO_SOURCES: &[u8] = b"TECH_ACQUIRED_TWO_SOURCES";
const STR_TECH_ADVANCED: &[u8] = b"TECH_ADVANCED";
const STR_TECH_FIRST: &[u8] = b"TECH_FIRST";

// The difficulty's cost factor of a person's, and the most that counts.
const PERSON_FACTOR: i32 = 10;
const MOST_FACTOR: i32 = 10;
// Game::flags' accelerated production, which halves the cost factor.
const ACCELERATED: u32 = 0x200;
// The turns to a tech without science.
const NEVER: i32 = 9999;
// The Great Library's wonder flag (BLDG wonder_flags), and the players that
// must know a tech for it to give it.
const GREAT_LIBRARY: u32 = 2;
const LIBRARY_KNOWERS: i32 = 2;
// Its civilopedia link's kind of a tech, and the Science Advisor.
const LINK_TECH: i32 = 6;
const SCIENCE_ADVISOR: i32 = 5;

fn id_of(gs: &GameState, player: i32) -> i32 {
	gs.players[player as usize].id
}

fn human(gs: &GameState, player: i32) -> bool {
	gs.game.human_players & bit(id_of(gs, player)) != 0
}

/// The cost factor of the game's difficulty, a person's (or `full`'s) 10,
/// halved under accelerated production, from 1 to 10.
fn cost_factor(gs: &GameState, player: i32, full: bool) -> i32 {
	let mut f = if human(gs, player) || full {
		PERSON_FACTOR
	} else {
		scenario::difficulty(gs, gs.game.difficulty).cost_factor
	};
	if gs.game.flags & ACCELERATED != 0 {
		f /= 2;
	}
	f.clamp(1, MOST_FACTOR)
}

/// A player's science of a turn: its cities' specialists' and their
/// science, a quarter more in a scientific age, truncated.
fn science(gs: &mut GameState, player: i32) -> i32 {
	let id = id_of(gs, player);
	let mut sum = 0;
	let mut i = 0;
	while i <= gs.city_list.last {
		if let Some(city) = find_city(gs, i)
			&& i32::from(gs.cities[city].owner) == id
		{
			sum += City::specialist_benefit(gs, city, TradeBenefit::Science, false);
		}
		i += 1;
	}
	sum += Leader::total_money_for_science(gs, player);
	if Leader::is_age_of_science_active(gs, player) {
		sum = ftol(f64::from(sum) * f64::from(FLOAT_1_25));
	}
	sum
}

/// A player's name in a city of the Great Library's: its own noun, else its
/// civilization's.
fn noun(gs: &GameState, es: &mut EngineState, other: i32) -> Vec<u8> {
	let leader = player(gs, other as u32);
	if leader.custom_noun.data()[0] != 0 {
		return custom_text(leader, CustomText::Noun);
	}
	scenario::civilization(gs, leader.race).noun(es).to_vec()
}

// The research goals (the player's TechQueue): the index of an item, C's
// remainder of 256. A count that the reached goal's pop takes below none (a
// person's research reached with no goal) puts a goal before the items,
// where the original writes before them; the rewrite takes the index round
// the ring.
fn ring_index(i: i32) -> usize {
	i.rem_euclid(256) as usize
}

fn front(gs: &GameState, player: i32) -> i32 {
	let r = &gs.players[player as usize].research_goals;
	r.items[ring_index(r.start)]
}

fn pop_front(gs: &mut GameState, player: i32) {
	let r = &mut gs.players[player as usize].research_goals;
	r.count -= 1;
	r.start = (r.start + 1) % 256;
	r.changed = 1;
}

fn push_back(gs: &mut GameState, player: i32, tech: i32) {
	let r = &mut gs.players[player as usize].research_goals;
	r.items[ring_index(r.start + r.count)] = tech;
	r.changed = 1;
	r.count += 1;
}

/// The goal alone where it is another than the first, else as it is; the
/// first set where there is none.
fn set_goal(gs: &mut GameState, player: i32, tech: i32) {
	let first = front(gs, player);
	let r = &mut gs.players[player as usize].research_goals;
	if r.count != 0 {
		if tech == first {
			return;
		}
		r.start = 0;
		r.count = 0;
		r.items[0] = tech;
	} else {
		r.items[ring_index(r.start)] = tech;
	}
	r.changed = 1;
	r.count += 1;
}

/// Whether it could research a tech now: one it lacks, below the count, of
/// its era or before, whose prerequisites it knows (has_tech's, which knows
/// -1).
fn researchable(gs: &GameState, player: i32, tech: i32) -> bool {
	if Leader::has_tech(gs, player, tech) || tech >= gs.scenario.tech_count {
		return false;
	}
	let record = scenario::tech(gs, tech);
	if record.era > gs.players[player as usize].era || record.era == -1 {
		return false;
	}
	record
		.prerequisites
		.iter()
		.all(|&pre| Leader::has_tech(gs, player, pre))
}

/// The goals that it can no longer research, dropped from the front.
fn drop_spent_goals(gs: &mut GameState, player: i32) {
	while gs.players[player as usize].research_goals.count != 0
		&& !researchable(gs, player, front(gs, player))
	{
		pop_front(gs, player);
	}
}

/// "turn" or "turns", by the labels.
fn turns_label(gs: &GameState, es: &EngineState, turns: i32) -> Vec<u8> {
	let offset = if turns == 1 {
		labels::TURN
	} else {
		labels::TURNS
	};
	crate::state::labels::get(gs, es, offset)
		.unwrap_or_default()
		.to_vec()
}

impl Leader {
	/// Its cities' science yields. The original leaves the player in ecx,
	/// which a caller reads.
	pub fn total_money_for_science(gs: &GameState, player: i32) -> i32 {
		cities_of(gs, id_of(gs, player))
			.map(|city| gs.cities[city].yields[City::SCIENCE as usize])
			.sum()
	}

	/// Whether its scientific age lasts.
	pub fn is_age_of_science_active(gs: &GameState, player: i32) -> bool {
		let leader = &gs.players[player as usize];
		leader.age_flags & 1 != 0 && gs.game.turn <= leader.science_age_end
	}

	/// A tech's cost (`full`: at a person's factor). The future tech's cost
	/// is the RULE's; a tech's is its own, times the share of the players in
	/// the game it has contact with that do not know it ((7n - 7) / 4 of n
	/// players). Then the world size's tech rate over ten times the
	/// difficulty's factor (at most 10), at least 1.
	pub fn tech_cost(gs: &GameState, player: i32, tech: i32, full: bool) -> i32 {
		let count = gs.scenario.tech_count;
		let base = if tech == count {
			gs.scenario.rules.future_tech_cost * cost_factor(gs, player, full)
		} else {
			let raw = scenario::tech(gs, tech).cost * cost_factor(gs, player, full);
			let contact = &gs.players[player as usize].contact;
			let knowers = (1..Leader::COUNT as usize)
				.filter(|&q| {
					let b = bit(gs.players[q].id);
					gs.game.active_players & b != 0
						&& contact[q] & Leader::HAS_CONTACT != 0
						&& (tech == -1 || (tech != count && knows(gs, b, tech)))
				})
				.count() as i32;
			let share = (gs.game.active_players.count_ones() as i32 * 7 - 7) / 4;
			checked_div((share - knowers) * raw, share, "Leader::tech_cost")
		};
		let size = gs.scenario.map.world.world_size;
		let rate = scenario::record(gs.scenario.world_sizes.as_deref(), size).tech_rate;
		let factor = scenario::difficulty(gs, gs.game.difficulty)
			.cost_factor
			.min(MOST_FACTOR);
		checked_div(rate * base, factor * 10, "Leader::tech_cost").max(1)
	}

	/// That cost held between the RULE's least and most turns of research
	/// times the science of a turn; for the tech it researches, the bulbs it
	/// has plus what is left, between the turns left to the least and to the
	/// most.
	pub fn adjusted_tech_cost(gs: &mut GameState, player: i32, tech: i32, full: bool) -> i32 {
		if tech == -1 {
			return 0;
		}
		let base = Leader::tech_cost(gs, player, tech, full);
		let sci = science(gs, player);
		let most = gs.scenario.rules.max_research_turns;
		let least = gs.scenario.rules.min_research_turns;
		let leader = &gs.players[player as usize];
		if tech == leader.research {
			let to_most = (most - leader.research_turns).max(0);
			if sci == 0 {
				return leader.research_bulbs + to_most;
			}
			let to_least = (least - leader.research_turns).max(0);
			let (hi, lo) = (to_most * sci, to_least * sci);
			let left = (base - leader.research_bulbs).max(0);
			let r = if hi < lo || left < lo {
				lo
			} else if left > hi {
				hi
			} else {
				left
			};
			return r + leader.research_bulbs;
		}
		let lo = if sci == 0 { least } else { least * sci };
		let hi = if sci == 0 { most } else { most * sci };
		if hi < lo || base < lo {
			return lo;
		}
		base.min(hi)
	}

	/// The turns of research to a tech at its science (`left`: less the
	/// bulbs it has, for the tech it researches), at least 1; 9999 without
	/// science.
	pub fn tech_turns_left(gs: &mut GameState, player: i32, tech: i32, left: bool) -> i32 {
		if tech == -1 {
			return 0;
		}
		let sci = Leader::total_science(gs, player);
		if sci == 0 {
			return NEVER;
		}
		let mut cost = Leader::adjusted_tech_cost(gs, player, tech, false);
		let leader = &gs.players[player as usize];
		if left && leader.research == tech {
			cost -= leader.research_bulbs;
		}
		if cost <= 0 {
			return 1;
		}
		let mut turns = checked_div(cost, sci, "Leader::tech_turns_left");
		if sci * turns < cost {
			turns += 1;
		}
		turns.max(1)
	}

	/// Its science a turn (0x0055d810): its cities' specialists' and their
	/// science, a quarter more in a scientific age (truncated).
	pub fn total_science(gs: &mut GameState, player: i32) -> i32 {
		science(gs, player)
	}

	/// The turns to `tech` (tech_turns_left's, which the original
	/// inlines) put after `text` (0x00566270): the number, or "--" where it
	/// has no science, and "turn" or "turns".
	pub fn tech_turns_left_string(
		cx: &mut Cx<'_>,
		player: i32,
		text: &mut [u8],
		tech: i32,
		left: bool,
	) {
		let turns = Leader::tech_turns_left(cx.gs, player, tech, left);
		if turns == NEVER {
			cstr::append(text, STR_DASH_DASH);
		} else {
			let end = cstr::len(text);
			write_decimal(&mut text[end..], turns);
		}
		cstr::append(text, STR_SPACE.get());
		let label = turns_label(cx.gs, cx.es, turns);
		cstr::append(text, &label);
	}

	/// The name of what it researches put after `text` (0x00561350): the
	/// tech's, or "Future Tech" and the number of the next.
	pub fn researching_tech_name(cx: &mut Cx<'_>, player: i32, text: &mut [u8]) {
		let leader = &cx.gs.players[player as usize];
		if leader.research != cx.gs.scenario.tech_count {
			let name = scenario::tech(cx.gs, leader.research).name.view().to_vec();
			cstr::append(text, &name);
			return;
		}
		let future = leader.future_techs;
		let label = crate::state::labels::get(cx.gs, cx.es, labels::FUTURE_TECH)
			.unwrap_or_default()
			.to_vec();
		cstr::append(text, &label);
		cstr::append(text, STR_SPACE.get());
		let end = cstr::len(text);
		write_decimal(&mut text[end..], future + 1);
	}

	/// A tech it lacks, below the tech count, of its era or before, whose
	/// prerequisites it knows (or that have none).
	pub fn tech_available(gs: &GameState, player: i32, tech: i32) -> bool {
		let leader = &gs.players[player as usize];
		let count = gs.scenario.tech_count;
		if tech == -1 || (tech != count && knows(gs, bit(leader.id), tech)) || tech >= count {
			return false;
		}
		let record = scenario::tech(gs, tech);
		if record.era > leader.era || record.era == -1 {
			return false;
		}
		record
			.prerequisites
			.iter()
			.all(|&pre| pre == -1 || (pre != count && knows(gs, bit(leader.id), pre)))
	}

	/// The research of a turn: with science, a turn more of research, and
	/// the tech once its bulbs reach the cost (an AI without research
	/// chooses one first). Then the Great Library's techs, and a new
	/// research where it has bulbs and none.
	pub fn tech_upkeep(cx: &mut Cx<'_>, player: i32) {
		let player_index = player as usize;
		if cx.gs.players[player_index].city_count == 0 {
			return;
		}
		if cx.gs.players[player_index].research != -1 && science(cx.gs, player) > 0 {
			let leader = &mut cx.gs.players[player_index];
			let bulbs = leader.research_bulbs;
			leader.research_turns += 1;
			let research = leader.research;
			if bulbs >= Leader::adjusted_tech_cost(cx.gs, player, research, false) {
				let mut t = cx.gs.players[player_index].research;
				if t == -1 {
					t = Leader::ai_choose_new_tech(cx.gs, player, true);
				}
				if t != -1 {
					if is_multiplayer(cx.gs) {
						let id = id_of(cx.gs, player);
						cx.ui.send_tech_achieved(cx.gs, cx.es, id, t, 1, 1, 1);
					} else {
						Leader::tech_achieved(cx, player, t, true, 1, true);
					}
				}
			}
		}
		Leader::free_techs_from_great_library(cx, player);
		let leader = &cx.gs.players[player_index];
		if leader.research_bulbs < 0 || leader.research != -1 {
			return;
		}
		let next = Leader::tech_pick(cx, player, false);
		let leader = &mut cx.gs.players[player_index];
		if next != leader.research {
			leader.research = next;
			leader.research_bulbs = 0;
			leader.research_turns = 0;
		}
		if is_multiplayer(cx.gs) && id_of(cx.gs, player) == cx.ui.screen_player() {
			let research = cx.gs.players[player_index].research;
			cx.ui.send_set_researching(cx.gs, cx.es, research);
		}
	}

	/// With the Great Library, each tech of its era or before that it lacks
	/// and could research, which two players in the game that have contact
	/// with it know, is given to it; for the tech it researches, it notes
	/// the first and last of them.
	pub fn free_techs_from_great_library(cx: &mut Cx<'_>, player: i32) {
		let player_index = player as usize;
		if Leader::count_wonders_with_flag(cx.gs, player, GREAT_LIBRARY, None) <= 0 {
			return;
		}
		for tech in 0..cx.gs.scenario.tech_count {
			if !researchable(cx.gs, player, tech) {
				continue;
			}
			let gs = &*cx.gs;
			let (mut first, mut last, mut knowers) = (-1, -1, 0);
			let id = gs.players[player_index].id;
			for other in 1..Leader::COUNT as i32 {
				let b = bit(gs.players[other as usize].id);
				if gs.game.active_players & b == 0
					|| gs.players[other as usize].contact[id as usize] & Leader::HAS_CONTACT == 0
				{
					continue;
				}
				if tech != -1 && (tech == gs.scenario.tech_count || !knows(gs, b, tech)) {
					continue;
				}
				if first == -1 {
					first = other;
				} else {
					last = other;
				}
				knowers += 1;
			}
			if knowers < LIBRARY_KNOWERS {
				continue;
			}
			if cx.gs.players[player_index].research == tech {
				cx.gs.players[player_index].tech_acquired_pending = 1;
				let first_noun = noun(cx.gs, cx.es, first);
				cx.gs.players[player_index].copy_tech_source(false, &first_noun);
				let last_noun = noun(cx.gs, cx.es, last);
				cx.gs.players[player_index].copy_tech_source(true, &last_noun);
				cx.gs.players[player_index].acquired_tech = tech;
			}
			let silent = u32::from(cx.gs.players[player_index].research == tech);
			if is_multiplayer(cx.gs) {
				let id = id_of(cx.gs, player);
				cx.ui
					.send_tech_achieved(cx.gs, cx.es, id, tech, 0, silent as u8, 1);
			} else {
				Leader::tech_achieved(cx, player, tech, false, silent, true);
			}
		}
	}

	/// Its next research. An AI, a player of a network game, or any while
	/// the diplomacy screen is open takes the first goal it can still
	/// research, or the one its slot 0x58 chooses, made the goal. A person
	/// chooses on the popup of the techs it can research, which opens on its
	/// goal or the suggestion (player_suggest_research), with its turns to
	/// each, after the goal it reached (`goal_reached`: popped from the
	/// goals) or the Great Library's gift; none to choose among makes the
	/// future tech the goal. The research's menu, its list and the popup's
	/// picture, a sprite of the frame's, are made and ended whatever the
	/// branch.
	pub fn tech_pick(cx: &mut Cx<'_>, player: i32, goal_reached: bool) -> i32 {
		let player_index = player as usize;
		let mut turns_text = FixedString::<16>::new();
		cx.ui.research_menu_open(cx.gs, cx.es);
		let picture = cx.es.sprites.insert(Sprite::default());
		cx.ui.research_list_open(cx.gs, cx.es);
		// The game's popup, where the person chose on it.
		let mut shown_on: Option<Popup> = None;
		if human(cx.gs, player) && !cx.ui.in_diplomacy() && !is_multiplayer(cx.gs) {
			let popup = shown_on.insert(Popup::new(cx, PopupKind::Shared));
			let mut reached = 0;
			if goal_reached {
				let r = &mut cx.gs.players[player_index].research_goals;
				reached = r.items[ring_index(r.start)];
				r.count -= 1;
				r.start = (r.start + 1) % 256;
				r.changed = 1;
				update_build_music(cx);
			}
			let leader = &cx.gs.players[player_index];
			let gender = if leader.custom_leader_name.data()[0] != 0 {
				leader.custom_gender
			} else {
				scenario::civilization(cx.gs, leader.race).leader_gender
			};
			let government = leader.government;
			let title = leader_title(cx, government, gender).to_vec();
			text_param(cx.es, 0, &title);
			let era = cx.gs.players[player_index].era;
			let researcher = Scenario::wise_men_name(cx, era as u32).to_vec();
			text_param(cx.es, 1, &researcher);
			cx.ui.research_menu_create(cx.gs, cx.es);
			drop_spent_goals(cx.gs, player);
			let link = |cx: &Cx<'_>, tech_id: i32| cx.ui.civilopedia_link(tech_id, LINK_TECH);
			let chosen = if cx.gs.players[player_index].research_goals.count != 0 {
				front(cx.gs, player)
			} else {
				let id = id_of(cx.gs, player);
				Leader::ai_choose_new_tech(cx.gs, id, false)
			};
			if chosen == cx.gs.scenario.tech_count || chosen == -1 {
				let count = cx.gs.scenario.tech_count;
				push_back(cx.gs, player, count);
				// The first text parameter's list, which the choice's popup may
				// name, dropped.
				cx.es.text_param_lists[0].picker = None;
			} else {
				// A line of the list: the tech's name and its turns.
				let line = |cx: &mut Cx<'_>, turns_text: &mut FixedString<16>, tech_id: i32| {
					cx.es.temp_str.data_mut()[0] = 0;
					let name = scenario::tech(cx.gs, tech_id).name.view().to_vec();
					cx.es.temp_append(&name);
					cx.es.temp_append(STR_SPACE.get());
					cx.es.temp_append(STR_OPEN_PAREN.get());
					let turns = Leader::tech_turns_left(cx.gs, player, tech_id, true);
					if turns == NEVER {
						cx.es.temp_append(STR_DASH_DASH);
					} else {
						write_decimal(turns_text.data_mut(), turns);
						cx.es.temp_append(turns_text.view());
					}
					cx.es.temp_append(STR_SPACE.get());
					let label = turns_label(cx.gs, cx.es, turns);
					cx.es.temp_append(&label);
					cx.es.temp_append(STR_CLOSE_PAREN.get());
				};
				line(cx, &mut turns_text, chosen);
				let text = cx.es.temp_str.view().to_vec();
				let first_link = link(cx, chosen);
				cx.ui.research_list_first(cx.gs, cx.es, &text, first_link);
				for tech in 0..cx.gs.scenario.tech_count {
					if tech == chosen || !researchable(cx.gs, player, tech) {
						continue;
					}
					line(cx, &mut turns_text, tech);
					let text = cx.es.temp_str.view().to_vec();
					let tech_link = link(cx, tech);
					cx.ui.research_list_add(cx.gs, cx.es, &text, tech_link);
				}
				// The popup's text, and its picture of a tech.
				let show_picture = |cx: &mut Cx<'_>, popup: &mut Popup, tech_id: i32| {
					cx.ui.tech_picture(cx.gs, cx.es, tech_id, picture);
					popup.sprite_picture(cx, picture, tech_id);
				};
				let popup_text = |cx: &mut Cx<'_>, popup: &mut Popup, key: &[u8]| {
					cx.ui.large_scroll_bars(cx.gs, cx.es);
					popup.text(cx, key, -1, None, 0);
				};
				if goal_reached {
					let name = scenario::tech(cx.gs, reached).name.view().to_vec();
					let reached_link = link(cx, reached);
					text_param_link(cx.es, 0, &name, reached_link);
					popup_text(cx, popup, STR_TECH_ADVANCED);
					show_picture(cx, popup, reached);
				} else if cx.gs.players[player_index].tech_acquired_pending != 0 {
					let leader = &cx.gs.players[player_index];
					let first = leader.tech_acquired_first_source.view().to_vec();
					let second = leader.tech_acquired_second_source.view().to_vec();
					let has_second = leader.tech_acquired_second_source.data()[0] != 0;
					let gift = leader.acquired_tech;
					cx.ui.large_scroll_bars(cx.gs, cx.es);
					text_param(cx.es, 2, &first);
					if has_second {
						text_param(cx.es, 3, &second);
						let name = scenario::tech(cx.gs, gift).name.view().to_vec();
						text_param(cx.es, 4, &name);
						popup.text(cx, STR_TECH_ACQUIRED_TWO_SOURCES, -1, None, 0);
					} else {
						let name = scenario::tech(cx.gs, gift).name.view().to_vec();
						text_param(cx.es, 3, &name);
						popup.text(cx, STR_TECH_ACQUIRED_ONE_SOURCE, -1, None, 0);
					}
					let acquired = cx.gs.players[player_index].acquired_tech;
					show_picture(cx, popup, acquired);
					let leader = &mut cx.gs.players[player_index];
					leader.tech_acquired_pending = 0;
					leader.tech_acquired_first_source.data_mut()[0] = 0;
					leader.tech_acquired_second_source.data_mut()[0] = 0;
					leader.acquired_tech = -1;
				} else {
					popup_text(cx, popup, STR_TECH_FIRST);
				}
				// The choice, until it is one: a network game's at once; the
				// first choice, else the Science Advisor, where the goal set
				// from the list's choice is the one to research.
				let t = loop {
					let t = if is_multiplayer(cx.gs) || popup.show(cx) == 0 {
						cx.ui.research_list_chosen(cx.gs, cx.es)
					} else {
						let selected = cx.ui.research_list_chosen(cx.gs, cx.es);
						set_goal(cx.gs, player, selected);
						cx.ui.open_advisor(cx.gs, cx.es, SCIENCE_ADVISOR);
						front(cx.gs, player)
					};
					if t != -1 {
						break t;
					}
				};
				set_goal(cx.gs, player, t);
				// The first text parameter's list, which the choice's popup may
				// name, dropped.
				cx.es.text_param_lists[0].picker = None;
			}
		} else {
			drop_spent_goals(cx.gs, player);
			if cx.gs.players[player_index].research_goals.count == 0 {
				let choice = Leader::ai_choose_new_tech(cx.gs, player, true);
				push_back(cx.gs, player, choice);
			}
		}
		let next = front(cx.gs, player);
		cx.ui.research_list_close(cx.gs, cx.es);
		if let Some(popup) = shown_on.as_mut() {
			popup.drop_picture(cx, picture);
		}
		if let Some(mut sprite) = cx.es.sprites.remove(picture) {
			sprite.close(cx.es);
		}
		cx.ui.research_menu_close(cx.gs, cx.es);
		if let Some(popup) = shown_on {
			popup.release(cx);
		}
		next
	}

	/// The writers (0x00562380, 0x00502d90, 0x005a9390) strcpy a
	/// civilization noun, of up to 39 characters from custom_noun or
	/// GameRace::noun (both char[40]), into a TECH_ACQUIRED source (the
	/// second, or the first) of 32; here a longer noun is cut to fit it.
	pub fn copy_tech_source(&mut self, second: bool, noun: &[u8]) {
		let dst = if second {
			&mut self.tech_acquired_second_source
		} else {
			&mut self.tech_acquired_first_source
		};
		dst.assign_truncated(noun);
	}
}

fn text_param(es: &mut EngineState, i: u32, text: &[u8]) {
	text_param_string(es, i, text, -1, -1);
}
