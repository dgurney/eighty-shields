//! The victory status screen's set-up, show, slots and destructors
//! (`crate::victory_status`).

use civ3_engine::flc::Sprite;
use civ3_engine::pcx::Buffer;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_game::audio_policy::play_civ_sound;
use civ3_game::biq::unit_type::UnitPrototype;
use civ3_game::game::Game;
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::Leader;
use civ3_game::scenario::Scenario;
use civ3_game::score::HistographItemRef;
use civ3_game::state::GameState;
use civ3_game::unit::Unit;

use crate::controls::FlatButton;
use crate::controls::button_input::set_class;
use crate::controls::context_menu_items::window_dismiss;
use crate::controls::list_box::list_part_set_fonts;
use crate::controls::list_part::list_part_prepare;
use crate::controls::ui_styles::font_get;
use crate::controls::window::window_show;
use crate::dispatch;
use crate::engine::form::{GraphicWindow, SurfaceAt, Window};
use crate::engine::text::text_markup::SurfaceTextMarkup;
use crate::list_box::{ListBox, ListBoxBase};
use crate::picker::{ComboBox, ComboBoxClass, ComboBoxRef};
use crate::popup::popup_reset::close_popups;
use crate::scroll_bar::ScrollBar;
use crate::state::UiCx;
use crate::victory_status::{HistographComboBox, HistographView};
use crate::victory_status_text::{POINT_GAMES, label, label_text, shown};
use crate::windows::Held;

mod source_literals {
	pub const STR_HISTOGRAPH_TOP5: &[u8] = b"art\\histograph-top5_final.pcx";
	pub const STR_HISTOGRAPH_WIN5: &[u8] = b"art\\histograph-win5_final.pcx";
}

// The sounds of its keys and pickers (play_civ_sound's).
const SOUND_CLOSE: u32 = 0x15;
const SOUND_BUTTON: u32 = 1;
const SOUND_PICKER_OPEN: u32 = 0x27;
const SOUND_CHOICE: u32 = 0xf;
// The keys: Return and Escape close it, as do the function keys F1 to F11
// but F8, its own, which the screen it gives way to then takes (the show
// posts it again).
const KEY_RETURN: i32 = 0xd;
const KEY_ESCAPE: i32 = 0x1b;
const KEY_F1: i32 = 0x70;
const KEY_F8: i32 = 0x77;
const KEY_F11: i32 = 0x7a;

fn function_key(key: i32) -> bool {
	(KEY_F1..=KEY_F11).contains(&key) && key != KEY_F8
}

fn screen<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a HistographView {
	cx.ui.windows.part::<HistographView>(id)
}

fn screen_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut HistographView {
	cx.ui.windows.part_mut::<HistographView>(id)
}

fn close(cx: &mut UiCx<'_>, id: WindowId) {
	dispatch::hide(cx, id);
}

fn refresh(cx: &mut UiCx<'_>, id: WindowId) {
	dispatch::redraw(cx, id);
}

fn sound(cx: &mut UiCx<'_>, effect: u32) {
	play_civ_sound(&mut cx.rules(), effect);
}

/// The first of the screen's pickers, the pages'.
fn pages_picker(cx: &UiCx<'_>, id: WindowId) -> ComboBoxRef {
	screen(cx, id).pickers[0].picker
}

/// A picker's drop list, its list box.
fn drop_list(cx: &UiCx<'_>, picker: ComboBoxRef) -> WindowId {
	cx.ui.windows.pickers[picker].picker.list_box.id
}

/// The picker's class's fields.
fn picker_fields<'a>(cx: &'a UiCx<'_>, picker: ComboBoxRef) -> &'a HistographComboBox {
	match &cx.ui.windows.pickers[picker].class {
		ComboBoxClass::HistographComboBox(p) => p,
		_ => unreachable!("a victory status's picker"),
	}
}

fn picker_fields_mut<'a>(cx: &'a mut UiCx<'_>, picker: ComboBoxRef) -> &'a mut HistographComboBox {
	match &mut cx.ui.windows.pickers[picker].class {
		ComboBoxClass::HistographComboBox(p) => p,
		_ => unreachable!("a victory status's picker"),
	}
}

