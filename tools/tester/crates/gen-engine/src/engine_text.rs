//! engine_text.py: script substitutions in states made by the engine's parameter setters.
//!
//! The syntax is file input: the text reader accepts custom script sections without validating
//! tokens. These cases include every token and selector, invalid token indices that return an
//! error, French elision, and dropdowns whose selected choice exists. Each parameter buffer
//! starts as loader zeros and receives a short setter's text; the complete buffers are
//! initialized because parameter save/restore copies them whole.

use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::ESP0;
use civ3_gen::state::{Sparse, M32};
use civ3_gen::templates::ESP_SHIFT;
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_world::cx::Cx;

use crate::common::*;

const ROOM: i64 = 0x800;

/// CASES, of the states' first choice. Files can spell all of these. Short NUMBER and HEX
/// consume one character after their name: ':' through 'C' address slots 10 through 19; NUM also
/// accepts 'A' through 'J'. Unknown names use the first digit they contain. The long run of x's
/// before a drop-down is its 26th.
fn cases() -> Vec<Vec<u8>> {
    const CASES: [&[u8]; 50] = [
        b"", b"plain text", b"$$", b"before $$ after", b"$0", b"$STRING9", b"$UNKNOWN0 tail", b"$NUMBER0", b"$NUMBERC", b"$NUM0", b"$NUM9", b"$NUMA", b"$NUMJ", b"$HEX0", b"$HEXC",
        b"$NUMBERZ", b"$NUMZ", b"$HEXZ", b"$LINK0", b"$LINK9", b"$LINKZ", b"$LINK<Archer=9>", b"$DROPDOWN0", b"$DROPLINK0", b"$DROPDOWNZ", b"",
        b"$<M:a:b>", b"$<F:a:b:c>", b"$<N:a:b:c>", b"$<M2:a:b>", b"$<F2:a:b:c:d>", b"$<N2:a:b:c:d:e:f>", b"$<M:a:b:c:d:e>", b"$<0:a:b:c>", b"$<1:a:b>", b"$<F:0>",
        b"$< N2 :a:b:c:d:e:f>", b"$<Z:a:b>tail", b"$<M", b"$BAD", b"$<M:a:b:c>$<#0:a:b:c>", b"$<#0:a:b>", b"$<#0:a:b:c>", b"$<#0:a:b:c:d>", b"$<#0:a:b:c:d:e:f>",
        b"dehors de Athene, le Empire et la eau; De homme, Le arbre, La ecole", b"before $0 and $NUMBER1 after", b"$0:$0:$LINK1:$NUMA", b"$<M:0>", b"$<F:9>",
    ];
    let mut out: Vec<Vec<u8>> = CASES.iter().map(|c| c.to_vec()).collect();
    let mut long = vec![b'x'; 260];
    long.extend_from_slice(b"$DROPDOWN0");
    out[25] = long;
    out
}

const ARRAYS: [(&str, usize); 13] = [
    ("entered_text", 0xA000), ("text_param_colors", 0x28), ("text_param_plurals", 0x28), ("text_param_numbers", 0x50), ("text_param_links", 0xA50), ("text_param_choices", 0x50),
    ("text_param_lists", 0x50), ("text_param_saved_strings", 0xA000), ("text_param_saved_genders", 0x28), ("text_param_saved_plurals", 0x28), ("text_param_saved_numbers", 0x50),
    ("text_param_saved_choices", 0x50), ("text_param_saved_links", 0xA50),
];

/// The `ctx` keys of the kinds: `"snippet-parameters" in ctx` is `Some`.
struct Parameters {
    picker: i64,
}

/// `ctx["text-list-item"]`.
struct ListItem(i64);

