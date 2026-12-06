//! The replay screen's drawing (`crate::replay_screen`): its texts,
//! buttons, histograph, progress and map view; its entries' rows and
//! their popup; the date of the turn shown.

use civ3_base::literals::source::str_space;
use civ3_base::text::cstr;
use civ3_engine::graphics::snippets::text_param_string;
use civ3_engine::pcx::Surface;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::text::text_helpers::text_spread;
use civ3_game::dates::date_format;
use civ3_game::engine::dataio::BlockOwner;
use civ3_game::game::Date;
use civ3_game::labels;
use civ3_game::player::Player;
use civ3_game::replay::{Replay, ReplayEntryRef};
use civ3_game::state::labels as label_table;

use crate::art_loader::draw_sprite;
use crate::controls::ui_styles::font_get;
use crate::dispatch;
use crate::engine::form::{Form, SurfaceAt, Window};
use crate::engine::graphics::snippets::process_text_snippet;
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::window::message_pump::pump_messages_idle;
use crate::engine::window::window_tooltip::tooltip_hide;
use crate::list_box::{ListBox, ListBoxBase};
use crate::map_view::MapView;
use crate::popup::Popup;
use crate::replay_screen::ReplayScreen as B;
use crate::screens::replay_screen::{clear_rows, screen, screen_mut, set_temp};
use crate::state::UiCx;
use crate::victory_status::VictoryStatus;

mod source_literals {
	civ3_base::string!(pub str_replay_win = b"REPLAY_WIN");
}
use source_literals::*;

// The colours, RGB555's: the originals ask jgl's IsRGB565 (slot 0xb4)
// before each, which answers 0 (jgl's SurfaceFormat): black, and the
// progress bar's part still to come, a dark blue.
const black: u32 = 0x8000_0000;
const progress_left: u32 = 0x8000_5a94;
/// The map view's drawing's flags (MapView::draw's).
const map_view_flags: u32 = 0x11;
// The histograph's place and size, and the last argument the graph is
// drawn with.
const graph_x: i32 = 0xa6;
const graph_y: i32 = 0x1d4;
const graph_width: i32 = 0x140;
const graph_height: i32 = 0xd0;
// The progress bar's place, the width it spans over the turns, and its
// end.
const progress_x: i32 = 0x12b;
const progress_y: i32 = 0x16c;
const progress_span: i32 = 0x1a3;
const progress_right: i32 = 0x2ce;
const progress_bottom: i32 = 0x174;
/// The REPLAY_WIN popup's flags: not shown in a network game's AI turn,
/// and no OK button.
const popup_flags: u32 = Popup::not_now | Popup::no_ok;
/// The milliseconds the popup shows.
const popup_ms: u32 = 1000;

fn temp(cx: &UiCx<'_>) -> Vec<u8> {
	cx.es.temp_str.view().to_vec()
}

fn set_font(cx: &mut UiCx<'_>, id: WindowId, size: i32) {
	let font = font_get(cx, size, 0);
	let es = &*cx.es;
	cx.ui
		.windows
		.part_mut::<Form>(id)
		.surface
		.set_font(es, font, None, None, None);
}

fn draw_temp(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
	let text = temp(cx);
	Surface::draw_text(cx, SurfaceAt::Form(id), &text, x, y, text.len() as i32);
}

/// The texts: the title in its box, spread out; the turn shown's date; the
/// histograph's and the check box's headings. `title` is the title's box,
/// a local of the original's whose address the drawing passes on.
fn draw_texts(cx: &mut UiCx<'_>, id: WindowId, title: &mut UiRect) {
	let background = screen(cx, id).background.0;
	draw_sprite(cx, background, SurfaceAt::Form(id), 0, 0, None);
	set_font(cx, id, 0x18);
	*title = UiRect {
		left: 0xf7,
		top: 0x15,
		right: 0x309,
		bottom: 0x2f,
	};
	set_temp(cx, labels::replay_title);
	text_spread(cx.es.temp_str.data_mut(), 0x104, 0x20, 2);
	let text = temp(cx);
	Surface::draw_text_in_rect(cx, SurfaceAt::Form(id), &text, title, text.len() as i32);
	set_font(cx, id, 0x12);
	set_temp(cx, labels::replay_date);
	cx.es.temp_str.append(str_space.get());
	B::add_date(cx, id);
	draw_temp(cx, id, 0x192, 0x70);
	set_font(cx, id, 0xe);
	set_temp(cx, labels::replay_histograph_by);
	draw_temp(cx, id, 0xf1, 0x1ba);
	set_temp(cx, labels::replay_show_location);
	draw_temp(cx, id, 0x23e, 0x1ba);
}

