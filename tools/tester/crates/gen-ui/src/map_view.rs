//! The map's view (civ3/ui/map_renderer.cpp, map_view.cpp and animator.cpp).
//!
//! - map-view: the map_zoomed byte, 0 or 1, and the map-world's own vtable (`Ctx::map_words`),
//!   whose lookups of a tile are copies of the game's (map_tile_xy, map_tile_unchecked) and whose zoom
//!   (slot 0x28) reads the map_zoomed byte as the game's does, which every drawing asks; it needs a
//!   map-world before it;
//! - map-view-wide: map-view whose vtable has copies of the game's neighbour index (slot 0x70, map_neighbor_index)
//!   and scenario record accessor (0x8c, map_scenario_record) too, which the fog asks of a city screen's tiles and
//!   the resources' layer of a resource's GOOD record;
//! - map-renderer: the renderer (map_renderer.h), its vtable's slots that the hand-written ones call
//!   callbacks of their arguments, of the map global, its grid and a mode's range shown or not, the range
//!   small and around a tile on the map or off it;
//! - art-renderer: the renderer of map-renderer whose art is read anew (slot 72): the picture that
//!   pcx_read's stub gives (marks::hall_of_fame::HOF_IMAGE) a jgl surface whose pixels are the fog's own (so that
//!   copying the exe's fog over them changes nothing) and whose width and height are a few cells of the
//!   resources' or none, and the old cells' arrays none or an object whose deleting destructor is a
//!   callback;
//! - map-surface: a surface (pcx.h) whose jgl surface's slots that the drawing calls (the clip's reset
//!   and copy, the tint) are callbacks, or that has none now and then;
//! - map-layers: the layers of a tile to draw (slot 19's), those real games draw (LAYERS);
//! - view-x, view-y: a tile of the map-world to draw, as the renderer's slots are called with wrapped
//!   places on the map: mostly any, else on an edge; around-x and around-y, the tile that slot 21 draws
//!   around, the same or -1 for none, as the screen's drawing asks;
//! - map-view-unlaid: a map view-world's view as its constructor leaves it (no points, no records) or an
//!   earlier lay-out (its records new[]'s), for map_view_lay_out; map-view-record, one of a map-view-world's
//!   tile records; lay-out-width and lay-out-height, the sizes its callers pass, in their pairs;
//! - map-view-drawn: a map-view-world's view as map_view_lay_out and the draws before leave it for
//!   map_view_draw: its size from its box's by the map's shape, its place, its terrain or territory shown, laid out
//!   since its last draw or not, and its target the main interface's surface (map-view-target's); with the main
//!   screen's list of tiles to redraw (map_list), of places on the map, its view's tiles (screen_tile_left to
//!   _bottom) and the game's debug bits (game+0x28);
//! - map-view-target, map-view-box and map-view-draw-flags: what map_view_draw's callers pass: the main
//!   interface's surface or the replay screen's, the navigator's or the replay's rectangle,
//!   and 0 (main_gui_draw_navigator's paint, 0x0055371c), 1 (the navigator's button, 0x005579ea) or 0x11 (the
//!   replay's, 0x0058e39e, 0x0058e774, 0x0058fdd0);
//! - rect-deflate-dx, rect-deflate-dy: what rect_deflate's callers pass, 0x1a and 0xc (main_gui_draw_navigator's
//!   0x00553530 to 0x00553566, map_view_lay_out's);
//! - tile-px, tile-py: a tile's place on the surface that the renderer's slots draw it at, on a screen of
//!   1024 by 768 or a tile past its edges (TILE_PX, TILE_PY);
//! - city-hud: the main screen of the cities' boxes (map_view.cpp's main_screen_draw_city_hud) in a
//!   city-world (city_queries), which it needs before it: its player one of the world's cities' owners
//!   mostly, its fonts, the tiles it shows around the world's map; the world's cities named, their food,
//!   growth, governor and size small, and the game's preferences and debug bits those the boxes test;
//! - animator: the animator (animator.h) of the main screen global, with a few timers, animations on the
//!   map-world's tiles and map messages, its flags of what to draw, the frame's clock and the screen's
//!   middle tile where it last drew the map or elsewhere.

use civ3_gen::args::{Kind, Val};
use civ3_gen::state::{Sparse, M32};
use civ3_gen_controls::ui_parts::begin;
use civ3_gen_cities::city_turn::{citizens, ctzn_records, CITY_CITIZENS};
use civ3_gen_core::registry::{CopyRule, KindDecl, Module};
use civ3_gen_engine::common::{self, kind, *};
use civ3_gen_stubs::consts::{ART_PIXELS, ART_SIZE, MAP_ZOOMED as MAP_ZOOMED_AT};
use civ3_gen_stubs::marks::hall_of_fame::HOF_IMAGE;
use civ3_gen_units::city_queries::{self as cq, CityQuery};
use civ3_gen_units::{pick, place as place_bytes, place_sparse, read32};
use civ3_gen_world::cx::Cx;
use civ3_gen_world::objects::{WorldMap, MAP_WRAP};
use civ3_gen_world::world;

use crate::ui::set_map_word;

// The renderer's slots (map_renderer.h's MapRenderer::Slot) and the callbacks of their arguments.
const RENDERER_SLOTS: Slots = &[
    (0x14, "thiscall0"),
    (0x18, "thiscall6"),
    (0x1C, "thiscall6"),
    (0x20, "thiscall5"),
    (0x24, "thiscall6"),
    (0x28, "thiscall6"),
    (0x2C, "thiscall6"),
    (0x30, "thiscall6"),
    (0x34, "thiscall6"),
    (0x38, "thiscall6"),
    (0x3C, "thiscall6"),
    (0x40, "thiscall6"),
    (0x44, "thiscall5"),
    (0x48, "thiscall5"),
    (0x4C, "thiscall8"),
    (0x50, "thiscall7"),
    (0x54, "thiscall8"),
    (0x58, "thiscall6"),
    (0x5C, "thiscall4"),
    (0x60, "thiscall7"),
    (0x64, "thiscall6"),
    (0x68, "thiscall6"),
    (0x6C, "thiscall4"),
    (0x70, "thiscall6"),
    (0x74, "thiscall6"),
    (0x78, "thiscall6"),
    (0x7C, "thiscall6"),
    (0x80, "thiscall6"),
    (0x84, "thiscall7"),
    (0x88, "thiscall4"),
    (0x8C, "thiscall5"),
    (0x90, "thiscall5"),
    (0x94, "thiscall6"),
    (0x98, "thiscall5"),
    (0x9C, "thiscall5"),
    (0xA0, "thiscall5"),
    (0xA4, "thiscall3"),
    (0xA8, "thiscall6"),
    (0xAC, "thiscall5"),
    (0xB0, "thiscall5"),
    (0xB4, "thiscall5"),
    (0xB8, "thiscall6"),
    (0xBC, "thiscall4"),
    (0xC0, "thiscall4"),
    (0xC4, "thiscall4"),
    (0xC8, "thiscall4"),
    (0xCC, "thiscall5"),
    (0xD0, "thiscall4"),
    (0xD4, "thiscall4"),
    (0xD8, "thiscall6"),
    (0xDC, "renderer_draw_border"),
    (0xE0, "thiscall6"),
    (0xE4, "thiscall6"),
    (0xE8, "thiscall4"),
    (0xEC, "thiscall5"),
    (0xF0, "thiscall4"),
    (0xF4, "thiscall5"),
    (0xF8, "thiscall5"),
    (0xFC, "thiscall5"),
    (0x100, "thiscall4"),
    (0x104, "thiscall6"),
    (0x108, "thiscall6"),
    (0x11C, "thiscall3"),
];
const RENDERER_SIZE: usize = 0x3EB4;
const RENDERER_GRID: usize = 0x2B8;
const RENDERER_GRID_COLOR: usize = 0x2C0;
const RENDERER_RANGE: usize = 0x2D0;
// The resources' cells and their shadows', arrays of sprites (slot 72).
const RENDERER_CELLS: i64 = 0x3EAC;
// The map's vtable: its zoom and its lookups of a tile (territory's).
const MAP_ZOOMED: i64 = 0x28;
const MAP_TILE_XY: i64 = 0x30;
const MAP_TILE_UNCHECKED: i64 = 0x34;
const MAP_SLOTS: i64 = 0x38 / 4;
const MAP_NEIGHBOR_INDEX: i64 = 0x70;
const MAP_RECORD: i64 = 0x8C;
// A surface, whole (pcx.h's Surface, whose text style the boxes set at 0x6c to 0x9c), and the slots of
// its jgl surface that the drawing calls.
const SURFACE_SIZE: usize = 0x2B8;
const JGL_RESET_CLIP: i64 = 0xC4;
const JGL_GET_CLIP: i64 = 0xC8;
const JGL_TINT: i64 = 0x48;
// The main screen (ui's), its surface, player, tiles shown, middle tile and fonts.
const SCREEN_SURFACE: i64 = 0x274;
const SCREEN_PLAYER: i64 = 0x4DBC;
const SCREEN_TILES: i64 = 0x4E70;
const SCREEN_CENTER: i64 = 0x4E98;
const SCREEN_FONTS: i64 = 0x4EB0;
// A city's (city.h) name, food, governor, yields, size and order.
const CITY_NAME: i64 = 0x1E0;
const CITY_FOOD: i64 = 0x40;
const CITY_GOVERNOR: i64 = 0x34;
const CITY_SURPLUS: i64 = 0x250;
const CITY_SIZE: i64 = 0x138;
const CITY_ORDER: i64 = 0x4C;
const PLAYER_ESPIONAGE_2: i64 = 0x1884;
// The game's preferences and debug bits.
const GAME_PREFERENCES: i64 = 0x20;
const GAME_DEBUG_BITS: i64 = 0x28;
const GAME_DIFFICULTY: i64 = 0x2C;
// The animator (animator.h) and an animation's fields that it reads.
const ANIMATOR_SIZE: usize = 0x1AF0;
const ANIMATION_SIZE: usize = 0x190;
const ANIMATION_X: usize = 0x10;
const ANIMATION_KIND: usize = 0x24;
const ANIMATION_SHOWN: usize = 0xE4;
const ANIMATION_EXTRA: usize = 0x184;
const MESSAGE_SIZE: usize = 0x170;
// The layers that real games draw (slot 19's bits): the rivers' 2 or 4 (slot 15's, by what blocks them),
// 9, the units' 0x100, and the info dialog's tile, 0x1fef0 (0x005f461b), which between them set and
// clear each layer's bit.
const LAYERS: [i64; 5] = [2, 4, 9, 0x100, 0x1FEF0];

fn world_map(cx: &Cx, base: &str) -> WorldMap {
    cx.ctx.world_map.clone().unwrap_or_else(|| panic!("a {base} needs a map-world for its map"))
}

