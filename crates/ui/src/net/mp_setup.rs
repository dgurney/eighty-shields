//! The network game's setup (`mp_setup`): the game's type and kind, the
//! map's and the rules' choices, the saved game that the host loads, the
//! session's address, the victory conditions and the version, which the host
//! sends whole to every machine (the setup's game message) and the game's
//! start takes (`NetSetupWindow::setup_hotseat_game`). After it, its eight slots as the
//! main menu resets them (`screens::front_end`): each a name (mp_slot_names,
//! 0x104 bytes each) and two words (`NetworkState`'s).
//!
//! The session's lock (mp_lock, 0x00990370), a critical section, has no
//! counterpart: the game's states are passed, never shared between threads, so
//! the section is the call itself.

use civ3_base::{Fields, FixedString};
use civ3_game::biq::world_size::WorldSize;

/// The number of the setup's slots.
pub const SLOTS: u32 = 8;

pub use civ3_game::net::multiplayer::{EMAIL, HOTSEAT, SIMULTANEOUS_MOVES, TURN_BASED, TURNLESS};

// The four setup choices (0x0048ad72). The host checks a tournament
// scenario against five checksums (0x0059aa50). A failed scenario load
// or a cancelled save selection switches back to a new map.
pub const NEW_MAP: i32 = 0;
pub const SCENARIO: i32 = 1;
pub const SAVED_GAME: i32 = 2;
pub const TOURNAMENT: i32 = 3;

/// `civ3::mp_setup::SessionData`, 0x390 bytes.
#[derive(Fields, Clone, Debug, Default)]
pub struct SessionData {
	/// 0x000, mp_game_type, the turn mode or offline game type
	pub game_type: i32,
	/// 0x004, mp_game_kind, a kind (`NEW_MAP`,...)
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
	/// 0x024, size choice with 5 reserved for Random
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
	/// Game::victory_conditions, the gold for capturing a flag unit and the AI's
	/// aggression
	pub victory: [i32; 11],
	/// 0x388
	pub gold_for_capture: i32,
	/// 0x38c
	pub aggression: i32,
}

impl SessionData {
	pub const SIZE: u32 = 0x390;

	pub fn size_index(&self, count: i32) -> i32 {
		// In the original multiplayer setup even Random is clamped to
		// Huge. For extended rules the shared seed lets every peer pick
		// the same preset without consuming a game RNG draw.
		if count == WorldSize::LEGACY_COUNT {
			return self.world_size.clamp(0, count - 1);
		}
		WorldSize::index(self.world_size).map_or_else(
			|| (self.seed % count as u32) as i32,
			|index| index.clamp(0, count - 1),
		)
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;

	#[test]
	fn world_size_choices() {
		let mut setup = SessionData {
			world_size: WorldSize::RANDOM,
			seed: 11,
			..Default::default()
		};
		assert_eq!(setup.size_index(5), 4);
		assert_eq!(setup.size_index(6), 5);
		for i in 0..9 {
			setup.world_size = WorldSize::choice(i);
			assert_ne!(setup.world_size, WorldSize::RANDOM);
			assert_eq!(setup.size_index(9), i);
		}
	}

	#[test]
	fn layouts() {
		assert_eq!(SessionData::LAYOUT.size, SessionData::SIZE);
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
				civ3_base::layout::offset_of(&SessionData::LAYOUT, path),
				at,
				"{path}"
			);
		}
	}
}
