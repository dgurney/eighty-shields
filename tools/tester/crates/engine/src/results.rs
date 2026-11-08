//! What a test's run tells: to the tester's shared memory, or as the text lines
//! that the Python tester reads (driver.rs's head says what they mean).

use std::io::Write;

use crate::fillcheck::{Apart, FillCounts};

#[derive(Default, Clone, Copy, PartialEq, Eq, Debug)]
#[repr(C)]
pub struct Counts {
    pub pass: u32,
    pub fail: u32,
    pub trapped: u32,
    pub inconclusive: u32,
    pub uc_wrong: u32,
    pub known: u32,
}

pub trait Sink {
    /// A state that differs: `fields` starts with a space, and `faults` are the
    /// sides' fault addresses, where it says them.
    fn differs(&mut self, known: bool, id: u32, state: u32, fields: &str, faults: Option<(u64, u64)>);
    /// A state not compared.
    #[allow(clippy::too_many_arguments)]
    fn not_compared(&mut self, id: u32, state: u32, why: &str, lifted: &str, reference: &str, lifted_fault: u64, reference_fault: u64, eip: u32);
    fn reached(&mut self, id: u32, state: u32);
    /// A state whose outcome differs with another fill.
    fn fill_state(&mut self, id: u32, state: u32, cause: &str, fields: &str, apart: &Apart);
    fn fill_counts(&mut self, id: u32, f: &FillCounts);
    fn counts(&mut self, id: u32, n: &Counts);
    fn cover(&mut self, id: u32, blocks: &[(u32, u32)]);
    fn took(&mut self, id: u32, micros: u64);
    fn test_done(&mut self);
    /// A line only the text form has.
    fn text(&mut self, line: &str);
}

/// The Python tester's lines, on standard output.
pub struct TextSink {
    out: Vec<u8>,
}

impl TextSink {
    pub fn new() -> Self {
        Self { out: Vec::with_capacity(1 << 16) }
    }

    pub fn flush(&mut self) {
        let mut done = 0;
        while done < self.out.len() {
            let n = unsafe { libc::write(1, self.out[done..].as_ptr().cast(), self.out.len() - done) };
            if n <= 0 {
                std::process::exit(2);
            }
            done += n as usize;
        }
        self.out.clear();
    }
}

impl Default for TextSink {
    fn default() -> Self {
        Self::new()
    }
}

impl Sink for TextSink {
    fn differs(&mut self, known: bool, id: u32, state: u32, fields: &str, _faults: Option<(u64, u64)>) {
        let _ = writeln!(self.out, "{} {id:x} {state:x}{fields}", if known { "D" } else { "F" });
    }

    fn not_compared(&mut self, id: u32, state: u32, why: &str, lifted: &str, reference: &str, lifted_fault: u64, reference_fault: u64, eip: u32) {
        let _ = writeln!(self.out, "Z {id:x} {state:x} {why} status={lifted}/{reference} fault={lifted_fault:x}/{reference_fault:x} eip={eip:x}");
    }

    fn reached(&mut self, id: u32, state: u32) {
        let _ = writeln!(self.out, "Q {id:x} {state:x}");
    }

    fn fill_state(&mut self, id: u32, state: u32, cause: &str, fields: &str, apart: &Apart) {
        let _ = writeln!(self.out, "G {id:x} {state:x} {cause}{fields}{apart}");
    }

    fn fill_counts(&mut self, id: u32, f: &FillCounts) {
        let _ = writeln!(self.out, "W {id:x} {:x} {:x} {:x} {:x} {:x}", f.checked, f.failed, f.copies, f.masked, f.known);
    }

    fn counts(&mut self, id: u32, n: &Counts) {
        let _ = writeln!(self.out, "R {id:x} {:x} {:x} {:x} {:x} {:x} {:x}", n.pass, n.fail, n.trapped, n.inconclusive, n.uc_wrong, n.known);
    }

    fn cover(&mut self, id: u32, blocks: &[(u32, u32)]) {
        for chunk in blocks.chunks(64) {
            let _ = write!(self.out, "C {id:x}");
            for (a, n) in chunk {
                let _ = write!(self.out, " {a:x}:{n:x}");
            }
            self.out.push(b'\n');
        }
    }

    fn took(&mut self, id: u32, micros: u64) {
        let _ = writeln!(self.out, "P {id:x} {micros:x} 0 0 0");
    }

    fn test_done(&mut self) {
        self.flush();
    }

    fn text(&mut self, line: &str) {
        let _ = writeln!(self.out, "{line}");
    }
}
