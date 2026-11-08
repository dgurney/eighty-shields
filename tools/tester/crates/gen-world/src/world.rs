//! The game's objects for the overrides suite's states: their layouts as
//! civ3/include/civ3/game/ declares them, by field name, so that a state kind
//! can build an object of random bytes with the fields it cares about set, and
//! the call log's callbacks in its vtable's slots.
//!
//! A field is (offset, struct format, count); an array's elements follow one
//! another. The layouts are the views' (view_test checks those against the
//! documented offsets); these are checked against their sizes here.
//!
//! A name resolves to a `Field` at compile time, so that a state pays no lookup:
//! `const { TILE.f("rivers") }.set(&mut data, v)`, or `const RIVERS: Field =
//! TILE.f("rivers");`. `TILE.offset("connected_city", 3)` is a const fn too.

use civ3_gen::harness::GenError;
use civ3_gen::layout::Layout;
use civ3_gen::pyrandom::Random;
use civ3_gen::state::{M32, Sparse, State};

/// A field of a `Struct`: its offset, its struct format and how many follow.
#[derive(Clone, Copy, Debug)]
pub struct Field {
    pub off: i64,
    pub fmt: u8,
    pub n: i64,
    pub width: i64,
}

impl Field {
    pub const fn new(off: i64, fmt: u8, n: i64) -> Field {
        let width = match fmt {
            b'B' | b'b' => 1,
            b'H' | b'h' => 2,
            b'I' | b'i' | b'f' => 4,
            _ => panic!("no such struct format in a layout"),
        };
        Field { off, fmt, n, width }
    }

    /// `Struct.offset`: of an array's element.
    #[inline]
    pub const fn offset(self, index: i64) -> i64 {
        assert!(0 <= index && index < self.n, "an array's element past its end");
        self.off + index * self.width
    }

    /// The bytes of `value` wrapped to the field's width. A float field's is
    /// the float of the wrapped signed value, as `struct.pack` makes of an int.
    #[inline]
    fn encode(self, v: i64) -> [u8; 8] {
        if self.fmt == b'f' {
            let mut out = [0; 8];
            out[..4].copy_from_slice(&(v as i32 as f32).to_le_bytes());
            return out;
        }
        v.to_le_bytes()
    }

    /// `Struct.set` of the field (its first element).
    #[inline]
    pub fn set(self, data: &mut Sparse, value: i64) {
        self.set_in(data, value, 0, 0);
    }

    /// `Struct.set` of an element of an array.
    #[inline]
    pub fn set_at(self, data: &mut Sparse, value: i64, index: i64) {
        self.set_in(data, value, index, 0);
    }

    /// `Struct.set` of the structure at `at` in the bytes.
    #[inline]
    pub fn set_in(self, data: &mut Sparse, value: i64, index: i64, at: i64) {
        let o = (at + self.offset(index)) as usize;
        data.put(o, &self.encode(value)[..self.width as usize]);
    }

    /// `Struct.set` in a bytearray.
    #[inline]
    pub fn put(self, data: &mut [u8], value: i64, index: i64, at: i64) {
        let o = (at + self.offset(index)) as usize;
        let n = self.width as usize;
        data[o..o + n].copy_from_slice(&self.encode(value)[..n]);
    }

    /// `Struct.get` of an integer field: panics on bytes not set, as Python's
    /// KeyError ends the run.
    #[inline]
    pub fn get(self, data: &Sparse, index: i64) -> i64 {
        let o = self.offset(index) as usize;
        self.decode(data.get(o, o + self.width as usize))
    }

    /// `Struct.get` of an integer field from bytes.
    #[inline]
    pub fn read(self, data: &[u8], index: i64) -> i64 {
        let o = self.offset(index) as usize;
        self.decode(&data[o..o + self.width as usize])
    }

    #[inline]
    fn decode(self, b: &[u8]) -> i64 {
        match self.fmt {
            b'B' => b[0] as i64,
            b'b' => b[0] as i8 as i64,
            b'H' => u16::from_le_bytes([b[0], b[1]]) as i64,
            b'h' => i16::from_le_bytes([b[0], b[1]]) as i64,
            b'I' => u32::from_le_bytes([b[0], b[1], b[2], b[3]]) as i64,
            b'i' => i32::from_le_bytes([b[0], b[1], b[2], b[3]]) as i64,
            _ => panic!("a float field has no integer value"),
        }
    }
}

const fn same(a: &str, b: &str) -> bool {
    let (a, b) = (a.as_bytes(), b.as_bytes());
    if a.len() != b.len() {
        return false;
    }
    let mut k = 0;
    while k < a.len() {
        if a[k] != b[k] {
            return false;
        }
        k += 1;
    }
    true
}

/// A game object's layout.
#[derive(Clone, Copy)]
pub struct Struct {
    pub name: &'static str,
    pub size: i64,
    pub fields: &'static [(&'static str, Field)],
}

impl Struct {
    /// The field of that name; in a const it's a compile error if there's none.
    pub const fn f(&self, field: &str) -> Field {
        let mut k = 0;
        while k < self.fields.len() {
            if same(self.fields[k].0, field) {
                return self.fields[k].1;
            }
            k += 1;
        }
        panic!("the structure has no such field");
    }

    pub const fn offset(&self, field: &str, index: i64) -> i64 {
        self.f(field).offset(index)
    }

    /// `Struct.set` by name: a scan of the fields, for what isn't per state or
    /// has a name that isn't known at compile time.
    pub fn set(&self, data: &mut Sparse, field: &str, value: i64) {
        self.f(field).set(data, value);
    }

    pub fn set_at(&self, data: &mut Sparse, field: &str, value: i64, index: i64) {
        self.f(field).set_at(data, value, index);
    }

    /// `Struct.__post_init__`'s check, at compile time.
    pub const fn check(&self) {
        let mut k = 0;
        while k < self.fields.len() {
            let f = self.fields[k].1;
            assert!(f.off + f.width * f.n <= self.size, "a field runs past the structure's bytes");
            k += 1;
        }
    }
}

const fn fourcc(tag: &[u8; 4]) -> i64 {
    u32::from_le_bytes(*tag) as i64
}

/// `b"".join(w.to_bytes(4, "little") for w in words)` at `a`, in place.
#[inline]
pub fn write_words(st: &mut State, a: i64, words: &[i64]) {
    let out = st.reserve(a, 4 * words.len());
    for (c, w) in out.chunks_exact_mut(4).zip(words) {
        c.copy_from_slice(&(*w as u32).to_le_bytes());
    }
}

/// `buf[:] = rng.randbytes(len(buf))`, without a buffer of its own.
#[inline]
pub fn fill_random(rng: &mut Random, buf: &mut [u8]) {
    let mut chunks = buf.chunks_exact_mut(4);
    for c in &mut chunks {
        c.copy_from_slice(&(rng.getrandbits(32) as u32).to_le_bytes());
    }
    let tail = chunks.into_remainder();
    if !tail.is_empty() {
        let n = tail.len();
        let w = rng.getrandbits(8 * n as u32) as u32;
        tail.copy_from_slice(&w.to_le_bytes()[..n]);
    }
}

/// `rng.randbytes(n)` at `a`, written in place.
#[inline]
pub fn write_random(rng: &mut Random, st: &mut State, a: i64, n: usize) {
    fill_random(rng, st.reserve(a, n));
}

/// `v.to_bytes(n, "little")` into `buf` at `at`.
#[inline]
pub fn put_le(buf: &mut [u8], at: i64, v: i64, n: usize) {
    let at = at as usize;
    buf[at..at + n].copy_from_slice(&v.to_le_bytes()[..n]);
}

/// The index `rng.choices(population, cum_weights=cum)[0]` takes: as
/// Python's, without the list a `choices` call makes.
#[inline]
pub fn pick_cum(rng: &mut Random, cum: &[f64]) -> usize {
    let x = rng.random() * cum[cum.len() - 1];
    cum[..cum.len() - 1].partition_point(|c| *c <= x)
}

// The serialisation base class (civ3/include/civ3/engine/dataio.h).
pub const DATAIO: Struct = Struct {
    name: "DataIO",
    size: 0x1C,
    fields: &[
        ("vtable", Field::new(0x0, b'I', 1)), ("last_error", Field::new(0x4, b'i', 1)),
        ("fourcc", Field::new(0x8, b'I', 1)), ("size", Field::new(0xC, b'i', 1)),
        ("reserved", Field::new(0x10, b'i', 1)), ("block_begin", Field::new(0x14, b'I', 1)),
        ("block_end", Field::new(0x18, b'I', 1)),
    ],
};

