//! The tile's construction, reset and records, and its volcano's and its
//! effects.

use civ3_base::layout::SavedRange;
use civ3_base::x86::divide_error;
use civ3_base::{record_code, saved, vtable};
use civ3_engine::animation::Animation;

use crate::engine::graphics::animation::UnitArtEffects;
use crate::engine::graphics::unit_art::AnimationAt;
use crate::map::tile_methods::{
	AsBase, TileCalls, base_change_terrain_in, convert_old_bit_data_in, set_terrain_in,
};
use crate::map::{Tile, TileRef};
use crate::object_lifetimes::{
	construct_dataio, destruct_dataio, place_of, read_record_at, save_tail, set_block_at,
	write_record_at,
};
use crate::source_literals::STR_TILE;
use crate::state::{Cx, GameState};
use crate::tile_effect::TileEffect;

const VOLCANO_SHAKE: [i32; 16] = [0, 0, -11, 11, -15, 16, 6, -12, 6, 11, 0, 2, 16, 22, 11, 8];

const RIVER_FEATURES: u32 = 0x0f00_0000;
const NOWHERE: i32 = -1;
const FIRST_MAJOR_WITH_VERSION: i32 = 0x16;
const FIRST_MINOR_WITHOUT_GAP: i32 = 8;
const GAP_BEFORE_VIEW: u32 = 12;
const RANDOM_START_KIND: i32 = 3;
const EFFECT_DIRECTION: i32 = 5;

const BLOCKS: [SavedRange; 4] = [
	saved!(Tile, "rivers", "ruins"),
	saved!(Tile, "flags", "flags"),
	saved!(Tile, "volcano_state", "volcano_state"),
	saved!(Tile, "explored", "radar_cover"),
];

/// The tile's effect removed from the animator, and none.
fn remove_effect(cx: &mut Cx<'_>, tile: TileRef) {
	if let Some(effect) = cx.gs.tiles[tile].effect {
		cx.ui.remove_tile_effect(cx.gs, cx.es, effect);
	}
	cx.gs.tiles[tile].effect = None;
}

