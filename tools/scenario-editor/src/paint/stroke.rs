use super::{Brush, Kind, Overlay};
use crate::layout::Grid;
use civ3_game::map::map::neighbor_offset;
use std::collections::BTreeSet;

pub type Tiles = BTreeSet<usize>;

#[derive(Clone, Copy, Debug, PartialEq, Eq, PartialOrd, Ord)]
pub struct Hit {
	pub tile: usize,
	pub side: i32,
}
impl Hit {
	pub fn new(tile: usize, dx: f32, dy: f32) -> Self {
		let side = match (dx < 0., dy > 0.) {
			(false, false) => 1,
			(false, true) => 3,
			(true, true) => 5,
			(true, false) => 7,
		};
		Self { tile, side }
	}
	pub fn snap(tile: usize, dx: f32, dy: f32) -> Self {
		let side = if dy < -24. {
			0
		} else if dx > 48. {
			2
		} else if dy > 24. {
			4
		} else if dx < -48. {
			6
		} else {
			return Self::new(tile, dx, dy);
		};
		Self { tile, side }
	}
	pub fn corner_offset(self) -> (i32, i32) {
		let (dx, dy) = neighbor_offset(if self.side == 0 { 8 } else { self.side });
		(dx / 2, dy / 2)
	}
	pub fn corners(self, grid: Grid) -> [(i32, i32); 2] {
		let (x, y) = grid.coords(self.tile);
		if self.side % 2 == 0 {
			let (dx, dy) = self.corner_offset();
			return [(x + dx, y + dy); 2];
		}
		let (dx, dy) = neighbor_offset(self.side);
		[(x + dx, y), (x, y + dy)]
	}
}

#[derive(Clone)]
pub struct Stroke {
	pub brush: Brush,
	pub tiles: Tiles,
	pub edges: BTreeSet<Hit>,
	pub point: Option<Hit>,
	last: Option<Hit>,
}

impl Stroke {
	pub fn new(brush: Brush) -> Self {
		Self {
			brush,
			tiles: Tiles::new(),
			edges: BTreeSet::new(),
			point: None,
			last: None,
		}
	}
	pub fn add(&mut self, grid: Grid, hit: Hit) {
		let previous = self.last.replace(hit).unwrap_or(hit);
		if self.brush.kind == Kind::Overlay(Overlay::River) {
			self.connect_edges(grid, previous, hit);
			if hit.side % 2 == 1 {
				self.edges.insert(hit);
			}
			self.point = self.edges.is_empty().then_some(hit);
			return;
		}
		let side = self.brush.diameter;
		for (x, y) in line(grid.coords(previous.tile), grid.coords(hit.tile)) {
			for i in 0..side * side {
				let (dx, dy) = neighbor_offset(i);
				if let Some(tile) = grid.wrapped(x + dx, y + dy) {
					self.tiles.insert(tile);
				}
			}
		}
	}
	fn connect_edges(&mut self, grid: Grid, from: Hit, to: Hit) {
		let (a, b) = from
			.corners(grid)
			.into_iter()
			.flat_map(|p| to.corners(grid).map(|q| (p, q)))
			.min_by_key(|(p, q)| (p.0 - q.0).pow(2) + (p.1 - q.1).pow(2))
			.unwrap();
		let mut p = a;
		for q in line(a, b).skip(1) {
			// A corner-to-corner diagonal on the square grid must take two
			// edges of a tile. Never jump across the middle of a diamond.
			if p.0 == q.0 || p.1 == q.1 {
				let middle = (
					(p.0 + q.0) / 2 + i32::from(p.0 == q.0),
					(p.1 + q.1) / 2 + i32::from(p.1 == q.1),
				);
				self.join(grid, p, middle);
				self.join(grid, middle, q);
			} else {
				self.join(grid, p, q);
			}
			p = q;
		}
	}
	fn join(&mut self, grid: Grid, a: (i32, i32), b: (i32, i32)) {
		let (x, y) = (a.0, b.1);
		if let Some(tile) = grid.wrapped(x, y) {
			self.edges
				.insert(Hit::new(tile, (b.0 - x) as f32, (a.1 - y) as f32));
		}
	}
}

// A rotation into the underlying square grid keeps every interpolated
// point on a legal tile even when the pointer skips several frames.
fn line(a: (i32, i32), b: (i32, i32)) -> impl Iterator<Item = (i32, i32)> {
	let du = (b.0 - a.0 + b.1 - a.1) / 2;
	let dv = (b.0 - a.0 - b.1 + a.1) / 2;
	let n = du.abs().max(dv.abs());
	(0..=n).map(move |k| {
		let step = |d: i32| (k * d + n / 2 * d.signum()) / n.max(1);
		let (u, v) = (step(du), step(dv));
		(a.0 + u + v, a.1 + u - v)
	})
}
pub fn rectangle(grid: Grid, a: usize, b: usize) -> Tiles {
	let (x, y) = grid.coords(a);
	let (p, q) = grid.coords(b);
	(y.min(q)..=y.max(q))
		.flat_map(|j| {
			(x.min(p)..=x.max(p)).filter_map(move |i| {
				if (i + j) % 2 == 0 {
					grid.index(i, j)
				} else {
					None
				}
			})
		})
		.collect()
}
