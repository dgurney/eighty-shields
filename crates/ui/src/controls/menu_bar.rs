//! The menu bar's titles open context menus, which pass their choice
//! back.
//!
//! No menu bar is ever made (`crate::menu_bar`), so nothing reaches these;
//! they are the original's for the context menus that call them.

use civ3_base::literals::source::STR_SPACE;
use civ3_engine::audio::SoundProxy;
use civ3_engine::pcx::Surface;
use civ3_engine::regions::WindowId;
use civ3_engine::ui::map::regions::region_map_at;

use crate::context_menu::ContextMenu;
use crate::dispatch;
use crate::engine::form::SurfaceAt;
use crate::engine::text::text_markup::SurfaceTextMarkup;
use crate::engine::window::message_pump::game_prepare_screens;
use crate::engine::window::window_helpers::surface_height;
use crate::menu_bar::{MenuBar, MenuBarChosen, MenuBarRef};
use crate::state::UiCx;

/// The sound hook that a choice plays: the event object at 0x8c in the
/// parent (0x0062c7c0), the hooks starting at 0x14.
const MENU_SOUND_HOOK: usize = (0x8c - 0x14) / 4;

impl MenuBarChosen {
	/// The callback called with the chosen id.
	pub fn call(self, cx: &mut UiCx<'_>, id: i32) -> u32 {
		match self {}
	}
}

/// The menu of title `index`, or none.
fn menu_window(cx: &UiCx<'_>, bar: MenuBarRef, index: i32) -> Option<WindowId> {
	cx.ui.menu_bars[bar]
		.entries
		.get(index as usize)
		.and_then(|entry| entry.menu)
}

impl MenuBar {
	/// The open menu closed and none open, the bar redrawn and the screens
	/// prepared again.
	pub fn close(cx: &mut UiCx<'_>, bar: MenuBarRef) -> u32 {
		let open = cx.ui.menu_bars[bar].open_menu;
		if open == -1 {
			return open as u32;
		}
		if let Some(menu) = menu_window(cx, bar, open) {
			dispatch::close(cx, menu);
		}
		cx.ui.menu_bars[bar].open_menu = -1;
		cx.ui.menu_bar_open = -1;
		let form = cx.ui.menu_bars[bar].form.id;
		dispatch::refresh(cx, form);
		game_prepare_screens(cx)
	}

	/// Its menus closed, the window too unless it stays open, and the id
	/// given to its callback, with the parent's sound where it has one.
	pub fn choose(cx: &mut UiCx<'_>, bar: MenuBarRef, id: i32) -> u32 {
		let window = cx.ui.menu_bars[bar].form.id;
		MenuBar::close(cx, bar);
		if cx.ui.menu_bars[bar].flags & MenuBar::STAYS_OPEN == 0 {
			dispatch::close(cx, window);
		}
		let Some(callback) = cx.ui.menu_bars[bar].chosen else {
			return 0;
		};
		let result = callback.call(cx, id);
		let Some(parent) = cx.ui.windows.window(window).parent else {
			return result;
		};
		let Some(hook) = cx.ui.windows.window(parent).event_hooks[MENU_SOUND_HOOK] else {
			return result;
		};
		SoundProxy::play(cx.es, hook);
		0
	}

	/// Another title under the pointer closes the open menu and opens the
	/// new one a space's width left of its title. The same point again does
	/// nothing.
	pub fn hover(cx: &mut UiCx<'_>, bar: MenuBarRef, x: i32, y: i32) {
		if cx.ui.menu_bars[bar].open_menu == -1
			|| (cx.ui.menu_bar_hover_x == x && cx.ui.menu_bar_hover_y == y)
		{
			return;
		}
		cx.ui.menu_bar_hover_y = y;
		cx.ui.menu_bar_hover_x = x;
		let mut id = 0u32;
		let mut detail = 0u32;
		if region_map_at(&cx.ui.menu_bars[bar].titles, x, y, &mut id, &mut detail) == -1 {
			return;
		}
		let (open, title) = (cx.ui.menu_bars[bar].open_menu, id as i32);
		if open == title || cx.ui.menu_bars[bar].flags & MenuBar::HOLDS_MENU != 0 {
			return;
		}
		if let Some(menu) = menu_window(cx, bar, open) {
			dispatch::close(cx, menu);
		}
		cx.ui.menu_bars[bar].open_menu = title;
		let form = cx.ui.menu_bars[bar].form.id;
		let surface = SurfaceAt::Form(form);
		let space = Surface::text_width(cx, surface, Some(STR_SPACE.get()));
		let title_left = cx.ui.menu_bars[bar]
			.titles
			.entries
			.as_deref()
			.and_then(|entries| entries.get(title as usize))
			.map_or(0, |entry| entry.rect.left);
		let left = title_left as u32 - space;
		let height = surface_height(cx, surface);
		dispatch::refresh(cx, form);
		// The original reuses the x and y argument slots to convert the
		// coordinates.
		let (mut px, mut py) = (left as i32, height as i32);
		dispatch::menu_to_screen(cx, form, &mut px, &mut py);
		if let Some(menu) = menu_window(cx, bar, title) {
			ContextMenu::run_at(cx, menu, px, py, None);
		}
	}
}
