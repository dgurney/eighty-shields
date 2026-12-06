//! The network game's setup (`mp_setup`): the game's type and kind, the
//! map's and the rules' choices, the saved game that the host loads, the
//! session's address, the victory conditions and the version, which the host
//! sends whole to every machine (the setup's game message) and the game's
//! start takes (`MpSession::start_game`). After it, its eight slots as the
//! main menu resets them (`screens::front_end`): each a name (mp_slot_names,
//! 0x104 bytes each) and two words (`NetworkState`'s).
//!
//! The session's lock (mp_lock, 0x00990370), a critical section, has no
//! counterpart: the game's states are passed, never shared between threads, so
//! the section is the call itself.

use civ3_base::{Fields, FixedString};

/// The number of the setup's slots.
pub const slots: u32 = 8;

// The game's type (mp_game_type): the main menu's hotseat and e-mail games;
// the others are the lobby's.
pub const hotseat: i32 = 3;
pub const email: i32 = 4;

// What the game starts from (`game_kind`, mp_game_kind): a new map, a
// scenario of the host's, a saved game, or a scenario that the host checks
// as one of the tournament's (scenario_file_is_tournament, 0x0059aa50)
// [guess: from LOAD_TOURNAMENT_ERROR]. It is the game mode picker's choice
// (0x00484ea5), whose choices are these four (0x0048ad72 to 0x0048add4, the
// labels 0x198 to 0x1a4 that the screen draws for it, 0x00488d6c), and new
// map where the scenario's load fails (0x00485109) or the saved game's
// choice is cancelled (0x0048570c).
pub const new_map: i32 = 0;
pub const scenario: i32 = 1;
pub const saved_game: i32 = 2;
pub const tournament: i32 = 3;

/// `civ3::mp_setup::MpSetup`, 0x390 bytes.
#[derive(Fields, Clone, Debug, Default)]
pub struct MpSetup {
	/// 0x000, mp_game_type, a type (`hotseat`, `email`,...)
	pub game_type: i32,
	/// 0x004, mp_game_kind, a kind (`new_map`,...)
	pub game_kind: i32,
	/// 0x008, the rules' kind that the session's description gives its
	/// game (MpGame::rules, 0x0048f9a5): the lobby's run clears it
	/// (0x0047f42d), the staging screen's handler sets it (0x004850e9,
	/// 0x004850f4)
	pub game_rules: i32,
	/// 0x00c, the new map's choices, which the game's start clamps into the
	/// map's world characteristics (0x0048e1cb to 0x0048e31b): its climate,
	/// barbarians, landmass, water, temperature, age and size (a WSIZ
	/// record); and the random state the map is generated from and that the
	/// resynchronisation's saved game gives the game's generator. 0 to 3
	pub aridity: i32,
	/// 0x010, -1 to 4
	pub barbarians: i32,
	/// 0x014, 0 to 3
	pub landmass: i32,
	/// 0x018, 0 to 4; 4 for a tournament (0x0048bba0)
	pub ocean_coverage: i32,
	/// 0x01c, 0 to 3
	pub temperature: i32,
	/// 0x020, 0 to 3
	pub age: i32,
	/// 0x024, 0 to 4
	pub world_size: i32,
	/// 0x028
	pub seed: u32,
	/// 0x02c, the rules' file, conquests.biq from the reset (0x00484942)
	pub rules_file: FixedString<0x104>,
	/// 0x130, mp_load_path: the saved game the host loads, of at most 0xff
	/// characters, as the setup's next field follows it
	pub load_path: FixedString<0x100>,
	/// 0x230, the game's flags (Game::flags) at its start
	pub rules: u32,
	/// 0x234, mp_turn_timer: the staging screen's choice of Slow, Normal,
	/// Fast or None (0x0048ac72), None kept as -1
	pub turn_timer: i32,
	/// 0x238, mp_machine_count, the machines in the session, the host's
	/// among them
	pub machine_count: i32,
	/// 0x23c, mp_session_address, of at most 0xff characters too (the
	/// session's description copies 0x103 of them, 0x0048f981, which can
	/// take the difficulty's bytes after them)
	pub session_address: FixedString<0x100>,
	/// 0x33c, a DIFF record
	pub difficulty: i32,
	/// 0x340, 0 for the game's own, 540
	pub turn_limit: i32,
	/// 0x344, 0 for the game's own, 50000
	pub victory_points: i32,
	/// 0x348, in minutes, 0 for none
	pub time_limit: i32,
	/// 0x34c, Game::ai_patrol at the countdown's end (0x0048bc5b)
	pub ai_patrol: u32,
	/// 0x350, the host's version (version_major and the others, which
	/// mp_send_game_setup writes), which a machine's setup message is
	/// checked against (0x00490831): its major and minor numbers, and its
	/// letter
	pub version_major: i32,
	/// 0x354
	pub version_minor: i32,
	/// 0x358
	pub version_letter: u8,
	pub pad1: [u8; 0x35c - 0x359],
	/// 0x35c, the GAME record's victory conditions (from 0x009c4150,
	/// 0x00493f7c), each 0 for the game's own (the start's defaults), into
	/// Game::unknown_340, the gold for capturing a flag unit and the AI's
	/// aggression
	pub victory: [i32; 11],
	/// 0x388
	pub gold_for_capture: i32,
	/// 0x38c
	pub aggression: i32,
}

