//! Where the tester keeps the game's data, and what a copy of a game function
//! needs relocated: each address of an image (the exe's, jgl.dll's) at
//! harness::image_place's, a fixed distance from the game's, so that every address
//! keeps its distance from every other: code reaches a field from its object's
//! address (`scenario + 0x878`, the BLDG count), a table's end from its start, and
//! the import table's slots from one another, as well as by the fields' own
//! addresses.

use civ3_gen::harness::{image_place as game_place, ABS_SIZE, IMAGE_BASE, JGL_BASE, JGL_SIZE, M32};
use civ3_gen::program::{Image, Section};
use civ3_gen_config::overrides::Names;
use iced_x86::{Code, Decoder, DecoderOptions, Encoder, FlowControl, Instruction, InstructionInfoFactory, Mnemonic, OpAccess, OpKind, Register as R};

pub fn section_of(img: &Image, va: i64) -> Option<&Section> {
    img.sections.iter().find(|s| s.va as i64 <= va && va < s.va as i64 + s.vsize as i64)
}

fn is_data(img: &Image, a: i64) -> bool {
    section_of(img, a).is_some_and(|s| !s.executable)
}

/// Refuses an image that its place in the tester does not hold: the exe's (ABS) or
/// jgl.dll's (JGL), by its base.
pub fn check_fits(img: &Image) {
    let (base, size) = if img.base == JGL_BASE { (JGL_BASE, JGL_SIZE) } else { (IMAGE_BASE, ABS_SIZE) };
    assert!(
        img.base == base && img.size <= size,
        "the image at {:08x} of {:#x} bytes does not fit the tester's place of {size:#x} bytes for one at {base:08x}",
        img.base,
        img.size
    );
}

// Globals of the image's uninitialised data that the game's code never writes,
// which keep the loader's zeros (ImageData): each from its start up to the next
// global, with its evidence.
//
// The empty string: each of its references loads its address as a string to read:
// the source of strcpy and of the string setters, strlen's repne scasb, and the C
// runtime's CompareStringA and LCMapStringA arguments; none writes it. No
// instruction references the seven bytes after it, before advisor_words, which
// strcpy's dword reads load with it.
//
// The screen's bits per pixel: its only references are screen_pixel_format's, which
// gives its address (0x0062f2d0) to its one caller, sprite_create_screen (0x005f8c15),
// which reads it through it for jgl's sprite (0x005f8c1d), and screen_depth's read
// (0x0062f2e0). unread_dword follows it.
const UNWRITTEN: [(&str, &str); 2] = [("ansi_empty", "advisor_words"), ("screen_bits", "unread_dword")];

/// The image's initialised data, as the game's memory holds it from its start and
/// as the copies see it (README.md, "Reachable states"): the raw data of every
/// section but code and resources, at its relocated place, with each of its dwords
/// that points into the image's data relocated as the copies' references are
/// (data_refs). Pointers to code stay the game's, as the copies' immediates do.
/// Every overrides state starts with these bytes (harness::OPT_IMAGE), but where it
/// writes others; the uninitialised data after a section's raw data (.bss) is the
/// generators' and the fill's, which the game sets at run time. The exe has no
/// relocations: a dword points into the data where its value is an address of the
/// data (MSVC aligns its pointers), except for text and the C runtime's numeric
/// character classification and DCL code tables. jgl.dll's relocations list its pointers.
pub struct ImageData {
    pub spans: Vec<(i64, Vec<u8>)>,
}

fn printable(b: u8) -> bool {
    (0x20..0x7F).contains(&b)
}

fn textual(d: &[u8]) -> bool {
    d.len() == 4 && d.iter().all(|b| printable(*b) || *b == 0) && d.iter().filter(|b| printable(**b)).count() >= 2
}

// A string's last three letters and its NUL ("ion\0" is 0x006e6f69) look like an
// address of the data: such a dword is text inside a string, or among other
// strings, or where it is no address MSVC gives the data it points to (all aligned).
fn is_text(raw: &[u8], o: usize, v: i64) -> bool {
    let near = |lo: i64, hi: i64| -> &[u8] {
        // A negative start counts from the end.
        let n = raw.len() as i64;
        let clamp = |x: i64| if x < 0 { (x + n).max(0) } else { x.min(n) };
        let (a, b) = (clamp(lo), clamp(hi));
        if a < b { &raw[a as usize..b as usize] } else { &[] }
    };
    raw[o..o + 3].iter().all(|b| printable(*b))
        && (o > 0 && printable(raw[o - 1]) || textual(near(o as i64 - 4, o as i64)) || textual(near(o as i64 + 4, o as i64 + 8)) || v % 4 != 0)
}