/// The base's reset: its fields, the version and the terrain, its virtual
/// calls by `c`.
fn base_reset_in<C: TileCalls + ?Sized>(c: &mut C, tile_ref: TileRef, r#type: i32) {
	// set_version stores 0 for any value outside 2..4.
	c.gs().tiles[tile_ref].set_version(6);
	c.gs().tiles[tile_ref].rivers = 0;
	c.clear_flags(
		tile_ref,
		Tile::FEATURES as i32,
		RIVER_FEATURES,
		NOWHERE,
		NOWHERE,
	);
	if c.gs().tiles[tile_ref].terrain_type() == Tile::FLOOD_PLAIN {
		set_terrain_in(c, tile_ref, Tile::DESERT);
	}
	{
		let tile = &mut c.gs().tiles[tile_ref];
		tile.territory = 0;
		tile.resource = -1;
		tile.stack_index = -1;
		tile.art_vert = 0;
		tile.old_flags = 0;
		tile.flags = [0; 3];
		tile.barbarian_camp_id = -1;
		tile.city_index = -1;
		tile.satellite_index = -1;
		tile.continent = -1;
		tile.victory_location = -1;
		tile.ruins = 0;
		tile.version = Tile::CURRENT_VERSION;
	}
	base_change_terrain_in(c, tile_ref, r#type);
	c.gs().tiles[tile_ref].set_volcano_state(0);
	c.gs().tiles[tile_ref].shake = 0;
}

impl Tile {
	/// The base: no terrain flags, then its reset to ocean, through the base's
	/// methods (its vtable is the base's while it is made).
	pub fn construct_base(gs: &mut GameState, tile: TileRef) {
		gs.tiles[tile].vtable = vtable!(TILE_BASE_VTABLE);
		// Reset checks for flood plain before clearing flags.
		gs.tiles[tile].flags[Tile::TERRAIN] = 0;
		base_reset_in(&mut AsBase(gs), tile, Tile::OCEAN);
	}

	/// The tile: its base, its DataIO ("TILE") and no effect.
	pub fn construct(gs: &mut GameState, tile: TileRef) {
		Tile::construct_base(gs, tile);
		let tile_data = &mut gs.tiles[tile];
		construct_dataio(&mut tile_data.io);
		tile_data.io.vtable = vtable!(TILE_DATAIO_VTABLE);
		tile_data.vtable = vtable!(TILE_VTABLE);
		tile_data.effect = None;
		tile_data.io.fourcc = record_code(STR_TILE, true);
	}

	/// The base's fields, the version and the terrain, its calls through the
	/// tile's vtable.
	pub fn base_reset(cx: &mut Cx<'_>, tile: TileRef, r#type: i32) {
		base_reset_in(cx, tile, r#type);
	}

	/// The players' view of it cleared and its effect released, then the
	/// base's.
	pub fn reset(cx: &mut Cx<'_>, tile: TileRef, r#type: i32) {
		if cx.gs.tiles[tile].vtable != vtable!(TILE_VTABLE) {
			return Tile::base_reset(cx, tile, r#type);
		}
		{
			let tile_data = &mut cx.gs.tiles[tile];
			tile_data.explored = 0;
			tile_data.visible = [0; 3];
			tile_data.sight_mask = 0;
			tile_data.visible_by_recon = 0;
			tile_data.radar_cover = 0;
			tile_data.seen_overlays = [0; 32];
			tile_data.city_area = -1;
			tile_data.connected_city = [-1; 32];
		}
		remove_effect(cx, tile);
		Tile::base_reset(cx, tile, r#type);
	}

	/// The destructor: its effect released, then its bases' (the DataIO's, then
	/// the base's).
	pub fn destroy(cx: &mut Cx<'_>, tile: TileRef) {
		remove_effect(cx, tile);
		let tile_data = &mut cx.gs.tiles[tile];
		destruct_dataio(&mut tile_data.io);
		tile_data.vtable = vtable!(TILE_BASE_VTABLE);
	}

	/// Its animated effect of `kind`: the old one removed, a new one made at
	/// (x, y), its art loaded and placed, from a random frame of its kind 3
	/// with `random_start`, and linked at the end of the effects' list.
	pub fn start_effect(
		cx: &mut Cx<'_>,
		tile: TileRef,
		kind: i32,
		x: i32,
		y: i32,
		random_start: u8,
	) {
		remove_effect(cx, tile);
		let made = TileEffect {
			animation: Animation::new(cx.es),
			..TileEffect::default()
		};
		let e = cx.gs.tile_effect_arena.insert(made);
		cx.gs.tiles[tile].effect = Some(e);
		{
			let effect = &mut cx.gs.tile_effect_arena[e];
			effect.x = x;
			effect.y = y;
			effect.expires_at_ms = 0;
			effect.random_start = random_start;
			effect.kind = kind;
			effect.next = None;
			effect.prev = None;
		}
		civ3_engine::unit_art::UnitArt::load_effect(cx, AnimationAt::TileEffect(e), kind);
		let px = (x << 7) / 2;
		let py = (y << 6) / 2;
		let animation = &mut cx.gs.tile_effect_arena[e].animation;
		animation.status.tile_y = y;
		animation.status.tile_x = x;
		animation.set_current_xy(px, py);
		animation.set_requested_xy(px, py);
		animation.status.required_direction = EFFECT_DIRECTION;
		if random_start != 0 {
			animation.status.current_animation = RANDOM_START_KIND;
			// An effect whose art did not load has no frames, and ends the
			// game as the original's divide of none does, where the
			// original reads its frames through the null art.
			let frames = animation.info.map_or(0, |info| {
				cx.es.unit_type_arts[info].anim_length(RANDOM_START_KIND)
			});
			let r = cx.es.rand.rand() as i32;
			if frames == 0 {
				divide_error("Tile::start_effect");
			}
			let animation = &mut cx.gs.tile_effect_arena[e].animation;
			animation.frame = r % frames;
			animation.status.set_required_animation(0);
		}
		let Some(mut last) = cx.gs.tile_effects else {
			cx.gs.tile_effects = Some(e);
			return;
		};
		while let Some(next) = cx.gs.tile_effect_arena[last].next {
			last = next;
		}
		cx.gs.tile_effect_arena[last].next = Some(e);
		cx.gs.tile_effect_arena[e].prev = Some(last);
	}

	/// Its effect removed from the animator, and none.
	pub fn stop_effect(cx: &mut Cx<'_>, tile: TileRef) {
		remove_effect(cx, tile);
	}

	/// Whether its terrain is a volcano (0x005da570).
	pub fn is_volcano(&self) -> bool {
		self.terrain_type() == Tile::VOLCANO
	}

	/// A volcano's erupting effect (its smoke's or lava's art, 9 or 10) shaking
	/// `x` sideways by the shake's offset by the tile's shake (0x005da590). The
	/// animator draws what is on the tile there.
	pub fn volcano_offset(&self, gs: &GameState, x: &mut i32) {
		const SMOKE: i32 = 9;
		const LAVA: i32 = 10;
		let Some(effect) = self.effect else {
			return;
		};
		let kind = gs.tile_effect_arena[effect].kind;
		if kind != SMOKE && kind != LAVA {
			return;
		}
		if !self.is_volcano() {
			return;
		}
		// The shake is the renderer's four corner bits (0 to 15), which only
		// its volcano's draw writes and the reset clears; no record holds it.
		let shake = VOLCANO_SHAKE[self.shake as usize];
		*x += shake;
	}
}

/// The tile's records' size, their headers included.
pub fn tile_record_size(gs: &mut GameState, tile: TileRef) -> u32 {
	let mut total = 0u32;
	for range in &BLOCKS {
		let tile_data = &mut gs.tiles[tile];
		set_block_at(&mut tile_data.io, place_of(tile), range);
		total = total.wrapping_add(tile_data.io.block_record_size());
	}
	total
}

fn read_tile_record(gs: &mut GameState, tile: TileRef, range: &SavedRange, bytes: &[u8]) -> u32 {
	let tile_data = &mut gs.tiles[tile];
	let mut io = tile_data.io;
	let n = read_record_at(&mut io, place_of(tile), &mut *tile_data, range, bytes);
	tile_data.io = io;
	n
}

/// The tile's records read from `bytes`: up to four, as the record's
/// version has them; the first tile latches tile_record_version.
pub fn tile_read(cx: &mut Cx<'_>, tile: TileRef, bytes: &[u8]) -> u32 {
	let previous_terrain = cx.gs.tiles[tile].flags[Tile::TERRAIN];
	let n = read_tile_record(cx.gs, tile, &BLOCKS[0], bytes);
	if n == 0 {
		return 0;
	}
	let gs = &mut *cx.gs;
	if gs.save_major < FIRST_MAJOR_WITH_VERSION {
		gs.tiles[tile].version = 0;
	}
	let known = gs.tile_record_version;
	let version = gs.tiles[tile].version;
	if i32::from(version) == known {
		if known == -1 {
			gs.tile_record_version = 0;
		}
	} else if known != -1 {
		gs.tiles[tile].version = known as i8;
	} else {
		gs.tile_record_version = i32::from(version.max(0));
	}
	let mut offset = n;
	if gs.tiles[tile].version >= 3 {
		let r = read_tile_record(gs, tile, &BLOCKS[1], save_tail(bytes, n));
		if r == 0 {
			return 0;
		}
		offset += r;
	}
	if gs.tiles[tile].version >= 5 {
		let r = read_tile_record(gs, tile, &BLOCKS[2], save_tail(bytes, offset));
		if r == 0 {
			return 0;
		}
		offset += r;
	}
	remove_effect(cx, tile);
	let gs = &mut *cx.gs;
	if gs.tiles[tile].version >= Tile::CURRENT_VERSION && gs.save_minor < FIRST_MINOR_WITHOUT_GAP {
		offset += GAP_BEFORE_VIEW;
	}
	let old_format = gs.scenario.old_format != 0;
	convert_old_bit_data_in(cx, tile, old_format);
	let gs = &mut *cx.gs;
	if !gs.tiles[tile].has_valid_terrain(gs.scenario.terrain_count) {
		gs.tiles[tile].flags[Tile::TERRAIN] = previous_terrain;
		return 0;
	}
	let r = read_tile_record(gs, tile, &BLOCKS[3], save_tail(bytes, offset));
	if r == 0 {
		return 0;
	}
	gs.tiles[tile].stack_index = -1;
	r + offset
}

/// The tile's four fixed-size records written at `bytes`.
pub fn tile_write(gs: &mut GameState, tile: TileRef, bytes: &mut [u8]) -> u32 {
	let tile_data = &mut gs.tiles[tile];
	let mut io = tile_data.io;
	let mut written = 0;
	// A constant range lets the field writer discard the other blocks at compile time.
	let mut write = {
		#[inline(always)]
		|range| {
			written += write_record_at(
				&mut io,
				place_of(tile),
				tile_data,
				range,
				&mut bytes[written as usize..],
			);
		}
	};
	write(&BLOCKS[0]);
	write(&BLOCKS[1]);
	write(&BLOCKS[2]);
	write(&BLOCKS[3]);
	tile_data.io = io;
	written
}
