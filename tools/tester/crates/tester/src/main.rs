//! The differential tester of the recompiler and the hand-written game code:
//! tools/tester/README.md says what it compares. One program, with the
//! generators and the recompiler in this process; the only others are the assembler
//! and the C++ compiler, whose output is the code under test.

mod all;
mod assumptions;
mod conv;
mod receipt;
mod coverage;
mod cxx;
mod draws;
mod mutations;
mod report;
mod selfcheck;
mod stubs;
mod waivers;
mod work;

use civ3_gen::build::{self, Options, OverridesSuite};
use civ3_golden::heavy;
use civ3_gen::harness as h;
use civ3_gen_core::registry::Module;
use civ3_gen_core::suite::Suite;
use std::path::{Path, PathBuf};
use std::time::Instant;

fn modules() -> Vec<Module> {
    [
        civ3_gen_rules::modules(),
        civ3_gen_maps::modules(),
        civ3_gen_files::modules(),
        civ3_gen_dedicated::modules(),
        civ3_gen_units::modules(),
        civ3_gen_cities::modules(),
        civ3_gen_moves::modules(),
        civ3_gen_engine::modules(),
        civ3_gen_controls::modules(),
        civ3_gen_ui::modules(),
        civ3_gen_jgl::modules(),
    ]
    .into_iter()
    .flatten()
    .collect()
}

const DEFAULT_SUITES: &str = "forms,edge,sweep,x87,blocks,funcs,overrides";
const USAGE: &str = "usage: civ3-tester [--game DIR] [--build-dir DIR] [--suites a,b] [--states N] [--instances N]
                   [--blocks N] [--funcs N] [--seed N] [-j N] [--filter REGEX] [--corpus PATH]...
                   [-D NAME=VALUE]... [--max-print N] [--all-failures] [--ignore-known-counts]
                   [--fill-traces N] [--long] [--keep-specs [REGEX]] [--again] [-v]
                   [--profile=DIR] [--profile-every=N]
       civ3-tester selfcheck [--game DIR] [--build-dir DIR] [-j N] [--long] [-v]
       civ3-tester mutations <new scratch directory> [--from=PLANT] [<function> ...]
       civ3-tester assumptions [--game DIR] [--limit N]
       civ3-tester stubs [REASON]... [--body] [--recompiled]
       civ3-tester draws [--game DIR] [--all] [--paths] [--tree] [--why] [--without NAME,...]
       civ3-tester replay <spec> <shared object> [max failures printed per test]
       civ3-tester all --scratch DIR [--game DIR] [--cxx COMPILER] [--fresh-ffmpeg] [--dependencies DIR] [--keep] [--skip PHASE,...]
       civ3-tester golden ... | stop [--now] | resume | savediff ... | savedebug ... | control ...";

pub struct Args {
    pub game: PathBuf,
    pub build_dir: PathBuf,
    pub suites: Vec<String>,
    pub states: usize,
    pub instances: usize,
    pub blocks: usize,
    pub funcs: usize,
    pub seed: i64,
    pub jobs: usize,
    pub filter: Option<String>,
    pub corpus: Vec<String>,
    pub defines: Vec<String>,
    pub max_print: usize,
    pub all_failures: bool,
    pub ignore_known_counts: bool,
    pub fill_traces: Option<i32>,
    pub long: bool,
    pub keep_specs: Option<String>,
    pub again: bool,
    pub verbose: bool,
    /// The recorded known-difference counts hold for the default test set.
    pub default_run: bool,
    /// Nothing narrows or weakens the tests of the suites run: the states, the
    /// seed, the corpus, the known counts, the compiler's defines and the test set
    /// are the defaults, and the run is one, not --again's. Such a run of the
    /// overrides suite or of the self-check leaves a receipt (receipt.rs).
    pub unweakened: bool,
}

/// The repository's root: where this program was built from, a frozen copy's own
/// when it is built from one.
fn repo_root() -> PathBuf {
    match std::env::var_os("CIV3_REPO") {
        Some(r) => r.into(),
        None => Path::new(env!("CARGO_MANIFEST_DIR")).ancestors().nth(4).unwrap().to_owned(),
    }
}

