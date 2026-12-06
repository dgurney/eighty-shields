// Bink 1 video: each frame's packet holds a luma and two chroma planes of
// 8×8 blocks, some of which refer to the previous frame.
mod bundles;
mod dct;

use std::mem;

use bundles::{Bundle, KINDS, Kind, Trees};

use super::bits::BitReader;
use super::tables::{INTER_QUANT, INTRA_QUANT, RUN_PATTERNS};
use super::{Error, Result};

const ALPHA_FLAG: u32 = 0x0010_0000;
const GRAYSCALE_FLAG: u32 = 0x0002_0000;

// One plane's picture and the one before it, at the plane's 8-aligned size.
struct Buffers {
	current: Vec<u8>,
	previous: Vec<u8>,
	width: usize,
	height: usize,
	visible: (usize, usize),
}

impl Buffers {
	fn new(visible: (usize, usize), fill: u8) -> Result<Self> {
		let width = visible.0.next_multiple_of(8);
		let height = visible.1.next_multiple_of(8);
		let size = width * height;
		let buffer = || -> Result<Vec<u8>> {
			let mut buffer = Vec::new();
			buffer
				.try_reserve_exact(size)
				.map_err(|_| Error::new("not enough memory for the video"))?;
			buffer.resize(size, fill);
			Ok(buffer)
		};
		Ok(Self {
			current: buffer()?,
			previous: buffer()?,
			width,
			height,
			visible,
		})
	}

	fn swap(&mut self) {
		mem::swap(&mut self.current, &mut self.previous);
	}

	fn plane(&self) -> Plane<'_> {
		Plane {
			data: &self.current,
			stride: self.width,
			width: self.visible.0,
			height: self.visible.1,
		}
	}
}

// The visible part of a decoded plane.
pub struct Plane<'a> {
	data: &'a [u8],
	stride: usize,
	pub width: usize,
	pub height: usize,
}

impl Plane<'_> {
	pub fn row(&self, y: usize) -> &[u8] {
		&self.data[y * self.stride..][..self.width]
	}
}

pub struct VideoDecoder {
	luma: Buffers,
	u: Buffers,
	v: Buffers,
	old_colours: bool,
	swapped_chroma: bool,
	has_alpha: bool,
	grayscale: bool,
}

impl VideoDecoder {
	// A decoder for pictures of `width` × `height` (both at most 32767, as
	// the container checks) of the given revision letter and header flags.
	pub fn new(width: u32, height: u32, revision: u8, flags: u32) -> Result<Self> {
		let grayscale = flags & GRAYSCALE_FLAG != 0;
		let (width, height) = (width as usize, height as usize);
		let chroma = (width.div_ceil(2), height.div_ceil(2));
		let chroma_fill = if grayscale { 128 } else { 0 };
		Ok(Self {
			luma: Buffers::new((width, height), 0)?,
			u: Buffers::new(chroma, chroma_fill)?,
			v: Buffers::new(chroma, chroma_fill)?,
			old_colours: matches!(revision, b'f' | b'g' | b'h'),
			swapped_chroma: matches!(revision, b'f' | b'g'),
			has_alpha: flags & ALPHA_FLAG != 0,
			grayscale,
		})
	}

	// Decodes one frame's video packet. On an error the planes keep the
	// last good picture, which the next frame then refers to.
	pub fn decode(&mut self, packet: &[u8]) -> Result<()> {
		self.swap();
		let result = self.decode_planes(packet);
		if result.is_err() {
			self.swap();
		}
		result
	}

	fn swap(&mut self) {
		self.luma.swap();
		self.u.swap();
		self.v.swap();
	}

