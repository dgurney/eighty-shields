//! The diplomacy screen's words that are not the AI's, the section of the
//! script that words are read from, and the AI's answer and mood.

use civ3_base::FixedString;
use civ3_base::crt::strings::read_decimal;
use civ3_base::text::cstr;
use civ3_core::timer::milliseconds;
use civ3_engine::files::{text_open, text_read_line};
use civ3_engine::flc::ByteAt;
use civ3_engine::regions::WindowId;
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::Player;
use civ3_game::scenario::Scenario;
use civ3_game::state::scenario;

use crate::advisors::WordAt;
use crate::advisors::advisors::{advisor_say_script, advisor_say_skipping};
use crate::diplomacy::diplomacy_form::city_name;
use crate::diplomacy_form::DiplomacyForm;
use crate::diplomacy_text::{form, form_mut, offers};
use crate::engine::graphics::snippets::process_text_snippet;
use crate::popup::game_popup_slots::script_line_condition;
use crate::source_literals as ui_literals;
use crate::state::UiCx;
use civ3_base::literals::source as literals;

civ3_base::string!(str_advice_deal_accept = b"DIPLOADVICETRADE_DEAL_ACCEPT");
civ3_base::string!(str_advice_deal_neutral_reject = b"DIPLOADVICETRADE_DEAL_NEUTRALREJECT");
civ3_base::string!(str_advice_deal_strong_reject = b"DIPLOADVICETRADE_DEAL_STRONGREJECT");
civ3_base::string!(str_advice_deal_total_reject = b"DIPLOADVICETRADE_DEAL_TOTALREJECT");
civ3_base::string!(str_advice_deal_weak_reject = b"DIPLOADVICETRADE_DEAL_WEAKREJECT");

/// The AI's answer to the offers on the table (Player::consider_trade's
/// slot 0x94, as the screen asks it: no random adjustment, by its
/// attitude), with the shortfall and the third player it names. The
/// table's two lists are lent to it.
pub(crate) fn consider_trade(
	cx: &mut UiCx<'_>,
	id: WindowId,
	shortfall: &mut i32,
	third: &mut i32,
) -> i32 {
	let me = cx.ui.screen_player();
	let f = form_mut(cx, id);
	let other = f.other;
	let at = other as usize;
	let mut ours = std::mem::take(&mut f.our_offers[at]);
	let mut theirs = std::mem::take(&mut f.their_offers[at]);
	let mut lasting_shortfall = 0;
	let answer = Player::consider_trade(
		&mut cx.rules(),
		other,
		&mut ours,
		&mut theirs,
		me,
		0,
		1,
		false,
		false,
		shortfall,
		&mut lasting_shortfall,
		third,
	);
	let f = form_mut(cx, id);
	f.our_offers[at] = ours;
	f.their_offers[at] = theirs;
	answer
}

