//! The scenario's ERAS records: the four eras, with the names their
//! researchers take. Their reader and write; their constructor is in the
//! resize function (resize.rs).

use civ3_base::crt::CrtFile;
use civ3_base::{Fields, FixedString, fourcc};

use crate::biq::reader::RecordReader;
use crate::biq::writer::RecordWriter;
use crate::scenario::Scenario;
use crate::state::Cx;

#[derive(Fields, Clone, Default, PartialEq)]
pub struct Era {
	/// 0x000, of the record's length, the bytes not read
	pub unread: u32,
	/// 0x004
	pub name: FixedString<64>,
	/// 0x044
	pub civilopedia_entry: FixedString<32>,
	/// 0x064
	pub wise_men_names: [FixedString<32>; 5],
	/// 0x104, of wise_men_names, those used
	pub wise_men_name_count: i32,
	/// 0x108, appended in Conquests. Older ERAS records end after the name count.
	pub conquests_marker: i32,
}

impl Era {
	pub const TAG: u32 = fourcc(b"ERAS");

	/// Read the names individually, then the count and optional marker together.
	pub fn read(&mut self, file: &mut CrtFile) {
		let mut reader = RecordReader::new(file, self.unread);
		reader.read_length();
		reader.field_of(&mut self.name);
		reader.field_of(&mut self.civilopedia_entry);
		reader.field_of(&mut self.wise_men_names);
		let _ = reader.field_of(&mut self.wise_men_name_count)
			&& reader.field_of(&mut self.conquests_marker);
		self.unread = reader.left();
		reader.finish();
	}

	/// write(file): the record (writer.rs), its fields in the reader's
	/// order.
	pub fn write(&self, file: &mut CrtFile) {
		let mut writer = RecordWriter::new(file);
		writer.one_field(&self.name);
		writer.one_field(&self.civilopedia_entry);
		writer.one_field(&self.wise_men_names);
		writer.one_field(&self.wise_men_name_count);
		writer.one_field(&self.conquests_marker);
		writer.finish();
	}
}

impl Scenario {
	/// `Scenario::getWiseMenName` uses the low word of the count and
	/// draws from the C runtime RNG only when that count is nonzero.
	/// A pick beyond the five stored names reads as empty here.
	pub fn wise_men_name<'a>(cx: &'a mut Cx<'_>, index: u32) -> &'a [u8] {
		let era = crate::state::scenario::record(cx.gs.scenario.eras.as_deref(), index as i32);
		let count = era.wise_men_name_count as u16;
		let pick = if count != 0 {
			((cx.es.rand.rand() as i32 % i32::from(count)) as u32) & 0xffff
		} else {
			0
		};
		match era.wise_men_names.get(pick as usize) {
			Some(name) => name.view(),
			None => b"",
		}
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn layout() {
		crate::engine::check_layout::<Era>(
			0x10c,
			&[
				("unread", 0x000),
				("name", 0x004),
				("civilopedia_entry", 0x044),
				("wise_men_names", 0x064),
				("wise_men_name_count", 0x104),
				("conquests_marker", 0x108),
			],
		);
	}
}
