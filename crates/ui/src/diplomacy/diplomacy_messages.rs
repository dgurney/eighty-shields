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
use civ3_game::player::Leader;
use civ3_game::scenario::Scenario;
use civ3_game::state::scenario;

use crate::advisors::AdvisorMessageAt;
use crate::advisors::advisors::{advisor_say_script, advisor_say_skipping};
use crate::diplomacy::diplomacy_form::city_name;
use crate::diplomacy_form::DiplomacyWindow;
use crate::diplomacy_text::{form, form_mut, offers};
use crate::engine::graphics::snippets::process_text_snippet;
use crate::popup::game_popup_slots::script_line_condition;
use crate::source_literals as ui_literals;
use crate::state::UiCx;
use civ3_base::literals::source as literals;

civ3_base::string!(STR_ADVICE_DEAL_ACCEPT = b"DIPLOADVICETRADE_DEAL_ACCEPT");
civ3_base::string!(STR_ADVICE_DEAL_NEUTRAL_REJECT = b"DIPLOADVICETRADE_DEAL_NEUTRALREJECT");
civ3_base::string!(STR_ADVICE_DEAL_STRONG_REJECT = b"DIPLOADVICETRADE_DEAL_STRONGREJECT");
const STR_ADVICE_DEAL_TOTAL_REJECT: &[u8] = b"DIPLOADVICETRADE_DEAL_TOTALREJECT";
civ3_base::string!(STR_ADVICE_DEAL_WEAK_REJECT = b"DIPLOADVICETRADE_DEAL_WEAKREJECT");

/// The AI's answer to the offers on the table, with the deal's shortfall
/// and the third player the answer names.
pub(crate) struct TradeAnswer {
	pub answer: i32,
	pub shortfall: i32,
	pub third: i32,
}

/// The AI's answer to the offers on the table (Leader::ai_consider_offer's
/// slot 0x94, as the screen asks it: no random adjustment, by its
/// attitude). The table's two lists are lent to it.
pub(crate) fn consider_trade(cx: &mut UiCx<'_>, id: WindowId) -> TradeAnswer {
	let me = cx.ui.screen_player();
	let form = form_mut(cx, id);
	let other = form.other;
	let at = other as usize;
	let mut ours = std::mem::take(&mut form.our_offers[at]);
	let mut theirs = std::mem::take(&mut form.their_offers[at]);
	let (mut shortfall, mut lasting_shortfall, mut third) = (0, 0, 0);
	let answer = Leader::ai_consider_offer(
		&mut cx.rules(),
		other,
		&mut ours,
		&mut theirs,
		me,
		0,
		1,
		false,
		false,
		&mut shortfall,
		&mut lasting_shortfall,
		&mut third,
	);
	let form = form_mut(cx, id);
	form.our_offers[at] = ours;
	form.their_offers[at] = theirs;
	TradeAnswer {
		answer,
		shortfall,
		third,
	}
}

