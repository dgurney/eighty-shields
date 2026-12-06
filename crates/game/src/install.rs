//! What the game asks of its install, and the files it sees to at its start.
//! The original was installed from CDs, and a minimal install left the
//! movies and the era music on them. The remaster's install is the GOG
//! folder, which has them all.
//!
//! The original reads Min_Install under HKLM\SOFTWARE\Infogrames
//! Interactive\Civilization* III, which only a CD install sets; where it is
//! set, the victory movies and the era music are looked for on a CD, found
//! by a scan of the drives (0x0054c950). The GOG install does not set it,
//! and the remaster is never a minimal install, so nothing reaches the
//! scan, which is left out.
//!
//! The start-up's folders go through the C runtime's _mkdir, which is the
//! platform's (`civ3_base::crt`).

use civ3_base::crt::fileops::mkdir;
use civ3_base::literals::source::str_version_txt;
use civ3_engine::engine_statics::language_set;
use civ3_engine::files::{text_open, text_read_line};
use civ3_engine::text::text_fields::{text_close, text_read_number};

use crate::engine::text::text_fields::labels_load;
use crate::prefs;
use crate::scenario::Scenario;
use crate::state::Cx;

mod source_literals {
	civ3_base::string!(pub str_language = b"Language");
	civ3_base::string!(pub str_language_key = b"LANGUAGE");
	civ3_base::string!(pub str_saves = b"Saves");
	civ3_base::string!(pub str_saves_auto = b"Saves\\Auto");
	civ3_base::string!(pub str_scenarios_folder = b"Scenarios");
}
use source_literals::*;

/// Whether the movies and the music are on a CD, which the original read from
/// the registry's Min_Install: never.
pub fn min_install() -> bool {
	false
}

/// The start-up's folders, language, labels and fonts: the folders Saves,
/// Saves\Auto and Scenarios made, the language from text\version.txt and the
/// preferences' Language, the text labels with the popups' OK and Cancel, the
/// explosions' palette, and the interface's start-up (its fonts). true where
/// the labels cannot be read.
pub fn startup_init(cx: &mut Cx<'_>) -> bool {
	for folder in [str_saves, str_saves_auto, str_scenarios_folder] {
		mkdir(folder.get());
	}
	cx.gs.no_game_running = 1;
	let version = Scenario::resolve(cx, str_version_txt.get(), true).to_vec();
	text_open(cx.es, Some(&version), Some(str_language_key.get()));
	text_read_line(cx.es);
	let language = text_read_number(cx.es);
	text_close(cx.es);
	let language = prefs::read_int(cx, str_language.get(), language as i32, 0);
	language_set(cx.es, language as u32);
	if labels_load(cx) {
		return true;
	}
	cx.ui.start_fonts(cx.gs, cx.es);
	false
}
