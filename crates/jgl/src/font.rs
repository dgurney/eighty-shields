//! jgl.dll's font object (vtable 0x100688ac, 0x24 bytes, ctor 0x1003c190):
//! construction, TrueType installation, metrics written into its
//! Font holder, and text measurement.

use civ3_base::{Fields, Handle, Vtable};

use crate::object::{GsObject, ObjectRef};
use crate::state::JglState;

/// The exe's font from its +0x04 (`Font`), which the font
/// writes its metrics into. The engine passes its font's fields from +4 as
/// one, and takes them back.
#[derive(Fields, Clone, Copy, Debug, Default, PartialEq, Eq)]
#[save(none)]
pub struct FontHolder {
	/// this font object, which its destructor clears
	#[hash(skip)]
	pub font: Option<JglFontRef>,
	pub extra_height: i32,
	/// tmHeight + tmExternalLeading
	pub line_height: i32,
	/// tmAscent - tmInternalLeading
	pub baseline_height: i32,
	pub internal_leading: i32,
	pub ascent: i32,
	pub descent: i32,
}

/// The exe's fonts as jgl names them (`FontHolder*`): an identity the
/// engine gives each of its fonts, which jgl cannot name.
pub enum FontHolderObject {}
pub type FontHolderId = Handle<FontHolderObject>;

/// Its flags (+0x14).
pub mod font_flag {
	/// Its font file is installed (slot 0x04): a new font of it (slot 0x08)
	/// keeps the file.
	pub const INSTALLED: u32 = 0x1;
}

pub mod font_slot {
	/// (flags): destroyed, and freed where `free`
	pub const REMOVE: u32 = 0x00;
	/// (path, face, size, style): its file installed, then create
	pub const INIT_FROM_FILE: u32 = 0x04;
	/// (face, size, style): 0, or an error
	pub const INIT: u32 = 0x08;
	/// (): its font deleted
	pub const CLOSE: u32 = 0x0c;
	/// (text, length): the text's width
	pub const WIDTH: u32 = 0x10;
}

/// The font's base (gs_font_vtable), whose slots are all the font's:
/// the functions of its own vtable (`jgl_classes`).
pub struct GsFont;

/// The font: its base (gs_font_vtable), whose slots are all the font's,
/// then the base every jgl object has (`GsObject`, 0x10001310), which
/// registers it in jgl's list of objects: its vtable (0x100688c0), whose
/// slot 0x00 deletes the font from the base's address (0x1003c710).
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct JglFont {
	pub vtable: Vtable,
	#[hash(skip)]
	pub holder: Option<FontHolderId>,
	/// 0x08, the secondary base used by the object list's deleting destructor.
	pub gs_object_vtable: Vtable,
	/// The word after the object vtable is left uninitialized on every JGL object.
	pub object_reserved: u32,
	// JGLFont only clears 0x10 and 0x1c in the constructor.
	#[layout(offset = 0x14)]
	pub flags: u32,
	/// The platform's font, an HFONT in the original. Of its value, jgl's
	/// code only tests whether it is 0 (release, create); the rest pass it
	/// on to the platform.
	pub font: u32,
	/// The original's name of the font resource file that names its
	/// TrueType file (its path, its extension.fot), from jgl's heap. The
	/// platform needs no font resource, so nothing sets it but the
	/// constructor.
	#[hash(skip)]
	#[layout(offset = 0x20)]
	pub resource: Option<Vec<u8>>,
}
pub type JglFontRef = Handle<JglFont>;

/// The face's name as a LOGFONTA holds it, whose lfFaceName is 32 bytes:
/// CreateFontIndirectA reads no more of the name the original copied there.
const FACE_SIZE: usize = 32;

/// The styles' bits: bold, italic, underlined.
const BOLD: u32 = 1;
const ITALIC: u32 = 2;
const UNDERLINED: u32 = 4;

/// The errors: the font not made, the font file not a font. The original's
/// for no face or path (3 and 0x10) have no counterpart, as the exe gives
/// both.
const NOT_MADE: u32 = 0xd;
const NOT_A_FONT: u32 = 0x1c;

fn live(jgl: &mut JglState, font: JglFontRef) -> &mut JglFont {
	jgl.fonts.get_mut(font).expect("a font in use is live")
}

impl JglFont {
	/// The constructor (0x1003c190) of the font at `font`, which the arena
	/// holds zeroed: the bases', then its own, of `holder`'s, with no font,
	/// its base registered in jgl's list of objects.
	pub fn construct(jgl: &mut JglState, font: JglFontRef, holder: Option<FontHolderId>) {
		live(jgl, font).vtable = civ3_base::jgl_vtable!(GS_FONT_VTABLE);
		GsObject::construct(jgl, ObjectRef::Font(font));
		let f = live(jgl, font);
		f.vtable = civ3_base::jgl_vtable!(JGL_FONT_VTABLE);
		f.gs_object_vtable = civ3_base::jgl_vtable!(JGL_FONT_OBJECT_VTABLE);
		f.holder = holder;

		f.flags = 0;
		f.font = 0;

		f.resource = None;
	}

	/// The destructor (0x1003c200): its holder's pointer to it cleared
	/// (`holder` is that pointer, the exe's font's +4, resolved by the
	/// caller), its font released (slot 0x0c's, called directly), then its
	/// bases'.
	pub fn destruct(jgl: &mut JglState, font: JglFontRef, holder: Option<&mut Option<JglFontRef>>) {
		let f = live(jgl, font);
		if f.holder.is_some()
			&& let Some(holder) = holder
		{
			*holder = None;
		}
		f.close();
		GsObject::destruct(jgl, ObjectRef::Font(font));
		live(jgl, font).vtable = civ3_base::jgl_vtable!(GS_FONT_VTABLE);
	}