pub fn parameters(cx: &mut Cx) -> R<()> {
    if cx.ctx.get::<Parameters>().is_some() {
        return Ok(());
    }
    for (name, size) in ARRAYS {
        if let Some(a) = cx.places.get(name) {
            cx.st.write(*a, &vec![0u8; size]);
        }
    }
    for name in ["text_param_default_gender", "text_param_saved_gender"] {
        if let Some(a) = cx.places.get(name).copied() {
            let v = cx.rng.randrange_to(3);
            cx.st.write(a, &d(v));
        }
    }
    for name in ["text_param_default_plural", "text_param_saved_plural"] {
        if let Some(a) = cx.places.get(name).copied() {
            let v = cx.rng.randrange_to(2);
            cx.st.write(a, &d(v));
        }
    }
    if let Some(a) = cx.places.get("language").copied() {
        let v = cx.rng.randrange_to(2);
        cx.st.write(a, &d(v));
    }
    for slot in 0..15 {
        let number = cx.rng.choice(&[0, 1, 2, -1, -2147483648, 2147483647]);
        for name in ["text_param_numbers", "text_param_saved_numbers"] {
            if let Some(a) = cx.places.get(name) {
                cx.st.write(*a + slot * 4, &d(number));
            }
        }
    }
    for slot in 0..10 {
        let text: &[u8] = match slot {
            0 => b"male:female:neuter\0",
            9 => b"first:second\0",
            _ => b"Athens\0",
        };
        for name in ["entered_text", "text_param_saved_strings"] {
            if let Some(a) = cx.places.get(name) {
                cx.st.write(*a + slot * 0x1000, text);
            }
        }
        for name in ["text_param_colors", "text_param_saved_genders"] {
            if let Some(a) = cx.places.get(name).copied() {
                let v = cx.rng.randrange_to(3);
                cx.st.write(a + slot * 4, &d(v));
            }
        }
        for name in ["text_param_plurals", "text_param_saved_plurals"] {
            if let Some(a) = cx.places.get(name).copied() {
                let v = cx.rng.randrange_to(2);
                cx.st.write(a + slot * 4, &d(v));
            }
        }
        for name in ["text_param_links", "text_param_saved_links"] {
            if let Some(a) = cx.places.get(name).copied() {
                let target = cx.rng.choice(&[-1, 0, 1, 9]);
                if slot < 2 {
                    // A BIQ building name is 32 bytes (0x004dd420 passes its name to this
                    // setter). Save then Restore puts these bytes into integer slots10..19 as
                    // well.
                    let link_name: &[u8] = if slot == 0 { b"ABCDEFGHIJKLMNOPQRSTUVWXYZabcde\0" } else { b"Archer\0" };
                    cx.st.write(a + slot * 0x108, link_name);
                    cx.st.write(a + slot * 0x108 + 0x104, &d(target));
                }
            }
        }
    }
    if let Some(a) = cx.places.get("text_param_numbers") {
        // Slots0..14 may have been set again after Restore. The five higher slots can only
        // retain the restored link-name bytes.
        let mut link_bytes = b"ABCDEFGHIJKLMNOPQRSTUVWXYZabcde\0".to_vec();
        link_bytes.resize(40, 0);
        cx.st.write(*a + 15 * 4, &link_bytes[20..40]);
    }
    // Each popup row has its id at 0x580, text at 0x578 and a sentinel id of -1 in the next row
    // (context_menu_find, 0x0061af00).
    let popup = place(cx, 0x21B0)?;
    let mut data = Sparse::new(0x21B0);
    for i in 0..256 {
        data.pack_into("<i", 0x580 + i * 0x1C, &[-1]);
    }
    for (i, text) in [&b"First"[..], b"Second", b"Third"].into_iter().enumerate() {
        data.pack_into("<I", 0x578 + i * 0x1C, &[string(cx, text)?]);
        data.pack_into("<i", 0x580 + i * 0x1C, &[i as i64]);
    }
    cx.st.write_sparse(popup, &data);
    // A picker of the screens' (engine_picker.py) as far as snippet_picker_text reads it: its
    // choices in its drop list (flags 0), whose list part's rows hold its chosen id's, named
    // "Selected".
    let picker = place(cx, 0x34BC)?;
    cx.st.write(picker + 5, b"\0");
    cx.st.write(picker + 0x1C, &d(0));
    let vbtable = place(cx, 12)?;
    cx.st.write(vbtable, &words(&[-4, 0x64, 0x5DC]));
    cx.st.write(picker + 0x2DBC, &d(vbtable));
    let node = place(cx, 0x1C)?;
    let item = place(cx, 0x18)?;
    let selected = string(cx, b"Selected")?;
    cx.st.write(item, &words(&[cx.places["name_item_vbtable"], selected, 0, 0, cx.places["name_item_vtable"], 0]));
    cx.st.write(node, &words(&[cx.places["name_node_vbtable"], 0, item, node, node, cx.places["name_node_vtable"], 0]));
    cx.st.write(picker + 0x2DBC + 0x5DC + 0xC0 + 8, &words(&[node, node, 1, 0]));
    if let Some(a) = cx.places.get("text_param_lists") {
        cx.st.write(*a, &words(&[picker, 0]));
    }
    cx.ctx.set(Parameters { picker });
    // The reused local may contain a prior call's valid gender. It is initialized as state so
    // the fill check cannot choose the outcome.
    let gender = cx.rng.randrange_to(3);
    cx.st.write(ESP0 - ESP_SHIFT - 0x148, &d(gender));
    Ok(())
}

