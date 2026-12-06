//! The interface's part of the region tables: a region table's tooltip
//! shown and hidden, and its hover timer's method, which open the window
//! system's tooltip. The tables whose tooltips show are the windows' own
//! hit regions (`Window::regions`), which the pointer's moves hover
//! (`Window::route_move`), so a table is named by its window.

use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::timer::Word;

use crate::engine::form::Window;
use crate::engine::window::window_tooltip::tooltip_hide;
use crate::state::UiCx;

/// show_tip(index): the hover's timer stopped, and the entry's tooltip
/// shown at its rectangle on the screen by the table's owner, in the
/// table's font (else the regions' tooltip font, else the default) and
/// colours, where it has an owner and the entry a tooltip.
pub fn region_map_show_tip(cx: &mut UiCx<'_>, map: WindowId, index: i32) {
	cx.engine(|calls, ui| {
		let graphics = civ3_engine::pcx::SurfaceOwner::es(calls).jgl;
		ui.windows
			.window_mut(map)
			.regions
			.timer
			.stop(graphics, calls);
	});
	let regions = &cx.ui.windows.window(map).regions;
	let Some(owner) = regions.owner else {
		return;
	};
	let entry = &regions
		.entries
		.as_ref()
		.expect("a hovered table has entries")[index as usize];
	let Some(tooltip) = entry.tooltip.clone() else {
		return;
	};
	let mut rect = UiRect {
		left: entry.rect.left,
		top: entry.rect.top,
		right: entry.rect.right,
		bottom: entry.rect.bottom,
	};
	let (mut x, mut y) = (0, 0);
	Window::to_screen(cx, owner, &mut x, &mut y);
	let (dx, dy) = (x, y);
	rect.left += dx;
	rect.top += dy;
	rect.right += dx;
	rect.bottom += dy;
	let regions = &cx.ui.windows.window(map).regions;
	let (font, color, background) = (regions.font, regions.color, regions.background);
	let font = font.or(cx.ui.region_tip_font).or(cx.es.default_font);
	cx.ui.ui_defaults.tooltip_font = font;
	cx.ui.ui_defaults.tooltip_background = color as u32;
	cx.es.text_back_color = background;
	Window::show_tip(cx, owner, Some(&tooltip), Some(&rect));
}

/// hide_tip(): the hover's timer stopped and the tooltip hidden, unless no
/// entry is hovered.
pub fn region_map_hide_tip(cx: &mut UiCx<'_>, map: WindowId) {
	let regions = &cx.ui.windows.window(map).regions;
	if regions.hover_id == -1 && regions.hover_detail == -1 {
		return;
	}
	cx.engine(|calls, ui| {
		let graphics = civ3_engine::pcx::SurfaceOwner::es(calls).jgl;
		ui.windows
			.window_mut(map)
			.regions
			.timer
			.stop(graphics, calls);
	});
	tooltip_hide(cx);
	let regions = &mut cx.ui.windows.window_mut(map).regions;
	regions.hover_id = -1;
	regions.hover_detail = -1;
}

/// (0x0060f390) The hover timer's method (index, map): the tooltip shown,
/// where the table's window is still there.
pub fn region_map_timer(cx: &mut UiCx<'_>, index: Word, map: Word) -> u32 {
	if let Word::Window(map) = map
		&& cx.ui.windows.contains(map)
	{
		let Word::Integer(index) = index else {
			unreachable!("the hover's timer is given the entry's index")
		};
		region_map_show_tip(cx, map, index as i32);
	}
	0
}