/// The range of the graph converted to the axis it now has, through the
/// history's turns from the first: each end the last turn's whose other
/// field (its year for turns, its turn for years) is not past it, the
/// second end's walk going on from the first's turn.
fn convert_range(cx: &mut UiCx<'_>, id: WindowId, first: Option<HistographItemRef>) {
	let gs: &GameState = cx.gs;
	let turns = &gs.history.turns.0;
	let mut t = first.expect("the history's first turn");
	let mut walk = |end: i32, to_turns: bool| {
		while let Some(next) = turns[t].next {
			let at = if to_turns {
				turns[next].year
			} else {
				turns[next].turn
			};
			if at > end {
				break;
			}
			t = next;
		}
		if to_turns {
			turns[t].turn
		} else {
			turns[t].year
		}
	};
	let (axis, from, to) = {
		let s = cx.ui.windows.part::<HistographView>(id);
		(s.axis, s.range_from, s.range_to)
	};
	let range = if axis == HistographView::TURNS {
		let from = walk(from, true);
		Some((from, walk(to, true)))
	} else if axis == HistographView::YEARS {
		let from = walk(from, false);
		Some((from, walk(to, false)))
	} else {
		None
	};
	if let Some((from, to)) = range {
		let screen = screen_mut(cx, id);
		screen.range_from = from;
		screen.range_to = to;
	}
}

/// The surface's jgl surface's width and height, its height asked first,
/// each 0 where it has none.
fn jgl_size(cx: &UiCx<'_>, surface: &Buffer) -> (u32, u32) {
	match surface.jgl_buffer {
		Some(jgl) => {
			let s = &cx.es.jgl_state.surfaces[jgl];
			(s.width(), s.height())
		}
		None => (0, 0),
	}
}

/// The label's width in the screen's surface's font.
fn width_of(cx: &mut UiCx<'_>, id: WindowId, offset: u32) -> i32 {
	let text = label_text(cx, offset);
	Buffer::text_width(cx, SurfaceAt::Form(id), text.as_deref()) as i32
}

