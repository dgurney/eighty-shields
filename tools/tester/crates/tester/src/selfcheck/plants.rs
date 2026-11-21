//! The planted bugs: each hand-written function's tests must fail with its bug, and
//! its recompiled original's pass; the harmless changes must pass both. What a planted
//! file changes is searched for in the file as it is, so a change to the file that
//! leaves a planted text behind is noticed.

use std::path::Path;

pub enum Code {
    /// Definitions that take the place of civ3/'s.
    Text(&'static str),
    /// A copy of the file under civ3/ (under jgl/ for a path that starts with `jgl/`),
    /// with each `old` changed to `new` in all of its `count` places, so that the bug is
    /// the planted function's only difference.
    File(&'static str, &'static [(&'static str, &'static str, usize)]),
}
use Code::{File, Text};

pub struct Plant {
    pub name: &'static str,
    pub bug: &'static str,
    pub code: Code,
    /// Whether its function's tests must fail: a harmless change's must pass.
    pub fails: bool,
}

/// `#include "x"` of a file beside the copied one by its full path: the copy is
/// compiled elsewhere. `exists` limits it to what the file's directory has.
fn full_includes(src: &str, here: &Path, line_start: bool, exists: bool) -> String {
    const INCLUDE: &str = "#include \"";
    let mut out = String::with_capacity(src.len());
    let mut rest = src;
    while let Some(at) = rest.find(INCLUDE) {
        let after = &rest[at + INCLUDE.len()..];
        let is_start = !line_start || at == 0 && (out.is_empty() || out.ends_with('\n')) || rest[..at].ends_with('\n');
        let name = after.find('"').map_or("", |end| &after[..end]);
        if !is_start || name.is_empty() || name.contains('/') || (exists && !here.join(name).exists()) {
            out.push_str(&rest[..at + INCLUDE.len()]);
            rest = after;
            continue;
        }
        out.push_str(&rest[..at + INCLUDE.len()]);
        out.push_str(here.join(name).to_str().unwrap());
        rest = &after[name.len()..];
    }
    out.push_str(rest);
    out
}

impl Plant {
    /// Its code in a round's source.
    pub fn source(&self, root: &Path) -> String {
        match &self.code {
            Text(text) => (*text).to_owned(),
            File(path, changes) => {
                let full = if path.starts_with("jgl/") { root.join(path) } else { root.join("civ3").join(path) };
                let here = full.parent().unwrap();
                let original = std::fs::read_to_string(&full).unwrap_or_else(|e| panic!("{}: {e}", full.display()));
                let mut src = full_includes(&original, here, false, true);
                for (old, new, count) in *changes {
                    let found = src.matches(old).count();
                    assert_eq!(found, *count, "{} has {found} of {old:?}, not {count}", full.display());
                    src = src.replace(old, new);
                }
                full_includes(&src, here, true, false)
            }
        }
    }
}

pub const PLANTS: &[Plant] = &[
    // The send logger excludes only receiver-proven padding and text tails.
    // A live flag or the first text byte must still differ (#351).
    Plant { name: "mp_send_sell_improvement", bug: "flips the receiver's live flag byte", code: File("ui/city_form_units.cpp", &[(
        "m.flag() = static_cast<uint8_t>(flag);", "m.flag() = static_cast<uint8_t>(flag ^ 1u);", 1
    )]), fails: true },
    Plant { name: "mp_send_sell_improvement", bug: "sets unread padding after the flag", code: File("ui/city_form_units.cpp", &[(
        "m.flag() = static_cast<uint8_t>(flag);", "m.flag() = static_cast<uint8_t>(flag); rc::wr8(c.mem, m.addr + 0x39, 0xa5);", 1
    )]), fails: false },
    Plant { name: "diplomacy_form_send_chat", bug: "drops the first text byte", code: File("ui/diplomacy_window.cpp", &[(
        "copy_str(c, message + 0x34, copy);", "copy_str(c, message + 0x34, copy + 1);", 1
    )]), fails: true },
    Plant { name: "strncpy", bug: r#"pads one byte too few"#, code: File("crt/string.cpp", &[(r#"void pad(rc::Cpu& c, uint32_t d, uint32_t n) {
"#, r#"void pad(rc::Cpu& c, uint32_t d, uint32_t n) {
	if (n) --n;
"#, 1)]), fails: true },
    Plant { name: "rand", bug: r#"keeps its state in host memory"#, code: Text(r#"CIV3_RECOMPILED(_getptd);
CIV3_CDECL(rand) {
	static uint32_t state = 1;
	civ3::call(c, civ3__getptd);
	state = state * 214013u + 2531011u;
	return state >> 16 & 0x7FFF;
}"#), fails: true },
    Plant { name: "qsort", bug: r#"compares the pivot with the element, not the element with the pivot"#, code: File("crt/qsort.cpp", &[(r#"comp, loguy, lo);
					if (order > 0) break;"#, r#"comp, lo, loguy);
					if (order < 0) break;"#, 1)]), fails: true },
    // Arrays fit the guest heap (< 2 GiB, platform's kMaxRequest). The
    // signed/unsigned decision therefore differs only for an empty part;
    // either branch processes the same sole remaining part, with the same
    // comparisons and swaps. It used to fail on qsort's dead eax/arguments,
    // which its void callers do not read (returns/dead_args in overrides).
    Plant { name: "qsort", bug: r#"compares the parts' sizes as unsigned"#, code: File("crt/qsort.cpp", &[(r#"if (static_cast<int32_t>(higuy - lo - 1) >= static_cast<int32_t>(hi - loguy)) {"#, r#"if (higuy - lo - 1 >= hi - loguy) {"#, 1)]), fails: false },
    // Nine-element partitions use a different ordering of equal keys when
    // selection-sorted: unlike the discarded register values, that order
    // renumbers landmasses (map_sort_continents).
    Plant { name: "qsort", bug: r#"selection-sorts nine-element partitions"#, code: File("crt/qsort.cpp", &[(r#"constexpr uint32_t cutoff = 8;"#, r#"constexpr uint32_t cutoff = 9;"#, 1)]), fails: true },
    // Game code, whose global the tests give every state (enum:7).
    Plant { name: "clamp_int", bug: r#"compares unsigned"#, code: File("game/clamp.cpp", &[(r#"const auto value = static_cast<int32_t>(A(0)), low = static_cast<int32_t>(A(1)),
	           high = static_cast<int32_t>(A(2));"#, r#"const uint32_t value = A(0), low = A(1), high = A(2);"#, 1)]), fails: true },
    Plant { name: "is_multiplayer", bug: r#"is true while closing"#, code: Text(r#"CIV3_CDECL(is_multiplayer) {
	const uint32_t s = rc::rd32(c.mem, civ3::globals::multiplayer_state);
	return s == 4 || s == 5 || s == 6;
}"#), fails: true },
    Plant { name: "is_multiplayer_host", bug: r#"is true while joining"#, code: Text(r#"CIV3_CDECL(is_multiplayer_host) {
	const uint32_t s = rc::rd32(c.mem, civ3::globals::multiplayer_state);
	return s == 4 || s == 2 || s == 3;
}"#), fails: true },
    Plant { name: "is_single_player", bug: r#"is false while hosting"#, code: Text(r#"CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_CDECL(is_single_player) {
	const uint32_t s = rc::rd32(c.mem, civ3::globals::multiplayer_state);
	civ3::call(c, civ3_is_multiplayer, {});
	return s != 4 && s != 5 && s != 2;
}"#), fails: true },
    // A virtual call's, which the call log catches.
    Plant { name: "tile_is_volcano", bug: r#"calls the method twice"#, code: File("game/tile_effects.cpp", &[(r#"bool is_volcano(rc::Cpu& c, Tile t) { return t.call_virtual(c, Tile::terrain_type) == Tile::volcano; }"#, r#"bool is_volcano(rc::Cpu& c, Tile t) { t.call_virtual(c, Tile::terrain_type); return t.call_virtual(c, Tile::terrain_type) == Tile::volcano; }"#, 1)]), fails: true },
    Plant { name: "tile_is_volcano", bug: r#"passes the vtable as this"#, code: File("game/tile_effects.cpp", &[(r#"bool is_volcano(rc::Cpu& c, Tile t) { return t.call_virtual(c, Tile::terrain_type) == Tile::volcano; }"#, r#"bool is_volcano(rc::Cpu& c, Tile t) { const uint32_t vtable = rc::rd32(c.mem, t.addr); return civ3::call_thiscall(c, rc::rd32(c.mem, vtable + Tile::terrain_type), vtable) == Tile::volcano; }"#, 1)]), fails: true },
    // The test-only ones (tests/overrides), which the call log catches.
    Plant { name: "dplay_cancel_connect", bug: r#"swaps the method's arguments"#, code: Text(r#"CIV3_CDECL(dplay_cancel_connect) {
	const uint32_t peer = rc::rd32(c.mem, civ3::globals::dplay_peer);
	return civ3::call_indirect(c, rc::rd32(c.mem, rc::rd32(c.mem, peer) + 0x14), {peer, 1, 0});
}"#), fails: true },
    Plant { name: "dplay_cancel_connect", bug: r#"reads another global"#, code: Text(r#"CIV3_CDECL(dplay_cancel_connect) {
	const uint32_t peer = rc::rd32(c.mem, civ3::globals::dplay_other);
	return civ3::call_indirect(c, rc::rd32(c.mem, rc::rd32(c.mem, peer) + 0x14), {peer, 0, 1});
}"#), fails: true },
    Plant { name: "random_step", bug: r#"takes the bits from the state before the step"#, code: Text(r#"#include "civ3/game/random.h"
namespace planted_random_step {
double step(rc::Cpu&, civ3::Random rng) {
	const uint32_t old = rng.state();
	rng.state() = old * 0x41C64E6Du + 0x3039u;
	return (old >> 16 & 0x7FFF) * 0x1p-15;
}
}
CIV3_NATIVE(thiscall, planted_random_step::step, random_step);
CIV3_ADAPTER(random_step, planted_random_step::step);"#), fails: true },
    Plant { name: "random_int", bug: r#"multiplies in double precision whatever the precision control"#, code: Text(r#"#include "civ3/crt/runtime.h"
#include "civ3/game/random.h"
namespace planted_random_int {
int32_t draw(rc::Cpu& c, civ3::Random rng, uint32_t limit) {
	limit &= 0xFFFF;
	rc::fpush(c, civ3::direct<civ3::random::step>(c, rng));
	FST(0) = FST(0) * limit;
	return static_cast<int32_t>(civ3::direct<civ3::crt::_ftol>(c));
}
}
CIV3_NATIVE(thiscall, planted_random_int::draw, random_int);
CIV3_ADAPTER(random_int, planted_random_int::draw);"#), fails: true },
    Plant { name: "random_int", bug: r#"uses the limit's high word too"#, code: Text(r#"#include "civ3/crt/runtime.h"
#include "civ3/game/random.h"
namespace planted_random_int {
int32_t draw(rc::Cpu& c, civ3::Random rng, uint32_t limit) {
	limit &= 0xFFFFFFFF;
	rc::fpush(c, civ3::direct<civ3::random::step>(c, rng));
	rc::farith(c, 0, limit, '*', false);
	return static_cast<int32_t>(civ3::direct<civ3::crt::_ftol>(c));
}
}
CIV3_NATIVE(thiscall, planted_random_int::draw, random_int);
CIV3_ADAPTER(random_int, planted_random_int::draw);"#), fails: true },
    Plant { name: "_ftol", bug: r#"rounds to nearest instead of truncating"#, code: Text(r#"CIV3_REGISTERS(_ftol) {
	const auto r = static_cast<uint64_t>(rc::fist_value<int64_t>(std::nearbyint(FST(0))));
	rc::fpop(c);
	c.eax = static_cast<uint32_t>(r);
	c.edx = static_cast<uint32_t>(r >> 32);
}"#), fails: true },
    Plant { name: "_ftol", bug: r#"leaves ST(0) on the stack"#, code: Text(r#"CIV3_REGISTERS(_ftol) {
	const auto r = static_cast<uint64_t>(rc::fist_trunc<int64_t>(c, FST(0)));
	
	c.eax = static_cast<uint32_t>(r);
	c.edx = static_cast<uint32_t>(r >> 32);
}"#), fails: true },
    Plant { name: "map_tile", bug: r#"reads the tile count as a dword"#, code: Text(r#"#include "civ3/game/map.h"
namespace planted_map_tile {
civ3::Tile tile(rc::Cpu& c, civ3::Map map, int32_t index) {
	if (!map.tiles() || index < 0) return civ3::dummy_tile(c);
	if (index >= static_cast<int32_t>(rc::rd32(c.mem, map.addr + 0x40))) return civ3::dummy_tile(c);
	return *map.tiles()[static_cast<uint32_t>(index)];
}
}
CIV3_NATIVE(thiscall, planted_map_tile::tile, map_tile);
CIV3_ADAPTER(map_tile, planted_map_tile::tile);"#), fails: true },
    // The reachable indices are nonnegative and below 65522 (limits.toml),
    // so dropping their sign check or high-word mask changes nothing.
    Plant { name: "map_tile", bug: r#"rejects tile zero"#, code: Text(r#"#include "civ3/game/map.h"
namespace planted_map_tile {
civ3::Tile tile(rc::Cpu& c, civ3::Map map, int32_t index) {
	if (!map.tiles() || index <= 0) return civ3::dummy_tile(c);
	if (index >= static_cast<int32_t>(map.tile_count())) return civ3::dummy_tile(c);
	return *map.tiles()[static_cast<uint32_t>(index)];
}
}
CIV3_NATIVE(thiscall, planted_map_tile::tile, map_tile);
CIV3_ADAPTER(map_tile, planted_map_tile::tile);"#), fails: true },
    Plant { name: "tile_at", bug: r#"does not halve x"#, code: Text(r#"#include "civ3/game/map.h"
namespace planted_tile_at {
civ3::Tile tile_at(rc::Cpu& c, int32_t x_, int32_t y_) {
	const auto x = static_cast<uint32_t>(x_), y = static_cast<uint32_t>(y_);
	const civ3::Map map = civ3::the_map(c);
	const uint32_t half_width = static_cast<uint32_t>(map.width() >> 1);
	const uint32_t index = (half_width * y + (x & 0xFFFF)) & 0xFFFF;
	return civ3::direct<civ3::map::tile>(c, map, static_cast<int32_t>(index));
}
}
CIV3_NATIVE(cdecl, planted_tile_at::tile_at, tile_at);
CIV3_ADAPTER(tile_at, planted_tile_at::tile_at);"#), fails: true },
    Plant { name: "tile_at", bug: r#"uses the full width as its row stride"#, code: Text(r#"#include "civ3/game/map.h"
namespace planted_tile_at {
civ3::Tile tile_at(rc::Cpu& c, int32_t x_, int32_t y_) {
	const auto x = static_cast<uint32_t>(x_), y = static_cast<uint32_t>(y_);
	const civ3::Map map = civ3::the_map(c);
	const uint32_t half_width = static_cast<uint32_t>(map.width());
	const uint32_t index = (half_width * y + ((x & 0xFFFF) >> 1)) & 0xFFFF;
	return civ3::direct<civ3::map::tile>(c, map, static_cast<int32_t>(index));
}
}
CIV3_NATIVE(cdecl, planted_tile_at::tile_at, tile_at);
CIV3_ADAPTER(tile_at, planted_tile_at::tile_at);"#), fails: true },
    // Neighbours cross an edge by a few tiles, never by a whole map's width
    // again: modulo agrees there, but missing x == width does not.
    Plant { name: "map_wrap_x", bug: r#"does not wrap the far edge"#, code: Text(r#"#include "civ3/game/map.h"
namespace planted_map_wrap_x {
int32_t wrap_x(rc::Cpu&, civ3::Map map, int32_t x) {
	const int32_t w = map.width();
	if (!(map.wrap_flags() & 1)) return x;
	return x < 0 ? w + x : x > w ? x - w : x;
}
}
CIV3_NATIVE(thiscall, planted_map_wrap_x::wrap_x, map_wrap_x);
CIV3_ADAPTER(map_wrap_x, planted_map_wrap_x::wrap_x);"#), fails: true },
    Plant { name: "map_wrap_y", bug: r#"tests the flag for wrapping x"#, code: Text(r#"#include "civ3/game/map.h"
namespace planted_map_wrap_y {
int32_t wrap_y(rc::Cpu& c, civ3::Map map, int32_t y) {
	const int32_t h = map.height();
	if (!(map.wrap_flags() & 1)) return y;
	c.edx = static_cast<uint32_t>(y);
	if (y < 0) return h + y;
	c.ecx = static_cast<uint32_t>(h);
	return y >= h ? y - h : y;
}
}
CIV3_NATIVE(thiscall, planted_map_wrap_y::wrap_y, map_wrap_y);
CIV3_ADAPTER(map_wrap_y, planted_map_wrap_y::wrap_y);"#), fails: true },
    Plant { name: "map_in_bounds", bug: r#"takes a coordinate on the far edge as in"#, code: Text(r#"#include "civ3/game/map.h"
namespace planted_map_in_bounds {
bool in_bounds(rc::Cpu&, civ3::Map map, int32_t x, int32_t y) {
	return x >= 0 && x <= map.width() && y >= 0 && y < map.height();
}
}
CIV3_NATIVE(thiscall, planted_map_in_bounds::in_bounds, map_in_bounds);
CIV3_ADAPTER(map_in_bounds, planted_map_in_bounds::in_bounds);"#), fails: true },
    Plant { name: "arena_alloc", bug: r#"compares the sizes unsigned"#, code: File("engine/memory.cpp", &[(r#"while (arena.free() < size) {"#, r#"while (static_cast<uint32_t>(arena.free().get()) < static_cast<uint32_t>(size)) {"#, 1)]), fails: true },
    Plant { name: "arena_alloc", bug: r#"grows a fixed arena"#, code: File("engine/memory.cpp", &[(r#"if (arena.flags() & civ3::Arena::fixed) return 0;"#, r#"if (arena.flags() & 0x80) return 0;"#, 1)]), fails: true },
    Plant { name: "arena_alloc", bug: r#"shows the size asked for as the free bytes"#, code: File("engine/memory.cpp", &[(r#"label_bytes, static_cast<uint32_t>(arena.free().get()));"#, r#"label_bytes, size);"#, 1)]), fails: true },
    Plant { name: "arena_new", bug: r#"clears object_arena when malloc fails"#, code: File("engine/memory.cpp", &[(r#"if (block) rc::wr32(c.mem, civ3::globals::object_arena, 0);"#, r#"rc::wr32(c.mem, civ3::globals::object_arena, 0);"#, 1)]), fails: true },
    Plant { name: "arena_new", bug: r#"shows its message with the caption for the text"#, code: File("engine/memory.cpp", &[(r#"abort_with(c, civ3::globals::str_out_of_heap, civ3::globals::str_aborting);"#, r#"abort_with(c, civ3::globals::str_aborting, civ3::globals::str_out_of_heap);"#, 1)]), fails: true },
    Plant { name: "dataio_construct", bug: r#"leaves the reserved field"#, code: File("engine/dataio.cpp", &[(r#"	io.reserved() = 0;
"#, r#""#, 1)]), fails: true },
    // Not an unsigned compare of the bounds, which no game can tell apart:
    // each of the 136 calls passes the addresses of two fields of its
    // object (a lea from the object's register; 0x005389e9's from the lea
    // at 0x00538983), and the game's memory is below 0x80000000
    // (Civ3Conquests.exe is not large-address aware, characteristics
    // 0x10f; the runtime's dynamic regions end at 0x7f000000), where
    // signed and unsigned compares agree.
    Plant { name: "dataio_set_block", bug: r#"leaves the last element's size out of the block's"#, code: File("engine/dataio.cpp", &[(r#"io.size() = static_cast<int32_t>(last - begin + last_size);"#, r#"io.size() = static_cast<int32_t>(last - begin);"#, 1)]), fails: true },
    // Save and load pass a bool, 1 and 0 (serialize_game_data, 0x00590030), so testing its
    // whole dword instead of its low byte cannot distinguish their paths.
    Plant { name: "dataio_serialize", bug: r#"swaps reading and writing"#, code: File("engine/dataio.cpp", &[(r#"const bool write = static_cast<uint8_t>(A(0)) != 0;"#, r#"const bool write = static_cast<uint8_t>(A(0)) == 0;"#, 1)]), fails: true },
    Plant { name: "dataio_write", bug: r#"writes the size with the header"#, code: File("engine/dataio.cpp", &[(r#"rc::wr32(c.mem, bytes + 4, static_cast<uint32_t>(io.size().get()));"#, r#"rc::wr32(c.mem, bytes + 4, static_cast<uint32_t>(io.size().get()) + DataIO::header);"#, 1)]), fails: true },
    Plant { name: "dataio_read", bug: r#"compares the FOURCCs' low bytes"#, code: File("engine/dataio.cpp", &[(r#"if (io.fourcc() != rc::rd32(c.mem, bytes)) {"#, r#"if ((io.fourcc() & 0xFF) != (rc::rd32(c.mem, bytes) & 0xFF)) {"#, 1)]), fails: true },
    Plant { name: "dataio_read", bug: r#"copies a byte past the block from a longer record"#, code: File("engine/dataio.cpp", &[(r#"recorded <= size ? recorded : size"#, r#"recorded <= size + 1 ? recorded : size"#, 1)]), fails: true },
    Plant { name: "dataio_read", bug: r#"returns the bytes it copied"#, code: File("engine/dataio.cpp", &[(r#"return static_cast<uint32_t>(recorded) + DataIO::header;"#, r#"return static_cast<uint32_t>(recorded <= size ? recorded : size) + DataIO::header;"#, 1)]), fails: true },
    Plant { name: "dataio_read", bug: r#"copies as memmove does over an overlapping block"#, code: File("engine/dataio.cpp", &[(r#"	civ3::copy_forward(c, block, bytes + DataIO::header,"#, r#"	std::memmove(c.mem + block, c.mem + bytes + DataIO::header,"#, 1)]), fails: true },
    Plant { name: "dataio_fail", bug: r#"takes the code without has_code"#, code: File("engine/dataio.cpp", &[(r#"const uint32_t error = !has_code ?"#, r#"const uint32_t error = !has_code && false ?"#, 1)]), fails: true },
    // On the platform's file API (tests/platform/file.cpp).
    Plant { name: "eh_vector_destructor_iterator", bug: r#"destroys the elements from the first"#, code: File("crt/helpers.cpp", &[(r#"c.ecx = array.addr + n * size;"#, r#"c.ecx = array.addr + (static_cast<uint32_t>(count) - 1 - n) * size;"#, 1)]), fails: true },
    Plant { name: "eh_vector_destructor_iterator", bug: r#"pops no arguments"#, code: File("crt/helpers.cpp", &[(r#"CIV3_ADAPTER(eh_vector_destructor_iterator, civ3::crt::eh_vector_destructor_iterator);"#, r#"CIV3_REGISTERS(eh_vector_destructor_iterator) {
	civ3::crt::eh_vector_destructor_iterator(c, A(0), A(1), static_cast<int32_t>(A(2)), A(3));
}"#, 1)]), fails: true },
    // The DCL's (the dcl test, with the edge cases only).
    Plant { name: "crc32", bug: r#"inverts the CRC before"#, code: File("dcl/dcl.cpp", &[(r#"uint32_t crc = rd32(c, A(2));"#, r#"uint32_t crc = ~rd32(c, A(2));"#, 1)]), fails: true },
    Plant { name: "implode", bug: r#"extends repetitions longer than 11 bytes, not 10"#, code: File("dcl/dcl.cpp", &[(r#"if (len > 10) break;"#, r#"if (len > 11) break;"#, 1)]), fails: true },
    Plant { name: "explode", bug: r#"refuses data that ends right after the end code"#, code: File("dcl/dcl.cpp", &[(r#"c.edi + c.ebx != 0x10e"#, r#"c.edi + c.ebx != 0x10f"#, 1)]), fails: true },
    Plant { name: "explode", bug: r#"saves ebp where waste_bits saves edi"#, code: File("dcl/dcl.cpp", &[(r#"	c.esi = rd32(c, e + 4);
	push(c, c.edi);
	c.ebx = rd32(c, e + 8);"#, r#"	c.esi = rd32(c, e + 4);
	push(c, c.ebp);
	c.ebx = rd32(c, e + 8);"#, 1)]), fails: true },
    // The FLC decoder's (the flc test, with the edge cases only).
    Plant { name: "flc_delta_flc", bug: r#"fills 128 words for a count of -128"#, code: File("engine/flc.cpp", &[(r#"k < static_cast<int8_t>(-count);"#, r#"k < -count;"#, 1)]), fails: true },
    Plant { name: "flc_decode_frame", bug: r#"counts every direction below, not the mask's"#, code: File("engine/flc.cpp", &[(r#"if (mask & 1u << (i & 31)) ++below;"#, r#"++below;"#, 1)]), fails: true },
    Plant { name: "flc_decode_frame", bug: r#"decodes a direction's first frame into its own sprite, not the target's"#, code: File("engine/flc.cpp", &[(r#"[static_cast<uint32_t>(direction)].get());
		call_method(c, civ3_flc_chunk, flc.addr, {player.chunk().get(), player.addr, target});"#, r#"[static_cast<uint32_t>(direction)].get());
		call_method(c, civ3_flc_chunk, flc.addr, {player.chunk().get(), player.addr, 0});"#, 1)]), fails: true },
    // The text reader's, the search path's and the mapped file's (the text
    // test, with its edge cases only).
    Plant { name: "text_reader_open", bug: r#"does not go round from the start"#, code: File("engine/files.cpp", &[(r#"			civ3::direct_at<civ3::crt::rewind>(c, depth, stream());
"#, r#""#, 1)]), fails: true },
    Plant { name: "text_reader_open", bug: r#"compares keys with their case"#, code: File("engine/files.cpp", &[(r#"#include "civ3/override.h"
"#, r#"#include "civ3/override.h"
CIV3_HAND_WRITTEN(strcmp);
"#, 1), (r#"strcasecmp(civ3::ptr(c, key_buffer), civ3::ptr(c, reader.line().get()))"#, r#"civ3::call_at(c, depth, civ3_strcmp, {key_buffer, reader.line().get()})"#, 1)]), fails: true },
    Plant { name: "text_reader_read_line", bug: r#"keeps the white space around a line"#, code: File("engine/files.cpp", &[(r#"	civ3::call(c, civ3_string_trim, {reader.line().get()});
"#, r#""#, 1)]), fails: true },
    Plant { name: "string_trim_end", bug: r#"stops at the string's start"#, code: File("engine/files.cpp", &[(r#"while (space(c, p)) wr8"#, r#"while (p >= s && space(c, p)) wr8"#, 1)]), fails: true },
    Plant { name: "search_path_find", bug: r#"never looks in the last folder"#, code: File("engine/files.cpp", &[(r#"found_in(civ3::globals::search_path_last)"#, r#"false"#, 1)]), fails: true },
    Plant { name: "mapped_file_open", bug: r#"keeps the size less one"#, code: File("engine/files.cpp", &[(r#"static_cast<uint32_t>(p.offset) : 0xffffffff;"#, r#"static_cast<uint32_t>(p.offset) - 1 : 0xffffffff;"#, 1)]), fails: true },
    Plant { name: "mapped_file_create", bug: r#"makes the file without emptying it"#, code: File("engine/files.cpp", &[(r#"file::Disposition::create_always"#, r#"file::Disposition::open_always"#, 1)]), fails: true },
    Plant { name: "mapped_file_close", bug: r#"leaves the file open"#, code: File("engine/files.cpp", &[(r#"	file::close(c, file.handle());
"#, r#""#, 1)]), fails: true },
    // The preferences', on the platform's INI files (tests/platform/ini.cpp).
    Plant { name: "prefs_read_int", bug: r#"parses the value without its white space"#, code: File("game/prefs.cpp", &[(r#"	while (*p == ' ' || (*p >= '\t' && *p <= '\r')) ++p;
"#, r#""#, 1)]), fails: true },
    Plant { name: "prefs_write_int", bug: r#"writes the bits from the lowest"#, code: File("game/prefs.cpp", &[(r#"for (int i = 31; i >= 0; --i)"#, r#"for (int i = 0; i < 32; ++i)"#, 1)]), fails: true },
    Plant { name: "prefs_read_string", bug: r#"keeps the spaces at a default's end"#, code: File("game/prefs.cpp", &[(r#"		def.erase(def.find_last_not_of(' ') + 1);
"#, r#""#, 1)]), fails: true },
    Plant { name: "prefs_read_string", bug: r#"takes a value of 0x100 bytes"#, code: File("game/prefs.cpp", &[(r#".substr(0, 0xff)"#, r#".substr(0, 0x100)"#, 1)]), fails: true },
    Plant { name: "prefs_read_string", bug: r#"asks the file whatever its format"#, code: File("game/prefs.cpp", &[(r#"ask = number(c, value_buffer(c)) == 2;"#, r#"ask = true;"#, 1)]), fails: true },
    Plant { name: "prefs_read_setup", bug: r#"reads a number's field as bits"#, code: File("game/prefs.cpp", &[(r#"dword(c, setup, k, i) = civ3::call(c, civ3_text_read_number);"#, r#"dword(c, setup, k, i) = civ3::call(c, civ3_text_read_bits);"#, 1)]), fails: true },
    Plant { name: "prefs_read_setup", bug: r#"leaves the game's preferences as they were"#, code: File("game/prefs.cpp", &[(r#"	the_game(c).preferences() |= setup.preferences();
"#, r#""#, 1)]), fails: true },
    Plant { name: "prefs_write_setup", bug: r#"writes the setup's preferences, not the game's"#, code: File("game/prefs.cpp", &[(r#"	setup.preferences() = the_game(c).preferences();
"#, r#""#, 1)]), fails: true },
    Plant { name: "prefs_write_setup", bug: r#"writes the format after the keys"#, code: File("game/prefs.cpp", &[(r#"	write_number(c, format_key(c), 2, 0);
	for (const Key& k : head) write_key(c, setup, k);
	for (const Key& k : keys) write_key(c, setup, k);
"#, r#"	for (const Key& k : head) write_key(c, setup, k);
	for (const Key& k : keys) write_key(c, setup, k);
	write_number(c, format_key(c), 2, 0);
"#, 1)]), fails: true },
    // The engine's Windows file box.
    Plant { name: "file_dialog_open", bug: r#"gives the path where the name is asked for"#, code: File("engine/file_dialog.cpp", &[(r#"name ? d.title().addr : d.file().addr"#, r#"d.file().addr"#, 1)]), fails: true },
    Plant { name: "file_dialog_save", bug: r#"keeps the folder in the file's name"#, code: File("engine/file_dialog.cpp", &[(r#"slash == std::string::npos ? *chosen : chosen->substr(slash + 1)"#, r#"*chosen"#, 1)]), fails: true },
    // The engine's INI file.
    Plant { name: "ini_file_path", bug: r#"takes a folder and name of 0x200 bytes for too long"#, code: File("engine/ini_file.cpp", &[(r#"name.size() + 1 > sizeof"#, r#"name.size() + 1 >= sizeof"#, 1)]), fails: true },
    // What the game asks of its install.
    Plant { name: "min_install", bug: r#"says the install is a minimal one"#, code: File("game/install.cpp", &[(r#"{ return false; }"#, r#"{ return true; }"#, 1)]), fails: true },
    Plant { name: "startup_init", bug: r#"keeps Cancel's case in every language"#, code: File("game/install.cpp", &[(r#"!= language_mixed_case"#, r#"== 0xffffffff"#, 1)]), fails: true },
    Plant { name: "fonts_init", bug: r#"keeps the stale font file"#, code: File("game/install.cpp", &[(r#"	civ3::direct<crt::remove>(c, gaddr<const char>(globals::str_lsans_fot));
"#, r#""#, 1)]), fails: true },
    // Not an 800-pixel screen's fonts: the screen's width (0x009c7338, the
    // game object 0x009c3508's 0x3e30) has one writer, 0x004c9170, whose
    // one caller, WinMain (0x0056c2d3 on), passes 1024 (the default),
    // GetSystemMetrics' width clamped to 1024..8192, 1152, 1280 or 1600.
    Plant { name: "fonts_init", bug: r#"makes the bold font of the screen's size plain"#, code: File("game/install.cpp", &[(r#"set_font(c, 6, size, 1);"#, r#"set_font(c, 6, size, 0);"#, 1)]), fails: true },
    // Where the game's files are.
    Plant { name: "scenario_resolve", bug: r#"looks in Civilization III's folder before Play the World's"#, code: File("game/paths.cpp", &[(r#"direct<scenario_ptw_folder>(c, scenario).addr))) return found;
	if (try_at(text(c, direct<scenario_civ3_folder>"#, r#"direct<scenario_civ3_folder>(c, scenario).addr))) return found;
	if (try_at(text(c, direct<scenario_ptw_folder>"#, 1)]), fails: true },
    Plant { name: "scenario_resolve", bug: r#"adds a '\' after an empty search folder whatever the byte before"#, code: File("game/paths.cpp", &[(r#"dir.empty() ? rd8(c, found - 1)"#, r#"dir.empty() ? 0"#, 1)]), fails: true },
    Plant { name: "scenario_set_folder", bug: r#"keeps the extension's dot"#, code: File("game/paths.cpp", &[(r#"dir.resize(dot);"#, r#"dir.resize(dot + 1);"#, 1)]), fails: true },
    Plant { name: "scenario_find_folder", bug: r#"takes a file of the name whatever its bytes"#, code: File("game/paths.cpp", &[(r#"&& file_adler32(c, local, depth) == sum;"#, r#"&& (file_adler32(c, local, depth), true);"#, 1)]), fails: true },
    // Saved games and the files compressed through the DCL.
    Plant { name: "dcl_read_file", bug: r#"and dcl_write_file keep the count in the size's slot"#, code: File("game/save.cpp", &[(r#"count_slot = c.esp + 0xc;"#, r#"count_slot = c.esp + 8;"#, 2)]), fails: true },
    Plant { name: "compress_file", bug: r#"puts the temporary file in the place of the path whatever the out"#, code: File("game/save.cpp", &[(r#"replace(c, temp, out.addr ? out : path, depth);"#, r#"replace(c, temp, path, depth);"#, 1)]), fails: true },
    Plant { name: "decompress_file", bug: r#"reads the temporary file whatever explode gives"#, code: File("game/save.cpp", &[(r#"	if (r != dcl::ok) return path;
"#, r#""#, 1)]), fails: true },
    Plant { name: "list_box_delete", bug: r#"leaves its list part undestroyed"#, code: File("ui/list_box_form.cpp", &[(r#"	call_method(c, civ3_list_part_destruct, box.addr + ListBox::base_at);
"#, "", 1)]), fails: true },
    Plant { name: "list_box_delete", bug: r#"destroys its form twice"#, code: File("ui/list_box_form.cpp", &[(r#"	call_method(c, civ3_form_destruct, form.addr);
	if (flags & 1)"#, r#"	call_method(c, civ3_form_destruct, form.addr);
	call_method(c, civ3_form_destruct, form.addr);
	if (flags & 1)"#, 1)]), fails: true },
    Plant { name: "list_box_delete", bug: r#"destroys the form at the box's address"#, code: File("ui/list_box_form.cpp", &[(r#"	call_method(c, civ3_form_destruct, form.addr);
	if (flags & 1)"#, r#"	call_method(c, civ3_form_destruct, box.addr);
	if (flags & 1)"#, 1)]), fails: true },
    Plant { name: "temp_file_destruct", bug: r#"deletes the file only where it is not there"#, code: File("game/save.cpp", &[(r#"direct<crt::_access>(c, temp.addr, 0) == 0"#, r#"direct<crt::_access>(c, temp.addr, 0) != 0"#, 1)]), fails: true },
    Plant { name: "save_size", bug: r#"leaves the network game's queue out"#, code: File("game/save.cpp", &[(r#"	n += call_virtual(c, globals::mp_object + mp_queue, DataIO::record_size);
"#, r#""#, 1)]), fails: true },
    Plant { name: "save_game", bug: r#"adds the ticks since the last save whether the clock moved past them or not"#, code: File("game/save.cpp", &[(r#"now > last ? now - last : now - last - 1"#, r#"now - last"#, 1)]), fails: true },
    Plant { name: "load_game", bug: r#"takes the minor version 1"#, code: File("game/save.cpp", &[(r#"if (minor == 1) return refused;"#, r#"if (minor == 2) return refused;"#, 1)]), fails: true },
    Plant { name: "save_present_with_guid", bug: r#"takes a format without a GUID"#, code: File("game/save.cpp", &[(r#"number() >= SaveHeader::first_minor_with_guid &&"#, r#""#, 1)]), fails: true },
    Plant { name: "save_game_dialog", bug: r#"saves the game uncompressed"#, code: File("game/save.cpp", &[(r#"direct_at<save_game>(c, depth, chosen, true, 0u)"#, r#"direct_at<save_game>(c, depth, chosen, false, 0u)"#, 1)]), fails: true },
    // The autosaves.
    Plant { name: "autosave", bug: r#"keeps the autosave of the turn after the last it removes"#, code: File("game/save.cpp", &[(r#"if (oldest > 0) {"#, r#"if (oldest > 1) {"#, 1)]), fails: true },
    Plant { name: "autosave", bug: r#"removes the autosave of the turn after the oldest"#, code: File("game/save.cpp", &[(r#"direct_at<date::set_turn>(c, depth, date, oldest)"#, r#"direct_at<date::set_turn>(c, depth, date, oldest + 1)"#, 1)]), fails: true },
    Plant { name: "remove_autosaves", bug: r#"removes the names it finds outside the folder"#, code: File("game/save.cpp", &[(r#"folder + std::string(data.name().get())"#, r#"std::string(data.name().get())"#, 1)]), fails: true },
    // The scenario file.
    Plant { name: "scenario_load_file", bug: r#"skips a CULT section of an old file without its 8 bytes more"#, code: File("game/biq/scenario_file.cpp", &[(r#"if (tag == biq::Culture::tag && biq::Version"#, r#"if (tag == biq::Era::tag && biq::Version"#, 1)]), fails: true },
    Plant { name: "scenario_load_file", bug: r#"takes the major version 13"#, code: File("game/biq/scenario_file.cpp", &[(r#"major > newest_major) r = bad_version;"#, r#"major > newest_major + 1) r = bad_version;"#, 1)]), fails: true },
    Plant { name: "scenario_load_file", bug: r#"counts the techs of no era"#, code: File("game/biq/scenario_file.cpp", &[(r#"era() != -1) ++s.dated_tech_count();"#, r#"era() != 0) ++s.dated_tech_count();"#, 1)]), fails: true },
    Plant { name: "scenario_load_sequence", bug: r#"keeps the rules' kind where the sum differs"#, code: File("game/biq/scenario_file.cpp", &[(r#"				s.rules_kind() = 0;
"#, r#"				s.rules_kind() = s.rules_kind();
"#, 1)]), fails: true },
    Plant { name: "scenario_load_sequence", bug: r#"keeps the temporary file's name from the description's copy"#, code: File("game/biq/scenario_file.cpp", &[(r#"text(c, description.addr), c.esp - locals_end_at)"#, r#"text(c, description.addr), c.esp - temp_at)"#, 1)]), fails: true },
    Plant { name: "biq_version_read", bug: r#"reads the field after the first with 4 left"#, code: File("game/biq/scenario_file.cpp", &[(r#"if (left > 4) read("#, r#"if (left >= 4) read("#, 1)]), fails: true },
    Plant { name: "scenario_file_adler32", bug: r#"gives the sum less one"#, code: File("game/biq/scenario_file.cpp", &[(r#"return paths::file_adler32(c, path, 0);"#, r#"return paths::file_adler32(c, path, 0) - 1;"#, 1)]), fails: true },
    Plant { name: "biq_version_reset", bug: r#"gives the minor version 7"#, code: File("game/biq/scenario_file.cpp", &[(r#"version.minor() = 8;"#, r#"version.minor() = 7;"#, 1)]), fails: true },
    // The readers of the map's sections.
    Plant { name: "scenario_read_world_characteristics", bug: r#"resets the world size to 1"#, code: File("game/biq/map_sections.cpp", &[(r#"w.world_size() = 2;"#, r#"w.world_size() = 1;"#, 1)]), fails: true },
    Plant { name: "scenario_read_tiles", bug: r#"gives the tiles' units 0"#, code: File("game/biq/map_sections.cpp", &[(r#"Tile::set_unit, {0xffffffff}"#, r#"Tile::set_unit, {0}"#, 1)]), fails: true },
    Plant { name: "scenario_read_continents", bug: r#"leaves the clear's -1 in largest_sea"#, code: File("game/biq/map_sections.cpp", &[(r#"	map.largest_sea() = kept;
"#, r#""#, 1)]), fails: true },
    // The writer, VER#'s writer and the section writers.
    Plant { name: "scenario_write_file", bug: r#"writes BICX"#, code: File("game/biq/scenario_writer.cpp", &[(r#"put(c, depth, f, magic_at, Scenario::magic_bicq);"#, r#"put(c, depth, f, magic_at, Scenario::magic_bicx);"#, 1)]), fails: true },
    Plant { name: "scenario_write_file", bug: r#"keeps the LEAD bit without a human player"#, code: File("game/biq/scenario_writer.cpp", &[(r#"s.leader_count() <= 0 || s.first_human_player() < 0"#, r#"s.leader_count() <= 0"#, 1)]), fails: true },
    Plant { name: "scenario_write_file", bug: r#"writes TERR before TFRM"#, code: File("game/biq/scenario_writer.cpp", &[(r#"	if (wanted(0, 0x4000)) direct_at<write_worker_jobs>(c, depth, s, file);
	if (wanted(0, 0x2000)) direct_at<write_terrains>(c, depth, s, file);
"#, r#"	if (wanted(0, 0x2000)) direct_at<write_terrains>(c, depth, s, file);
	if (wanted(0, 0x4000)) direct_at<write_worker_jobs>(c, depth, s, file);
"#, 1)]), fails: true },
    Plant { name: "biq_version_write", bug: r#"leaves out the title"#, code: File("game/biq/scenario_writer.cpp", &[(r#"version.description(),
	         version.title());"#, r#"version.description());"#, 1)]), fails: true },
    Plant { name: "scenario_write_techs", bug: r#"writes the terrains' array"#, code: File("game/biq/scenario_writer.cpp", &[(r#"s.techs().addr, elem_size<Tech>"#, r#"s.terrains().addr, elem_size<Tech>"#, 1)]), fails: true },
    Plant { name: "scenario_write_tiles", bug: r#"writes one tile more"#, code: File("game/biq/scenario_writer.cpp", &[(r#"i < int32_t{map.tile_count()}; ++i)"#, r#"i <= int32_t{map.tile_count()}; ++i)"#, 1)]), fails: true },
    Plant { name: "scenario_write_continents", bug: r#"counts the landmasses by their indexes alone"#, code: File("game/biq/scenario_writer.cpp", &[(r#"count_at(c), static_cast<uint32_t>(continent_count(map))"#, r#"count_at(c), static_cast<uint32_t>(map.landmasses().last().get() - map.landmasses().free_count().get() + 1)"#, 1)]), fails: true },
    // The scenario in a saved game.
    Plant { name: "scenario_record_write", bug: r#"saves the data over the record"#, code: File("game/biq/saved_scenario.cpp", &[(r#"gaddr<uint8_t>(bytes.addr + n)"#, r#"gaddr<uint8_t>(bytes.addr)"#, 1)]), fails: true },
    Plant { name: "scenario_record_read", bug: r#"keeps the rules' kind of a short record"#, code: File("game/biq/saved_scenario.cpp", &[(r#"		keep = false;
		kind = 0;
"#, r#"		keep = false;
"#, 1)]), fails: true },
    Plant { name: "scenario_save_to_stream", bug: r#"saves the rules that are the default rules"#, code: File("game/biq/saved_scenario.cpp", &[(r#"mask_of(c, default_rules_loaded(s) ? 0 : none)"#, r#"mask_of(c, none)"#, 1)]), fails: true },
    Plant { name: "scenario_load_from_stream", bug: r#"copies a byte less"#, code: File("game/biq/saved_scenario.cpp", &[(r#"from.addr, s.biq_size());"#, r#"from.addr, s.biq_size() - 1);"#, 1)]), fails: true },
    Plant { name: "scenario_remove_temp_files", bug: r#"leaves bic__out.tmp"#, code: File("game/biq/saved_scenario.cpp", &[(r#"	file::remove(c, name_at(c, globals::bic_out_tmp_name).addr);
"#, r#""#, 1)]), fails: true },
    // The campaigns' record and the high scores.
    Plant { name: "campaign_record_construct", bug: r#"leaves the labels unread"#, code: File("game/hall_of_fame.cpp", &[(r#"				put(c, label(i), std::string_view(s).substr(0, label_size - 1));
"#, r#""#, 1)]), fails: true },
    Plant { name: "campaign_record_create", bug: r#"keeps the names' extensions"#, code: File("game/hall_of_fame.cpp", &[(r#"dot != std::string::npos && dot > base ? name.substr(base, dot - base) : name"#, r#"name"#, 1)]), fails: true },
    Plant { name: "campaign_record_create", bug: r#"adds entries past the vector's end"#, code: File("game/hall_of_fame.cpp", &[(r#"if (record.size() <= record.count()) {"#, r#"if (false) {"#, 1)]), fails: true },
    Plant { name: "campaign_record_reload", bug: r#"keeps the entries"#, code: File("game/hall_of_fame.cpp", &[(r#"	entries.last().set(kept);
"#, r#""#, 1)]), fails: true },
    Plant { name: "campaign_record_add", bug: r#"leaves out the win's kind"#, code: File("game/hall_of_fame.cpp", &[(r#"	e.victory() = victory;
"#, r#""#, 1)]), fails: true },
    Plant { name: "campaign_screen_init", bug: r#"swaps the background's width and height"#, code: File("game/hall_of_fame.cpp", &[(r#"{surface, 0, 0, width, height, 1, 1}"#, r#"{surface, 0, 0, height, width, 1, 1}"#, 1)]), fails: true },
    Plant { name: "high_scores_write", bug: r#"keeps the leader's spaces"#, code: File("game/hall_of_fame.cpp", &[(r#"		if (ch == ' ') ch = '_';
"#, r#"		(void)ch;
"#, 1)]), fails: true },
    Plant { name: "high_scores_read", bug: r#"keeps the names' underscores"#, code: File("game/hall_of_fame.cpp", &[(r#"			if (ch == '_') ch = ' ';
"#, r#"			(void)ch;
"#, 1)]), fails: true },
    // The scenario list.
    Plant { name: "scenario_lists_fill", bug: r#"lists Civilization III's BIQ files before Play the World's"#, code: File("game/scenario_list.cpp", &[(r#"		search(tag_ptw, Extension::biq, bix);
		search(tag_civ3, Extension::biq, bix);
"#, r#"		search(tag_civ3, Extension::biq, bix);
		search(tag_ptw, Extension::biq, bix);
"#, 1)]), fails: true },
    Plant { name: "scenario_lists_fill", bug: r#"lists directories too"#, code: File("game/scenario_list.cpp", &[(r#"		if (found.directory) continue;
"#, r#""#, 1)]), fails: true },
    Plant { name: "conquests_scenario_find", bug: r#"keeps the list when nothing is found"#, code: File("game/scenario_list.cpp", &[(r#"		list.first() = 0;
		list.count() = 0;
"#, r#""#, 1)]), fails: true },
    Plant { name: "conquests_scenario_find", bug: r#"makes its list each time"#, code: File("game/scenario_list.cpp", &[(r#"	if (!(made & 1)) {"#, r#"	if (true) {"#, 1)]), fails: true },
    Plant { name: "scenario_screen_list", bug: r#"compares Latest Scenario with its case"#, code: File("game/scenario_list.cpp", &[(r#"if (strcasecmp(path.c_str(), latest.c_str()) == 0)"#, r#"if (path == latest)"#, 1)]), fails: true },
    Plant { name: "scenario_screen_list", bug: r#"selects the first file of no rows"#, code: File("game/scenario_list.cpp", &[(r#"else if (box.base().rows().count() > 0)"#, r#"else"#, 1)]), fails: true },
    Plant { name: "scenario_screen_choose", bug: r#"gives the path no folder of its game"#, code: File("game/scenario_list.cpp", &[(r#"root(c, depth, item.tag()) + folder(c, screen)"#, r#"folder(c, screen)"#, 1)]), fails: true },
    // The records' writes.
    Plant { name: "biq_citizen_write", bug: r#"writes the rates as one dword"#, code: File("game/biq/citizen.cpp", &[(r#"w.field(z.luxury().addr, 0xc);"#, r#"w.field(z.luxury().addr, 4);"#, 1)]), fails: true },
    Plant { name: "biq_tech_write", bug: r#"writes the flavours before the flags"#, code: File("game/biq/tech.cpp", &[(r#"t.flags(),
	         t.flavours()"#, r#"t.flavours(),
	         t.flags()"#, 1)]), fails: true },
    Plant { name: "biq_world_size_write", bug: r#"leaves out the unknown bytes"#, code: File("game/biq/world_size.cpp", &[(r#"r.tech_rate(), r.unknown_0c(), r.name()"#, r#"r.tech_rate(), r.name()"#, 1)]), fails: true },
    // Not the relations written without their array's test: a government
    // has a count of relations without the array only where set_relations'
    // allocation failed (every caller passes allocate, and the game sets no
    // new handler: _pnhHeap, 0x00ccf484). For a positive count its loop then
    // zeroes the modifiers through null, so the game does not go on to a
    // write; the other counts, negative ones (a size _nh_malloc refuses),
    // are in no scenario (the install's GOVT records count 3 to 8).
    Plant { name: "biq_government_write", bug: r#"writes one relation fewer"#, code: File("game/biq/government.cpp", &[(r#"w.field(g.relations().get(), n * relation_size);"#, r#"w.field(g.relations().get(), (n - 1) * relation_size);"#, 1)]), fails: true },
    // The writer's streams take every byte, so its length is already at
    // least four when a list starts. Skipping an item changes a real list.
    Plant { name: "unit_type_write", bug: r#"skips the first int of each list"#, code: File("game/biq/unit_type.cpp", &[(r#"for (int32_t i = 0; i < l.count(); ++i) {"#, r#"for (int32_t i = 1; i < l.count(); ++i) {"#, 1)]), fails: true },
    Plant { name: "terrain_write", bug: r#"leaves unknown_80 as it was"#, code: File("game/biq/terrain.cpp", &[(r#"	t.unknown_80() = 3;
	w.fields("#, r#"	w.fields("#, 1)]), fails: true },
    Plant { name: "world_characteristics_write", bug: r#"leaves out the world size"#, code: File("game/biq/map_records.cpp", &[(r#"w.final_age(), w.world_size());"#, r#"w.final_age());"#, 1)]), fails: true },
    Plant { name: "world_map_write", bug: r#"writes a byte of each resource's count"#, code: File("game/biq/map_records.cpp", &[(r#"map.resource_counts().get(), n * 4);"#, r#"map.resource_counts().get(), n);"#, 1)]), fails: true },
    Plant { name: "tile_write_biq", bug: r#"leaves the version as it was"#, code: File("game/biq/map_records.cpp", &[(r#"	t.version() = Tile::current_version;
"#, r#""#, 1)]), fails: true },
    Plant { name: "continent_write", bug: r#"writes the tile count first"#, code: File("game/biq/map_records.cpp", &[(r#"l.is_land(), l.tile_count()"#, r#"l.tile_count(), l.is_land()"#, 1)]), fails: true },
    Plant { name: "biq_city_write", bug: r#"writes the buildings without their count"#, code: File("game/biq/map_objects.cpp", &[(r#"r.owner_type(), r.building_count());"#, r#"r.owner_type());"#, 1)]), fails: true },
    Plant { name: "biq_colony_write", bug: r#"writes the coordinates' first only"#, code: File("game/biq/map_objects.cpp", &[(r#"	w.field(r.x().addr, 8);
	w.fields(r.improvement());"#, r#"	w.field(r.x().addr, 4);
	w.fields(r.improvement());"#, 1)]), fails: true },
    Plant { name: "biq_start_location_write", bug: r#"leaves out the coordinates"#, code: File("game/biq/map_objects.cpp", &[(r#"	w.field(r.x().addr, 8);
	return w.finish();"#, r#"	return w.finish();"#, 1)]), fails: true },
    Plant { name: "biq_unit_write", bug: r#"leaves out the civilization's king"#, code: File("game/biq/map_objects.cpp", &[(r#"r.custom_name(), r.use_civ_king()"#, r#"r.custom_name()"#, 1)]), fails: true },
    Plant { name: "biq_game_setup_write", bug: r#"writes the alliances before the search folders"#, code: File("game/biq/game_rules.cpp", &[(r#"g.time_units_per_turn(), g.search_folders());"#, r#"g.time_units_per_turn());"#, 1), (r#"	w.fields(g.victory_point_limit(),"#, r#"	w.fields(g.search_folders());
	w.fields(g.victory_point_limit(),"#, 1)]), fails: true },
    Plant { name: "biq_leader_write", bug: r#"writes the start techs without their count"#, code: File("game/biq/leader.cpp", &[(r#"w.fields(r.gender(), r.start_tech_count());"#, r#"w.fields(r.gender());"#, 1)]), fails: true },
    Plant { name: "flavors_write", bug: r#"keeps one flavour more than the count"#, code: File("game/biq/flavor.cpp", &[(r#"v.first() && count < size"#, r#"v.first() && count + 1 < size"#, 1)]), fails: true },
    Plant { name: "biq_civilization_write", bug: r#"writes the scientific leaders before the diplomacy text"#, code: File("game/biq/civilization.cpp", &[(r#"r.format(), r.diplomacy_text());
	write_list(w, c, r.addr, scientific_leaders);"#, r#"r.format());
	write_list(w, c, r.addr, scientific_leaders);
	w.fields(r.diplomacy_text());"#, 1)]), fails: true },
    // The PCX decoders' (the pcx test, with the edge cases and the lines).
    Plant { name: "pcx_decode8", bug: r#"and pcx_decode16 take a run one pixel longer"#, code: File("engine/pcx.cpp", &[(r#"count = b & PcxHeader::run_count;"#, r#"count = (b & PcxHeader::run_count) + 1;"#, 1)]), fails: true },
    Plant { name: "pcx_decode8", bug: r#"loads a negative palette entry at its low byte"#, code: File("engine/pcx.cpp", &[(r#"if (sgn(k) < 0) k = ((k - 1) | 0xFFFFFF00u) + 1;"#, r#"k &= 0xFF;"#, 1)]), fails: true },
    // The original's RGB565 table is for a surface that no jgl surface is (jgl/include/jgl/surface.h,
    // SurfaceFormat; #378): the bug takes it on the RGB555 path the lines run.
    Plant { name: "dotted_hline16", bug: r#"converts through the RGB565 table"#, code: File("engine/pcx.cpp", &[(r#"jgl_at(c, 0, palette, jgl_palette::lut555);"#, r#"jgl_at(c, 0, palette, jgl_palette::lut565);"#, 1)]), fails: true },
    // The engine surface's (the pcx test, with the surface's and the reader's
    // cases).
    Plant { name: "surface_release", bug: r#"leaves the links' names it frees in the surface"#, code: File("engine/surface.cpp", &[(r#"civ3::direct<civ3::crt::free>(c, block);
			s.link_names()[i] = 0;
"#, r#"civ3::direct<civ3::crt::free>(c, block);
"#, 1)]), fails: true },
    // The call guard (civ3/include/civ3/hand_written.h, detail::scribble): a local kept
    // below the esp of a call made from the entry esp, whose callee here pushes nowhere near
    // it, reads the guard's fill; a local whose address is taken before such a call and that
    // is written only after it does not.
    Plant { name: "window_draw_frame_to_screen", bug: r#"calls origin_to_screen from the entry esp, above the point it fills"#, code: File("engine/window_drawing.cpp", &[(r#"civ3::method_at(c, depth, civ3_window_origin_to_screen, w.addr, {px, py});"#, r#"civ3::call_method(c, civ3_window_origin_to_screen, w.addr, {px, py});"#, 1)]), fails: true },
    Plant { name: "window_draw_frame_to_screen", bug: r#"takes the point's address before a call from the entry esp, and writes it after"#, code: File("engine/window_drawing.cpp", &[(r#"	if (const uint32_t jgl = rc::rd32(c.mem, civ3::globals::jgl)) civ3::virtual_at(c, depth, jgl, 0x9c, {1, 1, 1});
	const uint32_t px = c.esp - 0x14, py = c.esp - 0x18;
"#, r#"	const uint32_t px = c.esp - 0x14, py = c.esp - 0x18;
	if (const uint32_t jgl = rc::rd32(c.mem, civ3::globals::jgl)) civ3::call_virtual(c, jgl, 0x9c, {1, 1, 1});
"#, 1)]), fails: false },
    Plant { name: "window_show_tip", bug: r#"keeps as the tip's owner the ecx that tooltip_hide left"#, code: File("engine/window_tooltip.cpp", &[(r#"rc::wr32(c.mem, civ3::globals::tooltip_owner, self);"#, r#"rc::wr32(c.mem, civ3::globals::tooltip_owner, c.ecx);"#, 1)]), fails: true },
    Plant { name: "surface_init", bug: r#"keeps the surface's jgl flags when given others"#, code: File("engine/surface.cpp", &[(r#"if (flags) s.jgl_flags() = flags;
	else if (!s.jgl_flags())"#, r#"if (!flags && !s.jgl_flags())"#, 1)]), fails: true },
    Plant { name: "pcx_read", bug: r#"adds the extension to a name with a dot"#, code: File("engine/surface.cpp", &[(r#"if (rd8(c, p) == '.') return true;"#, r#"if (rd8(c, p) == '.') return false;"#, 1)]), fails: true },
    Plant { name: "pcx_read", bug: r#"gives the jgl surface the list's palette without a palette mode"#, code: File("engine/surface.cpp", &[(r#"} else if (flags & Surface::from_list) {"#, r#"} else {"#, 1), (r#"!decoded && flags & (Surface::own_palette_mode | Surface::from_list)"#, r#"!decoded"#, 1)]), fails: true },
    Plant { name: "_output", bug: r#"keeps the 0 flag of an integer with a precision"#, code: File("crt/output.cpp", &[(r#"flags &= ~fl_leadzero;"#, r#""#, 1)]), fails: true },
    // Changes that the overrides suite must pass, as they change only what
    // nothing reads (docs/ARCHITECTURE.md, "What a hand-written function
    // keeps"), with a bug planted next to them where it does read it.
    // Just below the locals that neighbor_offset writes, where the original
    // calls it 0x18 bytes lower.
    // The occupier's callees save registers in frames that only don't-care
    // reads read (the date's, #131), where the original calls it 0x18 bytes
    // lower.
    // The battle's round pauses, which its call log compares.
    Plant { name: "fighter_fight", bug: r#"leaves out the pause at a change of attacker"#, code: File("game/fight.cpp", &[(r#"if (!b.multiplayer()) b.wait(attacker_changed);"#, r#""#, 1)]), fails: true },
    Plant { name: "fighter_fight", bug: r#"pauses its rounds for another time"#, code: File("game/fight.cpp", &[(r#"round_pause = 0x28a"#, r#"round_pause = 0x28b"#, 1)]), fails: true },
    // Not the call that passed one function's argument to another (the menu
    // bar's highlight once was given only its item, and the find its
    // leftover 0, which override.h's check_pops catches): the highlight and
    // the find run only with Shift down and right_click_menu_scroll+8 (0x009f86ec) set, and
    // its writers (0x004e7a52, bl after xor ebx, ebx; 0x004e997d; 0x004ea3e0;
    // the hand-written reset in main_screen.cpp) store 0, and no instruction
    // takes an address in right_click_menu_scroll. The least certain part: of the writes at
    // [reg-0x14] that could reach it through the main screen (0x009f8700),
    // 0x004235e0 stores 0 and the other three (0x004943fb, 0x0057b4ea,
    // 0x005d0791) are taken, by their base registers, to be other objects'.
    // The other calls of the key handler's paths go to recompiled code, which
    // an extra argument leaves as it was, so the bug is in the Ctrl key's test.
    Plant { name: "main_screen_key_down", bug: r#"takes no key for one with Ctrl"#, code: File("ui/main_screen.cpp", &[(r#"if (key & 0x20000) ctrl = true;"#, r#"if (key & 0x40000) ctrl = true;"#, 1)]), fails: true },
    // A popup's choices given another member than its list (the spy
    // missions' once were, 8 bytes past it), which the popup does not show.
    Plant { name: "espionage_start_embassy", bug: r#"adds its choices 8 bytes past the popup's list"#, code: File("game/espionage_missions.cpp", &[(r#"Popup(c, popup).choices().addr, {globals::temp_str, u32(j)})"#, r#"Popup(c, popup).choices().addr + 8, {globals::temp_str, u32(j)})"#, 1)]), fails: true },
    // Just below the locals that neighbor_offset writes, where the original
    // calls it 0x18 bytes lower.
    Plant { name: "player_find_enemy_near", bug: r#"calls city_owner_at higher, with another ebp"#, code: File("game/enemy_scan.cpp", &[(r#"civ3::direct<civ3::map::city_owner_at>(c, x_at, y_at)"#, r#"[&] { const uint32_t own = c.ebp; c.ebp = 0x5a5a5a5a; const int32_t r = civ3::direct_at<civ3::map::city_owner_at>(c, depth, x_at, y_at); c.ebp = own; return r; }()"#, 1)]), fails: false },
    // The occupier's callees save registers in frames that only don't-care
    // reads read (the date's, #131), where the original calls it 0x18 bytes
    // lower.
    Plant { name: "player_find_enemy_near", bug: r#"calls the occupier higher, with another edi"#, code: File("game/enemy_scan.cpp", &[(r#"civ3::direct_at<civ3::map::combat_occupier_at>(c, depth, x_at, y_at, player, true)"#, r#"[&] { const uint32_t own = c.edi; c.edi = 0x5a5a5a5a; const int32_t r = civ3::direct<civ3::map::combat_occupier_at>(c, x_at, y_at, player, true); c.edi = own; return r; }()"#, 1)]), fails: false },
    // The battle's round pauses, which its call log compares.
    // Not the call that passed one function's argument to another (the menu
    // bar's highlight once was given only its item, and the find its
    // leftover 0, which override.h's check_pops catches): the highlight and
    // the find run only with Shift down and right_click_menu_scroll+8 (0x009f86ec) set, and
    // its writers (0x004e7a52, bl after xor ebx, ebx; 0x004e997d; 0x004ea3e0;
    // the hand-written reset in main_screen.cpp) store 0, and no instruction
    // takes an address in right_click_menu_scroll. The least certain part: of the writes at
    // [reg-0x14] that could reach it through the main screen (0x009f8700),
    // 0x004235e0 stores 0 and the other three (0x004943fb, 0x0057b4ea,
    // 0x005d0791) are taken, by their base registers, to be other objects'.
    // The other calls of the key handler's paths go to recompiled code, which
    // an extra argument leaves as it was, so the bug is in the Ctrl key's test.
    // A popup's choices given another member than its list (the spy
    // missions' once were, 8 bytes past it), which the popup does not show.
    // On-map x has no high word, so halving it before truncating agrees.
    // This must pass even in a run that plants a bug in map_tile, which
    // tile_at calls through civ3::map::tile rather than civ3_map_tile.
    Plant { name: "tile_at", bug: r#"halves on-map x before taking its low word"#, code: Text(r#"#include "civ3/game/map.h"
namespace planted_tile_at {
civ3::Tile tile_at(rc::Cpu& c, int32_t x_, int32_t y_) {
	const auto x = static_cast<uint32_t>(x_), y = static_cast<uint32_t>(y_);
	const civ3::Map map = civ3::the_map(c);
	const uint32_t half_width = static_cast<uint32_t>(map.width() >> 1);
	const uint32_t index = (half_width * y + (x >> 1 & 0xFFFF)) & 0xFFFF;
	return civ3::direct<civ3::map::tile>(c, map, static_cast<int32_t>(index));
}
}
CIV3_NATIVE(cdecl, planted_tile_at::tile_at, tile_at);
CIV3_ADAPTER(tile_at, planted_tile_at::tile_at);"#), fails: false },
    // What the original's run never wrote below the stack is what earlier
    // code left there, which no read that matters reads: a call made lower
    // passes.
    Plant { name: "player_find_enemy_near", bug: r#"calls city_owner_at lower"#, code: File("game/enemy_scan.cpp", &[(r#"civ3::direct<civ3::map::city_owner_at>(c, x_at, y_at)"#, r#"civ3::direct_at<civ3::map::city_owner_at>(c, 0x4c, x_at, y_at)"#, 1)]), fails: false },
    // Only the round pauses follow from the flag's first value.
    Plant { name: "fighter_fight", bug: r#"starts the attack's animation as not started"#, code: File("game/fight.cpp", &[(r#"bool started = began;"#, r#"bool started = false;"#, 1)]), fails: false },
    // The trade routes' second searches take a target a worker already goes to (0x00462e5f, 0x004630a6).
    Plant { name: "unit_auto_trade_routes", bug: r#"skips a target a worker goes to in its second searches too"#, code: File("game/unit_orders.cpp", &[(r#"step = resource_target(false);"#, r#"step = resource_target(true);"#, 1), (r#"step = city_target(false);"#, r#"step = city_target(true);"#, 1)]), fails: true },
    // jgl.dll's: an RGB565 pixel's green of five bits, and the tables rebuilt where a new
    // serial number came out as the old one (the jgl-palette kind's stale tables).
    Plant { name: "palette_update_tables", bug: r#"keeps five bits of green in RGB565"#, code: File("jgl/palette.cpp", &[(r#"(green >> 2) << 5"#, r#"(green >> 3) << 5"#, 1)]), fails: true },
    Plant { name: "palette_update_tables", bug: r#"rebuilds the tables of the serial they were built for"#, code: File("jgl/palette.cpp", &[(r#"if (palette.tables_serial() == serial) return 0;"#, r#""#, 1)]), fails: true },
    // jgl.dll's palette slot 0xc, its first palette entry and its global handle.
    Plant { name: "palette_animate", bug: r#"animates from the entry after the first free one"#, code: File("jgl/palette.cpp", &[(r#"hpalette, 10, 0xec, c.ecx + 0x34"#, r#"hpalette, 10, 0xec, c.ecx + 0x38"#, 1)]), fails: true },
    Plant { name: "palette_animate", bug: r#"animates without a GDI palette"#, code: File("jgl/palette.cpp", &[(r#"if (const uint32_t hpalette = rc::rd32(c.mem, jgl::globals::global_hpalette))"#, r#"if (const uint32_t hpalette = rc::rd32(c.mem, jgl::globals::global_hpalette); true)"#, 1)]), fails: true },
    // jgl.dll's window procedure's dispatch (the jgl-message kind's), a pump's range of
    // messages, and a font's metric that its holder keeps.
    Plant { name: "graphsy_window_procedure", bug: r#"gives a left button's release to the right button's handler"#, code: File("jgl/graphsy_window.cpp", &[(r#"civ3::call(c, jgl_graphsy_on_left_up, "#, r#"civ3::call(c, jgl_graphsy_on_right_up, "#, 1)]), fails: true },
    Plant { name: "graphsy_pump_key", bug: r#"takes the keys' messages up to WM_SYSKEYUP alone"#, code: File("jgl/graphsy_pump.cpp", &[(r#"pump_one(c, message::key_down, message::last_key)"#, r#"pump_one(c, message::key_down, message::sys_key_up)"#, 1)]), fails: true },
    Plant { name: "font_object_create", bug: r#"takes the external leading from the baseline"#, code: File("jgl/font.cpp", &[(r#"holder.baseline_height() = m.ascent - m.internal_leading;"#, r#"holder.baseline_height() = m.ascent - m.external_leading;"#, 1)]), fails: true },
    // jgl.dll's surfaces, sprites and list of objects (#375, #376's worlds).
    Plant { name: "jgl_surface_fill_8", bug: r#"fills a row short where its width leaves 2 or 3 pixels past its dwords"#, code: File("jgl/surface_draw.cpp", &[(r#"to = forwards<uint8_t>(c, to, quad, width & 3);"#, r#"to = forwards<uint8_t>(c, to, quad, width & 1);"#, 1)]), fails: true },
    Plant { name: "sprite_object_make_8", bug: r#"copies the pixels but the last"#, code: File("jgl/sprite.cpp", &[(r#"return make(c, Sprite(c, c.ecx), A(0), width, height, 8, size, size, size);"#, r#"return make(c, Sprite(c, c.ecx), A(0), width, height, 8, size, size, size - 1);"#, 1)]), fails: true },
    Plant { name: "object_list_add", bug: r#"leaves the list's count as it was"#, code: File("jgl/object.cpp", &[(r#"++list.count();"#, r#""#, 1)]), fails: true },
    // jgl.dll's sprites' draws (#373, #374's worlds).
    Plant { name: "sprite_blit_8_to_16", bug: r#"draws the sprite's index 0xfe too"#, code: File("jgl/sprite_draw.cpp", &[(r#"return draw_8_to_16_from(c, sprite, surface, x, y, 0xfe);"#, r#"return draw_8_to_16_from(c, sprite, surface, x, y, 0xff);"#, 1)]), fails: true },
    Plant { name: "sprite_blit_keyed_8_to_16", bug: r#"draws the sprite's index 0xfe in the colour too"#, code: File("jgl/sprite_blit_effects.cpp", &[(r#"if (rc::rd8(c.mem, from) < 0xfe) rc::wr16(c.mem, to, pixel);"#, r#"if (rc::rd8(c.mem, from) < 0xff) rc::wr16(c.mem, to, pixel);"#, 1)]), fails: true },
    Plant { name: "sprite_blit_translucent_555_8", bug: r#"blends a sixteenth less of the sprite's pixel"#, code: File("jgl/sprite_draw.cpp", &[(r#"blit::blend_555(Sixteenths, rc::rd16(c.mem, table + 2 * index), rc::rd16(c.mem, to))"#, r#"blit::blend_555(Sixteenths - 1, rc::rd16(c.mem, table + 2 * index), rc::rd16(c.mem, to))"#, 1)]), fails: true },
    Plant { name: "sprite_blit_masked", bug: r#"blends by the mask's value instead of one more"#, code: File("jgl/sprite_blit_more.cpp", &[(r#"const uint32_t a = m + 1, rest = 0x100 - a;"#, r#"const uint32_t a = m, rest = 0x100 - a;"#, 1)]), fails: true },
    // The credits' run, which waits out the original's spin between its ticks (docs/ARCHITECTURE.md, "Spins
    // waited out"): the jump model fails a due that is late or early, the early wake a tick without the
    // original's test; the spin itself, the wait left out, is the original's.
    Plant { name: "credits_run", bug: r#"waits a millisecond past the tick's time"#, code: File("ui/credits.cpp", &[(r#"self.ticked() + tick_ms + 1);"#, r#"self.ticked() + tick_ms + 2);"#, 1)]), fails: true },
    Plant { name: "credits_run", bug: r#"waits a millisecond short of the tick's time"#, code: File("ui/credits.cpp", &[(r#"self.ticked() + tick_ms + 1);"#, r#"self.ticked() + tick_ms);"#, 1)]), fails: true },
    Plant { name: "credits_run", bug: r#"ticks after the wait without the original's test"#, code: File("ui/credits.cpp", &[(r#"platform_at<platform::timer::wait_until>(c, 0, spins::Proven::credits_run_tick, self.ticked() + tick_ms + 1);"#, r#"platform_at<platform::timer::wait_until>(c, 0, spins::Proven::credits_run_tick, self.ticked() + tick_ms + 1);
			self.ticked() = now();
			virtual_at(c, 0, self.addr, Window::refresh);
			drain();"#, 1)]), fails: true },
    Plant { name: "credits_run", bug: r#"spins as the original does, without the wait"#, code: File("ui/credits.cpp", &[(r#"platform_at<platform::timer::wait_until>(c, 0, spins::Proven::credits_run_tick, self.ticked() + tick_ms + 1);"#, r#""#, 1)]), fails: false },
    // The victory screen's and the ranking's runs, which wait out their rounds where they repeat
    // (docs/ARCHITECTURE.md, "Repeated rounds waited out"): the tester's frame_wait fails a round that
    // the real wait would drop where it changes memory (a still that ends late or claims a fade or the
    // blink's next cycle), and input that waits at the wait (the wait before the round's pumps); the
    // rounds without the wait are the original's. A still claimed for the round after which the
    // ranking's phase ends fails at the round that comes back to the cycle (platform/rounds.h, dropped).
    Plant { name: "victory_screen_show", bug: r#"waits a millisecond past the next remark's time"#, code: File("ui/victory_screen.cpp", &[(r#"end = next;                        // gone until the next"#, r#"end = next + 1;                    // gone until the next"#, 1)]), fails: true },
    Plant { name: "victory_screen_show", bug: r#"takes the remark's fade for still"#, code: File("ui/victory_screen.cpp", &[(r#"if (t < gone) return std::nullopt; // its fade"#, r#"if (t < gone) return reading + static_cast<uint32_t>(gone - t); // its fade"#, 1)]), fails: true },
    Plant { name: "victory_screen_show", bug: r#"waits before the round's pumps"#, code: File("ui/victory_screen.cpp", &[(r#"call_at(c, depth, civ3_pump_mouse);
		call_at(c, depth, civ3_pump_keyboard);
		// The only change from the original, which goes round again at once
		// here (0x005ce8a9): the round waited out where it repeats.
		platform_at<platform::window::frame_wait>(c, depth, rounds::Proven::victory_screen_show_round, [self](uint32_t t) { return remark_still(self, t); });"#, r#"platform_at<platform::window::frame_wait>(c, depth, rounds::Proven::victory_screen_show_round, [self](uint32_t t) { return remark_still(self, t); });
		call_at(c, depth, civ3_pump_mouse);
		call_at(c, depth, civ3_pump_keyboard);"#, 1)]), fails: true },
    Plant { name: "victory_screen_show", bug: r#"goes round as the original does, without the wait"#, code: File("ui/victory_screen.cpp", &[(r#"platform_at<platform::window::frame_wait>(c, depth, rounds::Proven::victory_screen_show_round, [self](uint32_t t) { return remark_still(self, t); });"#, r#""#, 1)]), fails: false },
    Plant { name: "rank_view_show", bug: r#"takes the blink's fade for still"#, code: File("ui/rank_view.cpp", &[(r#"if (blink < blink_fade) return std::nullopt;"#, r#"if (blink < blink_fade) return reading + u32(blink_fade - blink);"#, 1)]), fails: true },
    Plant { name: "rank_view_show", bug: r#"waits a millisecond past the blink's cycle"#, code: File("ui/rank_view.cpp", &[(r#"blink_on + 1 : blink_cycle) - blink);"#, r#"blink_on + 1 : blink_cycle + 1) - blink);"#, 1)]), fails: true },
    Plant { name: "rank_view_show", bug: r#"claims the blink's stills in every phase, so a still where the strike's draw ends its phase"#, code: File("ui/rank_view.cpp", &[(r#"if (self.phase() != 2) return std::nullopt;"#, r#""#, 1)]), fails: true },
    Plant { name: "rank_view_show", bug: r#"waits before the round's pumps"#, code: File("ui/rank_view.cpp", &[(r#"call(c, civ3_pump_mouse);
				call(c, civ3_pump_keyboard);
				// The only change from the original, which goes round again at
				// once here (0x005896b1): the round waited out where it repeats.
				platform_at<platform::window::frame_wait>(c, 0, rounds::Proven::rank_view_show_round, [self](uint32_t t) { return blink_still(self, t); });"#, r#"platform_at<platform::window::frame_wait>(c, 0, rounds::Proven::rank_view_show_round, [self](uint32_t t) { return blink_still(self, t); });
				call(c, civ3_pump_mouse);
				call(c, civ3_pump_keyboard);"#, 1)]), fails: true },
    Plant { name: "rank_view_show", bug: r#"goes round as the original does, without the wait"#, code: File("ui/rank_view.cpp", &[(r#"platform_at<platform::window::frame_wait>(c, 0, rounds::Proven::rank_view_show_round, [self](uint32_t t) { return blink_still(self, t); });"#, r#""#, 1)]), fails: false },
];
