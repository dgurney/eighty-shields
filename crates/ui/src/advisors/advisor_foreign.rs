//! The foreign advisor's screen (`crate::advisor_foreign`): the relations
//! and the trade between the players it compares, drawn as lines between
//! their leaders, their deals, its words on them, its input, and its
//! constructor, destructors and record.

use civ3_base::text::cstr;
use civ3_core::timer;
use civ3_engine::flc::SpriteRef;
use civ3_engine::graphics::snippets::text_param_string;
use civ3_engine::pcx::{Buffer, BufferOwner};
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::text::text_helpers::text_spread;
use civ3_game::engine::dataio::{BlockOwner, DataIOBase};
use civ3_game::game::Game;
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::{Leader, OfferNodeRef};
use civ3_game::state::game::player_in_game;
use civ3_game::state::scenario;

use crate::advisor_base::AdvisorChild;
use crate::advisor_foreign::{FOREIGN_BLOCK, ForeignAdvisor};
use crate::advisors::AdvisorAi;
use crate::advisors::advisor_base::{advisors, screen_player, set_class, sound};
use crate::advisors::advisor_culture::culture_compare_text;
use crate::advisors_form::AdvisorWindow;
use crate::check_box::{CheckBox, CheckBoxState};
use crate::city::city_form_methods::player_palette;
use crate::civilopedia::Civilopedia;
use crate::context_menu::PullDown;
use crate::controls::FlatButton;
use crate::controls::button_input::draw_sprite;
use crate::controls::scroll_bar::scroll_bar_defaults_large;
use crate::controls::ui_styles::font_get;
use crate::controls::window::{window_redraw, window_show};
use crate::diplomacy_form::DiplomacyWindow;
use crate::dispatch;
use crate::engine::form::{GraphicWindow, SurfaceAt, Window};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::text::text_markup::SurfaceTextMarkup;
use crate::engine::window::window_helpers::{reset_clip, surface_height, surface_width};
use crate::engine::window::window_tooltip::tooltip_hide;
use crate::popup::popup::popup_form;
use crate::popup::{BasePopup, GamePopup};
use crate::scroll_bar::ScrollBar;
use crate::state::UiCx;

mod source_literals {
	pub const STR_FA_BEST_UNIT: &[u8] = b"FA_BEST_UNIT";
	pub const STR_FA_CULTURAL: &[u8] = b"FA_CULTURAL";
	pub const STR_FA_EXPORT_GOOD: &[u8] = b"FA_EXPORT_GOOD";
	pub const STR_FA_HAPPINESS_1: &[u8] = b"FA_HAPPINESS_1";
	pub const STR_FA_HAPPINESS_2: &[u8] = b"FA_HAPPINESS_2";
	pub const STR_FA_IMPORT_GOOD: &[u8] = b"FA_IMPORT_GOOD";
	pub const STR_FA_NO_CAN_TRADE: &[u8] = b"FA_NO_CAN_TRADE";
	pub const STR_FA_NO_KNOWLEDGE: &[u8] = b"FA_NO_KNOWLEDGE";
	pub const STR_FA_NO_SURPLUS: &[u8] = b"FA_NO_SURPLUS";
	pub const STR_FA_WE_NO_SURPLUS: &[u8] = b"FA_WE_NO_SURPLUS";
	pub const STR_FAXX: &[u8] = b"FAXX";
	pub const STR_MORE_CIVS: &[u8] = b"MORE_CIVS_FA_1";
	pub const STR_NO_DIPLOMACY: &[u8] = b"NODIPLOMACY";
	pub const STR_GCON_AGREEMENTS: &[u8] = b"GCON_Agreements";
	pub const STR_GCON_TRADE: &[u8] = b"GCON_Trade";
}

use civ3_base::literals::source::{STR_CLOSE_PAREN, STR_OPEN_PAREN, STR_SPACE};
use source_literals::*;

/// The panel strings' order in the screen's 46 loaded labels.
mod label {
	pub const TRIANGLE: usize = 8;
	pub const ALLIANCE: usize = 12;
	pub const TAB_RELATIONS: usize = 14;
	pub const TAB_TRADE: usize = 15;
	pub const TAB_DEALS: usize = 16;
	pub const TITLE: usize = 17;
	pub const TRADING: usize = 18;
	pub const ROUTE: usize = 19;
	pub const EMBARGO: usize = 20;
	pub const TRIANGLE_RIGHT: usize = 21;
	pub const WAR: usize = 22;
	pub const PEACE: usize = 23;
	pub const PACT: usize = 24;
	pub const PASSAGE: usize = 25;
	pub const OF: usize = 33;
	pub const ALL: usize = 34;
	pub const NONE: usize = 35;
	pub const DEALS_CHOOSE: usize = 41;
	pub const DEALS_NONE: usize = 42;
	pub const MPP: usize = 43;
}

/// The check boxes, by their places among the nine.
mod relation_box {
	pub const WAR: usize = 0;
	pub const PEACE: usize = 1;
	pub const PACT: usize = 2;
	pub const PASSAGE: usize = 3;
	pub const ALLIANCE: usize = 4;
	pub const MPP: usize = 5;
	pub const TRADING: usize = 6;
	pub const ROUTE: usize = 7;
	pub const EMBARGO: usize = 8;
}

fn screen<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a ForeignAdvisor {
	cx.ui.windows.part::<ForeignAdvisor>(id)
}

fn screen_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut ForeignAdvisor {
	cx.ui.windows.part_mut::<ForeignAdvisor>(id)
}

fn player<'a>(cx: &'a UiCx<'_>, player: i32) -> &'a Leader {
	&cx.gs.players[player as u32 as usize]
}

fn treaties(cx: &UiCx<'_>, a: i32, b: i32) -> u32 {
	player(cx, a).treaties[b as usize]
}

/// Whether `a` has met `b`. A `b` outside the players (an empty place's -1)
/// is none met, where the original reads before the player's contacts.
fn met(cx: &UiCx<'_>, a: i32, b: i32) -> bool {
	if !(0..32).contains(&b) {
		return false;
	}
	player(cx, a).contact[b as usize] & 1 != 0
}

/// The first of `a`'s deals with `b`. A player outside the players (an
/// empty place's -1) has none, where the original reads past the players'
/// lists.
fn deals(cx: &UiCx<'_>, a: i32, b: i32) -> Option<OfferNodeRef> {
	if !(0..32).contains(&a) || !(0..32).contains(&b) {
		return None;
	}
	player(cx, a).active_deals[b as usize].head
}

fn in_game(cx: &UiCx<'_>, player_slot: i32) -> bool {
	player_in_game(cx.gs, player(cx, player_slot).id)
}

/// A label of the screen's.
fn label_text(cx: &UiCx<'_>, id: WindowId, k: usize) -> Vec<u8> {
	screen(cx, id).labels[k].view().to_vec()
}

/// A label of the game's by its offset, empty where there is none.
fn game_label(cx: &UiCx<'_>, offset: u32) -> Vec<u8> {
	civ3_game::state::labels::get(cx.gs, cx.es, offset)
		.unwrap_or_default()
		.to_vec()
}

/// The temporary text made `text`.
fn set_temp(cx: &mut UiCx<'_>, text: &[u8]) {
	cx.es.temp_str.data_mut()[0] = 0;
	cx.es.temp_str.append(cstr::view(text));
}

fn temp(cx: &UiCx<'_>) -> Vec<u8> {
	cx.es.temp_str.view().to_vec()
}

/// A solid colour of the screen's surface's first style, without a shadow.
/// The colours are RGB555's: the original asks `JGLSys::screen_mask` (slot 0xb4)
/// for each, even for those of both formats, which answers 0.
fn style(cx: &mut UiCx<'_>, id: WindowId, colour: u32) {
	cx.ui
		.windows
		.part_mut::<GraphicWindow>(id)
		.surface
		.set_text_color(colour, !0u32, 2, 2);
}

fn set_font(cx: &mut UiCx<'_>, id: WindowId, font: Option<civ3_engine::drawing::FontRef>) {
	cx.ui
		.windows
		.part_mut::<GraphicWindow>(id)
		.surface
		.set_font(cx.es, font, None, None, None);
}

/// Where a compared player's leader is, by its place.
fn leader_x(k: i32) -> i32 {
	match k {
		3 => 0x6b,
		1 | 5 => 0xb9,
		0 | 7 => 0x16b,
		2 | 6 => 0x210,
		_ => 0x263,
	}
}

fn leader_y(k: i32) -> i32 {
	match k {
		0 => 0x63,
		1 | 2 => 0xad,
		3 | 4 => 0x15e,
		5 | 6 => 0x20e,
		_ => 0x255,
	}
}

/// The place of a player in the list, the screen's player first, or -1.
fn place_of(cx: &UiCx<'_>, id: WindowId, player: i32) -> i32 {
	if player == screen_player(cx) {
		return 0;
	}
	let compared = &screen(cx, id).record.compared;
	(0..8)
		.find(|&k| compared[k as usize] == player)
		.unwrap_or(-1)
}

fn in_box(rect: &UiRect, x: i32, y: i32) -> bool {
	x >= rect.left && x <= rect.right && y <= rect.bottom && y >= rect.top
}

fn set_city_cursor(cx: &mut UiCx<'_>, id: WindowId) {
	if screen(cx, id).cursor_set != 0 {
		return;
	}
	let (cursor, x, y) = (
		cx.ui.cursor_sprites[13],
		cx.ui.cursor_hot_x[13],
		cx.ui.cursor_hot_y[13],
	);
	Window::set_cursor_image(cx, id, Some(cursor), x, y);
	screen_mut(cx, id).cursor_set = 1;
}

/// Whether the screen may tell of the two: the debug bits' 4 outside a
/// network game, one of them the player, or both met with an embassy or spy
/// with one.
fn debug_shows(cx: &mut UiCx<'_>) -> bool {
	if is_multiplayer(cx.gs) {
		return false;
	}
	if is_multiplayer(cx.gs) {
		cx.gs.game.debug_bits &= !0x0c;
	}
	cx.gs.game.debug_bits & 4 == 4
}

/// A sprite of the screen's surface's, where it has one.
fn draw(cx: &mut UiCx<'_>, id: WindowId, sprite: Option<SpriteRef>, x: i32, y: i32) {
	if let Some(sprite) = sprite {
		draw_sprite(cx, sprite, SurfaceAt::Form(id), x, y);
	}
}

/// A sprite of the heap deleted (its slot 0 with 1), and its slot cleared.
fn delete_sprite(cx: &mut UiCx<'_>, sprite: Option<SpriteRef>) {
	if let Some(sprite) = sprite
		&& let Some(mut s) = cx.es.sprites.remove(sprite)
	{
		s.destruct(cx.es);
	}
}

impl ForeignAdvisor {
	pub fn knows_pair(cx: &mut UiCx<'_>, a: i32, b: i32) -> bool {
		if debug_shows(cx) {
			return true;
		}
		let m = screen_player(cx);
		if a == m || b == m {
			return true;
		}
		if !met(cx, m, a) || !met(cx, m, b) {
			return false;
		}
		let mine = &mut cx.gs.players[m as usize];
		mine.has_diplomatic_connection_with(a) || mine.has_diplomatic_connection_with(b)
	}

	pub fn knows_triple(cx: &mut UiCx<'_>, a: i32, b: i32, d: i32) -> bool {
		if debug_shows(cx) {
			return true;
		}
		let m = screen_player(cx);
		if a == m || b == m || d == m {
			return true;
		}
		if !met(cx, m, a) || !met(cx, m, b) || !met(cx, m, d) {
			return false;
		}
		let mine = &mut cx.gs.players[m as usize];
		mine.has_diplomatic_connection_with(a)
			|| mine.has_diplomatic_connection_with(b)
			|| mine.has_diplomatic_connection_with(d)
	}

