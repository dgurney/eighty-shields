//! A scenario's RACE record, a civilization: a class with a vtable, laid out
//! flat, whose fields are as in the BIQ file from the length on (0x10), but
//! for the three lists of names, which it allocates. The scenario's array
//! holds the class (globals::civilization_vtable); its section's reader
//! reads each record into one of the base class
//! (globals::civilization_base_vtable) and assigns it. The base and the
//! class are one type, told apart by `vtable`; the base's versions of the
//! methods the class overrides are `base_` methods.

use civ3_base::crt::CrtFile;
use civ3_base::crt::streams::fread;
use civ3_base::hash::{Hasher, Visit};
use civ3_base::layout::SaveBytes;
use civ3_base::{Fields, FixedString, Vtable, fourcc, vtable};
use civ3_engine::state::EngineState;

use crate::biq::reader::RecordReader;
use crate::biq::records::{new_block, record_at, resize_array};
use crate::biq::writer::RecordWriter;
use crate::game::clamp_int;
use crate::scenario::Scenario;
use crate::state::GameState;

// The names of the lists.
#[derive(Fields, Clone, Copy, Default, PartialEq)]
pub struct CityName {
	/// 0x00
	pub text: FixedString<24>,
}

#[derive(Fields, Clone, Copy, Default, PartialEq)]
pub struct LeaderName {
	/// 0x00
	pub text: FixedString<32>,
}

#[derive(Fields, Clone, Default, PartialEq)]
pub struct Civilization {
	pub vtable: Vtable,
	/// 0x004, `city_names` is not this record's to free
	pub city_names_borrowed: u32,
	/// 0x008, as for `military_leaders`
	pub military_leaders_borrowed: u32,
	/// 0x00c, as for `scientific_leaders`
	pub scientific_leaders_borrowed: u32,
	/// 0x010, the record's length, then what is left of it
	pub unread: u32,
	/// 0x014, city_name_count of them, or null
	#[hash(custom)]
	pub city_names: Option<Vec<CityName>>,
	/// 0x018, military_leader_count of them, or null
	#[hash(custom)]
	pub military_leaders: Option<Vec<LeaderName>>,
	/// 0x01c
	pub leader_name: FixedString<32>,
	/// 0x03c
	pub leader_title: FixedString<24>,
	/// 0x054, RACE_PERSIAN
	pub civilopedia: FixedString<32>,
	/// 0x074
	pub adjective: FixedString<40>,
	/// 0x09c, the country's
	pub name: FixedString<40>,
	/// 0x0c4, the people's
	pub noun: FixedString<40>,
	/// 0x0ec, the leader's, by era; read as one field
	pub forward_animations: [FixedString<260>; 4],
	/// 0x4fc, as one field
	pub reverse_animations: [FixedString<260>; 4],
	/// 0x90c, or -1
	pub culture_group: i32,
	/// 0x910
	pub leader_gender: i32,
	/// 0x914, the civilization's
	pub gender: i32,
	/// 0x918, -2 to 2 (assign clamps it)
	pub aggression: i32,
	/// 0x91c, the index the section's reader stores it at
	pub id: i32,
	/// 0x920, or -1
	pub shunned_government: i32,
	/// 0x924, or -1
	pub favourite_government: i32,
	/// 0x928
	pub city_name_count: i32,
	/// 0x92c
	pub military_leader_count: i32,
	/// 0x930
	pub default_colour: i32,
	/// 0x934
	pub unique_colour: i32,
	/// 0x938, or -1; read as one field
	pub free_techs: [i32; 4],
	/// 0x948, a bit per trait, as Civilization::has_trait_slot takes them
	pub traits: u32,
	/// 0x94c
	pub governor_settings: u32,
	/// 0x950
	pub build_never: u32,
	/// 0x954
	pub build_often: u32,
	/// 0x958
	pub plurality: i32,
	/// 0x95c, a PRTO record, or -1
	pub king_unit: i32,
	/// 0x960, a bit per flavour
	pub flavours: u32,
	/// 0x964, the record's: 0 is converted to 3
	pub format: i32,
	/// 0x968, or -1
	pub diplomacy_text: i32,
	/// 0x96c
	pub scientific_leader_count: i32,
	/// 0x970, scientific_leader_count of them, or null
	#[hash(custom)]
	pub scientific_leaders: Option<Vec<LeaderName>>,
}

