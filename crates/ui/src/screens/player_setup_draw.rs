//! The player setup screen's drawing (`crate::player_setup`), on its
//! surface and its hit map, whose spots are the screen's choices.

use civ3_base::crt::format::{Arg, sprintf};
use civ3_base::literals::source::{STR_CLOSE_PAREN, STR_COMMA_SPACE, STR_OPEN_PAREN, STR_SPACE};
use civ3_base::text::cstr;
use civ3_base::x86::bit;
use civ3_engine::drawing::FontRef;
use civ3_engine::flc::SpriteRef;
use civ3_engine::pcx::{Buffer, BufferOwner};
use civ3_engine::regions::WindowId;
use civ3_game::biq::flavor::GameFlavor;
use civ3_game::state::scenario;

use crate::art_loader::draw_sprite;
use crate::controls::ui_styles::font_get;
use crate::engine::form::{GraphicWindow, SurfaceAt};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::text::text_markup::SurfaceTextMarkup;
use crate::player_setup::PlayerSetup;
use crate::screens::player_setup::{
	civilization_count, difficulty_count, has_human_leader, label, leader_at, playable, players,
	setup, setup_mut,
};
use crate::source_literals::{PLAYER_SETUP_RULE_BITS, STR_FOUR_TEXTS};
use crate::state::UiCx;

mod source_literals {
	pub const STR_PERCENT_S: &[u8] = b"%s";
	pub const STR_QUESTION_MARK: &[u8] = b"?";
}
use source_literals::*;

/// A civilization a player may take: the random one or a playable one, and
/// in a scenario of a human leader, one of the list of those it allows,
/// where the list is made.
pub(crate) fn may_take(cx: &UiCx<'_>, id: WindowId, civ: i32) -> bool {
	if civ != civilization_count(cx) && !playable(cx, civ) {
		return false;
	}
	let free = setup(cx, id)
		.free_civs
		.as_ref()
		.and_then(|list| list.get(civ as u32 as usize).copied());
	!(has_human_leader(cx) && free == Some(0))
}

// The colours of a choice's text, chosen and under the mouse, RGB555's; a
// plain one's is black. The original asks `JGLSys::screen_mask` (slot 0xb4) for
// each, even black, which answers 0 (jgl's BufferFormat).
const CHOSEN_COLOUR: u32 = 0x8000_01d7;
const HOVERED_COLOUR: u32 = 0x8000_5960;
const PLAIN_COLOUR: u32 = 0x8000_0000;

fn style(cx: &mut UiCx<'_>, id: WindowId, colour: u32) {
	cx.ui
		.windows
		.part_mut::<GraphicWindow>(id)
		.surface
		.set_text_color(colour, !0, 2, 2);
}

fn draw(cx: &mut UiCx<'_>, id: WindowId, sprite: SpriteRef, x: i32, y: i32) {
	draw_sprite(cx, sprite, SurfaceAt::Form(id), x as u32, y as u32, None);
}

fn set_font(cx: &mut UiCx<'_>, id: WindowId, font: Option<FontRef>) {
	let es = &*cx.es;
	cx.ui
		.windows
		.part_mut::<GraphicWindow>(id)
		.surface
		.set_font(es, font, None, None, None);
}

/// A spot of the hit map, its rectangle filled with its number.
fn spot(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32, w: i32, h: i32, number: i32) {
	let map = setup(cx, id).hit_map.0;
	cx.with_surface(SurfaceAt::Engine(map), |calls, s| {
		s.fill(
			calls.es(),
			x as u32,
			y as u32,
			w as u32,
			h as u32,
			number as u32,
		);
	});
}

// The three states of the round, radio and check box buttons, 0x2c bytes a
// sprite: plain, under the mouse and chosen.
const PLAIN: usize = 0;
const UNDER_MOUSE: usize = 1;
const CHOSEN: usize = 2;

// Two columns of 16 at the original button height, plus Random.
const CIVS_PER_PAGE: i32 = 32;
pub(super) const CHANGE_PAGE: i32 = 0xfe;

