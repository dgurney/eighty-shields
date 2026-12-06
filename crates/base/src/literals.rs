//! The original's literals: constant strings, numbers and tables of the
//! image, each with its address.
//!
//! A literal is a `const` of type `Literal<T>`: its value and the address
//! of its bytes in Civ3Conquests.exe or jgl.dll (`symbols`), declared by
//! the address's name:
//!
//! ```
//! civ3_base::string!(pub str_rb = b"rb");
//! civ3_base::literal!(pub diagonal_dx: [i32; 4] = [1, 1, -1, -1]);
//! civ3_base::jgl_string!(str_fatal_error = b"FATAL ERROR");
//! assert_eq!(str_rb.get(), b"rb");
//! assert_eq!(str_rb.address, civ3_base::symbols::globals::str_rb);
//! ```
//!
//! A string's value is its bytes without the NUL that follows them in the
//! image. Where the game keeps a pointer to a literal, it keeps the
//! `Literal` (or its text), and a reference to it hashes as its address,
//! as the original's pointer into the image does (`Reference`).

use std::fmt;

use crate::hash::{Reference, Target};

/// An original literal: its value and its address in the image.
pub struct Literal<T: ?Sized + 'static> {
	pub address: u32,
	pub value: &'static T,
}

/// A string literal: its bytes, without the NUL after them.
pub type Text = Literal<[u8]>;

impl<T: ?Sized> Literal<T> {
	pub const fn new(address: u32, value: &'static T) -> Self {
		Self { address, value }
	}
	pub const fn get(&self) -> &'static T {
		self.value
	}
}

impl<T: ?Sized> Clone for Literal<T> {
	fn clone(&self) -> Self {
		*self
	}
}
impl<T: ?Sized> Copy for Literal<T> {}

impl<T: ?Sized + PartialEq> PartialEq for Literal<T> {
	fn eq(&self, other: &Self) -> bool {
		self.address == other.address && self.value == other.value
	}
}

impl<T: ?Sized + fmt::Debug> fmt::Debug for Literal<T> {
	fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
		write!(f, "Literal({:#010x}, {:?})", self.address, self.value)
	}
}

/// A pointer to a literal is its address in the image.
impl<T: ?Sized> Reference for Literal<T> {
	fn target(&self) -> Target {
		Target::Symbol(self.address)
	}
}

/// A field that keeps a pointer to a literal (a button's sound) is the
/// original's pointer: 4 bytes, never saved.
impl<T: ?Sized> crate::layout::PointerLayout for Literal<T> {}
impl<T: ?Sized> crate::layout::OriginalLayout for Literal<T> {
	const LAYOUT: crate::layout::Layout = crate::layout::POINTER;
}

