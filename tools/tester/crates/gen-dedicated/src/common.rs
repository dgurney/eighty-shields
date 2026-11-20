//! What the dedicated tests share.

use civ3_gen::harness::{Keeps, Snip, Snippet, StateGen, Test, ESP0, OPT_FUNC, OPT_NO_DEMAND, STACK};
use civ3_gen::state::{State, M32};
use civ3_gen::templates as t;
use civ3_gen_config::overrides::Override;
use civ3_gen_config::registers;
use civ3_gen_core::generate::{Gen, Prepared};
use std::collections::HashMap;
use std::sync::Arc;

pub const EXE: &str = "Civ3Conquests.exe";
pub const FNV_PRIME: i64 = 0x01000193;

/// Bytes a state writes: its own, or a file of the installs, with the path that names it.
#[derive(Clone)]
pub enum Input {
    Bytes(Arc<[u8]>),
    File(Arc<str>, Arc<[u8]>),
}

impl Input {
    pub fn of(data: &[u8]) -> Input {
        Input::Bytes(Arc::from(data))
    }

    pub fn len(&self) -> usize {
        self.bytes().len()
    }

    pub fn bytes(&self) -> &[u8] {
        match self {
            Input::Bytes(b) | Input::File(_, b) => b,
        }
    }

    pub fn write(&self, st: &mut State, at: i64) {
        match self {
            Input::Bytes(b) => st.write_shared(at, b.clone()),
            Input::File(path, b) => st.write_file_shared(at, path, b.clone()),
        }
    }
}

/// The dwords as one write.
pub fn w32(st: &mut State, a: i64, vals: &[i64]) {
    for (k, v) in st.reserve(a, 4 * vals.len()).chunks_exact_mut(4).zip(vals) {
        k.copy_from_slice(&((*v & M32) as u32).to_le_bytes());
    }
}

/// Dwords of a script's operation, appended.
pub fn push32(out: &mut Vec<u8>, vals: &[i64]) {
    for v in vals {
        out.extend_from_slice(&((*v & M32) as u32).to_le_bytes());
    }
}

/// Code that leaves in eax an FNV-1a hash of `count` bytes (a register other than eax,
/// ecx and esi, which it clears) at `address`, by dwords and then bytes. It uses ecx and
/// esi.
pub fn hash_bytes(address: &str, count: &str) -> Vec<String> {
    vec![
        format!("mov esi, {address}"),
        format!("mov ecx, {count}"),
        "shr ecx, 2".to_owned(),
        "mov eax, 0x811C9DC5".to_owned(),
        "jz 2f".to_owned(),
        "1:".to_owned(),
        "xor eax, dword ptr [esi]".to_owned(),
        format!("imul eax, eax, {FNV_PRIME:#x}"),
        "add esi, 4".to_owned(),
        "dec ecx".to_owned(),
        "jnz 1b".to_owned(),
        "2:".to_owned(),
        format!("and {count}, 3"),
        "jz 4f".to_owned(),
        "3:".to_owned(),
        "xor al, byte ptr [esi]".to_owned(),
        format!("imul eax, eax, {FNV_PRIME:#x}"),
        "inc esi".to_owned(),
        format!("dec {count}"),
        "jnz 3b".to_owned(),
        "4:".to_owned(),
    ]
}

/// The driver's helper `<name>(address, bytes)`: an FNV-1a hash of the bytes.
pub fn hash_guest_body() -> Vec<String> {
    let mut out = vec!["push esi".to_owned(), "push ebx".to_owned(), "mov ebx, dword ptr [esp+16]".to_owned()];
    out.extend(hash_bytes("dword ptr [esp+12]", "ebx"));
    out.push("pop ebx".to_owned());
    out.push("pop esi".to_owned());
    out.push("ret".to_owned());
    out
}

/// The bits of eax, ecx and edx that a function leaves for its callers: all with `frame`,
/// else of eax its result (`returns`: none of it for none, al or ax), and of ecx and edx the
/// parts of its `keeps`.
pub fn kept_bits(ov: &Override) -> (i64, i64, i64) {
    if ov.frame {
        return (M32, M32, M32);
    }
    let eax = match ov.returns.as_str() {
        "none" | "st0" => 0,
        "al" => 0xFF,
        "ax" => 0xFFFF,
        _ => M32,
    };
    let parts = registers::parse(&ov.keeps_registers);
    (eax, registers::part_bits(parts >> 3 & 7) as i64, registers::part_bits(parts >> 6 & 7) as i64)
}

/// The `and`s of the registers a driver masks after a call.
pub fn mask_lines(out: &mut Vec<String>, kept: (i64, i64, i64)) {
    for (r, m) in [("eax", kept.0), ("ecx", kept.1), ("edx", kept.2)] {
        if m != M32 {
            out.push(format!("and {r}, {m:#x}"));
        }
    }
}