/// A choice's style and button state: chosen, else under the mouse, else
/// plain.
fn style_choice(cx: &mut UiCx<'_>, id: WindowId, is_chosen: bool, hovered: bool) -> usize {
	if is_chosen {
		style(cx, id, CHOSEN_COLOUR);
		return CHOSEN;
	}
	if hovered {
		style(cx, id, HOVERED_COLOUR);
		return UNDER_MOUSE;
	}
	style(cx, id, PLAIN_COLOUR);
	PLAIN
}

/// A text of the text font centred on a line of 0x14 from `y`.
fn text_y(cx: &UiCx<'_>, id: WindowId, y: i32) -> i32 {
	let font = setup(cx, id).text_font.expect("the screen's text font");
	(0x14 - cx.es.fonts[font].baseline_height) / 2 + y
}

/// The text buffer (temp_str) made `text`, through "%s".
fn format(cx: &mut UiCx<'_>, text: Option<&[u8]>) {
	let out = sprintf(STR_PERCENT_S, &[Arg::Text(text)]);
	cx.es.temp_str.assign(&out);
}

fn append(cx: &mut UiCx<'_>, text: &[u8]) {
	cx.es.temp_str.append(cstr::view(text));
}

fn temp(cx: &UiCx<'_>) -> Vec<u8> {
	cx.es.temp_str.view().to_vec()
}

fn round_button(cx: &UiCx<'_>, state: usize) -> SpriteRef {
	cx.ui.round_button_sprites[state]
}

/// radio_button_sprites, the round buttons' last three.
fn radio_button(cx: &UiCx<'_>, state: usize) -> SpriteRef {
	cx.ui.round_button_sprites[6 + state]
}

impl PlayerSetup {
	/// The screen's paint (the vtable's slot 0x58, 0x00582220): its
	/// background, title and each part below.
	pub fn on_redraw(cx: &mut UiCx<'_>, id: WindowId) {
		let background = setup(cx, id).background.0;
		draw(cx, id, background, 0, 0);
		if let Some(text) = label(cx, 0x87c) {
			let font = setup(cx, id).title_font;
			let length = cstr::len(&text) as i32;
			Buffer::draw_text_right_with_font(
				cx,
				SurfaceAt::Form(id),
				font,
				&text,
				0x12c,
				0x20,
				length,
			);
		}
		PlayerSetup::draw_civilizations(cx, id);
		PlayerSetup::draw_opponents(cx, id);
		PlayerSetup::draw_difficulty(cx, id);
		PlayerSetup::draw_rules(cx, id);
		PlayerSetup::draw_aggression(cx, id);
	}

