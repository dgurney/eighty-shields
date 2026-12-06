//! A player's research: the science of its cities, a tech's cost and the
//! turns to it, whether it may research a tech, the research of a turn and
//! the Great Library's techs.

use civ3_base::FixedString;
use civ3_base::crt::strings::write_decimal;
use civ3_base::literals::source::{str_close_paren, str_dash_dash, str_open_paren, str_space};
use civ3_base::string;
use civ3_base::text::{TextRead, cstr};
use civ3_base::x86::{bit, checked_div, ftol};
use civ3_engine::flc::Sprite;
use civ3_engine::graphics::snippets::{text_param_link, text_param_string};
use civ3_engine::state::EngineState;

use crate::audio_policy::map_music_next_track;
use crate::city::City;
use crate::constants::float_1_25;
use crate::interface::{Popup, PopupKind};
use crate::labels;
use crate::net::multiplayer::is_multiplayer;
use crate::player::player_names::custom_text;
use crate::player::player_names::leader_title;
use crate::player::player_queries::knows;
use crate::player::{CustomText, Player};
use crate::scenario::Scenario;
use crate::state::{Cx, GameState, find_city, player, scenario};

string!(str_tech_acquired_one_source = b"TECH_ACQUIRED_ONE_SOURCE");
string!(str_tech_acquired_two_sources = b"TECH_ACQUIRED_TWO_SOURCES");
string!(str_tech_advanced = b"TECH_ADVANCED");
string!(str_tech_first = b"TECH_FIRST");

// The commerce of a city's science (net_commerce's kind).
const science_kind: i32 = 1;
// The difficulty's cost factor of a person's, and the most that counts.
const person_factor: i32 = 10;
const most_factor: i32 = 10;
// Game::flags' accelerated production, which halves the cost factor.
const accelerated: u32 = 0x200;
// The turns to a tech without science.
const never: i32 = 9999;
// The Great Library's wonder flag (BLDG wonder_flags), and the players that
// must know a tech for it to give it.
const great_library: u32 = 2;
const library_knowers: i32 = 2;
// Its civilopedia link's kind of a tech, and the Science Advisor.
const link_tech: i32 = 6;
const science_advisor: i32 = 5;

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
		person_factor
	} else {
		scenario::difficulty(gs, gs.game.difficulty).cost_factor
	};
	if gs.game.flags & accelerated != 0 {
		f /= 2;
	}
	if f < 1 {
		1
	} else if f > most_factor {
		most_factor
	} else {
		f
	}
}

/// A player's science of a turn: its cities' specialists' (called as the
/// original calls it) and their science, a quarter more in a scientific
/// age, truncated.
fn science(gs: &mut GameState, player: i32, ask_age: bool) -> i32 {
	let id = id_of(gs, player);
	let mut sum = 0;
	let mut i = 0;
	while i <= gs.city_list.last {
		if let Some(city) = find_city(gs, i)
			&& i32::from(gs.cities[city].owner) == id
		{
			sum += City::specialist_commerce(gs, city, science_kind, false);
		}
		i += 1;
	}
	sum += Player::cities_science(gs, player);
	let age = if ask_age {
		Player::in_science_age(gs, player)
	} else {
		let p = &gs.players[player as usize];
		p.age_flags & 1 != 0 && gs.game.turn <= p.science_age_end
	};
	if age {
		sum = ftol(f64::from(sum) * f64::from(*float_1_25.get()));
	}
	sum
}

/// A player's name in a city of the Great Library's: its own noun, else its
/// civilization's.
fn noun(gs: &GameState, es: &mut EngineState, q: i32) -> Vec<u8> {
	let p = player(gs, q as u32);
	if p.custom_noun.data()[0] != 0 {
		return custom_text(p, CustomText::noun);
	}
	scenario::civilization(gs, p.race).get_noun(es).to_vec()
}

// The research goals (the player's Ring): the index of an item, C's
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

fn push_back(gs: &mut GameState, player: i32, t: i32) {
	let r = &mut gs.players[player as usize].research_goals;
	r.items[ring_index(r.start + r.count)] = t;
	r.changed = 1;
	r.count += 1;
}

/// The goal alone where it is another than the first, else as it is; the
/// first set where there is none.
fn set_goal(gs: &mut GameState, player: i32, t: i32) {
	let first = front(gs, player);
	let r = &mut gs.players[player as usize].research_goals;
	if r.count != 0 {
		if t == first {
			return;
		}
		r.start = 0;
		r.count = 0;
		r.items[0] = t;
	} else {
		r.items[ring_index(r.start)] = t;
	}
	r.changed = 1;
	r.count += 1;
}