// A tile (civ3/include/civ3/game/map.h), with its DataIO at `io`.
pub const TILE: Struct = Struct {
    name: "Tile",
    size: 0xDC,
    fields: &[
        ("vtable", Field::new(0x0, b'I', 1)), ("rivers", Field::new(0x4, b'B', 1)),
        ("territory", Field::new(0x5, b'B', 1)), ("unknown_06", Field::new(0x6, b'h', 1)),
        ("resource", Field::new(0x8, b'i', 1)), ("unit", Field::new(0xC, b'i', 1)),
        ("art", Field::new(0x10, b'i', 1)), ("old_flags", Field::new(0x14, b'I', 1)),
        ("barbarian_tribe", Field::new(0x18, b'h', 1)), ("city", Field::new(0x1A, b'h', 1)),
        ("building", Field::new(0x1C, b'h', 1)), ("landmass", Field::new(0x1E, b'h', 1)),
        ("version", Field::new(0x20, b'b', 1)), ("unknown_21", Field::new(0x21, b'B', 1)),
        ("unknown_22", Field::new(0x22, b'h', 1)), ("unknown_24", Field::new(0x24, b'i', 1)),
        ("flags", Field::new(0x28, b'I', 3)), ("unknown_34", Field::new(0x34, b'i', 1)),
        ("unknown_38", Field::new(0x38, b'i', 1)), ("io", Field::new(0x3C, b'I', 7)),
        ("explored", Field::new(0x58, b'I', 1)), ("visible", Field::new(0x5C, b'I', 3)),
        ("unknown_68", Field::new(0x68, b'I', 1)), ("city_area", Field::new(0x6C, b'h', 1)),
        ("connected_city", Field::new(0x6E, b'h', 0x20)), ("seen_overlays", Field::new(0xAE, b'B', 0x20)),
        ("visible_by_recon", Field::new(0xD0, b'I', 1)), ("radar_cover", Field::new(0xD4, b'I', 1)),
        ("effect", Field::new(0xD8, b'I', 1)),
    ],
};
pub const TILE_IO: i64 = TILE.offset("io", 0);
/// The tile's records: the first field and the bytes of each block (map.h).
pub const TILE_BLOCKS: [(i64, i64); 4] = [(0x04, 0x24), (0x28, 0x0C), (0x34, 0x04), (0x58, 0x80)];
pub const TILE_FOURCC: i64 = fourcc(b"TILE");

// A city's id list (civ3/include/civ3/game/id_list.h), and a city
// (civ3/include/civ3/game/city.h), with its parts as dwords: each starts with
// its DataIO, whose vtable the record functions call through.
pub const ID_LIST: Struct = Struct {
    name: "IdList",
    size: 0x18,
    fields: &[
        ("vtable", Field::new(0x0, b'I', 1)), ("slots", Field::new(0x4, b'I', 1)),
        ("free_head", Field::new(0x8, b'i', 1)), ("free_count", Field::new(0xC, b'i', 1)),
        ("last", Field::new(0x10, b'i', 1)), ("capacity", Field::new(0x14, b'i', 1)),
    ],
};
pub const CITY: Struct = Struct {
    name: "City",
    size: 0x544,
    fields: &[
        ("io", Field::new(0x0, b'I', 7)), ("item_vtable", Field::new(0x1C, b'I', 1)),
        ("id", Field::new(0x20, b'i', 1)), ("animation_id", Field::new(0xA4, b'i', 1)),
        ("buildings", Field::new(0xA8, b'I', 9)), ("citizens", Field::new(0xDC, b'I', 6)),
        ("population", Field::new(0x118, b'I', 7)), ("population_size", Field::new(0x138, b'i', 1)),
        ("improvements", Field::new(0x274, b'I', 0x11)), ("founded", Field::new(0x2FC, b'I', 0x1C)),
        ("record_version", Field::new(0x370, b'i', 1)), ("timer_count", Field::new(0x374, b'i', 1)),
        ("timers", Field::new(0x37C, b'I', 1)), ("timers_last", Field::new(0x380, b'I', 1)),
        ("timers_end", Field::new(0x384, b'I', 1)), ("ctpg", Field::new(0x388, b'I', 12)),
    ],
};
pub const CITY_PARTS: [&str; 5] = ["population", "buildings", "improvements", "founded", "ctpg"];
pub const CITY_FOURCC: i64 = fourcc(b"CITY");
/// The CITY records of the city's own blocks before its parts (city.cpp).
pub const CITY_HEAD_BLOCKS: [i64; 5] = [0x88, 0x10, 0x24, 0xA4, 0x94];
/// A city's citizen's record, and where its index is in it.
pub const CITY_CITIZEN_RECORD: i64 = 0x12C;
pub const CITY_CITIZEN_INDEX: i64 = 0x138 - 0x20;

// The scenario's GOVT and RACE records (civ3/include/civ3/game/biq/), with the
// lists that biq.py gives them.
pub const GOVERNMENT: Struct = Struct {
    name: "Government",
    size: 0x1E8,
    fields: &[
        ("vtable", Field::new(0x0, b'I', 1)), ("relations_borrowed", Field::new(0x4, b'I', 1)),
        ("unread", Field::new(0x8, b'I', 1)), ("is_default", Field::new(0xC, b'i', 1)),
        ("is_transition", Field::new(0x10, b'i', 1)), ("requires_maintenance", Field::new(0x14, b'i', 1)),
        ("unknown_18", Field::new(0x18, b'i', 1)), ("tile_penalty", Field::new(0x1C, b'i', 1)),
        ("trade_bonus", Field::new(0x20, b'i', 1)), ("xenophobic", Field::new(0x24, b'i', 1)),
        ("force_resettlement", Field::new(0x28, b'i', 1)), ("name", Field::new(0x2C, b'B', 0x40)),
        ("civilopedia", Field::new(0x6C, b'B', 0x20)), ("ruler_titles", Field::new(0x8C, b'B', 0x100)),
        ("corruption", Field::new(0x18C, b'i', 1)), ("immune_to", Field::new(0x190, b'i', 1)),
        ("diplomat_level", Field::new(0x194, b'i', 1)), ("spy_level", Field::new(0x198, b'i', 1)),
        ("relations", Field::new(0x19C, b'I', 1)), ("hurrying", Field::new(0x1A0, b'i', 1)),
        ("assimilation", Field::new(0x1A4, b'i', 1)), ("draft_limit", Field::new(0x1A8, b'i', 1)),
        ("military_police_limit", Field::new(0x1AC, b'i', 1)), ("relation_count", Field::new(0x1B0, b'i', 1)),
        ("ruler_title_pairs", Field::new(0x1B4, b'i', 1)), ("required_tech", Field::new(0x1B8, b'i', 1)),
        ("rate_cap", Field::new(0x1BC, b'i', 1)), ("worker_rate", Field::new(0x1C0, b'i', 1)),
        ("unknown_1c4", Field::new(0x1C4, b'i', 3)), ("free_units", Field::new(0x1D0, b'i', 5)),
        ("war_weariness", Field::new(0x1E4, b'i', 1)),
    ],
};
pub const GOVERNMENT_RELATION: i64 = 0x0C;
pub const CIVILIZATION: Struct = Struct {
    name: "Civilization",
    size: 0x974,
    fields: &[
        ("vtable", Field::new(0x0, b'I', 1)), ("city_names_borrowed", Field::new(0x4, b'I', 1)),
        ("military_leaders_borrowed", Field::new(0x8, b'I', 1)),
        ("scientific_leaders_borrowed", Field::new(0xC, b'I', 1)), ("unread", Field::new(0x10, b'I', 1)),
        ("city_names", Field::new(0x14, b'I', 1)), ("military_leaders", Field::new(0x18, b'I', 1)),
        ("leader_name", Field::new(0x1C, b'B', 0x20)), ("leader_title", Field::new(0x3C, b'B', 0x18)),
        ("civilopedia", Field::new(0x54, b'B', 0x20)), ("adjective", Field::new(0x74, b'B', 0x28)),
        ("name", Field::new(0x9C, b'B', 0x28)), ("noun", Field::new(0xC4, b'B', 0x28)),
        ("forward_animations", Field::new(0xEC, b'B', 0x410)),
        ("reverse_animations", Field::new(0x4FC, b'B', 0x410)), ("culture_group", Field::new(0x90C, b'i', 1)),
        ("leader_gender", Field::new(0x910, b'i', 1)), ("gender", Field::new(0x914, b'i', 1)),
        ("aggression", Field::new(0x918, b'i', 1)), ("id", Field::new(0x91C, b'i', 1)),
        ("shunned_government", Field::new(0x920, b'i', 1)),
        ("favourite_government", Field::new(0x924, b'i', 1)), ("city_name_count", Field::new(0x928, b'i', 1)),
        ("military_leader_count", Field::new(0x92C, b'i', 1)), ("default_colour", Field::new(0x930, b'i', 1)),
        ("unique_colour", Field::new(0x934, b'i', 1)), ("free_techs", Field::new(0x938, b'i', 4)),
        ("traits", Field::new(0x948, b'I', 1)), ("governor_settings", Field::new(0x94C, b'I', 1)),
        ("build_never", Field::new(0x950, b'I', 1)), ("build_often", Field::new(0x954, b'I', 1)),
        ("plurality", Field::new(0x958, b'i', 1)), ("king_unit", Field::new(0x95C, b'i', 1)),
        ("flavours", Field::new(0x960, b'I', 1)), ("format", Field::new(0x964, b'i', 1)),
        ("diplomacy_text", Field::new(0x968, b'i', 1)),
        ("scientific_leader_count", Field::new(0x96C, b'i', 1)),
        ("scientific_leaders", Field::new(0x970, b'I', 1)),
    ],
};
/// A civilization's lists of names: its pointer, borrowed flag and count, and
/// the bytes of a name.
pub const CIVILIZATION_LISTS: [(&str, &str, &str, i64); 3] = [
    ("city_names", "city_names_borrowed", "city_name_count", 24),
    ("military_leaders", "military_leaders_borrowed", "military_leader_count", 32),
    ("scientific_leaders", "scientific_leaders_borrowed", "scientific_leader_count", 32),
];

