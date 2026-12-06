//! The advisors' screens' showing (each advisor's `show_self`), a script
//! line's condition, and what the advisors say: their words on their
//! screens, their rare quips and the foreign advisor's word on the
//! diplomacy screen, from the script's sections.
//!
//! The script's parse position (`prefs_value`) is a place in the global
//! text reader's line, which the readers below move past a line's '#' and
//! back.

use civ3_base::FixedString;
use civ3_base::crt::strings::starts_ignoring_case;
use civ3_base::literals::source::str_none;
use civ3_base::text::cstr;
use civ3_core::timer::{local_time, milliseconds};
use civ3_engine::files::{TextReader, string_trim_start, text_open, text_read_line};
use civ3_engine::flc::{ByteAt, Sprite, SpriteRef};
use civ3_engine::graphics::snippets::{text_param_int, text_param_string};
use civ3_engine::pcx::Surface;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_game::audio_policy::play_sound_effect;
use civ3_game::city::City;
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::Player;
use civ3_game::scenario::Scenario;
use civ3_game::state::{player, scenario};

use crate::advisor_base::Advisor;
use crate::advisor_culture::CultureAdvisor;
use crate::advisor_domestic::DomesticAdvisor;
use crate::advisor_foreign::ForeignAdvisor;
use crate::advisor_military::MilitaryAdvisor;
use crate::advisor_science::ScienceAdvisor;
use crate::advisor_trade::TradeAdvisor;
use crate::advisors::advisor_culture::culture_compare_text;
use crate::advisors::advisor_military_rows::unit_rows_reset;
use crate::advisors::{AdvisorWords, WordAt};
use crate::advisors_form::AdvisorsForm;
use crate::art::interface_art::line_or_empty;
use crate::art_loader::{copy_art_line, copy_from, cut_from};
use crate::check_box::CheckBoxState;
use crate::controls::Button;
use crate::controls::list_part::list_part_set_bounds;
use crate::controls::ui_styles::font_get;
use crate::dispatch;
use crate::engine::form::Form;
use crate::engine::graphics::snippets::process_text_snippet;
use crate::map_view::MapView;
use crate::popup::game_popup_slots::script_line_condition;
use crate::scroll_bar::ScrollBar;
use crate::state::UiCx;

mod source_literals {
	civ3_base::string!(pub str_art_advisor_cityview_icon = b"art\\Advisors\\advisor_cityviewICON.pcx");
	civ3_base::string!(pub str_art_arrowdot = b"Art\\advisors\\arrowdot.pcx");
	civ3_base::string!(pub str_art_cultureometer = b"Art\\Advisors\\cultureometer.pcx");
	civ3_base::string!(pub str_art_domestic_button = b"art\\Advisors\\domesticBUTTON.pcx");
	civ3_base::string!(pub str_art_domestic_plusminus = b"art\\Advisors\\domestic_plusminus.pcx");
	civ3_base::string!(pub str_art_leader_highlight = b"art\\Advisors\\leader_highlight.pcx");
	civ3_base::string!(pub str_art_military_nav = b"Art\\advisors\\militaryNAV.pcx");
	civ3_base::string!(pub str_culture_advisor = b"CULTURE_ADVISOR");
	civ3_base::string!(pub str_culture_advisor_buttons = b"CULTURE_ADVISOR_BUTTONS");
	civ3_base::string!(pub str_dipl_act_of_aggression = b"DIPLOADVICEACTOFAGGRESSION");
	civ3_base::string!(pub str_dipl_best_unit = b"DIPLOADVICEBESTUNIT");
	civ3_base::string!(pub str_dipl_cultural = b"DIPLOADVICECULTURAL");
	civ3_base::string!(pub str_dipl_fear = b"DIPLOADVICEFEAR");
	civ3_base::string!(pub str_dipl_foreign_betrayal = b"DIPLOADVICEFOREIGN_BETRAYAL");
	civ3_base::string!(pub str_dipl_foreign_have_not_met = b"DIPLOADVICEFOREIGN_HAVE_NOT_MET");
	civ3_base::string!(pub str_dipl_foreign_liar = b"DIPLOADVICEFOREIGN_LIAR");
	civ3_base::string!(pub str_dipl_military_equal = b"DIPLOADVICEMILITARY_EQUALWITHUS");
	civ3_base::string!(pub str_dipl_military_less = b"DIPLOADVICEMILITARY_LESSTHANUS");
	civ3_base::string!(pub str_dipl_military_more = b"DIPLOADVICEMILITARY_MORETHANUS");
	civ3_base::string!(pub str_dipl_science_equal = b"DIPLOADVICESCIENCE_EQUALWITHUS");
	civ3_base::string!(pub str_dipl_science_less = b"DIPLOADVICESCIENCE_LESSTHANUS");
	civ3_base::string!(pub str_dipl_science_more = b"DIPLOADVICESCIENCE_MORETHANUS");
	civ3_base::string!(pub str_dipl_their_cultural = b"DIPLOADVICETHEIRCULTURAL");
	civ3_base::string!(pub str_dipl_their_science_equal = b"DIPLOADVICETHEIRSCIENCE_EQUALWITHUS");
	civ3_base::string!(pub str_dipl_their_science_less = b"DIPLOADVICETHEIRSCIENCE_LESSTHANUS");
	civ3_base::string!(pub str_dipl_their_science_more = b"DIPLOADVICETHEIRSCIENCE_MORETHANUS");
	civ3_base::string!(pub str_dipl_trade_has_route = b"DIPLOADVICE_TRADE_HAS_ROUTE");
	civ3_base::string!(pub str_dipl_trade_has_route_surplus = b"DIPLOADVICE_TRADE_HAS_ROUTE_SURPLUS");
	civ3_base::string!(pub str_dipl_trade_has_route_them = b"DIPLOADVICE_TRADE_HAS_ROUTE_THEM");
	civ3_base::string!(pub str_domestic_advisor = b"DOMESTIC_ADVISOR");
	civ3_base::string!(pub str_foreign_advice_rank = b"FOREIGNADVICERANK");
	civ3_base::string!(pub str_foreign_advisor = b"FOREIGN_ADVISOR");
	civ3_base::string!(pub str_foreign_advisor_buttons = b"FOREIGN_ADVISOR_BUTTONS");
	civ3_base::string!(pub str_military_advisor = b"MILITARY_ADVISOR");
	civ3_base::string!(pub str_military_advisor_buttons = b"MILITARY_ADVISOR_BUTTONS");
	civ3_base::string!(pub str_quip_advisorangry = b"ADVISORANGRY");
	civ3_base::string!(pub str_quip_advisorranddef = b"ADVISORRANDDEF");
	civ3_base::string!(pub str_quip_carrot = b"CARROT");
	civ3_base::string!(pub str_quip_disordernews = b"DISORDERNEWS");
	civ3_base::string!(pub str_quip_goodevil = b"GOODEVIL");
	civ3_base::string!(pub str_quip_militarynuke = b"MILITARYNUKE");
	civ3_base::string!(pub str_quip_mysterious = b"MYSTERIOUS");
	civ3_base::string!(pub str_quip_timesleep = b"TIMESLEEP");
	civ3_base::string!(pub str_soren_advisor = b"SOREN_ADVISOR");
	civ3_base::string!(pub str_soren_advisor_buttons = b"SOREN_ADVISOR_BUTTONS");
	civ3_base::string!(pub str_trade_advisor = b"TRADE_ADVISOR");
	civ3_base::string!(pub str_trade_advisor_buttons = b"TRADE_ADVISOR_BUTTONS");
}
use source_literals::*;