/// The lists of names after the record's other fields, as many as their
/// counts.
impl Visit for Civilization {
	fn visit(&self, h: &mut Hasher<'_>) {
		h.fields(self);
		h.array(
			"city_names",
			self.city_names.as_deref(),
			i64::from(self.city_name_count),
		);
		h.array(
			"military_leaders",
			self.military_leaders.as_deref(),
			i64::from(self.military_leader_count),
		);
		h.array(
			"scientific_leaders",
			self.scientific_leaders.as_deref(),
			i64::from(self.scientific_leader_count),
		);
	}
}

impl Civilization {
	pub const TAG: u32 = fourcc(b"RACE");

	// The vtable's slots (thiscall). The base class has the first eight, the
	// scenario's class all nine; its name getters also set the grammar's
	// gender and plurality for the text that follows [guess].
	/// (trait) -> 0 or 1, its bit of traits
	pub const HAS_TRAIT_SLOT: u32 = 0x00;
	/// () -> traits
	pub const GET_TRAITS_SLOT: u32 = 0x04;
	/// () -> &adjective
	pub const GET_ADJECTIVE_SLOT: u32 = 0x08;
	/// () -> &name
	pub const GET_NAME_SLOT: u32 = 0x0c;
	/// () -> &leader_name
	pub const GET_LEADER_NAME_SLOT: u32 = 0x10;
	/// () -> &leader_title
	pub const GET_LEADER_TITLE_SLOT: u32 = 0x14;
	/// () -> &noun
	pub const GET_NOUN_SLOT: u32 = 0x18;
	/// (i) -> free_techs[i]
	pub const GET_FREE_TECH_SLOT: u32 = 0x1c;
	/// () -> aggression adjusted by the game's difficulty and aggression
	/// setting, -2 to 2
	pub const EFFECTIVE_AGGRESSION_SLOT: u32 = 0x20;
	pub const BASE_SLOT_COUNT: u32 = 8;
	pub const SLOT_COUNT: u32 = 9;
	/// The trait that has_trait takes for seafaring civilizations, whose sea
	/// units have a move more (C3X's bit 7, RBF_Seafaring).
	pub const SEAFARING: u32 = 7;

	/// The format the reader converts a record of 0 to: such a record kept
	/// the flavours in bits 8 to 14 of traits, which it moves to 0 to 6.
	pub const CURRENT_FORMAT: i32 = 3;
	pub const OLD_FLAVOURS: u32 = 0x7f00;
	/// The most records the section's reader keeps.
	pub const MOST: i32 = 32;

	/// The base class's constructor: no names or lists, no culture group,
	/// governments, techs or king unit, a neutral aggression through
	/// clamp_int, and the governor's default settings. The flavours and
	/// format are left as they are (zero, as the section reader's zeroed
	/// local and the zeroed heap leave them).
	pub fn new_base() -> Self {
		let mut r = Self::default();
		r.vtable = vtable!(CIVILIZATION_BASE_VTABLE);
		r.city_names_borrowed = 0;
		r.military_leaders_borrowed = 0;
		r.scientific_leaders_borrowed = 0;
		r.unread = 0;
		r.diplomacy_text = -1;
		r.city_names = None;
		r.military_leaders = None;
		r.scientific_leaders = None;
		r.leader_name.assign_padded(b"");
		r.leader_title.assign_padded(b"");
		r.civilopedia.assign_padded(b"");
		r.adjective.assign_padded(b"");
		r.name.assign_padded(b"");
		r.noun.assign_padded(b"");
		for k in 0..4 {
			r.forward_animations[k].assign_padded(b"");
			r.reverse_animations[k].assign_padded(b"");
		}
		r.culture_group = -1;
		r.leader_gender = 0;
		r.gender = 0;
		r.aggression = clamp_int(0, -2, 2);
		r.id = 0;
		r.shunned_government = -1;
		r.favourite_government = -1;
		// The lists' setters, inline, with nothing to free: the lists are
		// null.
		r.city_names = None;
		r.city_name_count = 0;
		r.military_leaders = None;
		r.military_leader_count = 0;
		r.scientific_leaders = None;
		r.scientific_leader_count = 0;
		r.default_colour = 0;
		r.unique_colour = 0;
		for tech in &mut r.free_techs {
			*tech = -1;
		}
		r.king_unit = -1;
		r.traits = 0;
		r.governor_settings = 0x11;
		r.build_never = 0;
		r.build_often = 0;
		r.plurality = 0;
		r
	}

