//! The advisors' words on their screens (AdvisorWords::advice's,
//! `crate::advisors::advisors`): each advisor's next word by its count of
//! words said, from the script's sections, with the parameters its
//! screen's helpers set.

use civ3_engine::graphics::snippets::{text_param_int, text_param_string};
use civ3_game::game::clamp_int;
use civ3_game::player::{Espionage, Player};
use civ3_game::state::{GameState, scenario};
use civ3_game::unit::{Unit, UnitRef};

use crate::advisor_culture::CultureAdvisor;
use crate::advisor_domestic::DomesticAdvisor;
use crate::advisor_military::MilitaryAdvisor;
use crate::advisor_trade::TradeAdvisor;
use crate::advisors::advisor_base::screen_player;
use crate::advisors::advisors::{advisor_say_script, advisor_say_skipping};
use crate::advisors::{AdvisorWords, WordAt};
use crate::state::UiCx;

mod source_literals {
	civ3_base::string!(pub str_culturaladvicearts = b"CULTURALADVICEARTS");
	civ3_base::string!(pub str_culturaladviceimprovement = b"CULTURALADVICEIMPROVEMENT");
	civ3_base::string!(pub str_culturaladviceopinion = b"CULTURALADVICEOPINION");
	civ3_base::string!(pub str_culturaladvicewonder = b"CULTURALADVICEWONDER");
	civ3_base::string!(pub str_domesticadviceanarchy = b"DOMESTICADVICEANARCHY");
	civ3_base::string!(pub str_domesticadvicecitysize = b"DOMESTICADVICECITYSIZE");
	civ3_base::string!(pub str_domesticadvicehappiness = b"DOMESTICADVICEHAPPINESS");
	civ3_base::string!(pub str_domesticadvicerank = b"DOMESTICADVICERANK");
	civ3_base::string!(pub str_militaryadvicebarbarians = b"MILITARYADVICEBARBARIANS");
	civ3_base::string!(pub str_militaryadvicemole = b"MILITARYADVICEMOLE");
	civ3_base::string!(pub str_militaryadvicerank_average = b"MILITARYADVICERANK_AVERAGE");
	civ3_base::string!(pub str_militaryadvicerank_strong = b"MILITARYADVICERANK_STRONG");
	civ3_base::string!(pub str_militaryadvicerank_weak = b"MILITARYADVICERANK_WEAK");
	civ3_base::string!(pub str_militaryadvicesupport_notenoughunits = b"MILITARYADVICESUPPORT_NOTENOUGHUNITS");
	civ3_base::string!(pub str_militaryadvicesupport_notenoughunits_bestunit = b"MILITARYADVICESUPPORT_NOTENOUGHUNITS_BESTUNIT");
	civ3_base::string!(pub str_militaryadvicesupport_too_costly = b"MILITARYADVICESUPPORT_TOO_COSTLY");
	civ3_base::string!(pub str_scienceadvicerank_average = b"SCIENCEADVICERANK_AVERAGE");
	civ3_base::string!(pub str_scienceadvicerank_average_funding = b"SCIENCEADVICERANK_AVERAGE_FUNDING");
	civ3_base::string!(pub str_scienceadvicerank_strong = b"SCIENCEADVICERANK_STRONG");
	civ3_base::string!(pub str_scienceadvicerank_strong_funding = b"SCIENCEADVICERANK_STRONG_FUNDING");
	civ3_base::string!(pub str_scienceadvicerank_weak = b"SCIENCEADVICERANK_WEAK");
	civ3_base::string!(pub str_scienceadvicerank_weak_funding = b"SCIENCEADVICERANK_WEAK_FUNDING");
	civ3_base::string!(pub str_scienceadvicetechrecommend = b"SCIENCEADVICETECHRECOMMEND");
	civ3_base::string!(pub str_tradeadviceacquiremore = b"TRADEADVICEACQUIREMORE");
	civ3_base::string!(pub str_tradeadviceembargo = b"TRADEADVICEEMBARGO");
	civ3_base::string!(pub str_tradeadvicemore = b"TRADEADVICEMORE");
	civ3_base::string!(pub str_tradeadviceroute = b"TRADEADVICEROUTE");
	civ3_base::string!(pub str_tradeadvicewehavenothing = b"TRADEADVICEWEHAVENOTHING");
}
use source_literals::*;

/// A section said, its lines' conditions walked; whether it opened. The
/// line's parse position and AdvisorsForm::evaluate's two results are the
/// function's frame's.
fn say(cx: &mut UiCx<'_>, name: &[u8], text: WordAt) -> bool {
	let mut line = Vec::new();
	let mut value = 0;
	let mut other = 0;
	advisor_say_script(cx, name, text, &mut line, &mut other, &mut value)
}

