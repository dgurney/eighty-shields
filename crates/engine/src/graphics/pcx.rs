//! The engine's PCX decoders: the front end that skips the files' optional
//! prefix and picks a decoder, the decoders of 8-bit PCX files into the
//! engine's 8-bit or 16-bit surfaces, and the dotted lines that the engine
//! draws on those surfaces. A PCX file is given as its bytes.

use civ3_jgl::palette::JglPaletteRef;
use civ3_jgl::state::JglState;

use crate::drawing::BitmapInfo;
use crate::engine_statics::screen_depth;
use crate::flc::{Civ3Palette, Civ3PaletteRef};
use crate::graphics::drawing_helpers::fill16;
use crate::graphics::flc::fill_bytes;
use crate::pcx::{Buffer, BufferOwner, Clip, PcxHeader, with_surface_pixels};
use crate::state::EngineState;

const PCX_MAGIC16: &[u8] = b"monkey sweats on a tuesday";
const PCX_MAGIC8: &[u8] = b"monkey sweats on a tuesday";

/// The header's checks, which both decoders make alike: a file of 8-bit
/// RLE PCX, and of version 4 or later (which has the palette) if a palette
/// is asked for.
fn readable(header: &PcxHeader, palette: bool) -> bool {
	header.manufacturer == PcxHeader::ZSOFT
		&& header.encoding == PcxHeader::RLE
		&& (header.version >= PcxHeader::PALETTE_VERSION || !palette)
}

/// 256 colours: planes << bits, so that bits is not 0 in the line's
/// division.
fn of_256_colours(header: &PcxHeader) -> bool {
	u32::from(header.planes) * (1u32 << (u32::from(header.bits_per_pixel) & 31)) == 0x100
}

/// The image's size, and the bytes of its line: the planes times the bytes
/// a plane's line has, times the pixels a byte holds.
fn width_of(header: &PcxHeader) -> u32 {
	u32::from(header.xmax) - u32::from(header.xmin) + 1
}

fn height_of(header: &PcxHeader) -> u32 {
	u32::from(header.ymax) - u32::from(header.ymin) + 1
}

fn line_of(header: &PcxHeader) -> u32 {
	u32::from(header.planes)
		* u32::from(header.bytes_per_line)
		* (8 / u32::from(header.bits_per_pixel))
}

/// Where the file's data starts: past the prefix and its NUL if it starts
/// with it, as strncmp of the prefix's length finds, else at once.
fn past_prefix(magic: &[u8], data: &[u8]) -> usize {
	if data.get(..magic.len()) == Some(magic) {
		magic.len() + 1
	} else {
		0
	}
}

/// The decoders' loop over the run-length coded pixels of `src` (the file
/// from the end of its header): each run of a byte plus `first` given to
/// `put` (the pixels, where, the byte and its count) at the next pixel of
/// `pixels`, from `dst`, `bytes` a pixel, and at the line's end the rest of
/// the surface's line skipped, through `pitch` (in pixels). A run's pixels
/// past the line's end, in the padding or the next line (which writes over
/// them), are not counted: they are added back to the pixels left. A
/// corrupt file's runs stop at its end, where the original reads on past
/// it. Returns where the next pixel goes.
#[expect(clippy::too_many_arguments)]
pub fn decode_runs(
	src: &[u8],
	pixels: &mut [u8],
	mut dst: u32,
	line: u32,
	mut left: u32,
	first: u32,
	bytes: u32,
	pitch: u32,
	mut put: impl FnMut(&mut [u8], u32, u32, u32),
) -> u32 {
	let mut p = 0;
	let mut x = 0u32;
	while left != 0 {
		let Some(&run) = src.get(p) else {
			break;
		};
		let mut b = u32::from(run);
		let mut count = 1;
		p += 1;
		if run & PcxHeader::RUN == PcxHeader::RUN {
			count = b & u32::from(PcxHeader::RUN_COUNT);
			let Some(&value) = src.get(p) else {
				break;
			};
			b = u32::from(value);
			p += 1;
		}
		put(pixels, dst, (b + first) & 0xff, count);
		dst += bytes * count;
		x += count;
		left -= count;
		if (x as i32) < line as i32 {
			continue;
		}
		dst += bytes * (pitch - x);
		left += x - line;
		x = 0;
	}
	dst
}

