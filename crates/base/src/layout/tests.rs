//! Tests for the `Fields` derive: original struct layouts, field walks,
//! and saved-range transfers.

use super::*;
use crate::hash::{Class, Hasher, Overrides, Visit};
use crate::{Arena, Fields, FixedString, Handle, Vtable};

struct Block;
struct TrashItem;

#[derive(Fields)]
struct DataIO {
	vtable: Vtable,
	#[hash(skip)]
	last_error: i32,
	fourcc: u32,
	size: i32,
	reserved: i32,
	#[hash(reference)]
	block_begin: Option<Handle<Block>>,
	#[hash(reference)]
	block_end: Option<Handle<Block>>,
}

#[derive(Fields)]
struct TrashSlot {
	next_free: i32,
	#[hash(reference)]
	item: Option<Handle<TrashItem>>,
}

#[derive(Fields)]
#[layout(pack = 1)]
struct SaveHeader {
	magic: FixedString<5>,
	end_of_text: u8,
	major: i32,
	minor: i32,
	guid: [u8; 16],
}

// An MSVC vector's layout only: the walk leaves all of it to its owner.
#[derive(Fields)]
#[save(none)]
#[allow(dead_code)]
struct IntVector {
	#[hash(skip)]
	allocator: u8,
	#[hash(skip)]
	first: Option<Handle<i32>>,
	#[hash(skip)]
	last: Option<Handle<i32>>,
	#[hash(skip)]
	end: Option<Handle<i32>>,
}

#[derive(Fields)]
#[save(none)]
struct IdList {
	io: DataIO,
	list_header: i32,
	count: i32,
	ids: IntVector,
}

#[derive(Fields)]
struct GovernmentRelation {
	legacy_can_bribe: i32,
	bribery_modifier: i32,
	resistance_modifier: i32,
}

#[derive(Fields)]
#[save(none)]
struct GovernmentType {
	vtable: Vtable,
	relations_borrowed: u32,
	unread: u32,
	is_default: i32,
	is_transition: i32,
	requires_maintenance: i32,
	legacy_flag: i32,
	tile_penalty: i32,
	trade_bonus: i32,
	xenophobic: i32,
	force_resettlement: i32,
	name: FixedString<64>,
	civilopedia: FixedString<32>,
	ruler_titles: [[FixedString<32>; 2]; 4],
	corruption: i32,
	immune_to: i32,
	diplomat_level: i32,
	spy_level: i32,
	#[hash(custom)]
	relations: Option<Box<[GovernmentRelation]>>,
	hurrying: i32,
	assimilation: i32,
	draft_limit: i32,
	military_police_limit: i32,
	relation_count: i32,
	ruler_title_pairs: i32,
	required_tech: i32,
	rate_cap: i32,
	worker_rate: i32,
	legacy_values: [i32; 3],
	free_units: i32,
	free_units_per_town: i32,
	free_units_per_city: i32,
	free_units_per_metropolis: i32,
	unit_cost: i32,
	war_weariness: i32,
}

// The class's walk: the listed fields but the relations, then the
// relations.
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

fn offsets<T: OriginalLayout>() -> Vec<(&'static str, u32)> {
	let Shape::Struct { fields, .. } = T::LAYOUT.shape else {
		unreachable!()
	};
	fields.iter().map(|f| (f.name, f.offset)).collect()
}

#[test]
fn layouts_match_original_offsets() {
	assert_eq!(
		offsets::<DataIO>(),
		[
			("vtable", 0x0),
			("last_error", 0x4),
			("fourcc", 0x8),
			("size", 0xc),
			("reserved", 0x10),
			("block_begin", 0x14),
			("block_end", 0x18)
		]
	);
	assert_eq!(DataIO::LAYOUT.size, 0x1c);
	assert_eq!(offsets::<TrashSlot>(), [("next_free", 0), ("item", 4)]);
	assert_eq!(TrashSlot::LAYOUT.size, 8);
	assert_eq!(
		offsets::<SaveHeader>(),
		[
			("magic", 0x00),
			("end_of_text", 0x05),
			("major", 0x06),
			("minor", 0x0a),
			("guid", 0x0e)
		]
	);
	assert_eq!(
		(SaveHeader::LAYOUT.size, SaveHeader::LAYOUT.align),
		(0x1e, 1)
	);
	assert_eq!(
		offsets::<IntVector>(),
		[
			("allocator", 0x0),
			("first", 0x4),
			("last", 0x8),
			("end", 0xc)
		]
	);
	assert_eq!(IntVector::LAYOUT.size, 0x10);
	assert_eq!(
		offsets::<IdList>(),
		[
			("io", 0x0),
			("list_header", 0x1c),
			("count", 0x20),
			("ids", 0x24)
		]
	);
	assert_eq!(IdList::LAYOUT.size, 0x34);
	assert_eq!(
		offsets::<GovernmentType>(),
		[
			("vtable", 0x0),
			("relations_borrowed", 0x4),
			("unread", 0x8),
			("is_default", 0xc),
			("is_transition", 0x10),
			("requires_maintenance", 0x14),
			("legacy_flag", 0x18),
			("tile_penalty", 0x1c),
			("trade_bonus", 0x20),
			("xenophobic", 0x24),
			("force_resettlement", 0x28),
			("name", 0x2c),
			("civilopedia", 0x6c),
			("ruler_titles", 0x8c),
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
		]
	);
	assert_eq!(GovernmentType::LAYOUT.size, 0x1e8);
	assert_eq!(GovernmentRelation::LAYOUT.size, 0x0c);
}