/// A button's picture `state` (0 plain, 1 under the mouse, 2 on) at its
/// rectangle's top left.
fn draw_button(cx: &mut UiCx<'_>, id: WindowId, pictures: u32, rect: u32, state: u32) {
	let (sprite, r) = {
		let s = screen(cx, id);
		(
			s.buttons[(pictures + state) as usize].0,
			s.rects[rect as usize],
		)
	};
	draw_sprite(
		cx,
		sprite,
		SurfaceAt::Form(id),
		r.left as u32,
		r.top as u32,
		None,
	);
}

/// The map view's place cleared to black and the view drawn in it.
fn draw_map(cx: &mut UiCx<'_>, id: WindowId) {
	let mut rect = screen(cx, id).rects[B::map_rect as usize];
	Form::fill_area(cx, id, &mut rect, black);
	screen_mut(cx, id).rects[B::map_rect as usize] = rect;
	MapView::draw(cx, id, SurfaceAt::Form(id), &rect, map_view_flags);
}

/// The turn shown found where there is none, the events then emptied (the
/// name list's clear), and their selection, top row and lines none.
fn find_turn(cx: &mut UiCx<'_>, id: WindowId) {
	if screen(cx, id).turn.is_some() {
		return;
	}
	let turn = Replay::first_turn_caught_up(cx.gs, 0);
	screen_mut(cx, id).turn = turn;
	clear_rows(cx, id);
}

/// The histograph up to the turn shown (none for a turn before the first)
/// of the measure the picker shows, which it keeps; the events' form
/// refreshed; and the progress bar, its part past the turn shown filled
/// over. `rest` is that part's rectangle, a local of the original's whose
/// address the drawing passes on.
fn draw_progress(cx: &mut UiCx<'_>, id: WindowId, rest: &mut UiRect) {
	find_turn(cx, id);
	let status = cx.ui.victory_status.id;
	let picker = screen(cx, id).picker.picker;
	let chosen = cx.ui.windows.pickers[picker].picker.chosen;
	if chosen != -1 {
		cx.ui.windows.part_mut::<VictoryStatus>(status).page = chosen;
	}
	let turn = {
		let t = screen(cx, id).turn.expect("the replay shows a turn");
		cx.gs.replay_turns[t].turn
	};
	VictoryStatus::draw_graph(
		cx,
		status,
		0,
		if turn > 0 { turn } else { 0 },
		SurfaceAt::Form(id),
		graph_x,
		graph_y,
		graph_width,
		graph_height,
		true,
	);
	let events = screen(cx, id).events.id;
	dispatch::refresh(cx, events);
	let mut last = 1;
	if Replay::last_turn_number(cx.gs) >= 1 {
		last = Replay::last_turn_number(cx.gs);
	}
	let shown = Replay::cursor_turn_number(cx.gs);
	*rest = UiRect {
		left: ((shown as u32).wrapping_mul(progress_span as u32) as i32) / last + progress_x,
		top: progress_y,
		right: progress_right,
		bottom: progress_bottom,
	};
	let progress = screen(cx, id).progress.0;
	draw_sprite(
		cx,
		progress,
		SurfaceAt::Form(id),
		progress_x as u32,
		progress_y as u32,
		None,
	);
	Form::fill_area(cx, id, rest, progress_left);
}

