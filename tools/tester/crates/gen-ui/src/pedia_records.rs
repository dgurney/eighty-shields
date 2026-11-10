//! The Civilopedia's entries of the scenario's records (civ3/ui/civilopedia_goods.cpp and its neighbours).
//!
//! - pedia-good, pedia-government, pedia-building, pedia-unit: an entry of that class, of a world of the
//!   Civilopedia's pages: the scenario's techs, resources, governments, buildings and unit types (a few of
//!   each, their fields that the pages read, drawn from the install's scenarios' records), each with its
//!   entry or none (a record without a key has the invalid entry, which no kind's table lists), the kinds'
//!   tables of them, and the lists of what each allows, which the entries' links to what they require leave
//!   and the reading's set-up orders; the form's
//!   fonts, its surface with no link yet, and the file its texts were read from, which holds a section for
//!   some keys; the icons the pages show; the screen's player and the barbarians, for a unit type's
//!   upgrade; the pictures of the stubs that stand for the art (pcx_read's, the map's resources, the city
//!   screen's improvements, the units').
//! - pedia-good-linking and the other classes': the same, as the Civilopedia's reading has the world when
//!   that entry links to what it requires: only the entries before it have made their links.
//! - pedia-entry-memory: operator new's 0x130 bytes for a constructor; pedia-good-index and
//!   pedia-building-index: a record of the world's.
//! - pedia-icon-x, pedia-icon-y: where one of the game's calls draws the entry's small picture (icon_at).
//! - pedia-window: the window a small picture is drawn on (the form, or an advisor's screen).

use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::BIG;
use civ3_gen::state::Sparse;
use civ3_gen_checks::real_biq;
use civ3_gen_controls::ui_parts::begin;
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::{self, *};
use civ3_gen_engine::{drawing, engine_menus, engine_surface_text};
use civ3_gen_stubs::consts::FONT;
use civ3_gen_stubs::files_stubs::FS_PTR;
use civ3_gen_units::city_queries::PLAYER_SIZE;
use civ3_gen_units::{get_i32, place as place_bytes, place_sparse, read32};
use civ3_gen_world::cx::Cx;
use civ3_gen_world::files::one_file;

use crate::advisor_tree::{art, form_surface};

const ENTRY_SIZE: usize = 0x130;
// The entry's fields (civilopedia.h).
const E_NAME: usize = 0x4;
const E_KEY: usize = 0x44;
const E_SMALL_PICTURE: usize = 0x84;
const E_LARGE_PICTURE: usize = 0xC4;
const E_SHOWN_MORE: usize = 0x104;
const E_PLACE: usize = 0x108;
const E_KIND: usize = 0x10C;
const E_RECORD: usize = 0x110;
const E_MORE_LINES: usize = 0x114;
const E_LINES: usize = 0x11C;
const E_ALLOWED: usize = 0x124;
const E_RECORD_AT: usize = 0x12C;
// The form's.
const F_SURFACE: i64 = 0x274;
// Its surface's links (pcx.h): their count, their spots' table, their targets and their names.
const S_LINK_COUNT: i64 = 0xB0;
const S_LINK_SPOTS: i64 = 0xB4;
const S_LINK_TARGETS: i64 = 0x114;
const S_LINK_NAMES: i64 = 0x1B4;
const LINKS: usize = 0x28;
const F_FONTS: i64 = 0x2D2C;
const F_LINKS: i64 = 0x3618;
const F_TEXTS_FILE: i64 = 0x9074;
const F_ENTRIES: i64 = 0x9178;
// The kinds of the entries (Civilopedia::Kind).
const TECH: i64 = 6;
const JOB: i64 = 7;
const UNIT: i64 = 9;
// The records' sizes and the fields the pages read (biq/*.h).
const GOOD_SIZE: usize = 0x5C;
const GOVERNMENT_SIZE: usize = 0x1E8;
const BUILDING_SIZE: usize = 0x110;
const UNIT_TYPE_SIZE: usize = 0x138;
const PLAYER_RACE: i64 = 0x20;
const PLAYER_ERA: i64 = 0xF4;
// The map's sprites of the resources, which the goods' icons index, and the units' icons.
const MAP_ICONS: i64 = 24;
const UNIT_ICONS: i64 = 8;
const TEXTS: &[u8] = b"c.txt";
// Where the texts' file's bytes go, past what the wide states place.
const TEXTS_AT: i64 = 0x300000;
const KEYS: [&str; 4] = ["Iron", "Republic", "Temple", "Warrior"];

