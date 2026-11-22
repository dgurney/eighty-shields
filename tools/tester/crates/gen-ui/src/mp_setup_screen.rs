//! The network game's setup screen (civ3/ui/mp_setup_*.cpp, civ3/include/civ3/net/mp_setup.h): the
//! screen, the global `mp_session`, its pickers and the players' records.
//!
//! - mp-screen: the screen as its constructor and set-up leave it: its vtable's slots that its code
//!   calls are callbacks, its surface one of drawing's, its buttons' and its pickers' parts that their
//!   methods read (as governor.rs's pickers), each picker with its id.
//! - mp-screen-surface: the same at its surface (0x274); mp-screen-static: the screen at the global,
//!   for the functions that take no pointer to it (its static destructor).
//! - mp-screen-memory: the global before its constructor, which only its static constructor calls
//!   (0x00484625).
//! - mp-setup-slot: one of the screen's 27 pickers, the screen as mp-screen; mp-setup-slot-memory:
//!   one before its constructor, which only the screen's constructor calls through the vector
//!   iterator (0x0049604f, 0x00496130, 0x00496152).
//! - mp-screen-new: the screen as its reset and run find it, which the main menu calls on the
//!   global after its constructor (front_end.cpp); the same fields as mp-screen.
//! - mp-screen-x, mp-screen-y: a point of the 1024x768 screen that a mouse message gives, half of
//!   them in one of the spots that the set-up places (its rects and rows).
//! - mp-screen-record: one of the eight machines' records (1 to 8).
//! - mp-screen-game, mp-screen-records: the setup (globals::mp_setup) and the players' records with the rest of what the
//!   screen reads besides itself, for the functions that read them but not the screen.
//!
//! Each of them also writes what the screen reads besides itself, as a setup in progress holds it:
//! the players' records (globals::mp_player_records, all 33), the setup (globals::mp_setup), the
//! network object's flag of records by machine and this machine's DirectPlay id.

use civ3_gen::args::{Kind, Val};
use civ3_gen::state::Sparse;
use civ3_gen_controls::ui_parts::{begin, font_with};
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::{self, *};
use civ3_gen_engine::drawing;
use civ3_gen_stubs::consts::POPUP_FORM;
use civ3_gen_units::place as place_bytes;
use civ3_gen_world::cx::Cx;

/// MpSessionLayout's fields (civ3/include/civ3/net/mp_setup.h).
const SESSION_SIZE: usize = 0x73FC8;
const SURFACE: usize = 0x274;
const SURFACE_SIZE: usize = 0x2B8;
const LIMITS_BUTTON: usize = 0x5F8;
const SETTINGS: usize = 0xCD0;
const CLOSE_BUTTON: usize = 0x25114;
const READY_BUTTONS: usize = 0x25C58;
const CIVS: usize = 0x292F8;
const PLAYERS: usize = 0x438F8;
const BUTTON_SIZE: usize = 0x6D4;
const SLOT_SIZE: usize = 0x34C0;
const SLOT_ID: usize = 0x34BC;
/// The picker's parts (civ3/include/civ3/ui/picker.h), the drop list's from its vbptr.
const PICKER_ENABLED: usize = 0x4;
const PICKER_FLAGS: usize = 0x5;
const PICKER_CHOSEN: usize = 0x1C;
const PICKER_FIELD: usize = 0x215C;
const DROP_VBPTR: i64 = 0x2DBC;
const DROP_FORM: i64 = DROP_VBPTR + 0x64;
const DROP_PART: i64 = DROP_VBPTR + 0x5DC;
const WINDOW_PARENT: i64 = 0x130;
const PICKER_LISTS: [usize; 2] = [0x3258, 0x3458];

/// The screen's 27 pickers, by their places: the settings (ids 0 to 10), the players' slots (11 to 18)
/// and their civilizations (19 to 26), as the set-up gives them their ids.
fn slots() -> Vec<(usize, i64)> {
    let mut out: Vec<(usize, i64)> = (0..11).map(|k| (SETTINGS + SLOT_SIZE * k, k as i64)).collect();
    out.extend((0..8).map(|k| (PLAYERS + SLOT_SIZE * k, 11 + k as i64)));
    out.extend((0..8).map(|k| (CIVS + SLOT_SIZE * k, 19 + k as i64)));
    out
}

