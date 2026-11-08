//! heap.py: the C runtime's heap, driven by scripts of operations over a world of
//! its imports (HeapAlloc and the rest as guest code), rather than states of one
//! call: what a block's size, its neighbours and the free lists do shows over many
//! calls. Each operation's result and the registers it leaves are noted, with a
//! hash of the stubs' bookkeeping.

use crate::generate::{import_slots, Gen};
use civ3_gen::gen_funcs::{copy_snippet, globals_init};
use civ3_gen::harness::*;
use civ3_gen::lines;
use civ3_gen::pyrandom::Random;
use civ3_gen::state::State;
use civ3_gen::templates as t;
use civ3_gen_config::registers;
use civ3_gen_stubs::consts as g_;
use civ3_gen_stubs::guest::{g, Guest};
use civ3_gen_stubs::tables::{Contribution, ImportStub};
use civ3_gen_world::cx::Places;
use std::collections::HashMap;
use std::sync::Arc;

const EXE: &str = "Civ3Conquests.exe";
const DRIVEN: [&str; 9] = ["_heap_init", "malloc", "operator_new", "_nh_malloc", "calloc", "realloc", "free", "operator_delete", "_msize"];

// The world, at the start of BIG: the process heap's next free byte and end, the
// allocations so far and the mask of those that fail (64 bits), the next address
// VirtualAlloc reserves and the end, how many more times the new handler says it freed
// something, the driver's own esp, the number of operations and the first that has a
// stack of its own, and the registers of the last call.
const W_NEXT: i64 = BIG;
const W_END: i64 = BIG + 4;
const W_COUNT: i64 = BIG + 8;
const W_FAIL: i64 = BIG + 12;
const W_VNEXT: i64 = BIG + 20;
const W_VEND: i64 = BIG + 24;
const W_NEWH: i64 = BIG + 28;
const W_ESP: i64 = BIG + 0x20;
const W_OPS: i64 = BIG + 0x24;
const W_WINDOWED: i64 = BIG + 0x28;
const W_REGS: i64 = BIG + 0x40; // eax, ecx, edx, ebx, esi, edi and esp after the last call
const REGS: [&str; 7] = ["eax", "ecx", "edx", "ebx", "esi", "edi", "esp"];
// The heap stubs' fields, which the hash covers.
const W_HASHED: [i64; 4] = [W_NEXT, W_COUNT, W_VNEXT, W_NEWH];
const LOCKS: i64 = BIG + 0x100; // the critical sections of the heap's lock and the lock-table lock
const SCRIPT: i64 = BIG + 0x1000;
const OP_SIZE: i64 = 12; // (operation, argument, argument)
const SCRIPT_MAX: usize = 0xF000 / OP_SIZE as usize;
const SLOTS: i64 = BIG + 0x10000; // each operation's result
const QUEUE: i64 = BIG + 0x20000; // the generic stubs' results (EnterCriticalSection's)
// The heap of the stubs of malloc and free, which realloc and operator delete call
// (gen_overrides.GAME_STUBS).
const STUB_HEAP: i64 = BIG + 0x30000;
const STUB_HEAP_SIZE: i64 = 0x10000;
use civ3_gen_stubs::marks::heap::{STACKS, STACK_TOP, WINDOWS};
const LOG_AREA: i64 = BIG + 0xC0000;
const LOG_AREA_SIZE: i64 = 0x40000;
const HEAP: i64 = BIG + 0x100000;
const HEAP_END: i64 = BIG + 0x700000;
const VSPACE: i64 = BIG + 0x700000;
const VSPACE_END: i64 = BIG + BIG_SIZE;
const HEAP_HANDLE: i64 = 0x00150000;
const HEAP_MAGIC: i64 = 0x50414548; // 'HEAP' in a block's header, which is 16 bytes
const FREED_MAGIC: i64 = 0x45455246; // 'FREE'

const OP_INIT: i64 = 0;
const OP_MALLOC: i64 = 1;
const OP_NEW: i64 = 2;
const OP_NH_MALLOC: i64 = 3;
const OP_CALLOC: i64 = 4;
const OP_REALLOC: i64 = 5;
const OP_FREE: i64 = 6;
const OP_DELETE: i64 = 7;
const OP_MSIZE: i64 = 8;
const OP_SET: i64 = 9;
const TARGETS: [(i64, &str); 9] = [
    (OP_INIT, "_heap_init"),
    (OP_MALLOC, "malloc"),
    (OP_NEW, "operator_new"),
    (OP_NH_MALLOC, "_nh_malloc"),
    (OP_CALLOC, "calloc"),
    (OP_REALLOC, "realloc"),
    (OP_FREE, "free"),
    (OP_DELETE, "operator_delete"),
    (OP_MSIZE, "_msize"),
];
// The operations whose first argument is a block, the result of an earlier operation
// (its index), or null for NULL_REF.
fn block_op(op: i64) -> bool {
    matches!(op, OP_REALLOC | OP_FREE | OP_DELETE | OP_MSIZE)
}
const NULL_REF: i64 = M32;
use civ3_gen_stubs::consts::{FNV_BASIS, FNV_PRIME};
// Unicorn's (translation blocks) and the lifted code's (seconds) limits: the scripts
// that fill regions run thousands of calls.
const LIMITS: (i64, i64) = (0x80000000, 60);
const RANDOM_STATES: usize = 48;
// The small-block heap's threshold, which the sizes are chosen around.
const THRESHOLD: i64 = 0x3F8;

