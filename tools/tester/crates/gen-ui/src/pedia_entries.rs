//! The Civilopedia's entries of techs, terrains and worker jobs (civ3/ui/civilopedia_tech.cpp,
//! civilopedia_terrain.cpp and civilopedia_worker_job.cpp).
//!
//! - pedia-tech, pedia-terrain, pedia-job: an entry of the Civilopedia as its reading left it, with what its
//!   methods read of the form (its surface's links, none yet, as its paint resets them before a page; its
//!   fonts; the kinds' tables of entries; the other entries, each with the slots of its pictures; the row and
//!   column a tech's page is scrolled to; the scroll bars' slots) and of the scenario (the techs with their
//!   prerequisites, the resources, the worker jobs and the 14 terrains). The entry's two texts are read (one
//!   to a few lines, some with nothing to show), not in the file (-1), or not read yet, with a file of the
//!   stubs' system that has their sections or not. What it allows is in the order its set-up leaves: the
//!   techs, then a run per kind. A terrain or a job is one of the scenario's or one made up, with its own
//!   record.
//! - pedia-new-terrain, pedia-new-job: the memory of an entry to construct, in the same world;
//!   pedia-terrain-index, pedia-terrain-made, pedia-job-index, pedia-job-made: what the Civilopedia's reading
//!   constructs one with: a record's index, or the three terrains and the one job past them, made up.
//! - pedia-box-x, pedia-box-y, pedia-box-window: where the game draws the entry's small picture: in a row of a
//!   section's list, on the list's window, or on the Civilopedia's page that shows it as a link.

use civ3_gen::args::{Kind, Val};
use civ3_gen::state::Sparse;
use civ3_gen_controls::ui_parts::begin;
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_checks::real_biq;
use civ3_gen_engine::common::{self, *};
use civ3_gen_engine::{engine_fonts, engine_menus, engine_surface_text};
use civ3_gen_stubs::consts::ART_SIZE;
use civ3_gen_stubs::files_stubs::FS_PTR;
use civ3_gen_stubs::marks::hall_of_fame::HOF_IMAGE;
use civ3_gen_units::{place as place_bytes, place_sparse};
use civ3_gen_world::cx::Cx;
use civ3_gen_world::files::one_file;

// The form (civilopedia.h) and its surface (pcx.h).
const SURFACE: i64 = 0x274;
const LINK_COUNT: i64 = SURFACE + 0xB0;
const LINK_SPOTS: i64 = SURFACE + 0xB4;
const LINK_TARGETS: i64 = SURFACE + 0x114;
const SPOTS: i64 = 0x50;
const SPOT: i64 = 0x20;
const FONTS: i64 = 0x2D2C;
const LINKS: i64 = 0x3618;
const PAGE_SCROLLED: i64 = 0x68E5;
const ROW: i64 = 0x9068;
const COUNT: i64 = 0x9070;
const TEXTS: i64 = 0x9074;
const ENTRIES: i64 = 0x9178;

// An entry.
const ENTRY: usize = 0x134;
const NAME: usize = 0x4;
const KEY: usize = 0x44;
const SMALL_PICTURE: usize = 0x84;
const LARGE_PICTURE: usize = 0xC4;
const SHOWN_MORE: usize = 0x104;
const PLACE: usize = 0x108;
const KIND: usize = 0x10C;
const RECORD: usize = 0x110;
const MORE_LINES: usize = 0x114;
const LINES: usize = 0x11C;
const ALLOWED: usize = 0x124;
const OWN: usize = 0x12C;

const TECH: i64 = 6;
const JOB: i64 = 7;
const TERRAIN: i64 = 8;
// The kinds' runs in what an entry allows, as its set-up orders them after the techs (0x004cda00).
const RUNS: [&[i64]; 7] = [&[4], &[0xB], &[0xA], &[5], &[9], &[1, 2, 3], &[7]];

