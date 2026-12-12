//! A new game's starting rates (eightyshields.ini's [NewGame]): in a hotseat
//! game, whose people share the computer, so the settings are no one
//! person's, each keeps the game's own rates on its first turn; under a
//! starting government's rate cap, the rates asked for are held to it, and
//! what taxes cannot take within it goes to science, from the first turn.

use std::path::Path;
use std::time::Duration;

use civ3_base::dcl;
use civ3_game_runs::Case;

use crate::expect_in;

const LIMIT: Duration = Duration::from_secs(120);

/// Multiplayer, Hotseat: slot 2 a person named Second, a tiny Pangaea, the
/// other slots closed, Launch, and the administrator's password abc, to
/// India's first turn; then India founds its capital and ends the turn, and
/// the Vikings take theirs. A hash at each first turn.
fn script() -> String {
	let close = |slot: i32, closed: i32| {
		format!("click 665 {slot};wait idle;click 432 {closed};wait idle;")
	};
	let closes: String = [
		(202, 243),
		(237, 278),
		(272, 313),
		(307, 348),
		(342, 383),
		(377, 418),
		(307, 348),
	]
	.into_iter()
	.map(|(slot, closed)| close(slot, closed))
	.collect();
	format!(
		"wait idle;click 287 635;wait idle;click 287 635;wait idle;click 338 269;wait idle;click 669 323;wait idle;\
		 click 665 167;wait idle;click 477 246;wait idle;type Second;wait idle;click 815 313;wait idle;click 642 220;wait idle;\
		 click 307 272;wait idle;click 66 351;wait idle;click 307 317;wait idle;click 60 339;wait idle;click 307 407;wait idle;\
		 click 78 467;wait idle;{closes}click 790 411;wait idle;\
		 type abc;key RETURN;wait idle;key RETURN;wait idle;key RETURN;wait idle;wait 1000;wait idle;hash;\
		 key b;wait idle;key RETURN;wait idle;key RETURN;wait idle;key ESCAPE;wait idle;key shift+RETURN;wait idle;\
		 key SPACE;wait idle;key RETURN;wait idle;key RETURN;wait idle;wait 1000;wait idle;\
		 key RETURN;wait idle;wait 1000;wait idle;hash;quit"
	)
}

#[test]
fn hotseat_keeps_the_games_rates() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.scratch().join("overlay");
	let dumps = case.scratch().join("dumps");
	std::fs::create_dir(&overlay).unwrap();
	std::fs::create_dir(&dumps).unwrap();
	let settings = case.scratch().join("eightyshields.ini");
	std::fs::write(&settings, "[NewGame]\nScience=70\nLuxuries=20\n").unwrap();
	let mut command = case.command();
	command
		.env("CIV3R_OVERLAY", &overlay)
		.env("CIV3R_SETTINGS", &settings)
		.env("CIV3R_VALUE_DUMP", &dumps)
		.env("CIV3R_SCRIPT", script());
	case.run_ok("start_rates", command);
	// India's first turn, then the Vikings'.
	for dump in ["0_values.txt", "1_values.txt"] {
		let values = std::fs::read_to_string(dumps.join(dump)).unwrap();
		expect_in(&values, "\ngame.human_players = 0x6\n");
		for player in [1, 2] {
			expect_in(
				&values,
				&format!(
					"\nplayers[{player}].luxury_rate = 0\nplayers[{player}].science_rate = 5\nplayers[{player}].tax_rate = 5\n"
				),
			);
		}
	}
}

/// The DCL explode's input and output in memory.
struct Memory<'a> {
	input: &'a [u8],
	output: Vec<u8>,
}

impl dcl::Io for Memory<'_> {
	fn read(&mut self, buffer: &mut [u8]) -> u32 {
		let n = buffer.len().min(self.input.len());
		buffer[..n].copy_from_slice(&self.input[..n]);
		self.input = &self.input[n..];
		n as u32
	}
	fn write(&mut self, buffer: &[u8]) {
		self.output.extend_from_slice(buffer);
	}
}

fn dword(rules: &[u8], at: usize) -> usize {
	u32::from_le_bytes(rules[at..at + 4].try_into().unwrap()) as usize
}

