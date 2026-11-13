//! The overrides suite's test of the engine's PCX decoders and of its surface
//! (civ3/engine/pcx.cpp and surface.cpp): the overrides that overrides.toml marks `test = "pcx"`.
//!
//! The decoders, the dotted lines and the surface's methods work on jgl's object, surfaces and
//! palettes through their methods, the PCX reader maps its file and loads palettes of the engine's:
//! random states of their arguments would make none of them, so the test builds a world in the BIG
//! region: the engine's surfaces, jgl's object, which makes and destroys the jgl surface, and the jgl
//! surface, whose methods are guest functions (its creation, which sizes it, its pixels, pixel
//! addresses, pitch, format and clip RECT, which the world sets), a delegate of the engine's surface,
//! palettes with a jgl palette and its lookup tables, the engine's palette list, the file's bytes, and
//! stubs of the game functions that would need the rest of the engine: the tables the surface holds,
//! and the flc test's stubs where it has them (shared by entry: the palette's constructor and
//! destructor), with that test's places for what they read; operator new and delete are the other
//! tests' stubs, which allocate from the world's heap. The mapped file (which the text test tests) maps
//! the world's file, which a file system (gen-world's files) holds, found by its whole name, or fails as the
//! state says. The jgl surface's unlock, which the decoders call after writing, goes on with an FNV-1a
//! hash of the surface's pixels in the call log, and the jgl palette's SetRGB with one of the colours it
//! is given, so that the pixels and the palette are compared after every call.
//!
//! Each state is a script of calls that a driver runs: the front end, the two decoders and the four
//! lines, the surface's constructor, destructors, release, init and create, and the reader, and writes of
//! dwords between them. After each call it notes eax, of ecx and edx what the function keeps (all of them
//! with `frame = true`, else the parts its `keeps` lists), and hashes of two areas, the jgl surface's
//! fields and the engine's surface by default. A later call writes over an earlier one's frame, which the
//! test compares after the last, so most states make one call. The states are:
//! - every PCX of the installs, each content once, read through the reader as the game reads them, with
//!   each of its palette modes, into 8 bits or (as its hash picks) 16 bits through a delegate, of either
//!   format and pitch;
//! - PCX files made for the edge cases: runs of every count (0 among them), literal bytes, runs across the
//!   ends of lines and of the image, odd widths, the optional prefix, headers that are not 8-bit RLE PCX or
//!   of another version, bits and planes, palettes loaded at offsets that wrap around or are negative, and
//!   the surface's creation or its pixels failing;
//! - the lines: horizontal and vertical, of both depths, either way round, out of the clip RECT, clipped,
//!   empty, outside the surface, of palette indices through each format's table or of pixels, and without
//!   a jgl surface;
//! - the surface: constructed over random bytes, destroyed and deleted with and without a jgl surface, its
//!   own palette and blocks of the heap, while surface_create is making a jgl surface or not; init's flags,
//!   kinds and failures; create through init or a delegate;
//! - the reader: each palette mode and flags beyond them, with a palette given or not, the surface's own
//!   palette made, kept or deleted, its allocation failing, the palette list empty or not; names with and
//!   without a dot, a dot first or in a folder, none; the file missing, its mapping or view failing, the
//!   decoder failing; files read one after another into the same surface, and into one without a jgl
//!   surface.

use crate::common::*;
use crate::corpus;
use crate::flc;
use civ3_gen::gen_funcs::{copy_snippet, globals_init};
use civ3_gen::harness::*;
use civ3_gen::lines;
use civ3_gen::random::Random;
use civ3_gen::state::State;
use civ3_gen_core::generate::import_slots;
use civ3_gen_core::registry::{Dedicated, Gen, Module};
use civ3_gen_stubs::answers;
use civ3_gen_stubs::files_stubs as f_;
use civ3_gen_stubs::guest::{g, l, Guest};
use civ3_gen_stubs::tables::Contribution;
use civ3_gen_world::cx::Places;
use civ3_gen_world::files::one_file;
use std::collections::HashMap;
use std::sync::Arc;

pub const NAMES: [&str; 18] = [
    "pcx_decode", "pcx_decode16", "pcx_decode8", "dotted_hline16", "dotted_vline16", "dotted_hline8", "dotted_vline8", "surface_construct", "surface_delete", "surface_destruct", "surface_release",
    "surface_init", "surface_create", "pcx_read", "pcx_image_size", "surface_slot_init", "surface_slot_create",
    "surface_slot_release",
];

// The world, at the start of BIG: what the stubs and guest methods read. The flc test's stubs, which
// this test shares (the palette's constructor and destructor), read that test's places (flc::W_*): the
// next palette of the pool that the palette list makes, the jgl palette that the palettes' slot 0 makes,
// and the one the palette's constructor gives (the decoder's local palette's, which the game's has none
// of). After them this test's: the engine surface's delegate, what the jgl surface's creation returns and
// the extra pixels of the pitch it gives.
const W_LOCAL_JGL: i64 = flc::W_CONSTRUCTED_JGL;
const W_JGL_PALETTE: i64 = flc::W_JGL_PALETTE;
const VT_PALETTE: i64 = flc::VT_PALETTE;
const W_DELEGATE: i64 = BIG + 0x30;
const W_CREATE: i64 = BIG + 0x34;
const W_PITCH_EXTRA: i64 = BIG + 0x38;
// The file system with the file the mapped file maps (files::one_file), whose record's bytes
// and size a script sets.
const FS_AT: i64 = BIG + 0x22000;
const W_DATA: i64 = FS_AT + f_::F_DATA;
const W_SIZE: i64 = FS_AT + f_::F_SIZE;
// The objects: the jgl surface (below), palettes with and without their jgl palette, the jgl palette
// (vtable, lookup tables), jgl's object, the delegate and the default font, which surface_set_font takes
// if its second dword is set; the flc test's vtables (flc::VTABLES, 0x400 to 0x600), this test's; the
// engine surfaces (one with the jgl surface, one without, and one for the constructor); the palette list's
// virtual base, arena, nodes and pool of palettes.
const JGL_SURF: i64 = BIG + 0x100;
const PALETTE_AT: i64 = BIG + 0x200;
const PALETTE_EMPTY: i64 = BIG + 0x260;
const JGL_PAL: i64 = BIG + 0x2c0;
const JGL_OBJECT: i64 = BIG + 0x300;
const DELEGATE_AT: i64 = BIG + 0x310;
const FONT_AT: i64 = BIG + 0x320;
const VTABLES: i64 = BIG + 0x600; // 0x100 bytes each, after the flc test's
const VT_SURF: i64 = VTABLES;
const VT_JGL: i64 = VTABLES + 0x100;
const VT_JGLPAL: i64 = VTABLES + 0x200;
const VT_JGL_OBJECT: i64 = VTABLES + 0x300;
const VT_DELEGATE: i64 = VTABLES + 0x400;
const VT_LIST: i64 = VTABLES + 0x500;
const SURFACE_SIZE: i64 = 0x2b8;
const SURF_AT: i64 = BIG + 0x1000;
const SURF_NONE: i64 = BIG + 0x1300;
const SURF_B: i64 = BIG + 0x1600;
const LIST_BASE: i64 = BIG + 0x1900;
const ARENA_AT: i64 = BIG + 0x1980;
const NODES: i64 = BIG + 0x1a00; // nodes of 0x40 bytes
const ARENA_BUFFER: i64 = BIG + 0x2000;
const ARENA_SIZE: i64 = 0x800;
const POOL: i64 = BIG + 0x2800;
const POOL_COUNT: i64 = 16;
const PALETTE_SIZE: i64 = 0x58;
const STRINGS: i64 = BIG + 0x3000;
const STRINGS_END: i64 = BIG + 0x4000;
const SCRIPT: i64 = BIG + 0x4000;
const LOG_AREA: i64 = BIG + 0x10000;
const LOG_AREA_SIZE: i64 = 0x10000;
const LUTS: i64 = BIG + 0x20000; // the RGB555 table, then the RGB565 one
const QUEUE: i64 = BIG + 0x21000;
const HEAP: i64 = BIG + 0x30000; // the generic stubs' of operator new and malloc
const HEAP_END: i64 = BIG + 0xc0000;
const IN2: i64 = BIG + 0xc0000; // a second file's bytes, made for the edge cases
const IN: i64 = BIG + 0x100000; // the file's bytes, up to 2 MiB
const PIX: i64 = BIG + 0x300000; // the jgl surface's pixels, to the end of BIG
const PIX_SIZE: i64 = 0xC00000;
// The jgl surface's fields that its guest methods use: the pixels, width and height, pitch in pixels, the
// pixel format (bits, then 0 for RGB555 or 1 for RGB565), the clip RECT, what LockBits gives, and its owner.
const J_WIDTH: i64 = 8;
const J_HEIGHT: i64 = 0xc;
const J_PITCH: i64 = 0x10;
const J_BITS: i64 = 0x14;
const J_CLIP: i64 = 0x1c;
const J_LOCK: i64 = 0x2c;
const J_OWNER: i64 = 0x30;
const J_PIXELS: i64 = 4;
const JGL_FIELDS: i64 = 0x34;
// The sizes the jgl surface's creation accepts: within the pixels at 16 bits.
const MAX_SIDE: i64 = 0x4000;

