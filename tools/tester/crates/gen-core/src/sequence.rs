//! The call sequence over the stdio world (gen_overrides.SEQUENCE and
//! sequence_tests): the hand-written functions it calls, by name, with the kinds
//! of their arguments. A stream is mostly one that an fopen before it returned, and
//! a handle that one's _file; the others are as in make_args. The functions
//! overrides.toml does not list as hand-written are left out.

use crate::generate::{Gen, Waited};
use crate::kinds::parse_kind;
use crate::make_args::{make_args, numeric, NumericFns, Spec};
use civ3_gen::args::Kind;
use civ3_gen::gen_funcs::{copy_snippet, globals_init};
use civ3_gen::harness::*;
use civ3_gen::layout::Layout;
use civ3_gen::lines;
use civ3_gen::pyrandom::Random;
use civ3_gen::state::State;
use civ3_gen::templates as t;
use civ3_gen_stubs::consts::{FNV_BASIS, FNV_PRIME, TLS};
use civ3_gen_stubs::guest::g;
use civ3_gen_world::files;
use civ3_gen_world::objects::{self, FOPEN_MODES};
use std::sync::{Arc, OnceLock};

const SEQUENCE: [(&str, &[&str]); 17] = [
    ("fopen", &["path", "fopen-mode"]),
    ("fclose", &["stream"]),
    ("fread", &["io-buffer", "io-size", "io-elements", "stream"]),
    ("fwrite", &["io-buffer", "io-size", "io-elements", "stream"]),
    ("fseek", &["stream", "file-offset", "seek-origin"]),
    ("ftell", &["stream"]),
    ("remove", &["path"]),
    ("_access", &["path", "enum:8"]),
    ("_read", &["fh", "io-buffer", "io-count"]),
    ("_write", &["fh", "io-buffer", "io-count"]),
    ("_lseek", &["fh", "file-offset", "seek-origin"]),
    ("rewind", &["stream"]),
    ("fgets", &["io-buffer", "io-count", "stream"]),
    ("fflush", &["flush-stream"]),
    ("_chmod", &["path", "pmode"]),
    ("_mkdir", &["path"]),
    ("rename", &["path", "path"]),
];
// How often each is called, relative to the others.
fn weight(f: &str) -> f64 {
    match f {
        "fopen" => 6.0,
        "fclose" => 2.0,
        "fread" | "fwrite" => 8.0,
        "fseek" => 6.0,
        "ftell" => 3.0,
        "fgets" => 4.0,
        _ => 1.0,
    }
}
// Where the driver finds its operations (SEQ_OP dwords each: the function's index
// and its arguments), their number, and the results of those run.
pub const SEQ_OPS: i64 = DATA + 0x60;
pub const SEQ_COUNT: i64 = DATA + 0x64;
pub const SEQ_SLOTS: i64 = DATA + 0x68;
const SEQ_ARGS: i64 = 7;
const SEQ_MAX: i64 = 32;
const SEQ_OP: i64 = 1 + SEQ_ARGS;
// An argument that is the result of operation k (TAG_RESULT | k), or the _file of
// the stream it returned (TAG_FILE | k); an operation whose argument is such a null
// stream is skipped, with -1 as its result.
const TAG_RESULT: i64 = 0xF5F5F500;
const TAG_FILE: i64 = 0xF6F6F600;
// The heap of a sequence, and the fopens a sequence makes at most, whose buffers,
// FILEs and handle blocks it holds (the stub's heap reuses no block, and one that
// starts again at its start would overwrite the handles' table under the streams
// still open, which the game's heap never does).
const SEQ_HEAP: i64 = 0x4000;
const SEQ_FOPENS: i64 = 3;
const SEQ_IO: i64 = 0x2000; // the buffer that the reads and writes use
const SEQ_STATES: usize = 384;
// The modes the call sequence's fopens mostly take.
const SEQ_MODES: [&[u8]; 14] = [b"r", b"rb", b"w", b"wb", b"a", b"ab", b"r+", b"r+b", b"w+", b"w+b", b"a+", b"a+b", b"rt", b"wt"];

