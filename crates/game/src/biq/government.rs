//! A scenario's GOVT record, a government: a class with a vtable, laid out
//! flat, whose fields from 0x08 on are the BIQ record's, not all in the
//! file's order (the reader reads xenophobic and force_resettlement last,
//! and relation_count before the relations), with the relations in an
//! array of their own. The scenario's governments, its GOVT section: a
//! record's constructor, destructor, relations, reader and write, the
//! array's resize and the section's reader.

use civ3_base::crt::CrtFile;
use civ3_base::crt::streams::fread;
use civ3_base::hash::{Hasher, Visit};
use civ3_base::{Fields, FixedString, Vtable, fourcc, original_offset, vtable};

use crate::biq::reader::RecordReader;
use crate::biq::records::{new_block, read_record, resize_array};
use crate::biq::writer::RecordWriter;
use crate::scenario::Scenario;

/// A relation's bytes.
const relation_size: u32 = 12;

/// What a government's record says of each government, by its index.
#[derive(Fields, Clone, Copy, Default, PartialEq)]
pub struct GovernmentRelation {
	/// 0x00 [guess: the BIQ's "can bribe"]; 0xcdcdcdcd in conquests.biq
	pub unknown_0: i32,
	/// 0x04
	pub bribery_modifier: i32,
	/// 0x08
	pub resistance_modifier: i32,
}

#[derive(Fields, Clone, Default, PartialEq)]
pub struct Government {
	pub vtable: Vtable,
	/// 0x004, `relations` is not this record's to free
	pub relations_borrowed: u32,
	/// 0x008, the record's length, then what is left of it
	pub unread: u32,
	/// 0x00c, the scenario's default government is the last with it set
	pub is_default: i32,
	/// 0x010, and its transition government (anarchy)
	pub is_transition: i32,
	/// 0x014
	pub requires_maintenance: i32,
	/// 0x018; the constructor leaves it
	pub unknown_18: i32,
	/// 0x01c
	pub tile_penalty: i32,
	/// 0x020
	pub trade_bonus: i32,
	/// 0x024, read last but one
	pub xenophobic: i32,
	/// 0x028, read last
	pub force_resettlement: i32,
	/// 0x02c
	pub name: FixedString<64>,
	/// 0x06c
	pub civilopedia: FixedString<32>,
	/// 0x08c, masculine and feminine, read as one field
	pub ruler_titles: [[FixedString<32>; 2]; 4],
	/// 0x18c, 0 (minimal) to 6
	pub corruption: i32,
	/// 0x190, or -1
	pub immune_to: i32,
	/// 0x194
	pub diplomat_level: i32,
	/// 0x198
	pub spy_level: i32,
	/// 0x19c, relation_count of them, or null
	#[hash(custom)]
	pub relations: Option<Vec<GovernmentRelation>>,
	/// 0x1a0, Government::Hurrying
	pub hurrying: i32,
	/// 0x1a4
	pub assimilation: i32,
	/// 0x1a8
	pub draft_limit: i32,
	/// 0x1ac
	pub military_police_limit: i32,
	/// 0x1b0, the record's own, set with the array
	pub relation_count: i32,
	/// 0x1b4, of ruler_titles in use
	pub ruler_title_pairs: i32,
	/// 0x1b8, or -1
	pub required_tech: i32,
	/// 0x1bc
	pub rate_cap: i32,
	/// 0x1c0
	pub worker_rate: i32,
	/// 0x1c4, read as one field; the constructor leaves them
	pub unknown_1c4: [i32; 3],
	/// 0x1d0, read with the four after it as one field
	pub free_units: i32,
	/// 0x1d4
	pub free_units_per_town: i32,
	/// 0x1d8
	pub free_units_per_city: i32,
	/// 0x1dc
	pub free_units_per_metropolis: i32,
	/// 0x1e0
	pub unit_cost: i32,
	/// 0x1e4
	pub war_weariness: i32,
}

/// The relations after the record's other fields, as many as its count.
impl Visit for Government {
	fn visit(&self, h: &mut Hasher<'_>) {
		h.fields(self);
		h.array(
			"relations",
			self.relations.as_deref(),
			i64::from(self.relation_count),
		);
	}
}

impl Government {
	pub const tag: u32 = fourcc(b"GOVT");

	// How a city rushes its order (city_can_hurry): not at all, with its
	// citizens, or with gold (Government::Hurrying).
	pub const no_hurrying: i32 = 0;
	pub const forced_labor: i32 = 1;
	pub const paid: i32 = 2;

	/// The vtable's one slot (thiscall): (flags): 2 an array of them (the
	/// count before it), 1 freed too; returns the block.
	pub const deleting_destructor: u32 = 0x00;
	pub const slot_count: u32 = 1;
	/// The deleting destructor's flags for an array that is freed.
	pub const delete_array: u32 = 3;

