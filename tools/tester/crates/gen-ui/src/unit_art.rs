//! A unit type's animation's INI (scenario_unit_art_path, civ3/game/unit_art_path.cpp), which the
//! city screen asks for the unit it builds (load_animation_of, civ3/ui/city_form.cpp: the order's
//! type, its owner's era, the global temp_str and the owner):
//!
//! - unit-art-scenario: the scenario, with three of the install's unit types (now and then a king or
//!   a flag unit, abilities 0x1d and 0xd, which the editor gives any type) and its eras; the stdio
//!   world's local time, now and then a holiday's (8 January, 17 March, 31 October, 25 December) or
//!   a day near one; Text\PediaIcons.txt with the type's ANIMNAME_ entries, of the era, without it,
//!   both or neither, each with its folder's line; and now and then the holiday's INI, which the
//!   resolver finds (marks::interface_art::RESOLVE_MARK), else the icons' file;
//! - unit-art-type: one of those types;
//! - unit-art-unit: a unit of one of them (unit_animation_path's), of an owner whose people is the
//!   unit's or not (a captured unit's, _SLAVE's entries), now and then a great leader of a type that
//!   can be one, scientific or not (_SCI's), its type no army's (whose units' types its scientific
//!   test would look up on the map);
//! - unit-art-path: the buffer for the path (temp_str's 0x104 bytes).

use civ3_gen::args::{Kind, Val};
use civ3_gen_checks::real_biq;
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::{self, *};
use civ3_gen_rules::rules;
use civ3_gen_stubs::files_stubs::FS_NOW_LOCAL;
use civ3_gen_stubs::marks::interface_art::{RESOLVE_MAGIC, RESOLVE_MARK, RESOLVE_NAME, RESOLVE_PATH};
use civ3_gen_units::place as place_bytes;
use civ3_gen_world::cx::Cx;

use crate::interface_art::text_files;

// biq/unit_type.h: the record, its Civilopedia entry and its abilities.
const TYPES: usize = 3;
const TYPE_SIZE: usize = 0x138;
const TYPE_ENTRY: usize = 0x28;
const TYPE_ABILITIES: usize = 0x88;
const KING: u32 = 1 << 0x1d;
const FLAG_UNIT: u32 = 1 << 0xd;
const ARMY: u32 = 1 << 0x12;
const GREAT_LEADER: u32 = 1 << 0x13;
// biq/era.h: the record and its Civilopedia entry.
const ERA_SIZE: usize = 0x10C;
const ERA_ENTRY: usize = 0x44;
// unit.h's fields that the path reads, and player.h's people.
const UNIT_SIZE: i64 = 0x404;
const UNIT_OWNER: i64 = 0x34;
const UNIT_TYPE: i64 = 0x40;
const UNIT_LEADER_KIND: i64 = 0x1f4;
const PLAYER_SIZE: i64 = 0x20E4;
const PLAYER_RACE: i64 = 0x20;
// temp_str's size.
const PATH_SIZE: i64 = 0x104;
// Names the tester's file system has.
const ICONS_PATH: &[u8] = b"t\\icons.txt";
const INI_PATH: &[u8] = b"u\\holiday.ini";
// The holidays' (month, day), and days that miss them.
const HOLIDAYS: [(u16, u16); 4] = [(1, 8), (3, 17), (10, 31), (12, 25)];
const OTHER_DAYS: [(u16, u16); 6] = [(1, 9), (3, 8), (10, 25), (12, 31), (8, 31), (2, 8)];

struct Made {
    path: i64,
}

fn entry(data: &[u8]) -> Vec<u8> {
    data.split(|b| *b == 0).next().unwrap_or(&[]).to_vec()
}