/// An 8-bit decode's run: `n` bytes of `b`, those past the pixels dropped,
/// where a corrupt file's runs write the original's past them.
fn put8(pixels: &mut [u8], at: u32, b: u32, n: u32) {
	// Most runs in the interface art are single, literal pixels.
	if n == 1 {
		if let Some(pixel) = pixels.get_mut(at as usize) {
			*pixel = b as u8;
		}
	} else {
		fill_bytes(pixels, at, n, b as u8);
	}
}

impl Buffer {
	/// decode(data, size, palette, first, count): the PCX file in `data`
	/// decoded into the surface, which it makes of the image's size: into 16
	/// bits when the surface is part of a window and the screen is not 8
	/// bits deep, else into 8 bits. Returns 0x17 for a file not of 8 bits a
	/// pixel, or the decoder's result.
	pub fn load_pcx_bytes(
		&mut self,
		owner: &mut dyn BufferOwner,
		data: &[u8],
		size: u32,
		palette: Option<Civ3PaletteRef>,
		first: u32,
		count: u32,
	) -> u32 {
		let past = past_prefix(crate::source_literals::PCX_MAGIC, data);
		let size = size - past as u32;
		let data = data.get(past..).unwrap_or_default();
		// A file too short for its bits per pixel has none.
		if data.get(3).copied().unwrap_or(0) != 8 {
			return 0x17;
		}
		let sixteen = self.buffer_vtable.owner_window.is_some() && screen_depth(owner.es()) != 8;
		if sixteen {
			self.load_pcx_8_16(owner, data, palette, first)
		} else {
			self.load_pcx_8_8(owner, data, size, palette, first, count)
		}
	}

	/// decode16(data, size, palette, first, count): the run-length coded
	/// pixels converted through the lookup table of a palette that the
	/// decoder constructs for itself, which has no jgl palette and so no
	/// table: the original reads it through null at the first pixel. The
	/// game never reaches it: `load_pcx_bytes` takes it only for a window's
	/// surface on a screen of other than 8 bits, and the screen's depth is
	/// always 8, as nothing writes the screen's bits (`screen_depth`), so the
	/// table's read stays a panic. `first` is added to each pixel before the
	/// lookup. The
	/// surface is made of the image's size with 16 bits; a line's bytes are
	/// written, the rest of the surface's line skipped. Returns 3 for a file
	/// that is not 8-bit PCX (or one before version 4 with a palette asked
	/// for), the surface's error, 7 if its pixels cannot be had, or 0. The
	/// palette given, if any, is assigned the local one, which does nothing.
	pub fn load_pcx_8_16(
		&mut self,
		owner: &mut dyn BufferOwner,
		data: &[u8],
		to: Option<Civ3PaletteRef>,
		first: u32,
	) -> u32 {
		let mut palette = Civ3Palette::new();
		let es = owner.es();
		// The original asks the surface's format (slot 0xe4) whether it is
		// RGB565 to pick the palette's table; it never is, so the table is
		// RGB555's.
		if let Some(graphics) = self.jgl_buffer {
			es.jgl_state.surfaces[graphics].format();
		}
		let table: Option<[u16; 256]> = palette
			.jgl_palette
			.map(|colours: JglPaletteRef| *es.jgl_state.palettes[colours].rgb555_table());
		let data = data
			.get(past_prefix(PCX_MAGIC16, data)..)
			.unwrap_or_default();
		let h = PcxHeader::read(data);
		if !readable(&h, to.is_some()) {
			return 3;
		}
		let height = height_of(&h);
		let error = self.resize(owner, width_of(&h), height, 16);
		if error != 0 {
			return error;
		}
		let es = owner.es();
		if !of_256_colours(&h) {
			return 3;
		}
		let line = line_of(&h);
		let Some(graphics) = self.jgl_buffer else {
			return 7;
		};
		let Some(dst) = es.jgl_state.surfaces[graphics].get_data_16() else {
			return 7;
		};
		let pitch = es.jgl_state.surfaces[graphics].pitch();
		let src = data.get(PcxHeader::SIZE as usize..).unwrap_or_default();
		with_surface_pixels(&mut es.jgl_state, graphics, |pixels| {
			decode_runs(
				src,
				pixels,
				dst.0,
				line,
				line * height,
				first,
				2,
				pitch,
				|pixels, at, b, n| {
					let table =
						table.expect("a 16-bit decode, which the screen's depth of 8 rules out");
					fill16(&mut pixels[at as usize..], table[b as usize], n);
				},
			)
		});
		es.jgl_state.surfaces[graphics].release_data(1);
		if let Some(to) = to {
			es.palettes[to].assign();
		}
		let graphics_object = es.jgl;
		crate::graphics::drawing::release(&mut es.jgl_state, graphics_object, &mut palette);
		0
	}

