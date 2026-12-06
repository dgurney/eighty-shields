//! The radio list (constructor 0x0061c7e0), a control of rows of which the
//! player picks one, the popups' choices of kind 16, and the check box's
//! window making. Laid out as the check box: the form it is drawn in and
//! its list's part, its pictures and colours. Every function takes the
//! window that holds the state: the radio list itself, or the popup's
//! choices, whose form and list part it uses.

use civ3_engine::pcx::{SurfaceClass, SurfaceOwner};
use civ3_engine::regions::WindowId;

use crate::check_box::CheckBoxState;
use crate::controls::choice_lists_draw::{
	radio_list_key_down, radio_list_mouse_down, radio_list_mouse_move, radio_list_paint,
};
use crate::controls::list_box::list_box_selected_id;
use crate::controls::list_part::{list_part_construct, list_part_destruct, list_part_reset};
use crate::dispatch;
use crate::engine::form::{Form, SurfaceAt};
use crate::list_box::ListBoxBase;
use crate::radio_list::{RadioList, RadioListChoice, RadioListState};
use crate::state::UiCx;

/// The state's callbacks and pictures from the radio lists' defaults.
fn reset_fields(cx: &mut UiCx<'_>, id: WindowId) {
	let defaults = cx.ui.radio_list_defaults.clone();
	let state = RadioListState::of_mut(&mut cx.ui.windows, id);
	state.on_row = None;
	state.on_choice = None;
	state.images[1] = defaults.images[1];
	state.images[2] = defaults.images[2];
	state.images[0] = defaults.images[0];
}

/// The window made in `parent` at (x, y), the part's window's size. Both
/// attach paths OR 0x100000 into their own fourth argument's slot
/// (0x0061c965 and 0x0061e011), then pass the resulting flags to
/// Form::create.
fn make_window(
	cx: &mut UiCx<'_>,
	id: WindowId,
	parent: WindowId,
	x: i32,
	y: i32,
	mut flags: u32,
) -> u32 {
	let part = cx.ui.windows.part_mut::<ListBoxBase>(id);
	part.x = x;
	part.y = y;
	let (width, height) = (part.window_width, part.window_height);
	if cx.ui.windows.window(parent).flags & 0x1000 == 0 {
		flags |= 0x100000;
	}
	Form::create(
		cx,
		id,
		x,
		y,
		width,
		height,
		None,
		flags,
		Some(parent),
		None,
		None,
	)
}

impl RadioListState {
	/// The constructor (0x0061c7e0), after its virtual bases: its fields
	/// reset, its sound from the defaults, and its colours the list part's
	/// first.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		reset_fields(cx, id);
		let sound = cx.ui.radio_list_defaults.sound;
		let color = cx.ui.windows.part::<ListBoxBase>(id).text_colors[0];
		let state = RadioListState::of_mut(&mut cx.ui.windows, id);
		state.sound = sound;
		state.hover_color = color;
		state.chosen_color = color;
	}

	/// The destructor (0x004259d0), before its virtual bases': its list
	/// reset.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		RadioListState::reset_list(cx, id);
	}

	/// Its fields, its list part and its form reset.
	pub fn reset_list(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		reset_fields(cx, id);
		list_part_reset(cx, id);
		Form::reset_form(cx, id)
	}
}

impl RadioList {
	/// The radio list's constructor: its virtual bases (its form and its list
	/// part), its state's, then its vtables.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		Form::construct(cx, id);
		list_part_construct(cx, id);
		RadioListState::construct(cx, id);
		set_vtables(cx, id);
	}

	/// Its destructor: its vtables, its state's, then its list part's and
	/// its form's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		set_vtables(cx, id);
		RadioListState::destruct(cx, id);
		list_part_destruct(cx, id);
		Form::destruct(cx, id);
	}
}

/// The radio list's vtables: its form's, its surface's and its list part's.
fn set_vtables(cx: &mut UiCx<'_>, id: WindowId) {
	cx.ui.windows.window_mut(id).vtable = civ3_base::vtable!(radio_list_form_vtable);
	cx.ui.windows.part_mut::<Form>(id).surface.surface_vtable = SurfaceClass {
		vtable: civ3_base::vtable!(radio_list_surface_vtable),
		owner_window: Some(id),
	};
	cx.ui.windows.part_mut::<ListBoxBase>(id).vtable = civ3_base::vtable!(radio_list_part_vtable);
}

/// The list part's attach (slot 4; 0x0061c910): the rows measured, then the
/// window made. 3 without a parent, or either's error.
pub fn radio_list_attach(
	cx: &mut UiCx<'_>,
	id: WindowId,
	parent: Option<WindowId>,
	x: i32,
	y: i32,
	flags: u32,
) -> u32 {
	let Some(parent) = parent else {
		return 3;
	};
	let error = RadioListState::measure(cx, id);
	if error != 0 {
		return error;
	}
	make_window(cx, id, parent, x, y, flags)
}

