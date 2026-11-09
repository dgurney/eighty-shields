//! Stack depth at each return, relative to the function's entry.
//!
//! A guest `ret` pops whatever return address is at esp. When that is not the
//! slot the caller's call pushed, the CPU returns somewhere else than the lifted
//! code's C++ return would: jgl's CRT `exp` helper pops its own return address
//! for huge arguments and so returns to its caller's caller. emit::analyze_returns
//! uses the depths found here to send such returns to the right running call
//! (rc::return_far).
//!
//! The depth is followed through pushes, pops, constant esp adjustments, frame
//! pointer setup and teardown, and calls whose callee pops a known number of
//! argument bytes. Anything else makes it unknown, and returns at an unknown
//! depth are taken to be ordinary. Every path is followed, so a ret reached at
//! more than one depth has all of them.

use crate::cfg::{Function, Kind, Program, full32, is_write_access, with_info};
use crate::pe::Import;
use crate::util::{FxMap, FxSet, OrdMap};
use iced_x86::{FlowControl as F, Instruction, Mnemonic as M, OpKind as OK, Register as R};
use std::collections::BTreeSet;

/// __chkstk starts with `push ecx; cmp eax, 1000h`.
const CHKSTK: [u8; 6] = [0x51, 0x3D, 0x00, 0x10, 0x00, 0x00];
const MAX_STATES: usize = 8;

pub type Depth = Option<i64>;

/// Bytes a push or pop moves esp by (segment registers take 4).
fn stack_bytes(i: &Instruction) -> i64 {
    match i.op0_kind() {
        OK::Register => {
            let r = i.op0_register();
            if r.is_segment_register() {
                4
            } else {
                r.size() as i64
            }
        }
        OK::Memory => i.memory_size().size() as i64,
        OK::Immediate16 | OK::Immediate8to16 => 2,
        _ => 4,
    }
}

pub fn signed32(v: u64) -> i64 {
    v as u32 as i32 as i64
}

/// The depths of a walk: each ret's by its address, and each tail jump's (address, target, depth).
pub type Walk = (OrdMap<u32, BTreeSet<Depth>>, FxSet<(u32, u32, i64)>);

pub struct StackDepths<'a> {
    pub prog: &'a Program,
    pops: FxMap<u32, Option<i64>>,
    /// Stack bytes of the imports a caller knows by name (the HLE's argument
    /// counts), which come before what their decorated names say.
    pub import_bytes: FxMap<String, i64>,
}

impl<'a> StackDepths<'a> {
    pub fn new(prog: &'a Program) -> Self {
        StackDepths {
            prog,
            pops: FxMap::default(),
            import_bytes: FxMap::default(),
        }
    }

    /// Argument bytes an import pops: known from a stdcall-decorated name.
    pub fn import_pops(imp: &Import) -> Option<i64> {
        let (_, digits) = imp.name.rsplit_once('@')?;
        if digits.is_empty() || !digits.bytes().all(|c| c.is_ascii_digit()) {
            return None;
        }
        digits.parse().ok()
    }

    /// Argument bytes a function's returns pop, if they all agree. What
    /// recursion finds depends on where it was first asked, as a function in
    /// a cycle counts as unknown while it is asked about.
    pub fn callee_pops(&mut self, va: u32) -> Option<i64> {
        if let Some(p) = self.pops.get(&va) {
            return *p;
        }
        self.pops.insert(va, None); // recursion
        let prog = self.prog;
        let f = prog.functions.get(&va)?;
        let mut ns: Vec<Option<i64>> = Vec::new();
        let add = |ns: &mut Vec<Option<i64>>, n: Option<i64>| {
            if !ns.contains(&n) {
                ns.push(n);
            }
        };
        for b in &f.blocks {
            match b.kind {
                Kind::Ret => {
                    let i = &b.last().i;
                    add(
                        &mut ns,
                        Some(if i.op_count() != 0 {
                            i.immediate(0) as i64
                        } else {
                            0
                        }),
                    );
                }
                Kind::Tail | Kind::Tailcc => {
                    let n = self.callee_pops(b.target.unwrap());
                    add(&mut ns, n);
                }
                _ => {}
            }
        }
        let result = if ns.len() == 1 { ns[0] } else { None };
        self.pops.insert(va, result);
        result
    }

    pub fn call_pops(&mut self, i: &Instruction) -> Option<i64> {
        if i.op0_kind() == OK::NearBranch32 {
            return self.callee_pops(i.near_branch_target() as u32);
        }
        if i.op0_kind() == OK::Memory && i.memory_base() == R::None && i.memory_index() == R::None {
            if let Some(imp) = self.prog.import_at(i.memory_displacement64()) {
                return match self.import_bytes.get(&imp.name) {
                    Some(n) => Some(*n),
                    None => Self::import_pops(imp),
                };
            }
        }
        None
    }

    pub fn is_chkstk_call(&self, i: &Instruction) -> bool {
        i.flow_control() == F::Call
            && i.op0_kind() == OK::NearBranch32
            && self
                .prog
                .img
                .read(i.near_branch_target(), CHKSTK.len() as u64)
                == CHKSTK
    }

