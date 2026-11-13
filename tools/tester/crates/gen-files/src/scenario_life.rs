//! The game's global object's life (civ3/game/scenario_life.cpp): the scenario at its global,
//! the BIQ data with the game's fields, the battle and the map after it.
//!
//! Its constructors run once, from its static constructor, before WinMain: on the loader's zeros
//! of the object (the image's uninitialised data), and each part where the object has it
//! (scenario_construct's and map_construct's only callers pass the static object's own parts). So
//! the kinds of the construction are the object's parts at its global, zeroed:
//!
//! - life-static: the whole object so, a global's kind (its first dword, 0);
//! - life-object:<part>: the part's address (`scenario`, `version`, `fighter`, `map`);
//! - life-job and life-job-index: a worker job's record of the map, built first for no job (-1),
//!   on the zeros, then for its index, on what the first build left (map_base_construct's two
//!   loops, 0x005f3ac4 and 0x005f3b62);
//! - life-empty: the empty string (globals::ansi_empty), the one title the base's constructor
//!   gives VER# (0x00593fc2).
//!
//! - unit-art-palettes and diplomacy-tables: the units' art and the diplomacy form as a scenario's
//!   art finds them, their palettes and tables none or a load's before.
//!
//! The destructor runs once, at the game's exit (life-ending): its RULE's two arrays and GAME's
//! two of the playable civilizations, which the loads allocate (null, or of a count), and the
//! map's landmasses' list, which a map's load fills: no slots, or some, each with a landmass
//! (its list item, whose vtable's slot 0 is its scalar deleting destructor, a callback) or free.
//! The parts its stubs stand for (the renderer's and the map's base's destructors, and the BIQ
//! data's reset) read nothing of it here.
//!
//! The loads' kinds (load-scenario, load-path, load-folder, load-civilizations, advisors-load)
//! are what a scenario's load and its art's read find (civ3/game/scenario_load.cpp).
//!
//! The run's kinds (life-advisors, life-main-screen, life-improvement-art, life-unit-icons,
//! life-quick-start) are what the end of a game leaves for the interface's art to free.

use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::{GenError, M32};
use civ3_gen::state::{State, Where};
use civ3_gen_checks::ranges;
use civ3_gen_core::registry::{KindDecl, Loop, Module};
use civ3_gen_rules::sections::{array, random_array};
use civ3_gen_stubs::consts::{TEXT_LEFT, TEXT_LINES, TEXT_LINE_AT};
use civ3_gen_stubs::marks::hall_of_fame::HOF_IMAGE;
use civ3_gen_stubs::marks::scenario_life::{PALETTE, PALETTE_MARK, PALETTE_MARK_AT};
use civ3_gen_world::cx::Cx;

// The object's parts, by their offsets (civ3/include/civ3/game/scenario.h).
const VERSION: i64 = 0x8cc;
const VERSION_SIZE: i64 = 0x2d4;
const GAME: i64 = 0xbc8;
const RULES: i64 = 0x3cdc;
const FIGHTER: i64 = 0x3e40;
const FIGHTER_SIZE: i64 = 0x24;
const MAP: i64 = 0x3e64;
// The map as far as its constructors touch it: to its renderer's first dword
// (MapLayout::renderer), whose constructor is a stub.
const MAP_SIZE: i64 = 0x238;
const OBJECT_SIZE: i64 = MAP + MAP_SIZE;

// The map's worker jobs' records (MapLayout::jobs) and its landmasses' list (::landmasses).
const JOBS: i64 = 0x44;
const JOB_SIZE: i64 = 0x14;
const JOB_COUNT: i64 = 13;
const LANDMASSES: i64 = 0x218;
// The list's slots, free head, free count, last and capacity (IdListLayout).
const SLOTS: i64 = 0x4;
const FREE_HEAD: i64 = 0x8;
const FREE_COUNT: i64 = 0xc;
const LAST: i64 = 0x10;
const CAPACITY: i64 = 0x14;
// A landmass (ContinentLayout) and its list item, whose address a slot holds.
const LANDMASS_SIZE: i64 = 0x28;
const LANDMASS_ITEM: i64 = 0x1c;

