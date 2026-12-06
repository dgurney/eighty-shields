//! The popup, the form that every message, question and list of choices of
//! the game shows, with its text, its choices and its OK and Cancel
//! buttons, which it lays out and runs as a modal window. The game's own
//! popup (`get_popup_form`) and those that the game's code makes for a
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
use civ3_engine::drawing::DrawingFontRef;
use civ3_engine::flc::{Sprite, SpriteRef};
use civ3_engine::regions::{RegionMap, WindowId};
use civ3_engine::state::{ButtonArt, EngineState};
use civ3_engine::ui::name_list::NameList;
use civ3_game::state::PopupChoicesHook;

use crate::check_box::CheckBoxState;
use crate::choice_grid::{ChoiceGridPress, ChoiceGridState};
use crate::controls::Button;
use crate::engine::form::{Form, SurfaceAt};
use crate::list_box::ListBox;
use crate::radio_list::RadioListState;
use crate::text_field_group::TextFieldGroupState;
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
	pub unknown_1fdc: [i32; 3],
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
	pub button_setting_5fc: PopupButtonDefault,
	pub button_settings: [i32; 3],
}

impl Default for PopupDefaults {
	/// The image's initial values (popup_defaults).
	fn default() -> Self {
		Self {
			unknown_1fdc: [1, 1, 255],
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
			button_setting_5fc: PopupButtonDefault {
				value: 0xf7,
				padding: [0; 3],
			},
			button_settings: [7, 248, 2],
		}
	}
}

/// `civ3::PopupChoices` (constructor 0x00619150; vtables
/// popup_choices_form_vtable, 0x00666908, and popup_choices_vtable): the
/// popup's choices, whose list box supplies the form and the list part that
/// every kind of choices uses; the rows are filled before the popup chooses
/// which control shows them. The original places its virtual bases (the form
/// and list part) last, so only the whole object's size matches the original.
#[derive(Clone, Debug)]
pub struct PopupChoices {
	pub list_box: ListBox,
	pub radio_list_storage: RadioListState,
	pub check_box_storage: CheckBoxState,
	pub grid_storage: ChoiceGridState,
	pub text_fields_storage: TextFieldGroupState,
	/// the original's 0x204
	pub kind: u32,
}

impl PopupChoices {
	pub const size: u32 = 0x880;
	// Kind
	pub const check_kind: u32 = 1;
	pub const list_kind: u32 = 2;
	pub const text_kind: u32 = 4;
	pub const grid_kind: u32 = 8;
	pub const radio_kind: u32 = 16;
	pub const kind_mask: u32 =
		Self::check_kind | Self::list_kind | Self::text_kind | Self::grid_kind | Self::radio_kind;
}

impl OriginalLayout for PopupChoices {
	const LAYOUT: Layout = Layout {
		name: "PopupChoices",
		size: PopupChoices::size,
		align: 4,
		shape: Shape::Struct {
			fields: &[],
			saves: &[],
		},
	};
}

/// The sound stored for each popup transition by Popup::load_script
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

