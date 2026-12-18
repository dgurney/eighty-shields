//! The engine's surface, which holds one of jgl's surfaces, which the PCX
//! decoders and most of the engine's drawing work on: its constructor,
//! destructors and `close`, the making of its jgl surface, and the PCX
//! reader, through which the game loads most of its art: the file mapped
//! whole and decoded into the surface, with the palette that the reader's
//! flags pick.
//!
//! Making a surface and ending it reset its link and drop-down tables
//! (`Spot`), whose timers' resets flush the posted timer ticks through
//! the event sink, so those take the sink.

use civ3_base::FixedString;
use civ3_jgl::graphsy::JglSystem;

use crate::files::MappedFile;
use crate::flc::{Civ3Palette, Civ3PaletteRef, PaletteList};
use crate::pcx::{Buffer, BufferClass, BufferOwner, JglBuffer, SURFACE_HOLDER};
use crate::regions::Spot;
use crate::state::EngineState;

/// What the constructor and `close` write to the fields after `jgl_flags`,
/// but for the first font and those that only the constructor clears, which
/// the code writes itself.
fn reset_fields(buffer: &mut Buffer, markup: u32) {
	buffer.draw_text_hook = None;
	buffer.paragraph_hook = None;
	buffer.indent = 0;
	buffer.pending_indent = 0;
	buffer.lines = 0;
	buffer.kind = 0;
	buffer.unused_24 = 0;
	buffer.pixel_format_set = 0;
	buffer.unused_2c = -1;
	buffer.draw_style = 0;
	buffer.wrap_style = 0;
	buffer.measure_style = 0;
	buffer.tag = 0;
	buffer.markup = markup;
	buffer.dropdown = -1;
	buffer.wrap_dropdown = 0;
	buffer.measure_dropdown = 0;
	buffer.draw_dropdown = 0;
	for k in 0..4 {
		if k != 0 {
			buffer.fonts[k] = None;
		}
		buffer.text_colors[k] = if k != 0 { -1 } else { 0 };
		buffer.shadow_colors[k] = -1;
		buffer.shadow_dx[k] = 2;
		buffer.shadow_dy[k] = 2;
	}
}

/// The flags that init makes the jgl surface with: its own, or the
/// surface's, or 1 if neither is given.
fn jgl_flags(buffer: &mut Buffer, flags: u32) -> u32 {
	if flags != 0 {
		buffer.jgl_flags = flags;
	} else if buffer.jgl_flags == 0 {
		buffer.jgl_flags = 1;
	}
	buffer.jgl_flags
}

/// The reader's search for the extension's dot, back from the end of the
/// name's `length` bytes: it never looks at the first byte, so a name whose
/// only dot is first gets the extension too.
fn has_extension(name: &[u8], length: u32) -> bool {
	(1..=length as usize)
		.rev()
		.any(|at| name.get(at).copied().unwrap_or(0) == b'.')
}

/// A palette that a surface owned deleted: its destructor, then its place in
/// the arena.
pub(crate) fn delete_palette(es: &mut EngineState, palette: Civ3PaletteRef) {
	Civ3Palette::destruct(es, palette);
	es.palettes.remove(palette);
}

impl Buffer {
	/// The constructor: the base's (its class's vtable, the standalone
	/// surface's), the two tables', and the fields cleared, the default font
	/// the first.
	pub fn new(owner: &mut dyn BufferOwner) -> Self {
		let graphics = owner.es().jgl;
		let link_spots = Spot::new(graphics, owner);
		let dropdown_spots = Spot::new(graphics, owner);
		let mut s = Self {
			buffer_vtable: BufferClass {
				vtable: civ3_base::vtable!(BUFFER_VTABLE),
				owner_window: None,
			},
			link_spots,
			dropdown_spots,
			..Self::default()
		};
		let es = owner.es();
		s.jgl_buffer = None;
		for i in 0..0x28 {
			s.link_names[i] = None;
			s.link_targets[i] = -2;
		}
		s.own_palette = None;
		s.jgl_flags = 0;
		reset_fields(&mut s, es.surface_markup);
		s.dropdown_arrow = None;
		s.unused_58 = 0;
		s.fonts[0] = es.default_font;
		s
	}