/// An object of random bytes, with dwords of 0 and -1 now and then, as pointers
/// and ids are in the game: those are set, the rest is the driver's fill, which
/// seldom gives either. `size` is the `Struct`'s.
pub fn random_object(rng: &mut Random, size: i64) -> Sparse {
    let mut data = Sparse::new(size as usize);
    for o in (0..(size - 3).max(0) as usize).step_by(4) {
        let r = rng.random();
        if r < 0.2 {
            data.put_u32(o, if r < 0.1 { 0 } else { M32 });
        }
    }
    data
}

// A player (civ3/include/civ3/game/player.h), with its DataIO at `io`; the
// lists are TRIPLE_LIST each, the culture and espionage DataIOs with fields
// after them.
pub const PLAYER: Struct = Struct {
    name: "Player",
    size: 0x20E4,
    fields: &[
        ("io", Field::new(0x0, b'I', 7)), ("id", Field::new(0x1C, b'i', 1)),
        ("government", Field::new(0xA0, b'i', 1)), ("tiles_discovered", Field::new(0xA8, b'i', 1)),
        ("landmass_count", Field::new(0x19C, b'i', 1)), ("arrays_allocated", Field::new(0x11B4, b'B', 1)),
        ("record_version", Field::new(0x15B0, b'i', 1)), ("building_counts", Field::new(0x15DC, b'I', 1)),
        ("unknown_15e0", Field::new(0x15E0, b'I', 1)), ("unknown_15e4", Field::new(0x15E4, b'I', 1)),
        ("unknown_15e8", Field::new(0x15E8, b'I', 1)), ("unknown_15ec", Field::new(0x15EC, b'I', 1)),
        ("unit_type_counts", Field::new(0x15F0, b'I', 1)), ("unknown_15f4", Field::new(0x15F4, b'I', 1)),
        ("unknown_15f8", Field::new(0x15F8, b'I', 1)), ("spaceship_parts", Field::new(0x15FC, b'I', 1)),
        ("unknown_1600", Field::new(0x1600, b'I', 1)), ("unknown_1604", Field::new(0x1604, b'I', 1)),
        ("unknown_1608", Field::new(0x1608, b'I', 1)), ("unknown_160c", Field::new(0x160C, b'I', 1)),
        ("cities_on_landmass", Field::new(0x1610, b'I', 1)), ("unknown_1614", Field::new(0x1614, b'I', 1)),
        ("unknown_1618", Field::new(0x1618, b'I', 1)), ("lists", Field::new(0x161C, b'I', 0x80)),
        ("culture", Field::new(0x181C, b'I', 11)), ("espionage", Field::new(0x1848, b'I', 0x1E)),
        ("ring_start", Field::new(0x18C8, b'i', 1)), ("ring_count", Field::new(0x18CC, b'i', 1)),
        ("ring_items", Field::new(0x18D0, b'i', 0x100)), ("lists_1cd0", Field::new(0x1CD0, b'I', 0x80)),
        ("lists_1ed0", Field::new(0x1ED0, b'I', 0x80)), ("at_war", Field::new(0xD30, b'B', 0x20)),
    ],
};
/// The DataIOs of its records after the block: the culture's and the two
/// espionages'.
pub const PLAYER_RECORDS: [i64; 3] = [0x181C, 0x1848, 0x1884];
/// A TripleList: vtable, count, head and tail; its nodes, of a vtable, three
/// items, next and prev.
pub const TRIPLE_LIST: i64 = 0x10;
pub const TRIPLE_NODE: i64 = 0x18;
pub const PLAYER_FOURCC: i64 = fourcc(b"LEAD");

/// The slots of a world's tiles' vtable whose methods the tests copy from the
/// game (overrides.toml names them: get_unit is dataio_size's code), by their
/// guests' labels: what the AI's release of an escort asks
/// (unit_escort_released, a city's defenders wanted too: ai_production.cpp), the
/// workers' automation (ai_workers.cpp), the map's renderer draws by
/// (map_renderer.cpp) and a volcano's lava's counter, which the climate's
/// eruptions keep. The others hold random words, so that a call through one of
/// them fails.
pub const TILE_WORLD_SLOTS: [(i64, &str); 38] = [
    (0xB8, "copy:tile_get_landmass"), (0x1C, "copy:tile_has_camp"), (0xB4, "copy:tile_get_city"),
    (0x8C, "copy:tile_is_water"), (0xA0, "copy:dataio_size"), (0x64, "copy:tile_base_has_road"),
    (0x98, "copy:tile_get_territory"), (0x34, "copy:tile_has_fortress"), (0x38, "copy:tile_has_barricade"),
    (0x5C, "copy:tile_base_has_railroad"), (0x94, "copy:tile_get_rivers"), (0x78, "copy:tile_is_landmark"),
    (0xAC, "copy:tile_get_features"), (0x3C, "copy:tile_has_goody_hut"), (0x84, "copy:tile_has_radar"),
    (0x18, "copy:tile_has_airfield"), (0x4C, "copy:tile_has_outpost"), (0xBC, "copy:tile_get_building"),
    (0x9C, "copy:tile_get_resource"), (0x88, "copy:tile_has_unknown_22"), (0xC0, "copy:tile_get_unknown_22"),
    (0xB0, "copy:tile_get_barbarian_tribe"), (0xC4, "copy:tile_base_terrain"),
    (0x50, "copy:tile_has_pollution"), (0x54, "copy:tile_has_craters"),
    (0x58, "copy:tile_has_pollution_or_craters"), (0x00, "copy:tile_terrain_flags"),
    (0x44, "copy:tile_has_irrigation"), (0x48, "copy:tile_has_mine"), (0x60, "copy:tile_has_river"),
    (0x6C, "copy:tile_has_feature_16"), (0x20, "copy:tile_is_chokepoint"), (0x30, "copy:tile_is_pine_forest"),
    (0x74, "copy:tile_is_snowcapped"), (0x90, "copy:tile_get_unknown_24"), (0xA4, "copy:tile_get_art"),
    (0xFC, "copy:tile_get_unknown_34"), (0x100, "copy:tile_set_unknown_34"),
];
/// get_overlays's, which the guest tile_overlays answers as the tile's own does.
pub const TILE_OVERLAYS_SLOT: i64 = 0xA8;
// has_building, city_owner and building_owner: the guests
// tile_has_building_guest, tile_city_owner_guest and tile_building_owner_guest.
pub const TILE_HAS_BUILDING_SLOT: i64 = 0x68;
pub const TILE_CITY_OWNER_SLOT: i64 = 0x114;
pub const TILE_BUILDING_OWNER_SLOT: i64 = 0x118;
/// terrain_type's, which is_water calls: the guest tile_terrain_type.
pub const TILE_TERRAIN_TYPE_SLOT: i64 = 0xC8;
// set_flags and clear_flags: the callback thiscall4; the setters of the
// building, the camp's tribe, the resource, the landmark, unknown_24 and the
// city: thiscall1; the terrain a job changes it to: thiscall0; and
// set_terrain_at: the guest tile_set_terrain.
pub const TILE_SET_FLAGS_SLOT: i64 = 0xE0;
pub const TILE_CLEAR_FLAGS_SLOT: i64 = 0xCC;
pub const TILE_SETTER_SLOTS: [i64; 6] = [0xF8, 0xDC, 0xEC, 0x7C, 0xF0, 0xE4];
pub const TILE_TERRAIN_RULE_SLOT: i64 = 0x11C;
pub const TILE_SET_TERRAIN_SLOT: i64 = 0x128;
/// terrain_rule_74, the terrain that global warming turns a tile into (one of
/// the first 11, or none): the guest tile_terrain_rule too.
pub const TILE_TERRAIN_RULE_74_SLOT: i64 = 0x120;
/// The vtable's slots (map.h's Tile::slot_count).
pub const TILE_SLOTS: i64 = 0x134 / 4;
/// The most distinct tiles of a world's map, which its tiles point to.
pub const TILE_POOL: i64 = 12;

