//! The engine's font objects, which hold jgl's, the eight style rows of
//! the font table, and the global font's start-up and exit. The fonts are
//! the engine state's (`EngineState::fonts`), named by handle; jgl writes
//! a font's metrics into its fields from +4 (`DrawingFont::holder`).

use civ3_base::text::cstr;
use civ3_base::x86::checked_div;
use civ3_jgl::font::{Font, FontHolderId, FontRef};
use civ3_jgl::graphsy::Graphsy;
use civ3_jgl::object::Holders;
use civ3_jgl::palette::{PaletteHolder, PaletteHolderId};
use civ3_jgl::sprite::{SpriteHolderId, SpriteRef};
use civ3_jgl::surface::{EngineSurface, EngineSurfaceId};

use crate::drawing::{DrawingFont, DrawingFontRef, DrawingFontTable};
use crate::state::EngineState;

/// The engine's fonts as jgl's font's destructor finds its holder (the
/// font's +4) to clear: a font's deletion reaches no other holder.
pub struct FontHolders<'a>(pub &'a mut civ3_base::Arena<DrawingFont>);

impl Holders for FontHolders<'_> {
	fn engine_surface(&mut self, id: EngineSurfaceId) -> Option<&mut dyn EngineSurface> {
		None
	}
	fn palette_holder(&mut self, id: PaletteHolderId) -> Option<&mut dyn PaletteHolder> {
		None
	}
	fn font_holder(&mut self, id: FontHolderId) -> Option<&mut Option<FontRef>> {
		self.0.get_mut(id.cast()).map(|font| &mut font.jgl_font)
	}
	fn sprite_holder(&mut self, id: SpriteHolderId) -> Option<&mut Option<SpriteRef>> {
		None
	}
}

mod source_literals {
	civ3_base::string!(pub font_default_name = b"Times New Roman");
}

impl DrawingFont {
	/// The constructor: its vtable, no jgl font.
	pub fn new() -> Self {
		DrawingFont {
			vtable: DrawingFont::class_vtable,
			jgl_font: None,
			..DrawingFont::default()
		}
	}

	/// The destructor: `release`.
	pub fn destruct(es: &mut EngineState, font: DrawingFontRef) {
		DrawingFont::release(es, font);
	}

	/// Its jgl font destroyed, whose destructor clears the font's pointer to
	/// it, and its metrics cleared.
	pub fn release(es: &mut EngineState, font: DrawingFontRef) {
		if let Some(jgl_font) = es.fonts[font].jgl_font {
			Graphsy::destroy_font(
				&mut es.jgl_state,
				&mut FontHolders(&mut es.fonts),
				Some(jgl_font),
			);
		}
		let font = &mut es.fonts[font];
		font.baseline_height = 0;
		font.line_height = 0;
		font.ascent = 0;
		font.descent = 0;
		font.extra_height = -1;
	}

	/// A jgl font made for it (its fields from +4 the holder jgl is given),
	/// and made of `name`, `size` and `style`, which writes its metrics into
	/// the font: 0, or an error.
	pub fn create(
		es: &mut EngineState,
		font: DrawingFontRef,
		name: &[u8],
		size: u32,
		style: u32,
	) -> u32 {
		DrawingFont::release(es, font);
		let made = make_jgl_font(es, font);
		let mut holder = es.fonts[font].holder();
		let result = Font::make_font(
			&mut es.jgl_state,
			made,
			name,
			size,
			style,
			Some(&mut holder),
		);
		es.fonts[font].set_holder(&holder);
		result
	}

	/// As `create`, the font file at `path` installed first.
	pub fn create_file(
		es: &mut EngineState,
		font: DrawingFontRef,
		path: &[u8],
		name: &[u8],
		size: u32,
		style: u32,
	) -> u32 {
		DrawingFont::release(es, font);
		let made = make_jgl_font(es, font);
		let mut holder = es.fonts[font].holder();
		let result = Font::load_font(
			&mut es.jgl_state,
			made,
			path,
			name,
			size,
			style,
			Some(&mut holder),
		);
		es.fonts[font].set_holder(&holder);
		result
	}

	/// The width of `text` to its NUL, or 0 without a jgl font.
	pub fn text_width(es: &mut EngineState, font: DrawingFontRef, text: &[u8]) -> u32 {
		let Some(jgl_font) = es.fonts[font].jgl_font else {
			return 0;
		};
		let text = cstr::view(text);
		Font::text_width(&mut es.jgl_state, jgl_font, text, text.len() as u32)
	}

