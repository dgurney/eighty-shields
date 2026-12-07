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
	#[allow(non_upper_case_globals)]
	pub const float_1: f32 = 1.0;
	#[allow(non_upper_case_globals)]
	pub const float_100: f32 = 100.0;
	#[allow(non_upper_case_globals)]
	pub const float_half: f32 = 0.5;
	#[allow(non_upper_case_globals)]
	pub const marketplace_luxury_faces: [i32; 12] = [0, 1, 2, 4, 6, 9, 12, 16, 20, 24, 28, 32];
	#[allow(non_upper_case_globals)]
	pub const str_adding_remark_group: &[u8] = b"Adding remark group #%d - \"%s\"";
	#[allow(non_upper_case_globals)]
	pub const str_air_flak_intercepted: &[u8] = b"AIRFLAKINTERCEPTED";
	#[allow(non_upper_case_globals)]
	pub const str_air_sam_intercepted: &[u8] = b"AIRSAMINTERCEPTED";
	#[allow(non_upper_case_globals)]
	pub const str_backslash: &[u8] = b"\\";
	#[allow(non_upper_case_globals)]
	pub const str_blitzlimit: &[u8] = b"BLITZLIMIT";
	#[allow(non_upper_case_globals)]
	pub const str_caret: &[u8] = b"^";
	#[allow(non_upper_case_globals)]
	pub const str_change_government: &[u8] = b"CHANGE_GOVERNMENT";
	#[allow(non_upper_case_globals)]
	pub const str_city_net_update: &[u8] = b"begin city net update...\n";
	#[allow(non_upper_case_globals)]
	pub const str_civ3f_bix: &[u8] = b"civ3F.bix";
	#[allow(non_upper_case_globals)]
	pub const str_civilopedia_description_box: &[u8] = b"art\\civilopedia\\descbox.pcx";
	#[allow(non_upper_case_globals)]
	pub const str_civilopedia_file: &[u8] = b"text\\Civilopedia.txt";
	crate::string!(pub str_close_paren = b")");
	#[allow(non_upper_case_globals)]
	pub const str_colon_space: &[u8] = b": ";
	#[allow(non_upper_case_globals)]
	pub const str_combatconquer: &[u8] = b"COMBATCONQUER";
	#[allow(non_upper_case_globals)]
	pub const str_comma_space: &[u8] = b", ";
	#[allow(non_upper_case_globals)]
	pub const str_confirm_diplomacy: &[u8] = b"CONFIRMDIPLOMACY";
	#[allow(non_upper_case_globals)]
	pub const str_conquests_biq: &[u8] = b"conquests.biq";
	#[allow(non_upper_case_globals)]
	pub const str_dash_dash: &[u8] = b"--";
	#[allow(non_upper_case_globals)]
	pub const str_diplo_victory_vote: &[u8] = b"DIPLOVICTORYVOTE";
	#[allow(non_upper_case_globals)]
	pub const str_diplo_victory_vote_option: &[u8] = b"DIPLOVICTORYVOTEOPTION";
	#[allow(non_upper_case_globals)]
	pub const str_diplo_victory_vote_results: &[u8] = b"DIPLOVICTORYVOTERESULTS";
	crate::string!(pub str_dot = b".");
	#[allow(non_upper_case_globals)]
	pub const str_ellipsis: &[u8] = b"...";
	#[allow(non_upper_case_globals)]
	pub const str_fourcc_mismatch: &[u8] = b"Fourcc mismatch in readData\n";
	#[allow(non_upper_case_globals)]
	pub const str_game_over_man: &[u8] = b"GAMEOVERMAN";
	#[allow(non_upper_case_globals)]
	pub const str_gcon_treasury: &[u8] = b"GCON_Treasury";
	#[allow(non_upper_case_globals)]
	pub const str_grid_on: &[u8] = b"GridOn";
	#[allow(non_upper_case_globals)]
	pub const str_jackal_pcx: &[u8] = b"jackal.pcx";
	#[allow(non_upper_case_globals)]
	pub const str_labels_txt: &[u8] = b"Text\\labels.txt";
	#[allow(non_upper_case_globals)]
	pub const str_landconquer: &[u8] = b"LANDCONQUER";
	#[allow(non_upper_case_globals)]
	pub const str_latest_save: &[u8] = b"Latest Save";
	#[allow(non_upper_case_globals)]
	pub const str_link_close: &[u8] = b">";
	#[allow(non_upper_case_globals)]
	pub const str_link_equals: &[u8] = b"=";
	#[allow(non_upper_case_globals)]
	pub const str_link_open: &[u8] = b"$LINK<";
	#[allow(non_upper_case_globals)]
	pub const str_maintshort: &[u8] = b"MAINTSHORT";
	#[allow(non_upper_case_globals)]
	pub const str_map_zoom: &[u8] = b"MapZoom";
	#[allow(non_upper_case_globals)]
	pub const str_meltdown: &[u8] = b"MELTDOWN";
	crate::string!(pub str_mouseoverleft = b"mouseoverleft");
	#[allow(non_upper_case_globals)]
	pub const str_mp_enter_password: &[u8] = b"MP_ENTER_PASSWORD";
	#[allow(non_upper_case_globals)]
	pub const str_mp_invalid_password: &[u8] = b"MP_INVALID_PASSWORD";
	#[allow(non_upper_case_globals)]
	pub const str_mp_retrieve_password: &[u8] = b"MP_RETRIEVE_PASSWORD";
	#[allow(non_upper_case_globals)]
	pub const str_new_government_available: &[u8] = b"NEW_GOVERNMENT_AVAILABLE";
	#[allow(non_upper_case_globals)]
	pub const str_newcity: &[u8] = b"NEWCITY";
	#[allow(non_upper_case_globals)]
	pub const str_no_diplo_victory: &[u8] = b"NODIPLOVICTORY";
	#[allow(non_upper_case_globals)]
	pub const str_no_gold_to_upgrade_all: &[u8] = b"NO_GOLD_TO_UPGRADE_ALL";
	#[allow(non_upper_case_globals)]
	pub const str_no_sound: &[u8] = b"NoSound";
	#[allow(non_upper_case_globals)]
	pub const str_no_units_to_upgrade_all: &[u8] = b"NO_UNITS_TO_UPGRADE_ALL";
	#[allow(non_upper_case_globals)]
	pub const str_noncombatant: &[u8] = b"NONCOMBATANT";
	#[allow(non_upper_case_globals)]
	pub const str_none: &[u8] = b"";
	#[allow(non_upper_case_globals)]
	pub const str_notamphib: &[u8] = b"NOTAMPHIB";
	#[allow(non_upper_case_globals)]
	pub const str_notenoughgold: &[u8] = b"NOTENOUGHGOLD";
	crate::string!(pub str_open_paren = b"(");
	#[allow(non_upper_case_globals)]
	pub const str_pcx: &[u8] = b".pcx";
	#[allow(non_upper_case_globals)]
	pub const str_pedia_icons: &[u8] = b"text\\PediaIcons.txt";
	#[allow(non_upper_case_globals)]
	pub const str_pedia_icons_missing_entry: &[u8] = b"PEDIAICONS_MISSING_ENTRY";
	#[allow(non_upper_case_globals)]
	pub const str_period_spaces: &[u8] = b".  ";
	#[allow(non_upper_case_globals)]
	pub const str_population_limit: &[u8] = b"POPULATION_LIMIT";
	crate::string!(pub str_rb = b"rb");
	#[allow(non_upper_case_globals)]
	pub const str_scroll_speed: &[u8] = b"ScrollSpeed";
	#[allow(non_upper_case_globals)]
	pub const str_settlement_founded: &[u8] = b"SETTLEMENT_FOUNDED";
	crate::string!(pub str_slash = b"/");
	crate::string!(pub str_space = b" ");
	#[allow(non_upper_case_globals)]
	pub const str_start_loc_error: &[u8] = b"START_LOC_ERROR";
	#[allow(non_upper_case_globals)]
	pub const str_two_texts: &[u8] = b"%s %s";
	#[allow(non_upper_case_globals)]
	pub const str_unit_promotion_elite: &[u8] = b"UNITPROMOTIONELITE";
	#[allow(non_upper_case_globals)]
	pub const str_unit_promotion_regular: &[u8] = b"UNITPROMOTIONREG";
	#[allow(non_upper_case_globals)]
	pub const str_unit_promotion_veteran: &[u8] = b"UNITPROMOTIONVET";
	#[allow(non_upper_case_globals)]
	pub const str_upgrade_all: &[u8] = b"UPGRADE_ALL";
	#[allow(non_upper_case_globals)]
	pub const str_version_txt: &[u8] = b"text\\version.txt";
	#[allow(non_upper_case_globals)]
	pub const str_voice_quality: &[u8] = b"Voice Quality";
	#[allow(non_upper_case_globals)]
	pub const str_wb: &[u8] = b"wb";
	#[allow(non_upper_case_globals)]
	pub const str_we_convert_city: &[u8] = b"WE_CONVERT_CITY";
	#[allow(non_upper_case_globals)]
	pub const str_we_convert_city_with_wonder: &[u8] = b"WE_CONVERT_CITY_WITH_WONDER";
	#[allow(non_upper_case_globals)]
	pub const str_windows_file_box: &[u8] = b"WindowsFileBox";
	#[allow(non_upper_case_globals)]
	pub const str_wonderchange: &[u8] = b"WONDERCHANGE";
	#[allow(non_upper_case_globals)]
	pub const str_writing: &[u8] = b"WRITING";
	crate::string!(pub str_zero = b"0");
	crate::literal!(pub version_major: i32 = 1);
	#[allow(non_upper_case_globals)]
	pub const version_minor: i32 = 22;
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
