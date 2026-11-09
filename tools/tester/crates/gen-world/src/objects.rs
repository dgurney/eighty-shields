//! The argument kinds' objects: the makers of a kind's value that build
//! on the game's objects (world.rs) and the stdio world (files.rs), and their edge
//! tables. `make_args` calls them.

use crate::cx::{Ctx, Guests, Places};
use crate::files::{self, World};
use crate::world::{self, TILE, pick_cum, write_words};
use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::{DATA, ESP0, GenError, game_place};
use civ3_gen::layout::{DATA_END, Layout};
use civ3_gen::pack::choice_bytes;
use civ3_gen::random::Random;
use civ3_gen::state::{M32, Sparse, State, Where};
use civ3_gen::templates::ESP_SHIFT;
use civ3_gen_checks::{invariants, real_biq};
use civ3_gen_stubs::files_stubs as fs;
use std::borrow::Cow;

pub const INT32_EDGES: [i64; 5] = [0, 1, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFF];
pub const INDEX_EDGES: [i64; 5] = [0, 1, 31, 32, 0x7FF];
/// neighbor_offset's: around the start of the first rings, (2r - 1)^2, and the largest
/// whose ring the original finds, 46339^2 - 1: at 46341 its square overflows, and it
/// never finds one above n.
pub const NEIGHBOR_INDEX_EDGES: [i64; 18] = [0x80000000, M32, 0, 1, 2, 7, 8, 9, 10, 23, 24, 25, 26, 48, 49, 50, 0x7FF, 46339 * 46339 - 1];
// The game's lists by id (id-list, id_list.h): its last slots among the edge cases, of
// its ID_LIST_SLOTS slots, and the ids and slots looked up in one (list-id), around them.
pub const ID_LIST_SLOTS: i64 = 16;
pub const ID_LIST_LASTS: [i64; 4] = [M32, 0, 7, 15];
/// Where an object's list-item base is, whose address a slot holds.
pub const ID_LIST_ITEM: i64 = 0x1C;
/// The slots of id-slots' lists: room for a unit list's last at 8, the least of real
/// games' (a game starts with its players' units).
pub const ID_SLOTS: i64 = 9;
pub const ID_CAPACITY: i64 = 100;
/// The owner of the objects of the lists whose objects have one: a city's byte, a unit's
/// dword and a map building's byte (city.h, unit.h, tile.h).
pub const ID_LIST_OWNERS: [(&str, (i64, i64)); 6] = [
    ("city_list", (0x28, 1)), ("unit_list", (0x34, 4)), ("colony_list", (0x2C, 1)), ("airbase_list", (0x2C, 1)),
    ("radar_tower_list", (0x2C, 1)), ("outpost_list", (0x2C, 1)),
];
pub const LIST_ID_EDGES: [i64; 9] = [0x80000000, M32, 0, 1, 7, 8, 15, 16, 0x7FFFFFFF];
/// Arrays (qsort's): none, one element, around qsort's cutoff of 8 below which it sorts
/// by insertion, and more; elements of any size.
pub const ELEMENTS_EDGES: [i64; 8] = [0, 1, 2, 3, 7, 8, 9, 40];
/// An element's size, as every caller passes a constant one: the vector iterators' 862
/// calls 8 to 13528 (EH_SIZES), qsort's 4 or 8 (QSORT_SIZES; shortsort and swap take
/// qsort's).
pub const EH_SIZES: [i64; 32] = [
    8, 16, 20, 24, 28, 32, 40, 44, 64, 68, 72, 108, 124, 132, 176, 240, 292, 300, 312, 368, 488, 696, 1596, 1684, 1748,
    1756, 2420, 5056, 8420, 13504, 13508, 13528,
];
pub const QSORT_SIZES: [i64; 2] = [4, 8];
pub const FGETS_COUNTS: [i64; 2] = [260, 511];
pub const ELEMENT_SIZES: [(&str, &[i64]); 3] = [("qsort", &QSORT_SIZES), ("shortsort", &QSORT_SIZES), ("swap", &QSORT_SIZES)];
pub const ELEMENT_SIZE_EDGES: [i64; 7] = [8, 16, 24, 72, 312, 1596, 13528];
/// A character as the game's callers pass one: a byte of a text, unsigned (0 to 255) or
/// sign-extended (-128 to -1, which a movsx of a byte above 0x7f gives), or EOF (-1).
pub const CHAR_EDGES: [i64; 261] = {
    let mut out = [0; 261];
    let mut k = 0;
    while k < 0x100 {
        out[k] = k as i64;
        k += 1;
    }
    out[0x100] = M32;
    out[0x101] = 0xFFFFFF80;
    out[0x102] = 0xFFFFFFC1;
    out[0x103] = 0xFFFFFFE9;
    out[0x104] = 0xFFFFFFFE;
    out
};
/// The game's random number generator: the step.
pub const RANDOM_MULTIPLIER: i64 = 0x41C64E6D;
pub const RANDOM_INCREMENT: i64 = 0x3039;
/// States whose next step gives each of its edge results, 0, 1, 0x4001 and 0x7FFF (with
/// and without the state's top bit), with 0 and 0xFFFFFFFF: (n - RANDOM_INCREMENT) times
/// the step's inverse, for n of 0, 0x80010000, 0x40010000, 0x7FFF0000 and 0xFFFFFFFF.
pub const RANDOM_STATE_EDGES: [i64; 7] = [1, M32, 0xfc77a683, 0x67dca683, 0x27dca683, 0x9112a683, 0xdbdbb1e];
/// rand_int's limits: of its low word only, so 0x10000 is 0 (66 of its 259 callers pass
/// a computed count or sum, which nothing bounds to a word; the random ones above a word
/// go to 0x3ffff, a few high words being enough); 0xFFFE with the step's 0x4001 gives a
/// product just below 32769, which 24-bit precision rounds up to it.
pub const LIMIT_EDGES: [i64; 8] = [1, 2, 0x7FFF, 0x8000, 0xFFFE, 0xFFFF, 0x10000, 0x10001];
/// Doubles, as their bits: zeros, halves (which rounding to nearest takes to the even
/// neighbour), next to 1, the limits of int32 and uint32, the largest exact half and the
/// integers around 2^53, the largest int64 a double holds and the smallest outside the
/// range (2^63, and below -2^63), 2^64, denormals, the largest finite values, infinities,
/// quiet NaNs of both signs (the negative one the x87's real indefinite) and a signalling
/// NaN.
pub const DOUBLE_EDGES: [u64; 38] = [
    0x0, 0x8000000000000000, 0x3fe0000000000000, 0xbfe0000000000000, 0x3ff8000000000000, 0xbff8000000000000,
    0x4004000000000000, 0xc004000000000000, 0x3fefffffffffffff, 0xbfefffffffffffff, 0x3ff0000000000000,
    0xbff0000000000000, 0x3ff0000000000001, 0x41dfffffffe00000, 0x41e0000000000000, 0xc1e0000000000000,
    0xc1e0000000200000, 0x41f0000000000000, 0xc1f0000000000000, 0x4330000000000000, 0x4340000000000000,
    0xc340000000000000, 0x4340000000000001, 0x43dfffffffffffff, 0x43e0000000000000, 0xc3e0000000000000,
    0xc3e0000000000001, 0x43f0000000000000, 0x1, 0x8000000000000001, 0xfffffffffffff, 0x7fefffffffffffff,
    0xffefffffffffffff, 0x7ff0000000000000, 0xfff0000000000000, 0x7ff8000000000000, 0xfff8000000000000,
    0x7ff0000000000001,
];
/// The rounding controls: to nearest, down, up and towards zero.
pub const ROUNDING_EDGES: [i64; 4] = [0, 1, 2, 3];

// The C runtime's file functions' numbers (files.rs): _open's flags (each access, invalid
// ones, text and binary, appending, creating, truncating, exclusive, temporary and the
// hints), share flags, permission modes, seek origins, Win32 errors (the ones _dosmaperr's
// table lists, its ranges of EACCES and ENOEXEC and those around them), _setmode's modes,
// fread's and fwrite's sizes and counts, byte counts around _write_lk's 0x400 and the
// buffer's 0x1000, and offsets around the buffer and the files.
pub const OFLAG_EDGES: [i64; 24] = [
    0, 1, 2, 3, 0x8000, 0x4000, 0x8001, 0x4002, 0x8108, 0x301, 0x8501, 0x4102, 0x80, 0x40, 0x1000, 0x20, 0x10, 0x30,
    0xC000, 0x702, 0x200, 0x8303, 0x4109, 0xFFFFFFFF,
];
pub const OFLAG_BITS: [i64; 11] = [0x8, 0x10, 0x20, 0x40, 0x80, 0x100, 0x200, 0x400, 0x1000, 0x4000, 0x8000];
pub const SHFLAG_EDGES: [i64; 7] = [0x40, 0x10, 0x20, 0x30, 0, 0x50, M32];
pub const PMODE_EDGES: [i64; 5] = [0x180, 0x80, 0x100, 0, M32];
/// A seek's origin, as every caller passes one (fseek's 90 and _lseek's 6): SEEK_SET,
/// SEEK_CUR or SEEK_END.
pub const SEEK_EDGES: [i64; 3] = [0, 1, 2];
pub const DOS_ERRORS: [i64; 45] = [
    1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 15, 16, 17, 18, 33, 53, 65, 67, 80, 82, 83, 84, 86, 87, 89, 108, 109, 112,
    114, 128, 129, 130, 131, 132, 145, 158, 161, 164, 167, 183, 206, 215,
];
/// DOS_ERRORS, around the table's ranges, and the largest error the platform sets,
/// ERROR_INVALID_PIXEL_FORMAT: limits.toml's _dosmaperr.
pub const DOS_ERROR_EDGES: [i64; 56] = [
    1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 15, 16, 17, 18, 33, 53, 65, 67, 80, 82, 83, 84, 86, 87, 89, 108, 109, 112,
    114, 128, 129, 130, 131, 132, 145, 158, 161, 164, 167, 183, 206, 215, 0, 14, 19, 36, 37, 187, 188, 202, 203, 1006, 2000,
];
pub const FILE_MODE_EDGES: [i64; 6] = [0x4000, 0x8000, 0, 0xC000, 0x18000, M32];
/// _access's modes, as its calls pass: 0 (existence) at 0x0054c9c2, 0x005f7834 and
/// 0x0062a2d7, else 4 (read), at the scenario resolver's callers too (0x00598c18,
/// 0x00598fef).
pub const ACCESS_MODE_EDGES: [i64; 2] = [0, 4];
/// fread's and fwrite's element sizes among the edge states: their callers' constants 1,
/// 4, 5, 16 and 256, and fputs' (0x0064838d), which it compares with 1 first; never 0.
pub const IO_SIZE_EDGES: [i64; 5] = [1, 4, 5, 16, 256];
pub const IO_ELEMENTS_EDGES: [i64; 9] = [1, 0, 2, 3, 0x10, 0x100, 0x1000, 0x2000, 0x10000];
pub const IO_COUNT_EDGES: [i64; 12] = [0, 1, 2, 0x3FF, 0x400, 0x401, 0x800, 0xFFF, 0x1000, 0x1001, 0x1800, 0x2000];
pub const FILE_OFFSET_EDGES: [i64; 11] = [0, 1, M32, 0x10, 0xFFF, 0x1000, 0x1001, 0x1800, (-0x1000i64) & M32, 0x7FFFFFFF, 0x80000000];
/// The most bytes of an io-buffer: more would leave the files no room.
pub const IO_BUFFER_MAX: i64 = 0x2000;
pub const FILE_NUMERIC: [(&str, &[i64]); 11] = [
    ("access-mode", &ACCESS_MODE_EDGES), ("oflag", &OFLAG_EDGES), ("shflag", &SHFLAG_EDGES), ("pmode", &PMODE_EDGES),
    ("seek-origin", &SEEK_EDGES), ("dos-error", &DOS_ERROR_EDGES), ("file-mode", &FILE_MODE_EDGES),
    ("io-size", &IO_SIZE_EDGES), ("io-elements", &IO_ELEMENTS_EDGES), ("io-count", &IO_COUNT_EDGES),
    ("file-offset", &FILE_OFFSET_EDGES),
];

