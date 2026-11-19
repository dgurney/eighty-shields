//! What translated code and its host share.

use std::collections::HashSet;

/// What a translation's instrumentation records. Each combination has its
/// own translations and jump table, so a test pays only for what it asks.
#[derive(Clone, Copy, PartialEq, Eq, Hash, Debug, Default)]
pub struct Mode {
    /// Marks each block that runs in the coverage map.
    pub cover: bool,
    /// Logs each block with the esp it starts with.
    pub log_blocks: bool,
    /// Logs each memory write.
    pub log_writes: bool,
    /// Logs each memory read too, each access by itself and with the address
    /// of its instruction: the second fill's traces.
    pub trace: bool,
    /// Prints each instruction with the registers (DIFFTEST_TRACE).
    pub print: bool,
    /// With `log_blocks`: leaves out the blocks that only Folds reads and that change
    /// nothing for it (Zone), which are most of a run's events.
    pub sparse_blocks: bool,
}

impl Mode {
    pub const COUNT: usize = 64;

    pub fn index(self) -> usize {
        self.cover as usize
            | (self.log_blocks as usize) << 1
            | (self.log_writes as usize) << 2
            | (self.trace as usize) << 3
            | (self.print as usize) << 4
            | (self.sparse_blocks as usize) << 5
    }

    pub fn of_index(k: usize) -> Self {
        Self { cover: k & 1 != 0, log_blocks: k & 2 != 0, log_writes: k & 4 != 0, trace: k & 8 != 0, print: k & 16 != 0, sparse_blocks: k & 32 != 0 }
    }
}

/// A copy of a game function, of any test of the process. A run's events tell Folds of
/// the block it enters when its copy or frame may change. One that a direct jump reaches
/// from a block that leaves esp as it found it, within the same zone, and that is no copy's
/// entry, cannot change them: Folds would find that it stays in its copy or the code
/// between copies, with the same esp as the block before, which it has looked at.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub struct Zone {
    pub base: u32,
    pub size: u32,
    pub entry: u32,
}

/// What a check asks of its runs beyond the tests' instrumentation. By default
/// nothing, and translations are what they would be without it. Set before the
/// first run: translations last for the process.
pub struct Watch {
    /// The instructions before which `hook` runs.
    pub sites: HashSet<u32>,
    /// Takes a site's address and the guest's registers there.
    pub hook: Box<dyn FnMut(u32, &[u32; 8])>,
}

impl Default for Watch {
    fn default() -> Self {
        Self { sites: HashSet::new(), hook: Box::new(|_, _| {}) }
    }
}

/// Why a run stopped.
#[derive(Clone, Copy, PartialEq, Eq, Debug, Default)]
pub enum Stop {
    /// It returned to the magic address.
    #[default]
    Returned,
    /// An exception or an `int`, by its vector.
    Interrupt(u32),
    /// An access outside what the guest can touch.
    Fault { address: u32, read: bool },
    /// Control left the code.
    Wild { address: u32 },
    /// The block limit.
    Limit,
    /// An instruction nothing here runs. A run that gets there shows it in
    /// its status, so it fails rather than passes by accident.
    Unsupported { eip: u32 },
}

// An entry of the event log is two dwords: a word whose top two bits tell its
// kind, and an address or esp. A block has its address in the word, and the
// esp it starts with after it. Its address fits, as the code is below 1 GiB
// (the magic address).
pub const LOG_KIND: u32 = 0xC000_0000;
/// In the word: the size, and with it the flags below.
pub const LOG_WRITE: u32 = 0;
pub const LOG_READ: u32 = 0x4000_0000;
pub const LOG_BLOCK: u32 = 0x8000_0000;
/// The address of the instruction whose accesses follow (Mode::trace).
pub const LOG_EIP: u32 = 0xC000_0000;
/// A write by `fst` or `fstp` of a float or a double.
pub const LOG_FLOAT: u32 = 0x2000_0000;
/// A string instruction's writes: its first destination, then in an entry of
/// its own where the destination ended up. Over these bits, the step.
pub const LOG_RANGE: u32 = 0x1000_0000;
pub const LOG_SIZE: u32 = 0x0FFF_FFFF;

/// The fields translated code reads through r15. The offsets are its ABI.
#[repr(C)]
#[derive(Default)]
pub struct Context {
    // In the order of the guest's register numbers: eax, ecx, edx, ebx, esp,
    // ebp, esi, edi.
    pub regs: [u32; 8], // 0x00
    pub flags: u64,     // 0x20: the hardware's
    // The bits of EFLAGS the hardware must not hold: AC would fault on
    // unaligned accesses, and sigreturn does not restore ID and NT.
    pub virtual_flags: u32, // 0x28
    // The control word the guest sees: the hardware's keeps every exception
    // masked, as the lifted code has none.
    pub guest_cw: u16,   // 0x2c
    pub cw_temp: u16,    // 0x2e: what fldcw loads
    pub host_rsp: u64,   // 0x30
    pub helper_rsp: u64, // 0x38: a stack for pushfq and popfq, as rsp holds esp
    pub exit: u64,       // 0x40: the host code that ends a run
    pub unbase: u64,     // 0x48: minus the guest's base
    pub base: u64,       // 0x50: the guest's base
    pub saved_r11: u64,  // 0x58
    pub saved_r12: u64,  // 0x60
    pub saved_r13: u64,  // 0x68
    pub saved_r14: u64,  // 0x70
    pub helper: u64,     // 0x78: the host code that calls a helper
    pub resume: u64,     // 0x80: where a helper returns to
    pub arg: u32,        // 0x88: a helper's address
    pub guest_mxcsr: u32, // 0x8c
    pub limit_end: u64,  // 0x90: where the block limit's probe faults
    pub record_instruction: u64,
    pub trace_next: usize,
    pub trace_end: usize,
}

pub const OFF_VIRTUAL_FLAGS: i64 = 0x28;
pub const OFF_GUEST_CW: i64 = 0x2C;
pub const OFF_CW_TEMP: i64 = 0x2E;
pub const OFF_HELPER_RSP: i64 = 0x38;
pub const OFF_UNBASE: i64 = 0x48;
pub const OFF_BASE: i64 = 0x50;
pub const OFF_HELPER: i64 = 0x78;
pub const OFF_ARG: i64 = 0x88;
pub const OFF_GUEST_MXCSR: i64 = 0x8C;
