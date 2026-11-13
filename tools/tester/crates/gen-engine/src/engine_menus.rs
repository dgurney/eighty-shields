//! The context menu's states for the overrides suite
//! (civ3/ui/context_menu_items.cpp).
//!
//! - menu-object: a menu (ecx) as its constructor and its adds leave it: the form's part of
//!   random bytes but its vtable, its items in use from the first slot on (add_item fills slot
//!   `count`, add_separator the next), each with its text and what follows its '|' (copies of the
//!   heap), a distinct id, its flags (shown, disabled, a separator's, checked, with an icon) and
//!   its icon and colour; the free slots as the constructor (all zero but the id -1) or a clear
//!   (its icon, colour and key left) leaves them; its counts, sizes, chosen item, owner and hook,
//!   its icons' scale (1, which only the constructor sets) and its drawing hooks;
//! - menu-memory: the memory a menu is constructed in;
//! - menu-id: an id of the menu's items, the first's or last's, or one no item has (also -1,
//!   which a free slot has);
//! - menu-index: an index of the menu's slots in use (0 for a menu of none), as hide's and
//!   show's callers pass them: context_menu_split (0x004d7af0) and its scroll (0x004d7bf0) take
//!   the items of a menu of more than 22 from the first, below the count, never -1;
//! - menu-icon: an icon's sprite (its size before cutting at +0x10 and +0x14), never none:
//!   set_state's callers pass an icon (add_item only when it has one, the main screen's menu
//!   bar and context_menu_split's arrows a sprite of theirs);
//! - menu-color: a colour of add_item_and_set_color's callers;
//! - menu-owner: the window a menu is made for, or none;
//! - menu-delete-flags: a deleting destructor's flags (bit 0: free it);
//! - menu-window: a window whose modal loop ends (its slot 0x114) and that closes (window_close,
//!   a stub);
//! - menu-surface: a menu-object's surface part (+0x274);
//! - menu-slot: a slot of the menu, any (measure measures each) or one in use;
//! - menu-measure-text: a text as add_item gives measure it;
//! - menu-item-text: a text as add_item_and_set_color's callers give it;
//! - menu-font, menu-default-font: font_14 (none before the first menu is made) and default_font,
//!   fonts of jgl;
//! - check-box-images: check_box_images, the three check box sprites: the engine's
//!   (engine_check_box_sprites, cut from jackal.pcx at start-up as 32 by 32 pictures, or never cut
//!   where jgl is absent), or the front end's of 16 by 16 (check_box_sprites, 0x00b3e858), which it
//!   points them to.

use civ3_gen::args::{Kind, Val};
use civ3_gen::pack::{pack, unpack1};
use civ3_gen::state::{Sparse, M32};
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_stubs::answers;
use civ3_gen_stubs::guest::{g, l, rl, Guest};
use civ3_gen_stubs::tables::Contribution;
use civ3_gen_world::cx::Cx;

use crate::common::*;
use crate::{drawing, engine_fonts};

const SIZE: i64 = 0x21B4;
const ITEMS: usize = 0x578;
const ITEM: usize = 0x1C;
const CAPACITY: i64 = 0x100;
const USED: i64 = 0x1;
const DISABLED: i64 = 0x2;
const SEPARATOR: i64 = 0x4;
const CHECKED: i64 = 0x8;
const ICON: i64 = 0x10;
// The menus' edge states: their slots in use, whether a free slot follows (none where all 256
// are in use), and whether the free slots are as a clear leaves them (their icons and colours
// stale).
const EDGES: [(i64, bool); 6] = [(0, false), (1, false), (5, true), (255, true), (256, false), (3, true)];
const TEXTS: [&[u8]; 6] = [b"Plain", b"Save", b"Exit", b"Open file", b"x", b""];
const AFTERS: [&[u8]; 4] = [b"Ctrl+S", b"Alt+Q", b"F1", b""];
// add_item_and_set_color's callers (the main screen's unit menu, 0x004e8850) push their items'
// marks, 0 or 1 (the draw's other colours).
const COLORS: [i64; 2] = [0, 1];
// add_item's texts as measure gets them, their '|' put back: plain, with what follows a '|',
// with the '&' of their key, and a lone '|'.
const MEASURED: [&[u8]; 5] = [b"Plain", b"Save|Ctrl+S", b"Ex&it|Alt+Q", b"|after", b"bar|"];
// The drawn menu's window: the vtable's slots that its methods call (its close, its leaving the
// modal loop, its refresh and its own press and release, which the right button's forward to),
// its parent's key (0x8c) and the menu bar's press (0x78).
const MENU_SLOTS: Slots = &[(0x8, "thiscall0"), (0x10, "thiscall0"), (0x78, "thiscall2"), (0x7C, "thiscall2"), (0x114, "thiscall0"), (0x124, "thiscall0")];
// Its rectangle on its surface, as window_create sized it from the items.
const WIDTH: i64 = 120;