fn map_view(cx: &mut Cx, edge: Option<usize>, wide: bool) -> R<i64> {
    // The centring of the map on a pixel reads only the map's size, wrap flags and zoom, of the plain map's
    // sizes and flags (objects::map_object), which a world's small maps and flags never reach.
    if cx.ctx.function != "main_screen_scroll_to" {
        world_map(cx, "map-view");
    }
    let n = if wide { MAP_RECORD / 4 + 1 } else { MAP_SLOTS };
    let mut slots: Vec<i64> = (0..n).map(|_| cx.rng.getrandbits(32)).collect();
    if wide {
        slots[(MAP_NEIGHBOR_INDEX / 4) as usize] = entry(cx, "copy:map_neighbor_index");
        slots[(MAP_RECORD / 4) as usize] = entry(cx, "copy:map_scenario_record");
    }
    slots[(MAP_ZOOMED / 4) as usize] = entry(cx, "map_zoom");
    cx.st.write(MAP_ZOOMED_AT, &d(cx.places["map_zoomed"]));
    slots[(MAP_TILE_XY / 4) as usize] = entry(cx, "copy:map_tile_xy");
    slots[(MAP_TILE_UNCHECKED / 4) as usize] = entry(cx, "copy:map_tile_unchecked");
    let t = place_bytes(cx, &words(&slots))?;
    set_map_word(cx, 0, t);
    Ok(match edge {
        Some(e) => e as i64,
        None => cx.rng.randrange_to(2),
    })
}

fn renderer(cx: &mut Cx, edge: Option<usize>, at: Option<i64>) -> R<i64> {
    let m = world_map(cx, "map-renderer");
    if cx.ctx.function == "map_renderer_draw_terrain" {
        // Generated maps can draw polar icecaps (map.h's flag 4), on their first and last two rows when
        // they do not wrap north to south.
        let flags = m.flags | 4;
        cx.ctx.world_map.as_mut().unwrap().flags = flags;
        set_map_word(cx, MAP_WRAP / 4, flags);
    }
    // The players' eras, one of the four (players[].era's limit), which the buildings' pictures are of.
    players_eras(cx);
    let vtable = table(cx, RENDERER_SLOTS)?;
    let mut data = Sparse::new(RENDERER_SIZE);
    data.put(0, &d(vtable));
    let e = match edge {
        Some(e) => e,
        None => pick(cx.rng, &[6.0, 3.0, 1.0]),
    };
    let (grid, shown) = match edge {
        Some(_) => [(1, 1), (0, 0), (1, 0)][e],
        None => {
            let grid = cx.rng.randrange_to(2);
            (grid, cx.rng.randrange_to(2))
        }
    };
    let rx = if e != 2 { cx.rng.randrange(-1, m.width + 1) } else { cx.rng.getrandbits(32) };
    let ry = if e != 2 { cx.rng.randrange(-1, m.height + 1) } else { cx.rng.getrandbits(32) };
    data.put(RENDERER_GRID, &words(&[grid, shown]));
    // The grid's and the range's colours as the renderer's init sets them (0x00604320), each with its 1
    // after it: RGB555's, as jgl's IsRGB565 answers 0 (jgl/include/jgl/surface.h, SurfaceFormat).
    data.put(RENDERER_GRID_COLOR, &words(&[0x8000318C, 1, 0x80007C00, 1]));
    let mode = cx.rng.choice(&[0, 1, 2, 3, M32]);
    let flags = cx.rng.getrandbits(32);
    data.put(RENDERER_RANGE, &words(&[mode, rx, ry, flags, cx.places["map"]]));
    // No city screen open (its city, which the fog reads; its test sets one below now and then), and the
    // resources' arrays of sprites, which the resource's drawing only indexes (map_renderer_load_images
    // allocates them).
    data.put(0x3E94, &d(0));
    // Its area on the screen, as its one start-up sets it (map_renderer_init, 0x004c3080: 0, 0 and the screen's
    // size).
    let crate::ui::Screen(w, h) = crate::ui::screen(cx);
    data.put(0x3E9C, &words(&[0, 0, w, h]));
    data.put(0x3EAC, &words(&[place_bytes(cx, &[0; 0x2C])?, place_bytes(cx, &[0; 0x2C])?]));
    if cx.ctx.function == "map_renderer_draw_border" {
        // The players' colours and the palettes by colour, as the foreign advisor's world has them: each its
        // jgl palette at 4, whose slot 0x10 gives the entries asked for, or none.
        let palette_table = table(cx, &[(0x10, "thiscall3")])?;
        let jgl_palette = place_bytes(cx, &d(palette_table))?;
        let with = place_bytes(cx, &words(&[0, jgl_palette]))?;
        let without = place_bytes(cx, &words(&[0, 0]))?;
        let palettes: Vec<i64> = (0..32).map(|_| cx.rng.choice(&[with, with, with, without])).collect();
        cx.st.write(cx.places["player_palettes"], &words(&palettes));
        // The border's own palette's jgl palette, which its make gives (marks::ui::MADE_PALETTE): its slot 0x14
        // takes the two colours.
        let made_table = table(cx, &[(0x14, "thiscall3")])?;
        let made = place_bytes(cx, &d(made_table))?;
        cx.st.write32(civ3_gen_stubs::marks::ui::MADE_PALETTE, made);
        let players = cx.places["players"];
        for p in 0..32 {
            cx.st.write32(players + 0x20E4 * p + 0x10F8, cx.rng.randrange_to(31));
        }
    }
    if let Some(list) = match cx.ctx.function.as_str() {
        "map_renderer_draw_outpost" => Some("outpost_list"),
        "map_renderer_draw_radar" => Some("radar_tower_list"),
        _ => None,
    } {
        // The list of its buildings by id, each with its owner (tile.h's MapBuilding), none now and then a slot,
        // and the tiles' buildings (the tile's 0x1c), none or one of the list or past it.
        let n = cx.rng.randrange(1, 4);
        let mut slots = Vec::new();
        for _ in 0..n {
            let mut b = vec![0u8; 0x40];
            b[0x2C] = cx.rng.randrange_to(32) as u8;
            let at = place_bytes(cx, &b)?;
            slots.extend([M32, if cx.rng.random() < 0.05 { 0 } else { at + 0x1C }]);
        }
        let at = place_bytes(cx, &words(&slots))?;
        let list = cx.places[list];
        cx.st.write32(list + 4, at);
        cx.st.write32(list + 0x10, n - 1);
        let tiles: Vec<i64> = m.pool.iter().copied().chain([m.dummy]).collect();
        for t in tiles {
            let id = if cx.rng.random() < 0.3 { M32 } else { cx.rng.randrange_to(n + 1) };
            cx.st.write(t + 0x1C, &(id as u16).to_le_bytes());
        }
    }
    let tiles: Vec<i64> = m.pool.iter().copied().chain([m.dummy]).collect();
    if cx.ctx.function == "map_renderer_draw_fog" && cx.rng.random() < 0.6 {
        // The rectangle's corners' tile (main_screen_tile_from_point's): at or past the map's far edges, which it
        // wraps where the map does and else leaves off the map (main_screen_view.cpp).
        let side = |cx: &mut Cx, size: i64, wraps: bool| {
            let any = cx.rng.randrange_to(size);
            cx.rng.choice(&[size - 1, if wraps { any } else { size }, any])
        };
        let x = side(cx, m.width, m.flags & 1 != 0);
        let y = side(cx, m.height, m.flags & 2 != 0);
        if x | y != 0 {
            cx.ctx.point_tile = x | y << 16;
        }
    }
    match cx.ctx.function.as_str() {
        "map_renderer_draw_territory" => {
            // Each tile's owner (tile.h's territory byte): none (0) or a player's (invariants::tile).
            for &t in &tiles {
                let any = cx.rng.randrange_to(32);
                cx.st.write(t + 0x5, &[cx.rng.choice(&[0, 1, 2, any]) as u8]);
            }
        }
        "map_renderer_draw_resources" => {
            // Each tile's resource, none or one of the test's 26 GOOD records (invariants.rs, the_map).
            for &t in &tiles {
                let r = if cx.rng.random() < 0.4 { -1 } else { cx.rng.randrange_to(26) };
                cx.st.write(t + 0x8, &d(r));
            }
        }
        "map_renderer_draw_city_and_victory" => {
            // Each tile's city and victory location (victory_location), none (-1) or an id.
            for &t in &tiles {
                for at in [0x1A, 0x22] {
                    let id = if cx.rng.random() < 0.5 { -1 } else { cx.rng.randrange_to(8) };
                    cx.st.write(t + at, &(id as i16).to_le_bytes());
                }
            }
        }
        "map_renderer_draw_fog" if cx.rng.random() < 0.5 => {
            // The city screen's city, which its form sets on the map's renderer (0x0041b7a4, 0x0041bb8f,
            // 0x0041bd8d: the form's city at 0x19ec), on the map; and the tiles its owner holds or not, which
            // the city controls.
            let owner = cx.rng.randrange(1, 4);
            let (x, y) = (cx.rng.randrange_to(m.width), cx.rng.randrange_to(m.height));
            let id = cx.rng.randrange_to(8);
            let city = civ3_gen_units::city_queries::city_object(cx.rng, id, x, y, owner, 0, 0);
            let at = civ3_gen_units::place_sparse(cx, &city)?;
            data.put(0x3E94, &d(at));
            for &t in &tiles {
                cx.st.write(t + 0x5, &[cx.rng.choice(&[0, owner]) as u8]);
            }
        }
        _ => {}
    }
    if matches!(cx.ctx.function.as_str(), "map_renderer_draw_screen" | "map_renderer_draw_changed") {
        // Its surface part (it derives from a surface, its own fields from 0x2b8): a drawing world's live
        // surface's, which its fill, its copies and its jgl surface's changed rectangles (slot 0xd4) take.
        let surface = civ3_gen_engine::drawing::value_int(cx, "drawing-surface-live", None)?;
        for k in 1..0x2B8 / 4 {
            data.put(4 * k as usize, &d(read32(cx.st, surface + 4 * k)));
        }
    }
    if cx.ctx.function == "map_renderer_draw_ruins" {
        // The ruins' three sprites as the units' art cuts them (interface_art.cpp): a third of
        // Art\Cities\destroy.pcx's width and its height, 501 by 95 in the install, a mod's own else.
        let (w, h) = if cx.rng.random() < 0.8 { (167, 95) } else { (cx.rng.randrange(1, 300), cx.rng.randrange(1, 200)) };
        let sprites = cx.places["destroyed_city_sprites"];
        for k in 0..3 {
            cx.st.write(sprites + 0x2C * k + 0x18, &words(&[w, h]));
        }
    }
    if let Some(at) = at {
        cx.st.write_sparse(at, &data);
        return Ok(at);
    }
    place_sparse(cx, &data)
}