/// The pickers' parts that their methods read: their field's and drop list's vtables, the drop list's
/// vbtable to its form and list part, its form's parent and jgl surface, closed or open (2), and the
/// choice shown.
fn pickers(cx: &mut Cx, data: &mut Sparse) -> R<()> {
    let field = table(cx, &[(4, "thiscall1"), (8, "thiscall0")])?;
    let form = table(cx, &[(4, "thiscall1"), (8, "thiscall0")])?;
    let vbtable = place_bytes(cx, &words(&[-4, DROP_FORM - DROP_VBPTR, DROP_PART - DROP_VBPTR]))?;
    let parent = place(cx, 0x274)?;
    write_table(cx, parent, &[(0x130, "thiscall1")])?;
    let surface = drawing::value_int(cx, "drawing-surface-live", None)?;
    let jgl_surface = if cx.rng.random() < 0.8 { word(cx, surface + 4) } else { 0 };
    // Their own vtable, as the constructor's (mp_setup_slot_vtable): its slots 0, 4 and 8, their opening
    // and choice among them, which the run and the clicks call through it.
    let slot_vtable = table(cx, &[(0, "thiscall0"), (4, "thiscall0"), (8, "thiscall0")])?;
    for (at, id) in slots() {
        data.put(at, &d(slot_vtable));
        let open = cx.rng.random() < 0.1;
        data.put(at + PICKER_ENABLED, &[if cx.rng.random() < 0.8 { 1 } else { 0 }]);
        data.put(at + PICKER_FLAGS, &[if open { 2 } else { 0 }]);
        data.put(at + PICKER_CHOSEN, &d(cx.rng.randrange(-1, 8)));
        data.put(at + PICKER_FIELD, &d(field));
        data.put(at + DROP_VBPTR as usize, &d(vbtable));
        data.put(at + DROP_FORM as usize, &d(form));
        data.put(at + (DROP_FORM + WINDOW_PARENT) as usize, &d(parent));
        data.put(at + (DROP_FORM + SURFACE as i64 + 4) as usize, &d(jgl_surface));
        data.put(at + SLOT_ID, &d(id));
        // Its drop list's two name lists, empty as its constructor leaves them (their items, cursor and
        // count), which its reset clears (name_list_clear); a civilization's second one now and then with
        // the items an earlier fill gave it (a node's value at 4, the next node at 0xc), which the fill's
        // search for the chosen one walks (mp_session_fill_civs, 0x0048f765).
        for list in PICKER_LISTS {
            data.put(at + list + 8, &words(&[0, 0, 0]));
        }
        if id >= 19 && cx.rng.random() < 0.5 {
            let n = cx.rng.randrange(1, 6);
            let nodes = place(cx, 0x10 * n)?;
            for j in 0..n {
                let next = if j + 1 < n { nodes + 0x10 * (j + 1) } else { 0 };
                cx.st.write(nodes + 0x10 * j, &words(&[0, cx.rng.randrange(0, 0x20), 0, next]));
            }
            data.put(at + PICKER_LISTS[1] + 8, &words(&[nodes, nodes, n, 0]));
        }
    }
    Ok(())
}

/// A player's record (civ3/include/civ3/net/mp_player.h).
const RECORD_SIZE: i64 = 0x63c;
const RECORDS: i64 = 33;
const NAMES: [i64; 5] = [0x4, 0x108, 0x20c, 0x310, 0x414];

/// A name as a popup's field takes it: none, or a few letters.
fn name(cx: &mut Cx) -> Vec<u8> {
    let n = if cx.rng.random() < 0.3 { 0 } else { cx.rng.randrange(1, 0x14) };
    let mut text: Vec<u8> = (0..n).map(|_| cx.rng.randrange(0x41, 0x7b) as u8).collect();
    text.push(0);
    text
}

