//! The size of a PCX image read without a surface, which the popups'
//! pictures are laid out by.

use civ3_base::text::until_nul;

use crate::files::MappedFile;
use crate::pcx::PcxHeader;
use crate::state::EngineState;

civ3_base::string!(str_pcf = b".pcf");
civ3_base::string!(str_pcg = b".pcg");

/// The language's extension for a name without one: German (1) and French
/// (2) art have their own; the others PCX's.
fn extension(es: &EngineState) -> &'static [u8] {
	match es.language {
		1 => str_pcf.get(),
		2 => str_pcg.get(),
		_ => civ3_base::literals::source::str_pcx.get(),
	}
}

/// image_size(path, width_out, height_out): the image's size from its
/// header into `width` and `height`: 0, or 3 for what is not an 8-bit RLE
/// PCX (the version and planes are not looked at), 6 where it does not
/// open. The file's GetFileSize, which the original asks and drops, is left
/// out.
pub fn pcx_image_size(es: &mut EngineState, path: &[u8], width: &mut u32, height: &mut u32) -> u32 {
	let mut file = MappedFile::new();
	let r = 'size: {
		let source = until_nul(path);
		let length = source.len();
		let mut name = source.to_vec();
		name.push(0);
		// A '.' but in the first byte is its extension.
		let dotted = (1..=length).rev().any(|k| name[k] == b'.');
		if !dotted {
			name.truncate(length);
			name.extend_from_slice(extension(es));
		}
		let Some(view) = file.open(
			&mut es.search_paths,
			until_nul(&name),
			MappedFile::sequential,
		) else {
			break 'size 6;
		};
		let magic = crate::source_literals::pcx_magic.get();
		let data = if view.get(..magic.len()) == Some(magic) {
			view.get(magic.len() + 1..).unwrap_or_default()
		} else {
			&view[..]
		};
		let header = PcxHeader::read(data);
		if header.manufacturer != PcxHeader::zsoft || header.encoding != PcxHeader::rle {
			break 'size 3;
		}
		*width = u32::from(header.xmax) - u32::from(header.xmin) + 1;
		*height = u32::from(header.ymax) - u32::from(header.ymin) + 1;
		file.close();
		0
	};
	file.destruct();
	r
}