/// Each player's era, 0 to 3, in its record and in the tester's own copy of the field where it keeps one.
fn players_eras(cx: &mut Cx) {
    const PLAYER_SIZE: i64 = 0x20E4;
    const PLAYER_ERA: i64 = 0xF4;
    let players = cx.places["players"];
    let split = cx.places.get("players_era").copied().filter(|a| *a != players + PLAYER_ERA);
    for p in 0..32 {
        let era = cx.rng.randrange_to(4);
        cx.st.write32(players + PLAYER_SIZE * p + PLAYER_ERA, era);
        if let Some(a) = split {
            cx.st.write32(a + PLAYER_SIZE * p, era);
        }
    }
}

/// A jgl surface of the slots that the drawing calls, or none now and then.
fn jgl_surface(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let has = match edge {
        Some(e) => e == 0,
        None => cx.rng.random() < 0.9,
    };
    if !has {
        return Ok(0);
    }
    let clip = place_bytes(cx, &words(&[0, 0, 1024, 768]))?;
    let vtable = table(cx, &[(JGL_RESET_CLIP, "thiscall0"), (JGL_GET_CLIP, "drawing_get_clip"), (JGL_TINT, "thiscall3")])?;
    let mut bytes = words(&[vtable, 0, clip]);
    bytes.resize(12 + 0x34, 0);
    place_bytes(cx, &bytes)
}

fn art_renderer(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    // The game's renderer, a global object (map_renderer) larger than the data region, whose sprites
    // its art's load cuts at offsets up to 0x21000 (map_renderer.cpp's runs).
    let grid = cx.places["map_renderer"];
    let a = renderer(cx, edge, Some(grid))?;
    // Its pictures are the game's, which it reads unchecked (a failed read leaves no picture to copy
    // into): read as they are.
    cx.ctx.pcx_reads_hold = true;
    // The load cuts the resources' sprites into the arrays it allocates unchecked
    // (map_renderer_load_images), as the game's code would only with memory run out: its allocations hold.
    cx.ctx.allocations_hold = true;
    let image = table(cx, &[(0x10, "art_pixels"), (0xD8, "art_size"), (0xDC, "art_size")])?;
    let mut bytes = d(image).to_vec();
    bytes.resize(0x40, 0);
    let at = place_bytes(cx, &bytes)?;
    cx.st.write(HOF_IMAGE, &d(at));
    cx.st.write(ART_PIXELS, &d(cx.places["fog_pixels"]));
    cx.st.write(ART_SIZE, &d(cx.rng.choice(&[0, 49, 50, 100, 160])));
    let old = table(cx, &[(0, "thiscall1")])?;
    for at in [RENDERER_CELLS, RENDERER_CELLS + 4] {
        let v = if cx.rng.random() < 0.5 { 0 } else { place_bytes(cx, &d(old))? };
        cx.st.write(a + at, &d(v));
    }
    Ok(a)
}

fn surface(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let mut data = Sparse::new(SURFACE_SIZE);
    data.put(4, &d(jgl_surface(cx, edge)?));
    place_sparse(cx, &data)
}

fn city_hud(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let q = cx.ctx.get::<CityQuery>().expect("a city-hud needs a city-world before it").clone();
    let m = world_map(cx, "city-hud");
    let (w, h) = (m.width, m.height);
    let a = place(cx, 0x5000)?;
    let e = match edge {
        Some(e) => e,
        None => pick(cx.rng, &[6.0, 2.0, 1.0]),
    };
    let player = if e == 0 {
        cx.rng.choice(&q.city_owners)
    } else {
        [0, cx.rng.randrange_to(4), 31][e]
    };
    cx.st.write(a + SCREEN_PLAYER, &d(player));
    // Its own surface, which the boxes draw on without one.
    let jgl = jgl_surface(cx, None)?;
    cx.st.write(a + SCREEN_SURFACE + 4, &d(jgl));
    let tiles = [cx.rng.randrange(-2, 2), cx.rng.randrange_to(w), cx.rng.randrange(-2, 2), cx.rng.randrange_to(h)];
    cx.st.write(a + SCREEN_TILES, &words(&tiles));
    let x = cx.rng.randrange(-4, 2 * w + 4);
    let y = cx.rng.randrange(-4, 2 * h + 4);
    cx.st.write(a + SCREEN_CENTER, &words(&[x, y]));
    // Its fonts, as font_get's stub gives one: its 4 itself, its 8 a size.
    let mut fonts = [0; 2];
    for f in &mut fonts {
        *f = place(cx, 0x10)?;
        cx.st.write(*f + 4, &words(&[*f, 10]));
    }
    let between = cx.rng.getrandbits(32);
    cx.st.write(a + SCREEN_FONTS, &words(&[fonts[0], between, fonts[1]]));
    // The names of the records a city's order is of, which its box appends to its text: a BLDG's at 0x44
    // and a PRTO's at 8, of their 32 bytes.
    let long = [b'x'; 31];
    for (at, size, off, n) in [(q.buildings_at, cq::BUILDING_SIZE, 0x44, q.n), (q.types_at, cq::TYPE_SIZE, 8, q.types)] {
        for i in 0..n {
            let name: &[u8] = cx.rng.choice(&[&b""[..], b"Granary", &long]);
            cx.st.write(at + size * i + off, &[name, &[0]].concat());
        }
    }
    let longer = [b'x'; 23];
    for city in &q.cities {
        let city = *city;
        let name: &[u8] = cx.rng.choice(&[&b""[..], b"Rome", b"A city of a long name", &longer]);
        cx.st.write(city + CITY_NAME, &[name, &[0]].concat());
        // Its governor's settings, bits 0 to 6.
        let any = cx.rng.getrandbits(7);
        let v = cx.rng.choice(&[0, 1, 0x10, 0x11, any]);
        cx.st.write(city + CITY_GOVERNOR, &d(v));
        let v = cx.rng.choice(&[0, 3, 10, 40, -1]);
        cx.st.write(city + CITY_FOOD, &d(v));
        let v = cx.rng.choice(&[0, 1, 2, 5, -1, -3]);
        cx.st.write(city + CITY_SURPLUS, &d(v));
        let v = cx.rng.choice(&[1, 3, 7, 12, 25]);
        cx.st.write(city + CITY_SIZE, &d(v));
        // Its shields toward an improvement beyond its order's (city.h, 0x3b8), which the turns to build an
        // improvement add.
        let v = cx.rng.choice(&[0, 0, 0, 10, 24, 48]);
        cx.st.write(city + 0x3B8, &d(v));
        // Its order, whose name the box shows: of a record the world has, an improvement (1) only where it
        // has buildings, else a unit (2) or none (0), as city_screen's.
        let kinds: &[i64] = if q.n != 0 { &[0, 1, 2, 2] } else { &[0, 2, 2] };
        let kind = cx.rng.choice(kinds);
        let record = match kind {
            1 => cx.rng.randrange_to(q.n),
            2 => cx.rng.randrange_to(q.types),
            _ => 0,
        };
        cx.st.write(city + CITY_ORDER, &words(&[record, kind]));
        // Its citizens, whose specialists' shields the turns to build add.
        let list = citizens(cx, 6, city)?;
        cx.st.write(city + CITY_CITIZENS, &list);
    }
    let records = ctzn_records(cx.rng);
    let at = place_sparse(cx, &records)?;
    cx.st.write(cx.places["scenario_citizens"], &d(at));
    // The players' second espionage (player.h's espionage[1]), whose slot 0x14 says whether the screen's
    // player's city shows its icon.
    for k in 0..cq::PLAYERS {
        let t = table(cx, &[(0x14, "thiscall0")])?;
        cx.st.write(cx.places["players"] + cq::PLAYER_SIZE * k + PLAYER_ESPIONAGE_2, &d(t));
    }
    let game = cx.places["game"];
    let v = world::preferences(cx.rng, &world::PREFERENCE_BITS);
    cx.st.write(game + GAME_PREFERENCES, &d(v));
    let v = cx.rng.choice(&[0, 4, 8, 0xC]);
    cx.st.write(game + GAME_DEBUG_BITS, &d(v));
    let v = cx.rng.randrange_to(3);
    cx.st.write(game + GAME_DIFFICULTY, &d(v));
    let mut difficulties = Sparse::new(0x7C * 3);
    for k in 0..3 {
        difficulties.put(0x7C * k + 0x68, &d(cx.rng.choice(&[10, 12, 20, 4, 1])));
    }
    let at = place_sparse(cx, &difficulties)?;
    cx.st.write(cx.places["scenario_difficulties"], &d(at));
    Ok(a)
}

fn animator(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let m = world_map(cx, "animator");
    let e = match edge {
        Some(e) => e,
        None => pick(cx.rng, &[6.0, 2.0, 2.0]),
    };
    let mut data = Sparse::new(ANIMATOR_SIZE);
    data.put_le(0, cx.rng.choice(&[0, 1, 1000, 3579545, -1]), 8);
    // The timers: objects whose 0x20 is below 0 when spent, now and then none.
    let n = cx.rng.randrange_to(5);
    let mut timers = Vec::with_capacity(n as usize);
    for _ in 0..n {
        let mut timer = Sparse::new(0x24);
        timer.put_u32(0x20, cx.rng.choice(&[-1, 0, 5, -100]));
        timers.push(if cx.rng.random() < 0.1 { 0 } else { place_sparse(cx, &timer)? });
    }
    data.put(8, &words(&timers));
    data.put_u32(0x1008, timers.len() as i64);
    data.put_u32(0x180C, cx.rng.choice(&[0, 0, 1, -1]));
    // The map's messages, shown or not, of their times.
    let n = cx.rng.randrange_to(4);
    let mut messages = Vec::with_capacity(n as usize);
    for _ in 0..n {
        let mut msg = Sparse::new(MESSAGE_SIZE);
        msg.put(0x25, &[cx.rng.randrange_to(2) as u8]);
        let when = cx.rng.getrandbits(32);
        let long = cx.rng.choice(&[0, 1000, M32]);
        msg.put(0x168, &words(&[when, long]));
        messages.push(place_sparse(cx, &msg)?);
    }
    data.put(0x1810, &words(&messages));
    data.put_u32(0x18D8, messages.len() as i64);
    // The animations, a vector of pointers: on the map's tiles mostly.
    let n = cx.rng.randrange_to(4);
    let mut animations = Vec::with_capacity(n as usize);
    for _ in 0..n {
        let mut an = Sparse::new(ANIMATION_SIZE);
        let x = if cx.rng.random() < 0.9 { cx.rng.randrange_to(m.width) } else { cx.rng.randrange(-2, m.width + 2) };
        let y = if cx.rng.random() < 0.9 { cx.rng.randrange_to(m.height) } else { cx.rng.randrange(-2, m.height + 2) };
        an.put(ANIMATION_X, &words(&[x, y]));
        an.put_u32(ANIMATION_KIND, cx.rng.choice(&[0, 1, 1, 3, 6]));
        an.put_u32(ANIMATION_SHOWN, cx.rng.choice(&[0, 1, 1, 1]));
        an.put(ANIMATION_EXTRA, &[cx.rng.randrange_to(2) as u8]);
        animations.push(place_sparse(cx, &an)?);
    }
    let mut bytes = words(&animations);
    bytes.extend_from_slice(&[0; 4]);
    let items = place_bytes(cx, &bytes)?;
    let end = items + 4 * animations.len() as i64;
    data.put(0x18E0, &words(&[items, end, end]));
    let flags: [u8; 4] = match edge {
        Some(_) => [[1, 1, 0, 1], [0, 0, 0, 0], [0, 1, 1, 0]][e],
        None => std::array::from_fn(|_| cx.rng.randrange_to(2) as u8),
    };
    data.put(0x190C, &flags);
    let v = if e != 0 { cx.rng.choice(&[0, 1, 1]) } else { 1 };
    data.put(0x1918, &[v]);
    data.put(0x1919, &[cx.rng.choice(&[0, 0, 1])]);
    // The middle tile where it last drew the map: mostly the screen's, which the entry's globals set to 0
    // to 2.
    let x = cx.rng.randrange_to(3);
    let y = cx.rng.randrange_to(3);
    data.put(0x1AD4, &words(&[x, y]));
    // The renderer, the main screen's global one: its slot that draws the screen's tiles a callback, and
    // its view's offsets.
    let renderer = cx.places["map_renderer"];
    write_table(cx, renderer, &[(0x11C, "thiscall3")])?;
    let offsets: Vec<i64> = (0..4).map(|_| cx.rng.choice(&[0, 0x40, 0x200, -0x40])).collect();
    cx.st.write(renderer + 0x3E9C, &words(&offsets));
    data.put_le(0x1AE0, cx.rng.getrandbits(40), 8);
    place_sparse(cx, &data)
}

