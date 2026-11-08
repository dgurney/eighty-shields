//! What translated code and its host share.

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
}

impl Mode {
    pub fn index(self) -> usize {
        self.cover as usize | (self.log_blocks as usize) << 1 | (self.log_writes as usize) << 2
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
    /// An instruction 64-bit mode cannot run that nothing rewrites yet.
    Unsupported { eip: u32 },
}

/// One entry of the event log, in the order the run made them.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum Event {
    Block { ip: u32, esp: u32 },
    Write { address: u32, size: u32, float_store: bool, ip: u32 },
}

/// In the log's first dword of a write's entry, over its size.
pub const LOG_WRITE: u32 = 0x8000_0000;
/// A write by `fst` or `fstp` of a float or a double.
pub const LOG_FLOAT: u32 = 0x4000_0000;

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
    pub _pad: u32,
    pub host_rsp: u64,    // 0x30
    pub helper_rsp: u64,  // 0x38: a stack for pushfq and popfq, as rsp holds esp
    pub exit: u64,        // 0x40: the host code that ends a run
    pub unbase: u64,      // 0x48: minus the guest's base
    pub base: u64,        // 0x50: the guest's base
    pub saved_r11: u64,   // 0x58
    pub saved_r12: u64,   // 0x60
    pub saved_r13: u64,   // 0x68
    pub saved_r14: u64,   // 0x70
    pub fs_base: u32,     // 0x78
    pub _pad2: u32,
    pub temp: u64, // 0x80: 1 when a trap stub ended the run, with r8d and r9d below
    pub exit_r8: u32, // 0x88
    pub exit_r9: u32, // 0x8c
}

pub const OFF_VIRTUAL_FLAGS: i64 = 0x28;
pub const OFF_HELPER_RSP: i64 = 0x38;
pub const OFF_EXIT: i64 = 0x40;
pub const OFF_UNBASE: i64 = 0x48;
pub const OFF_BASE: i64 = 0x50;
pub const OFF_TEMP: i64 = 0x80;