fn default_build_dir(root: &Path) -> PathBuf {
    use sha2::{Digest, Sha256};
    let cache = std::env::var_os("XDG_CACHE_HOME").map_or_else(|| PathBuf::from(std::env::var_os("HOME").expect("HOME")).join(".cache"), PathBuf::from);
    let real = std::fs::canonicalize(root).unwrap_or_else(|_| root.to_owned());
    let tag: String = Sha256::digest(real.to_str().unwrap().as_bytes()).iter().take(4).map(|b| format!("{b:02x}")).collect();
    cache.join("civ3-difftest").join(format!("{}-{tag}", real.file_name().unwrap().to_str().unwrap())).join("tester")
}

fn parse_args(argv: &[String], root: &Path) -> Args {
    let default_game = std::env::var_os("CIV3_DIR").map_or_else(|| root.join("game_gog"), PathBuf::from);
    let mut a = Args {
        game: default_game,
        build_dir: PathBuf::new(),
        suites: DEFAULT_SUITES.split(',').map(str::to_owned).collect(),
        states: 48,
        instances: 6,
        blocks: 4000,
        funcs: 3000,
        seed: 1,
        jobs: heavy::jobs(),
        filter: None,
        corpus: Vec::new(),
        defines: Vec::new(),
        max_print: 3,
        all_failures: false,
        ignore_known_counts: false,
        fill_traces: None,
        long: false,
        keep_specs: None,
        again: false,
        verbose: false,
        default_run: false,
        unweakened: false,
    };
    let mut build_dir = None;
    // Whether --suites, and the other test counts and the seed, are the defaults.
    let mut suites = true;
    let mut defaults = true;
    let mut k = 0;
    while k < argv.len() {
        // `--name=value` as well as `--name value`.
        let (name, mut inline) = match argv[k].split_once('=') {
            Some((n, v)) if n.starts_with("--") => (n.to_owned(), Some(v.to_owned())),
            _ => (argv[k].clone(), None),
        };
        k += 1;
        let mut value = |what: &str| -> String {
            if let Some(v) = inline.take() {
                return v;
            }
            k += 1;
            argv.get(k - 1).unwrap_or_else(|| die(&format!("{what} needs a value"))).clone()
        };
        let number = |s: String, what: &str| -> i64 { s.parse().unwrap_or_else(|_| die(&format!("{what} takes a number"))) };
        match name.as_str() {
            "--game" => a.game = value("--game").into(),
            "--build-dir" => build_dir = Some(PathBuf::from(value("--build-dir"))),
            "--suites" => {
                let v = value("--suites");
                suites &= v == DEFAULT_SUITES;
                a.suites = v.split(',').map(str::to_owned).collect();
            }
            "--states" => {
                a.states = number(value("--states"), "--states") as usize;
                defaults &= a.states == 48;
            }
            "--instances" => {
                a.instances = number(value("--instances"), "--instances") as usize;
                defaults &= a.instances == 6;
            }
            "--blocks" => {
                a.blocks = number(value("--blocks"), "--blocks") as usize;
                defaults &= a.blocks == 4000;
            }
            "--funcs" => {
                a.funcs = number(value("--funcs"), "--funcs") as usize;
                defaults &= a.funcs == 3000;
            }
            "--seed" => {
                a.seed = number(value("--seed"), "--seed");
                defaults &= a.seed == 1;
            }
            "-j" | "--jobs" => a.jobs = number(value("-j"), "-j") as usize,
            "--filter" => a.filter = Some(value("--filter")),
            "--corpus" => a.corpus.push(value("--corpus")),
            "-D" | "--define" => a.defines.push(value("-D")),
            "--max-print" => a.max_print = number(value("--max-print"), "--max-print") as usize,
            "--all-failures" => a.all_failures = true,
            "--ignore-known-counts" => a.ignore_known_counts = true,
            "--fill-traces" => a.fill_traces = Some(number(value("--fill-traces"), "--fill-traces") as i32),
            "--long" => a.long = true,
            "--keep-specs" => {
                // An optional value: what follows it if that is no option.
                a.keep_specs = Some(match inline.take() {
                    Some(v) => v,
                    None if argv.get(k).is_some_and(|n| !n.starts_with('-')) => {
                        k += 1;
                        argv[k - 1].clone()
                    }
                    None => String::new(),
                });
            }
            "--again" => a.again = true,
            "-v" | "--verbose" => a.verbose = true,
            "-h" | "--help" => {
                println!("{USAGE}");
                std::process::exit(0);
            }
            n if n.starts_with("-D") => a.defines.push(n[2..].to_owned()),
            n if n.starts_with("-j") => a.jobs = number(n[2..].to_owned(), "-j") as usize,
            other => die(&format!("unknown argument {other}\n{USAGE}")),
        }
    }
    a.build_dir = build_dir.unwrap_or_else(|| default_build_dir(root));
    a.default_run = suites && defaults && !a.ignore_known_counts;
    a.unweakened = defaults && !a.ignore_known_counts && a.filter.is_none() && a.corpus.is_empty() && a.defines.is_empty() && !a.again;
    a
}

