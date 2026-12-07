//! The original's addresses: globals, literals and vtables of
//! Civ3Conquests.exe (`globals`) and jgl.dll (`jgl`), the functions stored
//! in callback fields (`functions`), and the proven wait loops (`spins`,
//! `rounds`).

pub mod functions;
pub mod globals;
pub mod jgl;

/// Where the original spins on the clock between ticks of a loop, a wait
/// may take the spin's place only with a token naming a cycle proved to
/// call nothing but the clock and to write no memory (against the
/// original's control-flow graph). A token carries the address of the
/// cycle's first block; only this module makes them.
pub mod spins {
	#[derive(Clone, Copy, Debug, PartialEq, Eq)]
	pub struct Spin(u32);

	impl Spin {
		pub const fn address(self) -> u32 {
			self.0
		}
	}

	/// The proven spins.
	pub struct Proven;

	#[allow(non_upper_case_globals)]
	impl Proven {
		pub const credits_run_tick: Spin = Spin(0x004f_8a96);
	}
}

/// Where the original redraws a screen as fast as it can while nothing
/// changes, a round may be waited out only with a token naming a round
/// proved to write no memory besides call arguments and return addresses,
/// to preserve esp and to carry no register or flag state across rounds.
/// Distinct from `spins::Spin`, so neither wait takes the other's token.
pub mod rounds {
	#[derive(Clone, Copy, Debug, PartialEq, Eq)]
	pub struct Round(u32);

	impl Round {
		pub const fn address(self) -> u32 {
			self.0
		}
	}

	/// The proven rounds.
	pub struct Proven;

	#[allow(non_upper_case_globals)]
	impl Proven {
		pub const rank_view_show_round: Round = Round(0x0058_968b);
		pub const victory_screen_show_round: Round = Round(0x005c_e88b);
	}
}
