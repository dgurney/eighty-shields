//! Compiling the code under test: the lifted functions and the hand-written game
//! code, with the game's code-generation flags, into a shared object that this
//! program opens, so that cargo's build knows nothing of them. An object is
//! compiled again when its source, its flags or a header it includes changed.

use civ3_gen::harness::Test;
use std::collections::BTreeSet;
use std::path::{Path, PathBuf};
use std::process::Command;
use std::sync::atomic::{AtomicUsize, Ordering};
use std::sync::Mutex;

pub struct Build {
    pub root: PathBuf,
    pub dir: PathBuf,
    pub jobs: usize,
    pub verbose: bool,
    /// -D's, for every translation unit.
    pub defines: Vec<String>,
    pub cxx: String,
}

pub struct HandWritten {
    pub names: Vec<(u32, String)>,
    pub named: Vec<(u32, String)>,
    pub header: String,
    pub source: String,
    pub files_header: String,
}

pub fn write_if_changed(path: &Path, text: &str) -> PathBuf {
    if std::fs::read(path).is_ok_and(|old| old == text.as_bytes()) {
        return path.to_owned();
    }
    std::fs::write(path, text).unwrap_or_else(|e| panic!("{}: {e}", path.display()));
    path.to_owned()
}

fn cpp_files(dir: &Path, out: &mut Vec<PathBuf>, skip: &[PathBuf]) {
    let Ok(entries) = std::fs::read_dir(dir) else { return };
    for e in entries {
        let p = e.unwrap().path();
        if p.is_dir() {
            if !skip.contains(&p) {
                cpp_files(&p, out, skip);
            }
        } else if p.extension().is_some_and(|x| x == "cpp") {
            out.push(p);
        }
    }
}

struct Job {
    src: PathBuf,
    flags: Vec<String>,
}

impl Build {
    fn sh(&self, cmd: &mut Command) -> Result<(), String> {
        if self.verbose {
            eprintln!("{cmd:?}");
        }
        let out = cmd.output().map_err(|e| format!("{cmd:?}: {e}"))?;
        if !out.status.success() {
            return Err(format!("command failed: {cmd:?}\n{}\n{}", String::from_utf8_lossy(&out.stdout), String::from_utf8_lossy(&out.stderr)));
        }
        Ok(())
    }

    /// As Build.compile_object: unless its object is newer than it and every
    /// header it included, with the same flags.
    fn compile_object(&self, job: &Job) -> Result<(PathBuf, bool), String> {
        let name = job.src.file_name().unwrap().to_str().unwrap();
        let obj = self.dir.join(format!("{name}.o"));
        let stamp = self.dir.join(format!("{name}.o.flags"));
        let depfile = self.dir.join(format!("{name}.o.d"));
        let key = format!("{} {}", self.cxx, job.flags.join(" "));
        if let (Ok(meta), Ok(old), Ok(deps)) = (std::fs::metadata(&obj), std::fs::read_to_string(&stamp), std::fs::read_to_string(&depfile))
            && old == key
        {
            let built = meta.modified().unwrap();
            let deps = deps.replace("\\\n", " ");
            let (_, deps) = deps.split_once(':').unwrap_or(("", ""));
            if deps.split_whitespace().all(|d| std::fs::metadata(d).is_ok_and(|m| m.modified().unwrap() <= built)) {
                return Ok((obj, false));
            }
        }
        self.sh(Command::new(&self.cxx).args(&job.flags).arg("-MMD").arg("-MF").arg(&depfile).arg("-c").arg(&job.src).arg("-o").arg(&obj))?;
        std::fs::write(&stamp, key).map_err(|e| e.to_string())?;
        Ok((obj, true))
    }

    fn compile_all(&self, jobs: &[Job]) -> Result<(Vec<PathBuf>, usize), String> {
        let next = AtomicUsize::new(0);
        let slots: Vec<Mutex<Option<Result<(PathBuf, bool), String>>>> = jobs.iter().map(|_| Mutex::new(None)).collect();
        std::thread::scope(|s| {
            for _ in 0..self.jobs.max(1) {
                s.spawn(|| {
                    loop {
                        let k = next.fetch_add(1, Ordering::Relaxed);
                        if k >= jobs.len() {
                            break;
                        }
                        *slots[k].lock().unwrap() = Some(self.compile_object(&jobs[k]));
                    }
                });
            }
        });
        let mut objs = Vec::with_capacity(jobs.len());
        let mut built = 0;
        for slot in slots {
            let (obj, did) = slot.into_inner().unwrap().unwrap()?;
            built += did as usize;
            objs.push(obj);
        }
        Ok((objs, built))
    }

