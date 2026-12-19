//! The diplomacy screen's drawing, but for its table (`diplomacy_table`)
//! and its lists (`diplomacy_form`).

use civ3_engine::pcx::Buffer;
use civ3_engine::regions::WindowId;
use civ3_game::labels;
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::Leader;
use civ3_game::state::scenario;
use civ3_jgl::palette::JglPalette;

use crate::advisors_form::AdvisorWindow;
use crate::diplomacy::diplomacy_form::{buffer_text, city_name, draw_sprite};
use crate::diplomacy::diplomacy_window::{copy_leader, radio_height};
use crate::diplomacy_form::{DiplomacyWindow, NegotiableLabel};
use crate::diplomacy_text::{
	append_number, choice_rows, draw_text, form, form_mut, line_height, pixel, set_font, set_text,
	style, style_black, style_blue, style_grey, style_red, surface_of, table_shift, temp,
	temp_append, with_person,
};
use crate::engine::form::{GraphicWindow, Window};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::text::text_markup::SurfaceTextMarkup;
use crate::main::main_gui::clear_colour;
use crate::main::main_screen::{label_at, label_or_none};
use crate::state::UiCx;
use civ3_base::literals::source as literals;

impl DiplomacyWindow {
	/// An item's name in the screen's lists (0x0050e4a0), added to `out`:
	/// the label its list gives, if any, else by its kind a resource's, a
	/// tech's, a city's or a unit's (its own, else its type's, with its
	/// nation's in brackets); none for others or for a city or a unit the
	/// lists lack. The item's availability and offers, which the original
	/// passes, go unread.
	pub fn parse_subheading_string(
		cx: &mut UiCx<'_>,
		out: &mut Vec<u8>,
		kind: i32,
		id: i32,
		label: NegotiableLabel,
	) {
		if label != NegotiableLabel::Generated {
			out.extend_from_slice(&buffer_text(cx, label));
			return;
		}
		match kind {
			DiplomacyWindow::STRATEGIC_RESOURCES | DiplomacyWindow::LUXURIES => {
				out.extend_from_slice(scenario::resource(cx.gs, id).name.view());
			}
			DiplomacyWindow::TECHNOLOGIES => {
				out.extend_from_slice(scenario::tech(cx.gs, id).name.view());
			}
			DiplomacyWindow::CITIES => {
				if cx.gs.city_list.object(id).is_some() {
					out.extend_from_slice(&city_name(cx, id));
				}
			}
			DiplomacyWindow::UNITS => {
				let Some(unit) = cx.gs.unit_list.object(id) else {
					return;
				};
				let unit_data = &cx.gs.units[unit];
				// Its own name, else its type's; then its nation's in
				// brackets.
				if unit_data.name.chars[0] != 0 {
					out.extend_from_slice(unit_data.name.view());
				} else {
					out.extend_from_slice(scenario::unit_type(cx.gs, unit_data.r#type).name.view());
				}
				let race = unit_data.race;
				out.extend_from_slice(literals::STR_SPACE.get());
				out.extend_from_slice(literals::STR_OPEN_PAREN.get());
				let name = scenario::civilization(cx.gs, race).name(cx.es);
				out.extend_from_slice(name);
				out.extend_from_slice(literals::STR_CLOSE_PAREN.get());
			}
			_ => {}
		}
	}

	/// An item of a deal as text (0x0050e6a0), added to `out`: "Alliance",
	/// "Embargo" or "Contact" and the third player's civilization, an amount
	/// of gold (with the item's name in brackets unless it is the item 1),
	/// or else the item's name in the screen's lists.
	pub fn parse_offer_data(
		cx: &mut UiCx<'_>,
		id: WindowId,
		out: &mut Vec<u8>,
		kind: i32,
		sub: i32,
		amount: i32,
	) {
		// What the item is, before its name.
		match kind {
			DiplomacyWindow::ALLIANCES => {
				out.extend_from_slice(&label_at(cx, labels::ALLIANCE));
				out.extend_from_slice(literals::STR_SPACE.get());
			}
			DiplomacyWindow::EMBARGOES => {
				out.extend_from_slice(&label_at(cx, labels::EMBARGO));
				out.extend_from_slice(literals::STR_SPACE.get());
			}
			DiplomacyWindow::CONTACTS => {
				out.extend_from_slice(&label_at(cx, labels::CONTACT));
				out.extend_from_slice(literals::STR_SPACE.get());
			}
			DiplomacyWindow::GOLD => {
				append_number(out, amount);
				out.extend_from_slice(literals::STR_SPACE.get());
				out.extend_from_slice(&label_at(cx, labels::GOLD_ITEM));
				if sub == 1 {
					return;
				}
				out.extend_from_slice(literals::STR_SPACE.get());
				out.extend_from_slice(literals::STR_OPEN_PAREN.get());
			}
			_ => {}
		}
		// Its name in the screen's list of its kind. An item past the lists
		// has none, where the original reads one past them.
		if let Some(item) = form(cx, id).item(kind, sub).copied() {
			DiplomacyWindow::parse_subheading_string(cx, out, kind, sub, item.label);
		}
		match kind {
			DiplomacyWindow::ALLIANCES | DiplomacyWindow::EMBARGOES | DiplomacyWindow::CONTACTS => {
				// The third player's civilization.
				out.extend_from_slice(literals::STR_SPACE.get());
				out.extend_from_slice(&Leader::civ_noun(&mut cx.rules(), sub));
			}
			DiplomacyWindow::GOLD => out.extend_from_slice(literals::STR_CLOSE_PAREN.get()),
			_ => {}
		}
	}

	/// The foreign advisor's box (0x005182f0): its picture, the advisor's
	/// words in their shade of grey, and "More" in red at its right.
	pub fn draw_advisor_dialog(cx: &mut UiCx<'_>, id: WindowId) {
		let surface = surface_of(id);
		let advice_box = form(cx, id).advice_box.0;
		draw_sprite(cx, advice_box, surface, 0x327, 0x63);
		set_font(cx, surface, 0);
		let form_data = form_mut(cx, id);
		if form_data.advice_fades == 0 {
			form_data.advice_shade = 0;
		}
		let shade = form_data.advice_shade as u32 & 0xff;
		style(cx, surface, pixel(shade, shade, shade));
		let word = cx.ui.advisor_ai.diplo_message.view().to_vec();
		set_text(cx, &word);
		let text = temp(cx);
		Buffer::draw_wrapped_at(cx, surface, Some(&text), 0x32f, 0x6c, 0xc1);
		set_font(cx, surface, 2);
		style_red(cx, surface);
		let more = label_at(cx, labels::MORE);
		set_text(cx, &more);
		let text = temp(cx);
		let width = Buffer::text_width(cx, surface, Some(&text)) as i32;
		draw_text(cx, surface, 0x3e1 - width, 0xb8);
	}

	/// The other party's words (0x005184f0): its civilization's formal name
	/// with its mood toward the player in brackets (and, with the debug
	/// bits' 4 outside a network game, its attitude), in its colour, or grey
	/// once a trade has ended; then what it says.
	pub fn draw_ai_dialog(cx: &mut UiCx<'_>, id: WindowId) {
		let surface = surface_of(id);
		let other = form(cx, id).other;
		set_font(cx, surface, 0);
		let form_data = form(cx, id);
		if form_data.mode == 2 && form_data.trade_state == 2 {
			style_grey(cx, surface);
		} else {
			let colour = diplomacy_window_text_color(cx, other);
			style(cx, surface, colour);
		}
		let name = Leader::civ_formal_name(&mut cx.rules(), other);
		set_text(cx, &name);
		temp_append(cx, literals::STR_SPACE.get());
		temp_append(cx, literals::STR_OPEN_PAREN.get());
		let screen = cx.ui.screen_player();
		let mood = Leader::ai_anger_at_level(cx.gs, other, screen, false);
		// A mood past the five names reads as none.
		let label = form(cx, id)
			.moods
			.get(mood as usize)
			.copied()
			.flatten()
			.map_or(NegotiableLabel::None, NegotiableLabel::Named);
		let text = buffer_text(cx, label);
		temp_append(cx, &text);
		// The attitude's number, with the debug bits' 4 outside a network
		// game.
		if !is_multiplayer(cx.gs) && cx.gs.game.debug_bits & 4 == 4 {
			temp_append(cx, literals::STR_SPACE.get());
			let screen = cx.ui.screen_player();
			let attitude = Leader::ai_anger_at(cx.gs, other, screen, false);
			let mut digits = Vec::new();
			append_number(&mut digits, attitude);
			temp_append(cx, &digits);
		}
		temp_append(cx, literals::STR_CLOSE_PAREN.get());
		if let Some(phone) = cx.ui.phone.as_mut() {
			phone.diplomacy.leader = crate::labels::text(cx.es.temp_str.view());
		}
		crate::diplomacy_text::draw_text_centered(cx, surface, 0x19d, 0x14d, 200);
		let (message, arg) = {
			let form_data = form(cx, id);
			(form_data.their_message, form_data.their_message_arg)
		};
		DiplomacyWindow::comment(cx, id, message, arg);
		let text = temp(cx);
		if let Some(phone) = cx.ui.phone.as_mut() {
			phone.diplomacy.message = crate::labels::text(&text);
		}
		Buffer::draw_wrapped_at(cx, surface, Some(&text), 0x130, 0x15e, 0x1a8);
	}

	/// The player's choices of what to say (0x005187a0), their last line on
	/// the ninth row: grey once a trade has ended; the one under the mouse,
	/// or else the last where it takes one line, blue, or red where it ends
	/// the talk or brings war; the others black.
	pub fn draw_user_dialog(cx: &mut UiCx<'_>, id: WindowId) {
		const NAME: &str = "diplomacy_form_draw_our_choices";
		let surface = surface_of(id);
		set_font(cx, surface, 0);
		let choices = form(cx, id).our_choices.items();
		let lines = choices
			.iter()
			.fold(0u32, |lines, choice| lines.wrapping_add(choice[2] as u32));
		// The choices end on the twelfth line under the other's words.
		let line = line_height(cx, surface) as u32;
		let mut y = line
			.wrapping_mul(12)
			.wrapping_sub(line.wrapping_mul(lines))
			.wrapping_add(0x15e)
			.wrapping_add(table_shift(cx, id) as u32);
		let mut row = (choice_rows(cx, id, NAME) as u32).wrapping_sub(lines) as i32;
		if let Some(phone) = cx.ui.phone.as_mut() {
			phone.diplomacy.replies.clear();
		}
		let mut marked = false;
		for choice in &choices {
			let message = choice[0];
			let form_data = form(cx, id);
			let hovered = form_data.hovered_choice;
			let under_mouse =
				hovered >= row && hovered < (choice[2] as u32).wrapping_add(row as u32) as i32;
			if form_data.mode == 2 && form_data.trade_state == 2 {
				style_grey(cx, surface);
			} else if under_mouse
				|| (!marked && row == (choice_rows(cx, id, NAME) as u32).wrapping_sub(1) as i32)
			{
				marked = true;
				// War, and what ends the talk while the two meet or as war is
				// declared, in red.
				let form_data = form(cx, id);
				let ends = message == 0x4c
					|| (form_data.meeting != 0
						&& (message == 0x3e
							|| message == 0x4d
							|| message == 0x40
							|| (message == 0x36 && form_data.mode != 2)))
					|| (form_data.outcome == 5 && message == 0x4d);
				if ends {
					style_red(cx, surface);
				} else {
					style_blue(cx, surface);
				}
			} else {
				style_black(cx, surface);
			}
			DiplomacyWindow::comment(cx, id, message, choice[1]);
			let text = temp(cx);
			if let Some(phone) = cx.ui.phone.as_mut() {
				phone
					.diplomacy
					.replies
					.push((y as i32, message, crate::labels::text(&text)));
			}
			y = Buffer::draw_wrapped_at(cx, surface, Some(&text), 0x130, y as i32, 0x1a8);
			row = (row as u32).wrapping_add(choice[2] as u32) as i32;
		}
	}

	/// A network game's expressions (0x0051c3e0): the three radio buttons,
	/// the one under the mouse and the one chosen marked, and with `labels`
	/// their names and the title.
	pub fn draw_civ_head_controls(cx: &mut UiCx<'_>, id: WindowId, labels: bool) {
		let surface = surface_of(id);
		let radio = cx.ui.round_button_sprites[6];
		let (width, height) = (cx.es.sprites[radio].width, cx.es.sprites[radio].height);
		let text_x = (width as u32).wrapping_add(5).wrapping_add(0x31c);
		let step = (height as u32).wrapping_add(2);
		style_black(cx, surface);
		let mut y = 0xd8u32.wrapping_sub(step).wrapping_mul(3);
		const NAMES: [u32; 3] = [labels::HAPPY, labels::NEUTRAL, labels::ANGRY];
		for (k, &label) in NAMES.iter().enumerate() {
			// The button: under the mouse, chosen, or neither.
			let form_data = form(cx, id);
			let state = if form_data.hovered_expression == k as i32 {
				1
			} else if form_data.expression == k as i32 {
				2
			} else {
				0
			};
			let sprite = cx.ui.round_button_sprites[6 + state];
			draw_sprite(cx, sprite, surface, 0x31c, y as i32);
			if labels && let Some(text) = label_or_none(cx, label) {
				Buffer::draw_text(
					cx,
					surface,
					&text,
					text_x,
					y.wrapping_add(3),
					text.len() as i32,
				);
			}
			y = y.wrapping_add(step);
		}
		if !labels {
			return;
		}
		// The radio's height is read again, which the drawing does not
		// change.
		let title_y = 0xa1u32.wrapping_sub(radio_height(cx) as u32) << 2;
		if let Some(text) = label_or_none(cx, labels::SHOW_EXPRESSION) {
			Buffer::draw_text(cx, surface, &text, 0x31c, title_y, text.len() as i32);
		}
	}

	/// The screen drawn (0x00507470, its vtable's slot 0x58, C3X's
	/// DiploForm_m22_Draw): cleared, then with a person its picture, the
	/// table, our list and, outside a hotseat game, the expressions; with an
	/// AI the picture of its mode (the table too for a proposal, the table
	/// and both lists for a trade), the foreign advisor's head by era and
	/// advice, the advisor's words, the other's words and the player's
	/// choices. The leader's art is copied in where the window is shown.
	pub fn on_redraw(cx: &mut UiCx<'_>, id: WindowId) {
		let surface = surface_of(id);
		// Cleared to the colour its jgl surface gives (slot 0xc0), or 0xff
		// without one.
		let colour = clear_colour(cx, surface);
		GraphicWindow::fill(cx, id, colour);
		let copy = |cx: &mut UiCx<'_>| {
			if Window::shown(cx, id) != 0 {
				copy_leader(cx, id);
			}
		};
		if with_person(cx, id) {
			let art = form(cx, id).person_art.0;
			draw_sprite(cx, art, surface, 0, 0);
			DiplomacyWindow::draw_table(cx, id);
			DiplomacyWindow::draw_trade_boxes(cx, id, true);
			if cx.gs.game.is_offline_mp == 0 {
				DiplomacyWindow::draw_civ_head_controls(cx, id, true);
			}
			copy(cx);
			form_mut(cx, id).drawn = 1;
			return;
		}
		match form(cx, id).mode {
			3 => {
				let art = form(cx, id).proposal_art.0;
				draw_sprite(cx, art, surface, 0, 0);
				DiplomacyWindow::draw_table(cx, id);
			}
			2 => {
				let art = form(cx, id).trade_art.0;
				draw_sprite(cx, art, surface, 0, 0);
				DiplomacyWindow::draw_table(cx, id);
				DiplomacyWindow::draw_trade_boxes(cx, id, false);
				DiplomacyWindow::draw_trade_boxes(cx, id, true);
			}
			_ => {
				let art = form(cx, id).talk_art.0;
				draw_sprite(cx, art, surface, 0, 0);
			}
		}
		copy(cx);
		// The foreign advisor's head, by the player's era and the advice's
		// mood.
		let advisors = cx.ui.windows.part::<AdvisorWindow>(cx.ui.advisors.id);
		let era = cx.gs.players[cx.ui.screen_player() as usize].era as u32;
		let head = era.wrapping_mul(4).wrapping_add(advisors.mood as u32);
		let picture = advisors.advisor_pictures[(3 * 16 + head) as usize].0;
		draw_sprite(cx, picture, surface, 0x352, 0);
		DiplomacyWindow::draw_advisor_dialog(cx, id);
		DiplomacyWindow::draw_ai_dialog(cx, id);
		DiplomacyWindow::draw_user_dialog(cx, id);
		form_mut(cx, id).drawn = 1;
	}
}

/// The entry 0x44 of `player`'s colours at half its brightness, as a
/// pixel of the screen's format (0x0055a460). The scenario's art loads
/// every colour's scheme with its palette before a game is shown, so a
/// colour without one, which the original reads at address 0, never comes;
/// it would read as black.
pub fn diplomacy_window_text_color(cx: &mut UiCx<'_>, player: i32) -> u32 {
	let colour = cx.gs.players[player as usize].colour;
	let scheme = cx.es.unit_art.palettes[colour as u32 as usize];
	let palette = scheme.and_then(|scheme| cx.es.palettes[scheme].jgl_palette);
	let [r, g, b] = match palette {
		Some(palette) => JglPalette::entry_colour(&cx.es.jgl_state, palette, 0x44),
		None => [0; 3],
	};
	pixel(u32::from(r) >> 1, u32::from(g) >> 1, u32::from(b) >> 1)
}
