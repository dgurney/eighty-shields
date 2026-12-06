//! The tech tree's screen (F6), also used for a spy's theft of a
//! technology.

use civ3_base::{Fields, FixedString};
use civ3_engine::drawing::DrawingFontRef;
use civ3_engine::flc::{Sprite, SpriteRef};
use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;
use civ3_game::city::CityRef;

use crate::advisor_base::Advisor;
use crate::controls::Button;
use crate::windows::{ClassId, Embedded, Held, WindowClass, Windows};

/// A tech row's pointer to the rows it is one of: the tech tree's own
/// (`TechTree::rows`), which `tech_row_queue` walks by the prerequisites.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct TreeRows;
civ3_base::pointer_layout!(TreeRows);

/// `civ3::ui::TechRow`, 0x18 bytes: a tech's row of the tree.
#[derive(Fields, Clone, Copy, Debug, Default)]
#[save(none)]
pub struct TechRow {
	/// 0x00, not on the chart of the era shown
	pub off_chart: u8,
	/// 0x01
	pub hovered: u8,
	/// 0x02, one of the research goals
	pub goal: u8,
	/// 0x04, how many things the tech brings
	#[layout(offset = 0x4)]
	pub units: i32,
	/// 0x08, its place among the goals, from 1, or -1
	pub order: i32,
	/// 0x0c, the player whose tree it is
	pub player: u32,
	/// 0x10
	#[hash(skip)]
	pub rows: Option<TreeRows>,
	/// 0x14
	pub tech: u32,
}

/// A player's research goals (`Player::research_goals`), which the tree
/// keeps a pointer to: the player's index.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct PlayerRing(pub i32);
civ3_base::pointer_layout!(PlayerRing);

/// `civ3::ui::TechTree` (vtable tech_tree_vtable, 0x0066f420; its surface's
/// tech_tree_part_vtable, 0x0066f408), 0x33ec bytes.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct TechTree {
	#[hash(skip)]
	pub advisor: Advisor,
	/// 0x05b8, set once the spy has stolen
	pub stole: u8,
	/// 0x05b9, #TECH_BUTTON_LABELS: each era button's text and tooltip
	pub labels: [FixedString<0x104>; 4],
	/// 0x09c9, the hovered tech's tooltip
	pub tip: FixedString<0x400>,
	/// 0x0dc9, the art's and the labels' last-read paths
	pub art_paths: [FixedString<0x104>; 5],
	/// 0x12e0, the spy's target
	#[layout(offset = 0x12e0)]
	#[hash(skip)]
	pub target_city: Option<CityRef>,
	/// 0x12e4, the era shown (science_advisor_page)
	pub era: u32,
	/// 0x12e8, the previous era's and the next's
	#[hash(skip)]
	pub era_buttons: [Embedded<Button>; 2],
	/// 0x2090
	#[hash(skip)]
	pub close: Embedded<Button>,
	/// 0x2764
	#[hash(skip)]
	pub fonts: [Option<DrawingFontRef>; 7],
	/// 0x2780, the player whose tree it shows, or none (technology_victim)
	pub shown_player: u32,
	/// 0x2784
	pub hover_colour: u32,
	/// 0x2788, the tech under the mouse, or -1
	pub hovered: i32,
	/// 0x278c, the goals' count
	pub queued: u32,
	/// 0x2790, the text's, the out of reach, the researchable, the known
	/// and the goals' colours
	pub colours: [u32; 5],
	/// 0x27a4, the spy's player, or -1 (technology_thief)
	pub thief: i32,
	/// 0x27a8, the player shown
	pub player: u32,
	/// 0x27ac, new[]'s, a sprite per tech (tech_icons)
	#[hash(skip)]
	pub icons: Option<Vec<SpriteRef>>,
	/// 0x27b0, the era buttons' three, their arrows' two and the marker's
	/// two
	#[hash(skip)]
	pub nav_sprites: [Held<Sprite>; 7],
	/// 0x28e4, by style, kind and era
	#[hash(skip)]
	pub boxes: [Held<Sprite>; 64],
	/// 0x33e4, operator new's, a row per tech
	#[hash(skip)]
	pub rows: Option<Vec<TechRow>>,
	/// 0x33e8, the shown player's research goals
	#[hash(skip)]
	pub ring: Option<PlayerRing>,
}

impl TechTree {
	pub const size: u32 = 0x33ec;
}

impl WindowClass for TechTree {
	const CLASS: ClassId = ClassId::TechTree;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		let era_buttons = [windows.make::<Button>(es), windows.make::<Button>(es)];
		let close = windows.make::<Button>(es);
		let mut sprite = || Held(es.sprites.insert(Sprite::default()));
		let nav_sprites = std::array::from_fn(|_| sprite());
		let boxes = std::array::from_fn(|_| sprite());
		Self {
			advisor: Advisor::zeroed(windows, es),
			stole: 0,
			labels: [FixedString::new(); 4],
			tip: FixedString::new(),
			art_paths: [FixedString::new(); 5],
			target_city: None,
			era: 0,
			era_buttons,
			close,
			fonts: [None; 7],
			shown_player: 0,
			hover_colour: 0,
			hovered: 0,
			queued: 0,
			colours: [0; 5],
			thief: 0,
			player: 0,
			icons: None,
			nav_sprites,
			boxes,
			rows: None,
			ring: None,
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.advisor.embedded(out);
		out.extend(self.era_buttons.iter().map(|button| button.id));
		out.push(self.close.id);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.advisor.dropped(es);
		for sprite in self.nav_sprites.iter().chain(&self.boxes) {
			es.sprites.remove(sprite.0);
		}
		// The icons of new[] that no destructor freed (the static's exit
		// destructor frees them).
		for &sprite in self.icons.iter().flatten() {
			es.sprites.remove(sprite);
		}
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;

	#[test]
	fn layout() {
		assert_eq!(TechRow::LAYOUT.size, 0x18);
		for (path, at) in [
			("hovered", 0x01),
			("goal", 0x02),
			("units", 0x04),
			("order", 0x08),
			("player", 0x0c),
			("rows", 0x10),
			("tech", 0x14),
		] {
			assert_eq!(
				civ3_base::layout::offset_of(&TechRow::LAYOUT, path),
				at,
				"{path}"
			);
		}
		assert_eq!(TechTree::LAYOUT.size, TechTree::size);
		for (path, at) in [
			("stole", 0x05b8),
			("labels", 0x05b9),
			("tip", 0x09c9),
			("art_paths", 0x0dc9),
			("target_city", 0x12e0),
			("era", 0x12e4),
			("era_buttons", 0x12e8),
			("close", 0x2090),
			("fonts", 0x2764),
			("shown_player", 0x2780),
			("hover_colour", 0x2784),
			("hovered", 0x2788),
			("queued", 0x278c),
			("colours", 0x2790),
			("thief", 0x27a4),
			("player", 0x27a8),
			("icons", 0x27ac),
			("nav_sprites", 0x27b0),
			("boxes", 0x28e4),
			("rows", 0x33e4),
			("ring", 0x33e8),
		] {
			assert_eq!(
				civ3_base::layout::offset_of(&TechTree::LAYOUT, path),
				at,
				"{path}"
			);
		}
	}
}
