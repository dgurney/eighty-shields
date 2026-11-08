//! x86-32 blocks to x86-64 ones.

use std::collections::HashMap;

use iced_x86::{
    Code, Decoder, DecoderOptions, Encoder, FlowControl, Instruction, InstructionInfoFactory, MemorySize, Mnemonic,
    OpAccess, OpKind, Register,
};

use super::context::{LOG_FLOAT, LOG_WRITE, Mode, OFF_BASE, OFF_EXIT, OFF_HELPER_RSP, OFF_TEMP, OFF_UNBASE, OFF_VIRTUAL_FLAGS};

const AC: u32 = 0x40000;
const ID: u32 = 0x200000;
const NT: u32 = 0x4000;
const VIRTUAL_FLAGS: u32 = AC | ID | NT;
// The bits popfq takes from the guest: the arithmetic flags and DF.
const REAL_FLAGS: u32 = 0x8D5 | 0x400;

const SCRATCH: Register = Register::R8D;
const SCRATCH2: Register = Register::R9D;
const SCRATCH3: Register = Register::R10D;

/// The largest block, about what QEMU's translation blocks hold.
const MAX_BLOCK_INSNS: usize = 512;

/// What a host address of translated code stands for, for reports of where a
/// run stopped.
pub struct BlockInfo {
    pub guest: u32,
    pub guest_size: u32,
    pub host: u32,
    pub host_size: u32,
    /// (host offset from the block, guest address) of each instruction.
    pub insns: Vec<(u32, u32)>,
}

/// An instruction 64-bit mode cannot run as it is, by its mnemonic and code,
/// with what asks for it: translation goes on, and the run traps if it gets
/// there.
#[derive(Default)]
pub struct Unsupported {
    pub seen: HashMap<(u32, Code), u64>,
}

pub struct Translator<'a> {
    pub code: &'a [u8],
    pub code_base: u32,
    pub fs_base: u32,
    pub mode: Mode,
    /// The host's code.
    pub out: &'a mut [u8],
    pub used: usize,
    /// The host address of the output's start.
    pub out_base: u64,
    /// Offsets of blocks by their guest addresses.
    pub starts: HashMap<u32, u32>,
    pub blocks: Vec<BlockInfo>,
    pub unsupported: Unsupported,
    fixups: Vec<(u32, u32)>,
    work: Vec<u32>,
    /// A `jmp` ending what was written last, and its target's guest address.
    tail_jump: Option<(usize, u32)>,
    pub table: *mut u64,
    factory: InstructionInfoFactory,
    encoder: Encoder,
}

/// A trap's vector for instructions that always trap. The first ones are
/// handled by [`Translator::trap_with`].
pub const TRAP_INVALID: u32 = 6;
pub const TRAP_GP: u32 = 13;

impl<'a> Translator<'a> {
    pub fn new(code: &'a [u8], code_base: u32, fs_base: u32, mode: Mode, out: &'a mut [u8], table: *mut u64) -> Self {
        let out_base = out.as_ptr() as u64;
        Self {
            code,
            code_base,
            fs_base,
            mode,
            out,
            used: 0,
            out_base,
            starts: HashMap::new(),
            blocks: Vec::new(),
            unsupported: Unsupported::default(),
            fixups: Vec::new(),
            work: Vec::new(),
            tail_jump: None,
            table,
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
            if !self.starts.contains_key(&g) {
                self.block(g);
            }
        }
        // Branches to blocks not translated when they were written.
        for (at, target) in std::mem::take(&mut self.fixups) {
            let to = self.starts[&target];
            let rel = to as i64 - (at as i64 + 4);
            self.out[at as usize..at as usize + 4].copy_from_slice(&(rel as i32).to_le_bytes());
        }
        self.out_base + self.starts[&guest] as u64
    }

    fn pos(&self) -> u32 {
        self.used as u32
    }

    fn raw(&mut self, bytes: &[u8]) {
        self.out[self.used..self.used + bytes.len()].copy_from_slice(bytes);
        self.used += bytes.len();
    }

