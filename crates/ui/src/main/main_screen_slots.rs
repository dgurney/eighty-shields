//! The main screen's small methods and slots, its deleting destructor,
//! the mouse wheel's scroll, the end of a mode, the zoom's toggle, the
//! Tab key's voice, the ambient sound's timer, the right-click menu's
//! scroll by its More item, and the destructors of two popups nothing
//! shows.

use civ3_base::literals::source as literals;
use civ3_engine::audio::SoundProxy;
use civ3_engine::regions::WindowId;
use civ3_engine::timer::{TimerCallback, Word};
use civ3_game::engine::dataio::DataIOBase;

use crate::context_menu::{ContextMenu, ContextMenuHook};
use crate::dispatch;
use crate::engine::form::Window;
use crate::engine::window::event_sink::{TimerAt, set_timer};
use crate::engine::window::message_pump::cursor_update;
use crate::main::main_screen::label_or_none;
use crate::main::main_screen_orders::target_under_mouse;
use crate::main_screen::MainScreen;
use crate::popup::GamePopup;
use crate::screen_statics::RightClickMenu;
use crate::state::UiCx;

fn screen<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a MainScreen {
	cx.ui.windows.part::<MainScreen>(id)
}

fn screen_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut MainScreen {
	cx.ui.windows.part_mut::<MainScreen>(id)
}

