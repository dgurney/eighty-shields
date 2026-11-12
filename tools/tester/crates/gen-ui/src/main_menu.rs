//! The main menu (civ3/ui/main_menu.cpp).
//!
//! - main-menu-version: the version's text in place (version_text), as game_start's sprintf
//!   ("%d.%02d%c") of text\version.txt's numbers and letter makes it: the letter 0 ends it.
//! - main-menu-remark: the version's remark in place (version_remark), none where text\version.txt
//!   has no #REMARK (the loader's zeros), else its field as lstrcpynA copies it (0x100).
//! - main-menu-choosing: main_menu_choice as game_start leaves it before the menu's loop (-1, its only
//!   caller's write at 0x0054fa61), and the mark of the pump's stub (marks::main_menu): the mouse moves
//!   none to three times before the pick.
//! - screen-object:<global>: a screen's object at its global, as the game has made and used it.
//! - campaign-screen: the Conquests screen (campaign_screen), whose chosen scenario's path
//!   (campaign_path) names a file of the stdio world or none.

use civ3_gen::args::{Kind, Val};
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::{self, *};
use civ3_gen_stubs::marks::main_menu::{MENU_CHOICE_AT, MENU_MAGIC, MENU_MARK, MENU_MOUSE_AT};
use civ3_gen_world::cx::Cx;

use crate::interface_art::text_file;

const VERSIONS: [&[u8]; 3] = [b"1.22\0", b"1.22f\0", b"0.00\0"];
const REMARKS: [&[u8]; 3] = [b"\0", b"GOG\0", b"Conquests, with a remark of some length after its version\0"];

// The main screen's mouse_y (main_screen.h).
const MOUSE_Y: i64 = 0x2E1B4;
// The Conquests screen's chosen scenario's path (campaign_path, its 0x1aa8).
const CAMPAIGN_PATH: i64 = 0x1AA8;
const CAMPAIGN_FILE: &[u8] = b"Mesopotamia.biq";

fn value(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> R<Val> {
    let base = k.base;
    match base {
        "main-menu-choosing" => {
            cx.st.write32(MENU_MARK, MENU_MAGIC + cx.rng.randrange_to(4));
            cx.st.write32(MENU_CHOICE_AT, cx.places["main_menu_choice"]);
            cx.st.write32(MENU_MOUSE_AT, cx.places["main_screen"] + MOUSE_Y);
            return int(0xFFFF_FFFF);
        }
        "screen-object" => {
            let name = k.text.split_once(':').expect("screen-object:<global>").1;
            return int(cx.places[name]);
        }
        "campaign-screen" => {
            let at = cx.places["campaign_screen"];
            let e = edge_or_randrange(cx, edge, 2);
            let name: &[u8] = if e == 0 {
                text_file(cx, CAMPAIGN_FILE, b"BICX")?;
                CAMPAIGN_FILE
            } else {
                b"Missing.biq"
            };
            cx.st.write(at + CAMPAIGN_PATH, &[name, &[0]].concat());
            return int(at);
        }
        _ => {}
    }
    let texts: &[&[u8]] = match base {
        "main-menu-version" => &VERSIONS,
        "main-menu-remark" => &REMARKS,
        _ => unreachable!("main_menu has no kind {base}"),
    };
    let e = edge_or_randrange(cx, edge, texts.len() as i64);
    Ok(Val::Bytes(whole(texts[e])))
}

pub fn module() -> Module {
    common::module(
        "main_menu",
        vec![
            KindDecl::new("main-menu-version", VERSIONS.len() as i64),
            KindDecl::new("main-menu-remark", REMARKS.len() as i64),
            KindDecl::new("main-menu-choosing", 1),
            KindDecl::new("screen-object", 1).param(),
            KindDecl::new("campaign-screen", 2).files(),
        ],
        |cx, k: &Kind, edge| value(cx, k, edge),
    )
}