/// What the kinds of a state tell each other.
#[derive(Default)]
struct Keys {
    ids: Vec<i64>,
    used: i64,
    size: (i64, i64),
}

fn keys<'a>(cx: &'a mut Cx) -> &'a mut Keys {
    cx.ctx.get_or_insert_with(Keys::default)
}

pub fn sprite(w: i64, h: i64, origin: i64) -> Vec<u8> {
    // A sprite never loaded into jgl (sprite_draw draws nothing of it), no deferred file, of its
    // size before and after cutting and its origin.
    words(&[0, 0, 0, 0, w, h, w, h, origin, origin, 0])
}

/// A sprite as an icon of an item: its size before cutting (+0x10, +0x14) and as cut (+0x18,
/// +0x1c), the pictures of the advisors' and the map's menus being small.
fn icon(cx: &mut Cx) -> R<i64> {
    let (w, h) = (cx.rng.randrange(8, 49), cx.rng.randrange(8, 49));
    let a = place(cx, 0x2C)?;
    let origin = cx.rng.choice(&[0, 0, 2]);
    cx.st.write(a, &sprite(w, h, origin));
    Ok(a)
}

fn menu(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    menu_sized(cx, edge, SIZE)
}

/// The main screen's right-click menu (right_click_menu, 0x21d0 bytes): a menu with its scroll's direction (0x21b8),
/// which its constructor sets to 1 (0x004d7ab8) and the scroll and its flip turn to -1 or 1, and its hook, now and then
/// the scroll's callback that context_menu_split installs (0x004d7b34, here a callback) or none.
fn right_click_menu(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let a = menu_sized(cx, edge, 0x21D0)?;
    // Its vtable as a window's, whose refresh (0x124) its hook's answer asks for.
    let vt = place(cx, 0x128)?;
    let this0 = entry(cx, "thiscall0");
    let mut slots = Sparse::new(0x128);
    for slot in [0x10, 0x114, 0x124] {
        slots.put(slot, &d(this0));
    }
    cx.st.write_sparse(vt, &slots);
    cx.st.write(a, &d(vt));
    let direction = cx.rng.choice(&[-1, 1]);
    cx.st.write(a + 0x21B8, &d(direction & M32));
    let hook = if cx.rng.random() < 0.6 { entry(cx, "menu_scroll_hook") } else { 0 };
    cx.st.write(a + 0x2180, &d(hook));
    Ok(a)
}

