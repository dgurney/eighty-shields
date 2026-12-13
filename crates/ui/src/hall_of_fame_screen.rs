//! The Campaigns screen and the Hall of Fame (`screens::campaign_screen`,
//! `screens::hall_of_fame_screen`), the screens of the game's records of
//! its players' best games (`civ3_game::hall_of_fame`).

use civ3_base::{Arena, Fields, FixedString, Handle, Vtable};
use civ3_engine::flc::Sprite;
use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;

use crate::controls::FlatButton;
use crate::engine::form::GraphicWindow;
use crate::scroll_bar::ScrollBar;
use crate::windows::{ClassId, Embedded, Held, WindowClass, Windows};

/// The Campaigns screen (`campaign_screen`, 0x009b9c40; vtables
/// campaign_record_window_vtable, 0x00668dd8, and its surface's
/// campaign_record_window_part_vtable, 0x00668dc0), as far as its functions read
/// and write it.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct CampaignRecordWindow {
	#[hash(skip)]
	pub form: GraphicWindow,
	/// 0x0574
	#[hash(skip)]
	pub background: Held<Sprite>,
	/// 0x05a0
	#[hash(skip)]
	pub exit_button: Embedded<FlatButton>,
	/// 0x0c74
	#[hash(skip)]
	pub hall_of_fame_button: Embedded<FlatButton>,
	/// 0x1348, the Next button's sprites
	#[hash(skip)]
	pub next_images: [Held<Sprite>; 3],
	/// 0x13cc
	#[hash(skip)]
	pub next_button: Embedded<FlatButton>,
	/// 0x1aa0, the set-up's flag: the Hall of Fame and Next buttons
	pub show_next: u8,
	pub pad1: [u8; 3],
	/// 0x1aa4, the show's: 1 where Next closed it
	pub result: i32,
	/// 0x1aa8, campaign_path: the next campaign's file, which Next plays
	pub next_path: FixedString<0x104>,
}

impl CampaignRecordWindow {
	/// A button's images, normal, highlighted and pressed [guess].
	pub const BUTTON_IMAGES: u32 = 0x654;

	/// The background's width and height, the screen's.
	pub fn width(cx: &crate::state::UiCx<'_>, id: WindowId) -> i32 {
		let background = cx.ui.windows.part::<CampaignRecordWindow>(id).background.0;
		cx.es.sprites[background].width
	}
	pub fn height(cx: &crate::state::UiCx<'_>, id: WindowId) -> i32 {
		let background = cx.ui.windows.part::<CampaignRecordWindow>(id).background.0;
		cx.es.sprites[background].height
	}
}

/// A high score as the Hall of Fame keeps it, 0x11c bytes, a node of the
/// heap (`InterfaceState::high_scores`) in a list by score.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct HighScore {
	/// 0x000, high_score_vtable
	pub vtable: Vtable,
	/// 0x004, the leader's, '_' for each space in the file
	pub name: FixedString<0x100>,
	/// 0x104
	pub race: i32,
	/// 0x108
	pub score: i32,
	/// 0x10c
	pub difficulty: i32,
	/// 0x110, the kind of the game's end (Game+0x48)
	pub victory: i32,
	/// 0x114, 1 for a win of the player's
	pub won: i32,
	/// 0x118, the next score, or null
	#[hash(skip)]
	pub next: Option<HighScoreRef>,
}
pub type HighScoreRef = Handle<HighScore>;

/// The heap's high scores (`InterfaceState::high_scores`).
pub type HighScores = Arena<HighScore>;

impl HighScore {
	pub const SIZE: u32 = 0x11c;
}

/// The Hall of Fame's lists of high scores (0x00b2c678 + 0x252c): all of
/// them, by score, and the table's (`HallOfFame::shown`), which the read
/// empties too. Each is a vtable, its first node and a cursor.
#[derive(Fields, Clone, Copy, Debug, Default, PartialEq, Eq)]
#[save(none)]
pub struct HighScoreList {
	/// 0x0, high_score_list_vtable
	pub vtable: Vtable,
	/// 0x4
	#[hash(skip)]
	pub first: Option<HighScoreRef>,
	/// 0x8
	#[hash(skip)]
	pub cursor: Option<HighScoreRef>,
}