fn resolve(cx: &mut UiCx<'_>, name: &[u8]) -> Vec<u8> {
	Scenario::resolve(&mut cx.rules(), name, true).to_vec()
}

/// The script's file, as the scenario resolves it.
fn script(cx: &mut UiCx<'_>) -> Vec<u8> {
	let name = cx.es.script_file.get();
	resolve(cx, name)
}

// ------------------------------------------------------------ the script's parse position

/// The parse position (prefs_value): its place in the global reader's line.
fn parse_at(cx: &UiCx<'_>) -> usize {
	let ByteAt(at) = cx
		.es
		.prefs_value
		.expect("the start-up's statics point prefs_value into the reader's line");
	at as usize
}

fn set_parse(cx: &mut UiCx<'_>, at: usize) {
	cx.es.prefs_value = Some(ByteAt(at as u32));
}

/// The reader's line from the parse position, to its NUL.
fn parse_text(cx: &UiCx<'_>) -> Vec<u8> {
	let line = cx
		.es
		.text_reader
		.line
		.as_deref()
		.expect("the global reader has its line from its static constructor");
	cstr::view(line.get(parse_at(cx)..).unwrap_or(&[])).to_vec()
}

/// The parse position moved past a leading '#'.
fn skip_hash(cx: &mut UiCx<'_>) {
	if parse_text(cx).first() == Some(&b'#') {
		let at = parse_at(cx);
		set_parse(cx, at + 1);
	}
}

/// The parse position moved back a byte, as the readers do after a line of
/// a condition to undo its '#'. At the line's start (a condition's line
/// without its '#', which a section of a mod's script can have) it stays,
/// where the original moves before the line.
fn step_back(cx: &mut UiCx<'_>) {
	let at = parse_at(cx);
	if at != 0 {
		set_parse(cx, at - 1);
	}
}

/// `input`'s snippets processed into the text of the advisors' words at
/// `into`.
fn say_into(cx: &mut UiCx<'_>, input: &[u8], into: WordAt) {
	let mut text = *cx.ui.advisor_words.text(into);
	process_text_snippet(cx, input, text.data_mut());
	*cx.ui.advisor_words.text_mut(into) = text;
}

/// The global advisors' form, whose mood a condition sets (advice_value).
fn set_advice_value(cx: &mut UiCx<'_>, value: i32) {
	let advisors = cx.ui.advisors.id;
	cx.ui.windows.part_mut::<AdvisorsForm>(advisors).mood = value;
}

fn advice_value(cx: &UiCx<'_>) -> i32 {
	cx.ui.windows.part::<AdvisorsForm>(cx.ui.advisors.id).mood
}

fn param(cx: &mut UiCx<'_>, index: u32, text: &[u8]) {
	text_param_string(cx.es, index, text, -1, -1);
}

fn screen_player(cx: &UiCx<'_>) -> i32 {
	cx.ui.screen_player()
}

fn in_game(cx: &UiCx<'_>, p: i32) -> bool {
	cx.gs.game.player_bits & (1u32 << (player(cx.gs, p as u32).id & 31)) != 0
}

fn met(cx: &UiCx<'_>, p: i32) -> bool {
	player(cx.gs, screen_player(cx) as u32).contact[p as usize] & 1 != 0
}

fn rand(cx: &mut UiCx<'_>) -> i32 {
	cx.es.rand.rand() as i32
}

impl AdvisorsForm {
	/// A script line's condition (0x0049dca0) read from `line`: up to
	/// twice, an advisor's name (one of the six tabs') and a mood (one of
	/// the four), each where the line starts with it, case aside, and then
	/// skipped with the spaces after it; their indexes kept at `advisor` and
	/// `mood` (0 where none is found).
	pub fn evaluate(
		cx: &mut UiCx<'_>,
		id: WindowId,
		line: &[u8],
		advisor: &mut i32,
		mood: &mut i32,
	) {
		*advisor = 0;
		*mood = 0;
		let (tabs, moods) = {
			let form = cx.ui.windows.part::<AdvisorsForm>(id);
			(form.tab_names, form.mood_names)
		};
		// The line, with its NUL, which the trims copy within.
		let mut text = cstr::view(line).to_vec();
		text.push(0);
		let (mut named, mut moody) = (false, false);
		// The first of the texts that the line starts with, case aside: the
		// line past it and its spaces, its index kept at `out`.
		let matches =
			|text: &mut Vec<u8>, names: &[FixedString<0x104>], found: &mut bool, out: &mut i32| {
				let mut k = 0;
				while !*found && k < names.len() {
					let name = names[k].view();
					let n = name.len();
					if starts_ignoring_case(text, name, n as u32) {
						*found = true;
						text.drain(..n);
						string_trim_start(text);
						*out = k as i32;
					}
					k += 1;
				}
			};
		let mut pass = 0;
		while !(named && moody) && pass < 2 {
			matches(&mut text, &tabs[..6], &mut named, advisor);
			matches(&mut text, &moods[..4], &mut moody, mood);
			pass += 1;
		}
	}
}

impl AdvisorWords {
	/// The foreign advisor's next word on the diplomacy screen with `other`
	/// (0x0042b2a0) into its trade word: the condition's value cleared, then
	/// each kind in turn after the last (0 after 10) until one is said.
	pub fn say(cx: &mut UiCx<'_>, other: i32) {
		set_advice_value(cx, 0);
		cx.ui.advisor_words.trade_word.data_mut()[0] = 0;
		loop {
			let words = &mut cx.ui.advisor_words;
			words.kind += 1;
			if words.kind > 10 {
				words.kind = 0;
			}
			if AdvisorWords::foreign_word(cx, WordAt::Trade, other) {
				break;
			}
		}
	}

	/// An advisor's word (0x0042b520, not for advisor 6, which has none): its
	/// text emptied, then the first line of the script's section `name`,
	/// where it opens.
	pub fn say_key(cx: &mut UiCx<'_>, advisor: i32, name: &[u8]) {
		if advisor == 6 {
			return;
		}
		cx.ui.advisor_words.words[advisor as usize].data_mut()[0] = 0;
		let script = script(cx);
		if text_open(cx.es, Some(&script), Some(name)) {
			return;
		}
		text_read_line(cx.es);
		let input = parse_text(cx);
		say_into(cx, &input, WordAt::Word(advisor));
	}

