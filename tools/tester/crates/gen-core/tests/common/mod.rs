//! What these tests share: the registry of core alone and an override's parsed kinds.
//! Each test file takes some of it.

#![allow(dead_code)]

use civ3_gen::args::{Kind, Where};
use civ3_gen_config::overrides::Override;
use civ3_gen_core::kinds::{Waits, parse_args};
use civ3_gen_core::registry::Registry;
use civ3_gen_core::suite::core_module;
use civ3_gen_stubs::tables::Tables;
use std::collections::HashMap;
use std::sync::OnceLock;

/// Where `g`, the one named global of a test's override, is.
pub const G: i64 = 0x21000010;

pub fn registry() -> &'static Registry {
    static R: OnceLock<&'static Registry> = OnceLock::new();
    R.get_or_init(|| {
        let reg: &'static Registry = Box::leak(Box::new(Registry::new(vec![core_module()])));
        civ3_gen_core::generate::set_registry(reg);
        reg
    })
}

pub fn tables() -> &'static Tables {
    static T: OnceLock<&'static Tables> = OnceLock::new();
    T.get_or_init(|| Box::leak(Box::new(Tables::base().finish(registry().modules.iter().filter_map(|m| m.stubs).map(|f| f()).collect()))))
}

pub fn try_kinds(args: &[&str], sets: &[(&str, &str)], thread: &[(i64, &str)]) -> Result<Vec<(Where, Kind)>, Waits> {
    let mut ov = Override::new("f", 1, "eax");
    ov.args = args.iter().map(|a| (*a).to_owned()).collect();
    ov.globals = sets.iter().map(|(g, k)| ((*g).to_owned(), (*k).to_owned())).collect();
    ov.thread = thread.iter().map(|(o, k)| (*o, (*k).to_owned())).collect();
    parse_args(registry(), tables(), &ov, "x.toml", &HashMap::from([("g".to_owned(), G)]))
}

pub fn kinds(args: &[&str], sets: &[(&str, &str)], thread: &[(i64, &str)]) -> Vec<(Where, Kind)> {
    try_kinds(args, sets, thread).unwrap_or_else(|w| panic!("waits on {}", w.0))
}