// The 14 terrains (map.h's Map::Terrain), each on the base that set_terrain_at
// gives it: desert to tundra and the three waters their own, a flood plain
// desert, a forest a land base other than desert, and hills, mountains, jungle,
// marsh and volcano grassland.
pub const TERRAINS: i64 = 14;
/// The tile record's version that the reset gives (map.h's Tile::current_version).
pub const TILE_VERSION: i64 = 6;
pub const DESERT: i64 = 0;
pub const GRASSLAND: i64 = 2;
pub const FLOOD_PLAIN: i64 = 4;
pub const MOUNTAINS: i64 = 6;
pub const FOREST: i64 = 7;
pub const VOLCANO: i64 = 10;

/// Each of 32 players with a chance of `share`, or now and then any.
#[inline]
fn players_share(rng: &mut Random, share: f64) -> i64 {
    if rng.random() < 0.8 {
        let mut v = 0;
        for p in 0..32 {
            if rng.random() < share {
                v |= 1 << p;
            }
        }
        v
    } else {
        rng.getrandbits(32)
    }
}

/// A tile of a small world: on one of two landmasses, of one of the 14 terrains
/// on its base, its overlays (a barbarian camp now and then), mostly no building,
/// and what each player has explored and sees of it, as bits of a few players;
/// no resource, unit, camp's tribe, city or city area nor unknown_22 (-1), which
/// the worlds that have them give their tiles (an id here would be one of none
/// the world has); its features random, and the rest the reset's.
pub fn world_tile(rng: &mut Random, vtable: i64) -> Sparse {
    const VTABLE: Field = TILE.f("vtable");
    const FLAGS: Field = TILE.f("flags");
    const VISIBLE: Field = TILE.f("visible");
    const SEEN_OVERLAYS: Field = TILE.f("seen_overlays");
    const CONNECTED_CITY: Field = TILE.f("connected_city");
    const NONE_FIELDS: [Field; 6] = [
        TILE.f("resource"), TILE.f("unit"), TILE.f("barbarian_tribe"), TILE.f("city_area"), TILE.f("city"),
        TILE.f("unknown_22"),
    ];
    const ZERO_FIELDS: [Field; 9] = [
        TILE.f("territory"), TILE.f("art"), TILE.f("old_flags"), TILE.f("unknown_24"), TILE.f("unknown_34"),
        TILE.f("unknown_38"), TILE.f("unknown_68"), TILE.f("radar_cover"), TILE.f("effect"),
    ];
    let mut data = Sparse::new(TILE.size as usize);
    VTABLE.set(&mut data, vtable);
    for f in NONE_FIELDS {
        f.set(&mut data, -1);
    }
    // What the tile's reset gives the rest (civ3/game/tile.cpp, reset): no
    // territory, art, old flags or effect, the record's version, its
    // unknown_24, _34, _38 and _68 0, no radar cover nor connected cities; and
    // a few rivers now and then, a bit per side.
    for f in ZERO_FIELDS {
        f.set(&mut data, 0);
    }
    const { TILE.f("version") }.set(&mut data, TILE_VERSION);
    data.put(CONNECTED_CITY.off as usize, &[0xFF; 64]);
    let rivers = if rng.random() < 0.7 { 0 } else { rng.choice(&[1, 2, 4, 8, 0x10, 0x20, 0x40, 0x80, 3, 0x88]) };
    const { TILE.f("rivers") }.set(&mut data, rivers);
    let terrain = rng.randrange_to(TERRAINS);
    let base = if !(FLOOD_PLAIN..=VOLCANO).contains(&terrain) {
        terrain
    } else if terrain == FLOOD_PLAIN {
        DESERT
    } else if terrain == FOREST {
        rng.choice(&[1, 2, 3])
    } else {
        GRASSLAND
    };
    FLAGS.set_at(&mut data, rng.getrandbits(32) & !0xFF00 | terrain << 12 | base << 8, 1);
    // Its features, bits 15 to 31 (map.h's Tile::features: rivers, landmarks,
    // pine forests, chokepoints...), a few of them, as a map's tiles have; not
    // bit 17, a city's area's (ai_city_sites.cpp), as it is no city's.
    let mut features = 0;
    for b in 15..32 {
        if b != 17 && rng.random() < 0.08 {
            features |= 1i64 << b;
        }
    }
    FLAGS.set_at(&mut data, features, 2);
    const { TILE.f("landmass") }.set(&mut data, rng.choice(&[0, 0, 0, 1]));
    // And no building mostly, else one of a few.
    let building = if rng.random() < 0.6 { -1 } else { rng.randrange_to(8) };
    const { TILE.f("building") }.set(&mut data, building);
    // Mostly explored, now and then in sight.
    let explored = players_share(rng, 0.7);
    const { TILE.f("explored") }.set(&mut data, explored);
    let recon = players_share(rng, 0.2);
    const { TILE.f("visible_by_recon") }.set(&mut data, recon);
    for k in 0..3 {
        let v = if rng.random() < 0.5 { players_share(rng, 0.2) } else { 0 };
        VISIBLE.set_at(&mut data, v, k);
    }
    let overlays = rng.getrandbits(32) & !0x80;
    let camp = if rng.random() < 0.5 { 0x80 } else { 0 };
    FLAGS.set_at(&mut data, overlays | camp, 0);
    for p in 0..32 {
        let bits = rng.getrandbits(8) & !0x80;
        let camp = if rng.random() < 0.5 { 0x80 } else { 0 };
        SEEN_OVERLAYS.set_at(&mut data, bits | camp, p);
    }
    data
}

/// Small ids or none.
#[inline]
fn small(rng: &mut Random, n: i64) -> i64 {
    if rng.random() < 0.4 { -1 } else { rng.randrange_to(n) }
}

/// Each of the 32 bits with a chance of 0.15, or now and then any.
#[inline]
fn method_bits(rng: &mut Random) -> i64 {
    if rng.random() < 0.8 {
        let mut v = 0;
        for b in 0..32 {
            if rng.random() < 0.15 {
                v |= 1i64 << b;
            }
        }
        v
    } else {
        rng.getrandbits(32)
    }
}

/// Each of a few players with a chance of 0.3, or now and then any.
#[inline]
fn method_players(rng: &mut Random) -> i64 {
    if rng.random() < 0.8 {
        let mut v = 0;
        for p in 0..8 {
            if rng.random() < 0.3 {
                v |= 1i64 << p;
            }
        }
        v
    } else {
        rng.getrandbits(32)
    }
}

