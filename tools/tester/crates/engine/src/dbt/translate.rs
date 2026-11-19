//! x86-32 blocks to x86-64 ones.
//!
//! A block starts where control jumps to, runs on over any address that other
//! jumps go to, and ends at a control transfer, a rep string instruction, a popf,
//! or after 512 instructions or 4064 bytes. So blocks overlap, and code that runs
//! on into another block's start has a copy of it. The coverage, the known
//! differences' `Ran` and the limit count these blocks, so their exact shape is
//! part of what a run reports.

use std::collections::HashMap;

use iced_x86::{
    Code, Decoder, DecoderOptions, Encoder, FlowControl, Instruction, InstructionInfoFactory, MemoryOperand, MemorySize,
    Mnemonic, OpAccess, OpKind, Register,
};

use super::context::{
    LOG_BLOCK, LOG_EIP, LOG_FLOAT, LOG_RANGE, LOG_READ, LOG_WRITE, Mode, OFF_ARG, OFF_BASE, OFF_CW_TEMP, OFF_GUEST_CW,
    OFF_GUEST_MXCSR, OFF_HELPER, OFF_HELPER_RSP, OFF_UNBASE, OFF_VIRTUAL_FLAGS, Watch, Zone,
};

const AC: u32 = 0x40000;
const ID: u32 = 0x200000;
const NT: u32 = 0x4000;
const TF: u32 = 0x100;
const VIRTUAL_FLAGS: u32 = AC | ID | NT;
// The bits popfq takes from the guest: the arithmetic flags and DF.
const REAL_FLAGS: u32 = 0x8D5 | 0x400;

const SCRATCH: Register = Register::R8D;
const SCRATCH2: Register = Register::R9D;
const SCRATCH3: Register = Register::R10D;

const TB_MAX_INSNS: usize = 512;
const TB_MAX_BYTES: u32 = 4096 - 32;

// What a helper is asked (r8d), with its argument in the low bits.
pub const HELP_KIND: u32 = 0xFF00_0000;
pub const HELP_TRAP: u32 = 0x0100_0000;
pub const HELP_UNSUPPORTED: u32 = 0x0200_0000;
pub const HELP_STRING: u32 = 0x0300_0000;
pub const HELP_CPUID: u32 = 0x0400_0000;
pub const HELP_LDMXCSR: u32 = 0x0500_0000;
pub const HELP_FRSTOR: u32 = 0x0600_0000;
pub const HELP_FLDENV: u32 = 0x0700_0000;
pub const HELP_WATCH: u32 = 0x0900_0000;

/// Bytes of the coverage map before its per-byte half: a byte per page of the
/// code, that says a block in it ran, so a run need not look at all of it.
pub const COVER_PAGES: usize = 1 << 16;

/// A trap's vector for instructions that always trap.
pub const TRAP_INVALID: u32 = 6;
pub const TRAP_GP: u32 = 13;

/// What a host address of translated code stands for.
pub struct Tb {
    pub guest: u32,
    pub guest_size: u32,
    pub host: u32,
    /// (host offset from the block, guest address) of each instruction.
    pub insns: Vec<(u32, u32)>,
}

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum StringKind {
    Movs,
    Cmps,
    Stos,
    Lods,
    Scas,
}

/// A string instruction that a helper runs an iteration at a time.
#[derive(Clone, Copy, Debug)]
pub struct StringOp {
    pub kind: StringKind,
    pub step: u32,
    pub rep: bool,
    /// Repeats while ZF is this, for those that compare.
    pub rep_zf: bool,
    /// 16-bit addressing: si, di and cx.
    pub addr16: bool,
    /// The source's segment base.
    pub seg_base: u32,
    /// The instruction's bytes: a block of its own, where it repeats.
    pub len: u32,
}

/// The host's own string instruction, which a signal may have to finish.
pub struct StringSite {
    pub host: u32,
    pub end: u32,
    pub op: StringOp,
}

/// One instrumentation's translations.
pub struct Translations {
    pub mode: Mode,
    pub table: *mut u64,
    pub out: *mut u8,
    pub out_size: usize,
    pub used: usize,
    pub starts: HashMap<u32, u32>,
    /// With Mode::sparse_blocks: where a block goes on after its event.
    pub bodies: HashMap<u32, u32>,
    /// By host address.
    pub tbs: Vec<Tb>,
    pub sites: Vec<StringSite>,
    pub ops: Vec<StringOp>,
    pub cover: *mut u8,
    /// Instructions that nothing rewrites, by address and code, for reports.
    pub unsupported: HashMap<(u32, Code), u64>,
}

pub struct Translator<'a> {
    t: &'a mut Translations,
    code: &'a [u8],
    code_base: u32,
    fs_base: u32,
    watch: &'a Watch,
    /// By base.
    zones: &'a [Zone],
    mode: Mode,
    out_base: u64,
    /// (where the rel32 goes, the block it reaches, whether past its event)
    fixups: Vec<(u32, u32, bool)>,
    work: Vec<u32>,
    /// A `jmp` ending what was written last, and its target's guest address.
    tail_jump: Option<(usize, u32)>,
    /// The block being written, and whether it leaves esp as it found it.
    block_start: u32,
    block_keeps_esp: bool,
    factory: InstructionInfoFactory,
    encoder: Encoder,
}

/// The host's address of a jump's rel8, to bind to a place later.
struct Short(usize);

impl<'a> Translator<'a> {
    pub fn new(t: &'a mut Translations, code: &'a [u8], code_base: u32, fs_base: u32, watch: &'a Watch, zones: &'a [Zone]) -> Self {
        let out_base = t.out as u64;
        let mode = t.mode;
        Self {
            t,
            code,
            code_base,
            fs_base,
            watch,
            zones,
            mode,
            out_base,
            fixups: Vec::new(),
            work: Vec::new(),
            tail_jump: None,
            block_start: 0,
            block_keeps_esp: false,
            factory: InstructionInfoFactory::new(),
            encoder: Encoder::new(64),
        }
    }

    pub fn in_code(&self, a: u32) -> bool {
        a.wrapping_sub(self.code_base) < self.code.len() as u32
    }

    /// Translates the block at `guest` and all that direct branches reach
    /// from it. Returns its host address.
    pub fn translate(&mut self, guest: u32) -> u64 {
        debug_assert!(self.in_code(guest));
        self.work.push(guest);
        while let Some(g) = self.work.pop() {
            if !self.t.starts.contains_key(&g) {
                self.block(g);
            }
        }
        // Branches to blocks not translated when they were written.
        for (at, target, past_event) in std::mem::take(&mut self.fixups) {
            let to = if past_event { self.t.bodies[&target] } else { self.t.starts[&target] };
            let rel = to as i64 - (at as i64 + 4);
            unsafe { self.t.out.add(at as usize).cast::<i32>().write_unaligned(rel as i32) };
        }
        self.out_base + self.t.starts[&guest] as u64
    }

    fn pos(&self) -> u32 {
        self.t.used as u32
    }

    fn raw(&mut self, bytes: &[u8]) {
        assert!(self.t.used + bytes.len() <= self.t.out_size, "translator: out of room for code");
        unsafe { std::ptr::copy_nonoverlapping(bytes.as_ptr(), self.t.out.add(self.t.used), bytes.len()) };
        self.t.used += bytes.len();
    }

    /// Encodes an instruction as it is.
    fn ins(&mut self, i: &Instruction) -> bool {
        match self.encoder.encode(i, self.out_base + self.t.used as u64) {
            Ok(_) => {
                let mut b = self.encoder.take_buffer();
                self.raw(&b);
                b.clear();
                self.encoder.set_buffer(b);
                true
            }
            Err(_) => false,
        }
    }

    fn must(&mut self, i: &Instruction) {
        if !self.ins(i) {
            panic!("translator: cannot encode its own {:?}", i.code());
        }
    }

    fn short(&mut self, opcode: u8) -> Short {
        self.raw(&[opcode, 0]);
        Short(self.t.used - 1)
    }

    fn bind(&mut self, s: Short) {
        let rel = self.t.used - s.0 - 1;
        assert!(rel < 128, "translator: a short jump too far");
        unsafe { *self.t.out.add(s.0) = rel as u8 };
    }

    /// `jrcxz` to further than it reaches: bind the result.
    fn jrcxz_far(&mut self) -> usize {
        let taken = self.short(0xE3);
        let on = self.short(0xEB);
        self.bind(taken);
        self.raw(&[0xE9, 0, 0, 0, 0]);
        let at = self.t.used - 4;
        self.bind(on);
        at
    }

    fn bind_far(&mut self, at: usize) {
        let rel = (self.t.used - at - 4) as i32;
        unsafe { self.t.out.add(at).cast::<i32>().write_unaligned(rel) };
    }

