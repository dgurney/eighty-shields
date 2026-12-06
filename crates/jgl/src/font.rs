//! jgl.dll's font object (vtable 0x100688ac, 0x24 bytes, ctor 0x1003c190):
//! construction, TrueType installation, metrics written into its
//! DrawingFont holder, and text measurement.

use civ3_base::{Fields, Handle, Vtable};

use crate::object::{Object, ObjectRef};
use crate::state::JglState;

/// The exe's font from its +0x04 (`civ3::DrawingFont`), which the font
/// writes its metrics into. The engine passes its font's fields from +4 as
/// one, and takes them back.
#[derive(Fields, Clone, Copy, Debug, Default, PartialEq, Eq)]
#[save(none)]
pub struct FontHolder {
	/// this font object, which its destructor clears
	#[hash(skip)]
	pub font: Option<FontRef>,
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
	pub const installed: u32 = 0x1;
}

pub mod font_slot {
	/// (flags): destroyed, and freed for bit 0
	pub const remove: u32 = 0x00;
	/// (path, face, size, style): its file installed, then create
	pub const load: u32 = 0x04;
	/// (face, size, style): 0, or an error
	pub const create: u32 = 0x08;
	/// (): its font deleted
	pub const release: u32 = 0x0c;
	/// (text, length): the text's width
	pub const width: u32 = 0x10;
}

/// The font's base (font_base_vtable), whose slots are all the font's:
/// the functions of its own vtable (`jgl_classes`).
pub struct FontBase;

/// The font: its base (font_base_vtable), whose slots are all the font's,
/// then the base every jgl object has (`Object`, 0x10001310), which
/// registers it in jgl's list of objects: its vtable (0x100688c0), whose
/// slot 0x00 deletes the font from the base's address (0x1003c710).
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct Font {
	pub vtable: Vtable,
	pub object: Vtable,
	#[hash(skip)]
	pub holder: Option<FontHolderId>,
	/// nothing sets it
	pub unknown_0c: u32,
	pub unknown_10: u32,
	pub flags: u32,
	/// The platform's font, an HFONT in the original. Of its value, jgl's
	/// code only tests whether it is 0 (release, create); the rest pass it
	/// on to the platform.
	pub font: u32,
	pub unknown_1c: u32,
	/// The original's name of the font resource file that names its
	/// TrueType file (its path, its extension.fot), from jgl's heap. The
	/// platform needs no font resource, so nothing sets it but the
	/// constructor.
	#[hash(skip)]
	pub resource: Option<Vec<u8>>,
}
pub type FontRef = Handle<Font>;

/// The face's name as a LOGFONTA holds it, whose lfFaceName is 32 bytes:
/// CreateFontIndirectA reads no more of the name the original copied there.
const face_size: usize = 32;

/// The styles' bits: bold, italic, underlined.
const bold: u32 = 1;
const italic: u32 = 2;
const underlined: u32 = 4;

/// The errors: the font not made, the font file not a font. The original's
/// for no face or path (3 and 0x10) have no counterpart, as the exe gives
/// both.
const not_made: u32 = 0xd;
const not_a_font: u32 = 0x1c;

fn live(jgl: &mut JglState, font: FontRef) -> &mut Font {
	jgl.fonts.get_mut(font).expect("a font in use is live")
}

impl Font {
	/// The constructor (0x1003c190) of the font at `font`, which the arena
	/// holds zeroed: the bases', then its own, of `holder`'s, with no font,
	/// its base registered in jgl's list of objects.
	pub fn construct(jgl: &mut JglState, font: FontRef, holder: Option<FontHolderId>) {
		live(jgl, font).vtable = civ3_base::jgl_vtable!(font_base_vtable);
		Object::construct(jgl, ObjectRef::Font(font));
		let f = live(jgl, font);
		f.vtable = civ3_base::jgl_vtable!(font_vtable);
		f.object = civ3_base::jgl_vtable!(font_object_vtable);
		f.holder = holder;
		f.unknown_10 = 0;
		f.flags = 0;
		f.font = 0;
		f.unknown_1c = 0;
		f.resource = None;
	}

	/// The destructor (0x1003c200): its holder's pointer to it cleared
	/// (`holder` is that pointer, the exe's font's +4, resolved by the
	/// caller), its font released (slot 0x0c's, called directly), then its
	/// bases'.
	pub fn destruct(jgl: &mut JglState, font: FontRef, holder: Option<&mut Option<FontRef>>) {
		let f = live(jgl, font);
		if f.holder.is_some()
			&& let Some(holder) = holder
		{
			*holder = None;
		}
		f.release_font();
		Object::destruct(jgl, ObjectRef::Font(font));
		live(jgl, font).vtable = civ3_base::jgl_vtable!(font_base_vtable);
	}

