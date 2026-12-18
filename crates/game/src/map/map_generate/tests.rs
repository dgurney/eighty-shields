//! Digest tests (FNV-1a 64) for map generation: coordinate helpers, noise
//! maps, and generated map state after generation steps.
//!
//! Each case runs on the default rules (`conquests.biq` with `FLAV` stripped as
//! in the BIQ tests) on a configured map (size, wrap flags, player count and
//! distance, tile class, zeroed resource counts, and world settings). Steps
//! match `Civ3World::build_base_world` except start-location placement (AI site evaluation)
//! and, on full `Tile` instances, terrain fix-ups that refresh tile sight
//! (exercised by the base-tile cases). Generation cases require `CIV3_DIR`;
//! without it they do nothing.

use std::path::PathBuf;

use civ3_base::hash::{FNV_BASIS, fnv1a64};
use civ3_base::vtable;
use civ3_engine::state::EngineState;

use crate::biq::game_rules::{Rules, ScenarioGameInfo};
use crate::biq::tests::{exploded, without_flavors};
use crate::map::map::{
	direction_of_offset, minimap_pixel_to_tile, minimap_place, neighbor_direction,
	neighbor_index_of_offset, neighbor_offset,
};
use crate::map::map_queries::{direction, river_defence_bonus};
use crate::map::{Civ3World, Tile, WorldCharacteristics};
use crate::map_generation::NoiseMap;
use crate::scenario::Scenario;
use crate::state::{Cx, GameState, MapPlace};
use crate::testing::{Headless, files, game_path};
use crate::trash_array::LandmassList;

/// Expected digests for coordinate helpers, noise maps, and each generated
/// map case.
const EXPECTED_COORDS: u64 = 0x003d_7e86_096e_a0b6;
const EXPECTED_NOISE: u64 = 0xef62_858e_aed3_4d9d;
/// The queries' answers for each tile of the two cases they run on.
const EXPECTED_QUERIES: [(&str, u64); 2] = [
	("standard_random", 0x5fe5_b792_c33c_569f),
	("standard_random_tiles", 0xfd1c_f27d_ada1_190c),
];
const EXPECTED_CASES: [(&str, u64); 7] = [
	("standard_random", 0xd2aa_1abb_98a5_ed81),
	("tiny_archipelago", 0xef38_5ba6_596c_1c02),
	("large_continents", 0xfb02_e068_ea58_4c6b),
	("small_pangaea_tiles", 0x78f3_8f6d_0efb_7a87),
	("standard_random_tiles", 0x69a6_b84a_85ed_9a7f),
	("narrow_wet", 0x5a31_c626_fb23_e23a),
	("wide_continents_tiles", 0xfc4b_01ca_e996_7ca5),
];

fn put(s: &mut String, text: std::fmt::Arguments<'_>) {
	use std::fmt::Write;
	s.write_fmt(text).unwrap();
}

/// Where the dumps go for a comparison by hand: CIV3R_MAP_GENERATE_DUMP's
/// folder.
fn dump_to(name: &str, text: &str) {
	if let Some(dir) = std::env::var_os("CIV3R_MAP_GENERATE_DUMP") {
		let _ = std::fs::write(PathBuf::from(dir).join(format!("{name}.txt")), text);
	}
}

#[test]
fn coordinate_helpers_match_expected() {
	let mut output = String::new();
	for n in -3..500 {
		let (dx, dy) = neighbor_offset(n);
		put(
			&mut output,
			format_args!("o{n} {dx} {dy} {}\n", neighbor_direction(n)),
		);
	}
	for dy in -9..=9 {
		for dx in -9..=9 {
			put(
				&mut output,
				format_args!(
					"d{dx},{dy} {} {}\n",
					direction_of_offset(dx, dy),
					neighbor_index_of_offset(dx, dy, 49)
				),
			);
		}
	}
	for flags in [0u32, 1, 2, 3, 5] {
		let m = Civ3World {
			width: 100,
			height: 60,
			wrap_flags: flags,
			..Civ3World::default()
		};
		for y1 in (-2..64).step_by(7) {
			for x1 in (-3..104).step_by(9) {
				for y2 in (0..62).step_by(13) {
					for x2 in (1..102).step_by(17) {
						put(
							&mut output,
							format_args!(
								"m{flags} {} {} {} {} {} {x1} {y1} {}\n",
								m.distance_x(x1, x2),
								m.distance_y(y1, y2),
								m.distance(x1, y1, x2, y2),
								m.distance_sum(x1, y1, x2, y2),
								m.neighbor_index(x1, y1, x2, y2, 49),
								x2 + y2
							),
						);
					}
				}
			}
		}
	}
	dump_to("coords", &output);
	assert_eq!(
		fnv1a64(output.as_bytes(), FNV_BASIS),
		EXPECTED_COORDS,
		"the coordinate helpers"
	);
}