	/// Destroyed and freed (slot 0x00, 0x1003c6f0, which jgl's list of
	/// objects reaches through the font's base, 0x1003c710).
	pub fn delete(jgl: &mut JglState, font: JglFontRef, holder: Option<&mut Option<JglFontRef>>) {
		Self::destruct(jgl, font, holder);
		jgl.fonts.remove(font);
	}

	/// Slot 0x10 (0x1003c600): the width of `length` bytes of `text`; 0
	/// where the fonts' measuring context is not open (graphsy slot 0xb8),
	/// as the original's GetTextExtentPoint32A of no context fails.
	pub fn do_width(jgl: &mut JglState, font: JglFontRef, text: &[u8], length: u32) -> i32 {
		if !jgl.font_dc_open {
			return 0;
		}
		// No more than `text` holds: the original reads on past a length
		// longer than the caller's text.
		let length = text.len().min(length as usize);
		civ3_render2d::text::measure(live(jgl, font).font, &text[..length])
	}

	/// Slot 0x04 (0x1003c3e0): the TrueType file at `path` (in the current
	/// folder) loaded, then a font of `face` made (slot 0x08). The original
	/// installs it as Windows' old font resource that names it, the file of
	/// its name with the extension.fot, written where it is missing, which
	/// the platform does without.
	pub fn init_from_file(
		jgl: &mut JglState,
		font: JglFontRef,
		path: &[u8],
		face: &[u8],
		size: u32,
		style: u32,
		holder: Option<&mut FontHolder>,
	) -> u32 {
		live(jgl, font).close();
		let path = civ3_base::text::until_nul(path);
		let mut full = civ3_io::vfs::current_directory();
		full.push(b'\\');
		// The original builds the path in 0x104 bytes of its frame, which a
		// long current folder runs past; the whole path is given here.
		full.extend_from_slice(&path[..path.len().min(0x10000)]);
		if !civ3_render2d::text::load_file(&full) {
			return NOT_A_FONT;
		}
		live(jgl, font).flags |= font_flag::INSTALLED;
		Self::init(jgl, font, face, size, style, holder)
	}

	/// Slot 0x08 (0x1003c270): a font of `face`, `size` and `style` made,
	/// and its metrics written into the holder (`holder`, resolved by the
	/// caller): 0, or an error. A font of an installed file keeps the file
	/// and only makes the font again.
	pub fn init(
		jgl: &mut JglState,
		font: JglFontRef,
		face: &[u8],
		size: u32,
		style: u32,
		mut holder: Option<&mut FontHolder>,
	) -> u32 {
		let measuring = jgl.font_dc_open;
		let f = live(jgl, font);
		if f.flags & font_flag::INSTALLED == 0 {
			f.close();
		} else {
			let h = holder.as_deref_mut().expect("a font made has its holder");
			h.baseline_height = 0;
			h.line_height = 0;
			h.ascent = 0;
			h.descent = 0;
			f.close();
		}
		// The original's LOGFONTA asks for TrueType faces only
		// (OUT_TT_ONLY_PRECIS), of weight 700 for bold, and of the size as
		// the em's height.
		let name = civ3_base::text::until_nul(face);
		let name = &name[..name.len().min(FACE_SIZE)];
		let made = civ3_render2d::text::create(
			name,
			size as i32,
			style & BOLD != 0,
			style & ITALIC != 0,
			style & UNDERLINED != 0,
		);
		f.font = made;
		if made == 0 {
			return NOT_MADE;
		}
		// Measured where the fonts' measuring context is open (graphsy slot
		// 0xb8); else zeros, for the TEXTMETRICA that the original's
		// GetTextMetricsA of no context leaves unwritten.
		let m = if measuring {
			civ3_render2d::text::metrics(made)
		} else {
			civ3_render2d::text::Metrics::default()
		};
		let h = holder.expect("a font made has its holder");
		h.line_height = m.height + m.external_leading;
		h.baseline_height = m.ascent - m.internal_leading;
		h.internal_leading = m.internal_leading;
		h.ascent = m.ascent;
		h.descent = m.descent;
		0
	}

	/// Slot 0x0c (0x1003c5b0): its font deleted, where there is one. The
	/// original also removes its font resource, where it made one, and
	/// tells every window that the fonts changed; the platform keeps a font
	/// file loaded for the session. Nothing reads the original's result,
	/// whether it removed a resource: its callers are the destructor, load
	/// and create here, which drop it, and the exe calls only slots 0x04,
	/// 0x08 and 0x10 of a font.
	pub fn close(&mut self) {
		if self.font != 0 {
			civ3_render2d::text::destroy(self.font);
			self.font = 0;
		}
	}
}

#[cfg(test)]
mod tests {
	use super::JglFont;
	use civ3_base::{layout::OriginalLayout, original_offset};

	#[test]
	fn object_list_uses_the_secondary_font_base() {
		assert_eq!(original_offset!(JglFont, "holder"), 0x04);
		assert_eq!(original_offset!(JglFont, "gs_object_vtable"), 0x08);
		assert_eq!(original_offset!(JglFont, "flags"), 0x14);
		assert_eq!(original_offset!(JglFont, "resource"), 0x20);
		assert_eq!(JglFont::LAYOUT.size, 0x24);
	}
}
