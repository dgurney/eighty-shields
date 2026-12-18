//! The Soren advisor's own slots (`crate::advisor_soren`).

use civ3_engine::regions::WindowId;

use crate::advisor_base::AdvisorChild;
use crate::advisor_soren::SorenAdvisor;
use crate::advisors::advisor_base::set_class;
use crate::controls::FlatButton;
use crate::controls::ui_styles::font_get;
use crate::dispatch;
use crate::engine::form::{GraphicWindow, SurfaceAt, Window};
use crate::engine::window::window_helpers::{jgl_surface_of, surface_height, surface_width};
use crate::state::UiCx;

fn screen<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a SorenAdvisor {
	cx.ui.windows.part::<SorenAdvisor>(id)
}

fn screen_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut SorenAdvisor {
	cx.ui.windows.part_mut::<SorenAdvisor>(id)
}

/// The arrows, as the page they show from: the one before unless it is the
/// first, the next while players follow its eight.
fn show_arrows(cx: &mut UiCx<'_>, id: WindowId) {
	let show = |cx: &mut UiCx<'_>, arrow: WindowId, shown: bool| {
		if shown {
			dispatch::show(cx, arrow, 0);
		} else {
			dispatch::hide(cx, arrow);
		}
	};
	let (back, next, first, count) = {
		let screen_data = screen(cx, id);
		(
			screen_data.back_arrow().id,
			screen_data.next_arrow().id,
			i32::from(screen_data.first),
			i32::from(screen_data.count),
		)
	};
	show(cx, back, first != 0);
	show(cx, next, first + 8 < count);
	dispatch::redraw(cx, id);
}

/// The page turned a player back or on.
fn turn(cx: &mut UiCx<'_>, id: WindowId, back: bool) {
	let screen = screen_mut(cx, id);
	screen.first = (i32::from(screen.first) + if back { -1 } else { 1 }) as i16;
	show_arrows(cx, id);
}

