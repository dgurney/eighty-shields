//! What the driver needs of a test, and its canonical text: the spec, whose lines
//! `head_line` reads. The tester hands the driver these typed values and its
//! states directly; the text is for debugging (--keep-specs, `civ3-tester replay`).
//!
//!   L <code base> <code file> <fs base> <region base> <size> ... + <region base> <size> ...
//!                                    memory layout: the regions of the tests without the BIG region,
//!                                    then of those with it
//!   R <addr> <file>                  the image's initialised data at <addr>, which the region pages of
//!                                    the tests with OPT_IMAGE start with
//!   T <id> <entry> <opts> [<first>]  begin a test; its states are numbered from <first> (default 0)
//!   K <addr> <mask>                  compare only these bits of a memory dword
//!   H <store> <offset> <size>        audited unread bytes of a store (dead-copies.toml); size 0 is the whole store
//!   G <reg> <mask>                   compare only these bits of a register
//!   S <seed> <eax> <ecx> <edx> <ebx> <esp> <ebp> <esi> <edi> <eflags>
//!   V                                the states after this run only while none was compared
//!   X <cw> <sw> <tag> <st0> ... <st7>  x87 state (physical registers, double bits)
//!   W <addr> <size>                  memory override, after the state's F and 0 lines: the line is
//!                                    followed by <size> raw bytes
//!   F <addr> <file>                  memory override: the file's bytes
//!   0 <addr> <size>                  memory override: <size> zero bytes, after the F lines and before
//!                                    the W lines
//!   N <hex bytes>                    x87 instruction whose result the reference's is (host CPU)
//!   C <mask>                         x87 status word bits to compare
//!   Y <addr> <slot>                  a whole function's return address, and where the call pushes it
//!   B <lo> <hi> [writers]            memory in [lo, hi) is not compared (a returned function's dead
//!                                    frame), or with `writers` where its last writer in the reference's
//!                                    run keeps it (O), return addresses as the game's
//!   O <base> <size> <game> <entry> <end> all|keep <offset> <len>...
//!                                    code in [base, base + size] is a copy of the game's at <game>,
//!                                    entered at <entry>, which keeps all its frame or
//!                                    [offset, offset + len) from its entry esp, and what it writes from
//!                                    <end> on (B ... writers)
//!   M <blocks> <seconds>             the test's own limits (blocks of the reference, the lifted code's CPU time)
//!   A <kinds> <fsw bits>             differences allowed as known (civ3_gen::known)
//!   f                                opt in to known-fill classification through this allowance's exact
//!                                    initial inputs, path, registers and memory ranges
//!   h <store>                        further require differing fill bytes to come from these stores
//!   P <st> <mode> <ulps>             tolerance on ST(st) after the run
//!   Q <addr> <ulps>                  tolerance on a float in memory
//!   J <header> <size> <word>...      a call that may be in the call log more or fewer times, as these
//!                                    words (at <header> the log's count, hash, next dword and end; it
//!                                    keeps <size> bytes)
//!   r <mask>                         general registers that may differ, by REG_NAMES' bit
//!   x <reg> <bits>                   bits of a general register that may differ
//!   m <base> <offset> <size>         memory that may differ: [offset, offset + size) from 0 (base a),
//!                                    from register k's value in the state (base r<k>), from the dword at
//!                                    <addr> after the reference's run (base p<addr>), from the dword at
//!                                    register k's value plus <d> after it (base i<k>:<d>), or from any
//!                                    object whose first dword is <vtable> on both sides (base o<vtable>)
//!   b <base> <offset> <hex bytes>    exact initial bytes through register k (r<k>), or through the
//!                                    initial pointer at register k plus d (i<k>:<d>); every b line must
//!                                    match before either implementation runs
//!   w <addr> <lo> <hi>               the initial dword at <addr> from <lo> to <hi>, unsigned (a global's
//!                                    value); it must hold, as the b lines must
//!   c <addr>... / <addr>...          the allowance holds only in states whose reference ran every address
//!                                    before the slash and none after it (any c line of the variant;
//!                                    without one, every state); =<addr> is one that a block started at,
//!                                    which a jump to it gives and a fall-through does not
//!   D <id> <from> <to> ...           a variant of the test, reported as test <id>: the same states and
//!                                    reference, against the lifted code with its calls of each <from>
//!                                    going to the function at <to>; the A, P, Q, J, r, m and c lines
//!                                    after it are its own
//!   Z [<addr> ...]                   run the original's lifted code again on each state the first variant
//!                                    compared, with another fill (fill check)
//!   E                                end of test
//!
//! A state's lines end at the next S, V or E line, where it runs. All numbers
//! are hexadecimal, and all but the W lines' bytes text.