// The script: operations of OP_SIZE bytes, (op, object in ecx, six arguments, two areas whose bytes the
// note hashes, as address and size).
const OP_SET: i64 = 1;
const OP_DECODE: i64 = 2;
const OP_DECODE16: i64 = 3;
const OP_DECODE8: i64 = 4;
const OP_HLINE16: i64 = 5;
const OP_VLINE16: i64 = 6;
const OP_HLINE8: i64 = 7;
const OP_VLINE8: i64 = 8;
const OP_CONSTRUCT: i64 = 9;
const OP_DELETE: i64 = 10;
const OP_DESTRUCT: i64 = 11;
const OP_RELEASE: i64 = 12;
const OP_INIT: i64 = 13;
const OP_CREATE: i64 = 14;
const OP_READ: i64 = 15;
const OP_IMAGE_SIZE: i64 = 16;
// The surface's vtable slots 0 to 2 (civ3/game/folded_methods.cpp), which call init without flags, create
// and release.
const OP_SLOT_INIT: i64 = 17;
const OP_SLOT_CREATE: i64 = 18;
const OP_SLOT_RELEASE: i64 = 19;
const CALLS: [(i64, &str, i64); 18] = [
    (OP_DECODE, "pcx_decode", 5),
    (OP_DECODE16, "pcx_decode16", 5),
    (OP_DECODE8, "pcx_decode8", 5),
    (OP_HLINE16, "dotted_hline16", 4),
    (OP_VLINE16, "dotted_vline16", 4),
    (OP_HLINE8, "dotted_hline8", 4),
    (OP_VLINE8, "dotted_vline8", 4),
    (OP_CONSTRUCT, "surface_construct", 0),
    (OP_DELETE, "surface_delete", 1),
    (OP_DESTRUCT, "surface_destruct", 0),
    (OP_RELEASE, "surface_release", 0),
    (OP_INIT, "surface_init", 6),
    (OP_CREATE, "surface_create", 3),
    (OP_READ, "pcx_read", 5),
    (OP_IMAGE_SIZE, "pcx_image_size", 3),
    (OP_SLOT_INIT, "surface_slot_init", 4),
    (OP_SLOT_CREATE, "surface_slot_create", 3),
    (OP_SLOT_RELEASE, "surface_slot_release", 0),
];
// The cdecl one, whose arguments the driver pops.
const CDECL: &str = "pcx_image_size";
const OP_SIZE: i64 = 48;
const SCRIPT_MAX: i64 = (LOG_AREA - SCRIPT) / OP_SIZE;

const PREFIX: &[u8] = b"monkey sweats on a tuesday\0";
// The original's (translation blocks) and the lifted code's (seconds) limits: the largest files have millions
// of pixels.
const LIMITS: (i64, i64) = (0x80000000, 120);
// The reader's flags: the surface's own palette, or one of the palette list.
const OWN: i64 = 1;
const FROM_LIST: i64 = 2;
const NAME: &[u8] = b"Art\\Test.pcx";

// The files.

/// Run-length coded `rows` (each already the line's bytes): runs of up to 63 bytes, single bytes below 0xc0
/// as themselves; with `rng`, also runs of 1 and runs of 0 (which write nothing) now and then, and with
/// `across` runs that go on into the next line.
fn encode(rows: &[Vec<u8>], mut rng: Option<&mut Random>, across: bool) -> Vec<u8> {
    let joined;
    let parts: Vec<&[u8]> = if across {
        joined = rows.concat();
        vec![&joined]
    } else {
        rows.iter().map(|r| &r[..]).collect()
    };
    let mut out = Vec::new();
    for row in parts {
        let mut i = 0;
        while i < row.len() {
            let b = row[i];
            let mut n = 1;
            while i + n < row.len() && row[i + n] == b && n < 63 {
                n += 1;
            }
            if let Some(r) = rng.as_deref_mut() {
                if r.random() < 0.05 {
                    out.extend_from_slice(&[0xC0, r.randrange_to(256) as u8]);
                }
            }
            let literal = n == 1 && b < 0xC0 && !rng.as_deref_mut().is_some_and(|r| r.random() < 0.2);
            if literal {
                out.push(b);
            } else {
                out.extend_from_slice(&[0xC0 | n as u8, b]);
            }
            i += n;
        }
    }
    out
}

/// A PCX's header fields that its edge cases change.
#[derive(Clone, Copy)]
struct Head {
    bpl: Option<i64>,
    version: u8,
    bits: u8,
    planes: u8,
    manufacturer: u8,
    encoding: u8,
    xmin: i64,
    ymin: i64,
}

const HEAD: Head = Head { bpl: None, version: 5, bits: 8, planes: 1, manufacturer: 10, encoding: 1, xmin: 0, ymin: 0 };

/// A PCX file: its header, the coded pixels and the 256-colour palette (a 0x0c byte and 0x300 bytes) if
/// given.
fn pcx(width: i64, height: i64, body: &[u8], palette: &[u8], h: Head) -> Vec<u8> {
    let mut out = vec![0u8; 0x80];
    out[..4].copy_from_slice(&[h.manufacturer, h.version, h.encoding, h.bits]);
    let mut put = |at: usize, v: i64| out[at..at + 2].copy_from_slice(&(v as u16).to_le_bytes());
    put(4, h.xmin);
    put(6, h.ymin);
    put(8, h.xmin + width - 1);
    put(10, h.ymin + height - 1);
    put(0x42, h.bpl.unwrap_or(width + (width & 1)));
    out[0x41] = h.planes;
    out.extend_from_slice(body);
    if !palette.is_empty() {
        out.push(0x0c);
        out.extend_from_slice(palette);
    }
    out
}

/// Lines of `bpl` bytes: flat stretches, noise and bytes from 0xc0 up.
fn image(rng: &mut Random, height: i64, bpl: i64) -> Vec<Vec<u8>> {
    let mut rows = Vec::with_capacity(height as usize);
    for _ in 0..height {
        let mut row = Vec::new();
        while (row.len() as i64) < bpl {
            let k = rng.random();
            let n = rng.randrange(1, 90);
            if k < 0.4 {
                let b = rng.randrange_to(256) as u8;
                row.resize(row.len() + n as usize, b);
            } else if k < 0.7 {
                rng.randbytes_into(n as usize, &mut row);
            } else {
                for _ in 0..n {
                    row.push(rng.randrange(0xC0, 0x100) as u8);
                }
            }
        }
        row.truncate(bpl as usize);
        rows.push(row);
    }
    rows
}

fn made_head(rng: &mut Random, width: i64, height: i64, across: bool, h: Head) -> Vec<u8> {
    let bpl = width + (width & 1);
    let rows = image(rng, height, bpl);
    let body = encode(&rows, Some(rng), across);
    let palette = rng.randbytes(0x300);
    pcx(width, height, &body, &palette, h)
}

fn made(rng: &mut Random, width: i64, height: i64) -> Vec<u8> {
    made_head(rng, width, height, false, HEAD)
}

// Guest code.