const TECH_SIZE: i64 = 0x74;
const GOOD_SIZE: i64 = 0x5C;
const JOB_SIZE: i64 = 0x74;
const TERRAIN_SIZE: i64 = 0xF0;
const TERRAINS: i64 = 14;
const TECHS: i64 = 12;
const GOODS: i64 = 6;
const JOBS: i64 = 4;

const TEXT_FILE: &[u8] = b"c.txt";

/// The world's entries and what the kinds after the entry need of it.
#[derive(Clone)]
struct World {
    /// Each entry's address and kind, by place.
    entries: Vec<(i64, i64)>,
}

fn pedia(cx: &Cx) -> i64 {
    cx.places["civilopedia"]
}

/// The scenario's records: the techs, each with up to four earlier ones it requires, then none; the
/// resources, of each type; the worker jobs, each with a tech and up to two resources it requires; and the
/// terrains.
fn records(cx: &mut Cx) -> R<()> {
    let mut techs = Sparse::new((TECH_SIZE * TECHS) as usize);
    for k in 0..TECHS {
        let at = (TECH_SIZE * k) as usize;
        techs.put(at, &vec![0; TECH_SIZE as usize]);
        techs.put(at + 4, format!("Tech{k}\0").as_bytes());
        techs.put(at + 0x24, format!("TECH_{k}\0").as_bytes());
        techs.put(at + 0x44, &d(cx.rng.choice(&[1, 4, 40, 400])));
        let required = if k == 0 { 0 } else { cx.rng.choice(&[0, 1, 1, 2, 3, 4]) };
        for j in 0..4 {
            let need = if j < required { cx.rng.randrange_to(k) } else { -1 };
            techs.put(at + 0x58 + 4 * j as usize, &d(need));
        }
    }
    let at = place_sparse(cx, &techs)?;
    cx.st.write32(cx.places["scenario_techs"], at);
    let mut goods = Sparse::new((GOOD_SIZE * GOODS) as usize);
    for k in 0..GOODS {
        let at = (GOOD_SIZE * k) as usize;
        goods.put(at, &vec![0; GOOD_SIZE as usize]);
        goods.put(at + 4, format!("Good{k}\0").as_bytes());
        goods.put(at + 0x3C, &d(k % 3));
    }
    let at = place_sparse(cx, &goods)?;
    cx.st.write32(cx.places["scenario_goods"], at);
    let mut jobs = Sparse::new((JOB_SIZE * JOBS) as usize);
    for k in 0..JOBS {
        let at = (JOB_SIZE * k) as usize;
        jobs.put(at, &vec![0; JOB_SIZE as usize]);
        jobs.put(at + 4, format!("Job{k}\0").as_bytes());
        jobs.put(at + 0x24, format!("TFRM_{k}\0").as_bytes());
        jobs.put(at + 0x44, &d(cx.rng.choice(&[1, 2, 12, 24])));
        let tech = cx.rng.randrange(-1, TECHS);
        jobs.put(at + 0x48, &d(tech));
        let resources = cx.rng.choice(&[0, 0, 1, 2]);
        for j in 0..2 {
            let need = if j < resources { cx.rng.randrange_to(GOODS) } else { -1 };
            jobs.put(at + 0x4C + 4 * j as usize, &d(need));
        }
    }
    let at = place_sparse(cx, &jobs)?;
    cx.st.write32(cx.places["scenario_worker_jobs"], at);
    // The terrains: conquests.biq's, as their reader leaves them (real_biq::terrain), each its own resources'
    // bits.
    let real = real_biq::first_file_records("TERR");
    let mut terrains = Sparse::new((TERRAIN_SIZE * TERRAINS) as usize);
    for k in 0..TERRAINS {
        let at = (TERRAIN_SIZE * k) as usize;
        let (mut rec, bits) = real.get(k as usize).and_then(|r| real_biq::terrain(r)).unwrap_or_else(|| (vec![0; TERRAIN_SIZE as usize], Vec::new()));
        let bits_at = if bits.is_empty() { 0 } else { place_bytes(cx, &bits)? };
        rec[..12].copy_from_slice(&words(&[0, 0, bits_at]));
        terrains.put(at, &rec);
        terrains.put(at + 0xC, format!("Terrain{k}\0").as_bytes());
        terrains.put(at + 0x2C, format!("TERR_{k}\0").as_bytes());
    }
    let at = place_sparse(cx, &terrains)?;
    cx.st.write32(cx.places["scenario_terrains"], at);
    cx.st.write32(cx.places["scenario_terrain_count"], TERRAINS);
    Ok(())
}