/// `civ3::Popup` (vtable popup_base_vtable, 0x00666240, its surface's
/// popup_part_base_vtable; C3X's PopupForm), 0x2134 bytes. The game's popup
/// form derives from it.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct Popup {
	#[hash(skip)]
	pub form: Form,
	/// 0x0574, 0 from the constructor; set, the reset keeps its sprite and
	/// its look
	pub unknown_574: u8,
	#[hash(skip)]
	pub pad0: [u8; 3],
	// What its script reader (its slot 0x170, Popup::load_script) was given:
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
	/// 0x05a4, reset by Popup::reset_popup and sized by
	/// Popup::clear_choices
	#[hash(skip)]
	pub choices_arena: Held<Arena>,
	/// 0x05bc, the window the popup is laid out in: itself, as the
	/// constructor sets it
	#[hash(skip)]
	pub frame: Option<WindowId>,
	/// 0x05c0, what popup_show returns unless cancelled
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
	pub ok_button: Embedded<Button>,
	/// 0x0cb0
	#[hash(skip)]
	pub cancel_button: Embedded<Button>,
	/// 0x1384, one more for each #BUTTON (0x00610bff)
	pub script_button_count: i32,
	/// 0x1388, made by popup_show, of operator new
	#[hash(skip)]
	pub choice_buttons: [Option<WindowId>; 8],
	/// 0x13a8, the popup's own picture
	#[hash(skip)]
	pub picture_sprite: Held<Sprite>,
	/// 0x13d4, the picture beside the text, or null [guess]
	#[hash(skip)]
	pub picture: Option<SpriteRef>,
	/// 0x13d8, a picture or null
	#[hash(skip)]
	pub unknown_13d8: Option<SpriteRef>,
	/// 0x13dc, the first the background tiled under the text, or null
	#[hash(skip)]
	pub unknown_13dc: [Option<SurfaceAt>; 3],
	/// 0x13e8, the labels of #BUTTON (0x00610bdd)
	#[hash(skip)]
	pub script_button_labels: NameList,
	/// 0x1418, the text's lines
	#[hash(skip)]
	pub texts: NameList,
	/// 0x1448, from popup_text_margins
	pub text_margins: [i32; 4],
	/// 0x1458, from popup_text_flags
	pub text_flags: [u32; 2],
	/// 0x1460
	pub unknown_1460: i32,
	/// 0x1464, -1 from the constructor: the line's style, or the default
	pub text_style: i32,
	/// 0x1468, its choices (0x00619150)
	#[hash(skip)]
	pub choices_storage: Embedded<PopupChoices>,
	/// 0x1ce8, from popup_choices_shown
	pub choices_shown: PopupSound,
	/// 0x1e00, from popup_choices_hidden
	pub choices_hidden: PopupSound,
	/// 0x1f18, cdecl (state, shown), or null; from popup_choices_hook
	#[hash(skip)]
	pub choices_hook: Option<PopupChoicesHook>,
	/// 0x1f1c, a table (table_construct)
	#[hash(skip)]
	pub table: RegionMap,
	/// 0x1f7c, of its window, from popup_style
	pub style: u32,
	/// 0x1f80, Popup's flags
	pub flags: u32,
	/// 0x1f84
	pub unknown_1f84: u32,
	/// 0x1f88, the buttons' columns [guess]
	pub unknown_1f88: i32,
	/// 0x1f8c, where it is shown
	pub x: i32,
	pub y: i32,
	pub width: i32,
	pub height: i32,
	/// 0x1f9c
	pub unknown_1f9c: [i32; 2],
	/// 0x1fa4
	pub button_width: i32,
	pub button_height: i32,
	/// 0x1fac
	pub unknown_1fac: [i32; 3],
	/// 0x1fb8, the buttons' distance from the bottom [guess]
	pub button_bottom: i32,
	/// 0x1fbc
	pub button_gap: i32,
	pub unknown_1fc0: i32,
	pub unknown_1fc4: i32,
	pub unknown_1fc8: [i32; 2],
	/// 0x1fd0, where it is shown: a place, centred (Popup::centred), or
	/// from the right or bottom if negative; 0x2000 keeps it
	pub want_x: i32,
	pub want_y: i32,
	/// 0x1fd8
	pub unknown_1fd8: i32,
	/// 0x1fdc, from popup_defaults
	pub unknown_1fdc: [i32; 3],
	/// 0x1fe8, its text's styles' fonts, from popup_fonts
	#[hash(skip)]
	pub fonts: [Option<DrawingFontRef>; 4],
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
	pub unknown_2038: [Option<ChoiceGridPress>; 3],
	/// 0x2044, its buttons' fonts, from popup_button_fonts
	#[hash(skip)]
	pub button_fonts: [Option<DrawingFontRef>; 3],
	/// 0x2050
	pub button_text_colors: [u8; 3],
	#[hash(skip)]
	pub pad2: u8,
	/// 0x2054
	pub button_shadow_colors: [i32; 3],
	pub button_shadow_dx: [i32; 3],
	pub button_shadow_dy: [i32; 3],
	/// 0x2078
	pub button_setting_5fc: u8,
	#[hash(skip)]
	pub pad3: [u8; 3],
	/// 0x207c, the other settings 0x600 to 0x610
	pub button_settings: [i32; 5],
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