/// The jgl surface's creation (width, height, ..., at [esp+bits]) in the world: the world's error, or the
/// surface at `jgl` sized, its pitch the width and the world's extra pixels; sizes that its pixels cannot
/// hold are refused (0x17).
fn sizing(jgl: &str, bits: i64) -> Vec<String> {
    lines![
        format!("mov eax, dword ptr [{W_CREATE:#x}]"),
        "test eax, eax",
        "jnz 9f",
        format!("mov edx, {jgl}"),
        "mov eax, dword ptr [esp+4]",
        format!("cmp eax, {MAX_SIDE}"),
        "ja 8f",
        format!("mov dword ptr [edx+{J_WIDTH}], eax"),
        format!("add eax, dword ptr [{W_PITCH_EXTRA:#x}]"),
        format!("mov dword ptr [edx+{J_PITCH}], eax"),
        "mov eax, dword ptr [esp+8]",
        format!("cmp eax, {MAX_SIDE}"),
        "ja 8f",
        format!("mov dword ptr [edx+{J_HEIGHT}], eax"),
        format!("imul eax, dword ptr [edx+{J_PITCH}]"),
        format!("cmp eax, {:#x}", PIX_SIZE / 2 - 0x10000),
        "ja 8f",
        format!("mov eax, dword ptr [esp+{bits}]"),
        format!("mov dword ptr [edx+{J_BITS}], eax"),
        "xor eax, eax",
        "jmp 9f",
        "8:",
        "mov eax, 0x17",
        "9:",
        "ret 16"
    ]
}

fn pixel(shift: i64) -> Vec<String> {
    lines![
        "mov eax, dword ptr [esp+4]",
        format!("cmp eax, dword ptr [ecx+{J_WIDTH}]"),
        "jae 1f",
        "mov edx, dword ptr [esp+8]",
        format!("cmp edx, dword ptr [ecx+{J_HEIGHT}]"),
        "jae 1f",
        format!("imul edx, dword ptr [ecx+{J_PITCH}]"),
        "add eax, edx",
        format!("shl eax, {shift}"),
        format!("add eax, dword ptr [ecx+{J_PIXELS}]"),
        "ret 8",
        "1:",
        "xor eax, eax",
        "ret 8"
    ]
}

/// The guest methods of the world's objects: (name, Guest, the vtable slot it fills, the vtable). Each call
/// is recorded, but not eax and edx, which are scratch at a call.
fn guests() -> Vec<(&'static str, Guest, i64, i64)> {
    let mut unlock = lines![
        "push esi",
        "push ebx",
        format!("mov ebx, dword ptr [ecx+{J_PITCH}]"),
        format!("imul ebx, dword ptr [ecx+{J_HEIGHT}]"),
        format!("cmp dword ptr [ecx+{J_BITS}], 16"),
        "jne 5f",
        "add ebx, ebx",
        "5:",
        format!("push dword ptr [ecx+{J_PIXELS}]"),
        "pop edx"
    ];
    unlock.extend(hash_bytes("edx", "ebx"));
    unlock.extend(flc::log_eax());
    unlock.extend(lines!["pop ebx", "pop esi", "ret 4"]);
    // SetRGB(colours, first, n): a hash of the colours, of at most 256.
    let mut set_rgb = lines!["push esi", "push ebx", "mov ebx, dword ptr [esp+20]", "cmp ebx, 256", "jbe 5f", "mov ebx, 256", "5:", "lea ebx, [ebx+ebx*2]", "mov edx, dword ptr [esp+12]"];
    set_rgb.extend(hash_bytes("edx", "ebx"));
    set_rgb.extend(flc::log_eax());
    set_rgb.extend(lines!["pop ebx", "pop esi", "ret 12"]);
    // jgl's object: a new surface of an owner is the world's jgl surface, whose owner it becomes, and the
    // destruction of one clears its owner's pointer to it, as jgl's destructor does.
    let new_surface = lines!["mov eax, dword ptr [esp+4]", format!("mov dword ptr [{:#x}], eax", JGL_SURF + J_OWNER), format!("mov eax, {JGL_SURF:#x}"), "ret 8"];
    let destroy_surface = lines!["mov eax, dword ptr [esp+4]", "test eax, eax", "jz 1f", format!("mov edx, dword ptr [eax+{J_OWNER}]"), "test edx, edx", "jz 1f", "mov dword ptr [edx+4], 0", "1:", "ret 4"];
    vec![
        ("surface_delegate", g(0, lines![format!("mov eax, dword ptr [{W_DELEGATE:#x}]"), "ret"]).this(), 0x10, VT_SURF),
        ("jgl_new_surface", g(2, new_surface).this(), 0x7c, VT_JGL_OBJECT),
        ("jgl_destroy_surface", g(1, destroy_surface).this(), 0x8c, VT_JGL_OBJECT),
        ("jgl_create", g(4, sizing("ecx", 12)).this(), 0x04, VT_JGL),
        // The delegate's slot 3 (width, height, 1, bits) sizes the jgl surface that the engine's surface
        // holds, as if it made it.
        ("delegate_create", g(4, sizing(&format!("{JGL_SURF:#x}"), 16)).this(), 0x0c, VT_DELEGATE),
        ("jgl_pixel8", g(2, pixel(0)).this(), 0x14, VT_JGL),
        ("jgl_pixel16", g(2, pixel(1)).this(), 0x1c, VT_JGL),
        ("jgl_bits8", g(0, lines![format!("mov eax, dword ptr [ecx+{J_LOCK}]"), "ret"]).this(), 0x18, VT_JGL),
        ("jgl_bits16", g(0, lines![format!("mov eax, dword ptr [ecx+{J_LOCK}]"), "ret"]).this(), 0x20, VT_JGL),
        ("jgl_unlock", g(1, unlock).this(), 0x24, VT_JGL),
        ("jgl_clip", g(0, lines![format!("lea eax, [ecx+{J_CLIP}]"), "ret"]).this(), 0xcc, VT_JGL),
        ("jgl_pitch", g(0, lines![format!("mov eax, dword ptr [ecx+{J_PITCH}]"), "ret"]).this(), 0xe0, VT_JGL),
        ("jgl_format", g(0, lines![format!("lea eax, [ecx+{J_BITS}]"), "ret"]).this(), 0xe4, VT_JGL),
        ("jgl_set_palette", g(1, l(&["ret 4"])).this(), 0xec, VT_JGL),
        ("palette_make", g(0, flc::palette_make_body()).this(), 0x00, VT_PALETTE),
        ("jgl_set_rgb", g(3, set_rgb).this(), 0x14, VT_JGLPAL),
        ("jgl_lut555", g(0, l(&["mov eax, dword ptr [ecx+4]", "ret"])).this(), 0x18, VT_JGLPAL),
        ("jgl_lut565", g(0, l(&["mov eax, dword ptr [ecx+8]", "ret"])).this(), 0x1c, VT_JGLPAL),
        // The palette list's slot 0 fills an item with the pool's next palette, which it leaves in the
        // list's `made`.
        ("list_fill", g(1, flc::list_fill_body()).this(), 0x00, VT_LIST),
    ]
}

/// The game functions that the test stubs, by their overrides.toml names: their Guests, and the flc test's
/// stubs of the palette's constructor and destructor. The tables that the surface holds are left as they
/// are. The table's destructor is the popups' destructors' part too, which every test shares
/// (consts::POPUP_PARTS): this is its stub in the tables by then, game_stubs_2's unrecorded.
fn stubs() -> Vec<(&'static str, Guest)> {
    let [construct, destruct] = flc::palette_stubs();
    vec![
        ("table_construct", g(0, l(&["mov eax, ecx", "ret"])).this().game().returns(answers::this(""))),
        ("table_destruct", g(0, l(&["ret"])).this().game().unrecorded()),
        ("surface_reset_links", g(0, l(&["ret"])).this().game()),
        ("surface_reset_dropdowns", g(0, l(&["ret"])).this().game()),
        construct,
        destruct,
    ]
}

/// `stubs()`, as the suite's game stubs.
pub fn contribution() -> Contribution {
    Contribution { module: "pcx", game_stubs: stubs().into_iter().map(|(n, s)| (n.to_owned(), s)).collect(), ..Contribution::default() }
}