/// An entry's bytes: its slots of the two pictures, its name, its place, its kind and its record.
fn entry_bytes(cx: &mut Cx, place: i64, kind: i64, record: i64) -> R<Sparse> {
    let mut e = Sparse::new(ENTRY);
    e.put(0, &d(table(cx, &[(0xC, "thiscall2"), (0x10, "thiscall3")])?));
    e.put(NAME, format!("Entry{place}\0").as_bytes());
    e.put(KEY, format!("KEY_{place}\0").as_bytes());
    e.put(SHOWN_MORE, &[0]);
    e.put(PLACE, &d(place));
    e.put(KIND, &d(kind));
    e.put(RECORD, &d(record));
    // Its texts not read yet, and nothing it allows.
    e.put(MORE_LINES, &words(&[0, -1, 0, -1, 0, 0]));
    Ok(e)
}

/// The form and its entries, but the one under test, which takes the last place: an entry per tech and
/// resource, or none for some (its record has no key), a few of the other kinds, and the kinds' tables of
/// them.
fn world(cx: &mut Cx) -> R<World> {
    records(cx)?;
    let form = pedia(cx);
    // The form's surface: a text surface with its markup on, and no links yet: the form's paint resets them
    // (0x004cc0ad) before it draws the entry's page (0x004cc509).
    let surface = engine_surface_text::value_int(cx, "drawing-markup-surface", None)?;
    let mut bytes = d(cx.places["form_surface_vtable"]).to_vec();
    bytes.extend_from_slice(&read(cx, surface + 4, 0x2B4));
    cx.st.write(form + SURFACE, &bytes);
    // No text is being drawn: no hooks, no indent, the plain style, no tag and no drop-down, with the markup
    // on.
    cx.st.write(form + SURFACE + 0xC, &words(&[0, 0, 0, 0]));
    cx.st.write(form + SURFACE + 0x30, &words(&[0, 0, 0, 0, 1, -1, 0, 0, 0, 0]));
    cx.st.write32(form + SURFACE + 0x2B4, 0);
    cx.st.write(cx.places["text_flow"], &words(&[0, 0, 0, 0]));
    cx.st.write(cx.places["text_flow_buffer"], &[0]);
    // Its links as their reset leaves them (surface_reset_links): none, no targets, and room for 0x50 spots,
    // an array of the heap's with its count before it.
    cx.st.write32(form + LINK_COUNT, 0);
    cx.st.write(form + LINK_TARGETS, &words(&[-2; 0x28]));
    cx.st.write(form + LINK_TARGETS + 4 * 0x28, &[0; 4 * 0x28]);
    let block = place(cx, 4 + SPOT * SPOTS)?;
    let mut spots = d(SPOTS).to_vec();
    for _ in 0..SPOTS {
        spots.extend_from_slice(&d(cx.places["region_entry_vtable"]));
        spots.extend_from_slice(&[0; SPOT as usize - 4]);
    }
    cx.st.write(block, &spots);
    cx.st.write(form + LINK_SPOTS + 0x50, &words(&[block + 4, SPOTS, 0]));
    for k in 0..7 {
        let f = engine_fonts::font_live(cx)?;
        cx.st.write32(form + FONTS + 4 * k, f);
    }
    // The text files' key indexes (text_indexes, four of 0x124 bytes): none made, so that a text's reading
    // seeks its key line by line.
    let indexes = cx.places["text_indexes"];
    for k in 0..4 {
        cx.st.write32(indexes + 0x124 * k + 0x108, 0);
    }
    let bar = table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0")])?;
    for g in ["civilopedia_row_scroll", "civilopedia_column_scroll"] {
        cx.st.write32(cx.places[g], bar);
    }
    cx.st.write(form + TEXTS, &[TEXT_FILE, &[0]].concat());
    // The icons the terrain's page sets its numbers by (the domestic advisor's food, shields and commerce).
    for k in [1, 3, 5] {
        let size = cx.rng.randrange(12, 30);
        cx.st.write(cx.places["domestic_icons"] + 0x2C * k, &engine_menus::sprite(size, size, 0));
    }
    let mut entries: Vec<(Sparse, i64)> = Vec::new();
    let mut tables: Vec<Vec<i64>> = vec![Vec::new(); 0x10];
    for t in 0..TECHS {
        let listed = cx.rng.random() < 0.85;
        tables[TECH as usize].push(if listed { entries.len() as i64 } else { -1 });
        if listed {
            let e = entry_bytes(cx, entries.len() as i64, TECH, t)?;
            entries.push((e, TECH));
        }
    }
    for g in 0..GOODS {
        let listed = cx.rng.random() < 0.85;
        // A resource's type and one more is its entry's kind; the other two tables have none of it.
        for kind in 1..4 {
            tables[kind as usize].push(if listed && kind == g % 3 + 1 { entries.len() as i64 } else { -1 });
        }
        if listed {
            let e = entry_bytes(cx, entries.len() as i64, g % 3 + 1, g)?;
            entries.push((e, g % 3 + 1));
        }
    }
    for kinds in RUNS {
        for _ in 0..cx.rng.choice(&[1, 2, 5, 7]) {
            let kind = cx.rng.choice(kinds);
            let record = cx.rng.randrange_to(4);
            let e = entry_bytes(cx, entries.len() as i64, kind, record)?;
            entries.push((e, kind));
        }
    }
    let mut placed = Vec::with_capacity(entries.len() + 1);
    for (e, kind) in &entries {
        placed.push((place_sparse(cx, e)?, *kind));
    }
    for (kind, table) in tables.iter().enumerate() {
        let at = if table.is_empty() { place(cx, 0x40)? } else { place_bytes(cx, &words(table))? };
        cx.st.write32(form + LINKS + 4 * kind as i64, at);
    }
    Ok(World { entries: placed })
}

