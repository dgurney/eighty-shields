//! The static recompiler's command line.
//!
//!     recomp --input Civ3Conquests.exe --metadata tools/tester/data/Civ3Conquests.exe.meta \
//!         --prefix civ3 --out gen/civ3
//!
//! `recomp report` is the readable source's progress report, `recomp audit` the
//! stack audit's, `recomp heap-audit` the heap audit's, `recomp value-coverage` what
//! the value hash leaves out, `recomp ranges` the record of real games' values, `recomp
//! names` the check of one name per address (unique.rs), `recomp handwritten-sources <repo> [<module>]` the hand-written
//! code's files, a line each, `recomp trim-ghidra` the metadata of a
//! Ghidra export, `recomp sealed` the check of the generated data files' seals and
//! `recomp merge3` git's merge of them (seal.rs), and `recomp dump <file>` any of the
//! binary files as text.

use civ3_recomp::args::Args;
use civ3_recomp::cfg::Program;
use civ3_recomp::emit::{EmitOptions, emit_module, heap_functions};
use civ3_recomp::metadata::{Metadata, trim_ghidra};
use civ3_recomp::overrides::{self, Overrides};
use civ3_recomp::pe::Image;
use civ3_recomp::util::{RecompileError, Res, basename, read_file, read_text};
use civ3_recomp::{
    audit, cache, heap_audit, libraries, ranges, registers, report, unique, value_coverage,
};
use md5::{Digest, Md5};
use std::time::Instant;