	/// The player's civilizations in two columns, each with its round
	/// button, random among them, and the custom leader's button and title
	/// line (0x005822b0); the leader's frame where none is chosen.
	pub fn draw_civilizations(cx: &mut UiCx<'_>, id: WindowId) {
		if let Some(text) = label(cx, 0x880) {
			let font = setup(cx, id).heading_font;
			let length = cstr::len(&text) as i32;
			Buffer::draw_text_right_with_font(
				cx,
				SurfaceAt::Form(id),
				font,
				&text,
				0x120,
				0x52,
				length,
			);
		}
		let text_font = setup(cx, id).text_font;
		set_font(cx, id, text_font);
		let count = civilization_count(cx);
		if setup(cx, id).civilization > count {
			setup_mut(cx, id).civilization = -1;
		}
		let civilization = setup(cx, id).civilization;
		let random = civilization == -1 || civilization == count;
		if let Some(phone) = &mut cx.ui.phone {
			phone.player_setup_redrawn(id, random);
		}
		if random {
			let frame = setup(cx, id).leader_frame.0;
			draw(cx, id, frame, 0x19e, 0x19);
		}
		// The civilizations a player may take; with fewer than two, the rows
		// are of the whole column and random is left out; with fewer than
		// seven, 0x28 high; else as high as two columns of them share out.
		let mut takes = 0;
		// In expanded games only count visible choices towards a page.
		let first = if count > CIVS_PER_PAGE { 1 } else { 0 };
		for k in first..count {
			if may_take(cx, id, k) {
				takes += 1;
			}
		}
		let paged = takes > CIVS_PER_PAGE;
		let page = setup(cx, id).civilization_page;
		let (row, last) = if paged {
			// Clear choices left by the longer page.
			spot(cx, id, 0x5e, 0x77, 0x111, 340, 0xff);
			spot(cx, id, 300, 80, 68, 24, CHANGE_PAGE);
			style_choice(cx, id, false, setup(cx, id).hovered == CHANGE_PAGE);
			let text = if page == 0 { b"1 / 2  >" } else { b"<  2 / 2" };
			Buffer::draw_text_right(cx, SurfaceAt::Form(id), text, 364, 84, text.len() as i32);
			(0x14, count)
		} else if count <= 0 || takes < 2 {
			(0x140, count - 1)
		} else {
			(if takes < 7 { 0x28 } else { 0x140 / (takes / 2) }, count)
		};
		// From the first civilization (the barbarians' 0 is none), the random
		// one last, in two columns of 0x88, the first's spot the whole row's
		// where it is random.
		let mut n = 0;
		let mut choice = 0;
		let mut k = 0;
		while k <= last {
			if k == 0 {
				k = 1;
			}
			let civ = k;
			k += 1;
			if !may_take(cx, id, civ) {
				continue;
			}
			if paged && civ != count {
				let on_page = choice / CIVS_PER_PAGE == page;
				choice += 1;
				if !on_page {
					continue;
				}
			}
			let y = (n >> 1) * row + 0x77;
			let second = n & 1 != 0;
			let spot_y = y - (row - 0x14) / 2;
			if civ >= count && !second {
				spot(cx, id, 0x5e, spot_y, 0x111, row, civ);
			} else {
				spot(
					cx,
					id,
					if second { 0x5e + 0x88 } else { 0x5e },
					spot_y,
					0x88,
					row,
					civ,
				);
			}
			let mut x = 0xe6;
			if second {
				x = 0x16f;
			} else if civ == count {
				let random = label(cx, 0x884);
				let width = Buffer::text_width(cx, SurfaceAt::Form(id), random.as_deref()) as i32;
				x = (width + 0x19) / 2 + 0xe6;
			}
			let (current, hovered) = {
				let s = setup(cx, id);
				(s.civilization, s.hovered)
			};
			let state = style_choice(cx, id, current == civ, hovered == civ);
			let button = round_button(cx, state);
			draw(cx, id, button, x - 0x14, y);
			let name = if civ == count {
				label(cx, 0x884)
			} else {
				Some(scenario::civilization(cx.gs, civ).name(cx.es).to_vec())
			};
			let ty = text_y(cx, id, y);
			Buffer::draw_wrapped_right(
				cx,
				SurfaceAt::Form(id),
				name.as_deref(),
				x - 0x19,
				ty,
				0x88,
			);
			n += 1;
		}
		// The custom leader's button and its title line.
		spot(cx, id, 0x1a0, 0x11b, 0xc4, 0x5a, civilization_count(cx) + 1);
		let hovered = setup(cx, id).hovered == civilization_count(cx) + 1;
		let button = setup(cx, id).custom_leader_buttons[usize::from(hovered)].0;
		draw(cx, id, button, 0x1a0, 0x11b);
		style(cx, id, PLAIN_COLOUR);
		PlayerSetup::write_leader_info(cx, id, count);
	}

