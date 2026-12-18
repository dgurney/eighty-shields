//! The workers' jobs, a worker's rate and the turns left of its job; a turn
//! of its work, which carries the job out once the work of the units on the
//! tile reaches the job's cost; the end of the jobs that make an airfield, a
//! radar tower or an outpost; whether a player can do a job at a tile and
//! has the resources for it; the overlays a job adds, and a tile's change of
//! terrain.

use crate::biq::civilization::GameRace;
use crate::biq::tech::Tech;
use civ3_base::literals::source::FLOAT_HALF;
use civ3_base::x86::{bit, checked_div, ftol};
use civ3_engine::graphics::snippets::{text_param_int, text_param_string};
use civ3_engine::state::EngineState;
use civ3_engine::unit_art::UnitArt;

use crate::biq::terrain::TerrainInfo;
use crate::biq::unit_type::UnitPrototype;
use crate::biq::worker_job::TerraformImprovement;
use crate::city::City;
use crate::engine::graphics::unit_art::UnitArtRules;
use crate::interface::{Popup, PopupKind};
use crate::labels;
use crate::map::map::{city_at, neighbor_offset};
use crate::map::{Civ3World, TerrainImp, Tile, TileRef, wrap_coord};
use crate::net::multiplayer::is_multiplayer;
use crate::path_manager::PathManager;
use crate::player::Leader;
use crate::source_literals::FLOAT_1_5;
use crate::state::units::Stack;
use crate::state::{Cx, GameState, find_unit, map, player, scenario};
use crate::tile::MapBuilding;
use crate::unit::{Unit, UnitRef};

mod source_literals {
	pub const STR_HARVEST_FOREST: &[u8] = b"HARVEST_FOREST";
	pub const STR_MIMIMI: &[u8] = b"MIMIMI";
}
use source_literals::*;

const NONE: u32 = 0xFFFF_FFFF;
/// The last arguments of the worker's check for enemies near.
const ENEMIES_KIND: i32 = 0x31;
/// The terrains (Tile::terrain_type_slot, base_terrain) the jobs treat apart.
const TUNDRA: i32 = 3;
const FOREST: i32 = 7;
const COAST: i32 = 0xb;
/// The overlay bits (Tile::overlays): an airfield, a radar tower, an outpost,
/// a pine forest, the craters, and the forest harvested once (features); the
/// flags' kind of the tile's features, which set_flags and clear_flags take.
const AIRFIELD_BIT: u32 = 0x2000_0000;
const RADAR_BIT: u32 = 0x4000_0000;
const OUTPOST_BIT: u32 = 0x8000_0000;
const PINE_BIT: u32 = 0x20_0000;
const CRATERS_BIT: u32 = 0x100;
const HARVESTED_BIT: u32 = 0x1000_0000;
const REDRAW_BIT: u32 = 0x40_0000;
const FEATURES: i32 = 2;
/// The tiles around a forest a harvest looks for a city in: neighbor_offset's
/// 1 to 20.
const HARVEST_TILES: i32 = 21;

fn screen_id(cx: &Cx<'_>) -> i32 {
	player(cx.gs, cx.ui.screen_player() as u32).id
}
fn job_of(gs: &GameState, j: i32) -> &TerraformImprovement {
	scenario::record(gs.scenario.worker_jobs.as_deref(), j)
}
fn map_job(gs: &GameState, j: i32) -> &TerrainImp {
	&gs.scenario.map.jobs[j as u32 as usize]
}

/// The tile's index, as the original inlines tile_at's and map::tile:
/// unchecked but for the table.
fn tile_inline(gs: &GameState, x: i32, y: i32) -> TileRef {
	let map = &gs.scenario.map;
	let index = map.tile_index(x, y);
	match &map.tiles {
		Some(tiles) if index < i32::from(map.tile_count) => tiles[index as usize],
		_ => gs.dummy_tile,
	}
}

/// The units on (x, y), by the original's walk of the tile's units.
fn walk(gs: &GameState, x: i32, y: i32) -> Vec<i32> {
	let mut ids = Vec::new();
	if !gs.scenario.map.in_bounds(x, y) {
		return ids;
	}
	let mut next = 0;
	let mut units = Stack { next: &mut next };
	let mut id = units.first(gs, map::tile_at(gs, x, y));
	while id != -1 {
		ids.push(id);
		id = units.after(gs);
	}
	ids
}

