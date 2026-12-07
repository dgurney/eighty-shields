//! The original's literals: constant strings, numbers and tables of the
//! image, each with its address.
//!
//! A literal is a `const` of type `Literal<T>`: its value and the address
//! of its bytes in Civ3Conquests.exe or jgl.dll (`symbols`), declared by
//! the address's name:
//!
//! ```
//! civ3_base::string!(pub STR_RB = b"rb");
//! civ3_base::literal!(pub DIAGONAL_DX: [i32; 4] = [1, 1, -1, -1]);
//! civ3_base::jgl_string!(STR_FATAL_ERROR = b"FATAL ERROR");
//! assert_eq!(STR_RB.get(), b"rb");
//! assert_eq!(STR_RB.address, civ3_base::symbols::globals::STR_RB);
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
		$vis const $name: $crate::literals::Text =
			$crate::literals::Literal::new($crate::symbols::globals::$name, $text);
	};
}

/// A Civ3Conquests.exe constant of type `T`, by its symbol's name.
#[macro_export]
macro_rules! literal {
	($(#[$meta:meta])* $vis:vis $name:ident: $t:ty = $value:expr) => {
		$(#[$meta])*
		$vis const $name: $crate::literals::Literal<$t> =
			$crate::literals::Literal::new($crate::symbols::globals::$name, &$value);
	};
}

/// A jgl.dll string, by its symbol's name.
#[macro_export]
macro_rules! jgl_string {
	($(#[$meta:meta])* $vis:vis $name:ident = $text:expr) => {
		$(#[$meta])*
		$vis const $name: $crate::literals::Text =
			$crate::literals::Literal::new($crate::symbols::jgl::$name, $text);
	};
}

/// A jgl.dll constant, by its symbol's name.
#[macro_export]
macro_rules! jgl_literal {
	($(#[$meta:meta])* $vis:vis $name:ident: $t:ty = $value:expr) => {
		$(#[$meta])*
		$vis const $name: $crate::literals::Literal<$t> =
			$crate::literals::Literal::new($crate::symbols::jgl::$name, &$value);
	};
}

/// Civ3Conquests.exe's strings and numbers that several parts of the game
/// read.
pub mod source {
	crate::literal!(pub DIAGONAL_DX: [i32; 4] = [1, 1, -1, -1]);
	crate::literal!(pub DIAGONAL_DY: [i32; 4] = [-1, 1, 1, -1]);
	pub const FLOAT_1: f32 = 1.0;
	pub const FLOAT_100: f32 = 100.0;
	pub const FLOAT_HALF: f32 = 0.5;
	pub const MARKETPLACE_LUXURY_FACES: [i32; 12] = [0, 1, 2, 4, 6, 9, 12, 16, 20, 24, 28, 32];
	pub const STR_ADDING_REMARK_GROUP: &[u8] = b"Adding remark group #%d - \"%s\"";
	pub const STR_AIR_FLAK_INTERCEPTED: &[u8] = b"AIRFLAKINTERCEPTED";
	pub const STR_AIR_SAM_INTERCEPTED: &[u8] = b"AIRSAMINTERCEPTED";
	pub const STR_BACKSLASH: &[u8] = b"\\";
	pub const STR_BLITZLIMIT: &[u8] = b"BLITZLIMIT";
	pub const STR_CARET: &[u8] = b"^";
	pub const STR_CHANGE_GOVERNMENT: &[u8] = b"CHANGE_GOVERNMENT";
	pub const STR_CITY_NET_UPDATE: &[u8] = b"begin city net update...\n";
	pub const STR_CIV3F_BIX: &[u8] = b"civ3F.bix";
	pub const STR_CIVILOPEDIA_DESCRIPTION_BOX: &[u8] = b"art\\civilopedia\\descbox.pcx";
	pub const STR_CIVILOPEDIA_FILE: &[u8] = b"text\\Civilopedia.txt";
	crate::string!(pub STR_CLOSE_PAREN = b")");
	pub const STR_COLON_SPACE: &[u8] = b": ";
	pub const STR_COMBATCONQUER: &[u8] = b"COMBATCONQUER";
	pub const STR_COMMA_SPACE: &[u8] = b", ";
	pub const STR_CONFIRM_DIPLOMACY: &[u8] = b"CONFIRMDIPLOMACY";
	pub const STR_CONQUESTS_BIQ: &[u8] = b"conquests.biq";
	pub const STR_DASH_DASH: &[u8] = b"--";
	pub const STR_DIPLO_VICTORY_VOTE: &[u8] = b"DIPLOVICTORYVOTE";
	pub const STR_DIPLO_VICTORY_VOTE_OPTION: &[u8] = b"DIPLOVICTORYVOTEOPTION";
	pub const STR_DIPLO_VICTORY_VOTE_RESULTS: &[u8] = b"DIPLOVICTORYVOTERESULTS";
	crate::string!(pub STR_DOT = b".");
	pub const STR_ELLIPSIS: &[u8] = b"...";
	pub const STR_FOURCC_MISMATCH: &[u8] = b"Fourcc mismatch in readData\n";
	pub const STR_GAME_OVER_MAN: &[u8] = b"GAMEOVERMAN";
	pub const STR_GCON_TREASURY: &[u8] = b"GCON_Treasury";
	pub const STR_GRID_ON: &[u8] = b"GridOn";
	pub const STR_JACKAL_PCX: &[u8] = b"jackal.pcx";
	pub const STR_LABELS_TXT: &[u8] = b"Text\\labels.txt";
	pub const STR_LANDCONQUER: &[u8] = b"LANDCONQUER";
	pub const STR_LATEST_SAVE: &[u8] = b"Latest Save";
	pub const STR_LINK_CLOSE: &[u8] = b">";
	pub const STR_LINK_EQUALS: &[u8] = b"=";
	pub const STR_LINK_OPEN: &[u8] = b"$LINK<";
	pub const STR_MAINTSHORT: &[u8] = b"MAINTSHORT";
	pub const STR_MAP_ZOOM: &[u8] = b"MapZoom";
	pub const STR_MELTDOWN: &[u8] = b"MELTDOWN";
	crate::string!(pub STR_MOUSEOVERLEFT = b"mouseoverleft");
	pub const STR_MP_ENTER_PASSWORD: &[u8] = b"MP_ENTER_PASSWORD";
	pub const STR_MP_INVALID_PASSWORD: &[u8] = b"MP_INVALID_PASSWORD";
	pub const STR_MP_RETRIEVE_PASSWORD: &[u8] = b"MP_RETRIEVE_PASSWORD";
	pub const STR_NEW_GOVERNMENT_AVAILABLE: &[u8] = b"NEW_GOVERNMENT_AVAILABLE";
	pub const STR_NEWCITY: &[u8] = b"NEWCITY";
	pub const STR_NO_DIPLO_VICTORY: &[u8] = b"NODIPLOVICTORY";
	pub const STR_NO_GOLD_TO_UPGRADE_ALL: &[u8] = b"NO_GOLD_TO_UPGRADE_ALL";
	pub const STR_NO_SOUND: &[u8] = b"NoSound";
	pub const STR_NO_UNITS_TO_UPGRADE_ALL: &[u8] = b"NO_UNITS_TO_UPGRADE_ALL";
	pub const STR_NONCOMBATANT: &[u8] = b"NONCOMBATANT";
	pub const STR_NONE: &[u8] = b"";
	pub const STR_NOTAMPHIB: &[u8] = b"NOTAMPHIB";
	pub const STR_NOTENOUGHGOLD: &[u8] = b"NOTENOUGHGOLD";
	crate::string!(pub STR_OPEN_PAREN = b"(");
	pub const STR_PCX: &[u8] = b".pcx";
	pub const STR_PEDIA_ICONS: &[u8] = b"text\\PediaIcons.txt";
	pub const STR_PEDIA_ICONS_MISSING_ENTRY: &[u8] = b"PEDIAICONS_MISSING_ENTRY";
	pub const STR_PERIOD_SPACES: &[u8] = b".  ";
	pub const STR_POPULATION_LIMIT: &[u8] = b"POPULATION_LIMIT";
	crate::string!(pub STR_RB = b"rb");
	pub const STR_SCROLL_SPEED: &[u8] = b"ScrollSpeed";
	pub const STR_SETTLEMENT_FOUNDED: &[u8] = b"SETTLEMENT_FOUNDED";
	crate::string!(pub STR_SLASH = b"/");
	crate::string!(pub STR_SPACE = b" ");
	pub const STR_START_LOC_ERROR: &[u8] = b"START_LOC_ERROR";
	pub const STR_TWO_TEXTS: &[u8] = b"%s %s";
	pub const STR_UNIT_PROMOTION_ELITE: &[u8] = b"UNITPROMOTIONELITE";
	pub const STR_UNIT_PROMOTION_REGULAR: &[u8] = b"UNITPROMOTIONREG";
	pub const STR_UNIT_PROMOTION_VETERAN: &[u8] = b"UNITPROMOTIONVET";
	pub const STR_UPGRADE_ALL: &[u8] = b"UPGRADE_ALL";
	pub const STR_VERSION_TXT: &[u8] = b"text\\version.txt";
	pub const STR_VOICE_QUALITY: &[u8] = b"Voice Quality";
	pub const STR_WB: &[u8] = b"wb";
	pub const STR_WE_CONVERT_CITY: &[u8] = b"WE_CONVERT_CITY";
	pub const STR_WE_CONVERT_CITY_WITH_WONDER: &[u8] = b"WE_CONVERT_CITY_WITH_WONDER";
	pub const STR_WINDOWS_FILE_BOX: &[u8] = b"WindowsFileBox";
	pub const STR_WONDERCHANGE: &[u8] = b"WONDERCHANGE";
	pub const STR_WRITING: &[u8] = b"WRITING";
	crate::string!(pub STR_ZERO = b"0");
	crate::literal!(pub VERSION_MAJOR: i32 = 1);
	pub const VERSION_MINOR: i32 = 22;
	crate::literal!(pub VERSION_LETTER: u8 = 32);
}

/// Civ3Conquests.exe's strings whose addresses the image's string pointer
/// slots hold initially.
pub mod image_strings {
	crate::string!(pub ANSI_EMPTY = b"");
	crate::string!(pub STR_BIC_IN_TMP_NAME_TEXT = b"bic__in_.tmp");
	crate::string!(pub STR_BIC_OUT_TMP_NAME_TEXT = b"bic__out.tmp");
	crate::string!(pub STR_LABELS_FILE_TEXT = b"text\\Labels.txt");
	crate::string!(pub STR_SCRIPT_FILE_TEXT = b"text\\script.txt");
}
