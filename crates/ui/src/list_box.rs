//! The list box, a control of rows of text, each with an id, that the player
//! picks one of, scrolled when they do not all fit (the scenario list's box
//! and the file browser's are ones); its list part, which the check box, the
//! choice grid, the radio list, the text field group and the popups' choices
//! have too; and the list box that keeps a value of each row.
//!
//! The original's list box is an MSVC class with two virtual bases (C3X's
//! Base_List_Box): its own fields at 0x00 to 0x5f, then the form it is drawn
//! in at 0x64 and its list's part at 0x5dc, each after a displacement. Here
//! the form is first, as every window class's is, then the part, then the
//! box's own fields; their comments give the original's offsets in the
//! box's own part, and the whole object has the original's size.
//!
//! A function over a list part, a choice control's state or a list box's
//! form takes the window that holds it: the stand-alone control and the
//! popups' choices alike pass their own form and part (`this, this`), so the
//! form, the part and the state are always one window's.

use civ3_base::{Fields, Vtable};
use civ3_engine::arena::{Arena, ArenaRef};
use civ3_engine::drawing::DrawingFontRef;
use civ3_engine::frame::SurfaceFrameRef;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::state::EngineState;
use civ3_engine::ui::name_list::NameList;

use crate::city::{city_form, city_form_methods, city_form_production};
use crate::civilopedia::civilopedia_section;
use crate::controls::file_browser_setup;
use crate::engine::form::Form;
use crate::screens::scenario_screen;
use crate::state::UiCx;
use crate::windows::{Class, ClassId, Held, Part, WindowClass, Windows};

/// `civ3::ListBoxBase`, the list's part (vtable list_part_vtable,
/// 0x006716d4), 0xfc bytes: the list box's second virtual base, and the
/// second base of the check box, the choice grid, the radio list and the
/// text field group, with its own slot 4 (`attach_to`): its place, size and
/// look, which the box's owner sets before it attaches the box
/// (`list_part_set_bounds`, `list_part_set_fonts` and
/// `list_set_normal_text_style` take it), and its rows. Its reset
/// (`list_part_reset`) empties the rows and sets the rest from its
/// defaults.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct ListBoxBase {
	/// The part's class: what its constructors write (`part_class`).
	///
	/// A part's `Default` has no arena (a handle to none): its holder's
	/// `zeroed` makes it with `ListBoxBase::zeroed`.
	pub vtable: Vtable,
	/// 0x04, the rows' own arena, of `allocation_bytes`: an entry of the
	/// engine's arenas, since the rows keep a pointer to it.
	#[hash(skip)]
	pub arena: Held<Arena>,
	/// 0x1c, an arena of the owner's for the rows (`list_part_set_arena`)
	#[hash(skip)]
	pub external_arena: Option<ArenaRef>,
	/// 0x20, the rows' arena's size; 0 for the heap, -1 for none set
	pub allocation_bytes: i32,
	/// 0x24, its look (`Look`): which of its size it keeps and whether it
	/// tells its parent of a choice; 3 once its bounds are set.
	pub flags: u32,
	/// 0x28, in its parent
	pub x: i32,
	/// 0x2c
	pub y: i32,
	/// 0x30
	pub width: i32,
	/// 0x34
	pub height: i32,
	/// 0x38, which a row's text leaves at its left (the radio list's and the
	/// check box's pictures)
	pub text_indent: i32,
	/// 0x3c, above the rows, where the mouse finds none
	pub top_margin: i32,
	/// 0x40, below the rows, as the top margin is above them (the measure)
	pub unknown_40: i32,
	/// 0x44, at the left and the right of the columns
	pub margin: i32,
	/// 0x48, between rows and between columns
	pub gap: i32,
	/// 0x4c, a row's height, or -1 for the pictures' (the radio list's and
	/// the check box's measures); 0x1e from the scenario screen
	pub unknown_4c: i32,
	/// 0x50, the radio list's and the check box's measures' columns
	pub column_count: i32,
	/// 0x54, and the most rows a column takes
	pub most_column_rows: i32,
	/// 0x58, rows in columns: their count (1 for a box of one column, which
	/// scrolls up and down; more scroll across)
	pub columns: i32,
	/// 0x5c, and the rows of each
	pub column_rows: i32,
	/// 0x60, the size the box is made with: `width` and `height`, unless its
	/// draw asks for its own
	pub window_width: i32,
	/// 0x64
	pub window_height: i32,
	/// 0x68, a column's width, which the measures set
	pub column_width: i32,
	/// 0x6c, and a row's height
	pub row_height: i32,
	/// 0x70, the colour the list box fills its window with (`Form::clear`)
	pub background: u32,
	/// 0x74, the text's three fonts, as the box's surface takes them
	#[hash(skip)]
	pub fonts: [Option<DrawingFontRef>; 3],
	/// 0x80, and its three styles
	pub text_colors: [i32; 3],
	/// 0x8c
	pub shadow_colors: [i32; 3],
	/// 0x98
	pub shadow_dx: [i32; 3],
	/// 0xa4
	pub shadow_dy: [i32; 3],
	/// 0xb0, the list box's frame: its colours
	pub frame_colors: [u32; 2],
	/// 0xb8, and its thickness in pixels, 1 from the clear
	pub unknown_b8: i32,
	/// 0xbc, of the dotted frame around the chosen row, or -1 for none
	pub focus_color: i32,
	/// 0xc0, the rows: each a name list's item of its text, whose node's id
	/// is the row's, and whose tag is its height in lines
	#[hash(skip)]
	pub rows: NameList,
	/// 0xf0, the selected row, or -1
	pub selected: i32,
	/// 0xf4, written by the mouse's move (0x00618e3b), -1 for none
	pub hovered_row: i32,
	/// 0xf8, the radio list's row the mouse was last over
	pub unknown_f8: i32,
}