fn text_param(es: &mut EngineState, text: &[u8]) {
	text_param_string(es, 0, text, NONE as i32, NONE as i32);
}

/// Whether the screen player has explored (x, y) where the unit is on the
/// screen: then the map is redrawn.
fn redraw_if_seen(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32) {
	if !cx.ui.unit_on_screen(cx.gs, unit, 0, 0) {
		return;
	}
	if cx.gs.tiles[map::tile_at(cx.gs, x, y)].explored & bit(screen_id(cx)) != 0 {
		cx.ui.redraw_map();
	}
}

impl Unit {
	/// A worker's jobs: its rate of work, at least 1, the same for every job;
	/// the turns left of a job at its tile, with the work of the units there on
	/// it; a turn of work, which once the units' work reaches the job's cost
	/// carries the job out; and the end of the airfield's, radar tower's and
	/// outpost's jobs, the building made and the worker gone.
	///
	/// The rate is a float of the frame's: the government's rate, half again
	/// for a civilization of fast workers, stored as a float before the rest
	/// of the arithmetic.
	pub fn job_rate(gs: &mut GameState, unit: UnitRef) -> i32 {
		let unit_data = &gs.units[unit];
		let owner = unit_data.owner;
		let leader = player(gs, owner as u32);
		let government = scenario::government(gs, leader.government);
		let mut rate = f64::from(government.worker_rate) as f32;
		let civ = scenario::civilization(gs, leader.race);
		if civ.has_civ_bonus(GameRace::INDUSTRIOUS) {
			rate = (f64::from(rate) * f64::from(FLOAT_1_5)) as f32;
		}
		let doubled = Leader::has_tech_flag(gs, owner, Tech::DOUBLE_WORK_RATE);
		let mut work = f64::from(rate);
		if doubled {
			work += work;
		}
		if leader.race != unit_data.race {
			work *= f64::from(FLOAT_HALF);
		}
		let r#type = scenario::unit_type(gs, unit_data.r#type);
		let v = ftol(work * f64::from(r#type.worker_strength.get()));
		if v < 1 { 1 } else { v }
	}

	/// The cost, of the job's TFRM record times the tile's movement cost, less
	/// the work done and the work of this turn of each unit there on the job
	/// with moves left, over the units' rates: the turns, rounded up, and one
	/// more.
	pub fn job_turns_left(cx: &mut Cx<'_>, unit: UnitRef, job: i32) -> i32 {
		let gs = &mut *cx.gs;
		let (x, y) = (gs.units[unit].x, gs.units[unit].y);
		let cost = gs.tiles[map::tile_at(gs, x, y)].movement_cost(gs);
		let mut left = job_of(gs, map_job(gs, job).worker_job).turns * cost;
		let moves_left = |gs: &GameState, other_unit: UnitRef| {
			let used = gs.units[other_unit].moves_used;
			Unit::max_move_points(gs, other_unit) - used > 0
		};
		let mut rates = Unit::job_rate(gs, unit);
		if moves_left(gs, unit) {
			left -= rates;
		}
		for id in walk(gs, x, y) {
			let Some(other_unit) = find_unit(gs, id) else {
				continue;
			};
			if gs.units[other_unit].job != job {
				continue;
			}
			left -= gs.units[other_unit].job_progress;
			if other_unit == unit {
				continue;
			}
			let rate = Unit::job_rate(gs, other_unit);
			rates += rate;
			if moves_left(gs, other_unit) {
				left -= rate;
			}
		}
		let turns = checked_div(left, rates, "Unit::job_turns_left");
		if turns * rates < left {
			turns + 2
		} else {
			turns + 1
		}
	}

	pub fn ai_do_terraform(cx: &mut Cx<'_>, unit: UnitRef, job: i32) {
		let unit_data = &cx.gs.units[unit];
		let (x, y, owner) = (unit_data.x, unit_data.y, unit_data.owner);
		let stop = |cx: &mut Cx<'_>, other_unit: UnitRef| {
			Unit::set_orders(cx, other_unit, Unit::NO_ORDERS)
		};
		if cx.gs.tiles[map::tile_at(cx.gs, x, y)].has_city() {
			stop(cx, unit);
			return;
		}
		// A computer's worker, or an automated one, stops for enemies near.
		if cx.gs.game.human_players & bit(player(cx.gs, owner as u32).id) == 0
			|| cx.gs.units[unit].automated != 0
		{
			let other = !Unit::has_ability(cx.gs, unit, UnitPrototype::HIDDEN_NATIONALITY as i32);
			let mut found = 0;
			let near = Leader::ai_check_for_enemy(
				cx.gs,
				owner,
				x as u32,
				y as u32,
				true,
				other,
				false,
				true,
				false,
				ENEMIES_KIND,
				&mut found,
			);
			if near as u8 != 0 {
				stop(cx, unit);
				return;
			}
		}

		let tile = map::tile_at(cx.gs, x, y);
		let movement = cx.gs.tiles[tile].movement_cost(cx.gs);
		let cost = job_of(cx.gs, map_job(cx.gs, job).worker_job).turns * movement;
		cx.gs.tiles[tile].terrain_type();
		let progress = cx.gs.units[unit].job_progress;
		let rate = Unit::job_rate(cx.gs, unit);
		let max = Unit::max_move_points(cx.gs, unit);
		let unit_data = &mut cx.gs.units[unit];
		unit_data.job_progress = rate + progress;
		unit_data.job = job;
		unit_data.moves_used = max;
		if cx.gs.game.active_players & bit(screen_id(cx)) != 0 {
			UnitArt::set_worker_animation(cx, unit, job as u32);
		}

		let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
		let mut done = 0;
		for id in walk(cx.gs, ux, uy) {
			if let Some(other_unit) = find_unit(cx.gs, id)
				&& cx.gs.units[other_unit].job == job
			{
				done += cx.gs.units[other_unit].job_progress;
			}
		}
		if done < cost {
			return;
		}
		// The job is done: the units on it are free of it, and those with its
		// orders stop.
		let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
		let mut next = 0;
		if cx.gs.scenario.map.in_bounds(ux, uy) {
			let mut id = Stack { next: &mut next }.first(cx.gs, map::tile_at(cx.gs, ux, uy));
			while id != -1 {
				if let Some(other_unit) = find_unit(cx.gs, id) {
					let vu = &mut cx.gs.units[other_unit];
					if vu.job == job {
						vu.job_progress = 0;
						vu.job = -1;
					}
					if vu.orders == job + Unit::FIRST_JOB {
						stop(cx, other_unit);
					}
				}
				id = Stack { next: &mut next }.after(cx.gs);
			}
		}

		let was_forest = cx.gs.tiles[tile].terrain_type() == FOREST;
		let mut removes = map_job(cx.gs, job).removes;
		let adds = map_job(cx.gs, job).adds;
		if scenario::terrain(cx.gs, cx.gs.tiles[tile].terrain_type()).worker_job == job {
			if job == TerraformImprovement::PLANT_FOREST
				&& cx.gs.tiles[tile].base_terrain() == TUNDRA
			{
				Tile::set_flags(cx, tile, FEATURES, PINE_BIT, -1, -1);
			}
			let to = cx.gs.tiles[tile].terrain_after_worker_job(cx.gs);
			Civ3World::safe_change_terrain(cx, to, x, y);
		}
		// A fortress or barricade takes the place of an airfield, radar tower
		// or outpost.
		if (job == TerraformImprovement::FORTRESS || job == TerraformImprovement::BARRICADE)
			&& cx.gs.tiles[tile].has_satellite()
		{
			if cx.gs.tiles[tile].has_airfield(0) {
				let id = cx.gs.tiles[tile].satellite_index();
				if let Some(b) = cx.gs.airbase_list.object(i32::from(id)) {
					MapBuilding::remove_airbase(cx, b, true);
				}
			}
			if cx.gs.tiles[tile].has_radar(0) {
				Civ3World::clear_tower(cx, x, y);
			}
			if cx.gs.tiles[tile].has_outpost(0) {
				Civ3World::clear_outpost(cx, x, y);
			}
		}
		if (TerraformImprovement::PLANT_FOREST..=TerraformImprovement::CLEAR_WETLANDS)
			.contains(&job)
			&& cx.gs.tiles[tile].is_landmark() as u8 != 0
		{
			cx.gs.tiles[tile].set_landmark(false);
		}
		match job {
			TerraformImprovement::MINE
			| TerraformImprovement::IRRIGATION
			| TerraformImprovement::FORTRESS
			| TerraformImprovement::BARRICADE
			| TerraformImprovement::ROAD
			| TerraformImprovement::RAILROAD
			| TerraformImprovement::PLANT_FOREST
			| TerraformImprovement::AIRFIELD
			| TerraformImprovement::RADAR_TOWER
			| TerraformImprovement::OUTPOST => cx.gs.tiles[tile].set_ruins(0),
			_ => {}
		}
		if job == TerraformImprovement::CLEAR_DAMAGE
			&& !cx.gs.tiles[tile].has_pollution(0)
			&& cx.gs.tiles[tile].has_craters(0)
		{
			removes |= CRATERS_BIT;
		}
		Tile::clear_flags(cx, tile, 0, removes, x, y);
		let at = map::tile_at(cx.gs, x, y);
		Tile::set_flags_by(cx, at, 0, adds, x, y, Some(unit));

		// A forest's first harvest gives its shields to a city of the owner's
		// near that takes them.
		if was_forest
			&& cx.gs.tiles[tile].terrain_type() != FOREST
			&& cx.gs.tiles[tile].features() & HARVESTED_BIT == 0
		{
			let map = &cx.gs.scenario.map;
			let (width, height, wraps) = (map.width, map.height, map.wrap_flags);
			let mut city = None;
			for k in 1..HARVEST_TILES {
				let (dx, dy) = neighbor_offset(k);
				let nx = wrap_coord(x + dx, width, wraps & Civ3World::WRAPS_X != 0);
				let ny = wrap_coord(y + dy, height, wraps & Civ3World::WRAPS_Y != 0);
				if !cx.gs.scenario.map.in_bounds(nx, ny) {
					continue;
				}
				if let Some(near) = city_at(cx.gs, nx, ny)
					&& i32::from(cx.gs.cities[near].owner) == owner
					&& City::can_add_shields(cx.gs, near)
				{
					city = Some(near);
					break;
				}
			}
			let shields = cx.gs.scenario.rules.forest_shields;
			if let Some(city) = city
				&& shields > 0
			{
				cx.gs.cities[city].status |= City::OUTSIDE_SHIELDS;
				let sum = cx.gs.scenario.rules.forest_shields + cx.gs.cities[city].shields;
				cx.gs.cities[city].shields = if sum < City::order_cost(cx.gs, city) {
					sum
				} else {
					City::order_cost(cx.gs, city)
				};
				if owner == cx.ui.screen_player() {
					let name = cx.gs.cities[city].name.view().to_vec();
					text_param(cx.es, &name);
					text_param_int(cx.es, 0, cx.gs.scenario.rules.forest_shields);
					cx.ui.map_message(cx.gs, cx.es, x, y, STR_HARVEST_FOREST, 1);
				}
			}
			Tile::set_flags(cx, tile, FEATURES, HARVESTED_BIT, -1, -1);
		}
		redraw_if_seen(cx, unit, x, y);
		UnitArt::clear_worker_animation(cx.gs, unit);
	}

	/// The worker's player's new building at its place, then the worker gone.
	pub fn build_airfield(cx: &mut Cx<'_>, unit: UnitRef) {
		let unit_data = &cx.gs.units[unit];
		let (owner, x, y) = (unit_data.owner, unit_data.x, unit_data.y);
		Leader::init_airbase(cx, owner, x, y, NONE as i32, true);
		let (x, y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
		redraw_if_seen(cx, unit, x, y);
		Unit::kill(cx, unit, 0, true, false, false, false, false, false);
	}

	pub fn build_radar_tower(cx: &mut Cx<'_>, unit: UnitRef) {
		let unit_data = &cx.gs.units[unit];
		let (owner, x, y) = (unit_data.owner, unit_data.x, unit_data.y);
		Leader::init_radar_tower(cx, owner, x, y, NONE as i32);
		let (x, y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
		redraw_if_seen(cx, unit, x, y);
		Unit::kill(cx, unit, 0, true, false, false, false, false, false);
	}

	pub fn build_outpost(cx: &mut Cx<'_>, unit: UnitRef) {
		let unit_data = &cx.gs.units[unit];
		let (owner, x, y) = (unit_data.owner, unit_data.x, unit_data.y);
		Leader::init_outpost(cx, owner, x, y, NONE as i32);
		let (x, y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
		redraw_if_seen(cx, unit, x, y);
		Unit::kill(cx, unit, 0, true, false, false, false, false, false);
	}
}

impl Leader {
	/// Its workers' jobs: whether it can do a job at (x, y), by the job's own
	/// conditions, the tech, the overlays the job needs and conflicts with, the
	/// territory and terrain of a job that changes it, and its resources; with
	/// `ask`, the screen player outside a network game confirms a job that
	/// replaces an improvement or builds by a colony. Whether a city of its
	/// connected to (x, y) has each resource the job needs.
	///
	/// The popup form is the game's, which the original looks up first.
	pub fn can_terraform(
		cx: &mut Cx<'_>,
		player: i32,
		job: i32,
		x: i32,
		y: i32,
		ask: bool,
	) -> bool {
		let mut form = Popup::new(cx, PopupKind::Shared);
		let can = can_do_job(cx, &mut form, player, job, x, y, ask);
		form.release(cx);
		can
	}

	pub fn has_terraforming_resources_at(
		gs: &mut GameState,
		player: i32,
		job: i32,
		x: i32,
		y: i32,
	) -> bool {
		if job == TerraformImprovement::ROAD {
			return true;
		}
		let id = crate::state::player(gs, player as u32).id;
		for k in 0..2 {
			let resource = job_of(gs, job).required_resources[k];
			if resource == -1 {
				continue;
			}
			let mut found = false;
			let mut i = 0;
			while !found && i <= gs.city_list.last {
				let city = gs.city_list.object(i);
				i += 1;
				let Some(city) = city else {
					continue;
				};
				if i32::from(gs.cities[city].owner) != id {
					continue;
				}
				found = PathManager::is_city_connected_to(gs, city, x, y)
					&& City::has_resource(gs, city, job_of(gs, job).required_resources[k]);
			}
			if !found {
				return false;
			}
		}
		true
	}
}

/// can_terraform with its popup form.
fn can_do_job(
	cx: &mut Cx<'_>,
	form: &mut Popup,
	player: i32,
	job: i32,
	x: i32,
	y: i32,
	ask: bool,
) -> bool {
	fn at(gs: &GameState, x: i32, y: i32) -> &Tile {
		&gs.tiles[map::tile_at(gs, x, y)]
	}
	fn terrain_at(gs: &GameState, x: i32, y: i32) -> &TerrainInfo {
		scenario::terrain(gs, at(gs, x, y).terrain_type())
	}
	let p_id = crate::state::player(cx.gs, player as u32).id;
	let tile = |gs| at(gs, x, y);
	let territory = |gs| at(gs, x, y).territory();
	let terrain = |gs| terrain_at(gs, x, y);
	let gs = &*cx.gs;
	match job {
		TerraformImprovement::AIRFIELD | TerraformImprovement::OUTPOST => {
			if territory(gs) != 0 && i32::from(territory(gs)) != p_id {
				return false;
			}
			let allowed = if job == TerraformImprovement::AIRFIELD {
				terrain(gs).allow_airfields
			} else {
				terrain(gs).allow_outposts
			};
			if allowed == 0 {
				return false;
			}
		}
		TerraformImprovement::RADAR_TOWER => {
			if i32::from(territory(gs)) != p_id || terrain(gs).allow_radar_towers == 0 {
				return false;
			}
		}
		TerraformImprovement::MINE => {
			if tile(gs).mining_bonus(gs) as u32 == 0 {
				return false;
			}
		}
		TerraformImprovement::IRRIGATION => {
			if tile(gs).irrigation_bonus(gs) == 0 {
				return false;
			}
			if !Civ3World::adjacent_to_fresh_water(gs, x, y, true) {
				// Away from fresh water, a tech of the player's must carry it.
				let techs = gs.scenario.tech_count;
				let known_by = gs.game.players_with_tech.as_deref().unwrap_or_default();
				let mut known = false;
				let mut t = 0;
				while !known && t < techs {
					known = scenario::tech(gs, t).flags & Tech::IRRIGATION_ANYWHERE != 0
						&& known_by[t as usize] as u32 & bit(p_id) != 0;
					t += 1;
				}
				if !known {
					return false;
				}
			}
		}
		TerraformImprovement::ROAD | TerraformImprovement::RAILROAD => {
			if tile(gs).road_bonus(gs) as u32 == 0 {
				return false;
			}
		}
		TerraformImprovement::CLEAR_DAMAGE => {
			if !tile(gs).can_be_cleaned_up(0) {
				return false;
			}
		}
		TerraformImprovement::FORTRESS => {
			if terrain(gs).allow_forts == 0 {
				return false;
			}
		}
		TerraformImprovement::BARRICADE
			if (terrain(gs).allow_forts == 0
				|| !tile(gs).has_fortress(0)
				|| tile(gs).has_barricade(0)) =>
		{
			return false;
		}
		_ => {}
	}

	if tile(gs).has_city() {
		return false;
	}
	// The tech count itself, as an index, counts as one not known.
	let tech = job_of(gs, job).required_tech;
	if tech != -1 {
		let known_by = gs.game.players_with_tech.as_deref().unwrap_or_default();
		if tech == gs.scenario.tech_count || known_by[tech as u32 as usize] as u32 & bit(p_id) == 0
		{
			return false;
		}
	}
	let overlays = |gs| at(gs, x, y).overlays(0);
	if overlays(gs) & map_job(gs, job).adds != 0 {
		return false;
	}
	let needs = map_job(gs, job).needs;
	if overlays(gs) & needs != needs {
		return false;
	}
	if map_job(gs, job).terrain_change_to != -1 {
		let holder = territory(gs);
		if i32::from(holder) != p_id && holder != 0 {
			return false;
		}
		if terrain(gs).worker_job != job {
			return false;
		}
	}
	if !Leader::has_terraforming_resources_at(cx.gs, player, job, x, y) {
		return false;
	}
	if is_multiplayer(cx.gs) || !ask || cx.ui.screen_player() != p_id {
		return true;
	}

	// The screen player confirms the improvements the job replaces, each
	// job's that adds one of them, or a building by a colony.
	let confirmed = |cx: &mut Cx<'_>, form: &mut Popup| {
		form.text(cx, STR_MIMIMI, NONE as i32, None, 0);
		form.show(cx) as u32 != 0
	};
	let removes = map_job(cx.gs, job).removes;
	let replaced = at(cx.gs, x, y).overlays(0) & removes;
	if replaced != 0 {
		for j in 0..TerraformImprovement::COUNT {
			if map_job(cx.gs, j).adds & replaced == 0 {
				continue;
			}
			let name = job_of(cx.gs, j).name.view().to_vec();
			text_param(cx.es, &name);
			if !confirmed(cx, form) {
				return false;
			}
		}
		return true;
	}
	if !at(cx.gs, x, y).has_colony() {
		return true;
	}
	if job != TerraformImprovement::AIRFIELD
		&& job != TerraformImprovement::RADAR_TOWER
		&& job != TerraformImprovement::OUTPOST
	{
		return true;
	}
	// The colony's label, where the text buffer has it; else the parameter
	// is left as it was, as text_param_string leaves it for a null text.
	if let Some(label) = crate::state::labels::get(cx.gs, cx.es, labels::COLONY) {
		let label = label.to_vec();
		text_param(cx.es, &label);
	}
	confirmed(cx, form)
}

impl Civ3World {
	/// The terrain of (x, y) changed: set (the tile's change_terrain), and
	/// where its base terrain changes, set back unless each of the four groups
	/// of tiles whose corner it is has four base terrains; else its neighbours
	/// drawn anew.
	///
	/// The tile's lookups but the change's own are the original's inlined ones,
	/// of the game's map; the neighbours' wrap and bounds are of the map's.
	pub fn safe_change_terrain(cx: &mut Cx<'_>, terrain: i32, x: i32, y: i32) {
		let old_base = cx.gs.tiles[tile_inline(cx.gs, x, y)].base_terrain();
		let old_terrain = cx.gs.tiles[map::tile_at(cx.gs, x, y)].terrain_type();
		let t = tile_inline(cx.gs, x, y);
		Tile::change_terrain(cx, t, terrain, x, y);
		if cx.gs.tiles[map::tile_at(cx.gs, x, y)].base_terrain() == old_base {
			return;
		}
		let mut kept = true;
		let mut k = 0;
		while kept && k < 4 {
			kept = Civ3World::corner_base_terrains(cx.gs, x + k / 2 - (k & 1), y + (k + 1) / 2 - 1)
				>= 4;
			k += 1;
		}
		if !kept {
			let t = map::tile_at(cx.gs, x, y);
			Tile::change_terrain(cx, t, old_terrain, x, y);
			return;
		}
		let neighbours = |cx: &mut Cx<'_>, set: bool| {
			for k in 1..9 {
				let (dx, dy) = neighbor_offset(k);
				let map = &cx.gs.scenario.map;
				let nx = wrap_coord(dx + x, map.width, map.wrap_flags & Civ3World::WRAPS_X != 0);
				let ny = wrap_coord(dy + y, map.height, map.wrap_flags & Civ3World::WRAPS_Y != 0);
				if !map.in_bounds(nx, ny) {
					continue;
				}
				let neighbor = map::tile_at(cx.gs, nx, ny);
				if set {
					Tile::set_flags(cx, neighbor, FEATURES, REDRAW_BIT, -1, -1);
				} else {
					Tile::clear_flags(cx, neighbor, FEATURES, REDRAW_BIT, -1, -1);
				}
			}
		};
		neighbours(cx, true);
		Civ3World::fix_world(cx);
		neighbours(cx, false);
	}

	/// How many base terrains the four tiles around the corner at (x, y) have:
	/// those at (x, y - 1), (x - 1, y), (x + 1, y) and (x, y + 1), a coast's
	/// (11) where off the map, unwrapped. The corners' tiles by i: x + i / 2 -
	/// i % 2 and y + (i + 1) / 2 - 1. The original counts the base terrains in
	/// an array of 14 on its frame, which a base terrain of 14 or 15, of no
	/// TERR record, would run past.
	pub fn corner_base_terrains(gs: &GameState, x: i32, y: i32) -> i32 {
		let map = &gs.scenario.map;
		let mut counts = [0i32; 16];
		for i in 0..4 {
			let (tx, ty) = (x + i / 2 - (i & 1), y + (i + 1) / 2 - 1);
			let mut base = COAST;
			if map.in_bounds(tx, ty) {
				base = gs.tiles[map.tile_xy(tx, ty)].base_terrain();
			}
			counts[(base as u32 & 15) as usize] += 1;
		}
		counts[..14].iter().filter(|&&n| n != 0).count() as i32
	}
}

impl Tile {
	/// The overlay bits a worker's job adds: for kind 0, an airfield's,
	/// outpost's or radar tower's makes its object (the unit's job's end), then
	/// the tile's set_flags.
	pub fn set_flags_by(
		cx: &mut Cx<'_>,
		tile: TileRef,
		kind: i32,
		mask: u32,
		x: i32,
		y: i32,
		unit: Option<UnitRef>,
	) {
		if kind == 0 {
			let u = || unit.expect("the worker whose job adds a building");
			if mask & AIRFIELD_BIT != 0 {
				Unit::build_airfield(cx, u());
			}
			if mask & OUTPOST_BIT != 0 {
				Unit::build_outpost(cx, u());
			}
			if mask & RADAR_BIT != 0 {
				Unit::build_radar_tower(cx, u());
			}
		}
		Tile::set_flags(cx, tile, kind, mask, x, y);
	}
}
