//! `Guest`: a guest function that the tester maps for the rest of the
//! process, an import stub, a game function's stub or a callback, and the code each
//! one's call runs before its body.

use std::collections::HashMap;
use std::sync::LazyLock;

use civ3_gen::harness::{con, Con, Snip, Snippet, CODE_BASE, DEEP_STACK, STACK, STACK_SIZE};
use civ3_gen::known::crc32;

use crate::answers::{self, Returns};
use crate::consts::*;
use crate::marks::heap;

/// Each call is recorded (record()), then `body` runs. A body line with `{name}` holds
/// a game global's place, which the caller formats in once it knows the places.
#[derive(Clone, Debug, PartialEq)]
pub struct Guest {
    /// Stack arguments recorded.
    pub nargs: i64,
    pub body: Vec<String>,
    /// thiscall: ecx is recorded too.
    pub this: bool,
    /// The callbacks whose labels (C_<name>) the body uses.
    pub callbacks: Vec<String>,
    /// Whether each call is recorded.
    pub recorded: bool,
    /// Whether it stands for a game function, whose frames or its callees' later code
    /// may read (kept.toml): where it does, the call log also has the esp it is called
    /// with (`depth`), which those frames are below, and the callee-saved registers it
    /// saves there (`saves`), which prepare() works out (frame::Exposure).
    pub game: bool,
    pub depth: bool,
    pub saves: Vec<String>,
    /// The stack arguments recorded by their low byte: a flag the function reads as a
    /// byte, whose caller leaves what it likes above it.
    pub bytes: Vec<i64>,
    /// The stack arguments recorded as 0: what the function never reads, so that a caller
    /// may pass anything there (gamespy_peer_connect's nick error callback).
    pub unread: Vec<i64>,
    /// The stack arguments recorded as 0 where the byte of another (a flag) is set: what the
    /// function reads only without the flag (game_start_players' custom leader, which a hotseat
    /// game's start never reads, civ3/game/game_start.cpp).
    pub unread_if: Option<(i64, Vec<i64>)>,
    /// What a game function's stub answers, as the real function can return it
    /// (answers), checked at its returns; None for one whose callers read no result.
    pub returns: Option<Returns>,
}

/// `Guest(nargs, body)`.
pub fn g(nargs: i64, body: Vec<String>) -> Guest {
    Guest {
        nargs,
        body,
        this: false,
        callbacks: Vec::new(),
        recorded: true,
        game: false,
        depth: false,
        saves: Vec::new(),
        bytes: Vec::new(),
        unread: Vec::new(),
        unread_if: None,
        returns: None,
    }
}

impl Guest {
    pub fn this(mut self) -> Guest {
        self.this = true;
        self
    }

    pub fn this_if(mut self, this: bool) -> Guest {
        self.this = this;
        self
    }

    pub fn game(mut self) -> Guest {
        self.game = true;
        self
    }

    pub fn unrecorded(mut self) -> Guest {
        self.recorded = false;
        self
    }

    pub fn recorded_if(mut self, recorded: bool) -> Guest {
        self.recorded = recorded;
        self
    }

    pub fn callbacks(mut self, names: &[&str]) -> Guest {
        self.callbacks = l(names);
        self
    }

    pub fn bytes(mut self, at: &[i64]) -> Guest {
        self.bytes = at.to_vec();
        self
    }

    pub fn unread(mut self, at: &[i64]) -> Guest {
        self.unread = at.to_vec();
        self
    }

    pub fn unread_if(mut self, flag: i64, at: &[i64]) -> Guest {
        self.unread_if = Some((flag, at.to_vec()));
        self
    }
    pub fn returns(mut self, r: Returns) -> Guest {
        self.returns = Some(r);
        self
    }
}

/// Lines from what the tables write them as.
pub fn l(lines: &[&str]) -> Vec<String> {
    lines.iter().map(|s| s.to_string()).collect()
}