fn should_fail(reg: &str, fail: &str) -> Vec<String> {
    lines![
        format!("mov {reg}, dword ptr [{W_COUNT:#x}]"),
        format!("inc dword ptr [{W_COUNT:#x}]"),
        format!("and {reg}, 63"),
        format!("bt dword ptr [{W_FAIL:#x}], {reg}"),
        format!("jc {fail}"),
    ]
}

/// Code that carves a block of `size` bytes (a register other than eax and edx, kept)
/// from the process heap into eax, or jumps to `fail`. It uses edx.
fn carve(size: &str, fail: &str) -> Vec<String> {
    lines![
        format!("mov eax, dword ptr [{W_NEXT:#x}]"),
        format!("mov edx, dword ptr [{W_END:#x}]"),
        "sub edx, eax",
        "sub edx, 0x20",
        format!("jb {fail}"),
        format!("cmp {size}, edx"),
        format!("ja {fail}"),
        format!("lea edx, [eax+{size}+0x1f]"),
        "and edx, -16",
        format!("mov dword ptr [{W_NEXT:#x}], edx"),
        format!("mov dword ptr [eax], {size}"),
        format!("mov dword ptr [eax+4], {HEAP_MAGIC:#x}"),
        "add eax, 16",
    ]
}

fn chain(parts: Vec<Vec<String>>) -> Vec<String> {
    parts.into_iter().flatten().collect()
}

/// The heap's imports over the world, and GetVersionExA, which reports Windows XP as
/// the HLE's does, with GetEnvironmentVariableA, which finds nothing (__heap_select):
/// Guests by name.
pub fn import_stubs() -> Vec<(&'static str, Guest)> {
    let heap_alloc = chain(vec![
        should_fail("ecx", "3f"),
        lines!["mov ecx, dword ptr [esp+12]", "push edi"],
        carve("ecx", "2f"),
        lines![
            "test byte ptr [esp+12], 8",
            "jz 1f",
            "mov edi, eax",
            "push eax",
            "xor eax, eax",
            "rep stosb",
            "pop eax",
            "jmp 1f",
            "2:",
            "xor eax, eax",
            "1:",
            "pop edi",
            "ret 12",
            "3:",
            "xor eax, eax",
            "ret 12"
        ],
    ]);
    // A shrinking block keeps its place, a growing one moves.
    let heap_realloc = chain(vec![
        lines![
            "push esi",
            "push edi",
            "mov esi, dword ptr [esp+20]",
            "mov ecx, dword ptr [esp+24]",
            "cmp ecx, dword ptr [esi-16]",
            "ja 5f",
            "mov dword ptr [esi-16], ecx",
            "mov eax, esi",
            "jmp 9f",
            "5:"
        ],
        should_fail("edx", "8f"),
        carve("ecx", "8f"),
        lines!["mov ecx, dword ptr [esi-16]", "mov edi, eax", "rep movsb", "jmp 9f", "8:", "xor eax, eax", "9:", "pop edi", "pop esi", "ret 16"],
    ]);
    // Reservations are 64 KiB aligned; a commit gives zeroed pages.
    let virtual_alloc = chain(vec![
        should_fail("ecx", "3f"),
        lines![
            "test dword ptr [esp+12], 0x2000",
            "jz 5f",
            format!("mov eax, dword ptr [{W_VNEXT:#x}]"),
            "mov ecx, dword ptr [esp+8]",
            "add ecx, 0xffff",
            "and ecx, -0x10000",
            format!("mov edx, dword ptr [{W_VEND:#x}]"),
            "sub edx, eax",
            "cmp ecx, edx",
            "ja 3f",
            "add ecx, eax",
            format!("mov dword ptr [{W_VNEXT:#x}], ecx"),
            "ret 16",
            "5:",
            "push edi",
            "mov edi, dword ptr [esp+8]",
            "mov ecx, dword ptr [esp+12]",
            "shr ecx, 2",
            "xor eax, eax",
            "rep stosd",
            "pop edi",
            "mov eax, dword ptr [esp+4]",
            "ret 16",
            "3:",
            "xor eax, eax",
            "ret 16"
        ],
    ]);
    let version = lines![
        "mov eax, dword ptr [esp+4]",
        "mov dword ptr [eax+4], 5",
        "mov dword ptr [eax+8], 1",
        "mov dword ptr [eax+12], 2600",
        "mov dword ptr [eax+16], 2",
        "mov eax, 1",
        "ret 4"
    ];
    let create = chain(vec![should_fail("ecx", "3f"), lines![format!("mov eax, {HEAP_HANDLE:#x}"), "ret 12", "3:", "xor eax, eax", "ret 12"]]);
    vec![
        ("HeapCreate", g(3, create)),
        ("HeapDestroy", g(1, lines!["mov eax, 1", "ret 4"])),
        ("HeapAlloc", g(3, heap_alloc)),
        ("HeapReAlloc", g(4, heap_realloc)),
        ("HeapFree", g(3, lines!["mov eax, dword ptr [esp+12]", format!("mov dword ptr [eax-12], {FREED_MAGIC:#x}"), "mov eax, 1", "ret 12"])),
        ("HeapSize", g(3, lines!["mov eax, dword ptr [esp+12]", "mov eax, dword ptr [eax-16]", "ret 12"])),
        ("VirtualAlloc", g(4, virtual_alloc)),
        ("VirtualFree", g(3, lines!["mov eax, 1", "ret 12"])),
        ("GetVersionExA", g(1, version)),
        ("GetEnvironmentVariableA", g(3, lines!["xor eax, eax", "ret 12"])),
        // The locale's lock of strtol's toupper, which __heap_select reaches only with
        // __MSVCRT_HEAP_SELECT set, and never in the C locale.
        ("InterlockedIncrement", g(1, lines!["xor eax, eax", "ret 4"])),
        ("InterlockedDecrement", g(1, lines!["xor eax, eax", "ret 4"])),
    ]
}

