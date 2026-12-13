//! The player setup screen (vtables player_setup_vtable and, of its
//! surface, player_setup_surface_vtable), which game_set_up makes on its
//! stack: the player's civilization, its leader and the custom leader's
//! names, the difficulty, the aggression, the rules, the limits and the
//! victory conditions, and each other player's civilization in a picker of
//! its own.

use civ3_base::{Fields, FixedString};
use civ3_engine::drawing::FontRef;
use civ3_engine::flc::Sprite;
use civ3_engine::pcx::Buffer;
use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;
use civ3_game::new_game::CustomLeaderInfo;

use crate::controls::FlatButton;
use crate::engine::form::GraphicWindow;
use crate::leader_art::CivHead;
use crate::picker::{ComboBoxClass, HeldComboBox};
use crate::windows::{ClassId, Embedded, Held, WindowClass, Windows};

/// `PLSComboBox` (vtable player_setup_combo_box_vtable,
/// 0x0066e460), 0x34d8 bytes: a picker of the screen's other players,
/// which player it is and where the screen made it. Its fields lie past
/// the picker's base.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct PlayerSetupComboBox {
	/// 0x34bc, the screen it is on
	#[layout(offset = 0x34bc)]
	#[hash(skip)]
	pub screen: Option<WindowId>,
	/// 0x34c0, the other player's index, from 0 (the second player)
	pub player: i32,
	/// 0x34c4, skipped by both PLSComboBox and PWComboBox
	/// before the position and size.
	pub reserved: i32,
	/// 0x34c8
	pub x: i32,
	/// 0x34cc
	pub y: i32,
	/// 0x34d0
	pub width: i32,
	/// 0x34d4, 100
	pub height: i32,
}

impl PlayerSetupComboBox {
	pub const SIZE: u32 = 0x34d8;
}

/// `civ3::PlayerSetup` (vtables player_setup_vtable, 0x0066e2f0, and its
/// surface's player_setup_surface_vtable, 0x0066e2dc), 0x6ca34 bytes.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct PlayerSetup {
	#[hash(skip)]
	pub form: GraphicWindow,
	/// 0x00574, timeGetTime of the leader's last frame
	pub leader_time: u32,
	/// 0x00578
	pub ok_tip: FixedString<0x100>,
	/// 0x00678
	pub back_tip: FixedString<0x100>,
	/// 0x00778, the leader's head is drawn on
	#[hash(skip)]
	pub leader_surface: Held<Buffer>,
	/// 0x00a30
	#[hash(skip)]
	pub leader: CivHead,
	// Its fonts: the title's (24), the headings' (16) and the texts' (14).
	/// 0x00ea4
	#[hash(skip)]
	pub title_font: Option<FontRef>,
	/// 0x00ea8
	#[hash(skip)]
	pub heading_font: Option<FontRef>,
	/// 0x00eac
	#[hash(skip)]
	pub text_font: Option<FontRef>,
	/// 0x00eb0
	#[hash(skip)]
	pub background: Held<Sprite>,
	/// 0x00edc
	#[hash(skip)]
	pub leader_frame: Held<Sprite>,
	/// 0x00f08
	#[hash(skip)]
	pub description_box: [Held<Sprite>; 3],
	/// 0x00f8c
	#[hash(skip)]
	pub custom_leader_buttons: [Held<Sprite>; 3],
	/// 0x01010, Continue (0)
	#[hash(skip)]
	pub ok_button: Embedded<FlatButton>,
	/// 0x016e4, Back (-1)
	#[hash(skip)]
	pub back_button: Embedded<FlatButton>,
	/// 0x01db8, Description (1)
	#[hash(skip)]
	pub description_button: Embedded<FlatButton>,
	/// 0x0248c, Game Limits (2)
	#[hash(skip)]
	pub limits_button: Embedded<FlatButton>,
	/// 0x02b60, its hit map, a surface whose pixels are the spots of its
	/// choices
	#[hash(skip)]
	pub hit_map: Held<Buffer>,
	/// 0x02e18, the player's, the scenario's count for random
	pub civilization: i32,
	/// 0x02e1c, Game::flags' bits
	pub rules: u32,
	/// 0x02e20
	pub difficulty: i32,
	/// 0x02e24
	pub aggression: i32,
	/// 0x02e28
	pub turn_limit: i32,
	/// 0x02e2c, unused in the original, second page for expanded rosters
	pub civilization_page: i32,
	/// 0x02e30, the victory conditions: the victory point limit to the
	/// gold for a capture, in the scenario's order (ScenarioGameInfo's 0x7c to
	/// 0xac)
	pub victory: [i32; 13],
	/// 0x02e64, the other players' civilizations, 0 for none: the run's
	/// caller's array (`show`'s `civs`), which the screen holds while
	/// it runs and gives back as the run ends
	#[hash(skip)]
	pub civs: Option<Vec<i32>>,
	/// 0x02e68
	pub hovered: i32,
	/// 0x02e6c, -1 for none
	pub open_picker: i32,
	/// 0x02e70
	pub custom_leader: CustomLeaderInfo,
	/// 0x02f28
	#[hash(skip)]
	pub pickers: [HeldComboBox<PlayerSetupComboBox>; 32],
	/// 0x6ca28, 0 accepted
	pub result: i32,
	/// 0x6ca2c, the scenario's civilizations that a player may still take
	/// (a byte of operator new's each, 1 or 0), or null
	#[hash(skip)]
	pub free_civs: Option<Vec<u8>>,
	/// 0x6ca30, the other players that the scenario fixes, a bit each
	pub fixed_players: u32,
}