impl ImageData {
    pub fn new(img: &Image, names: &Names) -> ImageData {
        // _pctype points past the EOF entry of 257 numeric uint16_t flags. Two digit
        // entries form 0x00840084, which also lies inside .bss; treating that pair as
        // a pointer changes isdigit's answer.
        let ctype_pointer = names.globals.get(&"_pctype".to_owned()).copied().unwrap_or(0);
        let ctype = if ctype_pointer != 0 { img.u32(ctype_pointer) } else { 0 };
        let mut numeric_ranges = Vec::new();
        if ctype != 0 {
            numeric_ranges.push((ctype - 2, ctype + 256 * 2));
        }
        // The DCL reads these as byte and word codes (0x648a91, 0x64954a,
        // 0x6489de through 0x648a06, and gen_asc_tabs at 0x649980).
        // The last four distance codes form 0x008040c0 at 0x73a054 and
        // 0x73a4cc, which aliases an address in the exe's data.
        // preference_flags (0x66e480) holds 33 preference bitmasks; entry 18
        // is 0x00800000, which also lies inside .bss.
        for name in ["implode_dist_codes", "explode_dist_codes", "implode_ascii_codes", "explode_ascii_codes", "preference_flags"] {
            let name = name.to_owned();
            if let (Some(&start), Some(&size)) = (names.globals.get(&name), names.sizes.get(&name)) {
                numeric_ranges.push((start, start + size));
            }
        }
        let mut spans = Vec::new();
        for sec in &img.sections {
            // The relocations are the loader's, which nothing else reads.
            if sec.executable || sec.name == ".rsrc" || sec.name == ".reloc" || sec.raw_size == 0 {
                continue;
            }
            let orig = img.read(sec.va as i64, sec.raw_size.min(sec.vsize) as i64);
            let mut raw = orig.to_vec();
            let mut o = 0;
            while o + 3 < raw.len() {
                let v = u32::from_le_bytes(orig[o..o + 4].try_into().unwrap()) as i64;
                let at = sec.va as i64 + o as i64;
                // A DLL's relocations list its pointers, at any alignment; the exe's
                // pointers are found by their values.
                let pointer = if img.relocs.is_empty() {
                    let numeric = numeric_ranges.iter().any(|&(lo, hi)| lo < at + 4 && at < hi);
                    !numeric && !is_text(orig, o, v)
                } else {
                    relocated(img, at)
                };
                if pointer && is_data(img, v) {
                    raw[o..o + 4].copy_from_slice(&(game_place(v) as u32).to_le_bytes());
                }
                o += if img.relocs.is_empty() { 4 } else { 1 };
            }
            spans.push((sec.va as i64, raw));
        }
        // The uninitialised globals that the game never writes hold the loader's
        // zeros for good: the exe's, the image without relocations.
        for (name, upto) in UNWRITTEN.iter().filter(|_| img.relocs.is_empty()) {
            let at = |n: &str| *names.globals.get(&n.to_owned()).unwrap_or_else(|| panic!("UNWRITTEN's {n} is no named global"));
            let (a, end) = (at(name), at(upto));
            assert!(
                !spans.iter().any(|(lo, d)| *lo < end && a < lo + d.len() as i64) && a < end && end <= a + 0x10,
                "UNWRITTEN's {name} up to {upto} is not a few bytes of the uninitialised data"
            );
            spans.push((a, vec![0; (end - a) as usize]));
        }
        ImageData { spans }
    }

    /// The game's bytes at [va, va + n) as the states start with them: relocated
    /// where the data is initialised, the image's (zeros, for the uninitialised
    /// data) elsewhere.
    pub fn read(&self, img: &Image, va: i64, n: i64) -> Vec<u8> {
        let mut out = img.read(va, n).to_vec();
        for (a, data) in &self.spans {
            let (lo, hi) = ((*a).max(va), (a + data.len() as i64).min(va + n));
            if lo < hi {
                out[(lo - va) as usize..(hi - va) as usize].copy_from_slice(&data[(lo - a) as usize..(hi - a) as usize]);
            }
        }
        out
    }
}

/// Whether the image's relocations list the dword at `a`, which is then an
/// address the loader moves with the image.
fn relocated(img: &Image, a: i64) -> bool {
    img.relocs.binary_search(&(a as u32)).is_ok()
}

/// Whether `i` is `and r, imm` with r 0 or -1 from an `sbb r, r` before it (and a
/// `not` of it, which keeps it so), so that it gives imm or 0 (`cond ? &g : 0`): in
/// the instructions that lead up to it, decoded from any of the 32 bytes before it
/// from which the decoding lands on it, with no jump, call or return after the `sbb`
/// and nothing else writing r in between. The compiler moves other code in between.
fn selects(img: &Image, i: &Instruction) -> bool {
    if i.mnemonic() != Mnemonic::And || i.op0_kind() != OpKind::Register {
        return false;
    }
    let r = i.op0_register();
    let mut info = InstructionInfoFactory::new();
    let mut from_sbb = |chain: &[Instruction]| -> bool {
        for x in chain.iter().rev() {
            if x.flow_control() != FlowControl::Next {
                return false;
            }
            if x.op_count() != 0 && x.op0_kind() == OpKind::Register && x.op0_register() == r {
                if x.mnemonic() == Mnemonic::Sbb && x.op1_kind() == OpKind::Register && x.op1_register() == r {
                    return true;
                }
                if x.mnemonic() == Mnemonic::Not {
                    continue;
                }
            }
            let written = info.info(x).used_registers().iter().any(|u| {
                u.register() == r && matches!(u.access(), OpAccess::Write | OpAccess::ReadWrite | OpAccess::CondWrite | OpAccess::ReadCondWrite)
            });
            if written {
                return false;
            }
        }
        false
    };
    let ip = i.ip();
    for back in (1..=32u64).rev() {
        if !img.contains(ip as i64 - back as i64) {
            continue;
        }
        let raw = img.read(ip as i64 - back as i64, back as i64);
        let mut dec = Decoder::with_ip(32, raw, ip - back, DecoderOptions::NONE);
        let mut chain = Vec::new();
        while dec.can_decode() {
            chain.push(dec.decode());
        }
        if chain.last().is_some_and(|x| x.next_ip() == ip) && chain.iter().all(|x| x.code() != Code::INVALID) && from_sbb(&chain) {
            return true;
        }
    }
    false
}