	/// The lines that a triangle of three places crosses counted, so that
	/// later lines between those places move aside.
	pub fn count_crossing(cx: &mut UiCx<'_>, id: WindowId, a: i32, b: i32, d: i32) {
		let counts = &mut screen_mut(cx, id).line_counts;
		count_crossing_in(counts, a, b, d);
	}

	pub fn draw_line(cx: &mut UiCx<'_>, id: WindowId, a: i32, b: i32, color: u32) {
		let screen_data = screen(cx, id);
		let (mut x1, mut y1) = (
			screen_data.leader_xs[a as usize],
			screen_data.leader_ys[a as usize],
		);
		let (mut x2, mut y2) = (
			screen_data.leader_xs[b as usize],
			screen_data.leader_ys[b as usize],
		);
		if x1 >= x2 {
			std::mem::swap(&mut x1, &mut x2);
			std::mem::swap(&mut y1, &mut y2);
		}
		// Lines already between the two move this one aside, across the slope.
		let shift = screen_data.line_counts[(b + a * 8) as usize] * 0xc;
		if shift != 0 {
			if x1 == x2 {
				x1 += shift;
				x2 = x1;
			} else if y1 == y2 {
				y1 = y2 + shift;
				y2 = y1;
			} else if y2 > y1 {
				y1 -= shift;
				y2 -= shift;
			} else {
				y1 += shift;
				y2 += shift;
			}
		}
		let gl = &mut cx.es.opengl_renderer;
		gl.set_line_width(3);
		gl.set_line_color(color);
		gl.draw_line(x1, y1, x2, y2);
		for at in [b + a * 8, a + b * 8] {
			let count = &mut screen_mut(cx, id).line_counts[at as usize];
			*count += 1;
		}
	}

	pub fn draw_triangle(cx: &mut UiCx<'_>, id: WindowId, a: i32, b: i32, d: i32, color: u32) {
		let screen_data = screen(cx, id);
		let xs = screen_data.leader_xs;
		let ys = screen_data.leader_ys;
		let boxes = screen_data.leader_boxes;
		let (mut x1, mut y1, mut x2, mut y2) = (
			xs[a as usize],
			ys[a as usize],
			xs[b as usize],
			ys[b as usize],
		);
		if x1 >= x2 {
			std::mem::swap(&mut x1, &mut x2);
			std::mem::swap(&mut y1, &mut y2);
		}
		let (x3, y3) = (xs[d as usize], ys[d as usize]);
		let cx_ = (x3 + x2 + x1) / 3;
		let cy = (y2 + y3 + y1) / 3;
		let covered = || {
			[a, b, d]
				.iter()
				.any(|&k| in_box(&boxes[k as usize], cx_, cy))
		};
		// A meeting point under a leader moves halfway to the screen's middle.
		let to_x = if covered() {
			cx_ + (0x16b - cx_) / 2
		} else {
			cx_
		};
		let to_y = if covered() { cy + (0x15e - cy) / 2 } else { cy };
		ForeignAdvisor::count_crossing(cx, id, a, b, d);
		let gl = &mut cx.es.opengl_renderer;
		gl.set_line_width(3);
		gl.set_line_color(color);
		gl.set_line_dashed();
		gl.draw_line(x1, y1, to_x, to_y);
		gl.draw_line(x2, y2, to_x, to_y);
		gl.set_line_continuous();
		gl.draw_line(x3, y3, to_x, to_y);
	}

	pub fn draw_relations(cx: &mut UiCx<'_>, id: WindowId) {
		clear_lines(cx, id);
		draw_triples(cx, id, false);
		each_listed_pair(cx, id, |cx, a, b, ia, ib| {
			let flag =
				|cx: &UiCx<'_>, k: i32| screen(cx, id).record.compared_flags[k as usize] != 0;
			let boxes = |cx: &UiCx<'_>, k: usize| screen(cx, id).record.mode_0_boxes[k] != 0;
			let either = flag(cx, ia) || flag(cx, ib);
			let war = player(cx, a).at_war[b as usize] != 0;
			if war && either && boxes(cx, 0) && ForeignAdvisor::knows_pair(cx, a, b) {
				ForeignAdvisor::draw_line(cx, id, ia, ib, 0x80007c00);
			}
			if !war
				&& met(cx, a, b)
				&& either
				&& boxes(cx, 1)
				&& ForeignAdvisor::knows_pair(cx, a, b)
			{
				ForeignAdvisor::draw_line(cx, id, ia, ib, 0x8000001f);
			}
			if treaties(cx, a, b) & 5 != 0
				&& met(cx, a, b)
				&& either
				&& boxes(cx, 2)
				&& ForeignAdvisor::knows_pair(cx, a, b)
			{
				ForeignAdvisor::draw_line(cx, id, ia, ib, 0x80000210);
			}
			if treaties(cx, a, b) & 2 != 0
				&& met(cx, a, b)
				&& either
				&& boxes(cx, 3)
				&& ForeignAdvisor::knows_pair(cx, a, b)
			{
				ForeignAdvisor::draw_line(cx, id, ia, ib, 0x80000200);
			}
			if boxes(cx, 5) && treaties(cx, a, b) & 4 != 0 && met(cx, a, b) && either {
				ForeignAdvisor::draw_line(cx, id, ia, ib, 0x80004210);
			}
		});
	}

	pub fn draw_trade(cx: &mut UiCx<'_>, id: WindowId) {
		clear_lines(cx, id);
		draw_triples(cx, id, true);
		each_listed_pair(cx, id, |cx, a, b, ia, ib| {
			let flag =
				|cx: &UiCx<'_>, k: i32| screen(cx, id).record.compared_flags[k as usize] != 0;
			let boxes = |cx: &UiCx<'_>, k: usize| screen(cx, id).record.mode_1_boxes[k] != 0;
			let trades = |cx: &mut UiCx<'_>| Leader::trades_resource_with(cx.gs, a, b);
			if trades(cx)
				&& (flag(cx, ia) || flag(cx, ib))
				&& boxes(cx, 0)
				&& ForeignAdvisor::knows_pair(cx, a, b)
			{
				ForeignAdvisor::draw_line(cx, id, ia, ib, 0x8000001f);
			}
			if met(cx, a, b)
				&& Leader::can_trade_with(cx.gs, a, b, true)
				&& !trades(cx)
				&& (flag(cx, ia) || flag(cx, ib))
				&& boxes(cx, 1)
				&& ForeignAdvisor::knows_pair(cx, a, b)
			{
				ForeignAdvisor::draw_line(cx, id, ia, ib, 0x80004200);
			}
		});
	}