    /// Encodes an instruction as it is.
    fn ins(&mut self, i: &Instruction) -> bool {
        match self.encoder.encode(i, self.out_base + self.used as u64) {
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

    /// A memory operand with the guest's addressing: `[base + index*scale + displ]`,
    /// GS's base added, 32-bit wrap.
    fn gs_m(base: Register, index: Register, scale: u32, displ: i64) -> iced_x86::MemoryOperand {
        let displ_size = if displ != 0 || (base == Register::None && index == Register::None) { 4 } else { 0 };
        iced_x86::MemoryOperand::new(base, index, scale, displ, displ_size, false, Register::GS)
    }

    fn m(base: Register, displ: i64) -> iced_x86::MemoryOperand {
        iced_x86::MemoryOperand::new(base, Register::None, 1, displ, if displ != 0 { 8 } else { 0 }, false, Register::None)
    }

    fn mov_r32_m(&mut self, r: Register, m: iced_x86::MemoryOperand) {
        self.must(&Instruction::with2(Code::Mov_r32_rm32, r, m).unwrap());
    }

    fn mov_m_r32(&mut self, m: iced_x86::MemoryOperand, r: Register) {
        self.must(&Instruction::with2(Code::Mov_rm32_r32, m, r).unwrap());
    }

    fn mov_m_r16(&mut self, m: iced_x86::MemoryOperand, r: Register) {
        self.must(&Instruction::with2(Code::Mov_rm16_r16, m, r).unwrap());
    }

    fn mov_r32_imm(&mut self, r: Register, v: u32) {
        self.must(&Instruction::with2(Code::Mov_r32_imm32, r, v).unwrap());
    }

    fn mov_r32_r32(&mut self, to: Register, from: Register) {
        self.must(&Instruction::with2(Code::Mov_r32_rm32, to, from).unwrap());
    }

    /// `lea r32, [base + displ]`, which leaves the flags. A 32-bit result
    /// zeroes the upper half, which esp's must be.
    fn lea32(&mut self, r: Register, base: Register, displ: i32) {
        let m = iced_x86::MemoryOperand::new(base, Register::None, 1, displ as i64, 4, false, Register::None);
        self.must(&Instruction::with2(Code::Lea_r32_m, r, m).unwrap());
    }

    /// `jmp [r14 + r8*8]`: the jump table, with the guest's target in r8d.
    fn dispatch(&mut self) {
        let m = iced_x86::MemoryOperand::new(Register::R14, Register::R8, 8, 0, 0, false, Register::None);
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
        let at = self.used;
        self.raw(&[0xE9]);
        self.rel32(target);
        self.tail_jump = Some((at, target));
    }

    fn rel32(&mut self, target: u32) {
        let at = self.pos();
        match self.starts.get(&target) {
            Some(&to) => {
                let rel = to as i64 - (at as i64 + 4);
                self.raw(&(rel as i32).to_le_bytes());
            }
            None => {
                self.raw(&[0; 4]);
                self.fixups.push((at, target));
                self.work.push(target);
            }
        }
    }

    /// Ends the run with a trap: `int 0xNN`'s vector or an exception's.
    fn trap(&mut self, vector: u32, guest: u32) {
        // r8d holds the vector, r9d the guest's address; [r15+temp] tells
        // the exit stub it is a trap.
        self.mov_r32_imm(SCRATCH, vector);
        self.mov_r32_imm(SCRATCH2, guest);
        let m = Self::m(Register::R15, OFF_TEMP);
        self.must(&Instruction::with2(Code::Mov_rm64_imm32, m, 1).unwrap());
        self.jmp_exit();
    }

    fn jmp_exit(&mut self) {
        let m = Self::m(Register::R15, OFF_EXIT);
        self.must(&Instruction::with1(Code::Jmp_rm64, m).unwrap());
    }

    /// The entry a run logs for a write of `size` bytes at `[r9d]`.
    fn log_write_r9(&mut self, size: u32, float: bool, guest: u32) {
        let word = LOG_WRITE | if float { LOG_FLOAT } else { 0 } | size;
        let m0 = Self::m(Register::R13, 0);
        self.must(&Instruction::with2(Code::Mov_rm32_imm32, m0, word).unwrap());
        self.mov_m_r32(Self::m(Register::R13, 4), SCRATCH2);
        let m2 = Self::m(Register::R13, 8);
        self.must(&Instruction::with2(Code::Mov_rm32_imm32, m2, guest).unwrap());
        let m3 = iced_x86::MemoryOperand::new(Register::R13, Register::None, 1, 16, 1, false, Register::None);
        self.must(&Instruction::with2(Code::Lea_r64_m, Register::R13, m3).unwrap());
    }

    fn block_prologue(&mut self, guest: u32, id: u32) {
        // The limit's probe: a load from memory that reads as zero, which a
        // guard page ends. A load dirties nothing however long a run is.
        let lea = iced_x86::MemoryOperand::new(Register::R11, Register::None, 1, 1, 1, false, Register::None);
        self.must(&Instruction::with2(Code::Lea_r64_m, Register::R11, lea).unwrap());
        self.must(&Instruction::with2(Code::Mov_r8_rm8, Register::R8L, Self::m(Register::R11, 0)).unwrap());
        if self.mode.cover {
            let m = Self::m(Register::R12, id as i64);
            self.must(&Instruction::with2(Code::Mov_rm8_imm8, m, 1).unwrap());
        }
        if self.mode.log_blocks {
            let m0 = Self::m(Register::R13, 0);
            self.must(&Instruction::with2(Code::Mov_rm32_imm32, m0, guest).unwrap());
            self.mov_m_r32(Self::m(Register::R13, 4), Register::ESP);
            let m2 = Self::m(Register::R13, 8);
            self.must(&Instruction::with2(Code::Mov_rm32_imm32, m2, 0u32).unwrap());
            let m3 = iced_x86::MemoryOperand::new(Register::R13, Register::None, 1, 16, 1, false, Register::None);
            self.must(&Instruction::with2(Code::Lea_r64_m, Register::R13, m3).unwrap());
        }
    }

    /// Writes a guest push of `value` (a register that is no guest stack
    /// pointer's stale copy) of `size` bytes.
    fn push_value(&mut self, value: Register, size: u32, guest: u32) {
        let d = -(size as i64);
        if self.mode.log_writes {
            self.lea32(SCRATCH2, Register::ESP, d as i32);
            self.log_write_r9(size, false, guest);
        }
        let m = Self::gs_m(Register::ESP, Register::None, 1, d);
        if size == 4 {
            self.mov_m_r32(m, value);
        } else {
            let r16 = reg16(value);
            self.mov_m_r16(m, r16);
        }
        self.lea32(Register::ESP, Register::ESP, d as i32);
    }

    /// Switches to the helper stack with the guest's esp in r9.
    fn to_helper_stack(&mut self) {
        self.must(&Instruction::with2(Code::Mov_r64_rm64, Register::R9, Register::RSP).unwrap());
        self.must(&Instruction::with2(Code::Mov_r64_rm64, Register::RSP, Self::m(Register::R15, OFF_HELPER_RSP)).unwrap());
    }

    fn from_helper_stack(&mut self) {
        self.must(&Instruction::with2(Code::Mov_r64_rm64, Register::RSP, Register::R9).unwrap());
    }

    fn pushfq(&mut self) {
        self.raw(&[0x9C]);
    }

    fn popfq(&mut self) {
        self.raw(&[0x9D]);
    }

    /// `pushfd` or `pushf`.
    fn guest_pushf(&mut self, size: u32, guest: u32) {
        self.to_helper_stack();
        // The flags in r8, and a copy on the helper stack, to get them back
        // after the or below.
        self.pushfq();
        self.must(&Instruction::with1(Code::Pop_r64, Register::R8).unwrap());
        self.must(&Instruction::with1(Code::Push_r64, Register::R8).unwrap());
        self.must(&Instruction::with2(Code::Or_r32_rm32, SCRATCH, Self::m(Register::R15, OFF_VIRTUAL_FLAGS)).unwrap());
        // Write below the guest's esp, in r9.
        let d = -(size as i64);
        if self.mode.log_writes {
            // r9 holds esp here; keep it in r10.
            self.mov_r32_r32(SCRATCH3, SCRATCH2);
            self.lea32(SCRATCH2, SCRATCH3, d as i32);
            self.log_write_r9(size, false, guest);
            self.mov_r32_r32(SCRATCH2, SCRATCH3);
        }
        let m = Self::gs_m(Register::R9D, Register::None, 1, d);
        if size == 4 {
            self.mov_m_r32(m, SCRATCH);
        } else {
            self.mov_m_r16(m, Register::R8W);
        }
        self.lea32(SCRATCH2, SCRATCH2, d as i32);
        self.popfq();
        self.from_helper_stack();
    }

    /// `popfd` or `popf`.
    fn guest_popf(&mut self, size: u32) {
        if size == 4 {
            self.mov_r32_m(SCRATCH, Self::gs_m(Register::ESP, Register::None, 1, 0));
        } else {
            self.must(&Instruction::with2(Code::Movzx_r32_rm16, SCRATCH, Self::gs_m(Register::ESP, Register::None, 1, 0)).unwrap());
        }
        self.lea32(Register::ESP, Register::ESP, size as i32);
        // What the guest set of the bits the hardware does not hold; with a
        // 16-bit popf, those above it stay.
        self.mov_r32_r32(SCRATCH3, SCRATCH);
        self.to_helper_stack();
        // These change the flags, which the popfq below replaces.
        self.must(&Instruction::with2(Code::And_rm32_imm32, SCRATCH3, VIRTUAL_FLAGS & if size == 4 { !0 } else { 0xFFFF }).unwrap());
        if size == 2 {
            let m = Self::m(Register::R15, OFF_VIRTUAL_FLAGS);
            self.must(&Instruction::with2(Code::And_rm32_imm32, m, !0xFFFFu32).unwrap());
            self.must(&Instruction::with2(Code::Or_rm32_r32, m, SCRATCH3).unwrap());
        } else {
            self.mov_m_r32(Self::m(Register::R15, OFF_VIRTUAL_FLAGS), SCRATCH3);
        }
        self.must(&Instruction::with2(Code::And_rm32_imm32, SCRATCH, REAL_FLAGS).unwrap());
        self.must(&Instruction::with2(Code::Or_rm32_imm32, SCRATCH, 0x202u32).unwrap());
        self.must(&Instruction::with1(Code::Push_r64, Register::R8).unwrap());
        self.popfq();
        self.from_helper_stack();
    }

    /// The memory operand as the guest addresses it, with GS. A guest's FS is
    /// its base added by hand, as GS holds the guest's: returns false where
    /// that took scratch registers an operand of the instruction forbids.
    fn rebase_memory(&mut self, i: &mut Instruction) -> bool {
        if i.memory_segment() == Register::FS {
            // [r8d], after adding FS's base to the address.
            let m = iced_x86::MemoryOperand::new(
                i.memory_base(),
                i.memory_index(),
                i.memory_index_scale(),
                i.memory_displacement64() as i32 as i64,
                4,
                false,
                Register::None,
            );
            self.must(&Instruction::with2(Code::Lea_r32_m, SCRATCH, m).unwrap());
            self.lea32(SCRATCH, Register::R8, self.fs_base as i32);
            // A REX prefix (r8d's) cannot go with ah, bh, ch or dh.
            for k in 0..i.op_count() {
                if i.op_kind(k) == OpKind::Register && matches!(i.op_register(k), Register::AH | Register::BH | Register::CH | Register::DH) {
                    return false;
                }
            }
            i.set_memory_base(Register::R8D);
            i.set_memory_index(Register::None);
            i.set_memory_index_scale(1);
            i.set_memory_displ_size(0);
            i.set_memory_displacement64(0);
        } else if matches!(i.memory_base(), Register::BX | Register::BP | Register::SI | Register::DI)
            || matches!(i.memory_index(), Register::SI | Register::DI)
            || (i.memory_base() == Register::None && i.memory_index() == Register::None && i.memory_displ_size() == 2)
        {
            return false; // 16-bit addressing
        }
        i.set_segment_prefix(Register::GS);
        true
    }

    fn scratch_memory_of(&mut self, i: &Instruction) -> iced_x86::MemoryOperand {
        // An operand already rebased.
        iced_x86::MemoryOperand::new(
            i.memory_base(),
            i.memory_index(),
            i.memory_index_scale(),
            i.memory_displacement64() as i32 as i64,
            i.memory_displ_size(),
            false,
            Register::None,
        )
    }

    /// An instruction that only computes and uses memory operands, as it is
    /// but for its segment.
    fn plain(&mut self, orig: &Instruction, guest: u32) {
        let mut i = *orig;
        let has_memory = (0..i.op_count()).any(|k| i.op_kind(k) == OpKind::Memory);
        if has_memory && i.mnemonic() != Mnemonic::Lea && !is_hint_nop(&i) {
            if !self.rebase_memory(&mut i) {
                self.unsupported(orig, guest);
                return;
            }
            if self.mode.log_writes {
                self.log_writes_of(orig, &i, guest);
            }
        } else if i.mnemonic() == Mnemonic::Lea && (matches!(i.memory_base(), Register::BX | Register::BP | Register::SI | Register::DI)) {
            self.unsupported(orig, guest);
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

    fn log_writes_of(&mut self, orig: &Instruction, rebased: &Instruction, guest: u32) {
        let info = self.factory.info(orig);
        let mut writes = 0;
        for m in info.used_memory() {
            if matches!(m.access(), OpAccess::Write | OpAccess::CondWrite | OpAccess::ReadWrite | OpAccess::ReadCondWrite) {
                writes += m.memory_size().size().max(1) as u32;
            }
        }
        if writes == 0 {
            return;
        }
        let mem = self.scratch_memory_of(rebased);
        self.must(&Instruction::with2(Code::Lea_r32_m, SCRATCH2, mem).unwrap());
        let float = orig.mnemonic_is_float_store();
        self.log_write_r9(writes, float, guest);
    }

    fn unsupported(&mut self, i: &Instruction, guest: u32) {
        *self.unsupported.seen.entry((guest, i.code())).or_default() += 1;
        // r10d says what stopped it: not an interrupt of the guest's.
        self.trap(0xFFFF_FFFF, guest);
    }

    /// Whether an instruction reads or writes memory through ES:EDI or
    /// DS:ESI, which needs host pointers, as 64-bit mode's ES has no base.
    fn string_op(&mut self, i: &Instruction, guest: u32) {
        let (step, writes): (u32, bool) = match i.code() {
            Code::Movsb_m8_m8 | Code::Stosb_m8_AL => (1, true),
            Code::Movsw_m16_m16 | Code::Stosw_m16_AX => (2, true),
            Code::Movsd_m32_m32 | Code::Stosd_m32_EAX => (4, true),
            Code::Cmpsb_m8_m8 | Code::Scasb_AL_m8 | Code::Lodsb_AL_m8 => (1, false),
            Code::Cmpsw_m16_m16 | Code::Scasw_AX_m16 | Code::Lodsw_AX_m16 => (2, false),
            Code::Cmpsd_m32_m32 | Code::Scasd_EAX_m32 | Code::Lodsd_EAX_m32 => (4, false),
            _ => {
                self.unsupported(i, guest);
                return;
            }
        };
        if i.memory_segment() == Register::FS {
            self.unsupported(i, guest);
            return;
        }
        let (op, uses_esi, uses_edi): (u8, bool, bool) = match i.code() {
            Code::Movsb_m8_m8 | Code::Movsw_m16_m16 | Code::Movsd_m32_m32 => (0xA4, true, true),
            Code::Cmpsb_m8_m8 | Code::Cmpsw_m16_m16 | Code::Cmpsd_m32_m32 => (0xA6, true, true),
            Code::Stosb_m8_AL | Code::Stosw_m16_AX | Code::Stosd_m32_EAX => (0xAA, false, true),
            Code::Lodsb_AL_m8 | Code::Lodsw_AX_m16 | Code::Lodsd_EAX_m32 => (0xAC, true, false),
            _ => (0xAE, false, true),
        };
        let rep = i.has_rep_prefix() || i.has_repne_prefix();
        // A rep's iterations are blocks of their own to the limit.
        if rep {
            let m = iced_x86::MemoryOperand::new(Register::R11, Register::RCX, 1, 0, 0, false, Register::None);
            self.must(&Instruction::with2(Code::Lea_r64_m, Register::R11, m).unwrap());
        }
        self.must(&Instruction::with2(Code::Mov_r64_rm64, Register::R10, Self::m(Register::R15, OFF_BASE)).unwrap());
        if uses_esi {
            let m = iced_x86::MemoryOperand::new(Register::RSI, Register::R10, 1, 0, 0, false, Register::None);
            self.must(&Instruction::with2(Code::Lea_r64_m, Register::RSI, m).unwrap());
        }
        if uses_edi {
            let m = iced_x86::MemoryOperand::new(Register::RDI, Register::R10, 1, 0, 0, false, Register::None);
            self.must(&Instruction::with2(Code::Lea_r64_m, Register::RDI, m).unwrap());
        }
        if self.mode.log_writes && writes {
            // Remember where the destination starts: the log's entry comes
            // after, when the instruction's end shows the other bound
            // whichever way DF sent it.
            self.must(&Instruction::with2(Code::Mov_r64_rm64, Register::R9, Register::RDI).unwrap());
        }
        // The host's string instruction, on 64-bit pointers.
        let mut b: Vec<u8> = Vec::with_capacity(4);
        if i.has_rep_prefix() {
            b.push(0xF3);
        }
        if i.has_repne_prefix() {
            b.push(0xF2);
        }
        if step == 2 {
            b.push(0x66);
        }
        b.push(if step == 1 { op } else { op + 1 });
        self.raw(&b);
        self.must(&Instruction::with2(Code::Mov_r64_rm64, Register::R10, Self::m(Register::R15, OFF_UNBASE)).unwrap());
        if self.mode.log_writes && writes {
            // [min, max) of the two ends, in guest addresses, with no flags
            // touched: the entry takes both, as a write from each end, which
            // the reader of the log treats as one range.
            let m = iced_x86::MemoryOperand::new(Register::R9, Register::R10, 1, 0, 0, false, Register::None);
            self.must(&Instruction::with2(Code::Lea_r64_m, Register::R9, m).unwrap());
            // 0 as the size marks a range; its other end follows.
            self.log_write_r9(0, false, guest);
            self.lea_log_rdi();
        }
        if uses_esi {
            let m = iced_x86::MemoryOperand::new(Register::RSI, Register::R10, 1, 0, 0, false, Register::None);
            self.must(&Instruction::with2(Code::Lea_r64_m, Register::RSI, m).unwrap());
            self.must(&Instruction::with2(Code::Mov_r32_rm32, Register::ESI, Register::ESI).unwrap());
        }
        if uses_edi {
            let m = iced_x86::MemoryOperand::new(Register::RDI, Register::R10, 1, 0, 0, false, Register::None);
            self.must(&Instruction::with2(Code::Lea_r64_m, Register::RDI, m).unwrap());
            self.must(&Instruction::with2(Code::Mov_r32_rm32, Register::EDI, Register::EDI).unwrap());
        }
    }

    /// The other end of a string instruction's range (`log_write_r9(0, ...)`).
    fn lea_log_rdi(&mut self) {
        let m = iced_x86::MemoryOperand::new(Register::RDI, Register::R10, 1, 0, 0, false, Register::None);
        self.must(&Instruction::with2(Code::Lea_r64_m, Register::R9, m).unwrap());
        self.log_write_r9(0, false, 0);
    }

    fn block(&mut self, guest: u32) {
        // A jump to here from right before it is no jump.
        if let Some((at, target)) = self.tail_jump.take() {
            if target == guest && at + 5 == self.used && self.fixups.last() == Some(&(at as u32 + 1, guest)) {
                self.fixups.pop();
                self.used = at;
            }
        }
        let id = self.blocks.len() as u32;
        let start = self.pos();
        self.starts.insert(guest, start);
        unsafe { *self.table.add(guest as usize) = self.out_base + start as u64 };
        self.block_prologue(guest, id);

        let off = (guest - self.code_base) as usize;
        let mut decoder = Decoder::with_ip(32, &self.code[off..], guest as u64, DecoderOptions::NONE);
        let mut insns = Vec::new();
        let mut size = 0u32;
        let mut count = 0;
        let mut fall: Option<u32> = None;
        loop {
            let i = decoder.decode();
            let ip = i.ip32();
            insns.push((self.pos() - start, ip));
            if i.is_invalid() {
                // At the code's end the decoder runs out: what a guest fetch
                // past the end finds is the padding of the region.
                self.trap(TRAP_INVALID, ip);
                size += 1;
                break;
            }
            let len = i.len() as u32;
            let next = ip.wrapping_add(len);
            size += len;
            count += 1;
            if !self.instruction(&i, ip, next) {
                break;
            }
            if self.starts.contains_key(&next) || count >= MAX_BLOCK_INSNS || (next & 0xFFF) < (ip & 0xFFF) {
                fall = Some(next);
                break;
            }
            // A rep or a popf ends its block, as they do QEMU's.
            if ends_block(&i) {
                fall = Some(next);
                break;
            }
        }
        if let Some(next) = fall {
            self.jmp_to(next);
        }
        self.blocks.push(BlockInfo {
            guest,
            guest_size: size,
            host: start,
            host_size: self.pos() - start,
            insns,
        });
    }

    /// One instruction; false if it ended the block.
    fn instruction(&mut self, i: &Instruction, guest: u32, next: u32) -> bool {
        let m = i.mnemonic();
        match i.flow_control() {
            FlowControl::UnconditionalBranch => {
                if matches!(i.op0_kind(), OpKind::NearBranch32 | OpKind::NearBranch16) {
                    self.jmp_to(i.near_branch32());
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
                self.push_value(SCRATCH, 4, guest);
                self.work.push(next);
                self.jmp_to(i.near_branch32());
                return false;
            }
            FlowControl::IndirectCall => {
                if !self.load_target(i, guest) {
                    return false;
                }
                self.mov_r32_imm(SCRATCH3, next);
                self.push_value(SCRATCH3, 4, guest);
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
                self.mov_r32_m(SCRATCH, Self::gs_m(Register::ESP, Register::None, 1, 0));
                self.lea32(Register::ESP, Register::ESP, pop);
                self.dispatch();
                return false;
            }
            FlowControl::Interrupt => {
                if matches!(m, Mnemonic::Into) {
                    // Only with OF: a jump over the trap.
                    self.raw(&[0x71]);
                    let at = self.used;
                    self.raw(&[0]);
                    self.trap(4, guest);
                    self.out[at] = (self.used - at - 1) as u8;
                    return true;
                }
                let vector = match m {
                    Mnemonic::Int3 => 3,
                    Mnemonic::Int => i.immediate8() as u32,
                    Mnemonic::Int1 => 1,
                    _ => TRAP_GP,
                };
                self.trap(vector, guest);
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
            Mnemonic::Pushfd | Mnemonic::Pushf => self.guest_pushf(if m == Mnemonic::Pushfd { 4 } else { 2 }, guest),
            Mnemonic::Popfd | Mnemonic::Popf => self.guest_popf(if m == Mnemonic::Popfd { 4 } else { 2 }),
            Mnemonic::Leave => {
                if i.code() != Code::Leaved {
                    self.unsupported(i, guest);
                } else {
                    self.mov_r32_m(SCRATCH, Self::gs_m(Register::EBP, Register::None, 1, 0));
                    self.lea32(Register::ESP, Register::EBP, 4);
                    self.mov_r32_r32(Register::EBP, SCRATCH);
                }
            }
            _ if is_string_form(i) => self.string_op(i, guest),
            Mnemonic::Hlt | Mnemonic::Cli | Mnemonic::Sti | Mnemonic::In | Mnemonic::Out | Mnemonic::Insb | Mnemonic::Insw
            | Mnemonic::Insd | Mnemonic::Outsb | Mnemonic::Outsw | Mnemonic::Outsd | Mnemonic::Syscall | Mnemonic::Sysenter
            | Mnemonic::Sysexit | Mnemonic::Sysret | Mnemonic::Lgdt | Mnemonic::Lidt | Mnemonic::Lldt | Mnemonic::Ltr
            | Mnemonic::Clts | Mnemonic::Invd | Mnemonic::Wbinvd | Mnemonic::Invlpg | Mnemonic::Rdmsr | Mnemonic::Wrmsr
            | Mnemonic::Rdpmc | Mnemonic::Lmsw => self.trap(TRAP_GP, guest),
            Mnemonic::Mov
                if (i.op0_kind() == OpKind::Register && is_segment(i.op0_register()))
                    || (i.op1_kind() == OpKind::Register && is_segment(i.op1_register())) =>
            {
                self.segment_move(i, guest)
            }
            _ => self.plain(i, guest),
        }
        true
    }

    fn segment_move(&mut self, i: &Instruction, guest: u32) {
        // Reads of a segment register take the value the guest sees, the
        // same as Windows' selectors (`lift.py`'s SEGREG). Writes are for the
        // validation to show up: nothing the game does loads them.
        if i.op1_kind() != OpKind::Register || !is_segment(i.op1_register()) {
            self.unsupported(i, guest);
            return;
        }
        let sel = match i.op1_register() {
            Register::CS => 0x23,
            Register::FS => 0x53,
            _ => 0x2B,
        };
        if i.op0_kind() == OpKind::Register {
            let r = i.op0_register();
            if r.is_gpr16() {
                self.must(&Instruction::with2(Code::Mov_r16_imm16, r, sel as u32).unwrap());
            } else {
                self.mov_r32_imm(r, sel as u32);
            }
        } else {
            self.mov_r32_imm(SCRATCH2, sel as u32);
            let mut c = *i;
            if !self.rebase_memory(&mut c) {
                self.unsupported(i, guest);
                return;
            }
            let mem = self.scratch_memory_of(&c);
            let with_seg = iced_x86::MemoryOperand::new(mem.base, mem.index, mem.scale, mem.displacement, mem.displ_size, false, Register::GS);
            self.mov_m_r16(with_seg, Register::R9W);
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
        let mut c = *i;
        if !self.rebase_memory(&mut c) {
            self.unsupported(i, guest);
            return false;
        }
        let m = self.scratch_memory_of(&c);
        let with_seg = iced_x86::MemoryOperand::new(m.base, m.index, m.scale, m.displacement, m.displ_size, false, Register::GS);
        self.mov_r32_m(SCRATCH, with_seg);
        true
    }

    fn cond_branch(&mut self, i: &Instruction, guest: u32, next: u32) {
        let target = i.near_branch32();
        match i.mnemonic() {
            Mnemonic::Loop | Mnemonic::Loope | Mnemonic::Loopne | Mnemonic::Jecxz | Mnemonic::Jcxz => {
                let opcode = match i.mnemonic() {
                    Mnemonic::Loop => 0xE2,
                    Mnemonic::Loope => 0xE1,
                    Mnemonic::Loopne => 0xE0,
                    Mnemonic::Jecxz => 0xE3,
                    _ => {
                        self.unsupported(i, guest);
                        return;
                    }
                };
                // 67h: ecx. Over a jump to the fall-through, to the target's.
                self.raw(&[0x67, opcode, 0x05]);
                self.raw(&[0xE9]);
                self.rel32(next);
                self.jmp_to(target);
                self.work.push(next);
            }
            _ => {
                if self.in_code(target) {
                    self.raw(&[0x0F, 0x80 | cc_of(i)]);
                    self.rel32(target);
                } else {
                    // Over the table's jump, on the opposite condition.
                    let over = self.used + 1;
                    self.raw(&[0x70 | (cc_of(i) ^ 1), 0]);
                    self.mov_r32_imm(SCRATCH, target);
                    self.dispatch();
                    self.out[over] = (self.used - over - 1) as u8;
                }
                self.jmp_to(next);
            }
        }
    }

    fn stack_op(&mut self, i: &Instruction, guest: u32) {
        let info = self.factory.info(i);
        let _ = &info;
        match i.mnemonic() {
            Mnemonic::Push => {
                let size = if i.stack_pointer_increment() == -2 { 2 } else { 4 };
                match i.op0_kind() {
                    OpKind::Register => {
                        let r = i.op0_register();
                        if is_segment(r) {
                            let sel = match r {
                                Register::CS => 0x23,
                                Register::FS => 0x53,
                                _ => 0x2B,
                            };
                            self.mov_r32_imm(SCRATCH, sel);
                            self.push_value(SCRATCH, size, guest);
                        } else if r == Register::ESP || r == Register::SP {
                            // The value before it changes.
                            self.mov_r32_r32(SCRATCH, Register::ESP);
                            self.push_value(SCRATCH, size, guest);
                        } else {
                            let full = full32(r);
                            self.push_value(full, size, guest);
                        }
                    }
                    OpKind::Memory => {
                        let mut c = *i;
                        if !self.rebase_memory(&mut c) {
                            self.unsupported(i, guest);
                            return;
                        }
                        let m = self.scratch_memory_of(&c);
                        let with_seg = iced_x86::MemoryOperand::new(m.base, m.index, m.scale, m.displacement, m.displ_size, false, Register::GS);
                        if size == 4 {
                            self.mov_r32_m(SCRATCH3, with_seg);
                        } else {
                            self.must(&Instruction::with2(Code::Movzx_r32_rm16, SCRATCH3, with_seg).unwrap());
                        }
                        self.push_value(SCRATCH3, size, guest);
                    }
                    _ => {
                        self.mov_r32_imm(SCRATCH, i.immediate(0) as u32);
                        self.push_value(SCRATCH, size, guest);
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
                            self.mov_r32_m(Register::ESP, Self::gs_m(Register::ESP, Register::None, 1, 0));
                        } else if size == 4 {
                            self.mov_r32_m(r, Self::gs_m(Register::ESP, Register::None, 1, 0));
                            self.lea32(Register::ESP, Register::ESP, 4);
                        } else if r == Register::SP {
                            self.must(&Instruction::with2(Code::Mov_r16_rm16, Register::SP, Self::gs_m(Register::ESP, Register::None, 1, 0)).unwrap());
                        } else {
                            self.must(&Instruction::with2(Code::Mov_r16_rm16, r, Self::gs_m(Register::ESP, Register::None, 1, 0)).unwrap());
                            self.lea32(Register::ESP, Register::ESP, 2);
                        }
                    }
                    OpKind::Memory => {
                        if size == 4 {
                            self.mov_r32_m(SCRATCH, Self::gs_m(Register::ESP, Register::None, 1, 0));
                        } else {
                            self.must(&Instruction::with2(Code::Movzx_r32_rm16, SCRATCH, Self::gs_m(Register::ESP, Register::None, 1, 0)).unwrap());
                        }
                        self.lea32(Register::ESP, Register::ESP, size);
                        let mut c = *i;
                        // After esp changed: an esp-relative operand means
                        // the new one, as on the CPU. SCRATCH keeps the value
                        // across rebase's use of r8 for fs: only for fs.
                        if c.memory_segment() == Register::FS {
                            self.unsupported(i, guest);
                            return;
                        }
                        if !self.rebase_memory(&mut c) {
                            self.unsupported(i, guest);
                            return;
                        }
                        let m = self.scratch_memory_of(&c);
                        let with_seg = iced_x86::MemoryOperand::new(m.base, m.index, m.scale, m.displacement, m.displ_size, false, Register::GS);
                        if self.mode.log_writes {
                            self.must(&Instruction::with2(Code::Lea_r32_m, SCRATCH2, iced_x86::MemoryOperand::new(m.base, m.index, m.scale, m.displacement, m.displ_size, false, Register::None)).unwrap());
                            self.log_write_r9(size as u32, false, guest);
                        }
                        if size == 4 {
                            self.mov_m_r32(with_seg, SCRATCH);
                        } else {
                            self.mov_m_r16(with_seg, Register::R8W);
                        }
                    }
                    _ => self.unsupported(i, guest),
                }
            }
            Mnemonic::Pushad => {
                self.mov_r32_r32(SCRATCH3, Register::ESP);
                for r in [Register::EAX, Register::ECX, Register::EDX, Register::EBX] {
                    self.push_value(r, 4, guest);
                }
                self.push_value(SCRATCH3, 4, guest);
                for r in [Register::EBP, Register::ESI, Register::EDI] {
                    self.push_value(r, 4, guest);
                }
            }
            Mnemonic::Popad => {
                for (k, r) in [Register::EDI, Register::ESI, Register::EBP, Register::None, Register::EBX, Register::EDX, Register::ECX, Register::EAX].into_iter().enumerate() {
                    if r != Register::None {
                        self.mov_r32_m(r, Self::gs_m(Register::ESP, Register::None, 1, 4 * k as i64));
                    }
                }
                self.lea32(Register::ESP, Register::ESP, 32);
            }
            _ => self.unsupported(i, guest),
        }
    }
}

trait FloatStore {
    fn mnemonic_is_float_store(&self) -> bool;
}

impl FloatStore for Instruction {
    /// `fst` or `fstp` of a float or a double (what the driver's NaN
    /// comparison asks after).
    fn mnemonic_is_float_store(&self) -> bool {
        matches!(self.mnemonic(), Mnemonic::Fst | Mnemonic::Fstp)
            && (0..self.op_count()).any(|k| self.op_kind(k) == OpKind::Memory)
            && matches!(self.memory_size(), MemorySize::Float32 | MemorySize::Float64)
    }
}

fn is_segment(r: Register) -> bool {
    matches!(r, Register::ES | Register::CS | Register::SS | Register::DS | Register::FS | Register::GS)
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

fn ends_block(i: &Instruction) -> bool {
    matches!(i.mnemonic(), Mnemonic::Popfd | Mnemonic::Popf)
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
