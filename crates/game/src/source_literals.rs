//! Civ3Conquests.exe's literals that more than one file of the game reads,
//! each by its address.

civ3_base::string!(pub str_any_extension = b"*.");
civ3_base::string!(pub str_bomb_failed = b"BOMBFAILED");
civ3_base::string!(pub str_bombard_failed = b"BOMBARDFAILED");
civ3_base::string!(pub str_building_trade_network = b"Building trade network...\n");
civ3_base::string!(pub str_ctzn = b"Ctzn");
civ3_base::string!(pub str_facility_destroyed = b"FACDESTROYED");
civ3_base::string!(pub str_gmrc = b"GMRC");
civ3_base::string!(pub str_latest_scenario = b"Latest Scenario");
civ3_base::string!(pub str_newline = b"\n");
civ3_base::string!(pub str_noalliance_aggression = b"NOALLIANCE_AGGRESSION");
civ3_base::string!(pub str_pedia_separator = b"_");
civ3_base::string!(pub str_resistanceends = b"RESISTANCEENDS");
civ3_base::string!(pub str_summary_golden_age = b"SUMMARY_GOLDEN_AGE");
civ3_base::string!(pub str_their_bomb_failed = b"THEIRBOMBFAILED");
civ3_base::string!(pub str_their_bombard_failed = b"THEIRBOMBARDFAILED");
civ3_base::string!(pub str_tile = b"Tile");
civ3_base::string!(pub str_unit_icon_scientific = b"_SCI");
civ3_base::string!(pub str_vloc = b"vloc");
civ3_base::literal!(pub direction_next: [i32; 9] = [0, 2, 3, 4, 5, 6, 7, 8, 1]);
civ3_base::literal!(pub direction_previous: [i32; 9] = [0, 8, 1, 2, 3, 4, 5, 6, 7]);
civ3_base::literal!(pub float_0_51: f32 = f32::from_bits(0x3f028f5c));
civ3_base::literal!(pub float_1_1: f32 = f32::from_bits(0x3f8ccccd));
civ3_base::literal!(pub float_1_4: f32 = f32::from_bits(0x3fb33333));
civ3_base::literal!(pub float_1_5: f32 = f32::from_bits(0x3fc00000));
civ3_base::literal!(pub float_minus_1: f32 = f32::from_bits(0xbf800000));
civ3_base::literal!(pub path_opposite: [i32; 9] = [0, 5, 6, 7, 8, 1, 2, 3, 4]);
civ3_base::literal!(pub str_conquests_folder: [u8; 12] = pad::<12>(b"Conquests\\"));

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