/// The check box's attach: its rows measured, its window made, and its
/// surface's styles and fonts the list part's. 3 without a parent, or the
/// window's error.
pub fn check_box_attach(
	cx: &mut UiCx<'_>,
	id: WindowId,
	parent: Option<WindowId>,
	x: i32,
	y: i32,
	flags: u32,
) -> u32 {
	let Some(parent) = parent else {
		return 3;
	};
	CheckBoxState::measure(cx, id);
	let error = make_window(cx, id, parent, x, y, flags);
	if error != 0 {
		return error;
	}
	let part = cx.ui.windows.part::<ListBoxBase>(id);
	let (colors, shadows, dx, dy, fonts) = (
		part.text_colors,
		part.shadow_colors,
		part.shadow_dx,
		part.shadow_dy,
		part.fonts,
	);
	cx.with_surface(SurfaceAt::Form(id), |calls, s| {
		let style = |k: usize| {
			(
				colors[k] as u32,
				shadows[k] as u32,
				dx[k] as u32,
				dy[k] as u32,
			)
		};
		let (c, sh, dx, dy) = style(0);
		s.set_style0(c, sh, dx, dy);
		let (c, sh, dx, dy) = style(1);
		s.set_style_braces(c, sh, dx, dy);
		let (c, sh, dx, dy) = style(2);
		s.set_style_brackets(c, sh, dx, dy);
		s.set_font(calls.es(), fonts[0], fonts[1], fonts[2], None);
	});
	0
}

/// The list's choice: its callback given the selected row's id, with its
/// result; 0 without one.
pub fn radio_list_chosen(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
	cx.ui.ui_defaults.handling = cx.ui.windows.window(id).parent;
	let Some(callback) = RadioListState::of(&cx.ui.windows, id).on_choice else {
		return 0;
	};
	let chosen = list_box_selected_id(cx, id);
	match callback {
		RadioListChoice::popup_answer_choice => {
			crate::popup::popup_setters::popup_answer_choice(cx, chosen)
		}
		RadioListChoice::era_splash_answer => {
			crate::screens::era_splash::era_splash_answer(cx, chosen)
		}
	}
}

/// Its form refreshed (slot 0x124).
pub fn radio_list_refresh(cx: &mut UiCx<'_>, id: WindowId, unused: u32) -> u32 {
	dispatch::refresh(cx, id)
}

/// The row under the mouse forgotten, and the form refreshed.
pub fn radio_list_forget_hover(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
	let part = cx.ui.windows.part_mut::<ListBoxBase>(id);
	part.hovered_row = -1;
	part.unknown_f8 = -1;
	dispatch::refresh(cx, id)
}

/// The deleting destructor (0x00427120): its destructor, which resets the
/// shared bases first and then destroys the list part and the form, and
/// its storage freed for flag 1.
fn delete_radio_list(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
	RadioList::destruct(cx, id);
	if flags & 1 != 0 {
		cx.ui.windows.free(cx.es, id);
	}
}

/// The deleting destructor through the form's vtable. The original's
/// thunks adjust the form, surface and list-part entries to the complete
/// control.
pub fn radio_list_delete(cx: &mut UiCx<'_>, form: WindowId, flags: u32) {
	delete_radio_list(cx, form, flags);
}

/// Through the surface's vtable.
pub fn radio_list_surface_delete(cx: &mut UiCx<'_>, form: WindowId, flags: u32) {
	delete_radio_list(cx, form, flags);
}

/// Through the list part's vtable.
pub fn radio_list_part_delete(cx: &mut UiCx<'_>, part: WindowId, flags: u32) {
	delete_radio_list(cx, part, flags);
}

pub fn radio_list_slot_58(cx: &mut UiCx<'_>, form: WindowId) -> u32 {
	radio_list_paint(cx, form)
}

pub fn radio_list_slot_6c(cx: &mut UiCx<'_>, form: WindowId, x: i32, y: i32) -> u32 {
	radio_list_mouse_move(cx, form, x, y)
}

pub fn radio_list_slot_70(cx: &mut UiCx<'_>, form: WindowId, x: i32, y: i32) -> u32 {
	radio_list_forget_hover(cx, form, x, y)
}

pub fn radio_list_slot_78(cx: &mut UiCx<'_>, form: WindowId, x: i32, y: i32) -> u32 {
	radio_list_mouse_down(cx, form, x, y)
}

pub fn radio_list_slot_90(cx: &mut UiCx<'_>, form: WindowId, key: u32) -> u32 {
	radio_list_key_down(cx, form, key)
}

pub fn radio_list_slot_98(cx: &mut UiCx<'_>, form: WindowId, x: i32, y: i32) -> u32 {
	radio_list_chosen(cx, form, x, y)
}

pub fn radio_list_slot_f0(cx: &mut UiCx<'_>, form: WindowId, state: u32) -> u32 {
	radio_list_refresh(cx, form, state)
}

pub fn radio_list_part_attach(
	cx: &mut UiCx<'_>,
	part: WindowId,
	parent: Option<WindowId>,
	x: i32,
	y: i32,
	flags: u32,
) -> u32 {
	radio_list_attach(cx, part, parent, x, y, flags)
}

pub fn radio_list_part_paint(cx: &mut UiCx<'_>, part: WindowId) -> u32 {
	radio_list_paint(cx, part)
}