impl B {
	/// Its drawing (slot 0x58): its texts, its buttons (play's on while it
	/// plays), its histograph and progress, and its map view. The title's
	/// box and the progress bar's rest are locals at the original's places.
	pub fn paint(cx: &mut UiCx<'_>, id: WindowId) {
		let mut rest = UiRect::default();
		let mut title = UiRect::default();
		tooltip_hide(cx);
		draw_texts(cx, id, &mut title);
		let hovered = |cx: &UiCx<'_>, place: i32| u32::from(screen(cx, id).hovered == place);
		let state = hovered(cx, B::back);
		draw_button(cx, id, B::back_pictures, B::back_rect, state);
		let state = hovered(cx, B::play);
		draw_button(cx, id, B::play_pictures, B::play_rect, state);
		if screen(cx, id).playing != 0 {
			draw_button(cx, id, B::play_pictures, B::play_rect, 2);
		}
		let state = hovered(cx, B::stop);
		draw_button(cx, id, B::stop_pictures, B::stop_rect, state);
		let state = hovered(cx, B::forward);
		draw_button(cx, id, B::forward_pictures, B::forward_rect, state);
		let state = hovered(cx, B::rewind);
		draw_button(cx, id, B::rewind_pictures, B::rewind_rect, state);
		draw_progress(cx, id, &mut rest);
		draw_map(cx, id);
	}

	/// (0x0058fa50) While its popup shows: after a second it closes, and
	/// the screen is drawn again.
	pub fn popup_tick(cx: &mut UiCx<'_>, id: WindowId) {
		let mut rest = UiRect::default();
		let mut title = UiRect::default();
		if screen(cx, id).popup_open == 0 {
			return;
		}
		if civ3_core::timer::milliseconds().wrapping_sub(screen(cx, id).popup_at) <= popup_ms {
			return;
		}
		tooltip_hide(cx);
		let popup = screen(cx, id).popup_form.expect("the replay's popup form");
		dispatch::close(cx, popup);
		screen_mut(cx, id).popup_open = 0;
		draw_texts(cx, id, &mut title);
		// The buttons plain, but play's on while it plays; the map before
		// the histograph.
		draw_button(cx, id, B::back_pictures, B::back_rect, 0);
		let play = if screen(cx, id).playing != 0 { 2 } else { 0 };
		draw_button(cx, id, B::play_pictures, B::play_rect, play);
		draw_button(cx, id, B::stop_pictures, B::stop_rect, 0);
		draw_button(cx, id, B::forward_pictures, B::forward_rect, 0);
		draw_button(cx, id, B::rewind_pictures, B::rewind_rect, 0);
		draw_map(cx, id);
		draw_progress(cx, id, &mut rest);
	}

	/// (0x0058e3c0) The shown turn's date added to the text buffer
	/// (temp_str): the turn found where there is none, its events' rows
	/// then emptied. The date is a local at the original's place below its
	/// exception registration.
	pub fn add_date(cx: &mut UiCx<'_>, id: WindowId) {
		find_turn(cx, id);
		let turn = {
			let t = screen(cx, id).turn.expect("the replay shows a turn");
			cx.gs.replay_turns[t].turn
		};
		let mut date = Date::new(cx.gs, BlockOwner::Frame, 0);
		date.set_turn(cx.gs, turn);
		let mut out = *cx.es.temp_str;
		date_format(&mut cx.rules(), out.data_mut(), &mut date);
		*cx.es.temp_str = out;
	}

