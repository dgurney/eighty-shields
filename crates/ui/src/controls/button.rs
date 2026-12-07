//! The button's construction, its making in a parent, its tooltip and its
//! destruction.

use civ3_base::literals::source::STR_MOUSEOVERLEFT;
use civ3_engine::regions::WindowId;

use crate::controls::button_input::set_class;
use crate::controls::{Button, Control};
use crate::dispatch;
use crate::engine::form::Form;
use crate::state::UiCx;

/// The button's text styles, the buttons' defaults.
fn set_text_styles(cx: &mut UiCx<'_>, id: WindowId) {
	let (colors, shadows, dx, dy) = (
		cx.ui.button_text_colors,
		cx.ui.button_shadow_colors,
		cx.ui.button_shadow_dx,
		cx.ui.button_shadow_dy,
	);
	let surface = &mut cx.ui.windows.part_mut::<Form>(id).surface;
	for k in 0..3 {
		surface.text_colors[k] = colors[k];
		surface.shadow_colors[k] = shadows[k];
		surface.shadow_dx[k] = dx[k];
		surface.shadow_dy[k] = dy[k];
	}
}

impl Button {
	/// The constructor (0x00609f50): the control's, then its pictures and
	/// colours from the buttons' defaults (`button_art`), its tooltip's
	/// delay and the pointer's sound.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		Control::construct(cx, id);
		set_class(
			cx,
			id,
			civ3_base::vtable!(BUTTON_VTABLE),
			civ3_base::vtable!(BUTTON_PART_VTABLE),
		);
		let art = &cx.es.button_art;
		let (fills, pieces) = (art.state_fills, art.piece_sprites);
		let button = cx.ui.windows.part_mut::<Button>(id);
		button.unknown_630 = 1000;
		button.control.unknown_578 = 0;
		button.control.unknown_574 = 0;
		button.alpha = None;
		button.unknown_664 = None;
		button.unknown_634 = -1;
		button.sound = Some(STR_MOUSEOVERLEFT);
		for k in 0..3 {
			button.state_fills[k] = fills[k];
			button.unknown_63c[k] = -1;
			for kind in 0..9 {
				button.piece_sprites[kind][k] = pieces[kind][k];
			}
			button.images[k] = None;
		}
	}

	/// The button made in `parent` with its text (copied), its id and its
	/// place, a toggle for `toggle`, in the buttons' text styles and fonts,
	/// and opened: Button's error, or the window's making's.
	pub fn create_button(
		cx: &mut UiCx<'_>,
		id: WindowId,
		text: Option<&[u8]>,
		button_id: i32,
		x: i32,
		y: i32,
		width: i32,
		height: i32,
		parent: Option<WindowId>,
		toggle: u32,
	) -> i32 {
		dispatch::reset(cx, id);
		if parent.is_none() {
			return Button::NO_PARENT;
		}
		if let Some(text) = text {
			cx.ui.windows.part_mut::<Control>(id).text =
				Some(civ3_base::text::cstr::view(text).to_vec());
		}
		let style =
			if toggle != 0 { Button::TOGGLE_STYLE } else { 0 } | Button::STYLE | Button::MADE_STYLE;
		let error = Form::create(cx, id, x, y, width, height, None, style, parent, None, None);
		if error != 0 {
			return error as i32;
		}
		cx.ui.windows.part_mut::<Control>(id).id = button_id;
		set_text_styles(cx, id);
		let fonts = cx.ui.button_fonts;
		let surface = &mut cx.ui.windows.part_mut::<Form>(id).surface;
		surface.set_font(cx.es, fonts[0], fonts[1], fonts[2], None);
		dispatch::open(cx, id, 0);
		Button::OK
	}

	/// Its tooltip: a copy of `text`, or none.
	pub fn set_tooltip(cx: &mut UiCx<'_>, id: WindowId, text: Option<&[u8]>) -> i32 {
		let control = cx.ui.windows.part_mut::<Control>(id);
		control.tooltip = text.map(|text| civ3_base::text::cstr::view(text).to_vec());
		Button::OK
	}

	/// The destructor: its reset, then the control's destructor.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		set_class(
			cx,
			id,
			civ3_base::vtable!(BUTTON_VTABLE),
			civ3_base::vtable!(BUTTON_PART_VTABLE),
		);
		Button::reset_button(cx, id);
		Control::destruct(cx, id);
	}

	/// `void delete_instance(uint32_t)`, slot 0x0: the destructor, and the
	/// storage freed for flag 1.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		Button::destruct(cx, id);
		if flags & 1 != 0 {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`: its surface's slot 3, which reaches
	/// the button's.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		Button::delete_instance(cx, id, flags);
	}
}