fn menu_sized(cx: &mut Cx, edge: Option<usize>, size: i64) -> R<i64> {
    let (used, stale) = match edge {
        Some(e) => EDGES[e],
        None => {
            let used = cx.rng.choice(&[0, 1, 2, 3, 8, 40]);
            (used, cx.rng.random() < 0.5)
        }
    };
    let a = place(cx, size)?;
    let mut obj = Sparse::new(SIZE as usize);
    let vt = place(cx, 0x118)?;
    let mut slots = Sparse::new(0x118);
    let this0 = entry(cx, "thiscall0");
    for slot in [0x10, 0x114] {
        slots.put(slot, &d(this0));
    }
    cx.st.write_sparse(vt, &slots);
    obj.put(0, &d(vt));
    let mut ids: Vec<i64> = Vec::new();
    let mut rows = 0;
    // Pools of the items' texts and icons: the data region holds no 256 of each, and the
    // functions only read them (the stubs of free log what they free).
    let mut texts = [0; 6];
    for (k, t) in TEXTS.iter().enumerate() {
        texts[k] = string(cx, t)?;
    }
    let mut afters = [0; 4];
    for (k, t) in AFTERS.iter().enumerate() {
        afters[k] = string(cx, t)?;
    }
    let icons = [icon(cx)?, icon(cx)?, icon(cx)?];
    for k in 0..CAPACITY {
        let at = ITEMS + ITEM * k as usize;
        let item = if k < used {
            let mut item_id = if cx.rng.random() < 0.7 { k + 1 } else { cx.rng.randrange(0x100, 0x10000) };
            while ids.contains(&item_id) {
                item_id += 1;
            }
            ids.push(item_id);
            let (flags, text, after, key, picture, color);
            if cx.rng.random() < 0.15 {
                // A separator: add_separator gives it no text.
                flags = USED | SEPARATOR;
                (text, after, key, picture, color) = (0, 0, 0, 0, 0);
            } else {
                let mut f = USED;
                if cx.rng.random() < 0.2 {
                    f = 0; // hidden by context_menu_hide
                }
                if cx.rng.random() < 0.2 {
                    f |= DISABLED;
                }
                if cx.rng.random() < 0.3 {
                    f |= CHECKED;
                }
                text = cx.rng.choice(&texts);
                after = if cx.rng.random() < 0.4 { cx.rng.choice(&afters) } else { 0 };
                key = if cx.rng.random() < 0.5 { text } else { 0 };
                let mut p = 0;
                if cx.rng.random() < 0.3 {
                    f |= ICON;
                    p = cx.rng.choice(&icons);
                }
                picture = p;
                flags = f;
                color = cx.rng.choice(&COLORS);
            }
            rows += flags & USED;
            words(&[text, after, item_id, flags, key, picture, color])
        } else {
            let picture = if stale && cx.rng.random() < 0.2 { cx.rng.choice(&icons) } else { 0 };
            let color = if stale { cx.rng.choice(&COLORS) } else { 0 };
            words(&[0, 0, M32, 0, 0, picture, color])
        };
        obj.put(at, &item);
    }
    keys(cx).ids = ids;
    keys(cx).used = used;
    let chosen = cx.rng.choice(&[0, 1]);
    let hook = if cx.rng.random() < 0.6 { 0 } else { this0 };
    obj.put(0x2178, &words(&[0, chosen, hook]));
    obj.put(0x2184, &d(used));
    obj.put(0x2188, &d(cx.rng.choice(&[0, 1, 40, 41, 300])));
    obj.put(0x218C, &d(cx.rng.choice(&[0, 8, 20])));
    let index = if used != 0 {
        let any = cx.rng.randrange_to(used);
        cx.rng.choice(&[-1, any])
    } else {
        -1
    };
    obj.put(0x2190, &d(index));
    obj.put(0x2194, &d(rows));
    let owner = if cx.rng.random() < 0.4 { 0 } else { place(cx, 0x274)? };
    obj.put(0x2198, &d(owner));
    obj.put(0x219C, &[cx.rng.choice(&[0, 1]), 0, 0, 0]);
    obj.put(0x21A0, &words(&[1, 1, 1]));
    obj.put(0x21AC, &words(&[0, 0]));
    cx.st.write_sparse(a, &obj);
    Ok(a)
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "menu-drawn" => int(drawn(cx, edge)?),
        "menu-draw-index" => {
            let used = keys(cx).used;
            let e = edge_or_randrange(cx, edge, 3);
            if e == 0 || used == 0 {
                return int(M32);
            }
            int(if e == 1 { cx.rng.randrange_to(used) } else { used - 1 })
        }
        "menu-chosen" => {
            let used = keys(cx).used;
            let e = edge_or_randrange(cx, edge, 3);
            int(if e == 0 || used == 0 { M32 } else { cx.rng.randrange_to(used) })
        }
        "menu-x" | "menu-y" => {
            // The mouse's place in the menu's window, over it or off it, as the window's pointer
            // dispatch gives it (unclipped while it holds the input).
            let (w, h) = keys(cx).size;
            let size = if base == "menu-y" { h } else { w };
            let values = [-5, 0, size / 2, size - 1, size, size + 30];
            let v = match edge {
                Some(e) => values[e % values.len()],
                None => {
                    let inside = cx.rng.randrange_to(size);
                    cx.rng.choice(&[values[0], values[1], values[2], values[3], values[4], values[5], inside, inside, inside])
                }
            };
            int(v & M32)
        }
        "menu-char" => {
            const CHARS: [i64; 6] = [b'a' as i64, b'S' as i64, b'x' as i64, b'1' as i64, 0, b'E' as i64];
            int(match edge {
                Some(e) => CHARS[e],
                None => {
                    let other = cx.rng.randrange(0x20, 0x7F);
                    cx.rng.choice(&[CHARS[0], CHARS[1], CHARS[2], CHARS[3], CHARS[4], CHARS[5], other])
                }
            })
        }
        "menu-key" => {
            const KEYS: [i64; 9] = [0x0D, 0x1B, 0x26, 0x28, 0x62, 0x68, 0x41, 0x40026, 0x70];
            int(match edge {
                Some(e) => KEYS[e],
                None => {
                    let other = cx.rng.randrange(0x08, 0x80);
                    let mut list = KEYS.to_vec();
                    list.push(other);
                    cx.rng.choice(&list)
                }
            })
        }
        "menu-object" => int(menu(cx, edge)?),
        "right-click-menu" => int(right_click_menu(cx, edge)?),
        "scroll-menu" => {
            // The right-click menu split into pages as context_menu_split leaves it and its More item's hook pages
            // on: its first item 0, its last its items' (two at least), a page of fewer, the first shown one of
            // the pages', the direction either, the split's flag set.
            let a = right_click_menu(cx, edge)?;
            let used = keys(cx).used.max(2);
            let last = used - 1;
            let page = cx.rng.randrange(1, used);
            let top = cx.rng.randrange_to(last - page + 2);
            let direction = cx.rng.choice(&[-1, 1]);
            let words = [top, direction & M32, 1, last, 0, page];
            cx.st.write(a + 0x21B4, &words.iter().flat_map(|w| d(*w)).collect::<Vec<u8>>());
            cx.st.write(a + 0x21CC, &[cx.rng.randrange_to(2) as u8]);
            int(a)
        }
        // The menu's surface part, whose vtable's deleting destructor (0x0061b780) is called with it.
        "menu-surface" => int(menu(cx, edge)? + 0x274),
        "menu-slot" => {
            // measure's slots, every one of them in turn, and the slots of the items that check
            // and set_state found.
            let used = keys(cx).used;
            let e = edge_or_randrange(cx, edge, 3);
            if e == 0 || used == 0 {
                return int(if e != 2 { cx.rng.randrange_to(CAPACITY) } else { CAPACITY - 1 });
            }
            int(if e == 1 { cx.rng.randrange_to(used) } else { used - 1 })
        }
        "menu-item-text" => {
            // add_item_and_set_color's callers (0x004e8850) pass temp_str, an item's name and the
            // count after it, never null.
            let text: &[u8] = match edge {
                Some(e) => [&b"Settler (3)"[..], b"Worker", b"Ex&it|Alt+Q", b"Warrior (12)", b"a"][e],
                None => cx.rng.choice(&[&b"Settler (3)"[..], b"Worker", b"Warrior (12)"]),
            };
            int(string(cx, text)?)
        }
        "menu-measure-text" => {
            let text = edge_or_choice(cx, edge, &MEASURED);
            int(string(cx, text)?)
        }
        // default_font: the font the engine's start-up makes.
        "menu-default-font" => int(engine_fonts::font(cx)?),
        "menu-font" => {
            // font_14: none before the first menu is made, the default font's after
            // (context_menu_create, measure).
            let e = edge_or_randrange(cx, edge, 4);
            int(if e == 0 { 0 } else { engine_fonts::font(cx)? })
        }
        "menu-memory" => {
            let a = place(cx, SIZE)?;
            let bytes = cx.rng.randbytes(SIZE as usize);
            cx.st.write(a, &bytes);
            int(a)
        }
        "menu-id" => {
            let ids = keys(cx).ids.clone();
            let e = edge_or_randrange(cx, edge, 4);
            if e < 2 && !ids.is_empty() {
                return int(if e == 0 { ids[0] } else { *ids.last().unwrap() } & M32);
            }
            if e == 3 {
                return int(M32);
            }
            let mut missing = 1;
            while ids.contains(&missing) {
                missing += 1;
            }
            int(missing)
        }
        "menu-index" => {
            let used = keys(cx).used;
            let e = edge_or_randrange(cx, edge, 4);
            if used == 0 {
                return int(0);
            }
            int(match e {
                1 => used - 1,
                2 => 0,
                _ => cx.rng.randrange_to(used),
            })
        }
        "menu-icon" => {
            edge_or_randrange(cx, edge, 3);
            int(icon(cx)?)
        }
        "menu-color" => int(edge_or_choice(cx, edge, &COLORS)),
        "menu-owner" => {
            let e = edge_or_randrange(cx, edge, 2);
            int(if e == 0 { 0 } else { place(cx, 0x274)? })
        }
        "menu-delete-flags" => int(edge_or_randrange(cx, edge, 2) as i64),
        "menu-window" => {
            let a = place(cx, 0x274)?;
            let vt = place(cx, 0x118)?;
            let close = entry(cx, "thiscall0");
            cx.st.write(vt + 0x114, &d(close));
            cx.st.write(a, &d(vt));
            int(a)
        }
        "check-box-images" => {
            let size = match edge {
                Some(e) => [0x20, 0, 0x10][e],
                None => cx.rng.choice(&[0x20, 0x20, 0x10, 0]),
            };
            let mut data = Sparse::new(12);
            for k in 0..3 {
                let a = place(cx, 0x2C)?;
                cx.st.write(a, &sprite(size, size, 0));
                data.put(4 * k, &d(a));
            }
            Ok(Val::Bytes(data))
        }
        _ => panic!("engine_menus: no kind {base}"),
    }
}

