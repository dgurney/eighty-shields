//! Opt-in, deterministic state sampling. Nested spans report exclusive thread CPU
//! and wall time; neither descheduling nor child phases are charged as CPU work.

use std::cell::RefCell;
use std::collections::BTreeMap;
use std::io::Write;
use std::path::PathBuf;
use std::time::Instant;

#[derive(Default)]
struct Totals {
    samples: u64,
    cpu: u64,
    wall: u64,
}

struct Context {
    dir: Option<PathBuf>,
    every: usize,
    sampled: bool,
    family: String,
    rows: BTreeMap<(String, &'static str), Totals>,
    stack: Vec<(u64, u64)>,
}

thread_local! {
    static CONTEXT: RefCell<Context> = RefCell::new(Context {
        dir: std::env::var_os("CIV3R_PROFILE").map(PathBuf::from),
        every: std::env::var("CIV3R_PROFILE_EVERY").map(|s| {
            let n = s.parse::<usize>().expect("CIV3R_PROFILE_EVERY is a positive integer");
            assert!(n > 0, "CIV3R_PROFILE_EVERY is positive");
            n
        }).unwrap_or(64),
        sampled: false,
        family: String::new(),
        rows: BTreeMap::new(),
        stack: Vec::new(),
    });
}

fn cpu() -> u64 {
    let mut t = libc::timespec { tv_sec: 0, tv_nsec: 0 };
    assert_eq!(unsafe { libc::clock_gettime(libc::CLOCK_THREAD_CPUTIME_ID, &mut t) }, 0);
    t.tv_sec as u64 * 1_000_000_000 + t.tv_nsec as u64
}

pub fn family(name: &str) {
    CONTEXT.with_borrow_mut(|c| {
        if c.dir.is_some() {
            c.family.clear();
            c.family.push_str(name);
        }
    });
}

/// Sampling uses the state index, never the generator's RNG. The hash spreads
/// short tests over the interval rather than always sampling their first state.
pub fn state(test: usize, index: usize) {
    CONTEXT.with_borrow_mut(|c| {
        c.sampled = c.dir.is_some() && (index.wrapping_add(test.wrapping_mul(0x9e3779b9))) % c.every == 0;
    });
}

pub struct Span {
    name: &'static str,
    start: Option<(u64, Instant)>,
}

#[inline]
pub fn span(name: &'static str) -> Span {
    let sampled = CONTEXT.with_borrow(|c| c.sampled);
    let start = sampled.then(|| {
        CONTEXT.with_borrow_mut(|c| c.stack.push((0, 0)));
        (cpu(), Instant::now())
    });
    Span { name, start }
}

impl Drop for Span {
    fn drop(&mut self) {
        let Some((start, wall)) = self.start else { return };
        let elapsed_cpu = cpu() - start;
        let elapsed_wall = wall.elapsed().as_nanos() as u64;
        CONTEXT.with_borrow_mut(|c| {
            let child = c.stack.pop().expect("a profiling span");
            if let Some(parent) = c.stack.last_mut() {
                parent.0 += elapsed_cpu;
                parent.1 += elapsed_wall;
            }
            let r = c.rows.entry((c.family.clone(), self.name)).or_default();
            r.samples += 1;
            r.cpu += elapsed_cpu.saturating_sub(child.0);
            r.wall += elapsed_wall.saturating_sub(child.1);
        });
    }
}

/// One file per worker, outside its shared result protocol. A failed write fails
/// the requested profile instead of silently leaving incomplete measurements.
pub fn finish() {
    CONTEXT.with_borrow(|c| {
        let Some(dir) = &c.dir else { return };
        assert!(c.stack.is_empty());
        std::fs::create_dir_all(dir).expect("create profile directory");
        let mut f = std::fs::File::create(dir.join(format!("worker-{}.tsv", std::process::id()))).expect("create worker profile");
        writeln!(f, "family\tphase\tsamples\texclusive_cpu_ns\texclusive_wall_ns\tsampling_interval").unwrap();
        for ((family, phase), r) in &c.rows {
            writeln!(f, "{family}\t{phase}\t{}\t{}\t{}\t{}", r.samples, r.cpu, r.wall, c.every).unwrap();
        }
    });
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn nested_spans_charge_each_interval_once() {
        CONTEXT.with_borrow_mut(|c| { c.sampled = true; c.rows.clear(); c.family.clear(); });
        {
            let _a = span("parent");
            { let _b = span("child"); std::hint::black_box((0..10000u64).sum::<u64>()); }
        }
        CONTEXT.with_borrow(|c| {
            assert!(c.stack.is_empty());
            assert_eq!(c.rows[&(String::new(), "parent")].samples, 1);
            assert_eq!(c.rows[&(String::new(), "child")].samples, 1);
        });
        CONTEXT.with_borrow_mut(|c| c.sampled = false);
    }
}