/// heap.import_stubs, as the suite's TEST_IMPORT_STUBS["heap"].
pub fn contribution() -> Contribution {
    let stubs = import_stubs().into_iter().map(|(n, s)| (n.to_owned(), ImportStub::Fixed(s))).collect();
    Contribution { module: "heap", test_import_stubs: vec![("heap".to_owned(), stubs)], ..Contribution::default() }
}

/// The new handler: 1 (it freed something) while W_NEWH counts down, then 0.
fn new_handler() -> Vec<String> {
    lines![
        "xor eax, eax",
        format!("cmp dword ptr [{W_NEWH:#x}], eax"),
        "je 1f",
        format!("dec dword ptr [{W_NEWH:#x}]"),
        "inc eax",
        "1:",
        "ret"
    ]
}

/// HEAP_hash: an FNV-1a hash of the heap's bookkeeping in eax.
fn hash_function() -> Vec<String> {
    let mut out = lines!["push esi", "push ebx", format!("mov eax, {FNV_BASIS:#x}")];
    for a in W_HASHED {
        out.push(format!("xor eax, dword ptr [{a:#x}]"));
        out.push(format!("imul eax, eax, {FNV_PRIME:#x}"));
    }
    out.extend(lines!["9:", "pop ebx", "pop esi", "ret"]);
    out
}

