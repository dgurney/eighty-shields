//! The radio list (constructor 0x0061c7e0), rows of which the player picks
//! one, each with a picture of whether it is the one: the popups' choices
//! of kind 16. Laid out as the check box (`crate::check_box`): the form it
//! is drawn in and its list's part, whose rows are a name list, and its own
//! part, whose form and list part are the window that holds it.

use civ3_base::Fields;
use civ3_base::literals::Text;
use civ3_engine::flc::SpriteRef;
use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;

use crate::engine::form::GraphicWindow;
use crate::list_box::ListBoxBase;
use crate::windows::{Class, ClassId, WindowClass, Windows, not_derived};

/// A radio list's callback of its chosen row's index (0x10), which nothing
/// sets: no callback can be one.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum RadioButtonRow {}
civ3_base::pointer_layout!(RadioButtonRow);

/// A radio list's callback of its chosen row's id (0x14), by its original
/// function: the popups' answer, and the era splash's.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum RadioButtonChoice {
	PopupAnswerChoice,
	EraSplashAnswer,
}
civ3_base::pointer_layout!(RadioButtonChoice);

/// `civ3::RadioButtonState`: the radio list's own part, after the original's
/// vbptr and before its two vtordisps.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
#[layout(size = 0x2c)]
pub struct RadioButtonState {
	/// 0x04, radio_list_defaults' first three words: a row not chosen, the
	/// chosen row and the row under the mouse
	#[layout(offset = 0x04)]
	#[hash(skip)]
	pub images: [Option<SpriteRef>; 3],
	/// 0x10, cdecl, called with the chosen row's index, or null
	#[hash(skip)]
	pub on_row: Option<RadioButtonRow>,
	/// 0x14, cdecl, called with the chosen row's id, or null
	#[hash(skip)]
	pub on_choice: Option<RadioButtonChoice>,
	/// 0x18, the text colours of the row under the mouse and of the chosen
	/// row: the list part's first colour, from the constructor
	pub hover_color: i32,
	/// 0x1c
	pub chosen_color: i32,
	/// 0x20, the mouse's moving onto a row's, radio_list_defaults' fourth
	/// word
	#[hash(skip)]
	pub sound: Option<Text>,
}

impl RadioButtonState {
	/// The state of the window that holds one: a radio list's own, or the
	/// popup's choices' shared one.
	#[track_caller]
	pub fn of(windows: &Windows, id: WindowId) -> &RadioButtonState {
		match &windows[id].class {
			Class::RadioButton(part) => &part.state,
			Class::Dialogs(choices) => &choices.radio_list_storage,
			class => not_derived(class.id(), "RadioButtonState"),
		}
	}

	#[track_caller]
	pub fn of_mut(windows: &mut Windows, id: WindowId) -> &mut RadioButtonState {
		match &mut windows[id].class {
			Class::RadioButton(part) => &mut part.state,
			Class::Dialogs(choices) => &mut choices.radio_list_storage,
			class => not_derived(class.id(), "RadioButtonState"),
		}
	}
}

/// `RadioButton` (vtable radio_button_form_vtable, 0x00666778; its
/// surface's radio_button_surface_vtable, 0x00666764; its list part's
/// radio_button_part_vtable, 0x00666758).
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct RadioButton {
	#[hash(skip)]
	pub form: GraphicWindow,
	/// 0x574
	#[hash(skip)]
	pub part: ListBoxBase,
	/// 0x670
	pub state: RadioButtonState,
}

impl WindowClass for RadioButton {
	const CLASS: ClassId = ClassId::RadioButton;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		Self {
			form: GraphicWindow::zeroed(windows, es),
			part: ListBoxBase::zeroed(es),
			..Self::default()
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.form.embedded(out);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.form.dropped(es);
		self.part.dropped(es);
	}
}

/// The radio lists' defaults (radio_list_defaults, 0x007303f0): their
/// pictures and the sound of the mouse onto a row.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct RadioButtonDefaults {
	#[hash(skip)]
	pub images: [Option<SpriteRef>; 3],
	#[hash(skip)]
	pub sound: Option<Text>,
}