/// What the kinds after the entry need of the world.
#[derive(Clone)]
struct Pedia {
    class: i64,
    goods: i64,
    buildings: i64,
    form: i64,
    // The heading font's baseline, which the pages lay their links out by.
    baseline: i64,
}

/// The y of where the test draws the entry's small picture, which pedia-icon-x chose with its x.
struct IconY(i64);

/// Where the game draws a small picture of an entry of `class` (its slot 0x10's call sites, each a fixed
/// layout's place):
/// - a row of its section's list (0x004d5ebe, the list's row callback): the row's rectangle's left, the
///   list's margin, 0 (list_part_live_defaults' 0x00cad4c0, only read, in a list of one column), and its
///   top, down the list's 0x23a of height by its rows';
/// - a tech's page, in the rows of what it allows (0x004d1fb8): four columns from 0x85, 0x64 apart, and
///   three rows from 0x227, 0x32 apart;
/// - a resource, on a building's and a worker job's page (0x004d0b8d, 0x004d438a: 0xae and 0x136) and on a
///   unit type's (0x004d4fcb: its three, 0x1a3 / 4 apart from 0x8a), a line under the page's tech;
/// - a building, on its government's page: alone at 0xf2 (0x004cfdb8), or one of a row spread over 0x17f
///   from 0x21 (0x004cfe46); and a great wonder on the demographics' screen (0x004fda9e), eight to a row
///   0x21 apart from 0xe6, under one of its five cities (0x7a apart).
fn icon_at(cx: &mut Cx, class: i64, baseline: i64) -> (i64, i64) {
    let row = |cx: &mut Cx| (0, cx.rng.randrange_to(0x23A));
    let tech_row = |cx: &mut Cx| (0x85 + 0x64 * cx.rng.randrange_to(4), 0x227 + 0x32 * cx.rng.randrange_to(3));
    let site = cx.rng.randrange_to(match class {
        1 => 5,
        5 => 5,
        _ => 2,
    });
    match (class, site) {
        (_, 0) => row(cx),
        (_, 1) => tech_row(cx),
        (1, 2) => (cx.rng.choice(&[0xAE, 0x136]), baseline + 0x21D + 0x4E),
        (1, 3) => (cx.rng.choice(&[0xAE, 0x136]), baseline + 0x1DF + 0x5C),
        (1, _) => (0x8A + 0x1A3 * cx.rng.randrange_to(3) / 4, baseline + 0x21C + 0x4E),
        (_, 2) => (0xF2, baseline + 0x263),
        (_, 3) => {
            let n = cx.rng.randrange(2, 0x30);
            (0x21 + 0x17F / (n - 1) * cx.rng.randrange_to(n), baseline + 0x263)
        }
        _ => (0xE6 + 0x21 * cx.rng.randrange_to(8), 0x64 + 0x7A * cx.rng.randrange_to(5) + 0x21 * cx.rng.randrange_to(2)),
    }
}

