//! The game's debug remark groups and their original variadic call sites.
//! Their output and the command line's switches are
//! `crate::game_statics`'s.

use civ3_base::crt::format::Arg;
use civ3_base::literals::Text;

use crate::game_statics::print_group;
use crate::state::GameState;

/// A remark of `group` at `level`, its arguments as the original's
/// variadic call passes them.
pub fn print_remark(
	gs: &mut GameState,
	group: Text,
	level: i32,
	format: Option<&[u8]>,
	args: &[Arg<'_>],
) -> u32 {
	print_group(gs, group, level, format, args)
}