/// A tile for its methods' tests, its fields but the vtable and DataIO (the
/// driver's fill) mostly as the game has them: a record version around the stages
/// (2 to 4) and today's, small ids or none (-1), a terrain type and base of the 14
/// (or the 15th, any, now and then), few rivers, overlays and features, and what a
/// few players see and last saw of it.
pub fn method_tile(rng: &mut Random) -> Sparse {
    const FLAGS: Field = TILE.f("flags");
    const VISIBLE: Field = TILE.f("visible");
    const CONNECTED_CITY: Field = TILE.f("connected_city");
    const SEEN_OVERLAYS: Field = TILE.f("seen_overlays");
    const SMALL_FIELDS: [Field; 6] = [
        TILE.f("barbarian_tribe"), TILE.f("city"), TILE.f("building"), TILE.f("landmass"), TILE.f("unknown_22"),
        TILE.f("city_area"),
    ];
    const ZERO_FIELDS: [Field; 5] = [
        TILE.f("unknown_06"), TILE.f("unknown_21"), TILE.f("unknown_38"), TILE.f("unknown_68"), TILE.f("effect"),
    ];
    let mut data = Sparse::new(TILE.size as usize);
    const { TILE.f("version") }.set(&mut data, rng.randrange(-1, 8));
    for f in SMALL_FIELDS {
        f.set(&mut data, small(rng, 8));
    }
    const { TILE.f("unknown_24") }.set(&mut data, rng.choice(&[0, 0, 1]));
    // And the other fields of its BIQ record, which the TILE writer writes: a
    // resource (none mostly), its art and unknown_34.
    let resource = if rng.random() < 0.7 { -1 } else { rng.randrange_to(8) };
    const { TILE.f("resource") }.set(&mut data, resource);
    const { TILE.f("art") }.set(&mut data, rng.randrange_to(8));
    const { TILE.f("unknown_34") }.set(&mut data, rng.choice(&[0, 0, 0, 1]));
    const { TILE.f("rivers") }.set(&mut data, rng.choice(&[0, 0, 1, 2, 3, 0x88]));
    // None, else a player's (invariants.tile).
    let any = rng.randrange_to(32);
    const { TILE.f("territory") }.set(&mut data, rng.choice(&[0, 0, 1, 2, any]));
    let kind = rng.randrange_to(15);
    let terrain = kind << 12 | rng.randrange_to(15) << 8;
    let more = if rng.random() < 0.3 { rng.getrandbits(32) & !0xFF00 } else { 0 };
    FLAGS.set_at(&mut data, terrain | more, 1);
    let bits = method_bits(rng);
    FLAGS.set_at(&mut data, bits, 0);
    // Mountains are snow-capped (bit 20) now and then, which no other terrain is.
    let snow = if terrain >> 12 == MOUNTAINS && rng.random() < 0.5 { 1 << 20 } else { 0 };
    let bits = method_bits(rng);
    FLAGS.set_at(&mut data, bits | snow, 2);
    let old = if rng.random() < 0.8 { 0 } else { rng.getrandbits(32) };
    const { TILE.f("old_flags") }.set(&mut data, old);
    for k in 0..3 {
        let v = if rng.random() < 0.5 { method_players(rng) } else { 0 };
        VISIBLE.set_at(&mut data, v, k);
    }
    let v = if rng.random() < 0.5 { method_players(rng) } else { 0 };
    const { TILE.f("visible_by_recon") }.set(&mut data, v);
    // The rest as a game's tile has it: who explored it and has radar over it, a
    // unit on it or none, the cities it connects to, mostly none, and the
    // overlays each player last saw there (bit 7, a camp's, now and then); no
    // effect, and the fields that the reset clears 0.
    let v = method_players(rng);
    const { TILE.f("explored") }.set(&mut data, v);
    let v = if rng.random() < 0.2 { method_players(rng) } else { 0 };
    const { TILE.f("radar_cover") }.set(&mut data, v);
    const { TILE.f("unit") }.set(&mut data, small(rng, 8));
    for k in 0..32 {
        let c = if rng.random() < 0.9 { -1 } else { rng.randrange_to(8) };
        CONNECTED_CITY.set_at(&mut data, c, k);
        let mut seen = 0;
        for b in 0..8 {
            if rng.random() < 0.15 {
                seen |= 1 << b;
            }
        }
        SEEN_OVERLAYS.set_at(&mut data, seen, k);
    }
    for f in ZERO_FIELDS {
        f.set(&mut data, 0);
    }
    data
}

/// A player: its index (0, 1 or 31 among the edge cases, mostly one of the first
/// four), its tiles explored and its wars, mostly 0 or 1; the rest the driver's
/// fill.
pub fn player_object(rng: &mut Random, edge: Option<usize>) -> Sparse {
    const AT_WAR: Field = PLAYER.f("at_war");
    let mut data = Sparse::new(PLAYER.size as usize);
    let r = rng.random();
    let index = match edge {
        Some(e) => [0, 1, 31][e],
        None if r < 0.6 => rng.randrange_to(4),
        None => rng.randrange_to(32),
    };
    const { PLAYER.f("id") }.set(&mut data, index);
    // The tiles explored, now and then one short of a count at which the main
    // screen's player's advisor closes.
    let tiles = if rng.random() < 0.3 { rng.choice(&[34, 54, 74]) } else { rng.randrange_to(200) };
    const { PLAYER.f("tiles_discovered") }.set(&mut data, tiles);
    // At war with others only (invariants.relations), a bool as the game keeps it.
    for k in 0..32 {
        let v = if k == index { 0 } else { rng.choice(&[0, 1, 1]) };
        AT_WAR.set_at(&mut data, v, k);
    }
    data
}

// A unit (civ3/include/civ3/game/unit.h): the fields its record functions use,
// with its DataIO at 0 and its escorters' (IDLS) at `escorters`.
pub const UNIT: Struct = Struct {
    name: "Unit",
    size: 0x404,
    fields: &[
        ("io", Field::new(0x0, b'I', 7)), ("item_vtable", Field::new(0x1C, b'I', 1)),
        ("id", Field::new(0x20, b'i', 1)), ("escortee", Field::new(0x1C4, b'i', 1)),
        ("old_escorter", Field::new(0x1D8, b'i', 1)), ("unknown_1ed", Field::new(0x1ED, b'B', 1)),
        ("record_version", Field::new(0x1F0, b'i', 1)), ("leader_kind", Field::new(0x1F4, b'i', 1)),
        ("escorters", Field::new(0x1F8, b'I', 7)), ("escorters_unknown_1c", Field::new(0x214, b'i', 1)),
        ("escorters_count", Field::new(0x218, b'i', 1)), ("escorters_first", Field::new(0x220, b'I', 1)),
        ("escorters_last", Field::new(0x224, b'I', 1)), ("escorters_end", Field::new(0x228, b'I', 1)),
        ("animation", Field::new(0x27C, b'I', 1)),
    ],
};
pub const UNIT_ESCORTERS: i64 = UNIT.offset("escorters", 0);
/// What a spawned unit holds in the game's fields that its constructors and
/// `init` set, as (offset, bytes, value): where a generator gives nothing else, a
/// unit has these, not random bytes. Its id, place, owner, race, tribe, type and
/// experience are the spawn's, which each generator picks.
pub const UNIT_INIT: [(i64, i64, i64); 50] = [
    (0x2C, 4, -1), (0x30, 4, -1), // previous_x, previous_y
    (0x48, 4, 0), (0x4C, 4, 0), (0x50, 4, 0), (0x54, 4, 0), (0x58, 4, -1), // status to job
    (0x5C, 1, 0), (0x5D, 1, 0), (0x60, 4, -1), (0x64, 4, 0), (0x68, 1, 0), // selected to automated
    (0x6C, 4, -1), (0x70, 4, -1), (0x74, 1, 0), // recon_x, recon_y, the name (empty)
    (0xB0, 4, -1), (0xB4, 4, -1), (0xB8, 4, -1), (0xBC, 4, -1),
    (0x1C0, 4, 0), (0x1C4, 4, -1), (0x1C8, 4, -1), (0x1D0, 4, -1), (0x1D4, 4, 0), (0x1D8, 4, -1),
    (0x1DC, 1, 0), (0x1E0, 4, -1), (0x1E4, 4, -1), (0x1E8, 1, 0), (0x1EA, 2, -1), (0x1EC, 1, -1),
    (0x1ED, 1, 0), (0x1F0, 4, 2), (0x1F4, 4, 0), // unknown_1ed, record_version, leader_kind
    (0x22C, 4, 0), (0x230, 4, -1), (0x234, 4, 0), (0x238, 4, 0), (0x23C, 4, 0), (0x240, 4, 0),
    (0x244, 1, 0), (0x248, 4, -1), (0x24C, 1, 0), (0x24D, 1, 0), (0x24E, 1, 0), (0x24F, 1, 0),
    (0x250, 1, 0), (0x254, 4, -1), (0x258, 1, 1), (0x259, 1, 0),
];

