//! A prototype's driver: runs a spec's states natively and times them.
use std::fs::File;
use std::io::BufReader;
use std::sync::atomic::{AtomicPtr, Ordering};
use std::time::Instant;

use civ3_engine::dbt::{Engine, Mode, RunLimits, Stop, X87};
use civ3_engine::memory::{Fill, MAGIC, GDT, Region, Side};
use civ3_engine::spec::{Head, Item, Reader, State};

static SIDE: AtomicPtr<Side> = AtomicPtr::new(std::ptr::null_mut());
static FILL: AtomicPtr<Fill> = AtomicPtr::new(std::ptr::null_mut());

fn on_fault(page: u32) -> bool {
    unsafe { (*SIDE.load(Ordering::Relaxed)).touch(&*FILL.load(Ordering::Relaxed), page) }
}

extern "C" fn on_signal(sig: i32, info: *mut libc::siginfo_t, uctx: *mut libc::c_void) {
    if !unsafe { Engine::signal(sig, info, uctx) } {
        unsafe {
            let rip = (*uctx.cast::<libc::ucontext_t>()).uc_mcontext.gregs[libc::REG_RIP as usize];
            let msg = format!("signal {sig} at {rip:#x} addr {:?} outside a run\n", (*info).si_addr());
            libc::write(2, msg.as_ptr().cast(), msg.len());
            libc::signal(sig, libc::SIG_DFL);
            libc::raise(sig);
        }
    }
}

fn to_f80(bits: u64) -> (u64, u16) {
    let sign = if bits >> 63 != 0 { 0x8000u16 } else { 0 };
    let exp = ((bits >> 52) & 0x7FF) as i32;
    let frac = bits & ((1 << 52) - 1);
    if exp == 0x7FF {
        return (0x8000_0000_0000_0000 | (frac << 11), sign | 0x7FFF);
    }
    if exp == 0 {
        if frac == 0 {
            return (0, sign);
        }
        let sh = frac.leading_zeros() as i32;
        return (frac << sh, sign | (15372 - sh) as u16);
    }
    (0x8000_0000_0000_0000 | (frac << 11), sign | (exp - 1023 + 16383) as u16)
}

fn main() {
    let path = std::env::args().nth(1).expect("spec");
    let mut reader = Reader::new(BufReader::with_capacity(1 << 20, File::open(&path).unwrap()));
    let mut fill = Box::new(Fill::new());
    let side = Box::leak(Box::new(Side::new(false)));
    SIDE.store(side, Ordering::Relaxed);
    FILL.store(&mut *fill, Ordering::Relaxed);

    let stack = Box::leak(vec![0u8; 1 << 20].into_boxed_slice());
    let ss = libc::stack_t { ss_sp: stack.as_mut_ptr().cast(), ss_flags: 0, ss_size: stack.len() };
    unsafe { libc::sigaltstack(&ss, std::ptr::null_mut()) };
    let mut sa: libc::sigaction = unsafe { std::mem::zeroed() };
    sa.sa_sigaction = on_signal as *const () as usize;
    sa.sa_flags = libc::SA_SIGINFO | libc::SA_NODEFER | libc::SA_ONSTACK;
    for s in [libc::SIGSEGV, libc::SIGBUS, libc::SIGFPE, libc::SIGILL, libc::SIGTRAP] {
        unsafe { libc::sigaction(s, &sa, std::ptr::null_mut()) };
    }

    let mut engine: Option<Box<Engine>> = None;
    let mut head = Head::default();
    let mut states = 0u64;
    let mut stops = std::collections::BTreeMap::<String, u64>::new();
    let mut digest = 0u64;
    let t0 = Instant::now();
    let mut spent = 0.0f64;
    let mut per_test = Vec::<(u32, f64, u64)>::new();
    while let Some(item) = reader.next() {
        match item {
            Item::Layout(line) => {
                let v: Vec<&str> = line.split(' ').collect();
                let code_base = u32::from_str_radix(v[1], 16).unwrap();
                let code = Box::leak(std::fs::read(v[2]).unwrap().into_boxed_slice());
                let fs_base = u32::from_str_radix(v[3], 16).unwrap();
                let mut words = 0;
                let mut k = 4;
                while k + 1 < v.len() {
                    let base = u32::from_str_radix(v[k], 16).unwrap();
                    let size = u32::from_str_radix(v[k + 1], 16).unwrap();
                    fill.regions.push(Region { base, size, code: false, words });
                    words += size as u64 / 4;
                    k += 2;
                }
                let size = (code.len() as u32 + 0xFFF) & !0xFFF;
                fill.regions.push(Region { base: code_base, size, code: true, words: 0 });
                side.commit(code_base, size);
                unsafe { std::ptr::copy_nonoverlapping(code.as_ptr(), side.mem.add(code_base as usize), code.len()) };
                side.read_only(code_base, size);
                side.commit(MAGIC, 0x1000);
                side.commit(GDT, 0x1000);
                engine = Some(Engine::new(code, code_base, fs_base, side.mem, on_fault));
            }
            Item::Image(a, p) => fill.image.push((a, std::fs::read(p).unwrap())),
            Item::Test(h) => {
                head = h;
                per_test.push((head.id, 0.0, 0));
            }
            Item::Reserve | Item::End => {}
            Item::State(s) => {
                let e = engine.as_mut().unwrap();
                let start = Instant::now();
                run_state(side, &mut fill, e, &head, &s, &mut digest, &mut stops);
                let d = start.elapsed().as_secs_f64();
                spent += d;
                let last = per_test.last_mut().unwrap();
                last.1 += d;
                last.2 += 1;
                states += 1;
            }
        }
    }
    eprintln!("{states} states, {spent:.3}s in them, {:.3}s in all; digest {digest:016x}", t0.elapsed().as_secs_f64());
    eprintln!("stops: {stops:?}");
    if let Some(e) = &engine {
        eprintln!("translated {} blocks", e.translated_blocks());
        let mut u = e.unsupported();
        u.sort_by_key(|x| x.0.0);
        let mut by: std::collections::BTreeMap<String, u64> = Default::default();
        for ((_, c), n) in u {
            *by.entry(format!("{c:?}")).or_default() += n;
        }
        eprintln!("unsupported: {by:?}");
    }
    per_test.sort_by(|a, b| b.1.total_cmp(&a.1));
    for (id, d, n) in per_test.iter().take(5) {
        eprintln!("  test {id:x}: {d:.3}s, {n} states");
    }
}