fn world(cx: &mut Cx) -> R<()> {
    if cx.ctx.get::<Made>().is_some() {
        return Ok(());
    }
    let mut types = Vec::with_capacity(TYPES * TYPE_SIZE);
    for _ in 0..TYPES {
        let t = rules::unit_type(cx.rng, cx.lay, cx.st, Some(0))?;
        let mut t = t.get(0, t.len()).to_vec();
        let mut abilities = u32::from_le_bytes(t[TYPE_ABILITIES..TYPE_ABILITIES + 4].try_into().unwrap()) & !(KING | FLAG_UNIT | ARMY);
        if cx.rng.random() < 0.4 {
            abilities |= GREAT_LEADER;
        }
        if cx.rng.random() < 0.4 {
            abilities |= KING;
        }
        if cx.rng.random() < 0.3 {
            abilities |= FLAG_UNIT;
        }
        t[TYPE_ABILITIES..TYPE_ABILITIES + 4].copy_from_slice(&abilities.to_le_bytes());
        types.extend_from_slice(&t);
    }
    let types_at = place_bytes(cx, &types)?;
    cx.st.write32(cx.places["scenario_unit_types"], types_at);
    let records = real_biq::first_file_records("ERAS");
    let mut eras = Vec::with_capacity(4 * ERA_SIZE);
    for k in 0..4 {
        // The record as the reader leaves it: none of its length unread (0), then the file's bytes.
        let mut record = vec![0; 4];
        record.extend_from_slice(records.get(k).map_or(&b"Ancient Times"[..], |r| &r[..]));
        record.resize(ERA_SIZE, 0);
        eras.extend_from_slice(&record);
    }
    let eras_at = place_bytes(cx, &eras)?;
    cx.st.write32(cx.places["scenario_eras"], eras_at);
    // The local time: a holiday or a day near one, of a year the game is played in.
    let (month, day) = if cx.rng.random() < 0.5 { *cx.rng.choice_ref(&HOLIDAYS) } else { *cx.rng.choice_ref(&OTHER_DAYS) };
    let year = cx.rng.randrange(2003, 2030) as u16;
    let mut time = Vec::with_capacity(16);
    for v in [year, month, cx.rng.randrange_to(7) as u16, day, cx.rng.randrange_to(24) as u16, cx.rng.randrange_to(60) as u16,
        cx.rng.randrange_to(60) as u16, cx.rng.randrange_to(1000) as u16]
    {
        time.extend_from_slice(&v.to_le_bytes());
    }
    let fs = cx.world.as_deref().expect("the unit art needs the stdio world").fs;
    cx.st.write(fs + FS_NOW_LOCAL, &time);
    // The icons' entries of every type with the eras' and without them, each now and then missing.
    let mut icons = b"; the civilopedia's icons\r\n".to_vec();
    for k in 0..TYPES {
        let name = entry(&types[k * TYPE_SIZE + TYPE_ENTRY..k * TYPE_SIZE + TYPE_ENTRY + 32]);
        let folder: &[u8] = cx.rng.choice(&[&b"Warrior"[..], b"Settler", b""]);
        // The type's own entries, a scientific leader's (_SCI) and a captured unit's (_SLAVE), each of
        // the eras and without them; the variants' only for the unit's function.
        let variants: &[&[u8]] = if cx.ctx.function == "unit_animation_path" { &[b"", b"_SCI", b"_SLAVE"] } else { &[b""] };
        for variant in variants {
            let chance = if variant.is_empty() { 0.5 } else { 0.35 };
            for era in 0..4 {
                if cx.rng.random() < chance {
                    continue;
                }
                icons.extend_from_slice(b"#ANIMNAME_");
                icons.extend_from_slice(&name);
                icons.extend_from_slice(variant);
                icons.push(b'_');
                icons.extend_from_slice(&entry(&eras[era * ERA_SIZE + ERA_ENTRY..era * ERA_SIZE + ERA_ENTRY + 32]));
                icons.extend_from_slice(b"\r\n");
                icons.extend_from_slice(folder);
                icons.extend_from_slice(b"\r\n");
            }
            if cx.rng.random() < if variant.is_empty() { 0.6 } else { 0.4 } {
                icons.extend_from_slice(b"#ANIMNAME_");
                icons.extend_from_slice(&name);
                icons.extend_from_slice(variant);
                icons.extend_from_slice(b"\r\n");
                icons.extend_from_slice(folder);
                icons.extend_from_slice(b"\r\n");
            }
        }
    }
    let path = place(cx, PATH_SIZE)?;
    let icons_path = string(cx, ICONS_PATH)?;
    cx.st.write(RESOLVE_MARK, &d(RESOLVE_MAGIC));
    if cx.rng.random() < 0.5 {
        // The holiday's INI is there: the resolver gives its path for the path the function builds.
        let ini = string(cx, INI_PATH)?;
        cx.st.write(RESOLVE_NAME, &d(path));
        cx.st.write(RESOLVE_PATH, &d(ini));
        text_files(cx, &[(ICONS_PATH, &icons), (INI_PATH, b"[Animations]\r\n")])?;
    } else {
        cx.st.write(RESOLVE_NAME, &d(cx.places["str_pedia_icons"]));
        cx.st.write(RESOLVE_PATH, &d(icons_path));
        text_files(cx, &[(ICONS_PATH, &icons)])?;
    }
    cx.ctx.set(Made { path });
    Ok(())
}

fn value(cx: &mut Cx, base: &str, _edge: Option<usize>) -> R<Val> {
    world(cx)?;
    let path = cx.ctx.get::<Made>().expect("the world is made").path;
    match base {
        "unit-art-scenario" => int(cx.places["scenario"]),
        "unit-art-type" => int(cx.rng.randrange_to(TYPES as i64)),
        "unit-art-unit" => {
            let unit = place(cx, UNIT_SIZE)?;
            let owner = cx.rng.randrange_to(32);
            let race = cx.rng.randrange_to(31);
            // Its owner's people: the unit's, or another's for a captured unit.
            let owner_race = if cx.rng.random() < 0.6 { race } else { (race + 1 + cx.rng.randrange_to(30)) % 31 };
            cx.st.write(cx.places["players"] + PLAYER_SIZE * owner + PLAYER_RACE, &d(owner_race));
            cx.st.write(unit + UNIT_OWNER, &words(&[owner, race]));
            cx.st.write(unit + UNIT_TYPE, &d(cx.rng.randrange_to(TYPES as i64)));
            let leader = *cx.rng.choice_ref(&[0, 0, 1, 2, 3]);
            cx.st.write(unit + UNIT_LEADER_KIND, &d(leader));
            int(unit)
        }
        "unit-art-path" => int(path),
        _ => unreachable!(),
    }
}

pub fn module() -> Module {
    common::module(
        "unit_art",
        vec![
            KindDecl::new("unit-art-scenario", 1).files(),
            KindDecl::new("unit-art-type", 1).files(),
            KindDecl::new("unit-art-unit", 1).files(),
            KindDecl::new("unit-art-path", 1).files(),
        ],
        |cx, k: &Kind, edge| value(cx, k.base, edge),
    )
}