pub const REG_NAMES: [&str; 8] = ["eax", "ecx", "edx", "ebx", "esp", "ebp", "esi", "edi"];
pub const MAX_BLOCKS: u64 = 2_000_000;
pub const MAX_SECONDS: i64 = 2;

// What a known difference may differ in.
pub const KIND_REGS: u32 = 1;
pub const KIND_MEM: u32 = 2;
pub const KIND_STATUS: u32 = 4;
pub const KIND_ST: u32 = 8;
pub const KIND_X87CTL: u32 = 16;
pub const KIND_FP_RANGE: u32 = 32;

pub use civ3_gen::state::State;

#[derive(Clone, Copy, Default, PartialEq, Eq, Debug)]
pub struct Tol {
    pub mode: u32,
    pub st: u32, // relative to the reference's final TOP
    pub n: u32,  // ulps
}

#[derive(Clone, Copy, Default, PartialEq, Eq, Debug)]
pub struct MemTol {
    pub addr: u32,
    pub n: u32, // a float at addr, within n ulps
}

/// Calls that may be in the call log more or fewer times, anywhere: the logs
/// compare as the same with every one of them left out, and with as many
/// calls besides them (J lines).
#[derive(Clone, Default, PartialEq, Eq, Debug)]
pub struct Calls {
    pub header: u32,
    pub size: u32,
    pub records: Vec<Vec<u32>>,
}

/// Memory that may differ (m lines): [offset, offset + size) from a base that
/// the state or the reference's run gives.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum RangeBase {
    Absolute,
    Reg,
    Ptr,
    RegPtr,
    Object,
    /// The objects of the id list at `at`, `at_off` below the list-item bases its slots hold.
    Items,
    /// The elements of the MSVC 6 vector at `at` (its first at 4, its last at 8), each `at_off` bytes.
    Elements,
    /// The same of the vector `vector_off` past where register `at` points.
    RegElements,
}

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub struct MemRange {
    pub base: RangeBase,
    pub at: u32,     // the register's index, the pointer's address, or the objects' vtable
    pub at_off: u32, // RegPtr: the pointer's offset from the register's value
    pub offset: u32,
    pub size: u32,
    pub vector_off: u32, // RegElements: the vector's offset from the register's value
}

/// The code that a state's reference run must have run, and must not have,
/// for the allowance to hold in it (c lines): a game's bug whose precondition
/// the original's own run shows.
#[derive(Clone, Default, PartialEq, Eq, Debug)]
pub struct Ran {
    pub all: Vec<u32>,
    pub none: Vec<u32>,
    pub starts: Vec<u32>,
}

#[derive(Clone, Default, PartialEq, Eq, Debug)]
pub struct InitialBytes {
    pub reg: u32,
    pub pointer_offset: u32,
    pub offset: u32,
    pub indirect: bool,
    /// At `offset` itself rather than from a register (a global's place).
    pub absolute: bool,
    pub bytes: Vec<u8>,
    /// Instead of `bytes`: a dword there from the first to the second, unsigned.
    pub within: Option<(u32, u32)>,
}

#[derive(Clone, Default, PartialEq, Eq, Debug)]
pub struct Allow {
    pub kinds: u32,
    pub fsw: u16,
    pub regs: u32, // by REG_NAMES' index
    pub reg_bits: [u32; 8], // bits of each register that may differ
    pub st: Vec<Tol>,
    pub mem: Vec<MemTol>,
    pub ranges: Vec<MemRange>,
    pub when: Vec<Ran>,
    pub initial: Vec<InitialBytes>,
    pub known_fill: bool,
    pub fill_stores: Vec<u32>,
    pub calls: Calls,
    /// Allowances of memory ranges that hold besides this one, each where its own conditions do (g lines).
    pub guards: Vec<Allow>,
}

#[derive(Clone, Default, PartialEq, Eq, Debug)]
pub struct Variant {
    pub id: u32,
    /// The lifted code's calls of the first go to the second, as pairs.
    pub redirect: Vec<u32>,
    pub allow: Allow,
    /// Status word bits compared for this variant.
    pub sw_mask: u16,
}