/// The animator's units whose moves are being animated (animator.h's `moving`, which 0x004f0290 adds to, up
/// to 0x200): a few units, and the unit one asks to take out, mostly one of them (its callers add it before,
/// unit_animate_move's), now and then another.
#[derive(Clone)]
struct Moving(Vec<i64>);

fn moving_animator(cx: &mut Cx) -> R<i64> {
    let mut data = Sparse::new(ANIMATOR_SIZE);
    let n = cx.rng.choice(&[0, 1, 2, 3, 5]);
    let units: Vec<i64> = (0..n).map(|_| place(cx, 0x40)).collect::<R<_>>()?;
    data.put(0x100C, &words(&units));
    data.put_u32(0x180C, n);
    cx.ctx.set(Moving(units));
    place_sparse(cx, &data)
}

/// An animation that the animator draws (animator_update's, whose art is loaded): its place on the map, and
/// its FLC player (its 0x58) with a frame, its sprite of a size and an origin.
fn frame_animation(cx: &mut Cx) -> R<i64> {
    let mut an = Sparse::new(ANIMATION_SIZE);
    an.put(0x18, &words(&[cx.rng.randrange_to(0x2000), cx.rng.randrange_to(0x1000)]));
    an.put_u32(0x58 + 4, 1);
    let (w, h) = (cx.rng.choice(&[40, 64, 128]), cx.rng.choice(&[40, 64, 96]));
    let (uw, uh) = (w + cx.rng.choice(&[0, 0, 8]), h + cx.rng.choice(&[0, 0, 6]));
    let (ox, oy) = (cx.rng.randrange(-8, 9), cx.rng.randrange(-8, 9));
    an.put(0x58 + 8, &[0; 0x2C]);
    an.put(0x58 + 8 + 0x10, &words(&[uw, uh, w, h, ox, oy]));
    place_sparse(cx, &an)
}

/// The animator with its views (animator.h's `views`, the middle tile's places and those a map's width or
/// height back, which animator_update sets): places on the screen's scale of the map's pixels.
fn view_animator(cx: &mut Cx) -> R<i64> {
    let mut data = Sparse::new(ANIMATOR_SIZE);
    let views: Vec<i64> = (0..8).map(|_| cx.rng.randrange(-0x2000, 0x2000)).collect();
    data.put(0x191C, &words(&views));
    place_sparse(cx, &data)
}

/// The animator with its marker (its 0x193c, an animation the start-up loads): its art's palette object,
/// which animation_player_palette's stub answers, and its FLC player (its 0x58) with its frame's sprite, of a
/// size and its jgl sprite, which draws it blended (its slot 0x8c) and scaled (0x88); and its battle flags,
/// whose bit 1 a battle's set-up sets.
fn marker_animator(cx: &mut Cx) -> R<i64> {
    let a = place(cx, ANIMATOR_SIZE as i64)?;
    cx.st.write(a + 0x1914, &d(cx.rng.choice(&[0, 0, 1, 2, 3])));
    let marker = a + 0x193C;
    let info = place(cx, 0x80)?;
    let palette = place(cx, 4)?;
    cx.st.write(info + 0x78 + 4, &d(palette));
    cx.st.write(marker + 0xE4, &d(info));
    cx.st.write(marker + 0x58 + 4, &d(1));
    let (w, h) = (cx.rng.choice(&[32, 64, 96]), cx.rng.choice(&[32, 48, 64]));
    cx.st.write(marker + 0x58 + 8, &[0u8; 0x2C]);
    cx.st.write(marker + 0x58 + 8 + 0x10, &words(&[w, h, w, h, 0, 0]));
    let frame = table(cx, &[(0x8C, "drawing_ok6"), (0x88, "drawing_ok9")])?;
    let object = place(cx, 4)?;
    cx.st.write(object, &d(frame));
    cx.st.write(marker + 0x58 + 8 + 4, &d(object));
    // The screen's surface and its turn window's, at the global screen, with their jgl surfaces.
    let screen = cx.places["main_screen"];
    for at in [0x274, 0x514C] {
        let jgl = place(cx, 4)?;
        cx.st.write(screen + at + 4, &d(jgl));
    }
    Ok(a)
}

/// The tiles' effects (tile_effect.h), linked as tile_start_effect links them, at globals::tile_effects, and the
/// animator whose animations hold theirs (tile_start_effect appends each effect's animation, its 0xc) among
/// others, in room for more (the removal's shift reads the slot past the last, which its vector's storage
/// holds where it has room); and the effect one removes: of the list (tile_stop_effect's tile's own,
/// animator_queue_animations' walk of the list), or one the list no longer holds, whose tile still names it:
/// animator_queue_animations removes a spent effect (0x004efe08) and leaves its tile's pointer (and its animation
/// in the vector, as it removes it with from_animations 0), which the tile's stop, reset or destruction then
/// passes.
#[derive(Clone)]
struct Effects(Vec<i64>, Vec<i64>);

fn effects_animator(cx: &mut Cx) -> R<i64> {
    const EFFECT_SIZE: i64 = 0x1A4;
    let n = cx.rng.randrange(1, 5);
    let effects: Vec<i64> = (0..n).map(|_| place(cx, EFFECT_SIZE)).collect::<R<_>>()?;
    for (k, e) in effects.iter().enumerate() {
        let next = effects.get(k + 1).copied().unwrap_or(0);
        let prev = if k > 0 { effects[k - 1] } else { 0 };
        cx.st.write(e + 0x198, &words(&[next, prev]));
    }
    cx.st.write(cx.places["tile_effects"], &d(effects[0]));
    let gone: Vec<i64> = (0..cx.rng.randrange_to(3)).map(|_| place(cx, EFFECT_SIZE)).collect::<R<_>>()?;
    for e in &gone {
        cx.st.write(e + 0x198, &words(&[0, 0]));
    }
    let mut animations: Vec<i64> = effects.iter().chain(&gone).filter(|_| cx.rng.random() < 0.8).map(|e| e + 0xC).collect();
    for _ in 0..cx.rng.randrange_to(3) {
        let other = place(cx, ANIMATION_SIZE as i64)?;
        let at = cx.rng.randrange_to(animations.len() as i64 + 1) as usize;
        animations.insert(at, other);
    }
    let room = animations.len() as i64 + cx.rng.randrange(1, 4);
    let mut bytes = words(&animations);
    bytes.extend(std::iter::repeat_n(0u8, 4 * (room as usize - animations.len())));
    let items = place_bytes(cx, &bytes)?;
    let mut data = Sparse::new(ANIMATOR_SIZE);
    data.put(0x18E0, &words(&[items, items + 4 * animations.len() as i64, items + 4 * room]));
    cx.ctx.set(Effects(effects, gone));
    place_sparse(cx, &data)
}

/// The animator's units: those of its timers (animator.h's `timers`, the units animated, which
/// animator_forget_unit takes out) and a strike's units (`battle_units`, a vector, in room for more, whose shift
/// reads the slot past the last), mostly some of the timers'; and the unit one lets go of, mostly one of the
/// timers', now and then another (animator_reset's every other one, unit_despawn's).
#[derive(Clone)]
struct BattleUnits(Vec<i64>);

fn battle_animator(cx: &mut Cx) -> R<i64> {
    const UNIT_SIZE: i64 = 0x404;
    let n = cx.rng.choice(&[0, 1, 2, 4]);
    let units: Vec<i64> = (0..n + 2).map(|_| place(cx, UNIT_SIZE)).collect::<R<_>>()?;
    let mut data = Sparse::new(ANIMATOR_SIZE);
    data.put(8, &words(&units[..n as usize]));
    data.put_u32(0x1008, n);
    let battle: Vec<i64> = units.iter().filter(|_| cx.rng.random() < 0.6).copied().collect();
    let room = battle.len() as i64 + cx.rng.randrange(1, 3);
    let mut bytes = words(&battle);
    bytes.extend(std::iter::repeat_n(0u8, 4 * (room as usize - battle.len())));
    let items = place_bytes(cx, &bytes)?;
    data.put(0x1900, &words(&[items, items + 4 * battle.len() as i64, items + 4 * room]));
    cx.ctx.set(BattleUnits(units.clone()));
    place_sparse(cx, &data)
}

/// The animator's animated units (its timers) of a units' world: units on its map mostly (the draw skips one off
/// it), their animations of the kinds the game plays (Animation::Kind: none, idle, the attacks 3 to 5, a death),
/// each unit's network_ready, which a unit's init sets and an air strike's sending clears, its animation's
/// unknown_184, without which animator_draw_units does not draw it, and its rectangle on the screen; an army's
/// top defender one of the world's units, none (-1) or the id of a slot the list no longer fills (a unit since
/// deleted).
fn units_animator(cx: &mut Cx) -> R<i64> {
    use civ3_gen_units::unit_queries::{self as uq, Query};
    cx.ctx.unit_kinds.insert("units-animator");
    if cx.ctx.get::<Query>().is_none() {
        uq::make_world(cx, None)?;
    }
    let q = cx.ctx.get::<Query>().cloned().expect("the world just made");
    let all: Vec<i64> = [q.unit].iter().chain(&q.stack).chain(&q.near).copied().collect();
    let n = cx.rng.randrange_to(all.len() as i64 + 1);
    let timers: Vec<i64> = cx.rng.sample(&all, n as usize);
    for u in &timers {
        cx.st.write(u + 0x27C + 0x24, &d(cx.rng.choice(&[0, 1, 1, 3, 4, 5, 6])));
        cx.st.write(u + 0x258, &[cx.rng.randrange_to(2) as u8]);
        cx.st.write(u + 0x27C + 0x184, &[cx.rng.randrange_to(2) as u8]);
        let rect: Vec<i64> = (0..4).map(|_| cx.rng.randrange(-100, 1200)).collect();
        cx.st.write(u + 0x25C, &words(&rect));
        let free: Vec<i64> = (0..uq::UNIT_IDS).filter(|i| !q.ids.iter().any(|(_, id)| id == i)).collect();
        let top = match cx.rng.randrange_to(4) {
            0 => -1,
            1 if !free.is_empty() => cx.rng.choice(&free),
            _ => civ3_gen_units::read32(cx.st, cx.rng.choice(&all) + 0x20),
        };
        cx.st.write(u + 0x1D0, &d(top));
    }
    let mut data = Sparse::new(ANIMATOR_SIZE);
    data.put(8, &words(&timers));
    data.put_u32(0x1008, timers.len() as i64);
    place_sparse(cx, &data)
}