	/// The scalar deleting destructor used for a form's owned background
	/// (slot 3): the destructor; the block it frees is the surface's place,
	/// its owner's.
	pub fn delete_owned(&mut self, owner: &mut dyn BufferOwner) {
		self.destruct(owner);
	}

	/// The destructor: its class the standalone surface's again, which has
	/// no owner window; `close`, then the tables' destructors, last
	/// member first.
	pub fn destruct(&mut self, owner: &mut dyn BufferOwner) {
		self.buffer_vtable = BufferClass {
			vtable: civ3_base::vtable!(BUFFER_VTABLE),
			owner_window: None,
		};
		self.close(owner.es());
		let graphics = owner.es().jgl;
		self.dropdown_spots.destruct(graphics, owner);
		self.link_spots.destruct(graphics, owner);
	}

	/// The jgl surface destroyed through jgl's object (whose destructor
	/// clears `jgl_buffer`), the own palette deleted unless Buffer::resize
	/// is making a jgl surface, the links' names freed, and the fields
	/// cleared, but for `jgl_flags`, the tables' and those only the
	/// constructor clears. Returns the -1 that the original's fields take.
	pub fn close(&mut self, es: &mut EngineState) -> u32 {
		if let Some(graphics) = self.jgl_buffer {
			// graphsy's delete slot (0x8c): the jgl surface's scalar deleting
			// destructor, whose clearing of `jgl_buffer` through its holder
			// is the line after. One that graphsy's release deleted is gone,
			// as its destructor cleared the original's pointer to it.
			if es.jgl_state.surfaces.contains(graphics) {
				JglBuffer::delete(&mut es.jgl_state, graphics, None);
			}
			self.jgl_buffer = None;
		}
		if es.buffer_resizing == 0
			&& let Some(palette) = self.own_palette
		{
			delete_palette(es, palette);
			self.own_palette = None;
		}
		for i in 0..0x28 {
			if self.link_names[i].is_some() {
				self.link_names[i] = None;
			}
			self.link_targets[i] = -2;
		}
		reset_fields(self, es.surface_markup);
		self.fonts[0] = es.default_font;
		0xffff_ffff
	}

	/// init(width, height, bits, flags, kind): the surface released,
	/// and a jgl surface made of it through jgl's object (with `flags`, or 1
	/// if neither they nor the surface's are given) and created of that size
	/// and bits. Returns 0, the tables reset and the fonts set, or the jgl
	/// surface's error, the surface released again.
	pub fn init(
		&mut self,
		owner: &mut dyn BufferOwner,
		width: u32,
		height: u32,
		bits: u32,
		flags: u32,
		kind: u32,
	) -> u32 {
		self.close(owner.es());
		let flags = jgl_flags(self, flags);
		let es = owner.es();
		self.jgl_buffer =
			JglSystem::get_buffer_data(&mut es.jgl_state, Some(SURFACE_HOLDER), flags);
		let graphics = self.jgl_buffer.expect("graphsy makes the surface");
		let made = JglBuffer::init(
			&mut es.jgl_state,
			graphics,
			width,
			height,
			bits,
			self.jgl_flags,
		);
		if made != 0 {
			self.close(owner.es());
			return made;
		}
		self.clear_links(owner);
		self.reset_dropdowns(owner);
		let es = owner.es();
		self.set_font(es, es.default_font, None, None, None);
		self.kind = kind;
		Buffer::OK
	}

	/// Slot 1 (resize_buffer) uses the owning window's resize when
	/// present. Otherwise it calls init with the current buffer kind.
	/// The resizing flag keeps close from deleting the owned palette.
	pub fn resize(
		&mut self,
		owner: &mut dyn BufferOwner,
		width: u32,
		height: u32,
		bits: u32,
	) -> u32 {
		owner.es().buffer_resizing = 1;
		let r = match self.buffer_vtable.owner_window {
			Some(window) => owner.resize(window, self, width as i32, height as i32, 1, bits),
			None => {
				let kind = self.kind;
				self.init(owner, width, height, bits, 0, kind)
			}
		};
		owner.es().buffer_resizing = 0;
		r
	}