	pub fn y(&self) -> Plane<'_> {
		self.luma.plane()
	}

	pub fn u(&self) -> Plane<'_> {
		self.u.plane()
	}

	pub fn v(&self) -> Plane<'_> {
		self.v.plane()
	}

	fn decode_planes(&mut self, packet: &[u8]) -> Result<()> {
		let mut start = 0;
		if self.has_alpha {
			start = sized_end(packet, start)?;
		}
		let old_colours = self.old_colours;
		let next = if old_colours {
			start + decode_plane(&packet[start..], &mut self.luma, old_colours)?
		} else {
			let end = sized_end(packet, start)?;
			decode_plane(&packet[start + 4..], &mut self.luma, old_colours)?;
			end
		};
		if self.grayscale {
			return Ok(());
		}
		let (first, second) = if self.swapped_chroma {
			(&mut self.u, &mut self.v)
		} else {
			(&mut self.v, &mut self.u)
		};
		let rest = packet.get(next..).unwrap_or_default();
		let used = decode_plane(rest, first, old_colours)?;
		decode_plane(rest.get(used..).unwrap_or_default(), second, old_colours)?;
		Ok(())
	}
}

// The end of a plane that starts with a 32-bit size word counting itself.
fn sized_end(packet: &[u8], start: usize) -> Result<usize> {
	let word = packet
		.get(start..start + 4)
		.ok_or_else(|| Error::new("plane size missing"))?;
	let size = u32::from_le_bytes(word.try_into().unwrap()) as usize;
	if size < 4 || size > packet.len() - start {
		return Err(Error::new("plane size out of range"));
	}
	Ok(start + size)
}

// Decodes one plane from the start of `data`; the bytes it used, up to the
// next 32-bit boundary.
fn decode_plane(data: &[u8], buffers: &mut Buffers, old_colours: bool) -> Result<usize> {
	let mut bits = BitReader::new(data);
	let mut plane = PlaneDecoder {
		trees: Trees::read(&mut bits)?,
		bits,
		bundles: KINDS.map(|kind| Bundle::new(kind, buffers.width)),
		current: &mut buffers.current,
		previous: &buffers.previous,
		width: buffers.width,
		height: buffers.height,
	};
	for y in (0..plane.height).step_by(8) {
		for (kind, bundle) in KINDS.into_iter().zip(&mut plane.bundles) {
			plane
				.trees
				.refill(kind, bundle, &mut plane.bits, old_colours)?;
		}
		let mut x = 0;
		while x < plane.width {
			x += plane.block(x, y)?;
		}
	}
	plane.bits.align32();
	Ok(plane.bits.position() / 8)
}

struct PlaneDecoder<'a> {
	bits: BitReader<'a>,
	trees: Trees,
	bundles: [Bundle; 9],
	current: &'a mut [u8],
	previous: &'a [u8],
	width: usize,
	height: usize,
}

type Block = [u8; 64];