/// The driver of a call sequence, at label `name`: it runs the operations at SEQ_OPS,
/// calling targets[i] for function i (through SLOT_CALL, which the hand-written
/// functions' variant redirects) with its arguments (TAG_RESULT and TAG_FILE
/// resolved), keeps each result in SEQ_SLOTS, and notes each call (SEQ_note): the
/// operation's index, the result, errno and _doserrno of the thread's data block, and
/// a hash of the streams (_iob), the first block of the handle table and the file
/// system, so that a difference shows at the call that makes it. It returns the
/// number of operations.
fn sequence_driver(name: &str, targets: &[String], places: &civ3_gen_world::cx::Places) -> Snippet {
    let mut dispatch: Vec<String> = Vec::new();
    for (i, t) in targets.iter().enumerate() {
        dispatch.extend(lines![
            format!("cmp eax, {i}"),
            format!("jne {}f", 100 + i),
            format!("mov dword ptr [{}], offset {t}", hb(SLOT_CALL)),
            format!("call dword ptr [{}]", hb(SLOT_CALL)),
            "jmp 15f",
            format!("{}:", 100 + i),
        ]);
    }
    let mut hashes: Vec<String> = Vec::new();
    for (addr, n) in [
        (format!("{:#x}", places["_iob"]), civ3_gen_stubs::files_stubs::IOB_ENTRIES * civ3_gen_stubs::files_stubs::FILE_STRUCT),
        (format!("dword ptr [{:#x}]", places["__pioinfo"]), civ3_gen_stubs::files_stubs::IOINFO_SIZE * civ3_gen_stubs::files_stubs::IOINFO_BLOCK),
        (format!("dword ptr [{:#x}]", civ3_gen_stubs::files_stubs::FS_PTR), civ3_gen_stubs::files_stubs::FS_SIZE),
    ] {
        hashes.extend(lines!["push edx", format!("push {n:#x}"), format!("mov ecx, {addr}"), "push ecx", "call SEQ_hash", "add esp, 12", "mov edx, eax"]);
    }
    let mut out = lines![
        format!("{name}:"),
        "push ebx",
        "push esi",
        "push edi",
        "push ebp",
        format!("mov esi, dword ptr [{SEQ_OPS:#x}]"),
        "xor ebp, ebp",
        "10:",
        format!("cmp ebp, dword ptr [{SEQ_COUNT:#x}]"),
        "jae 19f",
        "xor ebx, ebx",
        format!("mov ecx, {SEQ_ARGS}"),
        "11:",
        "mov eax, dword ptr [esi+ecx*4]",
        "mov edx, eax",
        "and edx, 0xFFFFFF00",
        format!("cmp edx, {TAG_RESULT:#x}"),
        "jne 12f",
        "movzx eax, al",
        format!("mov edx, dword ptr [{SEQ_SLOTS:#x}]"),
        "mov eax, dword ptr [edx+eax*4]",
        "test eax, eax",
        "jnz 13f",
        "inc ebx",
        "jmp 13f",
        "12:",
        format!("cmp edx, {TAG_FILE:#x}"),
        "jne 13f",
        "movzx eax, al",
        format!("mov edx, dword ptr [{SEQ_SLOTS:#x}]"),
        "mov eax, dword ptr [edx+eax*4]",
        "test eax, eax",
        "jz 14f",
        "mov eax, dword ptr [eax+0x10]",
        "jmp 13f",
        "14:",
        "inc ebx",
        "13:",
        "push eax",
        "dec ecx",
        "jnz 11b",
        "or eax, -1",
        "test ebx, ebx",
        "jnz 15f",
        "mov eax, dword ptr [esi]",
    ];
    out.extend(dispatch);
    out.extend(lines![
        "15:",
        format!("add esp, {}", 4 * SEQ_ARGS),
        format!("mov edx, dword ptr [{SEQ_SLOTS:#x}]"),
        "mov dword ptr [edx+ebp*4], eax",
        "xor ebx, ebx",
        "xor edi, edi",
        format!("mov ecx, dword ptr [{TLS:#x}]"),
        "test ecx, ecx",
        "jz 16f",
        "mov ebx, dword ptr [ecx+8]",
        "mov edi, dword ptr [ecx+12]",
        "16:",
        "push eax",
        format!("mov edx, {FNV_BASIS:#x}"),
    ]);
    out.extend(hashes);
    out.extend(lines![
        "pop eax",
        "push edx",
        "push edi",
        "push ebx",
        "push eax",
        "push ebp",
        "call SEQ_note",
        "add esp, 20",
        format!("add esi, {}", 4 * SEQ_OP),
        "inc ebp",
        "jmp 10b",
        "19:",
        "mov eax, ebp",
        "pop ebp",
        "pop edi",
        "pop esi",
        "pop ebx",
        "ret",
    ]);
    Snippet::named(out, name)
}