#[test]
fn noise_maps_match_expected() {
	let mut output = String::new();
	let maps: [(i32, i32, i32, u32, i32, bool); 7] = [
		(100, 100, 2, 1, 12345, false),
		(60, 60, 3, 9, 777, false),
		(130, 130, 2, 0x19, 99991, true),
		(80, 50, 5, 3, 42, false),
		(100, 100, 0, 1 | 8 | 4, 7, false),
		(64, 64, 6, 2, 9, true),
		(120, 70, -3, 0, 31337, false),
	];
	for (w, h, f, flags, seed, carve) in maps {
		let mut seams = Box::<NoiseMap>::default();
		let mut map = Box::<NoiseMap>::default();
		if carve {
			seams.fill(w, h, 2, flags & 2, seed + 0x3039, None);
		}
		map.fill(
			w,
			h,
			f,
			flags,
			seed,
			if carve { Some(&seams) } else { None },
		);
		let cells: Vec<u8> = map.cells.iter().flatten().copied().collect();
		put(
			&mut output,
			format_args!(
				"noise {w} {h} {f} {flags} {seed} cells {:016x}",
				fnv1a64(&cells, FNV_BASIS)
			),
		);
		for p in (0..=110).step_by(11) {
			put(&mut output, format_args!(" {}", map.threshold(p as u8)));
		}
		let mut at = FNV_BASIS;
		for y in 0..h {
			for x in 0..w {
				at ^= u64::from(map.at(x, y) as u32);
				at = at.wrapping_mul(0x0100_0000_01b3);
			}
		}
		put(&mut output, format_args!(" at {at:016x}\n"));
	}
	dump_to("noise", &output);
	assert_eq!(
		fnv1a64(output.as_bytes(), FNV_BASIS),
		EXPECTED_NOISE,
		"the noise maps"
	);
}

/// A case of the generation: the map's size and seed, its settings as
/// chosen (3 and 4 random), its players' count and distance, and whether
/// its tiles are the base's.
pub(crate) struct Case {
	pub(crate) name: &'static str,
	width: i32,
	height: i32,
	seed: i32,
	aridity: i32,
	barbarians: i32,
	landmass: i32,
	ocean: i32,
	temperature: i32,
	age: i32,
	civ_count: i32,
	civ_distance: i32,
	base_tiles: bool,
}

pub(crate) const CASES: [Case; 7] = [
	case(
		"standard_random",
		100,
		100,
		12345,
		[3, 4, 3, 3, 3, 3],
		8,
		12,
		true,
	),
	case(
		"tiny_archipelago",
		60,
		60,
		777,
		[0, 0, 0, 0, 0, 0],
		4,
		9,
		true,
	),
	case(
		"large_continents",
		130,
		130,
		99991,
		[2, 3, 1, 2, 2, 2],
		12,
		14,
		true,
	),
	case(
		"small_pangaea_tiles",
		80,
		80,
		4242,
		[1, -1, 2, 1, 1, 1],
		6,
		10,
		false,
	),
	case(
		"standard_random_tiles",
		100,
		100,
		31337,
		[3, 4, 3, 3, 3, 3],
		8,
		12,
		false,
	),
	case("narrow_wet", 64, 50, 5, [2, 1, 0, 2, 2, 0], 3, 8, true),
	case(
		"wide_continents_tiles",
		120,
		70,
		2024,
		[0, 2, 1, 0, 0, 2],
		9,
		11,
		false,
	),
];

