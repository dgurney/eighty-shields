//! The end-of-game screens, the victory screen (`VictoryScreen`, whose
//! methods are `screens::end_screens`') and the Historical Ranking
//! (`RankView`, whose methods are `screens::rank_view`'), with their
//! constructors and destructors.

use civ3_base::{Fields, FixedString};
use civ3_engine::flc::{FlicAnim, FlicSprite, Sprite};
use civ3_engine::pcx::BufferClass;
use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;

use crate::engine::form::GraphicWindow;
use crate::state::UiCx;
use crate::windows::{ClassId, Held, WindowClass, Windows};

/// `VictoryWin` (vtable victory_screen_vtable, 0x0066b888; its
/// surface's victory_screen_part_vtable, 0x0066b870), 0x8fc bytes: the
/// kind's picture with the leaders of the game around it and their remarks
/// in a bubble.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct VictoryScreen {
	#[hash(skip)]
	pub form: GraphicWindow,
	/// 0x574
	pub winner: i32,
	/// 0x578, VictoryScreen's kinds
	pub kind: i32,
	/// 0x57c
	pub done: i32,
	/// 0x580, timeGetTime of the current remark
	pub last_change: u32,
	/// 0x584, timeGetTime for the next remark
	pub next_change: u32,
	/// 0x588
	pub leader_count: i32,
	/// 0x58c, the player of each place (-1 for none; place 0 the screen
	/// player's)
	pub leaders: [i32; 8],
	/// 0x5ac
	pub remark: FixedString<0x100>,
	/// 0x6ac, the speaker's place, from 1
	pub speaker: i32,
	/// 0x6b0, close_box or -1
	pub hovered: i32,
	/// 0x6b4
	pub remark_lines: i32,
	/// 0x6b8
	pub bubble_x: i32,
	/// 0x6bc
	pub bubble_y: i32,
	/// 0x6c0
	#[hash(skip)]
	pub picture: Held<Sprite>,
	/// 0x6ec
	#[hash(skip)]
	pub leader_pictures: [Held<Sprite>; 8],
	/// 0x84c, the winner's LOVED_ icon (a culture victory)
	#[hash(skip)]
	pub loved: Held<Sprite>,
	/// 0x878, Art\VictoryScreen\textbubble_bot.pcx
	#[hash(skip)]
	pub bubble_bottom: Held<Sprite>,
	/// 0x8a4, textbubble_mid.pcx
	#[hash(skip)]
	pub bubble_middle: Held<Sprite>,
	/// 0x8d0, textbubble_top.pcx
	#[hash(skip)]
	pub bubble_top: Held<Sprite>,
}

impl VictoryScreen {
	pub const SIZE: u32 = 0x8fc;
	pub const CLOSE_BOX: i32 = 0x1f;
	pub const LEADER_SLOTS: u32 = 8;

	// Its kinds, from Game::EndKind; wonders uses defeat.pcx and
	// victory_points the domination's art.
	pub const CONQUEST: i32 = 0;
	pub const CULTURE: i32 = 1;
	pub const DIPLOMATIC: i32 = 2;
	pub const SPACE_RACE: i32 = 3;
	pub const DOMINATION: i32 = 4;
	pub const SCORE: i32 = 5;
	pub const RETIREMENT: i32 = 6;
	pub const DEFEAT: i32 = 7;
	pub const WONDERS: i32 = 8;
	pub const VICTORY_POINTS: i32 = 9;