/// The entries' array, as the form has them.
fn publish(cx: &mut Cx, w: &World) -> R<()> {
    let form = pedia(cx);
    let pointers: Vec<i64> = w.entries.iter().map(|e| e.0).collect();
    let at = place_bytes(cx, &words(&pointers))?;
    cx.st.write32(form + ENTRIES, at);
    cx.st.write32(form + COUNT, w.entries.len() as i64);
    cx.ctx.set(w.clone());
    Ok(())
}

/// A text's lines, each a block of the heap's: text, text with the marks of styles and links, a line that
/// is not wrapped (^), and lines with nothing to show. `blank` has none that shows anything.
fn lines(cx: &mut Cx, blank: bool) -> R<(i64, i64)> {
    const SHOWN: [&[u8]; 5] = [b"Some text.", b"^{New Ability}  Can do [things].", b"^", b"A $LINK<link=GCON_Cities> here.", b"caf\xe9"];
    const BLANK: [&[u8]; 4] = [b"^", b"", b"{}", b"^[]"];
    let n = cx.rng.choice(&[1, 1, 2, 4]);
    let mut pointers = Vec::new();
    for k in 0..n {
        let text: &[u8] = if blank || k == 0 && cx.rng.random() < 0.3 { cx.rng.choice(&BLANK) } else { cx.rng.choice(&SHOWN) };
        pointers.push(string(cx, text)?);
    }
    Ok((place_bytes(cx, &words(&pointers))?, n))
}

