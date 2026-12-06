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

use crate::biq::game_rules::{GameSetup, Rules};
use crate::biq::saved_scenario::remove_temp_files;
use crate::engine::dataio::DataIOBase;
use crate::fighter::Fighter;
use crate::game::clamp_int;
use crate::id_list::LandmassList;
use crate::map::{Map, MapJob, Tile};
use crate::scenario::{BiqVersion, Scenario};
use crate::state::{Cx, GameState, MapPlace};
use crate::turn_loop::game_loop;

mod source_literals {
	civ3_base::string!(pub str_wrld = b"wrld");
}

impl Fighter {
	/// The battle, cleared.
	pub fn new() -> Self {
		let mut f = Fighter::default();
		construct_fighter(&mut f);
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
		let s = &mut cx.gs.scenario;
		s.io = DataIOBase::new();
		s.io.vtable = vtable!(scenario_base_vtable);
		s.game_setup = GameSetup::new();
		s.rules = Rules::new();
		for loaded in s.sections_loaded.iter_mut() {
			*loaded = 0xffff_ffff;
		}
		let version = &mut s.version;
		version.unread = 0;
		version.unknown_8 = 0;
		version.major = 12;
		version.minor = 8;
		version.description.assign_padded(b"");
		version.set_title(civ3_base::literals::image_strings::ansi_empty.get());
		remove_temp_files(cx.es);
		let s = &mut cx.gs.scenario;
		s.io.fourcc = civ3_base::fourcc(b"BIC ");
		s.path_changed = 0;
		s.unknown_331 = 0;
		s.from_saved_game = 0;
		s.loaded = 0;
		s.buildings = None;
		s.cities = None;
		s.citizens = None;
		s.colonies = None;
		s.cultures = None;
		s.difficulties = None;
		s.eras = None;
		s.espionage = None;
		s.experience = None;
		s.resources = None;
		s.governments = None;
		s.leaders = None;
		s.unit_types = None;
		s.civilizations = None;
		s.start_locations = None;
		s.techs = None;
		s.worker_jobs = None;
		s.terrains = None;
		s.units = None;
		s.world_sizes = None;
		s.flavors = None;
		s.path[0] = 0;
		s.file[0] = 0;
		s.load_path[0] = 0;
		s.rules_file[0] = 0;
		Scenario::set_up(cx);
	}

	/// The BIQ data's destructor (0x004c9340), which the whole object's
	/// inlines: the BIQ data's reset, its temporary files removed, RULE's and
	/// GAME's ends and its DataIO's.
	pub fn destroy_base(cx: &mut Cx<'_>) {
		Scenario::set_up(cx);
		remove_temp_files(cx.es);
		cx.gs.scenario.rules.delete_with(0);
		cx.gs.scenario.game_setup.set_playable_civ_count(0);
		cx.gs.scenario.io.vtable = vtable!(dataio_vtable);
	}

	/// Its deleting destructor (0x004c94c0), slot 0 of the BIQ data's vtable.
	/// The game's scenario is never freed.
	pub fn base_delete_this(cx: &mut Cx<'_>, flags: u32) {
		let _ = flags;
		Scenario::destroy_base(cx);
	}

	/// The global object built (0x004c92d0): the BIQ data, the battle and the
	/// map, the whole object's vtable and no explosions' palette.
	pub fn construct(cx: &mut Cx<'_>) {
		Scenario::construct_base(cx);
		cx.gs.scenario.io.vtable = vtable!(scenario_vtable);
		cx.gs.scenario.fighter = Fighter::new();
		Map::construct(cx);
		cx.gs.scenario.explosion_palette = None;
	}

	/// The deleting destructor of the whole object (0x004c94e0), slot 0 of
	/// its vtable: the map's (its renderer, landmasses, DataIO and base) as a
	/// member's, then the BIQ data's. The game's scenario is never freed.
	pub fn delete_this(cx: &mut Cx<'_>, flags: u32) {
		let _ = flags;
		Map::scalar_deleting_destructor(cx, 0);
		Scenario::destroy_base(cx);
	}

	/// The game's run (0x004c9170), WinMain's once the engine is up: the
	/// screen's size kept, the start-up (Scenario::start_up) and, unless it
	/// failed, the game's loop from `quick_start`; then the interface's art
	/// and texts freed, the map emptied and the explosions' palette freed.
	pub fn run(cx: &mut Cx<'_>, width: i32, height: i32, quick_start: i32) {
		cx.gs.scenario.screen_height = height;
		cx.gs.scenario.screen_width = width;
		if !Scenario::start_up(cx) {
			game_loop(cx, quick_start);
		}
		cx.ui.free_scenario_art(cx.gs, cx.es);
		Map::free_all(cx);
		cx.gs.scenario.explosion_palette = None;
	}
}

