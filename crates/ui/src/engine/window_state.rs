//! The input and modal windows' fields of the engine's `window_system`
//! object.

use civ3_base::Fields;
use civ3_engine::drawing::FontRef;
use civ3_engine::regions::WindowId;

use crate::state::UiCx;

/// The window system's hooks of no argument (`uint32_t (*)()`): after a
/// key, an OK button's click, a Cancel button's and a button's hover, by
/// their original functions, which `game::sound_set_up` installs.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum SystemHook {
	DebugTrace,
	OkClickSoundPlay,
	ButtonHoverSoundPlay,
}
civ3_base::pointer_layout!(SystemHook);

impl SystemHook {
	pub const fn address(self) -> u32 {
		use civ3_base::symbols::functions;
		match self {
			SystemHook::DebugTrace => functions::DEBUG_TRACE,
			SystemHook::OkClickSoundPlay => functions::OK_CLICK_SOUND_PLAY,
			SystemHook::ButtonHoverSoundPlay => functions::BUTTON_HOVER_SOUND_PLAY,
		}
	}

	pub fn call(self, cx: &mut UiCx<'_>) -> u32 {
		match self {
			SystemHook::DebugTrace => 0,
			SystemHook::OkClickSoundPlay => {
				civ3_game::audio_policy::ok_click_sound_play(&mut cx.rules())
			}
			SystemHook::ButtonHoverSoundPlay => {
				civ3_game::audio_policy::button_hover_sound_play(&mut cx.rules())
			}
		}
	}
}

/// The key hook (`void (*)(uint32_t)`) and the presses' callbacks
/// (`uint32_t (*)(int32_t, int32_t)`), which nothing sets: no callback can
/// be one.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum KeyHook {}
civ3_base::pointer_layout!(KeyHook);
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum PressCallback {}
civ3_base::pointer_layout!(PressCallback);

#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct WindowSystemState {
	#[hash(skip)]
	pub tooltip_font: Option<FontRef>,
	pub pad0: [u8; 0x10 - 4],
	/// 0x10
	pub tooltip_background: u32,
	pub pad0b: [u8; 0x28 - 0x14],
	/// 0x28
	#[hash(skip)]
	pub last_mouse_move: Option<WindowId>,
	pub pad1: [u8; 0x34 - 0x2c],
	/// 0x34
	#[hash(skip)]
	pub global_input_hook: Option<SystemHook>,
	#[hash(skip)]
	pub global_key_hook: Option<KeyHook>,
	#[hash(skip)]
	pub global_left_down_hook: Option<PressCallback>,
	#[hash(skip)]
	pub global_right_down_hook: Option<PressCallback>,
	#[hash(skip)]
	pub global_ok_hook: Option<SystemHook>,
	#[hash(skip)]
	pub global_cancel_hook: Option<SystemHook>,
	#[hash(skip)]
	pub global_passover_hook: Option<SystemHook>,
	/// 0x50
	pub mouse_nonclient: u32,
	pub tracking_type: u32,
	#[hash(skip)]
	pub tracking_window: Option<WindowId>,
	pub tracking_x: i32,
	pub tracking_y: i32,
	/// 0x64
	#[hash(skip)]
	pub event_window: Option<WindowId>,
	#[hash(skip)]
	pub mouse_capture: Option<WindowId>,
	#[hash(skip)]
	pub nc_mouse_capture: Option<WindowId>,
	#[hash(skip)]
	pub key_capture: Option<WindowId>,
	#[hash(skip)]
	pub original_input: Option<WindowId>,
	#[hash(skip)]
	pub internal_capture: Option<WindowId>,
	#[hash(skip)]
	pub nc_internal_capture: Option<WindowId>,
	/// 0x80
	pub internal_capture_which: u32,
	pub animation_mode: u32,
	#[hash(skip)]
	pub co_modal: Option<WindowId>,
	#[hash(skip)]
	pub modal_window: Option<WindowId>,
	/// 0x90
	pub modal_count: i32,
	pub pad3: [u8; 4],
	/// 0x98
	#[hash(skip)]
	pub default_focus_window: Option<WindowId>,
}
