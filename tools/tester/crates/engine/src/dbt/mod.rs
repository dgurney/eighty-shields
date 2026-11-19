//! Runs the original 32-bit machine code on the host CPU, as the reference the
//! lifted code is compared against.
//!
//! A translator copies x86-32 instructions to x86-64 almost unchanged: the
//! eight guest registers stay in their own host registers (with their upper
//! halves zero), and memory operands get a GS prefix and 32-bit addressing, so
//! that an address wraps at 4 GiB and then lands in the guest's reservation,
//! which GS's base points to. What 64-bit mode lacks or does otherwise (the
//! stack instructions, control flow, string instructions, whose destination
//! takes no segment) is rewritten without touching the flags, using the eight
//! registers the guest cannot name:
//!
//! - r8, r9, r10: scratch
//! - r11: the block limit's probe, which reaches a guard page after the limit
//! - r12: the coverage map, indexed by the guest's address
//! - r13: the event log's next entry, which a guard page bounds
//! - r14: the jump table, a host address per guest address
//! - r15: the [`Context`]
//!
//! Nothing here depends on a state, so translations last for the process.

pub mod context;
pub(crate) mod instruction_trace;
pub mod run;
pub mod translate;

pub use context::{Context, Mode, Stop, Watch};
pub use run::{Engine, X87};
