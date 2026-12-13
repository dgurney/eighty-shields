//! The popup, the form that every message, question and list of choices of
//! the game shows, with its text, its choices and its OK and Cancel
//! buttons, which it lays out and runs as a modal window. The game's own
//! popup (`popup_form`) and those that the game's code makes for a
//! frame are the same class.

pub mod error_message;
pub mod game_popup;
pub mod game_popup_slots;
pub mod popup;
pub mod popup_choices_dispatch;
pub mod popup_choices_parts;
pub mod popup_layout;
pub mod popup_reset;
pub mod popup_script;
pub mod popup_setters;
pub mod tutorial_popup;

use civ3_base::layout::{Layout, OriginalLayout, Shape};
use civ3_base::{Fields, FixedString};
use civ3_engine::arena::Arena;
use civ3_engine::drawing::FontRef;
use civ3_engine::flc::{Sprite, SpriteRef};
use civ3_engine::regions::{Spot, WindowId};
use civ3_engine::state::{ButtonArt, EngineState};
use civ3_engine::ui::name_list::NameList;
use civ3_game::state::DialogsHook;

use crate::check_box::CheckBoxState;
use crate::choice_grid::{SpriteBoxPress, SpriteBoxState};
use crate::controls::FlatButton;
use crate::edit_group::EditGroupState;
use crate::engine::form::{GraphicWindow, SurfaceAt};
use crate::list_box::ListBox;
use crate::radio_list::RadioButtonState;
use crate::windows::{ClassId, Embedded, Held, WindowClass, Windows};

/// The window that popups are shown over and its place
/// (`popup_set_owner`'s).
#[derive(Fields, Clone, Copy, Debug, Default)]
#[save(none)]
pub struct PopupOwner {
	#[hash(skip)]
	pub window: Option<WindowId>,
	/// 0x04
	pub x: u32,
	/// 0x08
	pub y: u32,
}

/// An image default byte, in a dword.
#[derive(Fields, Clone, Copy, Debug, Default)]
#[save(none)]
pub struct PopupButtonDefault {
	pub value: u8,
	#[hash(skip)]
	pub padding: [u8; 3],
}

impl PopupButtonDefault {
	pub const fn of(value: u8) -> Self {
		Self {
			value,
			padding: [value; 3],
		}
	}
}

/// The popups' defaults that their constructors read and the interface's
/// start-up sets, 0x8c bytes.
#[derive(Fields, Clone, Copy, Debug)]
#[save(none)]
pub struct PopupDefaults {
	pub sprite_scale_num: i32,
	pub sprite_scale_den: i32,
	pub background_color: i32,
	/// 0x0c
	pub text_colors: [i32; 4],
	pub text_shadow_colors: [i32; 4],
	pub text_shadow_dx: [i32; 4],
	pub text_shadow_dy: [i32; 4],
	/// 0x4c
	pub button_text_colors: [PopupButtonDefault; 3],
	pub button_shadow_colors: [i32; 3],
	pub button_shadow_dx: [i32; 3],
	pub button_shadow_dy: [i32; 3],
	/// 0x7c
	pub button_back_color: PopupButtonDefault,
	pub button_upper_bevel_color: i32,
	pub button_lower_bevel_color: i32,
	pub button_bevel_thickness: i32,
}

impl Default for PopupDefaults {
	/// The image's initial values (popup_defaults).
	fn default() -> Self {
		Self {
			sprite_scale_num: 1,
			sprite_scale_den: 1,
			background_color: 255,
			text_colors: [0, -1, -1, -1],
			text_shadow_colors: [-1, -1, -1, -1],
			text_shadow_dx: [1, 1, 1, 1],
			text_shadow_dy: [1, 1, 1, 1],
			button_text_colors: [
				PopupButtonDefault {
					value: 0,
					padding: [0; 3],
				},
				PopupButtonDefault::of(0xff),
				PopupButtonDefault::of(0xff),
			],
			button_shadow_colors: [-1, -1, -1],
			button_shadow_dx: [1, 1, 1],
			button_shadow_dy: [1, 1, 1],
			button_back_color: PopupButtonDefault {
				value: 0xf7,
				padding: [0; 3],
			},
			button_upper_bevel_color: 7,
			button_lower_bevel_color: 248,
			button_bevel_thickness: 2,
		}
	}
}

