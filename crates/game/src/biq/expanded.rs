//! XCIV precedes RACE in expanded rules. The original PRTO and saved GAME
//! words still hold IDs 0..31. Keeping their upper halves here leaves the
//! original layouts intact, including when a save embeds its scenario.

use civ3_base::crt::CrtFile;
use civ3_base::fourcc;
use civ3_base::x86::bit;

use crate::biq::civilization::GameRace;
use crate::biq::reader::{RecordReader, read_header};
use crate::biq::writer::RecordWriter;
use crate::scenario::Scenario;
use crate::state::{GameState, scenario};

pub(crate) const TAG: u32 = fourcc(b"XCIV");
// Older loaders skip unknown sections. Stop them at VER# before they can
// truncate RACE and use the wrong civilization for a player.
pub(crate) const BIQ_VERSION: (u32, u32) = (13, 0);
const VERSION: u32 = 1;

pub(crate) struct ExpandedCivs {
	pub in_play: u32,
	pub unit_masks: Vec<u32>,
	icons: Vec<u8>,
}

impl ExpandedCivs {
	pub fn read(file: &mut CrtFile, rules: &Scenario) -> Option<Self> {
		if read_header(file) != 1 {
			return None;
		}
		let mut reader = RecordReader::new(file, 0);
		reader.read_length();
		let (mut version, mut in_play, mut count) = (0u32, 0u32, 0i32);
		if reader.left() > rules.biq_size
			|| !reader.field_of(&mut version)
			|| version != VERSION
			|| !reader.field_of(&mut in_play)
			|| !reader.field_of(&mut count)
			|| count != rules.unit_type_count
			|| count < 0
			|| count as u32 > reader.left() / 4
		{
			return None;
		}
		let mut unit_masks = vec![0; count as usize];
		reader.items(&mut unit_masks);
		let mut icons = vec![0; reader.left() as usize];
		reader.field(&mut icons);
		(reader.left() == 0).then_some(Self {
			in_play,
			unit_masks,
			icons,
		})
	}

	pub fn write(&self, file: &mut CrtFile) {
		let mut writer = RecordWriter::new(file);
		writer.one_field(&VERSION);
		writer.one_field(&self.in_play);
		writer.one_field(&(self.unit_masks.len() as i32));
		writer.items(&self.unit_masks);
		writer.field(&self.icons);
		writer.finish();
	}
}

impl GameState {
	/// The setup screens also mark the random choice (the roster length).
	/// It has no bit in a full expanded roster.
	pub fn civ_bit(&self, civ: i32) -> u64 {
		if self.expanded_civs.is_some() {
			1u64.checked_shl(civ as u32).unwrap_or(0)
		} else {
			u64::from(bit(civ))
		}
	}

	pub fn unit_available_to(&self, unit: i32, civ: i32) -> bool {
		let mask = if civ >= GameRace::LEGACY_LIMIT
			&& let Some(extra) = &self.expanded_civs
		{
			extra.unit_masks[unit as usize]
		} else {
			scenario::unit_type(self, unit).available_to
		};
		mask & bit(civ) != 0
	}

	pub(crate) fn civ_in_play(&self, civ: i32) -> u32 {
		let mask = if civ >= GameRace::LEGACY_LIMIT
			&& let Some(extra) = &self.expanded_civs
		{
			extra.in_play
		} else {
			self.game.active_races
		};
		mask & bit(civ)
	}

	pub fn set_civ_in_play(&mut self, civ: i32, active: bool) {
		let mask = if civ >= GameRace::LEGACY_LIMIT
			&& let Some(extra) = &mut self.expanded_civs
		{
			&mut extra.in_play
		} else {
			&mut self.game.active_races
		};
		if active {
			*mask |= bit(civ);
		} else {
			*mask &= !bit(civ);
		}
	}

	/// A missing PediaIcons entry can be supplied by the scenario itself.
	/// The install's index is shared by all scenarios and stays untouched.
	pub fn extra_icon(&self, key: &[u8], line: usize) -> Option<&[u8]> {
		let mut lines = self
			.expanded_civs
			.as_ref()?
			.icons
			.split(|&b| b == b'\n')
			.map(<[u8]>::trim_ascii);
		lines.find(|s| {
			s.strip_prefix(b"#")
				.is_some_and(|k| k.eq_ignore_ascii_case(key))
		})?;
		lines.take_while(|s| !s.starts_with(b"#")).nth(line)
	}
}
