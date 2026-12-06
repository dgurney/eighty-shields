//! The tile's construction, reset and records, and its volcano's and its
//! effects.

use civ3_base::layout::SavedRange;
use civ3_base::x86::divide_error;
use civ3_base::{literal, record_code, saved, vtable};
use civ3_engine::animation::Animation;

use crate::engine::graphics::animation::UnitArtEffects;
use crate::engine::graphics::unit_art::AnimationAt;
use crate::map::tile_methods::{
	AsBase, TileCalls, base_set_terrain_at_in, set_terrain_in, upgrade_in,
};
use crate::map::{Tile, TileRef};
use crate::object_lifetimes::{
	construct_dataio, destruct_dataio, place_of, read_record_at, save_tail, set_block_at,
	write_record_at,
};
use crate::source_literals::str_tile;
use crate::state::{Cx, GameState};
use crate::tile_effect::TileEffect;

literal!(volcano_shake: [i32; 16] = [0, 0, -11, 11, -15, 16, 6, -12, 6, 11, 0, 2, 16, 22, 11, 8]);

const river_features: u32 = 0x0f00_0000;
const nowhere: u32 = 0xFFFF_FFFF;
const first_major_with_version: i32 = 0x16;
const first_minor_without_gap: i32 = 8;
const gap_before_view: u32 = 12;
const random_start_kind: u32 = 3;
const effect_direction: i32 = 5;

const blocks: [SavedRange; 4] = [
	saved!(Tile, "rivers", "unknown_24"),
	saved!(Tile, "flags", "flags"),
	saved!(Tile, "unknown_34", "unknown_34"),
	saved!(Tile, "explored", "radar_cover"),
];

/// The tile's effect removed from the animator, and none.
fn remove_effect(cx: &mut Cx<'_>, t: TileRef) {
	if let Some(effect) = cx.gs.tiles[t].effect {
		cx.ui.remove_tile_effect(cx.gs, cx.es, effect);
	}
	cx.gs.tiles[t].effect = None;
}

