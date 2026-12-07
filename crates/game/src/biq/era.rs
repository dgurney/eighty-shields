//! The scenario's ERAS records: the four eras, with the names their
//! researchers take. The clearing of their researchers' names, which the
//! constructor calls (in the resize function, resize.rs), and their reader
//! and write.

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
	pub researcher_names: [FixedString<32>; 5],
	/// 0x104, of researcher_names, those used
	pub researcher_name_count: i32,
	/// 0x108, 1 from the constructor, and in conquests.biq
	pub unknown_108: i32,
}

impl Era {
	pub const TAG: u32 = fourcc(b"ERAS");

	/// clear_researchers(): none used, each name empty (its first byte
	/// cleared). The original leaves the address past the last name, which
	/// no caller reads.
	pub fn clear_researchers(&mut self) {
		self.researcher_name_count = 0;
		for name in &mut self.researcher_names {
			name[0] = 0;
		}
	}

	/// The record reader (reader.rs): the names alone, then the counts as
	/// one group. Returns fseek's result.
	pub fn read(&mut self, file: &mut CrtFile) -> i32 {
		let mut r = RecordReader::new(file, self.unread);
		r.read_length();
		r.field_of(&mut self.name);
		r.field_of(&mut self.civilopedia_entry);
		r.field_of(&mut self.researcher_names);
		let _ = r.field_of(&mut self.researcher_name_count) && r.field_of(&mut self.unknown_108);
		self.unread = r.left();
		r.finish() as i32
	}

	/// write(file): the record (writer.rs), its fields in the reader's
	/// order. Returns fseek's result.
	pub fn write(&mut self, file: &mut CrtFile) -> i32 {
		let mut w = RecordWriter::new(file);
		w.one_field(&self.name);
		w.one_field(&self.civilopedia_entry);
		w.one_field(&self.researcher_names);
		w.one_field(&self.researcher_name_count);
		w.one_field(&self.unknown_108);
		w.finish()
	}
}

impl Scenario {
	/// researcher_name(era), thiscall on the scenario: one of the era's
	/// researchers' names, by rand() over those used, or the first where
	/// none is. The count is a word, the rand() a draw of the game's. A
	/// count past the five names draws an index past them, where the
	/// original reads the record's bytes after the names; that name is
	/// empty here.
	pub fn researcher_name<'a>(cx: &'a mut Cx<'_>, index: u32) -> &'a [u8] {
		let count = crate::state::scenario::record(&cx.gs.scenario.eras, index as i32)
			.researcher_name_count as u16;
		let mut pick = 0;
		if count != 0 {
			pick = ((cx.es.rand.rand() as i32 % i32::from(count)) as u32) & 0xffff;
		}
		let era = crate::state::scenario::record(&cx.gs.scenario.eras, index as i32);
		match era.researcher_names.get(pick as usize) {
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
				("researcher_names", 0x064),
				("researcher_name_count", 0x104),
				("unknown_108", 0x108),
			],
		);
	}
}
