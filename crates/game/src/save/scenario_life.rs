//! The game's global object's life (`scenario_life`). The object is the
//! scenario: the BIQ data, a base class with its own vtable
//! (scenario_base_vtable), then the screen's size, the map's zoom and the
//! explosions' palette, the battle and the map, whose class has a base of
//! its own too. Its static constructor runs before WinMain, and its
//! destructor from the game's own exit (the Exit of the main menu,
//! Escape's quit).
//!
//! Original MSVC exception frames and unwind funclets in the constructors are
//! omitted. The destructor inlines the RULE object's
//! and the landmasses' list's destructors, which here are their own: RULE's
//! writes are the same as its inlined copy's (that copy's clamp_int(0, 0,
//! 100) for the array's size gives 0, so that it allocates nothing, as the
//! call's does), and GAME's is the inlined call of
//! biq_game_setup_set_playable_civ_count(0).

use civ3_base::{record_code, vtable};

use crate::battle_manager::BattleManager;
use crate::biq::game_rules::{Rules, ScenarioGameInfo};
use crate::biq::saved_scenario::remove_temp_files;
use crate::engine::dataio::DataIOBase;
use crate::game::clamp_int;
use crate::map::{Civ3World, TerrainImp, Tile};
use crate::scenario::{BiqVersion, Scenario};
use crate::state::{Cx, GameState, MapPlace};
use crate::trash_array::LandmassList;
use crate::turn_loop::control_game;

mod source_literals {
	pub const STR_WRLD: &[u8] = b"wrld";
}

impl BattleManager {
	/// The battle, cleared.
	pub fn new() -> Self {
		let mut f = BattleManager::default();
		construct_battle_manager(&mut f);
		f
	}
}

impl BiqVersion {
	/// VER#'s title (0x0059b5a0), as strncpy keeps its first 63 bytes.
	pub fn set_title(&mut self, title: &[u8]) {
		self.title.assign_padded(civ3_base::text::cstr::view(title));
	}
}

impl Scenario {
	/// The BIQ data built (0x00593f40): its DataIO ("BIC "), GAME and RULE
	/// built, no sections loaded, an empty VER# of version 12.8, the
	/// scenario's temporary files removed, no folder, file, path or rules
	/// file, every section's array null, and then reset by its set-up.
	pub fn construct_base(cx: &mut Cx<'_>) {
		let scenario = &mut cx.gs.scenario;
		scenario.io = DataIOBase::new();
		scenario.io.vtable = vtable!(SCENARIO_BASE_VTABLE);
		scenario.game_setup = ScenarioGameInfo::new();
		scenario.rules = Rules::new();
		for loaded in scenario.sections_loaded.iter_mut() {
			*loaded = 0xffff_ffff;
		}
		let version = &mut scenario.version;
		version.unread = 0;
		version.reserved = 0;
		version.major = 12;
		version.minor = 8;
		version.description.assign_padded(b"");
		version.set_title(civ3_base::literals::image_strings::ANSI_EMPTY.get());
		remove_temp_files(cx.es);
		let scenario = &mut cx.gs.scenario;
		scenario.io.fourcc = civ3_base::fourcc(b"BIC ");
		scenario.path_changed = 0;
		scenario.loaded_from_stream = 0;
		scenario.from_saved_game = 0;
		scenario.loaded = 0;
		scenario.buildings = None;
		scenario.cities = None;
		scenario.citizens = None;
		scenario.colonies = None;
		scenario.cultures = None;
		scenario.difficulties = None;
		scenario.eras = None;
		scenario.espionage = None;
		scenario.experience = None;
		scenario.resources = None;
		scenario.governments = None;
		scenario.leaders = None;
		scenario.unit_types = None;
		scenario.civilizations = None;
		scenario.start_locations = None;
		scenario.techs = None;
		scenario.worker_jobs = None;
		scenario.terrains = None;
		scenario.units = None;
		scenario.world_sizes = None;
		scenario.flavors = None;
		scenario.path[0] = 0;
		scenario.file[0] = 0;
		scenario.load_path[0] = 0;
		scenario.rules_file[0] = 0;
		Scenario::reset(cx);
	}

	/// The BIQ data's destructor (0x004c9340), which the whole object's
	/// inlines: the BIQ data's reset, its temporary files removed, RULE's and
	/// GAME's ends and its DataIO's.
	pub fn destroy_base(cx: &mut Cx<'_>) {
		Scenario::reset(cx);
		remove_temp_files(cx.es);
		cx.gs.scenario.rules.delete_with();
		cx.gs.scenario.game_setup.set_playable_civ_count(0);
		cx.gs.scenario.io.vtable = vtable!(DATAIO_VTABLE);
	}