    /// A memory operand with the guest's addressing: `[base + index*scale + displ]`,
    /// GS's base added, 32-bit wrap.
    fn gs_m(base: Register, displ: i64) -> MemoryOperand {
        let size = if displ == 0 {
            0
        } else if displ as i8 as i64 == displ {
            1
        } else {
            4
        };
        MemoryOperand::new(base, Register::None, 1, displ, size, false, Register::GS)
    }

    /// A host address: the context's and the log's.
    fn m(base: Register, displ: i64) -> MemoryOperand {
        let size = if displ == 0 {
            0
        } else if displ as i8 as i64 == displ {
            1
        } else {
            8
        };
        MemoryOperand::new(base, Register::None, 1, displ, size, false, Register::None)
    }

    fn mov_r32_m(&mut self, r: Register, m: MemoryOperand) {
        self.must(&Instruction::with2(Code::Mov_r32_rm32, r, m).unwrap());
    }

    fn mov_m_r32(&mut self, m: MemoryOperand, r: Register) {
        self.must(&Instruction::with2(Code::Mov_rm32_r32, m, r).unwrap());
    }

    fn mov_m_r16(&mut self, m: MemoryOperand, r: Register) {
        self.must(&Instruction::with2(Code::Mov_rm16_r16, m, r).unwrap());
    }

    fn movzx_r32_m16(&mut self, r: Register, m: MemoryOperand) {
        self.must(&Instruction::with2(Code::Movzx_r32_rm16, r, m).unwrap());
    }

    fn mov_r32_imm(&mut self, r: Register, v: u32) {
        self.must(&Instruction::with2(Code::Mov_r32_imm32, r, v).unwrap());
    }

    fn mov_r32_r32(&mut self, to: Register, from: Register) {
        self.must(&Instruction::with2(Code::Mov_r32_rm32, to, from).unwrap());
    }

    fn mov_r64_r64(&mut self, to: Register, from: Register) {
        self.must(&Instruction::with2(Code::Mov_r64_rm64, to, from).unwrap());
    }

    fn xchg_r64(&mut self, a: Register, b: Register) {
        self.must(&Instruction::with2(Code::Xchg_rm64_r64, a, b).unwrap());
    }

    fn not_r64(&mut self, r: Register) {
        self.must(&Instruction::with1(Code::Not_rm64, r).unwrap());
    }

    /// `lea r32, [base + displ]`, which leaves the flags. A 32-bit result
    /// zeroes the upper half, which esp's must be.
    fn lea32(&mut self, r: Register, base: Register, displ: i32) {
        let size = if displ == 0 {
            0
        } else if displ as i8 as i32 == displ {
            1
        } else {
            4
        };
        let m = MemoryOperand::new(base, Register::None, 1, displ as i64, size, false, Register::None);
        self.must(&Instruction::with2(Code::Lea_r32_m, r, m).unwrap());
    }

    fn lea64(&mut self, r: Register, base: Register, index: Register) {
        let m = MemoryOperand::new(base, index, 1, 0, 0, false, Register::None);
        self.must(&Instruction::with2(Code::Lea_r64_m, r, m).unwrap());
    }

    /// `jmp [r14 + r8*8]`: the jump table, with the guest's target in r8d.
    fn dispatch(&mut self) {
        let m = MemoryOperand::new(Register::R14, Register::R8, 8, 0, 0, false, Register::None);
        self.must(&Instruction::with1(Code::Jmp_rm64, m).unwrap());
    }

    /// A direct branch's target: within the code, the block itself, or else
    /// the table, whose miss says the code was left.
    fn jmp_to(&mut self, target: u32) {
        if !self.in_code(target) {
            self.mov_r32_imm(SCRATCH, target);
            self.dispatch();
            return;
        }
        let at = self.t.used;
        self.raw(&[0xE9]);
        self.rel32(target);
        self.tail_jump = Some((at, target));
    }

    /// The zone an address is in, and which of the gaps between zones where in none.
    fn zone_of(&self, a: u32) -> (usize, bool) {
        let k = self.zones.partition_point(|z| z.base <= a);
        (k, k != 0 && a.wrapping_sub(self.zones[k - 1].base) < self.zones[k - 1].size)
    }

    /// Whether Folds has no need of the event of a block `target` that the block being
    /// written runs into, or a rep's further iterations (Zone).
    fn event_needless(&self, target: u32) -> bool {
        let zone = self.zone_of(target);
        self.mode.sparse_blocks
            && self.block_keeps_esp
            && zone == self.zone_of(self.block_start)
            && !(zone.1 && self.zones[zone.0 - 1].entry == target)
    }

    fn rel32(&mut self, target: u32) {
        let at = self.pos();
        let past_event = self.event_needless(target);
        let known = if past_event { self.t.bodies.get(&target) } else { self.t.starts.get(&target) };
        match known {
            Some(&to) => {
                let rel = to as i64 - (at as i64 + 4);
                self.raw(&(rel as i32).to_le_bytes());
            }
            None => {
                self.raw(&[0; 4]);
                self.fixups.push((at, target, past_event));
                self.work.push(target);
            }
        }
    }

    /// Calls a helper, with the guest's address of the instruction in r9d:
    /// host code that saves what the guest sees and may end the run.
    fn helper(&mut self, what: u32, guest: u32) {
        self.mov_r32_imm(SCRATCH, what);
        self.mov_r32_imm(SCRATCH2, guest);
        // lea r10, [rip + 4]; jmp [r15 + helper]
        self.raw(&[0x4C, 0x8D, 0x15, 4, 0, 0, 0]);
        self.must(&Instruction::with1(Code::Jmp_rm64, Self::m(Register::R15, OFF_HELPER)).unwrap());
    }

    /// Ends the run with a trap: `int 0xNN`'s vector or an exception's.
    fn trap(&mut self, vector: u32, guest: u32) {
        self.helper(HELP_TRAP | vector, guest);
    }

    fn unsupported(&mut self, i: &Instruction, guest: u32) {
        *self.t.unsupported.entry((guest, i.code())).or_default() += 1;
        self.helper(HELP_UNSUPPORTED, guest);
    }

    /// An entry of the log, with r9d or esp as its second dword.
    fn log(&mut self, word: u32, second: Register) {
        self.must(&Instruction::with2(Code::Mov_rm32_imm32, Self::m(Register::R13, 0), word).unwrap());
        self.mov_m_r32(Self::m(Register::R13, 4), second);
        let lea = MemoryOperand::new(Register::R13, Register::None, 1, 8, 1, false, Register::None);
        self.must(&Instruction::with2(Code::Lea_r64_m, Register::R13, lea).unwrap());
    }

    /// The instruction's address, for those of its accesses that follow.
    fn log_eip(&mut self, guest: u32) {
        self.must(&Instruction::with2(Code::Mov_rm32_imm32, Self::m(Register::R13, 0), LOG_EIP | guest).unwrap());
        let lea = MemoryOperand::new(Register::R13, Register::None, 1, 8, 1, false, Register::None);
        self.must(&Instruction::with2(Code::Lea_r64_m, Register::R13, lea).unwrap());
    }

    /// Marks a block that runs: `size` bytes at `guest`.
    fn cover(&mut self, guest: u32, size: u32) {
        let off = (guest - self.code_base) as i64;
        let fine = Self::m(Register::R12, COVER_PAGES as i64 + 2 * off);
        self.must(&Instruction::with2(Code::Mov_rm16_imm16, fine, size).unwrap());
        self.must(&Instruction::with2(Code::Mov_rm8_imm8, Self::m(Register::R12, off >> 12), 1).unwrap());
    }

    fn block_prologue(&mut self, guest: u32, size: u32) {
        // First, for a jump that needs no event to go past.
        if self.mode.sparse_blocks {
            self.log(LOG_BLOCK | guest, Register::ESP);
            let body = self.pos();
            self.t.bodies.insert(guest, body);
        }
        // The limit's probe: a load from memory that reads as zero, which a
        // guard page ends. A load dirties nothing however long a run is.
        let lea = MemoryOperand::new(Register::R11, Register::None, 1, 1, 1, false, Register::None);
        self.must(&Instruction::with2(Code::Lea_r64_m, Register::R11, lea).unwrap());
        // The block that the limit stops counts too.
        if self.mode.cover {
            self.cover(guest, size);
        }
        if self.mode.log_blocks && !self.mode.sparse_blocks {
            self.log(LOG_BLOCK | guest, Register::ESP);
        }
        self.must(&Instruction::with2(Code::Mov_r8_rm8, Register::R8L, Self::m(Register::R11, 0)).unwrap());
    }

