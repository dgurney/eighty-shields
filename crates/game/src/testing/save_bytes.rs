//! A resaved game's bytes as `golden roundtrip` compares them
//! (`tools/tester/crates/golden/src/{save.rs,roundtrip.rs}`): the records
//! found by their FOURCCs, the bytes the game saves without having set them
//! zeroed (save.rs's UNSET and NEVER_SET), and the fields that a load and a
//! save rewrite (roundtrip.rs's): the header's GUID, the GAME record's play
//! time, nonce and, without keep_random_state, random state, the CNSL
//! record's viewport and scroll, each tile's first unit where it is the
//! one the units' order gives, a unit's selected flag, the cities' fields
//! that the trade network's rebuild and the map's redraw recompute, a
//! default citizen's mood and the players' tradable resources. Two files
//! compare equal where their `compared` bytes do; the golden comparison
//! takes some of these only where both files allow it, which a comparison
//! of one file's digest with another's cannot, so here each file's own
//! values decide.

use crate::state::GameState;

const FOURCCS: [&[u8; 4]; 27] = [
	b"BIC ", b"GAME", b"CNSL", b"WRLD", b"LEAD", b"UNIT", b"CITY", b"CLNY", b"AIBS", b"VLOC",
	b"RADT", b"OUTP", b"DATE", b"PLGI", b"TILE", b"CONT", b"CTZN", b"CTPG", b"BINF", b"BITM",
	b"POPD", b"IDLS", b"RPLE", b"RPLT", b"ESPN", b"CULT", b"PALV",
];
const MAX_SIZE: usize = 0x20_0000;

/// A record's FOURCC, its size and inclusive ranges of its data.
type Ranges = (&'static [u8; 4], usize, &'static [(usize, usize)]);

/// The bytes of a record's data that come from memory the game never set
/// (save.rs's UNSET).
const UNSET: &[Ranges] = &[
	(b"AIBS", 0x14, &[(0x11, 0x13)]),
	(b"CITY", 0x10, &[(0x09, 0x0b)]),
	(
		b"CITY",
		0x88,
		&[
			(0x09, 0x0b),
			(0x34, 0x37),
			(0x40, 0x47),
			(0x49, 0x4b),
			(0x81, 0x83),
		],
	),
	(b"CITY", 0x94, &[(0x03, 0x17)]),
	(b"CTPG", 0x10, &[(0x09, 0x0b)]),
	(b"CTZN", 0x12c, &[(0x03, 0x107)]),
	(b"DATE", 0x54, &[(0x01, 0x3f)]),
	(b"RPLE", 0x0a, &[(0x07, 0x09)]),
	(b"TILE", 0x24, &[(0x02, 0x03), (0x1d, 0x1d)]),
	(b"TILE", 0x80, &[(0x76, 0x77)]),
	(
		b"UNIT",
		0x1d8,
		&[
			(0x3e, 0x3f),
			(0x49, 0x4b),
			(0x55, 0x8f),
			(0xa0, 0x19f),
			(0x1ac, 0x1af),
			(0x1bd, 0x1bf),
			(0x1c9, 0x1c9),
			(0x1ce, 0x1cf),
		],
	),
];

/// A count the game saves that holds what the heap held until the game
/// first sets it (save.rs's NEVER_SET): a new city's teleports, which a set
/// one keeps at 0 or 1.
const NEVER_SET: &[(&[u8; 4], usize, usize, &[u32])] = &[(b"CITY", 0x08, 0x00, &[0, 1])];

/// The fields a load and a save recompute (roundtrip.rs's ROUNDTRIP_RANGES):
/// the play time, the CNSL viewport and scroll, and the cities' fields of
/// the trade network's rebuild and the map's redraw.
const REWRITTEN: &[Ranges] = &[
	(b"GAME", 0x350, &[(0x254, 0x257)]),
	(b"CNSL", 0xe4, &[(0xb4, 0xc3), (0xdc, 0xe3)]),
	(b"CITY", 0x88, &[(0x7c, 0x7f)]),
	(b"CITY", 0x10, &[(0x00, 0x08)]),
	(b"CITY", 0x24, &[(0x00, 0x23)]),
];

/// The header's GUID, which save_game makes anew.
const HEADER_GUID: (usize, usize) = (0x0e, 0x1d);
const GAME_NONCE: usize = 0x00;
const GAME_NONCE_BOUND: u32 = 1024;
const GAME_FLAGS: usize = 0x08;
const KEEP_RANDOM_STATE: u32 = 1 << 8;
const GAME_RANDOM: usize = 0x40;
const GAME_PLAYER_BITS: usize = 0x4c;
const TILE_UNIT: usize = 0x08;
const UNIT_X: usize = 0x04;
const UNIT_Y: usize = 0x08;
const UNIT_SELECTED: usize = 0x3c;
const CITIZEN_MOOD: usize = 0x108;
const CITIZEN_WORKER_TYPE: usize = 0x11c;

