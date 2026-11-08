//! Prints real_biq's results on the install's records as text, to compare with
//! a Python script's: civ3-gen-checks biq_dump <game dir>.

use civ3_gen::pyrandom::Random;
use civ3_gen_checks::real_biq as r;

fn h(b: &[u8]) -> String {
    let mut v: u64 = 0xcbf29ce484222325;
    for c in b {
        v = (v ^ *c as u64).wrapping_mul(0x100000001b3);
    }
    format!("{v:x}:{}", b.len())
}

fn ints(xs: &[i64]) -> String {
    xs.iter().map(i64::to_string).collect::<Vec<_>>().join(",")
}

fn bytes_list(xs: &[Vec<u8>]) -> String {
    if xs.is_empty() {
        return String::new();
    }
    format!("[{}]", xs.iter().map(|x| h(x)).collect::<Vec<_>>().join(" "))
}

fn int_lists(xs: &[Vec<i64>]) -> String {
    if xs.is_empty() {
        return String::new();
    }
    format!("[{}]", xs.iter().map(|x| ints(x)).collect::<Vec<_>>().join(" "))
}

type Show = fn(&[u8]) -> String;

fn or_dash<T>(r: Option<T>, f: impl Fn(T) -> String) -> String {
    r.map_or("-".to_owned(), f)
}

fn funcs() -> Vec<(&'static str, Show)> {
    vec![
        ("RULE", |b| or_dash(r::rules(b), |x| format!("{} {} {}", h(&x.0), ints(&x.1), h(&x.2)))),
        ("LEAD", |b| or_dash(r::leader(b), |x| format!("{} {} {}", h(&x.0), h(&x.1), h(&x.2)))),
        ("PRTO", |b| or_dash(r::unit_type(b), |x| format!("{} {}", h(&x.0), ints(&x.1)))),
        ("GOVT", |b| or_dash(r::government(b), |x| format!("{} {}", h(&x.0), h(&x.1)))),
        ("RACE", |b| or_dash(r::civilization(b), |x| format!("{} {}", h(&x.0), bytes_list(&x.1)))),
        ("TERR", |b| or_dash(r::terrain(b), |x| format!("{} {}", h(&x.0), h(&x.1)))),
        ("GAME", |b| or_dash(r::game_setup(b), |x| format!("{} {} {}", h(&x.0), ints(&x.1), ints(&x.2)))),
        ("GAME", |b| or_dash(r::mapped("GAME", b), |x| format!("{} {}", h(&x.0), int_lists(&x.1)))),
        ("CITY", |b| or_dash(r::mapped("CITY", b), |x| format!("{} {}", h(&x.0), int_lists(&x.1)))),
        ("UNIT", |b| or_dash(r::mapped("UNIT", b), |x| format!("{} {}", h(&x.0), int_lists(&x.1)))),
        ("CLNY", |b| or_dash(r::mapped("CLNY", b), |x| format!("{} {}", h(&x.0), int_lists(&x.1)))),
        ("SLOC", |b| or_dash(r::mapped("SLOC", b), |x| format!("{} {}", h(&x.0), int_lists(&x.1)))),
    ]
}

fn main() {
    let game = std::env::args().nth(1).expect("the game's folder");
    r::load(&game);
    println!(
        "units {}",
        r::unit_counts().iter().map(|(a, b)| format!("{a}/{b}")).collect::<Vec<_>>().join(" ")
    );
    for t in r::TAGS {
        let t = std::str::from_utf8(t).unwrap();
        println!(
            "tag {t} {} {} {} {} {}",
            ints(r::counts(t)),
            r::file_records(t).len(),
            r::first_file_records(t).len(),
            h(&r::file_records(t).concat()),
            h(&r::first_file_records(t).concat())
        );
    }
    for (t, f) in funcs() {
        let recs = r::file_records(t);
        for (k, rec) in recs.iter().take(60).enumerate() {
            println!("{t} {k} w {}", f(rec));
            let len = rec.len() as i64;
            let mut cuts = vec![0, 1, 4, 0x30, 0x34, 0x60, 0x64, 0xD6, len / 2, len - 1, len - 13];
            cuts.sort();
            cuts.dedup();
            for n in cuts {
                if 0 <= n && n <= len {
                    println!("{t} {k} t {n} {}", f(&rec[..n as usize]));
                }
            }
            for o in [0, 4, 0x30, 0x60, 0x34 + 8 * 2, 0xD6, 0xDA, (len / 2) & !3] {
                if o + 4 <= len {
                    for v in [-1i32, 0x7FFFFFFF, 3] {
                        let mut m = rec.clone();
                        m[o as usize..o as usize + 4].copy_from_slice(&v.to_le_bytes());
                        println!("{t} {k} m {o} {v} {}", f(&m));
                    }
                }
            }
        }
        println!("{t} all {}", h(recs.iter().map(|x| f(x)).collect::<Vec<_>>().join("|").as_bytes()));
    }
    for t in ["BLDG", "CTZN", "CULT", "DIFF", "ERAS", "ESPN", "EXPR", "GOOD", "TECH", "TFRM", "WSIZ", "VER#"] {
        for (k, rec) in r::file_records(t).iter().take(5).enumerate() {
            println!("mem {t} {k} {} {}", h(&r::memory(t, rec)), h(&r::memory(t, &rec[..3])));
        }
    }
    let decoded: [(&'static str, usize); 19] = [
        ("BLDG", 0x110), ("CTZN", 0x80), ("CULT", 0x5C), ("DIFF", 0x7C), ("ERAS", 0x10C), ("ESPN", 0xEC), ("EXPR", 0x2C),
        ("GOOD", 0x5C), ("TECH", 0x74), ("TFRM", 0x74), ("WSIZ", 0x54), ("GOVT", 0x1E8), ("LEAD", 0x69), ("PRTO", 0x138),
        ("RACE", 0x96C), ("TERR", 0xF0), ("CITY", 0x48), ("UNIT", 0x7C), ("CLNY", 0x14),
    ];
    for (t, size) in decoded.into_iter().chain([("SLOC", 0x10)]) {
        let offs = (0..size.min(0x300)).step_by(4).chain([size - 4, size - 1, size]);
        for off in offs {
            for (s, sg) in [(4, true), (4, false), (2, true), (1, false)] {
                let py = if sg { "True" } else { "False" };
                println!("fv {t} {off} {s} {py} {}", h(ints(r::field_values(t, off, s, sg)).as_bytes()));
            }
        }
    }
    for key in r::NESTED {
        for off in [0, 4] {
            println!("nv {key} {off} {}", h(ints(r::nested_values(key, off, 4, true)).as_bytes()));
        }
    }
    let mut rng = Random::from_int(5);
    for t in ["BLDG", "GOOD", "TECH"] {
        let recs = r::records(&mut rng, t, 3).unwrap();
        println!("rec {t} {}", recs.iter().map(|x| h(x)).collect::<Vec<_>>().join(" "));
    }
    let a = r::field_value(&mut rng, "GOVT", 0x2C, 4, true, None).unwrap();
    let b = r::field_value(&mut rng, "BLDG", 0x20, 4, false, Some(0)).unwrap();
    println!("{a} {b} {}", civ3_gen::util::py_repr(rng.random()));
}