    /// Writes a guest push of `value` (r8d, r10d or a guest's register) of
    /// `size` bytes.
    fn push_value(&mut self, value: Register, size: u32) {
        let d = -(size as i64);
        if self.mode.log_writes {
            self.lea32(SCRATCH2, Register::ESP, d as i32);
            self.log(LOG_WRITE | size, SCRATCH2);
        }
        let m = Self::gs_m(Register::ESP, d);
        if size == 4 {
            self.mov_m_r32(m, value);
        } else {
            self.mov_m_r16(m, reg16(value));
        }
        self.lea32(Register::ESP, Register::ESP, d as i32);
    }

    /// A read of the stack, for the second fill's traces.
    fn log_stack_read(&mut self, size: u32, displ: i32) {
        if self.mode.trace {
            self.lea32(SCRATCH2, Register::ESP, displ);
            self.log(LOG_READ | size, SCRATCH2);
        }
    }

    /// `pushfd` or `pushf`.
    fn guest_pushf(&mut self, size: u32) {
        // On the helper stack, as rsp holds esp: the flags in r8, and a copy
        // there to get them back after the or below.
        self.mov_r64_r64(Register::R9, Register::RSP);
        self.must(&Instruction::with2(Code::Mov_r64_rm64, Register::RSP, Self::m(Register::R15, OFF_HELPER_RSP)).unwrap());
        self.raw(&[0x9C]); // pushfq
        self.must(&Instruction::with1(Code::Pop_r64, Register::R8).unwrap());
        self.must(&Instruction::with1(Code::Push_r64, Register::R8).unwrap());
        self.must(&Instruction::with2(Code::Or_r32_rm32, SCRATCH, Self::m(Register::R15, OFF_VIRTUAL_FLAGS)).unwrap());
        let d = -(size as i64);
        if self.mode.log_writes {
            self.mov_r32_r32(SCRATCH3, SCRATCH2);
            self.lea32(SCRATCH2, SCRATCH3, d as i32);
            self.log(LOG_WRITE | size, SCRATCH2);
            self.mov_r32_r32(SCRATCH2, SCRATCH3);
        }
        let m = Self::gs_m(Register::R9D, d);
        if size == 4 {
            self.mov_m_r32(m, SCRATCH);
        } else {
            self.mov_m_r16(m, Register::R8W);
        }
        self.lea32(SCRATCH2, SCRATCH2, d as i32);
        self.raw(&[0x9D]); // popfq
        self.mov_r64_r64(Register::RSP, Register::R9);
    }

    /// `popfd` or `popf`.
    fn guest_popf(&mut self, size: u32, guest: u32, next: u32) {
        self.log_stack_read(size, 0);
        if size == 4 {
            self.mov_r32_m(SCRATCH, Self::gs_m(Register::ESP, 0));
        } else {
            self.movzx_r32_m16(SCRATCH, Self::gs_m(Register::ESP, 0));
        }
        self.lea32(Register::ESP, Register::ESP, size as i32);
        // The flags don't matter from here: the popfq below replaces them.
        self.must(&Instruction::with2(Code::Test_rm32_imm32, SCRATCH, TF).unwrap());
        let plain = self.short(0x74); // jz
        // #DB comes after the next guest instruction; hardware TF would come
        // after the next host one.
        let after = self.single_step_stop(next);
        self.trap(1, after);
        self.bind(plain);
        let _ = guest;
        // What the guest set of the bits the hardware does not hold; with a
        // 16-bit popf, those above it stay.
        self.mov_r32_r32(SCRATCH3, SCRATCH);
        self.must(&Instruction::with2(Code::And_rm32_imm32, SCRATCH3, VIRTUAL_FLAGS & if size == 4 { !0 } else { 0xFFFF }).unwrap());
        let m = Self::m(Register::R15, OFF_VIRTUAL_FLAGS);
        if size == 2 {
            self.must(&Instruction::with2(Code::And_rm32_imm32, m, !0xFFFFu32).unwrap());
            self.must(&Instruction::with2(Code::Or_rm32_r32, m, SCRATCH3).unwrap());
        } else {
            self.mov_m_r32(m, SCRATCH3);
        }
        self.must(&Instruction::with2(Code::And_rm32_imm32, SCRATCH, REAL_FLAGS).unwrap());
        self.must(&Instruction::with2(Code::Or_rm32_imm32, SCRATCH, 0x202u32).unwrap());
        self.mov_r64_r64(Register::R9, Register::RSP);
        self.must(&Instruction::with2(Code::Mov_r64_rm64, Register::RSP, Self::m(Register::R15, OFF_HELPER_RSP)).unwrap());
        self.must(&Instruction::with1(Code::Push_r64, Register::R8).unwrap());
        self.raw(&[0x9D]); // popfq
        self.mov_r64_r64(Register::RSP, Register::R9);
    }

    /// The address after the instruction at `next`: where single-stepping stops.
    fn single_step_stop(&self, next: u32) -> u32 {
        if !self.in_code(next) {
            return next;
        }
        let off = (next - self.code_base) as usize;
        let i = Decoder::with_ip(32, &self.code[off..], next as u64, DecoderOptions::NONE).decode();
        next.wrapping_add(i.len() as u32)
    }

    /// r10d: the offset of a 16-bit addressing operand. It takes the flags from nothing.
    fn ea16(&mut self, i: &Instruction) {
        if i.memory_base() != Register::None {
            self.must(&Instruction::with2(Code::Movzx_r32_rm16, SCRATCH3, i.memory_base()).unwrap());
        } else {
            self.mov_r32_imm(SCRATCH3, 0);
        }
        if i.memory_index() != Register::None {
            self.must(&Instruction::with2(Code::Movzx_r32_rm16, SCRATCH2, i.memory_index()).unwrap());
            let m = MemoryOperand::new(Register::R10D, Register::R9D, 1, 0, 0, false, Register::None);
            self.must(&Instruction::with2(Code::Lea_r32_m, SCRATCH3, m).unwrap());
        }
        self.lea32(SCRATCH3, SCRATCH3, i.memory_displacement32() as i32);
        self.must(&Instruction::with2(Code::Movzx_r32_rm16, SCRATCH3, Register::R10W).unwrap());
    }

    /// The memory operand as the guest addresses it, with GS: the base of the
    /// guest's FS is a displacement, and 16-bit addressing, which 64-bit mode
    /// lacks, takes r10. False where a register of the instruction forbids
    /// r10's prefix.
    fn rebase_memory(&mut self, i: &mut Instruction) -> bool {
        let seg = if i.memory_segment() == Register::FS { self.fs_base } else { 0 };
        if addr16(i) {
            for k in 0..i.op_count() {
                if i.op_kind(k) == OpKind::Register && matches!(i.op_register(k), Register::AH | Register::BH | Register::CH | Register::DH) {
                    return false;
                }
            }
            self.ea16(i);
            i.set_memory_base(Register::R10D);
            i.set_memory_index(Register::None);
            i.set_memory_index_scale(1);
            i.set_memory_displ_size(if seg != 0 { 4 } else { 0 });
            i.set_memory_displacement64(seg as u64);
        } else if seg != 0 {
            let d = i.memory_displacement32().wrapping_add(seg);
            i.set_memory_displ_size(4);
            i.set_memory_displacement64(d as u64);
        }
        i.set_segment_prefix(Register::GS);
        true
    }

    /// A rebased instruction's operand, with a segment or without (`lea`).
    fn memory_of(i: &Instruction, seg: Register) -> MemoryOperand {
        MemoryOperand::new(
            i.memory_base(),
            i.memory_index(),
            i.memory_index_scale(),
            i.memory_displacement32() as i32 as i64,
            i.memory_displ_size(),
            false,
            seg,
        )
    }

    /// The rebased operand of an instruction this file rewrites.
    fn operand(&mut self, i: &Instruction) -> Option<MemoryOperand> {
        let mut c = *i;
        self.rebase_memory(&mut c).then(|| Self::memory_of(&c, Register::GS))
    }

    /// The same operand `by` bytes on.
    fn operand_plus(m: MemoryOperand, by: i64) -> MemoryOperand {
        MemoryOperand::new(m.base, m.index, m.scale, m.displacement + by, 4, false, m.segment_prefix)
    }

