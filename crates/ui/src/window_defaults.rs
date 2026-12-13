//! The controls' metrics and press settings that the interface's styles
//! set.

use civ3_base::Fields;

/// The controls' title metrics (`the_window_metrics`).
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct WindowMetrics {
	pub before_title_height: [u32; 3],
	/// 0xc
	pub title_height: i32,
	pub after_title_height: [u32; 3],
}

/// The settings a control takes as it is made and reset
/// (`the_control_settings`, control_settings 0x0072ffc8): its frame's
/// colours and thickness, and the shortest press.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct ControlSettings {
	pub back_color: i32,
	pub upper_bevel_color: i32,
	pub lower_bevel_color: i32,
	/// 0xc
	pub bevel_thickness: i32,
	/// 0x10
	pub min_press: u32,
}

impl ControlSettings {
	/// Its initial value in the image.
	pub const INITIAL: Self = Self {
		back_color: 247,
		upper_bevel_color: 7,
		lower_bevel_color: 248,
		bevel_thickness: 2,
		min_press: 125,
	};
}

/// The rest of a control's settings (`the_control_setting_defaults`,
/// control_setting_defaults 0x00cad498), zero in the image.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct ControlSettingDefaults {
	pub border_color: i32,
	/// 4
	pub focus_box_color: i32,
}