/// The driver at label `name`: it runs the script at SCRIPT, calling targets[fn] for the
/// operations on the stack of each (window 0 for those before W_WINDOWED, then one each),
/// keeps each result in SLOTS, and notes each call (HEAP_note) with its index, the registers
/// it left (REGS, of ecx and edx the bits kept[fn]) and HEAP_hash's hash. A block argument is
/// an earlier result, which free and delete use up, and realloc too unless it fails; a used
/// one is null, as is a realloc's of a null one. _msize of a null block is not called (its
/// result is -1). It stops after a failed _heap_init, and returns the number of operations
/// run.
fn driver(name: &str, targets: &HashMap<&str, String>, kept: &HashMap<&str, (i64, i64)>) -> Snippet {
    let mut l = lines![
        format!("{name}:"),
        "push ebx",
        "push esi",
        "push edi",
        "push ebp",
        format!("mov dword ptr [{W_ESP:#x}], esp"),
        format!("mov esi, {SCRIPT:#x}"),
        "xor ebp, ebp",
        "10:",
        format!("cmp ebp, dword ptr [{W_OPS:#x}]"),
        "jae 19f",
        "mov eax, ebp",
        format!("sub eax, dword ptr [{W_WINDOWED:#x}]"),
        "jge 11f",
        "mov eax, -1",
        "11:",
        "inc eax",
        "shl eax, 13",
        format!("mov esp, {STACK_TOP:#x}"),
        "sub esp, eax",
        "mov eax, dword ptr [esi]",
        format!("cmp eax, {OP_SET}"),
        "jne 13f",
        "mov ecx, dword ptr [esi+4]",
        "mov edx, dword ptr [esi+8]",
        "mov dword ptr [ecx], edx",
        "jmp 15f",
        "13:",
    ];
    for (op, f) in TARGETS {
        l.push(format!("cmp eax, {op}"));
        l.push(format!("jne {}f", 30 + op));
        if block_op(op) {
            // The block argument, in edi.
            l.extend(lines![
                "xor edi, edi",
                "mov ecx, dword ptr [esi+4]",
                format!("cmp ecx, {NULL_REF:#x}"),
                "je 12f",
                format!("mov edi, dword ptr [{SLOTS:#x}+ecx*4]"),
                "12:",
            ]);
        }
        if op == OP_MSIZE {
            l.extend(lines!["or eax, -1", "test edi, edi", "jz 15f"]);
        }
        if block_op(op) {
            if op == OP_REALLOC {
                l.push("push dword ptr [esi+8]".to_owned());
            }
            l.push("push edi".to_owned());
        } else if matches!(op, OP_NH_MALLOC | OP_CALLOC) {
            l.extend(lines!["push dword ptr [esi+8]", "push dword ptr [esi+4]"]);
        } else {
            l.push("push dword ptr [esi+4]".to_owned());
        }
        l.push(format!("call {}", targets[f]));
        let (a, b) = kept[f];
        for (r, m) in [("ecx", a), ("edx", b)] {
            if m != M32 {
                l.push(format!("and {r}, {m:#x}"));
            }
        }
        l.push("jmp 15f".to_owned());
        l.push(format!("{}:", 30 + op));
    }
    l.extend(lines!["jmp 19f", "15:"]);
    for (k, r) in REGS.iter().enumerate() {
        l.push(format!("mov dword ptr [{:#x}], {r}", W_REGS + 4 * k as i64));
    }
    l.extend(lines![
        format!("mov esp, dword ptr [{W_ESP:#x}]"),
        format!("mov dword ptr [{SLOTS:#x}+ebp*4], eax"),
        // A realloc of a null block is malloc's, whose stub's block has no header of the
        // process heap's, where the game's has one: a later call on it would read the header
        // from what no game has there, so none gets it.
        format!("cmp dword ptr [esi], {OP_REALLOC}"),
        "jne 20f",
        "test edi, edi",
        "jnz 20f",
        format!("mov dword ptr [{SLOTS:#x}+ebp*4], 0"),
        "20:",
        // The block used up.
        "mov ecx, dword ptr [esi]",
        format!("cmp ecx, {OP_FREE}"),
        "je 16f",
        format!("cmp ecx, {OP_DELETE}"),
        "je 16f",
        format!("cmp ecx, {OP_REALLOC}"),
        "jne 17f",
        "test eax, eax",
        "jnz 16f",
        "cmp dword ptr [esi+8], 0",
        "jne 17f",
        "16:",
        "mov ecx, dword ptr [esi+4]",
        format!("cmp ecx, {NULL_REF:#x}"),
        "je 17f",
        format!("mov dword ptr [{SLOTS:#x}+ecx*4], 0"),
        "17:",
        "call HEAP_hash",
        "push eax",
    ]);
    for k in (0..REGS.len()).rev() {
        l.push(format!("push dword ptr [{:#x}]", W_REGS + 4 * k as i64));
    }
    l.extend(lines![
        "push ebp",
        "call HEAP_note",
        format!("add esp, {}", 4 * (REGS.len() + 2)),
        format!("cmp dword ptr [esi], {OP_INIT}"),
        "jne 18f",
        format!("cmp dword ptr [{W_REGS:#x}], 0"),
        "je 19f",
        "18:",
        format!("add esi, {OP_SIZE}"),
        "inc ebp",
        "jmp 10b",
        "19:",
        format!("mov esp, dword ptr [{W_ESP:#x}]"),
        "mov eax, ebp",
        "pop ebp",
        "pop edi",
        "pop esi",
        "pop ebx",
        "ret",
    ]);
    Snippet::named(l, name)
}

/// A script of operations, with the blocks it expects to be live (the driver uses up
/// blocks by their results, so a guess that is wrong only gives a null).
struct Script {
    ops: Vec<(i64, i64, i64)>,
    live: Vec<i64>,
}

impl Script {
    fn new() -> Script {
        Script { ops: Vec::new(), live: Vec::new() }
    }

    fn op(&mut self, code: i64, a: i64, b: i64) -> i64 {
        self.ops.push((code, a & M32, b & M32));
        self.ops.len() as i64 - 1
    }

    fn init(&mut self, mtflag: i64) {
        self.op(OP_INIT, mtflag, 0);
    }

    fn alloc(&mut self, code: i64, a: i64, b: i64) -> i64 {
        let i = self.op(code, a, b);
        self.live.push(i);
        i
    }

    /// A live block (or `i`), which the caller uses up.
    fn take(&mut self, rng: &mut Random, i: Option<i64>) -> i64 {
        match i {
            None if self.live.is_empty() => NULL_REF,
            None => {
                let k = rng.randrange_to(self.live.len() as i64) as usize;
                self.live.remove(k)
            }
            Some(i) => {
                if let Some(k) = self.live.iter().position(|x| *x == i) {
                    self.live.remove(k);
                }
                i
            }
        }
    }

