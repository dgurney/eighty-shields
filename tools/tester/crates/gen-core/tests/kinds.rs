//! What overrides.toml's kinds mean and which it may not have (TesterOverrides in unit.py).
//! Python's messages name the override (`[f] has a kind`); parse_kind's here say the kind
//! alone, and a kind's parts it cannot read (a callback, a number) say those.

mod common;

use civ3_gen::args::Where;
use civ3_gen_core::kinds::edges;
use common::{G, kinds, registry, try_kinds};
use std::panic::catch_unwind;

fn refusal(args: &'static [&'static str], sets: &'static [(&'static str, &'static str)], thread: &'static [(i64, &'static str)]) -> String {
    let raised = catch_unwind(|| try_kinds(args, sets, thread).is_ok()).expect_err("refused");
    raised.downcast_ref::<String>().cloned().or_else(|| raised.downcast_ref::<&str>().map(|s| (*s).to_owned())).expect("a message")
}

#[test]
fn parsed_kinds() {
    let got = kinds(&["string", "ecx=object:thiscall0@0", "edx:eax=int32"], &[("g", "int32")], &[(0x18, "pointer-or-null")]);
    let seen: Vec<(Where, &str)> = got.iter().map(|(w, k)| (*w, k.text)).collect();
    assert_eq!(
        seen,
        [
            (Where::Stack, "string"),
            (Where::Reg("ecx"), "object:thiscall0@0"),
            (Where::Reg("edx:eax"), "int32"),
            (Where::Global(G), "int32"),
            (Where::Thread(0x18), "pointer-or-null"),
        ]
    );
    let field = kinds(&[], &[("g+0x44", "pointer")], &[]);
    assert_eq!((field[0].0, field[0].1.base), (Where::Global(0x21000054), "pointer"));
    let object = kinds(&["object:thiscall0@0xc8,stdcall3@0"], &[], &[]);
    assert_eq!(object[0].1.guests, [("thiscall0", Some(0xc8)), ("stdcall3", Some(0))]);
    let enumeration = kinds(&["enum:7"], &[], &[]);
    assert_eq!(edges(registry(), &enumeration[0].1), Some((0..7).collect()));
    let both = kinds(&[], &[("g", "table:0x30:callback-or-null:cdecl1"), ("g", "image:-2:0x200")], &[]);
    let (table, image) = (&both[0].1, &both[1].1);
    let mut callbacks = Vec::new();
    table.callbacks(&mut callbacks);
    assert_eq!((table.n, table.entry.as_ref().unwrap().base, callbacks), (0x30, "callback-or-null", vec!["cdecl1"]));
    assert_eq!(image.span, Some((-2, 0x200)));
    assert_eq!(kinds(&[], &[("g", "image")], &[])[0].1.span, None);
    for kind in [
        "object:thiscall0@0x0",
        "callback:cdecl1",
        "callback-or-null:cdecl1",
        "callback:compare",
        "enum:0x100",
        "pointer-or-null",
        "pointer",
        "callback:cdecl0",
        "pointer-or-null:0x800",
        "buffer:33",
        "char",
    ] {
        kinds(&[kind], &[], &[]);
    }
    kinds(&["array", "elements", "element-size", "callback:compare"], &[], &[]);
    kinds(&["array", "last-element", "element-size", "callback:compare"], &[], &[]);
    kinds(&["array", "element", "element-size"], &[], &[]);
    kinds(&["element", "element", "element-size"], &[], &[]);
}

#[test]
fn unknown_kinds() {
    const ARGS: [&[&str]; 25] = [
        &["strings"],
        &["object:thiscall0"],
        &["object:thiscall0@2"],
        &["object:thiscall0@x"],
        &["callback:cdecl1@4"],
        &["callback:cdecl9"],
        &["callback"],
        &["esi=int32"],
        &["int32:1"],
        &["enum:0"],
        &["enum:0x101"],
        &["object:thiscall0@0,cdecl1@0"],
        &["object:thiscall0@0x1000"],
        &["pointer:0"],
        &["pointer:0x4000"],
        &["buffer:0"],
        &["buffer:0x1001"],
        &["st1=double"],
        &["st0=int32"],
        &["cw=enum:4"],
        &["rounding"],
        &["eax=double"],
        &["cw=double"],
        &["st0=rounding"],
        &["double:1"],
    ];
    for args in ARGS {
        let why = refusal(args, &[], &[]);
        assert!(
            ["a kind", "an argument", "no callback", "not a number"].iter().any(|w| why.contains(w)),
            "{args:?}: {why}"
        );
    }
    const SETS: [&[(&str, &str)]; 5] =
        [&[("g", "table:0x30:string")], &[("g", "table:0:int32")], &[("g", "table:4")], &[("g", "image:4:4")], &[("g", "image:0:0x1001")]];
    for sets in SETS {
        let why = refusal(&[], sets, &[]);
        assert!(why.contains("a kind"), "{sets:?}: {why}");
    }
}

#[test]
fn kinds_out_of_place() {
    type Case = (&'static [&'static str], &'static [(&'static str, &'static str)], &'static [(i64, &'static str)], &'static str);
    const CASES: [Case; 18] = [
        (&["table:4:int32"], &[], &[], "which only a global can have"),
        (&["image:0:4"], &[], &[], "which only a global can have"),
        (&[], &[], &[(0x18, "double")], "which a thread field cannot have"),
        (&[], &[], &[(0x74, "int32")], "sets thread field 0x74, not a dword of the block"),
        (&[], &[], &[(0x1a, "int32")], "sets thread field 0x1a"),
        (&["image"], &[], &[], "which only a global can have"),
        (&["array", "elements"], &[], &[], "an array, which needs one element-size argument"),
        (&["array", "elements", "last-element", "element-size"], &[], &[], "at most one elements"),
        (&["element"], &[], &[], "elements, which need one element-size argument"),
        (&["last-element", "element-size"], &[], &[], "elements of an array, but not one array"),
        (&["array", "array", "element-size"], &[], &[], "elements of an array, but not one array"),
        (&["map-x", "map-y"], &[], &[], "coordinates or maps, which need one map"),
        (&["ecx=map", "tile-index"], &[("g", "map")], &[], "coordinates or maps, which need one map"),
        (&["arena-size"], &[], &[], "arena sizes or arenas, which need one arena"),
        (&["ecx=arena", "arena-or-null"], &[], &[], "arena sizes or arenas, which need one arena"),
        (&["arena-size"], &[("g", "arena")], &[], "an arena or its size elsewhere than in an argument"),
        (&["st0=double", "st0=double"], &[], &[], "an x87 argument twice"),
        (&["cw=rounding", "double", "cw=rounding"], &[], &[], "an x87 argument twice"),
    ];
    for (args, sets, thread, error) in CASES {
        let why = refusal(args, sets, thread);
        assert!(why.contains(error), "{args:?}: {why}");
    }
}