/// Writes UNIT_INIT's fields into a unit's bytes.
pub fn unit_init(data: &mut Sparse) {
    let n = data.len() as i64;
    unit_init_sized(data, n);
}

/// UNIT_INIT's fields in a unit's first `size` bytes (a generator's unit can be
/// shorter than the game's).
pub fn unit_init_sized(data: &mut Sparse, size: i64) {
    for (off, width, v) in UNIT_INIT {
        if off + width <= size {
            data.put_le(off as usize, v, width as usize);
        }
    }
}

/// UNIT_INIT's fields in a unit's first `size` bytes, of a bytearray.
pub fn unit_init_bytes(data: &mut [u8], size: i64) {
    for (off, width, v) in UNIT_INIT {
        if off + width <= size {
            put_le(data, off, v, width as usize);
        }
    }
}

pub const UNIT_OWNER: i64 = 0x34;
pub const UNIT_FOURCC: i64 = fourcc(b"UNIT");
/// The UNIT record of today: its first field and its bytes; the older formats'
/// blocks are 0x1ce, 0x1cd and 0x74 bytes.
pub const UNIT_RECORD: (i64, i64) = (0x20, 0x1D8);
/// What a unit's escorters' vector holds (UNIT_EDGES).
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum Escorters {
    None,
    Free,
    Ids,
    Empty,
}
/// The edge units: the record's version, and the escorters' ids: none (no
/// vector), the ten free slots of a reset, some ids of units and of none, and an
/// empty vector. Few enough that the edge states reach every save format
/// (save_major) after them. Random units also have vectors whose last is below
/// their first now and then, which the read takes for a huge size.
pub const UNIT_EDGES: [(i64, Escorters); 7] = [
    (2, Escorters::None), (2, Escorters::Free), (2, Escorters::Ids), (2, Escorters::Empty), (1, Escorters::Ids),
    (0, Escorters::Ids), (-1, Escorters::Ids),
];
/// The unit list's slots that its places of the escorters, which the read lets
/// go, can use: the tests give it a table of 0x80 bytes.
pub const UNIT_LIST_SLOTS: i64 = 0x80 / 8;
/// What an escorter in the unit list holds (escorter_objects): its id and the id
/// of the unit it escorts.
pub const ESCORTER_SIZE: i64 = UNIT.offset("escortee", 0) + 4;
/// The edge records: the size of the block, the record's version in it, and
/// whether its FOURCC is another.
pub const UNIT_RECORD_EDGES: [(i64, i64, bool); 9] = [
    (0x1D8, 2, false), (0x1CE, 2, false), (0x1CD, 2, false), (0x74, 2, false), (0x1D7, 2, false), (0x1D9, 2, false),
    (0, 2, false), (0x1D8, 1, false), (0x1D8, 2, true),
];
/// Room after a record for what the oldest formats copy without a header.
pub const UNIT_RECORD_ROOM: i64 = 0x200;

/// Puts `unit` in the unit list whose slots are at `slots` (none if 0) and whose
/// last is `last`, and escorters at some of the ids `ids` (its escorters' vector)
/// that the list has: objects with an id and the id of the unit they escort,
/// mostly `unit`'s; without `listed`, the slots only, all free. As in every list
/// by id, an object's id is its slot (invariants.id_list).
#[allow(clippy::too_many_arguments)]
pub fn escorter_objects(
    rng: &mut Random,
    lay: &mut Layout,
    st: &mut State,
    unit: i64,
    ids: &[i64],
    slots: i64,
    last: i64,
    listed: bool,
) -> Result<(), GenError> {
    let usable = UNIT_LIST_SLOTS.min(if last < 0x80000000 { last + 1 } else { 0 });
    if slots == 0 || usable <= 0 {
        return Ok(());
    }
    // The slots up to the list's last are each free or an object's.
    for k in 0..usable {
        st.write_packed(slots + 8 * k, "<iI", &[-1, 0]);
    }
    if !listed {
        return Ok(());
    }
    let own = rng.randrange_to(usable);
    st.write_packed(slots + 8 * own, "<iI", &[-1, unit + const { UNIT.offset("item_vtable", 0) }]);
    st.write_le(unit + const { UNIT.offset("id", 0) }, own, 4);
    // Those of its ids that the list has, each once and in order: a set of few.
    let mut chosen = 0u32;
    for x in ids {
        if (0..usable).contains(x) && *x != own {
            chosen |= 1 << x;
        }
    }
    for k in 0..usable {
        if chosen >> k & 1 == 0 {
            continue;
        }
        if rng.random() < 0.25 {
            continue;
        }
        let escortee = if rng.random() < 0.8 {
            own
        } else {
            let any = rng.randrange(-1, 18);
            rng.choice(&[-1, k, any])
        };
        let esc = lay.place(rng, ESCORTER_SIZE, 0)?;
        // A Sparse of these two, as the runs of its bytes come.
        st.write32(esc + const { UNIT.offset("id", 0) }, k);
        st.write32(esc + const { UNIT.offset("escortee", 0) }, escortee);
        st.write_packed(slots + 8 * k, "<iI", &[-1, esc + const { UNIT.offset("item_vtable", 0) }]);
    }
    Ok(())
}

/// The ids in a unit's escorters: free slots (-1), ids of units the tester's unit
/// list has or lacks, and others.
pub fn escorter_ids(rng: &mut Random, kind: Escorters) -> Vec<i64> {
    match kind {
        Escorters::Free => vec![-1; 10],
        Escorters::Empty => Vec::new(),
        _ => {
            let n = rng.choice(&[1, 2, 5, 10, 10, 12]);
            (0..n)
                .map(|_| {
                    let (a, b) = (rng.randrange_to(18), rng.randrange_to(18));
                    rng.choice(&[-1, -1, -1, a, b, -2, 0x7FFFFFFF])
                })
                .collect()
        }
    }
}

/// A spawned unit's fields as (offset, value): an id, a tile, a player as its
/// owner (invariants.unit_record) and a civilization's race, no tribe, a type and
/// a level of experience.
#[inline]
fn spawn_fields(rng: &mut Random) -> [(i64, i64); 8] {
    let owner = rng.randrange_to(32);
    [
        (0x20, rng.randrange_to(64)),
        (0x24, rng.randrange_to(100)),
        (0x28, rng.randrange_to(100)),
        (UNIT_OWNER, owner),
        (0x38, rng.randrange_to(32)),
        (0x3C, if owner != 0 { -1 } else { 0x4B }),
        (0x40, rng.randrange_to(16)),
        (0x44, rng.randrange_to(4)),
    ]
}