	/// The foreign advisor's word on the diplomacy screen with `other`
	/// (0x00427fc0) into `text`, of the kind its turn has: a player not
	/// met, a liar or a betrayal (0); a trade route's goods (1); the
	/// militaries (2) and the sciences (3) compared; the two cultures (4);
	/// the other's best unit (5); its acts of aggression at peace (6); its
	/// culture against the player's (7); its science (8); and the player's
	/// best unit, which it fears (9). Whether one was said.
	pub fn foreign_word(cx: &mut UiCx<'_>, text: WordAt, other: i32) -> bool {
		// The scripts' parse position and their conditions' results, where
		// the original's frame has them.
		let mut line_at = Vec::new();
		let (mut other_at, mut value_at) = (0, 0);
		let me = screen_player(cx);
		let adjective = |cx: &mut UiCx<'_>, p: i32| Player::civ_adjective(cx.gs, p);
		let skipping = |cx: &mut UiCx<'_>, name: &[u8]| {
			advisor_say_skipping(cx, name, text);
			true
		};
		let kind = cx.ui.advisor_words.kind;
		match kind {
			// A player not met, one who broke its word, or one who betrayed.
			0 => {
				if !met(cx, other) {
					return skipping(cx, str_dipl_foreign_have_not_met.get());
				}
				if player(cx.gs, me as u32).relations[other as usize][1] > 0 {
					let name = Player::leader_name(&mut cx.rules(), other);
					param(cx, 0, &name);
					// The possessive is written into the pronoun's buffer.
					let mut pronoun = [0u8; 0xa];
					Player::leader_possessive(&mut cx.rules(), other, &mut pronoun, 0xa);
					param(cx, 1, cstr::view(&pronoun));
					skipping(cx, str_dipl_foreign_liar.get())
				} else {
					let betrayed = Player::third_of_relation_1(cx.gs, other, me);
					if betrayed == -1 {
						return false;
					}
					let name = Player::leader_name(&mut cx.rules(), other);
					param(cx, 0, &name);
					let noun = Player::civ_noun(&mut cx.rules(), betrayed);
					param(cx, 1, &noun);
					skipping(cx, str_dipl_foreign_betrayal.get())
				}
			}
			// A trade of the two: what one has to spare that the other lacks,
			// or what the other can import.
			1 => {
				if !Player::trade_route_to(cx.gs, me, other, true) {
					return false;
				}
				let way = rand(cx) % 3;
				let (from, to) = if way == 1 { (other, me) } else { (me, other) };
				let goods = |cx: &UiCx<'_>| cx.gs.scenario.resource_count;
				let amount = |cx: &mut UiCx<'_>, g: i32| {
					let trade = cx.ui.trade_advisor.id;
					TradeAdvisor::net_resource_amount(cx, trade, g, from, to) as i32
				};
				if goods(cx) <= 0 {
					return false;
				}
				let mut count = 0;
				for g in 0..goods(cx) {
					if amount(cx, g) > 1 {
						count += 1;
					}
				}
				if count == 0 {
					return false;
				}
				let mut pick = rand(cx) % count;
				if goods(cx) <= 0 {
					return false;
				}
				for g in 0..goods(cx) {
					if amount(cx, g) <= 1 {
						continue;
					}
					if way == 2 && !Player::can_import_from(cx.gs, other, me, g, false, 0, true) {
						continue;
					}
					if pick != 0 {
						pick -= 1;
						continue;
					}
					let good = scenario::resource(cx.gs, g).name;
					if way == 2 {
						let n = amount(cx, g);
						let noun = Player::civ_noun(&mut cx.rules(), other);
						param(cx, 0, &noun);
						param(cx, 1, good.view());
						text_param_int(cx.es, 0, n);
						return skipping(cx, str_dipl_trade_has_route_surplus.get());
					}
					let noun = Player::civ_noun(&mut cx.rules(), other);
					param(cx, 0, &noun);
					param(cx, 1, good.view());
					return skipping(
						cx,
						if way == 1 {
							str_dipl_trade_has_route_them.get()
						} else {
							str_dipl_trade_has_route.get()
						},
					);
				}
				false
			}
			// The two militaries.
			2 => {
				let mine = player(cx.gs, me as u32).military_unit_count;
				let theirs = player(cx.gs, other as u32).military_unit_count;
				let name = compared(
					mine,
					theirs,
					(4, 3),
					(2, 3),
					[
						str_dipl_military_more.get(),
						str_dipl_military_less.get(),
						str_dipl_military_equal.get(),
					],
				);
				let adjective = adjective(cx, other);
				param(cx, 0, &adjective);
				skipping(cx, name)
			}
			// The two sciences [guess: their technologies' counts].
			3 | 8 => {
				let mine = player(cx.gs, me as u32).tech_count;
				let theirs = player(cx.gs, other as u32).tech_count;
				let names = if kind == 3 {
					[
						str_dipl_science_more.get(),
						str_dipl_science_less.get(),
						str_dipl_science_equal.get(),
					]
				} else {
					// The other's science.
					[
						str_dipl_their_science_less.get(),
						str_dipl_their_science_more.get(),
						str_dipl_their_science_equal.get(),
					]
				};
				let name = compared(mine, theirs, (5, 4), (3, 4), names);
				let adjective = adjective(cx, other);
				param(cx, 0, &adjective);
				advisor_say_script(cx, name, text, &mut line_at, &mut other_at, &mut value_at);
				true
			}
			// The two cultures.
			4 => {
				let theirs = player(cx.gs, other as u32).culture.total;
				let mine = player(cx.gs, me as u32).culture.total;
				let compared = culture_compare_text(cx, theirs, mine);
				param(cx, 0, &compared);
				let adjective = adjective(cx, other);
				param(cx, 1, &adjective);
				advisor_say_script(
					cx,
					str_dipl_cultural.get(),
					text,
					&mut line_at,
					&mut other_at,
					&mut value_at,
				);
				true
			}
			// The other's best unit (5), and the player's, which the other
			// fears (9).
			5 | 9 => {
				let whose = if kind == 5 { other } else { me };
				let best = Player::best_unit(cx.gs, whose);
				if best == -1 {
					return false;
				}
				let adjective = adjective(cx, other);
				param(cx, 0, &adjective);
				let unit = scenario::unit_type(cx.gs, best).name;
				param(cx, 1, unit.view());
				let name = if kind == 5 {
					str_dipl_best_unit.get()
				} else {
					str_dipl_fear.get()
				};
				advisor_say_script(cx, name, text, &mut line_at, &mut other_at, &mut value_at);
				true
			}
			// Its acts of aggression, at peace.
			6 => {
				let mine = player(cx.gs, me as u32);
				if mine.at_war[other as usize] != 0 {
					return false;
				}
				if mine.relations[other as usize][5] <= 0 {
					return false;
				}
				let adjective = adjective(cx, other);
				param(cx, 0, &adjective);
				advisor_say_script(
					cx,
					str_dipl_act_of_aggression.get(),
					text,
					&mut line_at,
					&mut other_at,
					&mut value_at,
				);
				true
			}
			// The other's culture against the player's, with the condition's
			// value turned over (0 and 2 swapped) and 0 unless the player's is
			// below three quarters of the other's.
			7 => {
				let mine = player(cx.gs, me as u32).culture.total;
				let theirs = player(cx.gs, other as u32).culture.total;
				let compared = culture_compare_text(cx, mine, theirs);
				param(cx, 0, &compared);
				let adjective = adjective(cx, other);
				param(cx, 1, &adjective);
				advisor_say_script(
					cx,
					str_dipl_their_cultural.get(),
					text,
					&mut line_at,
					&mut other_at,
					&mut value_at,
				);
				let mut value = advice_value(cx);
				if value == 0 {
					value = 2;
				} else if value == 2 {
					value = 0;
				}
				if (mine as u32).wrapping_mul(4) as i32 >= (theirs as u32).wrapping_mul(3) as i32 {
					value = 0;
				}
				set_advice_value(cx, value);
				true
			}
			_ => false,
		}
	}

	/// An advisor's rare quip (0x0042a9b0), one time in 500 of rand: from
	/// one of eight that rand picks, then each after it, the first that
	/// applies, in the advisor's word. Whether one was said.
	pub fn quip(cx: &mut UiCx<'_>, advisor: i32) -> bool {
		// The locals, where the original's frame has them: the scripts' parse
		// position and their conditions' results.
		let (mut other, mut value) = (0, 0);
		let mut line_at = Vec::new();
		let word = WordAt::Word(advisor);
		// One time in 500.
		if (rand(cx) % 500) as i16 != 0 {
			return false;
		}
		let mut said = false;
		// The quips, from one of eight by rand, then each after it, until one
		// is said; the eighth (0), the advisor's angry default, always is.
		let mut quip = (rand(cx) % 8) & 0xffff;
		// The city the military quip saw last [guess], kept from one quip to
		// the next (read before it is set, as the original does).
		let mut city = None;
		let me = screen_player(cx);
		loop {
			match quip {
				// Asleep: between 23 and 6 o'clock.
				1 => {
					let hour = local_time().hour;
					if hour >= 0x17 || hour <= 6 {
						advisor_say_skipping(cx, str_quip_timesleep.get(), word);
						said = true;
					}
				}
				// The cultural advisor's mystery.
				2 => {
					if advisor == 4 {
						advisor_say_skipping(cx, str_quip_mysterious.get(), WordAt::Word(4));
						said = true;
					}
				}
				// The foreign advisor on another civilization the player has met.
				3 => {
					if advisor == 3 {
						let mut p = (rand(cx) % 32) & 0xffff;
						let mut k = 0;
						while !said && k < 32 {
							p = (p + 1) % 32;
							k += 1;
							if !in_game(cx, p) || p == me || p == 0 || !met(cx, p) {
								continue;
							}
							let race = player(cx.gs, me as u32).race;
							let name = scenario::civilization(cx.gs, race).get_name(cx.es).to_vec();
							param(cx, 0, &name);
							let race = player(cx.gs, p as u32).race;
							let theirs =
								scenario::civilization(cx.gs, race).get_name(cx.es).to_vec();
							param(cx, 1, &theirs);
							advisor_say_skipping(cx, str_quip_goodevil.get(), WordAt::Word(3));
							said = true;
						}
					}
				}
				// The military advisor on a wonder that is built, or one of the
				// player's cities has, and is not obsolete for the last city
				// seen.
				4 => {
					if advisor == 2 {
						let mut b = 0;
						while !said && b < cx.gs.scenario.building_count {
							if let Some(seen) = city
								&& City::improvement_obsolete(cx.gs, seen, b)
							{
								b += 1;
								continue;
							}
							let record = scenario::building(cx.gs, b);
							let (wonder_flags, characteristics) =
								(record.wonder_flags, record.characteristics);
							if wonder_flags & 0x100 != 0 {
								if characteristics & 4 == 4 {
									if cx.gs.game.wonder_built(b) != 0 {
										said = true;
									}
								} else if characteristics & 8 == 8 {
									for id in 0..=cx.gs.city_list.last {
										city = cx.gs.city_list.object(id);
										if let Some(c) = city
											&& i32::from(cx.gs.cities[c].owner) == me
											&& City::has_improvement(cx.gs, c, b, true)
										{
											said = true;
										}
									}
								}
							}
							b += 1;
						}
						if said {
							advisor_say_script(
								cx,
								str_quip_militarynuke.get(),
								word,
								&mut line_at,
								&mut other,
								&mut value,
							);
						}
					}
				}
				// The domestic advisor on a city of the player's in disorder.
				5 => {
					if advisor == 0 {
						let mut id = 0;
						while !said && id <= cx.gs.city_list.last {
							city = cx.gs.city_list.object(id);
							id += 1;
							let Some(c) = city else {
								continue;
							};
							let at = &cx.gs.cities[c];
							if i32::from(at.owner) != me || at.status & 1 == 0 {
								continue;
							}
							let name = at.name;
							param(cx, 0, name.view());
							advisor_say_script(
								cx,
								str_quip_disordernews.get(),
								WordAt::Word(0),
								&mut line_at,
								&mut other,
								&mut value,
							);
							said = true;
						}
					}
				}
				// The science advisor's carrot.
				6 => {
					if advisor == 5 {
						advisor_say_script(
							cx,
							str_quip_carrot.get(),
							WordAt::Word(5),
							&mut line_at,
							&mut other,
							&mut value,
						);
						said = true;
					}
				}
				// The trade advisor angry.
				7 => {
					if advisor == 1 {
						advisor_say_script(
							cx,
							str_quip_advisorangry.get(),
							WordAt::Word(1),
							&mut line_at,
							&mut other,
							&mut value,
						);
						said = true;
					}
				}
				// An advisor's default, on the player's civilization.
				_ => {
					let race = player(cx.gs, me as u32).race;
					let civilization = scenario::civilization(cx.gs, race);
					let title = civilization.get_leader_title_text(cx.es).to_vec();
					param(cx, 0, &title);
					advisor_say_script(
						cx,
						str_quip_advisorranddef.get(),
						word,
						&mut line_at,
						&mut other,
						&mut value,
					);
					said = true;
				}
			}
			if said {
				return true;
			}
			quip = (quip + 1) % 8;
		}
	}

	/// An advisor's word on its screen (0x0042b310), by advisor (0 domestic,
	/// 1 trade, 2 military, 3 foreign, 4 cultural, 5 science; 6 none): its
	/// text emptied, then, until one is said: a rare quip, or the advisor's
	/// next word (its count kept, from 0 past 5, 6, 4, 1, 6 and 3), which
	/// its own function picks and which draws rand; the foreign advisor's a
	/// word waiting for it, else, on its first, its text of the player's
	/// rank, or the first line of FOREIGNADVICERANK in the script whose
	/// condition holds.
	pub fn advice(cx: &mut UiCx<'_>, advisor: i32) {
		if advisor == 6 {
			return;
		}
		// The condition's two results [guess], where the original's frame
		// has them, with the line's parse position.
		let (mut other_at, mut value_at) = (0, 0);
		let text = WordAt::Word(advisor);
		cx.ui.advisor_words.words[advisor as usize].data_mut()[0] = 0;
		set_advice_value(cx, 0);
		// How many of each advisor's words it says before starting over.
		const limits: [i32; 6] = [5, 6, 4, 1, 6, 3];
		loop {
			if AdvisorWords::quip(cx, advisor) {
				return;
			}
			let known = (0..=5).contains(&advisor);
			let said = &mut cx.ui.advisor_words.said[advisor as usize];
			*said += 1;
			if *said > if known { limits[advisor as usize] } else { 0 } {
				*said = 0;
			}
			if !known {
				return;
			}
			let done = if advisor != 3 {
				match advisor {
					0 => AdvisorWords::domestic_advice(cx, text),
					1 => AdvisorWords::trade_advice(cx, text),
					2 => AdvisorWords::military_advice(cx, text),
					4 => AdvisorWords::culture_advice(cx, text),
					_ => AdvisorWords::science_advice(cx, text),
				}
			} else {
				// The foreign advisor: a word of its own where one waits; else,
				// the first time round, its text of the player's rank, or the
				// line of FOREIGNADVICERANK in the script whose condition holds.
				let foreign = cx.ui.foreign_advisor.id;
				let pending = ForeignAdvisor::first_spoken(cx, foreign) as u32;
				if pending != 0 {
					let kind = ForeignAdvisor::next_word_kind(cx, foreign);
					ForeignAdvisor::advice_text(cx, foreign, pending as i32, kind);
					return;
				}
				let mut done = false;
				if cx.ui.advisor_words.said[3] == 0 {
					done = true;
					if !ForeignAdvisor::advice_text(cx, foreign, -1, 0) {
						let script = script(cx);
						if !text_open(cx.es, Some(&script), Some(str_foreign_advice_rank.get())) {
							text_read_line(cx.es);
							loop {
								skip_hash(cx);
								let mut line_at = parse_text(cx);
								let kind = script_line_condition(&mut line_at);
								if kind == -1 {
									let input = parse_text(cx);
									say_into(cx, &input, text);
									break;
								}
								if kind == 0 {
									let advisors = cx.ui.advisors.id;
									AdvisorsForm::evaluate(
										cx,
										advisors,
										&line_at,
										&mut other_at,
										&mut value_at,
									);
									set_advice_value(cx, value_at);
								}
								step_back(cx);
								text_read_line(cx.es);
							}
						}
					}
				}
				done
			};
			if done {
				return;
			}
		}
	}
}