    /// An instruction that only computes and uses memory operands, as it is
    /// but for its segment.
    fn plain(&mut self, orig: &Instruction, guest: u32) {
        let mut i = *orig;
        let has_memory = (0..i.op_count()).any(|k| i.op_kind(k) == OpKind::Memory);
        if has_memory && i.mnemonic() == Mnemonic::Lea {
            if addr16(&i) {
                self.ea16(&i);
                i.set_memory_base(Register::R10D);
                i.set_memory_index(Register::None);
                i.set_memory_index_scale(1);
                i.set_memory_displ_size(0);
                i.set_memory_displacement64(0);
            }
            i.set_segment_prefix(Register::None);
        } else if has_memory && !is_hint_nop(&i) {
            // These encode no base, which 16-bit addressing is rewritten to.
            if addr16(&i) && is_moffs(&i) {
                self.unsupported(orig, guest);
                return;
            }
            if !self.rebase_memory(&mut i) {
                self.unsupported(orig, guest);
                return;
            }
            self.log_plain(orig, &i);
        } else if has_memory {
            // No access; a nop has nothing to compute.
            return;
        }
        // The one-byte forms are REX prefixes in 64-bit mode.
        match i.code() {
            Code::Inc_r16 => i.set_code(Code::Inc_rm16),
            Code::Inc_r32 => i.set_code(Code::Inc_rm32),
            Code::Dec_r16 => i.set_code(Code::Dec_rm16),
            Code::Dec_r32 => i.set_code(Code::Dec_rm32),
            _ => {}
        }
        i.set_next_ip(0);
        if !self.ins(&i) {
            self.unsupported(orig, guest);
        }
    }

    /// r9d: where a rebased instruction's memory operand is.
    fn ea_into_r9(&mut self, orig: &Instruction, rebased: &Instruction) {
        let m = Self::memory_of(rebased, Register::None);
        self.must(&Instruction::with2(Code::Lea_r32_m, SCRATCH2, m).unwrap());
        // A bit test's index register reaches past the operand.
        if matches!(orig.mnemonic(), Mnemonic::Bt | Mnemonic::Bts | Mnemonic::Btr | Mnemonic::Btc)
            && orig.op1_kind() == OpKind::Register
        {
            let (shift, wide): (u32, Register) = if orig.op1_register().is_gpr16() { (4, full32(orig.op1_register())) } else { (5, orig.op1_register()) };
            self.mov_r32_imm(SCRATCH, shift);
            if shift == 4 {
                // Its low 16 bits, signed.
                self.must(&Instruction::with2(Code::Movsx_r32_rm16, SCRATCH3, orig.op1_register()).unwrap());
                self.must(&Instruction::with3(Code::VEX_Sarx_r32_rm32_r32, SCRATCH3, SCRATCH3, SCRATCH).unwrap());
                let m = MemoryOperand::new(Register::R9D, Register::R10D, 2, 0, 0, false, Register::None);
                self.must(&Instruction::with2(Code::Lea_r32_m, SCRATCH2, m).unwrap());
            } else {
                self.must(&Instruction::with3(Code::VEX_Sarx_r32_rm32_r32, SCRATCH3, wide, SCRATCH).unwrap());
                let m = MemoryOperand::new(Register::R9D, Register::R10D, 4, 0, 0, false, Register::None);
                self.must(&Instruction::with2(Code::Lea_r32_m, SCRATCH2, m).unwrap());
            }
        }
    }

    fn log_plain(&mut self, orig: &Instruction, rebased: &Instruction) {
        if !self.mode.log_writes {
            return;
        }
        let (mut reads, mut writes) = (0u32, 0u32);
        let info = self.factory.info(orig);
        for m in info.used_memory() {
            let size = m.memory_size().size().max(1) as u32;
            match m.access() {
                OpAccess::Write | OpAccess::CondWrite => writes += size,
                OpAccess::ReadWrite | OpAccess::ReadCondWrite => {
                    reads += size;
                    writes += size;
                }
                OpAccess::Read | OpAccess::CondRead => reads += size,
                _ => {}
            }
        }
        if writes == 0 && (reads == 0 || !self.mode.trace) {
            return;
        }
        self.ea_into_r9(orig, rebased);
        if self.mode.trace && reads != 0 {
            self.log_parts(LOG_READ, reads);
        }
        if writes != 0 {
            let float = if is_float_store(orig) { LOG_FLOAT } else { 0 };
            if self.mode.trace {
                self.log_parts(LOG_WRITE | float, writes);
            } else {
                self.log(LOG_WRITE | float | writes, SCRATCH2);
            }
        }
    }

    /// An access as the accesses it is made of: a trace notes what each takes.
    /// 80-bit floats and 128-bit vectors are two.
    fn log_parts(&mut self, word: u32, size: u32) {
        match size {
            10 => {
                self.log(word | 8, SCRATCH2);
                self.lea32(SCRATCH2, SCRATCH2, 8);
                self.log(word | 2, SCRATCH2);
                self.lea32(SCRATCH2, SCRATCH2, -8);
            }
            16 => {
                self.log(word | 8, SCRATCH2);
                self.lea32(SCRATCH2, SCRATCH2, 8);
                self.log(word | 8, SCRATCH2);
                self.lea32(SCRATCH2, SCRATCH2, -8);
            }
            n => self.log(word | n, SCRATCH2),
        }
    }

    /// A string instruction's iterations: the host's own instruction, on
    /// addresses it has to rebase by hand, as 64-bit mode's ES has no base.
    fn string_op(&mut self, i: &Instruction, guest: u32) {
        let op = StringOp::of(i, self.fs_base);
        if self.mode.trace || op.addr16 || op.seg_base != 0 {
            let k = self.t.ops.len() as u32;
            self.t.ops.push(op);
            self.helper(HELP_STRING | k, guest);
            return;
        }
        let writes = matches!(op.kind, StringKind::Movs | StringKind::Stos);
        let uses_esi = matches!(op.kind, StringKind::Movs | StringKind::Cmps | StringKind::Lods);
        let uses_edi = !matches!(op.kind, StringKind::Lods);
        if op.rep {
            self.mov_r64_r64(Register::R9, Register::RCX);
        }
        if self.mode.log_writes && writes {
            self.mov_r32_r32(SCRATCH, Register::EDI);
        }
        self.must(&Instruction::with2(Code::Mov_r64_rm64, Register::R10, Self::m(Register::R15, OFF_BASE)).unwrap());
        if uses_esi {
            self.lea64(Register::RSI, Register::RSI, Register::R10);
        }
        if uses_edi {
            self.lea64(Register::RDI, Register::RDI, Register::R10);
        }
        let opcode: u8 = match op.kind {
            StringKind::Movs => 0xA4,
            StringKind::Cmps => 0xA6,
            StringKind::Stos => 0xAA,
            StringKind::Lods => 0xAC,
            StringKind::Scas => 0xAE,
        };
        let host = self.pos();
        if i.has_rep_prefix() {
            self.raw(&[0xF3]);
        }
        if i.has_repne_prefix() {
            self.raw(&[0xF2]);
        }
        if op.step == 2 {
            self.raw(&[0x66]);
        }
        self.raw(&[if op.step == 1 { opcode } else { opcode + 1 }]);
        let end = self.pos();
        self.t.sites.push(StringSite { host, end, op });
        self.must(&Instruction::with2(Code::Mov_r64_rm64, Register::R10, Self::m(Register::R15, OFF_UNBASE)).unwrap());
        if uses_esi {
            self.lea64(Register::RSI, Register::RSI, Register::R10);
            self.mov_r32_r32(Register::ESI, Register::ESI);
        }
        if uses_edi {
            self.lea64(Register::RDI, Register::RDI, Register::R10);
            self.mov_r32_r32(Register::EDI, Register::EDI);
        }
        if self.mode.log_writes && writes {
            // Where the destination started and ended: the entries' reader
            // tells the direction from them.
            self.log(LOG_WRITE | LOG_RANGE | op.step, SCRATCH);
            self.log(LOG_WRITE | LOG_RANGE | op.step, Register::EDI);
        }
        if op.rep {
            self.rep_blocks(&op, guest, end - host);
        }
    }