/// A rectangle the Hall of Fame's mouse is tested against, its edges
/// within it (the hit tests' `x < left || x > right`).
#[derive(Fields, Clone, Copy, Debug, Default, PartialEq, Eq)]
#[save(none)]
pub struct HallRect {
	/// 0x0
	pub left: i32,
	/// 0x4
	pub top: i32,
	/// 0x8
	pub right: i32,
	/// 0xc
	pub bottom: i32,
}

impl HallRect {
	pub fn contains(&self, x: i32, y: i32) -> bool {
		x >= self.left && x <= self.right && y <= self.bottom && y >= self.top
	}
}

/// The Hall of Fame's form (`hall_of_fame`, 0x00b2c678; vtables
/// hall_of_fame_vtable, 0x0066d1f0, and hall_of_fame_part_vtable,
/// 0x0066d1dc), 0x3bc4 bytes: its labels (Labels.txt's HALL_OF_FAME_WIN),
/// its background, cut from a picture of 1024 by 768 (0x0053f7bc), two
/// sprites that nothing else uses, its one button (at 0x3de, 0x2da:
/// 0x0053f8d3), its lists of high scores (all, and those shown), its scroll
/// bar, which nothing but the constructor and destructor touches, and its
/// table's choices: the civilizations shown (a box each, for the RACE
/// records after the barbarians'), the column it is sorted by and which
/// way, and what the mouse is over.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct HallOfFame {
	#[hash(skip)]
	pub form: GraphicWindow,
	/// 0x0574, the labels: the title (0), the civilizations' heading (1),
	/// the rank's suffix (5), the kinds of a game's end (7 on), the heads
	/// of the table (13, the rank's, then 14 to 18: the score, the name,
	/// the civilization, the difficulty and the end), the check box's (19)
	/// and a loss's and a win's (22 and 23). Labels 2 to 4, 6, 20 and 21
	/// are read and not shown. A score's end is shown with label 7 +
	/// HighScore::victory, a Game::EndKind of 0 to 8 (0x005405ff,
	/// 0x005416c3), so the install's six names fit domination to the space
	/// race; a score's end shows 12's "Retired", and retirement, wonders
	/// and victory points the heads' 13 to 15.
	pub labels: [FixedString<0x104>; 24],
	/// 0x1dd4
	#[hash(skip)]
	pub background: Held<Sprite>,
	/// 0x1e00 and 0x1e2c. Only construction and destruction touch these sprites.
	#[hash(skip)]
	pub unused_sprites: [Held<Sprite>; 2],
	/// 0x1e58
	#[hash(skip)]
	pub button: Embedded<FlatButton>,
	/// 0x252c, HighScores.cv3's, by score
	pub scores: HighScoreList,
	/// 0x2538, the table's: copies of the scores of the civilizations shown
	pub shown: HighScoreList,
	/// 0x2544
	#[hash(skip)]
	pub scroll_bar: Embedded<ScrollBar>,
	/// 0x3904, the civilizations' names, four to a column, a box each:
	/// RACE record k + 1's for k from 0 to the records less two
	pub civilizations: [HallRect; 32],
	/// 0x3b04, the sortable columns' heads
	pub heads: [HallRect; 5],
	/// 0x3b54, all the civilizations or none
	pub check_box: HallRect,
	/// 0x3b64, which nothing sets or reads
	pub unused_box: [i32; 4],
	/// 0x3b74, top right: a click there closes the form
	pub close_box: HallRect,
	/// 0x3b84, which nothing sets or reads
	pub reserved: [i32; 2],
	/// 0x3b8c, timeGetTime at the check box's last click
	pub checked_at: u32,
	/// 0x3b90, what the mouse is over: a civilization's box (0 to 31), a
	/// head (-2 less its index), or none (-1)
	pub hovered: i32,
	/// 0x3b94, the last of these that it refreshed the form for
	pub last_hovered: i32,
	/// 0x3b98, 1 for the column's order the other way
	pub reversed: i32,
	/// 0x3b9c, the head the table is sorted by, 0 to 4 (the score first)
	pub column: i32,
	/// 0x3ba0, 1 for each civilization's box that is checked; none for all
	pub shown_civilizations: [u8; 32],
	/// 0x3bc0, the check box's state
	pub all_checked: u8,
	/// 0x3bc1, 1 once the check box unchecked them all
	pub cleared: u8,
	pub pad1: [u8; 2],
}