impl Default for ListBoxBase {
	fn default() -> Self {
		let mut part = Self::zeroed_with(Held(civ3_base::Handle::from_parts(u32::MAX, u32::MAX)));
		part.rows = NameList::default();
		part
	}
}

impl ListBoxBase {
	pub const size: u32 = 0xfc;

	// ListBoxBase::Look
	/// Its `height` kept, the rows that fit it shown.
	pub const fixed_height: u32 = 0x1;
	/// Its `width` kept, the rows' texts wrapped to it.
	pub const fixed_width: u32 = 0x2;
	/// Its parent's slot 0xd4 called as a row is chosen.
	pub const tells_parent: u32 = 0x4;

	pub const attach: u32 = 0x4;

	/// The part zero-filled, as its holder's storage is before its
	/// constructor: its arena an entry of the engine's arenas.
	pub fn zeroed(es: &mut EngineState) -> Self {
		Self::zeroed_with(Held(es.arenas.insert(Arena::default())))
	}

	fn zeroed_with(arena: Held<Arena>) -> Self {
		Self {
			vtable: Vtable::NONE,
			arena,
			external_arena: None,
			allocation_bytes: 0,
			flags: 0,
			x: 0,
			y: 0,
			width: 0,
			height: 0,
			text_indent: 0,
			top_margin: 0,
			unknown_40: 0,
			margin: 0,
			gap: 0,
			unknown_4c: 0,
			column_count: 0,
			most_column_rows: 0,
			columns: 0,
			column_rows: 0,
			window_width: 0,
			window_height: 0,
			column_width: 0,
			row_height: 0,
			background: 0,
			fonts: [None; 3],
			text_colors: [0; 3],
			shadow_colors: [0; 3],
			shadow_dx: [0; 3],
			shadow_dy: [0; 3],
			frame_colors: [0; 2],
			unknown_b8: 0,
			focus_color: 0,
			rows: NameList::default(),
			selected: 0,
			hovered_row: 0,
			unknown_f8: 0,
		}
	}

	/// The part's arena taken out of the engine's arenas as its holder's
	/// storage goes.
	pub fn dropped(&self, es: &mut EngineState) {
		es.arenas.remove(self.arena.0);
	}

	/// The rows a step of the scroll bar moves by: a column's.
	pub fn step(&self) -> i32 {
		if self.columns > 1 {
			self.column_rows
		} else {
			1
		}
	}
}