    /// A rep counts as a block per iteration: its first in the block before it,
    /// each other's alone, and one more that finds ecx zero and leaves. The
    /// limit and the coverage count those, with the iterations' count in r9
    /// and what is left of it in rcx.
    fn rep_blocks(&mut self, op: &StringOp, guest: u32, len: u32) {
        match op.kind {
            StringKind::Movs | StringKind::Stos | StringKind::Lods => {
                // All ran: as many blocks as iterations, none without any.
                self.mov_r64_r64(Register::RCX, Register::R9);
                let none = self.short(0xE3); // jrcxz
                self.rep_block_marks(guest, len);
                let lea = MemoryOperand::new(Register::R11, Register::R9, 1, 0, 0, false, Register::None);
                self.must(&Instruction::with2(Code::Lea_r64_m, Register::R11, lea).unwrap());
                self.must(&Instruction::with2(Code::Mov_r8_rm8, Register::R8L, Self::m(Register::R11, 0)).unwrap());
                self.mov_r32_imm(Register::ECX, 0);
                self.bind(none);
            }
            StringKind::Cmps | StringKind::Scas => {
                self.mov_r64_r64(Register::R8, Register::RCX);
                self.mov_r64_r64(Register::RCX, Register::R9);
                let none = self.jrcxz_far(); // not one iteration
                // r10: the iterations but the first.
                self.not_r64(Register::R8);
                let lea = MemoryOperand::new(Register::R9, Register::R8, 1, 0, 0, false, Register::None);
                self.must(&Instruction::with2(Code::Lea_r64_m, Register::R10, lea).unwrap());
                self.not_r64(Register::R8);
                // And the one that leaves, where the last did not end it.
                self.mov_r64_r64(Register::RCX, Register::R8);
                let left = self.short(0xE3); // jrcxz
                let keep = self.short(0xEB); // jmp
                self.bind(left);
                let ended = self.short(if op.rep_zf { 0x75 } else { 0x74 }); // jne, or je
                let lea = MemoryOperand::new(Register::R10, Register::None, 1, 1, 1, false, Register::None);
                self.must(&Instruction::with2(Code::Lea_r64_m, Register::R10, lea).unwrap());
                self.bind(keep);
                self.bind(ended);
                self.mov_r64_r64(Register::RCX, Register::R10);
                let none2 = self.short(0xE3); // jrcxz: all in the block before
                self.rep_block_marks(guest, len);
                let lea = MemoryOperand::new(Register::R11, Register::R10, 1, 0, 0, false, Register::None);
                self.must(&Instruction::with2(Code::Lea_r64_m, Register::R11, lea).unwrap());
                self.must(&Instruction::with2(Code::Mov_r8_rm8, Register::R9L, Self::m(Register::R11, 0)).unwrap());
                self.bind(none2);
                self.bind_far(none);
                self.mov_r64_r64(Register::RCX, Register::R8);
            }
        }
    }

    /// What a block that is the rep alone does but for the limit.
    fn rep_block_marks(&mut self, guest: u32, len: u32) {
        if self.mode.cover {
            self.cover(guest, len);
        }
        if self.mode.log_blocks && !self.event_needless(guest) {
            self.log(LOG_BLOCK | guest, Register::ESP);
        }
    }

    /// Whether the instructions leave esp as they found it.
    fn keep_esp(&mut self, insns: &[Instruction]) -> bool {
        insns.iter().all(|i| {
            !i.is_invalid()
                && !self.factory.info(i).used_registers().iter().any(|r| {
                    matches!(r.register(), Register::ESP | Register::SP)
                        && matches!(r.access(), OpAccess::Write | OpAccess::CondWrite | OpAccess::ReadWrite | OpAccess::ReadCondWrite)
                })
        })
    }

    fn block(&mut self, guest: u32) {
        let off = (guest - self.code_base) as usize;
        let mut decoder = Decoder::with_ip(32, &self.code[off..], guest as u64, DecoderOptions::NONE);
        let mut insns = Vec::new();
        let mut size = 0u32;
        loop {
            let i = decoder.decode();
            insns.push(i);
            if i.is_invalid() {
                break;
            }
            size += i.len() as u32;
            if ends_block(&i) || insns.len() >= TB_MAX_INSNS || size >= TB_MAX_BYTES {
                break;
            }
        }
        // A jump to here from right before it is no jump.
        if let Some((at, target)) = self.tail_jump.take()
            && target == guest
            && at + 5 == self.t.used
            && self.fixups.last() == Some(&(at as u32 + 1, guest, false))
        {
            self.fixups.pop();
            self.t.used = at;
        }
        self.block_start = guest;
        self.block_keeps_esp = self.mode.sparse_blocks && self.keep_esp(&insns);
        let start = self.pos();
        self.t.starts.insert(guest, start);
        unsafe { *self.t.table.add(guest as usize) = self.out_base + start as u64 };
        self.block_prologue(guest, size);

        let mut map = Vec::with_capacity(insns.len());
        let mut fall = None;
        for (k, i) in insns.iter().enumerate() {
            let ip = i.ip32();
            map.push((if k == 0 { 0 } else { self.pos() - start }, ip));
            if self.mode.print {
                self.mov_r32_imm(SCRATCH, i.len() as u32);
                self.mov_r32_imm(SCRATCH2, ip);
                // A real call on the host stack lets the CPU predict the return
                // to each instruction, though every site calls the same recorder.
                let guest_esp = Self::m(Register::R15, 0x10);
                self.mov_m_r32(guest_esp, Register::ESP);
                self.must(&Instruction::with2(Code::Mov_r64_rm64, Register::RSP, Self::m(Register::R15, 0x30)).unwrap());
                let slot = Self::m(Register::R15, std::mem::offset_of!(super::Context, record_instruction) as i64);
                self.must(&Instruction::with1(Code::Call_rm64, slot).unwrap());
                self.mov_r32_m(Register::ESP, guest_esp);
            }
            if self.watch.sites.contains(&ip) {
                self.helper(HELP_WATCH, ip);
            }
            if i.is_invalid() {
                self.trap(TRAP_INVALID, ip);
                break;
            }
            if self.mode.trace {
                self.log_eip(ip);
            }
            let next = ip.wrapping_add(i.len() as u32);
            if !self.instruction(i, ip, next) {
                break;
            }
            fall = Some(next);
        }
        if let Some(next) = fall {
            // Last: the work list's next block may then follow without a jump.
            self.jmp_to(next);
        }
        self.t.tbs.push(Tb { guest, guest_size: size, host: start, insns: map });
    }