/// A menu as it is shown: menu-object's, with its window's vtable, its parent and its owner
/// (none, or windows of their own), its place, and its surface a drawing surface of the drawing
/// world's whose jgl surface has the menu's rectangle.
fn drawn(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let a = menu(cx, edge)?;
    write_table(cx, a, MENU_SLOTS)?;
    drawing::world(cx)?;
    let surface = drawing::value_int(cx, "drawing-surface-live", Some(2))?;
    let mut data = read(cx, surface, 0x2B8);
    let jgl = unpack1("<I", &data, 4);
    let inner = read(cx, jgl + 4, 0x20);
    let used = keys(cx).used;
    let height = used.max(1) * 20 + 4;
    keys(cx).size = (WIDTH, height);
    let t = table(cx, &drawing::surface_slots_with(&[(0xD0, "menu_surface_rect"), (0xD4, "menu_surface_area")]))?;
    let own = place(cx, 0x34)?;
    let mut bytes = d(t).to_vec();
    bytes.extend_from_slice(&inner);
    bytes.extend_from_slice(&words(&[0, 0, WIDTH, height]));
    cx.st.write(own, &bytes);
    data[4..8].copy_from_slice(&d(own));
    cx.st.write(a + 0x274, &data);
    if cx.rng.random() < 0.5 {
        let parent = place(cx, 0x274)?;
        write_table(cx, parent, &[(0x8C, "thiscall2")])?;
        cx.st.write(a + 0x130, &d(parent));
    } else {
        cx.st.write(a + 0x130, &d(0));
    }
    // Its flags (none of window_create's), its area and its place.
    let (left, top) = (cx.rng.randrange(0, 900), cx.rng.randrange(0, 600));
    cx.st.write(a + 0x9C, &d(0));
    cx.st.write(a + 0x1AC, &pack("<2i", &[left, top]));
    cx.st.write(a + 0x1BC, &pack("<2i", &[0, 0]));
    let owner = word(cx, a + 0x2198);
    if owner != 0 {
        write_table(cx, owner, &[(0x78, "thiscall2")])?;
        let place_x = cx.rng.randrange(0, left + 1);
        let place_y = cx.rng.randrange(0, top + 1);
        cx.st.write(owner + 0x1AC, &pack("<2i", &[place_x, place_y]));
    }
    // The items' keys: the letter after the '&' in their texts' copies.
    for k in 0..used {
        let at = a + ITEMS as i64 + ITEM as i64 * k;
        let item = read(cx, at, 20);
        let (text, key) = (unpack1("<I", &item, 0), unpack1("<I", &item, 16));
        if key != 0 && text != 0 {
            cx.st.write(at + 0x10, &d(text));
        }
    }
    Ok(a)
}