impl DiplomacyForm {
	/// The words of a section of Text\diplomacy.txt in temp_str. The
	/// section's lines: those of its head (#civ, #power, #mood and #random,
	/// script_line_condition's 1 to 4) say how its lines group, by the
	/// other's civilization's text, by the two players' power [guess] and by
	/// the other's mood toward the player, each group of `count` (#random)
	/// lines; its messages so far, not rand, pick one in it. Outside a
	/// network game the debugging flag [guess] adds the section's name.
	///
	/// A head that runs to the file's end ends there.
	pub fn print_section(cx: &mut UiCx<'_>, id: WindowId, section: &FixedString<0x100>) {
		let me = cx.ui.screen_player();
		let other = form(cx, id).other;
		let script =
			Scenario::resolve(&mut cx.rules(), ui_literals::str_diplomacy_file.get(), true)
				.to_vec();
		if text_open(cx.es, Some(&script), Some(section.view())) {
			return;
		}
		let (mut by_civ, mut by_power, mut by_mood) = (false, false, false);
		let mut count: u32 = 1;
		loop {
			let Some(line) = text_read_line(cx.es).map(<[u8]>::to_vec) else {
				break;
			};
			if line.first() != Some(&b'#') {
				break;
			}
			let mut line_at = line[1..].to_vec();
			let value = |line_at: &[u8]| read_decimal(line_at);
			match script_line_condition(&mut line_at) {
				1 => by_civ = value(&line_at) == 1,
				2 => by_power = value(&line_at) == 1,
				3 => by_mood = value(&line_at) == 1,
				4 => {
					count = if value(&line_at) < 1 {
						1
					} else {
						value(&line_at) as u32
					};
				}
				_ => {}
			}
		}
		let moods: u32 = if by_mood { 3 } else { 1 };
		let mut skip: u32 = 0;
		if by_civ {
			let race = cx.gs.players[other as usize].race;
			let text = scenario::civilization(cx.gs, race).diplomacy_text;
			let group = if text >= 0 { text } else { race - 1 };
			skip = moods
				.wrapping_mul(if by_power { 3 } else { 1 })
				.wrapping_mul(group as u32)
				.wrapping_mul(count);
		}
		if by_power {
			// The player's power [guess: a rank] against the other's: one
			// above, one below, or otherwise (but further above, which adds
			// none).
			let mine = cx.gs.players[me as usize].unknown_24;
			let theirs = cx.gs.players[other as usize].unknown_24;
			if mine > theirs {
				if mine == theirs + 1 {
					skip = skip.wrapping_add(moods.wrapping_mul(count));
				}
			} else if mine == theirs - 1 {
				skip = skip.wrapping_add(moods.wrapping_mul(count));
			} else {
				skip = skip.wrapping_add(2u32.wrapping_mul(moods).wrapping_mul(count));
			}
		}
		if by_mood {
			let mood = Player::mood_toward(cx.gs, other, me, 0);
			if mood == 4 {
				skip = skip.wrapping_add(2u32.wrapping_mul(count));
			} else if mood != 0 {
				skip = skip.wrapping_add(count);
			}
		}
		skip = skip.wrapping_add(form(cx, id).messages_said as u32 % count);
		let mut n = skip as i32;
		while n >= 1 {
			text_read_line(cx.es);
			n -= 1;
		}
		cx.es.temp_str.chars[0] = 0;
		// The snippet's text is the line the reader read last, where the
		// preferences' value points (prefs_value, the line's start).
		let ByteAt(at) = cx
			.es
			.prefs_value
			.expect("the start-up's statics point prefs_value into the reader's line");
		let line = cstr::view(
			&cx.es
				.text_reader
				.line
				.as_deref()
				.expect("the global reader has its line from its static constructor")
				[at as usize..],
		)
		.to_vec();
		let mut words = FixedString::<0x1000>::new();
		process_text_snippet(cx, &line, words.data_mut());
		cx.es.temp_str.assign(words.view());
		if is_multiplayer(cx.gs) {
			return;
		}
		// The debugging flag that shows the section's name [guess], which a
		// network game clears.
		if is_multiplayer(cx.gs) {
			cx.gs.game.debug_bits &= !0xc;
		}
		if cx.gs.game.debug_bits & 4 != 0 {
			cx.es.temp_str.append(literals::str_space.get());
			cx.es.temp_str.append(section.view());
		}
	}