/// The players' records as the setup leaves them: the barbarians' and the machines' slots (1 to 8)
/// with their machine's id (none, this machine's or another's), names, kind (open, closed, the AI,
/// a person or a host, the first mostly the host), civilization (none, one, or random, the count),
/// player and readiness; the rest as their constructor leaves them (0x00495fa0).
fn records(cx: &mut Cx, local: i64) {
    // The global names the record's second field: record 0 starts with its id, the dword before
    // (civ3/include/civ3/net/mp_player.h).
    let at = cx.places["mp_player_records"] - 4;
    // The scenario's civilizations, the count's last the random one (player_setup.rs's world).
    let civs = crate::player_setup::world(cx).count;
    // A scenario's human leaders: the rows' numbers stay among them (the number's click, mp_session_left_up,
    // and the reset's own indexes below the player limit), as the draws read the leader of each.
    let leaders = crate::player_setup::world(cx).leaders.len() as i64;
    let mut taken: Vec<i64> = Vec::new();
    // This machine's record: the host's first, a client's any of the machines' slots.
    let own = if cx.rng.random() < 0.5 { 1 } else { cx.rng.randrange(1, 9) };
    cx.ctx.set(MpOwn(own));
    for k in 0..RECORDS {
        let r = at + RECORD_SIZE * k;
        let mut data = Sparse::new(RECORD_SIZE as usize);
        let machine = (1..9).contains(&k);
        let kind = if !machine {
            0
        } else if k == own && cx.rng.random() < 0.8 {
            4
        } else {
            cx.rng.randrange(0, 5)
        };
        let id = if !machine || kind < 3 {
            0
        } else if k == own {
            local
        } else {
            cx.rng.choice(&[0, local + k, 0x4000_0000 + k])
        };
        data.put_u32(0, id);
        // Each name whole: the zeros of the records' global past its NUL (a record's send copies them,
        // mp_send_player's 0x0048fc0c).
        for n in NAMES {
            let mut text = if machine { name(cx) } else { vec![0] };
            text.resize(0x104, 0);
            data.put(n as usize, &text);
        }
        data.put_u32(0x518, if machine { cx.rng.randrange(0, 2) } else { 0 });
        // Its unknown_51c: the constructor clears its first byte (0x00495fa0), the rest the zeros of the
        // records' global, which nothing else writes.
        data.put(0x51c, &[0; 0x104]);
        data.put_u32(0x620, if machine && cx.rng.random() < 0.7 { k } else { -1 });
        // Its ready byte and the pads after it and after 0x638: the zeros of the records' global, which no
        // code writes (a record's send copies them whole, mp_send_player's 0x0048fc0c).
        data.put(0x624, &[if machine && cx.rng.random() < 0.3 { 1 } else { 0 }, 0, 0, 0]);
        data.put_u32(0x628, 2);
        let civ = if !machine {
            -1
        } else {
            match cx.rng.randrange_to(4) {
                0 => -1,
                1 => civs,
                _ => cx.rng.randrange(1, civs),
            }
        };
        data.put_u32(0x62c, civ);
        let other = cx.rng.randrange(1, 32);
        // Records with machines play distinct players, as the setup's numbering leaves them (each record its
        // own index, mp_session_reset, or a loaded game's player chosen by its row): the saved game's sort
        // swaps two of one player for good (mp_sort_player_records).
        let mut player = if machine { cx.rng.choice(&[k, k, other]) } else { 1 };
        if machine && id != 0 {
            while taken.contains(&player) {
                player = player % 31 + 1;
            }
            taken.push(player);
        }
        data.put_u32(0x630, if leaders > 0 { (player - 1) % leaders + 1 } else { player });
        data.put_u32(0x634, kind);
        data.put(0x638, &[if machine && id != 0 { cx.rng.randrange(0, 2) as u8 } else { 0 }, 0, 0, 0]);
        cx.st.write_sparse(r, &data);
    }
}