/// Whether a stream fopen opened with `mode` reads (`use_` 'r') or writes ('w'): "+"
/// both, else "r" reads and "w" and "a" write.
fn allows(mode: Option<&[u8]>, use_: u8) -> bool {
    let Some(mode) = mode else { return false };
    if mode.contains(&b'+') {
        return true;
    }
    // Python: mode[:1] == (b"r" if use == "r" else mode[:1] if mode[:1] in b"wa" else b"?").
    let c = mode[0];
    if use_ == b'r' { c == b'r' } else { c == b'w' || c == b'a' }
}

/// How a stream's call uses its buffer: reads, writes, or neither (a seek or an
/// fflush, after which either may follow). Outer None: no entry of STREAM_IO.
fn stream_io(f: &str) -> Option<Option<u8>> {
    match f {
        "fread" | "fgets" => Some(Some(b'r')),
        "fwrite" => Some(Some(b'w')),
        "fseek" | "rewind" => Some(None),
        _ => None,
    }
}

type Last = Vec<(i64, Option<u8>)>;

fn last_get(last: &Last, key: i64) -> Option<Option<u8>> {
    last.iter().find(|(k, _)| *k == key).map(|(_, v)| *v)
}

fn last_set(last: &mut Last, key: i64, v: Option<u8>) {
    match last.iter_mut().find(|(k, _)| *k == key) {
        Some(e) => e.1 = v,
        None => last.push((key, v)),
    }
}