/// Whether it could research a tech now: one it lacks, below the count, of
/// its era or before, whose prerequisites it knows (has_tech's, which knows
/// -1).
fn researchable(gs: &GameState, player: i32, t: i32) -> bool {
	if Player::has_tech(gs, player, t) || t >= gs.scenario.tech_count {
		return false;
	}
	let era = scenario::tech(gs, t).era;
	if era > gs.players[player as usize].era || era == -1 {
		return false;
	}
	for k in 0..4 {
		if !Player::has_tech(gs, player, scenario::tech(gs, t).prerequisites[k]) {
			return false;
		}
	}
	true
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
		labels::turn
	} else {
		labels::turns
	};
	crate::state::labels::get(gs, es, offset)
		.unwrap_or_default()
		.to_vec()
}

impl Player {
	/// Its cities' science yields. The original leaves the player in ecx,
	/// which a caller reads.
	pub fn cities_science(gs: &mut GameState, player: i32) -> i32 {
		let id = id_of(gs, player);
		let mut sum = 0;
		let mut i = 0;
		while i <= gs.city_list.last {
			if let Some(city) = find_city(gs, i)
				&& i32::from(gs.cities[city].owner) == id
			{
				sum += gs.cities[city].yields[City::science as usize];
			}
			i += 1;
		}
		sum
	}

	/// Whether its scientific age lasts.
	pub fn in_science_age(gs: &mut GameState, player: i32) -> bool {
		let p = &gs.players[player as usize];
		p.age_flags & 1 != 0 && gs.game.turn <= p.science_age_end
	}

	/// A tech's cost (`full`: at a person's factor). The future tech's cost
	/// is the RULE's; a tech's is its own, times the share of the players in
	/// the game it has contact with that do not know it ((7n - 7) / 4 of n
	/// players). Then the world size's tech rate over ten times the
	/// difficulty's factor (at most 10), at least 1.
	pub fn tech_cost(gs: &mut GameState, player: i32, tech: i32, full: bool) -> i32 {
		let t = tech;
		let count = gs.scenario.tech_count;
		let base = if t == count {
			gs.scenario.rules.future_tech_cost * cost_factor(gs, player, full)
		} else {
			let raw = scenario::tech(gs, t).cost * cost_factor(gs, player, full);
			let mut knowers = 0;
			for q in 1..Player::count as usize {
				let b = bit(gs.players[q].id);
				if gs.game.player_bits & b != 0
					&& gs.players[player as usize].contact[q] & Player::has_contact != 0
					&& (t == -1 || (t != count && knows(gs, b, t)))
				{
					knowers += 1;
				}
			}
			let share = (gs.game.player_bits.count_ones() as i32 * 7 - 7) / 4;
			checked_div((share - knowers) * raw, share, "Player::tech_cost")
		};
		let size = gs.scenario.map.world.world_size;
		let rate = scenario::record(&gs.scenario.world_sizes, size).tech_rate;
		let mut factor = scenario::difficulty(gs, gs.game.difficulty).cost_factor;
		if factor > most_factor {
			factor = most_factor;
		}
		let cost = checked_div(rate * base, factor * 10, "Player::tech_cost");
		if cost <= 1 { 1 } else { cost }
	}

	/// That cost held between the RULE's least and most turns of research
	/// times the science of a turn; for the tech it researches, the bulbs it
	/// has plus what is left, between the turns left to the least and to the
	/// most.
	pub fn research_cost(gs: &mut GameState, player: i32, tech: i32, full: bool) -> i32 {
		let t = tech;
		if t == -1 {
			return 0;
		}
		let base = Player::tech_cost(gs, player, t, full);
		let sci = science(gs, player, true);
		let most = gs.scenario.rules.max_research_turns;
		let least = gs.scenario.rules.min_research_turns;
		let p = &gs.players[player as usize];
		if t == p.research {
			let to_most = (most - p.research_turns).max(0);
			if sci == 0 {
				return p.research_bulbs + to_most;
			}
			let to_least = (least - p.research_turns).max(0);
			let (hi, lo) = (to_most * sci, to_least * sci);
			let left = (base - p.research_bulbs).max(0);
			let r = if hi < lo || left < lo {
				lo
			} else if left > hi {
				hi
			} else {
				left
			};
			return r + p.research_bulbs;
		}
		let lo = if sci == 0 { least } else { least * sci };
		let hi = if sci == 0 { most } else { most * sci };
		if hi < lo || base < lo {
			return lo;
		}
		if base > hi { hi } else { base }
	}

