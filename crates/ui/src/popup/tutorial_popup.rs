//! The tutorial's lesson popup: its take-down at a key, its slots, and the
//! pointers it draws over the city screen after the city screen's lessons.

use civ3_engine::regions::{UiRect, WindowId};

use crate::city_form::CityForm;
use crate::controls::window::window_refresh;
use crate::engine::form::{SurfaceAt, Window};
use crate::engine::window::window_host::window_set_host;
use crate::popup::{GamePopup, Popup};
use crate::state::UiCx;

/// The pointers of the city screen's lessons that show, each from the
/// middle of the popup's bottom edge to its part of the city screen (the
/// production button's middle, the shields' stock's corner a little to the
/// right, the citizens' top middle), each in a box of the frame's: the code
/// at 0x005b1ba0, which tutorial_popup_paint jumps to.
fn draw_pointers(cx: &mut UiCx<'_>) {
	let popup = cx.ui.tutorial_screen.lesson_popup.id;
	let form = cx.ui.city_form.id;
	let showing = cx.ui.tutorial_screen.showing;
	let middle = |cx: &UiCx<'_>| {
		let w = cx.ui.windows.window(popup);
		(w.right - w.left) / 2 + w.left
	};
	let bottom = |cx: &UiCx<'_>| cx.ui.windows.window(popup).bottom;
	if showing[0] != 0 {
		let c = cx.ui.windows.part::<CityForm>(form);
		let (b, limit) = (c.production_box, c.unknown_687c[1]);
		let (x1, y1) = (middle(cx), bottom(cx));
		let (x2, y2) = ((b[2] - b[0]) / 2 + b[0], (b[3] - b[1]) / 2 + b[1]);
		let mut r = UiRect {
			left: x1 - 5,
			top: y1,
			right: x2,
			bottom: limit,
		};
		tutorial_draw_pointer(cx, x1, y1, x2, y2, Some(form), Some(&mut r));
	}
	if showing[1] != 0 {
		let c = cx.ui.windows.part::<CityForm>(form);
		let (b, limit) = (c.shields_stock_box, c.unknown_687c[1]);
		let (x1, y1) = (middle(cx) + 0xf, bottom(cx));
		let mut r = UiRect {
			left: x1 - 5,
			top: y1,
			right: b[0],
			bottom: limit,
		};
		tutorial_draw_pointer(cx, x1, y1, b[0], b[1], Some(form), Some(&mut r));
	}
	if showing[2] != 0 {
		let b = cx.ui.windows.part::<CityForm>(form).citizens_box;
		let (x1, y1) = (middle(cx), bottom(cx));
		let (x2, y2) = ((b[2] - b[0]) / 2 + b[0], b[1]);
		let mut r = UiRect {
			left: x1 - 5,
			top: y1,
			right: x2,
			bottom: y2,
		};
		tutorial_draw_pointer(cx, x1, y1, x2, y2, Some(form), Some(&mut r));
	}
}

/// (0x005b0d80) The lesson's popup taken down where it shows, as a key
/// pressed on the main screen asks.
pub fn tutorial_key_check(cx: &mut UiCx<'_>) {
	let popup = cx.ui.tutorial_screen.lesson_popup.id;
	if Window::shown(cx, popup) != 0 {
		Popup::reset_popup(cx, popup);
	}
}

/// (0x005b1ac0) After the city screen's lessons, a red line 4 pixels wide
/// from (x1, y1) to (x2, y2) on `window`'s surface, the screen's surface put
/// back over `box_` first and the window made the host while it draws; the
/// main screen the host after.
pub fn tutorial_draw_pointer(
	cx: &mut UiCx<'_>,
	x1: i32,
	y1: i32,
	x2: i32,
	y2: i32,
	window: Option<WindowId>,
	box_: Option<&mut UiRect>,
) {
	if cx.gs.tutorial.city_lessons_given == 0 {
		return;
	}
	let screen = cx.ui.main_screen.id;
	if let Some(r) = box_ {
		let r = *r;
		match window {
			Some(target) if target != screen => {
				cx.with_surfaces(
					SurfaceAt::Form(screen),
					SurfaceAt::Form(target),
					|calls, from, onto| {
						let es = civ3_engine::pcx::SurfaceOwner::es(calls);
						from.copy_rects(es, Some(onto), Some(&r), Some(&r))
					},
				);
			}
			Some(_) => {
				cx.with_surface(SurfaceAt::Form(screen), |calls, from| {
					let es = civ3_engine::pcx::SurfaceOwner::es(calls);
					let copy = from.clone();
					from.copy_rects(es, Some(&copy), Some(&r), Some(&r))
				});
			}
			None => {
				cx.with_surface(SurfaceAt::Form(screen), |calls, from| {
					let es = civ3_engine::pcx::SurfaceOwner::es(calls);
					from.copy_rects(es, None, Some(&r), Some(&r))
				});
			}
		}
	}
	let Some(window) = window else {
		return;
	};
	window_set_host(cx, Some(window));
	Window::show(cx, window);
	let mut lines = std::mem::take(&mut cx.es.opengl_renderer);
	cx.with_surface(SurfaceAt::Form(window), |calls, surface| {
		lines.init(civ3_engine::pcx::SurfaceOwner::es(calls), Some(surface));
	});
	lines.set_line_width(4);
	// Red, RGB555's: the original asks jgl's IsRGB565 (slot 0xb4), which
	// answers 0.
	lines.set_color(0x8000_7c00);
	lines.set_opacity(0xff);
	lines.draw_line(x1, y1, x2, y2);
	cx.es.opengl_renderer = lines;
	window_set_host(cx, Some(screen));
	Window::show(cx, screen);
}

/// (0x005b2110, the popup's slot 0x1a4) The city screen refreshed where it
/// shows while the popup does, then the game popup's own
/// (GamePopup::hide_head).
pub fn tutorial_popup_close(cx: &mut UiCx<'_>, popup: WindowId) {
	let form = cx.ui.city_form.id;
	if Window::shown(cx, popup) != 0 && Window::shown(cx, form) != 0 {
		window_refresh(cx, form);
	}
	GamePopup::hide_head(cx, popup);
}

/// (0x005b2140, the popup's slot 0x58) Its text drawn, then the lessons'
/// pointers.
pub fn tutorial_popup_paint(cx: &mut UiCx<'_>, popup: WindowId) {
	Popup::draw_text(cx, popup);
	draw_pointers(cx);
}

/// (0x005b2150, the popup's part's slot 0xc) The popup's deletion, of the
/// popup the part belongs to.
pub fn tutorial_popup_part_delete(cx: &mut UiCx<'_>, part: WindowId, flags: u32) -> WindowId {
	crate::screens::screen_statics::tutorial_popup_delete(cx, part, flags)
}