/// A window's list part, where its class has one: the check box's, the
/// choice grid's, the radio list's, the text field group's, and a list
/// box's (the popups' choices' among them), as the original casts a pointer
/// to the class to `ListBoxBase*`.
impl Part for ListBoxBase {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::CheckBox(part) => Some(&part.part),
			Class::ChoiceGrid(part) => Some(&part.part),
			Class::RadioList(part) => Some(&part.part),
			Class::TextFieldGroup(part) => Some(&part.part),
			_ => ListBox::of(class).map(|list_box| &list_box.part),
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::CheckBox(part) => Some(&mut part.part),
			Class::ChoiceGrid(part) => Some(&mut part.part),
			Class::RadioList(part) => Some(&mut part.part),
			Class::TextFieldGroup(part) => Some(&mut part.part),
			_ => ListBox::of_mut(class).map(|list_box| &mut list_box.part),
		}
	}
	fn boxed(self) -> Class {
		unreachable!("a list part is not a window of its own")
	}
}

/// A list box's row callback (0x4c, cdecl (form, id, row shown, left, top,
/// height)), which draws on a row, by its original function.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum ListRowDraw {
	civilopedia_section_draw_row,
	city_form_draw_improvement_icons,
	city_form_draw_production_row,
	file_browser_row_icon,
	file_window_row_icon,
	scenario_row_draw,
}
civ3_base::pointer_layout!(ListRowDraw);

impl ListRowDraw {
	pub fn call(
		self,
		cx: &mut UiCx<'_>,
		form: WindowId,
		id: i32,
		row: i32,
		left: i32,
		top: i32,
		height: i32,
	) {
		match self {
			ListRowDraw::civilopedia_section_draw_row => {
				civilopedia_section::civilopedia_section_draw_row(
					cx, form, id, row, left, top, height,
				)
			}
			ListRowDraw::city_form_draw_improvement_icons => {
				city_form::city_form_draw_improvement_icons(cx, form, id, row, left, top, height)
			}
			ListRowDraw::city_form_draw_production_row => {
				city_form_production::city_form_draw_production_row(
					cx, form, id, row, left, top, height,
				)
			}
			ListRowDraw::file_browser_row_icon => file_browser_setup::file_browser_row_icon(
				cx,
				Some(form),
				id,
				row,
				left,
				top,
				height,
			),
			ListRowDraw::file_window_row_icon => {
				file_browser_setup::file_window_row_icon(cx, Some(form), id, row, left, top, height)
			}
			ListRowDraw::scenario_row_draw => {
				scenario_screen::scenario_row_draw(cx, form, id, row, left, top, height)
			}
		}
	}
}

/// A list box's whole-row callback (0x50, cdecl (form, id, row, rect,
/// text)), which handles the row where it returns nonzero.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum ListRowText {
	city_form_draw_improvement_text,
	city_form_draw_production_text,
}
civ3_base::pointer_layout!(ListRowText);

impl ListRowText {
	pub fn call(
		self,
		cx: &mut UiCx<'_>,
		form: WindowId,
		id: i32,
		row: i32,
		rect: &mut UiRect,
		text: Option<&[u8]>,
	) -> u32 {
		match self {
			ListRowText::city_form_draw_improvement_text => {
				city_form_methods::city_form_draw_improvement_text(cx, form, id, row, rect, text)
			}
			ListRowText::city_form_draw_production_text => {
				city_form_production::city_form_draw_production_text(cx, form, id, row, rect, text)
			}
		}
	}
}

/// A list box's background callback (0x54, cdecl (form, id, row shown,
/// rect)), which handles the background where it returns nonzero: nothing
/// sets one, so no callback can be one.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum ListRowBackground {}
civ3_base::pointer_layout!(ListRowBackground);

impl ListRowBackground {
	pub fn call(
		self,
		_: &mut UiCx<'_>,
		_: WindowId,
		_: i32,
		_: i32,
		_: Option<&mut UiRect>,
	) -> u32 {
		match self {}
	}
}

/// A list box's selection callback (0x58, cdecl (id)), called with the
/// selected row's id.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum ListBoxSelect {
	civilopedia_section_choose,
	city_form_production_choose,
	city_form_queue_choose,
	debug_trace_id,
}
civ3_base::pointer_layout!(ListBoxSelect);

