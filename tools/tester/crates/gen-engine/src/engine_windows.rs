//! Engine timers and window geometry, as their constructors and setters
//! leave them. The timer's API handles are opaque; its object and intervals come from
//! timer_configure_callback/method and start/stop (0x00620500 onward).

use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::DATA;
use civ3_gen::pack::pack_into;
use civ3_gen::state::M32;
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_stubs::answers;
use civ3_gen_stubs::guest::{g, l, rl, Guest};
use civ3_gen_stubs::tables::{Contribution, ImportStub};
use civ3_gen_world::cx::Cx;

use crate::common::*;
use crate::engine_regions::{self, RegionQuery, Regions};

// The presses' bridges, whose point follows the pressed buttons' flag.
const POINT_AFTER_BUTTONS: [&str; 2] = ["window_route_left_down", "window_route_right_down"];
// The manager's functions that the exit's destruction of open roots reaches after
// engine_shutdown has released jgl's screen surface.
const SHUTDOWN_REACHED: [&str; 3] = ["window_unregister_root", "windows_update", "windows_refresh_clips"];

/// What the kinds of the windows' worlds tell each other.
#[derive(Default)]
pub struct Keys {
    /// Drawn at every call, kept from the first.
    scroll_width: Option<i64>,
    pub tree_targets: Vec<i64>,
    pub dispatch_initial: i64,
    pub control_parent: i64,
    pub control_members: Vec<i64>,
    pub lifetime_hover: (i64, i64),
    pub lifetime_input: (i64, i64),
    pub lifetime_references: Vec<i64>,
    array_targets: Vec<i64>,
    timer_argument: i64,
    timer_interval: i64,
    configuring_timer: i64,
    pump_hover_secondary: i64,
    position_object: i64,
    scroll_v_bounds: (i64, i64),
    scroll_h_bounds: (i64, i64),
    jgl_module: i64,
    captured: i64,
}

pub fn keys<'a>(cx: &'a mut Cx) -> &'a mut Keys {
    cx.ctx.get_or_insert_with(Keys::default)
}

/// The window manager's world, once it is made.
#[derive(Clone)]
pub struct Manager {
    pub roots: Vec<i64>,
    pub all: Vec<i64>,
    pub spare: i64,
    pub order: Vec<i64>,
    pub screen: i64,
}

fn manager_of(cx: &Cx) -> Manager {
    cx.ctx.get::<Manager>().unwrap().clone()
}

/// The scroll bars' width: the draw comes whether it is set or not.
pub fn scroll_width(cx: &mut Cx) -> i64 {
    if let Some(width) = keys(cx).scroll_width {
        return width;
    }
    let width = cx.rng.choice(&[10, 20]);
    keys(cx).scroll_width = Some(width);
    width
}

/// A window tree of `edge` or a random number of children below its root, and one of
/// its windows.
pub fn window(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let bar_width = scroll_width(cx);
    let count = match edge {
        Some(e) => [0, 1, 2, 3][e],
        None => cx.rng.randrange_to(4) as usize,
    };
    let mut addresses = Vec::with_capacity(count + 1);
    for _ in 0..count + 1 {
        addresses.push(place(cx, 0x274)?);
    }
    let vtable = table(cx, &[(0x0C, "thiscall4")])?;
    let hook = place(cx, 20)?;
    cx.st.write(hook, &[0; 20]);
    write_table(cx, hook, &[(0x174, "drawing_height")])?;
    let inset = cx.rng.choice(&[0, 8, 16, 20, 32]);
    cx.st.write(hook + 16, &d(inset));
    for (k, a) in addresses.iter().copied().enumerate() {
        let mut fields = vec![0u8; 0x274];
        pack_into("<I", &mut fields, 0, &[vtable]);
        // Creation flags and frame settings are supplied by the caller; the geometry methods
        // only interpret these named bits.
        let mut flags = cx.rng.choice(&[0, 0x20, 0x8020, 0x1000, 0x11, 0x401, 4, 8, 12, 0x411, 0x8000, 0x40000020, 0x20000011]);
        // A child in its parent's control ring was registered through creation's flag0x100000
        // path; ordinary owned children needn't be.
        if k != 0 && word(cx, addresses[k - 1] + 0x9C) & 0x1000 == 0 {
            flags |= 0x100000;
        }
        pack_into("<I", &mut fields, 0x9C, &[flags]);
        // Creation0x00603e20 derives style bit2 from flags0x1d. The bit describes a frame; it
        // does not require a parent window.
        let style = 4 | (if flags & 0x1D != 0 { 2 } else { 0 }) | cx.rng.randrange_to(2);
        pack_into("<I", &mut fields, 0xA0, &[style]);
        pack_into("<I", &mut fields, 0x130, &[if k != 0 { addresses[k - 1] } else { 0 }]);
        let has_hook = cx.rng.randrange_to(2) != 0;
        pack_into("<I", &mut fields, 0x15C, &[if has_hook { hook } else { 0 }]);
        // Image defaults(24,8,-1), then startup54d3e0's(35,3,3). Setter callers subsequently
        // use border0/1 and bottom0.
        let (title, border, bottom) = cx.rng.choice(&[(24, 8, -1), (35, 3, 3), (35, 0, 0), (35, 1, 3), (35, 0, 3)]);
        pack_into("<III", &mut fields, 0x180, &[title, border, bottom]);
        pack_into("<I", &mut fields, 0xB0, &[a]);
        let (x, y) = (cx.rng.randrange(-1024, 2049), cx.rng.randrange(-1024, 2049));
        let (width, height) = (cx.rng.randrange(128, 2049), cx.rng.randrange(128, 2049));
        let client = if flags & 0x1D != 0 {
            // Creation60416... stores the requested outer rectangle, then derives client
            // coordinates with window_inner_rect666b0.
            let pad_x = if flags & 0x411 != 0 { border } else { 0 };
            let mut pad_top = if flags & 0x10 != 0 { title } else { pad_x };
            if has_hook && flags & 0x20000000 == 0 {
                pad_top += word(cx, hook + 16);
            }
            let pad_bottom = if flags & 0x411 != 0 { if bottom != -1 { bottom } else { border } } else { 0 };
            pack_into("<4I", &mut fields, 0x1BC, &[x, y, x + width, y + height]);
            [pad_x, pad_top, width - pad_x - (if flags & 8 != 0 { bar_width } else { 0 }), height - pad_bottom - (if flags & 4 != 0 { bar_width } else { 0 })]
        } else {
            // Unframed creation leaves its outer rectangle at ctor zero.
            [x, y, x + width, y + height]
        };
        pack_into("<4I", &mut fields, 0x1AC, &client);
        pack_into("<4I", &mut fields, 0x1CC, &client);
        pack_into("<4I", &mut fields, 0x1DC, &[0, 0, 1024, 768]);
        if k < count {
            let children = place(cx, 40)?;
            cx.st.write(children, &words(&[addresses[k + 1], 0, 0, 0, 0, 0, 0, 0, 0, 0]));
            pack_into("<I", &mut fields, 0x224, &[children]);
            pack_into("<I", &mut fields, 0x228, &[10]);
            pack_into("<I", &mut fields, 0x22C, &[1]);
            if flags & 0x1000 == 0 {
                let node = place(cx, 0x1C)?;
                cx.st.write(node, &words(&[0, addresses[k + 1], 0, node, node, 0, 0]));
                pack_into("<I", &mut fields, 0x138, &[node]);
                pack_into("<I", &mut fields, 0x13C, &[node]);
                pack_into("<I", &mut fields, 0x140, &[1]);
            }
        }
        cx.st.write(a, &fields);
    }
    keys(cx).tree_targets = addresses.clone();
    // Geometry follows parents; contains follows children. Starting in the middle exercises
    // both without a cycle that a real window tree lacks.
    let at = cx.rng.randrange_to(addresses.len() as i64) as usize;
    Ok(addresses[at])
}