	/// The scenario's class's constructor: the base's, then its vtable.
	pub fn new() -> Self {
		let mut r = Self::new_base();
		r.vtable = vtable!(CIVILIZATION_VTABLE);
		r
	}

	// The base class's slots (civilization_base_vtable, which a record has
	// while it is read): the trait's bit and the free tech as the scenario's
	// class's, and its names without the grammar's gender and plurality.
	// Its traits' slot is both classes', and its adjective's a folded method
	// (method_address_of_0x74). They read only the record's own fields,
	// which the base class has: a record read into the base class (the
	// section reader's local one) has no more.

	pub fn base_get_free_tech(&self, i: i32) -> i32 {
		self.free_techs[i as u32 as usize]
	}

	/// get_free_tech: the free tech at `i`, unchecked.
	pub fn get_free_tech(&self, i: i32) -> i32 {
		self.free_techs[i as u32 as usize]
	}

	pub fn base_get_leader_name_text(&self) -> &[u8] {
		self.leader_name.view()
	}

	/// The scenario's class's name getters set the text's gender and
	/// plurality for the name they give: the leader's, singular, for the
	/// leader's name and title.
	pub fn get_leader_name_text(&self, es: &mut EngineState) -> &[u8] {
		grammar(es, self.leader_gender, 0);
		self.leader_name.view()
	}

	pub fn base_get_leader_title_text(&self) -> &[u8] {
		self.leader_title.view()
	}

	pub fn get_leader_title_text(&self, es: &mut EngineState) -> &[u8] {
		grammar(es, self.leader_gender, 0);
		self.leader_title.view()
	}

	pub fn base_get_name(&self) -> &[u8] {
		self.name.view()
	}

	/// The civilization's gender and plurality for its name and noun.
	pub fn get_name(&self, es: &mut EngineState) -> &[u8] {
		grammar(es, self.gender, self.plurality);
		self.name.view()
	}

	pub fn base_get_noun(&self) -> &[u8] {
		self.noun.view()
	}

	pub fn get_noun(&self, es: &mut EngineState) -> &[u8] {
		grammar(es, self.gender, self.plurality);
		self.noun.view()
	}

	/// has_trait: the trait's bit of `traits`, the shift's count taken mod
	/// 32.
	pub fn base_has_trait(&self, t: i32) -> u32 {
		u32::from(self.traits & (1u32 << (t as u32 & 31)) != 0)
	}

	pub fn has_trait(&self, t: i32) -> u32 {
		u32::from(self.traits & (1u32 << (t as u32 & 31)) != 0)
	}

	/// Its slot effective_aggression (0x0053a0b0): its aggression, plus half
	/// the game's difficulty, less a sixth of the scenario's count of
	/// difficulties (both divisions toward 0), then by the game's aggression
	/// setting: -2 for 0, one less for 1, one more for 3, 2 for 4, as it is
	/// otherwise; clamped to -2 to 2.
	pub fn effective_aggression(&self, gs: &GameState) -> i32 {
		let game = &gs.game;
		let difficulties = gs.scenario.difficulty_count;
		let mut v = self.aggression + game.difficulty / 2 - difficulties / 6;
		match game.aggression {
			0 => return -2,
			1 => v -= 1,
			3 => v += 1,
			4 => return 2,
			_ => {}
		}
		v.clamp(-2, 2)
	}

	pub fn set_city_names(&mut self, count: u32, allocate: u32) -> u32 {
		set_list(city_names(self), count, allocate & 0xff != 0)
	}

	pub fn set_military_leaders(&mut self, count: u32, allocate: u32) -> u32 {
		set_list(military_leaders(self), count, allocate & 0xff != 0)
	}