fn die(msg: &str) -> ! {
    eprintln!("{msg}");
    std::process::exit(2)
}

/// Rejects expensive tracing before waiting for the lock or compiling.
fn check_tracing(a: &Args) {
    let instructions = civ3_engine::driver::instruction_trace_requested();
    if a.long {
        return;
    }
    if instructions {
        die("instruction tracing (DIFFTEST_TRACE) requires --long");
    }
    let traces = std::env::var("DIFFTEST_FILL_TRACES").unwrap_or_default();
    let traces: i64 = if traces.is_empty() { 0 } else { traces.parse().unwrap_or_else(|_| die("DIFFTEST_FILL_TRACES must be an integer")) };
    if traces > 0 {
        die("fill tracing (DIFFTEST_FILL_TRACES > 0) requires --long");
    }
}

/// The time of each part of a run, as it goes.
struct Phases {
    last: Instant,
    start: Instant,
}

impl Phases {
    fn new() -> Self {
        let now = Instant::now();
        Phases { last: now, start: now }
    }

    fn done(&mut self, what: &str) {
        let now = Instant::now();
        eprintln!("{what} in {:.1}s", (now - self.last).as_secs_f64());
        self.last = now;
    }
}

fn replay(argv: &[String]) -> i32 {
    if argv.len() < 2 {
        die(USAGE);
    }
    cxx::open(Path::new(&argv[1]), false);
    let mut args = vec!["replay".to_owned(), argv[0].clone()];
    args.extend(argv.get(2).cloned());
    civ3_engine::driver::text_main(&args)
}

fn main() {
    civ3_golden::panics::exit_on_panic();
    let argv: Vec<String> = std::env::args().skip(1).filter(|a| {
        // Before starting any threads, also for the checkpoint's child commands.
        for (option, env) in [("--profile=", "CIV3R_PROFILE"), ("--profile-every=", "CIV3R_PROFILE_EVERY")] {
            if let Some(value) = a.strip_prefix(option) {
                unsafe { std::env::set_var(env, value) };
                return false;
            }
        }
        true
    }).collect();
    if let Some(code) = civ3_golden::command(&argv) {
        std::process::exit(code);
    }
    match argv.first().map(String::as_str) {
        Some("replay") => std::process::exit(replay(&argv[1..])),
        Some("selfcheck") => std::process::exit(run(&argv[1..], true)),
        Some("mutations") => std::process::exit(mutations::main(&argv[1..], &repo_root())),
        Some("assumptions") => std::process::exit(assumptions::main(&argv[1..], &repo_root())),
        Some("all") => std::process::exit(all::main(&argv[1..], &repo_root())),
        Some("waivers") => std::process::exit(waivers::main(&argv[1..], &repo_root())),
        Some("stubs") => std::process::exit(stubs::main(&argv[1..])),
        Some("draws") => std::process::exit(draws::main(&argv[1..], &repo_root())),
        _ => std::process::exit(run(&argv, false)),
    }
}

fn pool(jobs: usize) -> rayon::ThreadPool {
    rayon::ThreadPoolBuilder::new().num_threads(jobs.max(1)).build().expect("the recompiler's threads")
}

