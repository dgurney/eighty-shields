//! The popup's choices' attach by their kind, their measure and count,
//! their rows' allocation, their deleting destructors, and their
//! constructor and destructor, which the original leaves to its members'.

use civ3_engine::arena::ArenaRef;
use civ3_engine::pcx::SurfaceClass;
use civ3_engine::regions::WindowId;

use crate::check_box::CheckBoxState;
use crate::choice_grid::ChoiceGridState;
use crate::controls::choice_grid::{
	choice_grid_attach, choice_grid_prepare, choice_grid_set_arena,
};
use crate::controls::list_box::list_box_attach;
use crate::controls::list_part::{list_part_set_allocation, list_part_set_arena};
use crate::controls::radio_list::{check_box_attach, radio_list_attach};
use crate::controls::text_field::text_field_group_make;
use crate::engine::form::Form;
use crate::list_box::{ListBox, ListBoxBase};
use crate::popup::PopupChoices;
use crate::radio_list::RadioListState;
use crate::state::UiCx;
use crate::text_field_group::TextFieldGroupState;

/// The list part's allocation or arena set around each control's reset:
/// the radio list's, the list box's, the check box's, the grid's (its own
/// setter) and the text fields'.
fn prepare(
	cx: &mut UiCx<'_>,
	id: WindowId,
	set_part: &dyn Fn(&mut UiCx<'_>, WindowId) -> u32,
	set_grid: &dyn Fn(&mut UiCx<'_>, WindowId) -> u32,
) -> u32 {
	RadioListState::reset_list(cx, id);
	let error = set_part(cx, id);
	if error != 0 {
		return error;
	}
	ListBox::clear(cx, id);
	let error = set_part(cx, id);
	if error != 0 {
		return error;
	}
	CheckBoxState::reset_control(cx, id);
	let error = set_part(cx, id);
	if error != 0 {
		return error;
	}
	let error = set_grid(cx, id);
	if error != 0 {
		return error;
	}
	TextFieldGroupState::reset_fields(cx, id);
	set_part(cx, id)
}

/// The choices' destructor, and their storage freed where `free`.
fn delete_choices(cx: &mut UiCx<'_>, id: WindowId, free: bool) -> WindowId {
	PopupChoices::destruct(cx, id);
	if free {
		cx.ui.windows.free(cx.es, id);
	}
	id
}

/// The deleting destructor of the choices' form.
pub fn popup_choices_delete(cx: &mut UiCx<'_>, form: WindowId, free: bool) -> WindowId {
	delete_choices(cx, form, free)
}

/// Of their surface (their form's).
pub fn popup_choices_surface_delete(cx: &mut UiCx<'_>, form: WindowId, free: bool) -> WindowId {
	delete_choices(cx, form, free)
}

/// Of their list part.
pub fn popup_choices_part_delete(cx: &mut UiCx<'_>, part: WindowId, free: bool) -> WindowId {
	delete_choices(cx, part, free)
}

impl PopupChoices {
	/// The choices' constructor (0x00619150): their list box, then their
	/// controls' states, then their classes' vtables.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		ListBox::construct(cx, id);
		RadioListState::construct(cx, id);
		CheckBoxState::construct(cx, id);
		ChoiceGridState::construct(cx, id);
		TextFieldGroupState::construct(cx, id);
		PopupChoices::set_class(cx, id);
	}

	/// Their destructor: their classes' vtables, their states' destructors
	/// from the last, then their list box's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		PopupChoices::set_class(cx, id);
		TextFieldGroupState::destruct(cx, id);
		ChoiceGridState::destruct(cx, id);
		CheckBoxState::destruct(cx, id);
		RadioListState::destruct(cx, id);
		ListBox::destruct(cx, id);
	}

	fn set_class(cx: &mut UiCx<'_>, id: WindowId) {
		cx.ui.windows.window_mut(id).vtable = civ3_base::vtable!(POPUP_CHOICES_FORM_VTABLE);
		cx.ui.windows.part_mut::<Form>(id).surface.surface_vtable = SurfaceClass {
			vtable: civ3_base::vtable!(POPUP_CHOICES_SURFACE_VTABLE),
			owner_window: Some(id),
		};
		cx.ui.windows.part_mut::<ListBoxBase>(id).vtable =
			civ3_base::vtable!(POPUP_CHOICES_PART_VTABLE);
		cx.ui.windows.part_mut::<ListBox>(id).vtable = civ3_base::vtable!(POPUP_CHOICES_VTABLE);
	}

	/// The control of their kind attached in `parent` at (x, y);
	/// `no_choice` for none.
	pub fn attach(
		cx: &mut UiCx<'_>,
		id: WindowId,
		parent: Option<WindowId>,
		x: i32,
		y: i32,
		flags: u32,
		no_choice: u32,
	) -> u32 {
		match cx.ui.windows.part::<PopupChoices>(id).kind {
			PopupChoices::CHECK_KIND => check_box_attach(cx, id, parent, x, y, flags),
			PopupChoices::LIST_KIND => list_box_attach(cx, id, parent, x, y, flags) as u32,
			PopupChoices::TEXT_KIND => text_field_group_make(cx, id, parent, x, y, flags),
			PopupChoices::GRID_KIND => choice_grid_attach(cx, id, parent, x, y, flags),
			PopupChoices::RADIO_KIND => radio_list_attach(cx, id, parent, x, y, flags),
			_ => no_choice,
		}
	}

	/// Their kind (its bits of the kinds), then their attach, 3 for none.
	pub fn set_kind(
		cx: &mut UiCx<'_>,
		id: WindowId,
		kind: u32,
		parent: Option<WindowId>,
		x: i32,
		y: i32,
		flags: u32,
	) -> u32 {
		cx.ui.windows.part_mut::<PopupChoices>(id).kind = kind & PopupChoices::KIND_MASK;
		PopupChoices::attach(cx, id, parent, x, y, flags, 3)
	}

	/// Their measure, by their kind: the size the control is made with.
	pub fn measure_choices(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		match cx.ui.windows.part::<PopupChoices>(id).kind {
			PopupChoices::CHECK_KIND => CheckBoxState::measure(cx, id),
			PopupChoices::LIST_KIND => ListBox::draw_list(cx, id),
			PopupChoices::TEXT_KIND => TextFieldGroupState::layout(cx, id),
			PopupChoices::GRID_KIND => ChoiceGridState::layout(cx, id),
			PopupChoices::RADIO_KIND => RadioListState::measure(cx, id),
			_ => {
				let part = cx.ui.windows.part_mut::<ListBoxBase>(id);
				part.window_width = 0;
				part.window_height = 0;
				0
			}
		}
	}

	/// Their count: the rows', or the grid's pictures'.
	pub fn choice_count(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		match cx.ui.windows.part::<PopupChoices>(id).kind {
			PopupChoices::CHECK_KIND
			| PopupChoices::LIST_KIND
			| PopupChoices::TEXT_KIND
			| PopupChoices::RADIO_KIND => cx.ui.windows.part::<ListBoxBase>(id).rows.list.count as u32,
			PopupChoices::GRID_KIND => {
				ChoiceGridState::of(&cx.ui.windows, id).pictures.list.count as u32
			}
			_ => 0,
		}
	}

	/// Their rows' allocation of `bytes` (the heap for 0).
	pub fn set_allocation(cx: &mut UiCx<'_>, id: WindowId, bytes: i32) -> u32 {
		prepare(
			cx,
			id,
			&|cx, id| list_part_set_allocation(cx, id, bytes),
			&|cx, id| choice_grid_prepare(cx, id, bytes),
		)
	}

	/// Their rows' arena.
	pub fn set_arena(cx: &mut UiCx<'_>, id: WindowId, arena: Option<ArenaRef>) -> u32 {
		prepare(
			cx,
			id,
			&|cx, id| {
				list_part_set_arena(cx, id, arena);
				0
			},
			&|cx, id| {
				choice_grid_set_arena(cx, id, arena);
				0
			},
		)
	}
}