/// A file kind's edge values.
pub fn file_numeric_edges(base: &str) -> Option<&'static [i64]> {
    FILE_NUMERIC.iter().find(|(n, _)| *n == base).map(|(_, e)| *e)
}

/// fopen's modes: each of r, w and a, with + and t or b (twice, as fopen refuses), the
/// hints c, n, S, R, T and D, and modes that are not.
pub const FOPEN_MODES: [&[u8]; 32] = [
    b"r", b"rb", b"w", b"wb", b"a", b"ab", b"r+", b"r+b", b"rb+", b"w+", b"w+b", b"a+", b"a+b", b"rt", b"wt", b"at", b"r+t",
    b"rbt", b"rbb", b"r++", b"wc", b"rn", b"wS", b"rR", b"wT", b"wD", b"rSR", b"wTT", b"x", b"", b"+r", b"rq",
];
/// The kinds that need the stdio world (files::make_world): handles, streams and file
/// names, with their numbers of edge cases.
pub const WORLD_KINDS: [(&str, i64); 18] = [
    ("fh", 6), ("fh-in-table", 2), ("stream", 4), ("flush-stream", 2), ("write-stream", 1), ("input-stream", 1),
    ("stream-index", 4), ("path", 6), ("fopen-mode", FOPEN_MODES.len() as i64), ("find-pattern", 7), ("find-handle", 2),
    ("find-data", 1), ("filetime", 4), ("prefs-key", 5), ("prefs-text", 1), ("prefs-line", 2), ("prefs-default", 6),
    ("prefs-setup", 4),
];
/// The atexit table's numbers of entries among the edge cases (which _onexit grows past
/// 32; never none, as __onexitinit ends the process without one).
pub const ONEXIT_EDGES: [i64; 7] = [0, 1, 2, 31, 32, 33, 40];
/// The callbacks it holds, which take no arguments, as the terminators take none: what is
/// above their return addresses is their callers' frames.
pub const FUNCTIONS: [&str; 2] = ["cdecl0", "stdcall0"];
/// The functions that _cfltcvt_init puts in printf's and scanf's table of conversions
/// (_cfltcvt_tab), whose copies the cfltcvt-table kind gives it.
pub const CFLTCVT_TABLE: [&str; 6] = ["_cfltcvt", "_cropzeros", "_fassign", "_forcdecpt", "_positive", "_cfltcvt"];
// The game object (game.h): its size, and its arrays by continent, tech, building and
// unit type, which point to GAME_ARRAY dwords each.
pub const GAME_SIZE: i64 = 0x518;
pub const GAME_ARRAYS: [i64; 9] = [0x4F0, 0x4F4, 0x4F8, 0x4FC, 0x500, 0x504, 0x508, 0x50C, 0x510];
pub const GAME_ARRAY: i64 = 16;
pub const GAME_PER_BUILDING_FLAGS: i64 = 0x4FC;

/// An element of a game's array, by array, in the real games' ranges: a count by
/// continent, a bit per player that knows a tech (0x4f4) and the per-tech masks (0x510),
/// the id of the city that has a wonder or none (0x4f8), a byte by building (0x4fc, 0 or
/// 1), the two other words by building, and the masks by unit type.
pub fn game_element(rng: &mut Random, array: i64) -> i64 {
    match array {
        0x4F0 => {
            let any = rng.randrange_to(133);
            rng.choice(&[0, 0, 1, 3, any])
        }
        0x4F4 => {
            let any = rng.getrandbits(10) << 1;
            rng.choice(&[0, any])
        }
        0x4F8 => {
            let any = rng.randrange_to(115);
            rng.choice(&[-1, -1, -1, any])
        }
        0x500 => {
            let any = rng.randrange(1, 28705);
            rng.choice(&[0, 0, any])
        }
        0x504 => {
            let any = rng.randrange(1, 28705);
            rng.choice(&[1, any])
        }
        0x508 => rng.choice(&[0, 0, 1, 2, 4, 8, 16, 32, 64, 8192]),
        0x50C => rng.choice(&[0, 0, 1, 4, 36, 64, 96, 136, 7568, 8192, 8193, 8194, 8224]),
        _ => {
            let any = rng.randrange_to(29730);
            rng.choice(&[0, any])
        }
    }
}

// The history (score.h): its list of turns, by its first and last, and a turn's size.
pub const HISTORY_SIZE: i64 = 0x40;
pub const HISTORY_TURN_SIZE: i64 = 0x28;
// The trade network (trade_net.h): its connections, for the first TRADE_CITIES cities'
// ids, by two of them; a city, as far as its id and owner.
pub const TRADE_CONNECTIONS: i64 = 0x38;
pub const TRADE_CITIES: i64 = 4;
pub const TRADE_NET_SIZE: i64 = TRADE_CONNECTIONS + 4 * (512 * (TRADE_CITIES - 1) + TRADE_CITIES);
pub const TRADE_CITY_SIZE: i64 = 0x2C;
pub const TRADE_CITY_ID: i64 = 0x20;
pub const TRADE_CITY_OWNER: i64 = 0x28;
/// The map (civ3/include/civ3/game/map.h) as its coordinate helpers read it: its fields
/// up to the wrap flags, and random bytes between them.
pub const MAP_SIZE: i64 = 0x1F4;
/// The map's world size (map.h's 0x34).
pub const MAP_WORLD_SIZE: i64 = 0x34;
pub const MAP_TILE_COUNT: i64 = 0x40;
pub const MAP_TILES: i64 = 0x148;
pub const MAP_HEIGHT: i64 = 0x154;
pub const MAP_WIDTH: i64 = 0x168;
pub const MAP_WRAP: i64 = 0x1F0;
pub const MAP_SEED: i64 = 0x1EC;
pub const GAME_RANDOM: i64 = 0x5C;
/// The edge maps: width, height and the wrap flags, with as many tiles as they give.
/// Small maps that wrap either way, both or neither, the smallest the game makes, and the
/// largest (362, whose tile count fills the word; its tiles take the BIG region, a
/// wide kind's). The game's maps have an even width and height of 16 to 362 (SIDE_MIN), as
/// many tiles as their size gives and their tiles: one without tiles, smaller, of an odd
/// side or whose size overflows the index arithmetic no game makes.
pub const MAP_EDGES: [(i64, i64, i64); 8] = [(20, 16, 1), (20, 16, 2), (20, 16, 3), (20, 16, 0), (16, 16, 3), (64, 40, 7), (362, 362, 4), (100, 50, 5)];
/// A world's map (map-world): width, height and wrap flags, as many tiles as they give,
/// each one of a pool of tiles of world::TILE.
pub const WORLD_MAP_EDGES: [(i64, i64, i64); 7] = [(16, 16, 0), (16, 16, 1), (16, 16, 2), (16, 16, 3), (18, 16, 3), (16, 18, 3), (24, 16, 1)];
/// A map of tiles with a vtable of callbacks (map-tiles): its tile counts.
pub const MAP_TILES_EDGES: [(i64, i64); 4] = [(16, 16), (18, 16), (16, 20), (24, 18)];
/// Its bytes, on to the fields of its landmasses' count (map.h's landmasses.free_count,
/// landmasses.last and unknown_230).
pub const MAP_TILES_SIZE: i64 = 0x234;
pub const MAP_LANDMASS_LOW: i64 = 0x224;
pub const MAP_LANDMASS_HIGH: i64 = 0x228;
pub const MAP_LANDMASS_COUNT: i64 = 0x230;
/// Its WRLD record's DataIO (map.h's world_record) and its landmasses' list (landmasses), as
/// the map's constructor makes them (map::construct, civ3/game/scenario_life.cpp): their
/// vtables (overrides.toml's map_io_vtable and landmass_list_vtable, in the image), the
/// record's FOURCC, mmioStringToFOURCC's of "WRLD", and the list's free head, -1.
const MAP_WORLD_RECORD: i64 = 0x1F4;
const MAP_LANDMASSES: i64 = 0x218;
const MAP_IO_VTABLE: i64 = 0x0067_010C;
const LANDMASS_LIST_VTABLE: i64 = 0x0066_A668;
const WRLD: i64 = u32::from_le_bytes(*b"WRLD") as i64;
const IO_FOURCC: i64 = 8;
const LIST_FREE_HEAD: i64 = 8;
/// Its resources' counts (as many ints as map_record's count can be).
pub const MAP_RESOURCE_COUNTS: i64 = 0x14C;
pub const MAP_RESOURCES: i64 = 8;
/// Its landmasses (as many as their count can be, 0x28 bytes each).
pub const MAP_CONTINENTS: i64 = 0x214;
pub const MAP_CONTINENT_SIZE: i64 = 0x28;
pub const MAP_CONTINENTS_MAX: i64 = 4;
pub const MAP_KINDS: [(&str, i64); 6] = [
    ("map", MAP_EDGES.len() as i64), ("map-world", WORLD_MAP_EDGES.len() as i64), ("map-tiles", MAP_TILES_EDGES.len() as i64),
    ("map-x", 12), ("map-y", 12), ("tile-index", 10),
];
// The engine's arena (civ3/include/civ3/engine/arena.h): its flags, buffer, next free
// byte, size and free bytes, and what a growth adds.
pub const ARENA_SIZE: i64 = 0x18;
pub const ARENA_FLAGS: i64 = 0x4;
pub const ARENA_BUFFER: i64 = 0x8;
pub const ARENA_NEXT: i64 = 0xC;
pub const ARENA_BYTES: i64 = 0x10;
pub const ARENA_FREE: i64 = 0x14;
pub const ARENA_GROWTH: i64 = 0x400;
/// The edge states of a test with a map go through every combination of its edge maps and
/// coordinates, up to this many.
pub const MAP_STATES_MAX: i64 = 2048;
pub const STRINGS: [&str; 3] = ["string", "string-or-null", "text-or-null"];
pub const ENUM_MAX: i64 = 0x100;
pub const TABLE_MAX: i64 = 0x400;
pub const IMAGE_MAX: i64 = 0x1000;
pub const VTABLE_MAX: i64 = 0x1000;
pub const BUFFER_MAX: i64 = 0x1000;
/// The most bytes of an array (elements times element-size).
pub const ARRAY_MAX: i64 = 0x3000;
/// And of what pointer-or-null points to.
pub const BLOCK_SIZE: i64 = 0x20;
pub const RANDOM_STATES: i64 = 64;
/// The file functions' states (files::make_world) have more to go through.
pub const WORLD_STATES: i64 = 256;
// The stubs' thread, in the first bytes of the data region, below every placement
// (Layout): its one TLS slot (whatever the index), last error and id, and the heap the
// stub calloc and malloc allocate from (the next free byte and the end), with the number
// of allocations left before one fails and whether TlsSetValue fails.
pub const TLS: i64 = DATA + 0x10;
pub const LAST_ERROR: i64 = DATA + 0x14;
pub const THREAD_ID: i64 = DATA + 0x18;
pub const HEAP: i64 = DATA + 0x1C;
pub const HEAP_END: i64 = DATA + 0x3C;
pub const ALLOC_LEFT: i64 = DATA + 0x40;
pub const TLS_FAILS: i64 = DATA + 0x44;
pub const HEAP_SIZE: i64 = 0x2000;
/// Where the heap starts again when it is full (alloc()).
pub const HEAP_START: i64 = DATA + 0x5C;
/// The bytes before the heap's first block, a block header's (alloc()).
pub const HEAP_HEADER: i64 = 8;
/// The edge arenas: size, free bytes and flags. Roomy, empty, new (no buffer), fixed short
/// and with room, with every flag but fixed, one whose growth is a block larger than the
/// stubs' heap gives and one whose growth is a size of 2 GiB or more, which realloc cannot
/// give, and one with less than nothing free.
pub const ARENA_EDGES: [(i64, i64, i64); 9] = [
    (0x400, 0x400, 0), (0x400, 0, 0), (0, 0, 0), (0x400, 0x10, 1), (0x400, 0x400, 1), (0x100, 0x20, 0xFE),
    (HEAP_SIZE - ARENA_GROWTH, 0, 0), (0x7FFFFFF0, 0x10, 0), (0x400, (-8i64) & M32, 0),
];
/// arena-or-null's edge states have no arena once after ARENA_EDGES.
pub const ARENA_KINDS: [(&str, i64); 3] = [("arena", ARENA_EDGES.len() as i64), ("arena-or-null", ARENA_EDGES.len() as i64 + 1), ("arena-size", 11)];
// The serialisation base class (civ3/include/civ3/engine/dataio.h): its FOURCC, its block's
// size and the block, and a record's header.
pub const DATAIO_SIZE: i64 = 0x1C;
pub const DATAIO_FOURCC: i64 = 0x8;
pub const DATAIO_BYTES: i64 = 0xC;
pub const DATAIO_BEGIN: i64 = 0x14;
pub const RECORD_HEADER: i64 = 8;
/// The most bytes of a block that the states give one.
pub const DATAIO_BLOCK_MAX: i64 = 0x400;
/// The edge objects: the block's size and whether it has a block. A few bytes around a
/// dword, the GAME record's 0x350, none, negative ones (which are no record) and one
/// without a block.
pub const DATAIO_EDGES: [(i64, bool); 12] = [
    (0x10, true), (1, true), (2, true), (3, true), (4, true), (5, true), (8, true), (0x350, true), (0, true), (M32, true),
    (0x80000000, true), (0x10, false),
];
/// A record's size in RECORD_EDGES: the object's plus a delta, or one of its own.
#[derive(Clone, Copy, Debug)]
pub enum RecordSize {
    Rel(i64),
    Abs(i64),
}
/// The edge records: the size, and the FOURCC changed in its low or high byte (0 for the
/// object's).
pub const RECORD_EDGES: [(RecordSize, i64); 9] = [
    (RecordSize::Rel(0), 0), (RecordSize::Abs(0), 0), (RecordSize::Abs(1), 0), (RecordSize::Rel(-1), 0), (RecordSize::Rel(1), 0),
    (RecordSize::Rel(5), 0), (RecordSize::Abs(0x7FFFFFFF), 0), (RecordSize::Rel(0), 0x01), (RecordSize::Rel(0), 0x01000000),
];
pub const DATAIO_KINDS: [(&str, i64); 2] = [("dataio", DATAIO_EDGES.len() as i64), ("dataio-record", RECORD_EDGES.len() as i64)];
/// A tile's record functions (world::TILE): the vtable slots its upgrade calls through.
pub const TILE_IO_GUESTS: [(&str, i64); 3] = [("tile_nibble0", 0xC8), ("thiscall1", 0x08), ("thiscall1", 0x0C)];
/// `delta`'s "empty" in TILE_RECORD_EDGES: the record has no bytes.
pub const DELTA_EMPTY: i64 = i64::MIN;
/// The edge records: the version in the first, the record whose size changes and by how
/// much, the record with another FOURCC, and whether the 12 bytes of an older save are
/// before the fourth.
pub const TILE_RECORD_EDGES: [(i64, Option<usize>, i64, Option<usize>, bool); 28] = {
    const fn v(version: i64) -> (i64, Option<usize>, i64, Option<usize>, bool) {
        (version, None, 0, None, false)
    }
    const fn d(k: usize, delta: i64) -> (i64, Option<usize>, i64, Option<usize>, bool) {
        (6, Some(k), delta, None, false)
    }
    const fn o(k: usize) -> (i64, Option<usize>, i64, Option<usize>, bool) {
        (6, None, 0, Some(k), false)
    }
    [
        v(6), v(0), v(1), v(2), v(3), v(4), v(5), v(7), v(-1), v(0x7F), v(-0x80),
        d(0, -1), d(0, 1), d(0, DELTA_EMPTY), d(1, -1), d(1, 1), d(1, DELTA_EMPTY), d(2, -1), d(2, 1), d(2, DELTA_EMPTY),
        d(3, -1), d(3, 1), d(3, DELTA_EMPTY),
        o(0), o(1), o(2), o(3),
        (6, None, 0, None, true),
    ]
};
/// The edge tiles: without an effect, and with one.
pub const TILE_KINDS: [(&str, i64); 2] = [("tile-io", 2), ("tile-records", TILE_RECORD_EDGES.len() as i64)];
/// A unit's record functions (world::UNIT): the slots of its escorters' vtable that they
/// call (write, read, record_size).
pub const UNIT_GUESTS: [(&str, i64); 3] = [("dataio_write", 0x08), ("dataio_read", 0x0C), ("record_size", 0x10)];
/// A city's record functions (cities.rs): the callbacks of its parts' and citizens' vtable,
/// write, read and size.
pub const CITY_GUESTS: [(&str, i64); 3] = [("record_write", 0x08), ("record_read", 0x0C), ("record_size", 0x10)];
/// A guest function's edge results.
pub const RESULT_EDGES: [i64; 6] = [0, 1, 10, 0xFFFF, M32, 0x80000000];