	/// Its sprites held by value, in their order in it.
	pub fn sprites(&self) -> impl Iterator<Item = Held<Sprite>> + '_ {
		std::iter::once(self.picture)
			.chain(self.leader_pictures)
			.chain([
				self.loved,
				self.bubble_bottom,
				self.bubble_middle,
				self.bubble_top,
			])
	}

	/// The screen's vtables, as its constructor and destructor write them.
	fn set_class(cx: &mut UiCx<'_>, id: WindowId) {
		cx.ui.windows.window_mut(id).vtable = civ3_base::vtable!(VICTORY_SCREEN_VTABLE);
		cx.ui
			.windows
			.part_mut::<GraphicWindow>(id)
			.surface
			.buffer_vtable = BufferClass {
			vtable: civ3_base::vtable!(VICTORY_SCREEN_PART_VTABLE),
			owner_window: Some(id),
		};
	}

	/// Its constructor: its form's, its vtables, and its sprites'.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		GraphicWindow::construct(cx, id);
		VictoryScreen::set_class(cx, id);
		let sprites: Vec<_> = cx.ui.windows.part::<VictoryScreen>(id).sprites().collect();
		for sprite in sprites {
			cx.es.sprites[sprite.0] = Sprite::new();
		}
	}

	/// Its destructor (0x004f1990 / 0x004f1b20 / 0x004f73d0): its sprites',
	/// the last first, and its form's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		VictoryScreen::set_class(cx, id);
		let sprites: Vec<_> = cx.ui.windows.part::<VictoryScreen>(id).sprites().collect();
		for sprite in sprites.into_iter().rev() {
			let mut lent = std::mem::take(&mut cx.es.sprites[sprite.0]);
			lent.destruct(cx.es);
			cx.es.sprites[sprite.0] = lent;
		}
		GraphicWindow::destruct(cx, id);
	}
}

/// `civ3::RankView` (vtables rank_view_vtable, 0x0066b700, and its
/// surface's rank_view_part_vtable, 0x0066b6ec), 0xb98 bytes: the
/// Historical Ranking's high-striker screen.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct RankView {
	#[hash(skip)]
	pub form: GraphicWindow,
	/// 0x574, Ranking_background.pcx
	#[hash(skip)]
	pub background: Held<Sprite>,
	/// 0x5a0, banner.pcx (dim / lit)
	#[hash(skip)]
	pub banners: [Held<Sprite>; 2],
	/// 0x5f8, bulb01.pcx..bulb14.pcx
	#[hash(skip)]
	pub bulbs: [Held<Sprite>; 14],
	/// 0x860, indexed by RankView::Warrior; entries of the engine's FLCs,
	/// as their players point at them
	#[hash(skip)]
	pub flcs: [Held<FlicAnim>; 4],
	/// 0xa70
	#[hash(skip)]
	pub players: [FlicSprite; 4],
	/// 0xb80
	pub phase_done: u8,
	/// 0xb81
	pub closed: u8,
	/// 0xb82
	pub smash_sounded: u8,
	/// 0xb83
	pub result_sounded: u8,
	/// 0xb84
	pub victory_sounded: u8,
	pub pad0: [u8; 3],
	/// 0xb88, timeGetTime
	pub phase_started: u32,
	/// 0xb8c, 0..2 (3 = finished)
	pub phase: i32,
	/// 0xb90, close_box or -1
	pub hovered: i32,
	/// 0xb94, last sounded bulb index or -1
	pub bulb_sounded: i32,
}

impl RankView {
	pub const SIZE: u32 = 0xb98;
	pub const CLOSE_BOX: i32 = 0x1f;
	pub const BULB_COUNT: i32 = 14;

	// RankView::Warrior, the FLCs' and their players' order.
	pub const SMASH: u32 = 0;
	pub const SCRATCH: u32 = 1;
	pub const VICTORY: u32 = 2;
	pub const DEATH: u32 = 3;

	/// Its sprites in their declared order.
	fn sprites(&self) -> Vec<Held<Sprite>> {
		let mut all = vec![self.background];
		all.extend(self.banners);
		all.extend(self.bulbs);
		all
	}

	/// The screen's vtables, as its constructor and destructor write them.
	fn set_class(cx: &mut UiCx<'_>, id: WindowId) {
		cx.ui.windows.window_mut(id).vtable = civ3_base::vtable!(RANK_VIEW_VTABLE);
		cx.ui
			.windows
			.part_mut::<GraphicWindow>(id)
			.surface
			.buffer_vtable = BufferClass {
			vtable: civ3_base::vtable!(RANK_VIEW_PART_VTABLE),
			owner_window: Some(id),
		};
	}

