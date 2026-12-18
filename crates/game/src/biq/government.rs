//! A scenario's GOVT record, a government: a class with a vtable, laid out
//! flat, whose fields from 0x08 on are the BIQ record's, not all in the
//! file's order (the reader reads xenophobic and force_resettlement last,
//! and relation_count before the relations), with the relations in an
//! array of their own. The scenario's governments, its GOVT section: a
//! record's constructor, relations, reader and write, the array's resize
//! and the section's reader.

use civ3_base::crt::CrtFile;
use civ3_base::hash::{Hasher, Visit};
use civ3_base::{Fields, FixedString, Vtable, fourcc, original_offset, vtable};

use crate::biq::reader::{RecordReader, read_header};
use crate::biq::records::{new_block, read_record, resize_array};
use crate::biq::writer::RecordWriter;
use crate::scenario::Scenario;

/// What a government's record says of each government, by its index.
#[derive(Fields, Clone, Copy, Default, PartialEq)]
pub struct GovernmentRelation {
	/// 0x00, the old can-bribe field. Conquests ignores it and leaves 0xcdcdcdcd in conquests.biq.
	pub legacy_can_bribe: i32,
	/// 0x04
	pub bribery_modifier: i32,
	/// 0x08
	pub resistance_modifier: i32,
}

#[derive(Fields, Clone, Default, PartialEq)]
pub struct GovernmentType {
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
	/// 0x018, the fourth government flag in the BIC format. The stock
	/// governments use 0 and 1, but the editor can leave other bits here.
	/// Preserve the whole word. No government rule tests it.
	pub legacy_flag: i32,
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
	/// 0x1a0, GovernmentType::Hurrying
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
	/// 0x1c4, three signed integers read together before unit support.
	/// The original editor writes this block even for new governments
	/// whose constructor never initialized it.
	pub legacy_values: [i32; 3],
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
impl Visit for GovernmentType {
	fn visit(&self, h: &mut Hasher<'_>) {
		h.fields(self);
		h.array(
			"relations",
			self.relations.as_deref(),
			i64::from(self.relation_count),
		);
	}
}

impl GovernmentType {
	pub const TAG: u32 = fourcc(b"GOVT");

	// How a city rushes its order (city_can_hurry): not at all, with its
	// citizens, or with gold (GovernmentType::Hurrying).
	pub const NO_HURRYING: i32 = 0;
	pub const FORCED_LABOR: i32 = 1;
	pub const PAID: i32 = 2;

	/// The vtable's one slot (thiscall), the deleting destructor (0x00403460):
	/// (flags): 2 an array of them (the count before it), 1 freed too;
	/// returns the block. Here dropping a record frees its relations.
	pub const DELETING_DESTRUCTOR: u32 = 0x00;
	pub const SLOT_COUNT: u32 = 1;

	/// The constructor: no flags or names, the levels and rates of a new
	/// government, no tech, and no relations. The legacy fields keep
	/// the zeros from the allocator.
	pub fn new() -> Self {
		Self {
			vtable: vtable!(GOVERNMENT_TYPE_VTABLE),
			immune_to: -1,
			diplomat_level: 1,
			spy_level: 1,
			required_tech: -1,
			rate_cap: 5,
			worker_rate: 2,
			..Self::default()
		}
	}

	/// set_relations(count, allocate) as the reader calls it, allocating:
	/// the relations freed and `count` of them allocated, their modifiers 0
	/// (none for a count of 0, or where the allocation fails).
	pub fn set_relations(&mut self, count: u32) {
		self.relation_count = count as i32;
		self.relations = None;
		if count != 0 {
			self.relations = new_block(count, GovernmentRelation::default());
			self.relations_borrowed = 0;
		}
	}