	/// Its deleting destructor (0x004c94c0), slot 0 of the BIQ data's vtable.
	/// The game's scenario is never freed.
	pub fn base_delete_this(cx: &mut Cx<'_>) {
		Scenario::destroy_base(cx);
	}

	/// The global object built (0x004c92d0): the BIQ data, the battle and the
	/// map, the whole object's vtable and no explosions' palette.
	pub fn construct(cx: &mut Cx<'_>) {
		Scenario::construct_base(cx);
		cx.gs.scenario.io.vtable = vtable!(SCENARIO_VTABLE);
		cx.gs.scenario.battle_manager = BattleManager::new();
		Civ3World::construct(cx);
		cx.gs.scenario.explosion_palette = None;
	}

	/// The deleting destructor of the whole object (0x004c94e0), slot 0 of
	/// its vtable: the map's (its renderer, landmasses, DataIO and base) as a
	/// member's, then the BIQ data's. The game's scenario is never freed.
	pub fn delete_this(cx: &mut Cx<'_>) {
		Civ3World::delete(cx);
		Scenario::destroy_base(cx);
	}

	/// The game's run (0x004c9170), WinMain's once the engine is up: the
	/// screen's size kept, the start-up (Scenario::start_up) and, unless it
	/// failed, the game's loop from `quick_start`; then the interface's art
	/// and texts freed, the map emptied and the explosions' palette freed.
	pub fn run(cx: &mut Cx<'_>, width: i32, height: i32, quick_start: i32) {
		cx.gs.scenario.screen_height = height;
		cx.gs.scenario.screen_width = width;
		if Scenario::start_up(cx) {
			control_game(cx, quick_start);
		}
		cx.ui.free_scenario_art(cx.gs, cx.es);
		Civ3World::delete_world(cx);
		cx.gs.scenario.explosion_palette = None;
	}
}

impl Civ3World {
	/// The map's base built (0x005f3a80): every world setting 1 and the
	/// world's size 2, no tiles, regions or resource counts, a 100 by 100
	/// map, a civilization distance of 1 and 8 civilizations (each through
	/// clamp_int to the setup's bounds), the wrap flags 5, no start
	/// locations, the worker jobs' records, and the tiles' map set to it,
	/// which is a Map once its own constructor has run.
	pub fn construct_base(gs: &mut GameState) {
		let map = &mut gs.scenario.map;
		map.vtable = vtable!(WORLD_MAP_VTABLE);
		let w = &mut map.world;
		w.aridity = 1;
		w.final_aridity = 1;
		w.chosen_barbarian_activity = 1;
		w.barbarian_activity = 1;
		w.landmass = 1;
		w.final_landmass = 1;
		w.ocean_coverage = 1;
		w.final_ocean_coverage = 1;
		w.temperature = 1;
		w.final_temperature = 1;
		w.age = 1;
		w.final_age = 1;
		w.world_size = 2;
		// The jobs' records built for no job, then again for theirs below, as
		// the original's array constructor and loop do.
		for job in map.jobs.iter_mut() {
			init_terrain_imp(job, -1);
		}
		map.landmass_regions = None;
		map.tile_regions = None;
		map.resource_counts = None;
		map.tiles = None;
		map.tile_count = 0;
		// The setup's bounds of the map's size (16 to 362, even), of the
		// distance between civilizations and of their count.
		let side = clamp_int(100, 16, 362) as u32;
		map.width = (side & !1) as i32;
		map.height = (side & !1) as i32;
		map.civ_distance = clamp_int(1, 1, 362);
		map.civ_count = clamp_int(8, 1, 31);
		map.wrap_flags = Civ3World::DEFAULT_WRAP_FLAGS;
		map.reserved_map_word = 0;
		map.seed = 0;
		for location in map.start_locations.iter_mut() {
			*location = -1;
		}
		for (i, job) in map.jobs.iter_mut().enumerate() {
			init_terrain_imp(job, i as i32);
		}
		Civ3World::set_tile_map(gs);
	}

	/// The map the tiles' methods ask (globals::tile_map, 0x005ea600), which
	/// its constructor sets.
	pub fn set_tile_map(gs: &mut GameState) {
		gs.tile_map = Some(MapPlace::Scenario);
	}