	/// The leader's title, name and civilization, with its flavours, from
	/// the custom leader where it has them, else the civilization's (where
	/// it is one below `limit`), else "?" (0x005826f0).
	pub fn write_leader_info(cx: &mut UiCx<'_>, id: WindowId, limit: i32) {
		cx.es.temp_str.data_mut()[0] = 0;
		let custom = setup(cx, id).custom_leader.clone();
		let civ = setup(cx, id).civilization;
		let own = |field: &[u8]| field.first().is_some_and(|&b| b != 0);
		if civ > 0 && civ < limit {
			// The civilization's getters, which set the text's gender and
			// plurality, in the original's order: the noun's, the leader's
			// name's and title's.
			let noun = if own(custom.noun.data()) {
				custom.noun.view().to_vec()
			} else {
				scenario::civilization(cx.gs, civ).noun(cx.es).to_vec()
			};
			let name = if own(custom.leader_name.data()) {
				custom.leader_name.view().to_vec()
			} else {
				scenario::civilization(cx.gs, civ)
					.leader_name_text(cx.es)
					.to_vec()
			};
			let title = if own(custom.leader_title.data()) {
				custom.leader_title.view().to_vec()
			} else {
				scenario::civilization(cx.gs, civ)
					.leader_title_text(cx.es)
					.to_vec()
			};
			let of = label(cx, 0x398);
			let out = sprintf(
				STR_FOUR_TEXTS,
				&[
					Arg::Text(Some(&title)),
					Arg::Text(Some(&name)),
					Arg::Text(of.as_deref()),
					Arg::Text(Some(&noun)),
				],
			);
			cx.es.temp_str.assign(&out);
			// Its traits in brackets after it.
			let mut any = false;
			for k in 0..8 {
				let civilization = setup(cx, id).civilization;
				if !scenario::civilization(cx.gs, civilization).has_civ_bonus(k) {
					continue;
				}
				if any {
					append(cx, STR_COMMA_SPACE);
				} else {
					append(cx, STR_SPACE.get());
					append(cx, STR_OPEN_PAREN.get());
					any = true;
				}
				GameFlavor::append_trait_name(&mut cx.rules(), k);
			}
			if any {
				append(cx, STR_CLOSE_PAREN.get());
			}
		} else {
			let or_unknown = |field: &[u8]| {
				if own(field) {
					cstr::view(field).to_vec()
				} else {
					STR_QUESTION_MARK.to_vec()
				}
			};
			let noun = or_unknown(custom.noun.data());
			let name = or_unknown(custom.leader_name.data());
			let title = or_unknown(custom.leader_title.data());
			let of = label(cx, 0x398);
			let out = sprintf(
				STR_FOUR_TEXTS,
				&[
					Arg::Text(Some(&title)),
					Arg::Text(Some(&name)),
					Arg::Text(of.as_deref()),
					Arg::Text(Some(&noun)),
				],
			);
			cx.es.temp_str.assign(&out);
		}
		let heading = setup(cx, id).heading_font;
		set_font(cx, id, heading);
		let text = temp(cx);
		if let Some(phone) = &mut cx.ui.phone {
			phone.setup.leader = crate::labels::text(&text);
		}
		let height = Buffer::wrap(cx, SurfaceAt::Form(id), Some(&text), 0xb4, None, None) as i32;
		Buffer::draw_text_fit(
			cx,
			SurfaceAt::Form(id),
			Some(&text),
			0x1a8,
			(0x5a - height) / 2 + 0x11e,
			0xb4,
		);
	}

	/// The aggression's five choices (0x00582950).
	pub fn draw_aggression(cx: &mut UiCx<'_>, id: WindowId) {
		let first = civilization_count(cx) + difficulty_count(cx) + 0x16;
		let hovered = setup(cx, id).hovered - first;
		let heading = setup(cx, id).heading_font;
		set_font(cx, id, heading);
		if let Some(text) = label(cx, 0x4bc) {
			let length = cstr::len(&text) as i32;
			Buffer::draw_text(cx, SurfaceAt::Form(id), &text, 0x32a, 0x1db, length);
		}
		let text_font = setup(cx, id).text_font;
		set_font(cx, id, text_font);
		let mut y = 0x1fe;
		for k in 0..5 {
			spot(cx, id, 0x316, y, 0x111, 0x17, k + first);
			let aggression = setup(cx, id).aggression;
			let state = style_choice(cx, id, aggression == k, hovered == k);
			let button = round_button(cx, state);
			draw(cx, id, button, 0x316, y);
			let text = label(cx, 0x4c0 + 4 * k as u32);
			format(cx, text.as_deref());
			let text = temp(cx);
			let ty = text_y(cx, id, y);
			Buffer::draw_text(
				cx,
				SurfaceAt::Form(id),
				&text,
				0x33e,
				ty as u32,
				text.len() as i32,
			);
			y += 0x17;
		}
		style(cx, id, PLAIN_COLOUR);
	}