impl RightClickMenu {
	/// `void delete_instance(uint32_t)`, slot 0x0 (0x004d7ad0): its
	/// destructor (0x004d7a70, the menu's), then its flags tested; the
	/// one menu is a static, whose storage the interface's.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		ContextMenu::destruct(cx, id);
		if flags & 1 != 0 {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`: the deleting destructor of the
	/// surface part's vtable (0x004edea0), which takes its part back to the
	/// menu.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		RightClickMenu::delete_instance(cx, id, flags);
	}

	/// The menu's More item's direction flipped (0x004d7ba0), its arrow
	/// shown on it.
	pub fn flip_scroll(cx: &mut UiCx<'_>, id: WindowId) {
		let scroll = &mut cx.ui.windows.part_mut::<RightClickMenu>(id).scroll;
		scroll.direction = if scroll.direction < 0 { 1 } else { -1 };
		let direction = scroll.direction;
		let state = cx.ui.menu_scroll_arrows[if direction > 0 { 1 } else { 0 }];
		ContextMenu::set_state(cx, id, -2, Some(state));
		let item = ContextMenu::find(cx, id, -2);
		ContextMenu::draw_item(cx, id, item, 0);
	}

	/// The mouse's wheel over the menu (0x004d7cf0, its delta and two
	/// unused words): the menu's hook, for its More item, where `delta`
	/// goes against the scroll's direction; the menu refreshed where it
	/// answers.
	pub fn wheel(cx: &mut UiCx<'_>, id: WindowId, delta: i32, unused_a: i32, unused_b: i32) {
		let Some(hook) = cx.ui.windows.part::<ContextMenu>(id).hook else {
			return;
		};
		let direction = cx.ui.windows.part::<RightClickMenu>(id).scroll.direction;
		if !((delta < 0 && direction > 0) || (delta > 0 && direction < 0)) {
			return;
		}
		let answered = match hook {
			ContextMenuHook::context_menu_more => context_menu_more(cx, -2, id),
		};
		if answered != 0 {
			dispatch::refresh(cx, id);
		}
	}
}

impl ContextMenu {
	/// A long menu split into pages of `count` from `first` to `last`: the
	/// items past the first page hidden, and its More item (id -2, labels'
	/// 0xb98) with the down arrow, which context_menu_more pages by. The
	/// menu is the right-click menu, whose scroll it keeps.
	pub fn split(cx: &mut UiCx<'_>, id: WindowId, first: i32, last: i32, count: i32) {
		let scroll = &mut cx.ui.windows.part_mut::<RightClickMenu>(id).scroll;
		scroll.last = last;
		scroll.top = first;
		scroll.first = first;
		scroll.direction = 1;
		scroll.page = count;
		scroll.split = 1;
		cx.ui.windows.part_mut::<ContextMenu>(id).hook = Some(ContextMenuHook::context_menu_more);
		let scroll = &mut cx.ui.windows.part_mut::<RightClickMenu>(id).scroll;
		scroll.arrow_shown = 1;
		let shown_to = scroll.first + scroll.page;
		let mut i = cx.ui.windows.part::<ContextMenu>(id).count - 1;
		while i >= shown_to {
			ContextMenu::hide(cx, id, i);
			i -= 1;
		}
		let label = label_or_none(cx, 0xb98);
		ContextMenu::add_item(cx, id, -2, label.as_deref(), false, None);
		let arrow = cx.ui.menu_scroll_arrows[1];
		ContextMenu::set_state(cx, id, -2, Some(arrow));
	}
}

/// The More item's hook (cdecl (item, menu)): a page on in the scroll's
/// direction, the first item's page shown again before the last's; at the
/// end the direction turned and the item's arrow with it. 1; 0 for no
/// menu, which every caller has.
pub fn context_menu_more(cx: &mut UiCx<'_>, item: i32, menu: WindowId) -> u32 {
	let scroll = cx.ui.windows.part::<RightClickMenu>(menu).scroll.clone();
	let count = scroll.page;
	let arrow;
	if scroll.direction < 1 {
		if scroll.top != scroll.first {
			let top = scroll.top + scroll.direction;
			let s = &mut cx.ui.windows.part_mut::<RightClickMenu>(menu).scroll;
			s.top = top;
			s.arrow_shown = 0;
			ContextMenu::hide(cx, menu, top + count);
			ContextMenu::show(cx, menu, top);
		}
		let s = &mut cx.ui.windows.part_mut::<RightClickMenu>(menu).scroll;
		if s.top != s.first {
			return 1;
		}
		s.direction = 1;
		arrow = cx.ui.menu_scroll_arrows[1];
	} else {
		if (scroll.top + count) as u32 <= scroll.last as u32 {
			ContextMenu::hide(cx, menu, scroll.top);
			ContextMenu::show(cx, menu, scroll.top + count);
			let s = &mut cx.ui.windows.part_mut::<RightClickMenu>(menu).scroll;
			s.top += s.direction;
		}
		let s = &mut cx.ui.windows.part_mut::<RightClickMenu>(menu).scroll;
		if (s.page + s.top) as u32 <= s.last as u32 {
			return 1;
		}
		s.direction = -1;
		arrow = cx.ui.menu_scroll_arrows[0];
	}
	cx.ui
		.windows
		.part_mut::<RightClickMenu>(menu)
		.scroll
		.arrow_shown = 1;
	ContextMenu::set_state(cx, menu, item, Some(arrow));
	1
}

/// The main screen's DataIO part's deleting destructor (0x004edec0),
/// which takes its part back to the screen.
pub fn main_screen_dataio_delete(cx: &mut UiCx<'_>, flags: u32) -> WindowId {
	let screen = cx.ui.main_screen.id;
	MainScreen::delete_instance(cx, screen, flags);
	screen
}

/// The main screen's DataIO part's record size (0x004eb960): its block's,
/// with its header.
pub fn main_screen_record_size(io: &DataIOBase) -> u32 {
	io.block_record_size()
}

impl MainScreen {
	/// Its deleting destructor (0x004df330): its destructor, then its
	/// flags tested.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		MainScreen::destruct(cx, id);
		if flags & 1 != 0 {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void paint()`, slot 0x58 (0x004ee7a0): its drawing is the
	/// animator's, the map drawn anew, but as the game quits.
	pub fn paint(cx: &mut UiCx<'_>, id: WindowId) {
		if cx.gs.quit_game == 0 {
			screen_mut(cx, id).animator.map_redraw = 1;
		}
	}

	/// `void delete_owned(uint32_t)`: its surface part's deleting
	/// destructor (0x004edeb0), of the screen the part is of.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		MainScreen::delete_instance(cx, id, flags);
	}

	/// The mouse wheel's scroll of the map by `delta` (0x004de3a0): two
	/// steps a notch of the wheel (WHEEL_DELTA, 120), across with Shift.
	pub fn wheel(cx: &mut UiCx<'_>, id: WindowId, delta: i32, unused_a: i32, unused_b: i32) {
		let (mut width, mut height) = (0, 0);
		MainScreen::tile_size(cx, id, &mut width, &mut height);
		let (mut x, mut y) = (screen(cx, id).scroll_x, screen(cx, id).scroll_y);
		let notches = delta / -120;
		if civ3_window::input::is_key_down(cx, 0x10) {
			x += 2 * notches * width;
		} else {
			y += 2 * notches * height;
		}
		MainScreen::scroll_to(cx, id, x, y, 0, 0);
	}