/// A unit of random bytes, its escorters' vtable `vtable` (words), its escorters'
/// ids in a vector of their own; and its records for each of `record_edges`
/// (UNIT_RECORD_EDGES, or random ones), each with room after it. With `unit_list`,
/// the slots and last of the test's unit list, the unit is in the list most of the
/// time, with escorters of its own at ids its vector has (escorter_objects).
pub fn unit_object(
    rng: &mut Random,
    lay: &mut Layout,
    st: &mut State,
    vtable: &[i64],
    edge: Option<usize>,
    record_edges: &[Option<usize>],
    unit_list: Option<(i64, i64)>,
) -> Result<(i64, Vec<i64>), GenError> {
    const VERSION: Field = UNIT.f("record_version");
    let mut data = random_object(rng, UNIT.size);
    unit_init(&mut data);
    for (off, v) in spawn_fields(rng) {
        data.put_le(off as usize, v, 4);
    }
    let (version, ids) = match edge {
        Some(e) => UNIT_EDGES[e],
        None => {
            let version = if rng.random() < 0.7 {
                2
            } else {
                let any = rng.getrandbits(32);
                rng.choice(&[0, 1, 3, -1, any])
            };
            use Escorters as E;
            (version, rng.choice(&[E::None, E::Free, E::Free, E::Ids, E::Ids, E::Empty, E::Ids]))
        }
    };
    VERSION.set(&mut data, version);
    let own = if rng.random() < 0.8 { UNIT_FOURCC } else { rng.getrandbits(32) };
    const { UNIT.f("io") }.set_at(&mut data, own, const { DATAIO.offset("fourcc", 0) / 4 });
    let table = lay.place(rng, 4 * vtable.len() as i64, 0)?;
    write_words(st, table, vtable);
    const { UNIT.f("escorters") }.set(&mut data, table);
    let mut elements = Vec::new();
    if ids == Escorters::None {
        const { UNIT.f("escorters_first") }.set(&mut data, 0);
    } else {
        elements = escorter_ids(rng, ids);
        let bytes = 4 * elements.len() as i64;
        let first = lay.place(rng, bytes.max(4), 0)?;
        if elements.is_empty() {
            st.write(first, &[0; 4]);
        } else {
            write_words(st, first, &elements);
        }
        const { UNIT.f("escorters_first") }.set(&mut data, first);
        const { UNIT.f("escorters_last") }.set(&mut data, first + bytes);
        const { UNIT.f("escorters_end") }.set(&mut data, first + bytes);
    }
    let obj = lay.place(rng, UNIT.size, 0)?;
    st.write_sparse(obj, &data);
    if let Some((slots, last)) = unit_list {
        let listed = rng.random() < 0.8;
        escorter_objects(rng, lay, st, obj, &elements, slots, last, listed)?;
    }
    let mut records = Vec::with_capacity(record_edges.len());
    let mut out = Vec::new();
    for e in record_edges {
        let (size, version, other) = match e {
            Some(e) => UNIT_RECORD_EDGES[*e],
            None => {
                let size = if rng.random() < 0.6 {
                    UNIT_RECORD.1
                } else {
                    let any = rng.randrange_to(0x200);
                    rng.choice(&[0x1CE, 0x1CD, 0x74, any])
                };
                let version = if rng.random() < 0.6 { 2 } else { rng.choice(&[0, 1, 1, 3]) };
                (size, version, rng.random() < 0.1)
            }
        };
        // The room after the record holds the file's next bytes, which a read
        // of an older or shorter record copies on into the unit.
        out.clear();
        out.resize(8, 0);
        rng.randbytes_into(size as usize, &mut out);
        if size >= 0x1D4 {
            put_le(&mut out, 8 + VERSION.off - UNIT_RECORD.0, version, 4);
        }
        let fourcc = own ^ if other { rng.getrandbits(32) | 1 } else { 0 };
        put_le(&mut out, 0, fourcc, 4);
        put_le(&mut out, 4, size, 4);
        let align = rng.randrange_to(4);
        let at = lay.place(rng, out.len() as i64 + UNIT_RECORD_ROOM, align)?;
        records.push(at);
        rng.randbytes_into(UNIT_RECORD_ROOM as usize, &mut out);
        st.write(at, &out);
    }
    Ok((obj, records))
}

pub const IDLS_FOURCC: i64 = fourcc(b"IDLS");
/// The base's constructor's block, set_block(+0x20, +0x1ed, 1): its last byte.
pub const UNIT_CTOR_BLOCK_LAST: i64 = 0x1ED;
/// And its size.
pub const UNIT_CTOR_BLOCK_SIZE: i64 = 0x1CE;

/// The size of the UNIT record's block in a save of the format `major`
/// (unit_read, 0x005cd0a0): today's 0x1d8 from 0x18 on, 0x1ce for 0x13 to 0x17,
/// 0x1cd for 0x12, and before that the 0x74 bytes of the first block, after which
/// the read copies the file's next bytes.
pub fn unit_record_size(major: i64) -> i64 {
    let m = if major >= 0x80000000 { major - (1 << 32) } else { major };
    if m >= 0x18 {
        0x1D8
    } else if m >= 0x13 {
        0x1CE
    } else if m == 0x12 {
        0x1CD
    } else {
        0x74
    }
}

/// A unit's fields from 0x20 as a saved game holds them, appended to `out`: a
/// spawned unit's (UNIT_INIT), at a place, of an owner, race, type and experience
/// the game gives, with the record's version where the block has it.
pub fn unit_record_body(rng: &mut Random, size: i64, version: i64, out: &mut Vec<u8>) {
    let n = UNIT_RECORD.0 + size.max(UNIT_RECORD.1);
    let mut data = vec![0u8; n as usize];
    unit_init_bytes(&mut data, n);
    for (off, v) in spawn_fields(rng) {
        put_le(&mut data, off, v, 4);
    }
    put_le(&mut data, const { UNIT.offset("record_version", 0) }, version, 4);
    out.extend_from_slice(&data[UNIT_RECORD.0 as usize..(UNIT_RECORD.0 + size) as usize]);
}

/// A unit as the load makes one to read a record into: the constructors' parts
/// only, its game's fields and animation what the memory held (the driver's fill).
/// Its DataIO is "UNIT" with the base's block (+0x20 to +0x1ed), its escorters an
/// "IDLS" DataIO of ten free slots, its escorters' vtable `vtable` (words); the
/// unit list (`unit_list`'s slots and last) has it not yet. Its records, one for
/// each of `record_edges`, are of the save format `major`: today's of version 2
/// mostly, else 0 or 1 (saves before the escorters' record), or an older format's
/// block, each with the file's next bytes after it.
pub fn loaded_unit(
    rng: &mut Random,
    lay: &mut Layout,
    st: &mut State,
    vtable: &[i64],
    record_edges: &[Option<usize>],
    unit_list: Option<(i64, i64)>,
    major: Option<i64>,
) -> Result<(i64, Vec<i64>), GenError> {
    let mut data = Sparse::new(UNIT.size as usize);
    let obj = lay.place(rng, UNIT.size, 0)?;
    let table = lay.place(rng, 4 * vtable.len() as i64, 0)?;
    write_words(st, table, vtable);
    let io = [table, 0, UNIT_FOURCC, UNIT_CTOR_BLOCK_SIZE, 0, obj + UNIT_RECORD.0, obj + UNIT_CTOR_BLOCK_LAST];
    for (k, v) in io.into_iter().enumerate() {
        data.put_u32(4 * k, v & M32);
    }
    let item = lay.place(rng, 4, 0)?;
    st.write_le(item, table, 4);
    const { UNIT.f("item_vtable") }.set(&mut data, item);
    let first = lay.place(rng, 40, 0)?;
    st.write(first, &[0xFF; 40]);
    for (k, v) in [table, 0, IDLS_FOURCC, 0, 0, first, first].into_iter().enumerate() {
        data.put_u32(UNIT_ESCORTERS as usize + 4 * k, v);
    }
    const { UNIT.f("escorters_unknown_1c") }.set(&mut data, 1);
    const { UNIT.f("escorters_count") }.set(&mut data, 10);
    const { UNIT.f("escorters_first") }.set(&mut data, first);
    const { UNIT.f("escorters_last") }.set(&mut data, first + 40);
    const { UNIT.f("escorters_end") }.set(&mut data, first + 40);
    st.write_sparse(obj, &data);
    // The list's slots, all free: the load puts the unit at its id after the read.
    if let Some((slots, _)) = unit_list
        && slots != 0
    {
        let out = st.reserve(slots, 8 * UNIT_LIST_SLOTS as usize);
        for c in out.chunks_exact_mut(8) {
            c[..4].fill(0xFF);
            c[4..].fill(0);
        }
    }
    let size = unit_record_size(major.unwrap_or(0x18));
    let mut records = Vec::with_capacity(record_edges.len());
    let mut out = Vec::new();
    for e in record_edges {
        let version = match e {
            Some(e) => [2, 1, 0][e % 3],
            None => rng.choice(&[2, 2, 2, 1, 0]),
        };
        out.clear();
        out.extend_from_slice(&(UNIT_FOURCC as u32).to_le_bytes());
        out.extend_from_slice(&(size as u32).to_le_bytes());
        unit_record_body(rng, size, version, &mut out);
        // The file's next bytes: an older format's rest of the unit, which the
        // read copies on, or the escorters' record.
        let align = rng.randrange_to(4);
        let at = lay.place(rng, out.len() as i64 + UNIT_RECORD_ROOM, align)?;
        records.push(at);
        unit_record_body(rng, UNIT_RECORD_ROOM, version, &mut out);
        st.write(at, &out);
    }
    Ok((obj, records))
}