// A map's sides (map_generation.rs): the even ones the new game's setup makes.
pub const SIDE_MIN: i64 = 16;
pub const SIDE_MAX: i64 = 362;

/// A width or height of a map the game makes, of at most `most` (24 by default).
pub fn map_side(rng: &mut Random, most: i64) -> i64 {
    rng.randrange(SIDE_MIN / 2, most / 2 + 1) * 2
}

pub fn text(rng: &mut Random, n: i64) -> Vec<u8> {
    let mut out = Vec::with_capacity(n.max(0) as usize);
    for _ in 0..n {
        let r = rng.random();
        out.push(if r < 0.5 {
            rng.choice(b"abcdeABCDE_")
        } else if r < 0.75 {
            rng.randrange(0x80, 0x100) as u8
        } else {
            rng.randrange(1, 0x100) as u8
        });
    }
    out
}

pub fn length(rng: &mut Random) -> i64 {
    let r = rng.random();
    if r < 0.1 {
        0
    } else if r < 0.4 {
        rng.randrange(1, 9)
    } else if r < 0.8 {
        rng.randrange(9, 65)
    } else {
        rng.randrange(65, 300)
    }
}

/// A random value of one of FILE_NUMERIC's kinds.
pub fn file_numeric(rng: &mut Random, base: &str) -> i64 {
    let r = rng.random();
    if r < 0.15 {
        return rng.choice(file_numeric_edges(base).expect("a kind of FILE_NUMERIC"));
    }
    match base {
        "oflag" => {
            let mut v = rng.choice(&[0, 1, 2, 2, 3]);
            for b in OFLAG_BITS {
                if rng.random() < 0.25 {
                    v |= b;
                }
            }
            v
        }
        "shflag" => {
            if r < 0.9 { rng.choice(&[0x10, 0x20, 0x30, 0x40]) } else { rng.getrandbits(32) }
        }
        "pmode" => {
            if r < 0.9 { rng.choice(&[0x80, 0x100, 0x180]) } else { rng.getrandbits(32) }
        }
        "seek-origin" => rng.randrange_to(3),
        "dos-error" => {
            if r < 0.7 {
                rng.choice(&DOS_ERRORS)
            } else if r < 0.9 {
                rng.randrange_to(300)
            } else {
                rng.randrange_to(2001)
            }
        }
        "file-mode" => {
            if r < 0.9 { rng.choice(&[0x4000, 0x8000]) } else { rng.getrandbits(32) }
        }
        "access-mode" => rng.choice(&ACCESS_MODE_EDGES),
        "io-size" => rng.choice(&IO_SIZE_EDGES),
        "io-elements" => {
            if r < 0.6 {
                rng.randrange(1, 0x20)
            } else if r < 0.9 {
                rng.randrange(0x20, 0x300)
            } else {
                rng.randrange(0xF00, 0x1200)
            }
        }
        "io-count" => {
            if r < 0.4 { rng.randrange_to(0x20) } else { rng.randrange(0x20, 0x2000) }
        }
        // file-offset: mostly within or just past the files, also backwards.
        _ => {
            if r < 0.85 { rng.randrange(-0x100, 0x1C80) & M32 } else { rng.getrandbits(32) }
        }
    }
}

/// A random value of the numeric kinds that are dwords (DWORD_KINDS): numeric()'s
/// branches for int32, index, records, enum, span, player-id, char and FILE_NUMERIC.
pub fn dword_numeric(rng: &mut Random, k: &Kind) -> i64 {
    match k.base {
        "int32" => rng.getrandbits(32),
        "index" => rng.randrange_to(0x800),
        "records" => rng.randrange_to(k.n + 1),
        "enum" => rng.randrange_to(k.n),
        "span" | "player-id" => rng.randint(k.values[0], k.values[1]) & M32,
        "char" => {
            // A byte of a text, unsigned or sign-extended (CHAR_EDGES).
            let r = rng.random();
            if r < 0.8 { rng.randrange_to(0x100) } else { rng.randrange(0xFFFFFF80, 1 << 32) }
        }
        base => file_numeric(rng, base),
    }
}

/// Whether a kind of DWORD_KINDS has edge values.
fn dword_is_numeric(base: &str) -> bool {
    matches!(base, "int32" | "index" | "records" | "enum" | "span" | "player-id" | "char") || file_numeric_edges(base).is_some()
}

/// A table of `n` function pointers (FUNCTIONS, or null now and then) and a null after
/// them, in the data region; its address.
pub fn function_table(rng: &mut Random, lay: &mut Layout, st: &mut State, guests: &Guests, n: i64) -> Result<i64, GenError> {
    let entries = [guests[FUNCTIONS[0]].entry(), guests[FUNCTIONS[1]].entry()];
    let mut words = Vec::with_capacity(n as usize + 1);
    for _ in 0..n {
        words.push(if rng.random() < 0.2 { 0 } else { rng.choice(&entries) });
    }
    words.push(0);
    let a = lay.place(rng, 4 * words.len() as i64, 0)?;
    write_words(st, a, &words);
    Ok(a)
}

/// A state of rand (the thread's holdrand) whose next number is a multiple of n in half
/// the states, else any: a draw of one in n that the code under test makes first then
/// comes in half of them, rather than in one in n (any state is one that rand reaches).
pub fn rand_hit(rng: &mut Random, n: i64) -> i64 {
    /// pow(214013, -1, 1 << 32).
    const INVERSE: u32 = {
        // Newton's iteration for the inverse modulo a power of two.
        let mut x: u32 = 214013;
        let mut k = 0;
        while k < 5 {
            x = x.wrapping_mul(2u32.wrapping_sub(214013u32.wrapping_mul(x)));
            k += 1;
        }
        x
    };
    if rng.random() < 0.5 {
        return rng.getrandbits(32);
    }
    // rand: holdrand = holdrand * 214013 + 2531011, its number bits 16 to 30.
    let top = rng.getrandbits(1) << 31;
    let hit = n * rng.randrange_to(0x7FFF / n + 1) << 16;
    let after = top | hit | rng.getrandbits(16);
    (after - 2531011).wrapping_mul(INVERSE as i64) & M32
}

/// A vtable as far as its last guest, with the guests of `k` at their offsets and random
/// words elsewhere (one, for none); a guest without an offset is another vtable's.
pub fn vtable_words(rng: &mut Random, k: &Kind, guests: &Guests) -> Vec<i64> {
    let last = k.guests.iter().filter_map(|g| g.1).max().unwrap_or(0);
    let mut words = Vec::with_capacity(((last + 4) / 4) as usize);
    for _ in 0..(last + 4) / 4 {
        words.push(rng.getrandbits(32));
    }
    for (g, o) in &k.guests {
        if let Some(o) = o {
            words[(*o / 4) as usize] = guests[*g].entry();
        }
    }
    words
}