impl DiplomacyWindow {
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
			Scenario::resolve(&mut cx.rules(), ui_literals::STR_DIPLOMACY_FILE, true).to_vec();
		if text_open(cx.es, Some(&script), Some(section.view())) {
			return;
		}
		let (mut by_civ, mut by_power, mut by_mood) = (false, false, false);
		let mut count: u32 = 1;
		while let Some(line) = text_read_line(cx.es).map(<[u8]>::to_vec) {
			if line.first() != Some(&b'#') {
				break;
			}
			let mut line_at = line[1..].to_vec();
			let condition = script_line_condition(&mut line_at);
			let value = read_decimal(&line_at);
			match condition {
				1 => by_civ = value == 1,
				2 => by_power = value == 1,
				3 => by_mood = value == 1,
				4 => count = value.max(1) as u32,
				_ => {}
			}
		}
		let moods: u32 = if by_mood { 3 } else { 1 };
		let mut skip: u32 = if by_civ {
			let race = cx.gs.players[other as usize].race;
			let text = scenario::civilization(cx.gs, race).diplomacy_text;
			let group = if text >= 0 { text } else { race - 1 };
			moods
				.wrapping_mul(if by_power { 3 } else { 1 })
				.wrapping_mul(group as u32)
				.wrapping_mul(count)
		} else {
			0
		};
		if by_power {
			// The player's power [guess: a rank] against the other's: one
			// above, one below, or otherwise (but further above, which adds
			// none).
			let mine = cx.gs.players[me as usize].power_rank;
			let theirs = cx.gs.players[other as usize].power_rank;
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
			let mood = Leader::ai_anger_at_level(cx.gs, other, me, false);
			if mood == 4 {
				skip = skip.wrapping_add(2u32.wrapping_mul(count));
			} else if mood != 0 {
				skip = skip.wrapping_add(count);
			}
		}
		skip = skip.wrapping_add(form(cx, id).messages_said as u32 % count);
		for _ in 0..skip as i32 {
			text_read_line(cx.es);
		}
		cx.es.temp_str.chars[0] = 0;
		// The snippet's text is the line the reader read last, where the
		// preferences' value points (prefs_line_cursor, the line's start).
		let ByteAt(at) = cx
			.es
			.prefs_line_cursor
			.expect("the start-up's statics point prefs_line_cursor into the reader's line");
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
		// The debugging flag that shows the section's name [guess], outside a
		// network game.
		if is_multiplayer(cx.gs) {
			return;
		}
		if cx.gs.game.debug_bits & 4 != 0 {
			cx.es.temp_str.append(literals::STR_SPACE.get());
			cx.es.temp_str.append(section.view());
		}
	}

	/// The player's words (0x005157e0), the messages from 0x35: the name of
	/// the other's leader, the offers of a side or a city where the words
	/// take one as their parameter, and their section of
	/// Text\diplomacy.txt, read as the AI's are.
	pub fn user_comment(cx: &mut UiCx<'_>, id: WindowId, message: i32, arg: i32) {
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
			let text = Leader::leader_name(&mut cx.rules(), other);
			param(cx, &text);
		};
		let offers_param = |cx: &mut UiCx<'_>, ours: bool| {
			let list = offers(cx, id, ours).clone();
			DiplomacyWindow::parse_deal(cx, id, 0, &list, false);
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
		DiplomacyWindow::print_section(cx, id, &section);
	}

	/// The foreign advisor's word on the trade (0x00517b70): emptied, then
	/// the AI's answer to the offers on the table said from the script's
	/// section of that answer (accepted, or rejected weakly, neutrally or
	/// strongly), or for any other answer the total rejection's lines with
	/// script_line_skip. The words then stay their longer time, from now.
	pub fn advisor_assess_deal(cx: &mut UiCx<'_>, id: WindowId) {
		cx.ui.advisor_ai.diplo_message.chars[0] = 0;
		let into = AdvisorMessageAt::Diplomacy;
		let section = match consider_trade(cx, id).answer {
			0x24 => Some(STR_ADVICE_DEAL_ACCEPT),
			0x25 => Some(STR_ADVICE_DEAL_WEAK_REJECT),
			0x26 => Some(STR_ADVICE_DEAL_NEUTRAL_REJECT),
			0x27 => Some(STR_ADVICE_DEAL_STRONG_REJECT),
			_ => None,
		};
		match section {
			Some(section) => {
				// The script's line parse position and AdvisorWindow::evaluate's
				// two results, where the original's frame has them.
				let (mut line_at, mut other_at, mut value_at) = (Vec::new(), 0, 0);
				advisor_say_script(
					cx,
					section.get(),
					into,
					&mut line_at,
					&mut other_at,
					&mut value_at,
				);
			}
			None => advisor_say_skipping(cx, STR_ADVICE_DEAL_TOTAL_REJECT, into),
		}
		let form = form_mut(cx, id);
		form.advice_stays = 1;
		form.advice_time = milliseconds();
	}

	/// The leader's art set by the AI's mood (0x0051b4f0): 50 less three
	/// times its attitude toward the player, within 20 and 80, then by what
	/// it makes of the offers on the table (20 more for those it accepts,
	/// none, 10 or 20 less by how far it is from that), within 0 and 100.
	pub fn calculate_head(cx: &mut UiCx<'_>, id: WindowId) {
		let me = cx.ui.screen_player();
		let other = form(cx, id).other;
		let mut mood = (0x32 - 3 * Leader::ai_anger_at(cx.gs, other, me, false)).clamp(0x14, 0x50);
		// The AI's answer to the trade, as a message: its acceptance, or one
		// of its four rejections.
		match consider_trade(cx, id).answer {
			0x24 => mood += 0x14,
			0x25 => {}
			0x27 => mood -= 0x14,
			_ => mood -= 0xa,
		}
		mood = mood.clamp(0, 100);
		form_mut(cx, id).leader.set_happy_percent(mood);
	}
}
