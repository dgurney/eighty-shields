//! The art and texts the interface loads at the start and after a scenario loads
//! (civ3/ui/interface_art.cpp). Each picture loader resolves a picture's name (scenario_resolve's stub
//! gives the name back), reads the picture again only where that path differs, case aside, from the one
//! it kept, and cuts its sprites from what pcx_read's stub reads (marks::hall_of_fame::HOF_IMAGE, of a
//! size from ART_SIZE, as front_end's title art).
//!
//! - art-loaded:<what>: a path a loader keeps of the picture it read last, 0x104 bytes: none yet (the
//!   zeros the start leaves), the path the scenario resolves the picture's name to (the name), or a
//!   scenario's own path of it; the cities' and their walls' (city-art,
//!   city-walls), which the five culture groups' pictures take turns in, none yet or the last group's,
//!   which each load leaves there. Its first in a state also gives the picture that pcx_read reads.
//! - art-shade-tables: the explosions' shade tables, none yet at the start (startup_load_art's) and
//!   those the start made after (interface_load_art's).
//! - art-map-renderer: the map's renderer (map_grid_object, a global object), its slot 0x120 that loads its
//!   images a callback.
//! - art-unit-icons: the units' icons, none yet or those a load before made: a count before them, the
//!   first sprite's vtable's deleting destructor (slot 0) a callback; and the picture pcx_read reads.
//! - art-unit-type-count: the scenario's unit types, as many as a real scenario file has.
//! - art-improvement: a building's art record as the vector constructor leaves it.
//! - art-improvement-kind, art-improvement-number: what the load's calls of the record's set-up pass.
//! - art-improvement-memory: the record's bytes before its constructor.
//! - art-pedia-icons: no file (0), which the buildings' art's load's only caller passes; and the world
//!   the load reads: the scenario's buildings, their Civilopedia keys, and Text\PediaIcons.txt in the
//!   stdio world, with an entry of each kind for some keys, the others missing.
//! - art-improvements: the buildings' art the last load made, or none yet.
//! - popup-style-backgrounds: the controls' three styles' background surfaces, as surface_init makes them.
//! - popup-made-surface: a frame's centre surface, as surface_init makes it.
//! - popup-style-pieces: the styles' frames' first pieces, whose jgl sprites give their palette.
//! - popup-title-surface, popup-title-window: a form's surface and window as its paint passes them to the
//!   popups' background hook (popup_paint_background).
//! - main-gui-art: the main screen's interface, with the paths of its pictures as art-loaded's, and
//!   Text\labels.txt in the stdio world, with each of its two sections or none.

use civ3_gen::args::{Kind, Val};
use civ3_gen::state::Sparse;
use civ3_gen_checks::real_biq;
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::{self, *};
use civ3_gen_engine::{drawing, engine_fonts};
use civ3_gen_files::hall_of_fame::free_stream;
use civ3_gen_files::saves::set_file;
use civ3_gen_stubs::consts::ART_SIZE;
use civ3_gen_stubs::files_stubs::{ATTR_NORMAL, FS_FAIL};
use civ3_gen_stubs::marks::hall_of_fame::HOF_IMAGE;
use civ3_gen_stubs::marks::interface_art::{RESOLVE_MAGIC, RESOLVE_MARK, RESOLVE_NAME, RESOLVE_PATH};
use civ3_gen_units::city_queries::CityQuery;
use civ3_gen_units::{place as place_bytes, place_sparse};
use civ3_gen_world::cx::Cx;

const PATH_SIZE: usize = 0x104;
const SPRITE_SIZE: i64 = 0x2C;
const RECORD_SIZE: i64 = 0x40;
const BUILDING_SIZE: usize = 0x110;
const BUILDING_KEY: usize = 0x64;
// The text files' key indexes (text_indexes, four of 0x124 bytes) and their counts.
const TEXT_INDEXES: i64 = 4;
const TEXT_INDEX_SIZE: i64 = 0x124;
const TEXT_INDEX_COUNT: i64 = 0x108;
// The main screen's interface (civ3/include/civ3/ui/main_screen.h), as far as its art's load writes it.
const GUI_SIZE: usize = 0x16C80;
const GUI_LABELS: usize = 0x1294;
const GUI_LOADED_LABELS: usize = 0x435C;