fn shown(cx: &mut Cx, mut a: i64) -> bool {
    while a != 0 {
        if word(cx, a + 0xA0) & 1 == 0 {
            return false;
        }
        a = word(cx, a + 0x130);
    }
    true
}

/// The manager's drawing order of a shown window's tree: the windows drawn in their parents
/// first, those of flag 0x20 after, the window last. The world has no top window.
fn append_order(cx: &mut Cx, a: i64, order: &mut Vec<i64>) {
    let count = word(cx, a + 0x22C);
    let array = word(cx, a + 0x224);
    let children: Vec<i64> = (0..count).map(|i| word(cx, array + i * 4)).collect();
    for child in &children {
        if word(cx, *child + 0x9C) & 0x20 == 0 && shown(cx, *child) {
            append_order(cx, *child, order);
        }
    }
    for child in &children {
        if word(cx, *child + 0x9C) & 0x20 != 0 && shown(cx, *child) {
            append_order(cx, *child, order);
        }
    }
    if shown(cx, a) {
        order.push(a);
    }
}

/// The window manager's roots, of a count that the caller has drawn.
pub fn manager(cx: &mut Cx, edge: Option<usize>) -> R<()> {
    if cx.ctx.get::<Manager>().is_some() {
        return Ok(());
    }
    scroll_width(cx);
    let count = match edge {
        Some(e) => e as i64,
        None => cx.rng.randrange_to(5),
    };
    let (mut roots, mut all) = (Vec::new(), Vec::new());
    for _ in 0..count {
        let e = cx.rng.randrange_to(4) as usize;
        window(cx, Some(e))?;
        let chain = keys(cx).tree_targets.clone();
        roots.push(chain[0]);
        all.extend_from_slice(&chain);
        for a in chain {
            write_table(cx, a, &[(8, "thiscall0"), (0x0C, "thiscall4")])?;
        }
    }
    let spare = place(cx, 0x274)?;
    cx.st.write(spare, &[0; 0x274]);
    write_table(cx, spare, &[(8, "thiscall0")])?;
    let flags = cx.rng.choice(&[0, 0x2000000]);
    cx.st.write(spare + 0x9C, &d(flags));
    cx.st.write(spare + 0xA0, &d(4));
    cx.st.write(spare + 0xB0, &d(spare));
    let mut order = Vec::new();
    for a in &roots {
        if shown(cx, *a) {
            append_order(cx, *a, &mut order);
        }
    }
    let clip = rect(cx, [0, 0, 1024, 768])?;
    let screen = place(cx, 0x24)?;
    cx.st.write(screen, &[0; 0x24]);
    write_table(cx, screen, &[(0xD0, "drawing_get_clip"), (0xD4, "drawing_clip")])?;
    cx.st.write(screen + 8, &d(clip));
    cx.ctx.set(Manager { roots, all, spare, order, screen });
    Ok(())
}

/// The slots of the pointer dispatch's windows, which the window-route kinds' targets add to.
pub const POINTER_SLOTS: Slots = &[
    (0x30, "window_region_handled"), (0x34, "window_region_handled"), (0x38, "window_region_handled"), (0x3C, "window_region_handled"),
    (0x40, "window_region_handled"), (0x44, "window_region_handled"), (0x48, "window_region_handled"), (0x4C, "window_region_handled"),
    (0x74, "thiscall2"), (0x78, "thiscall2"), (0x7C, "thiscall2"), (0x80, "thiscall2"), (0x84, "thiscall2"), (0x88, "thiscall2"),
    (0x98, "thiscall2"), (0x9C, "thiscall2"), (0xA4, "thiscall2"), (0xA8, "thiscall2"), (0xAC, "thiscall2"), (0xB0, "thiscall2"),
    (0xB4, "thiscall2"), (0xB8, "thiscall2"), (0xBC, "thiscall2"), (0xC0, "thiscall2"),
];

fn pointer_input(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let region_map = engine_regions::regions(cx, edge, Regions::Plain)?;
    let obj = place(cx, 0x274)?;
    let mut data = vec![0u8; 0x274];
    let t = table(cx, POINTER_SLOTS)?;
    pack_into("<I", &mut data, 0, &[t]);
    let flags = cx.rng.choice(&[0, 0, 0x200000]);
    pack_into("<I", &mut data, 0x9C, &[flags]);
    let style = cx.rng.choice(&[5, 5, 13]);
    pack_into("<I", &mut data, 0xA0, &[style]);
    data[0xBC..0x11C].copy_from_slice(&read(cx, region_map, 0x60));
    let hook = place(cx, 4)?;
    write_table(cx, hook, &[(0x1C, "thiscall0")])?;
    for offset in (0x14..0x9C).step_by(4) {
        let v = if cx.rng.randrange_to(2) != 0 { hook } else { 0 };
        pack_into("<I", &mut data, offset, &[v]);
    }
    let cdecl2 = entry(cx, "cdecl2");
    for offset in (0x23C..0x25C).step_by(4) {
        let v = if cx.rng.randrange_to(2) != 0 { cdecl2 } else { 0 };
        pack_into("<I", &mut data, offset, &[v]);
    }
    cx.st.write(obj, &data);
    keys(cx).dispatch_initial = obj;
    Ok(obj)
}

fn key_input(cx: &mut Cx, edge: Option<usize>, raw: bool) -> R<i64> {
    let depth = match edge {
        Some(e) => e,
        None => cx.rng.randrange_to(4) as usize,
    };
    let mut windows = Vec::with_capacity(depth + 1);
    for _ in 0..depth + 1 {
        windows.push(place(cx, 0x274)?);
    }
    let vt = table(cx, &[(0x8C, "window_key_two"), (0x90, "window_key_one"), (0x94, "window_key_one"), (0xD4, "window_key_one"), (0x12C, "thiscall0")])?;
    let hook = place(cx, 4)?;
    write_table(cx, hook, &[(0x1C, "thiscall0")])?;
    for (i, obj) in windows.iter().copied().enumerate() {
        let mut data = vec![0u8; 0x274];
        pack_into("<I", &mut data, 0, &[vt]);
        // Modal input routing reaches disabled controls as well; dispatch rejects disabled
        // flag 0x200000 and transient style bit 8 itself.
        let flags = cx.rng.choice(&[0, 0, 0x200000]);
        pack_into("<I", &mut data, 0x9C, &[flags]);
        let style = cx.rng.choice(&[5, 5, 13]);
        pack_into("<I", &mut data, 0xA0, &[style]);
        pack_into("<I", &mut data, 0x130, &[if i != 0 { windows[i - 1] } else { 0 }]);
        if i < depth {
            let node = place(cx, 0x1C)?;
            cx.st.write(node, &words(&[0, windows[i + 1], 0, node, node, 0, 0]));
            pack_into("<5I", &mut data, 0x134, &[0, node, node, 1, 0]);
        }
        if raw {
            for offset in [0x26C, 0x270] {
                if cx.rng.randrange_to(2) != 0 {
                    let bar = place(cx, 0x13C0)?;
                    cx.st.write(bar, &vec![0u8; 0x13C0]);
                    cx.st.write(bar, &d(vt));
                    pack_into("<I", &mut data, offset, &[bar]);
                }
            }
            let v = if cx.rng.randrange_to(2) != 0 { entry(cx, "window_hook_one") } else { 0 };
            pack_into("<I", &mut data, 0x260, &[v]);
        }
        for offset in [0x38, 0x3C, 0x40] {
            let v = if cx.rng.randrange_to(2) != 0 { hook } else { 0 };
            pack_into("<I", &mut data, offset, &[v]);
        }
        let v = if cx.rng.randrange_to(2) != 0 { entry(cx, "window_hook_two") } else { 0 };
        pack_into("<I", &mut data, 0x25C, &[v]);
        let v = if cx.rng.randrange_to(2) != 0 { entry(cx, "window_hook_one") } else { 0 };
        pack_into("<I", &mut data, 0x264, &[v]);
        cx.st.write(obj, &data);
    }
    keys(cx).dispatch_initial = windows[0];
    Ok(windows[0])
}