	/// (0x0058e560) An entry of the replay log drawn (replay_draw_turn) or
	/// undrawn (replay_undraw_turn), with its turn: listed or its row taken
	/// off (`remove`), and where the location check box is checked the
	/// REPLAY_WIN popup at its tile for a second, the screen drawn under it
	/// meanwhile. The entry's place on the map view's picture and the
	/// progress bar's rest are locals at the original's places.
	pub fn show_entry(
		cx: &mut UiCx<'_>,
		id: WindowId,
		entry: ReplayEntryRef,
		turn: i32,
		remove: u8,
	) {
		let mut px = 0;
		let mut py = 0;
		let mut rest = UiRect::default();
		let mut left = (cx.gs.scenario.screen_width - 0x400) / 2;
		let top = (cx.gs.scenario.screen_height - 0x300) / 2;
		if Window::shown(cx, id) == 0 {
			return;
		}
		let kind = cx.gs.replay_entries[entry].kind;
		if kind == Replay::scenario_placed {
			dispatch::refresh(cx, id);
		} else if kind != Replay::territory && kind != Replay::city_founded_0 {
			B::list_entry(cx, id, entry, turn, remove);
			let locate = screen(cx, id).locate.id;
			if cx.ui.windows.part::<ListBoxBase>(locate).selected != 0 {
				// The REPLAY_WIN popup over a side of the screen, a line from
				// it to the entry's tile on the view, for a second.
				let popup = screen(cx, id).popup_form.expect("the replay's popup form");
				let script = cx.ui.script_path.view().to_vec();
				dispatch::set_script_text(
					cx,
					popup,
					&script,
					str_replay_win.get(),
					-1,
					None,
					0,
					None,
				);
				let flags = Popup::flags(cx, popup);
				Popup::set_flags(cx, popup, flags | popup_flags);
				let (ex, ey) = {
					let e = &cx.gs.replay_entries[entry];
					(i32::from(e.x as u16), i32::from(e.y as u16))
				};
				let v = &screen(cx, id).view;
				let (vw, vh, aspect, box_w, box_h) =
					(v.width, v.height, v.aspect, v.box_width, v.box_height);
				civ3_game::map::map::minimap_place(cx.gs, ex, ey, &mut px, &mut py, vw, vh);
				// The view's picture is centred in its box across or down, as
				// the map's shape leaves it (MapView::lay_out's aspect).
				let (mut dx, mut dy) = (0, 0);
				if aspect > 1 {
					dy = (box_h - vh) / 2;
				} else if aspect < 1 {
					dx = (box_w - vw) / 2;
				}
				// The original keeps the place, moved by the margin, in its
				// locals.
				let x = px + dx;
				let y = py + dy;
				let (end_x, end_y) = (x + 0x127, y + 0x8f);
				if x > 0xaf {
					cx.es.opengl_renderer.draw_line(0x2df, 0x50, end_x, end_y);
					left += 0x299;
				} else {
					cx.es.opengl_renderer.draw_line(0x50, 0x50, end_x, end_y);
					left += 10;
				}
				Popup::set_position(cx, popup, left, top + 0x1e);
				Popup::show(cx, popup, 0, None);
				let s = screen_mut(cx, id);
				s.popup_at = civ3_core::timer::milliseconds();
				s.popup_open = 1;
				dispatch::open(cx, popup, 0);
				tooltip_hide(cx);
				dispatch::present(cx, id);
			}
			if screen(cx, id).popup_open == 0 {
				draw_map(cx, id);
				draw_progress(cx, id, &mut rest);
			}
		}
		while screen(cx, id).popup_open != 0 {
			pump_messages_idle(cx);
			B::popup_tick(cx, id);
		}
	}