/// The driver at label `name`: it runs the script at SCRIPT, calling targets[fn] for the operations, and
/// notes each call (PCX_note) with its index, hashes of the operation's two areas (PCX_hash) and eax, ecx and
/// edx on return, of ecx and edx the bits kept[fn]. It returns the number of operations.
fn driver(name: &str, targets: &HashMap<&str, String>, kept: &HashMap<&str, (i64, i64, i64)>) -> Snip {
    let mut d = lines![
        format!("{name}:"),
        "push ebx",
        "push esi",
        "push edi",
        "push ebp",
        format!("mov esi, {SCRIPT:#x}"),
        "xor ebp, ebp",
        "10:",
        "mov eax, dword ptr [esi]",
        format!("cmp eax, {OP_SET}"),
        "jne 11f",
        "mov ecx, dword ptr [esi+4]",
        "mov edx, dword ptr [esi+8]",
        "mov dword ptr [ecx], edx",
        "jmp 18f",
        "11:"
    ];
    for (op, f, nargs) in CALLS {
        d.push(format!("cmp eax, {op}"));
        d.push(format!("jne {}f", 20 + op));
        for k in (0..nargs).rev() {
            d.push(format!("push dword ptr [esi+{}]", 8 + 4 * k));
        }
        d.push("mov ecx, dword ptr [esi+4]".to_owned());
        d.push(format!("call {}", targets[f]));
        if f == CDECL {
            d.push(format!("add esp, {}", 4 * nargs));
        }
        mask_lines(&mut d, kept[f]);
        d.push("jmp 17f".to_owned());
        d.push(format!("{}:", 20 + op));
    }
    d.extend(lines![
        "jmp 19f",
        "17:",
        "push edx",
        "push ecx",
        "push eax",
        "push dword ptr [esi+44]",
        "push dword ptr [esi+40]",
        "call PCX_hash",
        "add esp, 8",
        "mov edi, eax",
        "push dword ptr [esi+36]",
        "push dword ptr [esi+32]",
        "call PCX_hash",
        "add esp, 8",
        "push edi",
        "push eax",
        "push ebp",
        "call PCX_note",
        "add esp, 24",
        "18:",
        format!("add esi, {OP_SIZE}"),
        "inc ebp",
        "jmp 10b",
        "19:",
        "mov eax, ebp",
        "pop ebp",
        "pop edi",
        "pop esi",
        "pop ebx",
        "ret"
    ]);
    Snippet::named(d, name).share()
}

// The states.

#[derive(Default)]
struct Script {
    ops: Vec<u8>,
    strings: Vec<u8>,
}

impl Script {
    /// With the default areas: the jgl surface's fields and the object.
    fn op(self, code: i64, obj: i64, args: &[i64]) -> Script {
        self.op_watching(code, obj, args, (JGL_SURF, JGL_FIELDS), (obj, SURFACE_SIZE))
    }

    fn op_watching(mut self, code: i64, obj: i64, args: &[i64], watch: (i64, i64), watch_b: (i64, i64)) -> Script {
        push32(&mut self.ops, &[code, obj]);
        push32(&mut self.ops, args);
        push32(&mut self.ops, &vec![0; 6 - args.len()]);
        push32(&mut self.ops, &[watch.0, watch.1, watch_b.0, watch_b.1]);
        self
    }

    /// A string's address in the world, placed, or 0 for none.
    fn s(&mut self, text: Option<&[u8]>) -> i64 {
        let Some(text) = text else { return 0 };
        let at = STRINGS + self.strings.len() as i64;
        self.strings.extend_from_slice(text);
        self.strings.push(0);
        assert!(STRINGS + self.strings.len() as i64 <= STRINGS_END, "pcx: the script's strings do not fit");
        at
    }

    fn set(self, addr: i64, value: i64) -> Script {
        self.op(OP_SET, addr, &[value])
    }

    /// Front end or decoder `op` over the file of `size` bytes at `data`.
    fn decode_at(self, size: i64, palette: i64, first: i64, count: i64, op: i64, data: i64) -> Script {
        self.op(op, SURF_AT, &[data, size, palette, first, count])
    }

    fn decode(self, size: i64, palette: i64, first: i64, count: i64, op: i64) -> Script {
        self.decode_at(size, palette, first, count, op, IN)
    }

    fn decode_plain(self, size: i64, op: i64) -> Script {
        self.decode(size, PALETTE_AT, 0, 256, op)
    }

    /// A horizontal line (a, b, across) or a vertical one (across, a, b).
    fn line(self, op: i64, a: i64, b: i64, across: i64, colour: i64, obj: i64) -> Script {
        if matches!(op, OP_HLINE16 | OP_HLINE8) {
            self.op(op, obj, &[a, b, across, colour])
        } else {
            self.op(op, obj, &[across, a, b, colour])
        }
    }

    fn construct(self) -> Script {
        self.op(OP_CONSTRUCT, SURF_B, &[])
    }

    fn delete(self, flags: i64, obj: i64) -> Script {
        self.op(OP_DELETE, obj, &[flags])
    }

    fn destruct(self, obj: i64) -> Script {
        self.op(OP_DESTRUCT, obj, &[])
    }

    fn release(self, obj: i64) -> Script {
        self.op(OP_RELEASE, obj, &[])
    }

    fn init(self, width: i64, height: i64, bits: i64, flags: i64, kind: i64, obj: i64) -> Script {
        self.op(OP_INIT, obj, &[width, height, bits, flags, kind, 0x5a5a5a5a])
    }

    fn create(self, width: i64, height: i64, bits: i64) -> Script {
        self.op(OP_CREATE, SURF_AT, &[width, height, bits])
    }

    fn slot_init(self, width: i64, height: i64, bits: i64, flags: i64) -> Script {
        self.op(OP_SLOT_INIT, SURF_AT, &[width, height, bits, flags])
    }

    fn slot_create(self, width: i64, height: i64, bits: i64) -> Script {
        self.op(OP_SLOT_CREATE, SURF_AT, &[width, height, bits])
    }

    fn slot_release(self) -> Script {
        self.op(OP_SLOT_RELEASE, SURF_AT, &[])
    }

    fn read_full(mut self, path: Option<&[u8]>, flags: i64, palette: i64, first: i64, count: i64, obj: i64) -> Script {
        let p = self.s(path);
        self.op(OP_READ, obj, &[p, palette, first, count, flags])
    }

    fn read(self, path: &[u8], flags: i64) -> Script {
        self.read_full(Some(path), flags, 0, 0, 256, SURF_AT)
    }

    /// The image's size by name, into two dwords of the strings' (none where `outputs` is false), which the
    /// note hashes.
    fn image_size(mut self, path: Option<&[u8]>, outputs: bool) -> Script {
        let width = if outputs { self.s(Some(b"\xaa\xaa\xaa")) } else { 0 };
        let height = if outputs { self.s(Some(b"\xbb\xbb\xbb")) } else { 0 };
        let p = self.s(path);
        let or_strings = |a: i64| if a != 0 { a } else { STRINGS };
        self.op_watching(OP_IMAGE_SIZE, 0, &[p, width, height], (or_strings(width), 4), (or_strings(height), 4))
    }

    fn bytes(&self) -> Arc<[u8]> {
        let n = self.ops.len() as i64 / OP_SIZE;
        assert!(n < SCRIPT_MAX, "pcx: a script of {n} operations is too long");
        let mut out = Vec::with_capacity(self.ops.len() + OP_SIZE as usize);
        out.extend_from_slice(&self.ops);
        out.resize(self.ops.len() + OP_SIZE as usize, 0);
        Arc::from(out)
    }
}

/// A state: the file, the script and the world: the delegate, the screen's bits, the format, the pitch's extra
/// pixels, the jgl surface's creation's result, whether LockBits gives the pixels, whether the decoder's local
/// palette has a jgl palette, the default palette, the jgl surface's size, bits and clip RECT before the
/// script; the name the file is found by, whether it opens, its mapping or view fails, a second file (at IN2),
/// how many blocks the heap gives (operator new's and malloc's, the generic stubs') before they fail, the
/// palette list's nodes and whether it has an arena; whether surface_create is making a jgl surface, and the
/// engine surface's own palette, jgl flags, kind and blocks.
#[derive(Clone)]
struct Case {
    data: Input,
    strings: Arc<[u8]>,
    script: Arc<[u8]>,
    delegate: bool,
    screen_bits: i64,
    rgb565: i64,
    pitch_extra: i64,
    create: i64,
    locks: bool,
    local_jgl: bool,
    default_palette: i64,
    surface: (i64, i64, i64),
    clip: Option<[i64; 4]>,
    name: Vec<u8>,
    opens: bool,
    map_fails: bool,
    view_fails: bool,
    data2: Arc<[u8]>,
    news_left: i64,
    list_nodes: i64,
    list_arena: bool,
    creating: i64,
    own_palette: i64,
    jgl_flags: i64,
    kind: i64,
    blocks: Vec<(i64, i64)>,
}