impl HallOfFame {
	pub const SIZE: u32 = 0x3bc4;
	pub const LABEL_COUNT: u32 = 24;
	pub const LABEL_SIZE: u32 = 0x104;
	pub const HEAD_COUNT: u32 = 5;
	/// The labels' places.
	pub const TITLE: u32 = 0;
	pub const CIVILIZATIONS_HEAD: u32 = 1;
	pub const RANK_SUFFIX: u32 = 5;
	pub const FIRST_VICTORY: u32 = 7;
	pub const RANK_HEAD: u32 = 13;
	pub const FIRST_HEAD: u32 = 14;
	pub const CHECK_BOX_LABEL: u32 = 19;
	pub const LOSS: u32 = 22;
	pub const WIN: u32 = 23;
	/// `hovered` of nothing, and of head k.
	pub const NOTHING: i32 = -1;
	pub const fn head(k: i32) -> i32 {
		-2 - k
	}
}

impl WindowClass for CampaignRecordWindow {
	const CLASS: ClassId = ClassId::CampaignRecordWindow;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		let form = GraphicWindow::zeroed(windows, es);
		let exit_button = windows.make::<FlatButton>(es);
		let hall_of_fame_button = windows.make::<FlatButton>(es);
		let next_button = windows.make::<FlatButton>(es);
		Self {
			form,
			background: Held(es.sprites.insert(Sprite::default())),
			exit_button,
			hall_of_fame_button,
			next_images: std::array::from_fn(|_| Held(es.sprites.insert(Sprite::default()))),
			next_button,
			show_next: 0,
			pad1: [0; 3],
			result: 0,
			next_path: FixedString::new(),
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.form.embedded(out);
		out.extend([
			self.exit_button.id,
			self.hall_of_fame_button.id,
			self.next_button.id,
		]);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.form.dropped(es);
		es.sprites.remove(self.background.0);
		for sprite in self.next_images {
			es.sprites.remove(sprite.0);
		}
	}
}

impl WindowClass for HallOfFame {
	const CLASS: ClassId = ClassId::HallOfFame;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		let form = GraphicWindow::zeroed(windows, es);
		let button = windows.make::<FlatButton>(es);
		let scroll_bar = windows.make::<ScrollBar>(es);
		Self {
			form,
			labels: [FixedString::new(); 24],
			background: Held(es.sprites.insert(Sprite::default())),
			unused_sprites: std::array::from_fn(|_| Held(es.sprites.insert(Sprite::default()))),
			button,
			scores: HighScoreList::default(),
			shown: HighScoreList::default(),
			scroll_bar,
			civilizations: [HallRect::default(); 32],
			heads: [HallRect::default(); 5],
			check_box: HallRect::default(),
			unused_box: [0; 4],
			close_box: HallRect::default(),
			reserved: [0; 2],
			checked_at: 0,
			hovered: 0,
			last_hovered: 0,
			reversed: 0,
			column: 0,
			shown_civilizations: [0; 32],
			all_checked: 0,
			cleared: 0,
			pad1: [0; 2],
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.form.embedded(out);
		out.extend([self.button.id, self.scroll_bar.id]);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.form.dropped(es);
		for sprite in std::iter::once(self.background).chain(self.unused_sprites) {
			es.sprites.remove(sprite.0);
		}
	}
}