/// A value of one of DWORD_KINDS, 0 if it can be null and `null`; of id-slots, the slots
/// of the list by id named `list_name` (a global).
pub fn dword(rng: &mut Random, st: &mut State, lay: &mut Layout, k: &Kind, guests: &Guests, null: bool, list_name: Option<&str>) -> Result<i64, GenError> {
    if dword_is_numeric(k.base) {
        return Ok(dword_numeric(rng, k));
    }
    match k.base {
        "one-of" => Ok(one_of(rng, k, None, &[])),
        "rand-hit" => Ok(rand_hit(rng, k.n)),
        "pointer-or-null" | "callback-or-null" if null => Ok(0),
        "count-out" => {
            // The count of the characters a format wrote or read so far, which its
            // caller keeps (_output's locals): from 0 up, or -1 once a write failed.
            let a = lay.place(rng, 4, 0)?;
            let v = if rng.random() < 0.9 { rng.choice(&[0, 0, 1, 5, 40, 0x1FF]) } else { M32 };
            st.write_le(a, v, 4);
            Ok(a)
        }
        "zeros" => {
            let a = lay.place(rng, k.n, 0)?;
            st.reserve(a, k.n as usize);
            Ok(a)
        }
        "pointer" | "pointer-or-null" => {
            // Random bytes, with dwords of 0 and -1 now and then, which the C runtime
            // takes for none (a handle); with `whole`, every one the state's, as a record
            // of the game's that a writer copies into its file whole holds no byte that
            // nothing set.
            let n = if k.n != 0 { k.n } else { BLOCK_SIZE };
            if k.whole {
                let mut data = rng.randbytes(n as usize);
                for c in data.chunks_exact_mut(4) {
                    let r = rng.random();
                    if r < 0.25 {
                        c.fill(if r < 0.125 { 0 } else { 0xFF });
                    }
                }
                let a = lay.place(rng, n, 0)?;
                st.write(a, &data);
                Ok(a)
            } else {
                let mut data = Sparse::new(n as usize);
                for o in (0..(n - 3).max(0) as usize).step_by(4) {
                    let r = rng.random();
                    if r < 0.25 {
                        data.put_u32(o, if r < 0.125 { 0 } else { M32 });
                    }
                }
                let a = lay.place(rng, n, 0)?;
                st.write_sparse(a, &data);
                Ok(a)
            }
        }
        "callback" | "callback-or-null" => Ok(guests[k.guests[0].0].entry()),
        "tile" => {
            // A tile with its vtable's guests, if any, and random words in the vtable's
            // other slots.
            let mut data = world::method_tile(rng);
            // Now and then an effect on it, an object of the tile effects' (map.h), which
            // its reset hands to their removal, a stub.
            if rng.random() < 0.3 {
                let effect = lay.place(rng, 0x20, 0)?;
                const { TILE.f("effect") }.set(&mut data, effect);
            }
            let table = if k.guests.is_empty() { vec![rng.getrandbits(32)] } else { vtable_words(rng, k, guests) };
            let vtable = lay.place(rng, 4 * table.len() as i64, 0)?;
            write_words(st, vtable, &table);
            const { TILE.f("vtable") }.set(&mut data, vtable);
            let a = lay.place(rng, TILE.size, 0)?;
            st.write_sparse(a, &data);
            Ok(a)
        }
        "id-slots" => id_slots(rng, st, lay, k, guests, list_name),
        _ => {
            // An object. The vtable's other slots hold random words, so that a call
            // through another slot fails.
            let words = vtable_words(rng, k, guests);
            let vtable = lay.place(rng, 4 * words.len() as i64, 0)?;
            write_words(st, vtable, &words);
            let mut data = if k.n != 0 { world::random_object(rng, k.n) } else { Sparse::new(0x20) };
            data.put_u32(0, vtable);
            let obj = lay.place(rng, data.len() as i64, 0)?;
            st.write_sparse(obj, &data);
            Ok(obj)
        }
    }
}

/// The slots of a list by id: objects at their list-item base, an empty one now and then.
/// The objects are in one block, with one vtable, which leaves the data region room for a
/// map's tiles.
fn id_slots(rng: &mut Random, st: &mut State, lay: &mut Layout, k: &Kind, guests: &Guests, list_name: Option<&str>) -> Result<i64, GenError> {
    let mut vtable = 0;
    if !k.guests.is_empty() {
        let table = vtable_words(rng, k, guests);
        vtable = lay.place(rng, 4 * table.len() as i64, 0)?;
        write_words(st, vtable, &table);
    }
    let mut words = Vec::with_capacity(2 * ID_CAPACITY as usize);
    // The list's objects keep what every list's do (invariants::id_list): an object's id
    // is its slot, and a city's or a unit's owner is a player; each object is at least as
    // large as those fields.
    if list_name == Some("tile_units") {
        // The tiles' units (unit.h's TileUnits): slots of values, a unit's id and the slot
        // of the tile's next unit, or -1.
        for _ in 0..ID_SLOTS {
            let used = rng.random() < 0.8;
            let any = rng.randrange_to(ID_SLOTS);
            words.push(rng.choice(&[M32, any]));
            words.push(if used { rng.randrange_to(1165) } else { 0 });
        }
        for _ in ID_SLOTS..ID_CAPACITY {
            words.extend([M32, 0]);
        }
        let a = lay.place(rng, 4 * words.len() as i64, 0)?;
        write_words(st, a, &words);
        return Ok(a);
    }
    let owner = list_name.and_then(|n| ID_LIST_OWNERS.iter().find(|(o, _)| *o == n)).map(|(_, o)| *o);
    let size = k.n.max(ID_LIST_ITEM + 8).max(owner.map_or(0, |o| o.0 + o.1));
    let block = lay.place(rng, size * ID_SLOTS, 0)?;
    for i in 0..ID_SLOTS {
        // The fields the code reads; the others are the fill, which the fill check finds
        // read.
        let mut data = Sparse::new(size as usize);
        if vtable != 0 {
            data.put_u32(0, vtable);
        }
        data.put_u32((ID_LIST_ITEM + 4) as usize, i);
        if let Some((at, n)) = owner {
            data.put_le(at as usize, rng.randrange_to(32), n as usize);
        }
        if list_name == Some("city_list") {
            // A city's tile (city.h's x and y, words), which its lookups read: one of a
            // map's, x + y even.
            let y = rng.randrange_to(50);
            data.put_le(0x24, 2 * rng.randrange_to(25) + (y & 1), 2);
            data.put_le(0x26, y, 2);
        }
        st.write_sparse(block + size * i, &data);
        // Each object a placement of its own in the block, for the range check, which
        // reads no field past it (ranges::check).
        lay.push_span((block + size * i, block + size * (i + 1)));
        // A free slot links to the next free one, -1 at the last (id_list.h), a slot in
        // use has -1 there.
        let item = if rng.random() < 0.2 { 0 } else { block + size * i + ID_LIST_ITEM };
        words.push(if item != 0 {
            M32
        } else {
            let any = rng.randrange_to(ID_SLOTS);
            rng.choice(&[M32, any])
        });
        words.push(item);
    }
    // The slots past them as the list's reset leaves them, to its capacity (id_list.cpp's
    // start_capacity, 100).
    for _ in ID_SLOTS..ID_CAPACITY {
        words.extend([M32, 0]);
    }
    let a = lay.place(rng, 4 * words.len() as i64, 0)?;
    write_words(st, a, &words);
    Ok(a)
}

/// `n` dwords, each a choice of `pool`, at `a`.
#[inline]
fn write_choices(rng: &mut Random, st: &mut State, a: i64, pool: &[i64], n: i64) {
    let out = st.reserve(a, 4 * n as usize);
    for c in out.chunks_exact_mut(4) {
        c.copy_from_slice(&(rng.choice(pool) as u32).to_le_bytes());
    }
}

/// The stream, path or other value's bytes and NUL at an alignment of the state's.
fn place_name(rng: &mut Random, lay: &mut Layout, st: &mut State, name: &[u8]) -> Result<Val, GenError> {
    let align = rng.randrange_to(4);
    let a = lay.place(rng, name.len() as i64 + 1, align)?;
    let out = st.reserve(a, name.len() + 1);
    out[..name.len()].copy_from_slice(name);
    Ok(Val::Int(a))
}

/// The running totals of the weights that world_value picks its cases by.
const FH_IN_TABLE_CUM: [f64; 2] = [3.0, 4.0];
const FH_CUM: [f64; 6] = [12.0, 15.0, 16.0, 17.0, 18.0, 20.0];
const STREAM_CUM: [f64; 4] = [14.0, 17.0, 19.0, 20.0];
const PATH_CUM: [f64; 6] = [10.0, 13.0, 14.0, 16.0, 18.0, 19.0];
const PATTERN_CUM: [f64; 7] = [4.0, 7.0, 9.0, 12.0, 13.0, 14.0, 15.0];
const FILETIME_CUM: [f64; 4] = [10.0, 11.0, 12.0, 16.0];