// The scenario's records (civ3/include/civ3/game/biq/): a unit type with its
// three lists, a list on its own (MSVC 6's vector<int> at its `items`), a terrain
// and a resource.
pub const INT_LIST: Struct = Struct {
    name: "IntList",
    size: 0x18,
    fields: &[
        ("unknown_0", Field::new(0x0, b'i', 1)), ("count", Field::new(0x4, b'i', 1)),
        ("allocator", Field::new(0x8, b'B', 1)), ("first", Field::new(0xC, b'I', 1)),
        ("last", Field::new(0x10, b'I', 1)), ("end", Field::new(0x14, b'I', 1)),
    ],
};
pub const UNIT_TYPE_LISTS: [i64; 3] = [0xDC, 0xF8, 0x110];
pub const UNIT_TYPE: Struct = Struct {
    name: "UnitType",
    size: 0x138,
    fields: &[
        ("unread", Field::new(0x0, b'I', 1)), ("zone_of_control", Field::new(0x4, b'i', 1)),
        ("name", Field::new(0x8, b'B', 0x20)), ("civilopedia_entry", Field::new(0x28, b'B', 0x20)),
        ("bombard_strength", Field::new(0x48, b'i', 1)), ("bombard_range", Field::new(0x4C, b'i', 1)),
        ("capacity", Field::new(0x50, b'i', 1)), ("shield_cost", Field::new(0x54, b'i', 1)),
        ("defence", Field::new(0x58, b'i', 1)), ("icon", Field::new(0x5C, b'i', 1)),
        ("attack", Field::new(0x60, b'i', 1)), ("operational_range", Field::new(0x64, b'i', 1)),
        ("population_cost", Field::new(0x68, b'i', 1)), ("rate_of_fire", Field::new(0x6C, b'i', 1)),
        ("movement", Field::new(0x70, b'i', 1)), ("required_tech", Field::new(0x74, b'i', 1)),
        ("upgrade_to", Field::new(0x78, b'i', 1)), ("required_resources", Field::new(0x7C, b'i', 3)),
        ("abilities", Field::new(0x88, b'I', 1)), ("ai_strategies", Field::new(0x8C, b'I', 1)),
        ("available_to", Field::new(0x90, b'I', 1)), ("old_orders", Field::new(0x94, b'I', 1)),
        ("old_air_missions", Field::new(0x98, b'I', 1)), ("unit_class", Field::new(0x9C, b'i', 1)),
        ("base_type", Field::new(0xA0, b'i', 1)), ("hit_point_bonus", Field::new(0xA4, b'i', 1)),
        ("actions", Field::new(0xA8, b'I', 5)), ("bombard_effects", Field::new(0xBC, b'i', 1)),
        ("ignore_movement_cost", Field::new(0xC0, b'B', 14)), ("requires_support", Field::new(0xD0, b'i', 1)),
        ("cost_format", Field::new(0xD4, b'i', 1)), ("unknown_d8", Field::new(0xD8, b'i', 1)),
        ("unit_telepads", Field::new(0xDC, b'I', 6)), ("enslave_results_in", Field::new(0xF4, b'i', 1)),
        ("stealth_targets", Field::new(0xF8, b'I', 6)), ("building_telepads", Field::new(0x110, b'I', 6)),
        ("creates_craters", Field::new(0x128, b'B', 1)), ("worker_strength", Field::new(0x12C, b'f', 1)),
        ("more_abilities", Field::new(0x130, b'I', 1)), ("air_defence", Field::new(0x134, b'i', 1)),
    ],
};
pub const TERRAIN: Struct = Struct {
    name: "Terrain",
    size: 0xF0,
    fields: &[
        ("resource_bits_borrowed", Field::new(0x0, b'I', 1)), ("unread", Field::new(0x4, b'I', 1)),
        ("resource_bits", Field::new(0x8, b'I', 1)), ("name", Field::new(0xC, b'B', 0x20)),
        ("civilopedia_entry", Field::new(0x2C, b'B', 0x20)), ("irrigation_bonus", Field::new(0x4C, b'i', 1)),
        ("mining_bonus", Field::new(0x50, b'i', 1)), ("road_bonus", Field::new(0x54, b'i', 1)),
        ("defence_bonus", Field::new(0x58, b'i', 1)), ("movement_cost", Field::new(0x5C, b'i', 1)),
        ("resource_count", Field::new(0x60, b'i', 1)), ("food", Field::new(0x64, b'i', 1)),
        ("shields", Field::new(0x68, b'i', 1)), ("commerce", Field::new(0x6C, b'i', 1)),
        ("worker_job", Field::new(0x70, b'i', 1)), ("pollution_effect", Field::new(0x74, b'i', 1)),
        ("allow_cities", Field::new(0x78, b'B', 1)), ("allow_colonies", Field::new(0x79, b'B', 1)),
        ("impassable", Field::new(0x7A, b'B', 1)), ("impassable_by_wheeled", Field::new(0x7B, b'B', 1)),
        ("allow_radar_towers", Field::new(0x7F, b'B', 1)), ("unknown_80", Field::new(0x80, b'i', 1)),
        ("landmark_enabled", Field::new(0x84, b'B', 1)), ("landmark_food", Field::new(0x88, b'i', 1)),
        ("landmark_defence_bonus", Field::new(0xA4, b'i', 1)),
        ("landmark_name", Field::new(0xA8, b'B', 0x20)),
        ("landmark_civilopedia_entry", Field::new(0xC8, b'B', 0x20)), ("flags", Field::new(0xE8, b'I', 1)),
        ("disease_strength", Field::new(0xEC, b'i', 1)),
    ],
};
pub const RESOURCE: Struct = Struct {
    name: "Resource",
    size: 0x5C,
    fields: &[
        ("unread", Field::new(0x0, b'I', 1)), ("name", Field::new(0x4, b'B', 0x18)),
        ("civilopedia_entry", Field::new(0x1C, b'B', 0x20)), ("type", Field::new(0x3C, b'i', 1)),
        ("appearance_ratio", Field::new(0x40, b'i', 1)),
        ("disappearance_probability", Field::new(0x44, b'i', 1)), ("icon", Field::new(0x48, b'i', 1)),
        ("required_tech", Field::new(0x4C, b'i', 1)), ("food", Field::new(0x50, b'i', 1)),
        ("shields", Field::new(0x54, b'i', 1)), ("commerce", Field::new(0x58, b'i', 1)),
    ],
};
/// The scenario's fields that the sections' readers and resizes use (they are
/// spread over its 0x24f68 bytes, which the tester does not have room for: the
/// kind places just these), with their bytes.
pub const SCENARIO_FIELDS: [(&str, i64, i64); 11] = [
    ("load_path", 0x63F, 0x104), ("base_unit_type_count", 0x874, 4), ("resource_count", 0x89C, 4),
    ("unit_type_count", 0x8A8, 4), ("terrain_count", 0x8BC, 4), ("version_major", 0x8D8, 4),
    ("version_minor", 0x8DC, 4), ("old_format", 0xBA0, 4), ("resources", 0x3CCC, 4),
    ("unit_types", 0x3CD8, 4), ("terrains", 0x3E20, 4),
];

/// Real games' preferences (game.h's Game::preferences, which the new game's setup
/// of conquests.ini or's in).
pub const PREFERENCES: [i64; 3] = [26781694, 93890558, 297381887];
/// The bits of them that the game's code tests (data/limits.toml, game|preferences).
pub const PREFERENCE_BITS: [i64; 9] = [1 << 1, 0x4000, 0x8000, 0x10000, 0x20000, 1 << 20, 0x200000, 0x2000000, 0x8000000];

/// A real game's preferences with each of `bits`, preferences that the player
/// sets, set or clear at random.
pub fn preferences(rng: &mut Random, bits: &[i64]) -> i64 {
    let mut v = rng.choice(&PREFERENCES);
    for b in bits {
        v = if rng.random() < 0.5 { v | b } else { v & !b };
    }
    v
}

const _: () = {
    DATAIO.check();
    TILE.check();
    ID_LIST.check();
    CITY.check();
    GOVERNMENT.check();
    CIVILIZATION.check();
    PLAYER.check();
    UNIT.check();
    INT_LIST.check();
    UNIT_TYPE.check();
    TERRAIN.check();
    RESOURCE.check();
};