#[test]
fn paths_reach_fields_and_elements() {
	assert_eq!(original_offset!(IdList, "io.fourcc"), 0x8);
	assert_eq!(original_offset!(IdList, "ids.last"), 0x2c);
	assert_eq!(
		original_offset!(GovernmentType, "ruler_titles[2][1]"),
		0x8c + 2 * 64 + 32
	);
	assert_eq!(original_offset!(GovernmentType, "legacy_values[2]"), 0x1cc);
	assert_eq!(original_offset!(SaveHeader, "guid[15]"), 0x1d);
	let (offset, layout) = locate(&GovernmentType::LAYOUT, "ruler_titles[3]");
	assert_eq!((offset, layout.size), (0x8c + 3 * 64, 64));
	for bad in [
		"nothing",
		"name[1]",
		"ruler_titles[4]",
		"ruler_titles[x]",
		"vtable.x",
		"ruler_titles[1",
	] {
		assert!(
			std::panic::catch_unwind(|| locate(&GovernmentType::LAYOUT, bad)).is_err(),
			"{bad}"
		);
	}
}

// Classes with alignment the derive works out: doubles to 8, a pack of 2,
// explicit offsets and sizes, an empty class, and a generic one.
#[derive(Fields)]
#[save(none)]
struct Aligned {
	flag: u8,
	value: crate::F64,
	half: i16,
}

#[derive(Fields)]
#[layout(pack = 2)]
#[save(none)]
struct Packed2 {
	flag: u8,
	value: crate::F64,
	word: u32,
}

#[derive(Fields)]
#[layout(size = 0x20)]
#[save(none)]
struct Placed {
	a: u8,
	#[layout(offset = 0x10)]
	b: u16,
	c: u8,
}

#[derive(Fields)]
#[save(none)]
struct Empty {}

#[derive(Fields)]
struct Generic<T: OriginalLayout + SaveBytes + Visit> {
	head: u8,
	value: T,
}

#[test]
fn msvc_alignment() {
	assert_eq!(
		offsets::<Aligned>(),
		[("flag", 0), ("value", 8), ("half", 16)]
	);
	assert_eq!((Aligned::LAYOUT.size, Aligned::LAYOUT.align), (24, 8));
	assert_eq!(
		offsets::<Packed2>(),
		[("flag", 0), ("value", 2), ("word", 10)]
	);
	assert_eq!((Packed2::LAYOUT.size, Packed2::LAYOUT.align), (14, 2));
	assert_eq!(offsets::<Placed>(), [("a", 0), ("b", 0x10), ("c", 0x12)]);
	assert_eq!(Placed::LAYOUT.size, 0x20);
	assert_eq!(Empty::LAYOUT.size, 1);
	assert_eq!(offsets::<Generic<i32>>(), [("head", 0), ("value", 4)]);
	assert_eq!(offsets::<Generic<[u8; 3]>>(), [("head", 0), ("value", 1)]);
	assert_eq!(Generic::<[u8; 3]>::LAYOUT.size, 4);
	assert_eq!(<Option<Handle<u8>>>::LAYOUT.size, 4);
	assert_eq!(<Vec<u64>>::LAYOUT.size, 4);
}