/// A value of one of WORLD_KINDS from the state's stdio world: in an edge state the
/// edge'th of the kind's cases, otherwise mostly the usual one.
///
/// - fh: an open handle, a closed one, -1, _nhandle, INT32_MAX or any below _nhandle;
///   fh-in-table an open or a closed one only (for the functions that do not check);
/// - stream: one in use, one not, a standard one (_iob's first three) or one beyond _iob;
///   flush-stream one in use that fopen gave, as fflush's one caller passes the stream it
///   opened, having returned where the open failed (0x00597070); write-stream the stream
///   that the game's writers of a scenario's or a save's records write to
///   (files::write_stream);
/// - stream-index: the index in __piob of a stream there, in use or not (1, 19, 20 and the
///   last among the edge states);
/// - path: the name of a file, one that no file has, a directory, a read-only file,
///   another name, or "";
/// - fopen-mode: one of FOPEN_MODES, or random letters;
/// - find-pattern: a pattern of a directory search, a file's name, "*", "*.*", one with
///   wildcards in the middle, a name no file has, one too long for a file's or "", now and
///   then after a directory;
/// - find-handle: a search under way (or at its end), as _findfirst returns it;
/// - find-data: a _finddata_t of random bytes;
/// - filetime: a FILETIME of a file's, 0, one of 2^63 or more, which FileTimeToSystemTime
///   refuses, or one at the ends of a time_t's (files::EDGE_TIMES);
/// - prefs-key: a key of the profile table, in other case, one it has not, "Prefs Format"
///   or one too long for it;
/// - prefs-text: the preferences' value buffer, 0x100 bytes of text;
/// - prefs-line: the text reader's line, mostly that buffer, as the game has it, or
///   another;
/// - prefs-default: a string reader's default: short, with spaces at its end, all spaces,
///   or of 0xff bytes or more, around what the value buffer takes;
/// - prefs-setup: the new-game setup's bytes in place (a Sparse), random but for its
///   texts: short, filling their fields without a NUL (the seed's name running into the
///   dwords after it), with a comma and spaces, or empty.
pub fn world_value(rng: &mut Random, lay: &mut Layout, st: &mut State, w: &mut World, base: &str, edge: Option<usize>) -> Result<Val, GenError> {
    let pool_or_iob = |rng: &mut Random, pool: &[i64], iob: i64, low: i64| {
        if pool.is_empty() { iob + rng.randrange(low, files::IOB_ENTRIES) * files::FILE_STRUCT } else { rng.choice(pool) }
    };
    let (base, edge) = if base == "fh-in-table" {
        ("fh", Some(edge.unwrap_or_else(|| pick_cum(rng, &FH_IN_TABLE_CUM))))
    } else {
        (base, edge)
    };
    match base {
        "write-stream" => {
            let roomy = lay.wide_end.is_some();
            Ok(Val::Int(files::write_stream(rng, lay, st, w, roomy)?))
        }
        "input-stream" => {
            // A stream that the input functions read (_input's, _inc's): one reading, or
            // one not in use, which their first read sets up.
            let joined: Vec<i64> = w.read_streams.iter().chain(&w.idle_streams).copied().collect();
            let pool = if joined.is_empty() { &w.streams } else { &joined };
            Ok(Val::Int(pool_or_iob(rng, pool, w.iob, 0)))
        }
        "flush-stream" => {
            // A stream in use that fopen gave: none of the standard ones, in _iob or past it.
            let e = match edge {
                Some(e) => e,
                None => rng.randrange_to(2) as usize,
            };
            let opened: Vec<i64> = w.streams.iter().copied().filter(|s| !w.std_streams.contains(s)).collect();
            let chosen: Vec<i64> = opened.iter().copied().filter(|s| w.iob_streams.contains(s) == (e == 0)).collect();
            let pool = if !chosen.is_empty() {
                &chosen
            } else if !opened.is_empty() {
                &opened
            } else {
                &w.streams
            };
            Ok(Val::Int(pool_or_iob(rng, pool, w.iob, 3)))
        }
        "stream-index" => {
            // The index in __piob of a stream there, in use or not: _getstream (0x00651c75)
            // locks each from 3 on to look for a free one, _flsall (0x0064c5f6) each from 0,
            // and 0x0064b8b3 stdout's, 1. The edge states are each side of _iob's 20, which
            // _lock_file2 tells apart.
            let made: Vec<i64> = w.table.iter().enumerate().filter(|(_, a)| **a != 0).map(|(i, _)| i as i64).collect();
            let Some(last) = made.last() else {
                return Ok(Val::Int(1));
            };
            if let Some(e) = edge {
                let want = [1, 19, 20, *last][e % 4];
                if made.contains(&want) {
                    return Ok(Val::Int(want));
                }
            }
            Ok(Val::Int(rng.choice(&made)))
        }
        "fh" => {
            let e = match edge {
                Some(e) => e,
                None => pick_cum(rng, &FH_CUM),
            };
            if e == 0 && !w.open_fhs.is_empty() {
                return Ok(Val::Int(rng.choice(&w.open_fhs)));
            }
            if e == 1 && !w.closed_fhs.is_empty() {
                return Ok(Val::Int(rng.choice(&w.closed_fhs)));
            }
            // Else -1, a stream's _file where it is not open, or a handle of the table that
            // is neither (the game's handles are its streams').
            Ok(Val::Int(if (2..=4).contains(&e) { M32 } else { rng.randrange_to(w.nhandle) }))
        }
        "stream" => {
            let e = match edge {
                Some(e) if e < 4 => e,
                _ => pick_cum(rng, &STREAM_CUM),
            };
            let both = || w.streams.iter().chain(&w.idle_streams).copied();
            let chosen: Vec<i64> = match e {
                0 => w.streams.clone(),
                1 => w.idle_streams.clone(),
                2 => both().filter(|s| w.std_streams.contains(s)).collect(),
                _ => both().filter(|s| !w.iob_streams.contains(s)).collect(),
            };
            let pool = if !chosen.is_empty() {
                &chosen
            } else if !w.streams.is_empty() {
                &w.streams
            } else {
                &w.idle_streams
            };
            // A world whose __piob lists no streams (_nstream 0) still has _iob's.
            Ok(Val::Int(pool_or_iob(rng, pool, w.iob, 0)))
        }
        "path" => {
            let e = match edge {
                Some(e) => e,
                None => pick_cum(rng, &PATH_CUM),
            };
            let mut named: Vec<Cow<'static, [u8]>> = match e {
                0 => w.files.iter().filter(|f| f.1 != 0 && f.1 & fs::ATTR_DIRECTORY == 0).map(|f| f.0.clone()).collect(),
                1 => w.files.iter().filter(|f| f.1 == 0).map(|f| f.0.clone()).collect(),
                2 => w.files.iter().filter(|f| f.1 & fs::ATTR_DIRECTORY != 0).map(|f| f.0.clone()).collect(),
                3 => w.files.iter().filter(|f| f.1 & fs::ATTR_READONLY != 0).map(|f| f.0.clone()).collect(),
                4 => Vec::new(),
                _ => vec![Cow::Borrowed(&b""[..])],
            };
            if named.is_empty() {
                named.extend(files::OTHER_NAMES.iter().map(|n| Cow::Borrowed(*n)));
            }
            let name = rng.choice_ref(&named);
            place_name(rng, lay, st, name)
        }
        "fopen-mode" => {
            let made;
            let name: &[u8] = match edge {
                Some(e) => FOPEN_MODES[e],
                None if rng.random() < 0.9 => rng.choice(&FOPEN_MODES),
                None => {
                    let n = rng.randrange(1, 6) as usize;
                    const LETTERS: [i64; 13] = [
                        b'r' as i64, b'w' as i64, b'a' as i64, b'b' as i64, b'+' as i64, b't' as i64, b'c' as i64,
                        b'n' as i64, b'S' as i64, b'R' as i64, b'T' as i64, b'D' as i64, b'x' as i64,
                    ];
                    made = choice_bytes(rng, 1, &LETTERS, n);
                    &made
                }
            };
            place_name(rng, lay, st, name)
        }
        "find-pattern" => {
            let e = match edge {
                Some(e) => e,
                None => pick_cum(rng, &PATTERN_CUM),
            };
            let named: Vec<&[u8]> = w.files.iter().filter(|f| f.1 != 0).map(|f| &*f.0).collect();
            let file: &[u8] = if named.is_empty() { b"a" } else { rng.choice(&named) };
            let wild: &[u8] = rng.choice(&[&b"?"[..], b"*t*", b"b*", b"*.t?t"]);
            let name: &[u8] = [file, b"*", b"*.*", wild, b"none", b"a pattern too long", b""][e];
            if rng.random() < 0.3 {
                let full = [b"dir\\", name].concat();
                return place_name(rng, lay, st, &full);
            }
            place_name(rng, lay, st, name)
        }
        "find-handle" => {
            // The one caller (0x00593ac0) passes the search that _findfirst returned, which
            // it compared with -1.
            if w.find_handles.is_empty() {
                let mut rec = [0u8; fs::HANDLE_SIZE as usize];
                files::search(rng, &mut rec, 0);
                st.write(w.fs + fs::FS_HANDLES + w.free_handle * fs::HANDLE_SIZE, &rec);
                w.find_handles.push(fs::HANDLE_BASE + w.free_handle);
                w.free_handle += 1;
            }
            Ok(Val::Int(match edge {
                Some(e) => w.find_handles[e % w.find_handles.len()],
                None => rng.choice(&w.find_handles),
            }))
        }
        "find-data" => {
            let align = rng.randrange_to(4);
            Ok(Val::Int(lay.place(rng, fs::FIND_T, align)?))
        }
        "prefs-key" => {
            let e = match edge {
                Some(e) => e,
                None => rng.randrange_to(5) as usize,
            };
            let key: &[u8] = if w.profile.is_empty() { b"KeepRes" } else { rng.choice(&w.profile) };
            match e {
                0 => place_name(rng, lay, st, key),
                1 => {
                    let other: Vec<u8> = key.iter().map(|c| crate::paths::swapcase(*c)).collect();
                    place_name(rng, lay, st, &other)
                }
                2 => place_name(rng, lay, st, b"Missing"),
                3 => place_name(rng, lay, st, b"Prefs Format"),
                _ => place_name(rng, lay, st, &[b'k'; fs::PROFILE_KEY as usize]),
            }
        }
        "prefs-default" => {
            let e = match edge {
                Some(e) => e,
                None => rng.randrange_to(6) as usize,
            };
            // A name of the d's and the spaces: its length in d's, then in spaces.
            let (ds, spaces) = [(3, 0), (3, 2), (0, 3), (0xff, 0), (0xfe, 1), (0x140, 2)][e];
            let mut name = vec![b'd'; ds];
            if e < 2 {
                name.copy_from_slice(b"def");
            }
            name.resize(ds + spaces, b' ');
            place_name(rng, lay, st, &name)
        }
        "prefs-setup" => Ok(Val::Bytes(prefs_setup(rng, edge))),
        "prefs-text" | "prefs-line" => {
            if base == "prefs-line" && w.prefs_text != 0 && (edge == Some(0) || edge.is_none() && rng.random() < 0.8) {
                return Ok(Val::Int(w.prefs_text));
            }
            // A block of the heap, as the game's is, with its header's size before it (which
            // a trim of an empty value reads the last byte of).
            let align = rng.randrange_to(4);
            let a = lay.place(rng, 0x104, align)? + 4;
            let mut out = Vec::with_capacity(0x104);
            out.extend_from_slice(&0x111u32.to_le_bytes());
            files::text_bytes_into(rng, 0xff, &mut out);
            out.push(0);
            st.write(a - 4, &out);
            if base == "prefs-text" {
                w.prefs_text = a;
            }
            Ok(Val::Int(a))
        }
        "filetime" => {
            let e = match edge {
                Some(e) => e,
                None => pick_cum(rng, &FILETIME_CUM),
            };
            let times = [
                rng.choice(&w.times),
                0,
                1u64 << 63 | rng.getrandbits(63) as u64,
                rng.choice(&files::EDGE_TIMES),
            ];
            let align = rng.randrange_to(4);
            let a = lay.place(rng, 8, align)?;
            st.write(a, &times[e].to_le_bytes());
            Ok(Val::Int(a))
        }
        _ => panic!("no such world kind: {base}"),
    }
}

/// prefs-setup's bytes.
fn prefs_setup(rng: &mut Random, edge: Option<usize>) -> Sparse {
    let e = match edge {
        Some(e) => e,
        None => rng.randrange_to(4) as usize,
    };
    let mut b = Sparse::new(files::NEW_GAME_SIZE as usize);
    let mut short = Vec::new();
    for (at, n) in files::NEW_GAME_TEXTS {
        let at = at as usize;
        let n = n as usize;
        let k = rng.randrange(1, 8) as usize;
        short.clear();
        files::text_bytes_into(rng, k, &mut short);
        for c in &mut short {
            if *c == 0 {
                *c = b'.';
            }
        }
        short.truncate(n - 1);
        // The longest the set-up's text fields take, with their NUL.
        let filled = [b'n'; 0x28];
        let s: &[u8] = match e {
            0 => &short,
            1 => &filled[..n - 1],
            2 => b" a, b ",
            _ => b"",
        };
        b.put(at, s);
        if s.len() < n {
            b.put(at + s.len(), &[0]);
        }
    }
    // Its numbers (game.h, NewGameLayout), each key's that the writing saves: the defaults
    // or others the set-up's screens choose.
    for (at, choices) in files::NEW_GAME_NUMBERS {
        b.put_u32(at as usize, rng.choice(choices) & M32);
    }
    for at in [0x10, 0x1E4] {
        for k in 0..31 {
            let any = rng.randrange(1, 32);
            b.put_u32(at + 4 * k, rng.choice(&[-1, -1, any]) & M32);
        }
    }
    b
}

/// `v - (1 << 32) if v & 1 << 31 else v`.
#[inline]
pub fn signed(v: i64) -> i64 {
    if v & 1 << 31 != 0 { v - (1 << 32) } else { v }
}

/// The map's own fields that map_object and map_world_object set.
fn map_fields(data: &mut Sparse, count: i64, tiles: i64, height: i64, width: i64, flags: i64) {
    data.put_le(MAP_TILE_COUNT as usize, count, 2);
    data.put_u32(MAP_TILES as usize, tiles);
    data.put_u32(MAP_HEIGHT as usize, height);
    data.put_u32(MAP_WIDTH as usize, width);
    data.put_u32(MAP_WRAP as usize, flags);
}