	pub fn set_scientific_leaders(&mut self, count: u32, allocate: u32) -> u32 {
		set_list(scientific_leaders(self), count, allocate & 0xff != 0)
	}

	/// read(file): the record, whose lists it allocates as it reads their
	/// counts (a list that does not fit whole is not read, and what is left
	/// is read as the fields after it, as in the original), a format of 0
	/// converted (its flavours were in bits 8 to 14 of the traits), and the
	/// rest skipped. A format that is not read is 0. Returns fseek's result.
	pub fn read(&mut self, file: &mut CrtFile) -> i32 {
		let mut f = RecordReader::new(file, self.unread);
		f.read_length();
		if f.left() >= 4 {
			read_list_count(&mut f, city_names(self));
		}
		read_list(&mut f, city_names(self));
		if f.left() >= 4 {
			read_list_count(&mut f, military_leaders(self));
		}
		read_list(&mut f, military_leaders(self));
		f.field_of(&mut self.leader_name);
		f.field_of(&mut self.leader_title);
		f.field_of(&mut self.civilopedia);
		let _ = f.field_of(&mut self.adjective)
			&& f.field_of(&mut self.name)
			&& f.field_of(&mut self.noun);
		let _ =
			f.field_of(&mut self.forward_animations) && f.field_of(&mut self.reverse_animations);
		let _ = f.field_of(&mut self.culture_group)
			&& f.field_of(&mut self.leader_gender)
			&& f.field_of(&mut self.gender)
			&& f.field_of(&mut self.aggression)
			&& f.field_of(&mut self.id)
			&& f.field_of(&mut self.shunned_government)
			&& f.field_of(&mut self.favourite_government)
			&& f.field_of(&mut self.default_colour)
			&& f.field_of(&mut self.unique_colour);
		f.field_of(&mut self.free_techs);
		let format = f.field_of(&mut self.traits)
			&& f.field_of(&mut self.governor_settings)
			&& f.field_of(&mut self.build_never)
			&& f.field_of(&mut self.build_often)
			&& f.field_of(&mut self.plurality)
			&& f.field_of(&mut self.king_unit)
			&& f.field_of(&mut self.flavours)
			&& f.left() >= 4;
		if format {
			f.read_of(&mut self.format);
		} else {
			self.format = 0;
		}
		if f.field_of(&mut self.diplomacy_text) && f.left() >= 4 {
			read_list_count(&mut f, scientific_leaders(self));
		}
		read_list(&mut f, scientific_leaders(self));
		if self.format == 0 {
			let traits = self.traits;
			if traits & Self::OLD_FLAVOURS != 0 {
				for bit in 8..=14u32 {
					if traits & 1 << bit != 0 {
						self.flavours |= 1 << (bit - 8);
					}
				}
				self.traits = traits & !Self::OLD_FLAVOURS;
			}
			self.format = Self::CURRENT_FORMAT;
		}
		self.unread = f.left();
		f.finish() as i32
	}

	pub fn get_traits(&self) -> u32 {
		self.traits
	}