impl Case {
    fn new(data: Input, script: Script) -> Case {
        Case {
            data,
            strings: Arc::from(&script.strings[..]),
            script: script.bytes(),
            delegate: false,
            screen_bits: 16,
            rgb565: 0,
            pitch_extra: 0,
            create: 0,
            locks: true,
            local_jgl: true,
            default_palette: PALETTE_AT,
            surface: (64, 32, 8),
            clip: None,
            name: NAME.to_vec(),
            opens: true,
            map_fails: false,
            view_fails: false,
            data2: Arc::from(&[][..]),
            news_left: M32,
            list_nodes: 0,
            list_arena: false,
            creating: 0,
            own_palette: 0,
            jgl_flags: 0,
            kind: 0,
            blocks: Vec::new(),
        }
    }

    /// A case over no file.
    fn empty(script: Script) -> Case {
        Case::new(Input::of(b""), script)
    }
}

/// What a state's setup finds ready: the places and the guests' slots.
struct World {
    slots: Vec<(i64, Snip)>,
    palette_list: i64,
    list_palette: i64,
    jgl: i64,
    creating: i64,
    default_font: i64,
    markup: i64,
    folders: [i64; 3],
    default_palette: i64,
    screen_bits: i64,
}

fn put32(b: &mut [u8], at: usize, v: i64) {
    b[at..at + 4].copy_from_slice(&((v & M32) as u32).to_le_bytes());
}

/// Writes `case`'s world into the state.
fn setup(rng: &mut Random, st: &mut State, case: &Case, w: &World) {
    w32(st, flc::FLC_WORLD_MARK, &[flc::FLC_WORLD_MAGIC, 0]);
    case.data.write(st, IN);
    let size = case.data.len() as i64;
    st.write_shared(IN2, case.data2.clone());
    // The observer hashes the whole surface after construction, including fields the constructor leaves as
    // the allocator held them.
    let b = rng.randbytes(SURFACE_SIZE as usize);
    st.write(SURF_B, &b);
    // The flc test's places, then this test's.
    st.write(FS_AT, &one_file(&case.name, IN, size, case.opens, case.map_fails, case.view_fails));
    w32(st, f_::FS_PTR, &[FS_AT]);
    w32(st, flc::W_POOL, &[POOL]);
    w32(st, W_JGL_PALETTE, &[JGL_PAL]);
    w32(st, W_LOCAL_JGL, &[if case.local_jgl { JGL_PAL } else { 0 }]);
    w32(st, W_DELEGATE, &[if case.delegate { DELEGATE_AT } else { 0 }, case.create, case.pitch_extra]);
    // The engine's surfaces as their constructor leaves them, but for their jgl surface and what the case
    // says; the constructor's surface at SURF_B keeps the state's heap bytes until construction.
    for (at, jgl) in [(SURF_AT, JGL_SURF), (SURF_NONE, 0)] {
        let mut fields = vec![0u8; SURFACE_SIZE as usize];
        put32(&mut fields, 0, VT_SURF);
        put32(&mut fields, 4, jgl);
        put32(&mut fields, 8, case.jgl_flags);
        put32(&mut fields, 0x20, case.kind);
        put32(&mut fields, 0x2c, -1);
        put32(&mut fields, 0x40, rng.getrandbits(32));
        put32(&mut fields, 0x44, -1);
        put32(&mut fields, 0xac, case.own_palette);
        for k in 0..0x28 {
            put32(&mut fields, 0x114 + 4 * k, -2);
        }
        for (k, v) in &case.blocks {
            put32(&mut fields, 0x1b4 + 4 * *k as usize, *v);
        }
        st.write(at, &fields);
    }
    let (width, height, bits) = case.surface;
    let clip = case.clip.unwrap_or([0, 0, width, height]);
    // The jgl surface's pixels, which its unlock's note hashes whole, where the decoder writes only some (or
    // none, where it fails): cleared, as a new DIB section's are, as many as the surface holds now or as the
    // file's image makes it, at two bytes a pixel.
    let head = case.data.bytes();
    let word = |at: usize| if at + 1 < head.len().min(12) { u16::from_le_bytes([head[at], head[at + 1]]) as i64 } else if at < head.len().min(12) { head[at] as i64 } else { 0 };
    let (x0, y0, x1, y1) = (word(4), word(6), word(8), word(10));
    let image = (((x1 - x0 + 1) & 0xFFFF) + case.pitch_extra) * ((y1 - y0 + 1) & 0xFFFF);
    st.write_zeros(PIX, PIX_SIZE.min(2 * ((width + case.pitch_extra) * height).max(image)));
    w32(st, JGL_SURF, &[VT_JGL, PIX, width, height, width + case.pitch_extra, bits, case.rgb565, clip[0], clip[1], clip[2], clip[3], if case.locks { PIX } else { 0 }, SURF_AT]);
    w32(st, PALETTE_AT, &[VT_PALETTE, JGL_PAL]);
    w32(st, PALETTE_EMPTY, &[VT_PALETTE, 0]);
    w32(st, JGL_PAL, &[VT_JGLPAL, LUTS, LUTS + 0x200]);
    // Its lookup tables as its SetRGB leaves them: each entry its colour in RGB555, then in RGB565, of the
    // colours it was given last, which the world's SetRGB, a hash, leaves as they were.
    let luts = st.reserve(LUTS, 0x400);
    for k in 0..256 {
        let (r, g_, b) = (rng.randrange_to(256), rng.randrange_to(256), rng.randrange_to(256));
        let low = (r >> 3) << 10 | (g_ >> 3) << 5 | b >> 3;
        let high = (r >> 3) << 11 | (g_ >> 2) << 5 | b >> 3;
        luts[2 * k..2 * k + 2].copy_from_slice(&(low as u16).to_le_bytes());
        luts[0x200 + 2 * k..0x200 + 2 * k + 2].copy_from_slice(&(high as u16).to_le_bytes());
    }
    w32(st, JGL_OBJECT, &[VT_JGL_OBJECT]);
    w32(st, DELEGATE_AT, &[VT_DELEGATE]);
    for (a, s) in &w.slots {
        w32(st, *a, &[s.entry()]);
    }
    for k in 0..POOL_COUNT {
        w32(st, POOL + k * PALETTE_SIZE, &[VT_PALETTE, 0]);
    }
    // The palette list, as the flc test's: its virtual base after its vbtable, whose second entry is the
    // base's offset from the list's vbptr.
    let lst = w.palette_list;
    let base = LIST_BASE + 0x10;
    w32(st, LIST_BASE, &[0, base - (lst + 4)]);
    let first = rng.getrandbits(32);
    let arena = if case.list_arena && rng.random() < 0.5 { ARENA_AT } else { 0 };
    w32(st, base, &[first, arena]);
    let first = rng.getrandbits(32);
    w32(st, ARENA_AT, &[first, 0, ARENA_BUFFER, ARENA_BUFFER, ARENA_SIZE, ARENA_SIZE]);
    let count = case.list_nodes;
    let node = |k: i64| NODES + 0x40 * k.rem_euclid(count);
    for k in 0..count {
        let r = rng.getrandbits(32);
        w32(st, node(k), &[r, k, node(k) + 0x20, node(k + 1), node(k - 1)]);
    }
    let head_node = if count != 0 { node(0) } else { rng.getrandbits(32) };
    let tail = if count != 0 { node(count - 1) } else { 0 };
    let last = rng.getrandbits(32);
    w32(st, lst, &[VT_LIST, LIST_BASE, head_node, tail, count, count - 1, if case.list_arena { ARENA_AT } else { 0 }, last]);
    w32(st, w.list_palette, &[rng.choice(&[PALETTE_AT, POOL])]);
    w32(st, w.jgl, &[JGL_OBJECT]);
    w32(st, w.creating, &[case.creating]);
    let a = rng.getrandbits(32);
    let some = rng.getrandbits(32);
    w32(st, FONT_AT, &[a, rng.choice(&[0, 1, some])]);
    w32(st, w.default_font, &[FONT_AT]);
    w32(st, w.markup, &[rng.getrandbits(32)]);
    for f in w.folders {
        st.write(f, &[0]);
    }
    w32(st, w.default_palette, &[case.default_palette]);
    w32(st, w.screen_bits, &[case.screen_bits]);
    st.write_shared(STRINGS, case.strings.clone());
    st.write_shared(SCRIPT, case.script.clone());
    // The generic stubs' thread, heap, call log and queue of results.
    generic_stubs(st, (HEAP, HEAP_END), case.news_left, (LOG_AREA, LOG_AREA_SIZE), QUEUE);
}

fn corpus_wanted(p: &str) -> bool {
    p.ends_with(".pcx")
}

fn corpus_keep(d: &[u8]) -> bool {
    0x80 <= d.len() && d.len() as i64 <= PIX - IN
}

