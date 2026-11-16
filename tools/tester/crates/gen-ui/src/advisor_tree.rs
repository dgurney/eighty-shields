//! The tech tree (civ3/ui/advisor_tree.cpp).
//!
//! - tree-form: the screen, for a player of a trader-screen's world (the screen's, or another whose tree a
//!   spy steals from): its rows, its goals (the player's ring), its buttons' slots, its fonts, sprites and
//!   surface. The scenario's techs are made here: as many as a scenario may have that the world's masks of
//!   who knows them hold, with their prerequisites earlier in the list, as the editor leaves them.
//! - tree-tech: a tech of them; tree-goal: a goal's place in the ring or past it; tree-key, tree-char,
//!   tree-button, tree-x: what the screen's input methods are given.
//! - tree-row: a row of the rows, for tech_row_queue; tree-order: its counter; tree-ring: the ring.

use civ3_gen::args::{Kind, Val};
use civ3_gen::state::Sparse;
use civ3_gen_controls::engine_check_box_form::surface_at;
use civ3_gen_controls::ui_parts::begin;
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::{self, *};
use civ3_gen_files::hall_of_fame::free_stream;
use civ3_gen_files::saves::set_file;
use civ3_gen_engine::{drawing, engine_menus, engine_surface_text};
use civ3_gen_stubs::answers;
use civ3_gen_stubs::consts::{ART_SIZE, POPUP_FORM, TEXT_LEFT, TEXT_LINES, TEXT_LINE_AT};
use civ3_gen_stubs::files_stubs::{ATTR_NORMAL, FS_FAIL};
use civ3_gen_stubs::marks::hall_of_fame::HOF_IMAGE;
use civ3_gen_stubs::guest::{answering, g, l, rl, Guest};
use civ3_gen_stubs::tables::Contribution;
use civ3_gen_units::city_queries as cq;
use civ3_gen_units::{place as place_bytes, place_sparse, read32};
use civ3_gen_world::cx::Cx;

const SIZE: usize = 0x3400;
const ERA: usize = 0x12E4;
const THIEF: usize = 0x27A4;
const PLAYER: usize = 0x27A8;
const SHOWN_PLAYER: usize = 0x2780;
const HOVERED: usize = 0x2788;
const ICONS: usize = 0x27AC;
const ROWS: usize = 0x33E4;
const RING: usize = 0x33E8;
const ROW: i64 = 0x18;
const TECH: i64 = 0x74;
const PLAYER_RING: i64 = 0x18C0;
const PLAYER_ERA: i64 = 0xF4;
const PLAYER_RESEARCH: i64 = 0xFC;
const PLAYER_KNOWN: i64 = 0x1A0;
const PLAYER_PROGRESS: i64 = 0xF8;
const PLAYER_RESEARCH_TURNS: i64 = 0x100;
const LABELS_PATH: &[u8] = b"text\\labels.txt";
const ERA_RECORD: i64 = 0x10C;
const TECH_EDGES: i64 = 3;

// What the screen's tests need of the world, kept for the kinds after the form.
#[derive(Clone)]
struct Tree {
    form: i64,
    techs: i64,
    rows: i64,
    ring: i64,
    order: i64,
}

/// The scenario's techs, `n` of them: a name, a PediaIcons entry, an era, a place on the chart and the
/// prerequisites, each an earlier tech or none, as the editor's tree has them.
fn techs(cx: &mut Cx, n: i64) -> R<()> {
    let mut data = Sparse::new((TECH * n) as usize);
    for k in 0..n {
        let at = (TECH * k) as usize;
        data.put(at, &vec![0; TECH as usize]);
        data.put(at + 0x44, &d(cx.rng.randrange(1, 40)));
        data.put(at + 4, format!("Tech{k}\0").as_bytes());
        data.put(at + 0x24, format!("TECH_{k}\0").as_bytes());
        data.put(at + 0x48, &d(k % 4));
        data.put(at + 0x50, &d(cx.rng.randrange(20, 800)));
        data.put(at + 0x54, &d(cx.rng.randrange(60, 600)));
        for j in 0..4 {
            let need = if k > 0 && cx.rng.random() < 0.4 { cx.rng.randrange_to(k) } else { -1 };
            data.put(at + 0x58 + 4 * j, &d(need));
        }
    }
    let at = place_sparse(cx, &data)?;
    cx.st.write32(cx.places["scenario_techs"], at);
    cx.st.write32(cx.places["scenario_tech_count"], n);
    Ok(())
}