/// The base's reset: its fields, the version and the terrain, its virtual
/// calls by `c`.
fn base_reset_in<C: TileCalls + ?Sized>(c: &mut C, t: TileRef, r#type: i32) {
	// set_stage stores 0 for any value outside 2..4.
	c.gs().tiles[t].set_stage(6);
	c.gs().tiles[t].rivers = 0;
	c.clear_flags(
		t,
		Tile::features as i32,
		river_features,
		nowhere as i32,
		nowhere as i32,
	);
	if c.gs().tiles[t].terrain_type() as u32 == Tile::flood_plain as u32 {
		set_terrain_in(c, t, Tile::desert);
	}
	{
		let tile = &mut c.gs().tiles[t];
		tile.territory = 0;
		tile.resource = -1;
		tile.unit = -1;
		tile.art = 0;
		tile.old_flags = 0;
		for k in 0..3 {
			tile.flags[k] = 0;
		}
		tile.barbarian_tribe = -1;
		tile.city = -1;
		tile.building = -1;
		tile.landmass = -1;
		tile.victory_location = -1;
		tile.unknown_24 = 0;
		tile.version = Tile::current_version;
	}
	base_set_terrain_at_in(c, t, r#type, -1, -1);
	c.gs().tiles[t].set_unknown_34(0);
	c.gs().tiles[t].shake = 0;
}

impl Tile {
	/// The base: no terrain flags, then its reset to ocean, through the base's
	/// methods (its vtable is the base's while it is made).
	pub fn construct_base(gs: &mut GameState, tile: TileRef) {
		gs.tiles[tile].vtable = vtable!(tile_base_vtable);
		// Reset checks for flood plain before clearing flags.
		gs.tiles[tile].flags[Tile::terrain] = 0;
		base_reset_in(&mut AsBase(gs), tile, Tile::ocean);
	}

	/// The tile: its base, its DataIO ("TILE") and no effect.
	pub fn construct(gs: &mut GameState, tile: TileRef) {
		Tile::construct_base(gs, tile);
		let t = &mut gs.tiles[tile];
		construct_dataio(&mut t.io);
		t.io.vtable = vtable!(tile_dataio_vtable);
		t.vtable = vtable!(tile_vtable);
		t.effect = None;
		t.io.fourcc = record_code(str_tile.get(), true);
	}

	/// The base's fields, the version and the terrain, its calls through the
	/// tile's vtable.
	pub fn base_reset(cx: &mut Cx<'_>, tile: TileRef, r#type: i32) {
		base_reset_in(cx, tile, r#type);
	}

	/// The players' view of it cleared and its effect released, then the
	/// base's.
	pub fn reset(cx: &mut Cx<'_>, tile: TileRef, r#type: i32) {
		if cx.gs.tiles[tile].vtable != vtable!(tile_vtable) {
			return Tile::base_reset(cx, tile, r#type);
		}
		{
			let t = &mut cx.gs.tiles[tile];
			t.explored = 0;
			for k in 0..3 {
				t.visible[k] = 0;
			}
			t.sight_mask = 0;
			t.visible_by_recon = 0;
			t.radar_cover = 0;
			for k in 0..32 {
				t.seen_overlays[k] = 0;
			}
			t.city_area = -1;
			for k in 0..32 {
				t.connected_city[k] = -1;
			}
		}
		remove_effect(cx, tile);
		Tile::base_reset(cx, tile, r#type);
	}

	/// The destructor: its effect released, then its bases' (the DataIO's, then
	/// the base's).
	pub fn destroy(cx: &mut Cx<'_>, tile: TileRef) {
		remove_effect(cx, tile);
		let t = &mut cx.gs.tiles[tile];
		destruct_dataio(&mut t.io);
		t.vtable = vtable!(tile_base_vtable);
	}

	/// Its animated effect of `kind`: the old one removed, a new one made at
	/// (x, y), its art loaded and placed, from a random frame of its kind 3
	/// with `random_start`, and linked at the end of the effects' list. The
	/// last argument is unread.
	pub fn start_effect(
		cx: &mut Cx<'_>,
		tile: TileRef,
		kind: i32,
		x: i32,
		y: i32,
		random_start: u8,
		unread: i32,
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
			effect.unknown_194 = 0;
			effect.random_start = random_start;
			effect.kind = kind;
			effect.next = None;
			effect.prev = None;
		}
		civ3_engine::unit_art::UnitArt::load_effect(cx, AnimationAt::tile_effect(e), kind);
		let halved = |v: i32| ((v as u32).wrapping_sub((v >> 31) as u32) as i32) >> 1;
		let px = halved(((x as u32) << 7) as i32);
		let py = halved(((y as u32) << 6) as i32);
		let a = &mut cx.gs.tile_effect_arena[e].animation;
		a.tile_y = y;
		a.tile_x = x;
		a.set_position(px, py);
		a.set_target(px, py);
		a.direction = effect_direction;
		if random_start != 0 {
			a.kind = random_start_kind as i32;
			// An effect whose art did not load has no frames, and ends the
			// game as the original's divide of none does, where the
			// original reads its frames through the null art.
			let frames = a.info.map_or(0, |info| {
				cx.es.unit_type_arts[info].frame_count(random_start_kind as i32)
			});
			let r = cx.es.rand.rand() as i32;
			if frames == 0 {
				divide_error("Tile::start_effect");
			}
			let a = &mut cx.gs.tile_effect_arena[e].animation;
			a.frame = r % frames;
			a.queued_kind = 0;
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
		self.terrain_type() as u32 == Tile::volcano as u32
	}

	/// A volcano's erupting effect (its smoke's or lava's art, 9 or 10) shaking
	/// `x` sideways by the shake's offset by the tile's shake (0x005da590). The
	/// animator draws what is on the tile there.
	pub fn volcano_offset(&self, gs: &GameState, x: &mut i32, y: &mut i32) {
		const smoke: i32 = 9;
		const lava: i32 = 10;
		let Some(effect) = self.effect else {
			return;
		};
		let kind = gs.tile_effect_arena[effect].kind;
		if kind != smoke && kind != lava {
			return;
		}
		if self.terrain_type() as u32 != Tile::volcano as u32 {
			return;
		}
		// The shake is the renderer's four corner bits (0 to 15), which only
		// its volcano's draw writes and the reset clears; no record holds it.
		let shake = volcano_shake.get()[self.shake as usize];
		*x = (*x as u32).wrapping_add(shake as u32) as i32;
	}
}

/// The tile's records' size, their headers included.
pub fn tile_record_size(gs: &mut GameState, tile: TileRef) -> u32 {
	let mut total = 0u32;
	for range in &blocks {
		let t = &mut gs.tiles[tile];
		set_block_at(&mut t.io, place_of(tile), range);
		total = total.wrapping_add(t.io.block_record_size());
	}
	total
}

fn read_tile_record(gs: &mut GameState, tile: TileRef, range: &SavedRange, bytes: &[u8]) -> u32 {
	let t = &mut gs.tiles[tile];
	let mut io = t.io;
	let n = read_record_at(&mut io, place_of(tile), &mut *t, range, bytes);
	t.io = io;
	n
}

/// The tile's records read from `bytes`: up to four, as the record's
/// version has them; the first tile latches tile_record_version.
pub fn tile_read(cx: &mut Cx<'_>, tile: TileRef, bytes: &[u8]) -> u32 {
	let previous_terrain = cx.gs.tiles[tile].flags[Tile::terrain];
	let n = read_tile_record(cx.gs, tile, &blocks[0], bytes);
	if n == 0 {
		return 0;
	}
	let gs = &mut *cx.gs;
	if gs.save_major < first_major_with_version {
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
		gs.tile_record_version = if version > 0 { i32::from(version) } else { 0 };
	}
	let mut offset = n;
	if gs.tiles[tile].version >= 3 {
		let r = read_tile_record(gs, tile, &blocks[1], save_tail(bytes, n));
		if r == 0 {
			return 0;
		}
		offset += r;
	}
	if gs.tiles[tile].version >= 5 {
		let r = read_tile_record(gs, tile, &blocks[2], save_tail(bytes, offset));
		if r == 0 {
			return 0;
		}
		offset += r;
	}
	remove_effect(cx, tile);
	let gs = &mut *cx.gs;
	if gs.tiles[tile].version >= Tile::current_version && gs.save_minor < first_minor_without_gap {
		offset += gap_before_view;
	}
	let old_format = gs.scenario.old_format != 0;
	upgrade_in(cx, tile, old_format);
	let gs = &mut *cx.gs;
	if !gs.tiles[tile].has_valid_terrain(gs.scenario.terrain_count) {
		gs.tiles[tile].flags[Tile::terrain] = previous_terrain;
		return 0;
	}
	let r = read_tile_record(gs, tile, &blocks[3], save_tail(bytes, offset));
	if r == 0 {
		return 0;
	}
	gs.tiles[tile].unit = -1;
	r + offset
}

/// The tile's records written at `bytes`: the bytes written, up to a
/// record whose write fails.
pub fn tile_write(gs: &mut GameState, tile: TileRef, bytes: &mut [u8]) -> u32 {
	let mut written = 0u32;
	for range in &blocks {
		let t = &mut gs.tiles[tile];
		let mut io = t.io;
		let n = write_record_at(
			&mut io,
			place_of(tile),
			&*t,
			range,
			&mut bytes[written as usize..],
		);
		t.io = io;
		if n == 0 {
			return written;
		}
		written += n;
	}
	written
}