	/// The turns of research to a tech at its science (`left`: less the
	/// bulbs it has, for the tech it researches), at least 1; 9999 without
	/// science.
	pub fn turns_to_research(gs: &mut GameState, player: i32, tech: i32, left: bool) -> i32 {
		let t = tech;
		if t == -1 {
			return 0;
		}
		let sci = Player::research_income(gs, player);
		if sci == 0 {
			return never;
		}
		let mut cost = Player::research_cost(gs, player, t, false);
		let p = &gs.players[player as usize];
		if left && p.research == t {
			cost -= p.research_bulbs;
		}
		if cost <= 0 {
			return 1;
		}
		let mut turns = checked_div(cost, sci, "Player::turns_to_research");
		if sci * turns < cost {
			turns += 1;
		}
		if turns < 1 { 1 } else { turns }
	}

	/// Its science a turn (0x0055d810): its cities' specialists' and their
	/// science, a quarter more in a scientific age (truncated).
	pub fn research_income(gs: &mut GameState, player: i32) -> i32 {
		science(gs, player, false)
	}

	/// The turns to `tech` (research_turns) put after `text` (0x00566270):
	/// the number, or "--" where it has no science, and "turn" or "turns".
	/// The original inlines research_turns with plain arithmetic: the bulbs
	/// past the cost and the quotient's product wrap.
	pub fn research_turns_text(
		cx: &mut Cx<'_>,
		player: i32,
		text: &mut [u8],
		tech: i32,
		left: bool,
	) {
		let t = tech;
		let turns = {
			let gs = &mut *cx.gs;
			if t == -1 {
				0
			} else {
				let sci = Player::research_income(gs, player);
				if sci == 0 {
					never
				} else {
					let mut cost = Player::research_cost(gs, player, t, false);
					let p = &gs.players[player as usize];
					if left && p.research == t {
						cost = (cost as u32).wrapping_sub(p.research_bulbs as u32) as i32;
					}
					if cost <= 0 {
						1
					} else {
						let mut turns = cost / sci;
						if ((turns as u32).wrapping_mul(sci as u32) as i32) < cost {
							turns += 1;
						}
						if turns < 1 { 1 } else { turns }
					}
				}
			}
		};
		if turns == never {
			cstr::append(text, str_dash_dash.get());
		} else {
			let end = cstr::len(text);
			write_decimal(&mut text[end..], turns);
		}
		cstr::append(text, str_space.get());
		let label = turns_label(cx.gs, cx.es, turns);
		cstr::append(text, &label);
	}

	/// The name of what it researches put after `text` (0x00561350): the
	/// tech's, or "Future Tech" and the number of the next.
	pub fn research_name(cx: &mut Cx<'_>, player: i32, text: &mut [u8]) {
		let p = &cx.gs.players[player as usize];
		if p.research != cx.gs.scenario.tech_count {
			let name = scenario::tech(cx.gs, p.research).name.view().to_vec();
			cstr::append(text, &name);
			return;
		}
		let future = p.future_techs;
		let label = crate::state::labels::get(cx.gs, cx.es, labels::future_tech)
			.unwrap_or_default()
			.to_vec();
		cstr::append(text, &label);
		cstr::append(text, str_space.get());
		let end = cstr::len(text);
		write_decimal(&mut text[end..], future + 1);
	}

	/// A tech it lacks, below the tech count, of its era or before, whose
	/// prerequisites it knows (or that have none).
	pub fn can_research(gs: &GameState, player: i32, tech: i32) -> bool {
		let t = tech;
		let p = &gs.players[player as usize];
		let count = gs.scenario.tech_count;
		if t == -1 || (t != count && knows(gs, bit(p.id), t)) || t >= count {
			return false;
		}
		let record = scenario::tech(gs, t);
		if record.era > p.era || record.era == -1 {
			return false;
		}
		for k in 0..4 {
			let pre = record.prerequisites[k];
			if pre != -1 && (pre == count || !knows(gs, bit(p.id), pre)) {
				return false;
			}
		}
		true
	}