/// The scenario's four eras (with room for the record past the last, which the era buttons' labels
/// reach on the last's) and their names at +4.
fn eras(cx: &mut Cx) -> R<()> {
    let mut data = Sparse::new((ERA_RECORD * 6) as usize);
    for k in 0..6 {
        data.put((ERA_RECORD * k) as usize + 4, format!("Era{k}\0").as_bytes());
    }
    let at = place_sparse(cx, &data)?;
    cx.st.write32(cx.places["scenario_eras"], at);
    cx.st.write32(cx.places["scenario_era_count"], 4);
    Ok(())
}

/// A ring's start and count, which the record of real games holds few of.
fn marks(cx: &mut Cx, ring: i64) {
    reached_bytes(cx, ring + 8, "the start moves on, modulo 256, as each goal is reached (player_research.cpp's pop), and only a click without shift sets it back", 4);
    reached_bytes(cx, ring + 0xC, "a click queues a tech and each it needs (tech_row_queue), and shift adds to the goals: up to the scenario's techs", 4);
}

/// The form's surface at `at` (engine_check_box_form's), its jgl surface with the state its clear asks of it
/// (slot 0xc0, a 16-bit colour).
pub fn form_surface(cx: &mut Cx, at: i64) -> R<()> {
    surface_at(cx, at)?;
    let jgl = read32(cx.st, at + 4);
    let slots = table(cx, &drawing::surface_slots_with(&[(0xC0, "surface_color_key")]))?;
    cx.st.write32(jgl, slots);
    Ok(())
}

/// The picture that pcx_read's stub gives (marks::hall_of_fame::HOF_IMAGE), of a size from ART_SIZE.
pub fn art(cx: &mut Cx) -> R<()> {
    let image = table(cx, &[(0xD8, "art_size"), (0xDC, "art_size")])?;
    let mut bytes = d(image).to_vec();
    bytes.resize(0x40, 0);
    let at = place_bytes(cx, &bytes)?;
    cx.st.write(HOF_IMAGE, &d(at));
    cx.st.write(ART_SIZE, &d(cx.rng.choice(&[22, 50, 100, 200])));
    Ok(())
}

/// Text\labels.txt, with the section the tree reads, the one file of the file stubs' system; and the lines
/// of Text\PediaIcons.txt that the global text reader's stub gives.
fn files(cx: &mut Cx, n: i64) -> R<()> {
    let mut labels = b"#TECH_BUTTON_LABELS\r\n".to_vec();
    for k in 0..6 {
        labels.extend_from_slice(format!("Button{k}\r\n").as_bytes());
    }
    // No failure of the stdio world's: the tree reads the lines of a file it opened unchecked, which the
    // game's has, on a free stream and handle.
    let w = cx.world.as_deref_mut().expect("a tree-form has the stdio world");
    cx.st.write32(w.fs + FS_FAIL, 0);
    free_stream(cx.rng, cx.lay, cx.st, cx.places, w)?;
    let i = (0..w.files.len()).find(|i| w.records[*i].2 >= labels.len() as i64).expect("a file of the world with room for the labels");
    set_file(cx.st, w, i, Some(&labels), Some(LABELS_PATH), Some(ATTR_NORMAL));
    let lines: Vec<u8> = (0..n + 1).flat_map(|k| format!("art\\Tech\\icon{k}.pcx\0").into_bytes()).collect();
    let at = place(cx, lines.len() as i64)?;
    cx.st.write(at, &lines);
    cx.st.write(TEXT_LINES, &d(at));
    cx.st.write(TEXT_LEFT, &d(n + 1));
    let line = place(cx, 0x200)?;
    cx.st.write(line, &[0]);
    cx.st.write(TEXT_LINE_AT, &d(line));
    cx.st.write(cx.places["prefs_value"], &d(line));
    Ok(())
}

