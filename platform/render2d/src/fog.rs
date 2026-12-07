use std::io::{self, Read};
use std::sync::OnceLock;

use civ3_core::log::fatal;
use civ3_io::vfs;

const PATH: &str = "C:\\Civ3\\Art\\Terrain\\FogOfWar.pcx";
const WIDTH: u16 = 1152;
const HEIGHT: u16 = 576;

fn decode(input: impl Read, dimensions: (u16, u16)) -> io::Result<Vec<u8>> {
	let mut reader = pcx::Reader::new(input)?;
	if reader.dimensions() != dimensions || !reader.is_paletted() {
		return Err(io::Error::new(
			io::ErrorKind::InvalidData,
			"unexpected dimensions or pixel format",
		));
	}
	let (width, height) = (usize::from(dimensions.0), usize::from(dimensions.1));
	let mut indices = vec![0; width * height];
	for row in indices.chunks_exact_mut(width) {
		reader.next_row_paletted(row)?;
	}
	// A paletted PCX must still contain its palette after the index rows.
	reader.read_palette(&mut [0; 768])?;
	Ok(indices)
}

pub fn fog_indices() -> &'static [u8] {
	static INDICES: OnceLock<Vec<u8>> = OnceLock::new();
	INDICES.get_or_init(|| {
		// The install's own path, not the guest one, so the message names a
		// file the player can find.
		let path = vfs::to_install(PATH.as_bytes())
			.unwrap_or_else(|| fatal(format_args!("no install path for {PATH}")));
		let input = std::fs::File::open(&path).unwrap_or_else(|error| {
			fatal(format_args!(
				"cannot open base terrain art {}: {error}",
				path.display()
			))
		});
		decode(io::BufReader::new(input), (WIDTH, HEIGHT)).unwrap_or_else(|error| {
			fatal(format_args!(
				"cannot decode base terrain art {}: {error}",
				path.display()
			))
		})
	})
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn decodes_top_down_indices_and_skips_row_padding() {
		let mut pcx = Vec::new();
		let mut writer = pcx::WriterPaletted::new(&mut pcx, (3, 2), (72, 72)).unwrap();
		writer.write_row(&[192, 192, 0]).unwrap();
		writer.write_row(&[19, 255, 67]).unwrap();
		writer.write_palette(&[0; 768]).unwrap();

		assert_eq!(
			decode(&pcx[..], (3, 2)).unwrap(),
			[192, 192, 0, 19, 255, 67]
		);
		assert!(decode(&pcx[..], (2, 3)).is_err());
		assert!(decode(&pcx[..129], (3, 2)).is_err());
		assert!(decode(&pcx[..pcx.len() - 769], (3, 2)).is_err());
	}

	#[test]
	fn rejects_rgb() {
		let mut pcx = Vec::new();
		let mut writer = pcx::WriterRgb::new(&mut pcx, (1, 1), (72, 72)).unwrap();
		writer.write_row(&[25, 50, 75]).unwrap();
		writer.finish().unwrap();
		assert!(decode(&pcx[..], (1, 1)).is_err());
	}
}
