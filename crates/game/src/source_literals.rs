//! Civ3Conquests.exe's literals that more than one file of the game reads,
//! each by its address.

pub const str_any_extension: &[u8] = b"*.";
pub const str_bomb_failed: &[u8] = b"BOMBFAILED";
pub const str_bombard_failed: &[u8] = b"BOMBARDFAILED";
pub const str_building_trade_network: &[u8] = b"Building trade network...\n";
pub const str_ctzn: &[u8] = b"Ctzn";
pub const str_facility_destroyed: &[u8] = b"FACDESTROYED";
pub const str_gmrc: &[u8] = b"GMRC";
pub const str_latest_scenario: &[u8] = b"Latest Scenario";
pub const str_newline: &[u8] = b"\n";
pub const str_noalliance_aggression: &[u8] = b"NOALLIANCE_AGGRESSION";
pub const str_pedia_separator: &[u8] = b"_";
pub const str_resistanceends: &[u8] = b"RESISTANCEENDS";
pub const str_summary_golden_age: &[u8] = b"SUMMARY_GOLDEN_AGE";
pub const str_their_bomb_failed: &[u8] = b"THEIRBOMBFAILED";
pub const str_their_bombard_failed: &[u8] = b"THEIRBOMBARDFAILED";
pub const str_tile: &[u8] = b"Tile";
pub const str_unit_icon_scientific: &[u8] = b"_SCI";
pub const str_vloc: &[u8] = b"vloc";
pub const direction_next: [i32; 9] = [0, 2, 3, 4, 5, 6, 7, 8, 1];
pub const direction_previous: [i32; 9] = [0, 8, 1, 2, 3, 4, 5, 6, 7];
pub const float_0_51: f32 = f32::from_bits(0x3f028f5c);
pub const float_1_1: f32 = f32::from_bits(0x3f8ccccd);
pub const float_1_4: f32 = f32::from_bits(0x3fb33333);
pub const float_1_5: f32 = f32::from_bits(0x3fc00000);
pub const float_minus_1: f32 = f32::from_bits(0xbf800000);
pub const path_opposite: [i32; 9] = [0, 5, 6, 7, 8, 1, 2, 3, 4];
pub const str_conquests_folder: [u8; 12] = pad::<12>(b"Conquests\\");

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
