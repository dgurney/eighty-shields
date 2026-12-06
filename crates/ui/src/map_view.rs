//! The map views, the main GUI's small map of the world (its navigator)
//! and the advisors' and the replay's, each its pixels by tile.

use civ3_base::Fields;
use civ3_base::layout::{Layout, OriginalLayout, Shape};
use civ3_engine::pcx::{Surface, SurfaceRef};
use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;

use crate::advisors_form::AdvisorsForm;
use crate::engine::form::SurfaceAt;
use crate::main_screen::MainGui;
use crate::replay_screen::ReplayScreen;
use crate::state::InterfaceState;
use crate::windows::{Held, Part};

/// A point of two words, x then y: a map view's pixel (MapView::points) or
/// a tile's place on the map (the main screen's list to redraw, map_list).
#[derive(Fields, Clone, Copy, Debug, Default, PartialEq, Eq)]
#[save(none)]
pub struct Point16 {
	/// 0x00
	pub x: u16,
	/// 0x02
	pub y: u16,
}

/// The vector of a tile's record of the addresses of its pixels' points
/// (first, last and end, 12 bytes): each point by its index in the view's
/// `points`, in order. The room past the last is not kept, as nothing
/// reads it.
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct PointRefs {
	pub items: Vec<u32>,
}

impl OriginalLayout for PointRefs {
	const LAYOUT: Layout = Layout {
		name: "PointRefs",
		size: 0xc,
		align: 4,
		shape: Shape::Bytes,
	};
}

/// A tile's record in a map view: its place on the map and the view's
/// pixels that show it, a vector of the addresses of their points (x and y
/// words, in MapView::points), and whether they are to be drawn anew.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct MapViewTile {
	/// 0x00
	pub x: u16,
	/// 0x02
	pub y: u16,
	/// 0x04, the vector's
	pub allocator: u8,
	/// 0x08
	#[hash(skip)]
	pub points: PointRefs,
	/// 0x14
	pub dirty: u8,
}

impl MapViewTile {
	/// (0x005784a0) A tile record made: its vector empty, its allocator 0.
	/// The allocator, an empty class's byte that nothing reads, is 0 (the
	/// original copies the top byte of `this` from its spill of ecx).
	pub fn new() -> Self {
		Self {
			allocator: 0,
			points: PointRefs::default(),
			..Self::default()
		}
	}
}

/// A map view: its surfaces of the terrain (minimap_draw's), of the
/// territory over it, of the terrain shaded and the one drawn on the
/// screen, the one shown (one of its own), its pixels' points and its
/// tiles' records, and its size in pixels.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct MapView {
	/// 0x00, the surface it is drawn on, the main interface's
	/// (MapView::lay_out sets it, for the advisors' view too)
	#[hash(skip)]
	pub target: Option<SurfaceAt>,
	/// 0x04, the surface whose pixels are drawn: one of its own
	#[hash(skip)]
	pub shown: Option<SurfaceRef>,
	/// 0x08, its place on the target: the navigator's box (`MainGui`'s),
	/// its left or its top moved in by half the margin its map's shape
	/// leaves (its right and bottom the box's): left, top, right, bottom
	pub place: [i32; 4],
	/// 0x18
	#[hash(skip)]
	pub terrain: Held<Surface>,
	/// 0x2d0
	#[hash(skip)]
	pub territory: Held<Surface>,
	/// 0x588
	#[hash(skip)]
	pub shaded: Held<Surface>,
	/// 0x840, by pixel (row by row): its x and y words
	#[hash(skip)]
	pub points: Option<Vec<Point16>>,
	/// 0x844, by map tile (row by row, every place of the map's width),
	/// new[]'s
	#[hash(skip)]
	pub tiles: Option<Vec<MapViewTile>>,
	/// 0x848, its width over the map's: the pixels across of a tile
	pub tile_pixels: i32,
	/// 0x84c, the map's width over its height, whole (MapView::lay_out's)
	pub aspect: i32,
	/// 0x850, the size it was laid out at, of which its own (width,
	/// height) is the part the map's shape fills
	pub box_width: i32,
	/// 0x854
	pub box_height: i32,
	/// 0x858
	#[hash(skip)]
	pub drawn: Held<Surface>,
	/// 0xb10
	pub width: i32,
	/// 0xb14
	pub height: i32,
	/// 0xb18, bit 0 set once MapView::lay_out ran or a refresh is requested
	pub laid_out: u32,
}