/// The setup (civ3/include/civ3/net/mp_setup.h's MpGameLayout) as its reset and the screen's
/// pickers leave it: each setting one of its picker's choices, the limits as the Game Limits popup
/// keeps them (mp_session_command), the victory conditions in their ranges.
fn setup(cx: &mut Cx) {
    let at = cx.places["mp_setup"];
    let mut data = Sparse::new(0x390);
    data.put_u32(0x0, cx.rng.randrange(0, 5));
    // The game's choice of map: a scenario, a loaded game or the tournament (1 to 3) where the scenario
    // has its leaders, as a new map (0) with them cannot arise: scenario_load_default, which empties the
    // LEAD list (scenario_resize_leaders of none, 0x0059b213, from 0x0059b200), runs at once after the
    // host's stores of 0 (0x00484ffe, 0x0048510f, 0x00485712), on a client whose host's setup turns
    // to a new map (0x004905ee), and at the screen's start for one (0x00494694). Elsewhere than the
    // screen's own test such a draw is taken as the scenario that holds the leaders (1).
    let led = !crate::player_setup::world(cx).leaders.is_empty();
    let choice = if cx.ctx.function == "mp_setup_screen" && led {
        cx.rng.randrange(1, 4)
    } else {
        match cx.rng.randrange(0, 4) {
            0 if led => 1,
            c => c,
        }
    };
    data.put_u32(0x4, choice);
    // The game's mode: a scenario's or the new game's (0 to 3), or a victory's (4 to 8) or several (9), as
    // the mode's choice sets it (mp_setup_slot_chosen, 0x004850e9 and 0x004850f4).
    data.put_u32(0x8, cx.rng.randrange(0, 10));
    data.put_u32(0xc, cx.rng.randrange(0, 4));
    data.put_u32(0x10, cx.rng.randrange(-1, 5));
    for f in [0x14, 0x18, 0x1c, 0x20] {
        data.put_u32(f, cx.rng.randrange(0, 4));
    }
    data.put_u32(0x24, cx.rng.randrange(0, 6));
    data.put_u32(0x28, cx.rng.randrange(0, 0x1_0000_0000));
    data.put(0x2c, b"conquests.biq\0");
    let path = name(cx);
    data.put(0x130, &path);
    data.put_u32(0x230, cx.rng.randrange(0, 0x1_0000));
    data.put_u32(0x234, cx.rng.randrange(-1, 4));
    // The people's hosts that the start waits for (0x004951c7): Launch counts them in a network game
    // (mp_session_left_up's), and the lobby clears them (0x0047f310). The start's tests take the
    // network layer's state with them (multiplayer_state: 2 hosting, 4 the host's session, 5 another's;
    // is_multiplayer_host's 2 or 4, is_multiplayer's 4 or 5): a host outside a network session, which
    // no message reaches and so waits for none, or a network session's host or client.
    let hosts = if cx.ctx.function == "mp_setup_screen" {
        let state = cx.rng.choice(&[2, 4, 5]);
        cx.st.write32(cx.places["multiplayer_state"], state);
        if state == 2 { cx.rng.randrange(0, 2) } else { cx.rng.randrange(1, 9) }
    } else {
        cx.rng.randrange(1, 9)
    };
    data.put_u32(0x238, hosts);
    let address = name(cx);
    data.put(0x23c, &address);
    data.put_u32(0x33c, cx.rng.randrange(0, 8));
    data.put_u32(0x340, cx.rng.randrange(0, 1001));
    data.put_u32(0x344, cx.rng.randrange(0, 100_000));
    data.put_u32(0x348, cx.rng.randrange(0, 600));
    data.put(0x34c, &[cx.rng.randrange(0, 2) as u8]);
    data.put_u32(0x350, 1);
    data.put_u32(0x354, 0x16);
    data.put(0x358, &[0x20]);
    let victory: [(i64, i64); 12] = [(1, 10), (2000, 50000), (5000, 500000), (15, 100), (15, 100), (0, 100), (0, 100),
        (0, 100), (0, 1000), (0, 100), (0, 10000), (0, 10000)];
    for (k, (lo, hi)) in victory.iter().enumerate() {
        data.put_u32(0x35c + 4 * k, cx.rng.randrange(*lo, *hi + 1));
    }
    data.put_u32(0x38c, cx.rng.randrange(0, 5));
    cx.st.write_sparse(at, &data);
}

/// The screen's spots as the set-up places them (mp_session_set_up's rects and rows, and the run's
/// row of this machine's player).
const RECTS: [[i64; 4]; 5] = [[0x17d, 0x18f, 0x28f, 0x1a6], [0x29f, 0x18f, 0x38b, 0x1a6], [0x168, 0x1be, 0x3ec, 0x24e],
    [0x12, 0x25c, 0x3ec, 0x2c6], [0x2a, 0x74, 0x13d, 0x90]];
const OWN_ROW: usize = 0x6201C;
const UNKNOWN_RECTS: usize = 0x6202C;
const ROW_SPOTS: usize = 0x6207C;

fn spots() -> Vec<[i64; 4]> {
    let mut out: Vec<[i64; 4]> = RECTS.to_vec();
    out.extend((0..8).map(|k| [0x172, 0x78 + 0x23 * k, 0x188, 0x78 + 0x23 * k + 0x16]));
    out.push([0x3c9, 0x79, 0x3e1, 0x79 + 0x17]);
    out
}