    fn free(&mut self, rng: &mut Random, i: Option<i64>, delete: bool) {
        let t = self.take(rng, i);
        self.op(if delete { OP_DELETE } else { OP_FREE }, t, 0);
    }

    fn realloc(&mut self, rng: &mut Random, size: i64, i: Option<i64>) -> i64 {
        let t = self.take(rng, i);
        let j = self.op(OP_REALLOC, t, size);
        self.live.push(j);
        j
    }

    fn set(&mut self, addr: i64, value: i64) {
        self.op(OP_SET, addr, value);
    }

    fn bytes(&self) -> Vec<u8> {
        assert!(self.ops.len() <= SCRIPT_MAX, "heap: a script of {} operations is too long", self.ops.len());
        let mut out = Vec::with_capacity(12 * self.ops.len());
        for (a, b, c) in &self.ops {
            for v in [a, b, c] {
                out.extend_from_slice(&(*v as u32).to_le_bytes());
            }
        }
        out
    }
}

/// A size: small, around the threshold or a multiple of 16, larger ones up to the region's
/// size, and now and then one too large to allocate.
fn rand_size(rng: &mut Random) -> i64 {
    let r = rng.random();
    if r < 0.4 {
        rng.randrange_to(0x400)
    } else if r < 0.55 {
        THRESHOLD + rng.randrange(-24, 25)
    } else if r < 0.7 {
        let m = rng.randrange(1, 0x80);
        m * 16 + rng.choice(&[-1, 0, 1])
    } else if r < 0.85 {
        rng.randrange(0x400, 0x8000)
    } else if r < 0.95 {
        rng.randrange(0x8000, 0x80000)
    } else {
        rng.choice(&[0xFFFFFFE0, 0xFFFFFFDF, 0xFFFFFFE1, 0xFFFFFFF0, M32, 0x7FFFFFFF, 0x80000000, 0x10000000, 0x01000000])
    }
}

/// n random operations, mostly on the live blocks.
fn rand_ops(s: &mut Script, rng: &mut Random, n: i64, places: &Places) {
    const CODES: [i64; 9] = [OP_MALLOC, OP_NEW, OP_NH_MALLOC, OP_CALLOC, OP_REALLOC, OP_FREE, OP_DELETE, OP_MSIZE, OP_SET];
    const WEIGHTS: [f64; 9] = [24.0, 8.0, 4.0, 7.0, 16.0, 22.0, 7.0, 6.0, 2.0];
    for _ in 0..n {
        let code = rng.choices_weighted(&CODES, &WEIGHTS, 1)[0];
        match code {
            OP_MALLOC | OP_NEW => {
                let size = rand_size(rng);
                s.alloc(code, size, 0);
            }
            OP_NH_MALLOC => {
                let size = rand_size(rng);
                let mode = rng.choice(&[0, 1, 2, M32]);
                s.alloc(code, size, mode);
            }
            OP_CALLOC => {
                let count = if rng.random() < 0.3 { rng.choice(&[0, 1, 2, 3, 7, 16, 0x10000, 0x80000001]) } else { rng.randrange_to(64) };
                let size = if rng.random() < 0.3 { rand_size(rng) } else { rng.randrange_to(0x40) };
                s.alloc(code, count, size);
            }
            OP_REALLOC => {
                let i = if rng.random() < 0.05 { Some(NULL_REF) } else { None };
                let size = if rng.random() < 0.05 { 0 } else { rand_size(rng) };
                s.realloc(rng, size, i);
            }
            OP_FREE | OP_DELETE => {
                let i = if rng.random() < 0.05 { Some(NULL_REF) } else { None };
                s.free(rng, i, code == OP_DELETE);
            }
            OP_MSIZE => {
                let v = if !s.live.is_empty() && rng.random() < 0.9 { rng.choice(&s.live) } else { NULL_REF };
                s.op(OP_MSIZE, v, 0);
            }
            _ => match rng.randrange_to(4) {
                0 => {
                    let v = rng.randrange_to(2);
                    s.set(places["_newmode"], v);
                }
                1 => {
                    let v = rng.choice(&[0, 1, 2, 5]);
                    s.set(W_NEWH, v);
                }
                2 => {
                    let v = rng.getrandbits(32) & rng.getrandbits(32) & rng.getrandbits(32);
                    s.set(W_FAIL, v);
                }
                _ => s.set(W_FAIL, 0),
            },
        }
    }
}

/// Frees `blocks` in allocation order, the reverse, every other one first, or at random.
/// (Not with operator delete, whose free is the stub's.)
fn frees(s: &mut Script, rng: &mut Random, blocks: &[i64], order: &str) {
    let mut b = blocks.to_vec();
    match order {
        "reverse" => b.reverse(),
        "random" => rng.shuffle(&mut b),
        "alternate" => {
            let mut x: Vec<i64> = blocks.iter().step_by(2).copied().collect();
            x.extend(blocks.iter().skip(1).step_by(2));
            b = x;
        }
        _ => {}
    }
    for i in b {
        s.free(rng, Some(i), false);
    }
}

