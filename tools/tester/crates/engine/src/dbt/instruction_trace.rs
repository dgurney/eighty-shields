//! Batched pre-instruction register snapshots for DIFFTEST_TRACE.

use std::arch::global_asm;
use std::io::Write;
use std::ptr;
use std::sync::{Once, atomic::{AtomicPtr, Ordering}};

use super::Context;

unsafe extern "C" {
    pub(super) fn dbt_record();
}

global_asm!(
    ".text",
    // Record eleven dwords before the instruction. Only a full batch crosses
    // into Rust. The guest owns rsp, DF, and the floating-point registers.
    ".globl dbt_record",
    "dbt_record:",
    "pushfq",
    "mov r10, [r15 + {next}]",
    "mov [r10], r9d",
    "mov [r10 + 4], r8d",
    "mov [r10 + 8], eax",
    "mov [r10 + 12], ecx",
    "mov [r10 + 16], edx",
    "mov [r10 + 20], ebx",
    "mov r8d, [r15 + 0x10]",
    "mov [r10 + 24], r8d",
    "mov [r10 + 28], ebp",
    "mov [r10 + 32], esi",
    "mov [r10 + 36], edi",
    "mov r8d, [rsp]",
    "or r8d, [r15 + 0x28]",
    "mov [r10 + 40], r8d",
    "add r10, 44",
    "mov [r15 + {next}], r10",
    "cmp r10, [r15 + {end}]",
    "jne 3f",
    "cld",
    "push rax",
    "push rcx",
    "push rdx",
    "push rsi",
    "push rdi",
    "push r11",
    "sub rsp, 520",
    "fxsave64 [rsp]",
    "call {flush}",
    "fxrstor64 [rsp]",
    "add rsp, 520",
    "pop r11",
    "pop rdi",
    "pop rsi",
    "pop rdx",
    "pop rcx",
    "pop rax",
    "3:",
    "popfq",
    "ret",
    next = const std::mem::offset_of!(Context, trace_next),
    end = const std::mem::offset_of!(Context, trace_end),
    flush = sym super::run::flush_instructions,
);

#[derive(Clone, Copy, Default)]
#[repr(C)]
struct Record {
    ip: u32,
    size: u32,
    // eax through edi, then the guest's combined hardware and virtual flags.
    fields: [u32; 9],
}
const _: () = assert!(std::mem::size_of::<Record>() == 44);

#[derive(Default)]
pub(super) struct Instructions {
    pub(super) shared_output: bool,
    records: Vec<Record>,
    text: Vec<u8>,
}

const TEMPLATE: &[u8; 136] = b"  uc 00000000 (00) eax=00000000 ecx=00000000 edx=00000000 ebx=00000000 esp=00000000 ebp=00000000 esi=00000000 edi=00000000 efl=00000000\n";

const BATCH: usize = 1024;

thread_local! {
    // Only the interrupted DBT thread can have a pending trace. The assembly
    // publishes its cursor after all fields of a record have been stored.
    static ACTIVE: AtomicPtr<Context> = const { AtomicPtr::new(ptr::null_mut()) };
}

pub(super) fn begin(ctx: *mut Context) {
    static HOOK: Once = Once::new();
    HOOK.call_once(|| {
        let previous = std::panic::take_hook();
        std::panic::set_hook(Box::new(move |info| {
            flush_on_crash();
            previous(info);
        }));
    });
    ACTIVE.with(|active| active.store(ctx, Ordering::Release));
}

pub(super) fn end() {
    ACTIVE.with(|active| active.store(ptr::null_mut(), Ordering::Release));
}

pub(crate) fn flush_on_crash() {
    let ctx = ACTIVE.with(|active| active.swap(ptr::null_mut(), Ordering::AcqRel));
    if ctx.is_null() {
        return;
    }
    // No heap allocation, stderr lock or borrow of the interrupted engine.
    // Removing ACTIVE first prevents recursion if the fatal handler re-enters.
    unsafe {
        let start = ((*ctx).trace_end as *const Record).sub(BATCH);
        let end = ptr::read_volatile(&raw const (*ctx).trace_next) as *const Record;
        let mut line = *TEMPLATE;
        let mut previous = [0; 9];
        let mut record = start;
        while record < end {
            let bytes = (*record).render(&mut line, &mut previous);
            if libc::write(2, bytes.as_ptr().cast(), bytes.len()) != bytes.len() as isize {
                break;
            }
            record = record.add(1);
        }
    }
}

impl Instructions {
    pub(super) fn prepare(&mut self, ctx: &mut Context) {
        if self.records.is_empty() {
            self.records.resize(BATCH, Record::default());
            self.text.reserve(self.records.len() * TEMPLATE.len());
            let range = self.records.as_mut_ptr_range();
            ctx.trace_next = range.start as usize;
            ctx.trace_end = range.end as usize;
        }
    }

    pub(super) fn flush(&mut self, ctx: &mut Context) {
        let start = self.records.as_ptr() as usize;
        let count = (ctx.trace_next - start) / std::mem::size_of::<Record>();
        let mut line = *TEMPLATE;
        // Most instructions change one register or only the flags. Keep the
        // unchanged fields in their printed form between successive lines.
        let mut previous = [0; 9];
        let per_write = if self.shared_output { libc::PIPE_BUF / TEMPLATE.len() } else { BATCH };
        for records in self.records[..count].chunks(per_write) {
            self.text.clear();
            for record in records {
                self.text.extend_from_slice(record.render(&mut line, &mut previous));
            }
            std::io::stderr().write_all(&self.text).expect("write instruction trace");
        }
        ctx.trace_next = start;
    }
}

impl Record {
    fn render<'a>(&self, line: &'a mut [u8; TEMPLATE.len()], previous: &mut [u32; 9]) -> &'a [u8] {
        // Right-align the prefix so both instruction-length widths share
        // the same register fields and each line takes a single copy.
        let skip = usize::from(self.size < 10);
        line[skip..skip + 5].copy_from_slice(b"  uc ");
        encode_hex(self.ip, &mut line[skip + 5..skip + 13]);
        line[15] = b'0' + (self.size / 10) as u8;
        line[13 + skip..15 + skip].copy_from_slice(b" (");
        line[16] = b'0' + (self.size % 10) as u8;
        for (i, field) in line[23..].chunks_mut(13).enumerate() {
            let value = self.fields[i];
            if previous[i] != value {
                encode_hex(value, &mut field[..8]);
                previous[i] = value;
            }
        }
        &line[skip..]
    }
}

fn encode_hex(value: u32, out: &mut [u8]) {
    const DIGITS: &[u8; 16] = b"0123456789abcdef";
    const PAIRS: [[u8; 2]; 256] = {
        let mut pairs = [[0; 2]; 256];
        let mut i = 0;
        while i < 256 {
            pairs[i] = [DIGITS[i >> 4], DIGITS[i & 15]];
            i += 1;
        }
        pairs
    };
    for (byte, pair) in value.to_be_bytes().into_iter().zip(out.chunks_exact_mut(2)) {
        pair.copy_from_slice(&PAIRS[byte as usize]);
    }
}