impl HistographView {
	/// Its constructor: its form's and its members' (its two backgrounds,
	/// its scroll bar, its close button and its two pickers).
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		GraphicWindow::construct(cx, id);
		set_class(
			cx,
			id,
			civ3_base::vtable!(HISTOGRAPH_VIEW_VTABLE),
			civ3_base::vtable!(HISTOGRAPH_VIEW_PART_VTABLE),
		);
		let screen_data = screen(cx, id);
		let (status, histograph, bar, close, pickers) = (
			screen_data.status_art,
			screen_data.histograph_art,
			screen_data.scroll_bar.id,
			screen_data.close_button.id,
			screen_data.pickers,
		);
		for sprite in [status, histograph] {
			cx.es.sprites[sprite.0] = Sprite::new();
		}
		ScrollBar::construct(cx, bar);
		FlatButton::construct(cx, close);
		for picker in pickers {
			ComboBox::construct(cx, picker.picker);
			cx.ui.windows.pickers[picker.picker].picker.vtable =
				civ3_base::vtable!(HISTOGRAPH_COMBO_BOX_VTABLE);
		}
	}

	/// Its destructor: its members', the last first, then its form's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		set_class(
			cx,
			id,
			civ3_base::vtable!(HISTOGRAPH_VIEW_VTABLE),
			civ3_base::vtable!(HISTOGRAPH_VIEW_PART_VTABLE),
		);
		let screen_data = screen(cx, id);
		let (status, histograph, bar, close, pickers) = (
			screen_data.status_art,
			screen_data.histograph_art,
			screen_data.scroll_bar.id,
			screen_data.close_button.id,
			screen_data.pickers,
		);
		for picker in pickers.iter().rev() {
			cx.ui.windows.pickers[picker.picker].picker.vtable =
				civ3_base::vtable!(HISTOGRAPH_COMBO_BOX_VTABLE);
			ComboBox::destruct(cx, picker.picker);
		}
		FlatButton::destruct(cx, close);
		ScrollBar::destruct(cx, bar);
		for sprite in [histograph, status] {
			destruct_sprite(cx, sprite);
		}
		GraphicWindow::destruct(cx, id);
	}

	/// The screen made ready to show anew (0x00542e70): its first picker's
	/// list prepared and its field refreshed, its art released, the scroll
	/// at the top, the scroll bar reset where more players are listed than
	/// the ranking's rows, the form reset and its game-over mark cleared.
	pub fn close(cx: &mut UiCx<'_>, id: WindowId) {
		let picker = pages_picker(cx, id);
		let list = drop_list(cx, picker);
		list_part_prepare(cx, list);
		ComboBox::close(cx, picker);
		let (histograph, status) = (screen(cx, id).histograph_art, screen(cx, id).status_art);
		release_sprite(cx, histograph);
		release_sprite(cx, status);
		screen_mut(cx, id).scroll = 0;
		let mut listed = 0;
		for k in 1..Leader::COUNT {
			if cx.gs.history.players & (1 << k) == 0 {
				continue;
			}
			let all = !is_multiplayer(cx.gs) && Game::has_debug_bit(cx.gs, 4);
			let sp = cx.ui.screen_player() as u32;
			let contact = cx.gs.players[sp as usize].contact[k as usize];
			if all || screen(cx, id).game_over != 0 || k == sp || contact & Leader::HAS_CONTACT != 0
			{
				listed += 1;
			}
		}
		if listed > HistographView::RANKING_ROWS {
			let bar = screen(cx, id).scroll_bar.id;
			ScrollBar::reset_bar(cx, bar);
		}
		GraphicWindow::close(cx, id);
		screen_mut(cx, id).game_over = 0;
	}

	/// `void delete_instance(uint32_t)`, slot 0x0.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		HistographView::destruct(cx, id);
		if free {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`: the surface part's, the screen's.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		HistographView::delete_instance(cx, id, free);
	}

	/// A button pressed (0xd4): the close button closes it.
	pub fn command(cx: &mut UiCx<'_>, id: WindowId, button: i32) {
		if button != HistographView::CLOSE_ID {
			return;
		}
		sound(cx, SOUND_BUTTON);
		close(cx, id);
		HistographView::close(cx, id);
	}

	/// A key's raw press (0x90): the function keys but F8 close it.
	pub fn raw_key(cx: &mut UiCx<'_>, id: WindowId, key: i32) -> u32 {
		if function_key(key) {
			close(cx, id);
			HistographView::close(cx, id);
			screen_mut(cx, id).key_after = key as u32;
		}
		1
	}

	/// A key down (0x8c): Return and Escape close it, as do the function
	/// keys but F8, which it keeps for the main screen; M turns the graph's
	/// axis, S the page, T the real scores.
	pub fn on_key(cx: &mut UiCx<'_>, id: WindowId, character: i32, key: i32) -> u32 {
		if key == KEY_RETURN || key == KEY_ESCAPE {
			sound(cx, SOUND_CLOSE);
			close(cx, id);
			HistographView::close(cx, id);
			return 1;
		}
		if function_key(key) {
			close(cx, id);
			HistographView::close(cx, id);
			screen_mut(cx, id).key_after = key as u32;
			return 1;
		}
		let is = |c: u8| character == i32::from(c);
		match character {
			_ if is(b'M') || is(b'm') => {
				// The axis turns, where the scenario counts its time in years
				// (its time unit 0; otherwise the drawing alone).
				if cx.gs.scenario.game_setup.base_time_unit == 0 {
					let screen = screen_mut(cx, id);
					screen.axis = (screen.axis + 1) % 2;
					let first = cx.gs.history.first;
					convert_range(cx, id, first);
				}
				refresh(cx, id);
				1
			}
			_ if is(b'S') || is(b's') => {
				let pages = if cx.gs.game.flags & POINT_GAMES != 0 {
					5
				} else {
					4
				};
				let screen = screen_mut(cx, id);
				screen.page = (screen.page + 1) % pages;
				let page = screen.page;
				let picker = pages_picker(cx, id);
				ComboBox::set_selected_id(cx, picker, page);
				refresh(cx, id);
				1
			}
			_ if is(b't') => {
				let screen = screen_mut(cx, id);
				screen.turn_scores = u8::from(screen.turn_scores == 0);
				refresh(cx, id);
				1
			}
			_ => 0,
		}
	}

	/// The scroll bar dragged (0xe8).
	pub fn scroll_dragged(cx: &mut UiCx<'_>, id: WindowId, position: i32) {
		screen_mut(cx, id).scroll = position;
		refresh(cx, id);
	}

	/// The mouse's wheel (0x64): the ranking scrolled a row, where its
	/// scroll bar shows.
	pub fn wheel(cx: &mut UiCx<'_>, id: WindowId, delta: i32, x: i32, y: i32) {
		let _ = (x, y);
		let bar = screen(cx, id).scroll_bar.id;
		if Window::shown(cx, bar) == 0 {
			return;
		}
		let scroll = screen(cx, id).scroll;
		if delta > 0 {
			if scroll <= 0 {
				return;
			}
			screen_mut(cx, id).scroll -= 1;
		} else {
			if delta == 0 || scroll >= cx.ui.windows.part::<ScrollBar>(bar).maximum {
				return;
			}
			screen_mut(cx, id).scroll += 1;
		}
		let scroll = screen(cx, id).scroll;
		ScrollBar::set_position(cx, bar, scroll);
		refresh(cx, id);
	}

	/// Its set-up (0x005426c0): the two backgrounds loaded, the fonts (the
	/// graph's small where `small`, as the replay's screen asks), the first
	/// page, the pages' picker, the close button, and the scroll bar where
	/// more than 16 civilizations are listed.
	pub fn init(cx: &mut UiCx<'_>, id: WindowId, small: bool) {
		// The surface the backgrounds are read into, in the original's
		// frame.
		let mut surface = Buffer::new(cx);
		HistographView::set_up_with(cx, id, small, &mut surface);
		surface.destruct(cx);
	}

	fn set_up_with(cx: &mut UiCx<'_>, id: WindowId, small: bool, surface: &mut Buffer) {
		screen_mut(cx, id).turn_scores = 0;
		let (sw, sh) = (cx.gs.scenario.screen_width, cx.gs.scenario.screen_height);
		let mut rect = UiRect {
			left: 0,
			top: 0,
			right: sw,
			bottom: sh,
		};
		if GraphicWindow::set_rect(cx, id, Some(&mut rect), None, 0, None, None, None) != 0 {
			return;
		}
		let load = |cx: &mut UiCx<'_>, surface: &mut Buffer, name: &[u8], into: Held<Sprite>| {
			let (w, h) = (cx.gs.scenario.screen_width, cx.gs.scenario.screen_height);
			surface.init(cx, w as u32, h as u32, 0, 1, 0);
			let path = Scenario::resolve(&mut cx.rules(), name, true).to_vec();
			surface.load_pcx(cx, &path, None, 0, 0x100, 1);
			let (w, h) = jgl_size(cx, surface);
			let mut lent = std::mem::take(&mut cx.es.sprites[into.0]);
			lent.extract_private_palette(cx.es, Some(surface), 0, 0, w as i32, h as i32, 1, 1);
			cx.es.sprites[into.0] = lent;
			surface.close(cx.es);
		};
		let (histograph, status) = (screen(cx, id).histograph_art, screen(cx, id).status_art);
		load(
			cx,
			surface,
			source_literals::STR_HISTOGRAPH_TOP5,
			histograph,
		);
		load(cx, surface, source_literals::STR_HISTOGRAPH_WIN5, status);
		let art = &cx.es.sprites[histograph.0];
		let (art_width, art_height) = (art.width, art.height);
		let left = (cx.gs.scenario.screen_width - art_width) / 2;
		let top = (cx.gs.scenario.screen_height - art_height) / 2;
		let label_font = font_get(cx, 0xe, 1);
		let heading_font = font_get(cx, 0xe, 5);
		let title_font = font_get(cx, 0x18, 0);
		let text_font = font_get(cx, 0xc, 0);
		let graph_font = font_get(cx, if small { 8 } else { 10 }, 0);
		let screen_data = screen_mut(cx, id);
		screen_data.label_font = label_font;
		screen_data.heading_font = heading_font;
		screen_data.title_font = title_font;
		screen_data.text_font = text_font;
		screen_data.graph_font = graph_font;
		screen_data.axis = HistographView::TURNS;
		screen_data.page = HistographView::STATUS;
		crate::advisor_text::set_font(cx, SurfaceAt::Form(id), text_font);
		let picker_x = width_of(cx, id, label::SHOW) + left + 0xa0;

		// The pages' picker: its drop list emptied, then its choices.
		let picker = pages_picker(cx, id);
		let list = drop_list(cx, picker);
		cx.ui
			.windows
			.part_mut::<ListBoxBase>(list)
			.rows
			.clear_names(cx.es);
		let list_box = cx.ui.windows.part_mut::<ListBox>(list);
		list_box.part.selected = 0;
		list_box.top = 0;
		list_box.lines = 0;
		let add = |cx: &mut UiCx<'_>, text: u32, page: i32| {
			let text = label_text(cx, text);
			ComboBox::add_item(cx, picker, text.as_deref(), page);
		};
		add(cx, label::VICTORY_STATUS, HistographView::STATUS);
		if cx.gs.game.flags & POINT_GAMES != 0 {
			add(cx, label::VICTORY_POINTS, HistographView::VICTORY_POINTS);
		} else {
			add(cx, label::SCORE, HistographView::SCORE);
		}
		add(cx, label::POWER, HistographView::POWER);
		add(cx, label::CULTURE, HistographView::CULTURE);
		// Its width: the widest of its last three choices, 100 at least, as
		// the original's nested max measures them (each again where it is
		// taken).
		let power = |cx: &mut UiCx<'_>| {
			if width_of(cx, id, label::POWER) < 100 {
				100
			} else {
				width_of(cx, id, label::POWER)
			}
		};
		let score_or_culture = |cx: &mut UiCx<'_>| {
			let score = width_of(cx, id, label::SCORE);
			let culture = width_of(cx, id, label::CULTURE);
			width_of(
				cx,
				id,
				if score > culture {
					label::SCORE
				} else {
					label::CULTURE
				},
			)
		};
		let power_width = power(cx);
		let other_width = score_or_culture(cx);
		let most = if power_width > other_width {
			power(cx)
		} else {
			score_or_culture(cx)
		};
		let fields = picker_fields_mut(cx, picker);
		fields.which = 0;
		fields.screen = Some(id);
		ComboBox::init(
			cx,
			picker,
			picker_x,
			top + 0x29c,
			most + 0x19,
			(art_height - 0x29f) as u32,
			Some(id),
			0,
		);
		let graph_font = screen(cx, id).graph_font;
		list_part_set_fonts(cx, list, graph_font, None, None);
		let field = cx.ui.windows.pickers[picker].picker.top_bar.id;
		crate::advisor_text::set_font(cx, SurfaceAt::Form(field), graph_font);
		let page = screen(cx, id).page;
		ComboBox::set_selected_id(cx, picker, page);
		// The drop list's cursor on the row of the page, as the original
		// inlines its seek, and that row's id the page.
		let rows = &mut cx.ui.windows.part_mut::<ListBoxBase>(list).rows;
		if rows.list.first.is_some() {
			rows.list.cursor = rows.list.first;
			rows.list.index = 0;
			for _ in 0..rows.list.count {
				let at = rows.list.cursor.expect("a list's cursor");
				if cx.es.name_nodes[at].id == page {
					break;
				}
				rows.list.index += 1;
				rows.list.cursor = cx.es.name_nodes[at].next;
			}
		}
		if rows.list.first.is_some()
			&& let Some(at) = rows.list.cursor
		{
			cx.es.name_nodes[at].id = page;
		}
		ComboBox::show(cx, picker);

		// The close button, over the exit box's picture.
		let (bx, by) = (left + 0x3b8, top + 0x2ce);
		let exit_box = cx.ui.exit_box_sprite;
		crate::art_loader::draw_sprite(
			cx,
			exit_box,
			SurfaceAt::Form(id),
			bx as u32,
			by as u32,
			None,
		);
		let close_button = screen(cx, id).close_button.id;
		FlatButton::create_button(
			cx,
			close_button,
			None,
			HistographView::CLOSE_ID,
			bx,
			by,
			0x48,
			0x30,
			Some(id),
			0,
		);
		let sprites = cx.ui.advisor_close_sprites;
		cx.ui.windows.part_mut::<FlatButton>(close_button).images = sprites.map(Some);
		cx.es.temp_str.data_mut()[0] = 0;
		if let Some(text) = label_text(cx, label::EXIT) {
			cx.es.temp_append(&text);
		}
		let tip = cx.es.temp_str.view().to_vec();
		FlatButton::set_bubble_text(cx, close_button, Some(&tip));
		dispatch::hide(cx, close_button);

		// The scroll bar, where the ranking lists more than its rows.
		screen_mut(cx, id).scroll = 0;
		let mut listed = 0;
		for player in 1..Leader::COUNT as i32 {
			if cx.gs.history.players & civ3_base::x86::bit(player) != 0 && shown(cx, id, player) {
				listed += 1;
			}
		}
		if listed > HistographView::RANKING_ROWS {
			let bar = screen(cx, id).scroll_bar.id;
			ScrollBar::create(
				cx,
				bar,
				left + 0x3b0,
				top + 0x74,
				0x14,
				0xec,
				Some(id),
				0,
				0,
			);
			ScrollBar::set_range(cx, bar, 0, listed - HistographView::RANKING_ROWS);
			let scroll = screen(cx, id).scroll;
			ScrollBar::set_position(cx, bar, scroll);
			dispatch::show(cx, bar, 0);
			cx.ui.victory_status_scrolls = 1;
			dispatch::hide(cx, bar);
		} else {
			cx.ui.victory_status_scrolls = 0;
		}
	}

	/// The screen shown (0x00545eb0), from the main screen's F8, the game's
	/// end and the network's keys: the network's right-click menu
	/// dismissed, the set up, the history's cities ranked, the graph
	/// spanning the history, the modal run; a function key that closed it
	/// posted again for the main screen.
	pub fn show(cx: &mut UiCx<'_>, id: WindowId) {
		let menu = cx.ui.right_click_menu.id;
		if is_multiplayer(cx.gs) && Window::shown(cx, menu) != 0 {
			window_dismiss(cx, menu);
		}
		let game_over = cx.gs.game.end_kind != Game::END_NONE;
		let screen_data = screen_mut(cx, id);
		screen_data.key_after = 0;
		screen_data.game_over = u8::from(game_over);
		HistographView::init(cx, id, false);
		civ3_game::score::Histograph::update_cities(cx.gs);
		sound(cx, SOUND_CLOSE);
		let h = &cx.gs.history;
		let turns = &h.turns.0;
		let (first, last) = (
			h.first.expect("the history's first turn"),
			h.last.expect("the history's last turn"),
		);
		let range = if screen(cx, id).axis == HistographView::TURNS {
			(turns[first].turn, turns[last].turn)
		} else {
			(turns[first].year, turns[last].year)
		};
		let screen_data = screen_mut(cx, id);
		screen_data.range_from = range.0;
		screen_data.range_to = range.1;
		window_show(cx, id, 0);
		let close_button = screen(cx, id).close_button.id;
		dispatch::show(cx, close_button, 0);
		close_popups(cx, false);
		dispatch::set_modal(cx, id, 0, None, None);
		let key = screen(cx, id).key_after;
		if key != 0 {
			civ3_window::post_key_down(key);
			screen_mut(cx, id).key_after = 0;
		}
	}
}

impl HistographComboBox {
	/// Its slot 0, opened: the pages' picker closes the axis's, which
	/// nothing makes.
	pub fn open_picker(cx: &mut UiCx<'_>, picker: ComboBoxRef) {
		let fields = picker_fields(cx, picker);
		if fields.which == 0 {
			let screen = fields
				.screen
				.expect("the set-up gives the pages' picker its screen");
			let other = cx.ui.windows.part::<HistographView>(screen).pickers[1].picker;
			ComboBox::hide_list_box(cx, other);
		}
		sound(cx, SOUND_PICKER_OPEN);
		ComboBox::show_list_box(cx, picker);
	}

	/// Its slot 8, a choice taken: the pages' sets the page, the axis's the
	/// axis.
	pub fn choice_changed(cx: &mut UiCx<'_>, picker: ComboBoxRef) {
		let fields = picker_fields(cx, picker);
		let (screen, which) = (fields.screen, fields.which);
		let screen = screen.expect("the set-up gives the pages' picker its screen");
		let first = cx.gs.history.first;
		let chosen = cx.ui.windows.pickers[picker].picker.selected_id;
		if which == 0 {
			screen_mut(cx, screen).page = chosen;
		} else if which == 1 {
			screen_mut(cx, screen).axis = chosen;
			convert_range(cx, screen, first);
		}
		sound(cx, SOUND_CHOICE);
		ComboBox::show(cx, picker);
		refresh(cx, screen);
	}
}

/// A sprite of the screen's released.
fn release_sprite(cx: &mut UiCx<'_>, sprite: Held<Sprite>) {
	let mut lent = std::mem::take(&mut cx.es.sprites[sprite.0]);
	lent.close(cx.es);
	cx.es.sprites[sprite.0] = lent;
}

fn destruct_sprite(cx: &mut UiCx<'_>, sprite: Held<Sprite>) {
	let mut lent = std::mem::take(&mut cx.es.sprites[sprite.0]);
	lent.destruct(cx.es);
	cx.es.sprites[sprite.0] = lent;
}

/// The player's units with the king's ability (UnitPrototype::king), which a
/// regicide game counts.
pub fn count_kings(gs: &GameState, player: i32) -> i32 {
	let id = gs.players[player as usize].id;
	let mut kings = 0;
	for k in 0..=gs.unit_list.last {
		if let Some(u) = gs.unit_list.object(k)
			&& gs.units[u].owner == id
			&& Unit::has_ability(gs, u, UnitPrototype::KING as i32)
		{
			kings += 1;
		}
	}
	kings
}