	/// The constructor: no flags or names, the levels and rates of a new
	/// government, no tech, and no relations. unknown_18 and unknown_1c4
	/// are left as the zeroed heap has them.
	pub fn new() -> Self {
		let mut g = Self {
			vtable: vtable!(government_vtable),
			..Self::default()
		};
		g.relations_borrowed = 0;
		g.unread = 0;
		g.is_default = 0;
		g.is_transition = 0;
		g.requires_maintenance = 0;
		g.tile_penalty = 0;
		g.trade_bonus = 0;
		g.xenophobic = 0;
		g.force_resettlement = 0;
		g.name.assign_padded(b"");
		g.civilopedia.assign_padded(b"");
		g.ruler_title_pairs = 0;
		for titles in &mut g.ruler_titles {
			titles[0][0] = 0;
			titles[1][0] = 0;
		}
		g.corruption = 0;
		g.immune_to = -1;
		g.diplomat_level = 1;
		g.spy_level = 1;
		g.relations = None;
		g.hurrying = 0;
		g.war_weariness = 0;
		g.assimilation = 0;
		g.draft_limit = 0;
		g.set_relations(0, 1);
		g.military_police_limit = 0;
		g.required_tech = -1;
		g.rate_cap = 5;
		g.worker_rate = 2;
		g.free_units = 0;
		g.unit_cost = 0;
		g.free_units_per_town = 0;
		g.free_units_per_city = 0;
		g.free_units_per_metropolis = 0;
		g
	}

	/// The deleting destructor (0x00403460, the vtable's slot 0): this
	/// record's destructor, its relations freed. With flag 2 the original
	/// destroys each record of the array whose count is before `this`, last
	/// first, and with flag 1 frees the block; here the array's owner calls
	/// it for each record and drops the array.
	pub fn delete_records(&mut self, flags: u32) {
		self.set_relations(0, 1);
	}

	/// set_relations(count, allocate): the relations freed (unless
	/// borrowed) and `count` of them, allocated with their modifiers 0;
	/// without `allocate` none, and the record borrows them. Returns the
	/// count, or for allocated ones (a positive count) their bytes, which the
	/// original's loop leaves.
	pub fn set_relations(&mut self, count: u32, allocate_flag: u32) -> u32 {
		let allocate = allocate_flag as u8 != 0;
		self.relation_count = count as i32;
		self.relations = None;
		if count != 0 {
			if !allocate {
				self.relations_borrowed = 1;
				return count;
			}
			self.relations = new_block(count, GovernmentRelation::default());
			self.relations_borrowed = 0;
		}
		let mut result = self.relation_count as u32;
		if allocate && self.relation_count > 0 {
			let mut k = 0;
			while k < self.relation_count {
				if let Some(r) = self
					.relations
					.as_mut()
					.and_then(|relations| relations.get_mut(k as usize))
				{
					r.bribery_modifier = 0;
					r.resistance_modifier = 0;
				}
				k += 1;
			}
			result = (k as u32) * relation_size;
		}
		result
	}

	/// read(file): the record, whose relations, one per government, it
	/// allocates when it reads their count. They are read only if all of
	/// them fit; what is left otherwise is read as the fields after them, as
	/// in the original. Returns fseek's result.
	pub fn read(&mut self, file: &mut CrtFile) -> i32 {
		let mut r = RecordReader::new(file, self.unread);
		r.read_length();
		let _ = r.field_of(&mut self.is_default)
			&& r.field_of(&mut self.is_transition)
			&& r.field_of(&mut self.requires_maintenance)
			&& r.field_of(&mut self.unknown_18)
			&& r.field_of(&mut self.tile_penalty)
			&& r.field_of(&mut self.trade_bonus);
		r.field_of(&mut self.name);
		r.field_of(&mut self.civilopedia);
		r.field_of(&mut self.ruler_titles);
		if r.field_of(&mut self.corruption)
			&& r.field_of(&mut self.immune_to)
			&& r.field_of(&mut self.diplomat_level)
			&& r.field_of(&mut self.spy_level)
			&& r.left() >= 4
		{
			r.read_of(&mut self.relation_count);
			self.set_relations(self.relation_count as u32, 1);
		}
		if self.relation_count != 0
			&& let Some(relations) = self.relations.as_mut()
		{
			r.items(&mut relations[..]);
		}
		let _ = r.field_of(&mut self.hurrying)
			&& r.field_of(&mut self.assimilation)
			&& r.field_of(&mut self.draft_limit)
			&& r.field_of(&mut self.military_police_limit)
			&& r.field_of(&mut self.ruler_title_pairs)
			&& r.field_of(&mut self.required_tech)
			&& r.field_of(&mut self.rate_cap)
			&& r.field_of(&mut self.worker_rate);
		r.field_of(&mut self.unknown_1c4);
		r.span(&mut *self, original_offset!(Government, "free_units"), 0x14);
		if r.field_of(&mut self.war_weariness) && r.field_of(&mut self.xenophobic) && r.left() >= 4
		{
			r.read_of(&mut self.force_resettlement);
		}
		self.unread = r.left();
		r.finish() as i32
	}