	/// assign(src): src's fields, its texts through its name getters
	/// (virtual: src's class's), its free techs through get_free_tech, its
	/// aggression clamped; each list shared if src borrows it, else copied.
	/// The base's record read by the section's reader, assigned to the
	/// scenario's.
	pub fn assign(&mut self, es: &mut EngineState, src: &Civilization) {
		let derived = src.vtable == vtable!(CIVILIZATION_VTABLE);
		self.unread = src.unread;
		assign_list(
			city_names(self),
			&src.city_names,
			src.city_names_borrowed,
			src.city_name_count,
		);
		assign_list(
			military_leaders(self),
			&src.military_leaders,
			src.military_leaders_borrowed,
			src.military_leader_count,
		);
		assign_list(
			scientific_leaders(self),
			&src.scientific_leaders,
			src.scientific_leaders_borrowed,
			src.scientific_leader_count,
		);
		// The texts from src's getters, but for the civilopedia's key, which
		// is copied directly.
		self.leader_name.assign_padded(if derived {
			src.get_leader_name_text(es)
		} else {
			src.base_get_leader_name_text()
		});
		self.leader_title.assign_padded(if derived {
			src.get_leader_title_text(es)
		} else {
			src.base_get_leader_title_text()
		});
		self.civilopedia.assign_padded(src.civilopedia.view());
		self.adjective.assign_padded(src.get_adjective());
		self.name.assign_padded(if derived {
			src.get_name(es)
		} else {
			src.base_get_name()
		});
		self.noun.assign_padded(if derived {
			src.get_noun(es)
		} else {
			src.base_get_noun()
		});
		// The animations; the original keeps the reverse ones' source in its
		// argument's slot, which it leaves past the last.
		for k in 0..4 {
			self.forward_animations[k].assign_padded(src.forward_animations[k].view());
			self.reverse_animations[k].assign_padded(src.reverse_animations[k].view());
		}
		self.culture_group = src.culture_group;
		self.leader_gender = src.leader_gender;
		self.gender = src.gender;
		self.aggression = clamp_int(src.aggression, -2, 2);
		self.id = src.id;
		self.shunned_government = src.shunned_government;
		self.favourite_government = src.favourite_government;
		self.default_colour = src.default_colour;
		self.unique_colour = src.unique_colour;
		for k in 0..4 {
			self.free_techs[k] = if derived {
				src.get_free_tech(k as i32)
			} else {
				src.base_get_free_tech(k as i32)
			};
		}
		self.traits = src.traits;
		self.governor_settings = src.governor_settings;
		self.build_never = src.build_never;
		self.build_often = src.build_often;
		self.plurality = src.plurality;
		self.king_unit = src.king_unit;
		self.flavours = src.flavours;
		self.format = src.format;
		self.diplomacy_text = src.diplomacy_text;
	}

	/// write(file): the record (writer.rs), its fields in the reader's
	/// order, each list's names after its count. Returns fseek's result.
	pub fn write(&mut self, file: &mut CrtFile) -> i32 {
		let mut w = RecordWriter::new(file);
		write_list(&mut w, &self.city_names, self.city_name_count);
		write_list(&mut w, &self.military_leaders, self.military_leader_count);
		w.one_field(&self.leader_name);
		w.one_field(&self.leader_title);
		w.one_field(&self.civilopedia);
		w.one_field(&self.adjective);
		w.one_field(&self.name);
		w.one_field(&self.noun);
		w.one_field(&self.forward_animations);
		w.one_field(&self.reverse_animations);
		w.one_field(&self.culture_group);
		w.one_field(&self.leader_gender);
		w.one_field(&self.gender);
		w.one_field(&self.aggression);
		w.one_field(&self.id);
		w.one_field(&self.shunned_government);
		w.one_field(&self.favourite_government);
		w.one_field(&self.default_colour);
		w.one_field(&self.unique_colour);
		w.one_field(&self.free_techs);
		w.one_field(&self.traits);
		w.one_field(&self.governor_settings);
		w.one_field(&self.build_never);
		w.one_field(&self.build_often);
		w.one_field(&self.plurality);
		w.one_field(&self.king_unit);
		w.one_field(&self.flavours);
		w.one_field(&self.format);
		w.one_field(&self.diplomacy_text);
		write_list(
			&mut w,
			&self.scientific_leaders,
			self.scientific_leader_count,
		);
		w.finish()
	}
}

impl Scenario {
	/// resize(count): the array destroyed and a new one of `count`
	/// constructed records, after their count; none for a count of 0 or
	/// less, or if the allocation fails. The count is stored anyway.
	pub fn resize_civilizations(&mut self, count: i32) -> u32 {
		resize_array(
			&mut self.civilizations,
			&mut self.civilization_count,
			count,
			Civilization::new,
		)
	}

