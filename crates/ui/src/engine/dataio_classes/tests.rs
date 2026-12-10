//! Checks the foreign advisor's `FAXX` record fields, size, and re-serialized
//! bytes across committed saves against `foreign_record_expected.txt`. Each
//! save loads headlessly to capture the raw record bytes, which
//! `TheForeignRecord` reads into a constructed `ForeignAdvisor` and writes
//! back out.
//!
//! Each save loads in a child process in deterministic mode. Requires
//! `CIV3_DIR` and is skipped without it.

use std::fmt::Write as _;
use std::path::Path;

use civ3_base::raw::store;
use civ3_game::engine::dataio::{DataIO, DataIOBase};

use super::TheForeignRecord;
use crate::advisor_foreign::ForeignAdvisor;
use crate::city::saved_games::{children, load, report};

/// The variable that tells a child which save it loads.
const CHILD_VARIABLE: &str = "CIV3R_FOREIGN_RECORD_SAVE";

const EXPECTED: &str = include_str!("foreign_record_expected.txt");

/// The child's save: the record read from the save's bytes, then its
/// fields, its size and its write.
fn record_lines(install: &Path, save: &str) -> Vec<String> {
	let mut loaded = load(
		install,
		save,
		|cx| {
			crate::screens::screen_statics::foreign_advisor_initialize(cx);
		},
		|_| {},
	);
	let payload = loaded.session.ui.foreign.bytes.clone();
	let mut bytes = vec![0u8; DataIOBase::HEADER as usize + payload.len()];
	bytes[..4].copy_from_slice(b"FAXX");
	store(&mut bytes, 4, payload.len() as u32);
	bytes[DataIOBase::HEADER as usize..].copy_from_slice(&payload);
	let mut cx = loaded.cx();
	let rules = &mut cx.rules();
	TheForeignRecord.read(rules, &bytes);

	let advisor = cx.ui.foreign_advisor.id;
	let rec = &cx.ui.windows.part::<ForeignAdvisor>(advisor).record;
	let mut fields = format!("mode {} compared", rec.mode);
	for v in rec.compared {
		write!(fields, " {v}").unwrap();
	}
	fields.push_str(" flags");
	for v in rec.compared_flags {
		write!(fields, " {v}").unwrap();
	}
	fields.push_str(" boxes0");
	for v in rec.mode_0_boxes {
		write!(fields, " {v}").unwrap();
	}
	fields.push_str(" boxes1");
	for v in rec.mode_1_boxes {
		write!(fields, " {v}").unwrap();
	}
	fields.push_str(" people");
	for v in rec.people {
		write!(fields, " {v}").unwrap();
	}
	let rules = &mut cx.rules();
	let size = TheForeignRecord.record_size(rules);
	let mut out = vec![0xccu8; size as usize + 16];
	let written = TheForeignRecord.write(rules, &mut out);
	let mut sizes = format!("size {size} written {written} bytes");
	for (k, b) in out[..written as usize].iter().enumerate() {
		if k % 4 == 0 {
			sizes.push(' ');
		}
		write!(sizes, "{b:02x}").unwrap();
	}
	vec![fields, sizes]
}

#[test]
fn foreign_record_round_trips() {
	let Some(install) = std::env::var_os("CIV3_DIR") else {
		return;
	};
	if let Some(save) = std::env::var_os(CHILD_VARIABLE) {
		for line in record_lines(Path::new(&install), &save.to_string_lossy()) {
			report(&line);
		}
		return;
	}
	let saves: Vec<&str> = EXPECTED
		.lines()
		.filter_map(|line| line.strip_prefix("save "))
		.collect();
	// A few children at a time: each starts the engine and loads a save.
	let got: Vec<String> = saves
		.chunks(8)
		.flat_map(|chunk| {
			children(
				"engine::dataio_classes::tests::foreign_record_round_trips",
				CHILD_VARIABLE,
				chunk,
			)
		})
		.collect();
	let want: Vec<&str> = EXPECTED
		.lines()
		.filter(|line| !line.starts_with("save "))
		.collect();
	for (k, (g, w)) in got.iter().zip(&want).enumerate() {
		assert_eq!(g, w, "{}: line {}", saves[k / 2], k % 2 + 1);
	}
	assert_eq!(got.len(), want.len(), "the lines' count");
}
