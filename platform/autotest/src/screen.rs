use std::fs::File;
use std::io::{BufWriter, Write};
use std::path::Path;

#[derive(Clone, Default)]
pub(crate) struct Frame {
	width: u32,
	height: u32,
	pixels: Vec<u32>,
}

pub(crate) struct Screen<'a> {
	pub width: u32,
	pub height: u32,
	pub pitch: usize,
	pub pixels: &'a [u32],
}

impl Screen<'_> {
	fn rows(&self) -> impl Iterator<Item = &[u32]> {
		self.pixels
			.chunks(self.pitch.max(1))
			.map(|row| &row[..self.width as usize])
	}

	pub fn snapshot(&self) -> Frame {
		Frame {
			width: self.width,
			height: self.height,
			pixels: self.rows().flatten().copied().collect(),
		}
	}

	pub fn matches(&self, frame: &Frame) -> bool {
		self.width == frame.width
			&& self.height == frame.height
			&& self.rows().flatten().eq(&frame.pixels)
	}

	pub fn hash(&self) -> u64 {
		[self.width, self.height]
			.into_iter()
			.chain(self.rows().flatten().copied())
			.flat_map(u32::to_ne_bytes)
			.fold(0xcbf29ce484222325, |hash, byte| {
				(hash ^ u64::from(byte)).wrapping_mul(0x100000001b3)
			})
	}
}

impl Frame {
	pub fn is_empty(&self) -> bool {
		self.pixels.is_empty()
	}

	pub fn save_png(&self, path: &Path) -> Result<(), png::EncodingError> {
		let mut file = BufWriter::new(File::create(path)?);
		self.write_png(&mut file)?;
		file.flush()?;
		Ok(())
	}

	#[cfg(feature = "mcp")]
	pub fn png(&self) -> Result<Vec<u8>, png::EncodingError> {
		let mut png = Vec::new();
		self.write_png(&mut png)?;
		Ok(png)
	}

	fn write_png(&self, out: impl Write) -> Result<(), png::EncodingError> {
		let mut png = png::Encoder::new(out, self.width, self.height);
		png.set_color(png::ColorType::Rgb);
		png.set_depth(png::BitDepth::Eight);
		let mut png = png.write_header()?;
		let mut image = png.stream_writer()?;
		let mut rgb = Vec::with_capacity(self.width as usize * 3);
		for row in self.pixels.chunks(self.width as usize) {
			rgb.clear();
			rgb.extend(row.iter().flat_map(|pixel| {
				let [_, red, green, blue] = pixel.to_be_bytes();
				[red, green, blue]
			}));
			image.write_all(&rgb)?;
		}
		image.finish()?;
		png.finish()
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn screen_snapshot_hash_and_png_use_only_visible_pixels() {
		let pixels = [
			0xaa12_3456,
			0x00ff_ab13,
			0xdead_beef,
			0x0011_2233,
			0x9955_6677,
			0xdead_beef,
		];
		let screen = Screen {
			width: 2,
			height: 2,
			pitch: 3,
			pixels: &pixels,
		};
		let frame = screen.snapshot();
		assert!(!frame.is_empty());
		assert!(screen.matches(&frame));
		let blank = Screen {
			pixels: &[0; 6],
			..screen
		};
		assert!(!blank.matches(&frame));
		assert_eq!(screen.hash(), 0x79b3_fdce_8356_c659);

		let dir = tempfile::tempdir().unwrap();
		let path = dir.path().join("shot.png");
		frame.save_png(&path).unwrap();
		#[cfg(feature = "mcp")]
		assert_eq!(frame.png().unwrap(), std::fs::read(&path).unwrap());
		let file = std::io::BufReader::new(File::open(path).unwrap());
		let mut decoder = png::Decoder::new(file).read_info().unwrap();
		let mut data = vec![0; decoder.output_buffer_size().unwrap()];
		let image = decoder.next_frame(&mut data).unwrap();
		assert_eq!(
			(image.width, image.height, image.color_type),
			(2, 2, png::ColorType::Rgb)
		);
		assert_eq!(
			&data[..image.buffer_size()],
			&[
				0x12, 0x34, 0x56, 0xff, 0xab, 0x13, 0x11, 0x22, 0x33, 0x55, 0x66, 0x77
			]
		);
	}
}