impl Map {
	/// The map's base built (0x005f3a80): every world setting 1 and the
	/// world's size 2, no tiles, regions or resource counts, a 100 by 100
	/// map, a civilization distance of 1 and 8 civilizations (each through
	/// clamp_int to the setup's bounds), the wrap flags 5, no start
	/// locations, the worker jobs' records, and the tiles' map set to it,
	/// which is a Map once its own constructor has run.
	pub fn construct_base(gs: &mut GameState) {
		let map = &mut gs.scenario.map;
		map.vtable = vtable!(map_base_vtable);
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
			construct_job(job, -1);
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
		map.wrap_flags = 5;
		map.unknown_164 = 0;
		map.seed = 0;
		for location in map.start_locations.iter_mut() {
			*location = -1;
		}
		for (i, job) in map.jobs.iter_mut().enumerate() {
			construct_job(job, i as i32);
		}
		Map::set_tile_map(gs);
	}

	/// The map the tiles' methods ask (globals::tile_map, 0x005ea600), which
	/// its constructor sets.
	pub fn set_tile_map(gs: &mut GameState) {
		gs.tile_map = Some(MapPlace::scenario);
	}

	/// The map built (0x005d8990): its base, its DataIO ("WRLD"), its list
	/// of landmasses empty, its renderer and no landmasses.
	pub fn construct(cx: &mut Cx<'_>) {
		Map::construct_base(cx.gs);
		let map = &mut cx.gs.scenario.map;
		map.world_record = DataIOBase::new();
		map.world_record.vtable = vtable!(map_io_vtable);
		map.landmasses = LandmassList::new();
		cx.ui
			.construct_map_renderer(cx.es, &mut cx.gs.scenario.map.renderer);
		let map = &mut cx.gs.scenario.map;
		map.vtable = vtable!(map_vtable);
		map.unknown_210 = 0;
		map.continents = None;
		map.world_record.fourcc = record_code(source_literals::str_wrld.get(), true);
	}
}

/// The battle cleared (0x004a0ea0): no units, no animations, no directions, and
/// every place -1.
pub fn construct_fighter(f: &mut Fighter) {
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

/// A worker job's record (0x005e89d0), by the job's index (-1 for none): what
/// it adds, takes off and needs of a tile's overlays, and the terrain it
/// changes to (Tile::forest for clearing a jungle or a marsh, Tile::any for
/// clearing a forest or a jungle's), as biq::WorkerJob numbers the jobs. Its
/// callers read nothing of eax, which the original leaves at the index.
pub fn construct_job(job: &mut MapJob, index: i32) {
	job.changes_terrain = -1;
	job.adds = 0;
	job.removes = 0;
	job.needs = 0;
	job.worker_job = index;
	// By biq::WorkerJob's jobs: what each job builds, what it removes, and
	// what it needs of the tile (Tile's overlays).
	match index {
		// a mine: no irrigation
		0 => {
			job.adds = Tile::mine;
			job.removes = Tile::irrigation;
		}
		// irrigation: no mine
		1 => {
			job.adds = Tile::irrigation;
			job.removes = Tile::mine;
		}
		// a fortress: no airfield, radar tower or outpost
		2 => {
			job.adds = Tile::fortress;
			job.removes = Tile::airfield | Tile::radar | Tile::outpost;
		}
		// a road
		3 => job.adds = Tile::road,
		// a railroad, on a road
		4 => {
			job.adds = Tile::railroad;
			job.needs = Tile::road;
		}
		// a forest planted: no mine or irrigation
		5 => {
			job.removes = Tile::mine | Tile::irrigation;
			job.changes_terrain = Tile::forest;
		}
		// a forest or a jungle cleared
		6 | 7 => job.changes_terrain = Tile::any,
		// pollution cleaned
		8 => job.removes = Tile::pollution,
		// an airfield: none of the others, nor a fortress, mine or irrigation
		9 => {
			job.adds = Tile::airfield;
			job.removes =
				Tile::radar | Tile::outpost | Tile::fortress | Tile::mine | Tile::irrigation;
		}
		// a radar tower: no airfield, outpost or fortress
		10 => {
			job.adds = Tile::radar;
			job.removes = Tile::airfield | Tile::outpost | Tile::fortress;
		}
		// an outpost: no airfield, radar tower or fortress
		11 => {
			job.adds = Tile::outpost;
			job.removes = Tile::airfield | Tile::radar | Tile::fortress;
		}
		// a barricade, on a fortress: no airfield, radar tower or outpost
		12 => {
			job.adds = Tile::barricade;
			job.removes = Tile::airfield | Tile::radar | Tile::outpost;
			job.needs = Tile::fortress;
		}
		_ => {}
	}
}

/// The scenario's static constructor, before WinMain: the scenario built,
/// and its destructor for the game's exit, which the caller runs (the
/// lifetime's exit handlers take no state).
pub fn static_init(cx: &mut Cx<'_>) -> i32 {
	Scenario::construct(cx);
	0
}

/// Its destructor, which only the game's own exit reaches.
pub fn static_destroy(cx: &mut Cx<'_>) {
	Scenario::delete_this(cx, 0);
}
