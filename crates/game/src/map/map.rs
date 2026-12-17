//! The map's coordinate and tile helpers: the vtable's lookups, distances,
//! the tiles around a tile and the city on one. The most called of them, the
//! tile lookups, the wraps around the map's edges and the bounds check, are
//! `Civ3World`'s own (`crate::map`). Coordinates are signed, and their arithmetic
//! wraps, as the original's does.

use civ3_base::x86::{divide_error, wrapping_abs};

use crate::city::CityRef;
use crate::map::{Civ3World, ContinentRef, TileRef};
use crate::state::{GameState, find_city};

/// How far apart two coordinates are on a map `size` tiles across: the
/// difference, or where the map wraps and it is more than half the size
/// (halved towards zero), the size less it.
fn span(wraps: bool, size: i32, a: i32, b: i32) -> i32 {
	let d = wrapping_abs(a - b);
	if wraps && d > size / 2 { size - d } else { d }
}

impl Civ3World {
	/// The number (neighbor_offset's) of (x2, y2) around (x, y), the shorter
	/// way round, whether or not the map wraps; -1 if it is not among the first
	/// `limit`. The offset is taken the shorter way round, whether or not the
	/// map wraps that way, then its number among the first `limit`.
	pub fn neighbor_index(&self, x: i32, y: i32, x2: i32, y2: i32, limit: i32) -> i32 {
		let around = |d: i32, size: i32| {
			if d > size / 2 {
				return d - size;
			}
			if d < -(size / 2) {
				return d + size;
			}
			d
		};
		let dx = around(x2 - x, self.width);
		let dy = around(y2 - y, self.height);
		neighbor_index_of_offset(dx, dy, limit)
	}

	/// The tile at an index of the map's tiles, which checks nothing but its
	/// table.
	pub fn tile_unchecked(&self, index: i32) -> TileRef {
		match &self.tiles {
			Some(tiles) => tiles[index as usize],
			None => {
				civ3_core::log::fatal(format_args!("the map's tiles read before they are made"))
			}
		}
	}

	/// The tile at (x, y) by tile_index's index, unchecked: the original
	/// computes tile_at's index and calls the next slot.
	pub fn tile_xy(&self, x: i32, y: i32) -> TileRef {
		self.tile_unchecked(self.tile_index(x, y))
	}

	/// The vtable's record of a landmass, by a tile's `landmass`. Unchecked.
	pub fn continent(&self, index: i32) -> ContinentRef {
		match &self.continents {
			Some(continents) => continents[index as usize],
			None => civ3_core::log::fatal(format_args!(
				"the map's landmasses read before they are made"
			)),
		}
	}

	/// How far apart two x coordinates are, the short way round where the map
	/// wraps that way.
	pub fn distance_x(&self, x1: i32, x2: i32) -> i32 {
		span(
			self.wrap_flags & Civ3World::WRAPS_X != 0,
			self.width,
			x1,
			x2,
		)
	}

	pub fn distance_y(&self, y1: i32, y2: i32) -> i32 {
		span(
			self.wrap_flags & Civ3World::WRAPS_Y != 0,
			self.height,
			y1,
			y2,
		)
	}

	/// How far apart two places are, in moves between neighbouring tiles.
	///
	/// A move goes one tile diagonally, which is 1 along both x and y, or 2
	/// along one of them, so the distance is the larger difference less what
	/// the diagonal moves make up of the smaller: the larger, less half of the
	/// smaller, give or take the rounding of the original's halvings (towards
	/// zero). Each difference is made positive again after the wrap, which
	/// only a negative size leaves negative.
	pub fn distance(&self, x1: i32, y1: i32, x2: i32, y2: i32) -> i32 {
		let wraps = self.wrap_flags;
		let dx = wrapping_abs(span(wraps & Civ3World::WRAPS_X != 0, self.width, x1, x2));
		let dy = wrapping_abs(span(wraps & Civ3World::WRAPS_Y != 0, self.height, y1, y2));
		let longer = dx.max(dy);
		let shorter = dx.min(dy);
		longer - ((dx + dy) / 2 - shorter + 1) / 2
	}

