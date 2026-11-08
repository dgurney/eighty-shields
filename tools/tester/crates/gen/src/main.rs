//! The generators' command line, for proving them against the Python ones
//! (PORTING.md) and measuring them.
//!
//!     civ3-gen --programs <dump> | --game <dir> --python <python> --tools <tools dir>
//!              --digest <dir> [--suites a,b] [--filter RE] [--states N] [--seed N]
//!              [--instances N] [--blocks N] [--funcs N] [-j N] [--lift] [--make-only]
//!              [--dump-state TID:K]
//!     civ3-gen compare <digest a> <digest b>
//!     civ3-gen diff-state <state a> <state b>

use civ3_gen::build::{self, Options};
use civ3_gen::harness::snippets_of;
use civ3_gen::{lift, oracle, program};
use std::path::PathBuf;
use std::time::Instant;

fn main() {
    let args: Vec<String> = std::env::args().skip(1).collect();
    match args.first().map(String::as_str) {
        Some("compare") => {
            let bad = oracle::compare(args[1].as_ref(), args[2].as_ref());
            std::process::exit((bad != 0) as i32);
        }
        Some("diff-state") => {
            let differ = oracle::diff_state(args[1].as_ref(), args[2].as_ref());
            std::process::exit(differ as i32);
        }
        _ => run(&args),
    }
}

fn run(args: &[String]) {
    let mut o = Options {
        suites: "forms,edge,sweep,x87,blocks,funcs".split(',').map(str::to_owned).collect(),
        states: 48,
        instances: 6,
        blocks: 4000,
        funcs: 3000,
        seed: 1,
        filter: None,
        jobs: std::thread::available_parallelism().map_or(1, |n| n.get()),
    };
    let (mut programs_path, mut game, mut digest, mut python, mut tools) = (None, None, None, None, None);
    let (mut do_lift, mut dump_state, mut make_only) = (false, None, false);
    let mut it = args.iter();
    while let Some(a) = it.next() {
        let mut value = || it.next().unwrap_or_else(|| panic!("{a} needs a value")).clone();
        match a.as_str() {
            "--programs" => programs_path = Some(PathBuf::from(value())),
            "--game" => game = Some(PathBuf::from(value())),
            "--digest" => digest = Some(PathBuf::from(value())),
            "--suites" => o.suites = value().split(',').map(str::to_owned).collect(),
            "--filter" => o.filter = Some(value()),
            "--states" => o.states = value().parse().unwrap(),
            "--seed" => o.seed = value().parse().unwrap(),
            "--instances" => o.instances = value().parse().unwrap(),
            "--blocks" => o.blocks = value().parse().unwrap(),
            "--funcs" => o.funcs = value().parse().unwrap(),
            "-j" => o.jobs = value().parse().unwrap(),
            "--python" => python = Some(PathBuf::from(value())),
            "--tools" => tools = Some(PathBuf::from(value())),
            "--lift" => do_lift = true,
            "--make-only" => make_only = true,
            "--dump-state" => dump_state = Some(value()),
            other => panic!("unknown argument {other}"),
        }
    }
    let t0 = Instant::now();
    let programs = if o.needs_programs() {
        let data = match programs_path {
            Some(path) => std::fs::read(path).unwrap(),
            None => {
                let game = std::path::absolute(game.expect("these suites need --programs or --game")).unwrap();
                let path = std::env::temp_dir().join(format!("civ3-gen-programs-{}.bin", std::process::id()));
                program::dump(python.as_ref().expect("--game needs --python"), tools.as_ref().expect("--game needs --tools"), &game, &path);
                let data = std::fs::read(&path).unwrap();
                std::fs::remove_file(&path).unwrap();
                data
            }
        };
        program::read_dump(&data)
    } else {
        Vec::new()
    };
    let t1 = Instant::now();
    eprintln!("the programs in {:.3}s", (t1 - t0).as_secs_f64());
    let tests = build::make_tests(&o, &programs);
    let order = build::assembly_order(&tests);
    let snippets = snippets_of(order.iter().map(|k| &tests[*k]));
    let t2 = Instant::now();
    eprintln!("{} tests, {} snippets (generation {:.3}s)", tests.len(), snippets.len(), (t2 - t1).as_secs_f64());
    if make_only {
        let (states, sum) = oracle::make_all_states(&tests, o.states, o.seed, o.jobs);
        eprintln!("made {states} states in {:.3}s ({sum:x})", t2.elapsed().as_secs_f64());
        return;
    }
    let out = digest.expect("--digest <dir>");
    let dir = out.join("build");
    let assembled = build::assemble(&snippets, &dir);
    let t3 = Instant::now();
    eprintln!("assembled in {:.3}s", (t3 - t2).as_secs_f64());
    if let Some(want) = dump_state {
        let (tid, k) = want.split_once(':').expect("TID:K, both in hexadecimal");
        let (tid, k) = (usize::from_str_radix(tid, 16).unwrap(), usize::from_str_radix(k, 16).unwrap());
        let path = out.join(format!("state-{tid:x}-{k:x}.rs.bin"));
        oracle::dump_state(&tests[tid], k, o.states, o.seed, &path);
        eprintln!("wrote {}", path.display());
        return;
    }
    let states = oracle::write_digests(&tests, &assembled, o.states, o.seed, o.jobs, &out.join("digest.bin"));
    let t4 = Instant::now();
    eprintln!("{states} states digested in {:.3}s", (t4 - t3).as_secs_f64());
    if do_lift {
        let python = python.expect("--lift needs --python");
        let tools = tools.expect("--lift needs --tools");
        let request = build::lift_request(&snippets, &assembled.symbols);
        let request_path = out.join("lift-request.bin");
        std::fs::write(&request_path, request.encode(&std::fs::canonicalize(&assembled.code_path).unwrap())).unwrap();
        let response = out.join("lifted.bin");
        lift::run(&python, &tools, &std::fs::canonicalize(&request_path).unwrap(), &std::path::absolute(&response).unwrap(), o.jobs);
        eprintln!("lifted in {:.3}s", t4.elapsed().as_secs_f64());
    }
}
