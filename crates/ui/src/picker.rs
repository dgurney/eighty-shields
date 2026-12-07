//! The picker (constructor 0x006208a0), a drop-down choice, its current
//! choice shown in a field with a button beside it, which opens either a
//! popup of the choices (where it has a parent, `Picker::set_parent`) or its
//! own drop list, a list box. The game's screens make them for their choices
//! of a civilization, a difficulty, a map size and the like.
//!
//! A picker is not a window: the screens hold theirs by value and the game's
//! interface makes some on the heap, and its field, its popup and its drop
//! list keep a pointer to it. So every picker is an entry of the interface's
//! arena of pickers (`Windows::pickers`), whose handles are the
//! engine's `SnippetPicker` (the text snippets keep one), made with its
//! holder; the holder's field is its handle. An entry is the picker's base
//! and its class, one variant per original class derived from `Picker`, which
//! holds that class's fields past the base and which dispatch matches
//! (`controls::picker_classes`).

use civ3_base::arena::Arena;
use civ3_base::layout::{Layout, OriginalLayout};
use civ3_base::{Fields, Vtable};
use civ3_engine::drawing::DrawingFontRef;
use civ3_engine::flc::SpriteRef;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::snippets::{PickerObject, SnippetPicker};
use civ3_engine::state::EngineState;
use std::ops::{Index, IndexMut};

use crate::controls::Button;
use crate::drop_list::DropList;
use crate::engine::form::Form;
use crate::gamespy_staging::GamespyPicker;
use crate::governor::GovernorPicker;
use crate::mp_setup_screen::MpSetupSlot;
use crate::player_setup::PlayerSetupPicker;
use crate::popup::Popup;
use crate::preferences_screen::AudioPicker;
use crate::screens::remaster_settings::RemasterPicker;
use crate::victory_status::VictoryStatusPicker;
use crate::windows::{ClassId, Embedded, WindowClass, Windows};

/// A picker: its entry's handle in the interface's arena of pickers, which
/// is the engine's handle of the picker the text snippets keep.
pub type PickerRef = SnippetPicker;

/// `civ3::PickerField` (constructor 0x00621d30; vtables
/// picker_field_vtable, 0x00672328, and its surface's
/// picker_field_surface_vtable, 0x00672310), 0x588 bytes: the field the
/// choice is shown in, a form that knows its picker.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct PickerField {
	#[hash(skip)]
	pub form: Form,
	/// 0x574, the picker it shows, 0 from the constructor
	#[hash(skip)]
	pub picker: Option<PickerRef>,
	/// 0x578, the field less the button
	pub text_area: UiRect,
}

/// `civ3::PickerPopup` (vtables picker_popup_vtable, 0x00672160, and its
/// surface's picker_popup_surface_vtable, 0x00672148): the popup of a
/// picker's choices, its owner told of a choice. Its picker is at the
/// popup's size, 0x2134.
#[derive(Clone, Debug)]
pub struct PickerPopup {
	pub popup: Popup,
	/// 0x2134, the owner told of a choice
	pub picker: Option<PickerRef>,
}

impl WindowClass for PickerField {
	const CLASS: ClassId = ClassId::PickerField;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		Self {
			form: Form::zeroed(windows, es),
			..Self::default()
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.form.embedded(out);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.form.dropped(es);
	}
}

impl WindowClass for PickerPopup {
	const CLASS: ClassId = ClassId::PickerPopup;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		Self {
			popup: Popup::zeroed(windows, es),
			picker: None,
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.popup.embedded(out);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.popup.dropped(es);
	}
}

/// `civ3::Picker` (vtable engine_picker_vtable, 0x00671f9c), 0x34bc bytes:
/// the picker's base, as far as its methods read it.
#[derive(Clone, Debug)]
pub struct Picker {
	/// The picker's class's vtable, its identity: what its constructors and
	/// destructors write.
	pub vtable: Vtable,
	/// 0x0004, 1 from the constructor
	pub enabled: u8,
	/// 0x0005, `Picker` flags
	pub flags: u8,
	/// 0x0008, where the picker was made
	pub origin_x: i32,
	/// 0x000c
	pub origin_y: i32,
	/// 0x0010, the width passed to `Picker::place`
	pub button_width: i32,
	/// 0x0014, the height passed to `Picker::place`
	pub list_height: i32,
	/// 0x0018, the button's height below the field
	pub drop_offset: i32,
	/// 0x001c, the id of the choice shown, -1 from the constructor
	pub chosen: i32,
	/// 0x0020, 0 from the constructor
	pub unknown_20: i32,
	/// 0x0024, the popup of its choices
	pub popup: Embedded<PickerPopup>,
	/// 0x215c
	pub field: Embedded<PickerField>,
	/// 0x26e4
	pub button: Embedded<Button>,
	/// 0x2db8, its own list box
	pub drop_list: Embedded<DropList>,
	/// 0x3494, its field's sprites: the left end, the middle tiled between
	/// and the right end [guess], picker_topbar's where none is given
	pub field_sprites: [Option<SpriteRef>; 3],
	/// 0x34a0, the button's three states'
	pub button_sprites: [Option<SpriteRef>; 3],
	/// 0x34ac, the window it is made in (`Picker::create`'s), 0 from the
	/// constructor
	pub window: Option<WindowId>,
	/// 0x34b0, the window its popup opens over, from `Picker::set_parent`
	pub parent: Option<WindowId>,
	/// 0x34b4, given to the drop list where it is set
	pub list_font: Option<DrawingFontRef>,
	/// 0x34b8, 0 from the constructor
	pub unknown_34b8: i32,
}