	/// The research of a turn: with science, a turn more of research, and
	/// the tech once its bulbs reach the cost (an AI without research
	/// chooses one first). Then the Great Library's techs, and a new
	/// research where it has bulbs and none.
	pub fn advance_research(cx: &mut Cx<'_>, player: i32) {
		let pl = player as usize;
		if cx.gs.players[pl].city_count == 0 {
			return;
		}
		if cx.gs.players[pl].research != -1 && science(cx.gs, player, false) > 0 {
			let p = &mut cx.gs.players[pl];
			let bulbs = p.research_bulbs;
			p.research_turns += 1;
			let research = p.research;
			if bulbs >= Player::research_cost(cx.gs, player, research, false) {
				let mut t = cx.gs.players[pl].research;
				if t == -1 {
					t = Player::choose_research(cx.gs, player, 1);
				}
				if t != -1 {
					if is_multiplayer(cx.gs) {
						let id = id_of(cx.gs, player);
						cx.ui.unlock_technology(cx.gs, cx.es, id, t, 1, 1, 1);
					} else {
						Player::unlock_technology(cx, player, t, 1, 1, 1);
					}
				}
			}
		}
		Player::update_great_library(cx, player);
		let p = &cx.gs.players[pl];
		if p.research_bulbs < 0 || p.research != -1 {
			return;
		}
		let next = Player::choose_next_research(cx, player, 0);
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

	/// With the Great Library, each tech of its era or before that it lacks
	/// and could research, which two players in the game that have contact
	/// with it know, is given to it; for the tech it researches, it notes
	/// the first and last of them.
	pub fn update_great_library(cx: &mut Cx<'_>, player: i32) {
		let pl = player as usize;
		if Player::count_wonders_with_flag(cx.gs, player, great_library, None) <= 0 {
			return;
		}
		let mut t = 0;
		while t < cx.gs.scenario.tech_count {
			let tech = t;
			t += 1;
			let gs = &*cx.gs;
			if Player::has_tech(gs, player, tech) || tech >= gs.scenario.tech_count {
				continue;
			}
			let record = scenario::tech(gs, tech);
			if record.era > gs.players[pl].era || record.era == -1 {
				continue;
			}
			let mut ready = true;
			let mut k = 0;
			while k < 4 && ready {
				ready = Player::has_tech(gs, player, scenario::tech(gs, tech).prerequisites[k]);
				k += 1;
			}
			if !ready {
				continue;
			}
			let (mut first, mut last, mut knowers) = (-1, -1, 0);
			let id = gs.players[pl].id;
			for q in 1..Player::count as i32 {
				let b = bit(gs.players[q as usize].id);
				if gs.game.player_bits & b == 0
					|| gs.players[q as usize].contact[id as usize] & Player::has_contact == 0
				{
					continue;
				}
				if tech != -1 && (tech == gs.scenario.tech_count || !knows(gs, b, tech)) {
					continue;
				}
				if first == -1 {
					first = q;
				} else {
					last = q;
				}
				knowers += 1;
			}
			if knowers < library_knowers {
				continue;
			}
			if cx.gs.players[pl].research == tech {
				cx.gs.players[pl].tech_acquired_pending = 1;
				let first_noun = noun(cx.gs, cx.es, first);
				cx.gs.players[pl].copy_tech_source(false, &first_noun);
				let last_noun = noun(cx.gs, cx.es, last);
				cx.gs.players[pl].copy_tech_source(true, &last_noun);
				cx.gs.players[pl].acquired_tech = tech;
			}
			let silent = u32::from(cx.gs.players[pl].research == tech);
			if is_multiplayer(cx.gs) {
				let id = id_of(cx.gs, player);
				cx.ui
					.unlock_technology(cx.gs, cx.es, id, tech, 0, silent as u8, 1);
			} else {
				Player::unlock_technology(cx, player, tech, 0, silent, 1);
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
	pub fn choose_next_research(cx: &mut Cx<'_>, player: i32, goal_reached: u32) -> i32 {
		let goal_reached = goal_reached as u8 != 0;
		let pl = player as usize;
		let mut turns_text = FixedString::<16>::new();
		cx.ui.research_menu_open(cx.gs, cx.es);
		let picture = cx.es.sprites.insert(Sprite::default());
		cx.ui.research_list_open(cx.gs, cx.es);
		// The game's popup, where the person chose on it.
		let mut shown_on: Option<Popup> = None;
		if human(cx.gs, player) && !cx.ui.in_diplomacy() && !is_multiplayer(cx.gs) {
			let popup = shown_on.insert(Popup::new(cx, PopupKind::shared));
			let mut reached = 0;
			if goal_reached {
				let r = &mut cx.gs.players[pl].research_goals;
				reached = r.items[ring_index(r.start)];
				r.count -= 1;
				r.start = (r.start + 1) % 256;
				r.changed = 1;
				map_music_next_track(cx);
			}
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
			cx.ui.research_menu_create(cx.gs, cx.es);
			drop_spent_goals(cx.gs, player);
			let link = |cx: &Cx<'_>, t: i32| cx.ui.civilopedia_link(t, link_tech);
			let chosen = if cx.gs.players[pl].research_goals.count != 0 {
				front(cx.gs, player)
			} else {
				let id = id_of(cx.gs, player);
				Player::choose_research(cx.gs, id, 0)
			};
			if chosen == cx.gs.scenario.tech_count || chosen == -1 {
				let count = cx.gs.scenario.tech_count;
				push_back(cx.gs, player, count);
				// The first text parameter's list, which the choice's popup may
				// name, dropped.
				cx.es.text_param_lists[0].picker = None;
			} else {
				// A line of the list: the tech's name and its turns.
				let line = |cx: &mut Cx<'_>, turns_text: &mut FixedString<16>, t: i32| {
					cx.es.temp_str.data_mut()[0] = 0;
					let name = scenario::tech(cx.gs, t).name.view().to_vec();
					cx.es.temp_append(&name);
					cx.es.temp_append(str_space.get());
					cx.es.temp_append(str_open_paren.get());
					let turns = Player::turns_to_research(cx.gs, player, t, true);
					if turns == never {
						cx.es.temp_append(str_dash_dash.get());
					} else {
						write_decimal(turns_text.data_mut(), turns);
						cx.es.temp_append(turns_text.view());
					}
					cx.es.temp_append(str_space.get());
					let label = turns_label(cx.gs, cx.es, turns);
					cx.es.temp_append(&label);
					cx.es.temp_append(str_close_paren.get());
				};
				line(cx, &mut turns_text, chosen);
				let text = cx.es.temp_str.view().to_vec();
				let first_link = link(cx, chosen);
				cx.ui.research_list_first(cx.gs, cx.es, &text, first_link);
				let mut t = 0;
				while t < cx.gs.scenario.tech_count {
					let tech = t;
					t += 1;
					if tech == chosen || !researchable(cx.gs, player, tech) {
						continue;
					}
					line(cx, &mut turns_text, tech);
					let text = cx.es.temp_str.view().to_vec();
					let tech_link = link(cx, tech);
					cx.ui.research_list_add(cx.gs, cx.es, &text, tech_link);
				}
				// The popup's text, and its picture of a tech.
				let show_picture = |cx: &mut Cx<'_>, popup: &mut Popup, t: i32| {
					cx.ui.tech_picture(cx.gs, cx.es, t, picture);
					popup.sprite_picture(cx, picture, t);
				};
				let popup_text = |cx: &mut Cx<'_>, popup: &mut Popup, key: &[u8]| {
					cx.ui.large_scroll_bars(cx.gs, cx.es);
					popup.text(cx, key, !0u32 as i32, None, 0);
				};
				if goal_reached {
					let name = scenario::tech(cx.gs, reached).name.view().to_vec();
					let reached_link = link(cx, reached);
					text_param_link(cx.es, 0, &name, reached_link);
					popup_text(cx, popup, str_tech_advanced.get());
					show_picture(cx, popup, reached);
				} else if cx.gs.players[pl].tech_acquired_pending != 0 {
					// The sources as the original reads them, C strings: a first
					// source a noun of 32 or more filled, without a NUL, reads on
					// into the second, and either ends at pad0 (0xed), which
					// nothing writes.
					let p = &cx.gs.players[pl];
					let mut first = TextRead::new();
					first
						.from_text(&p.tech_acquired_first_source)
						.from_text(&p.tech_acquired_second_source);
					let first = first.take();
					let second = p.tech_acquired_second_source.view().to_vec();
					let has_second = p.tech_acquired_second_source.data()[0] != 0;
					let gift = p.acquired_tech;
					cx.ui.large_scroll_bars(cx.gs, cx.es);
					text_param(cx.es, 2, &first);
					if has_second {
						text_param(cx.es, 3, &second);
						let name = scenario::tech(cx.gs, gift).name.view().to_vec();
						text_param(cx.es, 4, &name);
						popup.text(cx, str_tech_acquired_two_sources.get(), -1, None, 0);
					} else {
						let name = scenario::tech(cx.gs, gift).name.view().to_vec();
						text_param(cx.es, 3, &name);
						popup.text(cx, str_tech_acquired_one_source.get(), -1, None, 0);
					}
					let acquired = cx.gs.players[pl].acquired_tech;
					show_picture(cx, popup, acquired);
					let p = &mut cx.gs.players[pl];
					p.tech_acquired_pending = 0;
					p.tech_acquired_first_source.data_mut()[0] = 0;
					p.tech_acquired_second_source.data_mut()[0] = 0;
					p.acquired_tech = -1;
				} else {
					popup_text(cx, popup, str_tech_first.get());
				}
				// The choice, until it is one: a network game's at once; the
				// first choice, else the Science Advisor, where the goal set
				// from the list's choice is the one to research.
				let mut t;
				loop {
					if is_multiplayer(cx.gs) {
						t = cx.ui.research_list_chosen(cx.gs, cx.es);
					} else if popup.show(cx) == 0 {
						t = cx.ui.research_list_chosen(cx.gs, cx.es);
					} else {
						let selected = cx.ui.research_list_chosen(cx.gs, cx.es);
						set_goal(cx.gs, player, selected);
						cx.ui.open_advisor(cx.gs, cx.es, science_advisor);
						t = front(cx.gs, player);
					}
					if t != -1 {
						break;
					}
				}
				set_goal(cx.gs, player, t);
				// The first text parameter's list, which the choice's popup may
				// name, dropped.
				cx.es.text_param_lists[0].picker = None;
			}
		} else {
			drop_spent_goals(cx.gs, player);
			if cx.gs.players[pl].research_goals.count == 0 {
				let choice = Player::choose_research(cx.gs, player, 1);
				push_back(cx.gs, player, choice);
			}
		}
		let next = front(cx.gs, player);
		cx.ui.research_list_close(cx.gs, cx.es);
		if let Some(popup) = shown_on.as_mut() {
			popup.drop_picture(cx, picture);
		}
		if let Some(mut sprite) = cx.es.sprites.remove(picture) {
			sprite.release(cx.es);
		}
		cx.ui.research_menu_close(cx.gs, cx.es);
		if let Some(popup) = shown_on {
			popup.release(cx);
		}
		next
	}

	/// The writers (0x00562380, 0x00502d90, 0x005a9390) strcpy a
	/// civilization noun, of up to 39 characters from custom_noun or
	/// Civilization::noun (both char[40]), into a TECH_ACQUIRED source (the
	/// second, or the first) of 32. A longer noun runs on, its NUL included,
	/// into the second source, past pad0, into acquired_tech and the low
	/// byte of era: from the second source, a noun of 39 characters ends on
	/// era's low byte and clears it. Both sources and those fields are
	/// saved, so the spill is written here into each in turn.
	pub fn copy_tech_source(&mut self, second: bool, noun: &[u8]) {
		let p = self;
		let text = cstr::view(noun);
		let mut bytes = text.iter().copied().chain(std::iter::once(0));
		let mut fill = |field: &mut [u8]| {
			for k in field.iter_mut() {
				match bytes.next() {
					Some(b) => *k = b,
					None => return false,
				}
			}
			true
		};
		if !second && !fill(p.tech_acquired_first_source.data_mut()) {
			return;
		}
		if !fill(p.tech_acquired_second_source.data_mut()) {
			return;
		}
		// pad0 (0xed, 3 bytes) comes next; nothing reads it, so its bytes
		// are passed over.
		let mut pad0 = [0u8; 3];
		if !fill(&mut pad0) {
			return;
		}
		let mut acquired = p.acquired_tech.to_le_bytes();
		let more = fill(&mut acquired);
		p.acquired_tech = i32::from_le_bytes(acquired);
		if !more {
			return;
		}
		let mut era = p.era.to_le_bytes();
		let more = fill(&mut era);
		p.era = i32::from_le_bytes(era);
		if more && bytes.next().is_some() {
			civ3_core::log::fatal(format_args!("a civilization noun past Player::era"));
		}
	}
}

fn text_param(es: &mut EngineState, i: u32, text: &[u8]) {
	text_param_string(es, i, text, -1, -1);
}