impl MpSetup {
	pub const size: u32 = 0x390;
}

/// A member that `spill_text` lays a text over: a field's bytes, or padding
/// that nothing reads, which it passes over without writing.
pub enum Spill<'a> {
	Bytes(&'a mut [u8]),
	Skip(usize),
}

/// strcpy of `text` into the first of `fields` that runs past it: its bytes
/// and NUL laid over the fields in order, the members that follow the
/// first in its layout. A text past the last field ends the game.
pub fn spill_text(text: &[u8], fields: &mut [Spill<'_>]) {
	let mut at = 0usize;
	for field in fields.iter_mut() {
		match field {
			Spill::Skip(bytes) => at = (at + *bytes).min(text.len() + 1),
			Spill::Bytes(to) => {
				for byte in to.iter_mut() {
					if at > text.len() {
						break;
					}
					*byte = text.get(at).copied().unwrap_or(0);
					at += 1;
				}
			}
		}
	}
	if at <= text.len() {
		civ3_core::log::fatal(format_args!(
			"{} bytes of text past the fields after it",
			text.len() + 1 - at
		));
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;

	#[test]
	fn layouts() {
		assert_eq!(MpSetup::LAYOUT.size, MpSetup::size);
		for (path, at) in [
			("game_kind", 0x004),
			("aridity", 0x00c),
			("world_size", 0x024),
			("seed", 0x028),
			("rules_file", 0x02c),
			("load_path", 0x130),
			("rules", 0x230),
			("turn_timer", 0x234),
			("machine_count", 0x238),
			("session_address", 0x23c),
			("difficulty", 0x33c),
			("turn_limit", 0x340),
			("time_limit", 0x348),
			("ai_patrol", 0x34c),
			("version_major", 0x350),
			("version_letter", 0x358),
			("victory", 0x35c),
			("gold_for_capture", 0x388),
			("aggression", 0x38c),
		] {
			assert_eq!(
				civ3_base::layout::offset_of(&MpSetup::LAYOUT, path),
				at,
				"{path}"
			);
		}
	}

	#[test]
	fn a_text_spills_into_the_fields_after_it() {
		let (mut a, mut b) = ([0xffu8; 4], [0xffu8; 4]);
		spill_text(b"abcdef", &mut [Spill::Bytes(&mut a), Spill::Bytes(&mut b)]);
		assert_eq!(&a, b"abcd");
		assert_eq!(&b, b"ef\0\xff");
		let (mut a, mut b) = ([0xffu8; 2], [0xffu8; 4]);
		spill_text(
			b"abcd",
			&mut [Spill::Bytes(&mut a), Spill::Skip(1), Spill::Bytes(&mut b)],
		);
		assert_eq!(&a, b"ab");
		assert_eq!(&b, b"d\0\xff\xff");
	}
}