/// A map's bytes (MAP_SIZE), its tiles placed, and its width, height and tile count:
/// MAP_EDGES[edge], or a random map, mostly a small one, with as many tiles as its size
/// gives.
pub fn map_object(rng: &mut Random, lay: &mut Layout, st: &mut State, edge: Option<usize>) -> Result<(Sparse, i64, i64, i64), GenError> {
    let (width, height, flags) = match edge {
        Some(e) => MAP_EDGES[e],
        None => {
            let w = if rng.random() < 0.8 { 64 } else { 80 };
            let width = map_side(rng, w);
            let h = if rng.random() < 0.85 { 40 } else { 16 };
            let height = map_side(rng, h);
            // The wrap flags' bits (map.h): the world setup's two and the constructor's bit 2.
            (width, height, rng.randrange_to(8))
        }
    };
    let count = (width >> 1) * height;
    let mut data = Sparse::new(MAP_SIZE as usize);
    // A game's map has every tile pointer set (the largest map's tiles are too many to place
    // each): each one of a small pool of tiles, whose bytes the coordinate helpers never read.
    let mut pool = [0i64; 4];
    let n = count.min(4) as usize;
    for p in &mut pool[..n] {
        *p = lay.place(rng, TILE.size, 0)?;
        let tile = world::method_tile(rng);
        st.write_sparse(*p, &tile);
    }
    let tiles = lay.place(rng, 4 * count, 0)?;
    write_choices(rng, st, tiles, &pool[..n], count);
    map_fields(&mut data, count, tiles, height, width, flags);
    Ok((data, width, height, count))
}

/// A list by id (id-list), with the tile units' no_unit after it, -1, which the start-up writes
/// (0x004c8f10; its static initialiser leaves 0): with ID_LIST_SLOTS slots of random words, 0 now
/// and then, or none (id_list.h's slots), and its last slot ID_LIST_LASTS[edge // 2], with slots
/// for an even edge; random ones mostly have slots, and a last from -1 to the end of them.
pub fn id_list_object(rng: &mut Random, lay: &mut Layout, st: &mut State, edge: Option<usize>) -> Result<i64, GenError> {
    let (has_slots, last) = match edge {
        Some(e) => (e % 2 == 0, ID_LIST_LASTS[e / 2]),
        None => {
            let has = rng.random() < 0.9;
            (has, rng.randrange(-1, ID_LIST_SLOTS) & M32)
        }
    };
    let mut slots = 0;
    if has_slots {
        let mut words = [0i64; 2 * ID_LIST_SLOTS as usize];
        for w in &mut words {
            *w = if rng.random() < 0.2 { 0 } else { rng.getrandbits(32) };
        }
        slots = lay.place(rng, 4 * words.len() as i64, 0)?;
        write_words(st, slots, &words);
    }
    let mut data = Sparse::new(0x1C);
    data.put_u32(0x04, slots);
    data.put_u32(0x10, last);
    data.put_u32(0x18, M32);
    let a = lay.place(rng, 0x1C, 0)?;
    st.write_sparse(a, &data);
    if slots == 0 {
        st.mark_reached(
            Where::Address(a + 4),
            "a list's slots before its first allocation: the tile units' global, zero until the game's reset \
             allocates them (0x004c8da0), or a city's citizens, which its construction leaves without \
             (civ3/game/city.cpp); the lookups check for none",
            4,
        );
    }
    Ok(a)
}

/// The game's victory conditions (game.h's unknown_340, the GAME section's from cities to
/// eliminate on): the stock rules' values.
pub const GAME_VICTORY_CONDITIONS: i64 = 0x340;
pub const VICTORY_CONDITIONS: [i64; 11] = [1, 20000, 100000, 66, 66, 10, 10, 5, 100, 25, 1000];

/// A game object (game): random bytes, but for its arrays of GAME_ARRAY elements each (the
/// real games': game_element) and its victory conditions, the stock rules' or now and then
/// others of the real games'.
pub fn game_object(rng: &mut Random, lay: &mut Layout, st: &mut State) -> Result<i64, GenError> {
    let mut data = Sparse::new(GAME_SIZE as usize);
    for off in GAME_ARRAYS {
        let at = lay.place(rng, 4 * GAME_ARRAY, 0)?;
        data.put_u32(off as usize, at);
        // Their elements as the real games have them (ranges.bin): those the code reads
        // decide (the city that has a wonder, who knows a tech).
        if off == GAME_PER_BUILDING_FLAGS {
            let out = st.reserve(at, 4 * GAME_ARRAY as usize);
            for c in out {
                *c = rng.choice(&[0, 0, 1]);
            }
        } else {
            let out = st.reserve(at, 4 * GAME_ARRAY as usize);
            for c in out.chunks_exact_mut(4) {
                c.copy_from_slice(&(game_element(rng, off) as u32).to_le_bytes());
            }
        }
    }
    for (i, v) in VICTORY_CONDITIONS.into_iter().enumerate() {
        let v = if rng.random() < 0.8 { v } else { rng.choice(&[0, 1, 5, 10, 25, 100, 1000]) };
        data.put_u32(GAME_VICTORY_CONDITIONS as usize + 4 * i, v);
    }
    let a = lay.place(rng, GAME_SIZE, 0)?;
    st.write_sparse(a, &data);
    Ok(a)
}

/// The history (history): random bytes, but for its list of turns, none (edge 0) or a few of
/// random bytes (edge 1), each the next's, the last's next null.
pub fn history_object(rng: &mut Random, lay: &mut Layout, st: &mut State, edge: Option<usize>) -> Result<i64, GenError> {
    let mut data = Sparse::new(HISTORY_SIZE as usize);
    let n = match edge {
        Some(e) => {
            let any = rng.randrange(1, 4);
            [0, any][e]
        }
        None => rng.choice(&[0, 1, 2, 3]),
    };
    let mut turns = [0i64; 3];
    for t in &mut turns[..n as usize] {
        *t = lay.place(rng, HISTORY_TURN_SIZE, 0)?;
    }
    let turns = &turns[..n as usize];
    for (i, t) in turns.iter().enumerate() {
        st.write_le(t + 4, turns.get(i + 1).copied().unwrap_or(0), 4);
    }
    // Its count of turns and the players they have counted, which a turn's addition adds to,
    // and its top cities, which their ranking sets.
    data.put_u32(0x1C, n + rng.choice(&[0, 0, 5, 100]));
    data.put_u32(0x20, if n != 0 { rng.getrandbits(8) << 1 } else { 0 });
    for k in 0..5 {
        data.put_u32(0x2C + 4 * k, rng.choice(&[-1, 0, 1, 2]));
    }
    data.put_u32(0x24, turns.first().copied().unwrap_or(0));
    data.put_u32(0x28, turns.last().copied().unwrap_or(0));
    let a = lay.place(rng, HISTORY_SIZE, 0)?;
    st.write_sparse(a, &data);
    Ok(a)
}

/// The trade network (trade-net): random bytes, and as its connections of the first
/// TRADE_CITIES cities, mostly none, a player's bit or two, or random bits; and the 32
/// players' wars, which the removal of a city's connections asks of each player in the game,
/// both ways as a game's (invariants::wars).
pub fn trade_net_object(rng: &mut Random, lay: &mut Layout, st: &mut State, places: &Places) -> Result<i64, GenError> {
    let wars = invariants::wars(rng, 1.0 / 3.0, 32);
    let players = places["players"];
    for (k, row) in wars.iter().enumerate() {
        st.write(players + invariants::PLAYER_SIZE * k as i64 + invariants::PLAYER_AT_WAR, row);
    }
    let mut data = Sparse::new(TRADE_NET_SIZE as usize);
    for row in 0..TRADE_CITIES {
        for column in 0..TRADE_CITIES {
            let r = rng.random();
            let v = if r < 0.4 {
                0
            } else if r < 0.9 {
                let a = rng.randrange_to(32);
                1i64 << a | 1i64 << rng.randrange_to(32)
            } else {
                rng.getrandbits(32)
            };
            data.put_u32((TRADE_CONNECTIONS + 4 * (512 * row + column)) as usize, v);
        }
    }
    let a = lay.place(rng, TRADE_NET_SIZE, 0)?;
    st.write_sparse(a, &data);
    Ok(a)
}

/// A landmass (continent): random bytes but for whether it is land and its count of tiles, of
/// the sizes the map's code compares with.
pub fn continent_object(rng: &mut Random, lay: &mut Layout, st: &mut State) -> Result<i64, GenError> {
    let land = rng.randrange_to(2);
    let tiles = rng.choice(&[1, 5, 20, 21, 37, 75, 200, 1500]);
    let a = lay.place(rng, MAP_CONTINENT_SIZE, 0)?;
    st.write_packed(a + 0x20, "<ii", &[land, tiles]);
    Ok(a)
}

/// A city (trade-city): random bytes, but its id, one of TRADE_CITIES, and its owner, mostly a
/// player's index.
pub fn trade_city_object(rng: &mut Random, lay: &mut Layout, st: &mut State) -> Result<i64, GenError> {
    let id = rng.randrange_to(TRADE_CITIES);
    let owner = if rng.random() < 0.9 { rng.randrange_to(32) } else { rng.randrange_to(256) };
    let a = lay.place(rng, TRADE_CITY_SIZE, 0)?;
    st.write_le(a + TRADE_CITY_ID, id, 4);
    st.write_le(a + TRADE_CITY_OWNER, owner, 1);
    Ok(a)
}