/// A PCX of the installs, read through the reader: with the surface's own palette, a new one of the palette
/// list or the palette given (or none), into 8 bits, or into 16 bits through a delegate for one in four, of
/// either format and pitch, by a name with or without its extension, as its hash picks.
fn corpus_case(f: &corpus::Entry, dir: &std::path::Path) -> Case {
    let pick = f.sha1;
    let sixteen = pick[0] & 3 == 0;
    let (flags, palette) = [(OWN, 0), (FROM_LIST, 0), (0, PALETTE_AT), (0, 0)][(pick[1] & 3) as usize];
    let (first, count) = [(0, 256), (0, 256), (10, 236), (0, 128)][(pick[2] & 3) as usize];
    let name = if pick[5] & 1 != 0 { NAME } else { &NAME[..NAME.len() - 4] };
    let s = Script::default().read_full(Some(name), flags, palette, first, count, SURF_AT);
    let link: Arc<str> = Arc::from(dir.join(format!("{}.pcx", f.hex())).to_str().unwrap());
    Case {
        delegate: sixteen,
        screen_bits: 16,
        rgb565: (pick[3] & 1) as i64,
        pitch_extra: (pick[4] % 5) as i64,
        list_nodes: (pick[6] % 3) as i64,
        list_arena: pick[7] & 1 != 0,
        ..Case::new(Input::File(link, f.data.clone()), s)
    }
}

/// The edge cases.
fn edge_cases(rng: &mut Random) -> Vec<Case> {
    let mut cases = Vec::new();
    // Sizes, runs and the palette, into 8 bits and 16, through the front end and each decoder.
    for (w, h) in [(1, 1), (2, 3), (13, 7), (64, 32), (333, 5)] {
        for across in [false, true] {
            let data = made_head(rng, w, h, across, HEAD);
            let n = data.len() as i64;
            let data = Input::of(&data);
            for (op, delegate) in [(OP_DECODE, false), (OP_DECODE, true), (OP_DECODE8, false), (OP_DECODE16, false)] {
                for extra in [0, 3] {
                    let formats: &[i64] = if op == OP_DECODE16 || delegate { &[0, 1] } else { &[0] };
                    for rgb565 in formats {
                        cases.push(Case { delegate, pitch_extra: extra, rgb565: *rgb565, ..Case::new(data.clone(), Script::default().decode_plain(n, op)) });
                    }
                }
            }
        }
    }
    let raw = made(rng, 20, 6);
    let n = raw.len() as i64;
    let data = Input::of(&raw);
    // The screen's bits pick the decoder only with a delegate.
    for bits in [0, 8, 16, 32] {
        cases.push(Case { delegate: true, screen_bits: bits, ..Case::new(data.clone(), Script::default().decode_plain(n, OP_DECODE)) });
    }
    // The palette's entries: offsets that wrap around or are negative, none, and no palette; the offset is
    // added to every pixel. Entries past 255 only without a palette: the palette's load reads them past the
    // table, which in its frame reaches the return address, the copy's in the test, not the game's. Entries
    // -40 to -11 only without a palette too, whose load would read the return address of its call. So would
    // a negative count: the load hands jgl's palette its buffer of colours unfilled, which holds what the
    // calls before it left on the stack, surface_create's return addresses among it; and entries below -255,
    // which the decoder writes at their index modulo 256 and the load reads at the index itself, in the stack
    // below, which holds what earlier code left there.
    for (first, count) in [(0, 256), (0, 0), (5, 3), (250, 10), (0x80, 128), (-3, 5), (-300, 4), (7, -2), (255, 1), (-40, 30)] {
        for op in [OP_DECODE, OP_DECODE16] {
            for palette in [PALETTE_AT, PALETTE_EMPTY, 0] {
                if palette != 0 && (first + count > 256 || first == -40 || first < -255 || count < 0) {
                    continue;
                }
                cases.push(Case::new(data.clone(), Script::default().decode(n, palette, first, count, op)));
            }
        }
    }
    // The prefix, and a string that is not it.
    let not_it = [&PREFIX[..PREFIX.len() - 2], b"X\0"].concat();
    for prefix in [PREFIX, &not_it, &PREFIX[..PREFIX.len() - 1]] {
        let d = [prefix, &raw].concat();
        let dn = d.len() as i64;
        let d = Input::of(&d);
        for op in [OP_DECODE, OP_DECODE8, OP_DECODE16] {
            cases.push(Case::new(d.clone(), Script::default().decode_plain(dn, op)));
        }
    }
    // Headers that the decoders refuse, or take otherwise.
    let heads = [
        Head { manufacturer: 11, ..HEAD },
        Head { encoding: 0, ..HEAD },
        Head { encoding: 2, ..HEAD },
        Head { bits: 4, planes: 16, ..HEAD },
        Head { bits: 40, planes: 1, ..HEAD },
        Head { bits: 1, planes: 4, ..HEAD },
        Head { planes: 3, ..HEAD },
        Head { version: 3, ..HEAD },
        Head { version: 0, ..HEAD },
        Head { version: 4, ..HEAD },
        Head { xmin: 3, ymin: 9, ..HEAD },
        Head { bpl: Some(40), ..HEAD },
        Head { bpl: Some(0), ..HEAD },
        Head { bpl: Some(1), ..HEAD },
    ];
    for head in heads {
        let d = made_head(rng, 20, 6, false, head);
        let dn = d.len() as i64;
        let d = Input::of(&d);
        for op in [OP_DECODE, OP_DECODE8, OP_DECODE16] {
            for palette in [PALETTE_AT, 0] {
                cases.push(Case::new(d.clone(), Script::default().decode(dn, palette, 0, 256, op)));
            }
        }
    }
    // No data, the surface not made, no pixels, each also with the game's local palette, which has no jgl
    // palette and so no lookup table: these end before the 16-bit decoder would read it, as does a header of
    // lines of no bytes, but for the surface not made (below).
    let no_lines = made_head(rng, 20, 6, false, Head { bits: 40, planes: 1, ..HEAD });
    let no_n = no_lines.len() as i64;
    let no_lines = Input::of(&no_lines);
    for op in [OP_DECODE, OP_DECODE8, OP_DECODE16] {
        for local_jgl in [true, false] {
            let delegate = op == OP_DECODE;
            cases.push(Case { local_jgl, delegate, ..Case::new(data.clone(), Script::default().decode_at(n, PALETTE_AT, 0, 256, op, 0)) });
            // Not the 16-bit decoder's with the local palette when the surface is not made: it decodes on
            // all the same, through the lookup table that the local palette has none of.
            if local_jgl || op != OP_DECODE16 {
                cases.push(Case { local_jgl, delegate, create: 6, ..Case::new(data.clone(), Script::default().decode_plain(n, op)) });
            }
            cases.push(Case { local_jgl, delegate, locks: false, ..Case::new(data.clone(), Script::default().decode_plain(n, op)) });
            cases.push(Case { local_jgl, delegate, ..Case::new(no_lines.clone(), Script::default().decode_plain(no_n, op)) });
        }
    }
    // A file shorter than its palette makes the decoder read before its mapping: no supplied game image has
    // that shape. Omit those states. Runs past the image's end, and of every count. The supplied length is
    // the mapped file's size; a larger one invents palette bytes past it.
    let rows: Vec<Vec<u8>> = (0..4u8).map(|k| vec![k; 64]).collect();
    let every: Vec<u8> = (0..64u8).flat_map(|k| [0xC0 | k, k]).collect();
    for op in [OP_DECODE, OP_DECODE16] {
        let body = [&every[..], &encode(&rows, None, false)].concat();
        let palette = rng.randbytes(0x300);
        let d = pcx(64, 34, &body, &palette, HEAD);
        cases.push(Case::new(Input::of(&d), Script::default().decode_plain(d.len() as i64, op)));
        let palette = rng.randbytes(0x300);
        let d = pcx(5, 2, &[0xC0 | 63, 7], &palette, HEAD);
        cases.push(Case::new(Input::of(&d), Script::default().decode_plain(d.len() as i64, op)));
    }
    cases
}

