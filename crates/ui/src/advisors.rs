//! What the advisors say.

pub mod advisor_advice;
pub mod advisor_base;
pub mod advisor_classes;
pub mod advisor_culture;
pub mod advisor_demographics;
pub mod advisor_domestic;
pub mod advisor_espionage;
pub mod advisor_foreign;
pub mod advisor_military;
pub mod advisor_military_draw;
pub mod advisor_military_hit;
pub mod advisor_military_input;
pub mod advisor_military_lists;
pub mod advisor_military_panels;
pub mod advisor_military_rows;
pub mod advisor_science;
pub mod advisor_spaceship;
pub mod advisor_trade;
pub mod advisor_tree;
pub mod advisor_wonders;
pub mod advisors;
pub mod advisors_form;
pub mod advisors_map_view;
#[cfg(test)]
mod save_tests;

use civ3_base::{Fields, FixedString, Vtable};

/// `civ3::AdvisorWords` (vtable advisor_words_vtable, 0x00666aa4; the
/// global advisor_words, 0x0074a810), 0x720 bytes: what the advisors say,
/// as far as their hand-written functions read it. A member of the
/// interface's state, zero until its start-up constructs it.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct AdvisorWords {
	pub vtable: Vtable,
	/// 0x004, the foreign advisor's word on trade with the diplomacy
	/// screen's other party
	pub trade_word: FixedString<0x100>,
	/// 0x104, the foreign advisor's next word's kind on the diplomacy
	/// screen, 0 to 10
	pub kind: i32,
	/// 0x108, each advisor's word
	pub words: [FixedString<0x100>; 6],
	/// 0x708, how many times each advisor has spoken [guess]
	pub said: [i32; 6],
}

impl Default for AdvisorWords {
	fn default() -> Self {
		Self {
			vtable: Vtable::NONE,
			trade_word: FixedString::new(),
			kind: 0,
			words: [FixedString::new(); 6],
			said: [0; 6],
		}
	}
}

impl AdvisorWords {
	pub const size: u32 = 0x720;

	/// The text a word is said into, by its place in the advisors' words.
	pub fn text(&self, at: WordAt) -> &FixedString<0x100> {
		match at {
			WordAt::Word(k) => &self.words[k as usize],
			WordAt::Trade => &self.trade_word,
		}
	}

	pub fn text_mut(&mut self, at: WordAt) -> &mut FixedString<0x100> {
		match at {
			WordAt::Word(k) => &mut self.words[k as usize],
			WordAt::Trade => &mut self.trade_word,
		}
	}
}

/// The text an advisor's word is said into (the original's `char* text`): an
/// advisor's word (`words[k]`, k of 0 to 5) or the foreign advisor's word
/// on trade (`trade_word`).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum WordAt {
	Word(i32),
	Trade,
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;
	use civ3_base::original_offset;

	#[test]
	fn layout() {
		assert_eq!(AdvisorWords::LAYOUT.size, AdvisorWords::size);
		assert_eq!(original_offset!(AdvisorWords, "trade_word"), 0x004);
		assert_eq!(original_offset!(AdvisorWords, "kind"), 0x104);
		assert_eq!(original_offset!(AdvisorWords, "words"), 0x108);
		assert_eq!(original_offset!(AdvisorWords, "said"), 0x708);
	}
}