/// `Dialogs` (constructor 0x00619150; vtables
/// dialogs_form_vtable, 0x00666908, and dialogs_vtable): the
/// popup's choices, whose list box supplies the form and the list part that
/// every kind of choices uses; the rows are filled before the popup chooses
/// which control shows them. The original places its virtual bases (the form
/// and list part) last, so only the whole object's size matches the original.
#[derive(Clone, Debug)]
pub struct Dialogs {
	pub list_box: ListBox,
	pub radio_list_storage: RadioButtonState,
	pub check_box_storage: CheckBoxState,
	pub grid_storage: SpriteBoxState,
	pub text_fields_storage: EditGroupState,
	/// the original's 0x204
	pub kind: u32,
}

impl Dialogs {
	pub const SIZE: u32 = 0x880;
	// Kind
	pub const CHECK_KIND: u32 = 1;
	pub const LIST_KIND: u32 = 2;
	pub const TEXT_KIND: u32 = 4;
	pub const GRID_KIND: u32 = 8;
	pub const RADIO_KIND: u32 = 16;
	pub const KIND_MASK: u32 =
		Self::CHECK_KIND | Self::LIST_KIND | Self::TEXT_KIND | Self::GRID_KIND | Self::RADIO_KIND;
}

impl OriginalLayout for Dialogs {
	const LAYOUT: Layout = Layout {
		name: "Dialogs",
		size: Dialogs::SIZE,
		align: 4,
		shape: Shape::Struct {
			fields: &[],
			saves: &[],
		},
	};
}

/// The sound stored for each popup transition by BasePopup::load_script
/// (0x00610df0), 0x118 bytes. The shown and hidden callbacks receive the
/// whole record.
#[derive(Fields, Clone, Copy, Debug, Default, PartialEq, Eq)]
#[save(none)]
pub struct PopupSound {
	pub file: FixedString<0x104>,
	/// 0x104
	pub number: i32,
	pub volume: i32,
	pub fade: i32,
	pub pitch: i32,
	/// 0x114
	pub pan: i32,
}

impl PopupSound {
	/// The record as its bytes hold it (the popups' defaults keep it as
	/// bytes, which the popup copies).
	pub fn from_bytes(bytes: &[u8; 0x118]) -> Self {
		let word =
			|at: usize| i32::from_le_bytes(bytes[at..at + 4].try_into().expect("four bytes"));
		let mut file = FixedString::<0x104>::new();
		file.data_mut().copy_from_slice(&bytes[..0x104]);
		Self {
			file,
			number: word(0x104),
			volume: word(0x108),
			fade: word(0x10c),
			pitch: word(0x110),
			pan: word(0x114),
		}
	}
}