	/// read(file): the record, whose relations, one per government, it
	/// allocates when it reads their count. They are read only if all of
	/// them fit; what is left otherwise is read as the fields after them, as
	/// in the original.
	pub fn read(&mut self, file: &mut CrtFile) {
		let mut reader = RecordReader::new(file, self.unread);
		reader.read_length();
		let _ = reader.field_of(&mut self.is_default)
			&& reader.field_of(&mut self.is_transition)
			&& reader.field_of(&mut self.requires_maintenance)
			&& reader.field_of(&mut self.legacy_flag)
			&& reader.field_of(&mut self.tile_penalty)
			&& reader.field_of(&mut self.trade_bonus);
		reader.field_of(&mut self.name);
		reader.field_of(&mut self.civilopedia);
		reader.field_of(&mut self.ruler_titles);
		if reader.field_of(&mut self.corruption)
			&& reader.field_of(&mut self.immune_to)
			&& reader.field_of(&mut self.diplomat_level)
			&& reader.field_of(&mut self.spy_level)
			&& reader.left() >= 4
		{
			reader.read_of(&mut self.relation_count);
			self.set_relations(self.relation_count as u32);
		}
		if self.relation_count != 0
			&& let Some(relations) = self.relations.as_mut()
		{
			reader.items(&mut relations[..]);
		}
		let _ = reader.field_of(&mut self.hurrying)
			&& reader.field_of(&mut self.assimilation)
			&& reader.field_of(&mut self.draft_limit)
			&& reader.field_of(&mut self.military_police_limit)
			&& reader.field_of(&mut self.ruler_title_pairs)
			&& reader.field_of(&mut self.required_tech)
			&& reader.field_of(&mut self.rate_cap)
			&& reader.field_of(&mut self.worker_rate);
		reader.field_of(&mut self.legacy_values);
		reader.span(
			&mut *self,
			original_offset!(GovernmentType, "free_units"),
			0x14,
		);
		if reader.field_of(&mut self.war_weariness)
			&& reader.field_of(&mut self.xenophobic)
			&& reader.left() >= 4
		{
			reader.read_of(&mut self.force_resettlement);
		}
		self.unread = reader.left();
		reader.finish();
	}

	/// write(file): the record (writer.rs), its fields in the reader's
	/// order: the relations' count, then the relations as one where the
	/// record has both a count and an array, whatever their count. A count
	/// without an array is written without relations, which the reader would
	/// then read from the fields after it.
	pub fn write(&self, file: &mut CrtFile) {
		let mut writer = RecordWriter::new(file);
		writer.one_field(&self.is_default);
		writer.one_field(&self.is_transition);
		writer.one_field(&self.requires_maintenance);
		writer.one_field(&self.legacy_flag);
		writer.one_field(&self.tile_penalty);
		writer.one_field(&self.trade_bonus);
		writer.one_field(&self.name);
		writer.one_field(&self.civilopedia);
		writer.one_field(&self.ruler_titles);
		writer.one_field(&self.corruption);
		writer.one_field(&self.immune_to);
		writer.one_field(&self.diplomat_level);
		writer.one_field(&self.spy_level);
		writer.one_field(&self.relation_count);
		let n = self.relation_count as u32;
		if n != 0
			&& let Some(relations) = self.relations.as_deref()
		{
			// The count's relations, as far as the array has them.
			writer.items(&relations[..(n as usize).min(relations.len())]);
		}
		writer.one_field(&self.hurrying);
		writer.one_field(&self.assimilation);
		writer.one_field(&self.draft_limit);
		writer.one_field(&self.military_police_limit);
		writer.one_field(&self.ruler_title_pairs);
		writer.one_field(&self.required_tech);
		writer.one_field(&self.rate_cap);
		writer.one_field(&self.worker_rate);
		writer.one_field(&self.legacy_values);
		writer.span(self, original_offset!(GovernmentType, "free_units"), 0x14);
		writer.one_field(&self.war_weariness);
		writer.one_field(&self.xenophobic);
		writer.one_field(&self.force_resettlement);
		writer.finish();
	}
}

impl Scenario {
	/// resize(count): the array destroyed and a new one of `count`
	/// constructed records, after their count; none for a count of 0 or
	/// less, or if the allocation fails. The count is stored anyway.
	pub fn resize_governments(&mut self, count: i32) {
		resize_array(
			&mut self.governments,
			&mut self.government_count,
			count,
			GovernmentType::new,
		);
	}

	/// The section's reader: the tag and count, the array resized, each
	/// record read, and the last default and transition governments noted
	/// (-1 for no transition one).
	pub fn read_governments(&mut self, file: &mut CrtFile) {
		self.resize_governments(read_header(file) as i32);
		self.default_government = 0;
		self.transition_government = -1;
		for k in 0..self.government_count {
			let (is_default, is_transition) = read_record(&mut self.governments, k as usize, |g| {
				g.read(file);
				(g.is_default, g.is_transition)
			});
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
				("legacy_can_bribe", 0x00),
				("bribery_modifier", 0x04),
				("resistance_modifier", 0x08),
			],
		);
		crate::engine::check_layout::<GovernmentType>(
			0x1e8,
			&[
				("vtable", 0x0),
				("relations_borrowed", 0x004),
				("unread", 0x008),
				("is_default", 0x00c),
				("is_transition", 0x010),
				("requires_maintenance", 0x014),
				("legacy_flag", 0x018),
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
				("legacy_values", 0x1c4),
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