/// The ids of the players past the world's, none of them in the game, which both screens' lists test.
pub fn player_ids(cx: &mut Cx) {
    let players = cx.places["players"];
    for p in cq::PLAYERS..32 {
        cx.st.write32(players + invariants_player_size() * p + cq::PLAYER_ID.0, p);
    }
}

fn sprite(data: &mut Sparse, at: usize, w: i64, h: i64) {
    data.put(at, &engine_menus::sprite(w, h, 0));
}

/// What `advisors` the global holds that the screen reads: its slots, its surface and the two names.
fn advisors(cx: &mut Cx) -> R<()> {
    let at = cx.places["advisors"];
    let vtable = table(cx, &[(0x114, "thiscall0"), (0x124, "thiscall0")])?;
    cx.st.write32(at, vtable);
    form_surface(cx, at + 0x274)?;
    cx.st.write(at + 0xAA8, b"Isaac\0");
    cx.st.write(at + 0xBAC, b"Newton\0");
    Ok(())
}

fn form(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let me = cx.ctx.screen_player.expect("a tree-form needs a trader-screen before it");
    // No fewer than the world's, whose players research and know them; the world's masks of who knows a tech
    // hold 20.
    let world = read32(cx.st, cx.places["scenario_tech_count"]);
    let n = world.max(match edge {
        Some(e) => [12, 4, 20][e % 3],
        None => cx.rng.choice(&[4, 12, 20]),
    });
    techs(cx, n)?;
    // Who knows each (game.h's per_tech_1): the world's own, and of those it has none for, some players.
    let game = cx.places["game"];
    let known = read32(cx.st, game + cq::GAME_KNOWN);
    let masks: Vec<i64> = (0..n).map(|k| if k < world { read32(cx.st, known + 4 * k) } else { cx.rng.getrandbits(cq::PLAYERS as u32) }).collect();
    let at = place_bytes(cx, &words(&masks))?;
    cx.st.write32(game + cq::GAME_KNOWN, at);
    eras(cx)?;
    advisors(cx)?;
    art(cx)?;
    files(cx, n)?;
    let mut data = Sparse::new(SIZE);
    data.put(0, &d(table(cx, &[(0x124, "thiscall0"), (0x170, "advisor_kind")])?));
    let parent = table(cx, &[(0xD4, "thiscall1")])?;
    data.put(0x130, &d(place_bytes(cx, &d(parent))?));
    // A spy's: the player it steals from is shown, and the spy's owner is the thief (0x27a4, with the city it
    // is in at 0x12e0). The player's own: no thief, and the player to show from the screen's, or as given.
    let others: Vec<i64> = (1..cq::PLAYERS).filter(|p| *p != me).collect();
    let spying = cx.rng.random() < 0.4;
    let shown = if spying { cx.rng.choice(&others) } else { me };
    data.put(THIEF, &d(if spying { me } else { -1 }));
    data.put(SHOWN_PLAYER, &d(if spying || cx.rng.random() < 0.3 { shown } else { -1 }));
    data.put(PLAYER, &d(shown));
    let city = cx.ctx.get::<cq::CityQuery>().map(|q| q.cities[0]).unwrap_or(0);
    data.put(0x12E0, &d(if spying { city } else { 0 }));
    let era = cx.rng.randrange_to(4);
    data.put(ERA, &d(era));
    data.put(0x5B8, &[u8::from(cx.rng.random() < 0.3)]);
    // The labels and paths it keeps: the last read, a path or none.
    for at in [0xDC9usize, 0xECD, 0xFD1, 0x10D5, 0x11D9] {
        data.put(at, b"\0");
    }
    data.put(0x574, &[0; 8]);
    data.put(HOVERED, &d(if cx.rng.random() < 0.5 { -1 } else { cx.rng.randrange_to(n) }));
    data.put(0x278C, &d(0));
    data.put(0x2790, &d(0x8000_0000));
    for at in [0x2764usize, 0x2768, 0x276C, 0x2770, 0x2774, 0x2778, 0x277C] {
        data.put(at, &d(drawing::font(cx)?));
    }
    // The buttons' slots, which it calls through their vtables, and the images it gives the buttons.
    let button = table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0"), (0x124, "thiscall0")])?;
    for at in [0x12E8usize, 0x19BC, 0x2090] {
        data.put(at, &d(button));
    }
    for k in 0..3 {
        sprite(&mut data, 0x27B0 + 0x2C * k, 0x80, 0x21);
    }
    sprite(&mut data, 0x2834, 0x2C, 9);
    sprite(&mut data, 0x2860, 0x2C, 9);
    // The marker of a tech flagged 0x20000 and its shadow.
    sprite(&mut data, 0x288C, 0x2C, 0x2C);
    sprite(&mut data, 0x28B8, 0x2C, 0x2C);
    // The box sizes, by style and era.
    for k in 0..0x40 {
        sprite(&mut data, 0x28E4 + 0x2C * k, 0xBD, 0x53);
    }
    if cx.ctx.function == "tech_tree_hit" {
        // The boxes' jgl sprites, as their art's reading makes them: their pixels (here one picture for all, part
        // transparent, 0xff), their size and pitch, and the slots the hit test asks (the pixels, their release
        // and the geometry, jgl_sprite's).
        let (w, h) = (0xBD, 0x53);
        let pixels: Vec<u8> = (0..w * h).map(|_| if cx.rng.random() < 0.5 { 0xFF } else { cx.rng.randrange_to(0xFF) as u8 }).collect();
        let at = place_bytes(cx, &pixels)?;
        let vtable = table(cx, &[(0x20, "drawing_pixels"), (0x24, "drawing_ok1"), (0x2C, "drawing_pitch"), (0x30, "drawing_width"), (0x34, "drawing_height")])?;
        let mut object = vec![0u8; 0x24];
        object[0..4].copy_from_slice(&d(vtable));
        object[0xC..0x10].copy_from_slice(&d(w));
        object[0x10..0x14].copy_from_slice(&d(h));
        object[0x14..0x18].copy_from_slice(&d(w));
        object[0x20..0x24].copy_from_slice(&d(at));
        let jgl = place_bytes(cx, &object)?;
        for k in 0..0x40 {
            data.put(0x28E4 + 0x2C * k + 4, &d(jgl));
        }
    }
    let icons = if cx.rng.random() < 0.15 { 0 } else {
        let mut bytes = d(n).to_vec();
        bytes.resize((0x2C * n + 4) as usize, 0);
        place_bytes(cx, &bytes)? + 4
    };
    if icons != 0 {
        // The array's vector deleting destructor is its first sprite's first slot.
        let v = table(cx, &[(0x0, "thiscall1")])?;
        cx.st.write32(icons, v);
    }
    data.put(ICONS, &d(icons));
    // Rows of the world's player, with a place in the goals for some.
    let form_rows = place(cx, ROW * n)?;
    let players = cx.places["players"];
    for k in 0..n {
        let at = form_rows + ROW * k;
        let goal = cx.rng.random() < 0.25;
        cx.st.write(at, &[u8::from(cx.rng.random() < 0.2), 0, u8::from(goal), 0]);
        cx.st.write32(at + 4, cx.rng.choice(&[0, 1, 2, 3, 4, 5]));
        cx.st.write32(at + 8, if goal { cx.rng.randrange(1, 5) } else { -1 });
        cx.st.write32(at + 0xC, shown);
        cx.st.write32(at + 0x10, form_rows);
        cx.st.write32(at + 0x14, k);
    }
    if cx.ctx.function == "tech_tree_draw_box" && n > 0 && cx.rng.random() < 0.5 {
        // The row under the pointer, at most one, as the screen's moves keep it.
        let k = cx.rng.randrange_to(n);
        cx.st.write(form_rows + ROW * k + 1, &[1]);
    }
    data.put(ROWS, &d(form_rows));
    // The goals: techs of the scenario, as many as fit.
    let ring = players + invariants_player_size() * shown + PLAYER_RING;
    let count = cx.rng.choice(&[0, 0, 1, 3, 8]);
    let start = cx.rng.choice(&[0, 3, 254]);
    cx.st.write32(ring, cx.places["ring_vtable"]);
    cx.st.write(ring + 4, &[u8::from(cx.rng.random() < 0.5)]);
    cx.st.write32(ring + 8, start);
    cx.st.write32(ring + 0xC, count);
    marks(cx, ring);
    // All 256: what goals left behind stay, of the scenario's techs, which a removal shifts.
    let items: Vec<i64> = (0..256).map(|_| cx.rng.randrange_to(n)).collect();
    cx.st.write(ring + 0x10, &words(&items));
    data.put(RING, &d(ring));
    player_ids(cx);
    // No custom leader's names (a person's in a network game).
    for p in 0..cq::PLAYERS {
        let at = players + invariants_player_size() * p;
        cx.st.write(at + 0x10FC, &[0]);
        cx.st.write(at + 0x111C, &[0]);
    }
    for p in [me, shown] {
        let at = players + invariants_player_size() * p;
        cx.st.write32(at + PLAYER_ERA, cx.rng.randrange_to(4));
        cx.st.write32(at + PLAYER_PROGRESS, cx.rng.randrange_to(30));
        cx.st.write32(at + PLAYER_RESEARCH_TURNS, cx.rng.randrange_to(30));
        cx.st.write32(at + PLAYER_RESEARCH, if cx.rng.random() < 0.3 { -1 } else { cx.rng.randrange_to(n) });
    }
    cx.st.write32(players + invariants_player_size() * me + PLAYER_KNOWN, cx.rng.randrange_to(n + 1));
    cx.st.write32(players + invariants_player_size() * shown + PLAYER_KNOWN, cx.rng.randrange_to(n + 1));
    cx.st.write32(cx.places["scenario_tech_limit"], n);
    // The popup form's.
    let popup = place(cx, 0x2140)?;
    let v = table(cx, &[(0x170, "popup_text")])?;
    cx.st.write32(popup, v);
    cx.st.write32(popup + 0x1590, if cx.rng.random() < 0.2 { 1 } else { 0 });
    cx.st.write(POPUP_FORM, &d(popup));
    let at = place_sparse(cx, &data)?;
    form_surface(cx, at + 0x274)?;
    // Whatever the rows' order, the counter it numbers them from.
    let order = at + 0x278C;
    cx.ctx.set(Tree { form: at, techs: n, rows: form_rows, ring, order });
    Ok(at)
}

