//! Compiling the code under test: the lifted functions and the hand-written game
//! code, with the game's code-generation flags, into a shared object that this
//! program opens, so that cargo's build knows nothing of them. An object is
//! compiled again when its source, its flags or a header it includes changed.
//! The self-check's planted bugs each become a small shared object of their own,
//! which `selfcheck::patch` puts over the common one.

use std::collections::BTreeSet;
use std::path::{Path, PathBuf};
use std::process::Command;

pub struct Build {
    pub root: PathBuf,
    pub dir: PathBuf,
    /// The hand-written objects', which don't depend on a run's tests, so that the
    /// self-check's build shares them with a run of the whole suite.
    pub hand_dir: PathBuf,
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

pub struct Job {
    pub src: PathBuf,
    pub flags: Vec<String>,
    /// Where its object goes.
    pub dir: PathBuf,
}

/// What `compile` makes for the self-check: the planted sources' objects, by index.
pub struct Compiled {
    pub so: PathBuf,
    pub plants: Vec<PathBuf>,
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
    /// With whether it had to compile.
    pub fn compile_object(&self, job: &Job) -> Result<(PathBuf, bool), String> {
        let name = job.src.file_name().unwrap().to_str().unwrap();
        let obj = job.dir.join(format!("{name}.o"));
        let stamp = job.dir.join(format!("{name}.o.flags"));
        let depfile = job.dir.join(format!("{name}.o.d"));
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

    /// A planted bug's shared object, which keeps none of the common build's objects:
    /// what it does not define it finds in the common one as it is opened.
    fn compile_plant(&self, job: &Job, so: &Path) -> Result<PathBuf, String> {
        self.sh(Command::new(&self.cxx).args(&job.flags).arg("-shared").arg(&job.src).arg("-o").arg(so))?;
        Ok(so.to_owned())
    }

    /// Compiles and links what `funcs`, `hand` and the planted sources need. With
    /// planted sources every hand-written function stays in the common build, as a
    /// planted copy may call any of them.
    pub fn compile(&self, funcs: &[(u32, String)], hand: &HandWritten, planted: &[String]) -> Result<Compiled, String> {
        let dir = &self.dir;
        let named_map: std::collections::HashMap<u32, &String> = hand.named.iter().map(|(a, n)| (*a, n)).collect();
        let lifted_name = |e: u32| named_map.get(&e).map_or_else(|| format!("dt_{e:08x}"), |n| (*n).clone());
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
        let inc_of = |at: &Path| -> Vec<String> {
            let mut inc: Vec<String> = vec!["-I".into(), rt.join("include").display().to_string(), "-I".into(), at.display().to_string()];
            inc.extend(self.defines.iter().map(|d| format!("-D{d}")));
            inc
        };
        // What a shared object asks of all its code, which changes no result: its
        // own calls stay direct, as nothing interposes on them, but a planted bug's
        // object can name its functions.
        let shared = ["-fPIC", "-fvisibility=protected"];
        let with_at = |flags: &[&str], at: &Path| -> Vec<String> { flags.iter().chain(shared.iter()).map(|s| s.to_string()).chain(inc_of(at)).collect() };
        let with = |flags: &[&str]| -> Vec<String> { with_at(flags, dir) };
        // Same code generation flags as the game build (CMakeLists.txt).
        let gen_flags = with(&["-std=c++20", "-O2", "-ffp-contract=off", "-fwrapv", "-fno-builtin-pow", "-fno-tree-slp-vectorize", "-fno-strict-aliasing", "-w"]);
        let mut jobs = Vec::new();
        for (k, text) in parts.iter().enumerate() {
            jobs.push(Job { src: write_if_changed(&dir.join(format!("dt_part_{k:03}.cpp")), text), flags: gen_flags.clone(), dir: dir.clone() });
        }
        let mut entries: Vec<(u32, String)> = funcs.iter().map(|(e, _)| (*e, lifted_name(*e))).chain(hand.names.iter().cloned()).collect();
        entries.sort();
        let mut table = String::from("#include \"dt_funcs.h\"\n\nstruct DifftestFn { uint32_t addr; rc::HostFn fn; };\nextern const DifftestFn difftest_functions[] = {\n");
        for (e, name) in &entries {
            table.push_str(&format!("    {{0x{e:08x}u, {name}}},\n"));
        }
        table.push_str(&format!("}};\nextern const uint32_t difftest_function_count = {}u;\n", entries.len()));
        jobs.push(Job { src: write_if_changed(&dir.join("dt_table.cpp"), &table), flags: gen_flags.clone(), dir: dir.clone() });
        let engine = self.root.join("tools/tester/crates/engine/cpp/lifted.cpp");
        jobs.push(Job { src: engine, flags: with(&["-std=c++20", "-O2", "-ffp-contract=off", "-Wall", "-Wextra", "-DCIV3_LIFTED_SHARED"]), dir: dir.clone() });
        for name in ["cpu.cpp", "log.cpp"] {
            jobs.push(Job { src: rt.join("src").join(name), flags: with(&["-std=c++20", "-O2", "-ffp-contract=off", "-fwrapv", "-fno-builtin-pow"]), dir: dir.clone() });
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
            let hand_dir = &self.hand_dir;
            std::fs::create_dir_all(hand_dir).map_err(|e| e.to_string())?;
            write_if_changed(&hand_dir.join("civ3_names.h"), &hand.header);
            write_if_changed(&hand_dir.join("tester_files.h"), &hand.files_header);
            // As the game builds them (CMakeLists.txt), but each function in a
            // section of its own, and weak (Build.compile says why).
            let hw_of = |at: &Path| {
                with_at(
                    &[
                        "-std=c++20",
                        "-O2",
                        "-ffp-contract=off",
                        "-fwrapv",
                        "-fno-builtin-pow",
                        "-Wall",
                        "-Wextra",
                        "-ffunction-sections",
                        // Room at each entry for a planted bug's jump, whatever the compiler merges or inlines.
                        "-fpatchable-function-entry=14",
                        "-DCIV3_TESTER",
                        "-I",
                        self.root.join("civ3/include").to_str().unwrap(),
                        "-I",
                        self.root.join("platform/include").to_str().unwrap(),
                    ],
                    at,
                )
            };
            let mut hw = hw_of(hand_dir);
            let mut weak = hw.clone();
            weak.push("-DCIV3_DEFINE=__attribute__((weak))".to_owned());
            hw_jobs = sources.into_iter().map(|src| Job { src, flags: weak.clone(), dir: hand_dir.clone() }).collect();
            hw = hw_of(hand_dir);
            hw.extend(["-I".to_owned(), dir.display().to_string()]);
            if !hand.source.is_empty() {
                jobs.push(Job { src: write_if_changed(&dir.join("civ3_entry_copies.cpp"), &hand.source), flags: hw.clone(), dir: dir.clone() });
            }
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
            jobs.push(Job { src: write_if_changed(&dir.join("recompiled_fallbacks.cpp"), &text), flags: hw, dir: dir.clone() });
        }
        let nlifted = jobs.len();
        jobs.extend(hw_jobs);
        // Planted code calls what its source names through the dynamic linker, where
        // the common build's takes the place of a weak definition of its own: the
        // self-check's patches bring the calls back to the planted functions.
        let common_done = std::sync::atomic::AtomicU64::new(0);
        let planted_dir = dir.join("planted");
        let mut plants = Vec::with_capacity(planted.len());
        if !planted.is_empty() {
            std::fs::create_dir_all(&planted_dir).map_err(|e| e.to_string())?;
            let mut flags: Vec<String> = ["-std=c++20", "-O2", "-ffp-contract=off", "-fwrapv", "-fno-builtin-pow", "-Wall", "-Wextra", "-ffunction-sections", "-DCIV3_TESTER", "-fPIC"].map(str::to_owned).to_vec();
            flags.extend(["-I".to_owned(), self.root.join("civ3/include").display().to_string(), "-I".to_owned(), self.root.join("platform/include").display().to_string()]);
            flags.extend(inc_of(&self.hand_dir));
            flags.push("-DCIV3_DEFINE=__attribute__((weak))".to_owned());
            for (k, text) in planted.iter().enumerate() {
                plants.push(Job { src: write_if_changed(&planted_dir.join(format!("{k:03}.cpp")), text), flags: flags.clone(), dir: planted_dir.clone() });
            }
        }
        let start = std::time::Instant::now();
        let results = civ3_gen::build::par_map(jobs.len() + plants.len(), self.jobs, |k| {
            if k < jobs.len() {
                let job = &jobs[k];
                let done = self.compile_object(job).map(|(obj, _)| obj);
                common_done.fetch_max(start.elapsed().as_millis() as u64, std::sync::atomic::Ordering::Relaxed);
                done
            } else {
                let plant = &plants[k - jobs.len()];
                self.compile_plant(plant, &plant.src.with_extension("so"))
            }
        });
        if !planted.is_empty() {
            eprintln!("the common build's objects done at {:.1}s, the {} rounds' at {:.1}s", common_done.load(std::sync::atomic::Ordering::Relaxed) as f64 * 1e-3, planted.len(), start.elapsed().as_secs_f64());
        }
        let mut objs = Vec::with_capacity(results.len());
        for r in results {
            objs.push(r?);
        }
        let plants = objs.split_off(jobs.len());
        // The hand-written objects in an archive: the linker takes the ones the
        // table names, and drops the functions in them that nothing calls, so a
        // run that tests some of them does not need the recompiled functions the
        // others call, even those in the same source file.
        let mut link: Vec<PathBuf> = objs[..nlifted].to_vec();
        if objs.len() > nlifted {
            let archive = dir.join("handwritten.a");
            let _ = std::fs::remove_file(&archive);
            self.sh(Command::new("ar").arg("rcs").arg(&archive).args(&objs[nlifted..]))?;
            if planted.is_empty() {
                link.push(archive);
            } else {
                link.extend(["-Wl,--whole-archive".into(), archive, "-Wl,--no-whole-archive".into()]);
            }
        }
        let so = dir.join("under-test.so");
        let tmp = dir.join("under-test.so.tmp");
        let gc: &[&str] = if planted.is_empty() { &["-Wl,--gc-sections"] } else { &[] };
        self.sh(Command::new(&self.cxx).arg("-shared").arg("-o").arg(&tmp).args(&link).args(gc).args(["-Wl,--as-needed", "-lpthread", "-lm", "-ldl", "-lgcc_s"]))?;
        std::fs::rename(&tmp, &so).map_err(|e| e.to_string())?;
        Ok(Compiled { so, plants })
    }
}

/// Opens the shared object, for this process and those it forks. Global where
/// planted bugs' objects are to find its functions.
pub fn open(so: &Path, global: bool) -> *mut libc::c_void {
    let path = std::ffi::CString::new(so.to_str().unwrap()).unwrap();
    let scope = if global { libc::RTLD_GLOBAL } else { libc::RTLD_LOCAL };
    unsafe {
        let handle = libc::dlopen(path.as_ptr(), libc::RTLD_NOW | scope);
        if handle.is_null() {
            panic!("{}: {}", so.display(), std::ffi::CStr::from_ptr(libc::dlerror()).to_string_lossy());
        }
        let api = libc::dlsym(handle, c"civ3_lifted_api".as_ptr());
        assert!(!api.is_null(), "the shared object has no civ3_lifted_api");
        civ3_engine::lifted::set_api(api.cast());
        handle
    }
}