	/// Slot 0x00 (0x1003c6f0): destroyed, and freed for bit 0 of `flags`.
	pub fn do_delete_object(
		jgl: &mut JglState,
		font: FontRef,
		flags: u32,
		holder: Option<&mut Option<FontRef>>,
	) -> Option<FontRef> {
		Self::destruct(jgl, font, holder);
		if flags & 1 != 0 {
			crate::crt::operator_delete(jgl.fonts.remove(font));
		}
		Some(font)
	}

	/// Slot 0x10 (0x1003c600): the width of `length` bytes of `text`; 0
	/// where the fonts' measuring context is not open (graphsy slot 0xb8),
	/// as the original's GetTextExtentPoint32A of no context fails.
	pub fn do_text_width(jgl: &mut JglState, font: FontRef, text: &[u8], length: u32) -> i32 {
		if jgl.fonts_measuring == 0 {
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
	pub fn load_font(
		jgl: &mut JglState,
		font: FontRef,
		path: &[u8],
		face: &[u8],
		size: u32,
		style: u32,
		holder: Option<&mut FontHolder>,
	) -> u32 {
		live(jgl, font).release_font();
		let path = civ3_base::text::until_nul(path);
		let mut full = civ3_io::vfs::current_directory();
		full.push(b'\\');
		// The original builds the path in 0x104 bytes of its frame, which a
		// long current folder runs past; the whole path is given here.
		full.extend_from_slice(&path[..path.len().min(0x10000)]);
		if !civ3_render2d::text::load_file(&full) {
			return not_a_font;
		}
		live(jgl, font).flags |= font_flag::installed;
		Self::make_font(jgl, font, face, size, style, holder)
	}

	/// Slot 0x08 (0x1003c270): a font of `face`, `size` and `style` made,
	/// and its metrics written into the holder (`holder`, resolved by the
	/// caller): 0, or an error. A font of an installed file keeps the file
	/// and only makes the font again.
	pub fn make_font(
		jgl: &mut JglState,
		font: FontRef,
		face: &[u8],
		size: u32,
		style: u32,
		mut holder: Option<&mut FontHolder>,
	) -> u32 {
		let measuring = jgl.fonts_measuring != 0;
		let f = live(jgl, font);
		if f.flags & font_flag::installed == 0 {
			f.release_font();
		} else {
			let h = holder.as_deref_mut().expect("a font made has its holder");
			h.baseline_height = 0;
			h.line_height = 0;
			h.ascent = 0;
			h.descent = 0;
			if f.font != 0 {
				civ3_render2d::text::destroy(f.font);
				f.font = 0;
			}
		}
		// The original's LOGFONTA asks for TrueType faces only
		// (OUT_TT_ONLY_PRECIS), of weight 700 for bold, and of the size as
		// the em's height.
		let name = civ3_base::text::until_nul(face);
		let name = &name[..name.len().min(face_size)];
		let made = civ3_render2d::text::create(
			name,
			size as i32,
			style & bold != 0,
			style & italic != 0,
			style & underlined != 0,
		);
		f.font = made;
		if made == 0 {
			return not_made;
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
	/// file loaded for the session. The original returns whether it removed
	/// a resource, which nothing reads: its callers are the destructor, load
	/// and create here, which drop it, and the exe calls only slots 0x04,
	/// 0x08 and 0x10 of a font.
	pub fn release_font(&mut self) -> u32 {
		if self.font != 0 {
			civ3_render2d::text::destroy(self.font);
			self.font = 0;
		}
		0
	}
}

/// Its base's slot 0x00 (0x1003c710), through which jgl's list of objects
/// deletes it (`object::list_delete_all`): slot 0x00 of the font the base
/// is in.
pub fn delete_from_base(
	jgl: &mut JglState,
	font: FontRef,
	flags: u32,
	holder: Option<&mut Option<FontRef>>,
) -> Option<FontRef> {
	Font::do_delete_object(jgl, font, flags, holder)
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;

	#[test]
	fn layout() {
		assert_eq!(FontHolder::LAYOUT.size, 0x1c);
		assert_eq!(civ3_base::original_offset!(Font, "holder"), 0x08);
		assert_eq!(civ3_base::original_offset!(Font, "flags"), 0x14);
		assert_eq!(Font::LAYOUT.size, 0x24);
	}
}