/// The install's rules with Despotism's rate cap at `cap` tenths, put over
/// the install's in `overlay`. The editor's Rate Cap is the government
/// record's 32-bit field 24 bytes after its relations (12 bytes for each
/// government); the game reads the file uncompressed as well.
fn despotism_capped(case: &Case, overlay: &Path, cap: u32) {
	let packed = std::fs::read(case.install().join("Conquests/conquests.biq")).unwrap();
	let mut io = Memory {
		input: &packed,
		output: Vec::new(),
	};
	assert_eq!(dcl::explode(&mut io, &mut dcl::ExplodeWork::new()), dcl::OK);
	let mut rules = io.output;
	let section = rules.windows(4).position(|tag| tag == b"GOVT").unwrap();
	let mut record = section + 8;
	for _ in 0..dword(&rules, section + 4) {
		let data = record + 4;
		let name = &rules[data + 24..data + 88];
		if name.starts_with(b"Despotism\0") {
			let at = data + 396 + dword(&rules, data + 392) * 12 + 24;
			assert_eq!(
				dword(&rules, at),
				10,
				"the stock rules cap Despotism at the whole"
			);
			rules[at..at + 4].copy_from_slice(&cap.to_le_bytes());
			let path = overlay.join("Conquests/conquests.biq");
			std::fs::create_dir_all(path.parent().unwrap()).unwrap();
			std::fs::write(path, rules).unwrap();
			return;
		}
		record = data + dword(&rules, record);
	}
	panic!("the rules have no Despotism");
}

/// A Quick Start game, its human player 1 in Despotism, under Despotism's
/// rate cap of 60% with `science` and `luxuries` asked for: the dumps of the
/// first turn and of the second, after the units' turns are skipped.
fn capped_quick_start(science: u32, luxuries: u32) -> Option<[String; 2]> {
	let case = Case::start(LIMIT)?;
	let overlay = case.scratch().join("overlay");
	let dumps = case.scratch().join("dumps");
	std::fs::create_dir(&dumps).unwrap();
	despotism_capped(&case, &overlay, 6);
	let settings = case.scratch().join("eightyshields.ini");
	std::fs::write(
		&settings,
		format!("[NewGame]\nScience={science}\nLuxuries={luxuries}\n"),
	)
	.unwrap();
	let mut command = case.command();
	command
		.env("CIV3R_OVERLAY", &overlay)
		.env("CIV3R_SETTINGS", &settings)
		.env("CIV3R_VALUE_DUMP", &dumps)
		.env(
			"CIV3R_SCRIPT",
			"wait idle;click 219 383;wait idle;click 219 383;wait idle;click 787 257;wait idle;hash;\
			 key SPACE;wait idle;key SPACE;wait idle;key SPACE;wait idle;hash;quit",
		);
	case.run_ok("start_rates", command);
	let dump = |name: &str| std::fs::read_to_string(dumps.join(name)).unwrap();
	let turns = [dump("0_values.txt"), dump("1_values.txt")];
	for (turn, values) in turns.iter().enumerate() {
		expect_in(values, "\ngame.human_players = 0x2\n");
		expect_in(values, &format!("\ngame.turn = {turn}\n"));
		expect_in(values, "\nplayers[1].government = 1\n");
	}
	Some(turns)
}

/// Each turn's rates of player 1, in tenths.
fn expect_rates(turns: &[String; 2], tax: i32, science: i32, luxury: i32) {
	for values in turns {
		expect_in(
			values,
			&format!(
				"\nplayers[1].luxury_rate = {luxury}\nplayers[1].science_rate = {science}\nplayers[1].tax_rate = {tax}\n"
			),
		);
	}
}

/// 80% science held to the cap's 60%, taxes taking the rest.
#[test]
fn science_held_to_the_cap() {
	if let Some(turns) = capped_quick_start(80, 10) {
		expect_rates(&turns, 3, 6, 1);
	}
}

/// 20% science, which would leave taxes 80%: taxes held to the cap's 60%
/// from the first turn, science taking the rest, rather than taxes over the
/// cap for a turn.
#[test]
fn taxes_held_to_the_cap() {
	if let Some(turns) = capped_quick_start(20, 0) {
		expect_rates(&turns, 6, 4, 0);
	}
}