impl PlaneDecoder<'_> {
	fn take(&mut self, kind: Kind) -> Result<i16> {
		self.bundles[kind as usize].take()
	}

	fn colour(&mut self) -> Result<u8> {
		Ok(self.take(Kind::Colours)? as u8)
	}

	// Decodes the block at (x, y): how far it advances along the row.
	fn block(&mut self, x: usize, y: usize) -> Result<usize> {
		let kind = self.take(Kind::BlockTypes)?;
		let block = match kind {
			0 => self.previous_block(x, y),
			1 => {
				// Odd rows hold the lower halves of the row above's blocks.
				if y & 8 == 0 {
					self.scaled(x, y)?;
				}
				return Ok(16);
			}
			2 => self.motion(x, y)?,
			4 => {
				let source = self.motion(x, y)?;
				let events = self.bits.bits(7)?;
				let residue = dct::read_residue(&mut self.bits, events)?;
				std::array::from_fn(|i| (i32::from(source[i]) + residue[i]) as u8)
			}
			7 => {
				let source = self.motion(x, y)?;
				let dc = self.take(Kind::InterDc)?;
				let coefficients = dct::read_coefficients(&mut self.bits, dc)?;
				let quant = &INTER_QUANT[self.bits.bits(4)? as usize];
				let out = dct::idct(&coefficients, quant);
				std::array::from_fn(|i| (i32::from(source[i]) + out[i]) as u8)
			}
			3 | 5 | 6 | 8 | 9 => self.picture(kind)?,
			_ => return Err(Error::new("bad block type")),
		};
		for (row, pixels) in block.as_chunks::<8>().0.iter().enumerate() {
			let at = (y + row) * self.width + x;
			self.current[at..at + 8].copy_from_slice(pixels);
		}
		Ok(8)
	}

	// The block types that draw without the previous frame.
	fn picture(&mut self, kind: i16) -> Result<Block> {
		Ok(match kind {
			3 => self.run_fill()?,
			5 => {
				let dc = self.take(Kind::IntraDc)?;
				let coefficients = dct::read_coefficients(&mut self.bits, dc)?;
				let quant = &INTRA_QUANT[self.bits.bits(4)? as usize];
				dct::idct(&coefficients, quant).map(|v| v as u8)
			}
			6 => [self.colour()?; 64],
			8 => {
				let colours = [self.colour()?, self.colour()?];
				let mut block = [0; 64];
				for row in block.as_chunks_mut::<8>().0 {
					let pattern = self.take(Kind::Patterns)?;
					for (column, pixel) in row.iter_mut().enumerate() {
						*pixel = colours[((pattern >> column) & 1) as usize];
					}
				}
				block
			}
			9 => {
				let mut block = [0; 64];
				for pixel in &mut block {
					*pixel = self.colour()?;
				}
				block
			}
			_ => return Err(Error::new("bad scaled block type")),
		})
	}

	fn scaled(&mut self, x: usize, y: usize) -> Result<()> {
		if x + 16 > self.width || y + 16 > self.height {
			return Err(Error::new("scaled block outside the plane"));
		}
		let kind = self.take(Kind::SubBlockTypes)?;
		let block = self.picture(kind)?;
		for (row, pixels) in block.as_chunks::<8>().0.iter().enumerate() {
			for half in 0..2 {
				let at = (y + 2 * row + half) * self.width + x;
				let out = &mut self.current[at..at + 16];
				for (pair, &pixel) in out.as_chunks_mut::<2>().0.iter_mut().zip(pixels) {
					pair.fill(pixel);
				}
			}
		}
		Ok(())
	}

	fn previous_block(&self, x: usize, y: usize) -> Block {
		let mut block = [0; 64];
		for (row, out) in block.as_chunks_mut::<8>().0.iter_mut().enumerate() {
			let at = (y + row) * self.width + x;
			out.copy_from_slice(&self.previous[at..at + 8]);
		}
		block
	}

	fn motion(&mut self, x: usize, y: usize) -> Result<Block> {
		let dx = self.take(Kind::XMotion)?;
		let dy = self.take(Kind::YMotion)?;
		let source_x = x.checked_add_signed(isize::from(dx));
		let source_y = y.checked_add_signed(isize::from(dy));
		match (source_x, source_y) {
			(Some(sx), Some(sy)) if sx + 8 <= self.width && sy + 8 <= self.height => {
				Ok(self.previous_block(sx, sy))
			}
			_ => Err(Error::new("motion vector outside the plane")),
		}
	}

	fn run_fill(&mut self) -> Result<Block> {
		let order = &RUN_PATTERNS[self.bits.bits(4)? as usize];
		let mut block = [0; 64];
		let mut i = 0;
		loop {
			let same = self.bits.bit()?;
			let run = self.take(Kind::Runs)? as usize + 1;
			if i + run > 64 {
				return Err(Error::new("run past the end of the block"));
			}
			if same {
				let colour = self.colour()?;
				for &position in &order[i..i + run] {
					block[usize::from(position)] = colour;
				}
			} else {
				for &position in &order[i..i + run] {
					block[usize::from(position)] = self.colour()?;
				}
			}
			i += run;
			if i >= 63 {
				break;
			}
		}
		if i == 63 {
			block[usize::from(order[63])] = self.colour()?;
		}
		Ok(block)
	}
}

#[cfg(test)]
pub(crate) mod tests;