/// A state: its script, and the world's settings: the mask of the allocations that fail,
/// _newmode, whether there is a new handler and how many times it says it freed something, and
/// where the process heap and the address space end.
struct Case {
    script: Script,
    fail: u64,
    newmode: i64,
    handler: bool,
    newh: i64,
    heap_end: i64,
    vspace_end: i64,
}

impl Case {
    fn new(script: Script) -> Case {
        Case { script, fail: 0, newmode: 0, handler: false, newh: 0, heap_end: HEAP_END, vspace_end: VSPACE_END }
    }
}

/// Writes `case`'s world into the state; `places` are the relocated places of the named
/// globals, `handler` the new handler's entry.
fn setup(st: &mut State, case: &Case, places: &Places, handler: i64) {
    let w32 = |st: &mut State, a: i64, vals: &[i64]| {
        let out = st.reserve(a, 4 * vals.len());
        for (k, v) in vals.iter().enumerate() {
            out[4 * k..4 * k + 4].copy_from_slice(&(*v as u32).to_le_bytes());
        }
    };
    let n = case.script.ops.len() as i64;
    w32(st, BIG, &[HEAP, case.heap_end, 0, (case.fail & M32 as u64) as i64, (case.fail >> 32) as i64, VSPACE, case.vspace_end, case.newh]);
    w32(st, W_ESP, &[0, n, (n - (WINDOWS - 1)).max(0)]);
    st.write(SCRIPT, &case.script.bytes());
    let locks = places["_locktable"];
    w32(st, locks + 4 * 9, &[LOCKS]);
    w32(st, locks + 4 * 0x11, &[LOCKS + 0x18]);
    w32(st, places["_newmode"], &[case.newmode]);
    w32(st, places["_pnhHeap"], &[if case.handler { handler } else { 0 }]);
    // The generic stubs' thread, heap, call log and queue of results (the critical sections'
    // functions return 0).
    for (a, v) in [
        (g_::TLS, 0),
        (g_::LAST_ERROR, 0),
        (g_::THREAD_ID, 1),
        (g_::HEAP, STUB_HEAP),
        (g_::HEAP_START, STUB_HEAP),
        (g_::HEAP_END, STUB_HEAP + STUB_HEAP_SIZE),
        (g_::ALLOC_LEFT, M32),
        (g_::TLS_FAILS, 0),
        (g_::POPUP_ANCHOR, 0),
        (g_::LOG_COUNT, 0),
        (g_::LOG_HASH, FNV_BASIS),
        (g_::LOG_PTR, LOG_AREA),
        (g_::LOG_END, LOG_AREA + LOG_AREA_SIZE),
        (g_::RESULTS, QUEUE),
        (g_::RESULTS_START, QUEUE),
        (g_::RESULTS_END, QUEUE + 0x40),
    ] {
        w32(st, a, &[v]);
    }
    st.write(QUEUE, &[0; 0x40]);
    w32(st, FS_BASE, &[ESP0 + 0x100]);
}

/// n blocks of the threshold's size, or of small random sizes.
fn fill(s: &mut Script, rng: &mut Random, n: i64, small: bool) -> Vec<i64> {
    (0..n)
        .map(|_| {
            let size = if small && rng.random() < 0.5 { rng.randrange(1, 0x100) } else { THRESHOLD };
            s.alloc(OP_MALLOC, size, 0)
        })
        .collect()
}

fn script() -> Script {
    let mut s = Script::new();
    s.init(1);
    s
}

