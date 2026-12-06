//! The engine's drawing objects: bitmap colours, fonts and font tables, and
//! the line object. The movie player is the interface's.

use civ3_base::{F32, Fields, Handle, Vtable};
use civ3_jgl::font::{FontHolder, FontRef as JglFontRef};

#[derive(Fields, Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct BitmapQuad {
	pub blue: u8,
	pub green: u8,
	pub red: u8,
	pub reserved: u8,
}

#[derive(Fields, Clone, Debug)]
pub struct BitmapInfo {
	#[hash(skip)]
	pub header: [u8; 40],
	pub colors: [BitmapQuad; 256],
}

impl Default for BitmapInfo {
	fn default() -> Self {
		Self {
			header: [0; 40],
			colors: [BitmapQuad::default(); 256],
		}
	}
}

/// The engine's font, whose fields from +4 are jgl's font holder
/// (`civ3_jgl::font::FontHolder`): jgl writes its metrics there.
#[derive(Fields, Clone, Copy, Debug, Default, PartialEq, Eq)]
#[save(none)]
pub struct DrawingFont {
	pub vtable: Vtable,
	#[hash(skip)]
	pub jgl_font: Option<JglFontRef>,
	/// -1 uses line_height, otherwise baseline_height + this
	pub extra_height: i32,
	/// tmHeight + tmExternalLeading
	pub line_height: i32,
	/// tmAscent - tmInternalLeading
	pub baseline_height: i32,
	pub internal_leading: i32,
	pub ascent: i32,
	pub descent: i32,
}
pub type DrawingFontRef = Handle<DrawingFont>;

impl DrawingFont {
	/// Its fields from +4, as jgl's font holder, which jgl's font is given.
	pub fn holder(&self) -> FontHolder {
		FontHolder {
			font: self.jgl_font,
			extra_height: self.extra_height,
			line_height: self.line_height,
			baseline_height: self.baseline_height,
			internal_leading: self.internal_leading,
			ascent: self.ascent,
			descent: self.descent,
		}
	}

	/// Its fields from +4 as jgl's font left them.
	pub fn set_holder(&mut self, holder: &FontHolder) {
		self.jgl_font = holder.font;
		self.extra_height = holder.extra_height;
		self.line_height = holder.line_height;
		self.baseline_height = holder.baseline_height;
		self.internal_leading = holder.internal_leading;
		self.ascent = holder.ascent;
		self.descent = holder.descent;
	}
}

#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct DrawingFontTable {
	pub vtable: Vtable,
	pub count: i32,
	pub step: i32,
	pub maximum: i32,
	pub minimum: i32,
	/// Its fonts, by size and style, which it owns: in the engine state's
	/// arena of fonts.
	#[hash(skip)]
	pub fonts: Option<Vec<DrawingFontRef>>,
}

#[derive(Fields, Clone, Copy, Debug, Default)]
#[save(none)]
pub struct LineRenderer {
	pub vtable: Vtable,
	pub nt_dib_order: u8,
	pub active: u8,
	pub pad: [u8; 2],
	/// Its pen, which the original's OpenGL context was; 0 for none.
	pub context: civ3_render2d::lines::PenHandle,
	pub mode: u32,
	pub rgba: [F32; 4],
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;

	#[test]
	fn layouts() {
		assert_eq!(BitmapQuad::LAYOUT.size, 4);
		assert_eq!(civ3_base::original_offset!(BitmapInfo, "colors"), 40);
		assert_eq!(civ3_base::original_offset!(DrawingFont, "jgl_font"), 4);
		assert_eq!(civ3_base::original_offset!(DrawingFont, "extra_height"), 8);
		assert_eq!(civ3_base::original_offset!(DrawingFont, "line_height"), 12);
		assert_eq!(
			civ3_base::original_offset!(DrawingFont, "baseline_height"),
			16
		);
		assert_eq!(civ3_base::original_offset!(LineRenderer, "context"), 8);
	}

	#[test]
	fn holder_round_trip() {
		let font = DrawingFont {
			extra_height: -1,
			line_height: 14,
			baseline_height: 10,
			internal_leading: 2,
			ascent: 11,
			descent: 3,
			..DrawingFont::default()
		};
		let mut other = DrawingFont::default();
		other.set_holder(&font.holder());
		assert_eq!(other, font);
	}
}