    /// One instruction; false if it ended the block.
    fn instruction(&mut self, i: &Instruction, guest: u32, next: u32) -> bool {
        let m = i.mnemonic();
        match m {
            Mnemonic::Syscall | Mnemonic::Sysenter | Mnemonic::Sysexit | Mnemonic::Sysret => {
                self.trap(TRAP_GP, guest);
                return false;
            }
            _ => {}
        }
        match i.flow_control() {
            FlowControl::UnconditionalBranch => {
                if matches!(i.op0_kind(), OpKind::NearBranch32 | OpKind::NearBranch16) {
                    self.jmp_to(i.near_branch_target() as u32);
                    return false;
                }
                self.unsupported(i, guest); // far
                return false;
            }
            FlowControl::ConditionalBranch => {
                self.cond_branch(i, guest, next);
                return false;
            }
            FlowControl::Call => {
                if !matches!(i.op0_kind(), OpKind::NearBranch32) {
                    self.unsupported(i, guest);
                    return false;
                }
                self.mov_r32_imm(SCRATCH, next);
                self.push_value(SCRATCH, 4);
                // The callee first, which can then follow without a jump.
                self.work.push(next);
                self.jmp_to(i.near_branch_target() as u32);
                return false;
            }
            FlowControl::IndirectCall => {
                if !self.load_target(i, guest) {
                    return false;
                }
                self.mov_r32_imm(SCRATCH3, next);
                self.push_value(SCRATCH3, 4);
                self.work.push(next);
                self.dispatch();
                return false;
            }
            FlowControl::IndirectBranch => {
                if !self.load_target(i, guest) {
                    return false;
                }
                self.dispatch();
                return false;
            }
            FlowControl::Return => {
                if !matches!(i.code(), Code::Retnd | Code::Retnd_imm16) {
                    self.unsupported(i, guest);
                    return false;
                }
                let pop = 4 + if i.code() == Code::Retnd_imm16 { i.immediate16() as i32 } else { 0 };
                self.log_stack_read(4, 0);
                self.mov_r32_m(SCRATCH, Self::gs_m(Register::ESP, 0));
                self.lea32(Register::ESP, Register::ESP, pop);
                self.dispatch();
                return false;
            }
            FlowControl::Interrupt => {
                if m == Mnemonic::Into {
                    // Only with OF: a jump over the trap.
                    let over = self.short(0x71);
                    self.trap(4, guest);
                    self.bind(over);
                    return true;
                }
                // A guest's `int` stops after itself, and `int1` is invalid.
                match m {
                    Mnemonic::Int3 => self.trap(3, next),
                    Mnemonic::Int => self.trap(i.immediate8() as u32, next),
                    Mnemonic::Int1 => self.trap(TRAP_INVALID, guest),
                    _ => self.trap(TRAP_GP, guest),
                }
                return false;
            }
            FlowControl::Exception => {
                self.trap(TRAP_INVALID, guest);
                return false;
            }
            _ => {}
        }
        match m {
            Mnemonic::Push | Mnemonic::Pop | Mnemonic::Pushad | Mnemonic::Popad | Mnemonic::Pusha | Mnemonic::Popa => {
                self.stack_op(i, guest);
            }
            Mnemonic::Pushfd | Mnemonic::Pushf => self.guest_pushf(if m == Mnemonic::Pushfd { 4 } else { 2 }),
            Mnemonic::Popfd | Mnemonic::Popf => self.guest_popf(if m == Mnemonic::Popfd { 4 } else { 2 }, guest, next),
            Mnemonic::Leave => {
                if i.code() == Code::Leaved {
                    self.lea32_stack_read_ebp(4);
                    self.mov_r32_m(SCRATCH, Self::gs_m(Register::EBP, 0));
                    self.lea32(Register::ESP, Register::EBP, 4);
                    self.mov_r32_r32(Register::EBP, SCRATCH);
                } else {
                    self.lea32_stack_read_ebp(2);
                    self.movzx_r32_m16(SCRATCH, Self::gs_m(Register::EBP, 0));
                    self.lea32(Register::ESP, Register::EBP, 2);
                    self.must(&Instruction::with2(Code::Mov_r16_rm16, Register::BP, Register::R8W).unwrap());
                }
            }
            Mnemonic::Enter => {
                if i.code() != Code::Enterd_imm16_imm8 || i.immediate8_2nd() != 0 {
                    self.unsupported(i, guest);
                } else {
                    self.push_value(Register::EBP, 4);
                    self.mov_r32_r32(Register::EBP, Register::ESP);
                    self.lea32(Register::ESP, Register::ESP, -(i.immediate16() as i32));
                }
            }
            _ if is_string_form(i) => self.string_op(i, guest),
            Mnemonic::Xlatb => self.xlat(i, guest),
            _ if is_privileged(i) => self.trap(TRAP_GP, guest),
            Mnemonic::Mov
                if (i.op0_kind() == OpKind::Register && is_segment(i.op0_register()))
                    || (i.op1_kind() == OpKind::Register && is_segment(i.op1_register())) =>
            {
                self.segment_move(i, guest)
            }
            // 64-bit mode lacks these or would load the host's segments. Nothing
            // the game's code reaches runs them: a run that does says so.
            Mnemonic::Aaa | Mnemonic::Aas | Mnemonic::Daa | Mnemonic::Das | Mnemonic::Aam | Mnemonic::Aad | Mnemonic::Salc
            | Mnemonic::Bound | Mnemonic::Arpl | Mnemonic::Les | Mnemonic::Lds | Mnemonic::Lss | Mnemonic::Lfs | Mnemonic::Lgs
            | Mnemonic::Sgdt | Mnemonic::Sidt | Mnemonic::Sldt | Mnemonic::Str | Mnemonic::Smsw | Mnemonic::Lar | Mnemonic::Lsl
            | Mnemonic::Verr | Mnemonic::Verw => self.unsupported(i, guest),
            Mnemonic::Cpuid => self.helper(HELP_CPUID, guest),
            Mnemonic::Fldcw => self.fldcw(i, guest),
            Mnemonic::Fnstcw | Mnemonic::Fstcw => self.fnstcw(i, guest),
            Mnemonic::Fninit | Mnemonic::Finit => {
                self.plain(i, guest);
                self.must(&Instruction::with2(Code::Mov_rm16_imm16, Self::m(Register::R15, OFF_GUEST_CW), 0x37Fu32).unwrap());
            }
            Mnemonic::Fnstenv | Mnemonic::Fstenv | Mnemonic::Fnsave | Mnemonic::Fsave => self.save_env(i, guest),
            Mnemonic::Frstor | Mnemonic::Fldenv => self.restore_env(i, guest),
            Mnemonic::Ldmxcsr => {
                if self.addr_into_arg(i, 4) {
                    self.helper(HELP_LDMXCSR, guest);
                } else {
                    self.unsupported(i, guest);
                }
            }
            Mnemonic::Stmxcsr => {
                let Some(mem) = self.operand(i) else {
                    self.unsupported(i, guest);
                    return true;
                };
                self.log_mem_write(i, 4);
                self.mov_r32_m(SCRATCH, Self::m(Register::R15, OFF_GUEST_MXCSR));
                self.mov_m_r32(mem, SCRATCH);
            }
            _ => self.plain(i, guest),
        }
        // What comes next is the block's or, after its last, a jump to it.
        true
    }

    fn lea32_stack_read_ebp(&mut self, size: u32) {
        if self.mode.trace {
            self.mov_r32_r32(SCRATCH2, Register::EBP);
            self.log(LOG_READ | size, SCRATCH2);
        }
    }

    /// The write's log, for those rewritten here: a store of `size` bytes at
    /// the operand of `i` (not rebased yet, so its fields are the guest's).
    fn log_mem_write(&mut self, i: &Instruction, size: u32) {
        if self.mode.log_writes {
            let mut c = *i;
            if self.rebase_memory(&mut c) {
                self.ea_into_r9(i, &c);
                self.log(LOG_WRITE | size, SCRATCH2);
            }
        }
    }

    /// The arg field: the guest's address of the operand.
    fn addr_into_arg(&mut self, i: &Instruction, _size: u32) -> bool {
        let mut c = *i;
        if !self.rebase_memory(&mut c) {
            return false;
        }
        self.ea_into_r9(i, &c);
        self.mov_m_r32(Self::m(Register::R15, OFF_ARG), SCRATCH2);
        true
    }

    /// Keeps the guest's control word, and loads the hardware with all
    /// exceptions masked. Hot in the game's float-to-integer conversions, so
    /// without a helper and without touching the flags.
    fn fldcw(&mut self, i: &Instruction, guest: u32) {
        let Some(mem) = self.operand(i) else {
            self.unsupported(i, guest);
            return;
        };
        self.log_read_of(i, 2);
        self.movzx_r32_m16(SCRATCH, mem);
        self.mov_m_r16(Self::m(Register::R15, OFF_GUEST_CW), Register::R8W);
        self.mov_r32_imm(SCRATCH2, 6);
        self.must(&Instruction::with3(Code::VEX_Shrx_r32_rm32_r32, SCRATCH, SCRATCH, SCRATCH2).unwrap());
        self.must(&Instruction::with3(Code::VEX_Shlx_r32_rm32_r32, SCRATCH, SCRATCH, SCRATCH2).unwrap());
        self.lea32(SCRATCH, SCRATCH, 0x3F);
        self.mov_m_r16(Self::m(Register::R15, OFF_CW_TEMP), Register::R8W);
        self.must(&Instruction::with1(Code::Fldcw_m2byte, Self::m(Register::R15, OFF_CW_TEMP)).unwrap());
    }

    fn log_read_of(&mut self, i: &Instruction, size: u32) {
        if self.mode.trace {
            let mut c = *i;
            if self.rebase_memory(&mut c) {
                self.ea_into_r9(i, &c);
                self.log(LOG_READ | size, SCRATCH2);
            }
        }
    }

    fn fnstcw(&mut self, i: &Instruction, guest: u32) {
        let Some(mem) = self.operand(i) else {
            self.unsupported(i, guest);
            return;
        };
        self.log_mem_write(i, 2);
        self.movzx_r32_m16(SCRATCH, Self::m(Register::R15, OFF_GUEST_CW));
        self.mov_m_r16(mem, Register::R8W);
    }

    /// `fnstenv` and `fnsave`, which store the hardware's control word and
    /// the host's address of the last instruction: the guest finds zero in those.
    fn save_env(&mut self, i: &Instruction, guest: u32) {
        let Some(mem) = self.operand(i) else {
            self.unsupported(i, guest);
            return;
        };
        let long = matches!(i.code(), Code::Fnstenv_m28byte | Code::Fstenv_m28byte | Code::Fnsave_m108byte | Code::Fsave_m108byte);
        self.plain(i, guest);
        // The fields of the environment: control word, then instruction and
        // operand pointers.
        self.movzx_r32_m16(SCRATCH, Self::m(Register::R15, OFF_GUEST_CW));
        self.mov_m_r16(mem, Register::R8W);
        if long {
            for k in [12, 16, 20, 24] {
                self.must(&Instruction::with2(Code::Mov_rm32_imm32, Self::operand_plus(mem, k), 0u32).unwrap());
            }
        }
        if matches!(i.mnemonic(), Mnemonic::Fnsave | Mnemonic::Fsave) {
            // Initialises it, as fninit.
            self.must(&Instruction::with2(Code::Mov_rm16_imm16, Self::m(Register::R15, OFF_GUEST_CW), 0x37Fu32).unwrap());
        } else {
            // Masks every exception, without touching the flags.
            self.mov_r32_imm(SCRATCH3, 6);
            self.must(&Instruction::with3(Code::VEX_Shrx_r32_rm32_r32, SCRATCH, SCRATCH, SCRATCH3).unwrap());
            self.must(&Instruction::with3(Code::VEX_Shlx_r32_rm32_r32, SCRATCH, SCRATCH, SCRATCH3).unwrap());
            self.lea32(SCRATCH, SCRATCH, 0x3F);
            self.mov_m_r16(Self::m(Register::R15, OFF_GUEST_CW), Register::R8W);
        }
    }