fn invariants_player_size() -> i64 {
    civ3_gen_checks::invariants::PLAYER_SIZE
}

/// The form of the state, made by the first of its kinds.
fn tree(cx: &mut Cx) -> R<Tree> {
    if cx.ctx.get::<Tree>().is_none() {
        form(cx, None)?;
    }
    Ok(cx.ctx.get::<Tree>().unwrap().clone())
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "tree-form" => {
            if cx.ctx.get::<Tree>().is_none() {
                form(cx, edge)?;
            }
            if matches!(cx.ctx.function.as_str(), "tech_tree_draw_box" | "tech_tree_draw_icons") {
                // What a box's icons read: the buildings' art (improvement_art, the start-up's load's records)
                // and the Civilopedia's entries (its 0x9178), as many as civilopedia_link's stub answers, each
                // with its own small picture or none (the unit's icon then).
                let n = read32(cx.st, cx.places["scenario_building_count"]);
                let art = crate::interface_art::improvement_art_records(cx, n)?;
                cx.st.write32(cx.places["improvement_art"], art);
                let mut entries = Vec::with_capacity(0x400);
                let blank = place_bytes(cx, &[0u8; 0xC4])?;
                let mut named = vec![0u8; 0xC4];
                named[0x84..0x84 + 16].copy_from_slice(b"art\\units\\a.pcx\0");
                let named = place_bytes(cx, &named)?;
                for _ in 0..0x400 {
                    entries.push(if cx.rng.random() < 0.8 { blank } else { named });
                }
                let table = place_bytes(cx, &words(&entries))?;
                cx.st.write32(cx.places["civilopedia"] + 0x9178, table);
                // The units' icons (unit_icons, 0x2c bytes each, by PRTO's icon), drawn where an entry has no
                // picture of its own: a few, each type's icon one of them.
                const ICON_COUNT: i64 = 4;
                let mut icons = Vec::new();
                for _ in 0..ICON_COUNT {
                    let sprite = drawing::value_int(cx, "drawing-sprite", None)?;
                    icons.extend_from_slice(&read(cx, sprite, 0x2C));
                }
                let placed = place_bytes(cx, &icons)?;
                cx.st.write32(cx.places["unit_icons"], placed);
                let unit_types = read32(cx.st, cx.places["scenario_unit_types"]);
                for u in 0..read32(cx.st, cx.places["scenario_unit_type_count"]) {
                    let icon = cx.rng.randrange_to(ICON_COUNT);
                    cx.st.write32(unit_types + 0x138 * u + 0x5C, icon);
                }
                // A sprite's release through its vtable's slot 0 (sprite_vector_delete), which sprite_construct's
                // stub gives the image's: a unit's own picture is drawn from a sprite of the heap, then released.
                let release = cx.guests["thiscall1"].entry();
                cx.st.write32(cx.places["sprite_vtable"], release);
                // Its text measured as its font would (marks::ui::MEASURED_MARK).
                cx.st.write32(civ3_gen_stubs::marks::ui::MEASURED_MARK, civ3_gen_stubs::marks::ui::MEASURED_MAGIC);
                // The unit types' base types and techs, the techs' flag 0x20000 and the rows under the pointer,
                // which pick its icons, its marker and its colour.
                let types = read32(cx.st, cx.places["scenario_unit_types"]);
                let n = read32(cx.st, cx.places["scenario_unit_type_count"]);
                let techs_n = read32(cx.st, cx.places["scenario_tech_count"]).max(1);
                for u in 0..n {
                    let v = if u > 0 && cx.rng.random() < 0.2 { cx.rng.randrange_to(u) } else { -1 };
                    cx.st.write32(types + 0x138 * u + 0xA0, v);
                    let t = if cx.rng.random() < 0.8 { cx.rng.randrange_to(techs_n) } else { -1 };
                    cx.st.write32(types + 0x138 * u + 0x74, t);
                }
                let techs = read32(cx.st, cx.places["scenario_techs"]);
                for t in 0..techs_n {
                    let flags = read32(cx.st, techs + 0x74 * t + 0x68);
                    let v = if cx.rng.random() < 0.3 { flags | 0x20000 } else { flags & !0x20000 };
                    cx.st.write32(techs + 0x74 * t + 0x68, v);
                }
            }
            if cx.ctx.function == "tech_tree_count_rows" {
                // The PRTO records' base type (0xa0: -1 for a type of its own, else an earlier record it is a
                // strategy of), which the count of what a tech brings skips the strategies by.
                let types = read32(cx.st, cx.places["scenario_unit_types"]);
                let n = read32(cx.st, cx.places["scenario_unit_type_count"]);
                for u in 0..n {
                    let v = if u > 0 && cx.rng.random() < 0.2 { cx.rng.randrange_to(u) } else { -1 };
                    cx.st.write32(types + 0x138 * u + 0xA0, v);
                }
            }
            int(tree(cx)?.form)
        }
        "tree-place" => {
            // A box's place on the chart, as its drawing keeps it in its frame: its left and top (a TECH record's
            // place, in the chart's 1024 by 768), right and bottom (a box's size).
            let (x, y) = (cx.rng.randrange_to(0x340), cx.rng.randrange_to(0x2B0));
            int(place_bytes(cx, &words(&[x, y, x + 0xBD, y + 0x53]))?)
        }
        "tree-tech" => {
            let t = tree(cx)?;
            int(match edge {
                Some(e) => [0, t.techs - 1, 0][e % 3],
                None => cx.rng.randrange_to(t.techs),
            })
        }
        "tree-goal" => {
            let ring = tree(cx)?.ring;
            let n = read32(cx.st, ring + 0xC);
            int(if n > 0 { cx.rng.randrange_to(n) } else { 0 })
        }
        "tree-char" => int(cx.rng.choice(&[0, 0x2B, 0x3D, 0x41])),
        "tree-key" => int(cx.rng.choice(&[0x25, 0x27, 100, 0x66, 0x41, 0x26])),
        "tree-button" => int(cx.rng.choice(&[0, 0, 1, 1, 0x17, 2])),
        "tree-x" => int(cx.rng.randrange(0, 1024)),
        "tree-y" => int(cx.rng.randrange(0, 768)),
        "tree-row" => {
            let t = tree(cx)?;
            int(t.rows + ROW * cx.rng.randrange_to(t.techs))
        }
        "tree-order" => int(tree(cx)?.order),
        "tree-ring" => int(tree(cx)?.ring),
        "tree-flags" => int(cx.rng.choice(&[0, 1])),
        // The object its destructor's stub takes as it is.
        "tree-mp" => int(cx.places["mp_object"]),
        "tree-mp-player" => {
            // A player of the world, whose goals are whole: the ring's all 256 go out.
            let me = cx.ctx.screen_player.expect("a tree-mp-player needs a trader-screen before it");
            let ring = cx.places["players"] + invariants_player_size() * me + PLAYER_RING;
            let count = cx.rng.choice(&[0, 1, 3, 8]);
            let start = cx.rng.choice(&[0, 3, 254]);
            cx.st.write32(ring, cx.places["ring_vtable"]);
            cx.st.write(ring + 4, &[1]);
            cx.st.write32(ring + 8, start);
            cx.st.write32(ring + 0xC, count);
            marks(cx, ring);
            let items: Vec<i64> = (0..256).map(|_| cx.rng.randrange_to(20)).collect();
            cx.st.write(ring + 0x10, &words(&items));
            int(me)
        }
        "tree-object" => int(place(cx, 0x3400)?),
        "tree-object-surface" => int(place(cx, 0x3400)? + 0x274),
        _ => panic!("advisor_tree: no kind {base}"),
    }
}