/// The settings: aridity, barbarians, landmass, ocean, temperature, age.
const fn case(
	name: &'static str,
	width: i32,
	height: i32,
	seed: i32,
	settings: [i32; 6],
	civ_count: i32,
	civ_distance: i32,
	base_tiles: bool,
) -> Case {
	Case {
		name,
		width,
		height,
		seed,
		aridity: settings[0],
		barbarians: settings[1],
		landmass: settings[2],
		ocean: settings[3],
		temperature: settings[4],
		age: settings[5],
		civ_count,
		civ_distance,
		base_tiles,
	}
}

pub(crate) fn set_up(cx: &mut Cx<'_>, c: &Case) {
	cx.gs.tile_map = Some(MapPlace::Scenario);
	Civ3World::delete_tiles(cx);
	let gs = &mut *cx.gs;
	let map = &mut gs.scenario.map;
	map.width = c.width;
	map.height = c.height;
	map.wrap_flags = 5;
	map.civ_count = c.civ_count;
	map.civ_distance = c.civ_distance;
	map.tile_count = ((c.width / 2) * c.height) as u16;
	let tiles = if c.base_tiles {
		Civ3World::base_init_tile_memory(gs)
	} else {
		Civ3World::init_tile_memory(gs)
	};
	let goods = gs.scenario.resource_count;
	let map = &mut gs.scenario.map;
	map.tiles = Some(tiles);
	map.resource_counts = Some(vec![0; goods as usize]);
	map.start_locations = [-1; 32];
	Civ3World::init_continents(gs);
	let w = &mut gs.scenario.map.world;
	*w = WorldCharacteristics::default();
	w.aridity = c.aridity;
	w.chosen_barbarian_activity = c.barbarians;
	w.landmass = c.landmass;
	w.ocean_coverage = c.ocean;
	w.temperature = c.temperature;
	w.age = c.age;
	w.world_size = 2;
}

/// Civ3World::build_base_world's steps, as the module's comment has it.
pub(crate) fn run(cx: &mut Cx<'_>, c: &Case) {
	Civ3World::clear_all(cx, Tile::OCEAN, false);
	cx.gs.scenario.map.seed = c.seed;
	cx.gs.scenario.map.pick_random_characteristics();
	Civ3World::build_continents(cx);
	if cx.gs.scenario.map.world.final_landmass == WorldCharacteristics::CONTINENTS {
		Civ3World::build_continent_gap(cx);
	}
	Civ3World::build_oceans(cx);
	Civ3World::build_hills(cx);
	let map = &mut cx.gs.scenario.map;
	if map.continent_count() != 0 {
		map.landmass_regions = Some(vec![0; map.continent_count() as usize]);
	}
	map.tile_regions = Some(vec![0xffff; usize::from(map.tile_count)]);
	Civ3World::build_regions(cx.gs);
	Civ3World::finalize_tiles(cx);
	cx.gs.scenario.map.landmass_regions = None;
	cx.gs.scenario.map.tile_regions = None;
	Civ3World::build_fresh_water(cx);
	Civ3World::build_rivers(cx);
	for i in 0..i32::from(cx.gs.scenario.map.tile_count) {
		let tile = cx.gs.scenario.map.tile_unchecked(i);
		if !cx.gs.tiles[tile].has_river() || cx.gs.tiles[tile].terrain_type() != Tile::DESERT {
			continue;
		}
		Tile::change_terrain(cx, tile, Tile::FLOOD_PLAIN, -1, -1);
	}
	if c.base_tiles {
		Civ3World::fix_tundra_and_coasts(cx);
		Civ3World::choose_terrain_art(cx);
	}
	for i in 0..i32::from(cx.gs.scenario.map.tile_count) {
		let t = cx.gs.scenario.map.tile_unchecked(i);
		Tile::clear_flags(cx, t, Tile::FEATURES as i32, 1 << 22, -1, -1);
	}
	Civ3World::place_resources(cx);
	Civ3World::place_goody_huts(cx);
	Civ3World::place_bonus_grassland(cx);
	Civ3World::find_choke_points(cx);
}