/// The entry's two texts. Before its page was first drawn, neither is read (-1), and the file its page then
/// reads has each one's section or not. After, each is its lines or was not in the file (-1, which the page
/// looks for again), and the second may be the one shown: the form has the button that shows it only once a
/// page left it with lines (0x004cc51b), and opening an entry shows its page again (civilopedia_show_entry).
fn texts(cx: &mut Cx, e: &mut Sparse, key: &str, edge: Option<usize>) -> R<()> {
    let first = match edge {
        Some(e) => e % 5 == 2 || e % 5 == 3,
        None => cx.rng.random() < 0.3,
    };
    let mut file = Vec::new();
    let mut more = false;
    for (lines_at, section) in [(LINES, key.to_owned()), (MORE_LINES, format!("DESC_{key}"))] {
        if first {
            e.put(lines_at, &words(&[0, -1]));
            if cx.rng.random() < 0.6 {
                file.extend_from_slice(format!("#{section}\r\n^First line\r\nmore of it\r\n^\r\n^{{Second}} [line]\r\n\r\n").as_bytes());
            }
        } else if cx.rng.random() < 0.2 {
            e.put(lines_at, &words(&[0, -1]));
        } else {
            let blank = cx.rng.random() < 0.2;
            let (at, n) = lines(cx, blank)?;
            e.put(lines_at, &words(&[at, n]));
            more = lines_at == MORE_LINES;
        }
    }
    file.extend_from_slice(b"#OTHER\r\nnothing\r\n\r\n");
    let data = place_bytes(cx, &file)?;
    let fs = one_file(TEXT_FILE, data, file.len() as i64, true, false, false);
    let at = place_bytes(cx, &fs)?;
    cx.st.write(FS_PTR, &d(at));
    e.put(SHOWN_MORE, &[u8::from(more && cx.rng.random() < 0.4)]);
    Ok(())
}

/// What the entry allows: the nodes of its list, the next at 4 and the entry's place at 8, the techs first
/// and then each kind's run, of the world's entries.
fn allowed(cx: &mut Cx, e: &mut Sparse, w: &World, edge: Option<usize>) -> R<()> {
    let of = |kinds: &[i64]| -> Vec<i64> { (0..w.entries.len() as i64).filter(|p| kinds.contains(&w.entries[*p as usize].1)).collect() };
    let mut places: Vec<i64> = Vec::new();
    // Few techs, or more than the four that have a box.
    let techs = of(&[TECH]);
    let many = edge == Some(2) || edge.is_none() && cx.rng.random() < 0.15;
    let n = if many { cx.rng.randrange(5, 8) } else { cx.rng.choice(&[0, 0, 1, 2, 4]) };
    places.extend(techs.iter().take(n as usize));
    let most = if edge == Some(3) { 7 } else { 0 };
    for kinds in RUNS {
        let run = of(kinds);
        let n = if edge == Some(1) { 0 } else { most.max(cx.rng.choice(&[0, 0, 1, 2, 4, 5, 7])) };
        places.extend(run.iter().take(n as usize));
    }
    let mut next = 0;
    for p in places.iter().rev() {
        let mut node = Sparse::new(0x10);
        node.put(4, &words(&[next, *p]));
        next = place_sparse(cx, &node)?;
    }
    e.put(ALLOWED, &words(&[next, places.len() as i64]));
    // Where the page is scrolled to: nowhere before it has set its bars up, else within what it allows.
    let form = pedia(cx);
    let scrolled = cx.rng.random() < 0.5;
    cx.st.write(form + PAGE_SCROLLED, &[u8::from(scrolled)]);
    let (mut rows, mut widest, mut run, mut last) = (0, 0, 0, -1);
    for p in &places {
        let kind = w.entries[*p as usize].1;
        if kind == TECH {
            continue;
        }
        if kind != last {
            widest = widest.max(run);
            run = 0;
            rows += 1;
            last = kind;
        }
        run += 1;
    }
    widest = widest.max(run);
    let row = if scrolled && rows > 3 { cx.rng.randrange_to(rows - 2) } else { 0 };
    let column = if scrolled && widest > 4 { cx.rng.randrange_to(widest - 3) } else { 0 };
    cx.st.write(form + ROW, &words(&[row, column]));
    Ok(())
}