/// The functions of these worlds that run with the network object's flag of records by machine (its 0x1c) off too.
/// The flag is set only by the object's reset (0x0046834e), which the multiplayer menu's entrance calls (0x0054fe67)
/// before the setup screen's run (0x0054ffce, 0x005502ee), and cleared only by the setup screen's start of the game
/// (0x00494f22), after which no other function of the screen runs: the screen's run has closed its window
/// (mp_session_run), its poll runs only while that window is shown (game_popup_poll, 0x0049f48f), and the rest are
/// called within the run. So the flag is on wherever the screen is up, and off from the game's start to the next
/// entrance, and before the first (the object lies past .data's raw bytes, which end at 0x0073e000, and its
/// constructor, 0x00468100, leaves it). Off too, then:
/// - the screen's reset (mp_session_reset), which the entrance calls first (0x0054fe49), and the functions it calls
///   there: mp_session_load_art (0x004858f3), mp_session_set_up (0x0048593a), mp_session_fill_settings (0x00485958)
///   and mp_session_fill_civs (0x004859d1);
/// - mp_local_player_slot and mp_message_send, which the game calls (error_message's 0x005cdb32 and 0x005cdb52,
///   diplomacy_form_send_chat's 0x0051c64c, the network game's senders);
/// - the screen's destruction, which the process's exit runs (atexit of mp_session_static_destroy, 0x0048462a), after
///   a game too: mp_session_static_destroy and the mp_session_destruct it calls (0x00484645).
/// mp_setup_screen itself clears it (0x00494f22) after starting with it on. Its poll's handler (mp_session_handle) is
/// called by the poll alone (0x0048bad4), and the pickers' callback (mp_setup_slot_chosen) has no caller but the
/// pickers'.
const FLAG_OFF_TOO: &[&str] = &[
    "mp_session_reset",
    "mp_session_load_art",
    "mp_session_set_up",
    "mp_session_fill_settings",
    "mp_session_fill_civs",
    "mp_local_player_slot",
    "mp_message_send",
    "mp_session_static_destroy",
    "mp_session_destruct",
];

/// What the screen reads besides itself, made once a state: this machine's DirectPlay id, the network
/// object's flag of records by machine, the players' records and the setup.
#[derive(Clone)]
struct MpWorld;
/// This machine's record (1 to 8), as the world gave it its id.
struct MpOwn(i64);
/// The spot the click's x was taken in, which its y takes too.
struct MpSpot(Option<[i64; 4]>);

fn world(cx: &mut Cx) {
    if cx.ctx.get::<MpWorld>().is_some() {
        return;
    }
    cx.ctx.set(MpWorld);
    let local = cx.rng.randrange(1, 0x1_0000);
    cx.st.write32(cx.places["mp_local_id"], local);
    let object = cx.places["mp_object"];
    let off = FLAG_OFF_TOO.contains(&cx.ctx.function.as_str()) && cx.rng.random() < 0.2;
    cx.st.write(object + 0x1c, &[if off { 0 } else { 1 }]);
    // The network object's steps, which a message's make reads (net.rs's mp-steps): its step, when it
    // began and the steps since the reset.
    cx.st.write32(object + 0x20, cx.rng.randrange(0, 0x1_0000));
    cx.st.write32(object + 0x2054, cx.rng.randrange(0, 0x1_0000_0000));
    cx.st.write32(object + 0x2060, cx.rng.randrange(0, 8));
    records(cx, local);
    setup(cx);
    // A host's click (left or right) on the strip left of a Computer's or an added person's row, where a
    // loaded game's or a scenario's player number is drawn, in a hotseat or e-mail game without the
    // scenario's LEAD records of pre-set players (the default rules have none): the original reads the
    // leader of the row's new number from the LEAD array, which is null (civ3/game/biq/sections.cpp's
    // read_leaders, civ3/game/scenario_load.cpp), and the first such click faults at the new number times
    // 0x6c less 0x14 (the left click's 0x0048d0f2, the right's 0x0048db34). The clicks' states keep those
    // rows closed there, as the tests take no state the original cannot end.
    let offline = matches!(word(cx, cx.places["mp_setup"]), 3 | 4);
    let clicks = matches!(cx.ctx.function.as_str(), "mp_session_left_up" | "mp_session_right_up");
    if clicks && offline && crate::player_setup::world(cx).leaders.is_empty() {
        // The global names the record's second field: record 0 starts with its id, the dword before
    // (civ3/include/civ3/net/mp_player.h).
    let at = cx.places["mp_player_records"] - 4;
        for k in 1..9 {
            let kind = at + RECORD_SIZE * k + 0x634;
            if matches!(word(cx, kind), 2 | 3) {
                cx.st.write32(kind, 1);
            }
        }
    }
    if cx.ctx.function != "mp_start_players" {
        players(cx);
    }
    // The screen's art (mp_session_load_art, which its reset and run call): mostly each read succeeds, as
    // the install's art has them (pcx_read's stub: consts::PCX_HOLD), into a jgl surface of the drawing
    // world's, whose slots give its size (0x00485af3, 0x00485b05); else they answer from the queue, a
    // failure leaving the surface without one (0x00485aed).
    if matches!(cx.ctx.function.as_str(), "mp_session_load_art" | "mp_session_reset" | "mp_session_run") {
        if let Ok(surface) = drawing::value_int(cx, "drawing-surface-live", None) {
            cx.ctx.pcx_reads_hold = cx.rng.random() < 0.8;
            let jgl = word(cx, surface + 4);
            cx.st.write32(civ3_gen_stubs::marks::hall_of_fame::HOF_IMAGE, jgl);
        }
    }
    // The civilizations' pickers' rows, which their fill walks for random's (0x0048f754): picker_add's stub
    // adds them where the mark asks (marks::list_rows). Only the fill's own test: the reset's and the run's
    // need the stubs' heap for the art.
    if cx.ctx.function == "mp_session_fill_civs" {
        cx.st.write32(civ3_gen_stubs::marks::list_rows::ROWS_MARK, civ3_gen_stubs::marks::list_rows::PICKS_MAGIC);
    }
    // The game's popup (get_popup_form's stub's), which the checks and the limits show: its close and
    // its text's slots; popup_show's stub writes its 0x1fd8 (front_end.rs's player setup's). The
    // staging screen's world (mp_setup.rs) places its own for the network's functions, kept.
    if cx.st.read_word32(POPUP_FORM).is_some() {
        return;
    }
    if let Ok(vtable) = table(cx, &[(0x8, "thiscall0"), (0x170, "popup_text")]) {
        if let Ok(popup) = place(cx, 0x26B4) {
            cx.st.write(popup, &d(vtable));
            cx.st.write(POPUP_FORM, &d(popup));
        }
    }
}