	/// write(file): the record (writer.rs), its fields in the reader's
	/// order: the relations' count, then the relations as one where the
	/// record has both a count and an array, whatever their count. A count
	/// without an array is written without relations, which the reader would
	/// then read from the fields after it. Returns fseek's result.
	pub fn write(&mut self, file: &mut CrtFile) -> i32 {
		let g = &*self;
		let mut w = RecordWriter::new(file);
		w.one_field(&g.is_default);
		w.one_field(&g.is_transition);
		w.one_field(&g.requires_maintenance);
		w.one_field(&g.unknown_18);
		w.one_field(&g.tile_penalty);
		w.one_field(&g.trade_bonus);
		w.one_field(&g.name);
		w.one_field(&g.civilopedia);
		w.one_field(&g.ruler_titles);
		w.one_field(&g.corruption);
		w.one_field(&g.immune_to);
		w.one_field(&g.diplomat_level);
		w.one_field(&g.spy_level);
		w.one_field(&g.relation_count);
		let n = g.relation_count as u32;
		if n != 0
			&& let Some(relations) = g.relations.as_deref()
		{
			// The count's relations, as far as the array has them.
			w.items(&relations[..(n as usize).min(relations.len())]);
		}
		w.one_field(&g.hurrying);
		w.one_field(&g.assimilation);
		w.one_field(&g.draft_limit);
		w.one_field(&g.military_police_limit);
		w.one_field(&g.ruler_title_pairs);
		w.one_field(&g.required_tech);
		w.one_field(&g.rate_cap);
		w.one_field(&g.worker_rate);
		w.one_field(&g.unknown_1c4);
		w.span(g, original_offset!(Government, "free_units"), 0x14);
		w.one_field(&g.war_weariness);
		w.one_field(&g.xenophobic);
		w.one_field(&g.force_resettlement);
		w.finish()
	}
}

impl Scenario {
	/// resize(count): the array destroyed through its vtable (each record,
	/// last first) and a new one of `count` constructed records, after their
	/// count; none for a count of 0 or less, or if the allocation fails. The
	/// count is stored anyway. The original leaves eax, which no caller
	/// reads.
	pub fn resize_governments(&mut self, count: i32) {
		if let Some(records) = self.governments.as_mut() {
			for g in records.iter_mut().rev() {
				g.delete_records(Government::delete_array);
			}
		}
		resize_array(
			&mut self.governments,
			&mut self.government_count,
			count,
			Government::new,
		);
	}

	/// The section's reader: the tag and count, the array resized, each
	/// record read, and the last default and transition governments noted
	/// (-1 for no transition one).
	pub fn read_governments(&mut self, file: &mut CrtFile) {
		// The tag and the count, `fread(&x, 4, 1, f)` each; a file that ends
		// inside the count leaves its 0.
		let mut tag = [0u8; 4];
		let mut count = [0u8; 4];
		fread(&mut tag, 4, 1, file);
		fread(&mut count, 4, 1, file);
		self.resize_governments(i32::from_le_bytes(count));
		self.default_government = 0;
		self.transition_government = -1;
		for k in 0..self.government_count {
			let (mut is_default, mut is_transition) = (0, 0);
			if !read_record(&mut self.governments, k as u32 as usize, file, |g, file| {
				g.read(file);
				(is_default, is_transition) = (g.is_default, g.is_transition);
			}) {
				break;
			}
			if is_default != 0 {
				self.default_government = k;
			}
			if is_transition != 0 {
				self.transition_government = k;
			}
		}
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn layout() {
		crate::engine::check_layout::<GovernmentRelation>(
			0xc,
			&[
				("unknown_0", 0x00),
				("bribery_modifier", 0x04),
				("resistance_modifier", 0x08),
			],
		);
		crate::engine::check_layout::<Government>(
			0x1e8,
			&[
				("vtable", 0x0),
				("relations_borrowed", 0x004),
				("unread", 0x008),
				("is_default", 0x00c),
				("is_transition", 0x010),
				("requires_maintenance", 0x014),
				("unknown_18", 0x018),
				("tile_penalty", 0x01c),
				("trade_bonus", 0x020),
				("xenophobic", 0x024),
				("force_resettlement", 0x028),
				("name", 0x02c),
				("civilopedia", 0x06c),
				("ruler_titles", 0x08c),
				("corruption", 0x18c),
				("immune_to", 0x190),
				("diplomat_level", 0x194),
				("spy_level", 0x198),
				("relations", 0x19c),
				("hurrying", 0x1a0),
				("assimilation", 0x1a4),
				("draft_limit", 0x1a8),
				("military_police_limit", 0x1ac),
				("relation_count", 0x1b0),
				("ruler_title_pairs", 0x1b4),
				("required_tech", 0x1b8),
				("rate_cap", 0x1bc),
				("worker_rate", 0x1c0),
				("unknown_1c4", 0x1c4),
				("free_units", 0x1d0),
				("free_units_per_town", 0x1d4),
				("free_units_per_city", 0x1d8),
				("free_units_per_metropolis", 0x1dc),
				("unit_cost", 0x1e0),
				("war_weariness", 0x1e4),
			],
		);
	}
}