/// The names of the pictures whose paths art-loaded gives, by the global that holds the name (the
/// image's strings, which scenario_resolve's stub gives back).
const NAMES: &[(&str, &[u8])] = &[
    ("str_city_destroyed", b"art\\Cities\\destroy.pcx"),
    ("str_domestic_icons_aux", b"art\\Advisors\\domestic_icons_aux.pcx"),
    ("str_foreign_tabs", b"art\\Advisors\\foreignTAB.pcx"),
    ("str_more_civs_button", b"art\\Advisors\\MoreCivs_but.pcx"),
    ("str_movement_leds", b"art\\interface\\MovementLED.pcx"),
    // The controls', popups' and cursors' (civ3/ui/control_art.cpp).
    ("str_old_interface", b"Art\\oldinterface.pcx"),
    ("str_popup_borders", b"Art\\popupborders.pcx"),
    ("str_progress_bar", b"art\\ProgressBar.pcx"),
    ("str_air_and_harbour", b"art\\cities\\airAndHarb.pcx"),
    ("str_barracks_icon", b"art\\cities\\barracks.pcx"),
    ("str_exit_x", b"art\\city view\\city interface\\ExitX.pcx"),
    ("str_pulldown_arrows", b"Art\\pulldownArrows.pcx"),
    ("str_scroll", b"Art\\Scroll.PCX"),
    ("str_buttons_final", b"art\\buttonsFINAL.pcx"),
    ("str_exit_box_background", b"art\\exitBox-background.pcx"),
    ("str_exit_box_states", b"art\\exitBox-backgroundStates.pcx"),
    ("str_cursor_pcx", b"Art\\CURSOR.PCX"),
    // What city_icons_file points to.
    ("city-icons", b"art\\Cities\\city icons.pcx"),
    // The last culture group's, which each load of the cities leaves (civ3/ui/interface_art.cpp,
    // cities_load_art): the first group's own path never is there as a load starts.
    ("city-art", b"Art\\Cities\\rASIAN.pcx"),
    ("city-walls", b"Art\\Cities\\ASIANWALL.pcx"),
];

/// The main screen's interface's pictures (main_gui_load_art): where it keeps each path, and the name.
const GUI_NAMES: &[(usize, &[u8])] = &[
    (0x2F0C, b"art\\interface\\x_cycle button normal.pcx"),
    (0x3010, b"art\\interface\\x_cycle button rollover.pcx"),
    (0x3114, b"art\\interface\\x_cycle button select.pcx"),
    (0x3218, b"art\\interface\\x_cycle button alpha.pcx"),
    (0x331C, b"art\\interface\\nextturn states color.pcx"),
    (0x3420, b"art\\interface\\nextturn states alpha.pcx"),
    (0x3524, b"art\\interface\\GlobalWarming.pcx"),
    (0x3628, b"art\\interface\\box right color.pcx"),
    (0x372C, b"art\\interface\\box right alpha.pcx"),
    (0x3830, b"art\\interface\\box left color.pcx"),
    (0x3934, b"art\\interface\\box left alpha.pcx"),
    (0x3A38, b"art\\interface\\box trans color.pcx"),
    (0x3B3C, b"art\\interface\\box trans alpha.pcx"),
    (0x3C40, b"art\\interface\\menuButtons.pcx"),
    (0x3D44, b"art\\interface\\menuButtonsAlpha.pcx"),
    (0x3E48, b"art\\multiplayer\\x_playerlist arrow_alpha.pcx"),
    (0x3F4C, b"art\\multiplayer\\x_playerlist arrows rollover.pcx"),
    (0x4050, b"art\\multiplayer\\x_playerlist arrows select.pcx"),
    (0x4154, b"art\\multiplayer\\x_playerlist bar.pcx"),
    (0x4258, b"art\\multiplayer\\x_playerlist parts.pcx"),
    (0x4460, b"art\\interface\\NormButtons.pcx"),
    (0x4564, b"art\\interface\\ButtonAlpha.pcx"),
    (0x4668, b"art\\interface\\RollOverButtons.pcx"),
    (0x476C, b"art\\interface\\HighlightedButtons.pcx"),
];
const LABELS_PATH: &[u8] = b"text\\labels.txt";
// Where the resolver finds Text\PediaIcons.txt (marks::interface_art::RESOLVE_MARK).
const PEDIA_PATH: &[u8] = b"t\\icons.txt";
const LOAD_LABELS_PATH: &[u8] = b"t\\labels.txt";
// The buildings' keys: the game's, one more, and none (empty), each entry #ICON_ and the key.
const KEYS: [&[u8]; 4] = [b"BLDG_Palace", b"BLDG_Temple", b"BLDG_Wall", b""];

