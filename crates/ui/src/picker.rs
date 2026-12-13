//! The picker (constructor 0x006208a0), a drop-down choice, its current
//! choice shown in a field with a button beside it, which opens either a
//! popup of the choices (where it has a parent, `ComboBox::set_list_overlap`) or its
//! own drop list, a list box. The game's screens make them for their choices
//! of a civilization, a difficulty, a map size and the like.
//!
//! A picker is not a window: the screens hold theirs by value and the game's
//! interface makes some on the heap, and its field, its popup and its drop
//! list keep a pointer to it. So every picker is an entry of the interface's
//! arena of pickers (`Windows::pickers`), whose handles are the
//! engine's `SnippetComboBox` (the text snippets keep one), made with its
//! holder; the holder's field is its handle. An entry is the picker's base
//! and its class, one variant per original class derived from `ComboBox`, which
//! holds that class's fields past the base and which dispatch matches
//! (`controls::picker_classes`).

use civ3_base::arena::Arena;
use civ3_base::layout::{Layout, OriginalLayout};
use civ3_base::{Fields, Vtable};
use civ3_engine::drawing::FontRef;
use civ3_engine::flc::SpriteRef;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::snippets::{ComboBoxObject, SnippetComboBox};
use civ3_engine::state::EngineState;
use std::ops::{Index, IndexMut};

use crate::controls::FlatButton;
use crate::drop_list::ComboBoxListBox;
use crate::engine::form::GraphicWindow;
use crate::gamespy_staging::NetStagingComboBox;
use crate::governor::GovernorComboBox;
use crate::mp_setup_screen::NetSetupComboBox;
use crate::player_setup::PlayerSetupComboBox;
use crate::popup::BasePopup;
use crate::preferences_screen::PreferencesComboBox;
use crate::screens::remaster_settings::RemasterComboBox;
use crate::victory_status::HistographComboBox;
use crate::windows::{ClassId, Embedded, WindowClass, Windows};

/// A picker: its entry's handle in the interface's arena of pickers, which
/// is the engine's handle of the picker the text snippets keep.
pub type ComboBoxRef = SnippetComboBox;

/// `CBTopBar` (constructor 0x00621d30; vtables
/// combo_box_top_bar_vtable, 0x00672328, and its surface's
/// combo_box_top_bar_surface_vtable, 0x00672310), 0x588 bytes: the field the
/// choice is shown in, a form that knows its picker.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct ComboBoxTopBar {
	#[hash(skip)]
	pub form: GraphicWindow,
	/// 0x574, the picker it shows, 0 from the constructor
	#[hash(skip)]
	pub picker: Option<ComboBoxRef>,
	/// 0x578, the field less the button
	pub text_area: UiRect,
}

/// `CBListPop` (vtables combo_box_list_popup_vtable, 0x00672160, and its
/// surface's combo_box_list_popup_surface_vtable, 0x00672148): the popup of a
/// picker's choices, its owner told of a choice. Its picker is at the
/// popup's size, 0x2134.
#[derive(Clone, Debug)]
pub struct ComboBoxListPopup {
	pub popup: BasePopup,
	/// 0x2134, the owner told of a choice
	pub picker: Option<ComboBoxRef>,
}