fn callbacks() -> Vec<(String, Guest)> {
    // The jgl surface's rectangle (its slot 0xd0), which the menu's surface holds at +0x24,
    // copied to the address given, and that rectangle's address (slot 0xd4).
    vec![
        (
            "menu_surface_rect".to_owned(),
            g(1, l(&["push esi", "push edi", "lea esi, [ecx+0x24]", "mov edi, dword ptr [esp+12]", "mov ecx, 4", "cld", "rep movsd", "pop edi", "pop esi", "ret 4"])).this(),
        ),
        ("menu_surface_area".to_owned(), g(0, l(&["lea eax, [ecx+0x24]", "ret"])).this().returns(answers::pointer("the surface's rectangle", false))),
        ("menu_item_hook".to_owned(), g(3, rl(&["ret"]))),
        ("menu_draw_hook".to_owned(), g(1, rl(&["ret"]))),
    ]
}

fn kinds() -> Vec<KindDecl> {
    let this0: &[&'static str] = &["thiscall0"];
    let fonts = engine_fonts::guests();
    let mut drawn = drawing::GUEST_NAMES.to_vec();
    drawn.extend_from_slice(&["thiscall0", "thiscall2", "menu_surface_rect", "menu_surface_area"]);
    let e = EDGES.len() as i64;
    let mut out = vec![
        kind("menu-object", e, this0), kind("right-click-menu", e, &["thiscall0", "menu_scroll_hook"]), kind("scroll-menu", e, &["thiscall0", "menu_scroll_hook"]), kind("menu-drawn", e, &drawn), kind("menu-surface", e, this0), kind("menu-window", 1, this0), kind("menu-font", 2, &fonts),
        kind("menu-default-font", 1, &fonts),
    ];
    const PLAIN: [(&str, i64); 17] = [
        ("menu-draw-index", 3), ("menu-chosen", 3), ("menu-x", 4), ("menu-y", 6), ("menu-char", 6), ("menu-key", 9), ("menu-memory", 1), ("menu-slot", 3), ("menu-measure-text", 5),
        ("menu-item-text", 5), ("menu-id", 4), ("menu-index", 4), ("menu-icon", 3), ("menu-color", 2), ("menu-owner", 2), ("menu-delete-flags", 2), ("check-box-images", 3),
    ];
    out.extend(PLAIN.iter().map(|(b, e)| KindDecl::new(b, *e)));
    out
}

pub fn module() -> Module {
    let mut m = crate::common::module("engine_menus", kinds(), |cx, k: &Kind, edge| {
        hold_allocations(cx);
        value(cx, k.base, edge)
    });
    m.stubs = Some(|| Contribution { module: "ui.engine_menus", callbacks: callbacks(), ..Contribution::default() });
    m
}