/// A unit whose rectangle on the screen is asked (unit_frame_rect, animator_update's): one of a units' world's
/// units, an army's or in one or neither (the world's), each with its animation's place on the map and kind, a
/// direction, its art loaded with a frame of a size and origin (its FLC player at 0x58: the original reads the
/// sprite unchecked, which none would fault on), and its flag of being drawn over another (0x12c bit 0); an
/// army's top defender as units_animator has it; the selected unit, the preference that frames every unit
/// (0x800) and the unit main_screen_unit_at's stub shows (the screen's 0x5000), each now and then.
/// framed-army: one whose army's top defender is one of the world's units, as the drawing of an army with its
/// defender meets it (one the unit list holds: animator_update sets an army's defender that the list no longer
/// holds to none before it draws), of an army of 0 to 4 units (the record's); framed-palette: the unit's art palette, which unit_draw hands it.
#[derive(Clone)]
struct FramedPalette(i64);

fn framed_unit(cx: &mut Cx, army: bool) -> R<i64> {
    use civ3_gen_units::unit_queries::{self as uq, Query};
    if cx.ctx.function == "unit_draw_still" {
        // The still drawing attaches the unit's idle art, which the game's attach always loads (its art is
        // the game's own files), so the world holds the flc test's mark for the shared stub to do as the game
        // does: the player then has the idle art and a jgl sprite.
        use civ3_gen::harness::{FLC_WORLD_MAGIC, FLC_WORLD_MARK, FLC_WORLD_SPRITE};
        assert!(cx.lay.free(FLC_WORLD_SPRITE, FLC_WORLD_SPRITE + 4), "framed-unit: the flc world's sprite slot is taken");
        cx.lay.push_span((FLC_WORLD_SPRITE, FLC_WORLD_SPRITE + 4));
        let jgl = place(cx, 0x40)?;
        cx.st.write(FLC_WORLD_SPRITE, &d(jgl));
        cx.st.write(FLC_WORLD_MARK, &words(&[FLC_WORLD_MAGIC, 0]));
    }
    cx.ctx.unit_kinds.insert("units-animator");
    if cx.ctx.get::<Query>().is_none() {
        uq::make_world(cx, None)?;
    }
    let q = cx.ctx.get::<Query>().cloned().expect("the world just made");
    let all: Vec<i64> = [q.unit].iter().chain(&q.stack).chain(&q.near).copied().collect();
    let free: Vec<i64> = (0..uq::UNIT_IDS).filter(|i| !q.ids.iter().any(|(_, id)| id == i)).collect();
    for &u in &all {
        let an = u + 0x27C;
        cx.st.write(an + 0x18, &words(&[cx.rng.randrange_to(0x2000), cx.rng.randrange_to(0x1000)]));
        cx.st.write(an + 0x20, &words(&[cx.rng.randrange(1, 9), cx.rng.choice(&[0, 1, 3, 3, 4, 5, 6])]));
        // Its animation's 0x111, set or not where the unit's picture draws it still by it (else its icon).
        let loaded = cx.ctx.function != "main_gui_draw_unit_picture" || cx.rng.random() < 0.6;
        cx.st.write(an + 0x111, &[u8::from(loaded)]);
        cx.st.write(an + 0x58 + 4, &d(1));
        let (w, h) = (cx.rng.choice(&[40, 64, 128]), cx.rng.choice(&[40, 64, 96]));
        let (uw, uh) = (w + cx.rng.choice(&[0, 0, 8]), h + cx.rng.choice(&[0, 0, 6]));
        let (ox, oy) = (cx.rng.randrange(-8, 9), cx.rng.randrange(-8, 9));
        cx.st.write(an + 0x58 + 8, &[0; 0x2C]);
        cx.st.write(an + 0x58 + 8 + 0x10, &words(&[uw, uh, w, h, ox, oy]));
        cx.st.write(an + 0x12C, &d(i64::from(cx.rng.random() < 0.3)));
        cx.st.write(u + 0x5D, &[u8::from(cx.rng.random() < 0.5)]);
        let top = match cx.rng.randrange_to(4) {
            0 => -1,
            1 if !free.is_empty() => cx.rng.choice(&free),
            _ => civ3_gen_units::read32(cx.st, cx.rng.choice(&all) + 0x20),
        };
        cx.st.write(u + 0x1D0, &d(top));
    }
    // The art's palette of each unit's animation (in its info at 0x78, which animation_player_palette's stub
    // answers): made or not yet (its vtable's slot 0 makes it), its jgl palette's slot 0x14 taking colours; and the players' colour schemes and the palettes by scheme, each its jgl palette at 4,
    // whose slot 0x10 gives the entries asked for, or none (as map_renderer_draw_border's world has them).
    let make = table(cx, &[(0, "palette_make")])?;
    let set = table(cx, &[(0x14, "thiscall3")])?;
    for &u in &all {
        let jgl = place_bytes(cx, &d(set))?;
        let mut info = Sparse::new(0x140);
        info.put(0x78, &words(&[make, if cx.rng.random() < 0.8 { jgl } else { 0 }]));
        info.put(0x78 + 0x5C, &d(jgl));
        // Its kinds' animations (its 0x13c), of which the still drawing attaches the idle one's (kind 1).
        let flc = place(cx, 0x40)?;
        let kinds = place_bytes(cx, &words(&[0, flc]))?;
        info.put(0x13C, &d(kinds));
        let info = place_sparse(cx, &info)?;
        cx.st.write(u + 0x27C + 0xE4, &d(info));
    }
    let get = table(cx, &[(0x10, "thiscall3")])?;
    let jgl_palette = place_bytes(cx, &d(get))?;
    let with = place_bytes(cx, &words(&[0, jgl_palette]))?;
    let without = place_bytes(cx, &words(&[0, 0]))?;
    let palettes: Vec<i64> = (0..32).map(|_| cx.rng.choice(&[with, with, with, without])).collect();
    cx.st.write(cx.places["player_palettes"], &words(&palettes));
    let players = cx.places["players"];
    for p in 0..32 {
        cx.st.write32(players + 0x20E4 * p + 0x10F8, cx.rng.randrange_to(31));
    }
    let game = cx.places["game"];
    // Units that move with their escorts now and then (its escorters as the world has them), a city on a few of
    // the map's tiles (their city words, which has_city reads), and the debug bits of a clean map and of
    // showing everything, each now and then, with the clean map's bit 0x10000 (clean_map_bits).
    for &u in &all {
        cx.st.write(u + 0x1E8, &[u8::from(cx.rng.random() < 0.3)]);
    }
    let m = world_map(cx, "framed-unit");
    for t in m.pool.iter().chain([&m.dummy]) {
        let id = if cx.rng.random() < 0.3 { cx.rng.randrange_to(8) } else { -1 };
        cx.st.write(t + 0x1A, &(id as i16).to_le_bytes());
    }
    let bits = cx.st.read_word32(game + 0x28).unwrap_or(0) & !9 | cx.rng.choice(&[0, 0, 1, 8, 9]);
    cx.st.write(game + 0x28, &d(bits));
    let clean = cx.rng.choice(&[0, 0x10000]);
    cx.st.write(cx.places["clean_map_bits"], &d(clean));
    let unit = cx.rng.choice(&all);
    let other = cx.rng.choice(&all);
    // The unit's picture's caller never draws it with none selected (0x00554a0c).
    let none = if cx.ctx.function == "main_gui_draw_unit_picture" { other } else { 0 };
    let selected = if cx.rng.random() < 0.3 { unit } else { cx.rng.choice(&[none, other]) };
    cx.st.write(cx.places["current_unit"], &d(selected));
    // A real game's preferences where no other kind set them.
    let prefs = cx.st.read_word32(game + 0x20).unwrap_or_else(|| world::preferences(cx.rng, &[])) & !0x800
        | if cx.rng.random() < 0.3 { 0x800 } else { 0 };
    cx.st.write(game + 0x20, &d(prefs));
    let shown = if cx.rng.random() < 0.7 { cx.rng.choice(&all) } else { 0 };
    cx.st.write(cx.places["main_screen"] + 0x5000, &d(shown));
    if army {
        let listed: Vec<i64> = q.ids.iter().map(|(_, id)| *id).collect();
        let top = cx.rng.choice(&listed);
        cx.st.write(unit + 0x1D0, &d(top));
        cx.st.write(unit + 0x1D4, &d(cx.rng.randrange_to(5)));
    }
    let info = civ3_gen_units::read32(cx.st, unit + 0x27C + 0xE4);
    cx.ctx.set(FramedPalette(info + 0x78));
    Ok(unit)
}

/// The game's main screen as the city site's drawing meets it (main_screen_draw_city_site, which unit_draw calls
/// for the selected unit): its selected unit of a player at a tile of the map-world; a go-to's drag that ends on
/// the map or off it (none, -1); its screen's player, its id its own; the site worked out for that unit and
/// tile or another, with sides of its tiles, and the site drawn since the map's redraw now and then.
fn site_screen(cx: &mut Cx) -> R<i64> {
    let m = world_map(cx, "site-screen");
    let screen = cx.places["main_screen"];
    // The selected unit, the unit world's (its type's, whose founding ability unit_can_perform_command checks),
    // on the map.
    use civ3_gen_units::unit_queries::{self as uq, Query};
    if cx.ctx.get::<Query>().is_none() {
        uq::make_world(cx, None)?;
    }
    let q = cx.ctx.get::<Query>().cloned().expect("the world just made");
    let unit = q.unit;
    let (x, y) = (q.x, q.y);
    let id = civ3_gen_units::read32(cx.st, unit + 0x20);
    cx.st.write(screen + 0x4D74, &d(unit));
    let (tx, ty) = match cx.rng.randrange_to(3) {
        0 => (-1, -1),
        1 => (cx.rng.randrange_to(m.width), cx.rng.randrange_to(m.height)),
        _ => (cx.rng.randrange(-1, m.width + 1), cx.rng.randrange(-1, m.height + 1)),
    };
    cx.st.write(screen + 0x4E8C, &words(&[tx, ty]));
    let viewer = cx.rng.randrange(1, 4);
    cx.st.write(screen + 0x4DBC, &d(viewer));
    cx.st.write32(cx.places["players"] + 0x20E4 * viewer + 0x1C, viewer);
    let cached = if cx.rng.random() < 0.4 { [id, x, y] } else { [cx.rng.choice(&[-1, id]), x, cx.rng.randrange_to(m.height)] };
    cx.st.write(screen + 0x4DC0, &words(&cached));
    let sides: Vec<u8> = (0..21 * 4).map(|_| u8::from(cx.rng.random() < 0.3)).collect();
    cx.st.write(screen + 0x4DCC, &sides);
    cx.st.write(screen + 0x2E1AD, &[u8::from(cx.rng.random() < 0.1)]);
    Ok(screen)
}