fn param_text(cx: &mut UiCx<'_>, index: u32, text: &[u8]) {
	text_param_string(cx.es, index, text, -1, -1);
}

/// Whether a player's id is among the game's players.
fn in_game(gs: &GameState, p: usize) -> bool {
	gs.game.player_bits & civ3_base::x86::bit(gs.players[p].id) != 0
}

/// A unit's weight in the military advisor's rank: its attack by its hit
/// points left, thrice, its type's bombard strength, and twice its defence
/// with its fortification's bonus by its hit points left.
fn military_weight(gs: &mut GameState, u: UnitRef) -> i32 {
	let left = |gs: &GameState| {
		let most = Unit::max_hit_points(gs, u);
		clamp_int(most - gs.units[u].damage, 0, 9999)
	};
	let attack_hp = left(gs);
	let defence_hp = left(gs);
	let bonus = Unit::fortification_bonus(gs, u);
	let defence = Unit::defence_strength(gs, u);
	let bombard = scenario::unit_type(gs, gs.units[u].r#type).bombard_strength;
	let attack = Unit::attack_strength(gs, u);
	// The products and sums wrap, as the original's imul and add do.
	let fortified = ((bonus as u32 + 100) * defence as u32 * defence_hp as u32) as i32 / 100;
	(attack as u32 * attack_hp as u32 * 3 + bombard as u32 + fortified as u32 * 2) as i32
}

impl AdvisorWords {
	/// The domestic advisor's word (0x004292f0), by its count: 0 the
	/// player's rank (DOMESTICADVICERANK), not where a city of the domestic
	/// advisor's list has its word; 1 that city's growth
	/// (DOMESTICADVICECITYSIZE); 2 a city's mood (DOMESTICADVICEHAPPINESS,
	/// its lines skipped as script_line_skip says); 3 the anarchy's turns
	/// left (DOMESTICADVICEANARCHY). Whether a word was said: the rank's
	/// where the section is missing too.
	pub fn domestic_advice(cx: &mut UiCx<'_>, text: WordAt) -> bool {
		let domestic = cx.ui.domestic_advisor.id;
		match cx.ui.advisor_words.said[0] {
			0 => {
				if DomesticAdvisor::city_advice(cx, domestic) {
					return false;
				}
				say(cx, str_domesticadvicerank.get(), text);
				true
			}
			1 => {
				let city = DomesticAdvisor::city_advice(cx, domestic);
				if city {
					say(cx, str_domesticadvicecitysize.get(), text);
				}
				city
			}
			2 => {
				let city = DomesticAdvisor::happiness_advice(cx, domestic);
				if city {
					advisor_say_skipping(cx, str_domesticadvicehappiness.get(), text);
				}
				city
			}
			3 => {
				let turns = cx.gs.players[screen_player(cx) as u32 as usize].anarchy_turns;
				if turns < 1 {
					return false;
				}
				text_param_int(cx.es, 0, turns);
				say(cx, str_domesticadviceanarchy.get(), text);
				true
			}
			_ => false,
		}
	}

	/// The trade advisor's word (0x004295f0), by its count: 1 a good the
	/// player has none of to spare (TRADEADVICEMORE), 2 a civilization to
	/// make a route to (TRADEADVICEROUTE), 3 one to ask for an embargo
	/// (TRADEADVICEEMBARGO), 4 that the player has no goods
	/// (TRADEADVICEWEHAVENOTHING), each where its helper finds one; 5 always
	/// TRADEADVICEACQUIREMORE, its lines skipped as script_line_skip says.
	/// Whether a word was said.
	pub fn trade_advice(cx: &mut UiCx<'_>, text: WordAt) -> bool {
		let trade = cx.ui.trade_advisor.id;
		let word = |cx: &mut UiCx<'_>, found: bool, name: &[u8]| {
			if found {
				say(cx, name, text);
			}
			found
		};
		match cx.ui.advisor_words.said[1] {
			1 => {
				let found = TradeAdvisor::more_advice(cx, trade);
				word(cx, found, str_tradeadvicemore.get())
			}
			2 => {
				let found = TradeAdvisor::route_advice(cx, trade);
				word(cx, found, str_tradeadviceroute.get())
			}
			3 => {
				let found = TradeAdvisor::embargo_advice(cx, trade);
				word(cx, found, str_tradeadviceembargo.get())
			}
			4 => {
				let found = TradeAdvisor::has_nothing(cx, trade);
				word(cx, found, str_tradeadvicewehavenothing.get())
			}
			5 => {
				advisor_say_skipping(cx, str_tradeadviceacquiremore.get(), text);
				true
			}
			_ => false,
		}
	}

	/// The cultural advisor's word (0x0042a200), by its count: 2 an
	/// improvement that gives culture (CULTURALADVICEIMPROVEMENT), 3 how a
	/// civilization's culture compares (CULTURALADVICEOPINION), 4 a wonder
	/// (CULTURALADVICEWONDER), each where its helper finds one; 5 always the
	/// arts (CULTURALADVICEARTS). Whether a word was said.
	pub fn culture_advice(cx: &mut UiCx<'_>, text: WordAt) -> bool {
		let culture = cx.ui.culture_advisor.id;
		let word = |cx: &mut UiCx<'_>, found: bool, name: &[u8]| {
			if found {
				say(cx, name, text);
			}
			found
		};
		match cx.ui.advisor_words.said[4] {
			2 => {
				let found = CultureAdvisor::improvement_advice(cx, culture);
				word(cx, found, str_culturaladviceimprovement.get())
			}
			3 => {
				let found = CultureAdvisor::opinion_advice(cx, culture);
				word(cx, found, str_culturaladviceopinion.get())
			}
			4 => {
				let found = CultureAdvisor::wonder_advice(cx, culture);
				word(cx, found, str_culturaladvicewonder.get())
			}
			5 => {
				say(cx, str_culturaladvicearts.get(), text);
				true
			}
			_ => false,
		}
	}

	/// The science advisor's word (0x0042a4f0), by its count: 0 the
	/// player's rank in techs among the civilizations in the game it has met
	/// (the player itself among them), the more ahead of it than not
	/// SCIENCEADVICERANK_WEAK, as many AVERAGE, fewer STRONG; 1 its science
	/// rate, below 3 WEAK_FUNDING, below 7 AVERAGE_FUNDING, else
	/// STRONG_FUNDING, each with its lines skipped as script_line_skip says;
	/// 2 where it researches nothing, the tech it would choose
	/// (SCIENCEADVICETECHRECOMMEND), where that is a tech. Whether a word was
	/// said: the ranks' where their section is missing too.
	pub fn science_advice(cx: &mut UiCx<'_>, text: WordAt) -> bool {
		let me = screen_player(cx) as u32 as usize;
		let skipping = |cx: &mut UiCx<'_>, name: &[u8]| {
			advisor_say_skipping(cx, name, text);
			true
		};
		match cx.ui.advisor_words.said[5] {
			0 => {
				let (mut ahead, mut behind) = (0, 0);
				for p in 1..32 {
					if !in_game(cx.gs, p) {
						continue;
					}
					let mine = &cx.gs.players[me];
					if mine.contact[p] & Player::has_contact == 0 {
						continue;
					}
					if mine.tech_count < cx.gs.players[p].tech_count {
						ahead += 1;
					} else {
						behind += 1;
					}
				}
				let name = if behind < ahead {
					str_scienceadvicerank_weak
				} else if ahead == behind {
					str_scienceadvicerank_average
				} else {
					str_scienceadvicerank_strong
				};
				skipping(cx, name.get())
			}
			1 => {
				let rate = cx.gs.players[me].science_rate;
				let name = if rate < 3 {
					str_scienceadvicerank_weak_funding
				} else if rate < 7 {
					str_scienceadvicerank_average_funding
				} else {
					str_scienceadvicerank_strong_funding
				};
				skipping(cx, name.get())
			}
			2 => {
				if cx.gs.players[me].research != -1 {
					return false;
				}
				let tech = Player::choose_research(cx.gs, me as i32, 0);
				if tech == -1 || tech == cx.gs.scenario.tech_count as u32 as i32 {
					return false;
				}
				let name = scenario::tech(cx.gs, tech).name.view().to_vec();
				param_text(cx, 0, &name);
				say(cx, str_scienceadvicetechrecommend.get(), text);
				true
			}
			_ => false,
		}
	}

	/// The military advisor's word (0x00429970), by its count, each
	/// section's lines skipped as script_line_skip says but the last's: 0
	/// the player's military against the civilization the screen shows,
	/// which must be in the game and not the barbarians:
	/// MILITARYADVICERANK_WEAK under four fifths of it, STRONG over five
	/// fourths, else AVERAGE; 1 its units' support: TOO_COSTLY where its
	/// income is within its cities and its units cost upkeep, else
	/// NOTENOUGHUNITS, with its best unit where it has one; 2 a barbarian
	/// tribe's city (MILITARYADVICEBARBARIANS); 3 where its spy can act,
	/// the spy's kind may plant a spy (ESPN record 4), and a civilization
	/// in the game it has met has a capital and none of its spies
	/// (MILITARYADVICEMOLE). Whether a word was said: where its section is
	/// missing too.
	pub fn military_advice(cx: &mut UiCx<'_>, text: WordAt) -> bool {
		// The line's parse position and AdvisorsForm::evaluate's results,
		// deeper in this frame than the other words'.
		let mut result_storage = Vec::new();
		let mut result_value = 0;
		let mut result_value_2 = 0;
		let me = screen_player(cx);
		let military = cx.ui.military_advisor.id;
		let skipping = |cx: &mut UiCx<'_>, name: &[u8]| {
			advisor_say_skipping(cx, name, text);
			true
		};
		match cx.ui.advisor_words.said[2] {
			0 => {
				let shown = MilitaryAdvisor::player_shown(cx, military);
				if cx.gs.players[shown as u32 as usize].id == 0 {
					return false;
				}
				let shown = MilitaryAdvisor::player_shown(cx, military);
				if !in_game(cx.gs, shown as u32 as usize) {
					return false;
				}
				let (mut mine, mut theirs) = (0i32, 0i32);
				let mut k = 0;
				while k <= cx.gs.unit_list.last {
					let unit = cx.gs.unit_list.object(k);
					k += 1;
					let Some(u) = unit else {
						continue;
					};
					let owner = cx.gs.units[u].owner;
					if owner == MilitaryAdvisor::player_shown(cx, military) {
						theirs =
							(theirs as u32).wrapping_add(military_weight(cx.gs, u) as u32) as i32;
					} else if owner == screen_player(cx) {
						mine = (mine as u32).wrapping_add(military_weight(cx.gs, u) as u32) as i32;
					}
				}
				let four_fifths = |v: i32| (v as u32).wrapping_mul(4) as i32 / 5;
				let name = if mine < four_fifths(theirs) {
					str_militaryadvicerank_weak
				} else if theirs < four_fifths(mine) {
					str_militaryadvicerank_strong
				} else {
					str_militaryadvicerank_average
				};
				skipping(cx, name.get())
			}
			1 => {
				let cities = cx.gs.players[me as usize].city_count;
				if Player::compute_income(cx.gs, me) <= cities {
					let government = cx.gs.players[me as usize].government;
					if Player::units_maintenance(cx.gs, me, government) > 0 {
						return skipping(cx, str_militaryadvicesupport_too_costly.get());
					}
				}
				let best = Player::best_unit(cx.gs, me);
				if best == -1 {
					return skipping(cx, str_militaryadvicesupport_notenoughunits.get());
				}
				let name = scenario::unit_type(cx.gs, best).name.view().to_vec();
				param_text(cx, 0, &name);
				skipping(cx, str_militaryadvicesupport_notenoughunits_bestunit.get())
			}
			2 => {
				// The tribe, which the city's search writes 4 below the entry
				// esp.
				let mut tribe_index = 0;
				let Some(city) = Player::city_for_message(cx.gs, me, -1, &mut tribe_index) else {
					return false;
				};
				// A tribe's name is a city name of the barbarians'
				// civilization; one past their names names none.
				let tribe = scenario::civilization(cx.gs, 0)
					.city_names
					.as_ref()
					.and_then(|names| names.get(tribe_index as u32 as usize))
					.map(|name| name.text.view().to_vec())
					.unwrap_or_default();
				param_text(cx, 0, &tribe);
				let name = cx.gs.cities[city].name.view().to_vec();
				param_text(cx, 1, &name);
				skipping(cx, str_militaryadvicebarbarians.get())
			}
			3 => {
				if Espionage::can_run_mission(cx.gs, me, 1) == 0 {
					return false;
				}
				// The ESPN record of the spy's planting (4): whether the spy's
				// kind performs it.
				let kind = cx.gs.players[me as usize].spy_espionage.kind;
				if scenario::record(&cx.gs.scenario.espionage, 4).performed_by & kind == 0 {
					return false;
				}
				let mut p = 1;
				while p < 32 {
					if in_game(cx.gs, p) {
						let mine = &cx.gs.players[me as usize];
						if mine.contact[p] & Player::has_contact != 0
							&& mine.spy[p] == 0
							&& cx.gs.players[p].capital != -1
						{
							break;
						}
					}
					p += 1;
				}
				if p == 32 {
					return false;
				}
				advisor_say_script(
					cx,
					str_militaryadvicemole.get(),
					text,
					&mut result_storage,
					&mut result_value,
					&mut result_value_2,
				);
				true
			}
			_ => false,
		}
	}
}