/// The picture that pcx_read's stub gives a picture's surface (marks::hall_of_fame::HOF_IMAGE), and the
/// entry's two pictures' paths, each none now and then.
fn pictures(cx: &mut Cx, e: &mut Sparse) -> R<()> {
    let image = table(cx, &[(0xD8, "art_size"), (0xDC, "art_size")])?;
    let mut bytes = d(image).to_vec();
    bytes.resize(0x40, 0);
    let at = place_bytes(cx, &bytes)?;
    cx.st.write(HOF_IMAGE, &d(at));
    cx.st.write(ART_SIZE, &d(cx.rng.choice(&[0, 32, 128])));
    for at in [SMALL_PICTURE, LARGE_PICTURE] {
        let path: &[u8] = if cx.rng.random() < 0.7 { b"art\\civilopedia\\icons\\x.pcx\0" } else { b"\0" };
        e.put(at, path);
    }
    Ok(())
}

fn tech(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let mut w = world(cx)?;
    let place = w.entries.len() as i64;
    let record = cx.rng.randrange_to(TECHS);
    let mut e = entry_bytes(cx, place, TECH, record)?;
    let key = format!("TECH_{record}");
    e.put(KEY, format!("{key}\0").as_bytes());
    texts(cx, &mut e, &key, edge)?;
    allowed(cx, &mut e, &w, edge)?;
    pictures(cx, &mut e)?;
    let techs = common::word(cx, cx.places["scenario_techs"]);
    // Its record as its construction set it, which its page sets again.
    e.put(OWN, &d(techs + TECH_SIZE * record));
    let at = place_sparse(cx, &e)?;
    w.entries.push((at, TECH));
    publish(cx, &w)?;
    Ok(at)
}

fn terrain(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let mut w = world(cx)?;
    let place = w.entries.len() as i64;
    // One of the scenario's, or the river, the grassland with a shield or the lake, each its own record.
    let made = edge == Some(4) || edge.is_none() && cx.rng.random() < 0.3;
    let record = if made { TERRAINS + cx.rng.randrange_to(3) } else { cx.rng.randrange_to(TERRAINS) };
    let mut e = entry_bytes(cx, place, TERRAIN, record)?;
    let key = format!("TERR_{record}");
    e.put(KEY, format!("{key}\0").as_bytes());
    texts(cx, &mut e, &key, edge)?;
    pictures(cx, &mut e)?;
    let terrains = common::word(cx, cx.places["scenario_terrains"]);
    let own = if made {
        // A record as constructed, with the yields and bonuses the entry's construction gave it; it has no
        // resources.
        let mut rec = Sparse::new(TERRAIN_SIZE as usize);
        rec.put(0, &vec![0; TERRAIN_SIZE as usize]);
        let values: Vec<i64> = (0..3).map(|_| cx.rng.choice(&[0, 1, 2, 25])).collect();
        rec.put(0x4C, &words(&values));
        rec.put(0x58, &words(&[cx.rng.choice(&[-100, 0, 50]), cx.rng.choice(&[0, 1, 2])]));
        let yields: Vec<i64> = (0..3).map(|_| cx.rng.choice(&[0, 1, 2, 3])).collect();
        rec.put(0x64, &words(&yields));
        place_sparse(cx, &rec)?
    } else {
        terrains + TERRAIN_SIZE * record
    };
    e.put(OWN, &[u8::from(made), 0, 0, 0]);
    e.put(OWN + 4, &d(own));
    let at = place_sparse(cx, &e)?;
    w.entries.push((at, TERRAIN));
    publish(cx, &w)?;
    Ok(at)
}