fn parameter_value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<i64> {
    parameters(cx)?;
    Ok(match base {
        "snippet-source" => {
            let all = cases();
            let text = match edge {
                Some(e) => &all[e],
                None => cx.rng.choice_ref(&all),
            };
            // Gender variants use all of a parameter's alternatives.
            if text == b"$<F:9>" {
                cx.st.write(cx.places["entered_text"] + 9 * 0x1000, b"a:b:c\0");
            }
            string(cx, text)?
        }
        "snippet-state" => cx.rng.randrange_to(3),
        "snippet-output" => {
            let at = place(cx, ROOM)?;
            cx.st.write(at, b"\0");
            at
        }
        "snippet-line" => {
            let long = vec![b'x'; 511];
            let texts: [&[u8]; 5] = [b"", b"x", b"line", &long, b"line\n"];
            let text = edge_or_choice(cx, edge, &texts);
            let at = place(cx, ROOM)?;
            let mut bytes = text.to_vec();
            bytes.push(0);
            cx.st.write(at, &bytes);
            at
        }
        "snippet-digit-text" => {
            let mut long = vec![b'x'; 511];
            long.push(b'1');
            let texts: [&[u8]; 6] = [b"", b"letters", b"0", b"prefix9suffix", &long, b"\xff4"];
            let text = edge_or_choice(cx, edge, &texts);
            string(cx, text)?
        }
        "snippet-slot" | "snippet-number-slot" => {
            let count = if base == "snippet-slot" { 10 } else { 15 };
            match edge {
                Some(e) => e as i64 % count,
                None => cx.rng.randrange_to(count),
            }
        }
        "snippet-link-slot" => match edge {
            Some(e) => e as i64 % 2,
            None => cx.rng.randrange_to(2),
        },
        "snippet-list-slot" => 0,
        "snippet-text" | "snippet-link-text" => {
            let long = vec![b'x'; if base == "snippet-link-text" { 259 } else { 511 }];
            let texts: [&[u8]; 5] = [b"", b"Athens", b"a:b:c", b"Archer", &long];
            let text = edge_or_choice(cx, edge, &texts);
            string(cx, text)?
        }
        "snippet-integer" => {
            let v = match edge {
                Some(e) => [0, 1, 2, -1, -2147483648, 2147483647][e],
                None => cx.rng.getrandbits(32),
            };
            v & M32
        }
        "snippet-link-id" => edge_or_choice(cx, edge, &[-1, 0, 1, 9]) & M32,
        // All 915 calls inherit the grammar selected by the name getter.
        "snippet-gender" | "snippet-plural" => M32,
        "snippet-list" => cx.ctx.get::<Parameters>().unwrap().picker,
        _ => panic!("engine_text: no kind {base}"),
    })
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    // A paragraph list stages these fields before its list template fills an item. Arena-backed
    // lists release their entire arena; heap-backed lists free each item's string separately.
    match base {
        "text-list-stage" => {
            let mut arena = 0;
            if matches!(edge, Some(2 | 3)) || edge.is_none() && cx.rng.randrange_to(2) != 0 {
                let buffer = place(cx, 0x400)?;
                cx.st.write(buffer, &[0; 0x400]);
                arena = place(cx, 0x18)?;
                cx.st.write(arena, &words(&[0, 1, buffer, buffer, 0x400, 0x400]));
            }
            let text = if edge == Some(0) {
                0
            } else {
                let t: &[u8] = cx.rng.choice(&[&b""[..], b"Athens", b"a paragraph"]);
                string(cx, t)?
            };
            let stage = place(cx, 0x28)?;
            let mut bytes = vec![0u8; 0x18];
            bytes.extend_from_slice(&words(&[arena, 0, text, 0]));
            cx.st.write(stage, &bytes);
            let item = place(cx, 0x10)?;
            cx.st.write(item, &words(&[0, 0, text, 0]));
            cx.ctx.set(ListItem(item));
            int(stage)
        }
        "text-list-item" => int(cx.ctx.get::<ListItem>().unwrap().0),
        _ => int(parameter_value(cx, base, edge)?),
    }
}

fn kinds() -> Vec<KindDecl> {
    const KINDS: [(&str, i64); 18] = [
        ("snippet-source", 50), ("snippet-output", 1), ("snippet-state", 6), ("snippet-slot", 10), ("snippet-number-slot", 15), ("snippet-text", 5), ("snippet-link-text", 5),
        ("snippet-integer", 6), ("snippet-link-id", 4), ("snippet-gender", 1), ("snippet-plural", 1), ("snippet-list", 2), ("snippet-line", 5), ("snippet-digit-text", 6),
        ("snippet-link-slot", 2), ("snippet-list-slot", 1), ("text-list-stage", 4), ("text-list-item", 1),
    ];
    KINDS.iter().map(|(b, e)| KindDecl::new(b, *e)).collect()
}

pub fn module() -> Module {
    crate::common::module("engine_text", kinds(), |cx, k: &Kind, edge| {
        hold_allocations(cx);
        value(cx, k.base, edge)
    })
}
