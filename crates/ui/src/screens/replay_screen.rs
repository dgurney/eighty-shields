//! The replay screen (`crate::replay_screen`): its deleting destructors,
//! its showing and set-up, and its slots of input and time.

use crate::engine::auto_sound::event;
use civ3_base::literals::source::STR_NONE;
use civ3_base::text::cstr;
use civ3_engine::graphics::drawing_helpers::rect_set;
use civ3_engine::pcx::Buffer;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_game::audio_policy::play_civ_sound;
use civ3_game::labels;
use civ3_game::replay::ReplaySystem;
use civ3_game::scenario::Scenario;
use civ3_game::state::labels as label_table;

use crate::art_loader::{cut_from, draw_sprite};
use crate::check_box::CheckBoxState;
use crate::controls::FlatButton;
use crate::controls::list_box::{
	list_part_set_fonts, list_set_alternate_text_style, list_set_normal_text_style,
	list_set_selected_text_style,
};
use crate::controls::list_part::list_part_set_bounds;
use crate::controls::ui_styles::font_get;
use crate::controls::window::{window_redraw, window_show};
use crate::dispatch;
use crate::engine::form::{GraphicWindow, SurfaceAt, Window};
use crate::engine::window::window_tooltip::tooltip_hide;
use crate::list_box::{ListBox, ListBoxBase};
use crate::map_view::MiniMap;
use crate::picker::{ComboBox, ComboBoxRef};
use crate::popup::popup_reset::close_popups;
use crate::replay_screen::ReplayScreen;
use crate::screens::replay_draw::{play_turn_forward, play_turn_reverse};
use crate::state::UiCx;
use crate::victory_status::HistographView;

mod source_literals {
	pub const STR_REPLAY_BACKGROUND: &[u8] = b"art\\Replay\\replay_background.pcx";
	pub const STR_REPLAY_NAV: &[u8] = b"art\\Replay\\replay_nav.pcx";
	pub const STR_REPLAY_PROGRESSBAR: &[u8] = b"art\\Replay\\replay_progressbar.pcx";
}
use source_literals::*;

/// The game's rules that count victory points (Game::flags), under which
/// the histograph also offers them (`civ3_game::score`'s HistographItem).
const VICTORY_POINT_RULES: u32 = 0x26000;
// The sounds the buttons play (play_civ_sound's): back and rewind's,
// stop's, play and forward's, the screen's opening.
const SOUND_BACK: u32 = 0x1f;
const SOUND_STOP: u32 = 0x1b;
const SOUND_PLAY: u32 = 0x20;
const SOUND_OPEN: u32 = 0x15;
/// The milliseconds between play's steps.
const STEP_MS: u32 = 500;
// The keys that close it.
const KEY_ESCAPE: i32 = 0x1b;
const KEY_RETURN: i32 = 0xd;
/// The sound proxy its check box's window plays (event_hooks[event::LEFT_CLICK]): the
/// interface's 13th, as the preferences' check boxes have it.
const CHECK_BOX_SOUND: usize = 13;

pub(crate) fn screen<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a ReplayScreen {
	cx.ui.windows.part::<ReplayScreen>(id)
}

pub(crate) fn screen_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut ReplayScreen {
	cx.ui.windows.part_mut::<ReplayScreen>(id)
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
	let turn = ReplaySystem::first_turn_caught_up(cx.gs);
	screen_mut(cx, id).turn = turn;
	clear_rows(cx, id);
}

fn inside(cx: &UiCx<'_>, id: WindowId, rect: u32, x: i32, y: i32) -> bool {
	let screen_data = &screen(cx, id).rects[rect as usize];
	x >= screen_data.left
		&& x <= screen_data.right
		&& y <= screen_data.bottom
		&& y >= screen_data.top
}

fn refresh(cx: &mut UiCx<'_>, id: WindowId) {
	dispatch::redraw(cx, id);
}

fn sound(cx: &mut UiCx<'_>, s: u32) {
	play_civ_sound(&mut cx.rules(), s);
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
	ReplaySystem::final_turn_number(cx.gs)
}