fn job(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let mut w = world(cx)?;
    let place = w.entries.len() as i64;
    // One of the scenario's, or the colony's, its own record as constructed: nothing required, a turn.
    let made = edge == Some(4) || edge.is_none() && cx.rng.random() < 0.25;
    let record = if made { JOBS } else { cx.rng.randrange_to(JOBS) };
    let mut e = entry_bytes(cx, place, JOB, record)?;
    let key = format!("TFRM_{record}");
    e.put(KEY, format!("{key}\0").as_bytes());
    texts(cx, &mut e, &key, edge)?;
    pictures(cx, &mut e)?;
    let jobs = common::word(cx, cx.places["scenario_worker_jobs"]);
    let own = if made {
        let mut rec = Sparse::new(JOB_SIZE as usize);
        rec.put(0, &vec![0; JOB_SIZE as usize]);
        rec.put(0x44, &words(&[1, -1, -1, -1]));
        place_sparse(cx, &rec)?
    } else {
        jobs + JOB_SIZE * record
    };
    e.put(OWN, &[u8::from(made), 0, 0, 0]);
    e.put(OWN + 4, &d(own));
    let at = place_sparse(cx, &e)?;
    w.entries.push((at, JOB));
    publish(cx, &w)?;
    Ok(at)
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "pedia-tech" => int(tech(cx, edge)?),
        "pedia-terrain" => int(terrain(cx, edge)?),
        "pedia-job" => int(job(cx, edge)?),
        "pedia-new-terrain" | "pedia-new-job" => {
            let w = world(cx)?;
            publish(cx, &w)?;
            int(place(cx, ENTRY as i64)?)
        }
        // The scenario's terrains, and the three past them that the reading makes up (0x004ca4f3, 0x004ca530).
        "pedia-terrain-index" => {
            let made = edge == Some(1) || edge.is_none() && cx.rng.random() < 0.4;
            cx.ctx.set(Made(made));
            let index = if made { TERRAINS + cx.rng.randrange_to(3) } else { cx.rng.randrange_to(TERRAINS) };
            if index == TERRAINS + 2 && cx.rng.random() < 0.5 {
                // The lake takes the coast's bonuses, defence and movement cost, and clamps them itself:
                // a file's may be any.
                let coast = common::word(cx, cx.places["scenario_terrains"]) + TERRAIN_SIZE * 11;
                let bonuses: Vec<i64> = (0..3).map(|_| cx.rng.choice(&[-1, 0, 25, 26])).collect();
                cx.st.write(coast + 0x4C, &words(&bonuses));
                let (defence, movement) = (cx.rng.choice(&[-101, -100, 1000, 1001]), cx.rng.choice(&[-1, 0, 1000, 1001]));
                cx.st.write(coast + 0x58, &words(&[defence, movement]));
            }
            int(index)
        }
        // The scenario's jobs, and the one past them (0x004ca3ae, 0x004ca409).
        "pedia-job-index" => {
            let made = edge == Some(1) || edge.is_none() && cx.rng.random() < 0.4;
            cx.ctx.set(Made(made));
            int(if made { JOBS } else { cx.rng.randrange_to(JOBS) })
        }
        "pedia-terrain-made" | "pedia-job-made" => int(i64::from(cx.ctx.get::<Made>().expect("an index before it").0)),
        "pedia-box-x" => {
            let spot = spot(cx)?;
            cx.ctx.set(spot);
            int(spot.x)
        }
        "pedia-box-y" => int(cx.ctx.get::<Spot>().expect("a pedia-box-x before it").y),
        "pedia-box-window" => int(cx.ctx.get::<Spot>().expect("a pedia-box-x before it").window),
        _ => panic!("pedia_entries: no kind {base}"),
    }
}

/// Where an entry's small picture is drawn, and on which window.
#[derive(Clone, Copy)]
struct Spot {
    x: i64,
    y: i64,
    window: i64,
}