	/// decode8(data, size, palette, first, count): as decode16, into a
	/// surface of 8 bits, each pixel plus `first`. With a palette, the
	/// file's 256 colours (its last 0x300 bytes) are loaded as entries
	/// `first` to `first + count` into RGBQUADs after a BITMAPINFOHEADER,
	/// which are loaded into the palette, which the surface then takes: 3
	/// where the file is too short for them or they do not fit 256 entries.
	pub fn load_pcx_8_8(
		&mut self,
		owner: &mut dyn BufferOwner,
		data: &[u8],
		size: u32,
		palette: Option<Civ3PaletteRef>,
		first: u32,
		count: u32,
	) -> u32 {
		let past = past_prefix(PCX_MAGIC8, data);
		let size = size - past as u32;
		let data = data.get(past..).unwrap_or_default();
		let h = PcxHeader::read(data);
		if !readable(&h, palette.is_some()) {
			return 3;
		}
		let height = height_of(&h);
		let error = self.resize(owner, width_of(&h), height, 8);
		if error != 0 {
			return error;
		}
		let es = owner.es();
		if !of_256_colours(&h) {
			return 3;
		}
		let line = line_of(&h);
		let Some(graphics) = self.jgl_buffer else {
			return 7;
		};
		let Some(dst) = es.jgl_state.surfaces[graphics].get_data_8() else {
			return 7;
		};
		let pitch = es.jgl_state.surfaces[graphics].pitch();
		let src = data.get(PcxHeader::SIZE as usize..).unwrap_or_default();
		with_surface_pixels(&mut es.jgl_state, graphics, |pixels| {
			decode_runs(
				src,
				pixels,
				dst.0,
				line,
				line * height,
				first,
				1,
				pitch,
				put8,
			)
		});
		es.jgl_state.surfaces[graphics].release_data(1);
		let Some(palette) = palette else {
			return 0;
		};
		// The PCX trailer supplies the palette entries in RGB order. The
		// first pixel index selects their destination in the 256-entry
		// colour table.
		if size < PcxHeader::PALETTE_BYTES || first > 256 || count > 256 - first {
			return 3;
		}
		let mut info = BitmapInfo::default();
		let rgb = &data[(size - PcxHeader::PALETTE_BYTES) as usize..];
		for i in 0..count as usize {
			let quad = &mut info.colors[first as usize + i];
			quad.red = rgb[3 * i];
			quad.green = rgb[3 * i + 1];
			quad.blue = rgb[3 * i + 2];
		}
		Civ3Palette::set_from_dib(es, palette, &info, first, count);
		self.sync_to_palette(es, Some(palette));
		0
	}

	/// The lines below draw every other pixel from the lower end, rounded
	/// down and clipped to the jgl surface's clip; the dispatchers at
	/// 0x00600160 and 0x006001c0 return from them without testing EAX, and
	/// the frame drawer at 0x00600aa0 uses them for their pixels: hline8
	/// (0x0062f410), vline8 (0x0062f550), hline16 (0x0062f6c0) and vline16
	/// (0x0062f890). A line whose clipped ends are the same pixel sets that
	/// pixel (`dotted`).
	pub fn dotted_hline_16(
		&mut self,
		es: &mut EngineState,
		left: u32,
		right: u32,
		y: u32,
		colour: u32,
	) {
		dotted_line(self, es, y, (left, right), colour, Axis::Horizontal, true);
	}