/// The overrides of a dedicated test, by name; it must list just `names`.
pub fn by_name(core: &Gen, test: &str, names: &[&str]) -> HashMap<String, Override> {
    let found: HashMap<String, Override> = core.game.items.iter().filter(|ov| ov.test == test).map(|ov| (ov.name.clone(), ov.clone())).collect();
    if !found.is_empty() {
        let same = found.len() == names.len() && names.iter().all(|n| found.contains_key(*n));
        assert!(same, "{test}: overrides.toml has test = \"{test}\" for {:?}, not {names:?}", found.keys());
    }
    found
}

/// A test's own snippet: it calls `target`, with its frame apart.
pub fn caller(target: &str, ret: &str, deps: Vec<Snip>) -> Snip {
    let mut lines = vec!["popfd".to_owned()];
    lines.extend(t::save_esp(true));
    lines.push(format!("call {target}"));
    lines.push(format!("{ret}:"));
    lines.extend(t::restore_esp(true));
    lines.push("ret".to_owned());
    Snippet::with_deps(lines, deps).share()
}

/// The fields that dcl, flc, text and pcx's tests have alike.
#[allow(clippy::too_many_arguments)]
pub fn dedicated_test(snip: Snip, group: &str, desc: String, gen_: Arc<StateGen>, nstates: usize, ret: String, p: &Prepared, state_key: String, keeps: &Keeps, limits: (i64, i64)) -> Test {
    let mut test = Test::new(snip, "overrides", group, desc, gen_);
    test.opts = OPT_FUNC | OPT_NO_DEMAND;
    test.nstates = nstates;
    test.ret_label = ret;
    test.functions = p.copied.iter().map(|f| (EXE, *f as u32)).collect();
    test.state_key = state_key;
    test.dead = Some((STACK, ESP0 - t::ESP_SHIFT + 4));
    test.keeps = Some(keeps.clone());
    test.big = true;
    test.limits = Some(limits);
    test
}

/// The initial data of each of `copied`, then what the copies' code takes the
/// address of (data_refs' immediates): the list's constructors inlined in its add take
/// their vbtables' addresses as immediates and read the virtual base's offset through them,
/// so a test wants the image's bytes of what an address taken points to.
pub fn init_with_taken(core: &Gen, p: &Prepared, more: &[(i64, Vec<u8>)]) -> Vec<(i64, Vec<u8>)> {
    use civ3_gen::harness::game_place;
    use civ3_gen::util::OrdMap;
    let mut init: OrdMap<i64, Vec<u8>> = OrdMap::default();
    for (a, d) in core.init_of(&p.copied) {
        init.insert(a, d);
    }
    for (a, d) in more {
        init.insert(*a, d.clone());
    }
    let img = &core.prog.img;
    for f in &p.copied {
        for b in &core.function(*f).blocks {
            for i in core.prog.block_insns(b) {
                if let (_, Some(a)) = civ3_gen_core::relocation::data_refs(img, i, &[]) {
                    init.insert(game_place(a), img.read(a, 8).to_vec());
                }
            }
        }
    }
    init.items
}

/// The generic stubs' thread, heap, call log and queue of results, which flc's and pcx's
/// worlds write alike.
pub fn generic_stubs(st: &mut State, heap: (i64, i64), news_left: i64, log: (i64, i64), queue: i64) {
    use civ3_gen_stubs::consts as g;
    for (a, v) in [
        (g::TLS, 0),
        (g::LAST_ERROR, 0),
        (g::THREAD_ID, 1),
        (g::HEAP, heap.0),
        (g::HEAP_START, heap.0),
        (g::HEAP_END, heap.1),
        (g::LAST_BLOCK, 0),
        (g::ALLOC_LEFT, news_left),
        (g::TLS_FAILS, 0),
        (g::POPUP_ANCHOR, 0),
        (g::LOG_COUNT, 0),
        (g::LOG_HASH, g::FNV_BASIS),
        (g::LOG_PTR, log.0),
        (g::LOG_END, log.0 + log.1),
        (g::RESULTS, queue),
        (g::RESULTS_START, queue),
        (g::RESULTS_END, queue + 0x40),
    ] {
        w32(st, a, &[v]);
    }
    st.write(queue, &[0; 0x40]);
}

/// The bytes as a quoted, escaped text, by which tests are named.
pub fn quoted_bytes(b: &[u8]) -> String {
    let quote = if b.contains(&b'\'') && !b.contains(&b'"') { '"' } else { '\'' };
    let mut out = format!("b{quote}");
    for c in b {
        match *c {
            b'\t' => out.push_str("\\t"),
            b'\n' => out.push_str("\\n"),
            b'\r' => out.push_str("\\r"),
            b'\\' => out.push_str("\\\\"),
            c if c as char == quote => {
                out.push('\\');
                out.push(quote);
            }
            c if (0x20..0x7F).contains(&c) => out.push(c as char),
            c => out.push_str(&format!("\\x{c:02x}")),
        }
    }
    out.push(quote);
    out
}
