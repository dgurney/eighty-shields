//! The edit fields' look, and what the edit field's methods share: its
//! surface's size, its rows and its asterisks.

use civ3_base::Fields;
use civ3_engine::pcx::Surface;
use civ3_engine::regions::WindowId;

use crate::engine::form::SurfaceAt;
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::window::window_helpers;
use crate::state::UiCx;
use crate::text_field::TextField;

/// The edit fields' look (`the_edit_field_style`, the interface's
/// `ui_colors_a`).
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct EditFieldStyle {
	pub background: i32,
	pub frame_width: i32,
	/// 8
	pub padding: i32,
	/// 0xc
	pub text_shadow: i32,
	pub shadow_dx: i32,
	pub shadow_dy: i32,
	/// 0x18
	pub selected_background: i32,
	pub selected_text: i32,
}

impl EditFieldStyle {
	/// Its initial value in the image.
	pub const initial: Self = Self {
		background: 255,
		frame_width: 1,
		padding: 4,
		text_shadow: -1,
		shadow_dx: 1,
		shadow_dy: 1,
		selected_background: -1,
		selected_text: -1,
	};
}

/// The edit fields' colours (`the_edit_field_colors`, the interface's
/// `ui_colors_b`), zero in the image.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct EditFieldColors {
	pub frame_light: i32,
	pub frame_dark: i32,
	/// 8
	pub text: i32,
}

/// The asterisks' buffer's size, and the most lines a field's wrap keeps.
pub const mask_size: usize = 0x100;
pub const line_capacity: usize = 0x400;

/// The field's own surface.
pub fn surface(field: WindowId) -> SurfaceAt {
	SurfaceAt::Form(field)
}

/// The surface's width: its jgl surface's, or 0 without one.
pub fn surface_width(cx: &mut UiCx<'_>, at: SurfaceAt) -> i32 {
	window_helpers::surface_width(cx, at) as i32
}

/// The surface's height: its jgl surface's, or 0 without one.
pub fn surface_height(cx: &mut UiCx<'_>, at: SurfaceAt) -> i32 {
	window_helpers::surface_height(cx, at) as i32
}

/// The height of a line of the field's text.
pub fn line_height(cx: &mut UiCx<'_>, field: WindowId) -> i32 {
	<Surface as SurfaceTextAlignment>::line_height(cx, surface(field)) as i32
}

/// The lines the field shows: its height over a line's, at least 1. The
/// original divides again for the result.
pub fn rows(cx: &mut UiCx<'_>, field: WindowId, function: &str) -> i32 {
	let measure = |cx: &mut UiCx<'_>| {
		let height = surface_height(cx, surface(field));
		civ3_base::x86::checked_div(height, line_height(cx, field), function)
	};
	if measure(cx) < 1 {
		return 1;
	}
	measure(cx)
}

/// The field's text as asterisks, one for each of its characters, as the
/// original writes them into a buffer of `mask_size`. Only a text field
/// group's field in a popup of the flag `text_framed` is masked, which no
/// caller passes; its text would stay under 0x100 characters by its
/// limit's setting, so the buffer is cut there.
pub fn mask(cx: &UiCx<'_>, field: WindowId) -> Vec<u8> {
	let n = cx.ui.windows.part::<TextField>(field).text_len();
	vec![b'*'; n.min(mask_size - 1)]
}

/// The C string at `at` of a field's buffer (its text, or its asterisks):
/// up to its NUL.
pub fn c_string(buffer: &[u8], at: usize) -> &[u8] {
	civ3_base::text::cstr::view(buffer.get(at..).unwrap_or(&[]))
}

/// The bytes of a field's buffer from `at` on, which a count of
/// characters reads past the text's NUL as the original's does.
pub fn rest(buffer: &[u8], at: usize) -> &[u8] {
	buffer.get(at..).unwrap_or(&[])
}

/// The field's buffer, whole (empty for a field without one).
pub fn raw_text(cx: &UiCx<'_>, field: WindowId) -> Vec<u8> {
	cx.ui
		.windows
		.part::<TextField>(field)
		.text
		.clone()
		.unwrap_or_default()
}

/// Whether the field shows its text as asterisks.
pub fn masked(cx: &UiCx<'_>, field: WindowId) -> bool {
	cx.ui.windows.part::<TextField>(field).flags & TextField::masked != 0
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;
	use civ3_base::original_offset;

	#[test]
	fn layouts() {
		assert_eq!(original_offset!(EditFieldStyle, "padding"), 8);
		assert_eq!(original_offset!(EditFieldStyle, "text_shadow"), 0xc);
		assert_eq!(
			original_offset!(EditFieldStyle, "selected_background"),
			0x18
		);
		assert_eq!(EditFieldStyle::LAYOUT.size, 0x20);
		assert_eq!(original_offset!(EditFieldColors, "text"), 8);
		assert_eq!(EditFieldColors::LAYOUT.size, 0xc);
	}
}
