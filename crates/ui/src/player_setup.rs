//! The player setup screen (vtables player_setup_vtable and, of its
//! surface, player_setup_surface_vtable), which game_set_up makes on its
//! stack: the player's civilization, its leader and the custom leader's
//! names, the difficulty, the aggression, the rules, the limits and the
//! victory conditions, and each other player's civilization in a picker of
//! its own.

use civ3_base::{Fields, FixedString};
use civ3_engine::drawing::DrawingFontRef;
use civ3_engine::flc::Sprite;
use civ3_engine::pcx::Surface;
use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;
use civ3_game::new_game::CustomLeader;

use crate::controls::Button;
use crate::engine::form::Form;
use crate::leader_art::LeaderArt;
use crate::picker::{HeldPicker, PickerClass};
use crate::windows::{ClassId, Embedded, Held, WindowClass, Windows};

/// `civ3::PlayerSetupPicker` (vtable player_setup_picker_vtable,
/// 0x0066e460), 0x34d8 bytes: a picker of the screen's other players,
/// which player it is and where the screen made it. Its fields lie past
/// the picker's base.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct PlayerSetupPicker {
	/// 0x34bc, the screen it is on
	#[layout(offset = 0x34bc)]
	#[hash(skip)]
	pub screen: Option<WindowId>,
	/// 0x34c0, the other player's index, from 0 (the second player)
	pub player: i32,
	/// 0x34c4
	pub unknown_34c4: i32,
	/// 0x34c8
	pub x: i32,
	/// 0x34cc
	pub y: i32,
	/// 0x34d0
	pub width: i32,
	/// 0x34d4, 100
	pub height: i32,
}

impl PlayerSetupPicker {
	pub const size: u32 = 0x34d8;
}

/// `civ3::PlayerSetup` (vtables player_setup_vtable, 0x0066e2f0, and its
/// surface's player_setup_surface_vtable, 0x0066e2dc), 0x6ca34 bytes.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct PlayerSetup {
	#[hash(skip)]
	pub form: Form,
	/// 0x00574, timeGetTime of the leader's last frame
	pub leader_time: u32,
	/// 0x00578
	pub ok_tip: FixedString<0x100>,
	/// 0x00678
	pub back_tip: FixedString<0x100>,
	/// 0x00778, the leader's head is drawn on
	#[hash(skip)]
	pub leader_surface: Held<Surface>,
	/// 0x00a30
	#[hash(skip)]
	pub leader: LeaderArt,
	// Its fonts: the title's (24), the headings' (16) and the texts' (14).
	/// 0x00ea4
	#[hash(skip)]
	pub title_font: Option<DrawingFontRef>,
	/// 0x00ea8
	#[hash(skip)]
	pub heading_font: Option<DrawingFontRef>,
	/// 0x00eac
	#[hash(skip)]
	pub text_font: Option<DrawingFontRef>,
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
	pub ok_button: Embedded<Button>,
	/// 0x016e4, Back (-1)
	#[hash(skip)]
	pub back_button: Embedded<Button>,
	/// 0x01db8, Description (1)
	#[hash(skip)]
	pub description_button: Embedded<Button>,
	/// 0x0248c, Game Limits (2)
	#[hash(skip)]
	pub limits_button: Embedded<Button>,
	/// 0x02b60, its hit map, a surface whose pixels are the spots of its
	/// choices
	#[hash(skip)]
	pub hit_map: Held<Surface>,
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
	/// 0x02e2c
	pub unknown_2e2c: i32,
	/// 0x02e30, the victory conditions: the victory point limit to the
	/// gold for a capture, in the scenario's order (GameSetup's 0x7c to
	/// 0xac)
	pub victory: [i32; 13],
	/// 0x02e64, the other players' civilizations, 0 for none: the run's
	/// caller's array (`run_setup`'s `civs`), which the screen holds while
	/// it runs and gives back as the run ends
	#[hash(skip)]
	pub civs: Option<Vec<i32>>,
	/// 0x02e68
	pub hovered: i32,
	/// 0x02e6c, -1 for none
	pub open_picker: i32,
	/// 0x02e70
	pub custom_leader: CustomLeader,
	/// 0x02f28
	#[hash(skip)]
	pub pickers: [HeldPicker<PlayerSetupPicker>; 32],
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
	pub const size: u32 = 0x6ca34;
}

impl WindowClass for PlayerSetup {
	const CLASS: ClassId = ClassId::PlayerSetup;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		let form = Form::zeroed(windows, es);
		let leader_surface = Held(es.surfaces.insert(Surface::default()));
		let leader = LeaderArt::zeroed(es);
		let mut sprite = || Held(es.sprites.insert(Sprite::default()));
		let background = sprite();
		let leader_frame = sprite();
		let description_box = std::array::from_fn(|_| sprite());
		let custom_leader_buttons = std::array::from_fn(|_| sprite());
		let ok_button = windows.make::<Button>(es);
		let back_button = windows.make::<Button>(es);
		let description_button = windows.make::<Button>(es);
		let limits_button = windows.make::<Button>(es);
		let hit_map = Held(es.surfaces.insert(Surface::default()));
		let pickers = std::array::from_fn(|_| {
			HeldPicker::new(windows.make_picker(es, PickerClass::PlayerSetupPicker(Box::default())))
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
			unknown_2e2c: 0,
			victory: [0; 13],
			civs: None,
			hovered: 0,
			open_picker: 0,
			custom_leader: CustomLeader::default(),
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

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;

	#[test]
	fn layouts() {
		assert_eq!(PlayerSetupPicker::LAYOUT.size, PlayerSetupPicker::size);
		for (path, at) in [
			("screen", 0x34bc),
			("player", 0x34c0),
			("unknown_34c4", 0x34c4),
			("x", 0x34c8),
			("y", 0x34cc),
			("width", 0x34d0),
			("height", 0x34d4),
		] {
			assert_eq!(
				civ3_base::layout::offset_of(&PlayerSetupPicker::LAYOUT, path),
				at,
				"{path}"
			);
		}
		assert_eq!(PlayerSetup::LAYOUT.size, PlayerSetup::size);
		for (path, at) in [
			("leader_time", 0x00574),
			("ok_tip", 0x00578),
			("back_tip", 0x00678),
			("leader_surface", 0x00778),
			("leader", 0x00a30),
			("title_font", 0x00ea4),
			("heading_font", 0x00ea8),
			("text_font", 0x00eac),
			("background", 0x00eb0),
			("leader_frame", 0x00edc),
			("description_box", 0x00f08),
			("custom_leader_buttons", 0x00f8c),
			("ok_button", 0x01010),
			("back_button", 0x016e4),
			("description_button", 0x01db8),
			("limits_button", 0x0248c),
			("hit_map", 0x02b60),
			("civilization", 0x02e18),
			("rules", 0x02e1c),
			("difficulty", 0x02e20),
			("aggression", 0x02e24),
			("turn_limit", 0x02e28),
			("unknown_2e2c", 0x02e2c),
			("victory", 0x02e30),
			("civs", 0x02e64),
			("hovered", 0x02e68),
			("open_picker", 0x02e6c),
			("custom_leader", 0x02e70),
			("pickers", 0x02f28),
			("result", 0x6ca28),
			("free_civs", 0x6ca2c),
			("fixed_players", 0x6ca30),
		] {
			assert_eq!(
				civ3_base::layout::offset_of(&PlayerSetup::LAYOUT, path),
				at,
				"{path}"
			);
		}
	}
}