// RULE's arrays (spaceship_parts, culture_level_names) and their counts, and GAME's
// (playable_civs, civ_alliances) and theirs.
const RULES_ARRAYS: [(i64, i64, i64); 2] = [(0x68, 0xc4, 4), (0x110, 0x118, 0x40)];
const GAME_ARRAYS: [(i64, i64); 2] = [(0x08, 4), (0x0c, 4)];
const GAME_COUNT: i64 = 0x10;

// The advisors' form's screens (AdvisorsFormLayout::screens); the main screen's scroll speed
// (MainScreenLayout::scroll_speed).
const SCREENS: i64 = 0x574;
const SCREEN_COUNT: i64 = 8;
const ADVISORS_SIZE: i64 = 0x3160 + 96 * 0x2c;
const SCROLL_SPEED: i64 = 0x4db8;
// The BIQ data, as far as the loads read it (ScenarioLayout, to the game's own fields); a RACE
// record (biq::CivilizationLayout).
const LOAD_SIZE: i64 = 0x3e30;
const RACE_SIZE: i64 = 0x974;
// A LEAD record (biq::LeaderLayout).
const LEADER_SIZE: i64 = 0x6c;

/// The swap's scenario's count of leaders, and its first place.
#[derive(Clone, Copy)]
struct SwapLeaders(i64);
#[derive(Clone, Copy)]
struct SwapPlace(i64);
// The citizens' art, through its specialists' sprites (civ3/include/civ3/ui/scenario_art.h).
const CITIZEN_ART_SIZE: i64 = 0x8070;

// Why the object's bytes are zeros, outside what the games' walks of the built object saw.
const ZEROS: &str = "the static constructor (0x004c8d70) builds the object on the loader's zeros, before WinMain";
// Why a job's record holds no job: its first build's (map_base_construct's first loop, 0x005f3ac4).
const NO_JOB: &str = "a worker job's record built for no job (-1), before its own index (0x005f3b62)";

// The advisors' sprites: their pictures (by advisor, era and mood) and backgrounds
// (AdvisorsForm::pictures, ::backgrounds), each as sprite_construct leaves it.
const PICTURES: i64 = 0x3160;
const BACKGROUNDS: i64 = 0x2538;
const SPRITE_SIZE: i64 = 0x2c;
// A form's surface (Form::surface_at).
const FORM_SURFACE: i64 = 0x274;

/// The job being built: its index of the 13, and whether this is its second build.
struct Job(i64, bool);

fn scenario(cx: &Cx) -> i64 {
    cx.places["scenario"]
}

fn part(name: &str) -> (i64, i64) {
    match name {
        "scenario" => (0, OBJECT_SIZE),
        "version" => (VERSION, VERSION_SIZE),
        "fighter" => (FIGHTER, FIGHTER_SIZE),
        "map" => (MAP, MAP_SIZE),
        _ => panic!("life-object:{name}: no such part of the scenario"),
    }
}

fn d(v: i64) -> [u8; 4] {
    crate::d(v)
}

/// The arrays of RULE and GAME that the loads allocate, at the object's `obj`: none, or a few.
fn arrays(cx: &mut Cx, obj: i64) -> Result<(), GenError> {
    for (ptr, cnt, elem) in RULES_ARRAYS {
        let n = cx.rng.randrange_to(4);
        let a = if n != 0 || cx.rng.random() < 0.5 { array(cx.rng, cx.lay, cx.st, n, elem, false)? } else { 0 };
        cx.st.write32(obj + RULES + ptr, a);
        cx.st.write32(obj + RULES + cnt, n);
    }
    let n = cx.rng.randrange_to(4);
    for (ptr, elem) in GAME_ARRAYS {
        let a = if n != 0 || cx.rng.random() < 0.5 { random_array(cx.rng, cx.lay, cx.st, n, elem)? } else { 0 };
        cx.st.write32(obj + GAME + ptr, a);
    }
    cx.st.write32(obj + GAME + GAME_COUNT, n);
    Ok(())
}