/// States made for the edge cases (the module's docstring).
fn edge_cases(rng: &mut Random, places: &Places) -> Vec<Case> {
    let mut out = Vec::new();
    // Zero sizes, null blocks, every size of the small-block heap's lists and the threshold's
    // neighbours, each freed or deleted after its size is asked.
    let mut s = script();
    let mut blocks: Vec<i64> = [0, 1, 15, 16, 17, 0x3e8, 0x3ef, 0x3f0, 0x3f1, 0x3f7, 0x3f8, 0x3f9, 0x400, 0x401].iter().map(|n| s.alloc(OP_MALLOC, *n, 0)).collect();
    blocks.push(s.alloc(OP_NEW, 0, 0));
    blocks.push(s.alloc(OP_CALLOC, 0, 0));
    blocks.push(s.alloc(OP_CALLOC, 3, 7));
    blocks.push(s.alloc(OP_CALLOC, 0x3f8, 1));
    blocks.push(s.alloc(OP_CALLOC, 0x3f9, 1));
    blocks.push(s.alloc(OP_NH_MALLOC, 0, 1));
    for i in &blocks {
        s.op(OP_MSIZE, *i, 0);
    }
    s.op(OP_MSIZE, NULL_REF, 0);
    s.free(rng, Some(NULL_REF), false);
    s.free(rng, Some(NULL_REF), true);
    s.realloc(rng, 0x20, Some(NULL_REF));
    s.realloc(rng, 0, Some(blocks[3]));
    frees(&mut s, rng, &blocks[4..], "alternate");
    for size in (0..0x410).step_by(8) {
        let b = s.alloc(OP_MALLOC, size, 0);
        s.op(OP_MSIZE, b, 0);
    }
    out.push(Case::new(s));

    // Reallocs that grow into the free block after them, shrink, move to the process heap and
    // back.
    let mut s = script();
    let (a, b, c) = (s.alloc(OP_MALLOC, 0x20, 0), s.alloc(OP_MALLOC, 0x20, 0), s.alloc(OP_MALLOC, 0x20, 0));
    s.free(rng, Some(b), false);
    let mut a = a;
    for size in [0x30, 0x40, 0x10, 0x3f8, 0x3f9, 0x2000, 0x100, 0x10] {
        a = s.realloc(rng, size, Some(a));
    }
    s.free(rng, Some(c), false);
    for size in [0x18, 0x28, 0x3f0, 0x3f8, 0x1000, 0x3f8, 0x8, 0] {
        a = s.realloc(rng, size, Some(a));
    }
    rand_ops(&mut s, rng, 200, places);
    out.push(Case::new(s));

    // Blocks freed in every order, merging with the free blocks before and after them.
    for order in ["order", "reverse", "alternate", "random"] {
        let mut s = script();
        let blocks = fill(&mut s, rng, 80, order == "random");
        frees(&mut s, rng, &blocks, order);
        let blocks = fill(&mut s, rng, 40, true);
        frees(&mut s, rng, &blocks[20..], "random");
        rand_ops(&mut s, rng, 100, places);
        out.push(Case::new(s));
    }

    // Many blocks of the threshold's size, freed.
    for order in ["random", "reverse"] {
        let mut s = script();
        let blocks = fill(&mut s, rng, 900, false);
        frees(&mut s, rng, &blocks, order);
        rand_ops(&mut s, rng, 150, places);
        out.push(Case::new(s));
    }

    // Allocations that fail, with and without the new handler: sizes it cannot have, a process
    // heap that is full, and failures by the mask.
    for (newmode, handler, newh) in [(0, false, 0), (1, false, 0), (1, true, 0), (1, true, 3), (0, true, 2)] {
        let mut s = script();
        for size in [0xFFFFFFE0, 0xFFFFFFE1, 0xFFFFFFDF, 0xFFFFFFF0, M32, 0x7FFFFFFF] {
            s.alloc(OP_MALLOC, size, 0);
            s.alloc(OP_NEW, size, 0);
            s.alloc(OP_NH_MALLOC, size, 1);
            s.alloc(OP_CALLOC, 1, size);
            s.realloc(rng, size, None);
        }
        s.alloc(OP_CALLOC, 0x10000, 0x10001);
        s.alloc(OP_CALLOC, 0x80000001, 2);
        for n in [0x10, 0x3f8, 0x400, 0x8000] {
            s.alloc(OP_MALLOC, n, 0);
        }
        s.set(W_FAIL, 0x55555555);
        rand_ops(&mut s, rng, 120, places);
        out.push(Case { fail: 0x0F00F000F0F00000, newmode, handler, newh, heap_end: HEAP + 0x40000, ..Case::new(s) });
    }

    // _heap_init's failures, and a state with nothing left to reserve.
    for fail in [1, 2, 4] {
        let mut s = script();
        rand_ops(&mut s, rng, 20, places);
        out.push(Case { fail, ..Case::new(s) });
    }
    let mut s = script();
    rand_ops(&mut s, rng, 100, places);
    out.push(Case { vspace_end: VSPACE + 0x80000, ..Case::new(s) });
    out
}

/// A random script, with random settings of the world.
fn random_case(rng: &mut Random, places: &Places) -> Case {
    let mut s = Script::new();
    let flag = rng.randrange_to(2);
    s.init(flag);
    let n = rng.randrange(50, 400);
    rand_ops(&mut s, rng, n, places);
    let r = rng.random();
    let fail = if r < 0.6 {
        0
    } else if r < 0.9 {
        rng.getrandbits_u64(64) & rng.getrandbits_u64(64) & !3
    } else {
        rng.getrandbits_u64(64) & !3
    };
    let newmode = (rng.random() < 0.2) as i64;
    let handler = rng.random() < 0.5;
    let newh = rng.randrange_to(4);
    let heap_end = if rng.random() < 0.8 { HEAP_END } else { HEAP + rng.randrange(0x1000, 0x100000) };
    Case { fail, newmode, handler, newh, heap_end, ..Case::new(s) }
}