/// A place the game draws the small picture of the entry under test at, by its class.
fn spot(cx: &mut Cx) -> R<Spot> {
    let form = pedia(cx);
    // A terrain's and a worker job's are pictures of files that the install has, so their read (pcx_read,
    // its 0) succeeds far more often than the queue's results have a 0: the fourth result at most, after
    // the display's depth (0x004d3a1d), the box's fill and the surface's making.
    if cx.ctx.function != "civilopedia_tech_icon" && cx.rng.random() < 0.5 {
        let depth = cx.rng.choice(&[0, 1, 1, 2]);
        cx.ctx.first_results = vec![depth, 0, 0, 0];
    }
    // A row of a section's list (civilopedia_section_draw_row, 0x004d5ebe, which the list's row draws
    // through, 0x00423ed7): on the list's own window, at the row's left, the list's margin, which the
    // section's page makes 0 (0x004d64af), and its top, 0x26 (0x004d64f2) for each of the rows above it, of
    // the 0xf that the list's 0x23a hold (0x004d63a2).
    let listed = cx.ctx.function == "civilopedia_terrain_icon" || cx.rng.random() < 0.4;
    if listed {
        let window = place(cx, 0x574)?;
        return Ok(Spot { x: 0, y: 0x26 * cx.rng.randrange_to(0xF), window });
    }
    // A terrain's is in no page: nothing its record requires makes an entry allow it, and no page links to
    // a terrain. A worker job's is in a row of what a tech allows (0x004d1fb8): up to four across, 0x64
    // apart from 0x85, in one of three rows, 0x32 apart from 0x227.
    if cx.ctx.function == "civilopedia_worker_job_icon" {
        let (across, down) = (cx.rng.randrange_to(4), cx.rng.randrange_to(3));
        if across > 1 {
            reached(cx, "s0", "civilopedia_tech_page lays the worker jobs that a tech allows four to a row, 0x64 apart from 0x85 (0x004d1fb8, 0x004d200d): every job whose record requires the tech, which the scenario's file gives each job; the games' techs allowed two at most");
        }
        return Ok(Spot { x: 0x85 + 0x64 * across, y: 0x227 + 0x32 * down, window: form });
    }
    // A tech's: itself on its page (0x004d1ca8); one of up to four that a tech requires (0x004d1a62) or
    // allows (0x004d1be2), down the box of as many; or the tech a worker job requires, under its heading
    // (0x004d41d9), a line of the heading's font below 0x1df.
    const TOPS: [&[i64]; 4] = [&[0x1C8], &[0x1AE, 0x1E2], &[0x195, 0x1C8, 0x1FA], &[0x17B, 0x1AE, 0x1E2, 0x216]];
    let tops = cx.rng.choice(&TOPS);
    let top = cx.rng.choice(tops) - 0x66;
    let heading_font = common::word(cx, form + FONTS + 8);
    let baseline = common::signed(cx, heading_font + 0x10);
    let (x, y) = cx.rng.choice(&[(0xF5, 0x162), (0x7D, top), (0x16E, top), (0xF2, baseline + 0x1DF)]);
    Ok(Spot { x, y, window: form })
}

/// Whether the entry to construct is made up.
struct Made(bool);

pub fn module() -> Module {
    let guests = common::distinct(&[&["thiscall0", "thiscall1", "thiscall2", "thiscall3", "art_size"][..], &engine_surface_text::guests()].concat());
    let guests = &guests;
    let kinds = vec![
        kind("pedia-tech", 5, guests).wide(),
        kind("pedia-terrain", 5, guests).wide(),
        kind("pedia-job", 5, guests).wide(),
        kind("pedia-new-terrain", 1, guests).wide(),
        kind("pedia-new-job", 1, guests).wide(),
        KindDecl::new("pedia-terrain-index", 2),
        KindDecl::new("pedia-terrain-made", 1),
        KindDecl::new("pedia-job-index", 2),
        KindDecl::new("pedia-job-made", 1),
        KindDecl::new("pedia-box-x", 1),
        KindDecl::new("pedia-box-y", 1),
        KindDecl::new("pedia-box-window", 1),
    ];
    common::module("pedia_entries", kinds, |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    })
}