/// What the kinds of a state tell each other.
#[derive(Default)]
struct Keys {
    picture: bool,
    buildings: i64,
}

/// The picture that pcx_read's stub reads into a surface, a jgl surface whose width and height (slots
/// 0xd8 and 0xdc) are ART_SIZE's; once a state.
fn picture(cx: &mut Cx) -> R<()> {
    if cx.ctx.get_or_insert_with(Keys::default).picture {
        return Ok(());
    }
    cx.ctx.get_or_insert_with(Keys::default).picture = true;
    let image = table(cx, &[(0xD8, "art_size"), (0xDC, "art_size")])?;
    let mut bytes = d(image).to_vec();
    bytes.resize(0x40, 0);
    let at = place_bytes(cx, &bytes)?;
    cx.st.write(HOF_IMAGE, &d(at));
    cx.st.write(ART_SIZE, &d(cx.rng.choice(&[0, 22, 50, 100, 300])));
    Ok(())
}

/// A kept path, 0x104 bytes: none, `name` (found in the current folder, as the resolver's stub finds
/// it now), or a scenario's folder's (another path, which a load of another scenario kept).
fn loaded(cx: &mut Cx, name: &[u8], edge: Option<usize>, last_only: bool) -> Vec<u8> {
    let e = if last_only { edge_or_randrange(cx, edge, 2) * 2 } else { edge_or_randrange(cx, edge, 3) };
    let text: Vec<u8> = match e {
        0 => Vec::new(),
        1 => name.to_vec(),
        _ => [&b"Scenarios\\Mod\\"[..], name].concat(),
    };
    let mut bytes = text;
    bytes.resize(PATH_SIZE, 0);
    bytes
}

/// Text\PediaIcons.txt's entries for the keys: for each a kind (or none of the kinds), its number or
/// none, and its large then small pictures' lines (some none: '#' or empty), or no entry.
fn pedia_icons(cx: &mut Cx, keys: &[&[u8]]) -> Vec<u8> {
    let mut text = b"; the buildings' icons\r\n".to_vec();
    let mut seen: Vec<&[u8]> = Vec::new();
    for key in keys {
        if seen.contains(key) {
            continue;
        }
        seen.push(key);
        if cx.rng.random() < 0.15 {
            continue;
        }
        let (kind, n): (&[u8], i64) = *cx.rng.choice_ref(&[(&b"SINGLE"[..], 1), (b"ERA", 4), (b"CULTURE", 5), (b"OTHER", 0)]);
        text.extend_from_slice(b"#ICON_");
        text.extend_from_slice(key);
        text.extend_from_slice(b"\r\n");
        text.extend_from_slice(kind);
        text.extend_from_slice(b"\r\n");
        if cx.rng.random() < 0.5 {
            text.extend_from_slice(cx.rng.choice(&[&b"0"[..], b"3", b"12"]));
            text.extend_from_slice(b"\r\n");
        }
        for size in ["large", "small"] {
            for k in 0..n {
                let line: Vec<u8> = match cx.rng.randrange_to(8) {
                    0 => Vec::new(),
                    1 => b"#".to_vec(),
                    _ => format!("art\\civilopedia\\icons\\buildings\\{}{k}{size}.pcx", String::from_utf8_lossy(key)).into_bytes(),
                };
                text.extend_from_slice(&line);
                text.extend_from_slice(b"\r\n");
            }
        }
    }
    text
}

/// The stdio world's file at `path` holding `data`, on a free stream and handle, which the reader's open
/// takes: no failure of the stdio world's, as the game's files read whole.
pub fn text_file(cx: &mut Cx, path: &'static [u8], data: &[u8]) -> R<()> {
    text_files(cx, &[(path, data)])
}