/// Formats generated map fields, landmasses, and base tile fields for
/// digesting.
fn dump_map(gs: &GameState) -> String {
	let map = &gs.scenario.map;
	let mut output = String::new();
	put(
		&mut output,
		format_args!(
			"map {} {} {} {} {} {} {}\n",
			map.width,
			map.height,
			map.seed,
			map.largest_sea,
			map.reserved_map_word,
			map.wrap_flags,
			map.stored_continent_count
		),
	);
	let w = &map.world;
	put(
		&mut output,
		format_args!(
			"world {} {} {} {} {} {} {} {} {} {} {} {} {}\n",
			w.aridity,
			w.final_aridity,
			w.chosen_barbarian_activity,
			w.barbarian_activity,
			w.landmass,
			w.final_landmass,
			w.ocean_coverage,
			w.final_ocean_coverage,
			w.temperature,
			w.final_temperature,
			w.age,
			w.final_age,
			w.world_size
		),
	);
	output.push_str("jobs");
	for job in &map.jobs {
		put(
			&mut output,
			format_args!(
				" {},{},{},{},{}",
				job.adds, job.removes, job.needs, job.worker_job, job.terrain_change_to
			),
		);
	}
	output.push('\n');
	output.push_str("starts");
	for start in map.start_locations {
		put(&mut output, format_args!(" {start}"));
	}
	output.push('\n');
	if let Some(counts) = &map.resource_counts {
		output.push_str("resources");
		for count in counts
			.iter()
			.take(gs.scenario.resource_count.max(0) as usize)
		{
			put(&mut output, format_args!(" {count}"));
		}
		output.push('\n');
	}
	let count = map.continent_count();
	put(&mut output, format_args!("continents {count}\n"));
	for k in 0..count {
		let c = &gs.continents[map.continent(k)];
		put(
			&mut output,
			format_args!("c{k} {} {}\n", c.is_land, c.tile_count),
		);
	}
	for i in 0..i32::from(map.tile_count) {
		let tile = &gs.tiles[map.tile_unchecked(i)];
		put(
			&mut output,
			format_args!(
				"t{i} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {} {}\n",
				tile.rivers,
				tile.territory,
				tile.resource,
				tile.stack_index,
				tile.art_vert,
				tile.old_flags,
				tile.barbarian_camp_id,
				tile.city_index,
				tile.satellite_index,
				tile.continent,
				tile.version,
				tile.victory_location,
				tile.ruins,
				tile.flags[0],
				tile.flags[1],
				tile.flags[2],
				tile.volcano_state
			),
		);
	}
	output
}

/// Formats map query results for each tile for digesting.
fn queries(gs: &mut GameState) -> String {
	let mut output = String::new();
	let goods = gs.scenario.resource_count;
	for i in 0..i32::from(gs.scenario.map.tile_count) {
		let coords = gs.scenario.map.tile_coords(i, "probe");
		let (x, y) = (coords.x, coords.y);
		let (mut d, mut l) = (0, 0);
		let sea = Civ3World::sea_direction(gs, x, y, -1, Some(&mut d), Some(&mut l));
		let (mut tx, mut ty, mut rx, mut ry) = (0, 0, 0, 0);
		let placed = minimap_place(gs, x, y, 200, 120);
		let place = i32::from(placed.is_none());
		let (px, py) = placed.unwrap_or((0, 0));
		let tile = minimap_pixel_to_tile(
			gs,
			x * 2,
			y,
			&mut tx,
			&mut ty,
			200,
			120,
			Some(&mut rx),
			Some(&mut ry),
		);
		let answers = [
			i32::from(Civ3World::on_lake_or_river(gs, x, y)),
			i32::from(Civ3World::is_lake_in_radius(gs, x, y, 21)),
			i32::from(Civ3World::is_river_in_radius(gs, x, y, 9)),
			i32::from(Civ3World::is_water_in_radius(gs, x, y, 25)),
			Civ3World::largest_adjacent_sea(gs, x, y),
			i32::from(Civ3World::adjacent_to_fresh_water(gs, x, y, true)),
			Civ3World::colony_block_at(gs, x, y, 1),
			Civ3World::city_site_blocked(gs, x, y, 1, true),
			i32::from(Civ3World::can_place_barbarian_camp_at(gs, x, y)),
			i32::from(Civ3World::can_place_goody_hut_at(gs, x, y)),
			i32::from(sea),
			d,
			l,
			i32::from(Civ3World::on_or_adjacent_to_territory(gs, x, y, 0)),
			direction(gs, x - 50, y - 40),
			river_defence_bonus(gs, x + 1, y - 1, x, y),
			Civ3World::search_direction_value(gs, 2 * x + 1, 2 * y + 1, i % 4, 3, i % 3),
			Civ3World::river_tile_value(gs, x, y, i % 10, i % 4),
			i32::from(Civ3World::crossing_river(gs, x, y, x + 1, y - 1)),
			i32::from(Civ3World::can_place_resource_at(
				gs,
				x,
				y,
				if goods != 0 { i % goods } else { 0 },
				1,
			)),
			place,
			px,
			py,
			i32::from(tile),
			tx,
			ty,
			rx,
			ry,
		];
		put(&mut output, format_args!("q{i}"));
		for answer in answers {
			put(&mut output, format_args!(" {answer}"));
		}
		output.push('\n');
	}
	output
}