/// A window's region map's object as window_construct leaves it.
pub fn empty_regions(cx: &Cx) -> [u8; 0x60] {
    let mut region = [0u8; 0x60];
    pack_into("<Iii", &mut region, 0, &[cx.places["region_map_vtable"], -1, -1]);
    pack_into("<i", &mut region, 0x18, &[-1]);
    pack_into("<I", &mut region, 0x20, &[cx.places["timer_vtable"]]);
    pack_into("<I", &mut region, 0x48, &[5]);
    pack_into("<I", &mut region, 0x5C, &[1000]);
    region
}

/// A constructed window, optionally made with controls and scroll bars and owned frame
/// surfaces. Failed frame allocation leaves a prefix of the four surfaces; successful creation
/// leaves all four.
fn lifetime(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    value_int(cx, "window-focus-ring", edge.map(|e| e % 5))?;
    let obj = keys(cx).control_parent;
    let children = keys(cx).control_members.clone();
    let vt = table(cx, &[(0, "thiscall1"), (8, "thiscall0"), (0x10, "thiscall0"), (0x1C, "window_detach_bar")])?;
    cx.st.write(obj, &d(vt));
    cx.st.write(obj + 0x134, &d(cx.places["control_list_vtable"]));
    cx.st.write(obj + 0xB0, &d(obj));
    let open = cx.rng.randrange_to(2);
    cx.st.write(obj + 0xA0, &d(4 | open));
    cx.st.write(obj + 0x220, &d(2));
    let region = empty_regions(cx);
    cx.st.write(obj + 0xBC, &region);
    for child in &children {
        cx.st.write(*child, &d(vt));
        cx.st.write(*child + 0xBC, &region);
        cx.st.write(*child + 0x134, &d(cx.places["control_list_vtable"]));
        cx.st.write(*child + 0xB0, &d(*child));
        cx.st.write(*child + 0x220, &d(2));
    }
    if !children.is_empty() {
        let array = place(cx, 40)?;
        let mut list = children.clone();
        list.resize(10, 0);
        cx.st.write(array, &words(&list));
        cx.st.write(obj + 0x224, &words(&[array, 10, children.len() as i64]));
    }
    let mut refs = vec![0, obj];
    refs.extend_from_slice(&children);
    let mut flags = 0;
    if matches!(edge, Some(1 | 3 | 5)) || edge.is_none() && cx.rng.randrange_to(2) != 0 {
        let parent = place(cx, 0x274)?;
        cx.st.write(parent, &[0; 0x274]);
        cx.st.write(parent, &d(vt));
        cx.st.write(parent + 0xA0, &d(5));
        let array = place(cx, 40)?;
        cx.st.write(array, &words(&[obj, 0, 0, 0, 0, 0, 0, 0, 0, 0]));
        cx.st.write(parent + 0x224, &words(&[array, 10, 1]));
        cx.st.write(obj + 0x130, &d(parent));
        let node = place(cx, 0x1C)?;
        let payload = place(cx, 4)?;
        cx.st.write(payload, &[0; 4]);
        cx.st.write(node, &words(&[0, obj, payload, node, node, 0, 0]));
        cx.st.write(parent + 0x134, &words(&[cx.places["control_list_vtable"], node, node, 1, 0, 0]));
        flags |= 0x100000;
        refs.push(parent);
    }
    let owned_vt = table(cx, &[(0, "thiscall1"), (0xC, "thiscall1")])?;
    fn owned(cx: &mut Cx, vt: i64, size: i64) -> R<i64> {
        let a = place(cx, size)?;
        cx.st.write(a, &vec![0u8; size as usize]);
        cx.st.write(a, &d(vt));
        Ok(a)
    }
    let frames = match edge {
        Some(e) if e < 5 => e as i64,
        _ => cx.rng.randrange_to(5),
    };
    for i in 0..frames {
        let a = owned(cx, owned_vt, 0x2B8)?;
        cx.st.write(obj + 0x11C + 4 * i, &d(a));
    }
    for i in 0..3 {
        if cx.rng.randrange_to(2) != 0 {
            let a = owned(cx, owned_vt, 0x6D4)?;
            cx.st.write(obj + 0x150 + 4 * i, &d(a));
        }
    }
    for (offset, bit) in [(0x26C, 8), (0x270, 4)] {
        if cx.rng.randrange_to(2) != 0 {
            let a = owned(cx, owned_vt, 0x13C0)?;
            cx.st.write(obj + offset, &d(a));
            flags |= bit;
        }
    }
    if flags & 12 != 0 {
        if cx.rng.randrange_to(2) != 0 {
            flags |= 0x40;
        }
        let open = cx.rng.randrange_to(2);
        cx.st.write(obj + 0xA0, &d(6 | open));
    }
    cx.st.write(obj + 0x9C, &d(flags));
    if cx.rng.randrange_to(2) != 0 {
        let title = place(cx, 6)?;
        cx.st.write(title, b"Title\0");
        cx.st.write(obj + 0x14C, &d(title));
    }
    let hovered = cx.rng.choice(&refs);
    keys(cx).lifetime_hover = if cx.rng.randrange_to(2) != 0 { (hovered, 0) } else { (0, hovered) };
    let captured = cx.rng.choice(&refs);
    keys(cx).lifetime_input = cx.rng.choice(&[(0, 0), (captured, 0), (0, captured), (captured, captured)]);
    keys(cx).lifetime_references = refs;
    Ok(obj)
}

fn array(cx: &mut Cx, edge: Option<usize>, shrink: bool, full: bool) -> R<i64> {
    // Window creation inserts its owned window once; reordering only moves that existing
    // entry. Capacities come from +/-10 grow/shrink methods.
    let mut count: i64 = match edge {
        Some(e) => [0, 1, 2, 9, 10, 11][e],
        None => cx.rng.randrange_to(21),
    };
    if full {
        count = match edge {
            Some(e) => [0, 10, 20][e],
            None => cx.rng.randrange_to(4) * 10,
        };
    }
    let capacity = if shrink { ((count + 9) / 10 + 1) * 10 } else { (count + 9) / 10 * 10 };
    let mut addresses = Vec::with_capacity(count as usize + 2);
    for _ in 0..count + 2 {
        addresses.push(place(cx, 0x274)?);
    }
    let vtable = table(cx, &[(0x08, "thiscall0")])?;
    for a in &addresses {
        let mut fields = vec![0u8; 0x274];
        pack_into("<I", &mut fields, 0, &[vtable]);
        let flags = cx.rng.choice(&[0x20, 0x2000020]);
        pack_into("<I", &mut fields, 0x9C, &[flags]);
        pack_into("<I", &mut fields, 0x130, &[if *a != addresses[0] { addresses[0] } else { 0 }]);
        cx.st.write(*a, &fields);
    }
    let children = if capacity != 0 { place(cx, capacity * 4)? } else { 0 };
    if capacity != 0 {
        let mut list = addresses[1..count as usize + 1].to_vec();
        list.resize(capacity as usize, 0);
        cx.st.write(children, &words(&list));
    }
    cx.st.write(addresses[0] + 0x224, &words(&[children, capacity, count]));
    keys(cx).array_targets = addresses[1..count as usize + 2].to_vec();
    // Growth uses an unchecked allocation. A failure crashes the original before returning to
    // any game caller (0x006034a0, 0x00603510).
    cx.ctx.allocations_hold = true;
    Ok(addresses[0])
}

