//! The button's construction, its making in a parent, its tooltip and its
//! destruction.

use civ3_base::literals::source::STR_MOUSEOVERLEFT;
use civ3_engine::regions::WindowId;

use crate::controls::button_input::set_class;
use crate::controls::{BaseButton, FlatButton};
use crate::dispatch;
use crate::engine::form::GraphicWindow;
use crate::state::UiCx;

/// The button's text styles, the buttons' defaults.
fn set_text_styles(cx: &mut UiCx<'_>, id: WindowId) {
	let (colors, shadows, dx, dy) = (
		cx.ui.button_text_colors,
		cx.ui.button_shadow_colors,
		cx.ui.button_shadow_dx,
		cx.ui.button_shadow_dy,
	);
	let surface = &mut cx.ui.windows.part_mut::<GraphicWindow>(id).surface;
	surface.text_colors[..3].copy_from_slice(&colors);
	surface.shadow_colors[..3].copy_from_slice(&shadows);
	surface.shadow_dx[..3].copy_from_slice(&dx);
	surface.shadow_dy[..3].copy_from_slice(&dy);
}

impl FlatButton {
	/// The constructor (0x00609f50): the control's, then its pictures and
	/// colours from the buttons' defaults (`button_art`), its tooltip's
	/// delay and the pointer's sound.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		BaseButton::construct(cx, id);
		set_class(
			cx,
			id,
			civ3_base::vtable!(FLAT_BUTTON_VTABLE),
			civ3_base::vtable!(FLAT_BUTTON_PART_VTABLE),
		);
		let art = &cx.es.button_art;
		let (fills, pieces) = (art.state_fills, art.piece_sprites);
		let button = cx.ui.windows.part_mut::<FlatButton>(id);
		button.tooltip_delay_ms = 1000;
		button.control.latched = 0;
		button.control.reserved = 0;
		button.alpha = None;
		button.alpha_background = None;
		button.draw_state_override = -1;
		button.sound = Some(STR_MOUSEOVERLEFT);
		button.state_fills = fills;
		button.text_colors = [-1; 3];
		button.piece_sprites = pieces;
		button.images = [None; 3];
	}

	/// The button made in `parent` with its text (copied), its id and its
	/// place, a toggle for `toggle`, in the buttons' text styles and fonts,
	/// and opened: Button's error, or the window's making's.
	#[expect(clippy::too_many_arguments)]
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
			return FlatButton::NO_PARENT;
		}
		if let Some(text) = text {
			cx.ui.windows.part_mut::<BaseButton>(id).text =
				Some(civ3_base::text::cstr::view(text).to_vec());
		}
		let style = if toggle != 0 {
			FlatButton::TOGGLE_STYLE
		} else {
			0
		} | FlatButton::STYLE
			| FlatButton::MADE_STYLE;
		let error =
			GraphicWindow::init(cx, id, x, y, width, height, None, style, parent, None, None);
		if error != 0 {
			return error as i32;
		}
		cx.ui.windows.part_mut::<BaseButton>(id).id = button_id;
		set_text_styles(cx, id);
		let fonts = cx.ui.button_fonts;
		let surface = &mut cx.ui.windows.part_mut::<GraphicWindow>(id).surface;
		surface.set_font(cx.es, fonts[0], fonts[1], fonts[2], None);
		dispatch::show(cx, id, 0);
		FlatButton::OK
	}

	/// Its tooltip: a copy of `text`, or none.
	pub fn set_bubble_text(cx: &mut UiCx<'_>, id: WindowId, text: Option<&[u8]>) -> i32 {
		let control = cx.ui.windows.part_mut::<BaseButton>(id);
		control.tooltip = text.map(|text| civ3_base::text::cstr::view(text).to_vec());
		FlatButton::OK
	}

	/// The destructor: its reset, then the control's destructor.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		set_class(
			cx,
			id,
			civ3_base::vtable!(FLAT_BUTTON_VTABLE),
			civ3_base::vtable!(FLAT_BUTTON_PART_VTABLE),
		);
		FlatButton::reset_button(cx, id);
		BaseButton::destruct(cx, id);
	}

	/// `void delete_instance(uint32_t)`, slot 0x0: the destructor, and the
	/// storage freed where `free`.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		FlatButton::destruct(cx, id);
		if free {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`: its surface's slot 3, which reaches
	/// the button's.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		FlatButton::delete_instance(cx, id, free);
	}
}