/// `BasePop` (vtable base_popup_vtable, 0x00666240, its surface's
/// base_popup_part_vtable; C3X's PopupForm), 0x2134 bytes. The game's popup
/// form derives from it.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct BasePopup {
	#[hash(skip)]
	pub form: GraphicWindow,
	/// 0x0574, 0 from the constructor; set, the reset keeps its sprite and
	/// its look
	pub keep_look: u8,
	#[hash(skip)]
	pub pad0: [u8; 3],
	// What its script reader (its slot 0x170, BasePopup::load_script) was given:
	// a text field's default text, the script's path and section, the
	// default choice, the flags and the frame.
	/// 0x0578
	#[hash(skip)]
	pub script_text: Option<Vec<u8>>,
	/// 0x057c
	#[hash(skip)]
	pub script_path: Option<Vec<u8>>,
	/// 0x0580
	#[hash(skip)]
	pub script_key: Option<Vec<u8>>,
	/// 0x0584
	pub script_choice: i32,
	/// 0x0588
	pub script_flags: u32,
	/// 0x058c
	#[hash(skip)]
	pub script_frame: Option<WindowId>,
	/// 0x0590, the window the popup is shown in, or null for one of its
	/// own: the popups' defaults' (popup_owner)
	#[hash(skip)]
	pub owner: Option<WindowId>,
	/// 0x0594
	pub owner_x: i32,
	/// 0x0598
	pub owner_y: i32,
	/// 0x059c
	pub owner_width: i32,
	/// 0x05a0
	pub owner_height: i32,
	/// 0x05a4, reset by BasePopup::reset_popup and sized by
	/// BasePopup::clear_choices
	#[hash(skip)]
	pub choices_arena: Held<Arena>,
	/// 0x05bc, the window the popup is laid out in: itself, as the
	/// constructor sets it
	#[hash(skip)]
	pub frame: Option<WindowId>,
	/// 0x05c0, what BasePopup::exec returns unless cancelled
	pub result: i32,
	/// 0x05c4, the choices' default, -1 (none) from the constructor
	pub preset: i32,
	/// 0x05c8, its own title, a block of the heap
	#[hash(skip)]
	pub title: Option<Vec<u8>>,
	#[hash(skip)]
	pub pad1: [u8; 0x5dc - 0x5cc],
	/// 0x05dc
	#[hash(skip)]
	pub ok_button: Embedded<FlatButton>,
	/// 0x0cb0
	#[hash(skip)]
	pub cancel_button: Embedded<FlatButton>,
	/// 0x1384, one more for each #BUTTON (0x00610bff)
	pub script_button_count: i32,
	/// 0x1388, made by BasePopup::exec, of operator new
	#[hash(skip)]
	pub choice_buttons: [Option<WindowId>; 8],
	/// 0x13a8, the popup's own picture
	#[hash(skip)]
	pub picture_sprite: Held<Sprite>,
	/// 0x13d4, the picture that sets the frame's title height
	#[hash(skip)]
	pub picture: Option<SpriteRef>,
	/// 0x13d8, the picture drawn beside the text, including a script's #SPRITE
	#[hash(skip)]
	pub inline_picture: Option<SpriteRef>,
	/// 0x13dc, the first the background tiled under the text, or null
	#[hash(skip)]
	pub backgrounds: [Option<SurfaceAt>; 3],
	/// 0x13e8, the labels of #BUTTON (0x00610bdd)
	#[hash(skip)]
	pub script_button_labels: NameList,
	/// 0x1418, the text's lines
	#[hash(skip)]
	pub texts: NameList,
	/// 0x1448, left, right, top, and bottom padding
	pub edge_padding: [i32; 4],
	/// 0x1458, BasePop::def_margin_padding and BasePop::def_object_padding
	pub margin_padding: u32,
	pub object_padding: u32,
	/// 0x1460
	pub content_indent: i32,
	/// 0x1464, -1 from the constructor: the line's style, or the default
	pub text_style: i32,
	/// 0x1468, its choices (0x00619150)
	#[hash(skip)]
	pub choices_storage: Embedded<Dialogs>,
	/// 0x1ce8, from popup_choices_shown
	pub choices_shown: PopupSound,
	/// 0x1e00, from popup_choices_hidden
	pub choices_hidden: PopupSound,
	/// 0x1f18, cdecl (state, shown), or null; from popup_choices_hook
	#[hash(skip)]
	pub choices_hook: Option<DialogsHook>,
	/// 0x1f1c, a table (table_construct)
	#[hash(skip)]
	pub table: Spot,
	/// 0x1f7c, of its window, from popup_window_style
	pub style: u32,
	/// 0x1f80, Popup's flags
	pub flags: u32,
	/// 0x1f84
	pub script_extra: u32,
	/// 0x1f88, script buttons plus the visible OK and Cancel buttons
	pub button_count: i32,
	/// 0x1f8c, where it is shown
	pub x: i32,
	pub y: i32,
	pub width: i32,
	pub height: i32,
	/// 0x1f9c
	pub choices_height: i32,
	pub reserved_choice_metric: i32,
	/// 0x1fa4
	pub button_width: i32,
	pub button_height: i32,
	/// 0x1fac
	pub text_height: i32,
	/// 0x1fb0, the scaled width plus the space before the text
	pub picture_space: i32,
	pub picture_height: i32,
	/// 0x1fb8, margin around the contents after scaling for the font
	pub scaled_margin_padding: i32,
	/// 0x1fbc
	pub scaled_object_padding: i32,
	pub margin_top: i32,
	pub margin_bottom: i32,
	pub margin_left: i32,
	pub margin_right: i32,
	/// 0x1fd0, where it is shown: a place, centred (BasePopup::centred), or
	/// from the right or bottom if negative; 0x2000 keeps it
	pub want_x: i32,
	pub want_y: i32,
	/// 0x1fd8, the script button's id, or 0 for OK and Cancel
	pub answer_button: i32,
	/// 0x1fdc, the sprite scale ratio
	pub sprite_scale_num: i32,
	pub sprite_scale_den: i32,
	pub background_color: i32,
	/// 0x1fe8, its text's styles' fonts, from popup_fonts
	#[hash(skip)]
	pub fonts: [Option<FontRef>; 4],
	// Its text's four styles: their colours, shadows' colours and shadows'
	// offsets, from popup_defaults.
	/// 0x1ff8
	pub text_colors: [i32; 4],
	pub shadow_colors: [i32; 4],
	pub shadow_dx: [i32; 4],
	pub shadow_dy: [i32; 4],
	/// 0x2038, a choice grid's handlers (its select_picture,
	/// press_handlers[5] and draw_picture), which nothing sets
	#[hash(skip)]
	pub grid_handlers: [Option<SpriteBoxPress>; 3],
	/// 0x2044, its buttons' fonts, from popup_button_fonts
	#[hash(skip)]
	pub button_fonts: [Option<FontRef>; 3],
	/// 0x2050
	pub button_text_colors: [u8; 3],
	#[hash(skip)]
	pub pad2: u8,
	/// 0x2054
	pub button_shadow_colors: [i32; 3],
	pub button_shadow_dx: [i32; 3],
	pub button_shadow_dy: [i32; 3],
	/// 0x2078
	pub button_back_color: u8,
	#[hash(skip)]
	pub pad3: [u8; 3],
	/// 0x207c, the bevel, border, and focus box settings copied to each button
	pub button_upper_bevel_color: i32,
	pub button_lower_bevel_color: i32,
	pub button_bevel_thickness: i32,
	pub button_border_color: i32,
	pub button_focus_box_color: i32,
	/// 0x2090, pictures of the OK and Cancel buttons, three each, or none
	/// [guess: their states'], which take the place of their colours
	#[hash(skip)]
	pub ok_pictures: [Option<SpriteRef>; 3],
	/// 0x209c
	#[hash(skip)]
	pub cancel_pictures: [Option<SpriteRef>; 3],
	/// 0x20a8, its buttons' art, from popup_button_art
	#[hash(skip)]
	pub button_art: ButtonArt,
	/// 0x2120, the OK button's text, a block of the heap, or null
	#[hash(skip)]
	pub ok_text: Option<Vec<u8>>,
	/// 0x2124
	#[hash(skip)]
	pub cancel_text: Option<Vec<u8>>,
	/// 0x2128
	#[hash(skip)]
	pub cancel_tooltip: Option<Vec<u8>>,
	/// 0x212c
	#[hash(skip)]
	pub ok_tooltip: Option<Vec<u8>>,
	/// 0x2130, from popup_parent
	#[hash(skip)]
	pub default_parent: Option<WindowId>,
}