impl MapView {
	/// Its storage zero-filled, as its holder's is before its constructor:
	/// its four surfaces made in the engine's arena.
	pub fn zeroed(es: &mut EngineState) -> Self {
		let mut surface = || Held(es.surfaces.insert(Surface::default()));
		Self {
			target: None,
			shown: None,
			place: [0; 4],
			terrain: surface(),
			territory: surface(),
			shaded: surface(),
			points: None,
			tiles: None,
			tile_pixels: 0,
			aspect: 0,
			box_width: 0,
			box_height: 0,
			drawn: surface(),
			width: 0,
			height: 0,
			laid_out: 0,
		}
	}

	/// Its surfaces taken out of the engine's arena as its holder goes.
	pub fn dropped(&self, es: &mut EngineState) {
		for surface in [self.terrain, self.territory, self.shaded, self.drawn] {
			es.surfaces.remove(surface.0);
		}
	}
}

/// What MapView::draw is asked: no box of the main screen's view, and the
/// surface shown whole rather than its explored tiles.
pub const map_view_no_view_box: u32 = 0x1;
pub const map_view_draw_whole: u32 = 0x10;

/// The window that holds a map view (the main interface's navigator, the
/// advisors' map, the replay's view), by which its functions find it.
pub type MapViewHolder = WindowId;

impl MapView {
	/// The map view that `holder` holds: the main interface's navigator
	/// (`MainGui::navigator`, globals::map_view), the advisors' map
	/// (`AdvisorsForm::advisor_map`, globals::advisor_map_view) or the
	/// replay's (`ReplayScreen::view`).
	#[track_caller]
	pub fn of(ui: &InterfaceState, holder: MapViewHolder) -> &MapView {
		let class = &ui.windows[holder].class;
		if let Some(gui) = MainGui::of(class) {
			&gui.navigator
		} else if let Some(advisors) = AdvisorsForm::of(class) {
			&advisors.advisor_map
		} else if let Some(replay) = ReplayScreen::of(class) {
			&replay.view
		} else {
			panic!("window {holder:?} holds no map view")
		}
	}

	#[track_caller]
	pub fn of_mut(ui: &mut InterfaceState, holder: MapViewHolder) -> &mut MapView {
		let class = &mut ui.windows[holder].class;
		if MainGui::of(class).is_some() {
			&mut MainGui::of_mut(class)
				.expect("the main interface")
				.navigator
		} else if AdvisorsForm::of(class).is_some() {
			&mut AdvisorsForm::of_mut(class)
				.expect("the advisors' form")
				.advisor_map
		} else if let Some(replay) = ReplayScreen::of_mut(class) {
			&mut replay.view
		} else {
			panic!("window {holder:?} holds no map view")
		}
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::original_offset;

	#[test]
	fn layouts() {
		assert_eq!(Point16::LAYOUT.size, 4);
		assert_eq!(original_offset!(Point16, "y"), 2);
		assert_eq!(original_offset!(MapViewTile, "allocator"), 0x04);
		assert_eq!(original_offset!(MapViewTile, "points"), 0x08);
		assert_eq!(original_offset!(MapViewTile, "dirty"), 0x14);
		assert_eq!(MapViewTile::LAYOUT.size, 0x18);
		for (path, at) in [
			("target", 0x00),
			("shown", 0x04),
			("place", 0x08),
			("terrain", 0x18),
			("territory", 0x2d0),
			("shaded", 0x588),
			("points", 0x840),
			("tiles", 0x844),
			("tile_pixels", 0x848),
			("aspect", 0x84c),
			("box_width", 0x850),
			("box_height", 0x854),
			("drawn", 0x858),
			("width", 0xb10),
			("height", 0xb14),
			("laid_out", 0xb18),
		] {
			assert_eq!(
				civ3_base::layout::offset_of(&MapView::LAYOUT, path),
				at,
				"{path}"
			);
		}
		assert_eq!(MapView::LAYOUT.size, 0xb1c);
	}
}
