//! The replay screen's drawing (`crate::replay_screen`): its texts,
//! buttons, histograph, progress and map view; its entries' rows and
//! their popup; the date of the turn shown.

use civ3_base::literals::source::STR_SPACE;
use civ3_base::text::cstr;
use civ3_engine::graphics::snippets::text_param_string;
use civ3_engine::pcx::Buffer;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::text::text_helpers::text_spread;
use civ3_game::dates::say_date;
use civ3_game::engine::dataio::BlockOwner;
use civ3_game::game::GameDate;
use civ3_game::labels;
use civ3_game::player::Leader;
use civ3_game::replay::{ReplayEventRef, ReplaySystem};
use civ3_game::state::labels as label_table;

use crate::art_loader::draw_sprite;
use crate::controls::ui_styles::font_get;
use crate::dispatch;
use crate::engine::form::{GraphicWindow, SurfaceAt, Window};
use crate::engine::graphics::snippets::process_text_snippet;
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::window::message_pump::do_all_tasks;
use crate::engine::window::window_tooltip::tooltip_hide;
use crate::list_box::{ListBox, ListBoxBase};
use crate::map_view::MiniMap;
use crate::popup::BasePopup;
use crate::replay_screen::ReplayScreen;
use crate::screens::replay_screen::{clear_rows, screen, screen_mut, set_temp};
use crate::state::UiCx;
use crate::victory_status::HistographView;

mod source_literals {
	pub const STR_REPLAY_WIN: &[u8] = b"REPLAY_WIN";
}
use source_literals::*;

// The colours, RGB555's: the originals ask `JGLSys::screen_mask` (slot 0xb4)
// before each, which answers 0 (jgl's BufferFormat): black, and the
// progress bar's part still to come, a dark blue.
const BLACK: u32 = 0x8000_0000;
const PROGRESS_LEFT: u32 = 0x8000_5a94;
/// The map view's drawing's flags (MiniMap::redraw's).
const MINIMAP_FLAGS: u32 = 0x11;
// The histograph's place and size, and the last argument the graph is
// drawn with.
const GRAPH_X: i32 = 0xa6;
const GRAPH_Y: i32 = 0x1d4;
const GRAPH_WIDTH: i32 = 0x140;
const GRAPH_HEIGHT: i32 = 0xd0;
// The progress bar's place, the width it spans over the turns, and its
// end.
const PROGRESS_X: i32 = 0x12b;
const PROGRESS_Y: i32 = 0x16c;
const PROGRESS_SPAN: i32 = 0x1a3;
const PROGRESS_RIGHT: i32 = 0x2ce;
const PROGRESS_BOTTOM: i32 = 0x174;
/// The REPLAY_WIN popup's flags: not shown in a network game's AI turn,
/// and no OK button.
const POPUP_FLAGS: u32 = BasePopup::NONBLOCKING | BasePopup::NO_OK;
/// The milliseconds the popup shows.
const POPUP_MS: u32 = 1000;

fn temp(cx: &UiCx<'_>) -> Vec<u8> {
	cx.es.temp_str.view().to_vec()
}

fn set_font(cx: &mut UiCx<'_>, id: WindowId, size: i32) {
	let font = font_get(cx, size, 0);
	let es = &*cx.es;
	cx.ui
		.windows
		.part_mut::<GraphicWindow>(id)
		.surface
		.set_font(es, font, None, None, None);
}

fn draw_temp(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
	let text = temp(cx);
	Buffer::draw_text(cx, SurfaceAt::Form(id), &text, x, y, text.len() as i32);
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
	set_temp(cx, labels::REPLAY_TITLE);
	text_spread(cx.es.temp_str.data_mut(), 0x20, 2);
	let text = temp(cx);
	Buffer::draw_text_in_rect(cx, SurfaceAt::Form(id), &text, title, text.len() as i32);
	set_font(cx, id, 0x12);
	set_temp(cx, labels::REPLAY_DATE);
	cx.es.temp_str.append(STR_SPACE.get());
	ReplayScreen::say_date(cx, id);
	if let Some(p) = &mut cx.ui.phone {
		p.end.date = crate::labels::text(cx.es.temp_str.view());
	}
	draw_temp(cx, id, 0x192, 0x70);
	set_font(cx, id, 0xe);
	set_temp(cx, labels::REPLAY_HISTOGRAPH_BY);
	draw_temp(cx, id, 0xf1, 0x1ba);
	set_temp(cx, labels::REPLAY_SHOW_LOCATION);
	draw_temp(cx, id, 0x23e, 0x1ba);
}

