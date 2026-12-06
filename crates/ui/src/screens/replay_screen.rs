//! The replay screen (`crate::replay_screen`): its deleting destructors,
//! its showing and set-up, and its slots of input and time.

use civ3_base::literals::source::{str_mouseoverleft, str_none};
use civ3_base::text::cstr;
use civ3_engine::feedback::{feedback_on, feedback_play};
use civ3_engine::graphics::drawing_helpers::rect_set;
use civ3_engine::pcx::Surface;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_game::audio_policy::play_sound_effect;
use civ3_game::labels;
use civ3_game::replay::Replay;
use civ3_game::scenario::Scenario;
use civ3_game::state::labels as label_table;

use crate::art_loader::{cut_from, draw_sprite};
use crate::check_box::CheckBoxState;
use crate::controls::Button;
use crate::controls::list_box::{
	list_part_set_fonts, list_set_alternate_text_style, list_set_normal_text_style,
	list_set_selected_text_style,
};
use crate::controls::list_part::list_part_set_bounds;
use crate::controls::ui_styles::font_get;
use crate::controls::window::{window_open, window_refresh};
use crate::dispatch;
use crate::engine::form::{Form, SurfaceAt, Window};
use crate::engine::window::window_tooltip::tooltip_hide;
use crate::list_box::{ListBox, ListBoxBase};
use crate::map_view::MapView;
use crate::picker::{Picker, PickerRef};
use crate::popup::popup_reset::close_popups;
use crate::replay_screen::ReplayScreen as B;
use crate::screens::replay_draw::{replay_draw_turn, replay_undraw_turn};
use crate::state::UiCx;
use crate::victory_status::VictoryStatus;

mod source_literals {
	civ3_base::string!(pub str_replay_background = b"art\\Replay\\replay_background.pcx");
	civ3_base::string!(pub str_replay_nav = b"art\\Replay\\replay_nav.pcx");
	civ3_base::string!(pub str_replay_progressbar = b"art\\Replay\\replay_progressbar.pcx");
}
use source_literals::*;

/// The game's rules that count victory points (Game::flags), under which
/// the histograph also offers them (`civ3_game::score`'s HistoryTurn).
const victory_point_rules: u32 = 0x26000;
// The sounds the buttons play (play_sound_effect's): back and rewind's,
// stop's, play and forward's, the screen's opening.
const sound_back: u32 = 0x1f;
const sound_stop: u32 = 0x1b;
const sound_play: u32 = 0x20;
const sound_open: u32 = 0x15;
/// The milliseconds between play's steps.
const step_ms: u32 = 500;
// The keys that close it.
const key_escape: i32 = 0x1b;
const key_return: i32 = 0xd;
/// The sound proxy its check box's window plays (event_hooks[3]): the
/// interface's 13th, as the preferences' check boxes have it.
const check_box_sound: usize = 13;

pub(crate) fn screen<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a B {
	cx.ui.windows.part::<B>(id)
}

pub(crate) fn screen_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut B {
	cx.ui.windows.part_mut::<B>(id)
}

/// The text buffer (temp_str) made a label's text.
pub(crate) fn set_temp(cx: &mut UiCx<'_>, offset: u32) {
	cx.es.temp_str.data_mut()[0] = 0;
	let text = label_table::get(cx.gs, cx.es, offset)
		.unwrap_or_default()
		.to_vec();
	cx.es.temp_str.append(cstr::view(&text));
}

/// The event list's rows emptied, its selection, top row and lines none:
/// the name list's clear, which the original inlines or calls.
pub(crate) fn clear_rows(cx: &mut UiCx<'_>, id: WindowId) {
	let events = screen(cx, id).events.id;
	let base = cx.ui.windows.part_mut::<ListBoxBase>(events);
	base.rows.clear_names(cx.es);
	base.selected = 0;
	let list = cx.ui.windows.part_mut::<ListBox>(events);
	list.top = 0;
	list.lines = 0;
}

/// The log's first turn shown again, its events emptied, inlined or by
/// the clear's call (alike here), and the list's selection, top row and
/// lines none.
fn restart(cx: &mut UiCx<'_>, id: WindowId) {
	let turn = Replay::first_turn_caught_up(cx.gs, 0);
	screen_mut(cx, id).turn = turn;
	clear_rows(cx, id);
}