/// A record's entry as the Civilopedia's reading leaves one: a vtable whose slots the pages and the links
/// call (its large picture, 0xc, and its small one, 0x10), its name, key and kind, the record it is of,
/// nothing allowed yet; its pictures' files, each named or none; and its two texts, each as its constructor
/// leaves it and a read that finds no section keeps it (no array, -1), or read, an array of its lines,
/// wrapped and fitted ('^'): a read leaves no array of none (0x004cd858). It shows its second text only
/// where it has one: the form makes the button for one of a line or more (0x004cc523).
fn entry(cx: &mut Cx, vtable: i64, kind: i64, record: i64, name: &str, key: &str) -> R<Sparse> {
    let mut e = Sparse::new(ENTRY_SIZE);
    e.put(0, &d(vtable));
    e.put(E_NAME, format!("{name}\0").as_bytes());
    e.put(E_KEY, format!("{key}\0").as_bytes());
    for at in [E_SMALL_PICTURE, E_LARGE_PICTURE] {
        let file: &[u8] = if cx.rng.random() < 0.5 { b"\0" } else { b"art\\civilopedia\\icons\\x.pcx\0" };
        e.put(at, file);
    }
    e.put(E_KIND, &d(kind));
    e.put(E_RECORD, &d(record));
    for at in [E_MORE_LINES, E_LINES] {
        let n = cx.rng.choice(&[-1, -1, 1, 3]);
        let mut lines = Vec::new();
        for k in 0..n.max(0) {
            let text: &[u8] = if k == 1 { b"^Fitted line\0" } else { b"A paragraph of its text.\0" };
            lines.push(place_bytes(cx, text)?);
        }
        let array = if n < 0 { 0 } else { place_bytes(cx, &words(&lines))? };
        e.put(at, &words(&[array, n]));
        if at == E_MORE_LINES {
            e.put(E_SHOWN_MORE, &[u8::from(n > 0 && cx.rng.random() < 0.4)]);
        }
    }
    e.put(E_ALLOWED, &words(&[0, 0]));
    Ok(e)
}

/// The texts' file: sections of some of the keys and of their descriptions, as Text\Civilopedia.txt has
/// them (a line of the key after '#', its paragraphs, a blank line between two that are joined).
fn texts_file(cx: &mut Cx) -> R<()> {
    let mut text = Vec::new();
    for key in KEYS {
        for prefix in ["", "DESC_"] {
            if cx.rng.random() < 0.6 {
                text.extend_from_slice(format!("#{prefix}{key}\r\n^First line\r\nSecond line\r\n^\r\n^Third\r\n\r\n").as_bytes());
            }
        }
    }
    text.extend_from_slice(b"#END\r\n");
    cx.st.write(BIG + TEXTS_AT, &text);
    let fs = one_file(TEXTS, BIG + TEXTS_AT, text.len() as i64, true, false, false);
    let at = place_bytes(cx, &fs)?;
    cx.st.write(FS_PTR, &d(at));
    Ok(())
}

/// A list of what an entry allows as the reading's set-up of the entries leaves it (0x004cda00): by kind,
/// the techs' first, then the governments', small wonders', great wonders', improvements', unit types',
/// resources' and worker jobs', each kind's in the reverse of the list's order.
fn set_up(list: &[i64], kinds: &[i64]) -> Vec<i64> {
    const GROUPS: [&[i64]; 8] = [&[6], &[4], &[0xB], &[0xA], &[5], &[9], &[1, 2, 3], &[7]];
    GROUPS.iter().flat_map(|g| list.iter().rev().copied().filter(|p| g.contains(&kinds[*p as usize])).collect::<Vec<i64>>()).collect()
}

/// A sprite's size as cut, at `at`.
fn sprite_size(cx: &mut Cx, at: i64) {
    let (w, h) = (cx.rng.randrange(8, 49), cx.rng.randrange(8, 49));
    cx.st.write(at + 0x18, &words(&[w, h]));
}

/// A field's value of one of the install's scenarios' records of the section.
fn real(cx: &mut Cx, tag: &'static str, offset: usize, default: i64) -> R<i64> {
    real_biq::field_value(cx.rng, tag, offset, 4, true, Some(default))
}

/// The same, of the records that have the field (not 0), or none (0): most records have none of a figure
/// that the page shows only where a unit type has it.
fn real_or_none(cx: &mut Cx, tag: &'static str, offset: usize, default: i64) -> i64 {
    if cx.rng.random() < 0.5 {
        return 0;
    }
    let values: Vec<i64> = real_biq::field_values(tag, offset, 4, true).iter().copied().filter(|v| *v > 0).collect();
    if values.is_empty() { default } else { cx.rng.choice(&values) }
}

