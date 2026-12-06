//! A saved game's file header. The loader maps the decompressed file and
//! reads the header there, field by field into the game's state; the writer
//! writes it at the start of the mapped file. And the functions that write
//! and read a saved game, compress and decompress a file (`save::save`), and
//! write and remove the autosaves ("Autosaves").

pub mod campaign_entries;
pub mod hall_of_fame;
pub mod history_record;
pub mod replay;
pub mod save;
pub mod save_body;
pub mod scenario_life;
pub mod scenario_load;
pub mod scenario_records;

#[cfg(test)]
mod codec_tests;
#[cfg(test)]
mod fuzz_tests;
#[cfg(test)]
mod load_tests;

use civ3_base::crt::CrtFile;
use civ3_base::{Fields, FixedString};

/// The header as the game writes it, from format 0x11.7 on: earlier formats
/// lack the minor version (before major 0x11) and the GUID (before minor 7),
/// and the fields after them move up. The records follow.
#[derive(Fields, Clone, Copy, Default, PartialEq)]
#[layout(pack = 1)]
pub struct SaveHeader {
	/// 0x00, "CIV3" and its NUL
	pub magic: FixedString<5>,
	/// 0x05, 0x1a (^Z)
	pub end_of_text: u8,
	/// 0x06
	pub major: i32,
	/// 0x0a
	pub minor: i32,
	/// 0x0e, the game's
	pub guid: [u8; 16],
}

impl SaveHeader {
	/// The format the game writes. The loader refuses majors below 0x0e and
	/// the minor 1.
	pub const current_major: i32 = 0x18;
	pub const current_minor: i32 = 0x0a;
	pub const oldest_major: i32 = 0x0e;
	/// The first formats with a minor version, and with a GUID.
	pub const first_major_with_minor: i32 = 0x11;
	pub const first_minor_with_guid: i32 = 7;
	pub const end_of_text_mark: u8 = 0x1a;
}

/// The compressor's temporary file (0x005f7800 constructs one, 0x400 bytes
/// of zeros), which compress and decompress write through: its name,
/// "save<N>.tmp", once one of them has made it, and empty before. Dropping
/// it deletes the file. Nothing reads past the name's NUL.
#[derive(Fields)]
#[save(none)]
pub struct TempFile {
	/// 0x000
	pub name: FixedString<0x400>,
}

impl TempFile {
	/// The names compress and decompress try, save0.tmp to save4.tmp.
	pub const names: i32 = 5;
}

/// What compress and decompress give the DCL's callbacks (implode's and
/// explode's io): the file read, the file written and the CRC-32 of the
/// bytes that went through, from -1, which nothing reads.
pub struct FileStreams<'a> {
	/// 0x0
	pub r#in: &'a mut CrtFile,
	/// 0x4
	pub out: &'a mut CrtFile,
	/// 0x8
	pub crc: u32,
}

/// load_game's results (save::Load).
pub mod load {
	pub const loaded: i32 = 0;
	pub const cannot_open: i32 = 1;
	pub const bad_magic: i32 = 2;
	pub const refused: i32 = 3;
	pub const bad_records: i32 = 4;
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn layout() {
		crate::engine::check_layout::<SaveHeader>(
			0x1e,
			&[
				("magic", 0x00),
				("end_of_text", 0x05),
				("major", 0x06),
				("minor", 0x0a),
				("guid", 0x0e),
			],
		);
		crate::engine::check_layout::<TempFile>(0x400, &[("name", 0)]);
	}
}