fn stubs() -> Vec<(String, Guest)> {
    let tech = || answers::index("scenario_tech_count", "the tech under the point, or none (-1)", true);
    vec![
        // The advisors' and the global advisors' own handling of the pointer, which the screen passes on.
        ("advisor_click".to_owned(), g(2, rl(&["ret 8"])).this().game()),
        ("advisor_mouse_move".to_owned(), g(2, rl(&["ret 8"])).this().game()),
        ("advisors_hover_tabs".to_owned(), g(2, rl(&["and eax, 1", "ret 8"])).this().game().returns(answers::span(0, 1, "whether a button of the window took it"))),
        ("advisor_draw".to_owned(), g(0, rl(&["ret"])).this().game()),
        // The text an advisor says, by key.
        ("advisor_say_key".to_owned(), g(2, rl(&["ret 8"])).this().game()),
        // Where the chart is drawn and what its rows say, which a move, a key or a paint asks for.
        ("tech_tree_draw_box".to_owned(), g(1, rl(&["ret 4"])).this().game()),
        ("tech_tree_sync_rows".to_owned(), g(0, rl(&["ret"])).this().game()),
        ("tech_tree_count_rows".to_owned(), g(0, rl(&["ret"])).this().game()),
        ("tech_tree_hit".to_owned(), answering(g(2, rl(&["ret 8"])).this().game(), tech())),
        ("tech_tree_construct".to_owned(), g(0, rl(&["mov eax, ecx", "ret"])).this().game().returns(answers::pointer("the form", false))),
        // The session's send of a message: it keeps the message's body (past its head of 0x30, as long as the
        // head says), in the static form nothing else uses here, so that memory compares it; of the tech tree's
        // (kind 0x14), but for the three bytes after its flag that nothing sets, and of a pillage (kind 0x61,
        // mp_send_pillage) the same after its bombard's flag, of which the receiver reads only the byte
        // (0x00479e3b). Rate changes (0x18, receiver 0x00477337) and improvement sales
        // (0x43, 0x00470216) likewise read only their flag byte at 0x38. Chat (0x1f)
        // goes through 0x00468b70 to message_log_add_chat (0x00554050), whose copy stops
        // at the NUL (0x00554067..6f): the 256-byte text's remaining bytes are unread.
        ("mp_message_send".to_owned(), g(3, l(&["push esi", "push edi", "push ecx", "mov esi, dword ptr [esp+20]", "mov ecx, dword ptr [esi]",
            "sub ecx, 0x30", "shr ecx, 2", "add esi, 0x30", "lea edi, dword ptr [{tech_tree}]", "rep movsd",
            "mov esi, dword ptr [esp+20]", "cmp dword ptr [esi+4], 0x14", "je 1f", "cmp dword ptr [esi+4], 0x18", "je 1f",
            "cmp dword ptr [esi+4], 0x43", "jne 2f", "1:", "and dword ptr [{tech_tree}+8], 0xff", "2:",
            "cmp dword ptr [esi+4], 0x61", "jne 3f", "and dword ptr [{tech_tree}], 0xff", "3:",
            "cmp dword ptr [esi+4], 0x1f", "jne 6f", "cmp dword ptr [esi], 0x134", "jne 6f",
            "lea edi, dword ptr [{tech_tree}+4]", "mov ecx, 0x100", "4:", "dec ecx", "cmp byte ptr [edi], 0", "lea edi, [edi+1]", "je 5f",
            "test ecx, ecx", "jnz 4b", "jmp 6f", "5:", "push eax", "xor eax, eax", "rep stosb", "pop eax", "6:",
            "pop ecx", "pop edi", "pop esi", "ret"])).game()),
        ("tech_tree_destruct".to_owned(), g(0, rl(&["ret"])).this().game()),
    ]
}