/// A map view (map_view.h) of the map-world: a few pixels across and down, each pixel's point, and its four
/// surfaces, each with a jgl surface (map_view_lay_out makes them; the drawing reads their pixels unchecked) whose
/// pixels are the view's and whose slots answer them (the view_* callbacks), copy (0x40) and clear (0x44); of each of
/// the map's tiles a record of its place, a few of the view's points and room for every one more (as the update
/// lists them all), dirty or not; the surface it shows, its territory's mostly; its cities' dots' scale (0x848);
/// and the map's tiles' owners, none or a player's, and a few cities, of the city list city_at looks them up in.
/// What a map view's lay-out is asked for: its size, as its callers pass it in pairs (the navigator's box's
/// at -1, the advisors' view's 300 by 145, 0x0058cbd1's 426 by 202).
#[derive(Clone, Copy)]
struct LayOutSize(i64, i64);

/// A map view's tile records (map-view-world's), their address and count, for map-view-record.
#[derive(Clone, Copy)]
struct ViewRecords(i64, i64);
const LAY_OUT_SIZES: [LayOutSize; 3] = [LayOutSize(-1, -1), LayOutSize(0x12C, 0x91), LayOutSize(0x1AA, 0xCA)];

fn lay_out_size(cx: &mut Cx, edge: Option<usize>) -> LayOutSize {
    if let Some(s) = cx.ctx.get::<LayOutSize>() {
        return *s;
    }
    let s = edge_or_choice(cx, edge, &LAY_OUT_SIZES);
    cx.ctx.set(s);
    s
}

/// A map view as its constructor (map_view_construct, 0x00577f80) and earlier lay-outs leave it for
/// another (map-view-unlaid), or laid out (map-view-world).
fn map_view_world(cx: &mut Cx) -> R<i64> {
    map_view_of(cx, false, false, false)
}

/// A map view-world as the replay screen's view is (replay_screen.rs's replay-map-view): about the
/// map's size, its tile's pixels of the replay's range, and each record's vector of room for its
/// own points.
pub(crate) fn replay_map_view(cx: &mut Cx) -> R<i64> {
    map_view_of(cx, false, true, false)
}

fn map_view_of(cx: &mut Cx, unlaid: bool, replay: bool, even: bool) -> R<i64> {
    const SIZE: usize = 0xB18;
    if unlaid {
        // The lay-out allocates its points and records unchecked (operator_new's).
        hold_allocations(cx);
    }
    let vtable = table(cx, &[(0x1C, "view_pixel_at"), (0x20, "view_pixels"), (0x40, "thiscall3"), (0x44, "thiscall2"),
        (0xD4, "view_rect"), (0xD8, "view_width"), (0xDC, "view_height")])?;
    if unlaid {
        // Its surfaces' jgl surfaces made anew at its size, as surface_init makes them.
        cx.ctx.view_jgl = vtable;
    }
    let m = world_map(cx, "map-view-world");
    // The replay's view is 426 by 202 in the map's shape (0x0058cbd1, map_view_lay_out), its tiles a few
    // pixels each: about the map's own size here, which keeps its marks on it.
    let (w, h) = if replay {
        (cx.rng.randrange(m.width, 2 * m.width + 1) & !1, cx.rng.randrange(m.height / 2, m.height + 1))
    } else {
        (cx.rng.randrange(2, 9), cx.rng.randrange(2, 7))
    };
    // A lay-out's width is even (0x005781ad): map-view-drawn's is.
    let w = if even { w & !1 } else { w };
    let mut data = Sparse::new(SIZE);
    for at in [0x18usize, 0x2D0, 0x588, 0x858] {
        let pixels: Vec<u8> = (0..2 * w * h).map(|_| cx.rng.randrange_to(256) as u8).collect();
        let pixels = place_bytes(cx, &pixels)?;
        let jgl = place_bytes(cx, &words(&[vtable, pixels, w, h, 0, 0, w, h]))?;
        data.put(at + 4, &d(jgl));
    }
    let mut points = Vec::new();
    for y in 0..h {
        for x in 0..w {
            points.extend_from_slice(&(x as u16).to_le_bytes());
            points.extend_from_slice(&(y as u16).to_le_bytes());
        }
    }
    let points = place_bytes(cx, &points)?;
    let room = if replay { 4 } else { (w * h + 4) as usize };
    let mut records = Vec::with_capacity((m.width * m.height) as usize * 0x18);
    for ty in 0..m.height {
        for tx in 0..m.width {
            let n = cx.rng.randrange_to(4);
            let mut held = Vec::with_capacity(room * 4);
            for _ in 0..n {
                held.extend_from_slice(&d(points + 4 * cx.rng.randrange_to(w * h)));
            }
            held.resize(room * 4, 0);
            let first = place_bytes(cx, &held)?;
            let mut r = Vec::with_capacity(0x18);
            r.extend_from_slice(&(tx as u16).to_le_bytes());
            r.extend_from_slice(&(ty as u16).to_le_bytes());
            r.extend_from_slice(&words(&[0, first, first + 4 * n, first + 4 * room as i64]));
            r.extend_from_slice(&[u8::from(cx.rng.random() < 0.5), 0, 0, 0]);
            records.extend_from_slice(&r);
        }
    }
    let (points, tiles) = if unlaid && cx.rng.random() < 0.4 {
        // As its constructor leaves it: no points, no records.
        (0, 0)
    } else if unlaid {
        // An earlier lay-out's: its records new[]'s, their count the dword before them.
        let mut block = d(m.width * m.height).to_vec();
        block.extend_from_slice(&records);
        (points, place_bytes(cx, &block)? + 4)
    } else {
        (points, place_bytes(cx, &records)?)
    };
    // Its tile's pixels: its width over the map's (map_view_lay_out), from 0 over a map wider than the
    // view to 426 over the narrowest map's 16 for the replay's.
    let tile_pixels = if replay { cx.rng.randrange(0, 27) } else { cx.rng.randrange(4, 17) };
    data.put(0x840, &words(&[points, tiles, tile_pixels]));
    cx.ctx.set(ViewRecords(tiles, m.width * m.height));
    data.put(0xB10, &words(&[w, h]));
    for t in m.pool.iter().chain([&m.dummy]) {
        let any = cx.rng.randrange_to(32);
        cx.st.write(t + 0x5, &[cx.rng.choice(&[0, 0, 1, 2, any]) as u8]);
    }
    let n = cx.rng.randrange(1, 4);
    let mut slots = Vec::new();
    for k in 0..n {
        let mut city = Sparse::new(0x3C0);
        city.put_u32(0x20, k);
        slots.extend_from_slice(&[-1, civ3_gen_units::place_sparse(cx, &city)? + 0x1C]);
    }
    let list_at = place_bytes(cx, &words(&slots))?;
    let list = cx.places["city_list"];
    cx.st.write(list + 4, &d(list_at));
    cx.st.write(list + 0x10, &d(n - 1));
    for t in m.pool.iter().chain([&m.dummy]) {
        let id = if cx.rng.random() < 0.6 { -1 } else { cx.rng.randrange_to(n) };
        cx.st.write(t + 0x1A, &(id as i16).to_le_bytes());
    }
    let at = place(cx, SIZE as i64)?;
    let shown = at + cx.rng.choice(&[0x2D0, 0x2D0, 0x2D0, 0x18, 0x588, 0x858]);
    data.put(4, &d(shown));
    cx.st.write_sparse(at, &data);
    Ok(at)
}

/// The view's target surface (map-view-drawn's), which its box is drawn on and map-view-target mostly is.
#[derive(Clone, Copy)]
struct ViewTarget(i64);

/// A drawing surface whose jgl surface also resets its clip (slot 0xc4), as the box's drawing asks.
fn view_target(cx: &mut Cx) -> R<i64> {
    let surface = civ3_gen_engine::drawing::value_int(cx, "drawing-surface-live", None)?;
    let jgl = civ3_gen_units::read32(cx.st, surface + 4);
    let slots = civ3_gen_engine::drawing::surface_slots_with(&[(0xC4, "drawing_ok0")]);
    let t = table(cx, &slots)?;
    cx.st.write(jgl, &d(t));
    Ok(surface)
}

/// The values of the game's debug bits (limits.toml's g:game+0x28).
const DEBUG_BITS: [i64; 8] = [0, 0, 0, 1, 2, 3, 0xC, 0xD];