impl ListBoxSelect {
	pub fn call(self, cx: &mut UiCx<'_>, id: i32) {
		match self {
			ListBoxSelect::civilopedia_section_choose => {
				civilopedia_section::civilopedia_section_choose(cx, id)
			}
			ListBoxSelect::city_form_production_choose => {
				city_form_methods::city_form_production_choose(cx, id)
			}
			ListBoxSelect::city_form_queue_choose => {
				city_form_production::city_form_queue_choose(cx, id)
			}
			ListBoxSelect::debug_trace_id => civ3_engine::debug_trace::debug_trace_id(id),
		}
	}
}

/// A list box's choice callback (0x5c, cdecl (id)), called with the chosen
/// row's id (`list_box_chosen`, 0x006187e0).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum ListBoxChosen {
	popup_answer_chosen,
}
civ3_base::pointer_layout!(ListBoxChosen);

impl ListBoxChosen {
	pub fn call(self, cx: &mut UiCx<'_>, id: i32) {
		match self {
			ListBoxChosen::popup_answer_chosen => {
				crate::popup::popup_setters::popup_answer_chosen(cx, id)
			}
		}
	}
}

/// `civ3::ListBox` (constructor 0x00615ce0; vtables list_box_vtable,
/// 0x00671a58, its own, whose slot 0 draws a row; list_box_form_vtable,
/// 0x006718e8, its form's; list_box_surface_vtable, 0x006718d0, its
/// surface's; list_box_part_vtable, 0x006718c4, its part's), 0x6d8 bytes
/// with its virtual bases: the form it is drawn in and the list's part, then
/// its own fields, its look and the rows it shows. The popups' choices share
/// one form and one list part among their controls. Its size counts the
/// original's pointer to its virtual bases and their two displacements.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
#[layout(size = 0x6d8)]
pub struct ListBox {
	#[hash(skip)]
	pub form: Form,
	pub part: ListBoxBase,
	/// 0x00, the box's own class (`list_box_class`).
	pub vtable: Vtable,
	/// 0x08, bit 0: the row under the mouse is selected
	pub look: u8,
	/// 0x0c, 0 from the clear; rows are marked (several chosen) where set
	pub unknown_0c: i32,
	/// 0x10, which makes a row's selection redo its work for the selected
	/// row
	pub selecting: i32,
	/// 0x14, changed by the draw where the rows no longer fit as they did
	/// [guess]
	pub layout: i32,
	/// 0x18, the chosen row's text colour, or -1 for the part's background;
	/// -1 from the scenario screen
	pub unknown_18: i32,
	/// 0x1c, the chosen row's fill (or tint) where the window has the
	/// focus, or -1 for none
	pub row_color: u32,
	/// 0x20, the fill's tint in percent (jgl's TintFill), or 0 for a plain
	/// fill; 0x24 from the scenario screen
	pub unknown_20: i32,
	/// 0x24, -1 from the clear
	pub mouse_x: i32,
	/// 0x28
	pub mouse_y: i32,
	/// 0x2c, the first row shown
	pub top: i32,
	/// 0x30, how many rows fit
	pub shown: i32,
	/// 0x34, the rows' lines added up
	pub lines: i32,
	/// 0x38, the chosen row's frame: its two colours and its thickness,
	/// which the measure also leaves around each row's text
	pub unknown_38: i32,
	/// 0x3c
	pub unknown_3c: i32,
	/// 0x40, 0 from the scenario screen
	pub unknown_40: i32,
	/// 0x44, the sound of the mouse onto a row (a text)
	#[hash(skip)]
	pub unknown_44: Option<civ3_base::literals::Text>,
	/// 0x48, nine sprites, the frame's pieces
	#[hash(skip)]
	pub frame: Option<SurfaceFrameRef>,
	/// 0x4c, which draws on a row
	#[hash(skip)]
	pub row_draw: Option<ListRowDraw>,
	/// 0x50, which handles the row where it returns nonzero
	#[hash(skip)]
	pub draw_entire_row: Option<ListRowText>,
	/// 0x54, which handles the background where it returns nonzero
	#[hash(skip)]
	pub draw_row_background: Option<ListRowBackground>,
	/// 0x58, called with the selected row's id, or null
	#[hash(skip)]
	pub on_select: Option<ListBoxSelect>,
	/// 0x5c, called with the chosen row's id, or null
	#[hash(skip)]
	pub on_chosen: Option<ListBoxChosen>,
}

impl ListBox {
	pub const size: u32 = 0x6d8;