	pub fn dotted_vline_16(
		&mut self,
		es: &mut EngineState,
		x: u32,
		top: u32,
		bottom: u32,
		colour: u32,
	) {
		dotted_line(self, es, x, (top, bottom), colour, Axis::Vertical, true);
	}

	pub fn dotted_hline_8(
		&mut self,
		es: &mut EngineState,
		left: u32,
		right: u32,
		y: u32,
		colour: u32,
	) {
		dotted_line(self, es, y, (left, right), colour, Axis::Horizontal, false);
	}

	pub fn dotted_vline_8(
		&mut self,
		es: &mut EngineState,
		x: u32,
		top: u32,
		bottom: u32,
		colour: u32,
	) {
		dotted_line(self, es, x, (top, bottom), colour, Axis::Vertical, false);
	}
}

/// The sides of the clip that a line is clipped by: across it, `lo` and
/// `hi`; along it, `from` and `to`.
#[derive(Clone, Copy, PartialEq, Eq)]
enum Axis {
	Horizontal,
	Vertical,
}

impl Axis {
	fn lo(self, clip: &Clip) -> i32 {
		match self {
			Axis::Horizontal => clip.top,
			Axis::Vertical => clip.left,
		}
	}
	fn hi(self, clip: &Clip) -> i32 {
		match self {
			Axis::Horizontal => clip.bottom,
			Axis::Vertical => clip.right,
		}
	}
	fn from(self, clip: &Clip) -> i32 {
		match self {
			Axis::Horizontal => clip.left,
			Axis::Vertical => clip.top,
		}
	}
	fn to(self, clip: &Clip) -> i32 {
		match self {
			Axis::Horizontal => clip.right,
			Axis::Vertical => clip.bottom,
		}
	}
}

/// The dotted lines' loop: every other pixel of the `length` from `offset` set,
/// `step` bytes apart, length / 2 of them, the first always (the original's
/// `loop` stores before it counts). For length of 1 the original's count of 0
/// wraps around and it writes on past the line and the surface until it
/// faults; this sets the one pixel, which lies inside the clip, and stops
/// there.
pub fn dotted(pixels: &mut [u8], mut offset: u32, length: u32, step: u32, value: u32, words: bool) {
	let mut remaining = (length >> 1).max(1);
	loop {
		if words {
			civ3_base::raw::store(pixels, offset as usize, value as u16);
		} else {
			pixels[offset as usize] = value as u8;
		}
		offset += step;
		remaining -= 1;
		if remaining == 0 {
			break;
		}
	}
}

