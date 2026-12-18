use super::*;
use civ3_game::map::map::neighbor_offset;
use std::collections::BTreeSet;

type Point = (i32, i32);

// Each corner is shared by four tiles. Files can mark a corner even
// before it has any connecting edges. Each tile has its own marker bit.
fn incident(grid: Grid, (x, y): Point) -> impl Iterator<Item = (usize, u8, u8)> {
	[
		(0, -1, 8, 0x28),
		(-1, 0, 4, 0x0a),
		(1, 0, 2, 0xa0),
		(0, 1, 1, 0x82),
	]
	.into_iter()
	.filter_map(move |(dx, dy, marker, edges)| Some((grid.wrapped(x + dx, y + dy)?, marker, edges)))
}

fn occupied(data: &Biq, grid: Grid, point: Point, markers: bool) -> bool {
	incident(grid, point).any(|(tile, marker, edges)| {
		let row = data.row(b"TILE", tile);
		row[0] & edges != 0 || markers && row[40] & marker != 0
	})
}

fn mark(data: &mut Biq, grid: Grid, point: Point, on: bool) {
	for (tile, marker, _) in incident(grid, point) {
		let edit = data.edit(b"TILE", tile);
		if on {
			edit[40] |= marker;
		} else {
			edit[40] &= !marker;
		}
	}
}

pub fn edit_point(data: &mut Biq, hit: Hit, on: bool) -> Result<()> {
	let grid = Grid::from(data);
	let point @ (x, y) = hit.corners(grid)[0];
	if on {
		ensure!(
			incident(grid, point)
				.filter(|&(tile, _, _)| data.row(b"TILE", tile)[34] >> 4 < Tile::COAST as u8)
				.count()
				== 4,
			"Choose a corner surrounded by land or draw along a shared land edge."
		);
	}
	let mut edges = BTreeSet::new();
	for side in [1, 3, 5, 7] {
		let (dx, dy) = neighbor_offset(side);
		if (on && !occupied(data, grid, (x + dx, y + dy), true))
			|| grid.wrapped(x + dx, y).is_none()
		{
			continue;
		}
		if let Some(tile) = grid.wrapped(x, y + dy) {
			edges.insert(Hit::new(tile, dx as f32, -dy as f32));
		}
	}
	if on && edges.is_empty() {
		mark(data, grid, point, true);
	} else {
		rivers(data, &edges, on)?;
		if !on {
			mark(data, grid, point, false);
		}
	}
	Ok(())
}

/// Keep both sides of each river in sync. The four even bits describe
/// crossings at corners and depend on the adjoining edges of nearby tiles.
pub fn rivers(data: &mut Biq, edges: &BTreeSet<Hit>, on: bool) -> Result<()> {
	let grid = Grid::from(data);
	let mut touched = Tiles::new();
	let mut ends = BTreeSet::new();
	let mut previous = std::collections::BTreeMap::new();
	let mut valid = false;
	for &Hit { tile, side } in edges {
		let (x, y) = grid.coords(tile);
		let (dx, dy) = neighbor_offset(side);
		let across = grid.wrapped(x + dx, y + dy);
		let land = |i| data.row(b"TILE", i)[34] >> 4 < Tile::COAST as u8;
		if on && (!land(tile) || across.is_none_or(|i| !land(i))) {
			continue;
		}
		valid = true;
		for (tile, side) in [(Some(tile), side), (across, side ^ 4)] {
			let Some(i) = tile else { continue };
			let edit = data.edit(b"TILE", i);
			previous.entry(i).or_insert(edit[0]);
			let bit = 1 << side;
			if on {
				edit[0] |= bit;
			} else {
				edit[0] &= !bit;
			}
			if !on && previous[&i] & bit != 0 {
				ends.extend(Hit { tile: i, side }.corners(grid));
			}
			let (x, y) = grid.coords(i);
			for n in 0..=8 {
				let (dx, dy) = neighbor_offset(n);
				if let Some(j) = grid.wrapped(x + dx, y + dy) {
					touched.insert(j);
				}
			}
		}
	}
	ensure!(
		valid || edges.is_empty(),
		"Choose an edge between two land tiles."
	);
	for point in ends {
		if !occupied(data, grid, point, false) {
			mark(data, grid, point, false);
		}
	}
	for i in touched {
		let (x, y) = grid.coords(i);
		let old = data.row(b"TILE", i)[0];
		let mut bits = old & 0xaa;
		for n in [0, 2, 4, 6] {
			let side = |mine, theirs| {
				let (dx, dy) = neighbor_offset(mine);
				grid.wrapped(x + dx, y + dy).is_some_and(|j| {
					old & (1u8 << mine) != 0 || data.row(b"TILE", j)[0] & (1u8 << theirs) != 0
				})
			};
			let (a, b) = ((n + 7) % 8, n + 1);
			if side(a, b) && side(b, a) {
				bits |= 1 << n;
			}
		}
		let was = previous.get(&i).copied().unwrap_or(old);
		if was == bits {
			continue;
		}
		let edit = data.edit(b"TILE", i);
		edit[0] = bits;
		if bits != 0 && edit[34] >> 4 == Tile::DESERT as u8 {
			edit[34] = (Tile::FLOOD_PLAIN << 4) as u8;
		} else if bits == 0 && !on && edit[34] >> 4 == Tile::FLOOD_PLAIN as u8 {
			edit[34] = 0;
		}
	}
	Ok(())
}

pub fn clear_rivers(data: &mut Biq, tiles: &Tiles) -> Result<()> {
	let grid = Grid::from(data);
	let mut edges = BTreeSet::new();
	for &i in tiles {
		let row = data.row(b"TILE", i);
		if !Overlay::River.present(row) {
			continue;
		}
		let markers = row[40];
		for (side, bit) in [(0, 1), (2, 4), (4, 8), (6, 2)] {
			if markers & bit != 0 {
				mark(data, grid, Hit { tile: i, side }.corners(grid)[0], false);
			}
		}
		for side in [1, 3, 5, 7] {
			edges.insert(Hit { tile: i, side });
		}
	}
	rivers(data, &edges, false)
}