	// ListBox::Flag: the window's flags (Window::flags) that the attach
	// sets: the scroll bars, and the bits it adds.
	pub const scrolls_across: u32 = 0x4;
	pub const scrolls_down: u32 = 0x8;
	pub const always: u32 = 0x20;
	/// Which adds flag_800.
	pub const flag_40: u32 = 0x40;
	pub const flag_800: u32 = 0x800;
	/// The parent's, without which the box takes flag_100000.
	pub const parent_flag: u32 = 0x1000;
	pub const flag_100000: u32 = 0x100000;
}

/// `civ3::ListBoxLook`, the list boxes' look that their constructor and
/// clear take (the_list_box_look, initially {247, 2, -1, 0xffffffff}).
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct ListBoxLook {
	pub frame_light: i32,
	pub frame_width: i32,
	pub selected_text: i32,
	pub selected_fill: u32,
}

impl Default for ListBoxLook {
	fn default() -> Self {
		Self {
			frame_light: 247,
			frame_width: 2,
			selected_text: -1,
			selected_fill: 0xffffffff,
		}
	}
}

/// `civ3::ListBoxSettings`, the rest of the list boxes' look
/// (the_list_box_settings, zero at start).
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct ListBoxSettings {
	pub frame_dark: i32,
	/// 0x04
	pub selected_tint_percent: i32,
	/// 0x08
	#[hash(skip)]
	pub hover_sound: Option<civ3_base::literals::Text>,
}

/// `civ3::TaggedListBox` (constructor 0x00423500; vtables
/// tagged_list_box_vtable, 0x00666748, tagged_list_box_form_vtable,
/// 0x006665d8, tagged_list_box_surface_vtable, 0x006665c4,
/// tagged_list_box_part_vtable, 0x006665b8), 0x6e8 bytes: a list box that
/// keeps a value of each row. The city screen's lists and the
/// Civilopedia's sections derive from it.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct TaggedListBox {
	#[hash(skip)]
	pub list_box: ListBox,
	/// 0x060, each row's value, of the heap, `capacity` of them
	#[hash(skip)]
	pub values: Option<Vec<u32>>,
	/// 0x064, the rows added
	pub count: i32,
	/// 0x068
	pub capacity: i32,
	/// 0x06c, the form it is shown in (a city form)
	#[hash(skip)]
	pub parent: Option<WindowId>,
}

impl WindowClass for ListBox {
	const CLASS: ClassId = ClassId::ListBox;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		Self {
			form: Form::zeroed(windows, es),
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

impl WindowClass for TaggedListBox {
	const CLASS: ClassId = ClassId::TaggedListBox;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		Self {
			list_box: ListBox::zeroed(windows, es),
			..Self::default()
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.list_box.embedded(out);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.list_box.dropped(es);
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;
	use civ3_base::original_offset;

	#[test]
	fn layouts() {
		assert_eq!(ListBoxBase::LAYOUT.size, ListBoxBase::size);
		for (path, at) in [
			("arena", 0x04),
			("external_arena", 0x1c),
			("allocation_bytes", 0x20),
			("flags", 0x24),
			("text_indent", 0x38),
			("unknown_4c", 0x4c),
			("columns", 0x58),
			("window_width", 0x60),
			("row_height", 0x6c),
			("background", 0x70),
			("fonts", 0x74),
			("text_colors", 0x80),
			("shadow_dy", 0xa4),
			("frame_colors", 0xb0),
			("unknown_b8", 0xb8),
			("focus_color", 0xbc),
			("rows", 0xc0),
			("selected", 0xf0),
			("hovered_row", 0xf4),
			("unknown_f8", 0xf8),
		] {
			assert_eq!(
				civ3_base::layout::offset_of(&ListBoxBase::LAYOUT, path),
				at,
				"{path}"
			);
		}
		assert_eq!(ListBox::LAYOUT.size, ListBox::size);
		assert_eq!(original_offset!(ListBox, "part"), 0x574);
		assert_eq!(TaggedListBox::LAYOUT.size, 0x6e8);
		assert_eq!(original_offset!(TaggedListBox, "values"), 0x6d8);
		assert_eq!(ListBoxLook::LAYOUT.size, 0x10);
		assert_eq!(ListBoxSettings::LAYOUT.size, 0xc);
	}
}