/// The scenario's counts that the comparison reads, as the golden
/// comparison takes them from the save's rules.
pub struct Counts {
	pub buildings: usize,
	pub unit_types: usize,
	pub resources: usize,
	pub spaceship_parts: usize,
	pub default_citizen: u32,
	/// By resource: luxury or strategic, which the trade network rebuilds.
	pub tradable: Vec<bool>,
}

impl Counts {
	/// The loaded game's scenario's.
	pub fn of(gs: &GameState) -> Self {
		let scenario = &gs.scenario;
		let resources = scenario.resources.as_deref().unwrap_or_default();
		Counts {
			buildings: scenario.building_count as usize,
			unit_types: scenario.unit_type_count as usize,
			resources: scenario.resource_count as usize,
			spaceship_parts: scenario.rules.spaceship_part_count.clamp(0, 100) as usize,
			default_citizen: scenario.default_citizen as u32,
			tradable: resources
				.iter()
				.take(scenario.resource_count.max(0) as usize)
				.map(|r| r.r#type == 1 || r.r#type == 2)
				.collect(),
		}
	}
}

fn u32_at(data: &[u8], at: usize) -> u32 {
	u32::from_le_bytes(data[at..at + 4].try_into().unwrap())
}

#[derive(Clone, Copy)]
struct Record {
	at: usize,
	tag: [u8; 4],
	size: usize,
}

fn ranges_of(table: &[Ranges], tag: [u8; 4], size: usize) -> &'static [(usize, usize)] {
	table
		.iter()
		.find(|(t, s, _)| **t == tag && *s == size)
		.map_or(&[], |(_, _, r)| r)
}

/// The records of the file: a known FOURCC with a plausible size, not one
/// that starts in the unset bytes of a record before it (save.rs's
/// `records` of one file).
fn records(a: &[u8]) -> Vec<Record> {
	let mut out = Vec::new();
	let mut unset_so_far: Vec<(usize, usize)> = Vec::new();
	for p in 0..a.len().saturating_sub(7) {
		if !a[p].is_ascii_uppercase() {
			continue;
		}
		let tag: [u8; 4] = a[p..p + 4].try_into().unwrap();
		if !FOURCCS.contains(&&tag) {
			continue;
		}
		let size = u32_at(a, p + 4) as usize;
		let k = unset_so_far.partition_point(|r| *r <= (p, usize::MAX));
		let in_unset = k > 0 && unset_so_far[k - 1].1 >= p;
		if size > 0 && size < MAX_SIZE && p + 8 + size <= a.len() && !in_unset {
			out.push(Record { at: p, tag, size });
			for (lo, hi) in ranges_of(UNSET, tag, size) {
				let range = (p + 8 + lo, p + 8 + hi);
				let k = unset_so_far.partition_point(|r| *r <= range);
				unset_so_far.insert(k, range);
			}
		}
	}
	out
}

fn zero(data: &mut [u8], from: usize, to: usize) {
	data[from..=to].fill(0);
}

/// Each tile's first unit (TILE+0x08) zeroed where it is the last unit
/// record on the tile, which the load's placing of the units leaves there.
fn clear_tile_units(data: &mut [u8], recs: &[Record]) {
	let Some(world) = recs.iter().find(|r| r.tag == *b"WRLD" && r.size == 0xa4) else {
		return;
	};
	let width = u32_at(data, world.at + 8 + 0x18);
	let height = u32_at(data, world.at + 8 + 4);
	let half_width = width / 2;
	let Some(tile_count) = half_width
		.checked_mul(height)
		.filter(|n| (1..=0xffff).contains(n))
	else {
		return;
	};
	let mut expected = vec![-1i32; tile_count as usize];
	for (slot, r) in recs
		.iter()
		.filter(|r| r.tag == *b"UNIT" && r.size == 0x1d8)
		.enumerate()
	{
		let x = u32_at(data, r.at + 8 + UNIT_X);
		let y = u32_at(data, r.at + 8 + UNIT_Y);
		let index = half_width.wrapping_mul(y).wrapping_add((x & 0xffff) / 2) & 0xffff;
		if let Some(head) = expected.get_mut(index as usize) {
			*head = slot as i32;
		}
	}
	// The tiles' four records each, in map order, after WRLD's second.
	let tile_size = 8 + 0x24 + 8 + 0xc + 8 + 4 + 8 + 0x80;
	let first = world.at + 8 + world.size + 8 + 0x34;
	for (index, head) in expected.into_iter().enumerate() {
		let at = first + index * tile_size;
		if at + tile_size > data.len() || &data[at..at + 4] != b"TILE" {
			return;
		}
		let off = at + 8 + TILE_UNIT;
		if u32_at(data, off) as i32 == head {
			data[off..off + 4].fill(0);
		}
	}
}