/// The map's landmasses' list as a load leaves it: no slots, or `capacity` of them, the first
/// `used` with a landmass each and the others empty. Its slots past the last are on no free
/// chain (next -1, no item) and its free head is -1: the list's reset (0x0056bc60), growth
/// (0x004c22c0) and append (0x005dc000, map_add_continent's) leave them so, and nothing frees a
/// landmass's slot (the clears, map_finish_continents 0x005d8dc0 and the sorted one at
/// 0x005d8ea0, reset the whole list).
fn landmasses(cx: &mut Cx, list: i64, edge: Option<usize>) -> Result<(), GenError> {
    let capacity = match edge {
        Some(e) => [0, 1, 4][e % 3],
        None => cx.rng.randrange_to(6),
    };
    if capacity == 0 {
        cx.st.write32(list + SLOTS, 0);
        cx.st.write32(list + CAPACITY, 0);
        cx.st.write32(list + FREE_HEAD, -1);
        cx.st.write32(list + FREE_COUNT, 0);
        cx.st.write32(list + LAST, -1);
        return Ok(());
    }
    let used = cx.rng.randrange(0, capacity + 1);
    let slots = cx.lay.place(cx.rng, 8 * capacity, 0)?;
    let vtable = cx.lay.place(cx.rng, 4, 0)?;
    cx.st.write32(vtable, cx.guests["thiscall1"].entry());
    for i in 0..capacity {
        let item = if i < used {
            let landmass = cx.lay.place(cx.rng, LANDMASS_SIZE, 0)?;
            cx.st.write32(landmass + LANDMASS_ITEM, vtable);
            landmass + LANDMASS_ITEM
        } else {
            0
        };
        cx.st.write(slots + 8 * i, &[d(-1), d(item)].concat());
    }
    cx.st.write32(list + SLOTS, slots);
    cx.st.write32(list + CAPACITY, capacity);
    cx.st.write32(list + FREE_HEAD, -1);
    cx.st.write32(list + FREE_COUNT, 0);
    cx.st.write32(list + LAST, used - 1);
    Ok(())
}

fn object_zeros(st: &mut State, at: i64, size: i64) {
    st.write_zeros(at, size);
    ranges::reached(st, Where::Address(at), ZEROS, size);
}