    /// esp and ebp relative to the entry esp after `i` (None: unknown).
    pub fn step(&mut self, i: &Instruction, esp: Depth, ebp: Depth) -> (Depth, Depth) {
        let Some(sp) = esp else { return (None, ebp) };
        let mn = i.mnemonic();
        match mn {
            M::Push => return (Some(sp - stack_bytes(i)), ebp),
            M::Pop => {
                if i.op0_kind() == OK::Register && full32(i.op0_register()) == R::ESP {
                    return (None, ebp);
                }
                let nebp = if i.op0_kind() == OK::Register && full32(i.op0_register()) == R::EBP {
                    None
                } else {
                    ebp
                };
                return (Some(sp + stack_bytes(i)), nebp);
            }
            M::Pushfd => return (Some(sp - 4), ebp),
            M::Pushf => return (Some(sp - 2), ebp),
            M::Popfd => return (Some(sp + 4), ebp),
            M::Popf => return (Some(sp + 2), ebp),
            M::Pushad => return (Some(sp - 32), ebp),
            M::Popad => return (Some(sp + 32), None),
            M::Leave => return (ebp.map(|b| b + 4), None),
            M::Enter => {
                return (
                    Some(sp - 4 - (i.immediate(0) & 0xFFFF) as i64),
                    Some(sp - 4),
                );
            }
            _ => {}
        }
        if matches!(i.flow_control(), F::Call | F::IndirectCall) {
            let n = self.call_pops(i);
            return (n.map(|n| sp + n), ebp);
        }
        let (writes_ebp, writes_esp) = with_info(i, |info| {
            let written = |r: R| {
                info.used_registers()
                    .iter()
                    .any(|u| is_write_access(u.access()) && full32(u.register()) == r)
            };
            (written(R::EBP), written(R::ESP))
        });
        let (mut nesp, mut nebp) = (esp, ebp);
        if writes_ebp {
            nebp = if mn == M::Mov && i.op1_kind() == OK::Register && i.op1_register() == R::ESP {
                esp
            } else {
                None
            };
        }
        if writes_esp {
            nesp = None;
            if matches!(mn, M::Add | M::Sub)
                && i.op0_kind() == OK::Register
                && matches!(i.op1_kind(), OK::Immediate8to32 | OK::Immediate32)
            {
                let v = signed32(i.immediate(1));
                nesp = Some(if mn == M::Add { sp + v } else { sp - v });
            } else if mn == M::Mov && i.op1_kind() == OK::Register && i.op1_register() == R::EBP {
                nesp = ebp;
            } else if mn == M::Lea
                && i.memory_base() == R::EBP
                && i.memory_index() == R::None
                && ebp.is_some()
            {
                nesp = Some(ebp.unwrap() + signed32(i.memory_displacement64()));
            }
        }
        (nesp, nebp)
    }

    /// Each ret's depths by its address, and each tail jump's (address, target,
    /// depth), over every path through the function. A depth is None where it
    /// is unknown on some path. A block reached with more than MAX_STATES depths
    /// (a loop that moves esp) is taken to be at an unknown depth.
    pub fn walk(&mut self, f: &Function) -> Walk {
        let (rets, tails, _) = self.walk_states(f);
        (rets, tails)
    }

    /// The depths the function's paths reach block `va` at (as in walk).
    pub fn block_depths(&mut self, f: &Function, va: u32) -> BTreeSet<Depth> {
        let (_, _, states) = self.walk_states(f);
        states
            .get(&va)
            .map(|s| s.iter().map(|(esp, _)| *esp).collect())
            .unwrap_or_default()
    }

    #[allow(clippy::type_complexity)]
    fn walk_states(
        &mut self,
        f: &Function,
    ) -> (
        OrdMap<u32, BTreeSet<Depth>>,
        FxSet<(u32, u32, i64)>,
        FxMap<u32, Vec<(Depth, Depth)>>,
    ) {
        let mut rets: OrdMap<u32, BTreeSet<Depth>> = OrdMap::new();
        let mut tails = FxSet::default();
        let mut states: FxMap<u32, Vec<(Depth, Depth)>> = FxMap::default();
        states.insert(f.entry, vec![(Some(0), None)]);
        let mut work: Vec<(u32, Depth, Depth)> = vec![(f.entry, Some(0), None)];
        while let Some((va, mut esp, mut ebp)) = work.pop() {
            // A switch target that does not decode.
            let Some(b) = f.block(va) else { continue };
            // eax, when it holds the constant __chkstk allocates.
            let mut chkstk: Option<i64> = None;
            let last = b.insns.len().wrapping_sub(1);
            for (k, ins) in b.insns.iter().enumerate() {
                if k == last && matches!(b.kind, Kind::Ret | Kind::Tail | Kind::Tailcc) {
                    break;
                }
                let i = &ins.i;
                if self.is_chkstk_call(i) {
                    esp = match (esp, chkstk) {
                        (Some(sp), Some(size)) => Some(sp - size),
                        _ => None,
                    };
                    chkstk = None;
                    continue;
                }
                (esp, ebp) = self.step(i, esp, ebp);
                if ins.mn() == M::Mov
                    && i.op0_kind() == OK::Register
                    && i.op0_register() == R::EAX
                    && i.op1_kind() == OK::Immediate32
                {
                    chkstk = Some(i.immediate(1) as i64);
                } else if with_info(i, |info| {
                    info.used_registers()
                        .iter()
                        .any(|u| full32(u.register()) == R::EAX && is_write_access(u.access()))
                }) {
                    chkstk = None;
                }
            }
            if b.kind == Kind::Ret {
                rets.entry_or(b.last().ip(), BTreeSet::new).insert(esp);
            } else if b.tails() {
                if let Some(sp) = esp {
                    tails.insert((b.last().ip(), b.target.unwrap(), sp));
                }
            }
            // Once esp is unknown, so is everything derived from ebp.
            let st = if esp.is_some() {
                (esp, ebp)
            } else {
                (None, None)
            };
            for &s in &b.succs {
                let seen = states.entry(s).or_default();
                let nst = if seen.contains(&st) || seen.len() < MAX_STATES {
                    st
                } else {
                    (None, None)
                };
                if !seen.contains(&nst) {
                    seen.push(nst);
                    work.push((s, nst.0, nst.1));
                }
            }
        }
        (rets, tails, states)
    }
}