fn map_view_drawn(cx: &mut Cx) -> R<i64> {
    let at = map_view_of(cx, false, false, true)?;
    let m = world_map(cx, "map-view-drawn");
    let (w, h) = (civ3_gen_units::read32(cx.st, at + 0xB10), civ3_gen_units::read32(cx.st, at + 0xB14));
    // Its box as map_view_lay_out cut its size from it (0x0057818f to 0x005781b4): its height over the map's width
    // over its height, whole, where that is above 1, its width over the height over the width where it is 0, and an
    // odd width made one more.
    let aspect = m.width / m.height;
    let odd_below = i64::from(cx.rng.random() < 0.5);
    let (box_w, box_h) = if aspect >= 1 {
        let box_h = if aspect > 1 { h * aspect + cx.rng.randrange_to(aspect) } else { h };
        (w - odd_below, box_h)
    } else {
        let q = m.height / m.width;
        ((w - odd_below) * q + cx.rng.randrange_to(q), h)
    };
    cx.st.write(at + 0x84C, &words(&[aspect, box_w, box_h]));
    // Its place on the target, as its last draw left it.
    let (x, y) = (cx.rng.randrange(0, 300), cx.rng.randrange(0, 700));
    cx.st.write(at + 8, &words(&[x, y, x + box_w, y + box_h]));
    let target = view_target(cx)?;
    cx.ctx.set(ViewTarget(target));
    cx.st.write(at, &d(target));
    // Its terrain or its territory, the one its toggle shows.
    let shown = at + *cx.rng.choice_ref(&[0x2D0, 0x2D0, 0x18]);
    cx.st.write(at + 4, &d(shown));
    cx.st.write(at + 0xB18, &d(i64::from(cx.rng.random() < 0.7)));
    // The main screen's tiles to redraw: places on the map, of an even x + y, as its tiles are.
    let n = cx.rng.choice(&[0, 1, 3, 6]);
    let mut bytes = Vec::new();
    for _ in 0..n {
        let ty = cx.rng.randrange_to(m.height);
        let tx = (cx.rng.randrange_to(m.width) & !1) | (ty & 1);
        let tx = if tx >= m.width { tx - 2 } else { tx };
        bytes.extend_from_slice(&(tx as u16).to_le_bytes());
        bytes.extend_from_slice(&(ty as u16).to_le_bytes());
    }
    let room = n + cx.rng.choice(&[0, 2]);
    bytes.extend(std::iter::repeat_n(0xFFu8, 4 * (room - n) as usize));
    let items = if room > 0 { place_bytes(cx, &bytes)? } else { 0 };
    cx.st.write(cx.places["map_list"] + 4, &words(&[items, items + 4 * n, items + 4 * room]));
    // The main screen's view: a few columns and rows around the map, past its edges where it wraps.
    for (global, size) in [("screen_tile_left", m.width), ("screen_tile_top", m.height)] {
        let lo = cx.rng.randrange(-3, size + 1);
        let span = cx.rng.randrange(2, (size + 4).max(3));
        let far = if global.ends_with("left") { "screen_tile_right" } else { "screen_tile_bottom" };
        cx.st.write(cx.places[global], &d(lo));
        cx.st.write(cx.places[far], &d(lo + span));
    }
    let bits = cx.rng.choice(&DEBUG_BITS);
    cx.st.write(cx.places["game"] + 0x28, &d(bits));
    if cx.ctx.function == "navigator_toggle" && cx.rng.random() < 0.15 {
        // The surface it toggles to without its jgl surface, whose create failed for want of memory as its lay-out
        // made it (map_view_make_surfaces' surface_init), on a view none of whose tiles is drawn yet (its drawn
        // surface cleared to 0, map_view_update's surface_clear): nothing reads its pixels.
        let other = if shown == at + 0x2D0 { 0x18 } else { 0x2D0 };
        cx.st.write(at + other + 4, &d(0));
        let drawn = civ3_gen_units::read32(cx.st, at + 0x858 + 4);
        let pixels = civ3_gen_units::read32(cx.st, drawn + 4);
        cx.st.write(pixels, &vec![0u8; (2 * w * h) as usize]);
    }
    Ok(at)
}

/// The animator as its gathering of the units to animate finds it: a units' world's units animated now (its
/// timers) and in the battle's units (a vector), their flags of moving and fighting and being animated (the
/// 24d to 250, spent (259), 5d), their animations loaded or not (111); the screen's tiles (main_screen's 0x4e70 to
/// 0x4e7c), a few columns and rows of the map, and the unit main_screen_unit_at's stub shows on them (the
/// global screen's 0x5000), one of the world's or none.
fn collect_animator(cx: &mut Cx) -> R<i64> {
    use civ3_gen_units::unit_queries::{self as uq, Query};
    cx.ctx.unit_kinds.insert("units-animator");
    if cx.ctx.get::<Query>().is_none() {
        uq::make_world(cx, None)?;
    }
    let q = cx.ctx.get::<Query>().cloned().expect("the world just made");
    let m = cx.ctx.world_map.clone().expect("a units' world's map");
    let all: Vec<i64> = [q.unit].iter().chain(&q.stack).chain(&q.near).copied().collect();
    for u in &all {
        for at in [0x24D, 0x24E, 0x24F, 0x250, 0x259, 0x5D] {
            let v = u8::from(cx.rng.random() < 0.3);
            cx.st.write(u + at, &[v]);
        }
        cx.st.write(u + 0x27C + 0x111, &[cx.rng.randrange_to(2) as u8]);
    }
    let n = cx.rng.randrange_to(all.len() as i64 + 1);
    let timers: Vec<i64> = cx.rng.sample(&all, n as usize);
    let mut data = Sparse::new(ANIMATOR_SIZE);
    data.put(8, &words(&timers));
    data.put_u32(0x1008, timers.len() as i64);
    let battle: Vec<i64> = all.iter().filter(|_| cx.rng.random() < 0.3).copied().collect();
    let room = battle.len() as i64 + 1;
    let mut bytes = words(&battle);
    bytes.extend_from_slice(&[0; 4]);
    let items = place_bytes(cx, &bytes)?;
    data.put(0x1900, &words(&[items, items + 4 * battle.len() as i64, items + 4 * room]));
    let screen = cx.places["main_screen"];
    let left = cx.rng.randrange_to(m.width.max(1));
    let top = cx.rng.randrange_to(m.height.max(1));
    let right = left + cx.rng.randrange(0, 4);
    let bottom = top + cx.rng.randrange(-1, 3);
    cx.st.write(screen + 0x4E70, &words(&[left, right, top, bottom]));
    let shown = if cx.rng.random() < 0.8 { cx.rng.choice(&all) } else { 0 };
    cx.st.write(screen + 0x5000, &d(shown));
    place_sparse(cx, &data)
}

/// The animator as its frame's queue of animations finds it: a units' world's cities on the map (city_at's),
/// their animations set up or not (their 0xa4); the tiles' effects (tile_effect.h) at places on the map,
/// linked as tile_start_effect links them, their times spent (0 while they play, then the time 500 ms after the
/// end, timeGetTime's, which the stub gives), started at a random frame or not; the screen's tiles, a few
/// columns and rows; the battle's effects (a vector of animations); and its animations, which the queue
/// erases and refills, in room for some (the vector's insert grows it, its allocation held: the insert uses
/// what operator new gives unchecked).
#[derive(Clone, Copy)]
struct QueueAnimator(i64);

fn queue_animator(cx: &mut Cx) -> R<i64> {
    use civ3_gen_units::unit_queries::{self as uq, Query};
    const EFFECT_SIZE: i64 = 0x1A4;
    cx.ctx.allocations_hold = true;
    if cx.ctx.get::<Query>().is_none() {
        uq::make_world(cx, None)?;
    }
    let m = cx.ctx.world_map.clone().expect("a units' world's map");
    let mut data = Sparse::new(ANIMATOR_SIZE);
    let n = cx.rng.randrange_to(4);
    let mut effects = Vec::new();
    for _ in 0..n {
        let e = place(cx, EFFECT_SIZE)?;
        let y = cx.rng.randrange_to(m.height);
        let x = (cx.rng.randrange_to(m.width) & !1) | (y & 1);
        cx.st.write(e, &words(&[x, y]));
        let spent = cx.rng.choice(&[0, 0, 1, 0x7FFF_FFFF]);
        cx.st.write(e + 0x194, &d(spent));
        cx.st.write(e + 0x1A0, &[cx.rng.randrange_to(2) as u8]);
        effects.push(e);
    }
    for (k, e) in effects.iter().enumerate() {
        let next = effects.get(k + 1).copied().unwrap_or(0);
        let prev = if k > 0 { effects[k - 1] } else { 0 };
        cx.st.write(e + 0x198, &words(&[next, prev]));
    }
    cx.st.write(cx.places["tile_effects"], &d(effects.first().copied().unwrap_or(0)));
    cx.st.write(civ3_gen_stubs::marks::ui::EFFECTS_MARK, &d(civ3_gen_stubs::marks::ui::EFFECTS_MAGIC));
    let battle: Vec<i64> = (0..cx.rng.randrange_to(3)).map(|_| place(cx, ANIMATION_SIZE as i64)).collect::<R<_>>()?;
    let items = place_bytes(cx, &words(&battle).into_iter().chain([0; 4]).collect::<Vec<u8>>())?;
    data.put(0x18F0, &words(&[items, items + 4 * battle.len() as i64, items + 4 * (battle.len() as i64 + 1)]));
    let old = cx.rng.randrange_to(3);
    let room = old + cx.rng.choice(&[0, 2, 8]);
    let stale: Vec<i64> = (0..room).map(|_| cx.rng.getrandbits(32)).collect();
    let storage = if room > 0 { place_bytes(cx, &words(&stale))? } else { 0 };
    data.put(0x18E0, &words(&[storage, storage + 4 * old, storage + 4 * room]));
    // The cities, of the list city_at looks up by the tiles' city words (each a pool tile's, which many of
    // the map's tiles share): their animations' ids, none (0) where the city's record set up none.
    let n = cx.rng.randrange(1, 4);
    let mut slots = Vec::new();
    for _ in 0..n {
        let mut city = Sparse::new(0x3C0);
        city.put_u32(0xA4, cx.rng.choice(&[0, 0, 3, 17]));
        slots.extend_from_slice(&[-1, civ3_gen_units::place_sparse(cx, &city)? + 0x1C]);
    }
    let at = place_bytes(cx, &words(&slots))?;
    let list = cx.places["city_list"];
    cx.st.write(list + 4, &d(at));
    cx.st.write(list + 0x10, &d(n - 1));
    for t in m.pool.iter().chain([&m.dummy]) {
        let id = if cx.rng.random() < 0.5 { -1 } else { cx.rng.randrange_to(n) };
        cx.st.write(t + 0x1A, &(id as i16).to_le_bytes());
    }
    let screen = cx.places["main_screen"];
    let left = cx.rng.randrange(-1, m.width + 1);
    let top = cx.rng.randrange(-1, m.height + 1);
    let right = left + cx.rng.randrange(-2, 5);
    let bottom = top + cx.rng.randrange(-2, 4);
    cx.st.write(screen + 0x4E70, &words(&[left, right, top, bottom]));
    let at = place_sparse(cx, &data)?;
    cx.ctx.set(QueueAnimator(at));
    Ok(at)
}

/// The map's list of tiles to redraw (main_screen.h's map_list, at its global): an MSVC vector of x and y words,
/// a few of them in room for more; the range animator_update erases, the whole of it.
fn map_list(cx: &mut Cx) -> R<i64> {
    let n = cx.rng.choice(&[0, 1, 2, 5]);
    let room = n + cx.rng.choice(&[0, 3]);
    let mut bytes = Vec::new();
    for _ in 0..n {
        bytes.extend_from_slice(&(cx.rng.randrange_to(100) as u16).to_le_bytes());
        bytes.extend_from_slice(&(cx.rng.randrange_to(100) as u16).to_le_bytes());
    }
    bytes.extend(std::iter::repeat_n(0xFFu8, 4 * (room - n) as usize));
    let at = if room > 0 { place_bytes(cx, &bytes)? } else { 0 };
    let list = cx.places["map_list"];
    cx.st.write(list + 4, &words(&[at, at + 4 * n, at + 4 * room]));
    Ok(list)
}

/// A tile's place on the surface (tile-px, tile-py), its least and greatest: map_renderer_draw_tiles
/// starts a tile left of and above the screen and ends one past it (civ3/ui/map_renderer.cpp).
const TILE_PX: (i64, i64) = (-64, 1088);
const TILE_PY: (i64, i64) = (-32, 800);