	/// The section's reader: a local record of the base class, the tag and
	/// count, the array resized to at most 32 records (inline, as the resize
	/// does), and each of the file's records read into the local one, which
	/// keeps what a record lacks from the one before. Each of the first 32
	/// is assigned to the scenario's record at its id, or 0 for an id above
	/// the count. An id equal to the count, or a negative one, names a
	/// record past the array, which the original writes over; here the
	/// record goes nowhere. Then the local one's lists freed.
	pub fn read_civilizations(&mut self, es: &mut EngineState, file: &mut CrtFile) {
		// The local record's bytes are 0 before its base's constructor runs:
		// the fields it leaves (the flavours and the format), which the
		// original's frame has unset, reach the records.
		let mut temp = Civilization::new_base();
		let _tag = read_dword(file);
		let count = read_dword(file) as i32;
		let n = if count < Civilization::MOST {
			count
		} else {
			Civilization::MOST
		};
		// The resize, which the original inlines.
		self.resize_civilizations(n);
		for k in 0..count {
			temp.read(file);
			if k >= Civilization::MOST {
				continue;
			}
			let id = temp.id;
			let index = if id > self.civilization_count {
				0
			} else {
				id as u32
			};
			if let Some(record) = record_at(&mut self.civilizations, index as usize) {
				record.assign(es, &temp);
			}
		}
	}
}

/// The grammar of the name a getter gives: the text's default gender and
/// plurality.
fn grammar(es: &mut EngineState, gender: i32, plural: i32) {
	es.text_param_default_plural = plural;
	es.text_param_default_gender = gender;
}

/// `fread(&x, 4, 1, file)` into a dword of the frame that was 0: a file
/// that ends inside it leaves the bytes it lacks.
fn read_dword(file: &mut CrtFile) -> u32 {
	let mut bytes = [0u8; 4];
	fread(&mut bytes, 4, 1, file);
	u32::from_le_bytes(bytes)
}

/// One of the record's lists: its names, whether they are another record's,
/// and their count.
struct NameList<'a, T> {
	names: &'a mut Option<Vec<T>>,
	borrowed: &'a mut u32,
	count: &'a mut i32,
}

fn city_names(r: &mut Civilization) -> NameList<'_, CityName> {
	NameList {
		names: &mut r.city_names,
		borrowed: &mut r.city_names_borrowed,
		count: &mut r.city_name_count,
	}
}

fn military_leaders(r: &mut Civilization) -> NameList<'_, LeaderName> {
	NameList {
		names: &mut r.military_leaders,
		borrowed: &mut r.military_leaders_borrowed,
		count: &mut r.military_leader_count,
	}
}

fn scientific_leaders(r: &mut Civilization) -> NameList<'_, LeaderName> {
	NameList {
		names: &mut r.scientific_leaders,
		borrowed: &mut r.scientific_leaders_borrowed,
		count: &mut r.scientific_leader_count,
	}
}

/// The list's names freed (unless they are another record's) and `count`
/// of them allocated; without allocation the names belong to another
/// record. Returns what the original leaves: the count, or 0 where it
/// allocates (operator new's result, the names' block, in eax).
fn set_list<T: Clone + Default + SaveBytes>(
	list: NameList<'_, T>,
	count: u32,
	allocate: bool,
) -> u32 {
	*list.names = None;
	*list.count = count as i32;
	if count == 0 {
		return count;
	}
	if !allocate {
		*list.borrowed = 1;
		return count;
	}
	*list.names = new_block(count, T::default());
	*list.borrowed = 0;
	0
}

/// The list's count read whatever is left, and the names allocated for it.
fn read_list_count<T: Clone + Default + SaveBytes>(
	reader: &mut RecordReader<'_>,
	list: NameList<'_, T>,
) {
	reader.read_of(list.count);
	let count = *list.count as u32;
	set_list(list, count, true);
}

/// The list's names, where what is left holds all of them.
fn read_list<T: SaveBytes>(reader: &mut RecordReader<'_>, list: NameList<'_, T>) {
	if *list.count == 0 {
		return;
	}
	if let Some(names) = list.names.as_mut() {
		reader.items(&mut names[..]);
	}
}

fn write_list<T: SaveBytes>(writer: &mut RecordWriter<'_>, names: &Option<Vec<T>>, count: i32) {
	writer.one_field(&count);
	if count == 0 {
		return;
	}
	if let Some(names) = names {
		writer.items(&names[..]);
	}
}