pub fn module() -> Module {
    let guests = common::distinct(&[&["thiscall0", "thiscall1", "advisor_kind", "popup_text", "art_size", "surface_color_key", "drawing_pixels", "drawing_ok1", "drawing_pitch", "drawing_width", "drawing_height"][..], &engine_surface_text::guests()].concat());
    let kinds = vec![
        kind("tree-form", 3, &guests).wide().files(),
        KindDecl::new("tree-tech", TECH_EDGES),
        KindDecl::new("tree-place", 1),
        KindDecl::new("tree-goal", 1),
        KindDecl::new("tree-char", 1),
        KindDecl::new("tree-key", 1),
        KindDecl::new("tree-button", 1),
        KindDecl::new("tree-x", 1),
        KindDecl::new("tree-y", 1),
        kind("tree-row", 1, &guests).wide().files(),
        KindDecl::new("tree-order", 1),
        kind("tree-ring", 1, &guests).wide().files(),
        KindDecl::new("tree-flags", 1),
        KindDecl::new("tree-mp", 1),
        KindDecl::new("tree-mp-player", 1),
        KindDecl::new("tree-object", 1),
        KindDecl::new("tree-object-surface", 1),
    ];
    let mut m = common::module("advisor_tree", kinds, |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    });
    m.stubs = Some(|| Contribution { module: "ui.advisor_tree", game_stubs: stubs(), ..Contribution::default() });
    m
}