	/// The difficulties across the screen, with the easiest's and the
	/// hardest's labels; those the human leader's difficulty rules out left
	/// off (0x00582b70).
	pub fn draw_difficulty(cx: &mut UiCx<'_>, id: WindowId) {
		if let Some(text) = label(cx, 0x888) {
			let font = setup(cx, id).heading_font;
			let length = cstr::len(&text) as i32;
			Buffer::draw_text_right_with_font(
				cx,
				SurfaceAt::Form(id),
				font,
				&text,
				0xbc,
				0x286,
				length,
			);
		}
		let first = civilization_count(cx) + 2;
		let width = 0x35a / difficulty_count(cx);
		for k in 0..difficulty_count(cx) {
			// A human leader of a difficulty of its own (not -2, any) leaves
			// only that one.
			if has_human_leader(cx) {
				let human = cx.gs.scenario.first_human_player;
				let own = leader_at(cx, human).map_or(-2, |l| l.difficulty);
				if own != -2 && own != k {
					continue;
				}
			}
			let (difficulty, hovered) = {
				let s = setup(cx, id);
				(s.difficulty, s.hovered)
			};
			let state = style_choice(cx, id, difficulty == k, hovered == k + first);
			let x = k * width + 0x54;
			spot(cx, id, x, 0x2b2, width, 0x34, k + first);
			let centre = x + width / 2;
			let name = scenario::difficulty(cx.gs, k).name.view().to_vec();
			Buffer::draw_text_centered_at(
				cx,
				SurfaceAt::Form(id),
				&name,
				centre as u32,
				0x2b2,
				name.len() as i32,
			);
			let font = setup(cx, id).text_font.expect("the screen's text font");
			let y = cx.es.fonts[font].baseline_height + 0x2b7;
			// The easiest's and the hardest's labels below their names.
			let end_label = |cx: &mut UiCx<'_>, offset: u32| {
				let text = label(cx, offset);
				let font = font_get(cx, 0xc, 0);
				if let Some(text) = text {
					let length = cstr::len(&text) as i32;
					Buffer::draw_text_centered_at_with_font(
						cx,
						SurfaceAt::Form(id),
						font,
						&text,
						centre as u32,
						y as u32,
						length,
					);
				}
			};
			if k == 0 {
				end_label(cx, 0x88c);
			} else if k == difficulty_count(cx) - 1 {
				end_label(cx, 0x890);
			}
			let button = radio_button(cx, state);
			draw(cx, id, button, centre - 10, y + 0xf);
		}
		style(cx, id, PLAIN_COLOUR);
	}

	/// The other players' all random, chosen where each is random, unless
	/// the scenario fixes them all (0x005831c0).
	pub fn draw_opponents(cx: &mut UiCx<'_>, id: WindowId) {
		let n = players(cx);
		if n > 0 {
			// Below the last row of the pickers' columns
			// (PlayerSetup::init_opponent_combo_boxes').
			let columns = (n - 1) / 8 + 1;
			let per_column = (n - 1) / columns + 1;
			let text_font = setup(cx, id).text_font;
			set_font(cx, id, text_font);
			let dy = text_y(cx, id, 0);
			let number = difficulty_count(cx) + civilization_count(cx) + 0x15;
			let y = 0x140 / per_column * per_column + 0x77;
			let mut all_random = true;
			let mut fixed = 0;
			for k in 0..n {
				let s = setup(cx, id);
				if has_human_leader(cx) && s.fixed_players & bit(k) != 0 {
					fixed += 1;
				} else if s.civs.as_ref().expect("the run's players' civilizations")[k as usize]
					!= civilization_count(cx)
				{
					all_random = false;
				}
			}
			if fixed != n {
				if let Some(text) = label(cx, 0x894) {
					let font = setup(cx, id).heading_font;
					let length = cstr::len(&text) as i32;
					Buffer::draw_text_at(cx, SurfaceAt::Form(id), font, &text, 0x2e4, 0x52, length);
				}
				spot(cx, id, 0x295, y, 0x111, 0x14, number);
				let all = label(cx, 0x8e8);
				let width = Buffer::text_width(cx, SurfaceAt::Form(id), all.as_deref()) as i32;
				let x = 0x31d - (width + 0x19) / 2;
				let hovered = setup(cx, id).hovered == number;
				let state = style_choice(cx, id, all_random, hovered);
				let button = round_button(cx, state);
				draw(cx, id, button, x - 10, y);
				if let Some(text) = label(cx, 0x8e8) {
					let length = cstr::len(&text) as i32;
					Buffer::draw_text(
						cx,
						SurfaceAt::Form(id),
						&text,
						(x + 0x19) as u32,
						(y + dy) as u32,
						length,
					);
				}
			}
		}
		style(cx, id, PLAIN_COLOUR);
	}

	/// The rules' check boxes, those the scenario's own rules or victory
	/// conditions leave to the player, and all of them (0x00583470).
	pub fn draw_rules(cx: &mut UiCx<'_>, id: WindowId) {
		const ALL: i32 = 0x12;
		if let Some(text) = label(cx, 0x898) {
			let font = setup(cx, id).heading_font;
			let length = cstr::len(&text) as i32;
			Buffer::draw_text_at(cx, SurfaceAt::Form(id), font, &text, 0x64, 0x1db, length);
		}
		let first = civilization_count(cx) + difficulty_count(cx) + 2;
		let rule = |k: i32| PLAYER_SETUP_RULE_BITS[k as usize] as u32;
		// Two columns of nine, then all of them across both, above them.
		for k in 0..=ALL {
			let mut x = 0x4b;
			let row;
			if k == ALL {
				let text = label(cx, 0x8e4);
				let width = Buffer::text_width(cx, SurfaceAt::Form(id), text.as_deref()) as i32;
				x = 0x16b - (width + 0x19) / 2;
				row = 9;
			} else {
				if k >= 9 {
					x = 0x16b;
				}
				row = k % 9;
			}
			let mut y = row * 13 + 0x1fe;
			let enabled = rule_enabled(cx, k);
			if enabled {
				if k == ALL {
					y = 0x1d9;
					spot(cx, id, x, 0x1d9, 0x240, 0xd, first + 0x12);
				} else {
					spot(cx, id, x, y, 0x120, 0xd, k + first);
				}
			}
			let (rules, hovered) = {
				let s = setup(cx, id);
				(s.rules, s.hovered)
			};
			let checked = rules & rule(k) != 0 || (k == ALL && rules == player_setup_all_rules());
			let hovered = !checked && hovered - first == k && enabled;
			let state = style_choice(cx, id, checked, hovered);
			if enabled {
				if k == ALL {
					let button = round_button(cx, state);
					draw(cx, id, button, x, y);
				} else {
					let button = cx.ui.check_box_sprites[state];
					draw(cx, id, button, x, y + 1);
				}
			} else if k == ALL {
				continue;
			}
			cx.es.temp_str.data_mut()[0] = 0;
			if k == ALL {
				let text = label(cx, 0x8e4).unwrap_or_default();
				append(cx, &text);
			} else {
				let text = label(cx, 0x89c + 4 * k as u32);
				format(cx, text.as_deref());
			}
			let text = temp(cx);
			let ty = text_y(cx, id, y);
			Buffer::draw_text(
				cx,
				SurfaceAt::Form(id),
				&text,
				(x + 0x19) as u32,
				ty as u32,
				text.len() as i32,
			);
		}
		style(cx, id, PLAIN_COLOUR);
	}
}

/// The rules a scenario's own rules (their bits 0x6ffe0) and own
/// victory conditions (0x1001f) leave to the player; all of them
/// only with the default rules.
pub(crate) fn rule_enabled(cx: &UiCx<'_>, k: i32) -> bool {
	let rule = |i: i32| PLAYER_SETUP_RULE_BITS[i as usize] as u32;
	let setup_rules = &cx.gs.scenario.game_setup;
	if k == 0x12 {
		setup_rules.use_default_rules != 0
	} else {
		((setup_rules.default_victory_conditions != 0 && rule(k) & 0x1001f != 0)
			|| (setup_rules.use_default_rules != 0 && rule(k) & 0x6ffe0 != 0))
			&& rule(k) != 0x20000
	}
}

/// The rules that all of them sets (0x00585af0).
pub fn player_setup_all_rules() -> u32 {
	0x481df
}