fn recompile(argv: &[String]) -> i32 {
    let args = Args::parse(
        argv,
        &[
            "--input",
            "--metadata",
            "--prefix",
            "--out",
            "--overrides",
            "--names",
            "--cache",
        ],
        &["--stack-audit", "--coverage", "--shadow"],
        &[],
    );
    let (input, metadata_path, prefix, out) = (
        args.required("--input"),
        args.required("--metadata"),
        args.required("--prefix"),
        args.required("--out"),
    );
    let (overrides_path, names_path, cache_dir) = (
        args.value("--overrides"),
        args.value("--names"),
        args.value("--cache"),
    );
    let (stack_audit, coverage, shadow) = (
        args.flag("--stack-audit"),
        args.flag("--coverage"),
        args.flag("--shadow"),
    );
    let key_bool = |b: bool| if b { "True" } else { "False" };
    let callers = civ3_recomp::module::Module::of(&input)
        .ok()
        .filter(|m| !m.is_exe())
        .map(|_| {
            std::path::Path::new(&input)
                .with_file_name(civ3_recomp::module::EXE.file)
                .to_string_lossy()
                .into_owned()
        });
    let mut key = String::new();
    if let Some(dir) = &cache_dir {
        let files = [
            ("input", Some(input.as_str())),
            ("metadata", Some(metadata_path.as_str())),
            ("overrides", overrides_path.as_deref()),
            ("names", names_path.as_deref()),
            // jgl.dll's analysis of scratch registers takes the exe's reads.
            ("callers", callers.as_deref()),
        ];
        let options = [
            format!("prefix={prefix}"),
            format!("stack-audit={}", key_bool(stack_audit)),
            format!("coverage={}", key_bool(coverage)),
            format!("shadow={}", key_bool(shadow)),
        ];
        let restored = cache::key(&files, &options).and_then(|k| {
            key = k;
            cache::restore(dir, &key, &out)
        });
        match restored {
            Ok(Some(line)) => {
                println!("{line} (kept in {dir})");
                return 0;
            }
            Ok(None) => {}
            Err(e) => {
                eprintln!("error: {e}");
                return 1;
            }
        }
    }
    let t0 = Instant::now();
    let run = || -> Res<Result<String, String>> {
        let img = Image::load(&input)?;
        let metadata = Metadata::load(&metadata_path)?;
        if img.md5 != metadata.md5 {
            return Ok(Err(format!(
                "{input} has MD5 {}, but {metadata_path} is for the file with MD5 {}",
                img.md5, metadata.md5
            )));
        }
        let located = |e: RecompileError| RecompileError(format!("{input}: {e}"));
        let body = || -> Res<String> {
            let mut prog = Program::new(img, &metadata)?;
            prog.discover()?;
            let ovr: Overrides = match &overrides_path {
                Some(p) => {
                    let ovr = overrides::load(p)?;
                    overrides::check_strays(&prog, &overrides::load_strays(p)?, &ovr)?;
                    ovr
                }
                None => Overrides::new(),
            };
            // The libraries that are dropped rather than rewritten
            // (libraries.rs), of each module's areas file: what is left of
            // them once their entries are hand-written is not recompiled, and
            // what their original code writes is left out of the state hash,
            // with overrides or without.
            if let Some(p) = &overrides_path {
                // overrides.toml's names in place of the metadata's (unique.rs).
                let mut named = unique::Named::default();
                named.add_file(p)?;
                unique::check_metadata(&metadata_path, &named, &metadata)?;
                overrides::name_functions(&mut prog, &ovr);
            }
            let module = civ3_recomp::module::Module::of(&input).ok();
            let is_exe = module.is_some_and(|m| m.is_exe());
            // A name is one function's in all the modules, so that the shadow
            // check and the data files that name functions need no module.
            if !is_exe && let Some(p) = &overrides_path {
                overrides::check_unique(p, &civ3_recomp::module::EXE.overrides(), &ovr)?;
            }
            let areas = match module {
                Some(m) => Some(libraries::load_areas_of(m)?),
                None => None,
            };
            let mut dropped = match &areas {
                Some(a) => libraries::dropped(&prog, a, &ovr)?,
                None => libraries::Dropped::default(),
            };
            // Nor the hand-written functions' strays, pieces of their originals.
            dropped.gone.extend(libraries::hand_written_strays(&ovr));
            let unhashed = match &areas {
                Some(a) => libraries::unhashed(a)?,
                None => Vec::new(),
            };
            let t1 = Instant::now();
            let listed = overrides_path.as_ref().or(names_path.as_ref());
            // The heap audit's functions are the C runtimes': the exe's, and
            // jgl.dll's debug one.
            let heap = match listed.filter(|_| stack_audit) {
                Some(p) => Some(heap_functions(p)?),
                None => None,
            };
            let options = EmitOptions {
                overrides: overrides_path.as_ref().map(|_| &ovr),
                insns_per_file: None,
                audit: stack_audit,
                coverage,
                dropped: dropped.gone.clone(),
                traps: dropped.traps.clone(),
                unhashed,
                heap,
                originals: shadow,
                dead_copies: if shadow && is_exe { civ3_recomp::emit::dead_copies()? } else { Default::default() },
                // What the audit, coverage and the shadow check add to the code
                // differs with the overrides, so those builds make one or the other.
                without_too: overrides_path.is_some() && !(stack_audit || coverage || shadow),
            };
            let stats = emit_module(&mut prog, &prefix, &out, options)?;
            if let Some(p) = listed {
                // The named globals and imports that hand-written code uses.
                let mut names = overrides::names(p, &prog.img)?;
                // The tokens of the waits that overrides.toml declares, each proven;
                // only the exe's code waits (platform::timer::Spin,
                // platform::window::Round).
                names.tokens = overrides::check_waits(&prog, ovr.values())?;
                if !is_exe {
                    if let Some((n, _)) = names.tokens.spins.first() {
                        return Err(RecompileError(format!(
                            "{p}: {n} waits a spin out, but only civ3::spins::Proven makes the tokens (platform/timer.h)"
                        )));
                    }
                    if let Some((n, _)) = names.tokens.rounds.first() {
                        return Err(RecompileError(format!(
                            "{p}: {n} waits a round out, but only civ3::rounds::Proven makes the tokens (platform/window.h)"
                        )));
                    }
                }
                let path = std::path::Path::new(&out).join(format!("{prefix}_names.h"));
                std::fs::write(&path, overrides::header_in(&names, basename(p), &prefix))
                    .map_err(|e| RecompileError(e.to_string()))?;
                // The globals that are fields of their containers' layouts.
                let (ties, headers) = overrides::ties(p)?;
                let path = std::path::Path::new(&out).join(format!("{prefix}_layout_ties.h"));
                std::fs::write(&path, overrides::ties_header(&ties, &headers, basename(p)))
                    .map_err(|e| RecompileError(e.to_string()))?;
            }
            let t2 = Instant::now();
            // Which scratch registers callers read after each call, for the
            // hand-written code (docs/ARCHITECTURE.md).
            let res = registers::analyze_across(&prog, true, registers::callers_reads(&input)?);
            overrides::check_returns(&ovr, &res)?;
            overrides::check_dead_args(&prog, &ovr)?;
            let path = std::path::Path::new(&out).join(format!("{prefix}_registers.bin"));
            registers::write(&path.to_string_lossy(), &prog, &res)?;
            let t3 = Instant::now();
            let line = format!(
                "{prefix}: {} functions, {} instructions, {} hand-written, {} files, {} warnings",
                stats.functions, stats.insns, stats.overrides, stats.files, stats.warnings
            );
            println!(
                "{line} (discovery {:.3}s, emission {:.3}s, registers {:.3}s)",
                (t1 - t0).as_secs_f64(),
                (t2 - t1).as_secs_f64(),
                (t3 - t2).as_secs_f64()
            );
            Ok(line)
        };
        body().map(Ok).map_err(located)
    };
    match run() {
        Ok(Ok(line)) => {
            if let Some(dir) = &cache_dir
                && let Err(e) = cache::keep(dir, &key, &out, &line)
            {
                eprintln!("error: {e}");
                return 1;
            }
            0
        }
        Ok(Err(message)) => {
            eprintln!("error: {message}");
            1
        }
        Err(e) => {
            eprintln!("error: {e}");
            1
        }
    }
}