#[derive(Clone, Default, PartialEq, Eq, Debug)]
pub struct Copy {
    pub base: u32,
    pub size: u32,
    pub game: u32,
    pub entry: u32,
    pub end: i32,                  // where its arguments end, from its entry esp
    pub all: bool,                 // keeps all of its frame
    pub keeps: Vec<(i32, u32)>,    // or these (offset from its entry esp, length)
}

#[derive(Clone, PartialEq, Eq, Debug)]
pub struct Test {
    pub entry: u32,
    pub opts: u32,
    /// The test itself (its id, no redirect), then its variants (D lines):
    /// each runs the lifted code against the same reference, so that the
    /// hand-written function and the recompiled one, which take the
    /// original's place in turn, need one run of the original.
    pub variants: Vec<Variant>,
    pub sw_mask: u16,               // status word bits compared
    pub masks: Vec<(u32, u32)>,     // memory dword address, compared bits
    pub gpr_mask: [u32; 8],
    pub ret_addr: u32,              // Y line
    pub ret_slot: u32,
    pub dead_lo: u32,               // B line
    pub dead_hi: u32,
    pub dead_writers: bool,         // B line: compared by its writers' keeps, return addresses as the game's
    pub copies: Vec<Copy>,          // O lines, by base
    pub first: usize,               // the number of the first state
    pub reserve: usize,             // index of the first reserve state
    pub max_blocks: u64,            // M line
    pub max_seconds: i64,
    pub fill_check: bool,           // Z line
    pub masked: Vec<u32>,           // Z line's addresses: the copies' readers that the heap audit lists as masked
    pub copied_stores: Vec<(u32, u32, u32)>, // H lines: audited store, byte offset and size (0: whole store)
}

impl Test {
    pub fn new() -> Self {
        Self {
            entry: 0,
            opts: 0,
            variants: Vec::new(),
            sw_mask: 0,
            masks: Vec::new(),
            gpr_mask: [!0; 8],
            ret_addr: 0,
            ret_slot: 0,
            dead_lo: 0,
            dead_hi: 0,
            dead_writers: false,
            copies: Vec::new(),
            first: 0,
            reserve: usize::MAX,
            max_blocks: MAX_BLOCKS,
            max_seconds: MAX_SECONDS,
            fill_check: false,
            masked: Vec::new(),
            copied_stores: Vec::new(),
        }
    }

    /// Whether the reference has to note each dead byte's last writer. The
    /// logging slows the run, so a test whose copies all keep all they write,
    /// which compares the whole frame, has none.
    pub fn writers(&self) -> bool {
        self.dead_writers && self.copies.iter().any(|c| !c.all)
    }

    /// The reference's run notes the float stores no later write overlapped.
    pub fn float_stores(&self) -> bool {
        self.variants.iter().any(|v| v.allow.kinds & KIND_FP_RANGE != 0)
    }
}

impl Default for Test {
    fn default() -> Self {
        Self::new()
    }
}

pub fn hx(s: &str) -> u64 {
    // As strtoull: a sign wraps, and what follows the digits is no part of
    // the number. A negative offset is written with a sign.
    let (negative, s) = match s.strip_prefix('-') {
        Some(rest) => (true, rest),
        None => (false, s),
    };
    let end = s.bytes().position(|b| !b.is_ascii_hexdigit()).unwrap_or(s.len());
    let v = u64::from_str_radix(&s[..end], 16).unwrap_or(0);
    if negative { v.wrapping_neg() } else { v }
}

pub fn unhex(s: &str) -> Vec<u8> {
    let digit = |c: u8| if c <= b'9' { c - b'0' } else { (c | 0x20) - b'a' + 10 };
    s.as_bytes().chunks_exact(2).map(|p| digit(p[0]) << 4 | digit(p[1])).collect()
}

fn die(msg: String) -> ! {
    eprintln!("driver: {msg}");
    std::process::exit(2)
}