impl Picker {
	pub const SIZE: u32 = 0x34bc;
	/// Where its popup is in it.
	pub const POPUP_AT: u32 = 0x24;

	// Picker::Flag
	/// Its field's background filled and styled before its text [guess].
	pub const DRAWS_BACKGROUND: u8 = 0x1;
	/// Its choices shown.
	pub const OPEN: u8 = 0x2;
	/// Its choices in its popup, over `parent`.
	pub const WITH_POPUP: u8 = 0x4;
	/// Its text drawn at (4, 4) rather than in the field [guess].
	pub const CENTRED: u8 = 0x8;

	/// The picker zero-filled, as its holder's storage is before its
	/// constructor: its popup, field, button and drop list made first.
	pub fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		Self {
			vtable: Vtable::NONE,
			enabled: 0,
			flags: 0,
			origin_x: 0,
			origin_y: 0,
			button_width: 0,
			list_height: 0,
			drop_offset: 0,
			chosen: 0,
			unknown_20: 0,
			popup: windows.make::<PickerPopup>(es),
			field: windows.make::<PickerField>(es),
			button: windows.make::<Button>(es),
			drop_list: windows.make::<DropList>(es),
			field_sprites: [None; 3],
			button_sprites: [None; 3],
			window: None,
			parent: None,
			list_font: None,
			unknown_34b8: 0,
		}
	}

	/// The windows it holds by value.
	pub fn embedded(&self, out: &mut Vec<WindowId>) {
		out.push(self.popup.id);
		out.push(self.field.id);
		out.push(self.button.id);
		out.push(self.drop_list.id);
	}
}

/// A picker's class and the class's fields past the picker's base: one
/// variant per original class derived from `Picker`.
#[derive(Clone, Debug)]
pub enum PickerClass {
	/// engine_picker_vtable, 0x00671f9c
	Picker,
	/// replay_picker_vtable, 0x0066e9a8
	ReplayPicker,
	/// picker_vtable, 0x00669064
	CivilopediaPicker,
	/// mp_filters_picker_vtable, 0x00666e50
	MpFiltersPicker,
	/// preferences_picker_vtable, 0x0066e798
	AudioPicker(Box<AudioPicker>),
	/// player_setup_picker_vtable, 0x0066e460
	PlayerSetupPicker(Box<PlayerSetupPicker>),
	/// mp_setup_slot_vtable, 0x006676b0
	MpSetupSlot(Box<MpSetupSlot>),
	/// victory_status_picker_vtable, 0x0066d4f0
	VictoryStatusPicker(Box<VictoryStatusPicker>),
	/// governor_picker_vtable, 0x0066d000
	GovernorPicker(Box<GovernorPicker>),
	/// gamespy_picker_vtable, 0x00667848
	GamespyPicker(Box<GamespyPicker>),
	/// The remaster's settings dialog's own, whose vtable is the remaster's.
	RemasterPicker(Box<RemasterPicker>),
}

/// A picker of the arena: its base and its class.
#[derive(Clone, Debug)]
pub struct PickerEntry {
	pub picker: Picker,
	pub class: PickerClass,
}

/// The interface's arena of pickers (`Windows::pickers`), which
/// `Windows::make_picker` and `free_picker` fill and empty. Its handles are
/// the engine's `SnippetPicker`s.
#[derive(Debug, Default)]
pub struct Pickers {
	arena: Arena<PickerEntry>,
}

impl Pickers {
	/// A picker put in the arena.
	pub(crate) fn insert(&mut self, entry: PickerEntry) -> PickerRef {
		self.arena.insert(entry).cast::<PickerObject>()
	}

	/// The picker taken out of the arena.
	pub(crate) fn remove(&mut self, picker: PickerRef) -> PickerEntry {
		self.arena
			.remove(picker.cast())
			.unwrap_or_else(|| panic!("{picker:?} freed twice"))
	}

	pub fn contains(&self, picker: PickerRef) -> bool {
		self.arena.contains(picker.cast())
	}

	pub fn get(&self, picker: PickerRef) -> Option<&PickerEntry> {
		self.arena.get(picker.cast())
	}
}

/// A picker held by value in a window's data: its handle in the arena of
/// pickers, with the original layout of the whole picker of class `T`
/// (whose struct lays out its fields from the picker's base's end).
pub struct HeldPicker<T> {
	pub picker: PickerRef,
	class: std::marker::PhantomData<fn() -> T>,
}

impl<T> HeldPicker<T> {
	pub const fn new(picker: PickerRef) -> Self {
		Self {
			picker,
			class: std::marker::PhantomData,
		}
	}
}

impl<T> Clone for HeldPicker<T> {
	fn clone(&self) -> Self {
		*self
	}
}
impl<T> Copy for HeldPicker<T> {}
impl<T> PartialEq for HeldPicker<T> {
	fn eq(&self, other: &Self) -> bool {
		self.picker == other.picker
	}
}
impl<T> Eq for HeldPicker<T> {}
impl<T> std::fmt::Debug for HeldPicker<T> {
	fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
		write!(f, "HeldPicker({:?})", self.picker)
	}
}
impl<T: OriginalLayout> OriginalLayout for HeldPicker<T> {
	const LAYOUT: Layout = T::LAYOUT;
}

impl Index<PickerRef> for Pickers {
	type Output = PickerEntry;
	#[track_caller]
	fn index(&self, picker: PickerRef) -> &PickerEntry {
		&self.arena[picker.cast()]
	}
}

impl IndexMut<PickerRef> for Pickers {
	#[track_caller]
	fn index_mut(&mut self, picker: PickerRef) -> &mut PickerEntry {
		&mut self.arena[picker.cast()]
	}
}