fn timer_user(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<i64> {
    let kinds = if base == "timer-method-user" { 4 } else { 2 };
    let mut mode = match edge {
        Some(e) => e as i64,
        None => cx.rng.randrange_to(kinds),
    };
    if base == "timer-window-user" {
        mode = if mode == 0 { 1 } else { 3 };
    } else if base == "timer-repeat-user" {
        mode += 1;
    }
    let argument = place(cx, 4)?;
    cx.st.write(argument, &[0; 4]);
    keys(cx).timer_argument = argument;
    let user = if mode == 3 {
        let user = place(cx, 4)?;
        cx.st.write(user, &[0; 4]);
        keys(cx).timer_argument = 37;
        reached(cx, "s1", "map delayed selection4eb469/4eb6d7 forwards its MainScreen context to timer_set_window and timer_configure_method");
        user
    } else {
        mode
    };
    if mode != 0 && mode != 3 {
        reached(cx, "s1", "region_map_hover60f4fb forwards any matched index below count; button repeat60b48e/60b508/60b777/60b9ea forwards1/2");
    }
    let intervals: &[i64] = if mode == 3 {
        &[250, 500]
    } else if base != "timer-method-user" {
        &[50]
    } else if mode == 0 {
        &[500, 1000]
    } else {
        &[50, 500, 1000]
    };
    let configured = cx.rng.choice(intervals);
    keys(cx).timer_interval = configured;
    let obj = keys(cx).configuring_timer;
    if word(cx, obj + 0x14) != 0 {
        // A configured timer is reused by the same owner. Region indices and repeat phases may
        // change, but the owning context does not.
        let argument = keys(cx).timer_argument;
        cx.st.write(obj + 0x18, &words(&[argument, user]));
        cx.st.write(obj + 0x20, &d(configured));
        if configured != 50 {
            cx.st.write(obj + 8, &d(1));
        }
    }
    Ok(user)
}

fn timer(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<i64> {
    let a = place(cx, 0x30)?;
    timer_at(cx, a, base, edge)?;
    Ok(a)
}

/// An `engine-timer` (or variant `base`) made at `a`, a member of another object.
pub fn timer_at(cx: &mut Cx, a: i64, base: &str, edge: Option<usize>) -> R<()> {
    // 0x006238b0 configures a text caret before 0x00625890 starts it; the other starts are
    // called by the configuring wrappers. Reset and newly constructed timers occur in stop and
    // destruction, but not start.
    let mut kind = match base {
        "engine-timer-caret" | "engine-timer-plain" => 1,
        "engine-timer-method" | "timer-start-window" => 2,
        _ => cx.rng.randrange(1, 3),
    };
    let intervals: [i64; 8] = if kind == 1 { [66, 500, 1000, 4000, 30000, 59999, 500, 66] } else { [50, 250, 500, 1000, 50, 250, 500, 1000] };
    let mut interval = edge_or_choice(cx, edge, &intervals);
    if base == "engine-timer-caret" {
        interval = 500;
    } else if base == "engine-timer-plain" && interval == 500 {
        interval = 66;
    } else if base == "timer-start-periodic" && kind == 2 {
        interval = 50;
    }
    if matches!(base, "engine-timer" | "engine-timer-caret" | "engine-timer-plain" | "engine-timer-method") && cx.rng.randrange_to(4) == 0 {
        kind = 0;
        interval = 0;
    }
    let mut running = if kind != 0 { cx.rng.randrange_to(2) } else { 0 };
    let mut flags = if kind == 2 {
        if running != 0 && interval != 50 { cx.rng.choice(&[1, 3]) } else { cx.rng.choice(&[0, 1, 3]) }
    } else {
        0
    };
    if base == "timer-start-window" || base == "timer-start-periodic" && (kind == 2 || interval != 500) {
        running = 0;
    }
    if matches!(base, "timer-start-periodic" | "timer-start-window") {
        flags = 0;
    }
    let callback = if kind == 1 { entry(cx, "cdecl1") } else { 0 };
    let method = if kind == 2 { entry(cx, "cdecl2") } else { 0 };
    let mut receiver = place(cx, 4)?;
    cx.st.write(receiver, &[0; 4]);
    let mut user = if kind == 1 {
        receiver
    } else if interval == 50 {
        cx.rng.choice(&[1, 2])
    } else if kind == 2 {
        cx.rng.randrange_to(3)
    } else {
        0
    };
    if base == "timer-start-window" && interval == 50 {
        user = 1;
    }
    if kind == 2 && (interval == 250 || interval == 500 && cx.rng.randrange_to(2) != 0) {
        user = receiver;
        receiver = 37;
    }
    let ticking = if running != 0 { cx.rng.randrange_to(2) } else { 0 };
    let fields = [
        cx.places["timer_vtable"], 0, flags, if running != 0 { a } else { 0 }, callback, method, if method != 0 { receiver } else { 0 }, user,
        interval, ticking, 5, 0,
    ];
    cx.st.write(a, &words(&fields));
    if matches!(base, "engine-timer-caret" | "engine-timer-plain" | "engine-timer-method") {
        keys(cx).configuring_timer = a;
    }
    Ok(())
}

/// The focus ring's window `from` (`window-focus-ring`'s parent or one of its controls) moved to `to`,
/// the place an object of the game has its window at (the text field's form, the popup choices'):
/// its bytes, and the ring's pointers to it, the controls' parent (+0x130) or its node's control (+4).
pub fn move_ring_window(cx: &mut Cx, from: i64, to: i64) {
    // Dword by dword: each its last write's (the ring's fields are written over the window's zeros).
    let mut bytes = Vec::with_capacity(0x274);
    for at in (0..0x274).step_by(4) {
        bytes.extend_from_slice(&d(word(cx, from + at)));
    }
    cx.st.write(to, &bytes);
    let parent = keys(cx).control_parent;
    let members = keys(cx).control_members.clone();
    if from == parent {
        for m in &members {
            cx.st.write(m + 0x130, &d(to));
        }
        keys(cx).control_parent = to;
        return;
    }
    let (mut node, count) = (word(cx, parent + 0x138), word(cx, parent + 0x140));
    for _ in 0..count {
        if word(cx, node + 4) == from {
            cx.st.write(node + 4, &d(to));
        }
        node = word(cx, node + 0xC);
    }
    for m in &mut keys(cx).control_members {
        if *m == from {
            *m = to;
        }
    }
}

pub fn value_int(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<i64> {
    value(cx, base, edge).map(|v| v.int())
}

pub fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "timer-method-user" | "timer-window-user" | "timer-repeat-user" => int(timer_user(cx, base, edge)?),
        "timer-method-argument" => {
            reached(cx, "s2", "map delayed selection4eb469/4eb6d7 pass a16-bit linear tile index; button repeat60b48e/60b508 instead passes its Control pointer and region hover60f4fb passes its Map pointer");
            int(keys(cx).timer_argument)
        }
        "timer-plain-interval" => {
            let obj = keys(cx).configuring_timer;
            let previous = word(cx, obj + 0x20);
            let intervals: &[i64] = if previous == 66 {
                &[66]
            } else if previous == 1000 || previous == 4000 {
                &[1000, 4000]
            } else if previous >= 30000 {
                &[30000, 59999]
            } else {
                &[66, 1000, 4000, 30000, 59999]
            };
            let interval = wrapped_or_choice(cx, edge, intervals);
            if interval > 59081 {
                reached(cx, "s2", "ambience4d7f60 computes rand()%30000+30000; rand's0..32767 domain permits every30000..59999 interval");
            }
            int(interval)
        }
        "timer-plain-user" => {
            let obj = keys(cx).configuring_timer;
            let mut user = word(cx, obj + 0x1C);
            if user == 0 {
                user = place(cx, 4)?;
                cx.st.write(user, &[0; 4]);
            }
            int(user)
        }
        "timer-method-interval" => {
            let interval = keys(cx).timer_interval;
            if interval == 50 {
                reached(cx, "s3", "scrollbar_create60d03a/60d1a7 sets its buttons' repeat interval50; button60b48e/60b508 forwards it through timer_set_window into timer_configure_method");
            }
            int(interval)
        }
        "timer-message-window" => {
            reached(cx, "s0", "the platform's jgl window handle is1; timer dispatch user32.cpp forwards that opaque HWND to the callback");
            int(1)
        }
        "timer-clock" => {
            reached(cx, "s3", "DispatchMessage forwards the WM_TIMER message timestamp from tick_count; elapsed milliseconds are not bounded by recorded session durations");
            int(100000)
        }
        "window-dispatch-initial" => int(keys(cx).dispatch_initial),
        "window-pointer-alternate" => {
            let mode = match edge {
                Some(e) => e as i64,
                None => cx.rng.randrange_to(2),
            };
            if mode != 0 {
                let at = if POINT_AFTER_BUTTONS.contains(&cx.ctx.function.as_str()) { "s3" } else { "s2" };
                reached(cx, at, "window_at_pointer609110 sets mode1 for captured secondary input or a frame hit selected by608d50; it forwards that mode through608a40..608c50");
            }
            int(mode)
        }
        "window-pump-hover-primary" => {
            let obj = window(cx, None)?;
            for a in keys(cx).tree_targets.clone() {
                let style = word(cx, a + 0xA0);
                cx.st.write(a + 0xA0, &d(style | 1));
            }
            let which = match edge {
                Some(e) => e as i64,
                None => cx.rng.randrange_to(3),
            };
            keys(cx).pump_hover_secondary = if which == 2 { obj } else { 0 };
            if which == 1 {
                reached(cx, "g:hovered_window", "raw button down608a40/608bd0 stores the shown window until button up; a held mouse button leaves it nonnull between pump iterations");
            }
            int(if which == 1 { obj } else { 0 })
        }
        "window-pump-hover-secondary" => {
            let obj = keys(cx).pump_hover_secondary;
            if obj != 0 {
                reached(cx, "g:hovered_window2", "raw button down608a40/608bd0 stores the shown window for secondary/frame input until button up; this excludes the primary hovered window");
            }
            int(obj)
        }
        "engine-frame-defaults" => int(cx.places["window_frame_initial"]),
        "window-drawing-start" => {
            let count = match edge {
                Some(e) => e + 1,
                None => cx.rng.randrange(1, 5) as usize,
            };
            manager(cx, Some(count))?;
            let m = manager_of(cx);
            let obj = m.roots[0];
            let style = word(cx, obj + 0xA0);
            cx.st.write(obj + 0xA0, &d(style | 1));
            // windows_update cleared the order immediately before invoking its first open
            // root. The old unused entries remain irrelevant.
            cx.ctx.get_mut::<Manager>().unwrap().order.clear();
            int(obj)
        }
        "window-manager-roots" | "window-manager-count" | "window-manager-order" | "window-manager-draw-count"
        | "window-manager-target" | "window-manager-self" | "window-new-root" | "window-position" | "window-screen-jgl" => {
            // A window of the manager's needs at least one root.
            let edge_of_manager = match base {
                "window-manager-roots" => edge,
                "window-manager-self" | "window-position" => Some(match edge {
                    Some(e) => e + 1,
                    None => cx.rng.randrange(1, 5) as usize,
                }),
                _ => None,
            };
            manager(cx, edge_of_manager)?;
            let m = manager_of(cx);
            match base {
                "window-manager-roots" => {
                    let mut list = m.roots.clone();
                    list.resize(128, 0);
                    Ok(Val::Bytes(whole(&words(&list))))
                }
                "window-manager-count" => int(m.roots.len() as i64),
                "window-manager-order" => {
                    let mut list = m.order.clone();
                    list.resize(512, 0);
                    Ok(Val::Bytes(whole(&words(&list))))
                }
                "window-manager-draw-count" => int(m.order.len() as i64),
                "window-screen-jgl" => {
                    // jgl's screen surface, from engine_start (0x0056c31a passes flag 0x8000)
                    // before any window until engine_shutdown releases it (0x006204e7); after
                    // that only the exit's destruction of open roots reaches the manager.
                    if !SHUTDOWN_REACHED.contains(&cx.ctx.function.as_str()) || !m.roots.is_empty() || edge != Some(0) {
                        return int(m.screen);
                    }
                    reached(cx, "g:window_screen_surface+4", "engine_shutdown 0x006204b0 releases jgl's screen surface at the program's end, and the exit's destruction of a form still open reaches window_reset's 0x006039d8, then windows_update and windows_refresh_clips");
                    int(0)
                }
                "window-new-root" => int(m.spare),
                "window-manager-target" => {
                    let mut list = vec![m.spare];
                    list.extend_from_slice(&m.roots);
                    int(cx.rng.choice(&list))
                }
                _ => {
                    let obj = cx.rng.choice(&m.all);
                    keys(cx).position_object = obj;
                    int(obj)
                }
            }
        }
        "window-position-x" | "window-position-y" => {
            // The callers compute the place (window_fit's 0x00606fcd..0x00607018, the scroll
            // bars' 0x0060ddad..0x0060de0f, the context menu's 0x0061a789, the list's
            // 0x00613c22) without bounding it.
            reached(cx, if base.ends_with("-y") { "s1" } else { "s0" }, "window_move's callers compute the place (0x00606fcd, 0x0060ddad, 0x0061a789, 0x00613c22) with no clamp");
            let v = match edge {
                Some(e) => [-1, 0, 1, 100, 400][e],
                None => cx.rng.randrange(-1024, 2049),
            };
            int(v & M32)
        }
        "window-parent-clip" => {
            let obj = keys(cx).position_object;
            if edge == Some(0) {
                return int(obj + 0x1DC);
            }
            let at = place(cx, 16)?;
            let r = cx.rng.choice(&[[0, 0, 1024, 768], [0, 0, 0, 0], [10, 20, 500, 400]]);
            cx.st.write(at, &words(&r));
            int(at)
        }
        "window-resource-defaults" => {
            let font = place(cx, 0x20)?;
            cx.st.write(font, &[0; 0x20]);
            // Startup0x54d3e0 installs its24px title font atcad3d8; before font setup the
            // resource block is BSS zero.
            let title = if edge == Some(1) || edge.is_none() && cx.rng.randrange_to(2) != 0 { font } else { 0 };
            Ok(Val::Bytes(whole(&words(&[0, title, 0, 0]))))
        }
        "window-focus-member" => {
            let e = match edge {
                Some(e) => e + 1,
                None => cx.rng.randrange(1, 5) as usize,
            };
            value(cx, "window-focus-ring", Some(e))
        }
        "window-lifetime" => int(lifetime(cx, edge)?),
        "window-hover-primary" | "window-hover-secondary" => {
            let secondary = base.ends_with("secondary");
            let hover = keys(cx).lifetime_hover;
            let held = if secondary { hover.1 } else { hover.0 };
            if held != 0 {
                reached(cx, if secondary { "g:hovered_window2" } else { "g:hovered_window" }, "the presses (0x00608a69..0x00608a7d, 0x00608bf8..0x00608c0c) keep the pressed window until the release (0x00608b3a, 0x00608c6a); a press that closes its window (a button's) destroys it first");
            }
            int(held)
        }
        "window-input-primary" | "window-input-secondary" => {
            let secondary = base.ends_with("secondary");
            let input = keys(cx).lifetime_input;
            let held = if secondary { input.1 } else { input.0 };
            if held != 0 {
                reached(cx, if secondary { "g:ui_defaults+0x6c" } else { "g:ui_defaults+0x68" }, "the pointer's capture: window_at_pointer (0x00609188, 0x006091a3), button_press 0x0060b40c, scroll_bar_press 0x0060d88d, edit_field_press 0x0062590c and context_menu_open 0x0061a7a2 keep the window until the release; a press that closes its window destroys it first");
            }
            int(held)
        }
        "window-lifetime-reference" => {
            let refs = keys(cx).lifetime_references.clone();
            int(cx.rng.choice(&refs))
        }
        "window-tooltip-owner" => {
            let refs = keys(cx).lifetime_references.clone();
            let owner = cx.rng.choice(&refs);
            if owner != 0 {
                reached(cx, "g:tooltip_owner", "window_show_tip 0x00609c22 keeps the window whose tip is shown until tooltip_hide 0x00609d72; closing or remaking the window while its tip shows reaches window_reset");
            }
            int(owner)
        }
        "window-control-list" | "window-control-member" => {
            value_int(cx, "window-focus-ring", edge)?;
            let parent = keys(cx).control_parent;
            if base == "window-control-list" {
                cx.st.write(parent + 0x134, &d(cx.places["control_list_vtable"]));
                return int(parent + 0x134);
            }
            let members = keys(cx).control_members.clone();
            if !members.is_empty() && cx.rng.randrange_to(2) != 0 {
                return int(cx.rng.choice(&members));
            }
            // Disabled input skips registration in0x604590; reset can still search for such a
            // window among its parent's other controls.
            let obj = place(cx, 0x274)?;
            cx.st.write(obj, &[0; 0x274]);
            cx.st.write(obj + 0x130, &d(parent));
            cx.st.write(obj + 0x9C, &d(0x300000));
            int(obj)
        }
        "window-pixel" | "window-extent" => {
            let v = if base == "window-pixel" {
                match edge {
                    Some(e) => [0, 1, -1, 768, 1024, 1280, -1024, 2048][e],
                    None => cx.rng.randrange(-1024, 2049),
                }
            } else {
                match edge {
                    Some(e) => [0, 1, 2, 10, 20, 1024][e],
                    None => cx.rng.randrange(0, 2049),
                }
            };
            let at = place(cx, 4)?;
            cx.st.write(at, &d(v));
            int(at)
        }
        "window-rectangle" => int(engine_regions::engine_rect(cx, edge)?),
        "window-region-x" | "window-region-y" => {
            let y = base.ends_with("-y");
            // The point is the first two arguments, or the next two after the pressed buttons'
            // flag of the presses (window_route_*_down).
            let first = i64::from(POINT_AFTER_BUTTONS.contains(&cx.ctx.function.as_str()));
            reached(cx, &format!("s{}", first + i64::from(y)), "window_at_pointer609110 keeps captured input routed to the window outside its bounds;604ba0/604c70 translate signed screen coordinates without clamping");
            let q = cx.ctx.get::<RegionQuery>().unwrap();
            int((if y { q.1 } else { q.0 }) & M32)
        }
        "window-scroll-position" | "window-scroll-h-position" => {
            let vertical = base == "window-scroll-position";
            let (_, high) = if vertical { keys(cx).scroll_v_bounds } else { keys(cx).scroll_h_bounds };
            let values = [if vertical { -1 } else { 0 }, 0, high.div_euclid(2), high, (high - 1).max(0), if high != 0 { 1 } else { 0 }];
            let position = edge_or_choice(cx, edge, &values);
            if position >= 0 {
                reached(cx, "s0", "listbox_select615fa0 and listbox_wheel618f10 compute a top item from runtime list/file counts; they do not impose the recorded86-item bound");
            }
            int(position & M32)
        }
        "window-scroll-limit" => {
            let maximum = match edge {
                Some(e) => [-1, 0, 1, 4, 127][e],
                None => cx.rng.randrange(-1, 128),
            };
            reached(cx, "s1", "listbox_initialize616720/refresh618af0 pass itemcount-1 (or itemcount/rows-1); file/list enumeration is not bounded by the recorded123 items");
            int(maximum & M32)
        }
        "window-scroll-page" => {
            let page = edge_or_choice(cx, edge, &[1, 4, 10]);
            if page == 1 {
                reached(cx, "s0", "listbox_initialize616720/refresh618af0 pass visibleRows-1; visibleRows comes from widget geometry/font height, and two visible rows are permitted");
            }
            int(page)
        }
        "window-show-target" => int(window(cx, edge)?),
        "engine-jgl-name" => {
            // Startup0x56c... passes this literal through0x620310 to the loader.
            let name = place(cx, 8)?;
            cx.st.write(name, b"jgl.dll\0");
            int(name)
        }
        "engine-jgl-loader" | "engine-jgl-release" => {
            let obj = place(cx, 4)?;
            write_table(cx, obj, &[(0xC, "thiscall0")])?;
            if base == "engine-jgl-release" {
                // engine_shutdown's (0x006204fb) jgl, or none: where engine_load_jgl releases the
                // module it opened (0x006343fa, 0x0063440b), before jgl is written, or where an
                // error ends the game before engine_start, whose exit runs engine_shutdown
                // (error_message's, 0x0056c540; the campaign record's static constructor,
                // 0x004a8450, resolves Text\labels.txt with fatal set), with no module either.
                let released = if edge == Some(1) || edge.is_none() && cx.rng.randrange_to(2) != 0 { obj } else { 0 };
                // The module's handle, of the platform's (an address, as the games' are).
                keys(cx).jgl_module = if released != 0 || cx.rng.randrange_to(2) != 0 { place(cx, 4)? } else { 0 };
                return int(released);
            }
            let which = match edge {
                Some(e) => e as i64,
                None => cx.rng.randrange_to(4),
            };
            // Slots0x178/17c are the last two reserved tester dwords, after BATTLE_PREFS_MARK0x174
            // and before Layout's allocation region0x180.
            let factory = if which == 1 { 0 } else { entry(cx, "engine_jgl_factory") };
            cx.st.write(DATA + 0x178, &d(factory));
            cx.st.write(DATA + 0x17C, &d(if which == 2 { 0 } else { obj }));
            int(0)
        }
        "engine-jgl-module" => int(keys(cx).jgl_module),
        "window-scroll-width" => {
            // The width the worlds' windows share; one whose windows are made after the globals
            // (engine_window_parts) takes it from here.
            let width = scroll_width(cx);
            if width == 10 {
                reached(cx, "g:scroll_bar_width", "ui_styles_init54d3e0 copies the loaded scrollbar Sprite's width fromb3ef20/b3eef4; PCX input dimensions are not bounded by the recorded20 pixels");
            }
            int(width)
        }
        "window-captured" => int(keys(cx).captured),
        "engine-jgl" => {
            if edge == Some(0) || edge.is_none() && cx.rng.randrange_to(2) != 0 {
                return int(0);
            }
            let obj = place(cx, 4)?;
            write_table(cx, obj, &[(8, "thiscall0"), (0x20, "jgl_hwnd"), (0x150, "engine_pump")])?;
            int(obj)
        }
        // engine_shutdown's jgl as the text sprites' release finds it: loaded, or none where an
        // error ends the game before engine_start (reached.rs, text_sprites_release).
        "engine-jgl-text" => {
            if edge == Some(0) || edge.is_none() && cx.rng.randrange_to(2) != 0 {
                return int(0);
            }
            let obj = place(cx, 4)?;
            write_table(cx, obj, &[(0x94, "thiscall1")])?;
            int(obj)
        }
        "window-focus-ring" => {
            let count = match edge {
                Some(e) => e,
                None => cx.rng.randrange_to(5) as usize,
            };
            let parent = place(cx, 0x274)?;
            cx.st.write(parent, &[0; 0x274]);
            cx.st.write(parent + 0xA0, &d(5));
            let mut controls = Vec::new();
            for _ in 0..count.max(1) {
                controls.push(place(cx, 0x274)?);
            }
            let mut nodes = Vec::with_capacity(count);
            for _ in 0..count {
                nodes.push(place(cx, 0x1C)?);
            }
            let vt = table(cx, &[(0xF0, "thiscall1")])?;
            for obj in &controls {
                let mut data = vec![0u8; 0x274];
                pack_into("<I", &mut data, 0, &[vt]);
                pack_into("<I", &mut data, 0x130, &[parent]);
                pack_into("<I", &mut data, 0x9C, &[0x100000]);
                let open = cx.rng.choice(&[4, 5]);
                pack_into("<I", &mut data, 0xA0, &[open]);
                cx.st.write(*obj, &data);
            }
            let index = if count != 0 { cx.rng.randrange_to(count as i64) as usize } else { 0 };
            for (i, node) in nodes.iter().enumerate() {
                let allocation = place(cx, 4)?;
                cx.st.write(allocation, &[0; 4]);
                cx.st.write(*node, &words(&[0, controls[i], allocation, nodes[(i + 1) % count], nodes[(i + count - 1) % count], 0, 0]));
            }
            let (first, at) = if count != 0 { (nodes[0], nodes[index]) } else { (0, 0) };
            cx.st.write(parent + 0x138, &words(&[first, at, count as i64, index as i64]));
            keys(cx).control_parent = parent;
            keys(cx).control_members = controls[..count].to_vec();
            int(controls[index])
        }
        "engine-form-frame" => {
            let obj = value_int(cx, "engine-form", None)?;
            let title = match edge {
                Some(e) => e == 1,
                None => cx.rng.randrange_to(2) != 0,
            };
            cx.st.write(obj + 0x9C, &d(if title { 0x10 } else { 0 }));
            let corners: [i64; 4] = if title { [0, 2, 1, 3] } else { [8, 9, 1, 3] };
            let missing = match edge {
                Some(e) if e >= 2 => corners[e - 2],
                Some(_) => -1,
                None => cx.rng.choice(&[-1, corners[0], corners[1], corners[2], corners[3]]),
            };
            for index in [0, 1, 2, 3, 8, 9] {
                if index == missing {
                    continue;
                }
                let sprite = place(cx, 0x2C)?;
                let mut data = vec![0u8; 0x2C];
                let size = [cx.rng.randrange(1, 257), cx.rng.randrange(1, 257)];
                pack_into("<ii", &mut data, 0x18, &size);
                cx.st.write(sprite, &data);
                cx.st.write(obj + 0x52C + index * 4, &d(sprite));
            }
            int(obj)
        }
        "engine-form" | "engine-form-surface" => {
            let obj = place(cx, 0x574)?;
            let mut data = vec![0u8; 0x574];
            pack_into("<I", &mut data, 0, &[cx.places["form_vtable"]]);
            pack_into("<I", &mut data, 0x274, &[cx.places["form_surface_vtable"]]);
            if matches!(edge, Some(1 | 3)) || edge.is_none() && cx.rng.randrange_to(2) != 0 {
                let background = place(cx, 0x2B8)?;
                cx.st.write(background, &[0; 0x2B8]);
                write_table(cx, background, &[(0x0C, "thiscall1")])?;
                pack_into("<I", &mut data, 0x568, &[background]);
            }
            cx.st.write(obj, &data);
            int(obj + if base == "engine-form-surface" { 0x274 } else { 0 })
        }
        "window-capture" => {
            let obj = window(cx, edge)?;
            keys(cx).captured = cx.rng.choice(&[0, obj]);
            int(obj)
        }
        "window-capture-rect" => {
            if edge == Some(0) || edge.is_none() && cx.rng.randrange_to(2) != 0 {
                return int(0);
            }
            int(engine_regions::engine_rect(cx, None)?)
        }
        "window-title" => {
            let obj = window(cx, edge)?;
            write_table(cx, obj, &[(0x138, "thiscall1"), (0x140, "thiscall2")])?;
            if cx.rng.randrange_to(2) != 0 {
                let previous = place(cx, 8)?;
                cx.st.write(previous, b"Old\0\0\0\0\0");
                cx.st.write(obj + 0x14C, &d(previous));
            }
            cx.ctx.allocations_hold = false;
            int(obj)
        }
        "window-pointer-input" => int(pointer_input(cx, edge)?),
        "window-raw-key-input" => int(key_input(cx, edge, true)?),
        "window-key-input" => int(key_input(cx, edge, false)?),
        "window-with-scrollbars" => {
            let v = engine_regions::scrollbar(cx, edge)?;
            let h = engine_regions::scrollbar(cx, edge)?;
            keys(cx).scroll_v_bounds = (signed(cx, v + 0x580), signed(cx, v + 0x584));
            keys(cx).scroll_h_bounds = (signed(cx, h + 0x580), signed(cx, h + 0x584));
            let obj = place(cx, 0x274)?;
            cx.st.write(obj, &[0; 0x274]);
            let first = if cx.rng.randrange_to(2) != 0 { v } else { 0 };
            let second = if cx.rng.randrange_to(2) != 0 { h } else { 0 };
            cx.st.write(obj + 0x26C, &words(&[first, second]));
            int(obj)
        }
        "window-array" | "window-array-full" | "window-array-shrink" => int(array(cx, edge, base.ends_with("-shrink"), base.ends_with("-full"))?),
        "window-new-child" => int(*keys(cx).array_targets.last().unwrap()),
        "window-array-target" => {
            let targets = keys(cx).array_targets.clone();
            int(cx.rng.choice(&targets))
        }
        "window-tree" => int(window(cx, edge)?),
        "window-tree-target" => {
            let mut list = vec![0];
            list.extend_from_slice(&keys(cx).tree_targets);
            int(cx.rng.choice(&list))
        }
        "engine-timer" | "timer-tick-object" | "engine-timer-caret" | "engine-timer-plain" | "engine-timer-method"
        | "timer-start-periodic" | "timer-start-window" => int(timer(cx, base, edge)?),
        _ => panic!("engine_windows: no kind {base}"),
    }
}

fn imports() -> Vec<(String, Guest)> {
    // The host's US virtual-key contract (user32.cpp). Engine raw-key dispatch only asks
    // MAPVK_VK_TO_CHAR, type 2, with modifier bits masked.
    let mut body = l(&[
        "cmp dword ptr [esp+8], 2", "jne 9f", "mov eax, dword ptr [esp+4]", "cmp eax, 65", "jb 1f", "cmp eax, 90", "jbe 8f", "1:", "cmp eax, 48",
        "jb 2f", "cmp eax, 57", "jbe 8f", "2:",
    ]);
    for (code, character) in [
        (0x20, 32), (0xBA, 59), (0xBB, 61), (0xBC, 44), (0xBD, 45), (0xBE, 46), (0xBF, 47), (0xC0, 96), (0xDB, 91), (0xDC, 92), (0xDD, 93),
        (0xDE, 39), (0x08, 8), (0x09, 9), (0x0D, 13), (0x1B, 27),
    ] {
        body.extend(l(&[&format!("cmp eax, {code}"), "jne 3f", &format!("mov eax, {character}"), "jmp 8f", "3:"]));
    }
    body.extend(l(&["9:", "xor eax, eax", "8:", "ret 8"]));
    vec![
        ("MapVirtualKeyA".to_owned(), g(2, body).returns(answers::span(0, 127, "the platform's US key-to-character mapping"))),
        // The window with the focus (the HLE's main window while the game has it, else none), and a
        // window's GWL_HINSTANCE, the one index the game asks (user32.cpp): the game's module, which
        // jgl's slot 0x24 gives (jgl_instance), or another program's.
        ("GetFocus".to_owned(), g(0, rl(&["and eax, 1", "imul eax, eax, 0x1234", "ret"]))
            .returns(answers::one_of(&[0, 0x1234], "the HLE's focus window or none"))),
        ("GetWindowLongA".to_owned(), g(2, rl(&["test al, 3", "mov eax, 0x400000", "jnz 1f", "mov eax, 0x10000000", "1:", "ret 8"]))
            .returns(answers::one_of(&[0x400000, 0x10000000], "GWL_HINSTANCE: the game's module, or another's"))),
    ]
}

fn callbacks() -> Vec<(String, Guest)> {
    let handled = || answers::one_of(&[0, 1], "window and control input methods return whether they handled the event; base vtable0x6713c8 returns zero, main_screen_key_down0x4e05f0 returns0/1");
    let mut out = vec![
        (
            "engine_jgl_factory".to_owned(),
            g(0, l(&[&format!("mov eax, dword ptr [{:#x}]", DATA + 0x17C), "ret"])).returns(answers::pointer("jgl's singleton object or initialization failure", true)),
        ),
        (
            "window_detach_bar".to_owned(),
            g(1, l(&["mov eax, dword ptr [esp+4]", "ret 4"])).this().returns(answers::pointer("base vtable slot0x1c points to0x4115f0, which returns its argument", true)),
        ),
    ];
    for (name, n) in [("window_key_one", 1), ("window_key_two", 2), ("window_region_handled", 3)] {
        out.push((name.to_owned(), g(n, rl(&["and eax, 1", &format!("ret {}", n * 4)])).this().returns(handled())));
    }
    for (name, n) in [("window_hook_one", 1), ("window_hook_two", 2)] {
        out.push((name.to_owned(), g(n, rl(&["and eax, 1", "ret"])).returns(handled())));
    }
    out
}

fn loader_imports() -> Vec<(String, Vec<(String, ImportStub)>)> {
    vec![(
        "engine_load_jgl".to_owned(),
        vec![
            (
                "LoadLibraryA".to_owned(),
                ImportStub::Fixed(g(1, rl(&["and eax, 1", "shl eax, 16", "ret 4"])).returns(answers::one_of(&[0, 0x10000], "module loading fails or returns an opaque module handle"))),
            ),
            (
                "GetProcAddress".to_owned(),
                ImportStub::Fixed(g(2, l(&[&format!("mov eax, dword ptr [{:#x}]", DATA + 0x178), "ret 8"])).returns(answers::span(0, 0x3FFFFFFF, "the marker is zero or the registered factory callback code address at CODE_BASE; assigned only by engine-jgl-loader"))),
            ),
        ],
    )]
}

pub const TIMER_GUESTS: &[&str] = &["cdecl0", "cdecl1", "thiscall0", "cdecl2"];
const PLAIN_GUESTS: &[&str] = &["cdecl0", "cdecl1", "thiscall0"];
const THIS0: &[&str] = &["thiscall0"];
const THIS1: &[&str] = &["thiscall1"];
pub const TREE: &[&str] = &["thiscall0", "thiscall4", "drawing_height"];
const MANAGER: &[&str] = &["thiscall0", "thiscall4", "drawing_height", "drawing_get_clip", "drawing_clip"];
pub const LIFETIME: &[&str] = &["thiscall0", "thiscall1", "window_detach_bar"];
const KEY_INPUT: &[&str] = &["thiscall0", "window_key_one", "window_key_two", "window_hook_one", "window_hook_two"];

fn kinds() -> Vec<KindDecl> {
    let table: &[(&'static str, i64, &'static [&'static str])] = &[
        ("engine-timer", 8, TIMER_GUESTS), ("timer-tick-object", 8, TIMER_GUESTS),
        ("engine-timer-caret", 8, TIMER_GUESTS), ("engine-timer-plain", 8, TIMER_GUESTS), ("engine-timer-method", 8, TIMER_GUESTS),
        ("timer-start-periodic", 8, TIMER_GUESTS), ("timer-start-window", 8, TIMER_GUESTS),
        ("engine-jgl", 2, &["thiscall0", "jgl_hwnd", "engine_pump"]), ("engine-jgl-text", 2, THIS1),
        ("window-tree", 4, TREE), ("window-tree-target", 3, PLAIN_GUESTS), ("window-array", 6, THIS0), ("window-array-full", 3, THIS0),
        ("window-array-shrink", 6, THIS0), ("window-array-target", 3, THIS0), ("window-new-child", 1, THIS0),
        ("window-with-scrollbars", 6, PLAIN_GUESTS), ("window-scroll-position", 6, PLAIN_GUESTS), ("window-key-input", 4, KEY_INPUT),
        ("window-pointer-input", 8, &["thiscall0", "thiscall2", "window_region_handled", "cdecl2"]),
        ("window-region-x", 1, PLAIN_GUESTS), ("window-region-y", 1, PLAIN_GUESTS),
        ("window-title", 4, &["thiscall0", "thiscall1", "thiscall2", "thiscall4", "drawing_height"]),
        ("window-capture", 4, TREE), ("window-capture-rect", 2, PLAIN_GUESTS), ("window-captured", 2, PLAIN_GUESTS),
        ("window-raw-key-input", 4, KEY_INPUT), ("engine-form", 4, LIFETIME), ("engine-form-surface", 4, LIFETIME), ("engine-form-frame", 6, LIFETIME),
        ("window-show-target", 4, TREE), ("engine-jgl-loader", 4, &["thiscall0", "engine_jgl_factory"]),
        ("engine-jgl-name", 1, PLAIN_GUESTS), ("engine-jgl-release", 2, THIS0), ("engine-jgl-module", 2, PLAIN_GUESTS),
        ("window-pixel", 8, PLAIN_GUESTS), ("window-extent", 6, PLAIN_GUESTS), ("window-rectangle", 8, PLAIN_GUESTS),
        ("window-control-list", 5, THIS1), ("window-control-member", 5, THIS1), ("window-focus-member", 4, THIS1), ("window-lifetime", 6, LIFETIME),
        ("window-hover-primary", 2, PLAIN_GUESTS), ("window-hover-secondary", 2, PLAIN_GUESTS), ("window-input-primary", 2, PLAIN_GUESTS),
        ("window-input-secondary", 2, PLAIN_GUESTS), ("window-lifetime-reference", 3, PLAIN_GUESTS), ("window-tooltip-owner", 3, PLAIN_GUESTS),
        ("window-resource-defaults", 2, PLAIN_GUESTS), ("window-scroll-width", 2, PLAIN_GUESTS),
        ("window-drawing-start", 4, MANAGER), ("window-manager-roots", 5, MANAGER), ("window-manager-count", 1, MANAGER),
        ("window-manager-order", 1, MANAGER), ("window-manager-draw-count", 1, MANAGER),
        ("window-new-root", 4, MANAGER), ("window-manager-target", 4, MANAGER), ("window-manager-self", 4, MANAGER), ("window-position", 4, MANAGER),
        ("window-position-x", 5, MANAGER), ("window-position-y", 5, MANAGER), ("window-parent-clip", 3, MANAGER), ("window-screen-jgl", 2, MANAGER),
        ("timer-method-user", 4, &[]), ("timer-window-user", 2, &[]), ("timer-repeat-user", 2, &[]), ("timer-method-argument", 1, &[]),
        ("timer-method-interval", 4, &[]), ("timer-plain-user", 1, &[]), ("timer-plain-interval", 5, &[]), ("timer-message-window", 1, &[]),
        ("timer-clock", 1, &[]), ("engine-frame-defaults", 1, &[]),
        ("window-dispatch-initial", 1, &[]), ("window-pump-hover-primary", 3, TREE), ("window-pump-hover-secondary", 1, TREE),
        ("window-pointer-alternate", 2, &[]), ("window-scroll-limit", 5, &[]), ("window-scroll-h-position", 6, &[]), ("window-scroll-page", 3, &[]),
    ];
    table.iter().map(|(b, e, n)| kind(b, *e, n)).collect()
}

pub fn module() -> Module {
    let mut m = crate::common::module("engine_windows", kinds(), |cx, k: &Kind, edge| {
        hold_allocations(cx);
        value(cx, k.base, edge)
    });
    m.stubs = Some(|| Contribution {
        module: "ui.engine_windows",
        callbacks: callbacks(),
        import_stubs: imports(),
        test_import_stubs: loader_imports(),
        ..Contribution::default()
    });
    m
}
