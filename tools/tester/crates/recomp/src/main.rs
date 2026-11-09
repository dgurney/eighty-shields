//! The static recompiler's command line.
//!
//!     recomp --input Civ3Conquests.exe --metadata tools/recomp/data/Civ3Conquests.exe.meta \
//!         --prefix civ3 --out gen/civ3
//!
//! `recomp report` is the readable source's progress report, `recomp audit` the
//! stack audit's, `recomp heap-audit` the heap audit's, `recomp value-coverage` what
//! the value hash leaves out, `recomp ranges` the record of real games' values, `recomp handwritten-sources <repo>` the hand-written
//! code's files, a line each, `recomp dump-programs` and `lift-tests` what the
//! tester asks of the recompiler by file, `recomp trim-ghidra` the metadata of a
//! Ghidra export, and `recomp dump <file>` any of the binary files as text.

use civ3_recomp::args::Args;
use civ3_recomp::cfg::Program;
use civ3_recomp::emit::{EmitOptions, emit_module, heap_functions};
use civ3_recomp::metadata::{Metadata, trim_ghidra};
use civ3_recomp::overrides::{self, Overrides};
use civ3_recomp::pe::Image;
use civ3_recomp::util::{RecompileError, Res, basename, read_file, read_text};
use civ3_recomp::{
    audit, cache, heap_audit, libraries, ranges, registers, report, testlift, value_coverage,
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
    let py_bool = |b: bool| if b { "True" } else { "False" };
    let mut key = String::new();
    if let Some(dir) = &cache_dir {
        let files = [
            ("input", Some(input.as_str())),
            ("metadata", Some(metadata_path.as_str())),
            ("overrides", overrides_path.as_deref()),
            ("names", names_path.as_deref()),
        ];
        let options = [
            format!("prefix={prefix}"),
            format!("stack-audit={}", py_bool(stack_audit)),
            format!("coverage={}", py_bool(coverage)),
            format!("shadow={}", py_bool(shadow)),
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
            // The exe's libraries that are dropped rather than rewritten
            // (libraries.rs): what is left of them once their entries are
            // hand-written is not recompiled, and what their original code
            // writes is left out of the state hash, with overrides or without.
            let is_exe = basename(&input).to_lowercase() == "civ3conquests.exe";
            let areas = if is_exe {
                Some(libraries::load_areas()?)
            } else {
                None
            };
            let dropped = match &areas {
                Some(a) => libraries::dropped(&prog, a, &ovr)?,
                None => libraries::Dropped::default(),
            };
            let unhashed = match &areas {
                Some(a) => libraries::unhashed(a)?,
                None => Vec::new(),
            };
            let t1 = Instant::now();
            let listed = overrides_path.as_ref().or(names_path.as_ref());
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
                // What the audit, coverage and the shadow check add to the code
                // differs with the overrides, so those builds make one or the other.
                without_too: overrides_path.is_some() && !(stack_audit || coverage || shadow),
            };
            let stats = emit_module(&mut prog, &prefix, &out, options)?;
            if let Some(p) = listed {
                // The named globals and imports that hand-written code uses.
                let names = overrides::names(p, &prog.img)?;
                let path = std::path::Path::new(&out).join(format!("{prefix}_names.h"));
                std::fs::write(&path, overrides::header(&names, basename(p)))
                    .map_err(|e| RecompileError(e.to_string()))?;
            }
            let t2 = Instant::now();
            // Which scratch registers callers read after each call, for the
            // hand-written code (docs/ARCHITECTURE.md).
            let res = registers::analyze(&prog, true);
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
    std::fs::write(dst, meta.encode()).map_err(|e| RecompileError(format!("{dst}: {e}")))
}

fn lift_tests(argv: &[String]) -> Res<()> {
    let mut positional = Vec::new();
    let mut jobs = std::thread::available_parallelism().map_or(1, |n| n.get());
    let mut k = 0;
    while k < argv.len() {
        if argv[k] == "-j" {
            jobs = argv[k + 1]
                .parse()
                .map_err(|_| RecompileError("-j takes a number".into()))?;
            k += 2;
        } else {
            positional.push(argv[k].clone());
            k += 1;
        }
    }
    testlift::run_lift_tests(&positional[0], &positional[1], jobs)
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
       recomp report <exe> [--overrides <toml>] [--src <dir>] [--frontier N] [--out <file>] [--coverage <tsv>...]
       recomp audit <exe> <logs> [--markdown <file>] [--out <file>] [--kept <file>]
       recomp heap-audit <exe> <logs> [--markdown <file>] [--out <file>]
       recomp value-coverage <exe> <dir> [--out <file>] [--top N]
       recomp ranges probes <exe>
       recomp ranges merge [--out <file>] <session>...
       recomp handwritten-sources <repo>
       recomp dump-programs <game dir> <out>
       recomp lift-tests <request> <response> [-j N]
       recomp trim-ghidra <export> <binary> <meta>
       recomp dump <file>";

fn main() {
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
        Some("handwritten-sources") if rest.len() == 1 => {
            println!("{}", overrides::sources(&rest[0]).join("\n"));
            0
        }
        Some("dump-programs") if rest.len() >= 2 => {
            exit_of(testlift::run_dump_programs(&rest[0], &rest[1]))
        }
        Some("lift-tests") if rest.len() >= 2 => exit_of(lift_tests(rest)),
        Some("trim-ghidra") => exit_of(trim(rest)),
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