	/// The map built (0x005d8990): its base, its DataIO ("WRLD"), its list
	/// of landmasses empty, its renderer and no landmasses.
	pub fn construct(cx: &mut Cx<'_>) {
		Civ3World::construct_base(cx.gs);
		let map = &mut cx.gs.scenario.map;
		map.world_record = DataIOBase::new();
		map.world_record.vtable = vtable!(MAP_IO_VTABLE);
		map.landmasses = LandmassList::new();
		cx.ui
			.construct_map_renderer(cx.es, &mut cx.gs.scenario.map.renderer);
		let map = &mut cx.gs.scenario.map;
		map.vtable = vtable!(CIV3_WORLD_VTABLE);
		map.placing_scenario = 0;
		map.continents = None;
		map.world_record.fourcc = record_code(source_literals::STR_WRLD, true);
	}
}

/// The battle cleared (0x004a0ea0): no units, no animations, no directions, and
/// every place -1.
pub fn construct_battle_manager(f: &mut BattleManager) {
	f.attacker = None;
	f.defender = None;
	f.play_animations = 0;
	f.attack_direction = 0;
	f.defence_direction = 0;
	f.attacker_x = -1;
	f.attacker_y = -1;
	f.defender_x = -1;
	f.defender_y = -1;
}

/// `TerrainImp::init` (0x005e89d0) records the overlay changes and
/// prerequisites of a worker job. Planting a forest changes the terrain to
/// forest. Clearing vegetation reveals the tile's base terrain.
pub fn init_terrain_imp(job: &mut TerrainImp, index: i32) {
	job.terrain_change_to = -1;
	job.adds = 0;
	job.removes = 0;
	job.needs = 0;
	job.worker_job = index;
	// By biq::TerraformImprovement's jobs: what each job builds, what it removes, and
	// what it needs of the tile (Tile's overlays).
	match index {
		// a mine: no irrigation
		0 => {
			job.adds = Tile::MINE;
			job.removes = Tile::IRRIGATION;
		}
		// irrigation: no mine
		1 => {
			job.adds = Tile::IRRIGATION;
			job.removes = Tile::MINE;
		}
		// a fortress: no airfield, radar tower or outpost
		2 => {
			job.adds = Tile::FORTRESS;
			job.removes = Tile::AIRFIELD | Tile::RADAR | Tile::OUTPOST;
		}
		// a road
		3 => job.adds = Tile::ROAD,
		// a railroad, on a road
		4 => {
			job.adds = Tile::RAILROAD;
			job.needs = Tile::ROAD;
		}
		// a forest planted: no mine or irrigation
		5 => {
			job.removes = Tile::MINE | Tile::IRRIGATION;
			job.terrain_change_to = Tile::FOREST;
		}
		// a forest or a jungle cleared
		6 | 7 => job.terrain_change_to = Tile::ANY,
		// pollution cleaned
		8 => job.removes = Tile::POLLUTION,
		// an airfield: none of the others, nor a fortress, mine or irrigation
		9 => {
			job.adds = Tile::AIRFIELD;
			job.removes =
				Tile::RADAR | Tile::OUTPOST | Tile::FORTRESS | Tile::MINE | Tile::IRRIGATION;
		}
		// a radar tower: no airfield, outpost or fortress
		10 => {
			job.adds = Tile::RADAR;
			job.removes = Tile::AIRFIELD | Tile::OUTPOST | Tile::FORTRESS;
		}
		// an outpost: no airfield, radar tower or fortress
		11 => {
			job.adds = Tile::OUTPOST;
			job.removes = Tile::AIRFIELD | Tile::RADAR | Tile::FORTRESS;
		}
		// a barricade, on a fortress: no airfield, radar tower or outpost
		12 => {
			job.adds = Tile::BARRICADE;
			job.removes = Tile::AIRFIELD | Tile::RADAR | Tile::OUTPOST;
			job.needs = Tile::FORTRESS;
		}
		_ => {}
	}
}

/// The scenario's static constructor, before WinMain: the scenario built,
/// and its destructor for the game's exit, which the caller runs (the
/// lifetime's exit handlers take no state).
pub fn static_init(cx: &mut Cx<'_>) {
	Scenario::construct(cx);
}

/// Its destructor, which only the game's own exit reaches.
pub fn static_destroy(cx: &mut Cx<'_>) {
	Scenario::delete_this(cx);
}