fn value(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> Result<Val, GenError> {
    let param = k.text.split_once(':').map_or("", |p| p.1);
    let s = scenario(cx);
    Ok(Val::Int(match k.base {
        "life-static" => {
            object_zeros(cx.st, s, OBJECT_SIZE);
            ranges::reached(cx.st, Where::Name("g:scenario".into()), ZEROS, 4);
            0
        }
        "life-object" => {
            let (at, size) = part(param);
            object_zeros(cx.st, s + at, size);
            s + at
        }
        "life-job" => {
            let (i, second) = match edge {
                Some(e) => ((e as i64) % JOB_COUNT, e as i64 >= JOB_COUNT),
                None => (cx.rng.randrange_to(JOB_COUNT), cx.rng.random() < 0.5),
            };
            let at = s + MAP + JOBS + JOB_SIZE * i;
            if second {
                // What the first build left: nothing added, removed or needed, no job, no terrain.
                cx.st.write(at, &[d(0), d(0), d(0), d(-1), d(-1)].concat());
                ranges::reached(cx.st, Where::Address(at), NO_JOB, JOB_SIZE);
            } else {
                object_zeros(cx.st, at, JOB_SIZE);
            }
            cx.ctx.set(Job(i, second));
            at
        }
        "life-job-index" => match cx.ctx.get::<Job>() {
            Some(Job(i, true)) => *i,
            _ => -1,
        },
        "life-empty" => cx.places["ansi_empty"],
        "life-ending" => {
            let obj = cx.lay.place(cx.rng, OBJECT_SIZE, 0)?;
            arrays(cx, obj)?;
            landmasses(cx, obj + MAP + LANDMASSES, edge)?;
            // The BIQ data's bytes (biq_size, 0x124), which the BIQ file's write sets as it writes
            // the data (scenario_write_file, 0x00597070), 0 before any.
            let any = cx.rng.randrange(0, 0x100000);
            let size = cx.rng.choice(&[0, 0x2a000, 0x7d3c4, any]);
            cx.st.write32(obj + 0x124, size);
            obj
        }
        "life-run" => {
            // The scenario as WinMain's run finds it: built, and the explosions' palette that its
            // start-up loads (explosion_palette_load, 0x0054b9a0): a block, or none where the
            // file could not be read (marks::scenario_life, which the start-up's stub loads).
            object_zeros(cx.st, s, OBJECT_SIZE);
            let palette = if edge == Some(0) || edge.is_none() && cx.rng.random() < 0.2 {
                0
            } else {
                cx.lay.place(cx.rng, 0x300, 0)?
            };
            cx.st.write32(PALETTE, palette);
            cx.st.write32(PALETTE_MARK_AT, PALETTE_MARK);
            s
        }
        "life-quick-start" => {
            // The preferences' QuickStart, which WinMain reads with a default of 0 and passes on
            // as it is (0x0056c237): 0 where the file has none.
            match edge {
                Some(e) => [0, 1, 2][e],
                None => cx.rng.choice(&[0, 0, 1, 2]),
            }
        }
        "life-advisors" => {
            // The advisors' form, its six screens and two empty places (none before a screen is
            // first shown): each a window with its vtable, whose slot 0x180 frees its rows and
            // sprites (a callback).
            let form = cx.lay.place(cx.rng, ADVISORS_SIZE, 0)?;
            // A form as the engine's tests make one (engine-form): its vtable and its surface's,
            // and nothing else, which window_reset, the tail call, resets.
            cx.st.write_zeros(form, ADVISORS_SIZE);
            cx.st.write32(form, cx.places["form_vtable"]);
            cx.st.write32(form + FORM_SURFACE, cx.places["form_surface_vtable"]);
            // Never loaded, as in a game whose advisors were not opened (the `exit` session's):
            // their vtable and nothing else, so that sprite_release has nothing to free. Its own
            // tests have the loaded ones.
            let vtable = cx.places["sprite_vtable"];
            for (at, n) in [(PICTURES, 96), (BACKGROUNDS, 10)] {
                for i in 0..n {
                    let sprite = form + at + SPRITE_SIZE * i;
                    cx.st.write_zeros(sprite, SPRITE_SIZE);
                    cx.st.write32(sprite, vtable);
                }
            }
            let vtable = cx.lay.place(cx.rng, 0x184, 0)?;
            cx.st.write32(vtable + 0x180, cx.guests["thiscall0"].entry());
            for i in 0..SCREEN_COUNT {
                let screen = if i < 6 && (edge == Some(1) || edge.is_none() && cx.rng.random() < 0.8) {
                    let w = cx.lay.place(cx.rng, 4, 0)?;
                    cx.st.write32(w, vtable);
                    w
                } else {
                    0
                };
                cx.st.write32(form + SCREENS + 4 * i, screen);
            }
            form
        }
        "life-main-screen" => {
            // The scroll speed, 0 to 2, which + and - step (C3X's scroll_speed).
            let screen = cx.lay.place(cx.rng, SCROLL_SPEED + 4, 0)?;
            let speed = match edge {
                Some(e) => e as i64,
                None => cx.rng.randrange_to(3),
            };
            cx.st.write32(screen + SCROLL_SPEED, speed);
            screen
        }
        "life-improvement-art" => {
            // The improvements' art, which the interface's art makes with new[] of 0x40-byte
            // entries, a count before them, or none (before it is made, and after it is freed).
            // improvement_art_free's one call (0x004c91e0) comes right after interface_art_free's
            // (0x004c91db), which frees it and clears the global (0x0054ba97): none.
            if cx.ctx.function == "improvement_art_free" || edge == Some(0) || edge.is_none() && cx.rng.random() < 0.2 {
                0
            } else {
                let n = cx.rng.randrange(1, 4);
                let a = cx.lay.place(cx.rng, 4 + 0x40 * n, 0)?;
                cx.st.write32(a, n);
                // Each entry as the load leaves it (civ3/include/civ3/ui/interface_art.h), which its
                // destructor frees: single, by era or by culture group, its arrays of small and large
                // pictures' names of five (the culture groups', more than the scenario's four eras,
                // which are set where nothing else did), each name none or a block of the heap.
                let eras = cx.places["scenario_era_count"];
                if cx.st.read_written(eras, 4).is_none() {
                    cx.st.write32(eras, 4);
                }
                for k in 0..n {
                    let entry = a + 4 + 0x40 * k;
                    cx.st.write32(entry, cx.rng.randrange_to(3));
                    for array_at in [0x38, 0x3C] {
                        let mut names = Vec::new();
                        for _ in 0..5 {
                            let name = if cx.rng.random() < 0.3 { 0 } else { cx.lay.place(cx.rng, 0x10, 0)? };
                            names.push(name);
                        }
                        let array = cx.lay.place(cx.rng, 0x14, 0)?;
                        for (j, name) in names.iter().enumerate() {
                            cx.st.write32(array + 4 * j as i64, *name);
                        }
                        cx.st.write32(entry + array_at, array);
                    }
                }
                a + 4
            }
        }
        "life-unit-icons" => {
            // The units' icons, an object with a vtable whose slot 0 is its vector deleting
            // destructor, or none.
            if edge == Some(0) || edge.is_none() && cx.rng.random() < 0.2 {
                0
            } else {
                let vtable = cx.lay.place(cx.rng, 4, 0)?;
                cx.st.write32(vtable, cx.guests["thiscall1"].entry());
                let icons = cx.lay.place(cx.rng, 4, 0)?;
                cx.st.write32(icons, vtable);
                icons
            }
        }
        "load-scenario" => {
            // The scenario as the loads find it (civ3/game/scenario_load.cpp): the default rules it
            // has and loaded last (none, conquests.biq's or civ3F.bix's), whether the last load
            // succeeded, a rules file of its own or none, whether a folder change or a saved game's
            // record is under way, and FLAV's object or none (before the first set-up), whose
            // vtable's slot 0 is its deleting destructor. Its loads, writes and folders are stubs.
            object_zeros(cx.st, s, LOAD_SIZE);
            let kind = cx.rng.randrange_to(3);
            let last = if cx.rng.random() < 0.7 { kind } else { cx.rng.randrange_to(3) };
            cx.st.write_le(s + 0x1c, kind, 1);
            cx.st.write_le(s + 0x1d, last, 1);
            cx.st.write_le(s + 0x1e, cx.rng.randrange_to(2), 1);
            if cx.rng.random() < 0.2 {
                cx.st.write(s + 0x1f, b"Rules.biq\0");
            }
            cx.st.write_le(s + 0x330, cx.rng.randrange_to(2), 1);
            cx.st.write_le(s + 0x332, cx.rng.randrange_to(2), 1);
            let flavors = if cx.rng.random() < 0.2 {
                0
            } else {
                let vtable = cx.lay.place(cx.rng, 4, 0)?;
                cx.st.write32(vtable, cx.guests["thiscall1"].entry());
                let f = cx.lay.place(cx.rng, 0x1c, 0)?;
                cx.st.write32(f, vtable);
                f
            };
            cx.st.write32(s + 0x3e2c, flavors);
            s
        }
        "load-path" | "load-folder" => {
            // A scenario's path, as the loads' callers pass it, or none or the empty one (which has
            // the scenario screen choose); a folder, mostly none (the saved games' loads pass one).
            let r = match edge {
                Some(e) => e,
                None => cx.rng.randrange_to(3) as usize,
            };
            match (k.base, r) {
                (_, 0) => 0,
                ("load-path", 1) => crate::string(cx.rng, cx.lay, cx.st, b"")?,
                _ => crate::string(cx.rng, cx.lay, cx.st, b"Scenarios\\Test.biq")?,
            }
        }
        "load-civilizations" => {
            // RACE records of a scenario, as far as the main screen's leaders read them: their
            // Civilopedia key (0x54).
            let a = cx.lay.place(cx.rng, RACE_SIZE * 4, 0)?;
            for i in 0..4 {
                cx.st.write_zeros(a + RACE_SIZE * i, RACE_SIZE);
                cx.st.write(a + RACE_SIZE * i + 0x54, format!("RACE_{i}\0").as_bytes());
            }
            // Text\PediaIcons.txt's entries as the global text reader's stub reads them
            // (consts::TEXT_LINES): an entry's two lines, its key's and its picture's, for each
            // civilization's.
            let lines: Vec<u8> = (0..4).flat_map(|i| format!("#RACE_{i}\0art\\Leaders\\L{i}.pcx\0").into_bytes()).collect();
            let at = cx.lay.place(cx.rng, lines.len() as i64, 0)?;
            cx.st.write(at, &lines);
            cx.st.write32(TEXT_LINES, at);
            cx.st.write32(TEXT_LEFT, 8);
            let line = cx.lay.place(cx.rng, 0x200, 0)?;
            cx.st.write(line, &[0]);
            cx.st.write32(TEXT_LINE_AT, line);
            a
        }
        "citizen-art" | "advisors-art" => {
            // The citizens' or the advisors' art as their loaders find it: the paths they read last
            // none, or now and then the file's, which the scenario's resolve (a stub) answers with
            // its name, so that the loader reads nothing again (civ3/ui/scenario_art.cpp).
            let (size, kept): (i64, &[(i64, &[u8])]) = if k.base == "citizen-art" {
                (CITIZEN_ART_SIZE, &[(0xe3c, b"art\\smallHeads\\popHeads.pcx"), (0xf40, b"text\\labels.txt")])
            } else {
                (ADVISORS_SIZE, &[(0x11c4, b"art\\Advisors\\domestic.pcx"), (0x2204, b"art\\smallheads\\advisor_tab.pcx"), (0x240c, b"text\\labels.txt")])
            };
            // In the region of wide kinds: the citizens' art is larger than the data region holds.
            let end = cx.lay.wide_end.expect("a wide kind");
            let a = cx.lay.first_fit(civ3_gen::harness::BIG, end, size, 0).ok_or_else(|| GenError::NoRoom(format!("no room for {size:#x} bytes")))?;
            cx.lay.push_span((a, a + size));
            cx.st.write_zeros(a, size);
            for (at, name) in kept {
                if cx.rng.random() < 0.3 {
                    cx.st.write(a + at, name);
                }
            }
            // The image that a read gives the surface (marks::hall_of_fame::HOF_IMAGE), whose
            // vtable has its width and height at 0xd8 and 0xdc, which the advisors' backgrounds
            // are copied by.
            if k.base == "advisors-art" {
                let vt = cx.lay.place(cx.rng, 0xe0, 0)?;
                cx.st.write32(vt + 0xd8, cx.guests["surface_width"].entry());
                cx.st.write32(vt + 0xdc, cx.guests["surface_height"].entry());
                let image = cx.lay.place(cx.rng, 0x10, 0)?;
                cx.st.write32(image, vt);
                cx.st.write32(HOF_IMAGE, image);
            }
            a
        }
        "unit-art-palettes" => {
            // The units' art (0x90 bytes) as the load of its palettes finds it: each of its 32 palettes
            // none (the constructor's) or one a load before made (palette_construct's: its vtable, no jgl
            // palette); and no image for the reads' surface (HOF_IMAGE), which the palettes' reads do
            // not take.
            cx.ctx.allocations_hold = true;
            let a = cx.lay.place(cx.rng, 0x90, 0)?;
            cx.st.write_zeros(a, 0x90);
            for k in 0..32 {
                if cx.rng.random() < 0.5 {
                    let p = cx.lay.place(cx.rng, 0x58, 0)?;
                    cx.st.write_zeros(p, 0x58);
                    cx.st.write32(p, cx.places["palette_vtable"]);
                    cx.st.write32(a + 4 + 4 * k, p);
                }
            }
            cx.st.write32(HOF_IMAGE, 0);
            a
        }
        "diplomacy-tables" => {
            // The diplomacy form (0x13c4 bytes, as far as its tables' load reads it) as its constructor
            // left it or a load before: each of its three tables (0x13b4, 0x13b8, 0x13c0) none or a
            // block of the heap.
            cx.ctx.allocations_hold = true;
            let a = cx.lay.place(cx.rng, 0x13C4, 0)?;
            cx.st.write_zeros(a, 0x13C4);
            for at in [0x13B4, 0x13B8, 0x13C0] {
                if cx.rng.random() < 0.5 {
                    let b = cx.lay.place(cx.rng, 0x20, 0)?;
                    cx.st.write32(a + at, b);
                }
            }
            a
        }
        "swap-scenario" => {
            // The scenario as the load sequence's moves of the first human player and a new game's
            // cut of the leaders find it: a few LEAD records (new[]'s block, its count before it,
            // their lists none), its first human one, the playable civilizations' count (none, or
            // fewer than the leaders) and the RACE records', and the map's objects of a player
            // (owner type 3) or of another kind, their owners among the leaders.
            // The cut's resize allocates its array unchecked.
            cx.ctx.allocations_hold = true;
            object_zeros(cx.st, s, LOAD_SIZE);
            // The swaps' caller swaps only from a first human player past the first, of two
            // leaders or more.
            let swap = cx.ctx.function == "scenario_swap_players";
            let leaders = cx.rng.randrange(if swap { 2 } else { 1 }, 9);
            let block = cx.lay.place(cx.rng, 4 + LEADER_SIZE * leaders, 0)?;
            cx.st.write_zeros(block, 4 + LEADER_SIZE * leaders);
            cx.st.write32(block, leaders);
            cx.st.write32(s + 0x3cd4, block + 4);
            cx.st.write32(s + 0x8a4, leaders);
            let human = if swap {
                cx.rng.randrange(1, leaders)
            } else if cx.rng.random() < 0.1 {
                M32
            } else {
                cx.rng.randrange_to(leaders)
            };
            // The default rules it has and loaded last, and whether the last load succeeded, which
            // the cut's write of the BIQ file asks.
            let kind = cx.rng.randrange_to(3);
            cx.st.write_le(s + 0x1c, kind, 1);
            cx.st.write_le(s + 0x1d, if cx.rng.random() < 0.7 { kind } else { cx.rng.randrange_to(3) }, 1);
            cx.st.write_le(s + 0x1e, cx.rng.randrange_to(2), 1);
            cx.st.write32(s + 0x86c, human);
            cx.ctx.set(SwapLeaders(leaders));
            cx.ctx.set(SwapPlace(human.min(leaders - 1)));
            let playable = if cx.rng.random() < 0.3 { 0 } else { cx.rng.randrange(1, leaders + 1) };
            cx.st.write32(s + 0xbd8, playable);
            cx.st.write32(s + 0x8ac, cx.rng.randrange(1, 33));
            // The owner types the scenarios' records have: a player's (3) or the record's other.
            let objects: [(i64, i64, i64, i64, i64, &[i64]); 4] = [
                (0x8b0, 0x3e14, 0x10, 0, 4, &[3, 3, 0]),
                (0x87c, 0xbac, 0x48, 0x1c, 0x2c, &[3, 3, 2]),
                (0x8c0, 0x3e24, 0x7c, 0x20, 0x28, &[3, 3, 1, 2]),
                (0x884, 0xbb0, 0x14, 0, 4, &[3, 3, 2]),
            ];
            for (count, array, size, kind, owner, types) in objects {
                let n = cx.rng.randrange_to(5);
                let a = cx.lay.place(cx.rng, (size * n).max(4), 0)?;
                cx.st.write_zeros(a, (size * n).max(4));
                for i in 0..n {
                    cx.st.write32(a + size * i + kind, cx.rng.choice(types));
                    cx.st.write32(a + size * i + owner, cx.rng.randrange_to(leaders));
                }
                cx.st.write32(s + count, n);
                cx.st.write32(s + array, a);
            }
            s
        }
        "swap-player" => {
            // The load sequence's swaps (biq::load_sequence, civ3/game/biq/scenario_file.cpp): a
            // place from the first human player's down to 1 (`a`), and the one before it (`b`).
            let SwapLeaders(n) = *cx.ctx.get::<SwapLeaders>().expect("a swap-scenario before it");
            let human = cx.ctx.get::<SwapPlace>().expect("a swap-scenario before it").0;
            if param == "b" {
                cx.ctx.get::<SwapPlace>().expect("the first place before it").0 - 1
            } else {
                let a = cx.rng.randrange(1, human.max(1) + 1).min(n - 1);
                cx.ctx.set(SwapPlace(a));
                a
            }
        }
        "advisors-load" => {
            // The advisors' form as the load's art finds it: its screens, none before a screen is
            // first shown, each a window whose vtable's slot 0x188 loads its own art (a callback).
            let end = cx.lay.wide_end.expect("a wide kind");
            let form = cx.lay.first_fit(civ3_gen::harness::BIG, end, ADVISORS_SIZE, 0).ok_or_else(|| GenError::NoRoom("the advisors' form".into()))?;
            cx.lay.push_span((form, form + ADVISORS_SIZE));
            cx.st.write_zeros(form, ADVISORS_SIZE);
            let vt = cx.lay.place(cx.rng, 0xe0, 0)?;
            cx.st.write32(vt + 0xd8, cx.guests["surface_width"].entry());
            cx.st.write32(vt + 0xdc, cx.guests["surface_height"].entry());
            let image = cx.lay.place(cx.rng, 0x10, 0)?;
            cx.st.write32(image, vt);
            cx.st.write32(HOF_IMAGE, image);
            let vtable = cx.lay.place(cx.rng, 0x18c, 0)?;
            cx.st.write32(vtable + 0x188, cx.guests["thiscall0"].entry());
            for i in 0..SCREEN_COUNT {
                let screen = if i < 6 && (edge == Some(1) || edge.is_none() && cx.rng.random() < 0.8) {
                    let w = cx.lay.place(cx.rng, 4, 0)?;
                    cx.st.write32(w, vtable);
                    w
                } else {
                    0
                };
                cx.st.write32(form + SCREENS + 4 * i, screen);
            }
            form
        }
        _ => unreachable!("{}", k.base),
    }))
}

pub fn module() -> Module {
    Module {
        name: "scenario_life",
        kinds: vec![
            KindDecl::new("life-static", 1),
            KindDecl::new("life-object", 1).param(),
            KindDecl::new("life-job", 2 * JOB_COUNT),
            KindDecl::new("life-job-index", 1),
            KindDecl::new("life-empty", 1),
            KindDecl::new("life-ending", 3).guests(&[("thiscall1", None)]),
            KindDecl::new("life-run", 2),
            KindDecl::new("life-quick-start", 3),
            KindDecl::new("life-advisors", 2).guests(&[("thiscall0", None)]),
            KindDecl::new("life-main-screen", 3),
            KindDecl::new("life-improvement-art", 2),
            KindDecl::new("life-unit-icons", 2).guests(&[("thiscall1", None)]),
            KindDecl::new("load-scenario", 1).guests(&[("thiscall1", None)]),
            KindDecl::new("load-path", 3),
            KindDecl::new("load-folder", 2),
            KindDecl::new("load-civilizations", 1),
            KindDecl::new("advisors-load", 2).wide().guests(&[("surface_height", None), ("surface_width", None), ("thiscall0", None)]),
            KindDecl::new("swap-scenario", 1),
            KindDecl::new("unit-art-palettes", 1),
            KindDecl::new("diplomacy-tables", 1),
            KindDecl::new("swap-player", 1).param(),
            KindDecl::new("citizen-art", 1).wide(),
            KindDecl::new("advisors-art", 1).wide().guests(&[("surface_height", None), ("surface_width", None)]),
        ],
        looping: Some(Loop::First(&[])),
        value: Some(value),
        ..Module::default()
    }
}
