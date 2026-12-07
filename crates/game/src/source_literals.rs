//! Civ3Conquests.exe's literals that more than one file of the game reads,
//! each by its address.

pub const STR_ANY_EXTENSION: &[u8] = b"*.";
pub const STR_BOMB_FAILED: &[u8] = b"BOMBFAILED";
pub const STR_BOMBARD_FAILED: &[u8] = b"BOMBARDFAILED";
pub const STR_BUILDING_TRADE_NETWORK: &[u8] = b"Building trade network...\n";
pub const STR_CTZN: &[u8] = b"Ctzn";
pub const STR_FACILITY_DESTROYED: &[u8] = b"FACDESTROYED";
pub const STR_GMRC: &[u8] = b"GMRC";
pub const STR_LATEST_SCENARIO: &[u8] = b"Latest Scenario";
pub const STR_NEWLINE: &[u8] = b"\n";
pub const STR_NOALLIANCE_AGGRESSION: &[u8] = b"NOALLIANCE_AGGRESSION";
pub const STR_PEDIA_SEPARATOR: &[u8] = b"_";
pub const STR_RESISTANCEENDS: &[u8] = b"RESISTANCEENDS";
pub const STR_SUMMARY_GOLDEN_AGE: &[u8] = b"SUMMARY_GOLDEN_AGE";
pub const STR_THEIR_BOMB_FAILED: &[u8] = b"THEIRBOMBFAILED";
pub const STR_THEIR_BOMBARD_FAILED: &[u8] = b"THEIRBOMBARDFAILED";
pub const STR_TILE: &[u8] = b"Tile";
pub const STR_UNIT_ICON_SCIENTIFIC: &[u8] = b"_SCI";
pub const STR_VLOC: &[u8] = b"vloc";
pub const DIRECTION_NEXT: [i32; 9] = [0, 2, 3, 4, 5, 6, 7, 8, 1];
pub const DIRECTION_PREVIOUS: [i32; 9] = [0, 8, 1, 2, 3, 4, 5, 6, 7];
pub const FLOAT_0_51: f32 = f32::from_bits(0x3f028f5c);
pub const FLOAT_1_1: f32 = f32::from_bits(0x3f8ccccd);
pub const FLOAT_1_4: f32 = f32::from_bits(0x3fb33333);
pub const FLOAT_1_5: f32 = f32::from_bits(0x3fc00000);
pub const FLOAT_MINUS_1: f32 = f32::from_bits(0xbf800000);
pub const PATH_OPPOSITE: [i32; 9] = [0, 5, 6, 7, 8, 1, 2, 3, 4];
pub const STR_CONQUESTS_FOLDER: [u8; 12] = pad::<12>(b"Conquests\\");

/// A string of the image padded with NULs to its array's length.
const fn pad<const N: usize>(text: &[u8]) -> [u8; N] {
	let mut out = [0; N];
	let mut i = 0;
	while i < text.len() {
		out[i] = text[i];
		i += 1;
	}
	out
}
