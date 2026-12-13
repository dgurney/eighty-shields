//! The controls: the clickable form and the button, and the modules of the
//! other controls.

pub mod button;
pub mod button_input;
pub mod check_box;
pub mod check_box_form;
pub mod choice_grid;
pub mod choice_grid_input;
pub mod choice_lists_draw;
pub mod context_menu;
pub mod context_menu_input;
pub mod context_menu_items;
pub mod control_art;
pub mod control_classes;
pub mod drop_list;
pub mod edit_field;
pub mod edit_field_input;
pub mod edit_field_paint;
pub mod file_browser;
pub mod file_browser_setup;
pub mod file_window;
pub mod file_window_dialogs;
pub mod interface_start_up;
pub mod list_box;
pub mod list_box_draw;
pub mod list_box_form;
pub mod list_box_input;
pub mod list_part;
pub mod menu_bar;
pub mod menu_unit_items;
pub mod picker;
pub mod picker_classes;
pub mod radio_list;
pub mod scroll_bar;
pub mod scroll_bar_input;
pub mod tagged_list_box;
pub mod text_field;
pub mod ui_styles;
pub mod window;

use civ3_base::Fields;
use civ3_base::literals::Text;
use civ3_engine::flc::SpriteRef;
use civ3_engine::frame::SurfaceFrameRef;
use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;
use civ3_engine::timer::EngineTimer;

use crate::engine::form::{GraphicWindow, SurfaceAt};
use crate::windows::{ClassId, WindowClass, Windows};

/// A control's click and press callbacks (0x628, 0x62c, cdecl (id)), which
/// nothing sets: no callback can be one.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum ControlCallback {}
civ3_base::pointer_layout!(ControlCallback);

/// `BaseButton` (vtable base_button_vtable, 0x00671550; its surface's
/// base_button_part_vtable, 0x00671538): the clickable form that buttons derive
/// from (0x630 bytes, constructor 0x0060ad90).
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct BaseButton {
	#[hash(skip)]
	pub form: GraphicWindow,
	/// 0x574, cleared by BaseButton and FlatButton at construction and
	/// close. Only the next word controls the latched appearance.
	pub reserved: i32,
	/// 0x578, draws the control pressed independently of the current mouse press
	pub latched: i32,
	/// 0x57c, the tooltip's delay timer
	#[hash(skip)]
	pub hover_timer: EngineTimer,
	/// 0x5ac, the milliseconds before a held press repeats (-1: none)
	pub repeat_delay: i32,
	/// 0x5b0, the milliseconds between repeats
	pub repeat_interval: i32,
	/// 0x5b4
	#[hash(skip)]
	pub repeat_timer: EngineTimer,
	/// 0x5e4
	pub hovered: i32,
	/// 0x5e8
	pub id: i32,
	/// 0x5ec, from control_defaults (0x0073000c): the text's offset while
	/// pressed
	pub text_offset_x: u32,
	pub text_offset_y: u32,
	/// 0x5f4, a string of the heap (without its NUL), or null
	#[hash(skip)]
	pub text: Option<Vec<u8>>,
	/// 0x5f8, a string of the heap, or null
	#[hash(skip)]
	pub tooltip: Option<Vec<u8>>,
	/// 0x5fc
	pub back_color: i32,
	pub upper_bevel_color: i32,
	pub lower_bevel_color: i32,
	pub bevel_thickness: i32,
	pub border_color: i32,
	/// 0x610, copied from `BaseButton::def_focus_box_color` even though
	/// the painter ignores it.
	pub focus_box_color: i32,
	/// 0x614
	pub pressed: i32,
	/// 0x618, the shortest press, in milliseconds
	pub min_press: u32,
	/// 0x61c, the milliseconds' count at the press
	pub pressed_at: u32,
	/// 0x620
	pub group: u32,
	/// 0x624, keeps its clicks and repeats from its parent
	pub quiet: u32,
	/// 0x628, cdecl (id)
	#[hash(skip)]
	pub click_callback: Option<ControlCallback>,
	/// 0x62c, cdecl (id)
	#[hash(skip)]
	pub press_callback: Option<ControlCallback>,
}

impl BaseButton {
	pub const SIZE: u32 = 0x630;
}

/// `FlatButton` (vtable flat_button_vtable, 0x006656c0; its surface's
/// flat_button_part_vtable, 0x006656a8): the push or toggle button (0x6d4 bytes,
/// constructor 0x00609f50).
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct FlatButton {
	#[hash(skip)]
	pub control: BaseButton,
	/// 0x630, the tooltip's delay in milliseconds, 0 for at once
	pub tooltip_delay_ms: i32,
	/// 0x634, the state whose pictures it draws, or -1 for its own
	pub draw_state_override: i32,
	/// 0x638, the sound of the pointer onto it, or null
	#[hash(skip)]
	pub sound: Option<Text>,
	/// 0x63c, the text's colour by state, or -1 for the surface's
	pub text_colors: [i32; 3],
	/// 0x648, drawn via 0x00600640
	#[hash(skip)]
	pub state_fills: [Option<SurfaceFrameRef>; 3],
	/// 0x654, normal, hovered, pressed
	#[hash(skip)]
	pub images: [Option<SpriteRef>; 3],
	/// 0x660
	#[hash(skip)]
	pub alpha: Option<SpriteRef>,
	/// 0x664, what the alpha picture blends over
	#[hash(skip)]
	pub alpha_background: Option<SurfaceAt>,
	/// 0x668, 9 frame pieces by state
	#[hash(skip)]
	pub piece_sprites: [[Option<SpriteRef>; 3]; 9],
}

impl FlatButton {
	pub const SIZE: u32 = 0x6d4;
	pub const STYLE: u32 = 0x220;
	pub const TOGGLE_STYLE: u32 = 0x8000;
	pub const MADE_STYLE: u32 = 0x1000000;

	// FlatButton::Error
	pub const OK: i32 = 0;
	pub const NO_PARENT: i32 = 3;
	pub const OUT_OF_MEMORY: i32 = 4;
}

impl WindowClass for BaseButton {
	const CLASS: ClassId = ClassId::BaseButton;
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

impl WindowClass for FlatButton {
	const CLASS: ClassId = ClassId::FlatButton;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		Self {
			control: BaseButton::zeroed(windows, es),
			..Self::default()
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.control.embedded(out);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.control.dropped(es);
	}
}

#[cfg(test)]
mod system_tests;