	/// The mode ended, giving the mode it was, 5 for mode 5's cursor
	/// (0x004df5d0): as MainScreen::mode_reset, and nothing without a mode.
	pub fn end_mode(cx: &mut UiCx<'_>, id: WindowId) -> i32 {
		let s = screen(cx, id);
		let mode = if s.mode_5 != 0 { 5 } else { s.mode };
		if mode == 0 {
			return 0;
		}
		let range_shown = cx.gs.scenario.map.renderer.range_shown != 0;
		if screen(cx, id).mode != 0 {
			let s = screen_mut(cx, id);
			s.mode = 0;
			s.mode_5 = 0;
			Window::set_cursor(cx, id, MainScreen::mode_7f00);
			cursor_update(cx);
		}
		screen_mut(cx, id).unknown_4ed4 = -1;
		target_under_mouse(cx, id);
		cx.gs.scenario.map.renderer.range_shown = 0;
		if range_shown {
			dispatch::refresh(cx, id);
		}
		mode
	}

	/// The map's zoom toggled and kept in the preferences' MapZoom, its
	/// middle kept (0x004e2370): the middle of the tiles shown, on the
	/// map's diagonal grid, which the map is centred on again at the other
	/// zoom.
	pub fn toggle_zoom(cx: &mut UiCx<'_>, id: WindowId) {
		let s = screen(cx, id);
		let mut x = (s.screen_tile_left + s.screen_tile_right) / 2;
		let y = (s.screen_tile_top + s.screen_tile_bottom) / 2;
		if (x & 1) != (y & 1) {
			if x & 1 != 0 {
				x -= 1;
			}
			if y & 1 != 0 {
				x += 1;
			}
		}
		let zoomed = u8::from(cx.gs.scenario.map_zoomed == 0);
		cx.gs.scenario.map_zoomed = zoomed;
		civ3_game::prefs::write_int(
			&mut cx.rules(),
			literals::str_map_zoom.get(),
			u32::from(zoomed != 0),
			0,
		);
		MainScreen::center_on(cx, id, x - 1, y - 1, 0, 1, 0);
	}

	/// A key routed on (0x004e05b0), with Tab speaking to the other players
	/// of a network game while it is held.
	pub fn route_key(cx: &mut UiCx<'_>, id: WindowId, key: i32, down: i32) {
		if key == 9 {
			if down != 0 {
				crate::net::layer_state::voice_transmit_start();
			} else {
				crate::net::layer_state::voice_transmit_stop();
			}
		}
		Window::route_key(cx, id, key as u32, down as u32);
	}

	/// An ambient sound played and its next set (0x004d7ec0): one of the
	/// interface's sounds 0x37 to 0x3e, panned and pitched at random, then
	/// the timer set for the next in 30 to 60 s.
	pub fn play_ambient_sound(cx: &mut UiCx<'_>, id: WindowId) {
		let pan = (((cx.es.rand.rand() as i32) % 0x7f) & 0xffff) - 0x3f;
		let pick = (cx.es.rand.rand() as i32) % 8;
		let ambient = 0x3e - ((pick as u32 & 0xffff) as i32);
		screen_mut(cx, id).ambient_sound = ambient;
		let sound = cx.gs.interface_sounds[ambient as usize];
		SoundProxy::set_pan(cx.es, sound, pan as u32);
		let pitch = (((cx.es.rand.rand() as i32) % 0x4b0) & 0xffff) - 0x258;
		SoundProxy::set_pitch(cx.es, sound, pitch as u32);
		SoundProxy::wave_play(cx.es, sound);
		let wait = (((cx.es.rand.rand() as i32) % 0x7530) as u32 & 0xffff) + 0x7530;
		set_timer(
			cx,
			TimerAt::Window(id, MainScreen::turn_timer_offset),
			TimerCallback::main_screen_timer_tick,
			Word::Window(id),
			wait,
			5,
		);
	}
}

/// The turn's timer's callback, its word the screen (0x004ee790): the
/// ambient sound played and its next set. What it returns nothing reads.
pub fn main_screen_timer_tick(cx: &mut UiCx<'_>, screen: Word) -> u32 {
	if let Word::Window(s) = screen {
		MainScreen::play_ambient_sound(cx, s);
	}
	0
}

/// The destructor at exit of a game popup that nothing shows.
pub fn unused_game_popup_a_destroy(cx: &mut UiCx<'_>) {
	let popup = cx.ui.unused_game_popup_a.id;
	GamePopup::destruct(cx, popup);
}

/// The destructor at exit of the other game popup that nothing shows.
pub fn unused_game_popup_b_destroy(cx: &mut UiCx<'_>) {
	let popup = cx.ui.unused_game_popup_b.id;
	GamePopup::destruct(cx, popup);
}