	/// Its constructor: its form's, its vtables, and its members' (its
	/// sprites, its FLCs and their players).
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		GraphicWindow::construct(cx, id);
		RankView::set_class(cx, id);
		let (sprites, flcs) = {
			let v = cx.ui.windows.part::<RankView>(id);
			(v.sprites(), v.flcs)
		};
		for sprite in sprites {
			cx.es.sprites[sprite.0] = Sprite::new();
		}
		for flc in flcs {
			cx.es.flcs[flc.0] = FlicAnim::new();
		}
		for player in cx.ui.windows.part_mut::<RankView>(id).players.iter_mut() {
			*player = FlicSprite::new();
		}
	}

	/// Its destructor (0x004f1a60): its members', the last first (its FLCs'
	/// players, its FLCs, its sprites), and its form's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		RankView::set_class(cx, id);
		for k in (0..4).rev() {
			let mut player = std::mem::take(&mut cx.ui.windows.part_mut::<RankView>(id).players[k]);
			player.destruct(cx.es);
			cx.ui.windows.part_mut::<RankView>(id).players[k] = player;
		}
		let (sprites, flcs) = {
			let v = cx.ui.windows.part::<RankView>(id);
			(v.sprites(), v.flcs)
		};
		for flc in flcs.into_iter().rev() {
			FlicAnim::destruct(cx.es, flc.0);
		}
		for sprite in sprites.into_iter().rev() {
			let mut lent = std::mem::take(&mut cx.es.sprites[sprite.0]);
			lent.destruct(cx.es);
			cx.es.sprites[sprite.0] = lent;
		}
		GraphicWindow::destruct(cx, id);
	}
}

impl WindowClass for RankView {
	const CLASS: ClassId = ClassId::RankView;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		let form = GraphicWindow::zeroed(windows, es);
		let mut sprite = || Held(es.sprites.insert(Sprite::default()));
		let background = sprite();
		let banners = std::array::from_fn(|_| sprite());
		let bulbs = std::array::from_fn(|_| sprite());
		Self {
			form,
			background,
			banners,
			bulbs,
			flcs: std::array::from_fn(|_| Held(es.flcs.insert(FlicAnim::default()))),
			players: Default::default(),
			phase_done: 0,
			closed: 0,
			smash_sounded: 0,
			result_sounded: 0,
			victory_sounded: 0,
			pad0: [0; 3],
			phase_started: 0,
			phase: 0,
			hovered: 0,
			bulb_sounded: 0,
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.form.embedded(out);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.form.dropped(es);
		for sprite in self.sprites() {
			es.sprites.remove(sprite.0);
		}
		for flc in self.flcs {
			es.flcs.remove(flc.0);
		}
	}
}

impl WindowClass for VictoryScreen {
	const CLASS: ClassId = ClassId::VictoryScreen;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		let form = GraphicWindow::zeroed(windows, es);
		let mut sprite = || Held(es.sprites.insert(Sprite::default()));
		Self {
			form,
			winner: 0,
			kind: 0,
			done: 0,
			last_change: 0,
			next_change: 0,
			leader_count: 0,
			leaders: [0; 8],
			remark: FixedString::new(),
			speaker: 0,
			hovered: 0,
			remark_lines: 0,
			bubble_x: 0,
			bubble_y: 0,
			picture: sprite(),
			leader_pictures: std::array::from_fn(|_| sprite()),
			loved: sprite(),
			bubble_bottom: sprite(),
			bubble_middle: sprite(),
			bubble_top: sprite(),
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.form.embedded(out);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.form.dropped(es);
		for sprite in self.sprites() {
			es.sprites.remove(sprite.0);
		}
	}
}