/// `RESULT + lines`, most stubs' body.
pub fn rl(lines: &[&str]) -> Vec<String> {
    let mut out = Vec::with_capacity(RESULT.len() + lines.len());
    out.extend_from_slice(&RESULT);
    out.extend(lines.iter().map(|s| s.to_string()));
    out
}

/// A body that ends the state as exit's stub does: its load from EXIT faults on both
/// sides, after the call is logged (crates/engine/src/driver.rs, `EXIT`).
pub fn ends_state() -> Vec<String> {
    l(&[&format!("mov eax, dword ptr [{EXIT:#x}]"), "ret"])
}

/// Lists of lines, one after another.
pub fn cat(parts: &[&[String]]) -> Vec<String> {
    parts.concat()
}

/// `"ret {pops}"`, or a plain `ret` for none.
pub fn ret_n(pops: i64) -> String {
    if pops != 0 { format!("ret {pops}") } else { "ret".to_string() }
}

// The next result from the queue in eax; the queue wraps around, so that a function
// called more often than it has results (qsort's comparator) still gets results that
// both sides agree on.
pub static RESULT: LazyLock<Vec<String>> = LazyLock::new(|| {
    l(&[
        &format!("mov eax, dword ptr [{RESULTS:#x}]"), &format!("add dword ptr [{RESULTS:#x}], 4"), "push edx",
        &format!("mov edx, dword ptr [{RESULTS:#x}]"), &format!("cmp edx, dword ptr [{RESULTS_END:#x}]"), "jb 2f",
        &format!("mov edx, dword ptr [{RESULTS_START:#x}]"), &format!("mov dword ptr [{RESULTS:#x}], edx"), "2:",
        "pop edx", "mov eax, dword ptr [eax]",
    ])
});

/// Whether a guest's body takes a result from the queue (RESULT).
pub fn uses_result(body: &[String]) -> bool {
    body.windows(RESULT.len()).any(|w| w == RESULT.as_slice())
}

/// `g` answering `r`: a body that takes a result from the queue maps its answer into
/// the range before each of its returns (answers::fit), which keeps one in it, so that
/// what it makes of the queue's bits stays as it was; one that makes its answer
/// otherwise answers as it does, which its returns' checks hold to the range.
pub fn answering(mut g: Guest, r: Returns) -> Guest {
    if answers::has_labels(&g.body, &answers::FIT_LABELS) {
        panic!("a stub's body has one of the labels {:?}, which the range's code uses", answers::FIT_LABELS);
    }
    if uses_result(&g.body) && !r.pointer {
        let fitted = answers::fit(&r);
        let mut body = Vec::with_capacity(g.body.len() + fitted.len());
        for line in g.body {
            if answers::is_ret(&line) {
                body.extend_from_slice(&fitted);
            }
            body.push(line);
        }
        g.body = body;
    }
    g.returns = Some(r);
    g
}

/// A callback of the queue's results without a declared answer stands for any method of
/// its convention (thiscall1 in a vtable's slot), whose result the code calling it must
/// not read as more than a bool: a thiscall one answers 0 or 1 (a cdecl or stdcall one,
/// the C runtime's callbacks of its own tests, the queue's result), as a C++ bool, which
/// the callers that read al alone take (MSVC's bool is 0 or 1 in al); called from an
/// indirect call whose caller reads more of eax (the overrides test's ANSWER_SITES), it
/// faults, and the state fails: a slot whose result is read takes a callback of its own,
/// whose answer is the method's (answers::callback_returns). Its return address is that
/// of the call in the original's copy: the hand-written side's calls come from elsewhere,
/// so the fault is the original's alone.
pub fn generic_check(body: &[String], method: bool) -> Vec<String> {
    let mut out = l(&[
        "push eax", "push ecx", &format!("cmp dword ptr [{ANSWER_SITES_MARK:#x}], {ANSWER_SITES_MAGIC:#x}"), "jne 92f",
        &format!("mov ecx, dword ptr [{ANSWER_SITES:#x}]"), "mov eax, dword ptr [esp+8]",
        "90:", "cmp dword ptr [ecx], 0", "je 92f", "cmp dword ptr [ecx], eax", "je 93f", "add ecx, 8",
        "jmp 90b",
        "93:", "cmp dword ptr [ecx+4], 0", "jne 92f",
        &format!("sub eax, {CODE_BASE:#x}"), &format!("mov eax, dword ptr [eax+{ANSWER_FAULT:#x}]"),
        "92:", "pop ecx", "pop eax",
    ]);
    for line in body {
        if method && answers::is_ret(line) {
            out.push("and eax, 1".into());
        }
        out.push(line.clone());
    }
    out
}