/// The source's borrowed list is shared, its owned list copied. A list
/// here has one owner, so a shared one is a copy, which holds what the
/// share would: nothing writes a list's names in place, only replaces
/// them. No record borrows its lists anyway: only the destructor calls the
/// setters, and with allocation.
fn assign_list<T: Clone + Default + SaveBytes>(
	dst: NameList<'_, T>,
	src_names: &Option<Vec<T>>,
	src_borrowed: u32,
	src_count: i32,
) {
	let count = src_count;
	*dst.names = None;
	*dst.count = count;
	if src_borrowed != 0 {
		if count != 0 {
			*dst.borrowed = 1;
		}
		*dst.names = src_names.clone();
		return;
	}
	if count != 0 {
		*dst.names = new_block(count as u32, T::default());
		*dst.borrowed = 0;
	}
	if *dst.count != 0 {
		if let (Some(to), Some(from)) = (dst.names.as_mut(), src_names.as_ref()) {
			let n = to.len().min(from.len());
			to[..n].clone_from_slice(&from[..n]);
		}
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn layout() {
		crate::engine::check_layout::<CityName>(24, &[("text", 0)]);
		crate::engine::check_layout::<LeaderName>(32, &[("text", 0)]);
		// The original layout of biq::Civilization.
		crate::engine::check_layout::<Civilization>(
			0x974,
			&[
				("vtable", 0x0),
				("city_names_borrowed", 0x004),
				("military_leaders_borrowed", 0x008),
				("scientific_leaders_borrowed", 0x00c),
				("unread", 0x010),
				("city_names", 0x014),
				("military_leaders", 0x018),
				("leader_name", 0x01c),
				("leader_title", 0x03c),
				("civilopedia", 0x054),
				("adjective", 0x074),
				("name", 0x09c),
				("noun", 0x0c4),
				("forward_animations", 0x0ec),
				("reverse_animations", 0x4fc),
				("culture_group", 0x90c),
				("leader_gender", 0x910),
				("gender", 0x914),
				("aggression", 0x918),
				("id", 0x91c),
				("shunned_government", 0x920),
				("favourite_government", 0x924),
				("city_name_count", 0x928),
				("military_leader_count", 0x92c),
				("default_colour", 0x930),
				("unique_colour", 0x934),
				("free_techs", 0x938),
				("traits", 0x948),
				("governor_settings", 0x94c),
				("build_never", 0x950),
				("build_often", 0x954),
				("plurality", 0x958),
				("king_unit", 0x95c),
				("flavours", 0x960),
				("format", 0x964),
				("diplomacy_text", 0x968),
				("scientific_leader_count", 0x96c),
				("scientific_leaders", 0x970),
			],
		);
	}

	#[test]
	fn traits_names_and_aggression() {
		let mut c = Civilization::new();
		assert_eq!(c.vtable, vtable!(CIVILIZATION_VTABLE));
		assert_eq!(
			Civilization::new_base().vtable,
			vtable!(CIVILIZATION_BASE_VTABLE)
		);
		c.traits = 1 << Civilization::SEAFARING | 1;
		assert_eq!(c.has_trait(Civilization::SEAFARING as i32), 1);
		// The shift's count is taken mod 32.
		assert_eq!(c.has_trait(32), 1);
		assert_eq!(c.base_has_trait(1), 0);
		let mut es = Box::new(EngineState::new());
		c.name.assign_padded(b"Babylon");
		(c.gender, c.plurality) = (1, 1);
		assert_eq!(c.get_name(&mut es), b"Babylon");
		assert_eq!(
			(es.text_param_default_gender, es.text_param_default_plural),
			(1, 1)
		);
		let mut gs = GameState::new(&mut es);
		gs.scenario.difficulty_count = 8;
		c.aggression = 1;
		// 1 + 7 / 2 - 8 / 6 = 3, clamped.
		(gs.game.difficulty, gs.game.aggression) = (7, 2);
		assert_eq!(c.effective_aggression(&gs), 2);
		gs.game.difficulty = 0;
		assert_eq!(c.effective_aggression(&gs), 0);
		gs.game.aggression = 1;
		assert_eq!(c.effective_aggression(&gs), -1);
		gs.game.aggression = 0;
		assert_eq!(c.effective_aggression(&gs), -2);
		gs.game.aggression = 4;
		assert_eq!(c.effective_aggression(&gs), 2);
	}
}