	pub fn draw_leaders(cx: &mut UiCx<'_>, id: WindowId) {
		// The palette's buffer, where the original's frame has it; the calls
		// go below it. Its entries leave bytes unset, which the art's palette
		// folds into a checksum; with the buffer poisoned, the golden
		// master's hashes and saves stay the same, so nothing reads that as
		// a decision.
		let mut buffer = [0u8; 0x300];
		let slot = |cx: &UiCx<'_>, k: i32| screen(cx, id).record.compared[k as usize];
		let hot = screen(cx, id).hover_leader;
		if hot != -1 && screen(cx, id).record.compared_flags[hot as usize] == 0 {
			let sprite = screen(cx, id).highlight_hover;
			draw(cx, id, sprite, leader_x(hot) - 5, leader_y(hot) - 5);
		}
		// The highlight of the leaders shown, in each player's colours.
		const MARKS: [(i32, i32); 8] = [
			(0x166, 0x5e),
			(0xb4, 0xa8),
			(0x20b, 0xa8),
			(0x66, 0x159),
			(0x25e, 0x159),
			(0xb4, 0x209),
			(0x20b, 0x209),
			(0x166, 0x250),
		];
		for k in 0..8 {
			if screen(cx, id).record.compared_flags[k as usize] == 0 || slot(cx, k) == -1 {
				continue;
			}
			let color = player(cx, slot(cx, k)).colour;
			if let Some(palette) = player_palette(cx, color)
				&& let Some(jgl) = cx.es.palettes[palette].jgl_palette
			{
				cx.es.jgl_state.palettes[jgl].get_entries(&mut buffer, 0, 0x40);
			}
			let highlight = screen(cx, id).highlight;
			if let Some(target) = highlight
				.and_then(|h| cx.es.sprites[h].jgl_sprite)
				.and_then(|s| cx.es.jgl_state.sprites[s].palette())
			{
				cx.es.jgl_state.palettes[target].set_entries(&buffer, 0, 0x40);
			}
			draw(cx, id, highlight, MARKS[k as usize].0, MARKS[k as usize].1);
		}
		// The leaders' pictures, by era and mood; an embassy's mark on
		// those known.
		let picture = |cx: &UiCx<'_>, player_slot: i32, face: u32| {
			let who = player(cx, player_slot);
			let index = (who.era as u32).wrapping_add((who.race as u32).wrapping_mul(4));
			cx.ui
				.leader_pictures
				.get(index.wrapping_mul(3).wrapping_add(face) as usize)
				.copied()
		};
		let mut face = 0u32;
		for k in 0..8 {
			let p = slot(cx, k);
			if p == -1 || !in_game(cx, p) {
				continue;
			}
			let m = screen_player(cx);
			if p == m {
				let sprite = picture(cx, m, 0);
				draw(cx, id, sprite, 0x16b, 0x63);
				continue;
			}
			if !met(cx, m, p) {
				let sprite = cx.ui.leader_pictures[0];
				draw(cx, id, Some(sprite), leader_x(k), leader_y(k));
				continue;
			}
			match Leader::ai_anger_at_level(cx.gs, p, m, false) {
				0 | 1 => face = 0,
				2 => face = 1,
				3 | 4 => face = 2,
				_ => {}
			}
			let sprite = picture(cx, p, face);
			draw(cx, id, sprite, leader_x(k), leader_y(k));
			let sp = screen_player(cx);
			let known = slot(cx, k);
			if cx.gs.players[sp as usize].has_diplomatic_connection_with(known) {
				let embassy = cx.ui.espionage_icons[2];
				draw(cx, id, Some(embassy), leader_x(k) - 10, leader_y(k) - 10);
			}
		}
	}

	pub fn draw_relations_panel(cx: &mut UiCx<'_>, id: WindowId) {
		let tab = cx.ui.foreign_tab_sprite;
		tab_sprite(cx, id, tab);
		let font = font_get(cx, 0xc, 0);
		this_tab(cx, id, font, label::TAB_RELATIONS, 0x2e7);
		tab_title(cx, id, font, label::TAB_TRADE, 0x32f, 0);
		tab_title(cx, id, font, label::TAB_DEALS, 0x37b, 2);
		set_font(cx, id, font);
		cx.es.opengl_renderer.set_line_width(3);
		let font = font_get(cx, 0xe, 0);
		let mut legend = Legend { id, font };

		let text = label_text(cx, id, label::WAR);
		legend.show(cx, &text, 0x14e, 0x80007c00, false);
		refresh_box(cx, id, relation_box::WAR);
		let text = label_text(cx, id, label::PEACE);
		legend.show(cx, &text, 0x16f, 0x8000001f, false);
		refresh_box(cx, id, relation_box::PEACE);

		let mut any = false;
		for a in 0..32 {
			if !in_game(cx, a) {
				continue;
			}
			for b in 0..32 {
				if a == b || !in_game(cx, b) {
					continue;
				}
				if Leader::can_sign_mutual_protection_pact(cx.gs, a, b, false)
					|| treaties(cx, a, b) & 5 != 0
				{
					any = true;
				}
			}
		}
		if any {
			let text = label_text(cx, id, label::PACT);
			legend.show(cx, &text, 400, 0x80000210, false);
			show_box(cx, id, relation_box::PACT);
		} else {
			close_box(cx, id, relation_box::PACT);
		}
		any = false;
		for a in 0..32 {
			if !in_game(cx, a) {
				continue;
			}
			for b in 0..32 {
				if a == b || !in_game(cx, b) {
					continue;
				}
				if Leader::can_sign_right_of_passage_treaty(cx.gs, a, b)
					|| treaties(cx, a, b) & 2 != 0
				{
					any = true;
				}
			}
		}
		if any {
			let text = label_text(cx, id, label::PASSAGE);
			legend.show(cx, &text, 0x1b1, 0x80000200, false);
			show_box(cx, id, relation_box::PASSAGE);
		} else {
			close_box(cx, id, relation_box::PASSAGE);
		}
		any = false;
		for a in 0..32 {
			if !in_game(cx, a) {
				continue;
			}
			for b in 0..32 {
				if a == b || !in_game(cx, b) {
					continue;
				}
				for d in 0..32 {
					if d == a || d == b || !in_game(cx, d) {
						continue;
					}
					if Leader::can_sign_military_alliance(cx.gs, a, b, d, false)
						|| player(cx, a).alliances[d as usize] & civ3_base::x86::bit(b) != 0
					{
						any = true;
					}
				}
			}
		}
		if any {
			let text = label_text(cx, id, label::ALLIANCE);
			legend.show(cx, &text, 0x1d2, 0x80007984, true);
			legend.words(cx, 0x1dc);
			show_box(cx, id, relation_box::ALLIANCE);
		} else {
			close_box(cx, id, relation_box::ALLIANCE);
		}
		let text = label_text(cx, id, label::MPP);
		legend.show(cx, &text, 499, 0x80004210, false);
		show_box(cx, id, relation_box::MPP);
	}

	pub fn draw_trade_panel(cx: &mut UiCx<'_>, id: WindowId) {
		let tab = cx.ui.foreign_trade_tab_sprite;
		tab_sprite(cx, id, tab);
		let font = font_get(cx, 0xc, 0);
		this_tab(cx, id, font, label::TAB_TRADE, 0x32f);
		let font = font_get(cx, 0xc, 0);
		tab_title(cx, id, font, label::TAB_RELATIONS, 0x2e7, 1);
		tab_title(cx, id, font, label::TAB_DEALS, 0x37b, 2);
		let font = font_get(cx, 0xe, 0);
		set_font(cx, id, font);
		cx.es.opengl_renderer.set_line_width(3);
		let font = font_get(cx, 0xe, 0);
		let mut legend = Legend { id, font };
		let text = label_text(cx, id, label::TRADING);
		legend.show(cx, &text, 0x14e, 0x8000001f, false);
		refresh_box(cx, id, relation_box::TRADING);
		let text = label_text(cx, id, label::ROUTE);
		legend.show(cx, &text, 0x16f, 0x80004200, false);
		refresh_box(cx, id, relation_box::ROUTE);
		let mut any = false;
		for a in 0..32 {
			if !in_game(cx, a) {
				continue;
			}
			for b in 0..32 {
				if a == b || !in_game(cx, b) {
					continue;
				}
				for d in 0..32 {
					if d == a || d == b || !in_game(cx, d) {
						continue;
					}
					if Leader::can_sign_trade_embargo(cx.gs, a, b, d, false)
						|| player(cx, a).embargoes[d as usize] & civ3_base::x86::bit(b) != 0
					{
						any = true;
					}
				}
			}
		}
		if !any {
			close_box(cx, id, relation_box::EMBARGO);
			return;
		}
		let text = label_text(cx, id, label::EMBARGO);
		legend.show(cx, &text, 400, 0x80007984, true);
		legend.words(cx, 0x19a);
		show_box(cx, id, relation_box::EMBARGO);
	}

	pub fn draw_deals_panel(cx: &mut UiCx<'_>, id: WindowId) {
		if let Some(phone) = cx.ui.phone.as_mut() {
			phone.advisors.foreign.deals.clear();
		}
		let surface = SurfaceAt::Form(id);
		let tab = cx.ui.foreign_deals_sprite;
		tab_sprite(cx, id, tab);
		let font = font_get(cx, 0xc, 0);
		this_tab(cx, id, font, label::TAB_DEALS, 0x37a);
		let font = font_get(cx, 0xc, 0);
		tab_title(cx, id, font, label::TAB_TRADE, 0x32f, 0);
		tab_title(cx, id, font, label::TAB_RELATIONS, 0x2e7, 1);
		set_font(cx, id, font);

		let wrapped = |cx: &mut UiCx<'_>, text: usize, y: i32| {
			let width = cx.es.sprites[cx.ui.foreign_deals_sprite].width - 0x14;
			let label = label_text(cx, id, text);
			set_temp(cx, &label);
			let text = temp(cx);
			Buffer::draw_wrapped_at(cx, surface, Some(&text), 0x2e9, y, width);
		};
		let chosen = screen(cx, id).deals_of;
		if chosen == -1 {
			wrapped(cx, label::DEALS_CHOOSE, 0x145);
			return;
		}
		let other = screen(cx, id).record.compared[chosen as usize];
		let local_player = screen_player(cx);
		if !(((other != local_player && deals(cx, local_player, other).is_some())
			|| deals(cx, other, local_player).is_some())
			&& in_game(cx, other)
			&& in_game(cx, local_player))
		{
			wrapped(cx, label::DEALS_NONE, 0x149);
			return;
		}
		let top = 0x155 - screen(cx, id).deals_scroll;
		let mut theirs = deals(cx, other, local_player);
		let mut ours = deals(cx, local_player, other);
		cx.ui
			.windows
			.part_mut::<GraphicWindow>(id)
			.surface
			.set_clip_size(cx.es, 0x2e9, 0x155, 0xcc, 0xb2);
		let mut y = top;
		// A node of a list of deals: its three words and the next.
		let node = |cx: &UiCx<'_>, owner: i32, to: i32, at: OfferNodeRef| {
			let n = &player(cx, owner).active_deals[to as usize].nodes[at];
			(n.item, n.next)
		};
		// A deal's item: its colour fades as its turns run out; its turns
		// left, in brackets, before its text.
		let item = |cx: &mut UiCx<'_>, words: [i32; 3], until: i32, right: bool, y: &mut i32| {
			let now = cx.gs.game.turn;
			let mut color = 0x80000000u32;
			if now < until {
				// A grey's green (0x8000294a's), darker by a twentieth of it
				// for each turn since the 20th before `until`.
				const GREEN: u32 = (0x8000294au32 >> 2) & 0xf8;
				let step =
					((cx.gs.game.turn - until + 0x14) as u32).wrapping_mul(GREEN) as i32 / 0x14;
				let w = ((GREEN.wrapping_sub(step as u32)) & 0xff) >> 3;
				color = (((w | 0xffe00000) << 5 | w) << 5) | w;
			}
			style(cx, id, color);
			let left = cx.gs.game.turn;
			cx.es.temp_str.data_mut()[0] = 0;
			if left < until {
				cx.es.temp_str.append(STR_OPEN_PAREN.get());
				cx.es.temp_str.append((until - left).to_string().as_bytes());
				cx.es.temp_str.append(STR_CLOSE_PAREN.get());
				cx.es.temp_str.append(STR_SPACE.get());
			}
			let mut out = temp(cx);
			let form = cx.ui.diplomacy_window.id;
			DiplomacyWindow::parse_offer_data(cx, form, &mut out, words[0], words[1], words[2]);
			cx.es.temp_str.assign(&out);
			let text = temp(cx);
			let n = text.len() as i32;
			if let Some(phone) = cx.ui.phone.as_mut() {
				phone
					.advisors
					.foreign
					.deals
					.push((right, crate::labels::text(&text)));
			}
			if right {
				Buffer::draw_text_right(cx, surface, &text, 0x3b5, *y as u32, n);
			} else {
				Buffer::draw_text(cx, surface, &text, 0x2e9, *y as u32, n);
			}
			*y += Buffer::line_height(cx, surface) as i32;
		};
		// Each deal's head gives its two counts and its last turn; a list
		// shorter than its counts ends the drawing, where the original reads
		// through a null node.
		'deals: {
			if theirs.is_some() {
				while let Some(our_head) = ours {
					let Some(their_head) = theirs else {
						break 'deals;
					};
					let (their_words, their_next) = node(cx, other, local_player, their_head);
					let (our_words, our_next) = node(cx, local_player, other, our_head);
					let (their_count, our_count, until) =
						(their_words[1], our_words[1], our_words[2]);
					theirs = their_next;
					ours = our_next;
					for _ in (1..=their_count).rev() {
						let Some(at) = theirs else { break 'deals };
						let (words, next) = node(cx, other, local_player, at);
						item(cx, words, until, false, &mut y);
						theirs = next;
					}
					for _ in (1..=our_count).rev() {
						let Some(at) = ours else { break 'deals };
						let (words, next) = node(cx, local_player, other, at);
						item(cx, words, until, true, &mut y);
						ours = next;
					}
					if theirs.is_none() {
						break;
					}
					if ours.is_some() {
						GraphicWindow::fill_rect(cx, id, 0x2e9, y as u32, 0xcc, 4, 0x80007e94);
						y += Buffer::baseline_height(cx, surface) as i32;
					}
				}
			}
		}
		reset_clip(cx, surface);
		if y - top > 0xb2 {
			scroll_bar_defaults_large(cx);
			let bar = screen(cx, id).deals_bar.id;
			ScrollBar::set_range(cx, bar, 0, y - top - 0xb2);
			let scroll = screen(cx, id).deals_scroll;
			ScrollBar::set_position(cx, bar, scroll);
			dispatch::show(cx, bar, 0);
		}
		if deals(cx, other, local_player).is_some() {
			style(cx, id, 0x8000001f);
			cx.es.temp_str.data_mut()[0] = 0;
			let name = Leader::leader_name(&mut cx.rules(), other);
			cx.es.temp_str.append(cstr::view(&name));
			cx.es.temp_str.append(STR_SPACE.get());
			let label = game_label(cx, 0x344);
			cx.es.temp_str.append(cstr::view(&label));
			let text = temp(cx);
			Buffer::draw_text(cx, surface, &text, 0x2e9, 0x145, text.len() as i32);
		}
		if deals(cx, local_player, other).is_none() {
			return;
		}
		style(cx, id, 0x8000001f);
		cx.es.temp_str.data_mut()[0] = 0;
		let label = game_label(cx, 0x32c);
		cx.es.temp_str.append(cstr::view(&label));
		cx.es.temp_str.append(STR_SPACE.get());
		let label = game_label(cx, 0x340);
		cx.es.temp_str.append(cstr::view(&label));
		let text = temp(cx);
		Buffer::draw_text_right(cx, surface, &text, 0x3b5, 0x145, text.len() as i32);
	}

	pub fn draw_title(cx: &mut UiCx<'_>, id: WindowId) {
		let surface = SurfaceAt::Form(id);
		let font = font_get(cx, 0x18, 0);
		set_font(cx, id, font);
		style(cx, id, 0x80000000);
		let title = label_text(cx, id, label::TITLE);
		set_temp(cx, &title);
		// The title's box, where the original's frame has it; the calls go
		// below.
		let mut rect = UiRect {
			left: 0xf7,
			top: 0x15,
			right: 0x309,
			bottom: 0x2f,
		};
		text_spread(cx.es.temp_str.data_mut(), 0x20, 2);
		let back = SurfaceAt::Form(advisors(cx));
		let width = surface_width(cx, back);
		cx.with_surfaces(back, surface, |calls, back, s| {
			back.copy_same_area(calls.es(), Some(s), 0, 0x15, width, 0x2f - 0x15)
		});
		let text = temp(cx);
		Buffer::draw_text_in_rect(cx, surface, &text, &mut rect, text.len() as i32);
	}

	pub fn draw_names(cx: &mut UiCx<'_>, id: WindowId) {
		if let Some(phone) = cx.ui.phone.as_mut() {
			phone
				.advisors
				.foreign
				.names
				.iter_mut()
				.for_each(String::clear);
		}
		let surface = SurfaceAt::Form(id);
		let font = font_get(cx, 0xc, 1);
		let name_of = |cx: &mut UiCx<'_>, player_slot: i32| {
			cx.es.temp_str.data_mut()[0] = 0;
			let title = Leader::leader_title(&mut cx.rules(), player_slot);
			cx.es.temp_str.append(cstr::view(&title));
			cx.es.temp_str.append(STR_SPACE.get());
			let name = Leader::leader_name(&mut cx.rules(), player_slot);
			cx.es.temp_str.append(cstr::view(&name));
			cx.es.temp_str.append(STR_SPACE.get());
			let of = label_text(cx, id, label::OF);
			cx.es.temp_str.append(&of);
			cx.es.temp_str.append(STR_SPACE.get());
			let formal = Leader::civ_formal_name(&mut cx.rules(), player_slot);
			cx.es.temp_str.append(cstr::view(&formal));
		};
		let color_of = |cx: &mut UiCx<'_>, player_slot: i32| {
			let color = Leader::text_contrast_color(&mut cx.rules(), player_slot);
			style(cx, id, color);
		};
		// The name's box, where the original's frame has it; the calls go
		// below.
		let show = |cx: &mut UiCx<'_>, slot: usize, l: i32, t: i32, r: i32, b: i32| {
			if let Some(phone) = cx.ui.phone.as_mut() {
				phone.advisors.foreign.names[slot] = crate::labels::text(cx.es.temp_str.view());
				return;
			}
			let mut rect = UiRect {
				left: l,
				top: t,
				right: r,
				bottom: b,
			};
			let text = temp(cx);
			Buffer::draw_wrapped_text_with_font(cx, surface, font, &text, &mut rect);
		};
		let m = screen_player(cx);
		cx.es.temp_str.data_mut()[0] = 0;
		color_of(cx, m);
		name_of(cx, m);
		let sp = screen_player(cx);
		screen_mut(cx, id).record.compared[0] = sp;
		show(cx, 0, 0x16b, 0xe4, 0x1dd, 0x134);
		for player_slot in 0..32 {
			if !in_game(cx, player_slot)
				|| player(cx, player_slot).id == 0
				|| player_slot == screen_player(cx)
			{
				continue;
			}
			let Some(k) =
				(0..8).find(|&k| screen(cx, id).record.compared[k as usize] == player_slot)
			else {
				continue;
			};
			let sp = screen_player(cx);
			if !met(cx, sp, player_slot) && !debug_shows(cx) {
				continue;
			}
			name_of(cx, player_slot);
			let x = leader_x(k);
			let top = leader_y(k) + if k != 7 { 0xae } else { 0 } - 0x2d;
			color_of(cx, player_slot);
			show(cx, k as usize, x, top, x + 0x72, top + 0x50);
		}
	}

	pub fn draw_buttons(cx: &mut UiCx<'_>, id: WindowId) {
		if screen(cx, id).record.mode == 2 {
			return;
		}
		let surface = SurfaceAt::Form(id);
		let font = font_get(cx, 0xc, 0);
		let hovered = |cx: &mut UiCx<'_>, on: bool| {
			style(cx, id, if on { 0x80005960 } else { 0x80000000 });
		};
		let on = screen(cx, id).hover_all != 0;
		hovered(cx, on);
		let all = label_text(cx, id, label::ALL);
		set_temp(cx, &all);
		let text = temp(cx);
		let mut rect = screen(cx, id).box_all;
		Buffer::draw_text_left_rect_with_font(
			cx,
			surface,
			font,
			&text,
			&mut rect,
			text.len() as i32,
		);
		screen_mut(cx, id).box_all = rect;
		cx.es.temp_str.data_mut()[0] = 0;
		let on = screen(cx, id).hover_none != 0;
		hovered(cx, on);
		let none = label_text(cx, id, label::NONE);
		set_temp(cx, &none);
		let text = temp(cx);
		let mut rect = screen(cx, id).box_none;
		Buffer::draw_text_right_rect_with_font(
			cx,
			surface,
			font,
			&text,
			&mut rect,
			text.len() as i32,
		);
		screen_mut(cx, id).box_none = rect;
		cx.es.temp_str.data_mut()[0] = 0;
	}

	/// Its paint: its check boxes' marks kept in its record, its form
	/// cleared, the advisors' background but its leftmost part, its title,
	/// its leaders' names, the lines of the tab shown, its leaders, its
	/// panel, its buttons and the advisor's word box.
	pub fn draw(cx: &mut UiCx<'_>, id: WindowId) {
		let surface = SurfaceAt::Form(id);
		for k in 0..6 {
			let one = screen(cx, id).check_boxes[k].id;
			let marked = CheckBoxState::state_id(cx, one, 0);
			screen_mut(cx, id).record.mode_0_boxes[k] = u8::from(marked);
		}
		for k in 0..3 {
			let one = screen(cx, id).check_boxes[k + 6].id;
			let marked = CheckBoxState::state_id(cx, one, 0);
			screen_mut(cx, id).record.mode_1_boxes[k] = u8::from(marked);
		}
		let clear = match crate::engine::window::window_helpers::jgl_surface_of(cx, surface) {
			Some(jgl) => cx.es.jgl_state.surfaces[jgl].clear_colour(),
			None => 0xff,
		};
		GraphicWindow::fill(cx, id, clear);
		let back = SurfaceAt::Form(advisors(cx));
		let height = surface_height(cx, back);
		let width = surface_width(cx, back) as i32;
		cx.with_surfaces(back, surface, |calls, back, s| {
			back.copy_same_area(calls.es(), Some(s), 0x42, 0, (width - 0x42) as u32, height)
		});
		ForeignAdvisor::draw_title(cx, id);
		let mut lines = std::mem::take(&mut cx.es.opengl_renderer);
		cx.with_surface(surface, |calls, s| {
			lines.set_draw_surface(calls.es(), Some(s));
		});
		cx.es.opengl_renderer = lines;
		cx.es.opengl_renderer.set_line_alpha(0x80);
		ForeignAdvisor::draw_names(cx, id);
		let mode = screen(cx, id).record.mode;
		if mode == 0 {
			ForeignAdvisor::draw_relations(cx, id);
		} else {
			ForeignAdvisor::draw_trade(cx, id);
		}
		ForeignAdvisor::draw_leaders(cx, id);
		if mode == 0 {
			ForeignAdvisor::draw_relations_panel(cx, id);
		} else if mode == 1 {
			ForeignAdvisor::draw_trade_panel(cx, id);
		} else {
			ForeignAdvisor::draw_deals_panel(cx, id);
		}
		ForeignAdvisor::draw_buttons(cx, id);
		AdvisorChild::on_redraw(cx, id);
	}

	/// Its poll (slot 0x118): the network's, a change of a check box's mark
	/// heard and the screen redrawn, then the word box's. 1.
	pub fn poll(cx: &mut UiCx<'_>, id: WindowId) -> i32 {
		crate::net::poll::poll(cx);
		let changed = |cx: &mut UiCx<'_>, one: WindowId, flag: u8| {
			if CheckBoxState::state_id(cx, one, 0) != (flag != 0) {
				sound(cx, 0xd);
				dispatch::redraw(cx, id);
				dispatch::update(cx, id);
			}
		};
		for k in 0..6 {
			let (one, flag) = {
				let screen_data = screen(cx, id);
				(
					screen_data.check_boxes[k].id,
					screen_data.record.mode_0_boxes[k],
				)
			};
			changed(cx, one, flag);
		}
		for k in 0..3 {
			let (one, flag) = {
				let screen_data = screen(cx, id);
				(
					screen_data.check_boxes[k + 6].id,
					screen_data.record.mode_1_boxes[k],
				)
			};
			changed(cx, one, flag);
		}
		AdvisorChild::poll_words(cx, id);
		1
	}

	/// Whether it may close: yes, its highlights' sprites deleted and its
	/// deals' scroll bar closed first, outside the diplomacy screen.
	pub fn can_close(cx: &mut UiCx<'_>, id: WindowId) -> bool {
		if screen(cx, id).in_diplomacy == 0 {
			let highlight = screen_mut(cx, id).highlight.take();
			delete_sprite(cx, highlight);
			let hover = screen_mut(cx, id).highlight_hover.take();
			delete_sprite(cx, hover);
			let bar = screen(cx, id).deals_bar.id;
			dispatch::hide(cx, bar);
		}
		true
	}

	/// `uint32_t frame_extent()`, slot 0x174.
	pub fn frame_extent(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		u32::from(screen(cx, id).in_diplomacy != 0)
	}

	/// The deals' scroll bar moved: the deals drawn from its place.
	pub fn scrolled(cx: &mut UiCx<'_>, id: WindowId, position: i32) {
		screen_mut(cx, id).deals_scroll = position;
		ForeignAdvisor::draw_deals_panel(cx, id);
	}

	/// A move: the word box's, the city cursor over the tabs and the
	/// leaders, a leader's words on coming onto one, the buttons and tabs
	/// lit.
	pub fn on_move(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		AdvisorChild::word_box_move(cx, x, y);
		let mut over_tab = false;
		let mut over_leader = false;
		let cursors = cx.gs.game.preferences & Game::CIVILOPEDIA_BOOK_CURSOR != 0;
		let tab_row = (0x122..0x136).contains(&y);
		if (0x2df..0x327).contains(&x) && tab_row {
			if cursors {
				set_city_cursor(cx, id);
				over_tab = true;
				if screen(cx, id).sounded == 0 {
					screen_mut(cx, id).sounded = 1;
				}
			}
		} else if tab_row && ((0x32b..0x373).contains(&x) || (0x377..0x3bf).contains(&x)) && cursors
		{
			set_city_cursor(cx, id);
			over_tab = true;
		}
		for k in 0..8 {
			let screen_data = screen(cx, id).record.compared[k as usize];
			if screen_data == -1 || !in_box(&screen(cx, id).leader_boxes[k as usize], x, y) {
				continue;
			}
			if !in_game(cx, screen_data) {
				continue;
			}
			let sp = screen_player(cx);
			if !met(cx, sp, screen_data) && screen_data != sp {
				continue;
			}
			if screen(cx, id).spoken[k as usize] == 0 {
				if k != 0 {
					let s = screen_mut(cx, id);
					s.spoken[k as usize] = 1;
					s.said += 1;
					if s.said == 3 {
						s.said = 0;
					}
					let said = s.said;
					ForeignAdvisor::give_message(cx, id, k, said);
				}
				let s = screen_mut(cx, id);
				s.hover_leader = k;
				if s.shown_leader != k {
					s.shown_leader = k;
				}
				dispatch::redraw(cx, id);
			}
			over_leader = true;
		}
		if !over_leader {
			let s = screen_mut(cx, id);
			s.hover_leader = -1;
			if s.shown_leader != -1 {
				s.shown_leader = -1;
				dispatch::redraw(cx, id);
			}
		}
		if !over_tab {
			if screen(cx, id).hover_leader != -1 {
				if cursors {
					set_city_cursor(cx, id);
				}
			} else if screen(cx, id).cursor_set != 0 {
				Window::set_cursor(cx, id, Window::ARROW_CURSOR);
				screen_mut(cx, id).cursor_set = 0;
			}
		}
		// A button lit while the mouse is over it, the screen redrawn as that
		// changes.
		let over = in_box(&screen(cx, id).box_all, x, y);
		let s = screen_mut(cx, id);
		s.hover_all = u8::from(over);
		if (s.was_all != 0) != over {
			s.was_all = u8::from(over);
			dispatch::redraw(cx, id);
		}
		let over = in_box(&screen(cx, id).box_none, x, y);
		let s = screen_mut(cx, id);
		s.hover_none = u8::from(over);
		if (s.was_none != 0) != over {
			s.was_none = u8::from(over);
			dispatch::redraw(cx, id);
		}
		let boxes = screen(cx, id).tab_boxes;
		let tab = if in_box(&boxes[1], x, y) {
			0
		} else if in_box(&boxes[0], x, y) {
			1
		} else if in_box(&boxes[2], x, y) {
			2
		} else {
			-1
		};
		let s = screen_mut(cx, id);
		s.hover_tab = tab;
		if s.shown_tab != tab {
			s.shown_tab = tab;
			dispatch::redraw(cx, id);
		}
		if !over_leader {
			screen_mut(cx, id).spoken = [0; 8];
		}
		let form = advisors(cx);
		if !AdvisorWindow::hover_tabs(cx, form, x, y) && !over_leader {
			tooltip_hide(cx);
		}
	}

	/// `void on_advisor_init()`, slot 0x184: no word said, none
	/// compared, its tabs' and buttons' boxes, fonts and colours, no best
	/// unit known, and its close button made, hidden.
	pub fn on_advisor_init(cx: &mut UiCx<'_>, id: WindowId) {
		let screen = screen_mut(cx, id);
		screen.said = 0;
		screen.first_input = 0;
		screen.shown_leader = -1;
		screen.in_diplomacy = 0;
		let a = &mut screen.advisor;
		a.said_at = 0;
		a.faded_at = 0;
		a.fade = 0;
		a.fading = 0;
		screen.cursor_set = 0;
		screen.record.compared = [-1; 8];
		screen.highlight = None;
		screen.highlight_hover = None;
		screen.hover_tab = -1;
		screen.shown_tab = -1;
		screen.hover_leader = -1;
		screen.deals_of = 0xffffu16 as i16;
		const TABS: [[i32; 2]; 3] = [[0x2df, 0x327], [0x32b, 0x373], [0x377, 0x3bf]];
		for (k, tab) in TABS.iter().enumerate() {
			let b = &mut screen.tab_boxes[k];
			b.left = tab[0];
			b.right = tab[1];
			b.top = 0x122;
			b.bottom = 0x136;
		}
		let (f8, f12, f8u) = (font_get(cx, 8, 0), font_get(cx, 0xc, 1), font_get(cx, 8, 4));
		let screen = screen_mut(cx, id);
		screen.fonts[0] = f8;
		screen.fonts[2] = f12;
		screen.fonts[1] = f8u;
		screen.relation_colors[0] = 0x800024a5;
		screen.relation_colors[1] = 0x80000010;
		screen.relation_colors[2] = 0x8000001f;
		screen.relation_colors[3] = 0x80007c00;
		screen.relation_colors[4] = 0x800024a5;
		screen.box_all.top = 0x219;
		screen.box_all.bottom = 0x229;
		screen.box_none.top = 0x219;
		screen.box_none.bottom = 0x229;
		screen.relation_colors[5] = 0x80000000;
		screen.box_all.left = 0x2e9;
		screen.box_all.right = 0x333;
		screen.box_none.left = 0x36c;
		screen.box_none.right = 0x3b6;
		screen.hover_all = 0;
		screen.hover_none = 0;
		screen.was_all = 0;
		screen.was_none = 0;
		screen.best_unit = [-1; 0x20];
		let button = screen.close_button.id;
		FlatButton::create_button(
			cx,
			button,
			None,
			0x17,
			0x3b8,
			0x2ce,
			0x48,
			0x30,
			Some(id),
			0,
		);
		for k in 0..3 {
			let sprite = cx.ui.advisor_close_sprites[k];
			cx.ui.windows.part_mut::<FlatButton>(button).images[k] = Some(sprite);
		}
		let exit = game_label(cx, 0x6f0);
		set_temp(cx, &exit);
		let tooltip = temp(cx);
		FlatButton::set_bubble_text(cx, button, Some(&tooltip));
		dispatch::hide(cx, button);
	}

	/// A left release: a tab chosen, a leader's place chosen (with shift,
	/// added or taken away), all or none of the shown tab's boxes checked,
	/// and the word box's.
	pub fn on_left(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		Self::select(cx, id, x, y, false);
	}

	pub(crate) fn select(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32, compare: bool) {
		tooltip_hide(cx);
		let hide = |cx: &mut UiCx<'_>, first: usize, n: usize| {
			for k in 0..n {
				let window = screen(cx, id).check_boxes[first + k].id;
				if Window::shown(cx, window) != 0 {
					dispatch::hide(cx, window);
				}
			}
		};
		let show = |cx: &mut UiCx<'_>, first: usize, n: usize, refresh: bool| {
			for k in 0..n {
				let window = screen(cx, id).check_boxes[first + k].id;
				if Window::shown(cx, window) != 0 {
					continue;
				}
				dispatch::show(cx, window, 0);
				if refresh {
					dispatch::redraw(cx, window);
				}
			}
		};
		let tabs = screen(cx, id).tab_boxes;
		if in_box(&tabs[1], x, y) {
			let bar = screen(cx, id).deals_bar.id;
			dispatch::hide(cx, bar);
			sound(cx, 0x15);
			hide(cx, relation_box::WAR, 6);
			show(cx, relation_box::TRADING, 3, true);
			screen_mut(cx, id).record.mode = 1;
		}
		if in_box(&tabs[0], x, y) {
			let bar = screen(cx, id).deals_bar.id;
			dispatch::hide(cx, bar);
			sound(cx, 0x15);
			hide(cx, relation_box::TRADING, 3);
			show(cx, relation_box::WAR, 6, false);
			screen_mut(cx, id).record.mode = 0;
		}
		if in_box(&tabs[2], x, y) {
			hide(cx, relation_box::TRADING, 3);
			hide(cx, relation_box::WAR, 6);
			let screen_data = screen_mut(cx, id);
			screen_data.record.compared_flags = [0; 8];
			let chosen = screen_data.deals_of as u16;
			if chosen != 0xffff {
				screen_data.record.compared_flags[chosen as i16 as usize] = 1;
			}
			screen_data.record.mode = 2;
		}
		for k in 0..8 {
			if !in_box(&screen(cx, id).leader_boxes[k], x, y) {
				continue;
			}
			let p = screen(cx, id).record.compared[k];
			let sp = screen_player(cx);
			if p == -1 || (p != sp && !met(cx, sp, p)) {
				continue;
			}
			let bar = screen(cx, id).deals_bar.id;
			dispatch::hide(cx, bar);
			sound(cx, 0x19);
			screen_mut(cx, id).deals_scroll = 0;
			let was = screen(cx, id).record.compared_flags[k];
			let shift =
				compare || civ3_window::input::is_key_down(cx, civ3_window::input::key::SHIFT);
			let local_player = screen_player(cx);
			let screen_data = screen_mut(cx, id);
			if shift && screen_data.record.mode != 2 {
				let mut other = was == 0;
				let mut j = 0;
				while !other && j < 8 {
					if j != k && screen_data.record.compared_flags[j] != 0 {
						other = true;
					}
					j += 1;
				}
				if other {
					screen_data.record.compared_flags[k] = u8::from(was == 0);
				}
			} else {
				screen_data.record.compared_flags = [0; 8];
				screen_data.record.compared_flags[k] = 1;
				if screen_data.record.mode == 2 {
					let place = if screen_data.record.compared[k] == local_player {
						-1
					} else {
						k as i32
					};
					screen_data.deals_of = place as u16 as i16;
				}
			}
		}
		let mark = |cx: &mut UiCx<'_>, rect: UiRect, on: u32| {
			if !in_box(&rect, x, y) {
				return;
			}
			let mode = screen(cx, id).record.mode;
			if mode != 0 && mode != 1 {
				return;
			}
			sound(cx, 0xd);
			let first = if mode == 0 {
				relation_box::WAR
			} else {
				relation_box::TRADING
			};
			let n = if mode == 0 { 6 } else { 3 };
			for k in 0..n {
				let one = screen(cx, id).check_boxes[first + k].id;
				if Window::shown(cx, one) != 0 {
					CheckBoxState::set_state_flags(cx, one, on);
				}
			}
		};
		let (all, none) = (screen(cx, id).box_all, screen(cx, id).box_none);
		mark(cx, all, 1);
		mark(cx, none, 0);
		AdvisorChild::word_box_click(cx, id, x, y);
		dispatch::redraw(cx, id);
		dispatch::update(cx, id);
	}

	/// Its buttons: the close button's to the advisors' form; a tab's box
	/// turned over; the more civilizations' menu, whose choice takes the
	/// place shown alone, or a popup where none is.
	pub fn on_button(cx: &mut UiCx<'_>, id: WindowId, button: i32) {
		// The menu, a window of the original's frame, which ends at each
		// return.
		let menu = cx.ui.windows.make::<PullDown>(cx.es).id;
		PullDown::construct(cx, menu);
		on_button_with(cx, id, button, menu);
		PullDown::destruct(cx, menu);
		cx.ui.windows.free(cx.es, menu);
	}

	/// A double click on a leader met: the diplomacy screen with that
	/// player, the advisors' form run again after it.
	pub fn on_double(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		for k in 0..8 {
			if !in_box(&screen(cx, id).leader_boxes[k], x, y) {
				continue;
			}
			let p = |cx: &UiCx<'_>| screen(cx, id).record.compared[k];
			let local_player = screen_player(cx);
			if p(cx) == -1 || !met(cx, local_player, p(cx)) {
				continue;
			}
			let diplomacy = cx.ui.diplomacy_window.id;
			let parent = cx.ui.windows.window(id).parent;
			if cx.ui.windows.part::<DiplomacyWindow>(diplomacy).is_open != 0 {
				if p(cx) == cx.ui.windows.part::<DiplomacyWindow>(diplomacy).other
					&& let Some(parent) = parent
				{
					dispatch::hide(cx, parent);
				}
				continue;
			}
			let them = p(cx);
			if !Leader::ai_is_willing_to_talk(cx.gs, them, local_player) {
				let form = popup_form(cx);
				let noun = Leader::civ_noun(&mut cx.rules(), them);
				text_param_string(cx.es, 0, &noun, -1, -1);
				let flag = if is_multiplayer(cx.gs) { 0x4000 } else { 0 };
				let script = cx.ui.script_path.view().to_vec();
				dispatch::start_popup(cx, form, &script, STR_NO_DIPLOMACY, -1, None, flag, None);
				BasePopup::exec(cx, form, 0, None);
				continue;
			}
			screen_mut(cx, id).in_diplomacy = 1;
			if let Some(parent) = cx.ui.windows.window(id).parent {
				dispatch::hide(cx, parent);
			}
			dispatch::hide(cx, id);
			let them = p(cx);
			DiplomacyWindow::start_diplomacy(cx, diplomacy, -1, 0, them, 1, 0, 0, None, None);
			let form = advisors(cx);
			dispatch::set_modal(cx, form, 2, None, None);
			window_show(cx, form, 0);
			window_show(cx, id, 0);
			screen_mut(cx, id).in_diplomacy = 0;
		}
	}

	/// A right release: the Civilopedia's page of a tab, of a leader's
	/// civilization, or with shift a menu of the civilizations to take a
	/// leader's place.
	pub fn on_right(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		// The menu, a window of the original's frame.
		let menu = cx.ui.windows.make::<PullDown>(cx.es).id;
		PullDown::construct(cx, menu);
		on_right_with(cx, id, x, y, menu);
		PullDown::destruct(cx, menu);
		cx.ui.windows.free(cx.es, menu);
	}

	/// (0x00535680) The kind of the next word on a leader: the one after
	/// the last said, of three.
	pub fn next_word_kind(cx: &mut UiCx<'_>, id: WindowId) -> i32 {
		let screen = screen_mut(cx, id);
		screen.said += 1;
		if screen.said == 3 {
			screen.said = 0;
		}
		screen.said
	}

	/// (0x005356b0) The first place of a leader the mouse spoke of, or 0.
	pub fn first_spoken(cx: &mut UiCx<'_>, id: WindowId) -> i32 {
		let spoken = screen(cx, id).spoken;
		(0..8).find(|&k| spoken[k as usize] != 0).unwrap_or(0)
	}

	/// (0x00534cf0) The advisor's word on the compared leader `which` (-1
	/// picks one met at random, and its kind) of kind `kind`: 0 its mood
	/// toward the player; on the relations' tabs 1 its best unit known and
	/// 2 its culture against the player's; on the trade's, 1 a good it could
	/// sell the player and 2 one the player could sell it. Whether a word
	/// could be chosen.
	pub fn give_message(cx: &mut UiCx<'_>, id: WindowId, which: i32, kind: i32) -> bool {
		let (mut which, mut kind) = (which, kind);
		// Its frame's 0x14 bytes and four registers saved.
		let compared = |cx: &UiCx<'_>, k: i32| screen(cx, id).record.compared[k as usize];
		if which == -1 {
			let known = |cx: &UiCx<'_>, k: i32| {
				compared(cx, k) != -1 && met(cx, screen_player(cx), compared(cx, k))
			};
			let mut count = 0;
			for k in 1..8 {
				if known(cx, k) {
					count += 1;
				}
			}
			if count == 0 {
				return false;
			}
			let mut left = cx.es.rand.rand() as i32 % count;
			for k in 1..8 {
				if !known(cx, k) {
					continue;
				}
				if left == 0 {
					kind = cx.es.rand.rand() as i32 % 3;
					which = k;
				}
				left -= 1;
			}
			if which == -1 {
				return false;
			}
		}
		let other = compared(cx, which);
		// A place left empty since the mouse spoke of it has no word, where
		// the original reads before the players.
		if !(0..32).contains(&other) {
			return false;
		}
		cx.with_surface(SurfaceAt::Form(id), |calls, s| s.clear_links(calls));
		// The text parameters' last two arguments go on the stack before the
		// text is asked for.
		let param = |cx: &mut UiCx<'_>, n: u32, text: &[u8]| {
			text_param_string(cx.es, n, text, -1, -1);
		};
		let adjective = |cx: &mut UiCx<'_>| Leader::civ_adjective(cx.gs, other);
		let noun = |cx: &mut UiCx<'_>| Leader::civ_noun(&mut cx.rules(), other);
		let advisor_key = |cx: &mut UiCx<'_>, key: &[u8]| {
			let advisor = dispatch::advisor_type(cx, id);
			AdvisorAi::set_message(cx, advisor, key);
		};
		let opened = |cx: &mut UiCx<'_>| {
			let now = timer::milliseconds();
			let a = cx.ui.windows.part_mut::<AdvisorChild>(id);
			a.said_at = now;
			a.fading = 0;
		};
		let say = |cx: &mut UiCx<'_>, key: &[u8]| {
			opened(cx);
			advisor_key(cx, key);
			window_redraw(cx, id);
			true
		};
		let relations = screen(cx, id).record.mode as u32 == 0;
		if kind == 0 {
			// Its mood toward the player, in the words of the labels' lines
			// 0x1c to 0x20.
			let text = noun(cx);
			param(cx, 0, &text);
			let sp = screen_player(cx);
			let mood = Leader::ai_anger_at_level(cx.gs, other, sp, false);
			let mood_word = |cx: &mut UiCx<'_>, k: usize, value: i32, key: &[u8]| {
				let line = label_text(cx, id, k);
				param(cx, 1, &line);
				let form = advisors(cx);
				cx.ui.windows.part_mut::<AdvisorWindow>(form).mood = value;
				window_redraw(cx, form);
				advisor_key(cx, key);
			};
			if mood == 0 || mood == 1 {
				mood_word(cx, 0x1c + usize::from(mood != 0), 0, STR_FA_HAPPINESS_1);
			}
			if mood == 2 {
				mood_word(cx, 0x1e, 0, STR_FA_HAPPINESS_1);
			} else if mood == 3 || mood == 4 {
				mood_word(cx, 0x1f + usize::from(mood != 3), 2, STR_FA_HAPPINESS_2);
			}
			opened(cx);
			window_redraw(cx, id);
			return true;
		}
		let mine = screen_player(cx);
		if relations && kind == 1 {
			// The strongest attack of the units of theirs that the player
			// sees or knows of through an embassy or spy, kept by player.
			let mut best = screen(cx, id).best_unit[other as usize];
			let last = cx.gs.unit_list.last;
			for k in 0..=last {
				let Some(u) = cx.gs.unit_list.object(k) else {
					continue;
				};
				let unit = &cx.gs.units[u];
				if unit.owner != other {
					continue;
				}
				let (ux, uy, utype) = (unit.x, unit.y, unit.r#type);
				let map = &cx.gs.scenario.map;
				let index = (((map.width >> 1) as u32)
					.wrapping_mul(uy as u32)
					.wrapping_add(((ux as u32) & 0xffff) >> 1)
					& 0xffff) as i32;
				let at = map.tile(cx.gs, index);
				let on = civ3_game::state::map::tile_at(cx.gs, ux, uy);
				let (at, on) = (&cx.gs.tiles[at], &cx.gs.tiles[on]);
				let seen = at.visible[0] | at.visible[1] | on.visible[2] | on.visible_by_recon;
				let mine_id = cx.gs.players[mine as usize].id;
				if seen & civ3_base::x86::bit(mine_id) == 0
					&& !cx.gs.players[mine as usize].has_diplomatic_connection_with(other)
				{
					continue;
				}
				if best == -1
					|| scenario::unit_type(cx.gs, utype).attack
						> scenario::unit_type(cx.gs, best).attack
				{
					best = utype;
				}
			}
			screen_mut(cx, id).best_unit[other as usize] = best;
			if best == -1 {
				let text = adjective(cx);
				param(cx, 0, &text);
				return say(cx, STR_FA_NO_KNOWLEDGE);
			}
			let text = noun(cx);
			param(cx, 0, &text);
			let name = scenario::unit_type(cx.gs, best).name.view().to_vec();
			param(cx, 1, &name);
			return say(cx, STR_FA_BEST_UNIT);
		}
		if relations && kind == 2 {
			let text = adjective(cx);
			param(cx, 0, &text);
			let (mine_total, their_total) = (
				cx.gs.players[mine as usize].culture.total,
				player(cx, other).culture.total,
			);
			let compare = culture_compare_text(cx, mine_total, their_total);
			param(cx, 1, &compare);
			return say(cx, STR_FA_CULTURAL);
		}
		if relations || (kind != 1 && kind != 2) {
			return true;
		}
		// Trade: a good that they could sell the player (1) or the player
		// them (2), with a trade route between them.
		if !Leader::can_trade_with(cx.gs, mine, other, true) {
			let text = adjective(cx);
			param(cx, 0, &text);
			return say(cx, STR_FA_NO_CAN_TRADE);
		}
		let sp = screen_player(cx);
		let seller = if kind == 1 { other } else { mine };
		let buyer = if kind == 1 { sp } else { other };
		for g in 0..cx.gs.scenario.resource_count {
			if !Leader::can_export_resource_to(cx.gs, seller, buyer, g, true, true, true) {
				continue;
			}
			let text = noun(cx);
			param(cx, 0, &text);
			let name = scenario::resource(cx.gs, g).name.view().to_vec();
			param(cx, 1, &name);
			return say(
				cx,
				if kind == 1 {
					STR_FA_IMPORT_GOOD
				} else {
					STR_FA_EXPORT_GOOD
				},
			);
		}
		let text = noun(cx);
		param(cx, 0, &text);
		say(
			cx,
			if kind == 1 {
				STR_FA_NO_SURPLUS
			} else {
				STR_FA_WE_NO_SURPLUS
			},
		)
	}

	/// (0x0052fb40) Its close button shown, and the more civilizations'
	/// button where the player has met more than seven.
	pub fn arrange(cx: &mut UiCx<'_>, id: WindowId) {
		let close = screen(cx, id).close_button.id;
		dispatch::show(cx, close, 0);
		let local_player = screen_player(cx);
		let bits = cx.gs.game.active_players;
		let mut met = 0;
		for player_slot in 0..32 {
			let pid = player(cx, player_slot).id;
			if bits & civ3_base::x86::bit(pid) != 0
				&& pid != 0
				&& player_slot != local_player
				&& player(cx, local_player).contact[player_slot as usize] & 1 != 0
			{
				met += 1;
			}
		}
		if met > 7 {
			let more = screen(cx, id).more_civs_button.id;
			dispatch::show(cx, more, 0);
		}
	}

	/// Its constructor: its advisor's base and its record (the DataIO's, its
	/// class's vtable), its vtables, its two buttons, its nine check boxes
	/// (the six relations' and the three trades') and its scroll bar; then
	/// its labels, colours, people, leaders' places and boxes, and its
	/// record's block.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		AdvisorChild::construct(cx, id);
		let io = &mut screen_mut(cx, id).record.io;
		// The DataIO's constructor leaves last_error, which a new object has
		// zero.
		let last_error = io.last_error;
		*io = DataIOBase::new();
		io.last_error = last_error;
		io.vtable = civ3_base::vtable!(FOREIGN_ADVISOR_DATAIO_VTABLE);
		set_vtables(cx, id);
		let (more, close, boxes, bar) = members(cx, id);
		FlatButton::construct(cx, more);
		FlatButton::construct(cx, close);
		for one in boxes {
			CheckBox::construct(cx, one);
		}
		ScrollBar::construct(cx, bar);

		let local_player = screen_player(cx);
		let screen = screen_mut(cx, id);
		for label in &mut screen.labels[..0x2c] {
			label.data_mut()[0] = 0;
		}
		screen.relation_colors = [0xffffffff; 6];
		// The screen player, then for each of the players 1 to 7 the last
		// player from it on who is in the game, played by a person and not
		// the screen player (the original's loop, which starts each search
		// at the slot's own player and reads the game's player_bits and
		// human_players and each player's id). The screen is a static
		// object, and the start-up constructs it before the players and the
		// game (foreign_advisor_initialize comes before players_initialize
		// and game_initialize in initialize_game_objects): the original's
		// loop reads their zero-filled storage, finds no player in the game,
		// and leaves people[1] to people[7] at the zeros of the screen's own
		// storage.
		screen.record.people[0] = local_player;
		for k in 0..8 {
			screen.spoken[k] = 0;
			screen.record.compared_flags[k] = 0;
			let b = &mut screen.leader_boxes[k];
			b.left = LEADER_LEFT[k];
			b.top = LEADER_TOP[k];
			b.right = LEADER_LEFT[k] + 0x72;
			b.bottom = LEADER_TOP[k] + 0x72;
			screen.leader_xs[k] = LEADER_3614[k];
			screen.leader_ys[k] = LEADER_3634[k];
		}
		screen.record.compared_flags[0] = 1;
		screen.record.mode_0_boxes = [1, 1, 0, 0, 0, 0];
		screen.record.mode_1_boxes = [1, 1, 0];
		screen.record.mode = 0;
		screen.record.io.fourcc = civ3_base::record_code(STR_FAXX, true);
		screen.record.io.set_block_of(
			BlockOwner::Global(civ3_base::symbols::globals::FAXX),
			&FOREIGN_BLOCK,
		);
	}

	/// Its destructor: its vtables, its members' destructors, the last
	/// first, then its record's (the DataIO's) and its advisor's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		set_vtables(cx, id);
		screen_mut(cx, id).record.io.vtable = civ3_base::vtable!(FOREIGN_ADVISOR_DATAIO_VTABLE);
		let (more, close, boxes, bar) = members(cx, id);
		ScrollBar::destruct(cx, bar);
		for one in boxes.into_iter().rev() {
			CheckBox::destruct(cx, one);
		}
		FlatButton::destruct(cx, close);
		FlatButton::destruct(cx, more);
		screen_mut(cx, id).record.io.vtable = civ3_base::vtable!(FOREIGN_ADVISOR_DATAIO_VTABLE);
		screen_mut(cx, id).record.io.vtable = civ3_base::vtable!(DATAIO_VTABLE);
		AdvisorChild::destruct(cx, id);
	}

	/// `void delete_instance(uint32_t)`, slot 0x0: the destructor, and the
	/// storage freed where `free`.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		ForeignAdvisor::destruct(cx, id);
		if free {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`: the same from its surface's vtable
	/// (0x66c91c, slot 0xc).
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		ForeignAdvisor::destruct(cx, id);
		if free {
			cx.ui.windows.free(cx.es, id);
		}
	}
}

/// The leaders' places, by the slot of the screen: the corners of each
/// leader's box (0x3830, 16 bytes each, their right and bottom 0x72 past
/// their left and top) and the two dwords at 0x3614 and 0x3634.
const LEADER_LEFT: [i32; 8] = [0x16b, 0xb9, 0x210, 0x6b, 0x263, 0xb9, 0x210, 0x16b];
const LEADER_TOP: [i32; 8] = [0x63, 0xad, 0xad, 0x15e, 0x15e, 0x20e, 0x20e, 0x255];
const LEADER_3614: [i32; 8] = [0x1a4, 0xf2, 0x249, 0xa4, 0x29c, 0xf2, 0x249, 0x1a4];
const LEADER_3634: [i32; 8] = [0x9c, 0xe6, 0xe6, 0x197, 0x197, 0x247, 0x247, 0x28e];

/// Its class's vtables, which its constructor and destructor write.
fn set_vtables(cx: &mut UiCx<'_>, id: WindowId) {
	set_class(
		cx,
		id,
		civ3_base::vtable!(FOREIGN_ADVISOR_VTABLE),
		civ3_base::vtable!(FOREIGN_ADVISOR_PART_VTABLE),
	);
}

/// Its windows held by value: its two buttons, its nine check boxes and its
/// scroll bar.
fn members(cx: &UiCx<'_>, id: WindowId) -> (WindowId, WindowId, [WindowId; 9], WindowId) {
	let screen_data = screen(cx, id);
	(
		screen_data.more_civs_button.id,
		screen_data.close_button.id,
		std::array::from_fn(|k| screen_data.check_boxes[k].id),
		screen_data.deals_bar.id,
	)
}

/// The crossings' counts of the triangle (a, b, d) by their places.
fn count_crossing_in(counts: &mut [i32; 64], a: i32, b: i32, d: i32) {
	let lo = a.min(b).min(d);
	let hi = a.max(b).max(d);
	let mut mid = a;
	if b != lo && b != hi {
		mid = b;
	}
	if d != lo && d != hi {
		mid = d;
	}
	let mut pair = |x: usize, y: usize| {
		counts[x * 8 + y] += 1;
		counts[y * 8 + x] += 1;
	};
	match lo * 100 + mid * 10 + hi {
		16 => {
			pair(0, 7);
			pair(1, 4);
		}
		27 => {
			pair(2, 5);
			pair(0, 6);
		}
		36 => pair(1, 6),
		45 => pair(2, 5),
		56 => pair(0, 7),
		57 => {
			pair(2, 5);
			pair(1, 7);
		}
		127 => pair(0, 7),
		134 => {
			pair(1, 6);
			pair(2, 3);
		}
		145 => pair(3, 4),
		147 => pair(1, 6),
		167 => {
			pair(0, 7);
			pair(3, 6);
		}
		235 => {
			pair(3, 4);
			pair(0, 5);
		}
		236 => pair(3, 4),
		237 => pair(2, 5),
		245 => {
			pair(2, 5);
			pair(3, 4);
		}
		346 => {
			pair(4, 5);
			pair(1, 6);
		}
		_ => {}
	}
}

/// Calls `f(a, b, ia, ib)` for each pair of the players after the
/// barbarians that are both in the list, a below b.
fn each_listed_pair(
	cx: &mut UiCx<'_>,
	id: WindowId,
	mut f: impl FnMut(&mut UiCx<'_>, i32, i32, i32, i32),
) {
	for a in 1..32 {
		if !in_game(cx, a) {
			continue;
		}
		for b in 1..32 {
			if !in_game(cx, b) || a >= b {
				continue;
			}
			let (ia, ib) = (place_of(cx, id, a), place_of(cx, id, b));
			if ia != -1 && ib != -1 {
				f(cx, a, b, ia, ib);
			}
		}
	}
}

/// The same of three, with `d` any player in the game, for what a holds of
/// b against d (its embargoes or its alliances), shown by the flag of the
/// tab's box (the trade's third or the relations' fifth).
fn draw_triples(cx: &mut UiCx<'_>, id: WindowId, embargo: bool) {
	let flag = |cx: &UiCx<'_>, k: i32| screen(cx, id).record.compared_flags[k as usize] != 0;
	let shown = |cx: &UiCx<'_>| {
		let record = &screen(cx, id).record;
		if embargo {
			record.mode_1_boxes[2]
		} else {
			record.mode_0_boxes[4]
		}
	};
	for a in 1..32 {
		if !in_game(cx, a) {
			continue;
		}
		for b in 1..32 {
			if !in_game(cx, b) || a >= b {
				continue;
			}
			for d in 1..32 {
				if !in_game(cx, d) {
					continue;
				}
				let (ia, ib, i_d) = (
					place_of(cx, id, a),
					place_of(cx, id, b),
					place_of(cx, id, d),
				);
				if ia == -1 || ib == -1 || i_d == -1 {
					continue;
				}
				let owner = player(cx, a);
				let targets = if embargo {
					owner.embargoes[d as usize]
				} else {
					owner.alliances[d as usize]
				};
				if targets & civ3_base::x86::bit(b) == 0 {
					continue;
				}
				if !flag(cx, ia) && !flag(cx, ib) && !flag(cx, i_d) {
					continue;
				}
				if shown(cx) == 0 {
					continue;
				}
				if !ForeignAdvisor::knows_triple(cx, a, b, d) {
					continue;
				}
				let color = 0x80007984;
				ForeignAdvisor::draw_triangle(cx, id, ia, ib, i_d, color);
			}
		}
	}
}

fn clear_lines(cx: &mut UiCx<'_>, id: WindowId) {
	screen_mut(cx, id).line_counts = [0; 64];
}

/// The legend of a tab's panel: its font, which its second line's words
/// change.
struct Legend {
	id: WindowId,
	font: Option<civ3_engine::drawing::FontRef>,
}

impl Legend {
	/// The legend's text, centred over its line, whose ends reach the text
	/// from each side, with a tick at each end. `dashed` dashes the line's
	/// left part. The text is copied whole into the legend's buffer, where
	/// the original copies it into a buffer of 0x100 bytes.
	fn show(&mut self, cx: &mut UiCx<'_>, text: &[u8], y: i32, colour: u32, dashed: bool) {
		let surface = SurfaceAt::Form(self.id);
		style(cx, self.id, colour);
		let buffer = cstr::view(text).to_vec();
		Buffer::draw_text_centered_in(
			cx,
			surface,
			self.font,
			&buffer,
			0x302,
			y as u32,
			0xb4,
			buffer.len() as i32,
		);
		let width = Buffer::text_width(cx, surface, Some(&buffer)) as i32;
		let inset = (0x9b - width) / 2;
		let gl = &mut cx.es.opengl_renderer;
		gl.set_line_color(colour);
		let left = inset + 0x302;
		let right = 0x3b6 - inset;
		if dashed {
			gl.set_line_dashed();
		}
		gl.draw_line(0x302, y + 5, left, y + 5);
		if dashed {
			gl.set_line_continuous();
		}
		gl.set_line_width(1);
		gl.draw_line(left, y, left, y + 10);
		gl.draw_line(right, y, right, y + 10);
		gl.set_line_width(3);
		gl.draw_line(right, y + 5, 0x3b6, y + 5);
	}

	/// The dashed legend's second line: the words under it.
	fn words(&mut self, cx: &mut UiCx<'_>, y: i32) {
		let surface = SurfaceAt::Form(self.id);
		self.font = font_get(cx, 10, 0);
		let buffer = label_text(cx, self.id, label::TRIANGLE);
		Buffer::draw_text_at(
			cx,
			surface,
			self.font,
			&buffer,
			0x302,
			y as u32,
			buffer.len() as i32,
		);
		let buffer = label_text(cx, self.id, label::TRIANGLE_RIGHT);
		Buffer::draw_text_right_width_with_font(
			cx,
			surface,
			self.font,
			&buffer,
			0x302,
			y as u32,
			0xb4,
			buffer.len() as i32,
		);
	}
}

fn refresh_box(cx: &mut UiCx<'_>, id: WindowId, k: usize) {
	let one = screen(cx, id).check_boxes[k].id;
	dispatch::redraw(cx, one);
}

fn show_box(cx: &mut UiCx<'_>, id: WindowId, k: usize) {
	let one = screen(cx, id).check_boxes[k].id;
	dispatch::show(cx, one, 0);
	refresh_box(cx, id, k);
}

fn close_box(cx: &mut UiCx<'_>, id: WindowId, k: usize) {
	let one = screen(cx, id).check_boxes[k].id;
	dispatch::hide(cx, one);
}

fn tab_sprite(cx: &mut UiCx<'_>, id: WindowId, sprite: SpriteRef) {
	draw_sprite(cx, sprite, SurfaceAt::Form(id), 0x2df, 0x122);
}

/// A tab's title: the hovered or plain colour's text at x.
fn tab_title(
	cx: &mut UiCx<'_>,
	id: WindowId,
	font: Option<civ3_engine::drawing::FontRef>,
	text: usize,
	x: i32,
	hover: i32,
) {
	let label = label_text(cx, id, text);
	set_temp(cx, &label);
	let color = if screen(cx, id).hover_tab == hover {
		0x80005960
	} else {
		0x80000000
	};
	style(cx, id, color);
	let text = temp(cx);
	Buffer::draw_text_at(
		cx,
		SurfaceAt::Form(id),
		font,
		&text,
		x as u32,
		0x128,
		text.len() as i32,
	);
}

/// The title of the tab shown.
fn this_tab(
	cx: &mut UiCx<'_>,
	id: WindowId,
	font: Option<civ3_engine::drawing::FontRef>,
	text: usize,
	x: i32,
) {
	cx.es.temp_str.data_mut()[0] = 0;
	style(cx, id, 0x800001d7);
	let label = label_text(cx, id, text);
	cx.es.temp_str.append(&label);
	let text = temp(cx);
	Buffer::draw_text_at(
		cx,
		SurfaceAt::Form(id),
		font,
		&text,
		x as u32,
		0x128,
		text.len() as i32,
	);
}

/// Each other civilization in the game that the player met and that the
/// list lacks, by a call of f, until it answers yes.
fn each_unlisted(cx: &mut UiCx<'_>, id: WindowId, mut f: impl FnMut(&mut UiCx<'_>, i32) -> bool) {
	for player_slot in 0..32 {
		if !in_game(cx, player_slot)
			|| player(cx, player_slot).id == 0
			|| player_slot == screen_player(cx)
		{
			continue;
		}
		let listed = screen(cx, id).record.compared.contains(&player_slot);
		let sp = screen_player(cx);
		if listed || !met(cx, sp, player_slot) {
			continue;
		}
		if f(cx, player_slot) {
			return;
		}
	}
}

/// The menu's civilizations: each unlisted one's formal name added as an
/// item: their count.
fn add_unlisted(cx: &mut UiCx<'_>, id: WindowId, menu: WindowId) -> i32 {
	PullDown::init(cx, menu, None);
	let mut items = 0;
	each_unlisted(cx, id, |cx, p| {
		let name = Leader::civ_formal_name(&mut cx.rules(), p);
		PullDown::add_item(cx, menu, items, Some(&name), false, None);
		items += 1;
		false
	});
	items
}

/// The menu has no parent, so its anchor must be in screen coordinates.
fn show_unlisted(cx: &mut UiCx<'_>, id: WindowId, menu: WindowId, mut x: i32, mut y: i32) -> i32 {
	Window::to_screen(cx, id, &mut x, &mut y);
	PullDown::show(cx, menu, x, y, None);
	let chosen = PullDown::selected(cx, menu);
	if (0..0x100).contains(&chosen) {
		cx.ui.windows.part::<PullDown>(menu).items[chosen as usize].id
	} else {
		-1
	}
}

/// The unlisted civilization of the menu's item put in place `k`.
fn take_place(cx: &mut UiCx<'_>, id: WindowId, k: usize, item: i32) {
	let mut n = 0;
	each_unlisted(cx, id, |cx, p| {
		if n != item {
			n += 1;
			return false;
		}
		screen_mut(cx, id).record.compared[k] = p;
		dispatch::redraw(cx, id);
		true
	});
}

fn on_button_with(cx: &mut UiCx<'_>, id: WindowId, button: i32, menu: WindowId) {
	if button == 0x17 {
		if let Some(parent) = cx.ui.windows.window(id).parent {
			dispatch::on_button_clicked(cx, parent, 0);
		}
		return;
	}
	let screen_data = screen_mut(cx, id);
	let mode = screen_data.record.mode;
	if mode == 0 && button > -1 && button < 6 {
		let flag = &mut screen_data.record.mode_0_boxes[button as usize];
		*flag = u8::from(*flag == 0);
	} else if mode == 1 && button > -1 && button < 3 {
		let flag = &mut screen_data.record.mode_1_boxes[button as usize];
		*flag = u8::from(*flag == 0);
	}
	if button == 0x16 {
		let items = add_unlisted(cx, id, menu);
		if items > 0 {
			// The one shown alone is the place the choice takes.
			let flags = screen(cx, id).record.compared_flags;
			let mut alone = -1;
			for k in 0..8 {
				if flags[k] == 0 {
					continue;
				}
				let other = (0..8).any(|j| j != k && flags[j] != 0);
				if !other {
					alone = k as i32;
				}
			}
			let button = screen(cx, id).more_civs_box;
			let item = show_unlisted(cx, id, menu, button.left, button.bottom);
			if alone > 0 {
				if item > -1 {
					take_place(cx, id, alone as usize, item);
				}
			} else {
				// The popup, a window of the original's frame, which ends
				// with its block.
				let popup = cx.ui.windows.make::<GamePopup>(cx.es).id;
				GamePopup::construct(cx, popup);
				let script = cx.ui.script_path.view().to_vec();
				dispatch::start_popup(cx, popup, &script, STR_MORE_CIVS, -1, None, 0, None);
				BasePopup::exec(cx, popup, 0, None);
				GamePopup::destruct(cx, popup);
				cx.ui.windows.free(cx.es, popup);
			}
		}
	}
	dispatch::redraw(cx, id);
	dispatch::update(cx, id);
}

fn on_right_with(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32, menu: WindowId) {
	let row = (0x122..0x136).contains(&y);
	let pedia = cx.ui.civilopedia.id;
	if row && (0x2df..0x327).contains(&x) {
		Civilopedia::view_entry_by_key(cx, pedia, STR_GCON_AGREEMENTS, true);
	} else if row && (0x32b..0x373).contains(&x) {
		Civilopedia::view_entry_by_key(cx, pedia, STR_GCON_TRADE, true);
	} else if row && (0x377..0x3bf).contains(&x) {
		Civilopedia::view_entry_by_key(cx, pedia, STR_GCON_AGREEMENTS, true);
	} else {
		for k in 0..8 {
			if !in_box(&screen(cx, id).leader_boxes[k], x, y) {
				continue;
			}
			if civ3_window::input::is_key_down(cx, civ3_window::input::key::SHIFT) && k != 0 {
				let items = add_unlisted(cx, id, menu);
				if items > 0 {
					let item = show_unlisted(cx, id, menu, x, y);
					take_place(cx, id, k, item);
				}
			} else {
				let screen_data = screen(cx, id).record.compared[k];
				let sp = screen_player(cx);
				if screen_data == sp || met(cx, sp, screen_data) {
					let race = player(cx, screen_data).race;
					let link = Civilopedia::entry_index(cx.ui, pedia, race, 0xc);
					Civilopedia::view_entry(cx, pedia, link, true);
				}
			}
			break;
		}
	}
}

/// The foreign advisor's index among the advisors: 3.
pub fn foreign_advisor_kind() -> i32 {
	3
}

/// A scroll bar's tracking (slot 0xe4, of this form and of others): taken
/// as its setting, slot 0xe8 of the same window.
pub fn window_scroll_tracked(cx: &mut UiCx<'_>, window: WindowId, bar: u32, position: u32) -> u32 {
	dispatch::on_scrolling(cx, window, bar as i32, position as i32)
}

/// The same from its DataIO base's vtable (0x66c908, slot 0), the base at
/// 0x5b8: a jump to the deleting destructor. The foreign advisor's window.
pub fn foreign_advisor_dataio_delete(cx: &mut UiCx<'_>, free: bool) -> WindowId {
	let screen = cx.ui.foreign_advisor.id;
	ForeignAdvisor::delete_instance(cx, screen, free);
	screen
}

#[cfg(test)]
mod tests {
	use super::*;
	use crate::advisor_foreign::ForeignRecord;
	use crate::state::InterfaceState;
	use civ3_engine::state::EngineState;
	use civ3_game::state::GameState;

	#[test]
	fn crossings_count_both_ways() {
		let mut counts = [0; 64];
		// 1, 4 and 6 (lo 1, mid 4, hi 6: 146) is no case; 0, 1 and 6 (16)
		// crosses 0-7 and 1-4.
		count_crossing_in(&mut counts, 6, 0, 1);
		let mut expected = [0; 64];
		for (x, y) in [(0, 7), (1, 4)] {
			expected[x * 8 + y] += 1;
			expected[y * 8 + x] += 1;
		}
		assert_eq!(counts, expected);
		count_crossing_in(&mut counts, 1, 4, 6);
		assert_eq!(counts, expected);
		// 3, 4 and 6 (346) crosses 4-5 and 1-6, whatever the order.
		let mut counts = [0; 64];
		count_crossing_in(&mut counts, 4, 6, 3);
		let mut expected = [0; 64];
		for (x, y) in [(4, 5), (1, 6)] {
			expected[x * 8 + y] += 1;
			expected[y * 8 + x] += 1;
		}
		assert_eq!(counts, expected);
	}

	#[test]
	fn leaders_places() {
		assert_eq!(
			(0..8).map(leader_x).collect::<Vec<_>>(),
			LEADER_LEFT.to_vec()
		);
		assert_eq!(
			(0..8).map(leader_y).collect::<Vec<_>>(),
			LEADER_TOP.to_vec()
		);
	}

	/// The record as the original's constructor leaves it in the screen's zeroed
	/// storage, its block of 0x58 bytes from the record's 0x1c.
	#[test]
	fn constructed_record() {
		let mut es = Box::new(EngineState::new());
		let mut gs = GameState::new(&mut es);
		let mut ui = Box::new(InterfaceState::new(&mut es));
		let id = ui.foreign_advisor.id;
		let main = ui.console.id;
		ui.windows
			.part_mut::<crate::main_screen::Console>(main)
			.screen_player = 1;
		let cx = &mut UiCx::new(&mut gs, &mut es, &mut ui);
		ForeignAdvisor::construct(cx, id);
		let screen = cx.ui.windows.part::<ForeignAdvisor>(id);
		let record: &ForeignRecord = &screen.record;
		assert_eq!(record.mode, 0);
		assert_eq!(record.compared, [0; 8]);
		assert_eq!(record.compared_flags, [1, 0, 0, 0, 0, 0, 0, 0]);
		assert_eq!(record.mode_0_boxes, [1, 1, 0, 0, 0, 0]);
		assert_eq!(record.mode_1_boxes, [1, 1, 0]);
		assert_eq!(record.people, [1, 0, 0, 0, 0, 0, 0, 0]);
		assert_eq!(record.io.fourcc, civ3_base::record_code(b"FAXX", true));
		assert_eq!(
			record.io.vtable,
			civ3_base::vtable!(FOREIGN_ADVISOR_DATAIO_VTABLE)
		);
		assert_eq!(record.io.size, 0x58);
		let (begin, end) = (record.io.block_begin.unwrap(), record.io.block_end.unwrap());
		assert_eq!(
			begin.owner,
			BlockOwner::Global(civ3_base::symbols::globals::FAXX)
		);
		assert_eq!((begin.offset, end.offset), (0x1c, 0x54));
		assert_eq!(screen.relation_colors, [0xffffffff; 6]);
		assert_eq!(screen.leader_boxes[7].bottom, 0x255 + 0x72);
		assert_eq!(
			cx.ui.windows.window(id).vtable,
			civ3_base::vtable!(FOREIGN_ADVISOR_VTABLE)
		);
		ForeignAdvisor::destruct(cx, id);
		let screen = cx.ui.windows.part::<ForeignAdvisor>(id);
		assert_eq!(screen.record.io.vtable, civ3_base::vtable!(DATAIO_VTABLE));
	}
}