/// The world, and the entry of `class` (a kind of 1 for the goods') that the test is of. `linking`: as the
/// Civilopedia's reading has it when that entry links to what it requires, which the entries before it
/// have done and it and those after it have not.
fn world(cx: &mut Cx, class: i64, linking: bool) -> R<i64> {
    let form = cx.places["civilopedia"];
    // A government that more buildings need than a page has links for, now and then: nothing bounds the
    // buildings of a scenario that name one government (BLDG's required_government is the file's), and the
    // page gives each a link (0x004cfe22).
    let crowd = class == 4 && cx.rng.random() < 0.15;
    let (techs, goods, governments, units) = (cx.rng.choice(&[1, 3, 5]), cx.rng.choice(&[2, 4, 8]), cx.rng.choice(&[1, 3]), cx.rng.choice(&[3, 6]));
    let buildings = if crowd { LINKS as i64 + cx.rng.randrange(1, 5) } else { cx.rng.choice(&[3, 6]) };
    let any = |cx: &mut Cx, n: i64| if cx.rng.random() < 0.3 { -1 } else { cx.rng.randrange_to(n) };
    // The records, each array the scenario's.
    let mut good_data = Sparse::new(GOOD_SIZE * goods as usize);
    let mut good_kinds = Vec::new();
    for k in 0..goods {
        let at = GOOD_SIZE * k as usize;
        good_data.put(at + 4, format!("Good{k}\0").as_bytes());
        good_data.put(at + 0x1C, format!("{}\0", KEYS[0]).as_bytes());
        let kind = cx.rng.randrange_to(3);
        good_kinds.push(kind + 1);
        let tech = any(cx, techs);
        let yields = [real(cx, "GOOD", 0x50, 1)?, real(cx, "GOOD", 0x54, 1)?, real(cx, "GOOD", 0x58, 1)?];
        good_data.put(at + 0x3C, &d(kind));
        good_data.put(at + 0x48, &d(cx.rng.randrange_to(MAP_ICONS)));
        good_data.put(at + 0x4C, &d(tech));
        good_data.put(at + 0x50, &words(&yields));
    }
    let goods_at = place_sparse(cx, &good_data)?;
    cx.st.write32(cx.places["scenario_goods"], goods_at);
    cx.st.write32(cx.places["scenario_good_count"], goods);
    let mut government_data = Sparse::new(GOVERNMENT_SIZE * governments as usize);
    for k in 0..governments {
        let at = GOVERNMENT_SIZE * k as usize;
        government_data.put(at + 0x2C, format!("Government{k}\0").as_bytes());
        government_data.put(at + 0x6C, format!("{}\0", KEYS[1]).as_bytes());
        // Half need no tech, as the first governments of a scenario.
        let tech = if cx.rng.random() < 0.5 { -1 } else { cx.rng.randrange_to(techs) };
        government_data.put(at + 0x1B8, &d(tech));
    }
    let governments_at = place_sparse(cx, &government_data)?;
    cx.st.write32(cx.places["scenario_governments"], governments_at);
    cx.st.write32(cx.places["scenario_government_count"], governments);
    let mut building_data = Sparse::new(BUILDING_SIZE * buildings as usize);
    let mut building_kinds = Vec::new();
    for k in 0..buildings {
        let at = BUILDING_SIZE * k as usize;
        building_data.put(at + 0x44, format!("Building{k}\0").as_bytes());
        building_data.put(at + 0x64, format!("{}\0", KEYS[2]).as_bytes());
        // An improvement, a great wonder or a small one (characteristics' bits 2 and 3).
        let characteristics = cx.rng.choice(&[0, 0, 1, 4, 5, 8, 0x48]);
        building_kinds.push(if characteristics & 4 != 0 { 0xA } else if characteristics & 8 != 0 { 0xB } else { 5 });
        let resources = match cx.rng.randrange_to(3) {
            0 => [-1, -1],
            1 => [cx.rng.randrange_to(goods), -1],
            _ => [cx.rng.randrange_to(goods), cx.rng.randrange_to(goods)],
        };
        let fields: [(usize, i64); 10] = [
            (0x90, any(cx, buildings)),
            (0x94, real(cx, "BLDG", 0x94, 6)?),
            (0x98, real(cx, "BLDG", 0x98, 0)?),
            (0xAC, real(cx, "BLDG", 0xAC, 1)?),
            (0xD4, if crowd { 0 } else { any(cx, governments) }),
            (0xD8, if cx.rng.random() < 0.3 { cx.rng.randrange_to(10) } else { -1 }),
            (0xDC, any(cx, techs)),
            (0xE0, any(cx, techs)),
            (0xE4, resources[0]),
            (0xE8, resources[1]),
        ];
        for (field, v) in fields {
            building_data.put(at + field, &d(v));
        }
        building_data.put(at + 0xF0, &d(characteristics));
    }
    let buildings_at = place_sparse(cx, &building_data)?;
    cx.st.write32(cx.places["scenario_buildings"], buildings_at);
    cx.st.write32(cx.places["scenario_building_count"], buildings);
    // The civilizations' bits of who may build a unit type: the screen's player's and the barbarians'.
    let me = cx.rng.choice(&[1, 2]);
    let race = cx.rng.randrange(1, 9);
    let mut unit_data = Sparse::new(UNIT_TYPE_SIZE * units as usize);
    for k in 0..units {
        let at = UNIT_TYPE_SIZE * k as usize;
        unit_data.put(at + 8, format!("Unit{k}\0").as_bytes());
        unit_data.put(at + 0x28, format!("{}\0", KEYS[3]).as_bytes());
        let mut resources = [-1; 3];
        for r in resources.iter_mut().take(cx.rng.randrange_to(4) as usize) {
            *r = cx.rng.randrange_to(goods);
        }
        let fields: [(usize, i64); 17] = [
            (0x48, real_or_none(cx, "PRTO", 0x48, 4)),
            (0x4C, real(cx, "PRTO", 0x4C, 0)?),
            (0x50, real_or_none(cx, "PRTO", 0x50, 2)),
            (0x54, real(cx, "PRTO", 0x54, 30)?),
            (0x58, real(cx, "PRTO", 0x58, 1)?),
            (0x5C, cx.rng.randrange_to(UNIT_ICONS)),
            (0x60, real(cx, "PRTO", 0x60, 1)?),
            (0x64, real(cx, "PRTO", 0x64, 0)?),
            (0x68, real_or_none(cx, "PRTO", 0x68, 1)),
            (0x6C, real(cx, "PRTO", 0x6C, 0)?),
            (0x70, real(cx, "PRTO", 0x70, 1)?),
            (0x74, any(cx, techs)),
            // What it upgrades to: a later type, so that the chain ends.
            (0x78, if k + 1 < units && cx.rng.random() < 0.6 { cx.rng.randrange(k + 1, units) } else { -1 }),
            (0x7C, resources[0]),
            (0x80, resources[1]),
            (0x84, resources[2]),
            (0x9C, cx.rng.randrange_to(3)),
        ];
        for (field, v) in fields {
            unit_data.put(at + field, &d(v));
        }
        let available = [0, 1, 1 << race, 1 | 1 << race][cx.rng.randrange_to(4) as usize];
        unit_data.put(at + 0x90, &d(available));
        unit_data.put(at + 0x134, &d(real_or_none(cx, "PRTO", 0x134, 1)));
    }
    let units_at = place_sparse(cx, &unit_data)?;
    cx.st.write32(cx.places["scenario_unit_types"], units_at);
    cx.st.write32(cx.places["scenario_unit_type_count"], units);
    // The players the pages ask: the screen's, its civilization and era, and the barbarians.
    let players = cx.places["players"];
    cx.st.write32(cx.places["screen_player"], me);
    cx.st.write32(players + PLAYER_RACE, 0);
    cx.st.write32(players + PLAYER_SIZE * me + PLAYER_RACE, race);
    let era = cx.rng.randrange_to(4);
    cx.st.write32(players + PLAYER_SIZE * me + PLAYER_ERA, era);
    // The improvements' art, by building: one picture of each size, or one per era, each a file or none.
    let mut art_data = Sparse::new(0x40 * buildings as usize);
    for k in 0..buildings {
        let by_era = cx.rng.random() < 0.4;
        art_data.put(0x40 * k as usize, &d(i64::from(by_era)));
        for at in [0x38, 0x3C] {
            let mut paths = Vec::new();
            for _ in 0..if by_era { 4 } else { 1 } {
                paths.push(match cx.rng.randrange_to(3) {
                    0 => 0,
                    1 => string(cx, b"")?,
                    _ => string(cx, b"art\\civilopedia\\icons\\b.pcx")?,
                });
            }
            art_data.put(0x40 * k as usize + at, &d(place_bytes(cx, &words(&paths))?));
        }
    }
    let art_at = place_sparse(cx, &art_data)?;
    cx.st.write32(cx.places["improvement_art"], art_at);
    // The entries: the techs', then each record's or none, then a worker job's that needs a resource.
    let slots = table(cx, &[(0xC, "thiscall2"), (0x10, "thiscall3")])?;
    let mut entries: Vec<Sparse> = Vec::new();
    let mut tables: Vec<Vec<i64>> = vec![Vec::new(); 0x10];
    let mut of_class: Vec<i64> = Vec::new();
    let listed = |cx: &mut Cx| cx.rng.random() < 0.85;
    for k in 0..techs {
        if listed(cx) {
            tables[TECH as usize].push(entries.len() as i64);
            entries.push(entry(cx, slots, TECH, k, &format!("Tech{k}"), "TECH_x")?);
        } else {
            tables[TECH as usize].push(-1);
        }
    }
    let mut add = |cx: &mut Cx, entries: &mut Vec<Sparse>, kinds: &[i64], record: i64, kind: i64, name: String, key: &str, at: i64, always: bool| -> R<()> {
        let mine = kinds.contains(&class);
        let has = always || listed(cx);
        for k in kinds {
            tables[*k as usize].push(if has && *k == kind { entries.len() as i64 } else { -1 });
        }
        if has {
            if mine {
                of_class.push(entries.len() as i64);
            }
            let mut e = entry(cx, slots, kind, record, &name, key)?;
            e.put(E_RECORD_AT, &d(at));
            entries.push(e);
        }
        Ok(())
    };
    for k in 0..goods {
        add(cx, &mut entries, &[1, 2, 3], k, good_kinds[k as usize], format!("Good{k}"), KEYS[0], goods_at + GOOD_SIZE as i64 * k, false)?;
    }
    for k in 0..governments {
        add(cx, &mut entries, &[4], k, 4, format!("Government{k}"), KEYS[1], governments_at + GOVERNMENT_SIZE as i64 * k, crowd && k == 0)?;
    }
    for k in 0..buildings {
        add(cx, &mut entries, &[5, 0xA, 0xB], k, building_kinds[k as usize], format!("Building{k}"), KEYS[2], buildings_at + BUILDING_SIZE as i64 * k, crowd)?;
    }
    for k in 0..units {
        add(cx, &mut entries, &[UNIT], k, UNIT, format!("Unit{k}"), KEYS[3], units_at + UNIT_TYPE_SIZE as i64 * k, false)?;
    }
    entries.push(entry(cx, slots, JOB, 0, "Job0", "TFRM_x")?);
    // The test's entry: one of its class, which the world has at least one of.
    if of_class.is_empty() {
        let (kinds, record, kind, name, key, at): (&[i64], i64, i64, &str, &str, i64) = match class {
            1 => (&[1, 2, 3], 0, good_kinds[0], "Good0", KEYS[0], goods_at),
            4 => (&[4], 0, 4, "Government0", KEYS[1], governments_at),
            5 => (&[5, 0xA, 0xB], 0, building_kinds[0], "Building0", KEYS[2], buildings_at),
            _ => (&[UNIT], 0, UNIT, "Unit0", KEYS[3], units_at),
        };
        for k in kinds {
            tables[*k as usize][0] = if *k == kind { entries.len() as i64 } else { -1 };
        }
        of_class.push(entries.len() as i64);
        let mut e = entry(cx, slots, kind, record, name, key)?;
        e.put(E_RECORD_AT, &d(at));
        entries.push(e);
    }
    let chosen = if crowd { tables[4][0] } else { cx.rng.choice(&of_class) };
    // Their places, and the lists of what each allows as the links to what each requires leave them: each
    // entry that requires one put first in its list.
    let mut allows: Vec<Vec<i64>> = vec![Vec::new(); entries.len()];
    let link = |tables: &[Vec<i64>], kind: i64, index: i64| if index < 0 { -1 } else { tables[kind as usize][index as usize] };
    let field = |data: &Sparse, at: usize| get_i32(data, at as i64);
    let linked = if linking { chosen } else { entries.len() as i64 };
    for place in 0..linked {
        let (kind, record) = (field(&entries[place as usize], E_KIND), field(&entries[place as usize], E_RECORD) as usize);
        let mut needs: Vec<i64> = Vec::new();
        match kind {
            1..=3 => needs.push(link(&tables, TECH, field(&good_data, GOOD_SIZE * record + 0x4C))),
            4 => needs.push(link(&tables, TECH, field(&government_data, GOVERNMENT_SIZE * record + 0x1B8))),
            5 | 0xA | 0xB => {
                let b = BUILDING_SIZE * record;
                needs.push(link(&tables, TECH, field(&building_data, b + 0xDC)));
                let other = field(&building_data, b + 0x90);
                if other >= 0 {
                    needs.push(link(&tables, building_kinds[other as usize], other));
                }
                for at in [0xE4, 0xE8] {
                    let good = field(&building_data, b + at);
                    if good < 0 {
                        break;
                    }
                    needs.push(link(&tables, good_kinds[good as usize], good));
                }
                needs.push(link(&tables, 4, field(&building_data, b + 0xD4)));
            }
            UNIT => {
                let u = UNIT_TYPE_SIZE * record;
                needs.push(link(&tables, TECH, field(&unit_data, u + 0x74)));
                for at in [0x7C, 0x80, 0x84] {
                    let good = field(&unit_data, u + at);
                    if good < 0 {
                        break;
                    }
                    needs.push(link(&tables, good_kinds[good as usize], good));
                }
            }
            JOB => needs.push(link(&tables, good_kinds[0], 0)),
            _ => {}
        }
        for needed in needs {
            if needed >= 0 {
                allows[needed as usize].insert(0, place);
            }
        }
    }
    // Once every entry has linked, the reading sets each list up; a page is drawn after that.
    let kinds: Vec<i64> = entries.iter().map(|e| field(e, E_KIND)).collect();
    let mut addresses = Vec::new();
    for (place, e) in entries.iter_mut().enumerate() {
        e.put(E_PLACE, &d(place as i64));
        let list = if linking { allows[place].clone() } else { set_up(&allows[place], &kinds) };
        let mut next = 0;
        for allowed in list.iter().rev() {
            // A node of the list is operator new's 0x10 bytes, of which its link sets the next and the entry.
            let node = place_bytes(cx, &words(&[next, *allowed]))? - 4;
            next = node;
        }
        e.put(E_ALLOWED, &words(&[next, list.len() as i64]));
        addresses.push(place_sparse(cx, e)?);
    }
    let at = place_bytes(cx, &words(&addresses))?;
    cx.st.write32(form + F_ENTRIES, at);
    for (kind, t) in tables.iter().enumerate() {
        if !t.is_empty() {
            let at = place_bytes(cx, &words(t))?;
            cx.st.write32(form + F_LINKS + 4 * kind as i64, at);
        }
    }
    // The form: its surface, as its draw leaves it for a page, the links reset (0x004cc0ad, before the page's
    // call at 0x004cc509): none, their spots' table at the reset's 0x50, each target -2 and no names; its
    // fonts, and its texts' file.
    form_surface(cx, form + F_SURFACE)?;
    let surface = form + F_SURFACE;
    cx.st.write32(surface + S_LINK_COUNT, 0);
    let table_of_links = engine_surface_text::spots(cx, 0, LINKS as i64, 0x50)?;
    cx.st.write(surface + S_LINK_SPOTS, &table_of_links);
    cx.st.write(surface + S_LINK_TARGETS, &words(&[-2; LINKS]));
    cx.st.write(surface + S_LINK_NAMES, &[0; 4 * LINKS]);
    for k in 0..7 {
        let font = drawing::font(cx)?;
        cx.st.write32(form + F_FONTS + 4 * k, font);
    }
    let mut name = TEXTS.to_vec();
    name.push(0);
    cx.st.write(form + F_TEXTS_FILE, &name);
    texts_file(cx)?;
    // The icons whose sizes the pages lay out by: the yields' (domestic_icons' 1, 3 and 5) and culture's.
    for k in [1, 3, 5] {
        sprite_size(cx, cx.places["domestic_icons"] + 0x2C * k);
    }
    sprite_size(cx, cx.places["culture_icon"]);
    // What stands for a picture without a file: the map's sprites of the resources, the city screen's icon
    // of a building (the stub's) and the units' icons; and the governments' pictures by tech.
    let grid = cx.places["map_grid_object"];
    let mut sprites = Vec::new();
    for _ in 0..MAP_ICONS {
        sprites.extend_from_slice(&engine_menus::sprite(cx.rng.randrange(8, 49), cx.rng.randrange(8, 49), 0));
    }
    let placed = place_bytes(cx, &sprites)?;
    cx.st.write32(grid + 0x3EAC, placed);
    sprite_size(cx, FONT);
    let mut icons = Vec::new();
    for _ in 0..UNIT_ICONS {
        icons.extend_from_slice(&engine_menus::sprite(cx.rng.randrange(8, 49), cx.rng.randrange(8, 49), 0));
    }
    let placed = place_bytes(cx, &icons)?;
    cx.st.write32(cx.places["unit_icons"], placed);
    let pictures = place(cx, 0x2C * techs)?;
    cx.st.write32(cx.places["tech_icons"], pictures);
    art(cx)?;
    let heading = read32(cx.st, form + F_FONTS + 8);
    let baseline = read32(cx.st, heading + 0x10);
    cx.ctx.set(Pedia { class, goods, buildings, form, baseline });
    Ok(addresses[chosen as usize])
}

