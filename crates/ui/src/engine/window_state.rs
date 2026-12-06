//! The input and modal windows' fields of the engine's `ui_defaults`
//! object.

use civ3_base::Fields;
use civ3_engine::drawing::DrawingFontRef;
use civ3_engine::regions::WindowId;

use crate::state::UiCx;

/// The window system's hooks of no argument (`uint32_t (*)()`): after a
/// key, an OK button's click, a Cancel button's and a button's hover, by
/// their original functions, which `game::sound_set_up` installs.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum SystemHook {
	debug_trace,
	ok_click_sound_play,
	button_hover_sound_play,
}
civ3_base::pointer_layout!(SystemHook);

impl SystemHook {
	pub const fn address(self) -> u32 {
		use civ3_base::symbols::functions;
		match self {
			SystemHook::debug_trace => functions::debug_trace,
			SystemHook::ok_click_sound_play => functions::ok_click_sound_play,
			SystemHook::button_hover_sound_play => functions::button_hover_sound_play,
		}
	}

	pub fn call(self, cx: &mut UiCx<'_>) -> u32 {
		match self {
			SystemHook::debug_trace => civ3_engine::debug_trace::debug_trace(),
			SystemHook::ok_click_sound_play => {
				civ3_game::audio_policy::ok_click_sound_play(&mut cx.rules())
			}
			SystemHook::button_hover_sound_play => {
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
	pub tooltip_font: Option<DrawingFontRef>,
	pub pad0: [u8; 0x10 - 4],
	/// 0x10
	pub tooltip_background: u32,
	pub pad0b: [u8; 0x28 - 0x14],
	/// 0x28
	#[hash(skip)]
	pub moved_over: Option<WindowId>,
	pub pad1: [u8; 0x34 - 0x2c],
	/// 0x34
	#[hash(skip)]
	pub after_key: Option<SystemHook>,
	#[hash(skip)]
	pub key_hook: Option<KeyHook>,
	#[hash(skip)]
	pub left_press_callback: Option<PressCallback>,
	#[hash(skip)]
	pub right_press_callback: Option<PressCallback>,
	#[hash(skip)]
	pub ok_click: Option<SystemHook>,
	#[hash(skip)]
	pub cancel_click: Option<SystemHook>,
	#[hash(skip)]
	pub button_hover: Option<SystemHook>,
	/// 0x50
	pub pointer_in_frame: u32,
	pub drag_hit: u32,
	#[hash(skip)]
	pub drag_window: Option<WindowId>,
	pub drag_x: i32,
	pub drag_y: i32,
	/// 0x64
	#[hash(skip)]
	pub handling: Option<WindowId>,
	#[hash(skip)]
	pub input_holder: Option<WindowId>,
	#[hash(skip)]
	pub secondary_input_holder: Option<WindowId>,
	#[hash(skip)]
	pub keyboard_focus: Option<WindowId>,
	#[hash(skip)]
	pub current_input_target: Option<WindowId>,
	#[hash(skip)]
	pub hovered_window: Option<WindowId>,
	#[hash(skip)]
	pub secondary_hovered_window: Option<WindowId>,
	/// 0x80
	pub left_pressed: u32,
	pub presenting: u32,
	#[hash(skip)]
	pub modal_other: Option<WindowId>,
	#[hash(skip)]
	pub modal_window: Option<WindowId>,
	/// 0x90
	pub modal_count: i32,
	pub pad3: [u8; 4],
	/// 0x98
	#[hash(skip)]
	pub fallback_input: Option<WindowId>,
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;
	use civ3_base::original_offset;

	#[test]
	fn layout() {
		assert_eq!(
			original_offset!(WindowSystemState, "tooltip_background"),
			0x10
		);
		assert_eq!(original_offset!(WindowSystemState, "moved_over"), 0x28);
		assert_eq!(original_offset!(WindowSystemState, "after_key"), 0x34);
		assert_eq!(original_offset!(WindowSystemState, "button_hover"), 0x4c);
		assert_eq!(
			original_offset!(WindowSystemState, "pointer_in_frame"),
			0x50
		);
		assert_eq!(original_offset!(WindowSystemState, "handling"), 0x64);
		assert_eq!(
			original_offset!(WindowSystemState, "secondary_hovered_window"),
			0x7c
		);
		assert_eq!(original_offset!(WindowSystemState, "left_pressed"), 0x80);
		assert_eq!(original_offset!(WindowSystemState, "modal_window"), 0x8c);
		assert_eq!(original_offset!(WindowSystemState, "modal_count"), 0x90);
		assert_eq!(original_offset!(WindowSystemState, "fallback_input"), 0x98);
		assert_eq!(WindowSystemState::LAYOUT.size, 0x9c);
	}
}