/// The game's players as a game in progress or a saved one has them (the setup's rows read their ids,
/// civilizations, eras and leaders' names): the barbarians and the civilizations of a few of them in the
/// game (Game::player_bits), each with its own index and a civilization of the scenario's, the people's
/// among them (Game::human_players).
const PLAYER_SIZE: i64 = 0x20E4;
fn players(cx: &mut Cx) {
    let at = cx.places["players"];
    let civs = crate::player_setup::world(cx).count;
    let mut bits: i64 = 1;
    let mut humans: i64 = 0;
    for p in 0..32i64 {
        let player = at + PLAYER_SIZE * p;
        let plays = p == 0 || (p <= 8 && cx.rng.random() < 0.8) || cx.rng.random() < 0.1;
        let race = if p == 0 { 0 } else if plays { cx.rng.randrange(1, civs.max(2)) } else { -1 };
        cx.st.write32(player + 0x1C, p);
        cx.st.write32(player + 0x20, race);
        cx.st.write32(player + 0xF4, cx.rng.randrange(0, 4));
        cx.st.write32(player + 0x10F8, cx.rng.randrange(0, 32));
        // As the player's reset leaves it (civ3/game/player.cpp); the start sets it from the records.
        cx.st.write(player + 0x130C, &[0]);
        if plays {
            bits |= 1 << p;
            if p > 0 && cx.rng.random() < 0.3 {
                humans |= 1 << p;
            }
        }
    }
    let game = cx.places["game"];
    cx.st.write32(game + 0x64, humans);
    cx.st.write32(game + 0x68, bits);
}

/// The chat's field and the scroll bars as the set-up makes them: their vtables' slots that the screen's
/// code calls, the field's text (its limit 0x104, mp_session_set_up) and the bars' places.
const CHAT_FIELD: usize = 0x5DEF8;
const MESSAGES_BAR: usize = 0x5F89C;
const RULES_BAR: usize = 0x60C5C;
fn controls(cx: &mut Cx, data: &mut Sparse) -> R<()> {
    let vtable = table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0"), (0xc8, "thiscall1"), (0xf0, "thiscall1"), (0x124, "thiscall0")])?;
    data.put(CHAT_FIELD, &d(vtable));
    let text = place(cx, 0x105)?;
    let mut typed = name(cx);
    typed.resize(0x105, 0);
    cx.st.write(text, &typed);
    data.put_u32(CHAT_FIELD + 0x1934, text);
    data.put_u32(CHAT_FIELD + 0x1938, 0);
    data.put_u32(CHAT_FIELD + 0x193c, 0x104);
    data.put_u32(CHAT_FIELD + 0x1940, 0);
    // Their places (+0x58c) in their ranges: the messages' ring (0 to 0xff, 0x0049153c) and the rules' rows
    // (0 to 4, 0x004860c9).
    for (bar, most) in [(MESSAGES_BAR, 0xff), (RULES_BAR, 4)] {
        data.put(bar, &d(vtable));
        data.put_u32(bar + 0x58c, cx.rng.randrange(0, most + 1));
    }
    Ok(())
}