fn trim(argv: &[String]) -> Res<()> {
    let [export, binary, dst] = argv else {
        return Err(RecompileError(
            "usage: recomp trim-ghidra <export> <binary> <metadata>".into(),
        ));
    };
    let md5 = format!("{:x}", Md5::digest(read_file(binary)?));
    let meta = trim_ghidra(&read_text(export)?, &md5)?;
    std::fs::write(dst, meta.encode_sealed()).map_err(|e| RecompileError(format!("{dst}: {e}")))
}

fn exit_of(result: Res<()>) -> i32 {
    match result {
        Ok(()) => 0,
        Err(e) => {
            eprintln!("error: {e}");
            1
        }
    }
}

const USAGE: &str = "\
usage: recomp --input <pe> --metadata <meta> --prefix <prefix> --out <dir> [--overrides <toml>]
              [--names <toml>] [--stack-audit] [--coverage] [--shadow] [--cache <dir>]
       recomp report <exe> [--overrides <toml>] [--src <dir>] [--frontier N] [--list N|all] [--out <file>]
              [--functions <tsv>] [--coverage <tsv>...] [--check]
       recomp audit <exe> <logs> [--markdown <file>] [--out <file>] [--kept <file>]
       recomp heap-audit <exe> <logs> [--markdown <file>] [--out <file>]
       recomp value-coverage <exe> <dir> [--out <file>] [--top N]
       recomp ranges probes <exe>
       recomp ranges merge [--out <file>] [--onto <record>] [--older <module>=<toml>] <session>...
       recomp ranges convert <record> <out> [--older <module>=<toml>]...
       recomp evidence <exe> <jgl.dll> [--prune]
       recomp scratch <pe> <start> <end>
       recomp names <exe>
       recomp handwritten-sources <repo> [jgl.dll]
       recomp trim-ghidra <export> <binary> <meta>
       recomp sealed [<file>...]
       recomp sealed --convert
       recomp merge3 <ancestor> <ours> <theirs> <path>
       recomp dump <file>";

fn main() {
    civ3_golden::panics::exit_on_panic();
    let argv: Vec<String> = std::env::args().skip(1).collect();
    if argv.iter().any(|a| a == "--help" || a == "-h") {
        println!("{USAGE}");
        return;
    }
    let rest = argv.get(1..).unwrap_or(&[]);
    let code = match argv.first().map(String::as_str) {
        Some("report") => report::main(rest),
        Some("audit") => audit::main(rest),
        Some("heap-audit") => heap_audit::main(rest),
        Some("value-coverage") => value_coverage::main(rest),
        Some("ranges") => ranges::main(rest),
        Some("evidence") => civ3_recomp::evidence::main(rest),
        Some("names") => unique::main(rest),
        Some("scratch") => civ3_recomp::scratch::main(rest),
        Some("handwritten-sources") if rest.len() == 1 || rest.len() == 2 => {
            // The exe's civ3/, or the folder of the module named second (module.rs).
            let folder = match rest.get(1).map(|m| civ3_recomp::module::Module::of(m)) {
                None => "civ3",
                Some(Ok(m)) => m.folder,
                Some(Err(e)) => {
                    eprintln!("error: {e}");
                    std::process::exit(1);
                }
            };
            println!("{}", overrides::sources_of(&rest[0], folder).join("\n"));
            0
        }
        Some("trim-ghidra") => exit_of(trim(rest)),
        Some("sealed") => civ3_recomp::seal::main(rest),
        Some("merge3") => civ3_recomp::seal::merge3_main(rest),
        Some("dump") if rest.len() == 1 => match civ3_recomp::dump_file(&rest[0]) {
            Ok(text) => {
                print!("{text}");
                0
            }
            Err(e) => {
                eprintln!("error: {e}");
                1
            }
        },
        _ => recompile(&argv),
    };
    std::process::exit(code);
}