impl BasePopup {
	pub const SIZE: u32 = 0x2134;
	/// The game's popup form, which derives from the popup.
	pub const GAME_POPUP_SIZE: u32 = 0x26b4;
	/// Its text from a script's entry: its vtable's slot.
	pub const TEXT_SLOT: u32 = 0x170;
	// `want_x` and `want_y`: centred, and kept as they are by
	// BasePopup::set_position.
	pub const CENTRED: i32 = 0x1000;
	pub const KEEP: i32 = 0x2000;
	// `flags`: what the rules' popups ask of it (game::BasePopup::Flag).
	pub const CANCEL: u32 = civ3_game::interface::Popup::CANCEL;
	pub const NO_FRAME: u32 = civ3_game::interface::Popup::NO_FRAME;
	pub const HIDDEN: u32 = civ3_game::interface::Popup::HIDDEN;
	pub const NO_OK: u32 = civ3_game::interface::Popup::NO_OK;
	pub const BUTTONS_HIDDEN: u32 = civ3_game::interface::Popup::BUTTONS_HIDDEN;
	pub const NONBLOCKING: u32 = civ3_game::interface::Popup::NONBLOCKING;
	pub const QUIET: u32 = civ3_game::interface::Popup::QUIET;
	pub const NO_HOOK: u32 = civ3_game::interface::Popup::NO_HOOK;
	pub const STAYS_OPEN: u32 = civ3_game::interface::Popup::STAYS_OPEN;
	pub const BIG: u32 = civ3_game::interface::Popup::BIG;
	pub const MASK_INPUT: u32 = civ3_game::interface::Popup::MASK_INPUT;
	pub const NO_TEXTS: u32 = civ3_game::interface::Popup::NO_TEXTS;
	pub const IN_OWNER: u32 = civ3_game::interface::Popup::IN_OWNER;
	pub const MODAL_FLAGS: u32 = civ3_game::interface::Popup::MODAL_FLAGS;