	/// The width of `count` bytes of `text`, or of its text to a NUL among
	/// them; or 0 without a jgl font.
	pub fn text_width_n(
		es: &mut EngineState,
		font: DrawingFontRef,
		text: &[u8],
		mut count: i32,
	) -> u32 {
		let Some(jgl_font) = es.fonts[font].jgl_font else {
			return 0;
		};
		if count > 0 {
			// The text's end is its NUL, as it is the original's.
			let end = (count as usize).min(text.len());
			match text[..end].iter().position(|&b| b == 0) {
				Some(nul) => count = nul as i32,
				None if end < count as usize => count = end as i32,
				None => {}
			}
		}
		Font::text_width(&mut es.jgl_state, jgl_font, text, count as u32)
	}

	/// Where the line of `text` that fits `width_left` wraps, of its first
	/// `remaining` bytes: the offset in `text` of the next line's start, or
	/// none where the whole of it fits (its width then added to
	/// `text_flow_used`, the interface's flow's, and taken from
	/// `width_left`) or where a first word does not fit a line not yet
	/// used; `width_left` 0 where it wraps. A word's space is looked for
	/// past the remaining bytes' end by one, as the original's memchr does,
	/// up to the text's end.
	pub fn wrap_text(
		es: &mut EngineState,
		font: DrawingFontRef,
		text: &[u8],
		width_left: &mut i32,
		mut remaining: u32,
		text_flow_used: &mut i32,
	) -> Option<usize> {
		let first = 0;
		let mut at = 0usize;
		let mut available = *width_left;
		loop {
			if remaining == 0 {
				*text_flow_used += (*width_left as u32).wrapping_sub(available as u32) as i32;
				*width_left = available;
				return None;
			}
			let next = at + 1;
			let data = &text[next.min(text.len())..];
			let searched = &data[..(remaining as usize).min(data.len())];
			let Some(found) = searched.iter().position(|&b| b == b' ') else {
				break;
			};
			let space = next + found;
			let width = DrawingFont::text_width_n(es, font, &text[at..], (space - at) as i32);
			available = (available as u32).wrapping_sub(width) as i32;
			if available < 0 {
				*width_left = 0;
				if at != first {
					return Some(at + 1);
				}
				return Some(if *text_flow_used != 0 { at } else { space + 1 });
			}
			remaining = (at + remaining as usize - space) as u32;
			at = space;
		}
		let width = DrawingFont::text_width_n(es, font, &text[at..], remaining as i32);
		available = (available as u32).wrapping_sub(width) as i32;
		if available >= 0 {
			*text_flow_used += (*width_left as u32).wrapping_sub(available as u32) as i32;
			*width_left = available;
			return None;
		}
		*width_left = 0;
		if at != first {
			return Some(at + 1);
		}
		(*text_flow_used != 0).then_some(at)
	}

	/// The vector deleting destructor of the fonts `fonts`, an array whose
	/// first `fonts[0]` is: for `flags` bit 1 the array's fonts destroyed,
	/// the last first, else the first; and for bit 0 what was destroyed
	/// taken out of the engine state's fonts.
	pub fn vector_deleting_destructor(es: &mut EngineState, fonts: &[DrawingFontRef], flags: u32) {
		let destroyed = if flags & 2 != 0 { fonts } else { &fonts[..1] };
		for &font in destroyed.iter().rev() {
			DrawingFont::destruct(es, font);
		}
		if flags & 1 != 0 {
			for &font in destroyed {
				es.fonts.remove(font);
			}
		}
	}
}

/// `the_jgl()->make_font(&font->jgl_font)`: a jgl font of the font's, whose
/// holder is the font, kept in it.
fn make_jgl_font(es: &mut EngineState, font: DrawingFontRef) -> civ3_jgl::font::FontRef {
	let made = Graphsy::make_font(&mut es.jgl_state, Some(font.cast()));
	es.fonts[font].jgl_font = made;
	made.expect("jgl makes a font")
}

impl DrawingFontTable {
	/// The constructor: its vtable, no fonts.
	pub fn new() -> Self {
		DrawingFontTable {
			vtable: DrawingFontTable::class_vtable,
			count: 0,
			fonts: None,
			..DrawingFontTable::default()
		}
	}

	/// The destructor: `release`.
	pub fn destruct(&mut self, es: &mut EngineState) {
		self.release(es);
	}

	/// Its fonts deleted (their vector deleting destructor, slot 1 of the
	/// first, with flags 3).
	pub fn release(&mut self, es: &mut EngineState) {
		if let Some(fonts) = self.fonts.take() {
			DrawingFont::delete_fonts(es, &fonts, 3);
		}
		self.fonts = None;
	}

	/// Its deleting destructor (slot 0): its fonts released (the table's
	/// place is its owner's).
	pub fn scalar_deleting_destructor(&mut self, es: &mut EngineState, flags: u32) {
		self.destruct(es);
	}