/// The table of ANSWER_SITES: the return addresses, in the copies, of the indirect calls
/// of `copied` (function, its copy) whose callers read the result (`sites`, by function:
/// the return addresses' offsets from its entry, and whether the callers read al alone),
/// each with that flag, ended by 0.
pub fn answer_sites_table(name: &str, copied: &[(i64, Snip)], sites: &HashMap<i64, Vec<(i64, bool)>>) -> Snippet {
    // Its entry returns at once, as the lifter decodes from it: the table follows, which
    // it does not decode.
    let mut lines = vec![format!("{name}:"), "ret".to_string()];
    for (f, copy) in copied {
        for (off, al) in sites.get(f).map_or(&[][..], |s| &s[..]) {
            // A negative offset is a minus and its size.
            let sign = if *off < 0 { "-" } else { "" };
            lines.push(format!(".long {} + {sign}{:#x}, {}", copy.name, off.abs(), *al as i64));
        }
    }
    lines.push(".long 0".into());
    let mut table = Snippet::new(lines);
    table.name = name.to_string();
    table
}

/// The state's ANSWER_SITES and its mark.
pub fn answer_sites_init(table: Snip) -> Con {
    con(move |_rng, st| {
        st.write_le(ANSWER_SITES, table.entry() + 1, 4);
        st.write_le(ANSWER_SITES_MARK, ANSWER_SITES_MAGIC, 4);
    })
}

/// The parts of eax, ecx and edx as register names.
fn register_names(parts: i64) -> Vec<String> {
    let mut out = Vec::new();
    for (k, r) in ["eax", "ecx", "edx"].iter().enumerate() {
        let p = parts >> (3 * k) & 7;
        if p == 7 {
            out.push(r.to_string());
            continue;
        }
        if p & 3 == 3 {
            out.push(r[1..].to_string());
        } else {
            if p & 1 != 0 {
                out.push(format!("{}l", &r[1..2]));
            }
            if p & 2 != 0 {
                out.push(format!("{}h", &r[1..2]));
            }
        }
        if p & 4 != 0 {
            out.push(format!("{r}[16:31]"));
        }
    }
    out
}

/// Why the stub `g` of the game function at `va` does not answer as the function does: its
/// callers read a result that it declares no range of. `read` is answer_reads: the parts
/// of eax that the callers are known to read, which the register analysis gives.
pub fn answer_problem(read: i64, va: i64, name: &str, g: &Guest) -> Option<String> {
    // A result has its low byte: reads of the bits above it alone are of what the function
    // leaves under a byte its caller writes (a merge).
    if read & 1 == 0 || g.returns.is_some() {
        return None;
    }
    Some(format!("{name} at {va:08x}, whose callers read {}, declares no range", register_names(read).join(", ")))
}

/// `load` into eax, with a stack address replaced by its offset in the popup of POPUP_ANCHOR
/// plus POPUP_ARGUMENT where it points into it and the popup's frame lives (it is not below
/// esp), else by heap::STACK_ARGUMENT (heap::stack_masked).
pub fn popup_anchored(load: &str) -> Vec<String> {
    let (lo, hi) = (DEEP_STACK, STACK + STACK_SIZE);
    let (lo2, hi2) = (heap::STACKS, heap::STACK_TOP);
    l(&[
        load, &format!("cmp eax, {lo:#x}"), "jb 44f", &format!("cmp eax, {hi:#x}"), "jb 45f", "44:",
        &format!("cmp eax, {lo2:#x}"), "jb 47f", &format!("cmp eax, {hi2:#x}"), "jae 47f", "45:",
        &format!("cmp dword ptr [{POPUP_ANCHOR:#x}], esp"), "jb 46f",
        &format!("sub eax, dword ptr [{POPUP_ANCHOR:#x}]"), &format!("cmp eax, {POPUP_SPAN:#x}"), "jae 46f",
        &format!("add eax, {POPUP_ARGUMENT:#x}"), "jmp 47f", "46:", &format!("mov eax, {:#x}", heap::STACK_ARGUMENT),
        "47:",
    ])
}