/// The ends of a place's range, the places next to them and its middle, as a span's edges.
fn place_in(cx: &mut Cx, edge: Option<usize>, (lo, hi): (i64, i64)) -> i64 {
    match edge {
        Some(e) => [lo, lo + 1, (lo + hi).div_euclid(2), hi - 1, hi][e] & M32,
        None => cx.rng.randint(lo, hi) & M32,
    }
}

/// The map's list of tiles to redraw as its global holds it: the vector's allocator byte, 0 and its
/// padding as the constructor leaves them, then its first, last and end.
fn map_list_vector(cx: &mut Cx) -> R<Val> {
    let list = map_list(cx)?;
    let words = (1..4).map(|k| read32(cx.st, list + 4 * k)).collect::<Vec<_>>();
    Ok(Val::Words([vec![0], words].concat()))
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "map-view" => int(map_view(cx, edge, false)?),
        "map-view-wide" => int(map_view(cx, edge, true)?),
        "map-renderer" => int(renderer(cx, edge, None)?),
        "art-renderer" => int(art_renderer(cx, edge)?),
        "map-surface" => int(surface(cx, edge)?),
        // The game's map, which the renderer's start-up gives it (screens_start_up.cpp, its one call of set_map).
        "renderer-map" => int(cx.places["map"]),
        // The fog's rectangle on the screen: none from the animator's redraw of the map (0x004eefde passes 0),
        // or the changed tiles' that map_renderer_draw_changed joins, which may run past the screen's edges.
        "map-rect" => {
            if edge == Some(0) || (edge.is_none() && cx.rng.random() < 0.3) {
                int(0)
            } else {
                let crate::ui::Screen(sw, sh) = crate::ui::screen(cx);
                let left = cx.rng.randrange(-64, sw);
                let top = cx.rng.randrange(-32, sh);
                let (w, h) = (cx.rng.randrange(1, 300), cx.rng.randrange(1, 200));
                int(place_bytes(cx, &words(&[left, top, left + w, top + h]))?)
            }
        }
        "map-layers" => int(edge_or_choice(cx, edge, &LAYERS)),
        "tile-px" => int(place_in(cx, edge, TILE_PX)),
        "tile-py" => int(place_in(cx, edge, TILE_PY)),
        "view-x" | "view-y" | "around-x" | "around-y" => {
            let m = world_map(cx, base);
            let size = if base.ends_with('x') { m.width } else { m.height };
            let e = match edge {
                Some(e) => e,
                None => pick(cx.rng, &[8.0, 1.0, 1.0, if base.starts_with("around") { 6.0 } else { 0.0 }]),
            };
            int(match e {
                0 => cx.rng.randrange_to(size),
                1 => 0,
                2 => size - 1,
                _ => M32,
            })
        }
        "city-hud" => int(city_hud(cx, edge)?),
        "animator" => int(animator(cx, edge)?),
        "moving-animator" => int(moving_animator(cx)?),
        "moving-unit" => {
            let Moving(units) = cx.ctx.get::<Moving>().cloned().expect("a moving-unit needs a moving-animator");
            int(if !units.is_empty() && cx.rng.random() < 0.85 { cx.rng.choice(&units) } else { place(cx, 0x40)? })
        }
        "frame-animation" => int(frame_animation(cx)?),
        "view-animator" => int(view_animator(cx)?),
        "effects-animator" => int(effects_animator(cx)?),
        "battle-animator" => int(battle_animator(cx)?),
        "units-animator" => int(units_animator(cx)?),
        "framed-unit" => int(framed_unit(cx, false)?),
        "framed-army" => int(framed_unit(cx, true)?),
        "site-screen" => int(site_screen(cx)?),
        "map-view-world" => int(map_view_world(cx)?),
        "map-view-unlaid" => int(map_view_of(cx, true, false, false)?),
        "map-view-drawn" => int(map_view_drawn(cx)?),
        // A form's surface, never none: the interface's (main_gui_paint's through main_gui_draw_navigator,
        // 0x0055846e; main_gui_button_press's, whose `this` its vtable's call gives, 0x005579da) or a replay
        // screen's (0x0058de8a, 0x0058e768, 0x0058fa90).
        "map-view-target" => {
            let ViewTarget(target) = cx.ctx.get::<ViewTarget>().copied().expect("a map-view-target needs a map-view-drawn");
            match edge_or_randrange(cx, edge, 5) {
                0 => int(view_target(cx)?),
                _ => int(target),
            }
        }
        "map-view-box" => {
            let (x, y) = (cx.rng.randrange(0, 300), cx.rng.randrange(0, 700));
            let (w, h) = (cx.rng.randrange(100, 430), cx.rng.randrange(60, 210));
            int(place_bytes(cx, &words(&[x, y, x + w, y + h]))?)
        }
        "map-view-draw-flags" => int(edge_or_choice(cx, edge, &[0, 1, 0x11])),
        "rect-deflate-dx" => int(0x1A),
        "rect-deflate-dy" => int(0xC),
        // One of the view's tile records: its callers pass a record of the view (map_view_redraw_tiles'
        // and map_view_refresh's present, map_view_draw at 0x0057aecd), never none.
        "map-view-record" => {
            let ViewRecords(at, n) = cx.ctx.get::<ViewRecords>().copied().expect("a map-view-record needs a map-view-world");
            int(at + 0x18 * cx.rng.randrange_to(n))
        }
        "lay-out-width" => int(lay_out_size(cx, edge).0 & M32),
        "lay-out-height" => int(lay_out_size(cx, edge).1 & M32),
        "framed-palette" => {
            let FramedPalette(p) = cx.ctx.get::<FramedPalette>().cloned().expect("a framed-palette needs a framed-unit");
            int(p)
        }
        "collect-animator" => int(collect_animator(cx)?),
        "queue-animator" => int(queue_animator(cx)?),
        "queue-animations" => {
            let animator = cx.ctx.get::<QueueAnimator>().map(|q| q.0).expect("queue-animations needs a queue-animator");
            int(animator + 0x18DC)
        }
        "animated-unit" => {
            let BattleUnits(units) = cx.ctx.get::<BattleUnits>().cloned().expect("an animated-unit needs a battle-animator");
            int(cx.rng.choice(&units))
        }
        "animator-effect" => {
            let Effects(effects, gone) = cx.ctx.get::<Effects>().cloned().expect("an animator-effect needs an effects-animator");
            int(if !gone.is_empty() && cx.rng.random() < 0.25 { cx.rng.choice(&gone) } else { cx.rng.choice(&effects) })
        }
        "marker-animator" => int(marker_animator(cx)?),
        "map-list" => int(map_list(cx)?),
        "map-list-vector" => map_list_vector(cx),
        "map-list-first" => int(read32(cx.st, cx.places["map_list"] + 4)),
        "map-list-last" => int(read32(cx.st, cx.places["map_list"] + 8)),
        _ => panic!("map_view: no kind {base}"),
    }
}

/// map-view-drawn's guests: the view's surfaces' and its target's.
fn drawn_guests() -> Vec<&'static str> {
    let view = ["view_pixel_at", "view_pixels", "thiscall3", "thiscall2", "view_rect", "view_width", "view_height"];
    common::distinct(&[&view[..], civ3_gen_engine::drawing::GUEST_NAMES].concat())
}

pub fn module() -> Module {
    let renderer = &["thiscall3", "thiscall4", "thiscall5", "thiscall6", "thiscall7", "thiscall8", "renderer_draw_border"];
    let art = &["thiscall1", "thiscall3", "thiscall4", "thiscall5", "thiscall6", "thiscall7", "thiscall8", "renderer_draw_border", "art_pixels", "art_size"];
    let kinds = vec![
        kind("map-view", 2, &["map_zoom"]),
        kind("map-view-wide", 2, &["map_zoom"]),
        kind("map-renderer", 3, renderer).wide(),
        kind("art-renderer", 3, art).wide(),
        kind("map-surface", 2, &["thiscall0", "thiscall1", "thiscall3", "drawing_get_clip"]),
        KindDecl::new("map-rect", 2),
        KindDecl::new("renderer-map", 1),
        KindDecl::new("map-layers", 5),
        KindDecl::new("view-x", 3),
        KindDecl::new("view-y", 3),
        KindDecl::new("tile-px", 5),
        KindDecl::new("tile-py", 5),
        KindDecl::new("around-x", 4),
        KindDecl::new("around-y", 4),
        kind("city-hud", 3, &["thiscall0", "thiscall1", "thiscall3", "hash_key_index", "drawing_get_clip"]).wide(),
        kind("animator", 3, &["thiscall3"]).wide(),
        KindDecl::new("moving-animator", 1),
        KindDecl::new("moving-unit", 1),
        KindDecl::new("frame-animation", 1),
        KindDecl::new("view-animator", 1),
        KindDecl::new("effects-animator", 1),
        kind("units-animator", 1, &["thiscall1", "thiscall2"]).wide(),
        kind("collect-animator", 1, &["thiscall1", "thiscall2"]).wide(),
        kind("queue-animator", 1, &["thiscall1", "thiscall2"]).wide(),
        KindDecl::new("queue-animations", 1),
        KindDecl::new("battle-animator", 1),
        KindDecl::new("animated-unit", 1),
        kind("framed-unit", 1, &["palette_make", "thiscall3"]).wide(),
        kind("framed-army", 1, &["palette_make", "thiscall3"]).wide(),
        KindDecl::new("framed-palette", 1),
        KindDecl::new("site-screen", 1),
        kind("map-view-world", 1, &["view_pixel_at", "view_pixels", "thiscall3", "thiscall2", "view_rect", "view_width", "view_height"]).wide(),
        kind("map-view-unlaid", 1, &["view_pixel_at", "view_pixels", "thiscall3", "thiscall2", "view_rect", "view_width", "view_height"]).wide(),
        kind("map-view-drawn", 1, &drawn_guests()).wide(),
        KindDecl::new("map-view-target", 1),
        KindDecl::new("map-view-box", 1),
        KindDecl::new("map-view-draw-flags", 3),
        KindDecl::new("rect-deflate-dx", 1),
        KindDecl::new("rect-deflate-dy", 1),
        KindDecl::new("map-view-record", 1),
        KindDecl::new("lay-out-width", 3),
        KindDecl::new("lay-out-height", 3),
        KindDecl::new("animator-effect", 1),
        kind("marker-animator", 1, &["drawing_ok6", "drawing_ok9"]),
        KindDecl::new("map-list", 1),
        KindDecl::new("map-list-vector", 1),
        KindDecl::new("map-list-first", 1),
        KindDecl::new("map-list-last", 1),
    ];
    let mut m = common::module("map_view", kinds, |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    });
    m.copies = vec![
        CopyRule { slot: "territory", names: &[], bases: &["map-view", "map-view-wide"] },
        CopyRule { slot: "map_rivers", names: &[], bases: &["map-view-wide"] },
        CopyRule { slot: "map_slots", names: &[], bases: &["map-view-wide"] },
    ];
    m
}