/// A scratch folder of the test's own, removed when it ends.
pub(crate) struct Scratch(pub(crate) PathBuf);

impl Drop for Scratch {
	fn drop(&mut self) {
		let _ = std::fs::remove_dir_all(&self.0);
	}
}

#[test]
fn generated_maps_match_expected() {
	let Some(install) = std::env::var_os("CIV3_DIR") else {
		return;
	};
	let install = std::fs::canonicalize(install).unwrap();
	let scratch = Scratch(std::env::temp_dir().join(format!("civ3-map-{}", std::process::id())));
	let overlay = scratch.0.join("overlay");
	std::fs::create_dir_all(&overlay).unwrap();
	let _files = files(&install, Some(&overlay));

	let mut es = EngineState::new();
	let mut gs = GameState::new(&mut es);
	let mut ui = Headless::default();
	gs.scenario.io.fourcc = civ3_base::fourcc(b"BIC ");
	gs.scenario.game_setup = ScenarioGameInfo::new();
	gs.scenario.rules = Rules::new();
	Civ3World::construct_base(&mut gs);
	gs.scenario.map.vtable = vtable!(CIV3_WORLD_VTABLE);
	gs.scenario.map.landmasses = LandmassList::new();

	let rules = exploded(&std::fs::read(install.join("Conquests/conquests.biq")).unwrap());
	let rules = without_flavors(rules, false);
	let input = scratch.0.join("rules.biq");
	std::fs::write(&input, &rules).unwrap();
	let mut cx = Cx {
		gs: &mut gs,
		es: &mut es,
		ui: &mut ui,
	};
	let loaded = Scenario::load(&mut cx, &game_path(&input), &[0xffff, 0, 0, 0, 0]);
	assert_eq!(loaded, 0, "the default rules' load");

	let mut failures = Vec::new();
	for (c, (name, digest)) in CASES.iter().zip(EXPECTED_CASES) {
		assert_eq!(c.name, name);
		set_up(&mut cx, c);
		run(&mut cx, c);
		let dump = dump_map(cx.gs);
		dump_to(c.name, &dump);
		let got = fnv1a64(dump.as_bytes(), FNV_BASIS);
		if got != digest {
			failures.push(format!("{}: {got:016x}, expected {digest:016x}", c.name));
		}
		if let Some(&(_, digest)) = EXPECTED_QUERIES.iter().find(|(name, _)| *name == c.name) {
			let answers = queries(cx.gs);
			dump_to(&format!("queries_{}", c.name), &answers);
			let got = fnv1a64(answers.as_bytes(), FNV_BASIS);
			if got != digest {
				failures.push(format!(
					"{}'s queries: {got:016x}, expected {digest:016x}",
					c.name
				));
			}
		}
	}
	assert!(failures.is_empty(), "{}", failures.join("\n"));
}