    fn restore_env(&mut self, i: &Instruction, guest: u32) {
        let long = matches!(i.code(), Code::Frstor_m108byte | Code::Fldenv_m28byte);
        if !long || !self.addr_into_arg(i, 28) {
            self.unsupported(i, guest);
            return;
        }
        self.helper(if i.mnemonic() == Mnemonic::Frstor { HELP_FRSTOR } else { HELP_FLDENV }, guest);
    }

    fn xlat(&mut self, i: &Instruction, guest: u32) {
        if addr16(i) {
            self.unsupported(i, guest);
            return;
        }
        let seg = if i.memory_segment() == Register::FS { self.fs_base } else { 0 };
        self.must(&Instruction::with2(Code::Movzx_r32_rm8, SCRATCH, Register::AL).unwrap());
        let m = MemoryOperand::new(Register::EBX, Register::R8D, 1, seg as i32 as i64, if seg != 0 { 4 } else { 0 }, false, Register::None);
        self.must(&Instruction::with2(Code::Lea_r32_m, SCRATCH, m).unwrap());
        if self.mode.trace {
            self.mov_r32_r32(SCRATCH2, SCRATCH);
            self.log(LOG_READ | 1, SCRATCH2);
        }
        self.must(&Instruction::with2(Code::Mov_r8_rm8, Register::AL, Self::gs_m(Register::R8D, 0)).unwrap());
    }

    fn segment_move(&mut self, i: &Instruction, guest: u32) {
        // Reads of a segment register take the value the guest sees, the
        // same as Windows' selectors (the lifter's `segreg`). Nothing the game
        // does loads them.
        if i.op1_kind() != OpKind::Register || !is_segment(i.op1_register()) {
            self.unsupported(i, guest);
            return;
        }
        let sel = selector(i.op1_register());
        if i.op0_kind() == OpKind::Register {
            let r = i.op0_register();
            if r.is_gpr16() {
                self.must(&Instruction::with2(Code::Mov_r16_imm16, r, sel).unwrap());
            } else {
                self.mov_r32_imm(r, sel);
            }
        } else {
            let Some(mem) = self.operand(i) else {
                self.unsupported(i, guest);
                return;
            };
            self.log_mem_write(i, 2);
            self.mov_r32_imm(SCRATCH, sel);
            self.mov_m_r16(mem, Register::R8W);
        }
    }

    /// r8d: the target of an indirect call or jump.
    fn load_target(&mut self, i: &Instruction, guest: u32) -> bool {
        if i.op0_kind() == OpKind::Register {
            if !i.op0_register().is_gpr32() {
                self.unsupported(i, guest);
                return false;
            }
            self.mov_r32_r32(SCRATCH, i.op0_register());
            return true;
        }
        if i.memory_size() != MemorySize::UInt32 && i.memory_size() != MemorySize::DwordOffset {
            self.unsupported(i, guest);
            return false;
        }
        let Some(mem) = self.operand(i) else {
            self.unsupported(i, guest);
            return false;
        };
        self.log_read_of(i, 4);
        self.mov_r32_m(SCRATCH, mem);
        true
    }

    fn cond_branch(&mut self, i: &Instruction, guest: u32, next: u32) {
        let target = i.near_branch_target() as u32;
        match i.mnemonic() {
            Mnemonic::Loop | Mnemonic::Loope | Mnemonic::Loopne | Mnemonic::Jecxz | Mnemonic::Jcxz => {
                let (opcode, wide) = match i.code() {
                    Code::Loop_rel8_32_ECX => (0xE2, true),
                    Code::Loope_rel8_32_ECX => (0xE1, true),
                    Code::Loopne_rel8_32_ECX => (0xE0, true),
                    Code::Jecxz_rel8_32 => (0xE3, true),
                    Code::Jcxz_rel8_32 => (0, false),
                    _ => {
                        self.unsupported(i, guest);
                        return;
                    }
                };
                if wide {
                    // 67h: ecx. Over a jump to the fall-through, to the target's.
                    self.raw(&[0x67]);
                    let taken = self.short(opcode);
                    self.jmp_to(next);
                    self.bind(taken);
                    self.jmp_to(target);
                } else {
                    self.must(&Instruction::with2(Code::Movzx_r32_rm16, SCRATCH, Register::CX).unwrap());
                    self.xchg_r64(Register::R8, Register::RCX);
                    let taken = self.short(0xE3);
                    self.xchg_r64(Register::R8, Register::RCX);
                    self.jmp_to(next);
                    self.bind(taken);
                    self.xchg_r64(Register::R8, Register::RCX);
                    self.jmp_to(target);
                }
            }
            _ => {
                if self.in_code(target) {
                    self.raw(&[0x0F, 0x80 | cc_of(i)]);
                    self.rel32(target);
                } else {
                    // Over the table's jump, on the opposite condition.
                    let over = self.short(0x70 | (cc_of(i) ^ 1));
                    self.mov_r32_imm(SCRATCH, target);
                    self.dispatch();
                    self.bind(over);
                }
                self.jmp_to(next);
            }
        }
    }

    fn stack_op(&mut self, i: &Instruction, guest: u32) {
        match i.mnemonic() {
            Mnemonic::Push => {
                let size = if i.stack_pointer_increment() == -2 { 2 } else { 4 };
                match i.op0_kind() {
                    OpKind::Register => {
                        let r = i.op0_register();
                        if is_segment(r) {
                            self.mov_r32_imm(SCRATCH, selector(r));
                            self.push_value(SCRATCH, size);
                        } else if r == Register::ESP || r == Register::SP {
                            // The value before it changes.
                            self.mov_r32_r32(SCRATCH, Register::ESP);
                            self.push_value(SCRATCH, size);
                        } else {
                            self.push_value(full32(r), size);
                        }
                    }
                    OpKind::Memory => {
                        let Some(mem) = self.operand(i) else {
                            self.unsupported(i, guest);
                            return;
                        };
                        self.log_read_of(i, size);
                        if size == 4 {
                            self.mov_r32_m(SCRATCH3, mem);
                        } else {
                            self.movzx_r32_m16(SCRATCH3, mem);
                        }
                        self.push_value(SCRATCH3, size);
                    }
                    _ => {
                        self.mov_r32_imm(SCRATCH, i.immediate(0) as u32);
                        self.push_value(SCRATCH, size);
                    }
                }
            }
            Mnemonic::Pop => {
                let size: i32 = if i.stack_pointer_increment() == 2 { 2 } else { 4 };
                match i.op0_kind() {
                    OpKind::Register => {
                        let r = i.op0_register();
                        if is_segment(r) {
                            self.unsupported(i, guest);
                        } else if r == Register::ESP {
                            self.log_stack_read(4, 0);
                            self.mov_r32_m(Register::ESP, Self::gs_m(Register::ESP, 0));
                        } else if size == 4 {
                            self.log_stack_read(4, 0);
                            self.mov_r32_m(r, Self::gs_m(Register::ESP, 0));
                            self.lea32(Register::ESP, Register::ESP, 4);
                        } else {
                            self.log_stack_read(2, 0);
                            self.movzx_r32_m16(SCRATCH, Self::gs_m(Register::ESP, 0));
                            self.lea32(Register::ESP, Register::ESP, 2);
                            self.must(&Instruction::with2(Code::Mov_r16_rm16, r, Register::R8W).unwrap());
                        }
                    }
                    OpKind::Memory => {
                        self.log_stack_read(size as u32, 0);
                        if size == 4 {
                            self.mov_r32_m(SCRATCH, Self::gs_m(Register::ESP, 0));
                        } else {
                            self.movzx_r32_m16(SCRATCH, Self::gs_m(Register::ESP, 0));
                        }
                        self.lea32(Register::ESP, Register::ESP, size);
                        // After esp changed: an esp-relative operand means
                        // the new one, as on the CPU. The value stays in r8,
                        // as what the operand needs is r9 and r10.
                        let mut c = *i;
                        if !self.rebase_memory(&mut c) {
                            self.unsupported(i, guest);
                            return;
                        }
                        let mem = Self::memory_of(&c, Register::GS);
                        if self.mode.log_writes {
                            let lea = Self::memory_of(&c, Register::None);
                            self.must(&Instruction::with2(Code::Lea_r32_m, SCRATCH2, lea).unwrap());
                            self.log(LOG_WRITE | size as u32, SCRATCH2);
                        }
                        if size == 4 {
                            self.mov_m_r32(mem, SCRATCH);
                        } else {
                            self.mov_m_r16(mem, Register::R8W);
                        }
                    }
                    _ => self.unsupported(i, guest),
                }
            }
            Mnemonic::Pushad => {
                self.mov_r32_r32(SCRATCH3, Register::ESP);
                for r in [Register::EAX, Register::ECX, Register::EDX, Register::EBX] {
                    self.push_value(r, 4);
                }
                self.push_value(SCRATCH3, 4);
                for r in [Register::EBP, Register::ESI, Register::EDI] {
                    self.push_value(r, 4);
                }
            }
            Mnemonic::Popad => {
                for (k, r) in [Register::EDI, Register::ESI, Register::EBP, Register::None, Register::EBX, Register::EDX, Register::ECX, Register::EAX].into_iter().enumerate() {
                    if r != Register::None {
                        self.log_stack_read(4, 4 * k as i32);
                        self.mov_r32_m(r, Self::gs_m(Register::ESP, 4 * k as i64));
                    }
                }
                self.lea32(Register::ESP, Register::ESP, 32);
            }
            _ => self.unsupported(i, guest),
        }
    }
}