/// A map whose tiles' vtable holds the callbacks of `k` (map-tiles), as map_object's: of
/// MAP_TILES_EDGES[edge]'s size or a small one, with as many tiles as its size gives, each one
/// of a pool of world::method_tile's, and random bytes but for its tile count and tiles, its
/// landmasses' count: none or a few, by unknown_230, or where that is 0 by landmasses.last -
/// landmasses.free_count + 1, and its landmasses (MAP_CONTINENTS_MAX of random bytes); its
/// WRLD record and its landmasses' list as the constructor makes them; its own vtable has
/// map_record at 0x8c, and its resources' counts are MAP_RESOURCES random ints or now and then
/// null.
pub fn map_tiles_object(rng: &mut Random, lay: &mut Layout, st: &mut State, edge: Option<usize>, k: &Kind, guests: &Guests) -> Result<(Sparse, i64, i64, i64), GenError> {
    let (width, height) = match edge {
        Some(e) => MAP_TILES_EDGES[e],
        None => {
            let w = map_side(rng, 20);
            (w, map_side(rng, 20))
        }
    };
    let count = (width >> 1) * height;
    let table = vtable_words(rng, k, guests);
    let vtable = lay.place(rng, 4 * table.len() as i64, 0)?;
    write_words(st, vtable, &table);
    let mut pool = [0i64; 4];
    let n = count.max(1).min(4) as usize;
    for p in &mut pool[..n] {
        let mut tile = world::method_tile(rng);
        const { TILE.f("vtable") }.set(&mut tile, vtable);
        *p = lay.place(rng, TILE.size, 0)?;
        st.write_sparse(*p, &tile);
    }
    let tiles = lay.place(rng, 4 * count.max(1), 0)?;
    write_choices(rng, st, tiles, &pool[..n], count.max(1));
    let mut data = Sparse::new(MAP_TILES_SIZE as usize);
    // Its other fields: those of WMAP, which its writer writes, a real scenario's (real_biq)
    // but for the size, the others 0.
    data.put(0, &[0; MAP_TILES_SIZE as usize]);
    let wmap = real_biq::file_records("WMAP");
    if !wmap.is_empty() {
        let body = rng.choice_ref(wmap);
        let mut word = [0u8; 4];
        let m = body.len().min(4);
        word[..m].copy_from_slice(&body[..m]);
        let n = u32::from_le_bytes(word) as usize;
        if n < 0x100 {
            let fields = body.get(4 + 4 * n..).unwrap_or(&[]);
            if fields.len() >= 0xA4 {
                data.put(0x150, &fields[..4]);
                data.put(0x158, &fields[8..0x18]);
                data.put(0x16C, &fields[0x1C..0xA4]);
            }
        }
    }
    data.put_le(MAP_TILE_COUNT as usize, count, 2);
    data.put_u32(MAP_TILES as usize, tiles);
    data.put_u32(MAP_WIDTH as usize, width);
    data.put_u32(MAP_HEIGHT as usize, height);
    // The landmasses' range as the game's maps have it, from 0 or none (-1), and no more than
    // the map's landmasses below.
    let high = rng.randrange(-1, MAP_CONTINENTS_MAX);
    let landmasses = if rng.random() < 0.6 { 0 } else { rng.choice(&[1, 2, 3]) };
    data.put_u32(MAP_LANDMASS_LOW as usize, 0);
    data.put_u32(MAP_LANDMASS_HIGH as usize, high);
    data.put_le(MAP_LANDMASS_COUNT as usize, landmasses, 2);
    data.put_u32(MAP_WORLD_RECORD as usize, game_place(MAP_IO_VTABLE));
    data.put_u32((MAP_WORLD_RECORD + IO_FOURCC) as usize, WRLD);
    data.put_u32(MAP_LANDMASSES as usize, game_place(LANDMASS_LIST_VTABLE));
    data.put_u32((MAP_LANDMASSES + LIST_FREE_HEAD) as usize, M32);
    // The map's vtable is its slot 0x8c alone: the data region has no room for the slots below
    // it, which nothing reads.
    let slot = lay.place(rng, 4, 0)?;
    st.write_le(slot, guests["map_record"].entry(), 4);
    let own = slot - 0x8C;
    // The resources' counts and the landmasses: any, as their writers write them.
    let counts = if rng.random() < 0.2 { 0 } else { lay.place(rng, 4 * MAP_RESOURCES, 0)? };
    if counts != 0 {
        world::write_random(rng, st, counts, 4 * MAP_RESOURCES as usize);
    }
    let continents = lay.place(rng, MAP_CONTINENT_SIZE * MAP_CONTINENTS_MAX, 0)?;
    world::write_random(rng, st, continents, (MAP_CONTINENT_SIZE * MAP_CONTINENTS_MAX) as usize);
    data.put_u32(0, own);
    data.put_u32(MAP_RESOURCE_COUNTS as usize, counts);
    data.put_u32(MAP_CONTINENTS as usize, continents);
    Ok((data, width, height, count))
}

/// A world's map's size, tiles and pool, for the units' worlds.
#[derive(Clone, Debug)]
pub struct WorldMap {
    pub width: i64,
    pub height: i64,
    pub flags: i64,
    pub tiles: Vec<i64>,
    pub pool: Vec<i64>,
    pub array: i64,
    pub dummy: i64,
    pub vtable: i64,
}

/// A world's map, as map_object's: WORLD_MAP_EDGES[edge] or a random small one, with as many
/// tiles as its size gives, each one of a pool of tiles (world::world_tile) whose vtable holds
/// the copies of the game's methods of world::TILE_WORLD_SLOTS and the guests tile_overlays,
/// tile_terrain_type and those of a building and the owners of its city and building; and the
/// dummy tile, which the lookups give off the map, such a tile too. ctx.world_map has its size,
/// tiles and pool, for the units' worlds (unit_queries).
pub fn map_world_object(rng: &mut Random, lay: &mut Layout, st: &mut State, edge: Option<usize>, guests: &Guests, places: &Places, ctx: &mut Ctx) -> Result<(Sparse, i64, i64, i64), GenError> {
    let (width, height, flags) = match edge {
        Some(e) => WORLD_MAP_EDGES[e],
        None => {
            let w = map_side(rng, 24);
            let h = map_side(rng, 24);
            (w, h, rng.randrange_to(4))
        }
    };
    let count = (width >> 1) * height;
    // The other slots are the driver's fill, which a call through faults.
    let vtable = lay.place(rng, 4 * world::TILE_SLOTS, 0)?;
    let mut table = Sparse::new(4 * world::TILE_SLOTS as usize);
    for (slot, name) in world::TILE_WORLD_SLOTS {
        table.put_u32(slot as usize, guests[name].entry());
    }
    table.put_u32(world::TILE_OVERLAYS_SLOT as usize, guests["tile_overlays"].entry());
    table.put_u32(world::TILE_TERRAIN_TYPE_SLOT as usize, guests["tile_terrain_type"].entry());
    // set_flags, which a city's pollution calls, and clear_flags, a callback whose calls the
    // call log has; and so the setters of the tile's building, camp's tribe, resource and city,
    // which the buildings' removals, a camp's capture, a hut's gold and a new city call.
    let thiscall4 = guests["thiscall4"].entry();
    table.put_u32(world::TILE_SET_FLAGS_SLOT as usize, thiscall4);
    table.put_u32(world::TILE_CLEAR_FLAGS_SLOT as usize, thiscall4);
    let thiscall1 = guests["thiscall1"].entry();
    for slot in world::TILE_SETTER_SLOTS {
        table.put_u32(slot as usize, thiscall1);
    }
    let rule = guests["tile_terrain_rule"].entry();
    table.put_u32(world::TILE_TERRAIN_RULE_SLOT as usize, rule);
    table.put_u32(world::TILE_TERRAIN_RULE_74_SLOT as usize, rule);
    table.put_u32(world::TILE_SET_TERRAIN_SLOT as usize, guests["tile_set_terrain"].entry());
    table.put_u32(world::TILE_HAS_BUILDING_SLOT as usize, guests["tile_has_building_guest"].entry());
    table.put_u32(world::TILE_CITY_OWNER_SLOT as usize, guests["tile_city_owner_guest"].entry());
    table.put_u32(world::TILE_BUILDING_OWNER_SLOT as usize, guests["tile_building_owner_guest"].entry());
    st.write_sparse(vtable, &table);
    let n = count.min(world::TILE_POOL) as usize;
    let mut pool = Vec::with_capacity(n);
    for _ in 0..n {
        let at = lay.place(rng, TILE.size, 0)?;
        pool.push(at);
        let tile = world::world_tile(rng, vtable);
        st.write_sparse(at, &tile);
    }
    let tiles = lay.place(rng, 4 * count, 0)?;
    let mut by_index = Vec::with_capacity(count as usize);
    for _ in 0..count {
        by_index.push(rng.choice(&pool));
    }
    write_words(st, tiles, &by_index);
    let dummy = places["dummy_tile"];
    let tile = world::world_tile(rng, vtable);
    st.write_sparse(dummy, &tile);
    ctx.world_map = Some(WorldMap { width, height, flags, tiles: by_index, pool, array: tiles, dummy, vtable });
    let mut data = Sparse::new(MAP_SIZE as usize);
    map_fields(&mut data, count, tiles, height, width, flags);
    // Its seed, which the renderers vary the art by, in the real games' range: from the tiles'
    // place, so that the other draws stay as they were.
    data.put_u32(MAP_SEED as usize, tiles * 0x9E3779B1 % 187637349);
    // And its world size, a WSIZ index of the five (city_turn.rs).
    data.put_u32(MAP_WORLD_SIZE as usize, rng.randrange_to(5));
    Ok((data, width, height, count))
}

/// Those of (0, 1, last, middle) on a map's `size`, or [0].
#[inline]
fn on_map(size: i64) -> ([i64; 5], usize) {
    let mut on = [0i64; 5];
    let mut n = 0;
    for v in [0, 1, size - 1, size.div_euclid(2)] {
        if 0 <= v && v < size {
            on[n] = v;
            n += 1;
        }
    }
    if n == 0 {
        n = 1;
    }
    (on, n)
}

/// A coordinate on a map `size` tiles across (its width or height): on the map, as the game's
/// callers pass them (the record of real games has no other, ranges.rs), its edges and middle
/// among the edge cases; with `off` 1 (map-x:off), of a function that the game also calls off the
/// map (a neighbour of an edge tile to wrap, a test of the bounds), one on the map or a few tiles
/// off it; with `off` 2 (map-x:none), of one whose callers pass -1 for none, on the map or -1.
pub fn coordinate(rng: &mut Random, size: i64, edge: Option<usize>, off: i64) -> i64 {
    let (mut on, n) = on_map(size);
    if off == 2 {
        on[n] = M32;
        return match edge {
            Some(e) => on[e % (n + 1)],
            None => {
                if rng.random() < 0.85 { rng.randrange_to(size.max(1)) } else { M32 }
            }
        };
    }
    if off == 0 {
        return match edge {
            Some(e) => on[e % n],
            None => rng.randrange_to(size.max(1)),
        };
    }
    let edges = [-1, 0, 1, size - 1, size, size + 1, size.div_euclid(2), -2].map(|v: i64| v & M32);
    if let Some(e) = edge {
        return edges[e % edges.len()];
    }
    if rng.random() < 0.85 { rng.randrange(-3, size.max(0) + 3) & M32 } else { rng.choice(&edges) }
}

/// An index of a map's tiles, as coordinate(): one of them, with `off` 1 one of them or just past
/// either end, with 2 one of them or -1.
pub fn tile_index(rng: &mut Random, count: i64, edge: Option<usize>, off: i64) -> i64 {
    let (mut on, n) = on_map(count);
    if off == 2 {
        on[n] = M32;
        return match edge {
            Some(e) => on[e % (n + 1)],
            None => {
                if rng.random() < 0.85 { rng.randrange_to(count.max(1)) } else { M32 }
            }
        };
    }
    if off == 0 {
        return match edge {
            Some(e) => on[e % n],
            None => rng.randrange_to(count.max(1)),
        };
    }
    let edges = [-1, 0, 1, count - 1, count, count + 1].map(|v: i64| v & M32);
    if let Some(e) = edge {
        return edges[e % edges.len()];
    }
    if rng.random() < 0.85 { rng.randrange(-2, count + 3) & M32 } else { rng.choice(&edges) }
}

/// An arena placed in the data region, and its free bytes (signed): ARENA_EDGES[edge], or a random
/// arena, mostly one whose growths the stubs' heap can give, with some of its buffer free.
pub fn arena_object(rng: &mut Random, lay: &mut Layout, st: &mut State, edge: Option<usize>) -> Result<(i64, i64), GenError> {
    let (size, free, flags) = match edge {
        Some(e) => {
            let (size, free, flags) = ARENA_EDGES[e];
            (size, signed(free), flags)
        }
        None => {
            let size = if rng.random() < 0.9 { rng.randrange_to(HEAP_SIZE) } else { rng.getrandbits(32) };
            let free = rng.randrange(-0x10, size.min(HEAP_SIZE) + 1);
            let flags = rng.randrange_to(0x100) & !1;
            (size, free, flags | i64::from(rng.random() < 0.2))
        }
    };
    let mut data = Sparse::new(ARENA_SIZE as usize);
    let buffer = if size != 0 { rng.getrandbits(32) } else { 0 };
    // Its next free byte, the buffer's after the bytes in use (0x00607970 hands it out and moves
    // it on).
    let used = (buffer + (size - free)) & M32;
    data.put_le(ARENA_FLAGS as usize, flags, 1);
    data.put_u32(ARENA_BUFFER as usize, buffer);
    data.put_u32(ARENA_NEXT as usize, used);
    data.put_u32(ARENA_BYTES as usize, size & M32);
    data.put_u32(ARENA_FREE as usize, free & M32);
    let a = lay.place(rng, ARENA_SIZE, 0)?;
    st.write_sparse(a, &data);
    Ok((a, free))
}