/// `selfcheck_only`: the self-check, on a build of only its functions' tests.
fn run(argv: &[String], selfcheck_only: bool) -> i32 {
    for k in civ3_gen::known::KNOWN {
        civ3_gen::known::validate_fill(&k.allow);
    }
    let root = repo_root();
    // A stub of a hand-written function has its reason (#394).
    let stubs = stubs::account().unwrap_or_else(|e| die(&e));
    // An addition to a table of waivers changes waivers.txt in the same commit (#393).
    if let Err(e) = waivers::check(&root) {
        die(&e);
    }
    let mut a = parse_args(argv, &root);
    let gate_kind = if selfcheck_only {
        Some("selfcheck")
    } else {
        a.suites.iter().any(|s| s == "overrides").then_some("overrides")
    }
    .filter(|_| a.unweakened);
    if selfcheck_only {
        a = selfcheck::options(a, &modules());
    }
    if let Some(n) = a.fill_traces {
        unsafe { std::env::set_var("DIFFTEST_FILL_TRACES", n.to_string()) };
    } else if std::env::var_os("DIFFTEST_FILL_TRACES").is_none() {
        unsafe { std::env::set_var("DIFFTEST_FILL_TRACES", "0") };
    }
    check_tracing(&a);
    // The generated data files are their generators' (recomp sealed, #398), checked
    // before the run waits for the lock.
    let sealed = civ3_recomp::seal::check_repo(&root);
    if !sealed.errors.is_empty() {
        die(&format!("the generated data files (recomp sealed):\n{}", sealed.errors.join("\n")));
    }
    let what = format!("civ3-tester{} in {}", a.filter.as_ref().map_or(String::new(), |f| format!(" --filter {}", &f[..f.len().min(60)])), root.display());
    let mut lock = heavy::acquire(&what, &[&a.build_dir]);
    let gate = gate_kind.map(|kind| receipt::Gate::start(kind, &root).unwrap_or_else(|e| die(&format!("the inputs' key for the receipt: {e}"))));
    let mut phases = Phases::new();
    std::fs::create_dir_all(&a.build_dir).unwrap_or_else(|e| die(&format!("{}: {e}", a.build_dir.display())));
    let build_dir = std::fs::canonicalize(&a.build_dir).unwrap();

    let needs_programs = a.suites.iter().any(|s| matches!(s.as_str(), "forms" | "blocks" | "funcs" | "overrides"));
    let on_overrides = a.suites.iter().any(|s| s == "overrides");
    let (programs, codes) = if needs_programs {
        // Refuses another game's binaries before the long work.
        pool(a.jobs).install(|| civ3_gen::program::discover(&a.game, on_overrides)).unwrap_or_else(|e| die(&e))
    } else {
        (Vec::new(), Vec::new())
    };
    phases.done("discovered the game's functions");
    if on_overrides {
        // The tables' claims of what the game allows cite its code (#391).
        let checked = civ3_recomp::evidence::check_repo(&codes).unwrap_or_else(|e| die(&e.0));
        if !checked.errors.is_empty() {
            die(&format!("the evidence of limits.toml and overrides.toml (recomp evidence):\n{}", checked.errors.join("\n")));
        }
    }
    if on_overrides {
        // A stub makes the draws its function makes before a tested function's (#401).
        if let Err(e) = draws::check(&root, &a.game) {
            die(&e);
        }
    }
    heavy::stop_if_draining("discovering the game's functions");

    let suite = Suite::new(modules(), root.clone());
    let options = Options {
        suites: a.suites.clone(),
        states: a.states,
        instances: a.instances,
        blocks: a.blocks,
        funcs: a.funcs,
        seed: a.seed,
        filter: a.filter.clone(),
        jobs: a.jobs,
        game: Some(a.game.clone()),
        data: build_dir.clone(),
        corpus: if selfcheck_only {
            build::Corpus::Paths(Vec::new())
        } else if a.corpus.is_empty() {
            build::Corpus::Default
        } else {
            build::Corpus::Paths(a.corpus.clone())
        },
    };
    let made = build::make_tests(&options, &programs, on_overrides.then_some(&suite as &dyn OverridesSuite));
    let tests = made.tests;
    if tests.is_empty() {
        println!("no tests selected");
        return 1;
    }
    let order = build::assembly_order(&tests);
    let snippets = h::snippets_of(order.iter().map(|k| &tests[*k]));
    eprintln!("{} tests, {} snippets", tests.len(), snippets.len());
    phases.done("made the tests");
    heavy::stop_if_draining("making the tests");
    eprintln!("building in {}", build_dir.display());
    let assembled = build::assemble(&snippets, &build_dir);
    phases.done("assembled");
    heavy::stop_if_draining("assembling the tests");

    let mut request = build::lift_request(&snippets, &assembled.symbols);
    let (hand_names, named) = if on_overrides { suite.lift_names(&snippets) } else { (Vec::new(), Vec::new()) };
    request.hand_written = hand_names.clone();
    request.named = named.clone();
    let (lifted, prog) = civ3_gen::lift::run(&assembled.code, &request, a.jobs).unwrap_or_else(|e| die(&e));
    phases.done("lifted");
    heavy::stop_if_draining("lifting the tests");
    let warnings = report::check_warnings(&lifted.warnings, &tests);

    let (headers, source) = if hand_names.is_empty() { (Vec::new(), String::new()) } else { suite.sources(&snippets) };
    let builder = cxx::Build {
        root: root.clone(),
        dir: build_dir.clone(),
        hand_dir: if selfcheck_only { build_dir.parent().unwrap().to_owned() } else { build_dir.clone() },
        jobs: a.jobs,
        verbose: a.verbose,
        defines: a.defines.clone(),
        cxx: std::env::var("CXX").unwrap_or_else(|_| "g++".to_owned()),
    };
    let rounds = if selfcheck_only { selfcheck::Rounds::new(&root, &modules()) } else { selfcheck::Rounds::none() };
    let planted = rounds.sources();
    let hand = cxx::HandWritten {
        names: hand_names.clone(),
        named,
        headers,
        source,
        files_header: civ3_gen_stubs::files_stubs::header(civ3_gen_stubs::consts::LAST_ERROR),
        clock_header: civ3_gen_stubs::marks::waits::header(),
    };
    let masked = if on_overrides { suite.masked() } else { Vec::new() };
    let copied_stores: Vec<_> = if on_overrides {
        civ3_recomp::emit::dead_copies_from(&root.join("tools/tester/data/dead-copies.toml"))
            .unwrap_or_else(|e| die(&e.to_string())).into_iter().collect()
    } else { Vec::new() };
    let image: Vec<(u32, Vec<u8>)> = if on_overrides { suite.image().into_iter().map(|(a, d)| (a as u32, d)).collect() } else { Vec::new() };
    let (code_fd, code_size) = civ3_engine::driver::code_file(&assembled.code);
    let [small, big] = h::layouts();
    let mut places = if on_overrides { suite.places() } else { Vec::new() };
    let untested_overrides = if on_overrides { suite.untested() } else { Vec::new() };
    places.extend(report::TESTER_SLOTS.iter().map(|(a, n)| (*a, 4, (*n).to_owned())));
    places.sort();
    civ3_gen_checks::ranges::preload();

    let keep = a.keep_specs.as_ref().map(|re| {
        let mut layout = vec![layout_line(&assembled.code_path, &small, &big)];
        for (at, data) in &image {
            let path = build_dir.join(format!("image-{at:08x}.bin"));
            std::fs::write(&path, data).unwrap();
            layout.push(format!("R {at:x} {}", path.display()));
        }
        work::KeepSpecs { dir: build_dir.clone(), filter: (!re.is_empty()).then(|| civ3_gen::regex::Regex::new(re)), layout }
    });
    let work_list: Vec<usize> = if selfcheck_only { Vec::new() } else { tests.iter().filter(|t| t.variant_of.is_none()).map(|t| t.tid).collect() };
    let planted_runs = rounds.runs(&tests);
    let slot_count = tests.len() + planted_runs.iter().map(|r| 1 + tests[r.test].variants.len()).sum::<usize>();
    let plan = work::Plan {
        tests: &tests,
        work: work_list,
        symbols: &assembled.symbols,
        masked: &masked,
        copied_stores: &copied_stores,
        nstates: a.states,
        seed: a.seed,
        max_print: a.max_print as u32,
        code_fd,
        code_size,
        image,
        code_base: h::CODE_BASE as u32,
        fs_base: h::FS_BASE as u32,
        regions: [small, big],
        zones: conv::zones(&tests),
        keep,
        planted: planted_runs,
    };

    let mut opened: *mut libc::c_void = std::ptr::null_mut();
    loop {
        let compiled = builder.compile(&lifted.funcs, &hand, &planted).unwrap_or_else(|e| {
            eprintln!("{e}");
            std::process::exit(1)
        });
        phases.done(if planted.is_empty() { "compiled" } else { "compiled, with the planted bugs" });
        heavy::stop_if_draining("compiling the tests");
        if !opened.is_null() {
            unsafe { libc::dlclose(opened) };
        }
        opened = cxx::open(&compiled.so, !planted.is_empty());
        let mut patches = selfcheck::patch::Patches::load(&compiled.so, opened, &compiled.plants);
        if selfcheck_only {
            phases.done("opened the planted bugs");
        }
        let shared = work::Shared::new(slot_count, a.jobs);
        if let Err(e) = work::run(&plan, &mut patches, &shared, a.jobs) {
            eprintln!("{e}");
            return 1;
        }
        let taken = shared.taken(plan.count());
        if taken < plan.count() {
            // Before the report and the receipt: a part of the tests is no verdict.
            heavy::exit_drained(&format!("running {} of {} tests{}", plan.runs(taken), plan.runs(plan.count()), if selfcheck_only { " with the planted bugs" } else { "" }));
        }
        let mut results = work::Results::default();
        for k in 0..a.jobs {
            work::read_arena(shared.arena(k), &mut results);
        }
        for (id, state) in &results.reached {
            eprintln!("Q {id:x} {state:x}");
        }
        let run_micros = shared.run_micros();
        let (first, last) = shared.ends(a.jobs);
        let (longest_slot, longest_test) = plan.work.iter().map(|k| (*k, *k))
            .chain(plan.planted.iter().map(|p| (p.first_slot, p.test)))
            .max_by_key(|(slot, _)| shared.slot(*slot).micros).unwrap();
        eprintln!(
            "accumulated worker elapsed: driver {:.1}s, making states {:.1}s; actual worker CPU {:.1}s; workers ended between {first:.1}s and {last:.1}s; longest test {:.1}s: {} | {}",
            run_micros as f64 * 1e-6,
            shared.make_micros() as f64 * 1e-6,
            shared.cpu_micros() as f64 * 1e-6,
            shared.slot(longest_slot).micros as f64 * 1e-6,
            tests[longest_test].group,
            tests[longest_test].desc
        );
        phases.done("ran");
        if selfcheck_only {
            let bad = rounds.report(&plan.planted, &shared, &tests) + selfcheck::bookkeeping(&a, &root, &build_dir, &mut phases);
            eprintln!("{:.1}s in all", phases.start.elapsed().as_secs_f64());
            let status = (bad != 0) as i32;
            if let Some(gate) = gate {
                gate.finish(status, &a.game);
            }
            return status;
        }
        let path = build_dir.join("report.txt");
        let input = report::Input {
            tests: &tests,
            slots: (0..tests.len()).map(|k| shared.slot(k)).collect(),
            results,
            funcs: &lifted.funcs,
            forms: made.forms.as_ref(),
            untested: &made.untested,
            untested_overrides: &untested_overrides,
            places: &places,
            prog: &prog,
            hand_written: &hand_names,
            warnings: &warnings,
            stubs,
        };
        let status = report::write(&input, &a, &path);
        phases.done("wrote the report");
        eprintln!("{:.1}s in all", phases.start.elapsed().as_secs_f64());
        if !a.again {
            if let Some(gate) = gate {
                gate.finish(status, &a.game);
            }
            return status;
        }
        eprintln!("Return runs the tests again (end of input stops)");
        // Not while it waits for the input: another run may take the machine.
        heavy::release(lock);
        let mut line = String::new();
        if std::io::stdin().read_line(&mut line).unwrap_or(0) == 0 {
            return status;
        }
        lock = heavy::acquire(&what, &[&a.build_dir]);
        phases = Phases::new();
    }
}

/// The spec's L line: the regions of every test, then after a `+` those that the
/// tests of the BIG region (Test::big, a `Y` line) have more.
fn layout_line(code: &Path, regions: &[(u32, u32)], big: &[(u32, u32)]) -> String {
    let mut parts = vec!["L".to_owned(), format!("{:x}", h::CODE_BASE), code.display().to_string(), format!("{:x}", h::FS_BASE)];
    for (k, (b, s)) in regions.iter().chain(big).enumerate() {
        if k == regions.len() {
            parts.push("+".to_owned());
        }
        parts.push(format!("{b:x}"));
        parts.push(format!("{s:x}"));
    }
    parts.join(" ")
}
