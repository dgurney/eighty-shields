//! Compiling the code under test: the lifted functions and the hand-written game
//! code, with the game's code-generation flags, into a shared object that this
//! program opens, so that cargo's build knows nothing of them. An object is
//! cached only for identical preprocessed inputs, flags and compiler components.
//! The self-check's planted bugs each become a small shared object of their own,
//! which `selfcheck::patch` puts over the common one.

mod inputs;

use inputs::Inputs;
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
    /// The modules' names headers by file name: civ3_names.h, jgl_names.h.
    pub headers: Vec<(String, String)>,
    pub source: String,
    pub files_header: String,
    /// tester_clock.h: the clock and wait model of the tests of a function that
    /// waits out a spin (gen-stubs' marks::waits).
    pub clock_header: String,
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
    /// The precompiled prefix, whose rebuild invalidates this object too.
    pub pch: Option<PathBuf>,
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
        let label = if cmd.get_args().any(|a| a == "c++-header") { "compile-prefix" }
            else if cmd.get_args().any(|a| a == "-shared") { "link" }
            else if cmd.get_args().any(|a| a.to_string_lossy().contains("/planted/") && a.to_string_lossy().ends_with(".cpp")) { "compile-planted" }
            else if cmd.get_args().any(|a| a == "-DCIV3_TESTER") { "compile-handwritten" }
            else { "compile-lifted-runtime" };
        cmd.env("SOURCE_DATE_EPOCH", "0");
        let out = civ3_golden::usage::output(cmd, label).map_err(|e| format!("{cmd:?}: {e}"))?;
        if !out.status.success() {
            return Err(format!("command failed: {cmd:?}\n{}\n{}", String::from_utf8_lossy(&out.stdout), String::from_utf8_lossy(&out.stderr)));
        }
        Ok(())
    }

    pub fn compile_object(&self, job: &Job) -> Result<(PathBuf, bool), String> {
        self.object_with(job, &Inputs::new(&self.cxx))
    }

    fn object_with(&self, job: &Job, inputs: &Inputs) -> Result<(PathBuf, bool), String> {
        // A source of the repository by its path there, as files of one name are in more
        // than one folder (jgl/palette.cpp and the tester's own beside its overrides).
        let file = job.src.file_name().unwrap().to_str().unwrap();
        let name = match job.src.strip_prefix(&self.root) {
            Ok(rel) if job.src.parent() != Some(job.dir.as_path()) => rel.to_str().unwrap().replace('/', "_"),
            _ => file.to_owned(),
        };
        self.compile_with(job, job.dir.join(format!("{name}.o")), inputs)
    }

    #[cfg(test)]
    fn compile_to(&self, job: &Job, obj: PathBuf) -> Result<(PathBuf, bool), String> {
        self.compile_with(job, obj, &Inputs::new(&self.cxx))
    }

    fn compile_with(&self, job: &Job, obj: PathBuf, inputs: &Inputs) -> Result<(PathBuf, bool), String> {
        let stamp = obj.with_added_extension("flags");
        let depfile = obj.with_added_extension("d");
        let key = inputs.key(&self.cxx, job, &obj.with_added_extension("inputs.d"))?;
        if let (Some(key), Ok(old)) = (&key, std::fs::read_to_string(&stamp))
            && let Some(hash) = inputs.file(&obj)
            && old == format!("{key} {hash:02x?}")
        {
            civ3_golden::usage::cache_hit(&job.src).map_err(|e| e.to_string())?;
            return Ok((obj, false));
        }
        self.sh(Command::new(&self.cxx).args(&job.flags).arg("-MD").arg("-MF").arg(&depfile).arg("-c").arg(&job.src).arg("-o").arg(&obj))?;
        inputs.changed(&obj);
        if let Some(key) = key {
            let hash = inputs.file(&obj).ok_or_else(|| format!("cannot hash {}", obj.display()))?;
            std::fs::write(&stamp, format!("{key} {hash:02x?}")).map_err(|e| e.to_string())?;
        } else {
            let _ = std::fs::remove_file(stamp);
        }
        Ok((obj, true))
    }

    /// One prefix per flag set: the common and planted objects differ in visibility
    /// and patch space, so they must not share a PCH. Preprocessing checks its
    /// headers before workers start; consumers also hash the serialized PCH.
    fn precompile(&self, jobs: &mut [Job], dir: &Path, inputs: &Inputs) -> Result<(), String> {
        let Some(first) = jobs.first() else { return Ok(()) };
        let header = write_if_changed(&dir.join("tester-prefix.h"), "#include \"civ3/pch.h\"\n");
        let mut flags = first.flags.clone();
        assert!(jobs.iter().all(|j| j.flags == flags));
        flags.extend(["-x".to_owned(), "c++-header".to_owned()]);
        let pch = header.with_added_extension("gch");
        self.compile_with(&Job { src: header.clone(), flags, dir: dir.to_owned(), pch: None }, pch.clone(), inputs)?;
        for job in jobs {
            job.flags.extend(["-include".to_owned(), header.display().to_string(), "-Werror=invalid-pch".to_owned()]);
            job.pch = Some(pch.clone());
        }
        Ok(())
    }

    /// A planted bug's shared object, which keeps none of the common build's objects:
    /// what it does not define it finds in the common one as it is opened.
    #[cfg(test)]
    fn compile_plant(&self, job: &Job, so: &Path) -> Result<PathBuf, String> {
        self.plant_with(job, so, &Inputs::new(&self.cxx))
    }

    fn plant_with(&self, job: &Job, so: &Path, inputs: &Inputs) -> Result<PathBuf, String> {
        // Keep the frontend's output under the same source/header/flag checks
        // as common objects. Relinking still observes the current host libraries.
        let (obj, _) = self.object_with(job, inputs)?;
        self.sh(Command::new(&self.cxx).arg("-shared").arg(obj).arg("-o").arg(so))?;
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
            jobs.push(Job { src: write_if_changed(&dir.join(format!("dt_part_{k:03}.cpp")), text), flags: gen_flags.clone(), dir: dir.clone(), pch: None });
        }
        let mut entries: Vec<(u32, String)> = funcs.iter().map(|(e, _)| (*e, lifted_name(*e))).chain(hand.names.iter().cloned()).collect();
        entries.sort();
        let mut table = String::from("#include \"dt_funcs.h\"\n\nstruct DifftestFn { uint32_t addr; rc::HostFn fn; };\nextern const DifftestFn difftest_functions[] = {\n");
        for (e, name) in &entries {
            table.push_str(&format!("    {{0x{e:08x}u, {name}}},\n"));
        }
        table.push_str(&format!("}};\nextern const uint32_t difftest_function_count = {}u;\n", entries.len()));
        jobs.push(Job { src: write_if_changed(&dir.join("dt_table.cpp"), &table), flags: gen_flags.clone(), dir: dir.clone(), pch: None });
        let engine = self.root.join("tools/tester/crates/engine/cpp/lifted.cpp");
        jobs.push(Job { src: engine, flags: with(&["-std=c++20", "-O2", "-ffp-contract=off", "-Wall", "-Wextra"]), dir: dir.clone(), pch: None });
        for name in ["cpu.cpp", "log.cpp"] {
            jobs.push(Job { src: rt.join("src").join(name), flags: with(&["-std=c++20", "-O2", "-ffp-contract=off", "-fwrapv", "-fno-builtin-pow"]), dir: dir.clone(), pch: None });
        }
        let mut hw_jobs = Vec::new();
        if !hand.names.is_empty() {
            let civ3 = self.root.join("civ3");
            // overrides.sources: not the state and test directories, which are apart;
            // and jgl.dll's (recomp handwritten-sources).
            let mut sources = Vec::new();
            cpp_files(&civ3, &mut sources, &[civ3.join("test"), civ3.join("state")]);
            cpp_files(&self.root.join("jgl"), &mut sources, &[]);
            sources.sort();
            let tester_dir = self.root.join("tools/tester");
            let mut more = Vec::new();
            cpp_files(&tester_dir.join("overrides"), &mut more, &[]);
            cpp_files(&tester_dir.join("platform"), &mut more, &[]);
            more.sort();
            sources.extend(more);
            let hand_dir = &self.hand_dir;
            std::fs::create_dir_all(hand_dir).map_err(|e| e.to_string())?;
            for (file, text) in &hand.headers {
                write_if_changed(&hand_dir.join(file), text);
            }
            write_if_changed(&hand_dir.join("tester_files.h"), &hand.files_header);
            write_if_changed(&hand_dir.join("tester_clock.h"), &hand.clock_header);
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
                        self.root.join("jgl/include").to_str().unwrap(),
                        "-I",
                        self.root.join("platform/include").to_str().unwrap(),
                    ],
                    at,
                )
            };
            let mut hw = hw_of(hand_dir);
            let mut weak = hw.clone();
            weak.push("-DCIV3_DEFINE=__attribute__((weak))".to_owned());
            hw_jobs = sources.into_iter().map(|src| Job { src, flags: weak.clone(), dir: hand_dir.clone(), pch: None }).collect();
            hw = hw_of(hand_dir);
            hw.extend(["-I".to_owned(), dir.display().to_string()]);
            if !hand.source.is_empty() {
                jobs.push(Job { src: write_if_changed(&dir.join("civ3_entry_copies.cpp"), &hand.source), flags: hw.clone(), dir: dir.clone(), pch: None });
            }
            // A hand-written source is linked whole where a test needs one of its
            // functions, and its others call recompiled functions that a filtered
            // run lifts none of: a definition of each that traps, which a lifted
            // one takes the place of.
            let lifted_names: BTreeSet<&String> = hand.named.iter().map(|(_, n)| n).collect();
            let mut recompiled = BTreeSet::new();
            let jgl = civ3_gen_config::overrides::module_toml(&self.root, &civ3_recomp::module::JGL);
            for (path, prefix) in [(civ3_gen_config::overrides::game_toml(&self.root), "civ3"), (civ3_gen_config::overrides::test_toml(&self.root), "civ3"), (jgl, "jgl")] {
                for ov in &civ3_gen_config::overrides::load(&path).items {
                    let name = format!("{prefix}_{}", ov.name);
                    if ov.recompiled && !lifted_names.contains(&name) {
                        recompiled.insert((name, ov.name.clone()));
                    }
                }
            }
            let mut text = String::from("#include \"civ3/override.h\"\n\n");
            for (cxx, n) in &recompiled {
                text.push_str(&format!("__attribute__((weak)) void {cxx}(rc::Cpu& c) {{ rc::trap(c, rc::rd32(c.mem, c.esp), \"{n} not lifted\"); }}\n"));
            }
            jobs.push(Job { src: write_if_changed(&dir.join("recompiled_fallbacks.cpp"), &text), flags: hw, dir: dir.clone(), pch: None });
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
            flags.extend(["-I".to_owned(), self.root.join("civ3/include").display().to_string(), "-I".to_owned(), self.root.join("jgl/include").display().to_string(), "-I".to_owned(), self.root.join("platform/include").display().to_string()]);
            flags.extend(inc_of(&self.hand_dir));
            flags.push("-DCIV3_DEFINE=__attribute__((weak))".to_owned());
            for (k, text) in planted.iter().enumerate() {
                plants.push(Job { src: write_if_changed(&planted_dir.join(format!("{k:03}.cpp")), text), flags: flags.clone(), dir: planted_dir.clone(), pch: None });
            }
        }
        let inputs = Inputs::new(&self.cxx);
        self.precompile(&mut jobs[nlifted..], &self.hand_dir, &inputs)?;
        self.precompile(&mut plants, &planted_dir, &inputs)?;
        let start = std::time::Instant::now();
        let results = civ3_gen::build::par_map(jobs.len() + plants.len(), self.jobs, |k| {
            if k < jobs.len() {
                let job = &jobs[k];
                let done = self.object_with(job, &inputs).map(|(obj, _)| obj);
                common_done.fetch_max(start.elapsed().as_millis() as u64, std::sync::atomic::Ordering::Relaxed);
                done
            } else {
                let plant = &plants[k - jobs.len()];
                self.plant_with(plant, &plant.src.with_extension("so"), &inputs)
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

#[cfg(test)]
mod tests {
    use super::*;

    #[cfg(unix)]
    #[test]
    fn opaque_compilers_rebuild_without_publishing_cache_entries() {
        use std::os::unix::fs::PermissionsExt;
        let dir = std::env::temp_dir().join(format!("civ3-opaque-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        let compiler = std::env::var("CXX").unwrap_or("c++".into()).replace('\'', "'\\''");
        let wrapper = write_if_changed(&dir.join("compiler"), &format!("#!/bin/sh\nexec '{compiler}' \"$@\"\n"));
        std::fs::set_permissions(&wrapper, std::fs::Permissions::from_mode(0o755)).unwrap();
        let build = Build { root: dir.clone(), dir: dir.clone(), hand_dir: dir.clone(), jobs: 1, verbose: false, defines: Vec::new(), cxx: wrapper.display().to_string() };
        let source = write_if_changed(&dir.join("main.cpp"), "int main() { return 7; }\n");
        let job = Job { src: source, flags: vec!["-std=c++20".into()], dir: dir.clone(), pch: None };
        let (obj, compiled) = build.compile_object(&job).unwrap();
        assert!(compiled);
        assert!(build.compile_object(&job).unwrap().1);
        assert!(!obj.with_added_extension("flags").exists());
        let modified = std::fs::metadata(&job.src).unwrap().modified().unwrap();
        write_if_changed(&job.src, "int main() { return 9; }\n");
        std::fs::File::options().write(true).open(&job.src).unwrap().set_modified(modified).unwrap();
        assert!(build.compile_object(&job).unwrap().1);
        let exe = dir.join("check");
        build.sh(Command::new(&build.cxx).arg(&obj).arg("-o").arg(&exe)).unwrap();
        assert_eq!(Command::new(exe).status().unwrap().code(), Some(9));
        std::fs::remove_dir_all(dir).unwrap();
    }

    #[test]
    fn plants_reuse_exact_inputs_and_reject_stale_objects() {
        let dir = std::env::temp_dir().join(format!("civ3-plant-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        let build = Build { root: dir.clone(), dir: dir.clone(), hand_dir: dir.clone(), jobs: 1, verbose: false, defines: Vec::new(), cxx: std::env::var("CXX").unwrap_or("c++".into()) };
        let header = write_if_changed(&dir.join("value.h"), "inline int answer() { return 7; }\n");
        let src = write_if_changed(&dir.join("plant.cpp"), "#include \"value.h\"\n#if __has_include(\"extra.h\")\n#include \"extra.h\"\n#else\n#define EXTRA 0\n#endif\nextern \"C\" int value() { return answer() + EXTRA; }\n");
        let job = Job { src, flags: vec!["-std=c++20".into(), "-O2".into(), "-fPIC".into()], dir: dir.clone(), pch: None };
        let so = dir.join("plant.so");
        build.compile_plant(&job, &so).unwrap();
        let (obj, compiled) = build.compile_object(&job).unwrap();
        let cacheable = obj.with_added_extension("flags").is_file();
        assert_eq!(compiled, !cacheable);
        let built = std::fs::metadata(&obj).unwrap().modified().unwrap();
        let client = write_if_changed(&dir.join("client.cpp"), "extern \"C\" int value(); int main() { return value(); }\n");
        let exe = dir.join("check");
        build.sh(Command::new(&build.cxx).arg(client).arg(&so).arg(format!("-Wl,-rpath,{}", dir.display())).arg("-o").arg(&exe)).unwrap();
        assert_eq!(Command::new(&exe).status().unwrap().code(), Some(7));
        build.compile_plant(&job, &so).unwrap();
        if cacheable { assert_eq!(std::fs::metadata(&obj).unwrap().modified().unwrap(), built); }
        let modified = std::fs::metadata(&header).unwrap().modified().unwrap();
        write_if_changed(&header, "inline int answer() { return 9; }\n");
        std::fs::File::options().write(true).open(&header).unwrap()
            .set_times(std::fs::FileTimes::new().set_modified(modified)).unwrap();
        build.compile_plant(&job, &so).unwrap();
        assert_eq!(Command::new(&exe).status().unwrap().code(), Some(9));
        // A negative include lookup is absent from the old depfile.
        write_if_changed(&dir.join("extra.h"), "#define EXTRA 2\n");
        build.compile_plant(&job, &so).unwrap();
        assert_eq!(Command::new(&exe).status().unwrap().code(), Some(11));
        let modified = std::fs::metadata(&obj).unwrap().modified().unwrap();
        let mut broken = std::fs::read(&obj).unwrap();
        broken[0] ^= 1;
        std::fs::write(&obj, broken).unwrap();
        std::fs::File::options().write(true).open(&obj).unwrap()
            .set_times(std::fs::FileTimes::new().set_modified(modified)).unwrap();
        build.compile_plant(&job, &so).unwrap();
        assert_eq!(Command::new(&exe).status().unwrap().code(), Some(11));
        std::fs::remove_dir_all(dir).unwrap();
    }

    #[test]
    fn pch_invalidates_objects_when_a_nested_header_changes() {
        let dir = std::env::temp_dir().join(format!("civ3-pch-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        let build = Build { root: dir.clone(), dir: dir.clone(), hand_dir: dir.clone(), jobs: 1, verbose: false, defines: Vec::new(), cxx: std::env::var("CXX").unwrap_or("c++".into()) };
        let header = write_if_changed(&dir.join("nested.h"), "inline int value() { return 7; }\n");
        let prefix = write_if_changed(&dir.join("prefix.h"), "#include \"nested.h\"\n");
        let pch = prefix.with_added_extension("gch");
        let prefix_job = Job { src: prefix.clone(), flags: vec!["-std=c++20".into(), "-x".into(), "c++-header".into()], dir: dir.clone(), pch: None };
        let src = write_if_changed(&dir.join("main.cpp"), "int main() { return value(); }\n");
        let job = Job { src, flags: vec!["-std=c++20".into(), "-include".into(), prefix.display().to_string(), "-Werror=invalid-pch".into()], dir: dir.clone(), pch: Some(pch.clone()) };
        assert!(build.compile_to(&prefix_job, pch.clone()).unwrap().1);
        let cacheable = pch.with_added_extension("flags").is_file();
        assert_eq!(build.compile_to(&prefix_job, pch.clone()).unwrap().1, !cacheable);
        let check = |want| {
            let (obj, compiled) = build.compile_object(&job).unwrap();
            assert!(compiled);
            assert_eq!(build.compile_object(&job).unwrap().1, !cacheable);
            let exe = dir.join("check");
            build.sh(Command::new(&build.cxx).arg(&obj).arg("-o").arg(&exe)).unwrap();
            assert_eq!(Command::new(exe).status().unwrap().code(), Some(want));
        };
        check(7);
        let modified = std::fs::metadata(&header).unwrap().modified().unwrap();
        write_if_changed(&header, "inline int value() { return 9; }\n");
        std::fs::File::options().write(true).open(&header).unwrap()
            .set_times(std::fs::FileTimes::new().set_modified(modified)).unwrap();
        assert!(build.compile_to(&prefix_job, pch.clone()).unwrap().1);
        check(9);
        let modified = std::fs::metadata(&header).unwrap().modified().unwrap();
        std::fs::File::options().write(true).open(&header).unwrap()
            .set_times(std::fs::FileTimes::new().set_modified(modified + std::time::Duration::from_secs(1))).unwrap();
        assert!(build.compile_to(&prefix_job, pch.clone()).unwrap().1);
        check(9);
        let mut changed = Job { flags: prefix_job.flags.clone(), ..prefix_job };
        changed.flags.push("-O2".into());
        assert!(build.compile_to(&changed, pch).unwrap().1);
        std::fs::remove_dir_all(dir).unwrap();
    }
}