/// The more, the less or the same of a count of the two players': the
/// other's at least `more` of the player's, at most `less`, or between.
fn compared<'a>(
	mine: i32,
	theirs: i32,
	more: (i32, i32),
	less: (i32, i32),
	names: [&'a [u8]; 3],
) -> &'a [u8] {
	if theirs >= mine.wrapping_mul(more.0) / more.1 {
		names[0]
	} else if theirs <= mine.wrapping_mul(less.0) / less.1 {
		names[1]
	} else {
		names[2]
	}
}

/// The section `name` of the script, read where it opens, its lines (past
/// a leading '#') walked for the first one whose condition is not one
/// (script_line_condition gives -1) and that one's text made `into`; the
/// conditions' values kept (advice_value) from AdvisorsForm::evaluate's
/// second result (at `value_at`, its first at `other_at`), with the line
/// after its condition at `line_at`. Whether the section opened.
pub fn advisor_say_script(
	cx: &mut UiCx<'_>,
	name: &[u8],
	into: WordAt,
	line_at: &mut Vec<u8>,
	other_at: &mut i32,
	value_at: &mut i32,
) -> bool {
	let script = script(cx);
	if text_open(cx.es, Some(&script), Some(name)) {
		return false;
	}
	text_read_line(cx.es);
	loop {
		skip_hash(cx);
		*line_at = parse_text(cx);
		let kind = script_line_condition(line_at);
		if kind == -1 {
			let input = parse_text(cx);
			say_into(cx, &input, into);
			return true;
		}
		if kind == 0 {
			let advisors = cx.ui.advisors.id;
			let line = line_at.clone();
			AdvisorsForm::evaluate(cx, advisors, &line, other_at, value_at);
			set_advice_value(cx, *value_at);
		}
		step_back(cx);
		text_read_line(cx.es);
	}
}