/// The heap's tests, of the hand-written functions and of the recompiled ones, if
/// overrides.toml lists them for this test. A root that some test stubs has its copy at
/// copies[-entry].
pub fn heap_tests(core: &mut Gen) -> Vec<Test> {
    let by_name: HashMap<String, civ3_gen_config::overrides::Override> = core.game.items.iter().filter(|ov| ov.test == "heap").map(|ov| (ov.name.clone(), ov.clone())).collect();
    if by_name.is_empty() {
        return Vec::new();
    }
    let missing: Vec<&str> = DRIVEN.iter().filter(|n| !by_name.contains_key(**n)).copied().collect();
    assert!(missing.is_empty(), "heap: overrides.toml has test = \"heap\" for some, but not for {missing:?}, which its driver calls");
    let vas: Vec<i64> = DRIVEN.iter().map(|n| by_name[*n].entry as i64).collect();
    let p = core.prepare(&vas, "heap", &[], &[]).unwrap_or_else(|w| panic!("heap waits on {w:?}"));
    assert!(!p.copied.iter().any(|f| core.infos[f].has_x87), "heap: the heap uses the x87, which its test does not set up");
    let init = globals_init(core.init_of(&p.copied));
    let at: Places = (*core.globals_at).clone();
    let slots = import_slots(core.slots_of(&p));
    let helpers = [
        core.guest("HEAP_note", &g(REGS.len() as i64 + 2, lines!["ret"])),
        core.guest("HEAP_hash", &g(0, hash_function()).unrecorded()),
    ];
    let handler = core.guest("HEAP_newh", &g(1, new_handler()));
    // The bits of ecx and edx that each driven function keeps.
    let mut kept: HashMap<&str, (i64, i64)> = HashMap::new();
    for n in DRIVEN {
        let ov = &by_name[n];
        let parts = if ov.frame { registers::ALL } else { registers::parse(&ov.keeps_registers) };
        kept.insert(n, (registers::part_bits(parts >> 3 & 7) as i64, registers::part_bits(parts >> 6 & 7) as i64));
    }
    let mut own: Vec<(&str, Snip)> = Vec::new();
    for (n, va) in DRIVEN.iter().zip(&vas) {
        let s = copy_snippet(EXE, *va, &core.infos[va], &format!("HP_{n}"), "O").share();
        core.hand_written.insert(s.name.clone(), format!("civ3_tested_{n}"));
        own.push((n, s));
    }
    let hand: HashMap<&str, String> = own.iter().map(|(n, s)| (*n, s.name.clone())).collect();
    let rec: HashMap<&str, String> = DRIVEN.iter().zip(&vas).map(|(n, va)| (*n, core.root_copy(*va).name.clone())).collect();
    let sides = [
        ("hand-written", driver("HEAP_drive_hand_written", &hand, &kept).share(), own.iter().map(|o| o.1.clone()).collect::<Vec<_>>()),
        ("recompiled", driver("HEAP_drive_recompiled", &rec, &kept).share(), Vec::new()),
    ];
    let deps = core.closure_copies(&p.closure, &vas);
    // The states' seed, which their kept Unicorn results are of.
    let mut rng = Random::from_str("heap:gog");
    let edge = edge_cases(&mut rng, &at);
    let random: Vec<Case> = (0..RANDOM_STATES).map(|_| random_case(&mut rng, &at)).collect();
    let at = Arc::new(at);
    let groups = [("edge cases", Arc::new(edge)), ("random", Arc::new(random))];
    let mut tests = Vec::new();
    for (desc, cases) in &groups {
        for (who, drv, extra) in &sides {
            let ret = format!("R_HEAP_{}", tests.len());
            let mut lines = lines!["popfd"];
            lines.extend(t::save_esp(true));
            lines.push(format!("call {}", drv.name));
            lines.push(format!("{ret}:"));
            lines.extend(t::restore_esp(true));
            lines.push("ret".to_owned());
            let mut d = vec![drv.clone()];
            d.extend(extra.iter().cloned());
            d.extend(deps.iter().cloned());
            d.extend(p.stub_of.iter().map(|(_, s)| s.clone()));
            d.extend(helpers.iter().cloned());
            d.push(handler.clone());
            let snip = Snippet::with_deps(lines, d).share();
            let nstates = cases.len();
            let (cases, at, handler2) = (cases.clone(), at.clone(), handler.clone());
            let make: IndexedCon = Arc::new(move |_rng, st, index| {
                setup(st, &cases[index], &at, handler2.entry());
                Ok(())
            });
            let maker = Arc::new(StateGen { cons: vec![init.clone(), slots.clone()], x87: None, df: false, indexed: vec![make] });
            let mut test = Test::new(snip, "overrides", "heap", format!("{who} {desc}"), maker);
            test.opts = OPT_FUNC | OPT_NO_DEMAND;
            test.nstates = nstates;
            test.ret_label = ret;
            test.functions = p.copied.iter().map(|f| (EXE, *f as u32)).collect();
            test.state_key = format!("overrides:heap:{desc}");
            test.dead = Some((STACKS, STACK_TOP));
            test.keeps = Some(core.keeps.clone());
            test.big = true;
            test.limits = Some(LIMITS);
            tests.push(test);
        }
    }
    tests
}
