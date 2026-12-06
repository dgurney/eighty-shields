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
	pub setting_5fc: i32,
	pub setting_600: i32,
	pub setting_604: i32,
	/// 0xc
	pub setting_608: i32,
	/// 0x10
	pub min_press: u32,
}

impl ControlSettings {
	/// Its initial value in the image.
	pub const initial: Self = Self {
		setting_5fc: 247,
		setting_600: 7,
		setting_604: 248,
		setting_608: 2,
		min_press: 125,
	};
}

/// The rest of a control's settings (`the_control_setting_defaults`,
/// control_setting_defaults 0x00cad498), zero in the image.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct ControlSettingDefaults {
	pub setting_60c: i32,
	/// 4
	pub setting_610: i32,
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;
	use civ3_base::original_offset;

	#[test]
	fn layouts() {
		assert_eq!(original_offset!(WindowMetrics, "title_height"), 0xc);
		assert_eq!(WindowMetrics::LAYOUT.size, 0x1c);
		assert_eq!(original_offset!(ControlSettings, "setting_608"), 0xc);
		assert_eq!(original_offset!(ControlSettings, "min_press"), 0x10);
		assert_eq!(ControlSettings::LAYOUT.size, 0x14);
		assert_eq!(original_offset!(ControlSettingDefaults, "setting_610"), 4);
		assert_eq!(ControlSettingDefaults::LAYOUT.size, 8);
	}
}
