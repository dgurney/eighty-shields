//! Prints, for each maker on fixed seeds: the state's wire bytes' crc and length, the
//! layout's used list's crc, what the state marks reached, the next draw and the value,
//! as a Python script prints them of the same makers (the comparison's other half; the
//! makers' seeds and arguments are its). Arguments: the game's folder, a file of the
//! globals' places, a file of the guests' entries, `|`-separated name filters (`^` a
//! prefix) and the seeds of a function.

use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::{DATA, GenError, Snippet};
use civ3_gen::layout::Layout;
use civ3_gen::pyrandom::Random;
use civ3_gen::state::{Sparse, State, Where};
use civ3_gen_checks::real_biq;
use civ3_gen_world::cx::{Ctx, Guests, Places};
use civ3_gen_world::files::{self, World};
use civ3_gen_world::{cities, formats, objects, paths, players, world};
use std::fmt::Write as _;
use std::io::Write as _;

/// A value as the Python script's `r` prints it.
enum R {
    None,
    I(i64),
    U(u64),
    B(Vec<u8>),
    S(Sparse),
    L(Vec<R>),
    W(World),
}

fn ints(v: &[i64]) -> R {
    R::L(v.iter().map(|x| R::I(*x)).collect())
}

fn val(v: Val) -> R {
    match v {
        Val::None => R::None,
        Val::Int(x) => R::I(x),
        Val::Words(w) => ints(&w),
        Val::Bytes(s) => R::S(s),
    }
}

fn opt<T>(v: Option<T>, f: impl FnOnce(T) -> R) -> R {
    v.map_or(R::None, f)
}

fn pair(p: (i64, Vec<i64>)) -> R {
    R::L(vec![R::I(p.0), ints(&p.1)])
}

fn sized(t: (Sparse, i64, i64, i64)) -> R {
    R::L(vec![R::S(t.0), R::I(t.1), R::I(t.2), R::I(t.3)])
}

fn hex(out: &mut String, b: &[u8]) {
    for c in b {
        write!(out, "{c:02x}").unwrap();
    }
}

fn render(r: &R, out: &mut String) {
    match r {
        R::None => out.push_str("None"),
        R::I(v) => write!(out, "{v}").unwrap(),
        R::U(v) => write!(out, "{v}").unwrap(),
        R::B(b) => {
            out.push('b');
            hex(out, b);
        }
        R::S(s) => {
            write!(out, "S{}:", s.len()).unwrap();
            for (k, (o, b)) in s.runs().enumerate() {
                if k != 0 {
                    out.push(',');
                }
                write!(out, "{o}=").unwrap();
                hex(out, b);
            }
        }
        R::L(items) => {
            out.push('[');
            for (k, x) in items.iter().enumerate() {
                if k != 0 {
                    out.push(',');
                }
                render(x, out);
            }
            out.push(']');
        }
        R::W(w) => render(&world_list(w), out),
    }
}

fn world_list(w: &World) -> R {
    R::L(vec![
        R::L(w.profile.iter().map(|k| R::B(k.to_vec())).collect()),
        R::I(w.prefs_text),
        R::I(w.fs),
        R::L(w.files.iter().map(|f| R::L(vec![R::B(f.0.to_vec()), R::I(f.1), R::I(f.2)])).collect()),
        R::L(w.records.iter().map(|f| ints(&[f.0, f.1, f.2])).collect()),
        ints(&w.open_fhs),
        ints(&w.closed_fhs),
        R::I(w.nhandle),
        ints(&w.streams),
        ints(&w.read_streams),
        ints(&w.unbuffered),
        ints(&w.idle_streams),
        ints(&w.iob_streams),
        ints(&w.std_streams),
        ints(&w.table),
        R::I(w.iob),
        ints(&w.find_handles),
        R::I(w.free_handle),
        ints(&w.pioinfo),
        R::B(w.now.to_vec()),
        R::L(w.times.iter().map(|t| R::U(*t)).collect()),
    ])
}

fn crc32(data: &[u8]) -> u32 {
    static TABLE: std::sync::OnceLock<[u32; 256]> = std::sync::OnceLock::new();
    let table = TABLE.get_or_init(|| {
        std::array::from_fn(|i| {
            let mut c = i as u32;
            for _ in 0..8 {
                c = if c & 1 != 0 { 0xEDB88320 ^ (c >> 1) } else { c >> 1 };
            }
            c
        })
    });
    !data.iter().fold(!0u32, |c, b| table[((c ^ *b as u32) & 0xFF) as usize] ^ (c >> 8))
}

type Made = Result<R, GenError>;

struct Run {
    filters: Vec<String>,
    seeds: u64,
    out: std::io::BufWriter<std::io::Stdout>,
    dump: bool,
    wire: Vec<u8>,
}

impl Run {
    fn wanted(&self, name: &str) -> bool {
        self.filters.iter().any(|f| match f.strip_prefix('^') {
            Some(p) => name.starts_with(p),
            None => name.contains(f.as_str()),
        })
    }

