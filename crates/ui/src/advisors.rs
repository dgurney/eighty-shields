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
pub mod advisor_soren;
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

/// `AdvisorAI` at 0x0074a810 holds the diplomacy message and each advisor's
/// current message. The interface constructs it at startup.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct AdvisorAi {
	pub vtable: Vtable,
	/// The foreign advisor's message for the other party on the diplomacy screen.
	pub diplo_message: FixedString<0x100>,
	/// The diplomacy screen cycles through message categories 0 to 10.
	pub diplo_message_index: i32,
	pub messages: [FixedString<0x100>; 6],
	/// The message index wraps to zero after the advisor's last category.
	pub message_index: [i32; 6],
}

impl Default for AdvisorAi {
	fn default() -> Self {
		Self {
			vtable: Vtable::NONE,
			diplo_message: FixedString::new(),
			diplo_message_index: 0,
			messages: [FixedString::new(); 6],
			message_index: [0; 6],
		}
	}
}

impl AdvisorAi {
	pub const SIZE: u32 = 0x720;

	/// The text a word is said into, by its place in the advisors' words.
	pub fn text(&self, at: AdvisorMessageAt) -> &FixedString<0x100> {
		match at {
			AdvisorMessageAt::Advisor(k) => &self.messages[k as usize],
			AdvisorMessageAt::Diplomacy => &self.diplo_message,
		}
	}

	pub fn text_mut(&mut self, at: AdvisorMessageAt) -> &mut FixedString<0x100> {
		match at {
			AdvisorMessageAt::Advisor(k) => &mut self.messages[k as usize],
			AdvisorMessageAt::Diplomacy => &mut self.diplo_message,
		}
	}
}

/// The text an advisor's word is said into (the original's `char* text`): an
/// advisor's word (`words[k]`, k of 0 to 5) or the foreign advisor's word
/// on trade (`diplo_message`).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum AdvisorMessageAt {
	Advisor(i32),
	Diplomacy,
}