	/// Half the sum of distance_x and distance_y, each the short way round
	/// where the map wraps that way; the sum wraps, and halves towards zero.
	pub fn distance_sum(&self, x1: i32, y1: i32, x2: i32, y2: i32) -> i32 {
		let wraps = self.wrap_flags;
		(span(wraps & Civ3World::WRAPS_X != 0, self.width, x1, x2)
			+ span(wraps & Civ3World::WRAPS_Y != 0, self.height, y1, y2))
			/ 2
	}
}

/// The offset of the n-th tile around a tile (0 for the tile itself), ring by
/// ring: the 8 neighbours, then the 16 around them and so on, the ring of
/// distance r from n = (2r - 1)^2 on.
///
/// TechQueue r is the 8r tiles r moves away, a diamond whose corners are 2r north,
/// east, south and west, (0, -2r), (2r, 0), (0, 2r) and (-2r, 0). Its tiles go
/// round it clockwise from the one after the north corner, p = 1: in the
/// first ring through the corners, the last of the eight being the north
/// one; in the others along the four sides only, and then the corners,
/// north, east, south and west. A negative n gives (n, n).
#[inline]
pub fn neighbor_offset(n: i32) -> (i32, i32) {
	// City radii, borders and most AI searches repeat the same inner rings.
	const RINGS: usize = 8;
	const COUNT: usize = (2 * RINGS + 1).pow(2);
	static OFFSETS: [(i32, i32); COUNT] = {
		let mut offsets = [(0, 0); COUNT];
		let mut i = 0;
		while i < COUNT {
			offsets[i] = ring_offset(i as i32);
			i += 1;
		}
		offsets
	};
	OFFSETS
		.get(n as usize)
		.copied()
		.unwrap_or_else(|| ring_offset(n))
}

const fn ring_offset(n: i32) -> (i32, i32) {
	if n == 0 {
		return (0, 0);
	}
	// The smallest r with (2r + 1)^2 above n, 0 for an n below 1. The square
	// wraps, so that above 46339^2 - 1 the original never finds one.
	let mut r = 0i32;
	if n >= 1 {
		let mut side = 3i32;
		r = 1;
		while n >= side * side {
			side += 2;
			r += 1;
		}
	}
	let inner = (r - 1) * 2 + 1;
	// The tile's place on its ring, 1 to 8r.
	let p = n - inner * inner + 1;
	let (r2, r4, r6, r8) = (r * 2, r * 4, r * 6, r * 8);
	if n < 9 {
		return if p <= r2 {
			(p, p - r2)
		} else if p <= r4 {
			(r4 - p, p - r2)
		} else if p <= r6 {
			(r4 - p, r6 - p)
		} else {
			(p - r8, r6 - p)
		};
	}
	if p <= r8 - 4 {
		return if p < r2 {
			(p, p - r2)
		} else if p < r4 - 1 {
			(r4 - (p + 1), p + 1 - r2)
		} else if p < r6 - 2 {
			(r4 - (p + 2), r6 - (p + 2))
		} else {
			(p + 3 - r8, r6 - (p + 3))
		};
	}
	if p == r8 - 3 {
		(0, -r2)
	} else if p == r8 - 2 {
		(r2, 0)
	} else if p == r8 - 1 {
		(0, r2)
	} else {
		(-r2, 0)
	}
}

/// The first n below `count` whose neighbor_offset is (dx, dy), or -1.
pub fn neighbor_index_of_offset(dx: i32, dy: i32, count: i32) -> i32 {
	// Most callers are testing sight or a city radius. Invert the same
	// offsets once, including the corners that come last on each ring.
	const INDEX: [[i8; 13]; 13] = {
		let mut index = [[-1; 13]; 13];
		let mut n = 0;
		while n < 49 {
			let (x, y) = ring_offset(n);
			index[(y + 6) as usize][(x + 6) as usize] = n as i8;
			n += 1;
		}
		index
	};
	if count <= 49 {
		if !(-6..=6).contains(&dx) || !(-6..=6).contains(&dy) {
			return -1;
		}
		let n = i32::from(INDEX[(dy + 6) as usize][(dx + 6) as usize]);
		return if n < count { n } else { -1 };
	}
	(0..count)
		.find(|&n| neighbor_offset(n) == (dx, dy))
		.unwrap_or(-1)
}