    /// `case`: `seeds` None for the run's own.
    fn case(&mut self, name: &str, compact: bool, wide: bool, seeds: Option<u64>, f: &mut dyn FnMut(&mut Random, &mut Layout, &mut State) -> Made) {
        if !self.wanted(name) {
            return;
        }
        for seed in 0..seeds.unwrap_or(self.seeds) {
            let mut rng = Random::from_str(&format!("{seed}:{name}"));
            let mut st = State::default();
            let mut lay = Layout::new(compact, wide);
            let mut ret = String::new();
            match f(&mut rng, &mut lay, &mut st) {
                Ok(r) => render(&r, &mut ret),
                Err(GenError::NoRoom(_)) => ret.push_str("NoRoom"),
                Err(e) => panic!("{name} {seed}: {e:?}"),
            }
            self.wire.clear();
            st.encode(&mut self.wire);
            let used: Vec<String> = lay.used().iter().map(|(a, b)| format!("{a:x}-{b:x}")).collect();
            let used = used.join(",");
            let reached: Vec<String> = st
                .reached
                .iter()
                .map(|(at, n, why)| match at {
                    Where::Address(a) => format!("{a:x}/{n}/{why}"),
                    Where::Name(a) => format!("{a}/{n}/{why}"),
                })
                .collect();
            let reached = reached.join(";");
            let shown = if ret.len() < 200 { ret.clone() } else { format!("{:08x}", crc32(ret.as_bytes())) };
            writeln!(
                self.out,
                "{name} {seed} {:08x} {} {:08x} {:08x} {:08x} {shown}",
                crc32(&self.wire),
                self.wire.len(),
                crc32(used.as_bytes()),
                crc32(reached.as_bytes()),
                rng.getrandbits(32)
            )
            .unwrap();
            if self.dump {
                let mut w = String::new();
                hex(&mut w, &self.wire);
                writeln!(self.out, "  wire {w}\n  used {used}\n  ret {ret}").unwrap();
            }
        }
    }
}

fn ed(e: Option<usize>) -> String {
    e.map_or("None".into(), |x| x.to_string())
}

fn edges(n: usize) -> impl Iterator<Item = Option<usize>> {
    std::iter::once(None).chain((0..n).map(Some))
}

fn rec_tag(rec: &[Option<usize>]) -> String {
    let first = match rec.first() {
        None => "[]".to_string(),
        Some(None) => "[None]".to_string(),
        Some(Some(x)) => format!("[{x}]"),
    };
    format!("{}{first}", rec.len())
}

fn ul_tag(ul: Option<(i64, i64)>) -> String {
    ul.map_or("None".into(), |(a, b)| format!("({a},{b})"))
}