	/// A font of each size from `low` to `high` by `step`, of each of the 8
	/// styles, of `name`, from the file at `path` where there is one: 0, or
	/// the first error; 3 for no step.
	pub fn create(
		&mut self,
		es: &mut EngineState,
		path: Option<&[u8]>,
		name: &[u8],
		low: i32,
		high: i32,
		step: i32,
	) -> u32 {
		if step == 0 {
			return 3;
		}
		self.release(es);
		self.step = step;
		self.maximum = high;
		self.minimum = low;
		let count = checked_div(
			(high as u32).wrapping_sub(low as u32) as i32,
			step,
			"DrawingFontTable::create",
		) + 1;
		self.count = count;
		// new[] of 8 styles of each size.
		let fonts: Vec<DrawingFontRef> = (0..(count as u32).wrapping_mul(8))
			.map(|_| es.fonts.insert(DrawingFont::new()))
			.collect();
		let fonts = self.fonts.insert(fonts).clone();
		for style in 0..8u32 {
			let mut size = low;
			let mut i = 0u32;
			while size <= high {
				let font =
					fonts[(count as u32).wrapping_mul(style).wrapping_add(i) as i32 as usize];
				let result = match path {
					Some(path) => {
						DrawingFont::create_file(es, font, path, name, size as u32, style)
					}
					None => DrawingFont::create(es, font, name, size as u32, style),
				};
				if result != 0 {
					return result;
				}
				i += 1;
				size = (size as u32).wrapping_add(step as u32) as i32;
			}
		}
		0
	}

	/// Its font of `size` and `style`, the nearest it has. The original
	/// clamps the size's index to the count, one past the row's last, and
	/// the style to 256, so that it can answer an address past the fonts,
	/// which its callers then read: here none.
	pub fn get(&self, size: i32, style: i32) -> Option<DrawingFontRef> {
		let mut index = checked_div(
			(size as u32).wrapping_sub(self.minimum as u32) as i32,
			self.step,
			"DrawingFontTable::get",
		);
		let mut style = style;
		if style < 0 {
			style = 0;
		}
		if style > 255 {
			style = 256;
		}
		if index < 0 {
			index = 0;
		}
		let count = self.count;
		if count <= index {
			index = count;
		}
		let at = (count as u32)
			.wrapping_mul(style as u32)
			.wrapping_add(index as u32);
		self.fonts.as_ref()?.get(at as usize).copied()
	}
}

/// The fonts' start: jgl's measuring context opened and `font` (the global
/// font) made the default, made of Times New Roman 12 where it has no jgl
/// font yet: 0, or an error; 3 for no font.
pub fn fonts_initialize(es: &mut EngineState, font: Option<DrawingFontRef>) -> u32 {
	let Some(font) = font else {
		return 3;
	};
	fonts_shutdown(es);
	let result = Graphsy::initialize_fonts(&mut es.jgl_state);
	if result != 0 {
		return result;
	}
	es.default_font = Some(font);
	if es.fonts[font].jgl_font.is_none() {
		return DrawingFont::create(es, font, source_literals::font_default_name.get(), 12, 0);
	}
	0
}

pub fn fonts_shutdown(es: &mut EngineState) {
	if es.jgl.is_some() {
		Graphsy::shutdown_fonts(&mut es.jgl_state);
	}
	es.default_font = None;
}

pub fn font_global_initialize(es: &mut EngineState) -> u32 {
	font_global_construct(es);
	font_global_register(es)
}

/// The global font (`EngineState::font_global`) constructed in its place.
pub fn font_global_construct(es: &mut EngineState) -> DrawingFontRef {
	let font = es.font_global;
	es.fonts[font] = DrawingFont::new();
	font
}

pub fn font_global_register(es: &mut EngineState) -> u32 {
	es.on_exit(font_global_destruct)
}

pub fn font_global_destruct(es: &mut EngineState) {
	let font = es.font_global;
	DrawingFont::destruct(es, font);
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn the_table_answers_its_nearest_font() {
		let mut es = EngineState::new();
		let fonts: Vec<_> = (0..16)
			.map(|_| es.fonts.insert(DrawingFont::new()))
			.collect();
		let table = DrawingFontTable {
			count: 2,
			step: 4,
			minimum: 8,
			maximum: 12,
			fonts: Some(fonts.clone()),
			..DrawingFontTable::new()
		};
		assert_eq!(table.get(8, 0), Some(fonts[0]));
		assert_eq!(table.get(12, 1), Some(fonts[3]));
		assert_eq!(table.get(2, -5), Some(fonts[0]));
		// Clamped to the count, one past the row: the next row's first.
		assert_eq!(table.get(40, 0), Some(fonts[2]));
		assert_eq!(table.get(40, 7), None);
		assert_eq!(table.get(8, 300), None);
	}
}
