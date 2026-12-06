//! The frame's default sprite pointers, copied in the caller's order.

use civ3_engine::flc::SpriteRef;

use crate::state::UiCx;

/// The windows' frame sprites (`window_frame_defaults`) set from the
/// caller's eleven, in the original's order and permutation.
pub fn window_frame_set_defaults(cx: &mut UiCx<'_>, source: Option<&[Option<SpriteRef>; 11]>) {
	let Some(input) = source else {
		return;
	};
	let output = &mut cx.ui.window_frame_defaults;
	output[0] = input[0];
	output[2] = input[1];
	output[1] = input[2];
	output[3] = input[3];
	output[4] = input[4];
	output[6] = input[5];
	output[7] = input[6];
	output[5] = input[7];
	output[9] = input[9];
	output[8] = input[10];
	output[10] = input[8];
}