fn kind(text: &'static str, base: &'static str, guests: &[(&'static str, Option<i64>)], n: i64, values: &[i64], whole: bool) -> Kind {
    Kind { guests: guests.to_vec(), n, values: values.to_vec(), whole, ..Kind::new(text, base) }
}

fn main() {
    let args: Vec<String> = std::env::args().collect();
    real_biq::load(&args[1]);
    let places: Places = std::fs::read_to_string(&args[2])
        .unwrap()
        .lines()
        .map(|l| {
            let (n, a) = l.rsplit_once(' ').unwrap();
            (n.to_string(), a.parse().unwrap())
        })
        .collect();
    let guests: Guests = std::fs::read_to_string(&args[3])
        .unwrap()
        .lines()
        .map(|l| {
            let (n, a) = l.rsplit_once(' ').unwrap();
            let s = Snippet::default().share();
            s.set_entry(a.parse().unwrap());
            (n.to_string(), s)
        })
        .collect();
    let seeds: u64 = args[5].parse().unwrap();
    let mut run = Run {
        filters: args[4].split('|').map(str::to_string).collect(),
        seeds,
        out: std::io::BufWriter::new(std::io::stdout()),
        dump: std::env::var_os("DUMP").is_some(),
        wire: Vec::new(),
    };
    let (p, g) = (&places, &guests);
    world_cases(&mut run, seeds);
    files_cases(&mut run, seeds, p);
    formats_cases(&mut run, seeds);
    cities_cases(&mut run, seeds, p);
    players_cases(&mut run, seeds, g);
    paths_cases(&mut run, seeds, p);
    objects_cases(&mut run, seeds, p, g);
    run.out.flush().unwrap();
}

fn world_cases(run: &mut Run, seeds: u64) {
    for size in [0x10, 0x23, 0x404] {
        run.case(&format!("world.random_object:{size}"), false, false, None, &mut |rng, _, _| Ok(R::S(world::random_object(rng, size))));
    }
    run.case("world.world_tile", false, false, None, &mut |rng, _, _| Ok(R::S(world::world_tile(rng, 0x1234))));
    run.case("world.method_tile", false, false, None, &mut |rng, _, _| Ok(R::S(world::method_tile(rng))));
    for e in edges(3) {
        run.case(&format!("world.player_object:{}", ed(e)), false, false, None, &mut |rng, _, _| Ok(R::S(world::player_object(rng, e))));
    }
    for (name, kind) in [("free", world::Escorters::Free), ("empty", world::Escorters::Empty), ("ids", world::Escorters::Ids)] {
        run.case(&format!("world.escorter_ids:{name}"), false, false, None, &mut |rng, _, _| Ok(ints(&world::escorter_ids(rng, kind))));
    }
    const VT: [i64; 5] = [0x11, 0x22, 0x33, 0x44, 0x55];
    const AT: i64 = DATA + 0x20000;
    let unit_lists = [None, Some((0, 5)), Some((AT, 0xFFFFFFFF)), Some((AT, 0)), Some((AT, 7)), Some((AT, 15)), Some((AT, 20)), Some((AT, 0x7FFFFFFF))];
    let all: Vec<Option<usize>> = (0..9).map(Some).collect();
    let records: [&[Option<usize>]; 5] = [&[], &[None], &[None, None, None], &[Some(0), Some(1)], &all];
    let few = (seeds / 10).max(20);
    for e in edges(7) {
        for rec in records {
            for (li, ul) in unit_lists.iter().enumerate() {
                run.case(&format!("world.unit_object:{}:{}:{li}", ed(e), rec_tag(rec)), false, false, Some(few), &mut |rng, lay, st| {
                    Ok(pair(world::unit_object(rng, lay, st, &VT, e, rec, *ul)?))
                });
            }
        }
    }
    for rec in records {
        for ul in &unit_lists[..3] {
            for major in [None, Some(0x18), Some(0x13), Some(0x12), Some(5), Some(0xFFFFFFFF)] {
                let m = major.map_or("None".into(), |x: i64| x.to_string());
                run.case(&format!("world.loaded_unit:{}:{}:{m}", rec_tag(rec), ul_tag(*ul)), false, false, Some(few), &mut |rng, lay, st| {
                    Ok(pair(world::loaded_unit(rng, lay, st, &VT, rec, *ul, major)?))
                });
            }
        }
    }
    for major in [0x18, 0x19, 0x17, 0x13, 0x12, 0x11, 0, 0xFFFFFFFF, 0x80000000] {
        run.case(&format!("world.unit_record_size:{major}"), false, false, Some(1), &mut |_, _, _| Ok(R::I(world::unit_record_size(major))));
    }
    for (size, v) in [(0x1D8, 2), (0x1CE, 1), (0x1CD, 0), (0x74, 2), (0x200, 2)] {
        run.case(&format!("world.unit_record_body:{size}:{v}"), false, false, None, &mut |rng, _, _| {
            let mut out = Vec::new();
            world::unit_record_body(rng, size, v, &mut out);
            Ok(R::B(out))
        });
    }
    run.case("world.preferences", false, false, None, &mut |rng, _, _| Ok(R::I(world::preferences(rng, &world::PREFERENCE_BITS))));
    run.case("world.preferences:48", false, false, None, &mut |rng, _, _| Ok(R::I(world::preferences(rng, &[4, 8]))));
    run.case("world.unit_init", false, false, Some(1), &mut |_, _, _| {
        let mut d = Sparse::new(0x300);
        world::unit_init(&mut d);
        let mut e = Sparse::new(0x300);
        world::unit_init_sized(&mut e, 0x60);
        let mut b = vec![0u8; 0x200];
        world::unit_init_bytes(&mut b, 0x200);
        Ok(R::L(vec![R::S(d), R::S(e), R::B(b)]))
    });
    run.case("world.struct", false, false, Some(1), &mut |_, _, _| {
        let mut d = Sparse::new(world::UNIT_TYPE.size as usize);
        world::UNIT_TYPE.set(&mut d, "worker_strength", 3);
        world::UNIT_TYPE.set_at(&mut d, "name", -1, 3);
        let mut s = Sparse::new(world::TILE.size as usize);
        world::TILE.set_at(&mut s, "connected_city", 0x12345, 2);
        world::TILE.set(&mut s, "version", 0x1FF);
        let mut b = vec![0u8; world::TILE.size as usize];
        world::TILE.f("flags").put(&mut b, -2, 1, 0);
        let version = world::TILE.f("version").get(&s, 0);
        let city = world::TILE.f("connected_city").get(&s, 2);
        Ok(R::L(vec![R::S(d), R::S(s), R::B(b), R::I(version), R::I(city), R::I(world::TILE.offset("connected_city", 3))]))
    });
}

/// `w_then`: a world, then `f`, and [its value, the world].
fn then(rng: &mut Random, lay: &mut Layout, st: &mut State, p: &Places, roomy: bool, f: &mut dyn FnMut(&mut Random, &mut Layout, &mut State, &mut World) -> Made) -> Made {
    let mut w = files::make_world(rng, lay, st, p, true, true, roomy)?;
    let v = f(rng, lay, st, &mut w)?;
    Ok(R::L(vec![v, R::W(w)]))
}

fn files_cases(run: &mut Run, seeds: u64, p: &Places) {
    for n in [0, 1, 2, 3, 7, 40, 255, 0x1000] {
        run.case(&format!("files.text_bytes:{n}"), false, false, None, &mut |rng, _, _| Ok(R::B(files::text_bytes(rng, n))));
    }
    for cap in [0x10, 0x200, 0x1000, 0x1002, 0x1003, 0x1400] {
        run.case(&format!("files.file_size:{cap}"), false, false, None, &mut |rng, _, _| Ok(R::I(files::file_size(rng, cap))));
    }
    run.case("files.search", false, false, None, &mut |rng, _, _| {
        let mut fs = vec![0u8; 0x40];
        files::search(rng, &mut fs, 8);
        Ok(R::B(fs))
    });
    run.case("files.filetime", false, false, None, &mut |rng, _, _| Ok(R::U(files::filetime(rng))));
    let mut times: Vec<u64> = vec![0, 1, 9, 10, 9999, 10000, 864000000000, 0x7FFFFFFFFFFFFFFF, 1 << 63, u64::MAX];
    times.extend(files::EDGE_TIMES);
    times.extend([2650467743999999990, 2650467743999999999, 2650467744000000000, 2650467744000000009, 0x01A8E79FE1D58000, 0x01DB3B0A0C3F8000, 126227808000000000, 132223104000000000]);
    let time = |t: u64| opt(files::system_time(t), |b| R::B(b.to_vec()));
    for (k, t) in times.iter().enumerate() {
        run.case(&format!("files.system_time:{k}"), false, false, Some(1), &mut |_, _, _| Ok(time(*t)));
    }
    run.case("files.system_time:random", false, false, Some(seeds * 10), &mut |rng, _, _| {
        let a = time(rng.getrandbits(62) as u64);
        let b = time(rng.getrandbits(60) as u64);
        let c = time(rng.randrange_to(1 << 58) as u64);
        Ok(R::L(vec![a, b, c]))
    });
    run.case("files.tzi_bytes", false, false, Some(1), &mut |_, _, _| Ok(R::B(files::tzi_bytes(&files::ZONE).to_vec())));
    run.case("files.time_zone", false, false, None, &mut |rng, _, _| {
        let mut fs = vec![0u8; civ3_gen_stubs::files_stubs::FS_SIZE as usize];
        let now = files::time_zone(rng, &mut fs);
        Ok(R::L(vec![R::B(now.to_vec()), R::B(fs)]))
    });
    let huge = [b'x'; 40];
    for (name, data, size, ex, mf, vf) in [(&b"a"[..], 0x100, 5, true, false, false), (b"", 0, 0, false, true, true), (&huge, 1, 2, true, true, false)] {
        run.case(&format!("files.one_file:{}", name.len()), false, false, Some(1), &mut |_, _, _| Ok(R::B(files::one_file(name, data, size, ex, mf, vf).to_vec())));
    }
    for streams in [true, false] {
        for large in [true, false] {
            for roomy in [false, true] {
                for compact in [true, false] {
                    for wide in [false, true] {
                        let name = format!("files.make_world:{}{}{}{}{}", streams as u8, large as u8, roomy as u8, compact as u8, wide as u8);
                        run.case(&name, compact, wide, None, &mut |rng, lay, st| Ok(R::W(files::make_world(rng, lay, st, p, streams, large, roomy)?)));
                    }
                }
            }
        }
    }
    for case_ in 0..6 {
        run.case(&format!("files.text_read_boundary:{case_}"), true, false, None, &mut |rng, lay, st| {
            then(rng, lay, st, p, false, &mut |rng, lay, st, w| {
                let fh = rng.randrange_to(64).rem_euclid(w.nhandle.max(1)) & 31;
                Ok(R::I(files::text_read_boundary(rng, lay, st, w, fh, case_)?))
            })
        });
    }
    for size in [0usize, 1, 0x40, 0x3000] {
        let data: Vec<u8> = (0..size / 256 * 256).map(|k| k as u8).chain(std::iter::repeat_n(0, size % 256)).collect();
        for roomy in [false, true] {
            run.case(&format!("files.read_stream:{size}:{}", roomy as u8), true, roomy, None, &mut |rng, lay, st| {
                then(rng, lay, st, p, roomy, &mut |rng, lay, st, w| Ok(R::I(files::read_stream(rng, lay, st, w, &data, None)?)))
            });
        }
    }
    for roomy in [false, true] {
        run.case(&format!("files.write_stream:{}", roomy as u8), true, roomy, None, &mut |rng, lay, st| {
            then(rng, lay, st, p, roomy, &mut |rng, lay, st, w| Ok(R::I(files::write_stream(rng, lay, st, w, roomy)?)))
        });
        run.case(&format!("files.read_beside:{}", roomy as u8), true, roomy, None, &mut |rng, lay, st| {
            then(rng, lay, st, p, roomy, &mut |rng, lay, st, w| {
                let out = files::write_stream(rng, lay, st, w, roomy)?;
                let any = rng.randrange_to(0x400);
                let n = rng.choice(&[0, 1, 0x40, any]);
                let data = rng.randbytes(n as usize);
                let read = files::read_stream(rng, lay, st, w, &data, Some(out))?;
                Ok(ints(&[out, read]))
            })
        });
    }
}

fn formats_cases(run: &mut Run, seeds: u64) {
    for e in edges(formats::EDGE_DOUBLES.len() + 5 + 3) {
        let n = if e.is_none() { seeds * 10 } else { 1 };
        run.case(&format!("formats.double_bits:{}", ed(e)), false, false, Some(n), &mut |rng, _, _| Ok(R::U(formats::double_bits(rng, e))));
    }
    run.case("formats.numeric", false, false, None, &mut |rng, _, _| Ok(R::I(formats::numeric(rng))));
    run.case("formats.int_value", false, false, None, &mut |rng, _, _| Ok(R::I(formats::int_value(rng))));
    run.case("formats.text_value", false, false, None, &mut |rng, _, _| {
        let n = rng.randrange_to(20);
        let mut out = Vec::new();
        formats::text_value(rng, n, &mut out);
        Ok(R::B(out))
    });
    for kind in b"iucqfnsSZY" {
        run.case(&format!("formats.printf_arg:{}", *kind as char), false, false, None, &mut |rng, lay, st| {
            let mut w = Vec::new();
            formats::printf_arg(rng, lay, st, *kind, &mut w)?;
            Ok(ints(&w))
        });
    }
    run.case("formats.printf_conversion", false, false, Some(seeds * 10), &mut |rng, _, _| {
        let (spec, k) = formats::printf_conversion(rng);
        let most = formats::printf_most(&spec);
        Ok(R::L(vec![R::B(spec), R::B(k), R::I(most)]))
    });
    for e in edges(formats::PRINTF_EDGES as usize) {
        let n = if e.is_none() { seeds * 5 } else { (seeds / 10).max(20) };
        run.case(&format!("formats.printf_case:{}", ed(e)), false, false, Some(n), &mut |rng, lay, st| {
            let c = formats::printf_case(rng, lay, st, e.map(|x| x as i64))?;
            Ok(R::L(vec![R::I(c.fmt), ints(&c.words)]))
        });
    }
    for (base, index) in [("printf-format", None), ("printf-format", Some(3)), ("printf-format", Some(80)), ("printf-varargs", None), ("printf-varargs", Some(46)), ("printf-va-list", None), ("printf-va-list", Some(7)), ("printf-va-list", Some(29)), ("va-pointer", None)] {
        let name = format!("formats.value:{base}:{}", index.map_or("None".to_string(), |x: i64| x.to_string()));
        run.case(&name, false, false, None, &mut |rng, lay, st| {
            let mut ctx = Ctx::default();
            let a = val(formats::value(rng, lay, st, base, index, &mut ctx)?);
            let b = val(formats::value(rng, lay, st, base, index, &mut ctx)?);
            Ok(R::L(vec![a, b]))
        });
    }
}

fn cities_cases(run: &mut Run, seeds: u64, p: &Places) {
    const VTB: i64 = 0x12340;
    let few = (seeds / 10).max(20);
    for e in edges(cities::CITY_EDGES.len()) {
        let mut go = |tag: String, rec: &[Option<usize>], n: Option<u64>| {
            run.case(&format!("cities.city_object:{}:{tag}", ed(e)), false, false, n, &mut |rng, lay, st| Ok(pair(cities::city_object(rng, lay, st, VTB, e, rec, p)?)));
        };
        go("none".into(), &[], None);
        go("random".into(), &[None], None);
        go("two".into(), &[None, None], None);
        for rec in 0..cities::CITY_RECORD_EDGES.len() {
            go(rec.to_string(), &[Some(rec)], Some(few));
        }
    }
}

fn players_cases(run: &mut Run, seeds: u64, g: &Guests) {
    for e in edges(players::EDGES.len()) {
        for buffer in [false, true] {
            for records in [false, true] {
                let n = if e.is_none() { seeds } else { (seeds / 5).max(20) };
                let name = format!("players.make:{}:{}{}", ed(e), buffer as u8, records as u8);
                run.case(&name, true, true, Some(n), &mut |rng, lay, st| {
                    let (obj, buf, recs, gl) = players::make(rng, lay, st, g, e, buffer, records)?;
                    let values: Vec<i64> = players::GLOBALS.iter().map(|n| gl.get(n).unwrap_or(0)).collect();
                    Ok(R::L(vec![R::I(obj), R::I(buf), R::I(recs), ints(&values), R::I(gl.get("nothing").unwrap_or(0))]))
                });
            }
        }
    }
}

fn paths_value(rng: &mut Random, lay: &mut Layout, st: &mut State, p: &Places, order: &[&str], picks: &[Option<usize>]) -> Made {
    let mut w = files::make_world(rng, lay, st, p, true, true, false)?;
    let mut ctx = Ctx::default();
    let mut out = Vec::new();
    for (base, edge) in order.iter().zip(picks) {
        out.push(val(paths::value(rng, lay, st, Some(&mut w), base, *edge, &mut ctx)?));
    }
    Ok(R::L(vec![R::L(out), R::W(w)]))
}

fn paths_cases(run: &mut Run, seeds: u64, p: &Places) {
    let five = (seeds / 5).max(20);
    let few = (seeds / 10).max(20);
    for (base, n) in paths::KINDS {
        for e in edges(n as usize) {
            run.case(&format!("paths.alone:{base}:{}", ed(e)), true, false, Some(five), &mut |rng, lay, st| paths_value(rng, lay, st, p, &[base], &[e]));
        }
    }
    for d in edges(paths::KINDS[0].1 as usize) {
        for fo in edges(paths::KINDS[1].1 as usize) {
            run.case(&format!("paths.name:{}:{}", ed(d), ed(fo)), true, false, Some(few), &mut |rng, lay, st| {
                paths_value(rng, lay, st, p, &["paths-folders", "paths-scenario", "paths-name", "paths-scenario-file", "paths-copy"], &[fo, d, None, None, None])
            });
        }
    }
    for nm in edges(paths::NAMES.len()) {
        for cp in edges(paths::COPIES.len()) {
            run.case(&format!("paths.copy:{}:{}", ed(nm), ed(cp)), true, false, Some(five), &mut |rng, lay, st| {
                paths_value(rng, lay, st, p, &["paths-scenario", "paths-name", "paths-copy"], &[None, nm, cp])
            });
        }
    }
}

fn emptied(w: &mut World) {
    for f in &mut w.files {
        f.1 = 0;
        f.2 = 0;
    }
    w.profile.clear();
    w.find_handles.clear();
    w.open_fhs.clear();
    w.closed_fhs.clear();
    w.table.clear();
    w.streams.clear();
    w.idle_streams.clear();
    w.read_streams.clear();
}

fn objects_cases(run: &mut Run, seeds: u64, p: &Places, g: &Guests) {
    let third = (seeds / 3).max(20);
    let tenth = (seeds / 10).max(20);
    let fifth = (seeds / 5).max(20);
    run.case("objects.text", false, false, None, &mut |rng, _, _| {
        let n = rng.randrange_to(40);
        Ok(R::B(objects::text(rng, n)))
    });
    run.case("objects.length", false, false, None, &mut |rng, _, _| Ok(R::I(objects::length(rng))));
    for (base, _) in objects::FILE_NUMERIC {
        run.case(&format!("objects.file_numeric:{base}"), false, false, Some(seeds * 3), &mut |rng, _, _| Ok(R::I(objects::file_numeric(rng, base))));
    }
    for n in [0, 1, 7, 47] {
        run.case(&format!("objects.function_table:{n}"), false, false, None, &mut |rng, lay, st| Ok(R::I(objects::function_table(rng, lay, st, g, n)?)));
    }
    for n in [1, 2, 3, 6, 100, 0x7FFF] {
        run.case(&format!("objects.rand_hit:{n}"), false, false, None, &mut |rng, _, _| Ok(R::I(objects::rand_hit(rng, n))));
    }
    const GS: [(&str, Option<i64>); 4] = [("thiscall1", Some(0x08)), ("record1", Some(0x0C)), ("thiscall0", None), ("record0", Some(0x20))];
    let sets: [&[(&'static str, Option<i64>)]; 4] = [&[], &GS, &[("thiscall0", None)], &[("thiscall1", Some(0x130))]];
    for (i, gs) in sets.iter().enumerate() {
        let k = kind("x", "object", gs, 0, &[], false);
        run.case(&format!("objects.vtable_words:{i}"), false, false, None, &mut |rng, _, _| Ok(ints(&objects::vtable_words(rng, &k, g))));
    }
    run.case("objects.map_side:24", false, false, None, &mut |rng, _, _| Ok(R::I(objects::map_side(rng, 24))));
    run.case("objects.map_side:362", false, false, None, &mut |rng, _, _| Ok(R::I(objects::map_side(rng, 362))));
    run.case("objects.result", false, false, Some(seeds * 3), &mut |rng, _, _| Ok(R::I(objects::result(rng))));
    run.case("objects.arg_addr", false, false, Some(1), &mut |_, _, _| Ok(ints(&[objects::arg_addr(1), objects::arg_addr(7), objects::signed(0x80000000), objects::signed(5)])));
    let mut dwords = vec![
        kind("a", "int32", &[], 0, &[], false),
        kind("b", "index", &[], 0, &[], false),
        kind("c", "enum", &[], 5, &[], false),
        kind("d", "records", &[], 3, &[], false),
        kind("e", "player-id", &[], 0, &[0, 31], false),
        kind("f", "span", &[], 0, &[-5, 1000], false),
        kind("g", "count-out", &[], 0, &[], false),
        kind("h", "char", &[], 0, &[], false),
        kind("i", "one-of", &[], 0, &[1, 5, 7], false),
        kind("i2", "one-of", &[], 1, &[1, 5, 7], false),
        kind("j", "pointer", &[], 0, &[], false),
        kind("k", "pointer", &[], 0x45, &[], false),
        kind("l", "pointer", &[], 0x40, &[], true),
        kind("l2", "pointer", &[], 0, &[], true),
        kind("m", "pointer-or-null", &[], 0, &[], false),
        kind("n", "pointer-or-null", &[], 0x43, &[], false),
        kind("o", "zeros", &[], 0x30, &[], false),
        kind("p", "callback", &[("cdecl0", None)], 0, &[], false),
        kind("q", "callback-or-null", &[("stdcall0", None)], 0, &[], false),
        kind("r", "object", &[], 0, &[], false),
        kind("s", "object", &GS, 0, &[], false),
        kind("t", "object", &GS, 0x40, &[], false),
        kind("t2", "object", &[], 0x3F, &[], false),
        kind("u", "id-slots", &[], 0, &[], false),
        kind("v", "id-slots", &GS, 0x48, &[], false),
        kind("w", "tile", &[], 0, &[], false),
        kind("x", "tile", &GS, 0, &[], false),
        kind("y", "rand-hit", &[], 7, &[], false),
    ];
    for (b, _) in objects::FILE_NUMERIC {
        dwords.push(kind(b, b, &[], 0, &[], false));
    }
    for k in &dwords {
        for null in [false, true] {
            run.case(&format!("objects.dword:{}:{}", k.text, null as u8), false, false, None, &mut |rng, lay, st| Ok(R::I(objects::dword(rng, st, lay, k, g, null, None)?)));
        }
    }
    let pointer = kind("z", "pointer", &[], 0, &[], false);
    for k in [kind("u", "id-slots", &[], 0, &[], false), kind("v", "id-slots", &GS, 0x48, &[], false), kind("v2", "id-slots", &[], 0x40, &[], false)] {
        let names = ["tile_units", "city_list", "unit_list", "colony_list", "airbase_list", "radar_tower_list", "outpost_list", "other"];
        for name in names {
            run.case(&format!("objects.dword:{}:{name}", k.text), false, false, None, &mut |rng, lay, st| {
                let a = objects::dword(rng, st, lay, &k, g, false, Some(name))?;
                let b = objects::dword(rng, st, lay, &pointer, g, false, None)?;
                Ok(ints(&[a, b]))
            });
        }
    }
    for (variant, streams, empty) in [("full", true, false), ("nostreams", false, false), ("empty", true, true)] {
        for (base, n) in objects::WORLD_KINDS {
            for e in edges(n as usize) {
                for wide in [false, true] {
                    if variant != "full" && wide {
                        continue;
                    }
                    let count = if e.is_none() { third } else { tenth };
                    run.case(&format!("objects.world_value:{variant}:{base}:{}:{}", ed(e), wide as u8), true, wide, Some(count), &mut |rng, lay, st| {
                        let mut w = files::make_world(rng, lay, st, p, streams, true, false)?;
                        if empty {
                            emptied(&mut w);
                        }
                        let mut out = Vec::new();
                        if base == "prefs-line" {
                            out.push(val(objects::world_value(rng, lay, st, &mut w, "prefs-text", None)?));
                        }
                        out.push(val(objects::world_value(rng, lay, st, &mut w, base, e)?));
                        Ok(R::L(vec![R::L(out), R::W(w)]))
                    });
                }
            }
        }
    }
    for e in edges(objects::MAP_EDGES.len()) {
        let n = if e.is_none() { seeds } else { tenth };
        run.case(&format!("objects.map_object:{}", ed(e)), true, true, Some(n), &mut |rng, lay, st| Ok(sized(objects::map_object(rng, lay, st, e)?)));
    }
    for e in edges(2 * objects::ID_LIST_LASTS.len()) {
        run.case(&format!("objects.id_list_object:{}", ed(e)), false, false, None, &mut |rng, lay, st| Ok(R::I(objects::id_list_object(rng, lay, st, e)?)));
    }
    run.case("objects.game_object", false, false, None, &mut |rng, lay, st| Ok(R::I(objects::game_object(rng, lay, st)?)));
    for e in edges(2) {
        run.case(&format!("objects.history_object:{}", ed(e)), false, false, None, &mut |rng, lay, st| Ok(R::I(objects::history_object(rng, lay, st, e)?)));
    }
    run.case("objects.trade_net_object", false, false, None, &mut |rng, lay, st| Ok(R::I(objects::trade_net_object(rng, lay, st, p)?)));
    run.case("objects.continent_object", false, false, None, &mut |rng, lay, st| Ok(R::I(objects::continent_object(rng, lay, st)?)));
    run.case("objects.trade_city_object", false, false, None, &mut |rng, lay, st| Ok(R::I(objects::trade_city_object(rng, lay, st)?)));
    let kt = kind("mt", "map-tiles", &[("tile_nibble0", Some(0xC8)), ("thiscall1", Some(8))], 0, &[], false);
    for e in edges(objects::MAP_TILES_EDGES.len()) {
        run.case(&format!("objects.map_tiles_object:{}", ed(e)), false, true, None, &mut |rng, lay, st| Ok(sized(objects::map_tiles_object(rng, lay, st, e, &kt, g)?)));
    }
    for e in edges(objects::WORLD_MAP_EDGES.len()) {
        run.case(&format!("objects.map_world_object:{}", ed(e)), false, false, None, &mut |rng, lay, st| {
            let mut ctx = Ctx::default();
            let t = objects::map_world_object(rng, lay, st, e, g, p, &mut ctx)?;
            let m = ctx.world_map.as_ref().unwrap();
            Ok(R::L(vec![
                sized(t),
                R::L(vec![R::I(m.width), R::I(m.height), R::I(m.flags), ints(&m.tiles), ints(&m.pool), R::I(m.array), R::I(m.dummy), R::I(m.vtable)]),
            ]))
        });
    }
    for off in [0, 1, 2] {
        for size in [0, 1, 2, 16, 362, 100] {
            for e in edges(12) {
                let n = if e.is_none() { seeds } else { 1 };
                run.case(&format!("objects.coordinate:{size}:{off}:{}", ed(e)), false, false, Some(n), &mut |rng, _, _| Ok(R::I(objects::coordinate(rng, size, e, off))));
            }
        }
        for count in [0, 1, 2, 128, 65522] {
            for e in edges(10) {
                let n = if e.is_none() { seeds } else { 1 };
                run.case(&format!("objects.tile_index:{count}:{off}:{}", ed(e)), false, false, Some(n), &mut |rng, _, _| Ok(R::I(objects::tile_index(rng, count, e, off))));
            }
        }
    }
    for e in edges(objects::ARENA_EDGES.len()) {
        let n = if e.is_none() { seeds * 3 } else { 20 };
        run.case(&format!("objects.arena_object:{}", ed(e)), false, false, Some(n), &mut |rng, lay, st| {
            let (a, free) = objects::arena_object(rng, lay, st, e)?;
            Ok(ints(&[a, free]))
        });
    }
    for free in [-8, 0, 5, 0x400] {
        for e in edges(11) {
            let n = if e.is_none() { seeds } else { 1 };
            run.case(&format!("objects.arena_size:{free}:{}", ed(e)), false, false, Some(n), &mut |rng, _, _| Ok(R::I(objects::arena_size(rng, free, e))));
        }
    }
    let every: Vec<Option<usize>> = (0..objects::RECORD_EDGES.len()).map(Some).collect();
    for e in edges(objects::DATAIO_EDGES.len()) {
        let recs: [&[Option<usize>]; 4] = [&[], &[None], &[None, None], &every];
        for rec in recs {
            let n = if e.is_none() { seeds } else { third };
            run.case(&format!("objects.dataio_object:{}:{}", ed(e), rec.len()), false, false, Some(n), &mut |rng, lay, st| Ok(pair(objects::dataio_object(rng, lay, st, e, rec)?)));
        }
    }
    let ki = kind("ti", "tile-io", &[("tile_nibble0", Some(0xC8)), ("thiscall1", Some(0x08)), ("thiscall1", Some(0x0C))], 0, &[], false);
    for e in edges(2) {
        let mut recs: Vec<Vec<Option<usize>>> = vec![vec![], vec![None], vec![None, None]];
        recs.extend((0..objects::TILE_RECORD_EDGES.len()).map(|x| vec![Some(x)]));
        for rec in &recs {
            run.case(&format!("objects.tile_io_object:{}:{}", ed(e), rec_tag(rec)), false, false, Some(third), &mut |rng, lay, st| Ok(pair(objects::tile_io_object(rng, lay, st, &ki, g, e, rec)?)));
        }
    }
    run.case("objects.record_tile", false, false, None, &mut |rng, _, _| Ok(R::B(objects::record_tile(rng))));
    for (k, name) in [(kind("oo", "one-of", &[], 0, &[3, 9, 27], false), "of"), (kind("oo", "one-of", &[], 1, &[3, 9, 27], false), "only")] {
        for other in [&[][..], &[5, -1]] {
            for e in [None, Some(0), Some(2)] {
                run.case(&format!("objects.one_of:{name}:{}:{}", other.len(), ed(e)), false, false, None, &mut |rng, _, _| Ok(R::I(objects::one_of(rng, &k, e, other))));
            }
        }
    }
    let ku = kind("uu", "unit", &[("dataio_write", Some(0x08)), ("dataio_read", Some(0x0C)), ("record_size", Some(0x10))], 0, &[], false);
    for loaded in [false, true] {
        for e in [None, Some(0), Some(3)] {
            let recs: [&[Option<usize>]; 3] = [&[], &[None], &[Some(0), None]];
            for rec in recs {
                for ul in [None, Some((DATA + 0x20000, 15))] {
                    for major in [None, Some(0x13)] {
                        let m = major.map_or("None".to_string(), |x: i64| x.to_string());
                        let name = format!("objects.unit_object:{}:{}:{}:{}:{m}", loaded as u8, ed(e), rec.len(), ul_tag(ul));
                        run.case(&name, false, false, Some(fifth), &mut |rng, lay, st| Ok(pair(objects::unit_object(rng, lay, st, &ku, g, e, rec, ul, loaded, major)?)));
                    }
                }
            }
        }
    }
}
