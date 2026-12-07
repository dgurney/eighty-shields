//! The rules' part of WinMain's set-up: the AI's flavours' preferences, which
//! WinMain reads before the game's run, and its read of a preference. The
//! rest of WinMain is the application's (`civ3-app`'s `game::win_main`); the
//! rules' harness of saves calls these as the start-up does.

use crate::prefs;
use crate::state::Cx;

const FLOAT_0_01: f32 = f32::from_bits(0x3c23_d70a);
const STR_FLAVOR_RELATION_PORTION: &[u8] = b"FlavorRelationPortion";
const STR_FLAVOR_RELATION_TYPE: &[u8] = b"FlavorRelationType";
const STR_FLAVOR_TECH_BASE_PORTION: &[u8] = b"FlavorTechBasePortion";

/// The preference `key`'s number, `value` where the file has none.
pub fn pref(cx: &mut Cx<'_>, key: &[u8], value: i32) -> i32 {
	prefs::read_int(cx, key, value, 0)
}

/// `civ3::flavors`' function that WinMain calls.
pub mod flavors {
	use civ3_base::F32;

	use super::{
		FLOAT_0_01, STR_FLAVOR_RELATION_PORTION, STR_FLAVOR_RELATION_TYPE,
		STR_FLAVOR_TECH_BASE_PORTION, pref,
	};
	use crate::state::Cx;

	/// The AI's flavours' preferences: FlavorRelationType, 0 to 4 (4 where
	/// it is outside), and FlavorRelationPortion and FlavorTechBasePortion,
	/// percentages (90 and 30 by default) kept as fractions (0x004406e0).
	pub fn read_prefs(cx: &mut Cx<'_>) {
		let mut r#type = pref(cx, STR_FLAVOR_RELATION_TYPE, 4);
		if r#type > 4 || r#type < 0 {
			r#type = 4;
		}
		cx.gs.flavor_relation_type = r#type;
		// Percentages, as floats: each times the float 0.01 as a double.
		let portion = |percent: i32| F32::new((f64::from(percent) * f64::from(FLOAT_0_01)) as f32);
		let relation = pref(cx, STR_FLAVOR_RELATION_PORTION, 90);
		cx.gs.flavor_relation_portion = portion(relation);
		let tech = pref(cx, STR_FLAVOR_TECH_BASE_PORTION, 30);
		cx.gs.flavor_tech_base_portion = portion(tech);
	}
}
