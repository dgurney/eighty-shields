//! An allowance's spec lines.

use civ3_gen::known::{Allow, InitialBase, InitialBytes, spec_lines};
use std::collections::HashMap;

// A condition on no bytes would hold in every state.
#[test]
#[should_panic(expected = "at least one byte")]
fn serialization_rejects_an_empty_match() {
    let allow = Allow {
        kinds: 0,
        fsw: 0,
        st: &[],
        mem: &[],
        calls: &[],
        regs: &[],
        reg_bits: &[],
        ranges: &[],
        stub_traces: false,
        when: &[],
        initial: &[InitialBytes { base: InitialBase::Reg("eax"), data: b"", offset: 0 }],
        within: &[],
        known_fill: false,
        fill_stores: &[],
    };
    spec_lines(&allow, &HashMap::new(), &[]);
}

#[test]
fn every_known_fill_has_a_bounded_allowance() {
    for k in civ3_gen::known::KNOWN {
        civ3_gen::known::validate_fill(&k.allow);
    }
}