impl StringOp {
    fn of(i: &Instruction, fs_base: u32) -> Self {
        let (kind, step) = match i.code() {
            Code::Movsb_m8_m8 => (StringKind::Movs, 1),
            Code::Movsw_m16_m16 => (StringKind::Movs, 2),
            Code::Movsd_m32_m32 => (StringKind::Movs, 4),
            Code::Stosb_m8_AL => (StringKind::Stos, 1),
            Code::Stosw_m16_AX => (StringKind::Stos, 2),
            Code::Stosd_m32_EAX => (StringKind::Stos, 4),
            Code::Lodsb_AL_m8 => (StringKind::Lods, 1),
            Code::Lodsw_AX_m16 => (StringKind::Lods, 2),
            Code::Lodsd_EAX_m32 => (StringKind::Lods, 4),
            Code::Scasb_AL_m8 => (StringKind::Scas, 1),
            Code::Scasw_AX_m16 => (StringKind::Scas, 2),
            Code::Scasd_EAX_m32 => (StringKind::Scas, 4),
            Code::Cmpsb_m8_m8 => (StringKind::Cmps, 1),
            Code::Cmpsw_m16_m16 => (StringKind::Cmps, 2),
            Code::Cmpsd_m32_m32 => (StringKind::Cmps, 4),
            other => panic!("translator: {other:?} is no string instruction"),
        };
        let addr16 = (0..i.op_count()).any(|k| matches!(i.op_kind(k), OpKind::MemorySegSI | OpKind::MemoryESDI));
        Self {
            kind,
            step,
            rep: i.has_rep_prefix() || i.has_repne_prefix(),
            rep_zf: i.has_rep_prefix(),
            addr16,
            seg_base: if i.memory_segment() == Register::FS { fs_base } else { 0 },
            len: i.len() as u32,
        }
    }
}

/// `fst` or `fstp` of a float or a double (what the NaN comparison asks after).
fn is_float_store(i: &Instruction) -> bool {
    matches!(i.mnemonic(), Mnemonic::Fst | Mnemonic::Fstp)
        && (0..i.op_count()).any(|k| i.op_kind(k) == OpKind::Memory)
        && matches!(i.memory_size(), MemorySize::Float32 | MemorySize::Float64)
}

fn addr16(i: &Instruction) -> bool {
    matches!(i.memory_base(), Register::BX | Register::BP | Register::SI | Register::DI)
        || matches!(i.memory_index(), Register::SI | Register::DI)
        || (i.memory_base() == Register::None && i.memory_index() == Register::None && i.memory_displ_size() == 2)
}

/// What user-mode code may not run, which ends its block too.
fn is_privileged(i: &Instruction) -> bool {
    matches!(
        i.mnemonic(),
        Mnemonic::Hlt
            | Mnemonic::Cli
            | Mnemonic::Sti
            | Mnemonic::In
            | Mnemonic::Out
            | Mnemonic::Insb
            | Mnemonic::Insw
            | Mnemonic::Insd
            | Mnemonic::Outsb
            | Mnemonic::Outsw
            | Mnemonic::Outsd
            | Mnemonic::Lgdt
            | Mnemonic::Lidt
            | Mnemonic::Lldt
            | Mnemonic::Ltr
            | Mnemonic::Clts
            | Mnemonic::Invd
            | Mnemonic::Wbinvd
            | Mnemonic::Invlpg
            | Mnemonic::Rdmsr
            | Mnemonic::Wrmsr
            | Mnemonic::Rdpmc
            | Mnemonic::Lmsw
    )
}

fn is_moffs(i: &Instruction) -> bool {
    matches!(
        i.code(),
        Code::Mov_AL_moffs8 | Code::Mov_AX_moffs16 | Code::Mov_EAX_moffs32 | Code::Mov_moffs8_AL | Code::Mov_moffs16_AX | Code::Mov_moffs32_EAX
    )
}

fn is_segment(r: Register) -> bool {
    matches!(r, Register::ES | Register::CS | Register::SS | Register::DS | Register::FS | Register::GS)
}

/// Windows' selectors, which the guest sees.
fn selector(r: Register) -> u32 {
    match r {
        Register::CS => 0x23,
        Register::FS => 0x53,
        _ => 0x2B,
    }
}

fn is_hint_nop(i: &Instruction) -> bool {
    matches!(i.mnemonic(), Mnemonic::Nop | Mnemonic::Reservednop)
}

fn is_string_form(i: &Instruction) -> bool {
    matches!(
        i.code(),
        Code::Movsb_m8_m8
            | Code::Movsw_m16_m16
            | Code::Movsd_m32_m32
            | Code::Stosb_m8_AL
            | Code::Stosw_m16_AX
            | Code::Stosd_m32_EAX
            | Code::Lodsb_AL_m8
            | Code::Lodsw_AX_m16
            | Code::Lodsd_EAX_m32
            | Code::Scasb_AL_m8
            | Code::Scasw_AX_m16
            | Code::Scasd_EAX_m32
            | Code::Cmpsb_m8_m8
            | Code::Cmpsw_m16_m16
            | Code::Cmpsd_m32_m32
    )
}

/// Whether the instruction ends its block: a control transfer, or one of the
/// others that do.
fn ends_block(i: &Instruction) -> bool {
    !matches!(i.flow_control(), FlowControl::Next) && i.mnemonic() != Mnemonic::Into
        || matches!(i.mnemonic(), Mnemonic::Popfd | Mnemonic::Popf | Mnemonic::Pause)
        || is_privileged(i)
        || (is_string_form(i) && (i.has_rep_prefix() || i.has_repne_prefix()))
}

fn full32(r: Register) -> Register {
    match r {
        Register::AX => Register::EAX,
        Register::CX => Register::ECX,
        Register::DX => Register::EDX,
        Register::BX => Register::EBX,
        Register::SP => Register::ESP,
        Register::BP => Register::EBP,
        Register::SI => Register::ESI,
        Register::DI => Register::EDI,
        other => other,
    }
}

fn reg16(r: Register) -> Register {
    match r {
        Register::EAX => Register::AX,
        Register::ECX => Register::CX,
        Register::EDX => Register::DX,
        Register::EBX => Register::BX,
        Register::ESP => Register::SP,
        Register::EBP => Register::BP,
        Register::ESI => Register::SI,
        Register::EDI => Register::DI,
        Register::R8D => Register::R8W,
        Register::R9D => Register::R9W,
        Register::R10D => Register::R10W,
        other => panic!("translator: no 16-bit form of {other:?}"),
    }
}

/// The condition's low bits of a `jcc`.
fn cc_of(i: &Instruction) -> u8 {
    match i.mnemonic() {
        Mnemonic::Jo => 0,
        Mnemonic::Jno => 1,
        Mnemonic::Jb => 2,
        Mnemonic::Jae => 3,
        Mnemonic::Je => 4,
        Mnemonic::Jne => 5,
        Mnemonic::Jbe => 6,
        Mnemonic::Ja => 7,
        Mnemonic::Js => 8,
        Mnemonic::Jns => 9,
        Mnemonic::Jp => 10,
        Mnemonic::Jnp => 11,
        Mnemonic::Jl => 12,
        Mnemonic::Jge => 13,
        Mnemonic::Jle => 14,
        Mnemonic::Jg => 15,
        other => panic!("translator: no condition of {other:?}"),
    }
}