/// The direction toward an offset, 1 to 8 clockwise from the north-east as
/// neighbor_offset's first ring: east (2) or west (6) where |dx| is more than
/// 1.5 |dy|, south (4) or north (8) where |dy| is more than 1.5 |dx|, else
/// the diagonal of the signs (0 as positive), as the machine's integers wrap.
/// The original keeps the sign of dx in its argument's slot, which no caller
/// reads.
pub fn direction_of_offset(dx: i32, dy: i32) -> i32 {
	let ax = wrapping_abs(dx);
	let ay = wrapping_abs(dy);
	let east = dx >= 0;
	let south = dy >= 0;
	if ax > ay {
		if ax * 2 > ay * 3 {
			return if east { 2 } else { 6 };
		}
	} else if ay * 2 > ax * 3 {
		return if south { 4 } else { 8 };
	}
	if east {
		return if south { 3 } else { 1 };
	}
	if south { 5 } else { 7 }
}

/// The direction of the n-th tile around one, direction_of_offset's of its
/// offset for the rings past the first, whose n is its direction.
pub fn neighbor_direction(n: i32) -> i32 {
	if n < 9 {
		return n;
	}
	let (dx, dy) = neighbor_offset(n);
	direction_of_offset(dx, dy)
}

/// The city at (x, y) on the game's map, or none. The original inlines
/// tile_at, after checking the bounds, and the city list's lookup.
pub fn city_at(gs: &GameState, x: i32, y: i32) -> Option<CityRef> {
	if !gs.scenario.map.in_bounds(x, y) {
		return None;
	}
	let t = gs.scenario.map.tile_at(gs, x, y);
	let id = gs.tiles[t].city_index() as i16;
	find_city(gs, i32::from(id))
}

/// (x, y) on a picture of the game's map `width` by `height` (the advisors'
/// maps); none for a place off the map.
///
/// (x, y) is wrapped once, then put on the picture: x by the map's width and
/// y by its height less one, as the original divides them.
pub fn minimap_place(
	gs: &GameState,
	x: i32,
	y: i32,
	width: i32,
	height: i32,
) -> Option<(i32, i32)> {
	let map = &gs.scenario.map;
	let x = map.wrap_x(x);
	let y = map.wrap_y(y);
	if !map.in_bounds(x, y) {
		return None;
	}
	let px = x * width / map.width;
	// A map of one row divides by zero, as the original's idiv does.
	let rows = map.height - 1;
	if rows == 0 {
		divide_error("map_minimap_place");
	}
	Some((px, y * height / rows))
}

/// The tile at a point of such a picture, and the point's remainders where
/// asked (0x0057a660): 1 off the map.
///
/// minimap_place's inverse: the picture's diagonal grid turned back to the
/// map's, x wrapped once by the map's width, and where asked the remainders
/// of the two sums (each of 2 * width * height, made not negative). A tile
/// off the map is still written. The original keeps the first quotient in
/// width's slot, which no caller reads.
pub fn minimap_pixel_to_tile(
	gs: &GameState,
	px: i32,
	py: i32,
	out_x: &mut i32,
	out_y: &mut i32,
	width: i32,
	height: i32,
	mut rem_x: Option<&mut i32>,
	mut rem_y: Option<&mut i32>,
) -> bool {
	let map = &gs.scenario.map;
	let across = map.width * px * height;
	let down = (map.height - 1) * py * width;
	let d = width * height * 2;
	let half = d / 2;
	if d == 0 {
		divide_error("map_minimap_tile");
	}
	let quotient = |mut v: i32, rem: Option<&mut i32>| {
		if let Some(rem) = rem {
			*rem = v % d;
		}
		if v < 0 {
			v -= d;
		}
		v / d
	};
	let a = quotient(across - down + half, rem_x.as_deref_mut());
	let b = quotient(down + across + half, rem_y.as_deref_mut());
	*out_x = b + a;
	*out_y = b - a;
	if *out_x >= map.width {
		*out_x -= map.width;
	}
	if let Some(rem) = rem_x
		&& *rem < 0
	{
		*rem += d;
	}
	if let Some(rem) = rem_y
		&& *rem < 0
	{
		*rem += d;
	}
	!map.in_bounds(*out_x, *out_y)
}