/// The game addresses in `i` that a copy relocates: memory displacements and 32-bit
/// immediates. Absolute memory operands are relocated as in gen_funcs, and so is any
/// other reference into the image's data (sections that are not code): a displacement
/// next to registers (a table) or an immediate (an address taken), but for the
/// immediates that the override's `constants` say are numbers, and those of the
/// logical instructions, which are masks (popup_show's flag 0x800000 is no address,
/// though the image's data holds it), but an `and` that selects its immediate or 0 by
/// the `sbb r, r` before it (`cond ? &g : 0`).
pub fn data_refs(img: &Image, i: &Instruction, constants: &[i64]) -> (Option<i64>, Option<i64>) {
    let (mut disp, mut imm) = (None, None);
    if !img.relocs.is_empty() {
        // A DLL's relocations say which of an instruction's fields are addresses:
        // those into its data are relocated, and absolute memory operands as below.
        let raw = img.read(i.ip32() as i64, i.len() as i64);
        let mut dec = Decoder::with_ip(32, raw, i.ip(), DecoderOptions::NONE);
        let again = dec.decode();
        let co = dec.get_constant_offsets(&again);
        let ip = i.ip32() as i64;
        for k in 0..i.op_count() {
            match i.op_kind(k) {
                OpKind::Memory if i.memory_segment() != R::FS && disp.is_none() => {
                    let d = i.memory_displacement64() as i64 & M32;
                    let absolute = i.memory_base() == R::None && i.memory_index() == R::None;
                    let address = co.has_displacement() && co.displacement_size() == 4 && relocated(img, ip + co.displacement_offset() as i64);
                    if absolute && i.mnemonic() != Mnemonic::Lea || address && is_data(img, d) {
                        disp = Some(d);
                    }
                }
                OpKind::Immediate32 if imm.is_none() => {
                    let v = i.immediate32() as i64;
                    if co.has_immediate() && co.immediate_size() == 4 && relocated(img, ip + co.immediate_offset() as i64) && is_data(img, v) {
                        imm = Some(v);
                    }
                }
                _ => {}
            }
        }
        return (disp, imm);
    }
    for k in 0..i.op_count() {
        match i.op_kind(k) {
            OpKind::Memory if i.memory_segment() != R::FS => {
                let d = i.memory_displacement64() as i64 & M32;
                let absolute = i.memory_base() == R::None && i.memory_index() == R::None;
                if (absolute && i.mnemonic() != Mnemonic::Lea || is_data(img, d)) && disp.is_none() {
                    disp = Some(d);
                }
            }
            OpKind::Immediate32 => {
                let v = i.immediate32() as i64;
                let mask = matches!(i.mnemonic(), Mnemonic::And | Mnemonic::Or | Mnemonic::Xor | Mnemonic::Test);
                if is_data(img, v) && !constants.contains(&v) && (!mask || selects(img, i)) && imm.is_none() {
                    imm = Some(v);
                }
            }
            _ => {}
        }
    }
    (disp, imm)
}

/// function_info's relocation for the copies: the bytes of `i` with its references
/// relocated, and the game's initial values of the globals it reads absolutely, as
/// `image` holds them.
pub fn relocate(img: &Image, i: &Instruction, raw: &[u8], constants: &[i64], image: &ImageData) -> (Vec<u8>, Vec<(i64, Vec<u8>)>) {
    let (disp, imm) = data_refs(img, i, constants);
    if disp.is_none() && imm.is_none() {
        return (raw.to_vec(), Vec::new());
    }
    let mut x = Decoder::with_ip(32, raw, i.ip(), DecoderOptions::NONE).decode();
    let mut init = Vec::new();
    if let Some(d) = disp {
        if x.memory_base() == R::None && x.memory_index() == R::None && img.contains(d) {
            init.push((game_place(d), image.read(img, d, (x.memory_size().size() as i64).max(4))));
        }
        x.set_memory_displacement32(game_place(d) as u32);
    }
    if let Some(v) = imm {
        x.set_immediate32(game_place(v) as u32);
    }
    let mut enc = Encoder::new(32);
    enc.encode(&x, x.ip()).unwrap();
    (enc.take_buffer(), init)
}