fn dump(walk: impl FnOnce(&mut Hasher<'_>)) -> String {
	let mut out = Vec::new();
	let mut h = Hasher::with_dump(&mut out);
	walk(&mut h);
	String::from_utf8(out).unwrap()
}

#[test]
fn walks_by_field_class() {
	let mut blocks = Arena::new();
	let block = blocks.insert(Block);
	let protectors = IdList {
		io: DataIO {
			vtable: Vtable::new(crate::symbols::globals::DATAIO_VTABLE),
			last_error: 77,
			fourcc: crate::fourcc(b"ESCT"),
			size: 8,
			reserved: 0,
			block_begin: Some(block),
			block_end: None,
		},
		list_header: 1,
		count: -1,
		ids: IntVector {
			allocator: 0,
			first: None,
			last: None,
			end: None,
		},
	};
	let text = dump(|h| {
		h.object(crate::hash::ObjectKey::of(block), "block", -1, 3);
		h.field("protectors", &protectors);
	});
	assert_eq!(
		text,
		"protectors.io.vtable = 0x668f48\n\
		 protectors.io.fourcc = 0x54435345\n\
		 protectors.io.size = 8\n\
		 protectors.io.reserved = 0\n\
		 protectors.io.block_begin = block[3]+0\n\
		 protectors.io.block_end = null\n\
		 protectors.list_header = 1\n\
		 protectors.count = -1\n"
	);
	// A hand-written walk's overrides: the block's ends by presence only.
	let text = dump(|h| {
		h.fields_with(
			&protectors.io,
			&Overrides {
				skip: &["vtable", "fourcc"],
				presence: &["block_begin", "block_end"],
			},
		)
	});
	assert_eq!(
		text,
		"size = 8\nreserved = 0\nblock_begin = present\nblock_end = absent\n"
	);
	assert!(
		std::panic::catch_unwind(|| {
			Hasher::new().fields_with(
				&protectors.io,
				&Overrides {
					skip: &[],
					presence: &["size"],
				},
			)
		})
		.is_err()
	);
	assert_eq!(Overrides::NONE.class("x", Class::Skip), Class::Skip);

	let mut government = GovernmentType {
		vtable: Vtable::NONE,
		relations_borrowed: 0,
		unread: 0,
		is_default: 0,
		is_transition: 0,
		requires_maintenance: 0,
		legacy_flag: 0,
		tile_penalty: 0,
		trade_bonus: 0,
		xenophobic: 0,
		force_resettlement: 0,
		name: FixedString::from_text(b"Despotism"),
		civilopedia: FixedString::new(),
		ruler_titles: Default::default(),
		corruption: 0,
		immune_to: -1,
		diplomat_level: 0,
		spy_level: 0,
		relations: Some(Box::new([GovernmentRelation {
			legacy_can_bribe: 5,
			bribery_modifier: 6,
			resistance_modifier: 7,
		}])),
		hurrying: 0,
		assimilation: 0,
		draft_limit: 0,
		military_police_limit: 0,
		relation_count: 1,
		ruler_title_pairs: 0,
		required_tech: 0,
		rate_cap: 0,
		worker_rate: 0,
		legacy_values: [0; 3],
		free_units: 0,
		free_units_per_town: 0,
		free_units_per_city: 0,
		free_units_per_metropolis: 0,
		unit_cost: 0,
		war_weariness: 0,
	};
	government.ruler_titles[3][1].assign(b"Queen");
	let text = dump(|h| h.field("govt", &government));
	let lines: Vec<&str> = text.lines().collect();
	assert_eq!(lines.len(), 33 + 8 + 2 + 3);
	assert_eq!(lines[11], "govt.name = \"Despotism\"");
	assert_eq!(lines[20], "govt.ruler_titles[3][1] = \"Queen\"");
	assert_eq!(lines[25], "govt.hurrying = 0");
	assert_eq!(
		&lines[lines.len() - 3..],
		[
			"govt.relations[0].legacy_can_bribe = 5",
			"govt.relations[0].bribery_modifier = 6",
			"govt.relations[0].resistance_modifier = 7"
		]
	);
}

// A record whose file layout differs from its class's: fields saved out of
// order and at other offsets with a gap, an embedded class with a gap of
// its own, an array of them, and fields no record holds.
#[derive(Fields, Clone, Copy, Default, Debug, PartialEq)]
struct Pair {
	small: u8,
	large: i32,
}

#[derive(Fields, Default, Debug, PartialEq)]
struct Record {
	vtable: Vtable,
	#[save(at = 0x14)]
	first: i32,
	#[save(at = 0x0)]
	second: u16,
	#[hash(skip)]
	owner: Option<Handle<Block>>,
	#[save(at = 0x4)]
	pairs: [Pair; 2],
	#[save(at = 0x18)]
	name: FixedString<6>,
	#[save(at = 0x1e, width = 4)]
	ratio: crate::F32,
}

#[derive(Fields, Default, Debug, PartialEq)]
struct Palace {
	io_vtable: Vtable,
	achievements: u32,
	parts: [i32; 4],
	levels_offered: i32,
}

#[test]
fn records_go_field_by_field() {
	assert_eq!(
		offsets::<Record>(),
		[
			("vtable", 0),
			("first", 4),
			("second", 8),
			("owner", 0xc),
			("pairs", 0x10),
			("name", 0x20),
			("ratio", 0x28)
		]
	);
	// The owner pointer is in the class's range, so the check refuses it, at
	// compile time where `saved!` makes the range.
	assert!(std::panic::catch_unwind(|| super::saved(&Record::LAYOUT, 4, 0x28, 4)).is_err());
	assert!(std::panic::catch_unwind(|| super::saved(&Palace::LAYOUT, 0, 4, 4)).is_err());
	assert!(std::panic::catch_unwind(|| super::saved(&Palace::LAYOUT, 4, 0x18, 8)).is_err());
	const PAIRS: SavedRange = saved!(Record, "pairs", "name");
	assert_eq!(
		PAIRS,
		SavedRange {
			first: 0x10,
			last: 0x20,
			last_size: 6,
			file_first: 4,
			file_last: 0x18
		}
	);

	let record = Record {
		vtable: Vtable::new(1),
		first: 0x0403_0201,
		second: 0x0605,
		owner: None,
		pairs: [
			Pair {
				small: 0x11,
				large: 0x2222_2222,
			},
			Pair {
				small: 0x33,
				large: 0x4444_4444,
			},
		],
		name: FixedString::from_text(b"Rome"),
		ratio: crate::F32::new(1.5),
	};
	// The file's bytes from the pairs to the name, which hold the field the
	// file puts between them; each pair's gap zeroed.
	let mut payload = [0xffu8; 0x1a];
	write_block(&record, &PAIRS, &mut payload);
	assert_eq!(
		payload,
		[
			0x11, 0, 0, 0, 0x22, 0x22, 0x22, 0x22, 0x33, 0, 0, 0, 0x44, 0x44, 0x44, 0x44, 1, 2, 3,
			4, b'R', b'o', b'm', b'e', 0, 0
		]
	);
	let mut copy = Record::default();
	read_block(&mut copy, &PAIRS, &payload);
	assert_eq!(
		(copy.pairs, copy.first, copy.name, copy.second),
		(record.pairs, record.first, record.name, 0)
	);
	// A truncated record reads as far as it goes, into the middle of a
	// field.
	let mut copy = Record::default();
	read_block(&mut copy, &PAIRS, &payload[..6]);
	assert_eq!(
		copy.pairs,
		[
			Pair {
				small: 0x11,
				large: 0x2222
			},
			Pair::default()
		]
	);

	// The whole file layout: second, a gap, the pairs, first, the name and
	// the ratio.
	let range = SavedRange {
		first: 4,
		last: 0x28,
		last_size: 4,
		file_first: 0,
		file_last: 0x1e,
	};
	let mut payload = [0xffu8; 0x22];
	write_block(&record, &range, &mut payload);
	assert_eq!(&payload[..4], &[0x05, 0x06, 0, 0]);
	assert_eq!(&payload[0x14..0x18], &[1, 2, 3, 4]);
	assert_eq!(&payload[0x1e..], &1.5f32.to_le_bytes());
	let mut copy = Record::default();
	read_block(&mut copy, &range, &payload);
	assert_eq!(
		copy,
		Record {
			vtable: Vtable::NONE,
			..record
		}
	);

	// Part of a field: the original's block where it saves part of one.
	const PART: SavedRange = saved!(Palace, "achievements", "parts[1]", 2);
	assert_eq!(PART.size(), 4 + 4 + 2);
	let palace = Palace {
		io_vtable: Vtable::NONE,
		achievements: 9,
		parts: [-1, 0x0102_0304, 7, 8],
		levels_offered: 3,
	};
	let mut payload = [0u8; 10];
	write_block(&palace, &PART, &mut payload);
	assert_eq!(payload, [9, 0, 0, 0, 0xff, 0xff, 0xff, 0xff, 0x04, 0x03]);
	let mut copy = Palace::default();
	read_block(&mut copy, &PART, &payload);
	assert_eq!(copy.parts, [-1, 0x0304, 0, 0]);
}
