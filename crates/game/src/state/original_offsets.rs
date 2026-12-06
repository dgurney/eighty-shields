//! The original 32-bit offset of a field that a walked pointer points to,
//! identifying the field and element in its object (`unit[17]+0x1c`).
//!
//! Each reference carries its original offset directly: `#[derive(Fields)]`
//! gives every class its original layout (`civ3_base::layout`),
//! `original_offset!` reads a field's offset from it, and a reference into an
//! object pairs its key with that offset (`civ3_base::hash::Target::Object`,
//! `BlockBound`). The layouts are verified in `state::layout_tests`.