impl SorenAdvisor {
	/// A left release: the word box's.
	pub fn click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		AdvisorChild::word_box_click(cx, id, x, y);
	}

	/// `uint32_t on_key_click(uint32_t, int32_t)`, slot 0x8c: the arrow keys
	/// (and the keypad's 4 and 6) turn the page where their arrow shows.
	pub fn on_key_click(cx: &mut UiCx<'_>, id: WindowId, key: i32) -> u32 {
		let back = key == 0x25 || key == 0x64;
		if !back && key != 0x27 && key != 0x66 {
			return 0;
		}
		let arrow = if back {
			screen(cx, id).back_arrow().id
		} else {
			screen(cx, id).next_arrow().id
		};
		if Window::shown(cx, arrow) == 0 {
			return 1;
		}
		turn(cx, id, back);
		1
	}

	/// An arrow pressed: the next's (0) or the back's (1).
	pub fn button(cx: &mut UiCx<'_>, id: WindowId, button: i32) {
		if button != 0 && button != 1 {
			return;
		}
		turn(cx, id, button != 0);
	}

	/// `void on_advisor_init()`, slot 0x184: no word said or fading,
	/// its fonts and colours, and its arrows made at the form's corners.
	pub fn on_advisor_init(cx: &mut UiCx<'_>, id: WindowId) {
		let base = cx.ui.windows.part_mut::<AdvisorChild>(id);
		base.said_at = 0;
		base.faded_at = 0;
		base.fade = 0;
		base.fading = 0;
		let font = font_get(cx, 8, 0);
		let bold_font = font_get(cx, 0xc, 1);
		let small_font = font_get(cx, 8, 4);
		let screen_data = screen_mut(cx, id);
		screen_data.font = font;
		screen_data.bold_font = bold_font;
		screen_data.small_font = small_font;
		// RGB555's: the original asks `JGLSys::screen_mask` (slot 0xb4) for each,
		// which answers 0 (jgl's BufferFormat).
		screen_data.colors = [
			0x800024a5, 0x80000010, 0x8000001f, 0x80007c00, 0x800024a5, 0x80000000,
		];
		let form = SurfaceAt::Form(id);
		let width = surface_width(cx, form) as i32;
		let height = surface_height(cx, form) as i32;
		let screen_data = screen_mut(cx, id);
		screen_data.arrow_places[0] = width - 0x19;
		screen_data.arrow_places[1] = height - 0x1e;
		screen_data.arrow_places[2] = 0xa;
		let height = surface_height(cx, form) as i32;
		screen_mut(cx, id).arrow_places[3] = height - 0x1e;
		for k in 0..2 {
			let (arrow, text, tooltip, x, y, font) = {
				let screen_data = screen(cx, id);
				(
					screen_data.arrows[k].id,
					screen_data.arrow_texts[2 * k].view().to_vec(),
					screen_data.arrow_texts[2 * k + 1].view().to_vec(),
					screen_data.arrow_places[2 * k],
					screen_data.arrow_places[2 * k + 1],
					screen_data.font,
				)
			};
			FlatButton::create_button(
				cx,
				arrow,
				Some(&text),
				k as i32,
				x,
				y,
				0xf,
				0x14,
				Some(id),
				0,
			);
			cx.ui
				.windows
				.part_mut::<GraphicWindow>(arrow)
				.surface
				.set_font(cx.es, font, None, None, None);
			dispatch::redraw(cx, arrow);
			FlatButton::set_bubble_text(cx, arrow, Some(&tooltip));
		}
	}

	/// Its constructor: the advisors' base, its two arrows (0x1800) and its
	/// vtables; its lines of text empty (0x5b8, 14 of 0x104 bytes), the
	/// dwords at 0x25b4 none (6) and at 0x25cc clear (4), the words at
	/// 0x25dc clear and the 16 dwords at 0x25e0 none.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		AdvisorChild::construct(cx, id);
		let arrows = screen(cx, id).arrows;
		for arrow in arrows {
			FlatButton::construct(cx, arrow.id);
		}
		set_class(
			cx,
			id,
			civ3_base::vtable!(SOREN_ADVISOR_VTABLE),
			civ3_base::vtable!(SOREN_ADVISOR_PART_VTABLE),
		);
		let screen_data = screen_mut(cx, id);
		for text in &mut screen_data.player_texts {
			text[0] = 0;
		}
		screen_data.colors = [0xffffffff; 6];
		screen_data.arrow_places = [0; 4];
		screen_data.first = 0;
		screen_data.count = 0;
		screen_data.players = [-1; 16];
	}

	/// Its destructor: its arrows' and its base's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		set_class(
			cx,
			id,
			civ3_base::vtable!(SOREN_ADVISOR_VTABLE),
			civ3_base::vtable!(SOREN_ADVISOR_PART_VTABLE),
		);
		let arrows = screen(cx, id).arrows;
		for arrow in arrows.iter().rev() {
			FlatButton::destruct(cx, arrow.id);
		}
		AdvisorChild::destruct(cx, id);
	}

	/// `void delete_instance(uint32_t)`, slot 0x0: its destructor, and its
	/// storage freed where `free`.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		SorenAdvisor::destruct(cx, id);
		if free {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`: the same from its surface's vtable.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		SorenAdvisor::delete_instance(cx, id, free);
	}

	/// `void on_redraw()`, slot 0x58: cleared, its columns' lines, twice each,
	/// then its advisor's word box.
	pub fn on_redraw(cx: &mut UiCx<'_>, id: WindowId) {
		let form = SurfaceAt::Form(id);
		let colour = match jgl_surface_of(cx, form) {
			Some(own) => cx.es.jgl_state.surfaces[own].clear_colour(),
			None => 0xff,
		};
		GraphicWindow::fill(cx, id, colour);
		let width = (surface_width(cx, form) as i32 - 0x14) / 8;
		// Asked and not used.
		surface_height(cx, form);
		let mut x = width + 9;
		for _ in 0..7 {
			for _ in 0..2 {
				let bottom = surface_height(cx, form) as i32 - 1;
				let colour = screen(cx, id).colors[0];
				let s = &mut cx.ui.windows.part_mut::<GraphicWindow>(id).surface;
				s.vline(cx.es, x as u32, 0, bottom as u32, colour);
			}
			x += width;
		}
		AdvisorChild::on_redraw(cx, id);
	}
}

#[cfg(test)]
mod tests {
	use civ3_engine::state::EngineState;
	use civ3_game::state::GameState;

	use crate::advisor_soren::SorenAdvisor;
	use crate::state::{InterfaceState, UiCx};

	/// Its constructor's state, and its destructor and free.
	#[test]
	fn constructor_and_destructor() {
		let mut es = Box::new(EngineState::new());
		let mut gs = GameState::new(&mut es);
		let mut ui = Box::new(InterfaceState::new(&mut es));
		let cx = &mut UiCx::new(&mut gs, &mut es, &mut ui);
		let id = cx.ui.windows.make::<SorenAdvisor>(cx.es).id;
		SorenAdvisor::construct(cx, id);
		assert_eq!(
			cx.ui.windows.window(id).vtable,
			civ3_base::vtable!(SOREN_ADVISOR_VTABLE)
		);
		let s = cx.ui.windows.part::<SorenAdvisor>(id);
		assert_eq!(s.colors, [0xffffffff; 6]);
		assert_eq!(s.arrow_places, [0; 4]);
		assert_eq!((s.first, s.count), (0, 0));
		assert_eq!(s.players, [-1; 16]);
		assert!(s.player_texts.iter().all(|text| text[0] == 0));
		let arrows = s.arrows;
		SorenAdvisor::delete_instance(cx, id, true);
		assert!(!cx.ui.windows.contains(id));
		assert!(arrows.iter().all(|arrow| !cx.ui.windows.contains(arrow.id)));
	}
}
