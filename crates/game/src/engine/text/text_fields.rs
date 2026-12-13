//! The text fields' functions that the rules' crate takes (the rest are
//! `civ3_engine::text::text_fields`): the labels' load and free, which fill
//! the game state's `text_labels` through `Scenario::resolve`; their count
//! and last path (`text_label_count`, `loaded_labels_path`) are the game
//! state's too.

use civ3_base::crt::strings::same_ignoring_case;
use civ3_base::literals::source::STR_LABELS_TXT;
use civ3_engine::files::text_open;
use civ3_engine::text::text_fields::{text_close, text_read_line_pooled};

use crate::scenario::Scenario;
use crate::state::{Cx, GameState};

mod source_literals {
	pub const STR_LABELS: &[u8] = b"labels";
}

/// The labels' lines: the table that the load allocates holds this many.
const LABEL_COUNT: u32 = 0x362;
/// The text buffer's size, which each load of the labels resets it to.
const TEXT_BUFFER_SIZE: u32 = 0xc320;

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
/// lines: whether they are loaded, false where the file does not open
/// (text_open's failure). The original's failure where the heap has no room
/// for the table has no counterpart, as a Rust allocation that fails ends
/// the process.
pub fn init_new_labels(cx: &mut Cx<'_>) -> bool {
	let path = Scenario::resolve(cx, STR_LABELS_TXT, true).to_vec();
	if same_ignoring_case(&path, cx.gs.loaded_labels_path.view()) {
		return true;
	}
	cx.gs.loaded_labels_path.assign(&path);
	cx.es.text_buffer.reset(TEXT_BUFFER_SIZE);
	text_labels_free(cx.gs);
	if text_open(cx.es, Some(&path), Some(source_literals::STR_LABELS)) {
		return false;
	}
	cx.gs.text_label_count = LABEL_COUNT;
	let mut labels = vec![None; LABEL_COUNT as usize];
	for label in labels.iter_mut() {
		*label = text_read_line_pooled(cx.es);
	}
	cx.gs.text_labels = Some(labels);
	text_close(cx.es);
	true
}