/// The section `name` of the script, its lines (past a leading '#')
/// skipped while script_line_skip says so, the next one's text made
/// `into`.
pub fn advisor_say_skipping(cx: &mut UiCx<'_>, name: &[u8], into: WordAt) {
	let script = script(cx);
	if text_open(cx.es, Some(&script), Some(name)) {
		return;
	}
	text_read_line(cx.es);
	loop {
		skip_hash(cx);
		let line = parse_text(cx);
		if crate::popup::game_popup_slots::script_line_skip(cx, &line) as u8 == 0 {
			break;
		}
		step_back(cx);
		text_read_line(cx.es);
	}
	let input = parse_text(cx);
	say_into(cx, &input, into);
}

// ------------------------------------------------------------ the screens' showing

/// The advisor's sound and word when shown, with its fade reset.
fn announce(cx: &mut UiCx<'_>, id: WindowId, sound: u32) {
	if dispatch::kind(cx, id) == 6 {
		return;
	}
	play_sound_effect(&mut cx.rules(), sound);
	let advisor = cx.ui.windows.part_mut::<Advisor>(id);
	advisor.said_at = milliseconds();
	advisor.fading = 0;
	let kind = dispatch::kind(cx, id);
	AdvisorWords::advice(cx, kind);
}

/// A section of Text\labels.txt, where it opens, read a line at a time
/// into the first `count` of `lines`.
fn read_section(
	cx: &mut UiCx<'_>,
	reader: &mut TextReader,
	name: &[u8],
	lines: &mut [FixedString<0x104>],
) {
	let file = cx.es.labels_file.get();
	let labels = resolve(cx, file);
	if reader.open(cx.es, Some(&labels), Some(name)) {
		return;
	}
	for line in lines.iter_mut() {
		copy_art_line(line, &line_or_empty(reader.read_line()));
	}
}

/// A button (or a check box's form, or a scroll bar) shown (its slot 4,
/// with 0) or hidden (8).
fn show_button(cx: &mut UiCx<'_>, button: WindowId, shown: bool) {
	if shown {
		dispatch::open(cx, button, 0);
	} else {
		dispatch::close(cx, button);
	}
}

/// A picture read where the scenario resolves `name`, of the palette's
/// `mode`.
fn read_picture(cx: &mut UiCx<'_>, surface: &mut Surface, name: &[u8], mode: u32) {
	let path = resolve(cx, name);
	surface.read_pcx(cx, &path, None, 0, 0x100, mode);
}

/// A sprite made in a block of the heap: an entry of the engine's sprites.
fn new_sprite(cx: &mut UiCx<'_>) -> SpriteRef {
	cx.es.sprites.insert(Sprite::new())
}

/// An array of three sprites in a block of the heap (new[]).
fn new_sprites(cx: &mut UiCx<'_>) -> Vec<SpriteRef> {
	(0..3).map(|_| new_sprite(cx)).collect()
}

impl TradeAdvisor {
	/// The trade advisor's screen shown (0x005ac900): its labels' sections
	/// (#TRADE_ADVISOR, 23 lines of 0x104 bytes at 0x5b8, and
	/// #TRADE_ADVISOR_BUTTONS, 4 at 0x1d14) read from Text\labels.txt where
	/// it opens; where the screen's slot 0x170 says another advisor than 6,
	/// its sound (0x15), the time it opened (0x5ac) and the advisor's word
	/// on it (AdvisorWords::advice, by that slot's advisor); its button
	/// (0x22e8) shown. It returns whether 0x22e5 is 0.
	pub fn show_self(cx: &mut UiCx<'_>, id: WindowId) -> u8 {
		// The text reader, where the original's frame has it.
		let mut reader = TextReader::new();
		reader.init(0x104);
		let mut labels = cx.ui.windows.part::<TradeAdvisor>(id).labels;
		read_section(cx, &mut reader, str_trade_advisor.get(), &mut labels);
		cx.ui.windows.part_mut::<TradeAdvisor>(id).labels = labels;
		let mut buttons = cx.ui.windows.part::<TradeAdvisor>(id).button_text;
		read_section(
			cx,
			&mut reader,
			str_trade_advisor_buttons.get(),
			&mut buttons,
		);
		cx.ui.windows.part_mut::<TradeAdvisor>(id).button_text = buttons;
		announce(cx, id, 0x15);
		dispatch::kind(cx, id);
		let close = cx.ui.windows.part::<TradeAdvisor>(id).close.id;
		dispatch::open(cx, close, 0);
		let shown = cx.ui.windows.part::<TradeAdvisor>(id).busy == 0;
		reader.destruct();
		u8::from(shown)
	}
}

