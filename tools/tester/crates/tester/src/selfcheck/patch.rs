//! A planted bug's shared object over the common build, without a link of its own.
//!
//! The common build is open to the whole process, and its code is written over in the
//! worker that runs a planted bug's tests: each function the planted object defines
//! starts with a jump to the planted one, as the link of the planted object ahead of
//! the common objects would have it. Hand-written functions are weak, so the compiler
//! keeps calls to them; what the planted copy of a file does not change is reached by
//! the same jumps.
//!
//! A linker takes a strong definition over a weak one: the stubs of `malloc` and `free`
//! (a test's lifted code) over the planted copy of the heap's file, which `realloc`
//! and `operator delete` call by those names. So do the patches, and the planted
//! object's calls go through the dynamic linker, which finds the stub first.

use std::collections::HashMap;
use std::ffi::CString;
use std::path::Path;

/// `jmp [rip+0]` and the address it reads: touches no register.
const JUMP: usize = 14;

struct Word {
    at: usize,
    jump: [u8; JUMP],
    saved: [u8; JUMP],
}

/// A planted object's writes over the common build.
pub struct Patch {
    words: Vec<Word>,
}

impl Patch {
    /// # Safety
    /// The code is not running, and the pages are writable (`Patches::writable`).
    unsafe fn apply(&self) {
        for w in &self.words {
            unsafe { std::ptr::copy_nonoverlapping(w.jump.as_ptr(), w.at as *mut u8, JUMP) };
        }
    }

    /// # Safety
    /// As `apply`, of the same object.
    unsafe fn revert(&self) {
        for w in &self.words {
            unsafe { std::ptr::copy_nonoverlapping(w.saved.as_ptr(), w.at as *mut u8, JUMP) };
        }
    }
}

pub struct Patches {
    patches: Vec<Patch>,
    first_page: usize,
    end_page: usize,
    /// What's on now in this worker, plus one: 0 for none.
    current: usize,
}

struct Symbol {
    kind: u8,
    value: u64,
}

/// What `nm -D` says the object defines: functions only, by mangled name.
fn functions(so: &Path) -> HashMap<String, Symbol> {
    let out = std::process::Command::new(civ3_gen::build::tool("nm")).args(["-D", "--defined-only", "--format=posix"]).arg(so).output().unwrap_or_else(|e| panic!("nm: {e}"));
    assert!(out.status.success(), "nm {}: {}", so.display(), String::from_utf8_lossy(&out.stderr));
    let text = String::from_utf8(out.stdout).unwrap();
    let mut found = HashMap::new();
    for line in text.lines() {
        let mut f = line.split(' ');
        let (Some(name), Some(kind), Some(value)) = (f.next(), f.next(), f.next()) else { continue };
        if matches!(kind, "T" | "W") {
            found.insert(name.to_owned(), Symbol { kind: kind.as_bytes()[0], value: u64::from_str_radix(value, 16).unwrap() });
        }
    }
    found
}

fn address(handle: *mut libc::c_void, name: &str) -> usize {
    let c = CString::new(name).unwrap();
    let p = unsafe { libc::dlsym(handle, c.as_ptr()) };
    assert!(!p.is_null(), "no symbol {name}");
    p as usize
}

/// The C++ library's own templates are the same code wherever they are compiled.
fn is_library(name: &str) -> bool {
    ["_ZNSt", "_ZNKSt", "_ZSt", "_ZNSa"].iter().any(|p| name.starts_with(p))
}

impl Patches {
    /// For a run with no planted bugs.
    pub fn none() -> Patches {
        Patches { patches: Vec::new(), first_page: 0, end_page: 0, current: 0 }
    }

    /// Opens the planted objects and works out what each writes over `common`, which
    /// is open at `handle`. Before the workers fork, as all of them need it.
    pub fn load(common: &Path, handle: *mut libc::c_void, plants: &[std::path::PathBuf]) -> Patches {
        if plants.is_empty() {
            return Patches::none();
        }
        let symbols = functions(common);
        let bias = {
            let (name, symbol) = symbols.iter().find(|(n, _)| n.starts_with("civ3_")).expect("the common build's functions");
            address(handle, name) - symbol.value as usize
        };
        let mut starts: Vec<u64> = symbols.values().map(|s| s.value).collect();
        starts.sort_unstable();
        let mut patches = Vec::with_capacity(plants.len());
        let (mut lowest, mut highest) = (usize::MAX, 0);
        for so in plants {
            let path = CString::new(so.to_str().unwrap()).unwrap();
            let plant = unsafe { libc::dlopen(path.as_ptr(), libc::RTLD_NOW | libc::RTLD_LOCAL) };
            if plant.is_null() {
                panic!("{}: {}", so.display(), unsafe { std::ffi::CStr::from_ptr(libc::dlerror()) }.to_string_lossy());
            }
            let mut words = Vec::new();
            for (name, own) in &functions(so) {
                let Some(there) = symbols.get(name) else { continue };
                // A strong definition stays.
                if is_library(name) || (own.kind == b'W' && there.kind == b'T') {
                    continue;
                }
                let next = starts[starts.partition_point(|s| *s <= there.value)..].first().copied().unwrap_or(u64::MAX);
                assert!(next - there.value >= JUMP as u64, "{name} has room for no jump in the common build");
                let at = bias + there.value as usize;
                let to = address(plant, name) as u64;
                let mut jump = [0u8; JUMP];
                jump[..6].copy_from_slice(&[0xFF, 0x25, 0, 0, 0, 0]);
                jump[6..].copy_from_slice(&to.to_le_bytes());
                let mut saved = [0u8; JUMP];
                unsafe { std::ptr::copy_nonoverlapping(at as *const u8, saved.as_mut_ptr(), JUMP) };
                lowest = lowest.min(at);
                highest = highest.max(at + JUMP);
                words.push(Word { at, jump, saved });
            }
            patches.push(Patch { words });
        }
        const PAGE: usize = 0x1000;
        Patches { patches, first_page: lowest & !(PAGE - 1), end_page: (highest + PAGE - 1) & !(PAGE - 1), current: 0 }
    }

    /// In a worker, once: the code the patches write to is its own from here.
    pub fn writable(&self) {
        if self.first_page < self.end_page {
            let done = unsafe { libc::mprotect(self.first_page as *mut _, self.end_page - self.first_page, libc::PROT_READ | libc::PROT_WRITE | libc::PROT_EXEC) };
            assert_eq!(done, 0, "cannot write to the common build's code: {}", std::io::Error::last_os_error());
        }
    }

    /// Makes plant `k` the one that runs.
    pub fn select(&mut self, k: usize) {
        if self.current == k + 1 {
            return;
        }
        unsafe {
            if self.current != 0 {
                self.patches[self.current - 1].revert();
            }
            self.patches[k].apply();
        }
        self.current = k + 1;
    }
}