fn run_state(
    side: &mut Side,
    fill: &mut Fill,
    e: &mut Engine,
    h: &Head,
    s: &State,
    digest: &mut u64,
    stops: &mut std::collections::BTreeMap<String, u64>,
) {
    side.release();
    fill.seed = s.seed;
    fill.opts = h.opts;
    fill.no_demand = h.opts & civ3_engine::memory::OPT_NO_DEMAND != 0;
    fill.small = h.opts & civ3_engine::memory::OPT_SMALL_FILL != 0 && s.seed % 4 == 0;
    for (a, path) in &s.files {
        let bytes = std::fs::read(path).unwrap();
        side.fill_range(fill, *a, bytes.len(), true);
        unsafe { std::ptr::copy_nonoverlapping(bytes.as_ptr(), side.mem.add(*a as usize), bytes.len()) };
    }
    for (a, n) in &s.zeros {
        side.fill_range(fill, *a, *n as usize, true);
        unsafe { std::ptr::write_bytes(side.mem.add(*a as usize), 0, *n as usize) };
    }
    for (a, b) in &s.writes {
        side.fill_range(fill, *a, b.len(), true);
        unsafe { std::ptr::copy_nonoverlapping(b.as_ptr(), side.mem.add(*a as usize), b.len()) };
    }
    let frame = [s.eflags, MAGIC];
    side.fill_range(fill, s.regs[4], 8, true);
    unsafe { std::ptr::copy_nonoverlapping(frame.as_ptr().cast::<u8>(), side.mem.add(s.regs[4] as usize), 8) };
    let mut x = X87 { cw: 0x37F, sw: 0, tag: 0xFFFF, st: [(0, 0); 8] };
    if s.x87 {
        x = X87 { cw: s.cw, sw: s.sw, tag: s.tag, st: s.st.map(to_f80) };
    }
    let log = std::env::var_os("NOLOG").is_none();
    let mode = Mode {
        cover: h.opts & 4096 != 0,
        log_blocks: log && (h.ret_slot.is_some() || matches!(h.dead, Some((_, _, true)))),
        log_writes: log && matches!(h.dead, Some((_, _, true))),
    };
    let _final = e.run(mode, h.entry, s.regs, &x, RunLimits { max_blocks: h.max_blocks });
    let name = match e.stop {
        Stop::Returned => "ok".to_owned(),
        Stop::Interrupt(n) => format!("int{n}"),
        Stop::Fault { .. } => "fault".to_owned(),
        Stop::Wild { .. } => "wild".to_owned(),
        Stop::Limit => "limit".to_owned(),
        Stop::Unsupported { .. } => "unsupported".to_owned(),
    };
    *stops.entry(name).or_default() += 1;
    *digest = digest.rotate_left(5) ^ e.ctx.regs[0] as u64;
}