impl Popup {
	pub const size: u32 = 0x2134;
	/// The game's popup form, which derives from the popup.
	pub const game_popup_size: u32 = 0x26b4;
	/// Its text from a script's entry: its vtable's slot.
	pub const text_slot: u32 = 0x170;
	// `want_x` and `want_y`: centred, and kept as they are by
	// Popup::set_position.
	pub const centred: i32 = 0x1000;
	pub const keep: i32 = 0x2000;
	// `flags`: what the rules' popups ask of it (game::Popup::Flag).
	pub const cancel: u32 = civ3_game::interface::Popup::cancel;
	pub const no_frame: u32 = civ3_game::interface::Popup::no_frame;
	pub const hidden: u32 = civ3_game::interface::Popup::hidden;
	pub const no_ok: u32 = civ3_game::interface::Popup::no_ok;
	pub const buttons_hidden: u32 = civ3_game::interface::Popup::buttons_hidden;
	pub const not_now: u32 = civ3_game::interface::Popup::not_now;
	pub const quiet: u32 = civ3_game::interface::Popup::quiet;
	pub const no_hook: u32 = civ3_game::interface::Popup::no_hook;
	pub const stays_open: u32 = civ3_game::interface::Popup::stays_open;
	pub const big: u32 = civ3_game::interface::Popup::big;
	pub const text_framed: u32 = civ3_game::interface::Popup::text_framed;
	pub const no_texts: u32 = civ3_game::interface::Popup::no_texts;
	pub const in_owner: u32 = civ3_game::interface::Popup::in_owner;
	pub const modal_flags: u32 = civ3_game::interface::Popup::modal_flags;

	/// Its choices' window.
	pub fn choices_id(&self) -> WindowId {
		self.choices_storage.id
	}

	/// The choices' window of the popup `id` (its `choices`).
	pub fn choices(cx: &crate::state::UiCx<'_>, id: WindowId) -> WindowId {
		cx.ui.windows.part::<Popup>(id).choices_storage.id
	}

	/// The popup's flags.
	pub fn flags(cx: &crate::state::UiCx<'_>, id: WindowId) -> u32 {
		cx.ui.windows.part::<Popup>(id).flags
	}

	pub fn set_flags(cx: &mut crate::state::UiCx<'_>, id: WindowId, flags: u32) {
		cx.ui.windows.part_mut::<Popup>(id).flags = flags;
	}
}

/// `civ3::GamePopup` (vtable popup_vtable, 0x00666408; C3X's Popup_Form):
/// the game's popup form, a popup with an advisor beside its text, 0x26b4
/// bytes, as far as GamePopup::begin_showing reads it.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct GamePopup {
	#[hash(skip)]
	pub popup: Popup,
	/// 0x2134, an advisor's head beside the text
	pub with_advisor: u8,
	/// 0x2135, placed in the middle of the screen
	pub centred: u8,
	#[hash(skip)]
	pub pad0: [u8; 2],
	/// 0x2138, the advisor's head, drawn on its own surface
	#[hash(skip)]
	pub head: Embedded<Form>,
	/// 0x26ac, 0 to 5, 6 for none
	pub advisor: i32,
	/// 0x26b0, the head's of the advisor, 0 to 3 [guess]
	pub mood: i32,
}

impl GamePopup {
	pub const no_advisor: i32 = 6;
}