/// A random call sequence of the functions `names` (indices into the driver's
/// targets) over the world `w`, written to SEQ_OPS.
fn sequence_ops(rng: &mut Random, lay: &mut Layout, st: &mut State, w: &mut files::World, names: &[&str], kinds: &[Vec<Kind>], fns: &NumericFns) -> GenResult {
    let n = rng.randrange(6, SEQ_MAX);
    let io = lay.place(rng, SEQ_IO + 0x400, 0)?;
    let bytes = files::text_bytes(rng, (SEQ_IO + 0x400) as usize);
    st.write(io, &bytes);
    let weights: Vec<f64> = names.iter().map(|f| weight(f)).collect();
    let indices: Vec<usize> = (0..names.len()).collect();
    let fopen_at = names.iter().position(|f| *f == "fopen");
    let rewind_at = names.iter().position(|f| *f == "rewind");
    // The operations that are fopen's.
    let mut opened: Vec<i64> = Vec::new();
    let mut fopens = 0;
    // Whether each stream (by its fopen's operation) last wrote or read through its
    // buffer: C wants an fflush or a seek between a write and a read, and a seek
    // between a read and a write (the game's files are read or written, never both
    // without one), without which the buffer's bytes past what it held are read.
    let mut last: Last = Vec::new();
    let mut ops: Vec<u8> = Vec::with_capacity(n as usize * SEQ_OP as usize * 4);
    // The world's streams in use that the sequence has not closed (a closed one is
    // free for an fopen to take), and that have their buffers: the fopens' buffers
    // take the heap (SEQ_HEAP), as they do in a game, where the heap has room for as
    // many as are open.
    let mut live: Vec<i64> = w.streams.iter().copied().filter(|s| !w.unbuffered.contains(s)).collect();
    // The modes of the fopens that took one of SEQ_MODES, by operation.
    let mut modes: Vec<(i64, &'static [u8])> = Vec::new();
    for i in 0..n {
        let mut f = match fopen_at {
            Some(at) if i < 2 || opened.is_empty() && rng.random() < 0.5 => at,
            _ => rng.choices_weighted(&indices, &weights, 1)[0],
        };
        if names[f] == "fopen" && fopens >= SEQ_FOPENS {
            let others: Vec<f64> = names.iter().zip(weights.iter()).map(|(n, wt)| if *n == "fopen" { 0.0 } else { *wt }).collect();
            f = rng.choices_weighted(&indices, &others, 1)[0];
        }
        fopens += (names[f] == "fopen") as i64;
        let mut vals: Vec<i64> = Vec::with_capacity(8);
        // The loop goes through the kinds of the function chosen first, even where a
        // rewind takes its place below.
        let started = f;
        for k in &kinds[started] {
            let v: i64;
            if names[f] == "fopen" && matches!(k.base, "path" | "fopen-mode") && rng.random() < 0.8 {
                // Mostly an fopen that works, so that the stream functions have
                // streams to work on.
                let edge = if k.base == "fopen-mode" {
                    let mode = rng.choice(&SEQ_MODES);
                    modes.retain(|(o, _)| *o != i);
                    modes.push((i, mode));
                    FOPEN_MODES.iter().position(|m| *m == mode).unwrap() as i64
                } else {
                    0
                };
                v = objects::world_value(rng, lay, st, w, k.base, Some(edge as usize))?.int();
            } else if k.base == "stream" {
                // An fopen's stream that its mode lets the call read or write (the
                // game reads only what it opened for reading and writes what it opened
                // for writing), or one of the world's streams in use, which no fopen
                // takes: an idle one an fopen can make its own, which the sequence then
                // reaches as the fopen's (and the calls on it wait for the seek C asks
                // for between a read and a write).
                let io = stream_io(names[f]).flatten();
                let fit: Vec<i64> = opened
                    .iter()
                    .copied()
                    .filter(|o| match io {
                        Some(u) => allows(modes.iter().find(|(m, _)| m == o).map(|(_, x)| *x), u),
                        None => true,
                    })
                    .collect();
                let mut x = if !fit.is_empty() && rng.random() < 0.85 {
                    TAG_RESULT | rng.choice(&fit)
                } else if !live.is_empty() {
                    rng.choice(&live)
                } else {
                    objects::world_value(rng, lay, st, w, "stream", None)?.int()
                };
                let tagged = |x: i64| (x & !0xFF & M32) == TAG_RESULT;
                // A read of one of the world's streams, one that reads (its streams that
                // last wrote ask for a seek first, as above).
                if io == Some(b'r') && !tagged(x) && !w.read_streams.is_empty() && w.streams.contains(&x) && !w.read_streams.contains(&x) {
                    let pool: Vec<i64> = w.read_streams.iter().copied().filter(|s| live.contains(s)).collect();
                    x = if pool.is_empty() { rng.choice(&w.read_streams) } else { rng.choice(&pool) };
                }
                // A write to one that does not read, as C asks for a seek between a
                // read and a write, which the world's streams in the middle of a read
                // have had none of.
                if io == Some(b'w') && !tagged(x) && w.read_streams.contains(&x) {
                    let writers: Vec<i64> = live.iter().copied().filter(|s| !w.read_streams.contains(s)).collect();
                    if !writers.is_empty() {
                        x = rng.choice(&writers);
                    } else if !opened.is_empty() {
                        x = TAG_RESULT | rng.choice(&opened);
                    }
                }
                // The world's streams too, which last read where they are reading
                // (read_streams) and else wrote.
                let key = if tagged(x) {
                    Some(x & 0xFF)
                } else if w.streams.contains(&x) {
                    Some(x)
                } else {
                    None
                };
                if let Some(key) = key {
                    let mut use_ = stream_io(names[f]);
                    let default = if key == x & 0xFF {
                        None
                    } else if w.read_streams.contains(&x) {
                        Some(b'r')
                    } else {
                        Some(b'w')
                    };
                    let was = last_get(&last, key).unwrap_or(default);
                    if let Some(Some(u)) = use_ {
                        if was.is_some() && was != Some(u) {
                            if let Some(at) = rewind_at {
                                // The seek C asks for between them, in its place (the stream
                                // is each such call's last argument).
                                f = at;
                                vals.clear();
                                use_ = Some(None);
                            }
                        }
                    }
                    if let Some(u) = use_ {
                        last_set(&mut last, key, u);
                    }
                }
                v = x;
            } else if k.base == "flush-stream" {
                let x = if !opened.is_empty() && rng.random() < 0.85 {
                    TAG_RESULT | rng.choice(&opened)
                } else if !live.is_empty() {
                    rng.choice(&live)
                } else {
                    objects::world_value(rng, lay, st, w, "stream", None)?.int()
                };
                if (x & !0xFF & M32) == TAG_RESULT {
                    last_set(&mut last, x & 0xFF, None);
                } else {
                    last_set(&mut last, x, None);
                }
                v = x;
            } else if k.base == "fh" {
                v = if !opened.is_empty() && rng.random() < 0.7 {
                    TAG_FILE | rng.choice(&opened)
                } else {
                    objects::world_value(rng, lay, st, w, "fh", None)?.int()
                };
            } else if crate::kinds::world_turns(k.base).is_some() {
                v = objects::world_value(rng, lay, st, w, k.base, None)?.int();
            } else if k.base == "io-buffer" {
                v = io + rng.randrange_to(0x400);
            } else {
                let mut x = numeric(rng, k, fns);
                if matches!(k.base, "io-size" | "io-elements") && rng.random() < 0.7 {
                    x = if k.base == "io-size" { rng.choice(&[1, 4, 0x10]) } else { rng.randrange_to(0x40) };
                }
                if matches!(x & 0xFFFFFF00, TAG_RESULT | TAG_FILE) {
                    x = 0;
                }
                v = x;
            }
            vals.push(v & M32);
        }
        // No more bytes than the buffer has (SEQ_IO past its place), as the game's
        // callers pass their buffers' sizes.
        let now = &kinds[f][..vals.len().min(kinds[f].len())];
        let at = |b: &str| now.iter().position(|k| k.base == b);
        if let Some(c) = at("io-count") {
            if vals[c] > SEQ_IO {
                vals[c] = rng.randrange_to(SEQ_IO + 1);
            }
        }
        if let (Some(size), Some(count)) = (at("io-size"), at("io-elements")) {
            if vals[size] * vals[count] > SEQ_IO {
                vals[count] = SEQ_IO / vals[size];
            }
        }
        if names[f] == "fopen" {
            opened.push(i);
        }
        if names[f] == "fclose" && !vals.is_empty() {
            if let Some(p) = live.iter().position(|s| *s == vals[0]) {
                live.remove(p);
            }
            // A closed stream is no more used (its FILE may be the next fopen's).
            if vals[0] & !0xFF == TAG_RESULT {
                if let Some(p) = opened.iter().position(|o| *o == vals[0] & 0xFF) {
                    opened.remove(p);
                    last.retain(|(k, _)| *k != vals[0] & 0xFF);
                }
            }
        }
        ops.extend_from_slice(&(f as u32).to_le_bytes());
        for v in &vals {
            ops.extend_from_slice(&(*v as u32).to_le_bytes());
        }
        for _ in vals.len()..SEQ_ARGS as usize {
            ops.extend_from_slice(&(rng.getrandbits(32) as u32).to_le_bytes());
        }
    }
    let at = lay.place(rng, ops.len() as i64, 0)?;
    st.write(at, &ops);
    let slots = lay.place(rng, 4 * SEQ_MAX, 0)?;
    st.write32(SEQ_OPS, at);
    st.write32(SEQ_COUNT, n);
    st.write32(SEQ_SLOTS, slots);
    Ok(())
}

/// The call sequence's two tests, of the recompiled functions and of the hand-written
/// ones (its variant), against the same runs of the originals, if overrides.toml lists
/// any of its functions as hand-written.
pub fn sequence_tests(core: &mut Gen) -> Result<Vec<Test>, Waited> {
    let seq: Vec<(&'static str, i64)> = SEQUENCE.iter().filter_map(|(n, _)| core.hand_written_entry(n).map(|va| (*n, va))).collect();
    if seq.is_empty() {
        return Ok(Vec::new());
    }
    let vas: Vec<i64> = seq.iter().map(|s| s.1).collect();
    let p = core.prepare(&vas, "sequence", &[], &[])?;
    assert!(!p.copied.iter().any(|f| core.infos[f].has_x87), "the call sequence's functions use the x87, which its tests do not set up");
    let init = core.init_of(&p.copied);
    let slots = core.slots_of(&p);
    let note = core.guest("SEQ_note", &g(5, lines!["ret"]));
    let hash_body = lines![
        "mov eax, dword ptr [esp+12]",
        "mov ecx, dword ptr [esp+4]",
        "mov edx, dword ptr [esp+8]",
        "test ecx, ecx",
        "jz 21f",
        "20:",
        "test edx, edx",
        "jz 21f",
        "xor al, byte ptr [ecx]",
        format!("imul eax, eax, {FNV_PRIME:#x}"),
        "inc ecx",
        "dec edx",
        "jmp 20b",
        "21:",
        "ret",
    ];
    let hashing = core.guest("SEQ_hash", &g(3, hash_body).unrecorded());
    let names: Vec<&'static str> = seq.iter().map(|s| s.0).collect();
    static KINDS: OnceLock<Vec<(&'static str, Vec<Kind>)>> = OnceLock::new();
    let (reg, tables) = (core.reg, core.tables);
    let all = KINDS.get_or_init(|| SEQUENCE.iter().map(|(n, ks)| (*n, ks.iter().map(|k| parse_kind(reg, tables, k).unwrap()).collect())).collect());
    let kinds: Vec<Vec<Kind>> = names.iter().map(|n| all.iter().find(|(m, _)| m == n).unwrap().1.clone()).collect();
    let fns = Arc::new(core.numeric_fns());
    let mut spec = Spec::new(Vec::new(), core.globals_at.clone());
    spec.thread = true;
    spec.recorded = true;
    spec.files = true;
    spec.heap_size = SEQ_HEAP;
    let names2 = names.clone();
    spec.then = Some(Arc::new(move |rng, lay, st, _index, w| sequence_ops(rng, lay, st, w.unwrap(), &names2, &kinds, &fns)));
    let (args, _) = make_args(core.reg, spec);
    let mut own = Vec::new();
    for (n, va) in &seq {
        let h = copy_snippet(core.exe(), *va, &core.infos[va], &format!("S_{n}"), "O").share();
        core.hand_written.insert(h.name.clone(), format!("civ3_tested_{n}"));
        own.push(h);
    }
    let originals: Vec<Snip> = vas.iter().map(|va| core.copies[va].clone()).collect();
    let targets: Vec<String> = originals.iter().map(|o| o.name.clone()).collect();
    let driver = sequence_driver("SEQ_driver", &targets, &core.globals_at).share();
    let ret = format!("R_{}", driver.name);
    let mut lines = lines!["popfd"];
    lines.extend(t::save_esp(true));
    lines.push(format!("call {}", driver.name));
    lines.push(format!("{ret}:"));
    lines.extend(t::restore_esp(true));
    lines.push("ret".to_owned());
    let mut deps = vec![driver];
    deps.extend(own.iter().cloned());
    deps.extend(p.closure.iter().map(|f| core.copies[f].clone()));
    deps.extend(p.stub_of.iter().map(|(_, s)| s.clone()));
    deps.push(note);
    deps.push(hashing);
    let snip = Snippet::with_deps(lines, deps).share();
    let maker = Arc::new(StateGen { cons: vec![globals_init(init), crate::generate::import_slots(slots)], x87: None, df: false, indexed: vec![args] });
    let at = names.join(", ");
    let mut test = Test::new(snip, "overrides", "sequence", format!("recompiled {at}"), maker);
    test.masks = crate::generate::popup_masks();
    test.gpr_masks = [(ECX as i64, 0), (EDX as i64, 0)].into_iter().collect();
    test.opts = OPT_FUNC | OPT_NO_DEMAND;
    test.nstates = SEQ_STATES;
    test.ret_label = ret;
    test.functions = p.copied.iter().map(|f| (core.exe(), *f as u32)).collect();
    test.state_key = "overrides:sequence".to_owned();
    test.dead = Some((STACK, ESP0 - t::ESP_SHIFT + 4));
    let mut variant = test.clone();
    variant.desc = format!("hand-written {at}");
    variant.variant_of = Some(1);
    variant.redirect = originals.into_iter().zip(own).collect();
    Ok(vec![variant, test])
}