	/// read(path, palette, first, count, flags): the PCX file at `path`
	/// (".pcx" added if its name has no dot) mapped and decoded into the
	/// surface, which the decoder makes of the image's size, with the
	/// file's colours `first` to `first + count - 1` loaded into the
	/// palette: with Buffer::own_palette_mode the surface's own (made once,
	/// and no palette may be given), with Buffer::from_list a new one of the
	/// engine's palette list (the own one deleted), otherwise `given`. With
	/// either mode the jgl surface then takes the palette. Returns 3 with a
	/// palette given in own mode, 6 if the file cannot be mapped, or the
	/// decoder's result.
	pub fn load_pcx(
		&mut self,
		owner: &mut dyn BufferOwner,
		path: &[u8],
		given: Option<Civ3PaletteRef>,
		first: u32,
		count: u32,
		flags: u32,
	) -> u32 {
		let mut mapped = MappedFile::new();
		let mut name = FixedString::<0x110>::new();
		let r = 'read: {
			let mut palette = given;
			let es = owner.es();
			if flags & Buffer::OWN_PALETTE_MODE != 0 {
				if given.is_some() {
					break 'read Buffer::BAD_ARGUMENT;
				}
				let own = match self.own_palette {
					Some(own) => own,
					None => {
						let own = es.palettes.insert(Civ3Palette::new());
						self.own_palette = Some(own);
						own
					}
				};
				palette = Some(own);
				Civ3Palette::init(es, own);
			} else if flags & Buffer::FROM_LIST != 0 {
				if let Some(own) = self.own_palette {
					delete_palette(es, own);
					self.own_palette = None;
				}
				es.palette_list.made = None;
				PaletteList::add(es, 0);
				let made = es
					.palette_list
					.made
					.expect("the palette list's add makes a palette");
				palette = Some(made);
				Civ3Palette::init(es, made);
				es.buffer_last_public_palette = Some(made);
			}
			// strcat(name, path) of an empty name, and ".pcx" after it
			// without a dot. The path is a file's, of at most MAX_PATH bytes
			// with its NUL, so it and the extension fit the name.
			let source = civ3_base::text::until_nul(path);
			let length = source.len() as u32;
			name.assign(source);
			if !has_extension(name.data(), length) {
				name.append(civ3_base::literals::source::STR_PCX);
			}
			let Some(view) = mapped.open(&mut es.search_paths, name.view()) else {
				break 'read Buffer::NOT_FOUND;
			};
			// The view is the file whole: GetFileSize's.
			let size = view.len() as u32;
			let decoded = self.load_pcx_bytes(owner, view, size, palette, first, count);
			let es = owner.es();
			if decoded == 0 && flags & (Buffer::OWN_PALETTE_MODE | Buffer::FROM_LIST) != 0 {
				let graphics = self
					.jgl_buffer
					.expect("a decoded surface has its jgl surface");
				let colours = es.palettes[palette.expect("a mode's palette")].jgl_palette;
				JglBuffer::set_current_palette(&mut es.jgl_state, graphics, colours);
			}
			decoded
		};
		mapped.destruct();
		r
	}

	/// The surface's width: its jgl surface's, or 0 without one.
	pub fn pixel_width(&self, es: &EngineState) -> u32 {
		match self.jgl_buffer {
			Some(graphics) => es.jgl_state.surfaces[graphics].width(),
			None => 0,
		}
	}

	/// Its jgl surface's 16-bit pixels, locked (bits16, a tail call): their
	/// byte offset, or none for a surface without a jgl surface.
	pub fn bits16(&mut self, es: &mut EngineState) -> Option<civ3_jgl::surface::PixelAt> {
		let graphics = self.jgl_buffer?;
		es.jgl_state.surfaces[graphics].get_data_16()
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn the_extension_is_looked_for_from_the_end() {
		assert!(has_extension(b"art\\a.pcx\0", 9));
		assert!(!has_extension(b"art\\a\0", 5));
		assert!(!has_extension(b".pcx\0", 4));
		assert!(has_extension(b"a.b\\c\0", 5));
	}
}