/// The resources that the trade network rebuilds (LEAD's arrays after its
/// block) of the players in the game zeroed, as roundtrip.rs's
/// clear_lead_resource_arrays does.
fn clear_lead_resources(data: &mut [u8], recs: &[Record], counts: &Counts, player_bits: u32) {
	const LEAD_SIZE: usize = 0x159c;
	const LANDMASS_COUNT: usize = 0x19c - 0x1c;
	const ARRAYS_ALLOCATED: usize = 0x11b4 - 0x1c;
	for r in recs {
		if r.tag != *b"LEAD" || r.size != LEAD_SIZE {
			continue;
		}
		let at = r.at + 8;
		let id = u32_at(data, at) as i32;
		let landmasses = u32_at(data, at + LANDMASS_COUNT) as i32;
		let allocated = data[at + ARRAYS_ALLOCATED];
		if landmasses < 0 {
			continue;
		}
		let walk = |buf: &[u8]| -> Option<(usize, usize)> {
			let mut cur = at + r.size;
			for _ in 0..32 {
				if cur + 4 > buf.len() {
					return None;
				}
				let n = u32_at(buf, cur) as i32;
				cur += 4;
				if n > 0 {
					cur = cur.checked_add(12 * (n as usize))?;
				}
			}
			let start = cur
				.checked_add(11 * counts.buildings)?
				.checked_add(6 * counts.unit_types)?
				.checked_add(2 * counts.spaceship_parts)?;
			if allocated != 0 {
				cur = start.checked_add(0x61 * counts.resources)?;
			}
			let culture = cur.checked_add(20 * (landmasses as usize))?;
			if culture + 8 > buf.len() {
				return None;
			}
			Some((start, culture))
		};
		let Some((start, culture)) = walk(data) else {
			continue;
		};
		if &data[culture..culture + 8] != b"CULT\x10\x00\x00\x00" {
			continue;
		}
		let active = (1..32).contains(&id) && player_bits & (1u32 << (id as u32)) != 0;
		if allocated == 0 || !active {
			continue;
		}
		let spare = start + 0x60 * counts.resources;
		for (g, &tradable) in counts.tradable.iter().enumerate() {
			if !tradable {
				continue;
			}
			for other in 1u32..32 {
				if player_bits & (1u32 << other) == 0 {
					continue;
				}
				let off = start + (g * 32 + other as usize) * 3;
				data[off..off + 3].fill(0);
			}
			data[spare + g] = 0;
		}
	}
}

/// The file's bytes as the comparison sees them.
pub fn compared(file: &[u8], counts: &Counts) -> Vec<u8> {
	let mut data = file.to_vec();
	if !crate::save::save::matches_magic(&data)
		|| data.get(5) != Some(&crate::save::SaveHeader::END_OF_TEXT_MARK)
	{
		return data;
	}
	let recs = records(&data);
	clear_tile_units(&mut data, &recs);
	for r in &recs {
		for (lo, hi) in ranges_of(UNSET, r.tag, r.size) {
			zero(&mut data, r.at + 8 + lo, r.at + 8 + hi);
		}
		for (tag, size, at, set) in NEVER_SET {
			if r.tag == **tag && r.size == *size {
				let k = r.at + 8 + at;
				if !set.contains(&u32_at(&data, k)) {
					data[k..k + 4].fill(0);
				}
			}
		}
	}
	if data.len() > HEADER_GUID.1 {
		zero(&mut data, HEADER_GUID.0, HEADER_GUID.1);
	}
	let player_bits = recs
		.iter()
		.find(|r| r.tag == *b"GAME" && r.size == 0x350)
		.map_or(0, |r| u32_at(&data, r.at + 8 + GAME_PLAYER_BITS));
	let selected = recs
		.iter()
		.filter(|r| r.tag == *b"UNIT" && r.size == 0x1d8 && data[r.at + 8 + UNIT_SELECTED] == 1)
		.count();
	for r in &recs {
		for (lo, hi) in ranges_of(REWRITTEN, r.tag, r.size) {
			zero(&mut data, r.at + 8 + lo, r.at + 8 + hi);
		}
		let at = r.at + 8;
		match (&r.tag, r.size) {
			(b"GAME", 0x350) => {
				if u32_at(&data, at + GAME_NONCE) < GAME_NONCE_BOUND {
					data[at + GAME_NONCE..at + GAME_NONCE + 4].fill(0);
				}
				if u32_at(&data, at + GAME_FLAGS) & KEEP_RANDOM_STATE == 0 {
					data[at + GAME_RANDOM..at + GAME_RANDOM + 4].fill(0);
				}
			}
			(b"UNIT", 0x1d8) => {
				if data[at + UNIT_SELECTED] <= 1 && selected <= 1 {
					data[at + UNIT_SELECTED] = 0;
				}
			}
			(b"CTZN", 0x12c)
				if data[at] == 0
					&& u32_at(&data, at + CITIZEN_WORKER_TYPE) == counts.default_citizen
					&& u32_at(&data, at + CITIZEN_MOOD) <= 2 =>
			{
				data[at + CITIZEN_MOOD..at + CITIZEN_MOOD + 4].fill(0);
			}
			_ => {}
		}
	}
	clear_lead_resources(&mut data, &recs, counts, player_bits);
	data
}