impl ScienceAdvisor {
	/// The science advisor's screen shown (0x005a2e40): #SOREN_ADVISOR (14
	/// lines at 0x5b8) and #SOREN_ADVISOR_BUTTONS (4 at 0x13f0) read, the
	/// advisor announced as the trade advisor's is; the other players in
	/// the game listed (0x25e0, their count at 0x25de) from the first
	/// (0x25dc, cleared), its back button (0x1ed4) shown past the first and
	/// its next (0x1800) where more than 8 follow. It returns 1.
	pub fn show_self(cx: &mut UiCx<'_>, id: WindowId) -> u8 {
		let mut reader = TextReader::new();
		reader.init(0x104);
		let mut texts = cx.ui.windows.part::<ScienceAdvisor>(id).player_texts;
		read_section(cx, &mut reader, str_soren_advisor.get(), &mut texts);
		cx.ui.windows.part_mut::<ScienceAdvisor>(id).player_texts = texts;
		let mut arrows = cx.ui.windows.part::<ScienceAdvisor>(id).arrow_texts;
		read_section(
			cx,
			&mut reader,
			str_soren_advisor_buttons.get(),
			&mut arrows,
		);
		cx.ui.windows.part_mut::<ScienceAdvisor>(id).arrow_texts = arrows;
		reader.close();
		announce(cx, id, 0x15);
		dispatch::kind(cx, id);
		// The other players in the game, whose pages its arrows turn
		// [guess]: the first shown (0x25dc) and their list (0x25e0, as many
		// as 0x25de).
		{
			let screen = cx.ui.windows.part_mut::<ScienceAdvisor>(id);
			screen.first = 0;
			screen.count = 0;
		}
		let me = screen_player(cx);
		for p in 1..32 {
			if !in_game(cx, p) || p == me {
				continue;
			}
			// Its reset fills 16 dwords, but the list holds 32 halfwords.
			let screen = cx.ui.windows.part_mut::<ScienceAdvisor>(id);
			let at = screen.count as usize;
			let word = &mut screen.players[at / 2];
			let shift = 16 * (at % 2);
			*word = ((*word as u32 & !(0xffff << shift)) | ((p as u32 & 0xffff) << shift)) as i32;
			screen.count += 1;
		}
		let (back, next, first, count) = {
			let screen = cx.ui.windows.part::<ScienceAdvisor>(id);
			(
				screen.back_arrow().id,
				screen.next_arrow().id,
				i32::from(screen.first),
				i32::from(screen.count),
			)
		};
		show_button(cx, back, first != 0);
		show_button(cx, next, first + 8 < count);
		reader.destruct();
		1
	}
}

impl CultureAdvisor {
	/// The cultural advisor's screen shown (0x004fa4f0): its map view's
	/// tiles redrawn and updated, the advisor announced as the trade
	/// advisor's is; where it has not its art (0x31c9), #CULTURE_ADVISOR (30
	/// lines at 0x5b8) and #CULTURE_ADVISOR_BUTTONS (4 at 0x2430) read and
	/// its pictures cut (the city view's button's three, the arrow's dot,
	/// the culture meter); the city view's button made with them, shown
	/// unless the game set-up's 0x1a72, and the other button (0x53f0) shown.
	/// It returns whether 0x31c9 is 0.
	pub fn show_self(cx: &mut UiCx<'_>, id: WindowId) -> u8 {
		// The picture's surface and the text reader, where the original's
		// frame has them.
		let mut surface = Surface::new(cx);
		let mut reader = TextReader::new();
		let map = cx
			.ui
			.windows
			.part::<CultureAdvisor>(id)
			.map
			.expect("the cultural advisor's map is the advisors' from its making");
		MapView::redraw_tiles(cx, map, 0);
		MapView::update(cx, map);
		announce(cx, id, 0x15);
		dispatch::kind(cx, id);
		// Its labels and art, unless it has them (0x31c9): the city view's
		// button's three pictures (an array of the heap, 0x5c3c), the arrow's
		// dot (0x5c34) and the meter (0x5c38).
		if cx.ui.windows.part::<CultureAdvisor>(id).keeps_art == 0 {
			reader.init(0x104);
			let mut labels = cx.ui.windows.part::<CultureAdvisor>(id).labels;
			read_section(cx, &mut reader, str_culture_advisor.get(), &mut labels);
			cx.ui.windows.part_mut::<CultureAdvisor>(id).labels = labels;
			let mut buttons = cx.ui.windows.part::<CultureAdvisor>(id).button_text;
			read_section(
				cx,
				&mut reader,
				str_culture_advisor_buttons.get(),
				&mut buttons,
			);
			cx.ui.windows.part_mut::<CultureAdvisor>(id).button_text = buttons;
			let icons = new_sprites(cx);
			cx.ui.windows.part_mut::<CultureAdvisor>(id).view_icons = Some(icons.clone());
			read_picture(cx, &mut surface, str_art_advisor_cityview_icon.get(), 2);
			let (mut k, mut x) = (0, 1);
			while x < 0x70 {
				cut_from(cx, icons[k], &surface, x, 1, 0x24, 0x1a, 1, 1);
				k += 1;
				x += 0x25;
			}
			let arrow = new_sprite(cx);
			cx.ui.windows.part_mut::<CultureAdvisor>(id).arrow = Some(arrow);
			read_picture(cx, &mut surface, str_art_arrowdot.get(), 1);
			copy_from(cx, arrow, &mut surface, 0, 0, 0x32, 0xd, 1, 1);
			let meter = new_sprite(cx);
			cx.ui.windows.part_mut::<CultureAdvisor>(id).meter = Some(meter);
			read_picture(cx, &mut surface, str_art_cultureometer.get(), 1);
			copy_from(cx, meter, &mut surface, 1, 1, 0x49, 0xd, 1, 1);
			surface.release_surface(cx.es);
		}
		// The city view's button, made anew with its pictures and hidden,
		// shown but in the game set-up's 0x1a72; and the other button
		// (0x53f0) shown.
		let (city_view, close) = {
			let screen = cx.ui.windows.part::<CultureAdvisor>(id);
			(screen.view_button.id, screen.close_button.id)
		};
		Button::create_button(cx, city_view, None, 0, 0x38e, 0xfd, 0x24, 0x1a, Some(id), 0);
		let icons = cx.ui.windows.part::<CultureAdvisor>(id).view_icons.clone();
		let icons = icons.expect("the city view's pictures are cut before its button is made");
		for k in 0..3 {
			cx.ui.windows.part_mut::<Button>(city_view).images[k] = Some(icons[k]);
		}
		show_button(cx, city_view, false);
		show_button(cx, close, true);
		let intro = cx.gs.scenario.game_setup.unknown_1a72;
		show_button(cx, city_view, intro == 0);
		let shown = cx.ui.windows.part::<CultureAdvisor>(id).keeps_art == 0;
		reader.destruct();
		surface.destruct(cx);
		u8::from(shown)
	}
}