impl WindowClass for ComboBoxTopBar {
	const CLASS: ClassId = ClassId::ComboBoxTopBar;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		Self {
			form: GraphicWindow::zeroed(windows, es),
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

impl WindowClass for ComboBoxListPopup {
	const CLASS: ClassId = ClassId::ComboBoxListPopup;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		Self {
			popup: BasePopup::zeroed(windows, es),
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

/// `ComboBox` (vtable combo_box_vtable, 0x00671f9c), 0x34bc bytes:
/// the picker's base, as far as its methods read it.
#[derive(Clone, Debug)]
pub struct ComboBox {
	/// The picker's class's vtable, its identity: what its constructors and
	/// destructors write.
	pub vtable: Vtable,
	/// 0x0004, 1 from the constructor
	pub enabled: u8,
	/// 0x0005, `ComboBox` flags
	pub flags: u8,
	/// 0x0008, where the picker was made
	pub origin_x: i32,
	/// 0x000c
	pub origin_y: i32,
	/// 0x0010, the width passed to `ComboBox::update_list_box_position_and_size`
	pub button_width: i32,
	/// 0x0014, the height passed to `ComboBox::update_list_box_position_and_size`
	pub list_height: i32,
	/// 0x0018, the button's height below the field
	pub drop_offset: i32,
	/// 0x001c, the id of the choice shown, -1 from the constructor
	pub selected_id: i32,
	/// 0x0020, cleared only by ComboBox::ComboBox before the embedded popup.
	pub reserved_before_popup: i32,
	/// 0x0024, the popup of its choices
	pub popup: Embedded<ComboBoxListPopup>,
	/// 0x215c
	pub top_bar: Embedded<ComboBoxTopBar>,
	/// 0x26e4
	pub button: Embedded<FlatButton>,
	/// 0x2db8, its own list box
	pub list_box: Embedded<ComboBoxListBox>,
	/// 0x3494, its field's sprites: the left end, the middle tiled between
	/// and the right end, picker_topbar's where none is given
	pub top_bar_sprites: [Option<SpriteRef>; 3],
	/// 0x34a0, the button's three states'
	pub button_sprites: [Option<SpriteRef>; 3],
	/// 0x34ac, the window it is made in (`ComboBox::init`'s), 0 from the
	/// constructor
	pub window: Option<WindowId>,
	/// 0x34b0, the window its popup opens over, from `ComboBox::set_list_overlap`
	pub list_overlap: Option<WindowId>,
	/// 0x34b4, given to the drop list where it is set
	pub list_font: Option<FontRef>,
	/// 0x34b8, the last word cleared by ComboBox::ComboBox. No reader.
	pub reserved_tail: i32,
}

impl ComboBox {
	pub const SIZE: u32 = 0x34bc;
	/// Where its popup is in it.
	pub const POPUP_AT: u32 = 0x24;

	// ComboBox::Flag
	/// Its field's background filled and styled before its text [guess].
	pub const DRAWS_BACKGROUND: u8 = 0x1;
	/// Its choices shown.
	pub const OPEN: u8 = 0x2;
	/// Its choices in its popup, over `list_overlap`.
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
			selected_id: 0,
			reserved_before_popup: 0,
			popup: windows.make::<ComboBoxListPopup>(es),
			top_bar: windows.make::<ComboBoxTopBar>(es),
			button: windows.make::<FlatButton>(es),
			list_box: windows.make::<ComboBoxListBox>(es),
			top_bar_sprites: [None; 3],
			button_sprites: [None; 3],
			window: None,
			list_overlap: None,
			list_font: None,
			reserved_tail: 0,
		}
	}

	/// The windows it holds by value.
	pub fn embedded(&self, out: &mut Vec<WindowId>) {
		out.push(self.popup.id);
		out.push(self.top_bar.id);
		out.push(self.button.id);
		out.push(self.list_box.id);
	}
}

/// A picker's class and the class's fields past the picker's base: one
/// variant per original class derived from `ComboBox`.
#[derive(Clone, Debug)]
pub enum ComboBoxClass {
	/// combo_box_vtable, 0x00671f9c
	ComboBox,
	/// replay_combo_box_vtable, 0x0066e9a8
	ReplayComboBox,
	/// linked_combo_box_vtable, 0x00669064
	LinkedComboBox,
	/// filters_combo_box_vtable, 0x00666e50
	FiltersComboBox,
	/// preferences_combo_box_vtable, 0x0066e798
	PreferencesComboBox(Box<PreferencesComboBox>),
	/// player_setup_combo_box_vtable, 0x0066e460
	PlayerSetupComboBox(Box<PlayerSetupComboBox>),
	/// net_setup_combo_box_vtable, 0x006676b0
	NetSetupComboBox(Box<NetSetupComboBox>),
	/// histograph_combo_box_vtable, 0x0066d4f0
	HistographComboBox(Box<HistographComboBox>),
	/// governor_combo_box_vtable, 0x0066d000
	GovernorComboBox(Box<GovernorComboBox>),
	/// net_staging_combo_box_vtable, 0x00667848
	NetStagingComboBox(Box<NetStagingComboBox>),
	/// The remaster's settings dialog's own, whose vtable is the remaster's.
	RemasterComboBox(Box<RemasterComboBox>),
}

/// A picker of the arena: its base and its class.
#[derive(Clone, Debug)]
pub struct ComboBoxEntry {
	pub picker: ComboBox,
	pub class: ComboBoxClass,
}

/// The interface's arena of pickers (`Windows::pickers`), which
/// `Windows::make_picker` and `free_picker` fill and empty. Its handles are
/// the engine's `SnippetComboBox`s.
#[derive(Debug, Default)]
pub struct ComboBoxes {
	arena: Arena<ComboBoxEntry>,
}

impl ComboBoxes {
	/// A picker put in the arena.
	pub(crate) fn insert(&mut self, entry: ComboBoxEntry) -> ComboBoxRef {
		self.arena.insert(entry).cast::<ComboBoxObject>()
	}

	/// The picker taken out of the arena.
	pub(crate) fn remove(&mut self, picker: ComboBoxRef) -> ComboBoxEntry {
		self.arena
			.remove(picker.cast())
			.unwrap_or_else(|| panic!("{picker:?} freed twice"))
	}

	pub fn contains(&self, picker: ComboBoxRef) -> bool {
		self.arena.contains(picker.cast())
	}

	pub fn get(&self, picker: ComboBoxRef) -> Option<&ComboBoxEntry> {
		self.arena.get(picker.cast())
	}
}

/// A picker held by value in a window's data: its handle in the arena of
/// pickers, with the original layout of the whole picker of class `T`
/// (whose struct lays out its fields from the picker's base's end).
pub struct HeldComboBox<T> {
	pub picker: ComboBoxRef,
	class: std::marker::PhantomData<fn() -> T>,
}

impl<T> HeldComboBox<T> {
	pub const fn new(picker: ComboBoxRef) -> Self {
		Self {
			picker,
			class: std::marker::PhantomData,
		}
	}
}

impl<T> Clone for HeldComboBox<T> {
	fn clone(&self) -> Self {
		*self
	}
}
impl<T> Copy for HeldComboBox<T> {}
impl<T> PartialEq for HeldComboBox<T> {
	fn eq(&self, other: &Self) -> bool {
		self.picker == other.picker
	}
}
impl<T> Eq for HeldComboBox<T> {}
impl<T> std::fmt::Debug for HeldComboBox<T> {
	fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
		write!(f, "HeldComboBox({:?})", self.picker)
	}
}
impl<T: OriginalLayout> OriginalLayout for HeldComboBox<T> {
	const LAYOUT: Layout = T::LAYOUT;
}

impl Index<ComboBoxRef> for ComboBoxes {
	type Output = ComboBoxEntry;
	#[track_caller]
	fn index(&self, picker: ComboBoxRef) -> &ComboBoxEntry {
		&self.arena[picker.cast()]
	}
}

impl IndexMut<ComboBoxRef> for ComboBoxes {
	#[track_caller]
	fn index_mut(&mut self, picker: ComboBoxRef) -> &mut ComboBoxEntry {
		&mut self.arena[picker.cast()]
	}
}