    /// Compiles and links what `funcs` and `hand` need; the shared object's path.
    pub fn compile(&self, funcs: &[(u32, String)], hand: &HandWritten, _tests: &[Test]) -> Result<PathBuf, String> {
        let dir = &self.dir;
        let named = |e: u32| hand.named.iter().find(|(a, _)| *a == e).map(|(_, n)| n.clone());
        let named_map: std::collections::HashMap<u32, &String> = hand.named.iter().map(|(a, n)| (*a, n)).collect();
        let lifted_name = |e: u32| named_map.get(&e).map_or_else(|| format!("dt_{e:08x}"), |n| (*n).clone());
        let _ = named;
        let mut decls = String::from("#pragma once\n#include \"rc/guest.h\"\n\n");
        for (e, _) in funcs {
            decls.push_str(&format!("void {}(rc::Cpu& c);\n", lifted_name(*e)));
        }
        for (_, name) in &hand.names {
            decls.push_str(&format!("void {name}(rc::Cpu& c);\n"));
        }
        write_if_changed(&dir.join("dt_funcs.h"), &decls);
        let nparts = (funcs.len() / 400).clamp(1, 64);
        let mut parts = vec![String::from("#include \"dt_funcs.h\"\n\nusing namespace rc;\n\n"); nparts];
        for (k, (_, text)) in funcs.iter().enumerate() {
            let part = &mut parts[k * nparts / funcs.len().max(1)];
            part.push_str(text);
            part.push('\n');
        }
        let rt = self.root.join("runtime");
        let mut inc: Vec<String> = vec!["-I".into(), rt.join("include").display().to_string(), "-I".into(), dir.display().to_string()];
        inc.extend(self.defines.iter().map(|d| format!("-D{d}")));
        // What a shared object asks of all its code, which changes no result:
        // only the one table is exported, and nothing interposes on the rest.
        let shared = ["-fPIC", "-fvisibility=hidden"];
        let with = |flags: &[&str]| -> Vec<String> { flags.iter().chain(shared.iter()).map(|s| s.to_string()).chain(inc.iter().cloned()).collect() };
        // Same code generation flags as the game build (CMakeLists.txt).
        let gen_flags = with(&["-std=c++20", "-O2", "-ffp-contract=off", "-fno-tree-slp-vectorize", "-fno-strict-aliasing", "-w"]);
        let mut jobs = Vec::new();
        for (k, text) in parts.iter().enumerate() {
            jobs.push(Job { src: write_if_changed(&dir.join(format!("dt_part_{k:03}.cpp")), text), flags: gen_flags.clone() });
        }
        let mut entries: Vec<(u32, String)> = funcs.iter().map(|(e, _)| (*e, lifted_name(*e))).chain(hand.names.iter().cloned()).collect();
        entries.sort();
        let mut table = String::from("#include \"dt_funcs.h\"\n\nstruct DifftestFn { uint32_t addr; rc::HostFn fn; };\nextern const DifftestFn difftest_functions[] = {\n");
        for (e, name) in &entries {
            table.push_str(&format!("    {{0x{e:08x}u, {name}}},\n"));
        }
        table.push_str(&format!("}};\nextern const uint32_t difftest_function_count = {}u;\n", entries.len()));
        jobs.push(Job { src: write_if_changed(&dir.join("dt_table.cpp"), &table), flags: gen_flags.clone() });
        let engine = self.root.join("tools/tester/crates/engine/cpp/lifted.cpp");
        jobs.push(Job { src: engine, flags: with(&["-std=c++20", "-O2", "-ffp-contract=off", "-Wall", "-Wextra", "-DCIV3_LIFTED_SHARED"]) });
        for name in ["cpu.cpp", "log.cpp"] {
            jobs.push(Job { src: rt.join("src").join(name), flags: with(&["-std=c++20", "-O2", "-ffp-contract=off"]) });
        }
        let mut hw_jobs = Vec::new();
        if !hand.names.is_empty() {
            let civ3 = self.root.join("civ3");
            // overrides.sources: not the state and test directories, which are apart.
            let mut sources = Vec::new();
            cpp_files(&civ3, &mut sources, &[civ3.join("test"), civ3.join("state")]);
            sources.sort();
            let tests_dir = self.root.join("tools/recomp/tests");
            let mut more = Vec::new();
            cpp_files(&tests_dir.join("overrides"), &mut more, &[]);
            cpp_files(&tests_dir.join("platform"), &mut more, &[]);
            more.sort();
            sources.extend(more);
            write_if_changed(&dir.join("civ3_names.h"), &hand.header);
            write_if_changed(&dir.join("tester_files.h"), &hand.files_header);
            // As the game builds them (CMakeLists.txt), but each function in a
            // section of its own, and weak (Build.compile says why).
            let hw = with(&[
                "-std=c++20",
                "-O2",
                "-ffp-contract=off",
                "-Wall",
                "-Wextra",
                "-ffunction-sections",
                "-DCIV3_TESTER",
                "-I",
                self.root.join("civ3/include").to_str().unwrap(),
                "-I",
                self.root.join("platform/include").to_str().unwrap(),
            ]);
            let mut weak = hw.clone();
            weak.push("-DCIV3_DEFINE=__attribute__((weak))".to_owned());
            if !hand.source.is_empty() {
                jobs.push(Job { src: write_if_changed(&dir.join("civ3_entry_copies.cpp"), &hand.source), flags: hw.clone() });
            }
            hw_jobs = sources.into_iter().map(|src| Job { src, flags: weak.clone() }).collect();
            // A hand-written source is linked whole where a test needs one of its
            // functions, and its others call recompiled functions that a filtered
            // run lifts none of: a definition of each that traps, which a lifted
            // one takes the place of.
            let lifted_names: BTreeSet<&String> = hand.named.iter().map(|(_, n)| n).collect();
            let mut recompiled = BTreeSet::new();
            for path in [civ3_gen_config::overrides::game_toml(&self.root), civ3_gen_config::overrides::test_toml(&self.root)] {
                for ov in &civ3_gen_config::overrides::load(&path).items {
                    if ov.recompiled && !lifted_names.contains(&format!("civ3_{}", ov.name)) {
                        recompiled.insert(ov.name.clone());
                    }
                }
            }
            let mut text = String::from("#include \"civ3/override.h\"\n\n");
            for n in &recompiled {
                text.push_str(&format!("__attribute__((weak)) void civ3_{n}(rc::Cpu& c) {{ rc::trap(c, rc::rd32(c.mem, c.esp), \"{n} not lifted\"); }}\n"));
            }
            jobs.push(Job { src: write_if_changed(&dir.join("recompiled_fallbacks.cpp"), &text), flags: hw });
        }
        let nlifted = jobs.len();
        jobs.extend(hw_jobs);
        let (objs, _built) = self.compile_all(&jobs)?;
        // The hand-written objects in an archive: the linker takes the ones the
        // table names, and drops the functions in them that nothing calls, so a
        // run that tests some of them does not need the recompiled functions the
        // others call, even those in the same source file.
        let mut link: Vec<PathBuf> = objs[..nlifted].to_vec();
        if objs.len() > nlifted {
            let archive = dir.join("handwritten.a");
            let _ = std::fs::remove_file(&archive);
            self.sh(Command::new("ar").arg("rcs").arg(&archive).args(&objs[nlifted..]))?;
            link.push(archive);
        }
        let so = dir.join("under-test.so");
        let tmp = dir.join("under-test.so.tmp");
        self.sh(Command::new(&self.cxx).arg("-shared").arg("-o").arg(&tmp).args(&link).args(["-Wl,--gc-sections", "-Wl,--as-needed", "-lpthread", "-lm", "-ldl", "-lgcc_s"]))?;
        std::fs::rename(&tmp, &so).map_err(|e| e.to_string())?;
        Ok(so)
    }
}

/// Opens the shared object, for this process and those it forks.
pub fn open(so: &Path) -> *mut libc::c_void {
    let path = std::ffi::CString::new(so.to_str().unwrap()).unwrap();
    unsafe {
        let handle = libc::dlopen(path.as_ptr(), libc::RTLD_NOW | libc::RTLD_LOCAL);
        if handle.is_null() {
            panic!("{}: {}", so.display(), std::ffi::CStr::from_ptr(libc::dlerror()).to_string_lossy());
        }
        let api = libc::dlsym(handle, c"civ3_lifted_api".as_ptr());
        assert!(!api.is_null(), "the shared object has no civ3_lifted_api");
        civ3_engine::lifted::set_api(api.cast());
        handle
    }
}
