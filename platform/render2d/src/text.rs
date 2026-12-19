//! Fonts and the measures of text drawn in them: the font files loaded for
//! the session, the fonts made of them, and their metrics and text widths,
//! which decide the game's layout. Text drawn on a surface is as wide as it is
//! measured here. Glyphs are hinted and smoothed to match the metrics and
//! placement of Windows' TrueType rasteriser.
//!
//! A font is a number, as the game keeps it in a 32-bit field: 0 for none.
//! Each font made has a number of its own, never given again.

use crate::renderer::renderer;

pub type Font = u32;

// A font's metrics as Windows' TEXTMETRICA has them, in pixels.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Metrics {
	pub height: i32,
	pub ascent: i32,
	pub descent: i32,
	pub internal_leading: i32,
	pub external_leading: i32,
}

// The TrueType file at the game path `file` made available, under its
// family name, to the fonts made for the rest of the session: false where it
// is not there or not a font.
pub fn load_file(file: &[u8]) -> bool {
	renderer().fonts.load_file(file)
}

// A font of the face (a family name: one of no file loaded takes the first
// file loaded, or else the game's LSANS.TTF), `height` pixels to the em (12
// for 0), bold, italic and underlined as asked. Where no file can be loaded
// for it at all, it measures 0 and draws nothing. Bold and italic are made
// from the regular face, as Windows makes them for a family that has only
// that.
pub fn create(face: &[u8], height: i32, bold: bool, italic: bool, underline: bool) -> Font {
	renderer()
		.fonts
		.create(face, height, bold, italic, underline)
}

// The font no longer exists; the system font always does.
pub fn destroy(font: Font) {
	let fonts = &mut renderer().fonts;
	if font != fonts.system() {
		fonts.handles.entries.remove(&font);
	}
}

// The font of a surface whose text has no other, and the one that measures
// for a font that does not exist: "System" at 16 pixels.
pub fn system_font() -> Font {
	renderer().fonts.system()
}

// The metrics, and the width of `text` (code page 1252), in the font; in the
// system font where `font` does not exist.
pub fn metrics(font: Font) -> Metrics {
	renderer()
		.fonts
		.measured(font)
		.map_or_else(Metrics::default, |f| f.metrics)
}

pub fn measure(font: Font, text: &[u8]) -> i32 {
	renderer()
		.fonts
		.measured(font)
		.map_or(0, |f| f.measure(text))
}

/// Complete an independent font for labels that may include every
/// printable Windows-1252 character. The original game's fonts are
/// shared by drawing and layout, so they must retain their advances.
pub fn complete_cp1252(font: Font) {
	if let Some(instance) = renderer().fonts.instance(font) {
		instance.complete_cp1252();
	}
}

/// Visits each glyph's antialiased mask at its offset from the baseline.
/// The callback draws outside the renderer and must not call it again.
pub fn coverage(font: Font, text: &[u8], draw: impl FnMut(i32, i32, i32, &[u8])) {
	if let Some(instance) = renderer().fonts.measured(font) {
		instance.coverage(text, draw);
	}
}