/// The lines, a state each, so that every line's frame is compared.
fn line_cases() -> Vec<Case> {
    let mut cases = Vec::new();
    // The lines, on surfaces of 8 and 16 bits, with clip RECTs inside and beyond the surface. A line whose
    // clipped ends are one pixel draws on until it faults, as the original does: those are left out.
    let lines_of = |op: i64, w: i64, h: i64, clip: [i64; 4], colours: &[i64]| -> Vec<Script> {
        let horizontal = matches!(op, OP_HLINE16 | OP_HLINE8);
        let (lo, hi) = if horizontal { (clip[0], clip[2]) } else { (clip[1], clip[3]) };
        let mut out = Vec::new();
        for (a, b) in [(2, 9), (9, 2), (0, w - 1), (-5, w + 5), (3, 4), (5, 5), (w - 2, w + 20), (-10, -1), (w, w + 9), (1, 3), (0, 2), (4, 1)] {
            let (low, high) = (a.min(b), a.max(b));
            if a != b && low < hi && high >= lo && low.max(lo) == high.min(hi - 1) {
                continue;
            }
            for across in [0, 3, h - 1, h, -1] {
                for colour in colours {
                    out.push(Script::default().line(op, a, b, across, *colour, SURF_AT));
                }
            }
        }
        out
    };
    const COLOURS16: [i64; 3] = [0x12, 0x80001234, 0x7FFF0081];
    for (w, h, clip) in [(16, 12, [0, 0, 16, 12]), (16, 12, [2, 1, 13, 10]), (16, 12, [-4, -4, 30, 30])] {
        for (op, horizontal) in [(OP_HLINE16, true), (OP_VLINE16, false), (OP_HLINE8, true), (OP_VLINE8, false)] {
            let (ww, hh) = if horizontal { (w, h) } else { (h, w) };
            let sixteen = matches!(op, OP_HLINE16 | OP_VLINE16);
            let formats: &[i64] = if sixteen { &[0, 1, 2] } else { &[0] };
            let defaults: &[i64] = if sixteen { &[PALETTE_AT, 0] } else { &[PALETTE_AT] };
            for rgb565 in formats {
                for default in defaults {
                    let colours: &[i64] = if sixteen { &COLOURS16 } else { &[0x12, 0x1FE] };
                    for script in lines_of(op, ww, hh, clip, colours) {
                        cases.push(Case { surface: (w, h, if sixteen { 16 } else { 8 }), clip: Some(clip), rgb565: *rgb565, default_palette: *default, pitch_extra: 3, ..Case::empty(script) });
                    }
                }
            }
        }
    }
    for op in [OP_HLINE16, OP_VLINE16, OP_HLINE8, OP_VLINE8] {
        cases.push(Case::empty(Script::default().line(op, 1, 5, 2, 0x12, SURF_NONE)));
    }
    cases
}

/// The surface's methods: the constructor over random bytes, release, the destructor and delete with and
/// without the jgl surface, the own palette and blocks of the heap, while surface_create is making a jgl
/// surface or not; init's flags, kinds and failures; create through init or the delegate.
fn surface_cases(rng: &mut Random) -> Vec<Case> {
    let mut cases = Vec::new();
    cases.push(Case::empty(Script::default().construct()));
    cases.push(Case::empty(Script::default().construct().destruct(SURF_B)));
    cases.push(Case::empty(Script::default().construct().init(20, 10, 8, 0, 3, SURF_B).delete(1, SURF_B)));
    let blocks = [(0, 0x1234), (7, 0x5678), (0x27, 0x9abc)];
    for creating in [0, 1] {
        for own in [0, PALETTE_AT] {
            for b in [&[][..], &blocks] {
                let with = |script: Script| Case { creating, own_palette: own, blocks: b.to_vec(), jgl_flags: 5, ..Case::empty(script) };
                cases.push(with(Script::default().release(SURF_AT)));
                cases.push(with(Script::default().release(SURF_NONE)));
                cases.push(with(Script::default().destruct(SURF_AT)));
                for flags in [0, 1, 0xff] {
                    cases.push(with(Script::default().delete(flags, SURF_AT)));
                }
            }
        }
    }
    for jgl_flags in [0, 6] {
        for flags in [0, 1, 0x80000002] {
            for create in [0, 4, 0x17] {
                for bits in [8, 16] {
                    let script = Script::default().init(33, 17, bits, flags, rng.getrandbits(32), SURF_AT);
                    cases.push(Case { jgl_flags, create, own_palette: PALETTE_AT, blocks: vec![(3, 0x4444)], ..Case::empty(script) });
                }
            }
        }
    }
    cases.push(Case::empty(Script::default().init(9, 4, 8, 0, 2, SURF_NONE)));
    cases.push(Case::empty(Script::default().init(MAX_SIDE + 1, 4, 8, 0, 2, SURF_AT)));
    for delegate in [false, true] {
        for create in [0, 6] {
            for bits in [8, 16] {
                let kind = rng.getrandbits(32);
                cases.push(Case { delegate, create, kind, own_palette: PALETTE_AT, ..Case::empty(Script::default().create(40, 30, bits)) });
            }
        }
    }
    cases.push(Case::empty(Script::default().init(10, 10, 8, 0, 1, SURF_AT).init(300, 200, 16, 0, 2, SURF_AT).release(SURF_AT).create(5, 5, 8)));
    // The surface's slots, as its vtable reaches them, with and without the delegate.
    cases.push(Case::empty(Script::default().slot_init(10, 10, 8, 1).slot_create(5, 5, 16).slot_release()));
    for delegate in [false, true] {
        cases.push(Case { delegate, own_palette: PALETTE_AT, ..Case::empty(Script::default().slot_create(40, 30, 8).slot_release()) });
    }
    cases
}

/// The reader: each palette mode and flags beyond them, with a palette given or not, the own palette there or
/// not, its allocation failing, the palette list empty or not; names with and without a dot, a dot first or in
/// a folder, none, the file missing, its mapping or view failing, the decoder failing; files one after another
/// into the same surface, into 16 bits through the delegate, and into a surface without a jgl surface.
fn read_cases(rng: &mut Random) -> Vec<Case> {
    let mut cases = Vec::new();
    let raw = made(rng, 20, 6);
    let other = made(rng, 37, 3);
    let bad = made_head(rng, 20, 6, false, Head { manufacturer: 11, ..HEAD });
    let n = raw.len() as i64;
    let (data, bad) = (Input::of(&raw), Input::of(&bad));
    let own_palette = POOL + 3 * PALETTE_SIZE;
    // Entries within the 256 (the load of those past them reads its return address: edge_cases).
    for flags in [0, OWN, FROM_LIST, OWN | FROM_LIST, 4, 0x10 | FROM_LIST] {
        for palette in [0, PALETTE_AT, PALETTE_EMPTY] {
            for own in [0, own_palette] {
                let (first, count) = rng.choice(&[(0, 256), (3, 253), (3, 9), (0, 9)]);
                let script = Script::default().read_full(Some(NAME), flags, palette, first, count, SURF_AT);
                let list_nodes = rng.randrange_to(3);
                cases.push(Case { own_palette: own, list_nodes, ..Case::new(data.clone(), script) });
            }
        }
    }
    cases.push(Case { news_left: 0, ..Case::new(data.clone(), Script::default().read(NAME, OWN)) });
    for nodes in [0, 1, 3] {
        for arena in [false, true] {
            cases.push(Case { list_nodes: nodes, list_arena: arena, own_palette: PALETTE_AT, ..Case::new(data.clone(), Script::default().read(NAME, FROM_LIST)) });
        }
    }
    let x70 = [b'x'; 0x70];
    let (x_pcx, x_dot) = ([&x70[..], b".pcx"].concat(), [&x70[..], b"."].concat());
    let names: [(&[u8], &[u8]); 11] = [
        (b"Art\\Test", NAME),
        (b"Art\\Test.pcx", NAME),
        (b"Art\\Test.PCX", NAME),
        (b".pcx", b".pcx.pcx"),
        (b"", b".pcx"),
        (b"Art.d\\Test", b"Art.d\\Test.pcx"),
        (b"Art.d\\Test", b"Art.d\\Test"),
        (b"Test.", b"Test."),
        (b"a", b"a.pcx"),
        (&x70, &x_pcx),
        (&x_dot, &x_dot),
    ];
    for (path, name) in names {
        for flags in [0, OWN] {
            // The file system's names are short: a longer one is found by none.
            let script = Script::default().read_full(Some(path), flags, PALETTE_AT * (1 - flags), 0, 256, SURF_AT);
            cases.push(Case { name: name.to_vec(), ..Case::new(data.clone(), script) });
        }
    }
    for flags in [0, OWN, FROM_LIST] {
        let plain = || Script::default().read(NAME, flags);
        cases.push(Case::new(data.clone(), Script::default().read_full(None, flags, PALETTE_AT, 0, 256, SURF_AT)));
        cases.push(Case { opens: false, ..Case::new(data.clone(), plain()) });
        cases.push(Case { map_fails: true, ..Case::new(data.clone(), plain()) });
        cases.push(Case { view_fails: true, ..Case::new(data.clone(), plain()) });
        cases.push(Case::new(bad.clone(), plain()));
        cases.push(Case { create: 0x17, ..Case::new(data.clone(), plain()) });
        cases.push(Case { locks: false, ..Case::new(data.clone(), plain()) });
    }
    let s = Script::default().read(NAME, OWN).set(W_DATA, IN2).set(W_SIZE, other.len() as i64).read(NAME, FROM_LIST);
    let s = s.read_full(Some(NAME), OWN, 0, 5, 7, SURF_AT).set(W_DATA, IN).set(W_SIZE, n).read_full(Some(NAME), 0, PALETTE_AT, 0, 256, SURF_AT).destruct(SURF_AT);
    cases.push(Case { data2: Arc::from(&other[..]), list_nodes: 1, ..Case::new(data.clone(), s) });
    for rgb565 in [0, 1] {
        for flags in [0, OWN, FROM_LIST] {
            cases.push(Case { delegate: true, rgb565, ..Case::new(data.clone(), Script::default().read(NAME, flags)) });
        }
    }
    cases.push(Case::new(data.clone(), Script::default().read_full(Some(NAME), OWN, 0, 0, 256, SURF_NONE)));
    // The size reader: by name, with and without a dot, none, without outputs, the file missing or not a PCX,
    // and one after a read.
    let sizes: [(&[u8], &[u8]); 6] = [(b"Art\\Test", NAME), (b"Art\\Test.pcx", NAME), (b".pcx", b".pcx.pcx"), (b"a", b"a.pcx"), (b"Test.", b"Test."), (b"Art.d\\Test", b"Art.d\\Test.pcx")];
    for (path, name) in sizes {
        cases.push(Case { name: name.to_vec(), ..Case::new(data.clone(), Script::default().image_size(Some(path), true)) });
    }
    cases.push(Case::new(data.clone(), Script::default().image_size(None, true)));
    cases.push(Case::new(data.clone(), Script::default().image_size(Some(NAME), false)));
    cases.push(Case { opens: false, ..Case::new(data.clone(), Script::default().image_size(Some(NAME), true)) });
    cases.push(Case::new(bad.clone(), Script::default().image_size(Some(NAME), true)));
    cases.push(Case::new(Input::of(&[PREFIX, &raw].concat()), Script::default().image_size(Some(NAME), true)));
    cases.push(Case::new(data.clone(), Script::default().read(NAME, OWN).image_size(Some(NAME), true)));
    cases
}