/// A size asked of an arena with `free` bytes free: the edge'th of the edge cases around it in an
/// edge state, or mostly one around it.
pub fn arena_size(rng: &mut Random, free: i64, edge: Option<usize>) -> i64 {
    // Never 0 or negative: its calls ask for their classes' constant sizes (3 to 100, arena_new's
    // 16 and 28) or a string's length and its NUL (0x00601810's callers, the strings' copies).
    if let Some(e) = edge {
        let edges = [1, 2, free - 1, free, free + 1, free + ARENA_GROWTH, free + ARENA_GROWTH + 1, free + 4 * ARENA_GROWTH, 3, 100, 1 << 20];
        return edges[e].max(1);
    }
    let r = rng.random();
    if r < 0.7 {
        return (free + rng.randrange(-4, 3 * ARENA_GROWTH)).max(1);
    }
    if r < 0.85 { rng.randrange(1, 0x40) } else { rng.randrange(1, 1 << 20) }
}

/// A DataIO object placed in the data region, with its block, and a record of its for each of
/// `record_edges`: DATAIO_EDGES[edge] and RECORD_EDGES[record edge], or random ones. Each record
/// has room for the object's block, and in some random states the first overlaps the block.
pub fn dataio_object(rng: &mut Random, lay: &mut Layout, st: &mut State, edge: Option<usize>, record_edges: &[Option<usize>]) -> Result<(i64, Vec<i64>), GenError> {
    let (size, has_block) = match edge {
        Some(e) => DATAIO_EDGES[e],
        None => {
            let r = rng.random();
            let size = if r < 0.7 {
                rng.randrange(1, 0x100)
            } else if r < 0.8 {
                rng.randrange(0x100, DATAIO_BLOCK_MAX + 1)
            } else if r < 0.9 {
                0
            } else {
                rng.randrange(0x80000000, 1 << 32)
            };
            (size, rng.random() >= 0.1)
        }
    };
    let fourcc = rng.getrandbits(32);
    // What a block of the size holds, and what a record of it copies.
    let n = if 0 < signed(size) && signed(size) <= DATAIO_BLOCK_MAX { signed(size) } else { 0 };
    let mut sizes = Vec::with_capacity(record_edges.len());
    let mut fourccs = Vec::with_capacity(record_edges.len());
    for e in record_edges {
        let (rsize, change) = match e {
            Some(e) => {
                let (how, change) = RECORD_EDGES[*e];
                let rsize = match how {
                    RecordSize::Abs(v) => v,
                    RecordSize::Rel(v) => (n + v).max(0),
                };
                (rsize, change)
            }
            None => {
                let change = if rng.random() < 0.8 {
                    0
                } else {
                    let any = rng.getrandbits(32);
                    rng.choice(&[0x01, 0x80, 0x0100, 0x01000000, any])
                };
                let r = rng.random();
                let rsize = if r < 0.6 {
                    n
                } else {
                    let any = rng.randrange_to(2 * n + 9);
                    rng.choice(&[0, 1, (n - 1).max(0), n + 1, any, 0x7FFFFFFF])
                };
                (rsize, change)
            }
        };
        sizes.push(rsize);
        fourccs.push(fourcc ^ change);
    }
    let overlap = edge.is_none() && !record_edges.is_empty() && rng.random() < 0.25;
    // The block's bytes and the records' after their headers are random ones of the state's (a
    // save's data, which the copies take whole).
    let mut records = Vec::with_capacity(record_edges.len());
    let block;
    if overlap {
        // One region that holds the block and the first record, each at an offset of its own, so
        // that they overlap either way.
        let room = RECORD_HEADER + n + 24;
        let region = lay.place(rng, room, 0)?;
        world::write_random(rng, st, region, room as usize);
        records.push(region + rng.randrange_to(17));
        // Half of them with the block 1 to 4 bytes above the record's bytes, which a copy that is
        // not forwards gets wrong.
        block = if rng.random() < 0.5 {
            records[0] + RECORD_HEADER + rng.randrange(1, 5)
        } else {
            region + rng.randrange_to(RECORD_HEADER + 17)
        };
    } else {
        let align = rng.randrange_to(4);
        block = lay.place(rng, n.max(1), align)?;
        world::write_random(rng, st, block, n.max(1) as usize);
    }
    for _ in records.len()..record_edges.len() {
        let room = RECORD_HEADER + n + rng.randrange_to(9);
        let end = if edge.is_none() && rng.random() < 0.25 { Some(DATA_END - rng.randrange_to(4)) } else { None };
        let align = rng.randrange_to(4);
        let at = lay.place_at(rng, room, align, end)?;
        records.push(at);
        world::write_random(rng, st, at, room as usize);
    }
    for k in 0..records.len() {
        st.write_packed(records[k], "<II", &[fourccs[k], sizes[k]]);
    }
    let obj = {
        let mut data = Sparse::new(DATAIO_SIZE as usize);
        data.put_u32(DATAIO_FOURCC as usize, fourcc);
        data.put_u32(DATAIO_BYTES as usize, size);
        data.put_u32(DATAIO_BEGIN as usize, if has_block { block } else { 0 });
        let obj = lay.place(rng, DATAIO_SIZE, 0)?;
        st.write_sparse(obj, &data);
        obj
    };
    Ok((obj, records))
}

/// A tile (world::TILE) placed in the data region, a world's (world::world_tile; a read's tile is a
/// new one, reset, which is such a tile too), with the callbacks of `k` in its vtable, and the
/// address of its DataIO; and its four records for each of `record_edges` (TILE_RECORD_EDGES, or
/// random ones), one after the other with room after them.
pub fn tile_io_object(rng: &mut Random, lay: &mut Layout, st: &mut State, k: &Kind, guests: &Guests, edge: Option<usize>, record_edges: &[Option<usize>]) -> Result<(i64, Vec<i64>), GenError> {
    let mut data = world::world_tile(rng, 0);
    let has_effect = match edge {
        Some(e) => e == 1,
        None => rng.random() < 0.5,
    };
    // An effect on it is an object of the tile effects' (map.h), which the record's read passes to
    // their removal, a stub.
    let effect = if has_effect { lay.place(rng, 0x20, 0)? } else { 0 };
    const { TILE.f("effect") }.set(&mut data, effect);
    let fourcc = if rng.random() < 0.8 { world::TILE_FOURCC } else { rng.getrandbits(32) };
    const { TILE.f("io") }.set_at(&mut data, fourcc, const { world::DATAIO.offset("fourcc", 0) / 4 });
    let words = vtable_words(rng, k, guests);
    let vtable = lay.place(rng, 4 * words.len() as i64, 0)?;
    write_words(st, vtable, &words);
    const { TILE.f("vtable") }.set(&mut data, vtable);
    let obj = lay.place(rng, TILE.size, 0)?;
    st.write_sparse(obj, &data);
    let mut records = Vec::with_capacity(record_edges.len());
    for e in record_edges {
        let (version, changed, delta, other, gap) = match e {
            Some(e) => TILE_RECORD_EDGES[*e],
            None => {
                let version = if rng.random() < 0.7 {
                    6
                } else {
                    let any = rng.getrandbits(8);
                    rng.choice(&[0, 2, 3, 4, 5, 7, -1, any])
                };
                let changed = if rng.random() < 0.15 { Some(rng.randrange_to(4) as usize) } else { None };
                let any = rng.randrange(-4, 9);
                let delta = rng.choice(&[-1, 1, DELTA_EMPTY, any]);
                let other = if rng.random() < 0.1 { Some(rng.randrange_to(4) as usize) } else { None };
                (version, changed, delta, other, rng.random() < 0.3)
            }
        };
        // Each block's header and body, a saved tile's bytes (record_tile) with the record version:
        // a gap and the room after them are the driver's fill, which nothing reads; a longer body's
        // last byte too.
        let body = record_tile(rng);
        // (at, fourcc, size, its first field) of each block.
        let mut parts = [(0i64, 0i64, 0i64, 0i64); 4];
        let mut at = 0;
        let mut version_at = None;
        for (n, (start, size)) in world::TILE_BLOCKS.into_iter().enumerate() {
            if n == 3 && gap {
                at += 12;
            }
            let mut size = size;
            if Some(n) == changed {
                size = if delta == DELTA_EMPTY { 0 } else { (size + delta).max(0) };
            }
            let tag = fourcc ^ if Some(n) == other { rng.getrandbits(32) | 1 } else { 0 };
            parts[n] = (at, tag, size, start);
            if n == 0 && size > 0x1C {
                version_at = Some(at + 8 + 0x1C);
            }
            at += 8 + size;
        }
        let mut out = Sparse::new((at + 16) as usize);
        for (n, (o, tag, size, start)) in parts.into_iter().enumerate() {
            out.put_u32(o as usize, tag);
            out.put_u32(o as usize + 4, size);
            let end = (start + size).min(TILE.size);
            out.put(o as usize + 8, &body[start as usize..end as usize]);
            if n == 0
                && let Some(v) = version_at
            {
                out.put(v as usize, &[version as u8]);
            }
        }
        let align = rng.randrange_to(4);
        let a = lay.place(rng, at + 16, align)?;
        records.push(a);
        st.write_sparse(a, &out);
    }
    Ok((obj + world::TILE_IO, records))
}

/// A tile's bytes as a save has them, for its records' bodies: a world's tile (world::world_tile),
/// the two fields nothing writes as 0, and its old flags the flags it had before version 4
/// (overlays, terrain and features in one word) or, now and then, as the reset leaves them, 0; the
/// padding after its seen overlays 0.
pub fn record_tile(rng: &mut Random) -> Vec<u8> {
    const FLAGS: world::Field = TILE.f("flags");
    let mut data = world::world_tile(rng, 0);
    const { TILE.f("unknown_06") }.set(&mut data, 0);
    const { TILE.f("unknown_21") }.set(&mut data, 0);
    let old = FLAGS.get(&data, 0) & 0xE00000FF | FLAGS.get(&data, 1) & 0xFF00 | FLAGS.get(&data, 2) & 0x5FFF8000;
    let old = if rng.random() < 0.8 { old } else { 0 };
    const { TILE.f("old_flags") }.set(&mut data, old);
    data.data
}

/// A value of a one-of kind: its edge-th, or mostly one of them, else (one-of, not only-of) one of
/// `other`, the values outside them that real games pass (ranges::recorded_outside).
pub fn one_of(rng: &mut Random, k: &Kind, edge: Option<usize>, other: &[i64]) -> i64 {
    if let Some(e) = edge {
        return k.values[e];
    }
    if k.n != 0 || other.is_empty() || rng.random() < 0.9 { rng.choice(&k.values) } else { rng.choice(other) & M32 }
}

/// A unit (world::unit_object) with the callbacks of `k` in its escorters' vtable, its records, and
/// escorters in the unit list whose slots and last are `unit_list`; with `loaded`, a new one that the
/// load reads a record of the save format `major` into.
#[allow(clippy::too_many_arguments)]
pub fn unit_object(rng: &mut Random, lay: &mut Layout, st: &mut State, k: &Kind, guests: &Guests, edge: Option<usize>, record_edges: &[Option<usize>], unit_list: Option<(i64, i64)>, loaded: bool, major: Option<i64>) -> Result<(i64, Vec<i64>), GenError> {
    let words = vtable_words(rng, k, guests);
    if loaded {
        return world::loaded_unit(rng, lay, st, &words, record_edges, unit_list, major);
    }
    world::unit_object(rng, lay, st, &words, edge, record_edges, unit_list)
}

/// A guest function's result: an edge value, a small number or any.
pub fn result(rng: &mut Random) -> i64 {
    let r = rng.random();
    if r < 0.3 {
        rng.choice(&RESULT_EDGES)
    } else if r < 0.7 {
        rng.randrange_to(13)
    } else {
        rng.getrandbits(32)
    }
}

/// Stack argument k (from 1) at the called function's entry.
pub const fn arg_addr(k: i64) -> i64 {
    ESP0 - ESP_SHIFT + 4 * k
}

