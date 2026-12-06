//! The text fields' functions that the rules' crate takes (the rest are
//! `civ3_engine::text::text_fields`): the labels' load and free, which fill
//! the game state's `text_labels` through `Scenario::resolve`; their count
//! and last path (`text_label_count`, `loaded_labels_path`) are the game
//! state's too.

use civ3_base::crt::strings::same_ignoring_case;
use civ3_base::literals::source::str_labels_txt;
use civ3_engine::files::text_open;
use civ3_engine::text::text_fields::{text_close, text_read_line_pooled};

use crate::scenario::Scenario;
use crate::state::{Cx, GameState};

mod source_literals {
	civ3_base::string!(pub str_labels = b"labels");
}

/// The labels' lines: the table that the load allocates holds this many.
const label_count: u32 = 0x362;
/// The text buffer's size, which each load of the labels resets it to.
const text_buffer_size: u32 = 0xc320;

/// The labels' array, which the label file's load allocates, freed.
pub fn text_labels_free(gs: &mut GameState) {
	if gs.text_labels.is_some() {
		gs.text_labels = None;
	}
	gs.text_label_count = 0;
}

/// (0x005506a0) The scenario's labels file loaded, unless it is the one
/// loaded last: its resolved path cached and the text buffer reset before
/// it opens #LABELS, then a pointer table allocated for the file's pooled
/// lines. True where the file does not open (text_open's failure). The
/// original's true where the heap has no room for the table has no
/// counterpart, as a Rust allocation that fails ends the process.
pub fn labels_load(cx: &mut Cx<'_>) -> bool {
	let path = Scenario::resolve(cx, str_labels_txt.get(), true).to_vec();
	if same_ignoring_case(&path, cx.gs.loaded_labels_path.view()) {
		return false;
	}
	cx.gs.loaded_labels_path.assign(&path);
	cx.es.text_buffer.reset(text_buffer_size);
	text_labels_free(cx.gs);
	if text_open(cx.es, Some(&path), Some(source_literals::str_labels.get())) {
		return true;
	}
	cx.gs.text_label_count = label_count;
	let mut labels = vec![None; label_count as usize];
	for label in labels.iter_mut() {
		*label = text_read_line_pooled(cx.es);
	}
	cx.gs.text_labels = Some(labels);
	text_close(cx.es);
	false
}