/// A line of a test's head (or its variant's); false if it is no such line.
pub fn head_line(t: &mut Test, tag: &str, f: &[&str], line: &str) -> bool {
    let word = |k: usize| f.get(k).copied().unwrap_or("");
    match tag {
        "K" => t.masks.push((hx(word(0)) as u32, hx(word(1)) as u32)),
        "H" => t.copied_stores.push((hx(word(0)) as u32, hx(word(1)) as u32, hx(word(2)) as u32)),
        "G" => t.gpr_mask[(hx(word(0)) & 7) as usize] = hx(word(1)) as u32,
        "Y" => {
            t.ret_addr = hx(word(0)) as u32;
            t.ret_slot = hx(word(1)) as u32;
        }
        "B" => {
            t.dead_lo = hx(word(0)) as u32;
            t.dead_hi = hx(word(1)) as u32;
            t.dead_writers = word(2) == "writers";
        }
        "O" => {
            if word(5) != "all" && word(5) != "keep" {
                die(format!("O line without all or keep: {line}"));
            }
            let mut c = Copy {
                base: hx(word(0)) as u32,
                size: hx(word(1)) as u32,
                game: hx(word(2)) as u32,
                entry: hx(word(3)) as u32,
                end: hx(word(4)) as i32,
                all: word(5) == "all",
                keeps: Vec::new(),
            };
            for p in f[6.min(f.len())..].chunks_exact(2) {
                c.keeps.push((hx(p[0]) as i32, hx(p[1]) as u32));
            }
            // copy_at needs them by base, which the harness gives.
            if t.copies.last().is_some_and(|l| l.base >= c.base) {
                die(format!("O lines out of order: {line}"));
            }
            t.copies.push(c);
        }
        "C" => {
            let mask = hx(word(0)) as u16;
            if t.variants.len() <= 1 {
                t.sw_mask = mask;
            }
            if let Some(v) = t.variants.last_mut() {
                v.sw_mask = mask;
            }
        }
        // A guard (known::ALSO): its ranges and conditions are the m and c lines after a g.
        "g" => t.variants.last_mut().unwrap().allow.guards.push(Allow::default()),
        "gm" | "gc" => {
            let v = t.variants.last_mut().unwrap();
            let mut guard = v.allow.guards.pop().unwrap_or_else(|| die(format!("a {tag} line before its g: {line}")));
            std::mem::swap(&mut v.allow, &mut guard);
            head_line(t, &tag[1..], f, line);
            let v = t.variants.last_mut().unwrap();
            std::mem::swap(&mut v.allow, &mut guard);
            v.allow.guards.push(guard);
        }
        "A" => {
            let a = &mut t.variants.last_mut().unwrap().allow;
            a.kinds = hx(word(0)) as u32;
            a.fsw = hx(word(1)) as u16;
        }
        "P" => t.variants.last_mut().unwrap().allow.st.push(Tol {
            st: hx(word(0)) as u32,
            mode: hx(word(1)) as u32,
            n: hx(word(2)) as u32,
        }),
        "Q" => t.variants.last_mut().unwrap().allow.mem.push(MemTol { addr: hx(word(0)) as u32, n: hx(word(1)) as u32 }),
        "r" => t.variants.last_mut().unwrap().allow.regs = hx(word(0)) as u32,
        "x" => t.variants.last_mut().unwrap().allow.reg_bits[(hx(word(0)) & 7) as usize] = hx(word(1)) as u32,
        "m" => {
            let base = word(0);
            let mut r = MemRange { base: RangeBase::Absolute, at: 0, at_off: 0, offset: 0, size: 0, vector_off: 0 };
            match base.as_bytes().first() {
                Some(b'r') => {
                    r.base = RangeBase::Reg;
                    r.at = hx(&base[1..]) as u32;
                }
                Some(b'p') => {
                    r.base = RangeBase::Ptr;
                    r.at = hx(&base[1..]) as u32;
                }
                Some(b'o') => {
                    r.base = RangeBase::Object;
                    r.at = hx(&base[1..]) as u32;
                }
                Some(c @ (b'v' | b'w')) if base.contains(':') => {
                    let mut parts = base[1..].split(':');
                    r.base = if *c == b'v' { RangeBase::Elements } else { RangeBase::RegElements };
                    r.at = hx(parts.next().unwrap()) as u32;
                    r.at_off = hx(parts.next().unwrap()) as u32;
                    // A register's vector may be a field of its object: its offset after the size.
                    if let Some(off) = parts.next() {
                        if *c == b'v' {
                            die(format!("m line with a global's vector at an offset: {line}"));
                        }
                        r.vector_off = hx(off) as u32;
                    }
                }
                Some(b'l') if base.contains(':') => {
                    let (a, b) = base[1..].split_once(':').unwrap();
                    r.base = RangeBase::Items;
                    r.at = hx(a) as u32;
                    r.at_off = hx(b) as u32;
                }
                Some(b'i') if base.contains(':') => {
                    let (a, b) = base[1..].split_once(':').unwrap();
                    r.base = RangeBase::RegPtr;
                    r.at = hx(a) as u32;
                    r.at_off = hx(b) as u32;
                }
                _ if base == "a" => {}
                _ => die(format!("m line with an unknown base: {line}")),
            }
            if matches!(r.base, RangeBase::Reg | RangeBase::RegPtr | RangeBase::RegElements) && r.at >= 8 {
                die(format!("m line with no such register: {line}"));
            }
            r.offset = hx(word(1)) as u32;
            r.size = hx(word(2)) as u32;
            t.variants.last_mut().unwrap().allow.ranges.push(r);
        }
        "f" => t.variants.last_mut().unwrap().allow.known_fill = true,
        "h" => t.variants.last_mut().unwrap().allow.fill_stores.push(hx(word(0)) as u32),
        "b" => {
            let base = word(0);
            let bytes = word(2);
            let indirect = base.starts_with('i');
            let colon = base.find(':');
            if (!base.starts_with('r') && !indirect) || (indirect && colon.is_none()) {
                die(format!("b line with an unknown base: {line}"));
            }
            let reg = hx(&base[1..colon.unwrap_or(base.len())]) as u32;
            if reg >= 8 || bytes.is_empty() || bytes.len() % 2 != 0 || !bytes.bytes().all(|b| b.is_ascii_hexdigit()) {
                die(format!("invalid b line: {line}"));
            }
            t.variants.last_mut().unwrap().allow.initial.push(InitialBytes {
                reg,
                pointer_offset: if indirect { hx(&base[colon.unwrap() + 1..]) as u32 } else { 0 },
                offset: hx(word(1)) as u32,
                indirect,
                absolute: false,
                bytes: unhex(bytes),
                within: None,
            });
        }
        // A dword at an address, from one value to another: "w <address> <lo> <hi>".
        "w" => {
            let (lo, hi) = (hx(word(1)) as u32, hx(word(2)) as u32);
            if lo > hi {
                die(format!("invalid w line: {line}"));
            }
            t.variants.last_mut().unwrap().allow.initial.push(InitialBytes {
                reg: 0,
                pointer_offset: 0,
                offset: hx(word(0)) as u32,
                indirect: false,
                absolute: true,
                bytes: Vec::new(),
                within: Some((lo, hi)),
            });
        }
        "c" => {
            let mut r = Ran::default();
            let mut after = false;
            for w in f {
                if *w == "/" {
                    after = true;
                } else if w.starts_with('=') && !after {
                    r.starts.push(hx(&w[1..]) as u32);
                } else if after {
                    r.none.push(hx(w) as u32);
                } else {
                    r.all.push(hx(w) as u32);
                }
            }
            if !after {
                die(format!("c line without a slash: {line}"));
            }
            t.variants.last_mut().unwrap().allow.when.push(r);
        }
        "J" => {
            let calls = &mut t.variants.last_mut().unwrap().allow.calls;
            calls.header = hx(word(0)) as u32;
            calls.size = hx(word(1)) as u32;
            let r: Vec<u32> = f[2.min(f.len())..].iter().map(|w| hx(w) as u32).collect();
            if r.is_empty() {
                die(format!("J line without words: {line}"));
            }
            calls.records.push(r);
        }
        "D" => {
            let mut v = Variant { id: hx(word(0)) as u32, sw_mask: t.sw_mask, ..Default::default() };
            for p in f[1.min(f.len())..].chunks_exact(2) {
                v.redirect.push(hx(p[0]) as u32);
                v.redirect.push(hx(p[1]) as u32);
            }
            if v.redirect.is_empty() {
                die(format!("D line without a redirect: {line}"));
            }
            t.variants.push(v);
        }
        "Z" => {
            t.fill_check = true;
            t.masked.extend(f.iter().map(|w| hx(w) as u32));
        }
        "M" => {
            t.max_blocks = hx(word(0));
            t.max_seconds = hx(word(1)) as i64;
        }
        _ => return false,
    }
    true
}