/// Code that appends a call of `g` to the call log: `tag`, then ecx if it is thiscall, then
/// its stack arguments (heap::STACK_ARGUMENT for a stack address, or its offset in a popup on
/// the stack, popup_anchored()), and where later code reads frames below it its esp and the
/// callee-saved registers it saves there (Guest.depth and saves). It keeps every register
/// but the flags.
pub fn record(tag: i64, g: &Guest) -> Vec<String> {
    let mut values = vec![vec![format!("mov eax, {tag:#x}")]];
    if g.this {
        values.push(popup_anchored("mov eax, ecx"));
    }
    // After the two pushes, the first argument is at esp + 12.
    for k in 0..g.nargs {
        let at = 12 + 4 * k;
        let unread_if = g.unread_if.as_ref().filter(|(_, at)| at.contains(&k)).map(|(flag, _)| 12 + 4 * flag);
        values.push(if g.unread.contains(&k) {
            vec!["xor eax, eax".to_string()]
        } else if let Some(flag_at) = unread_if {
            cat(&[
                &l(&["xor eax, eax", &format!("cmp byte ptr [esp+{flag_at}], 0"), "jne 49f"]),
                &popup_anchored(&format!("mov eax, dword ptr [esp+{at}]")),
                &l(&["49:"]),
            ])
        } else if g.bytes.contains(&k) {
            vec![format!("movzx eax, byte ptr [esp+{at}]")]
        } else {
            popup_anchored(&format!("mov eax, dword ptr [esp+{at}]"))
        });
    }
    if g.depth {
        values.push(vec!["lea eax, [esp+8]".to_string()]);
    }
    for r in &g.saves {
        values.push(vec![format!("mov eax, {r}")]);
    }
    let mut out = l(&["push eax", "push edx", &format!("inc dword ptr [{LOG_COUNT:#x}]")]);
    for v in values {
        out.extend(v);
        out.extend(l(&[
            &format!("mov edx, dword ptr [{LOG_HASH:#x}]"), "xor edx, eax", &format!("imul edx, edx, {FNV_PRIME:#x}"),
            &format!("mov dword ptr [{LOG_HASH:#x}], edx"), &format!("mov edx, dword ptr [{LOG_PTR:#x}]"),
            &format!("cmp edx, dword ptr [{LOG_END:#x}]"), "jae 1f", "mov dword ptr [edx], eax",
            &format!("add dword ptr [{LOG_PTR:#x}], 4"), "1:",
        ]));
    }
    out.extend(l(&["pop edx", "pop eax"]));
    out
}

/// `g` at label `name`; the CRC of `tag` (by default `name`) is its tag in the call log.
pub fn guest_snippet(name: &str, g: &Guest, tag: Option<&str>) -> Snippet {
    let mut lines = vec![format!("{name}:")];
    if g.recorded {
        lines.extend(record(crc32(tag.unwrap_or(name).as_bytes()) as i64, g));
    }
    let checked;
    let body: &[String] = match &g.returns {
        Some(r) => {
            checked = answers::checked(&g.body, r);
            &checked
        }
        None => &g.body,
    };
    lines.extend_from_slice(body);
    // Its traps (ud2) are its answers' checks (answers::check, generic_check).
    let answers = body.iter().any(|line| line == "ud2");
    let mut snippet = Snippet::new(lines);
    snippet.name = name.to_string();
    snippet.answers = answers;
    snippet
}