/// The first unit on (x, y) of the game's map in the tile units' list, and its
/// next; -1 off the map, which writes nothing.
pub fn first_unit_at(gs: &GameState, x: i32, y: i32, next: &mut i32) -> i32 {
	if !gs.scenario.map.in_bounds(x, y) {
		return -1;
	}
	let t = gs.scenario.map.tile_at(gs, x, y);
	let unit = gs.tiles[t].stack_index();
	gs.tile_units.get(unit, next)
}

#[cfg(test)]
mod tests {
	use super::*;

	fn offsets(count: i32) -> Vec<(i32, i32)> {
		(0..count).map(neighbor_offset).collect()
	}

	#[test]
	fn neighbor_offsets_go_round_ring_by_ring() {
		// The first ring, clockwise from the north-east, the north last.
		assert_eq!(
			offsets(9),
			[
				(0, 0),
				(1, -1),
				(2, 0),
				(1, 1),
				(0, 2),
				(-1, 1),
				(-2, 0),
				(-1, -1),
				(0, -2)
			]
		);
		// The second ring's sides, then its corners: north, east, south, west.
		assert_eq!(
			offsets(25)[9..],
			[
				(1, -3),
				(2, -2),
				(3, -1),
				(3, 1),
				(2, 2),
				(1, 3),
				(-1, 3),
				(-2, 2),
				(-3, 1),
				(-3, -1),
				(-2, -2),
				(-1, -3),
				(0, -4),
				(4, 0),
				(0, 4),
				(-4, 0),
			]
		);
		// Each ring's tiles are its own, 8r of them.
		let all = offsets(121);
		for (n, &(dx, dy)) in all.iter().enumerate() {
			assert_eq!(all.iter().position(|&o| o == (dx, dy)), Some(n));
		}
		assert_eq!(neighbor_offset(-5), (-5, -5));
	}

	#[test]
	fn inner_ring_lookup_respects_the_search_limit() {
		for dx in -7..=7 {
			for dy in -7..=7 {
				for count in 0..=50 {
					let expected = (0..count)
						.find(|&n| neighbor_offset(n) == (dx, dy))
						.unwrap_or(-1);
					assert_eq!(neighbor_index_of_offset(dx, dy, count), expected);
				}
			}
		}
	}

	#[test]
	fn offsets_and_directions() {
		for n in 0..49 {
			let (dx, dy) = neighbor_offset(n);
			assert_eq!(neighbor_index_of_offset(dx, dy, 49), n);
		}
		assert_eq!(neighbor_index_of_offset(0, -4, 9), -1);
		for n in 1..9 {
			assert_eq!(neighbor_direction(n), n);
		}
		// (1, -3) is north (|dy| above 1.5 |dx|), (3, -1) east.
		assert_eq!(neighbor_direction(9), 8);
		assert_eq!(neighbor_direction(11), 2);
		assert_eq!(direction_of_offset(2, 2), 3);
		assert_eq!(direction_of_offset(-2, -2), 7);
		assert_eq!(direction_of_offset(0, 0), 3);
	}

	#[test]
	fn distances() {
		let map = Civ3World {
			width: 100,
			height: 50,
			wrap_flags: Civ3World::DEFAULT_WRAP_FLAGS,
			..Civ3World::default()
		};
		assert_eq!(map.distance_x(1, 99), 2);
		assert_eq!(map.distance_y(1, 49), 48);
		assert_eq!(map.distance(0, 0, 4, 0), 3);
		assert_eq!(map.distance(0, 0, 3, 3), 3);
		assert_eq!(map.distance(0, 0, 1, 5), 4);
		assert_eq!(map.distance_sum(0, 0, 3, 3), 3);
		assert_eq!(map.neighbor_index(0, 0, 99, 1, 9), 5);
		assert_eq!(map.neighbor_index(0, 0, 5, 5, 9), -1);
	}
}