impl DomesticAdvisor {
	/// The domestic advisor's screen shown (0x00522440): the advisor
	/// announced as the trade advisor's is; where it has not its art
	/// (0x7c04), #DOMESTIC_ADVISOR (55 lines at 0x5b8) read and its
	/// pictures cut (the plus's and the minus's three each, three buttons'
	/// from one picture read anew each time); its parts arranged
	/// (DomesticAdvisor::arrange) and five buttons shown. It returns whether
	/// 0x7c04 is 0.
	pub fn show_self(cx: &mut UiCx<'_>, id: WindowId) -> u8 {
		let mut surface = Surface::new(cx);
		let mut reader = TextReader::new();
		announce(cx, id, 0x15);
		dispatch::kind(cx, id);
		// Its labels and art, unless it has them (0x7c04): the plus's and the
		// minus's three pictures each (arrays of the heap, 0x59cc and
		// 0x59c8), and the three buttons' (0x459c, from one picture read anew
		// for each).
		if cx.ui.windows.part::<DomesticAdvisor>(id).keeps_art == 0 {
			reader.init(0x104);
			let mut labels = cx.ui.windows.part::<DomesticAdvisor>(id).labels;
			read_section(cx, &mut reader, str_domestic_advisor.get(), &mut labels);
			cx.ui.windows.part_mut::<DomesticAdvisor>(id).labels = labels;
			reader.close();
			let plus = new_sprites(cx);
			cx.ui.windows.part_mut::<DomesticAdvisor>(id).plus_art = Some(plus.clone());
			let minus = new_sprites(cx);
			cx.ui.windows.part_mut::<DomesticAdvisor>(id).minus_art = Some(minus.clone());
			read_picture(cx, &mut surface, str_art_domestic_plusminus.get(), 2);
			let (mut k, mut x) = (0, 1);
			while x < 0x25 {
				cut_from(cx, plus[k], &surface, x, 2, 0xc, 6, 1, 1);
				cut_from(cx, minus[k], &surface, x, 9, 0xc, 0xc, 1, 1);
				k += 1;
				x += 0xc;
			}
			surface.release_surface(cx.es);
			let (mut k, mut y) = (0, 0);
			while y < 0x4e {
				let icon = new_sprite(cx);
				cx.ui.windows.part_mut::<DomesticAdvisor>(id).button_art[k] = Some(icon);
				read_picture(cx, &mut surface, str_art_domestic_button.get(), 2);
				cut_from(cx, icon, &surface, 0, y, 0x92, 0x1a, 1, 1);
				surface.release_surface(cx.es);
				k += 1;
				y += 0x1a;
			}
		}
		DomesticAdvisor::arrange(cx, id);
		for index in [0usize, 2, 1, 3, 4] {
			let screen = cx.ui.windows.part::<DomesticAdvisor>(id);
			let button = if index < 4 {
				screen.arrows[index].id
			} else {
				screen.close_button.id
			};
			show_button(cx, button, true);
		}
		let shown = cx.ui.windows.part::<DomesticAdvisor>(id).keeps_art == 0;
		reader.destruct();
		surface.destruct(cx);
		u8::from(shown)
	}
}

impl MilitaryAdvisor {
	/// The military advisor's screen shown (0x0056e420): its navigation's
	/// three arrows cut, #MILITARY_ADVISOR (38 lines at 0x5f8) and
	/// #MILITARY_ADVISOR_BUTTONS (8 at 0x2c90) read, its map view's tiles
	/// redrawn and updated; the player it shows (0x35c4) kept while in the
	/// game, else the first other in it that the player has met (or any,
	/// outside a network game with the debug bits' 4); its parts arranged,
	/// the advisor announced as the trade advisor's is, a button (0x3604)
	/// shown, and its two tables of the unit types (0x5b8, 0x5d4) made a
	/// row per type anew. It returns whether 0x28d35 is 0.
	pub fn show_self(cx: &mut UiCx<'_>, id: WindowId) -> u8 {
		let mut surface = Surface::new(cx);
		let mut reader = TextReader::new();
		// The navigation's three arrows.
		read_picture(cx, &mut surface, str_art_military_nav.get(), 2);
		for k in 0..3 {
			let sprite = cx.ui.windows.part::<MilitaryAdvisor>(id).navigation[k].0;
			cut_from(cx, sprite, &surface, 0xc * k as i32, 0xc, 0xc, 0x15, 1, 1);
		}
		reader.init(0x104);
		let mut labels = cx.ui.windows.part::<MilitaryAdvisor>(id).section_labels;
		read_section(cx, &mut reader, str_military_advisor.get(), &mut labels);
		cx.ui.windows.part_mut::<MilitaryAdvisor>(id).section_labels = labels;
		let mut buttons = cx.ui.windows.part::<MilitaryAdvisor>(id).button_text;
		read_section(
			cx,
			&mut reader,
			str_military_advisor_buttons.get(),
			&mut buttons,
		);
		cx.ui.windows.part_mut::<MilitaryAdvisor>(id).button_text = buttons;
		let map = cx
			.ui
			.windows
			.part::<MilitaryAdvisor>(id)
			.map_view
			.expect("the military advisor's map is the advisors' from its making");
		MapView::redraw_tiles(cx, map, 0);
		MapView::update(cx, map);
		// The player it shows (0x35c4): kept while in the game, else the
		// first other player in it that the player has met, or any outside a
		// network game with the debug bits' 4.
		cx.ui.windows.part_mut::<MilitaryAdvisor>(id).unknown_28d38 = 2;
		let mut shown = cx.ui.windows.part::<MilitaryAdvisor>(id).shown_player;
		if shown != -1 && !in_game(cx, shown) {
			shown = -1;
		}
		if shown == -1 {
			let debug = |cx: &mut UiCx<'_>| {
				if is_multiplayer(cx.gs) {
					cx.gs.game.debug_bits &= !0x0c;
				}
				cx.gs.game.debug_bits & 4 == 4
			};
			for p in 1..32 {
				let me = screen_player(cx);
				if !in_game(cx, p) || p == me {
					continue;
				}
				if met(cx, p) || (!is_multiplayer(cx.gs) && debug(cx)) {
					shown = p;
					break;
				}
			}
		}
		cx.ui.windows.part_mut::<MilitaryAdvisor>(id).shown_player = shown;
		MilitaryAdvisor::arrange(cx, id);
		announce(cx, id, 0x15);
		dispatch::kind(cx, id);
		let close = cx.ui.windows.part::<MilitaryAdvisor>(id).close_button.id;
		show_button(cx, close, true);
		let military = cx.ui.windows.part_mut::<MilitaryAdvisor>(id);
		military.leader_count = 0;
		military.first_leader = None;
		// Its two tables of the unit types, emptied and made a row per type
		// anew.
		for shown_rows in [false, true] {
			let military = cx.ui.windows.part_mut::<MilitaryAdvisor>(id);
			let rows = if shown_rows {
				&mut military.shown_rows
			} else {
				&mut military.our_rows
			};
			unit_rows_reset(cx.gs, rows);
		}
		let result = cx.ui.windows.part::<MilitaryAdvisor>(id).closing == 0;
		reader.destruct();
		surface.destruct(cx);
		u8::from(result)
	}
}