	/// Its choices' window.
	pub fn choices_id(&self) -> WindowId {
		self.choices_storage.id
	}

	/// The choices' window of the popup `id` (its `choices`).
	pub fn choices(cx: &crate::state::UiCx<'_>, id: WindowId) -> WindowId {
		cx.ui.windows.part::<BasePopup>(id).choices_storage.id
	}

	/// The popup's flags.
	pub fn flags(cx: &crate::state::UiCx<'_>, id: WindowId) -> u32 {
		cx.ui.windows.part::<BasePopup>(id).flags
	}

	pub fn set_flags(cx: &mut crate::state::UiCx<'_>, id: WindowId, flags: u32) {
		cx.ui.windows.part_mut::<BasePopup>(id).flags = flags;
	}
}

/// `Popup` (vtable game_popup_vtable, 0x00666408; C3X's Popup_Form):
/// the game's popup form, a popup with an advisor beside its text, 0x26b4
/// bytes, as far as GamePopup::begin_showing reads it.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct GamePopup {
	#[hash(skip)]
	pub popup: BasePopup,
	/// 0x2134, an advisor's head beside the text
	pub with_advisor: u8,
	/// 0x2135, placed in the middle of the screen
	pub centred: u8,
	#[hash(skip)]
	pub pad0: [u8; 2],
	/// 0x2138, the advisor's head, drawn on its own surface
	#[hash(skip)]
	pub head: Embedded<GraphicWindow>,
	/// 0x26ac, 0 to 5, 6 for none
	pub advisor: i32,
	/// 0x26b0, the head's of the advisor, 0 to 3 [guess]
	pub mood: i32,
}

impl GamePopup {
	pub const NO_ADVISOR: i32 = 6;
}

impl WindowClass for Dialogs {
	const CLASS: ClassId = ClassId::Dialogs;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		Self {
			list_box: ListBox::zeroed(windows, es),
			radio_list_storage: RadioButtonState::default(),
			check_box_storage: CheckBoxState::default(),
			grid_storage: SpriteBoxState::default(),
			text_fields_storage: EditGroupState::default(),
			kind: 0,
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.list_box.embedded(out);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.list_box.dropped(es);
	}
}

impl WindowClass for BasePopup {
	const CLASS: ClassId = ClassId::BasePopup;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		Self {
			form: GraphicWindow::zeroed(windows, es),
			keep_look: 0,
			pad0: [0; 3],
			script_text: None,
			script_path: None,
			script_key: None,
			script_choice: 0,
			script_flags: 0,
			script_frame: None,
			owner: None,
			owner_x: 0,
			owner_y: 0,
			owner_width: 0,
			owner_height: 0,
			choices_arena: Held(es.arenas.insert(Arena::default())),
			frame: None,
			result: 0,
			preset: 0,
			title: None,
			pad1: [0; 0x5dc - 0x5cc],
			ok_button: windows.make::<FlatButton>(es),
			cancel_button: windows.make::<FlatButton>(es),
			script_button_count: 0,
			choice_buttons: [None; 8],
			picture_sprite: Held(es.sprites.insert(Sprite::default())),
			picture: None,
			inline_picture: None,
			backgrounds: [None; 3],
			script_button_labels: NameList::default(),
			texts: NameList::default(),
			edge_padding: [0; 4],
			margin_padding: 0,
			object_padding: 0,
			content_indent: 0,
			text_style: 0,
			choices_storage: windows.make::<Dialogs>(es),
			choices_shown: PopupSound::default(),
			choices_hidden: PopupSound::default(),
			choices_hook: None,
			table: Spot::default(),
			style: 0,
			flags: 0,
			script_extra: 0,
			button_count: 0,
			x: 0,
			y: 0,
			width: 0,
			height: 0,
			choices_height: 0,
			reserved_choice_metric: 0,
			button_width: 0,
			button_height: 0,
			text_height: 0,
			picture_space: 0,
			picture_height: 0,
			scaled_margin_padding: 0,
			scaled_object_padding: 0,
			margin_top: 0,
			margin_bottom: 0,
			margin_left: 0,
			margin_right: 0,
			want_x: 0,
			want_y: 0,
			answer_button: 0,
			sprite_scale_num: 0,
			sprite_scale_den: 0,
			background_color: 0,
			fonts: [None; 4],
			text_colors: [0; 4],
			shadow_colors: [0; 4],
			shadow_dx: [0; 4],
			shadow_dy: [0; 4],
			grid_handlers: [None; 3],
			button_fonts: [None; 3],
			button_text_colors: [0; 3],
			pad2: 0,
			button_shadow_colors: [0; 3],
			button_shadow_dx: [0; 3],
			button_shadow_dy: [0; 3],
			button_back_color: 0,
			pad3: [0; 3],
			button_upper_bevel_color: 0,
			button_lower_bevel_color: 0,
			button_bevel_thickness: 0,
			button_border_color: 0,
			button_focus_box_color: 0,
			ok_pictures: [None; 3],
			cancel_pictures: [None; 3],
			button_art: ButtonArt::default(),
			ok_text: None,
			cancel_text: None,
			cancel_tooltip: None,
			ok_tooltip: None,
			default_parent: None,
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.form.embedded(out);
		out.push(self.ok_button.id);
		out.push(self.cancel_button.id);
		out.push(self.choices_storage.id);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.form.dropped(es);
		es.arenas.remove(self.choices_arena.0);
		es.sprites.remove(self.picture_sprite.0);
	}
}