/// A Civ3Conquests.exe string, by its symbol's name.
#[macro_export]
macro_rules! string {
	($(#[$meta:meta])* $vis:vis $name:ident = $text:expr) => {
		$(#[$meta])*
		#[allow(non_upper_case_globals)]
		$vis const $name: $crate::literals::Text =
			$crate::literals::Literal::new($crate::symbols::globals::$name, $text);
	};
}

/// A Civ3Conquests.exe constant of type `T`, by its symbol's name.
#[macro_export]
macro_rules! literal {
	($(#[$meta:meta])* $vis:vis $name:ident: $t:ty = $value:expr) => {
		$(#[$meta])*
		#[allow(non_upper_case_globals)]
		$vis const $name: $crate::literals::Literal<$t> =
			$crate::literals::Literal::new($crate::symbols::globals::$name, &$value);
	};
}

/// A jgl.dll string, by its symbol's name.
#[macro_export]
macro_rules! jgl_string {
	($(#[$meta:meta])* $vis:vis $name:ident = $text:expr) => {
		$(#[$meta])*
		#[allow(non_upper_case_globals)]
		$vis const $name: $crate::literals::Text =
			$crate::literals::Literal::new($crate::symbols::jgl::$name, $text);
	};
}

/// A jgl.dll constant, by its symbol's name.
#[macro_export]
macro_rules! jgl_literal {
	($(#[$meta:meta])* $vis:vis $name:ident: $t:ty = $value:expr) => {
		$(#[$meta])*
		#[allow(non_upper_case_globals)]
		$vis const $name: $crate::literals::Literal<$t> =
			$crate::literals::Literal::new($crate::symbols::jgl::$name, &$value);
	};
}

/// Civ3Conquests.exe's strings and numbers that several parts of the game
/// read.
pub mod source {
	crate::literal!(pub diagonal_dx: [i32; 4] = [1, 1, -1, -1]);
	crate::literal!(pub diagonal_dy: [i32; 4] = [-1, 1, 1, -1]);
	crate::literal!(pub float_1: f32 = 1.0);
	crate::literal!(pub float_100: f32 = 100.0);
	crate::literal!(pub float_half: f32 = 0.5);
	crate::literal!(pub marketplace_luxury_faces: [i32; 12] = [0, 1, 2, 4, 6, 9, 12, 16, 20, 24, 28, 32]);
	crate::string!(pub str_adding_remark_group = b"Adding remark group #%d - \"%s\"");
	crate::string!(pub str_air_flak_intercepted = b"AIRFLAKINTERCEPTED");
	crate::string!(pub str_air_sam_intercepted = b"AIRSAMINTERCEPTED");
	crate::string!(pub str_backslash = b"\\");
	crate::string!(pub str_blitzlimit = b"BLITZLIMIT");
	crate::string!(pub str_caret = b"^");
	crate::string!(pub str_change_government = b"CHANGE_GOVERNMENT");
	crate::string!(pub str_city_net_update = b"begin city net update...\n");
	crate::string!(pub str_civ3f_bix = b"civ3F.bix");
	crate::string!(pub str_civilopedia_description_box = b"art\\civilopedia\\descbox.pcx");
	crate::string!(pub str_civilopedia_file = b"text\\Civilopedia.txt");
	crate::string!(pub str_close_paren = b")");
	crate::string!(pub str_colon_space = b": ");
	crate::string!(pub str_combatconquer = b"COMBATCONQUER");
	crate::string!(pub str_comma_space = b", ");
	crate::string!(pub str_confirm_diplomacy = b"CONFIRMDIPLOMACY");
	crate::string!(pub str_conquests_biq = b"conquests.biq");
	crate::string!(pub str_dash_dash = b"--");
	crate::string!(pub str_diplo_victory_vote = b"DIPLOVICTORYVOTE");
	crate::string!(pub str_diplo_victory_vote_option = b"DIPLOVICTORYVOTEOPTION");
	crate::string!(pub str_diplo_victory_vote_results = b"DIPLOVICTORYVOTERESULTS");
	crate::string!(pub str_dot = b".");
	crate::string!(pub str_ellipsis = b"...");
	crate::string!(pub str_fourcc_mismatch = b"Fourcc mismatch in readData\n");
	crate::string!(pub str_game_over_man = b"GAMEOVERMAN");
	crate::string!(pub str_gcon_treasury = b"GCON_Treasury");
	crate::string!(pub str_grid_on = b"GridOn");
	crate::string!(pub str_jackal_pcx = b"jackal.pcx");
	crate::string!(pub str_labels_txt = b"Text\\labels.txt");
	crate::string!(pub str_landconquer = b"LANDCONQUER");
	crate::string!(pub str_latest_save = b"Latest Save");
	crate::string!(pub str_link_close = b">");
	crate::string!(pub str_link_equals = b"=");
	crate::string!(pub str_link_open = b"$LINK<");
	crate::string!(pub str_maintshort = b"MAINTSHORT");
	crate::string!(pub str_map_zoom = b"MapZoom");
	crate::string!(pub str_meltdown = b"MELTDOWN");
	crate::string!(pub str_mouseoverleft = b"mouseoverleft");
	crate::string!(pub str_mp_enter_password = b"MP_ENTER_PASSWORD");
	crate::string!(pub str_mp_invalid_password = b"MP_INVALID_PASSWORD");
	crate::string!(pub str_mp_retrieve_password = b"MP_RETRIEVE_PASSWORD");
	crate::string!(pub str_new_government_available = b"NEW_GOVERNMENT_AVAILABLE");
	crate::string!(pub str_newcity = b"NEWCITY");
	crate::string!(pub str_no_diplo_victory = b"NODIPLOVICTORY");
	crate::string!(pub str_no_gold_to_upgrade_all = b"NO_GOLD_TO_UPGRADE_ALL");
	crate::string!(pub str_no_sound = b"NoSound");
	crate::string!(pub str_no_units_to_upgrade_all = b"NO_UNITS_TO_UPGRADE_ALL");
	crate::string!(pub str_noncombatant = b"NONCOMBATANT");
	crate::string!(pub str_none = b"");
	crate::string!(pub str_notamphib = b"NOTAMPHIB");
	crate::string!(pub str_notenoughgold = b"NOTENOUGHGOLD");
	crate::string!(pub str_open_paren = b"(");
	crate::string!(pub str_pcx = b".pcx");
	crate::string!(pub str_pedia_icons = b"text\\PediaIcons.txt");
	crate::string!(pub str_pedia_icons_missing_entry = b"PEDIAICONS_MISSING_ENTRY");
	crate::string!(pub str_period_spaces = b".  ");
	crate::string!(pub str_population_limit = b"POPULATION_LIMIT");
	crate::string!(pub str_rb = b"rb");
	crate::string!(pub str_scroll_speed = b"ScrollSpeed");
	crate::string!(pub str_settlement_founded = b"SETTLEMENT_FOUNDED");
	crate::string!(pub str_slash = b"/");
	crate::string!(pub str_space = b" ");
	crate::string!(pub str_start_loc_error = b"START_LOC_ERROR");
	crate::string!(pub str_two_texts = b"%s %s");
	crate::string!(pub str_unit_promotion_elite = b"UNITPROMOTIONELITE");
	crate::string!(pub str_unit_promotion_regular = b"UNITPROMOTIONREG");
	crate::string!(pub str_unit_promotion_veteran = b"UNITPROMOTIONVET");
	crate::string!(pub str_upgrade_all = b"UPGRADE_ALL");
	crate::string!(pub str_version_txt = b"text\\version.txt");
	crate::string!(pub str_voice_quality = b"Voice Quality");
	crate::string!(pub str_wb = b"wb");
	crate::string!(pub str_we_convert_city = b"WE_CONVERT_CITY");
	crate::string!(pub str_we_convert_city_with_wonder = b"WE_CONVERT_CITY_WITH_WONDER");
	crate::string!(pub str_windows_file_box = b"WindowsFileBox");
	crate::string!(pub str_wonderchange = b"WONDERCHANGE");
	crate::string!(pub str_writing = b"WRITING");
	crate::string!(pub str_zero = b"0");
	crate::literal!(pub version_major: i32 = 1);
	crate::literal!(pub version_minor: i32 = 22);
	crate::literal!(pub version_letter: u8 = 32);
}

/// Civ3Conquests.exe's strings whose addresses the image's string pointer
/// slots hold initially.
pub mod image_strings {
	crate::string!(pub ansi_empty = b"");
	crate::string!(pub str_bic_in_tmp_name_text = b"bic__in_.tmp");
	crate::string!(pub str_bic_out_tmp_name_text = b"bic__out.tmp");
	crate::string!(pub str_labels_file_text = b"text\\Labels.txt");
	crate::string!(pub str_script_file_text = b"text\\script.txt");
}

#[cfg(test)]
mod tests {
	use super::*;
	use crate::symbols::globals;

	#[test]
	fn literals_carry_their_addresses() {
		assert_eq!(source::str_rb.get(), b"rb");
		assert_eq!(source::str_rb.address, globals::str_rb);
		assert_eq!(
			source::str_adding_remark_group.get(),
			b"Adding remark group #%d - \"%s\""
		);
		assert_eq!(*source::diagonal_dx.get(), [1, 1, -1, -1]);
		assert_eq!(source::float_100.get().to_bits(), 0x42c8_0000);
		assert_eq!(*source::version_letter.get(), 32);
		assert_eq!(
			image_strings::str_script_file_text.get(),
			b"text\\script.txt"
		);
		assert_eq!(source::str_none.target(), Target::Symbol(globals::str_none));
		crate::jgl_string!(str_fatal_error = b"FATAL ERROR");
		assert_eq!(
			str_fatal_error.address,
			crate::symbols::jgl::str_fatal_error
		);
	}
}