/// A button's picture `state` (0 plain, 1 under the mouse, 2 on) at its
/// rectangle's top left.
fn draw_button(cx: &mut UiCx<'_>, id: WindowId, pictures: u32, rect: u32, state: u32) {
	let (sprite, r) = {
		let screen_data = screen(cx, id);
		(
			screen_data.buttons[(pictures + state) as usize].0,
			screen_data.rects[rect as usize],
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
	let mut rect = screen(cx, id).rects[ReplayScreen::MAP_RECT as usize];
	GraphicWindow::fill_area(cx, id, &mut rect, BLACK);
	screen_mut(cx, id).rects[ReplayScreen::MAP_RECT as usize] = rect;
	MiniMap::redraw(cx, id, SurfaceAt::Form(id), &rect, MINIMAP_FLAGS);
}

/// The turn shown found where there is none, the events then emptied (the
/// name list's clear), and their selection, top row and lines none.
fn find_turn(cx: &mut UiCx<'_>, id: WindowId) {
	if screen(cx, id).turn.is_some() {
		return;
	}
	let turn = ReplaySystem::first_turn_caught_up(cx.gs);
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
	let status = cx.ui.histograph_view.id;
	let picker = screen(cx, id).picker.picker;
	let chosen = cx.ui.windows.pickers[picker].picker.selected_id;
	if chosen != -1 {
		cx.ui.windows.part_mut::<HistographView>(status).page = chosen;
	}
	let turn = {
		let t = screen(cx, id).turn.expect("the replay shows a turn");
		cx.gs.replay_turns[t].turn
	};
	HistographView::draw_graph(
		cx,
		status,
		0,
		if turn > 0 { turn } else { 0 },
		SurfaceAt::Form(id),
		GRAPH_X,
		GRAPH_Y,
		GRAPH_WIDTH,
		GRAPH_HEIGHT,
		true,
	);
	let events = screen(cx, id).events.id;
	dispatch::redraw(cx, events);
	let mut last = 1;
	if ReplaySystem::final_turn_number(cx.gs) >= 1 {
		last = ReplaySystem::final_turn_number(cx.gs);
	}
	let shown = ReplaySystem::current_turn_number(cx.gs);
	*rest = UiRect {
		left: ((shown as u32).wrapping_mul(PROGRESS_SPAN as u32) as i32) / last + PROGRESS_X,
		top: PROGRESS_Y,
		right: PROGRESS_RIGHT,
		bottom: PROGRESS_BOTTOM,
	};
	let progress = screen(cx, id).progress.0;
	draw_sprite(
		cx,
		progress,
		SurfaceAt::Form(id),
		PROGRESS_X as u32,
		PROGRESS_Y as u32,
		None,
	);
	GraphicWindow::fill_area(cx, id, rest, PROGRESS_LEFT);
}

// A phone tap can interrupt a string of location markers. Finish
// listing the turn's events before acting on the requested seek.
fn interrupt_markers(cx: &UiCx<'_>, id: WindowId) -> bool {
	cx.ui
		.phone
		.as_ref()
		.is_some_and(|p| p.end.replay_request.is_some() || screen(cx, id).closing != 0)
}

impl ReplayScreen {
	/// Its drawing (slot 0x58): its texts, its buttons (play's on while it
	/// plays), its histograph and progress, and its map view. The title's
	/// box and the progress bar's rest are locals at the original's places.
	pub fn on_redraw(cx: &mut UiCx<'_>, id: WindowId) {
		let mut rest = UiRect::default();
		let mut title = UiRect::default();
		tooltip_hide(cx);
		draw_texts(cx, id, &mut title);
		let hovered = |cx: &UiCx<'_>, place: i32| u32::from(screen(cx, id).hovered == place);
		let state = hovered(cx, ReplayScreen::BACK);
		draw_button(
			cx,
			id,
			ReplayScreen::BACK_PICTURES,
			ReplayScreen::BACK_RECT,
			state,
		);
		let state = hovered(cx, ReplayScreen::PLAY);
		draw_button(
			cx,
			id,
			ReplayScreen::PLAY_PICTURES,
			ReplayScreen::PLAY_RECT,
			state,
		);
		if screen(cx, id).playing != 0 {
			draw_button(
				cx,
				id,
				ReplayScreen::PLAY_PICTURES,
				ReplayScreen::PLAY_RECT,
				2,
			);
		}
		let state = hovered(cx, ReplayScreen::STOP);
		draw_button(
			cx,
			id,
			ReplayScreen::STOP_PICTURES,
			ReplayScreen::STOP_RECT,
			state,
		);
		let state = hovered(cx, ReplayScreen::FORWARD);
		draw_button(
			cx,
			id,
			ReplayScreen::FORWARD_PICTURES,
			ReplayScreen::FORWARD_RECT,
			state,
		);
		let state = hovered(cx, ReplayScreen::REWIND);
		draw_button(
			cx,
			id,
			ReplayScreen::REWIND_PICTURES,
			ReplayScreen::REWIND_RECT,
			state,
		);
		draw_progress(cx, id, &mut rest);
		draw_map(cx, id);
	}

	/// (0x0058fa50) While its popup shows: after a second it closes, and
	/// the screen is drawn again.
	pub fn freeze_for_popup(cx: &mut UiCx<'_>, id: WindowId) {
		let mut rest = UiRect::default();
		let mut title = UiRect::default();
		if screen(cx, id).popup_open == 0 {
			return;
		}
		if !interrupt_markers(cx, id)
			&& civ3_core::timer::milliseconds().wrapping_sub(screen(cx, id).popup_at) <= POPUP_MS
		{
			return;
		}
		tooltip_hide(cx);
		let popup = screen(cx, id).popup_form.expect("the replay's popup form");
		dispatch::hide(cx, popup);
		screen_mut(cx, id).popup_open = 0;
		draw_texts(cx, id, &mut title);
		// The buttons plain, but play's on while it plays; the map before
		// the histograph.
		draw_button(
			cx,
			id,
			ReplayScreen::BACK_PICTURES,
			ReplayScreen::BACK_RECT,
			0,
		);
		let play = if screen(cx, id).playing != 0 { 2 } else { 0 };
		draw_button(
			cx,
			id,
			ReplayScreen::PLAY_PICTURES,
			ReplayScreen::PLAY_RECT,
			play,
		);
		draw_button(
			cx,
			id,
			ReplayScreen::STOP_PICTURES,
			ReplayScreen::STOP_RECT,
			0,
		);
		draw_button(
			cx,
			id,
			ReplayScreen::FORWARD_PICTURES,
			ReplayScreen::FORWARD_RECT,
			0,
		);
		draw_button(
			cx,
			id,
			ReplayScreen::REWIND_PICTURES,
			ReplayScreen::REWIND_RECT,
			0,
		);
		draw_map(cx, id);
		draw_progress(cx, id, &mut rest);
	}

	/// (0x0058e3c0) The shown turn's date added to the text buffer
	/// (temp_str): the turn found where there is none, its events' rows
	/// then emptied. The date is a local at the original's place below its
	/// exception registration.
	pub fn say_date(cx: &mut UiCx<'_>, id: WindowId) {
		find_turn(cx, id);
		let turn = {
			let t = screen(cx, id).turn.expect("the replay shows a turn");
			cx.gs.replay_turns[t].turn
		};
		let mut date = GameDate::new(cx.gs, BlockOwner::Frame, 0);
		date.set_turn(cx.gs, turn);
		let mut out = *cx.es.temp_str;
		say_date(&mut cx.rules(), out.data_mut(), &mut date);
		*cx.es.temp_str = out;
	}

	/// (0x0058e560) An entry of the replay log drawn (play_turn_forward) or
	/// undrawn (play_turn_reverse), with its turn: listed or its row taken
	/// off (`remove`), and where the location check box is checked the
	/// REPLAY_WIN popup at its tile for a second, the screen drawn under it
	/// meanwhile. The entry's place on the map view's picture and the
	/// progress bar's rest are locals at the original's places.
	pub fn event_occurred(
		cx: &mut UiCx<'_>,
		id: WindowId,
		entry: ReplayEventRef,
		turn: i32,
		remove: u8,
	) {
		let mut rest = UiRect::default();
		let mut left = (cx.gs.scenario.screen_width - 0x400) / 2;
		let top = (cx.gs.scenario.screen_height - 0x300) / 2;
		if Window::shown(cx, id) == 0 {
			return;
		}
		let kind = cx.gs.replay_entries[entry].kind;
		if kind == ReplaySystem::SCENARIO_PLACED {
			dispatch::redraw(cx, id);
		} else if kind != ReplaySystem::TERRITORY && kind != ReplaySystem::SCENARIO_CITY {
			ReplayScreen::decipher_string(cx, id, entry, turn, remove);
			let locate = screen(cx, id).locate.id;
			if cx.ui.windows.part::<ListBoxBase>(locate).selected != 0 && !interrupt_markers(cx, id)
			{
				// The REPLAY_WIN popup over a side of the screen, a line from
				// it to the entry's tile on the view, for a second.
				let popup = screen(cx, id).popup_form.expect("the replay's popup form");
				let script = cx.ui.script_path.view().to_vec();
				dispatch::start_popup(cx, popup, &script, STR_REPLAY_WIN, -1, None, 0, None);
				let flags = BasePopup::flags(cx, popup);
				BasePopup::set_flags(cx, popup, flags | POPUP_FLAGS);
				let (ex, ey) = {
					let e = &cx.gs.replay_entries[entry];
					(i32::from(e.x as u16), i32::from(e.y as u16))
				};
				let screen_data = &screen(cx, id).view;
				let (vw, vh, aspect, box_w, box_h) = (
					screen_data.width,
					screen_data.height,
					screen_data.aspect,
					screen_data.box_width,
					screen_data.box_height,
				);
				let (px, py) =
					civ3_game::map::map::minimap_place(cx.gs, ex, ey, vw, vh).unwrap_or((0, 0));
				// The view's picture is centred in its box across or down, as
				// the map's shape leaves it (MiniMap::init's aspect).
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
				if let Some(p) = &mut cx.ui.phone {
					p.end.location = (x, y);
				}
				// The phone marks the location directly on the map. The
				// original leader line would end outside the cropped map.
				if cx.ui.phone.is_none() {
					let origin = if x > 0xaf { 0x2df } else { 0x50 };
					cx.es.opengl_renderer.draw_line(origin, 0x50, end_x, end_y);
				}
				left += if x > 0xaf { 0x299 } else { 10 };
				BasePopup::set_position(cx, popup, left, top + 0x1e);
				BasePopup::exec(cx, popup, 0, None);
				let s = screen_mut(cx, id);
				s.popup_at = civ3_core::timer::milliseconds();
				s.popup_open = 1;
				dispatch::show(cx, popup, 0);
				tooltip_hide(cx);
				dispatch::update(cx, id);
			}
			if screen(cx, id).popup_open == 0 {
				draw_map(cx, id);
				draw_progress(cx, id, &mut rest);
			}
		}
		while screen(cx, id).popup_open != 0 {
			do_all_tasks(cx);
			ReplayScreen::freeze_for_popup(cx, id);
		}
	}

	/// (0x0058e900) An entry's row: its text (of its kind, with its date)
	/// added to the events, or the last row taken off; the last row
	/// selected and scrolled to. The date is a local at the original's
	/// place below its exception registration.
	pub fn decipher_string(
		cx: &mut UiCx<'_>,
		id: WindowId,
		entry: ReplayEventRef,
		turn: i32,
		remove: u8,
	) {
		let mut date = GameDate::new(cx.gs, BlockOwner::Frame, 0);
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
				Leader::civ_formal_name(&mut cx.rules(), owner)
			} else {
				Leader::civ_noun(&mut cx.rules(), owner)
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
			say_date(&mut cx.rules(), out.data_mut(), &mut date);
			*cx.es.temp_str = out;
		};
		let mut listed = true;
		match kind {
			ReplaySystem::CITY_FOUNDED
			| ReplaySystem::CITY_RAZED
			| ReplaySystem::CITY_RAZED_OWN
			| ReplaySystem::CITY_TAKEN
			| ReplaySystem::WONDER => {
				// A city's, or a wonder's: its name and the date.
				dated(cx);
				param(cx, 0, text.as_deref());
				let date_text = temp(cx);
				param(cx, 1, Some(&date_text));
				text_of(
					cx,
					match kind {
						ReplaySystem::CITY_FOUNDED => labels::REPLAY_FOUNDED,
						ReplaySystem::CITY_TAKEN => labels::REPLAY_CAPTURED,
						ReplaySystem::WONDER => labels::REPLAY_WONDER,
						_ => labels::REPLAY_DESTROYED,
					},
				);
			}
			ReplaySystem::KING => {
				// A king killed: his name, his civilization's noun and the
				// date.
				dated(cx);
				param(cx, 0, text.as_deref());
				let noun = who(cx, false);
				param(cx, 1, Some(&noun));
				let date_text = temp(cx);
				param(cx, 2, Some(&date_text));
				text_of(cx, labels::REPLAY_KING_KILLED);
			}
			ReplaySystem::PRINCESS_CAPTURED | ReplaySystem::PRINCESS_PICKED_UP => {
				// A princess captured, or picked up: the civilization's noun
				// and the date.
				dated(cx);
				let noun = who(cx, false);
				param(cx, 0, Some(&noun));
				let date_text = temp(cx);
				param(cx, 1, Some(&date_text));
				text_of(
					cx,
					if kind == ReplaySystem::PRINCESS_CAPTURED {
						labels::REPLAY_PRINCESS_CAPTURED
					} else {
						labels::REPLAY_PRINCESS_PICKED_UP
					},
				);
			}
			ReplaySystem::PRINCESS_RESCUED
			| ReplaySystem::LOCATION_TAKEN
			| ReplaySystem::LOCATION_LOST
			| ReplaySystem::GOLDEN_AGE => {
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
						ReplaySystem::PRINCESS_RESCUED => labels::REPLAY_PRINCESS_RESCUED,
						ReplaySystem::LOCATION_TAKEN => labels::REPLAY_LOCATION_SECURED,
						ReplaySystem::LOCATION_LOST => labels::REPLAY_LOCATION_LOST,
						_ => labels::REPLAY_GOLDEN_AGE,
					},
				);
			}
			ReplaySystem::LEADER => {
				// A great leader: the civilization's formal name, the leader's
				// name and the date.
				dated(cx);
				let name = who(cx, true);
				param(cx, 0, Some(&name));
				param(cx, 1, text.as_deref());
				let date_text = temp(cx);
				param(cx, 2, Some(&date_text));
				text_of(cx, labels::REPLAY_GREAT_LEADER);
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
				ListBox::add_item(cx, events, Some(&text), row, 0);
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
			ListBox::update_changes(cx, events);
		}
		let rows = screen(cx, id).rows;
		ListBox::set_selected_pos(cx, events, rows - 2, 1);
		Window::scroll_v_to(cx, events, rows - 2);
		dispatch::redraw(cx, events);
		let text = temp(cx);
		param(cx, 0, Some(&text));
	}
}
