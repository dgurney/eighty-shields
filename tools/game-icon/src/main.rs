#![forbid(unsafe_code)]
//! Writes the game's icon as a PNG, for the Linux desktop entry
//! (tools/install-linux.sh): the widest PNG image in the install's
//! goggame-*.ico, which GOG's installer puts beside the game.
//!
//!     civ3-game-icon <install directory> <out.png>

use std::path::Path;
use std::process::ExitCode;

const PNG_MAGIC: &[u8] = b"\x89PNG\r\n\x1a\n";

/// The widest PNG image of an icon file, the first one of equal widths.
fn widest_png(ico: &[u8]) -> Option<&[u8]> {
	let count = u16::from_le_bytes(ico.get(4..6)?.try_into().ok()?);
	let mut widest: Option<(u32, &[u8])> = None;
	for i in 0..usize::from(count) {
		let entry = ico.get(6 + 16 * i..6 + 16 * (i + 1))?;
		// A width of 0 is 256 pixels, which a byte can't hold.
		let width = match entry[0] {
			0 => 256,
			width => u32::from(width),
		};
		let field = |at: usize| u32::from_le_bytes(entry[at..at + 4].try_into().unwrap()) as usize;
		let (size, offset) = (field(8), field(12));
		let Some(image) = offset
			.checked_add(size)
			.and_then(|end| ico.get(offset..end))
		else {
			continue;
		};
		if image.starts_with(PNG_MAGIC) && widest.is_none_or(|(most, _)| width > most) {
			widest = Some((width, image));
		}
	}
	widest.map(|(_, image)| image)
}

/// The PNG image of the install's first goggame-*.ico by name.
fn game_icon(game: &Path) -> Result<Vec<u8>, String> {
	let failed = |path: &Path, error: std::io::Error| format!("{}: {error}", path.display());
	let mut icons = Vec::new();
	for entry in std::fs::read_dir(game).map_err(|error| failed(game, error))? {
		let path = entry.map_err(|error| failed(game, error))?.path();
		if path
			.file_name()
			.and_then(|name| name.to_str())
			.is_some_and(|name| name.starts_with("goggame-") && name.ends_with(".ico"))
		{
			icons.push(path);
		}
	}
	let none = || format!("no goggame-*.ico with a PNG icon in {}", game.display());
	let ico = icons.into_iter().min().ok_or_else(none)?;
	let data = std::fs::read(&ico).map_err(|error| failed(&ico, error))?;
	widest_png(&data).map(<[u8]>::to_vec).ok_or_else(none)
}

fn main() -> ExitCode {
	let args: Vec<_> = std::env::args_os().skip(1).collect();
	let [game, out] = args.as_slice() else {
		eprintln!("usage: civ3-game-icon <install directory> <out.png>");
		return ExitCode::from(2);
	};
	let written = game_icon(Path::new(game)).and_then(|image| {
		std::fs::write(out, image).map_err(|error| format!("{}: {error}", Path::new(out).display()))
	});
	match written {
		Ok(()) => ExitCode::SUCCESS,
		Err(error) => {
			eprintln!("civ3-game-icon: {error}");
			ExitCode::FAILURE
		}
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	/// An icon file of `(width, image)` entries.
	fn ico(images: &[(u8, &[u8])]) -> Vec<u8> {
		let mut file = vec![0, 0, 1, 0];
		file.extend((images.len() as u16).to_le_bytes());
		let mut offset = 6 + 16 * images.len();
		for &(width, image) in images {
			file.extend([width, width, 0, 0, 1, 0, 32, 0]);
			file.extend((image.len() as u32).to_le_bytes());
			file.extend((offset as u32).to_le_bytes());
			offset += image.len();
		}
		for &(_, image) in images {
			file.extend(image);
		}
		file
	}

	fn png(tag: u8) -> Vec<u8> {
		[PNG_MAGIC, &[tag]].concat()
	}

	#[test]
	fn takes_the_widest_png_with_0_as_256() {
		let (small, large) = (png(1), png(2));
		let bitmap = [40, 0, 0, 0];
		let file = ico(&[(32, &small), (0, &bitmap), (0, &large), (48, &bitmap)]);
		assert_eq!(widest_png(&file), Some(&large[..]));
	}

	#[test]
	fn takes_the_first_of_equal_widths() {
		let (first, second) = (png(1), png(2));
		let file = ico(&[(64, &first), (64, &second)]);
		assert_eq!(widest_png(&file), Some(&first[..]));
	}

	#[test]
	fn skips_an_image_past_the_end() {
		let image = png(1);
		let mut file = ico(&[(16, &image), (0, &image)]);
		// The second entry's offset, past the file's end.
		file[6 + 16 + 12..6 + 16 + 16].copy_from_slice(&u32::MAX.to_le_bytes());
		assert_eq!(widest_png(&file), Some(&image[..]));
	}

	#[test]
	fn finds_nothing_without_a_png_or_a_directory() {
		let bitmap = [40, 0, 0, 0];
		assert_eq!(widest_png(&ico(&[(0, &bitmap)])), None);
		assert_eq!(widest_png(&[0, 0, 1, 0, 1, 0]), None);
		assert_eq!(widest_png(&[]), None);
	}
}