/// The screen at the global, as its set-up and run leave it, with what it reads besides.
fn session(cx: &mut Cx) -> R<i64> {
    let at = cx.places["mp_session"];
    world(cx);
    let mut data = Sparse::new(SESSION_SIZE);
    for (k, r) in RECTS.iter().enumerate() {
        data.put(UNKNOWN_RECTS + 0x10 * k, &words(r));
    }
    for k in 0..8 {
        let top = 0x78 + 0x23 * k as i64;
        data.put(ROW_SPOTS + 0x10 * k, &words(&[0x172, top, 0x188, top + 0x16]));
    }
    // The Game Limits button's three images, as the art's load cuts them (0x66 by 0x11, mp_session_load_art),
    // whose size the set-up gives the button.
    for k in 0..3 {
        data.put(0x574 + 0x2c * k + 0x18, &words(&[0x66, 0x11]));
    }
    let own = if cx.rng.random() < 0.5 { [0, 0, 0, 0] } else { [0x3c9, 0x79, 0x3e1, 0x79 + 0x17] };
    data.put(OWN_ROW, &words(&own));
    for f in [0xccc, 0xccd, 0xcce, 0xccf, 0x25110, 0x62100, 0x62101, 0x62102, 0x62103, 0x6210d, 0x6210e, 0x6210f, 0x62110,
        0x62111, 0x62112, 0x72e2c] {
        data.put(f, &[if cx.rng.random() < 0.3 { 1 } else { 0 }]);
    }
    for base in [0x62104, 0x62113, 0x6211c, 0x73f58, 0x73f6c, 0x73f9c] {
        let flags: Vec<u8> = (0..9).map(|_| if cx.rng.random() < 0.5 { 1 } else { 0 }).collect();
        data.put(base, &flags);
    }
    data.put_u32(0x620fc, cx.rng.randrange(0, 6));
    data.put(0x72d28, &name(cx));
    data.put(0x72f30, &[0]);
    let first = cx.rng.randrange(0, 256);
    let count = cx.rng.randrange(0, 40);
    data.put_u32(0x73f30, first);
    data.put_u32(0x73f34, (first + count) % 256);
    data.put_u32(0x73f38, cx.rng.randrange(0, 256));
    // Every message of the ring, as the set-up clears them (none, its lines not yet counted) and the adds
    // fill them (mp_session_add_line).
    for m in 0..256usize {
        let held = (m as i64 - first).rem_euclid(256) < count;
        let text = if held { name(cx) } else { vec![0] };
        data.put(0x62125 + 0x104 * m, &text);
        data.put_u32(0x72528 + 4 * m, if held { cx.rng.choice(&[0, 0x80007fd9]) } else { 0 });
        data.put_u32(0x72928 + 4 * m, if held { cx.rng.choice(&[-1, 1, 2]) } else { -1 });
    }
    data.put_u32(0x73f3c, cx.rng.randrange(-1, 27));
    data.put_u32(0x73f40, cx.rng.randrange(0, 5));
    data.put_u32(0x73f44, cx.rng.randrange(-1, 18));
    let launched = cx.rng.randrange(0, 0x1_0000_0000);
    data.put_u32(0x73f48, cx.rng.choice(&[-1, launched]));
    data.put_u32(0x73f4c, cx.rng.randrange(0, 2));
    data.put_u32(0x73f50, cx.rng.randrange(-1, 9));
    data.put_u32(0x73f54, -1);
    data.put_u32(0x73f64, cx.rng.randrange(0, 2));
    data.put_u32(0x73f68, cx.rng.randrange(0, 0x1_0000_0000));
    for k in 0..9 {
        let at = cx.rng.randrange(0, 0x1_0000_0000);
        data.put_u32(0x73f78 + 4 * k, cx.rng.choice(&[-1, at]));
    }
    data.put_u32(0x73fc0, cx.rng.randrange(0, 2));
    data.put_u32(0x73fc4, 0);
    data.put(0, &d(table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0"), (0xe8, "thiscall2"), (0x110, "window_run"), (0x114, "thiscall0"), (0x124, "thiscall0")])?));
    let surface = drawing::value_int(cx, "drawing-surface-live", None)?;
    let mut bytes = read(cx, surface, SURFACE_SIZE);
    bytes[0..4].copy_from_slice(&d(table(cx, &[(0, "thiscall1")])?));
    data.put(SURFACE, &bytes);
    data.put(SURFACE + 0x5C, &d(font_with(cx, false)?));
    let button = table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0"), (0x124, "thiscall0")])?;
    for b in [LIMITS_BUTTON, CLOSE_BUTTON] {
        data.put(b, &d(button));
    }
    for k in 0..8 {
        data.put(READY_BUTTONS + BUTTON_SIZE * k, &d(button));
    }
    pickers(cx, &mut data)?;
    controls(cx, &mut data)?;
    cx.st.write_sparse(at, &data);
    Ok(at)
}

fn value(cx: &mut Cx, base: &str, _edge: Option<usize>) -> R<Val> {
    match base {
        "mp-screen" => int(session(cx)?),
        "mp-screen-surface" => int(session(cx)? + SURFACE as i64),
        // A global's kind gives its first dword: the object's vtable, as its maker wrote it.
        "mp-screen-static" => {
            let at = session(cx)?;
            int(word(cx, at))
        }
        "mp-screen-memory" => int(cx.places["mp_session"]),
        "mp-screen-new" => int(session(cx)?),
        // A click's point: half the time in one of the screen's spots, a third of those this machine's own
        // row's number (the record's spot, its row's), else anywhere. The y takes the spot the x took.
        "mp-screen-x" => {
            world(cx);
            let spot = if cx.rng.random() < 0.5 {
                let s = spots();
                let own = cx.ctx.get::<MpOwn>().map_or(1, |o| o.0);
                let r = if cx.rng.random() < 0.33 { s[RECTS.len() + own as usize - 1] } else { s[cx.rng.randrange_to(s.len() as i64) as usize] };
                Some(r)
            } else {
                None
            };
            cx.ctx.set(MpSpot(spot));
            int(match spot { Some(r) => cx.rng.randrange(r[0], r[2] + 1), None => cx.rng.randrange(0, 1024) })
        }
        "mp-screen-y" => {
            let spot = cx.ctx.get::<MpSpot>().and_then(|s| s.0);
            cx.ctx.set(MpSpot(None));
            int(match spot { Some(r) => cx.rng.randrange(r[1], r[3] + 1), None => cx.rng.randrange(0, 768) })
        }
        // The setup and the records, as globals' kinds: their first dwords, the game's type and the
        // first bytes of the barbarians' leader's name (the global names each record's second field).
        "mp-screen-game" => {
            world(cx);
            int(word(cx, cx.places["mp_setup"]))
        }
        "mp-screen-records" => {
            world(cx);
            int(word(cx, cx.places["mp_player_records"]))
        }
        "mp-screen-record" => {
            session(cx)?;
            int(cx.places["mp_player_records"] - 4 + RECORD_SIZE * cx.rng.randrange(1, 9))
        }
        "mp-setup-slot" => {
            let at = session(cx)?;
            let s = slots();
            // A choice's handler does most for the game's mode (the setup's second picker, id 1, on a
            // host: 0x00484df4): its tests take it half the time, with one of its four modes chosen.
            if cx.ctx.function == "mp_setup_slot_chosen" && cx.rng.random() < 0.5 {
                let (off, _) = s[1];
                cx.st.write32(at + off as i64 + PICKER_CHOSEN as i64, cx.rng.randrange(0, 4));
                return int(at + off as i64);
            }
            let (off, _) = s[cx.rng.randrange_to(s.len() as i64) as usize];
            int(at + off as i64)
        }
        "mp-setup-slot-memory" => {
            let s = slots();
            let (off, _) = s[cx.rng.randrange_to(s.len() as i64) as usize];
            int(cx.places["mp_session"] + off as i64)
        }
        _ => panic!("mp_setup_screen: no kind {base}"),
    }
}

const GUESTS: &[&str] = &["thiscall0", "thiscall1", "thiscall2", "window_run", "popup_text"];

pub fn module() -> Module {
    let names: Vec<&'static str> = distinct(&[GUESTS, drawing::GUEST_NAMES].concat());
    let names: &'static [&'static str] = names.leak();
    let kinds = vec![
        kind("mp-screen", 1, names).wide(),
        kind("mp-screen-surface", 1, names).wide(),
        kind("mp-screen-static", 1, names).wide(),
        KindDecl::new("mp-screen-memory", 1).wide(),
        kind("mp-setup-slot", 1, names).wide(),
        KindDecl::new("mp-setup-slot-memory", 1).wide(),
        kind("mp-screen-new", 1, names).wide(),
        KindDecl::new("mp-screen-x", 1),
        KindDecl::new("mp-screen-y", 1),
        kind("mp-screen-record", 1, names).wide(),
        kind("mp-screen-game", 1, names),
        kind("mp-screen-records", 1, names),
    ];
    common::module("mp_setup_screen", kinds, |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    })
}
