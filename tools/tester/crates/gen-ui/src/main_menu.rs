//! The main menu (civ3/ui/main_menu.cpp).
//!
//! - main-menu-version: the version's text in place (version_text), as game_start's sprintf
//!   ("%d.%02d%c") of text\version.txt's numbers and letter makes it: the letter 0 ends it.
//! - main-menu-remark: the version's remark in place (version_remark), none where text\version.txt
//!   has no #REMARK (the loader's zeros), else its field as lstrcpynA copies it (0x100).

use civ3_gen::args::{Kind, Val};
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::{self, *};
use civ3_gen_world::cx::Cx;

const VERSIONS: [&[u8]; 3] = [b"1.22\0", b"1.22f\0", b"0.00\0"];
const REMARKS: [&[u8]; 3] = [b"\0", b"GOG\0", b"Conquests, with a remark of some length after its version\0"];

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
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
        vec![KindDecl::new("main-menu-version", VERSIONS.len() as i64), KindDecl::new("main-menu-remark", REMARKS.len() as i64)],
        |cx, k: &Kind, edge| value(cx, k.base, edge),
    )
}