impl ReplayScreen {
	/// `void delete_instance(uint32_t)`, slot 0x0: its destructor
	/// (0x0058c630), and its storage freed where `free` (0x0058c610).
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		ReplayScreen::destruct(cx, id);
		if free {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`: the same from the surface part's
	/// vtable (0x0058ff40, its slot 0xc).
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		ReplayScreen::delete_instance(cx, id, free);
	}

	/// (0x0058c7d0) The screen shown at the end of a game: set up, its
	/// buttons' rectangles, opened and run.
	pub fn show(cx: &mut UiCx<'_>, id: WindowId) {
		ReplayScreen::init(cx, id);
		let mut rect = |k: u32, left: i32, top: i32, right: i32, bottom: i32| {
			screen_mut(cx, id).rects[k as usize] = UiRect {
				left,
				top,
				right,
				bottom,
			};
		};
		rect(ReplayScreen::BACK_RECT, 0x180, 0x188, 0x1b4, 0x1a5);
		rect(ReplayScreen::STOP_RECT, 0x1cc, 0x188, 0x1f7, 0x1a5);
		rect(ReplayScreen::PLAY_RECT, 0x204, 0x188, 0x230, 0x1a5);
		rect(ReplayScreen::FORWARD_RECT, 0x25a, 0x188, 0x290, 0x1a5);
		rect(ReplayScreen::REWIND_RECT, 0x127, 0x188, 0x164, 0x1a5);
		rect(ReplayScreen::MAP_RECT, 0x127, 0x8e, 0x2d1, 0x158);
		sound(cx, SOUND_OPEN);
		window_show(cx, id, 0);
		let exit = screen(cx, id).exit.id;
		dispatch::show(cx, exit, 0);
		close_popups(cx, false);
		dispatch::set_modal(cx, id, 0, None, None);
	}

	/// (0x0058c8f0) Its set-up: its window centred, its pictures read, its
	/// map view laid out, the log's first turn, the histograph's measures
	/// in its picker, its event list, check box and Exit button made. Its
	/// local surface, which the pictures are read into, is at the
	/// original's place below its exception registration.
	pub fn init(cx: &mut UiCx<'_>, id: WindowId) {
		let mut surface = Buffer::new(cx);
		let left = (cx.gs.scenario.screen_width - 0x400) / 2;
		let top = (cx.gs.scenario.screen_height - 0x300) / 2;
		let screen_data = screen_mut(cx, id);
		screen_data.left = left;
		screen_data.top = top;
		screen_data.hovered = ReplayScreen::NONE;
		screen_data.tipped = ReplayScreen::NONE;
		screen_data.drawn = 0;
		screen_data.closing = 0;
		let main = cx.ui.console.id;
		GraphicWindow::init(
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
		let read = |cx: &mut UiCx<'_>, surface: &mut Buffer, name: &[u8]| {
			let path = Scenario::resolve(&mut cx.rules(), name, true).to_vec();
			surface.load_pcx(cx, &path, None, 0, 0x100, 2);
		};
		let cut = |cx: &mut UiCx<'_>, surface: &Buffer, sprite, x, y, w, h| {
			cut_from(cx, sprite, surface, x, y, w, h, 1, 1);
		};
		read(cx, &mut surface, STR_REPLAY_BACKGROUND);
		let background = screen(cx, id).background.0;
		cut(cx, &surface, background, 0, 0, 0x400, 0x300);
		surface.close(cx.es);
		// The buttons' pictures: each button's column of the file, its
		// states a row each, 0x1e apart.
		read(cx, &mut surface, STR_REPLAY_NAV);
		let buttons = screen(cx, id).buttons.map(|b| b.0);
		let mut y = 1;
		let mut row = 0;
		while y < 0x5b {
			cut(
				cx,
				&surface,
				buttons[(ReplayScreen::BACK_PICTURES + row) as usize],
				1,
				y,
				0x34,
				0x1d,
			);
			cut(
				cx,
				&surface,
				buttons[(ReplayScreen::PLAY_PICTURES + row) as usize],
				0x36,
				y,
				0x2c,
				0x1d,
			);
			cut(
				cx,
				&surface,
				buttons[(ReplayScreen::STOP_PICTURES + row) as usize],
				0x63,
				y,
				0x2b,
				0x1d,
			);
			cut(
				cx,
				&surface,
				buttons[(ReplayScreen::FORWARD_PICTURES + row) as usize],
				0x8f,
				y,
				0x36,
				0x1d,
			);
			cut(
				cx,
				&surface,
				buttons[(ReplayScreen::REWIND_PICTURES + row) as usize],
				0xc6,
				y,
				0x3d,
				0x1d,
			);
			y += 0x1e;
			row += 1;
		}
		// The progress bar's, the whole of its file.
		read(cx, &mut surface, STR_REPLAY_PROGRESSBAR);
		let (mut width, mut height) = (0, 0);
		if let Some(image) = surface.jgl_buffer {
			height = cx.es.jgl_state.surfaces[image].height() as i32;
			if let Some(again) = surface.jgl_buffer {
				width = cx.es.jgl_state.surfaces[again].width() as i32;
			}
		}
		let progress = screen(cx, id).progress.0;
		cut(cx, &surface, progress, 0, 0, width, height);
		surface.close(cx.es);
		// The buttons' rectangles (rect_set's right and bottom, the left
		// and top plus the size) and the map view's.
		let screen_data = screen_mut(cx, id);
		screen_data.rects[ReplayScreen::BACK_RECT as usize] = UiRect {
			left: 0x180,
			top: 0x188,
			right: 0x1b4,
			bottom: 0x1a5,
		};
		for (k, x, y, w, h) in [
			(ReplayScreen::STOP_RECT, 0x1cc, 0x188, 0x2b, 0x1d),
			(ReplayScreen::PLAY_RECT, 0x204, 0x188, 0x2c, 0x1d),
			(ReplayScreen::FORWARD_RECT, 0x25a, 0x188, 0x36, 0x1d),
			(ReplayScreen::REWIND_RECT, 0x127, 0x188, 0x3d, 0x1d),
			(ReplayScreen::MAP_RECT, 0x127, 0x8e, 0x1aa, 0xca),
		] {
			rect_set(&mut screen_data.rects[k as usize], x, y, w, h);
		}
		MiniMap::init(cx, id, 0x1aa, 0xca, 0);
		let screen_data = screen_mut(cx, id);
		screen_data.playing = 0;
		screen_data.stepped_at = 0;
		let turn = ReplaySystem::first_turn_caught_up(cx.gs);
		screen_mut(cx, id).turn = turn;
		let status = cx.ui.histograph_view.id;
		HistographView::init(cx, status, true);
		// The picker's drop list emptied, its selection, top row and lines
		// none.
		let picker = screen(cx, id).picker.picker;
		let drop = cx.ui.windows.pickers[picker].picker.list_box.id;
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
			ComboBox::add_item(cx, picker, Some(&text), measure_id);
		};
		measure(cx, labels::POWER, 1);
		measure(cx, labels::SCORE, 2);
		measure(cx, labels::CULTURE, 3);
		if cx.gs.game.flags & VICTORY_POINT_RULES != 0 {
			measure(cx, labels::VICTORY_POINTS, 4);
		}
		ComboBox::init(cx, picker, 0x182, 0x1b6, 0x64, 0x5a, Some(id), 0);
		let page = cx.ui.windows.part::<HistographView>(status).page;
		ComboBox::set_selected_id(cx, picker, page);
		let field = cx.ui.windows.pickers[picker].picker.top_bar.id;
		let font = font_get(cx, 0xc, 0);
		let es = &*cx.es;
		cx.ui
			.windows
			.part_mut::<GraphicWindow>(field)
			.surface
			.set_font(es, font, None, None, None);
		ComboBox::show(cx, picker);
		screen_mut(cx, id).rows = 0;
		tooltip_hide(cx);
		draw_sprite(cx, background, SurfaceAt::Form(id), 0, 0, None);
		// The location check box, checked, of no text: "Show event
		// location" is drawn beside it (ReplayScreen::paint).
		let b = screen(cx, id).locate.id;
		CheckBoxState::close(cx, b);
		list_part_set_bounds(cx, b, 0x217, 0x1b6, 0x10, 0x10, 0);
		CheckBoxState::add_item(cx, b, Some(STR_NONE), 0, 1);
		dispatch::attach_to(cx, b, Some(id), 0x217, 0x1b6, 0x1000120);
		dispatch::show(cx, b, 0);
		CheckBoxState::set_state_flags(cx, b, 1);
		dispatch::redraw(cx, b);
		let check_sound = cx.gs.interface_sounds[CHECK_BOX_SOUND];
		cx.ui.windows.window_mut(b).event_hooks[event::LEFT_CLICK] = Some(check_sound);
		// The event list: rows of 0x14, black, the chosen row's fill a light
		// yellow (RGB555's: the original asks `JGLSys::screen_mask`, slot 0xb4,
		// before each colour, which answers 0).
		let events = screen(cx, id).events.id;
		ListBox::close(cx, events);
		list_part_set_bounds(cx, events, 0x212, 0x1d4, 0x140, 0xd0, 0);
		cx.ui.windows.part_mut::<ListBox>(events).selecting = 1;
		cx.ui
			.windows
			.part_mut::<ListBoxBase>(events)
			.fixed_row_height = 0x14;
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
		list.selected_text = black;
		list.row_color = 0x8000_7fdb;
		list.selected_tint_percent = 0;
		list.selected_frame_width = 0;
		let base = cx.ui.windows.part_mut::<ListBoxBase>(events);
		base.frame_width = 0;
		base.gap = 0;
		cx.ui.windows.window_mut(events).flags |= 0x80008;
		cx.ui.windows.part_mut::<ListBox>(events).hover_sound = None;
		dispatch::attach_to(cx, events, Some(id), 0x212, 0x1d4, 0x20);
		dispatch::show(cx, events, 0);
		// The histograph's lines: opaque, a dark yellow (RGB555's, as
		// above), three pixels wide.
		let mut lines = std::mem::take(&mut cx.es.opengl_renderer);
		let form = &mut cx.ui.windows.part_mut::<GraphicWindow>(id).surface;
		lines.set_draw_surface(cx.es, Some(form));
		lines.set_line_alpha(0xff);
		lines.set_line_color(0x8000_5960);
		lines.set_line_width(3);
		cx.es.opengl_renderer = lines;
		// The Exit button, the advisors' close button's pictures.
		let exit = screen(cx, id).exit.id;
		FlatButton::create_button(cx, exit, None, 0, 0x3b8, 0x2ce, 0x48, 0x30, Some(id), 0);
		let images = cx.ui.advisor_close_sprites.map(Some);
		cx.ui.windows.part_mut::<FlatButton>(exit).images = images;
		set_temp(cx, labels::EXIT_WORD);
		let tip = cx.es.temp_str.view().to_vec();
		FlatButton::set_bubble_text(cx, exit, Some(&tip));
		dispatch::hide(cx, exit);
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
		const TIPS: [Tip; 5] = [
			Tip {
				rect: ReplayScreen::BACK_RECT,
				button: ReplayScreen::BACK,
				label: labels::REPLAY_BACK,
			},
			Tip {
				rect: ReplayScreen::STOP_RECT,
				button: ReplayScreen::STOP,
				label: labels::REPLAY_STOP,
			},
			Tip {
				rect: ReplayScreen::PLAY_RECT,
				button: ReplayScreen::PLAY,
				label: labels::REPLAY_PLAY,
			},
			Tip {
				rect: ReplayScreen::FORWARD_RECT,
				button: ReplayScreen::FORWARD,
				label: labels::REPLAY_FORWARD,
			},
			Tip {
				rect: ReplayScreen::REWIND_RECT,
				button: ReplayScreen::REWIND,
				label: labels::REPLAY_REWIND,
			},
		];
		let redraw = |cx: &mut UiCx<'_>| {
			let popup = screen(cx, id).popup_form.expect("the replay's popup form");
			if Window::shown(cx, popup) == 0 {
				refresh(cx, id);
			}
		};
		for t in &TIPS {
			if !inside(cx, id, t.rect, x, y) {
				continue;
			}
			let was = screen(cx, id).tipped;
			screen_mut(cx, id).hovered = t.button;
			if was == t.button {
				return;
			}
			screen_mut(cx, id).tipped = t.button;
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
		screen_mut(cx, id).hovered = ReplayScreen::NONE;
		if was == ReplayScreen::NONE {
			return;
		}
		screen_mut(cx, id).tipped = ReplayScreen::NONE;
		redraw(cx);
		tooltip_hide(cx);
	}

	/// A release of the left button (slot 0x74) on a button: back one turn,
	/// stop, play, forward one turn, or rewind to the first.
	pub fn left_up(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		tooltip_hide(cx);
		let picker = screen(cx, id).picker.picker;
		ComboBox::hide_list_box(cx, picker);
		if inside(cx, id, ReplayScreen::BACK_RECT, x, y) {
			// Back one turn: the turn shown undone, and the turn before it
			// shown where it was drawn.
			screen_mut(cx, id).playing = 0;
			if screen(cx, id).turn.is_none() {
				restart(cx, id);
				if screen(cx, id).turn.is_none() {
					return sound(cx, SOUND_BACK);
				}
			}
			if screen(cx, id).popup_open != 0 {
				return sound(cx, SOUND_BACK);
			}
			if screen(cx, id).drawn == 0 {
				let turn = ReplaySystem::retreat_turn(cx.gs);
				screen_mut(cx, id).turn = turn;
			}
			play_turn_reverse(cx, id, 0);
			screen_mut(cx, id).drawn = 0;
			refresh(cx, id);
			return sound(cx, SOUND_BACK);
		}
		if inside(cx, id, ReplayScreen::STOP_RECT, x, y) {
			screen_mut(cx, id).playing = 0;
			refresh(cx, id);
			return sound(cx, SOUND_STOP);
		}
		if inside(cx, id, ReplayScreen::PLAY_RECT, x, y) {
			let screen_data = screen_mut(cx, id);
			screen_data.playing = 1;
			screen_data.stepped_at = civ3_core::timer::milliseconds();
			return sound(cx, SOUND_PLAY);
		}
		if inside(cx, id, ReplayScreen::FORWARD_RECT, x, y) {
			// Forward one turn: the turn shown drawn, and the next one shown,
			// up to the log's last.
			screen_mut(cx, id).playing = 0;
			if screen(cx, id).turn.is_none() {
				restart(cx, id);
			}
			let last = last_turn(cx);
			if turn_number(cx, id) <= last && screen(cx, id).popup_open == 0 {
				if screen(cx, id).drawn == 0 {
					play_turn_forward(cx, id);
				}
				screen_mut(cx, id).drawn = 1;
				let now_last = last_turn(cx);
				if turn_number(cx, id) < now_last {
					let turn = ReplaySystem::advance_turn(cx.gs);
					let screen_data = screen_mut(cx, id);
					screen_data.turn = turn;
					screen_data.drawn = 0;
				}
				refresh(cx, id);
			}
			return sound(cx, SOUND_PLAY);
		}
		if !inside(cx, id, ReplayScreen::REWIND_RECT, x, y) {
			return;
		}
		// Rewind: every turn shown so far undone, back to the first, and the
		// events emptied.
		screen_mut(cx, id).playing = 0;
		while screen(cx, id).turn.is_some() {
			if screen(cx, id).drawn == 0 {
				let turn = ReplaySystem::retreat_turn(cx.gs);
				screen_mut(cx, id).turn = turn;
			}
			screen_mut(cx, id).drawn = 0;
			play_turn_reverse(cx, id, 1);
		}
		restart(cx, id);
		screen_mut(cx, id).rows = 0;
		refresh(cx, id);
		sound(cx, SOUND_BACK);
	}

	/// A key (slot 0x8c): Escape and Return close it, at the next tick. 1.
	pub fn on_key(cx: &mut UiCx<'_>, id: WindowId, key: i32) -> u32 {
		if key == KEY_ESCAPE || key == KEY_RETURN {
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
		// Event markers pump input while a turn is walking the log. A
		// rewind must not move its cursor out from under that walk.
		if let Some(phone) = &mut cx.ui.phone {
			let f = cx.ui.windows.part::<ReplayScreen>(id);
			if f.popup_open != 0 {
				return 1;
			}
			if f.closing == 0
				&& let Some(button) = phone.end.replay_request.take()
			{
				crate::phone::seek_replay(cx, id, button);
				return 1;
			}
		}
		let close = |cx: &mut UiCx<'_>| {
			screen_mut(cx, id).playing = 0;
			restart(cx, id);
			dispatch::release_modal(cx, id);
			dispatch::hide(cx, id);
		};
		if screen(cx, id).playing != 0 && screen(cx, id).popup_open == 0 {
			if screen(cx, id).closing != 0 {
				close(cx);
				return 1;
			}
			if civ3_core::timer::milliseconds().wrapping_sub(screen(cx, id).stepped_at) > STEP_MS {
				// Play's step: the turn shown drawn and the next one shown,
				// play stopped at the log's last turn.
				tooltip_hide(cx);
				if screen(cx, id).turn.is_none() {
					restart(cx, id);
				} else {
					let last = last_turn(cx);
					if turn_number(cx, id) <= last {
						if screen(cx, id).drawn == 0 {
							play_turn_forward(cx, id);
						} else {
							screen_mut(cx, id).playing = 0;
						}
						screen_mut(cx, id).drawn = 1;
						let now_last = last_turn(cx);
						if turn_number(cx, id) < now_last {
							let turn = ReplaySystem::advance_turn(cx.gs);
							let screen_data = screen_mut(cx, id);
							screen_data.turn = turn;
							screen_data.drawn = 0;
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
pub fn replay_picker_choose(cx: &mut UiCx<'_>, picker: ComboBoxRef) {
	play_civ_sound(&mut cx.rules(), 0xf);
	let chosen = cx.ui.windows.pickers[picker].picker.selected_id;
	if chosen == -1 {
		return;
	}
	let status = cx.ui.histograph_view.id;
	cx.ui.windows.part_mut::<HistographView>(status).page = chosen;
	let replay = cx.ui.replay_screen.id;
	window_redraw(cx, replay);
}