fn inside(cx: &UiCx<'_>, id: WindowId, rect: u32, x: i32, y: i32) -> bool {
	let r = &screen(cx, id).rects[rect as usize];
	x >= r.left && x <= r.right && y <= r.bottom && y >= r.top
}

fn refresh(cx: &mut UiCx<'_>, id: WindowId) {
	dispatch::refresh(cx, id);
}

fn sound(cx: &mut UiCx<'_>, s: u32) {
	play_sound_effect(&mut cx.rules(), s);
}

/// The turn shown's number.
fn turn_number(cx: &UiCx<'_>, id: WindowId) -> i32 {
	let turn = screen(cx, id).turn.expect("the replay shows a turn");
	cx.gs.replay_turns[turn].turn
}

/// The log's last turn's number, which the original asks before it reads
/// the turn shown's (0x0058d46a, 0x0058d4a7, 0x0058dcd8, 0x0058dd15): its
/// catch-up adds turns after the last, but changes none of the turns
/// before.
fn last_turn(cx: &mut UiCx<'_>) -> i32 {
	Replay::last_turn_number(cx.gs)
}

impl B {
	/// `void delete_instance(uint32_t)`, slot 0x0: its destructor
	/// (0x0058c630), and its storage freed for flag 1 (0x0058c610).
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		B::destruct(cx, id);
		if flags & 1 != 0 {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`: the same from the surface part's
	/// vtable (0x0058ff40, its slot 0xc).
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		B::delete_instance(cx, id, flags);
	}

	/// (0x0058c7d0) The screen shown at the end of a game: set up, its
	/// buttons' rectangles, opened and run.
	pub fn show(cx: &mut UiCx<'_>, id: WindowId) {
		B::set_up(cx, id);
		let mut rect = |k: u32, left: i32, top: i32, right: i32, bottom: i32| {
			screen_mut(cx, id).rects[k as usize] = UiRect {
				left,
				top,
				right,
				bottom,
			};
		};
		rect(B::back_rect, 0x180, 0x188, 0x1b4, 0x1a5);
		rect(B::stop_rect, 0x1cc, 0x188, 0x1f7, 0x1a5);
		rect(B::play_rect, 0x204, 0x188, 0x230, 0x1a5);
		rect(B::forward_rect, 0x25a, 0x188, 0x290, 0x1a5);
		rect(B::rewind_rect, 0x127, 0x188, 0x164, 0x1a5);
		rect(B::map_rect, 0x127, 0x8e, 0x2d1, 0x158);
		sound(cx, sound_open);
		window_open(cx, id, 0);
		let exit = screen(cx, id).exit.id;
		dispatch::open(cx, exit, 0);
		close_popups(cx, false);
		dispatch::run(cx, id, 0, None, None);
	}

	/// (0x0058c8f0) Its set-up: its window centred, its pictures read, its
	/// map view laid out, the log's first turn, the histograph's measures
	/// in its picker, its event list, check box and Exit button made. Its
	/// local surface, which the pictures are read into, is at the
	/// original's place below its exception registration.
	pub fn set_up(cx: &mut UiCx<'_>, id: WindowId) {
		let mut surface = Surface::new(cx);
		let left = (cx.gs.scenario.screen_width - 0x400) / 2;
		let top = (cx.gs.scenario.screen_height - 0x300) / 2;
		let s = screen_mut(cx, id);
		s.left = left;
		s.top = top;
		s.hovered = B::none;
		s.tipped = B::none;
		s.drawn = 0;
		s.closing = 0;
		let main = cx.ui.main_screen.id;
		Form::create(
			cx,
			id,
			left,
			top,
			0x400,
			0x300,
			None,
			0x20,
			Some(main),
			None,
			None,
		);
		let read = |cx: &mut UiCx<'_>, surface: &mut Surface, name: &[u8]| {
			let path = Scenario::resolve(&mut cx.rules(), name, true).to_vec();
			surface.read_pcx(cx, &path, None, 0, 0x100, 2);
		};
		let cut = |cx: &mut UiCx<'_>, surface: &Surface, sprite, x, y, w, h| {
			cut_from(cx, sprite, surface, x, y, w, h, 1, 1);
		};
		read(cx, &mut surface, str_replay_background.get());
		let background = screen(cx, id).background.0;
		cut(cx, &surface, background, 0, 0, 0x400, 0x300);
		surface.release_surface(cx.es);
		// The buttons' pictures: each button's column of the file, its
		// states a row each, 0x1e apart.
		read(cx, &mut surface, str_replay_nav.get());
		let buttons = screen(cx, id).buttons.map(|b| b.0);
		let mut y = 1;
		let mut row = 0;
		while y < 0x5b {
			cut(
				cx,
				&surface,
				buttons[(B::back_pictures + row) as usize],
				1,
				y,
				0x34,
				0x1d,
			);
			cut(
				cx,
				&surface,
				buttons[(B::play_pictures + row) as usize],
				0x36,
				y,
				0x2c,
				0x1d,
			);
			cut(
				cx,
				&surface,
				buttons[(B::stop_pictures + row) as usize],
				0x63,
				y,
				0x2b,
				0x1d,
			);
			cut(
				cx,
				&surface,
				buttons[(B::forward_pictures + row) as usize],
				0x8f,
				y,
				0x36,
				0x1d,
			);
			cut(
				cx,
				&surface,
				buttons[(B::rewind_pictures + row) as usize],
				0xc6,
				y,
				0x3d,
				0x1d,
			);
			y += 0x1e;
			row += 1;
		}
		// The progress bar's, the whole of its file.
		read(cx, &mut surface, str_replay_progressbar.get());
		let (mut width, mut height) = (0, 0);
		if let Some(image) = surface.jgl_surface {
			height = cx.es.jgl_state.surfaces[image].get_height() as i32;
			if let Some(again) = surface.jgl_surface {
				width = cx.es.jgl_state.surfaces[again].get_width() as i32;
			}
		}
		let progress = screen(cx, id).progress.0;
		cut(cx, &surface, progress, 0, 0, width, height);
		surface.release_surface(cx.es);
		// The buttons' rectangles (rect_set's right and bottom, the left
		// and top plus the size) and the map view's.
		let s = screen_mut(cx, id);
		s.rects[B::back_rect as usize] = UiRect {
			left: 0x180,
			top: 0x188,
			right: 0x1b4,
			bottom: 0x1a5,
		};
		for (k, x, y, w, h) in [
			(B::stop_rect, 0x1cc, 0x188, 0x2b, 0x1d),
			(B::play_rect, 0x204, 0x188, 0x2c, 0x1d),
			(B::forward_rect, 0x25a, 0x188, 0x36, 0x1d),
			(B::rewind_rect, 0x127, 0x188, 0x3d, 0x1d),
			(B::map_rect, 0x127, 0x8e, 0x1aa, 0xca),
		] {
			rect_set(&mut s.rects[k as usize], x, y, w, h);
		}
		MapView::lay_out(cx, id, 0x1aa, 0xca, 0);
		let s = screen_mut(cx, id);
		s.playing = 0;
		s.stepped_at = 0;
		let turn = Replay::first_turn_caught_up(cx.gs, 0);
		screen_mut(cx, id).turn = turn;
		let status = cx.ui.victory_status.id;
		VictoryStatus::set_up(cx, status, true);
		// The picker's drop list emptied, its selection, top row and lines
		// none.
		let picker = screen(cx, id).picker.picker;
		let drop = cx.ui.windows.pickers[picker].picker.drop_list.id;
		let base = cx.ui.windows.part_mut::<ListBoxBase>(drop);
		base.rows.clear_names(cx.es);
		base.selected = 0;
		let list = cx.ui.windows.part_mut::<ListBox>(drop);
		list.top = 0;
		list.lines = 0;
		// The histograph's measures, by their ids: the victory points only
		// under the rules that count them.
		let measure = |cx: &mut UiCx<'_>, offset: u32, measure_id: i32| {
			set_temp(cx, offset);
			let text = cx.es.temp_str.view().to_vec();
			Picker::add(cx, picker, Some(&text), measure_id);
		};
		measure(cx, labels::power, 1);
		measure(cx, labels::score, 2);
		measure(cx, labels::culture, 3);
		if cx.gs.game.flags & victory_point_rules != 0 {
			measure(cx, labels::victory_points, 4);
		}
		Picker::create(cx, picker, 0x182, 0x1b6, 0x64, 0x5a, Some(id), 0);
		let page = cx.ui.windows.part::<VictoryStatus>(status).page;
		Picker::select(cx, picker, page);
		let field = cx.ui.windows.pickers[picker].picker.field.id;
		let font = font_get(cx, 0xc, 0);
		let es = &*cx.es;
		cx.ui
			.windows
			.part_mut::<Form>(field)
			.surface
			.set_font(es, font, None, None, None);
		Picker::reset(cx, picker);
		screen_mut(cx, id).rows = 0;
		tooltip_hide(cx);
		draw_sprite(cx, background, SurfaceAt::Form(id), 0, 0, None);
		// The location check box, checked, of no text: "Show event
		// location" is drawn beside it (ReplayScreen::paint).
		let b = screen(cx, id).locate.id;
		CheckBoxState::reset_control(cx, b);
		list_part_set_bounds(cx, b, 0x217, 0x1b6, 0x10, 0x10, 0);
		CheckBoxState::set_text(cx, b, Some(str_none.get()), 0, 1);
		dispatch::attach_to(cx, b, Some(id), 0x217, 0x1b6, 0x1000120);
		dispatch::open(cx, b, 0);
		CheckBoxState::set_checked(cx, b, 1);
		dispatch::refresh(cx, b);
		let check_sound = cx.gs.interface_sounds[check_box_sound];
		cx.ui.windows.window_mut(b).event_hooks[3] = Some(check_sound);
		// The event list: rows of 0x14, black, the chosen row's fill a light
		// yellow (RGB555's: the original asks jgl's IsRGB565, slot 0xb4,
		// before each colour, which answers 0).
		let events = screen(cx, id).events.id;
		ListBox::clear(cx, events);
		list_part_set_bounds(cx, events, 0x212, 0x1d4, 0x140, 0xd0, 0);
		cx.ui.windows.part_mut::<ListBox>(events).selecting = 1;
		cx.ui.windows.part_mut::<ListBoxBase>(events).unknown_4c = 0x14;
		let (f1, f2, f3) = (
			font_get(cx, 0xe, 0),
			font_get(cx, 0xe, 0),
			font_get(cx, 0xe, 0),
		);
		list_part_set_fonts(cx, events, f3, f2, f1);
		let (black, none) = (0x8000_0000u32 as i32, 0xffff_ffffu32 as i32);
		list_set_normal_text_style(cx, events, black, none, 1, 1);
		list_set_selected_text_style(cx, events, black, none, 1, 1);
		list_set_alternate_text_style(cx, events, black, none, 1, 1);
		let list = cx.ui.windows.part_mut::<ListBox>(events);
		list.unknown_18 = black;
		list.row_color = 0x8000_7fdb;
		list.unknown_20 = 0;
		list.unknown_40 = 0;
		let base = cx.ui.windows.part_mut::<ListBoxBase>(events);
		base.unknown_b8 = 0;
		base.gap = 0;
		cx.ui.windows.window_mut(events).flags |= 0x80008;
		cx.ui.windows.part_mut::<ListBox>(events).unknown_44 = None;
		dispatch::attach_to(cx, events, Some(id), 0x212, 0x1d4, 0x20);
		dispatch::open(cx, events, 0);
		// The histograph's lines: opaque, a dark yellow (RGB555's, as
		// above), three pixels wide.
		let mut lines = std::mem::take(&mut cx.es.opengl_renderer);
		let form = &mut cx.ui.windows.part_mut::<Form>(id).surface;
		lines.init(cx.es, Some(form));
		lines.set_opacity(0xff);
		lines.set_color(0x8000_5960);
		lines.set_line_width(3);
		cx.es.opengl_renderer = lines;
		// The Exit button, the advisors' close button's pictures.
		let exit = screen(cx, id).exit.id;
		Button::create_button(cx, exit, None, 0, 0x3b8, 0x2ce, 0x48, 0x30, Some(id), 0);
		let images = cx.ui.advisor_close_sprites.map(Some);
		cx.ui.windows.part_mut::<Button>(exit).images = images;
		set_temp(cx, labels::exit_word);
		let tip = cx.es.temp_str.view().to_vec();
		Button::set_tooltip(cx, exit, Some(&tip));
		dispatch::close(cx, exit);
		surface.destruct(cx);
	}

	/// The mouse's move over its buttons (slot 0x6c): the button under it
	/// lit and its tip shown, where it changed. The tip's rectangle, whose
	/// address goes to the window's invalidate and its tip, is a local at
	/// the original's place.
	pub fn r#move(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		struct Tip {
			rect: u32,
			button: i32,
			label: u32,
		}
		const tips: [Tip; 5] = [
			Tip {
				rect: B::back_rect,
				button: B::back,
				label: labels::replay_back,
			},
			Tip {
				rect: B::stop_rect,
				button: B::stop,
				label: labels::replay_stop,
			},
			Tip {
				rect: B::play_rect,
				button: B::play,
				label: labels::replay_play,
			},
			Tip {
				rect: B::forward_rect,
				button: B::forward,
				label: labels::replay_forward,
			},
			Tip {
				rect: B::rewind_rect,
				button: B::rewind,
				label: labels::replay_rewind,
			},
		];
		let redraw = |cx: &mut UiCx<'_>| {
			let popup = screen(cx, id).popup_form.expect("the replay's popup form");
			if Window::shown(cx, popup) == 0 {
				refresh(cx, id);
			}
		};
		for t in &tips {
			if !inside(cx, id, t.rect, x, y) {
				continue;
			}
			let was = screen(cx, id).tipped;
			screen_mut(cx, id).hovered = t.button;
			if was == t.button {
				return;
			}
			screen_mut(cx, id).tipped = t.button;
			if feedback_on(cx.es) != 0 {
				feedback_play(str_mouseoverleft.get());
			}
			redraw(cx);
			let mut tip = UiRect {
				left: x,
				top: y - 0x14,
				right: 0,
				bottom: 0,
			};
			cx.es.temp_str.data_mut()[0] = 0;
			tip.right = x + 0x14;
			tip.bottom = y - 0xa;
			Window::invalidate(cx, id, &mut tip);
			let text = label_table::get(cx.gs, cx.es, t.label)
				.unwrap_or_default()
				.to_vec();
			cx.es.temp_str.assign(cstr::view(&text));
			let text = cx.es.temp_str.view().to_vec();
			Window::show_tip(cx, id, Some(&text), Some(&tip));
			return;
		}
		let was = screen(cx, id).tipped;
		screen_mut(cx, id).hovered = B::none;
		if was == B::none {
			return;
		}
		screen_mut(cx, id).tipped = B::none;
		redraw(cx);
		tooltip_hide(cx);
	}

	/// A release of the left button (slot 0x74) on a button: back one turn,
	/// stop, play, forward one turn, or rewind to the first.
	pub fn left_up(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		tooltip_hide(cx);
		let picker = screen(cx, id).picker.picker;
		Picker::close(cx, picker);
		if inside(cx, id, B::back_rect, x, y) {
			// Back one turn: the turn shown undone, and the turn before it
			// shown where it was drawn.
			screen_mut(cx, id).playing = 0;
			if screen(cx, id).turn.is_none() {
				restart(cx, id);
				if screen(cx, id).turn.is_none() {
					return sound(cx, sound_back);
				}
			}
			if screen(cx, id).popup_open != 0 {
				return sound(cx, sound_back);
			}
			if screen(cx, id).drawn == 0 {
				let turn = Replay::previous_turn(cx.gs);
				screen_mut(cx, id).turn = turn;
			}
			replay_undraw_turn(cx, id, 0);
			screen_mut(cx, id).drawn = 0;
			refresh(cx, id);
			return sound(cx, sound_back);
		}
		if inside(cx, id, B::stop_rect, x, y) {
			screen_mut(cx, id).playing = 0;
			refresh(cx, id);
			return sound(cx, sound_stop);
		}
		if inside(cx, id, B::play_rect, x, y) {
			let s = screen_mut(cx, id);
			s.playing = 1;
			s.stepped_at = civ3_core::timer::milliseconds();
			return sound(cx, sound_play);
		}
		if inside(cx, id, B::forward_rect, x, y) {
			// Forward one turn: the turn shown drawn, and the next one shown,
			// up to the log's last.
			screen_mut(cx, id).playing = 0;
			if screen(cx, id).turn.is_none() {
				restart(cx, id);
			}
			let last = last_turn(cx);
			if turn_number(cx, id) <= last && screen(cx, id).popup_open == 0 {
				if screen(cx, id).drawn == 0 {
					replay_draw_turn(cx, id);
				}
				screen_mut(cx, id).drawn = 1;
				let now_last = last_turn(cx);
				if turn_number(cx, id) < now_last {
					let turn = Replay::next_turn(cx.gs);
					let s = screen_mut(cx, id);
					s.turn = turn;
					s.drawn = 0;
				}
				refresh(cx, id);
			}
			return sound(cx, sound_play);
		}
		if !inside(cx, id, B::rewind_rect, x, y) {
			return;
		}
		// Rewind: every turn shown so far undone, back to the first, and the
		// events emptied.
		screen_mut(cx, id).playing = 0;
		while screen(cx, id).turn.is_some() {
			if screen(cx, id).drawn == 0 {
				let turn = Replay::previous_turn(cx.gs);
				screen_mut(cx, id).turn = turn;
			}
			screen_mut(cx, id).drawn = 0;
			replay_undraw_turn(cx, id, 1);
		}
		restart(cx, id);
		screen_mut(cx, id).rows = 0;
		refresh(cx, id);
		sound(cx, sound_back);
	}

	/// A key (slot 0x8c): Escape and Return close it, at the next tick. 1.
	pub fn on_key(cx: &mut UiCx<'_>, id: WindowId, character: i32, key: i32) -> u32 {
		let _ = character;
		if key == key_escape || key == key_return {
			screen_mut(cx, id).closing = 1;
		}
		1
	}

	/// A control's command (slot 0xd4): Exit closes it, at the next tick.
	pub fn command(cx: &mut UiCx<'_>, id: WindowId, button: i32) {
		if button == 0 {
			screen_mut(cx, id).closing = 1;
		}
	}

	/// Its timer (slot 0x118): play steps on each half second, stopped at
	/// the log's last turn, and a close asked for closes it, play stopped
	/// and the log's first turn shown again. 1.
	pub fn tick(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		let close = |cx: &mut UiCx<'_>| {
			screen_mut(cx, id).playing = 0;
			restart(cx, id);
			dispatch::end_modal(cx, id);
			dispatch::close(cx, id);
		};
		if screen(cx, id).playing != 0 && screen(cx, id).popup_open == 0 {
			if screen(cx, id).closing != 0 {
				close(cx);
				return 1;
			}
			if civ3_core::timer::milliseconds().wrapping_sub(screen(cx, id).stepped_at) > step_ms {
				// Play's step: the turn shown drawn and the next one shown,
				// play stopped at the log's last turn.
				tooltip_hide(cx);
				if screen(cx, id).turn.is_none() {
					restart(cx, id);
				} else {
					let last = last_turn(cx);
					if turn_number(cx, id) <= last {
						if screen(cx, id).drawn == 0 {
							replay_draw_turn(cx, id);
						} else {
							screen_mut(cx, id).playing = 0;
						}
						screen_mut(cx, id).drawn = 1;
						let now_last = last_turn(cx);
						if turn_number(cx, id) < now_last {
							let turn = Replay::next_turn(cx.gs);
							let s = screen_mut(cx, id);
							s.turn = turn;
							s.drawn = 0;
						}
						screen_mut(cx, id).stepped_at = civ3_core::timer::milliseconds();
						refresh(cx, id);
					} else {
						screen_mut(cx, id).playing = 0;
						refresh(cx, id);
					}
				}
			}
		}
		if screen(cx, id).closing != 0 {
			close(cx);
		}
		1
	}
}

/// (0x0058e530) Its picker's choice (the picker vtable's slot 8): the
/// histograph's measure kept where one is chosen, and the screen redrawn.
pub fn replay_picker_choose(cx: &mut UiCx<'_>, picker: PickerRef) {
	play_sound_effect(&mut cx.rules(), 0xf);
	let chosen = cx.ui.windows.pickers[picker].picker.chosen;
	if chosen == -1 {
		return;
	}
	let status = cx.ui.victory_status.id;
	cx.ui.windows.part_mut::<VictoryStatus>(status).page = chosen;
	let replay = cx.ui.replay_screen.id;
	window_refresh(cx, replay);
}