impl PlayerSetup {
	pub const SIZE: u32 = 0x6ca34;
}

impl WindowClass for PlayerSetup {
	const CLASS: ClassId = ClassId::PlayerSetup;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		let form = GraphicWindow::zeroed(windows, es);
		let leader_surface = Held(es.surfaces.insert(Buffer::default()));
		let leader = CivHead::zeroed(es);
		let mut sprite = || Held(es.sprites.insert(Sprite::default()));
		let background = sprite();
		let leader_frame = sprite();
		let description_box = std::array::from_fn(|_| sprite());
		let custom_leader_buttons = std::array::from_fn(|_| sprite());
		let ok_button = windows.make::<FlatButton>(es);
		let back_button = windows.make::<FlatButton>(es);
		let description_button = windows.make::<FlatButton>(es);
		let limits_button = windows.make::<FlatButton>(es);
		let hit_map = Held(es.surfaces.insert(Buffer::default()));
		let pickers = std::array::from_fn(|_| {
			HeldComboBox::new(
				windows.make_picker(es, ComboBoxClass::PlayerSetupComboBox(Box::default())),
			)
		});
		Self {
			form,
			leader_time: 0,
			ok_tip: FixedString::new(),
			back_tip: FixedString::new(),
			leader_surface,
			leader,
			title_font: None,
			heading_font: None,
			text_font: None,
			background,
			leader_frame,
			description_box,
			custom_leader_buttons,
			ok_button,
			back_button,
			description_button,
			limits_button,
			hit_map,
			civilization: 0,
			rules: 0,
			difficulty: 0,
			aggression: 0,
			turn_limit: 0,
			civilization_page: 0,
			victory: [0; 13],
			civs: None,
			hovered: 0,
			open_picker: 0,
			custom_leader: CustomLeaderInfo::default(),
			pickers,
			result: 0,
			free_civs: None,
			fixed_players: 0,
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.form.embedded(out);
		out.extend([
			self.ok_button.id,
			self.back_button.id,
			self.description_button.id,
			self.limits_button.id,
		]);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.form.dropped(es);
		self.leader.dropped(es);
		for sprite in [self.background, self.leader_frame]
			.iter()
			.chain(&self.description_box)
			.chain(&self.custom_leader_buttons)
		{
			es.sprites.remove(sprite.0);
		}
		es.surfaces.remove(self.leader_surface.0);
		es.surfaces.remove(self.hit_map.0);
	}
}