	/// The player's words (0x005157e0), the messages from 0x35: the name of
	/// the other's leader, the offers of a side or a city where the words
	/// take one as their parameter, and their section of
	/// Text\diplomacy.txt, read as the AI's are.
	pub fn print_message(cx: &mut UiCx<'_>, id: WindowId, message: i32, arg: i32) {
		// The name of the script's section, made where the original's frame
		// has it.
		let mut section = FixedString::<0x100>::new();
		let mut name = |text: &str| section.assign(text.as_bytes());
		let param = |cx: &mut UiCx<'_>, text: &[u8]| {
			civ3_engine::graphics::snippets::text_param_string(cx.es, 0, text, -1, -1);
		};
		// The words' parameter: the name of the other's leader, or the
		// offers of the other's list to the player (theirs) or the player's
		// to it.
		let leader = |cx: &mut UiCx<'_>| {
			let other = form(cx, id).other;
			let text = Player::leader_name(&mut cx.rules(), other);
			param(cx, &text);
		};
		let offers_param = |cx: &mut UiCx<'_>, ours: bool| {
			let list = offers(cx, id, ours).clone();
			DiplomacyForm::param_offers(cx, id, 0, &list, 0);
		};
		match message {
			0x35 => name("USERACCEPT"),
			0x36 => name("USERREJECT"),
			0x37 => name("USERCOUNTER"),
			0x38 => name("USERTHREAT"),
			0x39 => {
				offers_param(cx, false);
				name("USERASKFORCOUNTER");
			}
			0x3a => {
				leader(cx);
				name("USEROFFER");
			}
			0x3b => {
				offers_param(cx, false);
				name("USERASKFORTREATY");
			}
			0x3c => name("USERGIFT"),
			0x3d => {
				offers_param(cx, true);
				name("USERASKFOREXCHANGE");
			}
			0x3e => name("USERNEVERMIND"),
			0x3f => {
				leader(cx);
				name("USERPROPOSAL");
			}
			0x40 => {
				leader(cx);
				name("USERUNDERSTAND");
			}
			0x41 => name("USERASKFORLOAN"),
			0x42 => name("USERMAPTRADE"),
			0x43 => {
				// With the city that `arg` names (none's name where there
				// is no such city), or without one.
				if arg == -1 {
					name("USERPEACETREATYTHREAT");
				} else {
					let text = city_name(cx, arg);
					param(cx, &text);
					name("USERPEACETREATYTHREATCITY");
				}
			}
			0x44 => name("USERPEACETREATY"),
			0x45 => name("USERAUTORIGHTOFPASSAGE"),
			0x46 => name("USERBORDERWARNING"),
			0x47 => name("USERBORDERWAR"),
			0x48 => {
				leader(cx);
				name("USERWILLGIVETRIBUTE");
			}
			0x49 => name("USERWILLNOTGIVETRIBUTE"),
			0x4a => name("USERWILLRETREAT"),
			0x4b => name("USERWILLRETURNHOME"),
			0x4c => name("USERWAR"),
			0x4d => {
				leader(cx);
				name("USEREXIT");
			}
			_ => {}
		}
		DiplomacyForm::print_section(cx, id, &section);
	}

	/// The foreign advisor's word on the trade (0x00517b70): emptied, then
	/// the AI's answer to the offers on the table said from the script's
	/// section of that answer (accepted, or rejected weakly, neutrally or
	/// strongly), or for any other answer the total rejection's lines with
	/// script_line_skip. The words then stay their longer time, from now.
	pub fn ai_answer(cx: &mut UiCx<'_>, id: WindowId) {
		// The script's line parse position and AdvisorsForm::evaluate's two
		// results, where the original's frame has them.
		let mut line_at = Vec::new();
		let mut other_at = 0;
		let mut value_at = 0;
		cx.ui.advisor_words.trade_word.chars[0] = 0;
		let (mut shortfall, mut third) = (0, 0);
		let answer = consider_trade(cx, id, &mut shortfall, &mut third);
		let into = WordAt::Trade;
		let section = match answer {
			0x24 => Some(str_advice_deal_accept),
			0x25 => Some(str_advice_deal_weak_reject),
			0x26 => Some(str_advice_deal_neutral_reject),
			0x27 => Some(str_advice_deal_strong_reject),
			_ => None,
		};
		match section {
			Some(section) => {
				advisor_say_script(
					cx,
					section.get(),
					into,
					&mut line_at,
					&mut other_at,
					&mut value_at,
				);
			}
			None => advisor_say_skipping(cx, str_advice_deal_total_reject.get(), into),
		}
		let f = form_mut(cx, id);
		f.advice_stays = 1;
		f.advice_time = milliseconds();
	}

	/// The leader's art set by the AI's mood (0x0051b4f0): 50 less three
	/// times its attitude toward the player, within 20 and 80, then by what
	/// it makes of the offers on the table (20 more for those it accepts,
	/// none, 10 or 20 less by how far it is from that), within 0 and 100.
	pub fn ai_mood(cx: &mut UiCx<'_>, id: WindowId) {
		let me = cx.ui.screen_player();
		let other = form(cx, id).other;
		let mut mood = 0x32 - 3 * Player::attitude_toward(cx.gs, other, me, 0);
		mood = mood.clamp(0x14, 0x50);
		// The AI's answer to the trade, as a message: its acceptance, or one
		// of its four rejections.
		let (mut shortfall, mut third) = (0, 0);
		match consider_trade(cx, id, &mut shortfall, &mut third) {
			0x24 => mood += 0x14,
			0x25 => {}
			0x27 => mood -= 0x14,
			_ => mood -= 0xa,
		}
		mood = mood.clamp(0, 100);
		form_mut(cx, id).leader.set_mood(mood);
	}
}