impl WindowClass for GamePopup {
	const CLASS: ClassId = ClassId::GamePopup;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		Self {
			popup: BasePopup::zeroed(windows, es),
			with_advisor: 0,
			centred: 0,
			pad0: [0; 2],
			head: windows.make::<GraphicWindow>(es),
			advisor: 0,
			mood: 0,
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.popup.embedded(out);
		out.push(self.head.id);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.popup.dropped(es);
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn layout_of_popup_metrics_and_defaults() {
		use civ3_base::original_offset;

		assert_eq!(original_offset!(BasePopup, "choices_height"), 0x1f9c);
		assert_eq!(original_offset!(BasePopup, "text_height"), 0x1fac);
		assert_eq!(original_offset!(BasePopup, "picture_space"), 0x1fb0);
		assert_eq!(original_offset!(BasePopup, "picture_height"), 0x1fb4);
		assert_eq!(original_offset!(BasePopup, "margin_left"), 0x1fc8);
		assert_eq!(original_offset!(BasePopup, "margin_right"), 0x1fcc);
		assert_eq!(original_offset!(BasePopup, "sprite_scale_num"), 0x1fdc);
		assert_eq!(original_offset!(BasePopup, "sprite_scale_den"), 0x1fe0);
		assert_eq!(original_offset!(BasePopup, "background_color"), 0x1fe4);
		assert_eq!(original_offset!(PopupDefaults, "sprite_scale_num"), 0);
		assert_eq!(original_offset!(PopupDefaults, "sprite_scale_den"), 4);
		assert_eq!(original_offset!(PopupDefaults, "background_color"), 8);
		assert_eq!(
			original_offset!(BasePopup, "button_upper_bevel_color"),
			0x207c
		);
		assert_eq!(
			original_offset!(BasePopup, "button_lower_bevel_color"),
			0x2080
		);
		assert_eq!(
			original_offset!(BasePopup, "button_bevel_thickness"),
			0x2084
		);
		assert_eq!(original_offset!(BasePopup, "button_border_color"), 0x2088);
		assert_eq!(
			original_offset!(BasePopup, "button_focus_box_color"),
			0x208c
		);
		assert_eq!(original_offset!(BasePopup, "margin_padding"), 0x1458);
		assert_eq!(original_offset!(BasePopup, "object_padding"), 0x145c);
		assert_eq!(
			original_offset!(PopupDefaults, "button_upper_bevel_color"),
			0x80
		);
		assert_eq!(
			original_offset!(PopupDefaults, "button_lower_bevel_color"),
			0x84
		);
		assert_eq!(
			original_offset!(PopupDefaults, "button_bevel_thickness"),
			0x88
		);
		assert_eq!(PopupDefaults::LAYOUT.size, 0x8c);
	}

	#[test]
	fn sounds_from_their_bytes() {
		let mut bytes = [0u8; 0x118];
		bytes[..3].copy_from_slice(b"abc");
		bytes[0x104] = 7;
		bytes[0x114..0x118].copy_from_slice(&(-2i32).to_le_bytes());
		let sound = PopupSound::from_bytes(&bytes);
		assert_eq!(sound.file.view(), b"abc");
		assert_eq!(sound.number, 7);
		assert_eq!(sound.pan, -2);
	}
}