/// The stdio world's files at their paths, each in a file of its own, as text_file makes one.
pub fn text_files(cx: &mut Cx, files: &[(&'static [u8], &[u8])]) -> R<()> {
    let w = cx.world.as_deref_mut().expect("a text file needs the stdio world");
    cx.st.write32(w.fs + FS_FAIL, 0);
    free_stream(cx.rng, cx.lay, cx.st, cx.places, w)?;
    let mut taken = Vec::new();
    for (path, data) in files {
        let i = (0..w.files.len())
            .find(|i| !taken.contains(i) && w.records[*i].2 >= data.len() as i64)
            .expect("a file of the world with room for the text");
        taken.push(i);
        set_file(cx.st, w, i, Some(data), Some(path), Some(ATTR_NORMAL));
    }
    // No key indexes: the reader seeks its keys line by line.
    if let Some(indexes) = cx.places.get("text_indexes").copied() {
        for k in 0..TEXT_INDEXES {
            cx.st.write(indexes + TEXT_INDEX_SIZE * k + TEXT_INDEX_COUNT, &d(0));
        }
    }
    Ok(())
}

/// Text\\labels.txt as the scenario's load's loaders read it (civ3/ui/scenario_art.cpp), the
/// game's own file, which always has their sections: the citizens' (`citizen`) or the advisors'
/// (`advisors`) with their lines, and a section of no interest before them. The global's value
/// is its name, which the resolver gives the file's place for.
fn labels(cx: &mut Cx, which: &str) -> R<i64> {
    let sections: &[(&[u8], usize)] = match which {
        "citizen" => &[(b"#CITIZEN_DESCRIPTIONS", 5), (b"#CITIZEN_UNHAPPY_REASONS", 9)],
        "advisors" => &[(b"#ADVISORS", 7), (b"#ADVISOR_MOODS", 4)],
        "scenario" => &[(b"#SCENARIO_WINDOW_LABELS", 11)],
        _ => panic!("art-labels: no section {which}"),
    };
    let mut text = b"#OTHER\r\nx\r\n".to_vec();
    for (key, n) in sections {
        text.extend_from_slice(key);
        text.extend_from_slice(b"\r\n");
        for k in 0..*n {
            let w = cx.rng.randrange(1, 12) as usize;
            let line: Vec<u8> = (0..w).map(|_| cx.rng.choice(b"abcXYZ ")).collect();
            text.extend_from_slice(&line);
            text.extend_from_slice(format!("{k}\r\n").as_bytes());
        }
    }
    let name = string(cx, b"text\\labels.txt")?;
    let path = string(cx, LOAD_LABELS_PATH)?;
    cx.st.write(RESOLVE_MARK, &d(RESOLVE_MAGIC));
    cx.st.write(RESOLVE_NAME, &d(name));
    cx.st.write(RESOLVE_PATH, &d(path));
    text_file(cx, LOAD_LABELS_PATH, &text)?;
    Ok(name)
}

/// The scenario's buildings with their keys, as many as one of the scenario files with the fewest has,
/// and their art's file; no file named (0), as the load's only caller passes.
fn improvements(cx: &mut Cx) -> R<i64> {
    let mut fewest: Vec<i64> = real_biq::counts("BLDG").to_vec();
    fewest.sort_unstable();
    fewest.dedup();
    fewest.truncate(2);
    if fewest.is_empty() {
        fewest.push(3);
    }
    let n = cx.rng.choice(&fewest);
    cx.st.write(cx.places["scenario_building_count"], &d(n));
    let mut data = Sparse::new(BUILDING_SIZE * n as usize);
    let mut keys: Vec<&[u8]> = Vec::new();
    for k in 0..n as usize {
        let key: &[u8] = cx.rng.choice(&KEYS);
        keys.push(key);
        data.put(BUILDING_SIZE * k + BUILDING_KEY, &[key, &[0]].concat());
    }
    let at = place_sparse(cx, &data)?;
    cx.st.write(cx.places["scenario_buildings"], &d(at));
    cx.st.write(cx.places["scenario_era_count"], &d(4));
    let text = pedia_icons(cx, &keys);
    // The file's place, as the resolver finds it: one that the tester's file system can name.
    let path = string(cx, PEDIA_PATH)?;
    cx.st.write(RESOLVE_MARK, &d(RESOLVE_MAGIC));
    cx.st.write(RESOLVE_NAME, &d(cx.places["str_pedia_icons"]));
    cx.st.write(RESOLVE_PATH, &d(path));
    text_file(cx, PEDIA_PATH, &text)?;
    cx.ctx.get_or_insert_with(Keys::default).buildings = n;
    Ok(0)
}

/// A building's art record as improvement_art_load leaves it (improvement_art_init's kind, single, by era or
/// by culture group, and its row; its paths, one for each era or culture group, some none).
fn improvement_record(cx: &mut Cx, record: &mut Sparse, at: usize) -> R<()> {
    let mut paths = [0i64; 10];
    for (k, path) in paths.iter_mut().enumerate() {
        if cx.rng.random() < 0.85 {
            *path = string(cx, format!("art\\city screen\\b{k}.pcx").as_bytes())?;
        }
    }
    let small = place_bytes(cx, &words(&paths[..5]))?;
    let large = place_bytes(cx, &words(&paths[5..]))?;
    record.put(at, &words(&[cx.rng.randrange_to(3), cx.rng.randrange_to(30)]));
    record.put(at + 0x38, &words(&[small, large]));
    Ok(())
}

/// What improvement_art_path reads of the players: each one's era (0 to 3) and civilization, whose record's
/// culture group (0x90c, of the five) it takes; and the pictures pcx_read's stub gives, or none.
fn improvement_players(cx: &mut Cx) -> R<()> {
    const PLAYER_SIZE: i64 = 0x20E4;
    const RACE_SIZE: i64 = 0x974;
    const RACE_CULTURE: usize = 0x90C;
    let races = 8;
    let mut civs = Sparse::new((RACE_SIZE * races) as usize);
    for r in 0..races as usize {
        civs.put(RACE_SIZE as usize * r + RACE_CULTURE, &d(cx.rng.randrange_to(5)));
    }
    let civs = place_sparse(cx, &civs)?;
    cx.st.write32(cx.places["scenario_civilizations"], civs);
    for p in 0..32 {
        cx.st.write32(cx.places["players_era"] + PLAYER_SIZE * p, cx.rng.randrange_to(4));
        cx.st.write32(cx.places["players_race"] + PLAYER_SIZE * p, cx.rng.randrange_to(races));
    }
    cx.ctx.pcx_reads_hold = cx.rng.random() < 0.8;
    Ok(())
}

/// `n` buildings' art records as improvement_art_load leaves them, at the global improvement_art's place
/// (the records themselves, 0x40 bytes each), for a world that has the players' eras and civilizations.
pub(crate) fn improvement_art_records(cx: &mut Cx, n: i64) -> R<i64> {
    let mut records = Sparse::new((RECORD_SIZE * n.max(1)) as usize);
    for b in 0..n.max(1) as usize {
        improvement_record(cx, &mut records, RECORD_SIZE as usize * b)?;
    }
    place_sparse(cx, &records)
}

fn improvement_icon(cx: &mut Cx) -> R<i64> {
    let mut record = Sparse::new(RECORD_SIZE as usize);
    improvement_record(cx, &mut record, 0)?;
    improvement_players(cx)?;
    place_sparse(cx, &record)
}

/// The buildings' art records of a city-world's buildings, as the start-up's improvement_art_load leaves
/// them (an array of new[], its count before it); the world has the players' eras and civilizations that
/// improvement_art_path reads.
fn loaded_improvements(cx: &mut Cx) -> R<i64> {
    let q = cx.ctx.get::<CityQuery>().expect("an art-improvements-loaded needs a city-world before it").clone();
    let n = q.n.max(1);
    let mut records = Sparse::new((RECORD_SIZE * n + 4) as usize);
    records.put(0, &d(n));
    for b in 0..n as usize {
        improvement_record(cx, &mut records, 4 + RECORD_SIZE as usize * b)?;
    }
    cx.ctx.pcx_reads_hold = cx.rng.random() < 0.8;
    Ok(place_sparse(cx, &records)? + 4)
}

/// The buildings' art the last load made, or none yet: a count before its records, which the
/// destructor's iterator's stub takes as they are.
fn old_improvements(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    if edge_or_randrange(cx, edge, 2) == 0 {
        return Ok(0);
    }
    let n = cx.ctx.get_or_insert_with(Keys::default).buildings.max(1);
    let count = cx.rng.choice(&[1, 3, n]);
    let block = place(cx, RECORD_SIZE * count + 4)?;
    cx.st.write(block, &d(count));
    // The records as an earlier load left them, which their destructor (improvement_art_destruct)
    // frees, of the scenario's four eras where nothing else set them.
    let mut records = Sparse::new((RECORD_SIZE * count) as usize);
    for b in 0..count as usize {
        // Its third word and its sprite as the set-up and the sprite's constructor leave them.
        records.put(RECORD_SIZE as usize * b + 8, &[0xFF; 4]);
        records.put(RECORD_SIZE as usize * b + 0xC, &[0; 0x2C]);
        improvement_record(cx, &mut records, RECORD_SIZE as usize * b)?;
    }
    cx.st.write_sparse(block + 4, &records);
    let eras = cx.places["scenario_era_count"];
    if cx.st.read_written(eras, 4).is_none() {
        cx.st.write(eras, &d(4));
    }
    Ok(block + 4)
}

/// The main screen's interface: its kept paths, its labels as an earlier load left them, and
/// Text\labels.txt with its sections, each or none.
fn main_gui(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    picture(cx)?;
    let mut data = Sparse::new(GUI_SIZE);
    for (at, name) in GUI_NAMES {
        let path = loaded(cx, name, None, false);
        data.put(*at, &path);
    }
    let path = loaded(cx, LABELS_PATH, edge, false);
    data.put(GUI_LOADED_LABELS, &path);
    for k in 0..26 {
        data.put(GUI_LABELS + PATH_SIZE * k, format!("Label {k}\0").as_bytes());
    }
    let mut text = b"; the interface's labels\r\n".to_vec();
    for (section, n) in [("INTERFACE_LABELS", 26), ("UNIT_ACTIONS", 59)] {
        if cx.rng.random() < 0.2 {
            continue;
        }
        text.extend_from_slice(format!("#{section}\r\n").as_bytes());
        for k in 0..n {
            text.extend_from_slice(format!("{section} {k}\r\n").as_bytes());
        }
    }
    text_file(cx, LABELS_PATH, &text)?;
    place_sparse(cx, &data)
}

fn value(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> R<Val> {
    match k.base {
        "art-loaded" => {
            picture(cx)?;
            if cx.ctx.function == "cursors_load_art" {
                cursor_picture(cx)?;
            }
            let what = k.text.split_once(':').map_or("", |p| p.1);
            let name = NAMES.iter().find(|n| n.0 == what).unwrap_or_else(|| panic!("art-loaded: no picture {what}")).1;
            let last_only = matches!(what, "city-art" | "city-walls");
            Ok(Val::Bytes(whole(&loaded(cx, name, edge, last_only))))
        }
        "art-shade-tables" => {
            if cx.ctx.function == "startup_load_art" {
                // Its one call, startup_init's (0x005508a4), which the scenario's start-up runs
                // once (0x004c8da3, from the run's one call by WinMain, 0x0056c4fe), before any
                // tables: interface_load_art makes them anew with its own copy (0x0054ba28).
                let at = cx.places["explosion_shade_tables"];
                reached_bytes(cx, at, "the explosion palette's tables before the start's make, the first (startup_init's startup_load_art, 0x005508a4); the walks see them made", 4);
                return int(0);
            }
            // Those the start made: shade_tables_make always makes them, or its fills write
            // through operator new's null (civ3/engine/shade_tables.cpp).
            int(place(cx, 0x10)?)
        }
        "art-map-renderer" => int(table(cx, &[(0x120, "thiscall0")])?),
        "art-unit-icons" => {
            picture(cx)?;
            if edge_or_randrange(cx, edge, 2) == 0 {
                return int(0);
            }
            let n = cx.rng.choice(&[1, 9, 81]);
            let block = place(cx, SPRITE_SIZE * n + 4)?;
            cx.st.write(block, &d(n));
            write_table(cx, block + 4, &[(0, "thiscall1")])?;
            int(block + 4)
        }
        "art-unit-type-count" => {
            let counts: Vec<i64> = real_biq::counts("PRTO").iter().copied().filter(|n| *n > 0).collect();
            int(if counts.is_empty() { 1 } else { cx.rng.choice(&counts) })
        }
        "art-era-count" => int(4),
        "art-improvement" => {
            let at = place(cx, RECORD_SIZE)?;
            cx.st.write(at, &words(&[-1, -1, -1]));
            cx.st.write(at + 0x38, &words(&[0, 0]));
            int(at)
        }
        "art-improvement-kind" => int(edge_or_randrange(cx, edge, 3) as i64),
        "art-improvement-number" => {
            let n = cx.rng.choice(&[0, 1, 12, 82, -1, 0x7FFF_FFFF]);
            reached(cx, "s1", "an entry's number is atoi's of its line (improvement_art_load, 0x0054c0b6), any int, or else the building's index, of as many as the scenario's BLDG records, whose count its reader takes from the file");
            int(n)
        }
        "art-improvement-memory" => {
            let at = place(cx, RECORD_SIZE)?;
            let bytes = cx.rng.randbytes(RECORD_SIZE as usize);
            cx.st.write(at, &bytes);
            int(at)
        }
        "art-improvement-icon" => int(improvement_icon(cx)?),
        "art-improvements-loaded" => int(loaded_improvements(cx)?),
        "art-pedia-icons" => int(improvements(cx)?),
        "art-labels" => {
            let which = k.text.split_once(':').map_or("", |p| p.1);
            let name = labels(cx, which)?;
            if which == "scenario" {
                // The global is the section's name, SCENARIO_WINDOW_LABELS, whose file is the image's
                // name (str_main_gui_labels) that the resolver gives the file's place for.
                cx.st.write(RESOLVE_NAME, &d(cx.places["str_main_gui_labels"]));
                let _ = name;
                Ok(Val::Bytes({
                    let mut b = Sparse::new(23);
                    b.put(0, b"SCENARIO_WINDOW_LABELS\0");
                    b
                }))
            } else {
                int(name)
            }
        }
        "art-improvements" => int(old_improvements(cx, edge)?),
        "main-gui-art" => int(main_gui(cx, edge)?),
        "popup-title-surface" => {
            // A form's surface as its paint passes it to the hook: one of drawing's, whose jgl surface
            // also gives its bounds (0xd0) and resets its clip (0xc4).
            let at = drawing::value_int(cx, "drawing-surface-live", None)?;
            let jgl = word(cx, at + 4);
            drawing::world(cx)?;
            write_table(cx, jgl, &drawing::surface_slots_with(&[(0xC4, "thiscall0"), (0xD0, "drawing_get_clip")]))?;
            int(at)
        }
        "popup-title-window" => {
            // The window whose title it draws: its title's font and colours, its indent and its flags'
            // left (0x10000) and right (0x40000) alignment, as window_create and the popups set them.
            let at = place(cx, 0x274)?;
            let font = engine_fonts::font_live(cx)?;
            cx.st.write32(at + 0x164, font);
            let colour = 0x8000_0000 | cx.rng.randrange_to(0x8000);
            cx.st.write(at + 0x170, &words(&[colour, -1, 2, 2]));
            let indent = cx.rng.choice(&[0, 4, 8]);
            cx.st.write32(at + 0x198, indent);
            let flags = cx.rng.choice(&[0, 0x10000, 0x40000, 0x50000, 0x4]);
            cx.st.write32(at + 0x9C, flags);
            int(at)
        }
        "popup-style-backgrounds" => Ok(Val::Bytes(whole(&style_backgrounds(cx)?))),
        "popup-made-surface" => {
            // A frame's centre (popup_border_centre_surface, progress_frame_background) as surface_init
            // makes it before the centre is copied in: one of drawing's surfaces.
            let at = drawing::value_int(cx, "drawing-surface-live", None)?;
            Ok(Val::Bytes(whole(&read(cx, at, 0x2B8))))
        }
        "popup-style-pieces" => {
            // The frames' first pieces, whose jgl sprites (as sprite_from_surface made them) give the
            // palette that the styles' backgrounds take.
            let mut bytes = Vec::new();
            for _ in 0..3 {
                let mut sprite = vec![0u8; 0x2C];
                let vtable = table(cx, &[(0x14, "sprite_palette")])?;
                let jgl_sprite = place_bytes(cx, &d(vtable))?;
                sprite[4..8].copy_from_slice(&d(jgl_sprite));
                bytes.extend_from_slice(&sprite);
            }
            Ok(Val::Bytes(whole(&bytes)))
        }
        b => panic!("interface_art: no kind {b}"),
    }
}

/// Art\CURSOR.PCX as pcx_read's stub gives it to cursors_load_art: a small picture of 8 bits a pixel
/// (a scenario's own, of drawing's 8 by 8), whose pixels mark the first cursor's hot spot with 0xfb
/// here and there; the marks of the others lie beyond it, where surface_get_pixel gives 0.
fn cursor_picture(cx: &mut Cx) -> R<()> {
    let at = drawing::value_int(cx, "drawing-surface-pixels", Some(2))?;
    let jgl = word(cx, at + 4);
    let format = word(cx, jgl + 0x18);
    cx.st.write32(format, 8);
    let pixels = word(cx, jgl + 0x20);
    let marks: Vec<u8> = (0..0x100).map(|_| if cx.rng.random() < 0.2 { 0xFB } else { cx.rng.randrange_to(0xFB) as u8 }).collect();
    cx.st.write(pixels, &marks);
    cx.st.write(HOF_IMAGE, &d(jgl));
    Ok(())
}

/// The controls' three styles' backgrounds (control_style_backgrounds), as surface_init makes each of
/// them before popup_load_art draws its picture on it: one of drawing's surfaces of 8 bits a pixel, its first
/// pixel the transparent 0xff or another, which decides whether the style keeps it.
fn style_backgrounds(cx: &mut Cx) -> R<Vec<u8>> {
    // The picture that pcx_read's stub gives, a whole jgl surface, whose pieces the frames' centres are
    // copied from (surface_copy_area's blit, slot 0x40), of a size from ART_SIZE.
    drawing::world(cx)?;
    let image = table(cx, &drawing::surface_slots_with(&[(0xD8, "art_size"), (0xDC, "art_size")]))?;
    let mut bytes = d(image).to_vec();
    bytes.resize(0x40, 0);
    let at = place_bytes(cx, &bytes)?;
    cx.st.write(HOF_IMAGE, &d(at));
    let mut out = Vec::new();
    for _ in 0..3 {
        let at = drawing::value_int(cx, "drawing-surface-pixels", Some(2))?;
        let jgl = word(cx, at + 4);
        let format = word(cx, jgl + 0x18);
        cx.st.write32(format, 8);
        let first = if cx.rng.random() < 0.5 { 0xFF } else { cx.rng.randrange_to(0xFF) as u8 };
        let pixels = word(cx, jgl + 0x20);
        cx.st.write(pixels, &[first]);
        out.extend_from_slice(&read(cx, at, 0x2B8));
    }
    Ok(out)
}

pub fn module() -> Module {
    let names: &[&'static str] = &["art_size", "thiscall0", "thiscall1"];
    let kinds = vec![
        kind("art-loaded", 3, &common::distinct(&[names, drawing::GUEST_NAMES].concat())).param(),
        KindDecl::new("art-shade-tables", 2),
        kind("art-map-renderer", 1, names),
        kind("art-unit-icons", 2, names),
        KindDecl::new("art-unit-type-count", 1),
        KindDecl::new("art-era-count", 1),
        KindDecl::new("art-improvement", 1),
        KindDecl::new("art-improvement-kind", 3),
        KindDecl::new("art-improvement-number", 1),
        KindDecl::new("art-improvement-memory", 1),
        KindDecl::new("art-improvement-icon", 1).wide(),
        KindDecl::new("art-improvements-loaded", 1).wide(),
        KindDecl::new("art-pedia-icons", 1).files().wide(),
        KindDecl::new("art-labels", 1).files().param(),
        KindDecl::new("art-improvements", 2),
        kind("main-gui-art", 3, names).files().wide(),
        kind("popup-style-backgrounds", 1, &common::distinct(&[names, drawing::GUEST_NAMES].concat())),
        kind("popup-style-pieces", 1, &["sprite_palette"]),
        kind("popup-made-surface", 1, &common::distinct(&[names, drawing::GUEST_NAMES].concat())),
        kind("popup-title-surface", 1, &common::distinct(&[names, drawing::GUEST_NAMES].concat())),
        kind("popup-title-window", 1, &common::distinct(&[names, &engine_fonts::guests()].concat())),
    ];
    common::module("interface_art", kinds, |cx, k: &Kind, edge| {
        hold_allocations(cx);
        value(cx, k, edge)
    })
}