/// The PCX decoders' and the engine surface's tests, of the hand-written functions and of the recompiled ones,
/// if overrides.toml lists them for this test: the copies use the named globals at their relocated places.
fn pcx_tests(core: &mut Gen) -> Vec<Test> {
    let by_name = by_name(core, "pcx", &NAMES);
    if by_name.is_empty() {
        return Vec::new();
    }
    let own: Vec<(i64, String, Guest)> = stubs().into_iter().map(|(n, s)| (*core.names.entries.get(&n.to_owned()).unwrap() as i64, n.to_owned(), s)).collect();
    let vas: Vec<i64> = NAMES.iter().map(|n| by_name[*n].entry as i64).collect();
    let p = core.prepare(&vas, "pcx", &[], &own);
    let deps = core.closure_copies(&p.closure, &vas);
    assert!(!p.copied.iter().any(|f| core.infos[f].has_x87), "pcx: the decoders use the x87, which their test does not set up");
    // The reader's extension, with its bytes.
    let str_pcx = *core.names.globals.get(&"str_pcx".to_owned()).unwrap();
    let extension = (game_place(str_pcx), core.prog.img.read(str_pcx, 5).to_vec());
    let init = globals_init(init_with_taken(core, &p, &[extension]));
    let at: &Places = &core.globals_at.clone();
    let slots = import_slots(core.slots_of(&p));
    let mut objects: Vec<Snip> = Vec::new();
    let mut world_slots: Vec<(i64, Snip)> = Vec::new();
    for (n, s, slot, vtable) in guests() {
        let snip = core.guest(&format!("PCX_{n}"), &s);
        world_slots.push((vtable + slot, snip.clone()));
        objects.push(snip);
    }
    let helpers = [core.guest("PCX_note", &g(6, l(&["ret"]))), core.guest("PCX_hash", &g(2, hash_guest_body()).unrecorded())];

    let mut own_copies: Vec<Snip> = Vec::new();
    for (n, va) in NAMES.iter().zip(&vas) {
        let s = copy_snippet(EXE, *va, &core.infos[va], &format!("X_{n}"), "O").share();
        core.hand_written.insert(s.name.clone(), format!("civ3_tested_{n}"));
        own_copies.push(s);
    }
    // The bits of ecx and edx that each function keeps.
    let kept: HashMap<&str, (i64, i64, i64)> = NAMES.iter().map(|n| (*n, kept_bits(&by_name[*n]))).collect();
    let hand: HashMap<&str, String> = NAMES.iter().zip(&own_copies).map(|(n, s)| (*n, s.name.clone())).collect();
    let rec: HashMap<&str, String> = NAMES.iter().zip(&vas).map(|(n, va)| (*n, core.root_copy(*va).name.clone())).collect();
    let sides = [("hand-written", driver("PCX_drive_hand_written", &hand, &kept), own_copies), ("recompiled", driver("PCX_drive_recompiled", &rec, &kept), Vec::new())];

    let mut rng = Random::from_str("pcx:gog");
    let mut cases: Vec<(String, Vec<Case>)> = vec![("edge cases".to_owned(), edge_cases(&mut rng)), ("lines".to_owned(), line_cases()), ("surface".to_owned(), surface_cases(&mut rng)), ("reader".to_owned(), read_cases(&mut rng))];
    let dir = core.data_dir.join("pcx");
    // The files in tests of about the same bytes each, so that the driver processes share them out evenly.
    let mut batch = Vec::new();
    let mut total = 0;
    for f in corpus::scan(&core.corpus, corpus_wanted, corpus_keep) {
        total += f.data.len();
        batch.push(corpus_case(&f, &dir));
        if total >= 0x400000 {
            cases.push((format!("files {}", cases.len()), std::mem::take(&mut batch)));
            total = 0;
        }
    }
    if !batch.is_empty() {
        cases.push((format!("files {}", cases.len()), batch));
    }
    let world = Arc::new(World {
        slots: world_slots,
        palette_list: at["palette_list"],
        list_palette: at["pcx_list_palette"],
        jgl: at["jgl"],
        creating: at["surface_creating"],
        default_font: at["default_font"],
        markup: at["surface_markup"],
        folders: [at["search_path_folder"], at["search_path_base"], at["search_path_last"]],
        default_palette: at["default_palette"],
        screen_bits: at["screen_bits"],
    });
    let mut tests = Vec::new();
    for (desc, cs) in cases {
        let cs = Arc::new(cs);
        for (who, drv, extra) in &sides {
            let ret = format!("R_PCX_{}", tests.len());
            let mut d = vec![drv.clone()];
            d.extend(extra.iter().cloned());
            d.extend(deps.iter().cloned());
            d.extend(p.stub_of.iter().map(|(_, s)| s.clone()));
            d.extend(objects.iter().cloned());
            d.extend(helpers.iter().cloned());
            let snip = caller(&drv.name, &ret, d);
            let (cs2, w) = (cs.clone(), world.clone());
            let make: IndexedCon = Arc::new(move |rng, st, index| {
                setup(rng, st, &cs2[index], &w);
                Ok(())
            });
            let maker = Arc::new(StateGen { cons: vec![init.clone(), slots.clone()], x87: None, df: false, indexed: vec![make] });
            tests.push(dedicated_test(snip, "pcx", format!("{who} {desc}"), maker, cs.len(), ret, &p, format!("overrides:pcx:{desc}"), &core.keeps, LIMITS));
        }
    }
    tests.sort_by_key(|t| -(t.nstates as i64));
    tests
}

pub fn module() -> Module {
    Module {
        name: "pcx",
        dedicated: vec![Dedicated { group: "pcx", names: &NAMES, make: pcx_tests }],
        stubs: Some(contribution),
        ..Module::default()
    }
}