impl WindowClass for PopupChoices {
	const CLASS: ClassId = ClassId::PopupChoices;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		Self {
			list_box: ListBox::zeroed(windows, es),
			radio_list_storage: RadioListState::default(),
			check_box_storage: CheckBoxState::default(),
			grid_storage: ChoiceGridState::default(),
			text_fields_storage: TextFieldGroupState::default(),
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

impl WindowClass for Popup {
	const CLASS: ClassId = ClassId::Popup;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		Self {
			form: Form::zeroed(windows, es),
			unknown_574: 0,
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
			ok_button: windows.make::<Button>(es),
			cancel_button: windows.make::<Button>(es),
			script_button_count: 0,
			choice_buttons: [None; 8],
			picture_sprite: Held(es.sprites.insert(Sprite::default())),
			picture: None,
			unknown_13d8: None,
			unknown_13dc: [None; 3],
			script_button_labels: NameList::default(),
			texts: NameList::default(),
			text_margins: [0; 4],
			text_flags: [0; 2],
			unknown_1460: 0,
			text_style: 0,
			choices_storage: windows.make::<PopupChoices>(es),
			choices_shown: PopupSound::default(),
			choices_hidden: PopupSound::default(),
			choices_hook: None,
			table: RegionMap::default(),
			style: 0,
			flags: 0,
			unknown_1f84: 0,
			unknown_1f88: 0,
			x: 0,
			y: 0,
			width: 0,
			height: 0,
			unknown_1f9c: [0; 2],
			button_width: 0,
			button_height: 0,
			unknown_1fac: [0; 3],
			button_bottom: 0,
			button_gap: 0,
			unknown_1fc0: 0,
			unknown_1fc4: 0,
			unknown_1fc8: [0; 2],
			want_x: 0,
			want_y: 0,
			unknown_1fd8: 0,
			unknown_1fdc: [0; 3],
			fonts: [None; 4],
			text_colors: [0; 4],
			shadow_colors: [0; 4],
			shadow_dx: [0; 4],
			shadow_dy: [0; 4],
			unknown_2038: [None; 3],
			button_fonts: [None; 3],
			button_text_colors: [0; 3],
			pad2: 0,
			button_shadow_colors: [0; 3],
			button_shadow_dx: [0; 3],
			button_shadow_dy: [0; 3],
			button_setting_5fc: 0,
			pad3: [0; 3],
			button_settings: [0; 5],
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
			popup: Popup::zeroed(windows, es),
			with_advisor: 0,
			centred: 0,
			pad0: [0; 2],
			head: windows.make::<Form>(es),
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
	use civ3_base::original_offset;

	#[test]
	fn layouts() {
		assert_eq!(PopupDefaults::LAYOUT.size, 0x8c);
		assert_eq!(original_offset!(PopupDefaults, "button_text_colors"), 0x4c);
		assert_eq!(original_offset!(PopupDefaults, "button_setting_5fc"), 0x7c);
		assert_eq!(PopupOwner::LAYOUT.size, 12);
		assert_eq!(PopupSound::LAYOUT.size, 0x118);
		assert_eq!(original_offset!(PopupSound, "number"), 0x104);
		assert_eq!(original_offset!(PopupSound, "pan"), 0x114);
		assert_eq!(Popup::LAYOUT.size, Popup::size);
		for (path, at) in [
			("unknown_574", 0x574),
			("script_text", 0x578),
			("owner", 0x590),
			("choices_arena", 0x5a4),
			("frame", 0x5bc),
			("title", 0x5c8),
			("ok_button", 0x5dc),
			("cancel_button", 0xcb0),
			("script_button_count", 0x1384),
			("choice_buttons", 0x1388),
			("picture_sprite", 0x13a8),
			("picture", 0x13d4),
			("unknown_13d8", 0x13d8),
			("unknown_13dc", 0x13dc),
			("script_button_labels", 0x13e8),
			("texts", 0x1418),
			("text_margins", 0x1448),
			("text_flags", 0x1458),
			("text_style", 0x1464),
			("choices_storage", 0x1468),
			("choices_shown", 0x1ce8),
			("choices_hidden", 0x1e00),
			("choices_hook", 0x1f18),
			("table", 0x1f1c),
			("style", 0x1f7c),
			("x", 0x1f8c),
			("button_width", 0x1fa4),
			("button_bottom", 0x1fb8),
			("want_x", 0x1fd0),
			("unknown_1fdc", 0x1fdc),
			("fonts", 0x1fe8),
			("text_colors", 0x1ff8),
			("shadow_dy", 0x2028),
			("unknown_2038", 0x2038),
			("button_fonts", 0x2044),
			("button_text_colors", 0x2050),
			("button_shadow_colors", 0x2054),
			("button_setting_5fc", 0x2078),
			("button_settings", 0x207c),
			("ok_pictures", 0x2090),
			("cancel_pictures", 0x209c),
			("button_art", 0x20a8),
			("ok_text", 0x2120),
			("ok_tooltip", 0x212c),
			("default_parent", 0x2130),
		] {
			assert_eq!(
				civ3_base::layout::offset_of(&Popup::LAYOUT, path),
				at,
				"{path}"
			);
		}
		assert_eq!(GamePopup::LAYOUT.size, Popup::game_popup_size);
		assert_eq!(original_offset!(GamePopup, "with_advisor"), 0x2134);
		assert_eq!(original_offset!(GamePopup, "head"), 0x2138);
		assert_eq!(original_offset!(GamePopup, "advisor"), 0x26ac);
		assert_eq!(original_offset!(GamePopup, "mood"), 0x26b0);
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