impl ForeignAdvisor {
	/// The foreign advisor's screen shown (0x00533290): where it has not its
	/// art (0x37f0), #FOREIGN_ADVISOR (44 lines at 0x62c) and the two lines
	/// of #FOREIGN_ADVISOR_BUTTONS (0x32dc, 0x33e0) read, the leader's
	/// highlight cut twice; its button made anew with the two lines as text
	/// and tooltip, and hidden; its eight players compared (0x5d8) put in
	/// order: the screen's player first, the others in the game that the
	/// player has met, once each, and the empty places filled with those
	/// not listed; its two groups of check boxes set up, shown by its mode
	/// (0x5d4); its scroll bar made, hidden; the advisor announced as the
	/// trade advisor's is; and its parts arranged and refreshed. It returns
	/// whether 0x37f0 is 0.
	pub fn show_self(cx: &mut UiCx<'_>, id: WindowId) -> u8 {
		let mut surface = Surface::new(cx);
		let mut reader = TextReader::new();
		// Its labels and art, unless it has them (0x37f0): the leader's
		// highlight, twice (0x35f4, 0x35f8), from one picture read anew.
		if cx.ui.windows.part::<ForeignAdvisor>(id).in_diplomacy == 0 {
			reader.init(0x104);
			let mut labels = cx.ui.windows.part::<ForeignAdvisor>(id).labels;
			read_section(
				cx,
				&mut reader,
				str_foreign_advisor.get(),
				&mut labels[..0x2c],
			);
			let file = cx.es.labels_file.get();
			let path = resolve(cx, file);
			if !reader.open(cx.es, Some(&path), Some(str_foreign_advisor_buttons.get())) {
				copy_art_line(&mut labels[44], &line_or_empty(reader.read_line()));
				copy_art_line(&mut labels[45], &line_or_empty(reader.read_line()));
			}
			cx.ui.windows.part_mut::<ForeignAdvisor>(id).labels = labels;
			reader.close();
			for (hover, x) in [(false, 0x80), (true, 1)] {
				let highlight = new_sprite(cx);
				let screen = cx.ui.windows.part_mut::<ForeignAdvisor>(id);
				if hover {
					screen.highlight_hover = Some(highlight);
				} else {
					screen.highlight = Some(highlight);
				}
				read_picture(cx, &mut surface, str_art_leader_highlight.get(), 1);
				copy_from(cx, highlight, &mut surface, x, 1, 0x7e, 0x7e, 1, 1);
			}
			surface.release_surface(cx.es);
		}
		// Its button (0x38f0) made anew in its box (0x38e0) with the advisors'
		// button's pictures, its font of size 0xc, its text and tooltip, and
		// hidden.
		let screen = cx.ui.windows.part_mut::<ForeignAdvisor>(id);
		screen.deals_scroll = 0;
		let b = UiRect {
			left: 0x50,
			top: 0x64,
			right: 0xe4,
			bottom: 0x7e,
		};
		screen.more_civs_box = b;
		let button = screen.more_civs_button.id;
		Button::create_button(
			cx,
			button,
			None,
			0x16,
			b.left,
			b.top,
			b.right - b.left,
			b.bottom - b.top,
			Some(id),
			0,
		);
		let pictures = cx.ui.advisor_button_sprites;
		for k in 0..3 {
			cx.ui.windows.part_mut::<Button>(button).images[k] = Some(pictures[k]);
		}
		let font = font_get(cx, 0xc, 0);
		let surface_of = &mut cx.ui.windows.part_mut::<Form>(button).surface;
		surface_of.set_font(cx.es, font, None, None, None);
		dispatch::refresh(cx, button);
		let (text, tip) = {
			let labels = &cx.ui.windows.part::<ForeignAdvisor>(id).labels;
			(labels[44], labels[45])
		};
		Button::set_text(cx, button, Some(text.view()));
		Button::set_tooltip(cx, button, Some(tip.view()));
		show_button(cx, button, false);

		// The players it compares (0x5d8, eight, -1 for none), each with two
		// flags (0x5f8 and 0x37f1, a byte each): the screen's player first,
		// swapped with the first's place where it was listed; then those not
		// in the game or not met dropped, and those listed twice; the flags of
		// the empty places cleared; and, where a player met is not listed,
		// the empty places filled with those, in order.
		let me = screen_player(cx);
		let first = cx.ui.windows.part::<ForeignAdvisor>(id).record.compared[0];
		if first != -1 && first != me {
			let screen = cx.ui.windows.part_mut::<ForeignAdvisor>(id);
			for k in 0..8 {
				if screen.record.compared[k] != me {
					continue;
				}
				screen.record.compared[k] = first;
				screen.record.compared_flags[k] = screen.record.compared_flags[0];
				screen.spoken[k] = screen.spoken[0];
				break;
			}
		}
		cx.ui.windows.part_mut::<ForeignAdvisor>(id).record.compared[0] = me;
		for k in 0..8 {
			let p = cx.ui.windows.part::<ForeignAdvisor>(id).record.compared[k];
			if p < 0 || !in_game(cx, p) || (!met(cx, p) && p != me) {
				cx.ui.windows.part_mut::<ForeignAdvisor>(id).record.compared[k] = -1;
			}
		}
		let mut seen = 0u32;
		for k in 0..8 {
			let compared = &mut cx.ui.windows.part_mut::<ForeignAdvisor>(id).record.compared;
			let p = compared[k];
			if p == -1 {
				continue;
			}
			let bit = 1u32 << (p & 31);
			if seen & bit != 0 {
				compared[k] = -1;
			} else {
				seen |= bit;
			}
		}
		for k in 0..8 {
			let p = cx.ui.windows.part::<ForeignAdvisor>(id).record.compared[k];
			if p != -1 {
				if in_game(cx, p) {
					continue;
				}
				cx.ui.windows.part_mut::<ForeignAdvisor>(id).record.compared[k] = -1;
			}
			let screen = cx.ui.windows.part_mut::<ForeignAdvisor>(id);
			screen.record.compared_flags[k] = 0;
			screen.spoken[k] = 0;
		}
		let listable = |cx: &UiCx<'_>, p: i32| {
			in_game(cx, p) && player(cx.gs, p as u32).id != 0 && p != me && met(cx, p)
		};
		let listed = |cx: &UiCx<'_>, p: i32| {
			cx.ui
				.windows
				.part::<ForeignAdvisor>(id)
				.record
				.compared
				.contains(&p)
		};
		let complete = (0..32).all(|p| !listable(cx, p) || listed(cx, p));
		if !complete {
			for p in 0..32 {
				if !listable(cx, p) || listed(cx, p) {
					continue;
				}
				let compared = &mut cx.ui.windows.part_mut::<ForeignAdvisor>(id).record.compared;
				if let Some(slot) = compared.iter_mut().find(|slot| **slot == -1) {
					*slot = p;
				}
			}
		}
		// Two groups of check boxes, their flags from 0x600 and 0x606, the
		// first shown in mode 0 (0x5d4) and the second in mode 1.
		const groups: [(usize, i32, i32); 2] = [(0, 0x20f, 0), (6, 0x1ac, 1)];
		for (first, end, mode) in groups {
			let mut index = 0;
			let mut y = 0x149;
			while y < end {
				let screen = cx.ui.windows.part::<ForeignAdvisor>(id);
				let check_box = screen.check_boxes[first + index].id;
				let (shown, checked) = (
					screen.record.mode == mode,
					if mode == 0 {
						screen.record.mode_0_boxes[index]
					} else {
						screen.record.mode_1_boxes[index]
					},
				);
				CheckBoxState::reset_control(cx, check_box);
				list_part_set_bounds(cx, check_box, 0x2e9, y, 0x1c, 0x23, 0);
				CheckBoxState::set_text(cx, check_box, Some(str_none.get()), 0, 1);
				dispatch::attach_to(cx, check_box, Some(id), 0x2e9, y, 0x1000120);
				show_button(cx, check_box, shown);
				CheckBoxState::set_checked(cx, check_box, u32::from(checked));
				y += 0x21;
				index += 1;
			}
		}
		let bar = cx.ui.windows.part::<ForeignAdvisor>(id).deals_bar.id;
		ScrollBar::create(cx, bar, 0x3bd, 0x155, 0x14, 0xb2, Some(id), 0, 0);
		show_button(cx, bar, false);
		announce(cx, id, 0x15);
		dispatch::kind(cx, id);
		ForeignAdvisor::arrange(cx, id);
		dispatch::refresh(cx, id);
		let result = cx.ui.windows.part::<ForeignAdvisor>(id).in_diplomacy == 0;
		reader.destruct();
		surface.destruct(cx);
		u8::from(result)
	}
}