fn pedia(cx: &mut Cx) -> R<Pedia> {
    if cx.ctx.get::<Pedia>().is_none() {
        world(cx, 1, false)?;
    }
    Ok(cx.ctx.get::<Pedia>().unwrap().clone())
}

fn value(cx: &mut Cx, base: &str, _edge: Option<usize>) -> R<Val> {
    match base {
        "pedia-good" | "pedia-good-linking" => int(world(cx, 1, base.ends_with("linking"))?),
        "pedia-government" | "pedia-government-linking" => int(world(cx, 4, base.ends_with("linking"))?),
        "pedia-building" | "pedia-building-linking" => int(world(cx, 5, base.ends_with("linking"))?),
        "pedia-unit" | "pedia-unit-linking" => int(world(cx, 9, base.ends_with("linking"))?),
        "pedia-entry-memory" => {
            pedia(cx)?;
            int(place(cx, ENTRY_SIZE as i64)?)
        }
        "pedia-good-index" => {
            let n = pedia(cx)?.goods;
            int(cx.rng.randrange_to(n))
        }
        "pedia-building-index" => {
            let n = pedia(cx)?.buildings;
            int(cx.rng.randrange_to(n))
        }
        "pedia-icon-x" => {
            let p = pedia(cx)?;
            let (x, y) = icon_at(cx, p.class, p.baseline);
            cx.ctx.set(IconY(y));
            int(x)
        }
        "pedia-icon-y" => int(cx.ctx.get::<IconY>().expect("a pedia-icon-y needs a pedia-icon-x before it").0),
        "pedia-window" => {
            let form = pedia(cx)?.form;
            int(if cx.rng.random() < 0.5 { form } else { place(cx, 0x574)? })
        }
        _ => panic!("pedia_records: no kind {base}"),
    }
}

pub fn module() -> Module {
    let guests = common::distinct(
        &[&["thiscall0", "thiscall1", "thiscall2", "thiscall3", "art_size", "surface_color_key"][..], &engine_surface_text::guests()].concat(),
    );
    let kinds = vec![
        kind("pedia-good", 1, &guests).wide(),
        kind("pedia-government", 1, &guests).wide(),
        kind("pedia-building", 1, &guests).wide(),
        kind("pedia-unit", 1, &guests).wide(),
        kind("pedia-good-linking", 1, &guests).wide(),
        kind("pedia-government-linking", 1, &guests).wide(),
        kind("pedia-building-linking", 1, &guests).wide(),
        kind("pedia-unit-linking", 1, &guests).wide(),
        kind("pedia-entry-memory", 1, &guests).wide(),
        KindDecl::new("pedia-good-index", 1),
        KindDecl::new("pedia-building-index", 1),
        KindDecl::new("pedia-icon-x", 1),
        KindDecl::new("pedia-icon-y", 1),
        KindDecl::new("pedia-window", 1),
    ];
    common::module("pedia_records", kinds, |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    })
}