	/// (0x0058e900) An entry's row: its text (of its kind, with its date)
	/// added to the events, or the last row taken off; the last row
	/// selected and scrolled to. The date is a local at the original's
	/// place below its exception registration.
	pub fn list_entry(
		cx: &mut UiCx<'_>,
		id: WindowId,
		entry: ReplayEntryRef,
		turn: i32,
		remove: u8,
	) {
		let mut date = Date::new(cx.gs, BlockOwner::Frame, 0);
		cx.es.temp_str.data_mut()[0] = 0;
		tooltip_hide(cx);
		let events = screen(cx, id).events.id;
		let (kind, owner, text) = {
			let e = &cx.gs.replay_entries[entry];
			(e.kind, i32::from(e.player), e.text.clone())
		};
		// A text parameter, none for a null text, as the original's call
		// leaves it.
		let param = |cx: &mut UiCx<'_>, slot: u32, text: Option<&[u8]>| {
			if let Some(text) = text {
				text_param_string(cx.es, slot, cstr::view(text), -1, -1);
			}
		};
		let who = |cx: &mut UiCx<'_>, formal: bool| {
			if formal {
				Player::civ_formal_name(&mut cx.rules(), owner)
			} else {
				Player::civ_noun(&mut cx.rules(), owner)
			}
		};
		// The text of `offset` with the parameters set, into the text
		// buffer.
		let text_of = |cx: &mut UiCx<'_>, offset: u32| {
			let Some(input) = label_table::get(cx.gs, cx.es, offset).map(<[u8]>::to_vec) else {
				return;
			};
			let mut out = *cx.es.temp_str;
			process_text_snippet(cx, &input, out.data_mut());
			*cx.es.temp_str = out;
		};
		let mut dated = |cx: &mut UiCx<'_>| {
			date.set_turn(cx.gs, turn);
			let mut out = *cx.es.temp_str;
			date_format(&mut cx.rules(), out.data_mut(), &mut date);
			*cx.es.temp_str = out;
		};
		let mut listed = true;
		match kind {
			Replay::city_founded
			| Replay::city_razed
			| Replay::city_razed_own
			| Replay::city_taken
			| Replay::wonder => {
				// A city's, or a wonder's: its name and the date.
				dated(cx);
				param(cx, 0, text.as_deref());
				let date_text = temp(cx);
				param(cx, 1, Some(&date_text));
				text_of(
					cx,
					match kind {
						Replay::city_founded => labels::replay_founded,
						Replay::city_taken => labels::replay_captured,
						Replay::wonder => labels::replay_wonder,
						_ => labels::replay_destroyed,
					},
				);
			}
			Replay::king => {
				// A king killed: his name, his civilization's noun and the
				// date.
				dated(cx);
				param(cx, 0, text.as_deref());
				let noun = who(cx, false);
				param(cx, 1, Some(&noun));
				let date_text = temp(cx);
				param(cx, 2, Some(&date_text));
				text_of(cx, labels::replay_king_killed);
			}
			Replay::princess_captured | Replay::princess_picked_up => {
				// A princess captured, or picked up: the civilization's noun
				// and the date.
				dated(cx);
				let noun = who(cx, false);
				param(cx, 0, Some(&noun));
				let date_text = temp(cx);
				param(cx, 1, Some(&date_text));
				text_of(
					cx,
					if kind == Replay::princess_captured {
						labels::replay_princess_captured
					} else {
						labels::replay_princess_picked_up
					},
				);
			}
			Replay::princess_rescued
			| Replay::location_taken
			| Replay::location_lost
			| Replay::golden_age => {
				// A princess rescued, a victory location secured or lost, a
				// golden age: the civilization's formal name and the date.
				dated(cx);
				let name = who(cx, true);
				param(cx, 0, Some(&name));
				let date_text = temp(cx);
				param(cx, 1, Some(&date_text));
				text_of(
					cx,
					match kind {
						Replay::princess_rescued => labels::replay_princess_rescued,
						Replay::location_taken => labels::replay_location_secured,
						Replay::location_lost => labels::replay_location_lost,
						_ => labels::replay_golden_age,
					},
				);
			}
			Replay::leader => {
				// A great leader: the civilization's formal name, the leader's
				// name and the date.
				dated(cx);
				let name = who(cx, true);
				param(cx, 0, Some(&name));
				param(cx, 1, text.as_deref());
				let date_text = temp(cx);
				param(cx, 2, Some(&date_text));
				text_of(cx, labels::replay_great_leader);
			}
			// The others (the 0th founding, a territory's change, a
			// scenario's placing) have no row: only the last row is
			// selected again.
			_ => listed = false,
		}
		if listed {
			if remove == 0 {
				let row = screen(cx, id).rows;
				screen_mut(cx, id).rows = row + 1;
				let text = temp(cx);
				ListBox::add(cx, events, Some(&text), row, 0);
			} else {
				// The last row taken off: the rows' cursor put on it and its
				// node taken out. The original inlines both, but calls the
				// removal for a golden age's, which makes the same calls.
				let row = screen(cx, id).rows;
				screen_mut(cx, id).rows = row - 1;
				let rows = &mut cx.ui.windows.part_mut::<ListBoxBase>(events).rows;
				rows.seek(cx.es, row);
				rows.remove_cursor(cx.es);
			}
			ListBox::refresh_list(cx, events);
		}
		let rows = screen(cx, id).rows;
		ListBox::select_row(cx, events, rows - 2, 1);
		Window::scroll_v_to(cx, events, rows - 2);
		dispatch::refresh(cx, events);
		let text = temp(cx);
		param(cx, 0, Some(&text));
	}
}
