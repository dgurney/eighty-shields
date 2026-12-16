use crate::{
	art::{Picture, picture},
	biq::{Biq, Owner},
	layout::{self, Grid},
	paint::territory_owner,
	world::{CityRules, World},
};
use civ3_game::map::map::neighbor_offset;
use image::{Rgba, RgbaImage};
use std::cell::RefCell;

#[derive(Clone, Copy, Debug, PartialEq, Eq, Default)]
pub enum Overview {
	#[default]
	Terrain,
	Territory,
	Owner(Owner),
}

impl Overview {
	pub fn reconcile(&mut self, before: &Biq, after: &Biq, defaults: &Biq) {
		let Self::Owner(owner) = *self else { return };
		let old = crate::catalog::Catalog {
			data: before,
			defaults,
		};
		let new = crate::catalog::Catalog {
			data: after,
			defaults,
		};
		if !owner.matches_after_edit(&old, &new) {
			*self = Self::Territory;
		}
	}
}

#[derive(Default)]
pub struct Territory {
	pub edges: Vec<(u8, u32)>,
	owners: Vec<Owner>,
	pub starts: Vec<usize>,
	placements: Vec<(usize, Owner)>,
	overlay: RefCell<Option<(Overview, Picture)>>,
}
impl Territory {
	pub fn new(data: &Biq, rules: &CityRules) -> Self {
		let grid = Grid::from(data);
		let owners = data
			.rows(b"TILE")
			.iter()
			.map(|r| territory_owner(r))
			.collect::<Vec<_>>();
		let mut colors = [0xbbbbba; 256];
		let mut edges = Vec::with_capacity(owners.len());
		for owner in &rules.owners {
			let o = owner.value;
			let i = match o.kind {
				2 => o.id + 33,
				3 => o.id + 1,
				_ => continue,
			};
			if let Some(c) = colors.get_mut(i as usize) {
				*c = owner.color;
			}
		}
		for (tile, &owner) in owners.iter().enumerate() {
			let mut sides = 0;
			let (x, y) = grid.coords(tile);
			if owner != Owner::ANY {
				for side in [1, 3, 5, 7] {
					let (dx, dy) = neighbor_offset(side);
					if grid
						.wrapped(x + dx, y + dy)
						.is_none_or(|j| owners[j] != owner)
					{
						sides |= 1 << (side - 1);
					}
				}
			}
			edges.push((sides, colors[data.row(b"TILE", tile)[1] as usize]));
		}
		let mut starts = Vec::new();
		let mut placements = Vec::new();
		for tag in layout::OBJECTS {
			for row in data.rows(tag) {
				let (x, y) = layout::position(tag, row);
				if let Some(i) = grid.index(x, y) {
					if tag == b"SLOC" {
						starts.push(i);
					}
					placements.push((i, layout::owner(tag, row)));
				}
			}
		}
		for (i, tile) in data.rows(b"TILE").iter().enumerate() {
			let tribe = layout::short(tile, 14);
			if tribe >= 0 && crate::paint::Overlay::Camp.present(tile) {
				placements.push((
					i,
					Owner {
						kind: 1,
						id: tribe as i32,
					},
				));
			}
		}
		Self {
			owners,
			edges,
			starts,
			placements,
			overlay: Default::default(),
		}
	}

	pub fn highlights(&self, mode: Overview) -> impl Iterator<Item = usize> + '_ {
		self.placements
			.iter()
			.filter_map(move |&(tile, owner)| (mode == Overview::Owner(owner)).then_some(tile))
	}
	pub fn overlay(&self, world: &World, mode: Overview) -> Option<Picture> {
		if mode == Overview::Terrain {
			return None;
		}
		if let Some((cached, img)) = &*self.overlay.borrow()
			&& *cached == mode
		{
			return Some(img.clone());
		}
		let (width, height) = (world.width * 4, world.height * 2);
		let tint = if mode == Overview::Territory {
			[0; 4]
		} else {
			[16, 13, 10, 140]
		};
		let mut pixels = RgbaImage::from_pixel(width as u32, height as u32, Rgba(tint));
		let mut mark = |tile: usize, color: u32, alpha: u8| {
			let (x, y) = world.coords(tile);
			for v in -2i32..2 {
				for u in -4i32..4 {
					let (a, b) = (x * 4 + 2 + u, y * 2 + 1 + v);
					if (2 * u + 1).abs() + (2 * v + 1).abs() * 2 <= 8
						&& (0..width).contains(&a)
						&& (0..height).contains(&b)
					{
						pixels.put_pixel(
							a as u32,
							b as u32,
							Rgba([color as u8, (color >> 8) as u8, (color >> 16) as u8, alpha]),
						);
					}
				}
			}
		};
		for (i, &owner) in self.owners.iter().enumerate() {
			if owner != Owner::ANY
				&& (mode == Overview::Territory || mode == Overview::Owner(owner))
			{
				mark(i, self.edges[i].1, 195);
			}
		}
		if let Overview::Owner(selected) = mode {
			for &(i, owner) in &self.placements {
				if owner == selected {
					mark(i, crate::ui::TEXT, 255);
				}
			}
		}
		let result = picture(pixels);
		*self.overlay.borrow_mut() = Some((mode, result.clone()));
		Some(result)
	}
}