/// The line between `a` and `b` at `across` along `axis` of the clip, in 16
/// bits (`words`) or 8. A 16-bit line takes a palette index, which the
/// default palette converts through the lookup table of the surface's
/// format, or a pixel with bit 31 set; an 8-bit line the palette index in
/// the colour's low byte.
fn dotted_line(
	surface: &mut Buffer,
	es: &mut EngineState,
	across: u32,
	(mut a, mut b): (u32, u32),
	mut colour: u32,
	axis: Axis,
	words: bool,
) {
	let Some(graphics) = surface.jgl_buffer else {
		return;
	};
	let clip = |jgl: &JglState| *jgl.surfaces[graphics].clip_rect();
	if (across as i32) < axis.lo(&clip(&es.jgl_state)) {
		return;
	}
	if across as i32 >= axis.hi(&clip(&es.jgl_state)) {
		return;
	}
	if a == b {
		return;
	}
	if words {
		if (colour as i32) >= 0
			&& let Some(palette) = es.default_palette
		{
			// The surface's format (slot 0xe4) is RGB555, never RGB565 or
			// another, whose tables the original also picks from.
			es.jgl_state.surfaces[graphics].format();
			let colours = es.palettes[palette].jgl_palette.expect(
				"the original reads the default palette's table through null without its jgl palette",
			);
			let table = es.jgl_state.palettes[colours].rgb555_table();
			colour = u32::from(table[(colour & 0xff) as usize]);
		}
		colour &= 0xffff;
	}
	if a as i32 > b as i32 {
		std::mem::swap(&mut a, &mut b);
	}
	if a as i32 >= axis.to(&clip(&es.jgl_state)) {
		return;
	}
	if (b as i32) < axis.from(&clip(&es.jgl_state)) {
		return;
	}
	if (a as i32) < axis.from(&clip(&es.jgl_state)) {
		a = axis.from(&clip(&es.jgl_state)) as u32;
	}
	if b as i32 >= axis.to(&clip(&es.jgl_state)) {
		b = axis.to(&clip(&es.jgl_state)) as u32 - 1;
	}
	let down = axis == Axis::Vertical;
	let (x, y) = if down { (across, a) } else { (a, across) };
	let s = &mut es.jgl_state.surfaces[graphics];
	let p = if words {
		s.get_data_16_at(x as i32, y as i32)
	} else {
		s.get_data_8_at(x as i32, y as i32)
	};
	let Some(p) = p else {
		return;
	};
	let mut step = if words { 4 } else { 2 };
	if down {
		step = s.pitch() << if words { 2 } else { 1 };
	}
	with_surface_pixels(&mut es.jgl_state, graphics, |pixels| {
		dotted(pixels, p.0, b - a + 1, step, colour, words)
	});
	es.jgl_state.surfaces[graphics].release_data(1);
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn runs_skip_the_surfaces_padding() {
		// Two lines of 3 pixels (a line of 4 bytes in the file), pitch 4: a
		// run of 2 of 5, a single 6 and its line's padding byte 0, then a
		// run of 4 of 7 that covers the second line and its padding.
		let src = [0xc2, 5, 6, 0, 0xc4, 7];
		let mut pixels = [0xaau8; 8];
		let end = decode_runs(&src, &mut pixels, 0, 4, 8, 1, 1, 4, put8);
		assert_eq!(pixels, [6, 6, 7, 1, 8, 8, 8, 8]);
		assert_eq!(end, 8);
	}

	#[test]
	fn dots_and_the_line_of_one() {
		let mut pixels = [0u8; 8];
		dotted(&mut pixels, 1, 5, 2, 9, false);
		assert_eq!(pixels, [0, 9, 0, 9, 0, 0, 0, 0]);
		let mut pixels = [0u8; 8];
		dotted(&mut pixels, 0, 4, 4, 0x1234, true);
		assert_eq!(pixels, [0x34, 0x12, 0, 0, 0x34, 0x12, 0, 0]);
		let mut pixels = [0u8; 8];
		dotted(&mut pixels, 3, 1, 2, 9, false);
		assert_eq!(pixels, [0, 0, 0, 9, 0, 0, 0, 0]);
	}

	#[test]
	fn corrupt_runs_stop_at_the_ends() {
		// A run of 63 from the fifth of 8 pixels: those past the pixels go.
		let mut pixels = [0u8; 8];
		decode_runs(&[0xff, 5], &mut pixels, 4, 8, 8, 0, 1, 8, put8);
		assert_eq!(pixels, [0, 0, 0, 0, 5, 5, 5, 5]);
		// The file ends inside a run, before its value.
		let mut pixels = [0u8; 8];
		decode_runs(&[0xc2, 7, 9, 0xc3], &mut pixels, 0, 8, 8, 0, 1, 8, put8);
		assert_eq!(pixels, [7, 7, 9, 0, 0, 0, 0, 0]);
		assert_eq!(PcxHeader::read(&[0x0a, 5]).manufacturer, 0x0a);
	}

	#[test]
	fn prefixes() {
		let magic = crate::source_literals::PCX_MAGIC;
		let mut file = magic.to_vec();
		file.push(0);
		file.push(0x0a);
		assert_eq!(past_prefix(magic, &file), magic.len() + 1);
		assert_eq!(past_prefix(magic, &[0x0a, 5, 1, 8]), 0);
	}
}
