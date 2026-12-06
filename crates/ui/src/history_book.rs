//! The Great History Book (the global history_book, a game popup of its
//! own): a historian's ranking of the civilizations by one of five
//! measures, which the turn loop shows every 1000 years in the first two
//! eras and every 500 after. Its texts are Text\Great Books.txt's
//! HISTORIAN (eleven names), BOOK_TITLE (the five measures) and
//! HISTORY_RANK (eight words, from the best rank), and its picture
//! art\interface\menuPedia.pcx's.

use civ3_base::{Fields, FixedString};
use civ3_engine::flc::Sprite;
use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;

use crate::popup::GamePopup;
use crate::windows::{ClassId, Held, WindowClass, Windows};

/// `civ3::HistoryBookEntry`, 8 bytes: a historian or a title: its text (a
/// block of operator new, or none) and whether a book has used it (none, 0,
/// from its constructor).
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct HistoryBookEntry {
	/// 0x0
	#[hash(skip)]
	pub text: Option<Vec<u8>>,
	/// 0x4
	pub used: u8,
	pub pad0: [u8; 3],
}

/// A civilization's place in a ranking (the pages' qsort array): its player
/// index and the measure.
#[derive(Fields, Clone, Copy, Debug, Default, PartialEq, Eq)]
#[save(none)]
pub struct HistoryRank {
	/// 0x0, 1 to 31
	pub player: i32,
	/// 0x4
	pub value: i32,
}

/// `civ3::HistoryBook` (vtable history_book_vtable, 0x0066d028; its
/// surface's history_book_part_vtable, 0x0066d010), 0x2990 bytes.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct HistoryBook {
	#[hash(skip)]
	pub game_popup: GamePopup,
	/// 0x26b4, bit 0 once a game has started (history_book_start)
	pub started: u8,
	pub pad0: [u8; 3],
	/// 0x26b8, HISTORIAN's lines
	pub historians: [HistoryBookEntry; 11],
	/// 0x2710, BOOK_TITLE's lines, a page's each
	pub titles: [HistoryBookEntry; 5],
	/// 0x2738, HISTORY_RANK's lines (blocks of operator new, or none)
	#[hash(skip)]
	pub ranks: [Option<Vec<u8>>; 8],
	/// 0x2758, the date's year when the book last came, 1 for the year 0
	pub year: i32,
	/// 0x275c, menuPedia.pcx's part, beside the text
	#[hash(skip)]
	pub picture: Held<Sprite>,
	/// 0x2788, the picture's file as last read
	pub picture_path: FixedString<0x104>,
	/// 0x288c, Great Books.txt's as last read
	pub text_path: FixedString<0x104>,
}

impl HistoryBook {
	pub const size: u32 = 0x2990;
	pub const historian_count: u32 = 11;
	pub const title_count: u32 = 5;
	pub const rank_count: u32 = 8;
}

impl WindowClass for HistoryBook {
	const CLASS: ClassId = ClassId::HistoryBook;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		Self {
			game_popup: GamePopup::zeroed(windows, es),
			started: 0,
			pad0: [0; 3],
			historians: Default::default(),
			titles: Default::default(),
			ranks: Default::default(),
			year: 0,
			picture: Held(es.sprites.insert(Sprite::default())),
			picture_path: FixedString::new(),
			text_path: FixedString::new(),
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.game_popup.embedded(out);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.game_popup.dropped(es);
		es.sprites.remove(self.picture.0);
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;

	#[test]
	fn layouts() {
		assert_eq!(HistoryBookEntry::LAYOUT.size, 8);
		assert_eq!(HistoryRank::LAYOUT.size, 8);
		assert_eq!(HistoryBook::LAYOUT.size, HistoryBook::size);
		for (path, at) in [
			("started", 0x26b4),
			("historians", 0x26b8),
			("titles", 0x2710),
			("ranks", 0x2738),
			("year", 0x2758),
			("picture", 0x275c),
			("picture_path", 0x2788),
			("text_path", 0x288c),
		] {
			assert_eq!(
				civ3_base::layout::offset_of(&HistoryBook::LAYOUT, path),
				at,
				"{path}"
			);
		}
	}
}
