//! The network game's setup screen (the global mp_session, "MULTIPLAYER
//! SETUP"), on which the players of a network, hotseat or e-mail game
//! choose the game's settings, their slots, civilizations and rules before
//! Launch, and send each other messages, and its pickers (`MpSetupSlot`);
//! its life, its run from the main menu, its drawing, its input and its
//! checks before Launch (`mp::mp_setup_*`); and the in-game screen that a
//! network game's start runs (`mp::mp_setup_start::mp_setup_screen`).

use civ3_base::{Fields, FixedString};
use civ3_engine::flc::Sprite;
use civ3_engine::pcx::Surface;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::state::EngineState;
use civ3_game::state::HeapArray;

use crate::controls::Button;
use crate::engine::form::Form;
use crate::picker::{HeldPicker, PickerClass, PickerRef};
use crate::scroll_bar::ScrollBar;
use crate::text_field::TextField;
use crate::windows::{ClassId, Embedded, Held, WindowClass, Windows};

/// `civ3::MpSetupSlot` (constructor 0x004961e0, vtable mp_setup_slot_vtable,
/// 0x006676b0), 0x34c0 bytes: a picker of the screen, with its id, by which
/// the screen's choice handler (slot 8, 0x00484dc0) and its open (slot 0,
/// 0x00484a00) tell the pickers apart. Its fields lie past the picker's
/// base.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct MpSetupSlot {
	/// 0x34bc, 0 from the constructor
	#[layout(offset = 0x34bc)]
	pub id: i32,
}

impl MpSetupSlot {
	pub const size: u32 = 0x34c0;

	// MpSetupSlot::Id: the game's settings in the screen's left column (0
	// to 10), the players' slots (11 to 18) and their civilizations (19 to
	// 26).
	pub const game_type: i32 = 0;
	pub const game_mode: i32 = 1;
	pub const turn_timer: i32 = 2;
	pub const world_size: i32 = 3;
	pub const barbarians: i32 = 4;
	pub const land_mass: i32 = 5;
	pub const water: i32 = 6;
	pub const climate: i32 = 7;
	pub const temperature: i32 = 8;
	pub const age: i32 = 9;
	pub const difficulty: i32 = 10;
	pub const first_player: i32 = 11;
	pub const first_civ: i32 = 19;

	/// The id of a picker of this class.
	pub fn id_of(windows: &Windows, picker: PickerRef) -> i32 {
		match &windows.pickers[picker].class {
			PickerClass::MpSetupSlot(slot) => slot.id,
			_ => unreachable!("a setup screen's picker"),
		}
	}

	pub fn set_id(windows: &mut Windows, picker: PickerRef, id: i32) {
		match &mut windows.pickers[picker].class {
			PickerClass::MpSetupSlot(slot) => slot.id = id,
			_ => unreachable!("a setup screen's picker"),
		}
	}
}

/// `civ3::MpSession` (constructor 0x00496010, vtables mp_session_vtable,
/// 0x00667540, and its surface's mp_session_surface_vtable, 0x00667528),
/// 0x73fc8 bytes, as far as its code reads it. Its ring of messages is on
/// the heap, as large as the original's array.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct MpSession {
	#[hash(skip)]
	pub form: Form,
	/// 0x00574, the Game Limits button's images, from the Civilopedia's
	/// description box
	#[hash(skip)]
	pub limits_sprites: [Held<Sprite>; 3],
	/// 0x005f8, "Game Limits"
	#[hash(skip)]
	pub limits_button: Embedded<Button>,
	/// 0x00ccc, the game's mode as the game mode's picker last chose it
	/// [guess: a scenario's, a loaded game's, or a new one's]
	pub from_save: u8,
	/// 0x00ccd, 1 from the set-up
	pub unknown_ccd: u8,
	/// 0x00cce, whether the main menu joins a session by its name
	/// (mp_session_name) rather than hosts one: the set-up joins it, and
	/// shows its popup where that fails (mp_session_joining)
	pub session_joining: u8,
	/// 0x00ccf
	pub sends_scenario: u8,
	/// 0x00cd0, the game's settings (`MpSetupSlot`'s ids 0 to 10)
	#[hash(skip)]
	pub settings: [HeldPicker<MpSetupSlot>; 11],
	/// 0x25110, whether this machine hosts the session, as the run found it
	/// (mp_host's is_host, 0x0047b550)
	pub hosting: u8,
	pub pad_25111: [u8; 3],
	/// 0x25114, the X
	#[hash(skip)]
	pub close_button: Embedded<Button>,
	/// 0x257e8, art\Multiplayer\x_setup background.pcx
	#[hash(skip)]
	pub background: Held<Sprite>,
	/// 0x25814, from art\Multiplayer\x_all buttons.pcx: the players' ready
	/// buttons' three images, and two more sets of three; the last two of
	/// the third from art\Espionage\x_espionage parts2.pcx
	#[hash(skip)]
	pub ready_sprites: [Held<Sprite>; 3],
	/// 0x25898
	#[hash(skip)]
	pub unknown_sprites_25898: [Held<Sprite>; 3],
	/// 0x2591c
	#[hash(skip)]
	pub unknown_sprites_2591c: [Held<Sprite>; 3],
	/// 0x259a0 [what: not known], which only its constructor and destructor
	/// touch
	#[hash(skip)]
	pub surface: Surface,
	/// 0x25c58, the players' ready buttons, one a slot; the host's seven,
	/// the second to the eighth, are made where this machine hosts
	#[hash(skip)]
	pub ready_buttons: [Embedded<Button>; 8],
	/// 0x292f8, the players' civilizations (`MpSetupSlot::first_civ` on)
	#[hash(skip)]
	pub civs: [HeldPicker<MpSetupSlot>; 8],
	/// 0x438f8, the players' slots (`MpSetupSlot::first_player` on)
	#[hash(skip)]
	pub players: [HeldPicker<MpSetupSlot>; 8],
	/// 0x5def8, the line the player types a message in
	#[hash(skip)]
	pub chat_field: Embedded<TextField>,
	/// 0x5f89c, the messages' scroll bar
	#[hash(skip)]
	pub messages_bar: Embedded<ScrollBar>,
	/// 0x60c5c, the game rules' scroll bar, 0 to 4
	#[hash(skip)]
	pub rules_bar: Embedded<ScrollBar>,
	/// 0x6201c, where the screen marks the local player's row [guess],
	/// made by the run for the local machine's slot
	pub own_row: UiRect,
	/// 0x6202c, the screen's spots, as the set-up places them [what: each
	/// one's]
	pub unknown_rects: [UiRect; 5],
	/// 0x6207c, the strip left of each slot's row (x 370 to 392), where a
	/// loaded game's or a scenario's player numbers are drawn
	/// (`MpSession::draw_numbers`) and whose clicks change a Computer's or a
	/// person's number (`MpSession::left_up`, `on_right_up`)
	pub number_spots: [UiRect; 8],
	/// 0x620fc, the run's result: 0 left, 1 started, 2 to 5 kicked,
	/// cancelled, full and a bad version (`screens::front_end`)
	pub result: i32,
	/// 0x62100, hovers [guess: the local row's mark (62100), the two
	/// buttons' texts in the frame (62101, 62102), the local player's
	/// number (62103)], cleared by the set-up
	pub unknown_62100: u8,
	/// 0x62101
	pub unknown_62101: u8,
	/// 0x62102
	pub unknown_62102: u8,
	/// 0x62103
	pub unknown_62103: u8,
	/// 0x62104, by slot (1 to 8), cleared by the set-up
	pub owes_files: [u8; 9],
	/// 0x6210d
	pub counting_down: u8,
	/// 0x6210e
	pub setup_changed: u8,
	/// 0x6210f
	pub unknown_6210f: u8,
	/// 0x62110, whether the screen changed since it was last drawn: the
	/// hovers, the scroll bars, a message's lines counted [guess: which its
	/// poll redraws it for]
	pub redraw: u8,
	/// 0x62111
	pub leaving: u8,
	/// 0x62112
	pub custom_rules: u8,
	/// 0x62113, by slot, cleared by the set-up
	pub owes_scenario: [u8; 9],
	/// 0x6211c, by slot, cleared by the set-up
	pub owes_save_query: [u8; 9],
	/// 0x62125, the messages, a ring of 256: each one's text, colour (0 the
	/// default) and lines as the last draw wrapped it (-1 not yet drawn)
	pub messages: HeapArray<FixedString<0x104>, 256>,
	pub pad_72525: [u8; 3],
	/// 0x72528
	pub message_colors: [i32; 256],
	/// 0x72928
	pub message_lines: [i32; 256],
	/// 0x72d28, the session's name, which the main menu gives a join
	/// (mp_session_name), and its flag (`session_name_flag`) [what: the
	/// flag]
	pub session_name: FixedString<0x104>,
	/// 0x72e2c, most recent setup file
	pub setup_load_path: FixedString<0x104>,
	/// 0x72f30, the text that the screen builds its labels and messages in
	pub text: FixedString<0x1000>,
	/// 0x73f30, the messages' ring: the first, the last and the scroll
	/// bar's place
	pub first_message: i32,
	/// 0x73f34
	pub last_message: i32,
	/// 0x73f38
	pub messages_scroll: i32,
	/// 0x73f3c, -1 from the set-up
	pub unknown_73f3c: i32,
	/// 0x73f40, the rules' scroll bar's place
	pub rules_scroll: i32,
	/// 0x73f44, -1 from the set-up
	pub unknown_73f44: i32,
	/// 0x73f48, -1 from the set-up
	pub countdown_began: i32,
	/// 0x73f4c
	pub last_poll: i32,
	/// 0x73f50, -1 from the set-up
	pub unknown_73f50: i32,
	/// 0x73f54, -1 from the set-up
	pub countdown_seconds: i32,
	/// 0x73f58, by slot, 1 from the set-up
	pub owes_record: [u8; 9],
	pub pad_73f61: [u8; 3],
	/// 0x73f64, mp_session_name_flag
	pub session_name_flag: i32,
	/// 0x73f68, timeGetTime's as the set-up ran
	pub opened_at: u32,
	/// 0x73f6c, by slot; the host's (1) set where this machine hosts
	pub joined: [u8; 9],
	pub pad_73f75: [u8; 3],
	/// 0x73f78, by slot, -1 from the set-up
	pub joined_at: [i32; 9],
	/// 0x73f9c, by slot, 1 from the set-up
	pub ready: [u8; 9],
	pub pad_73fa5: [u8; 3],
	/// 0x73fa8, the critical section that the main menu initializes while
	/// the session sets up, whose bytes nothing reads
	pub lock: [u8; 0x18],
	/// 0x73fc0, 0 where the game mode's handler changes the mode
	pub unknown_73fc0: i32,
	/// 0x73fc4
	pub unknown_73fc4: i32,
}

impl MpSession {
	pub const size: u32 = 0x73fc8;

	pub const log_black: u32 = 0x80000000;
	pub const messages_count: u32 = 256;
	pub const message_size: u32 = 0x104;
	/// Its rows: the eight slots, 0x23 pixels apart.
	pub const row_height: i32 = 0x23;

	/// The number spot `k`: the eight of `number_spots`, and past them, as
	/// the original's reads of a ninth and on run, the rectangles that the
	/// screen's following fields make (the run's result, the hovers,
	/// `owes_files` and on); -1 is the rectangle before them, the last of
	/// `unknown_rects`.
	pub fn number_spot(&self, k: i32) -> UiRect {
		if k == -1 {
			return self.unknown_rects[4];
		}
		if (0..8).contains(&k) {
			return self.number_spots[k as usize];
		}
		let tail = self.after_number_spots();
		let at = (k as usize).wrapping_sub(8).wrapping_mul(16);
		let word = |w: usize| {
			let mut b = [0u8; 4];
			for (i, byte) in b.iter_mut().enumerate() {
				*byte = tail.get(at.wrapping_add(4 * w + i)).copied().unwrap_or(0);
			}
			i32::from_le_bytes(b)
		};
		UiRect {
			left: word(0),
			top: word(1),
			right: word(2),
			bottom: word(3),
		}
	}

	/// The bytes of the fields after `number_spots`, from the run's result
	/// to the first two messages: as far as a number spot of a slot up to
	/// 31 reaches.
	fn after_number_spots(&self) -> Vec<u8> {
		let mut bytes = Vec::with_capacity(0x29 + 2 * 0x104);
		bytes.extend_from_slice(&self.result.to_le_bytes());
		bytes.extend_from_slice(&[
			self.unknown_62100,
			self.unknown_62101,
			self.unknown_62102,
			self.unknown_62103,
		]);
		bytes.extend_from_slice(&self.owes_files);
		bytes.extend_from_slice(&[
			self.counting_down,
			self.setup_changed,
			self.unknown_6210f,
			self.redraw,
			self.leaving,
			self.custom_rules,
		]);
		bytes.extend_from_slice(&self.owes_scenario);
		bytes.extend_from_slice(&self.owes_save_query);
		bytes.extend_from_slice(self.messages[0].data());
		bytes.extend_from_slice(self.messages[1].data());
		bytes
	}

	/// Whether slot `k` has joined: `joined`, and past its nine, the bytes
	/// after it that the original's read reaches (its padding and
	/// `joined_at`), for a slot of the screen player's up to 31.
	pub fn has_joined(&self, k: i32) -> bool {
		let k = k as usize;
		let byte = match k {
			0..=8 => self.joined[k],
			9..=11 => self.pad_73f75[k - 9],
			12..=47 => self.joined_at[(k - 12) / 4].to_le_bytes()[(k - 12) % 4],
			_ => 0,
		};
		byte != 0
	}

	/// Mouse input starts one rectangle before the number spots, so slot
	/// zero uses the preceding rectangle (the last of `unknown_rects`, which
	/// the number spots follow) and slot one uses the first number spot.
	pub fn local_number_spot(&self, slot: i32) -> UiRect {
		self.number_spot(slot - 1)
	}

	/// `owes_record[p] = 1` for a player `p` of 0 to 31, as the draws of a
	/// saved game's rows write it: a player past the nine slots sets the
	/// byte of the fields after them that the original's write reaches
	/// (their padding, `session_name_flag`, `opened_at` and `joined`).
	pub fn set_owes_record(&mut self, p: usize) {
		match p {
			0..=8 => self.owes_record[p] = 1,
			9..=11 => self.pad_73f61[p - 9] = 1,
			12..=15 => {
				let mut b = self.session_name_flag.to_le_bytes();
				b[p - 12] = 1;
				self.session_name_flag = i32::from_le_bytes(b);
			}
			16..=19 => {
				let mut b = self.opened_at.to_le_bytes();
				b[p - 16] = 1;
				self.opened_at = u32::from_le_bytes(b);
			}
			20..=28 => self.joined[p - 20] = 1,
			29..=31 => self.pad_73f75[p - 29] = 1,
			_ => {}
		}
	}

	/// The timer setting is the third picker (original offset 0x7650).
	pub fn speed_picker(&self) -> PickerRef {
		self.settings[MpSetupSlot::turn_timer as usize].picker
	}

	/// The ready button of `slot` (1 to 8).
	pub fn slot_widget(&self, slot: u32) -> WindowId {
		self.ready_buttons[slot.wrapping_sub(1) as i32 as usize].id
	}

	/// Its pickers, the settings, the civilizations and the players', in the
	/// order the constructor makes them.
	pub fn pickers(&self) -> Vec<PickerRef> {
		self.settings
			.iter()
			.chain(&self.civs)
			.chain(&self.players)
			.map(|p| p.picker)
			.collect()
	}

	/// Its sprites held in the engine's arena.
	fn sprites(&self) -> impl Iterator<Item = &Held<Sprite>> {
		self.limits_sprites
			.iter()
			.chain(std::iter::once(&self.background))
			.chain(&self.ready_sprites)
			.chain(&self.unknown_sprites_25898)
			.chain(&self.unknown_sprites_2591c)
	}
}

fn held_sprites<const N: usize>(es: &mut EngineState) -> [Held<Sprite>; N] {
	std::array::from_fn(|_| Held(es.sprites.insert(Sprite::default())))
}

fn slot(windows: &mut Windows, es: &mut EngineState) -> HeldPicker<MpSetupSlot> {
	HeldPicker::new(windows.make_picker(es, PickerClass::MpSetupSlot(Box::default())))
}

impl WindowClass for MpSession {
	const CLASS: ClassId = ClassId::MpSession;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		let form = Form::zeroed(windows, es);
		let limits_sprites = held_sprites(es);
		let limits_button = windows.make::<Button>(es);
		let settings = std::array::from_fn(|_| slot(windows, es));
		let close_button = windows.make::<Button>(es);
		let background = Held(es.sprites.insert(Sprite::default()));
		let ready_sprites = held_sprites(es);
		let unknown_sprites_25898 = held_sprites(es);
		let unknown_sprites_2591c = held_sprites(es);
		let ready_buttons = std::array::from_fn(|_| windows.make::<Button>(es));
		let civs = std::array::from_fn(|_| slot(windows, es));
		let players = std::array::from_fn(|_| slot(windows, es));
		let chat_field = windows.make::<TextField>(es);
		let messages_bar = windows.make::<ScrollBar>(es);
		let rules_bar = windows.make::<ScrollBar>(es);
		Self {
			form,
			limits_sprites,
			limits_button,
			from_save: 0,
			unknown_ccd: 0,
			session_joining: 0,
			sends_scenario: 0,
			settings,
			hosting: 0,
			pad_25111: [0; 3],
			close_button,
			background,
			ready_sprites,
			unknown_sprites_25898,
			unknown_sprites_2591c,
			surface: Surface::default(),
			ready_buttons,
			civs,
			players,
			chat_field,
			messages_bar,
			rules_bar,
			own_row: UiRect::default(),
			unknown_rects: [UiRect::default(); 5],
			number_spots: [UiRect::default(); 8],
			result: 0,
			unknown_62100: 0,
			unknown_62101: 0,
			unknown_62102: 0,
			unknown_62103: 0,
			owes_files: [0; 9],
			counting_down: 0,
			setup_changed: 0,
			unknown_6210f: 0,
			redraw: 0,
			leaving: 0,
			custom_rules: 0,
			owes_scenario: [0; 9],
			owes_save_query: [0; 9],
			messages: HeapArray::default(),
			pad_72525: [0; 3],
			message_colors: [0; 256],
			message_lines: [0; 256],
			session_name: FixedString::new(),
			setup_load_path: FixedString::new(),
			text: FixedString::new(),
			first_message: 0,
			last_message: 0,
			messages_scroll: 0,
			unknown_73f3c: 0,
			rules_scroll: 0,
			unknown_73f44: 0,
			countdown_began: 0,
			last_poll: 0,
			unknown_73f50: 0,
			countdown_seconds: 0,
			owes_record: [0; 9],
			pad_73f61: [0; 3],
			session_name_flag: 0,
			opened_at: 0,
			joined: [0; 9],
			pad_73f75: [0; 3],
			joined_at: [0; 9],
			ready: [0; 9],
			pad_73fa5: [0; 3],
			lock: [0; 0x18],
			unknown_73fc0: 0,
			unknown_73fc4: 0,
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.form.embedded(out);
		out.extend([self.limits_button.id, self.close_button.id]);
		out.extend(self.ready_buttons.iter().map(|b| b.id));
		out.extend([self.chat_field.id, self.messages_bar.id, self.rules_bar.id]);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.form.dropped(es);
		for sprite in self.sprites() {
			es.sprites.remove(sprite.0);
		}
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;

	#[test]
	fn layouts() {
		assert_eq!(MpSetupSlot::LAYOUT.size, MpSetupSlot::size);
		assert_eq!(MpSession::LAYOUT.size, MpSession::size);
		for (path, at) in [
			("limits_sprites", 0x00574),
			("limits_button", 0x005f8),
			("from_save", 0x00ccc),
			("unknown_ccd", 0x00ccd),
			("session_joining", 0x00cce),
			("sends_scenario", 0x00ccf),
			("settings", 0x00cd0),
			("hosting", 0x25110),
			("close_button", 0x25114),
			("background", 0x257e8),
			("ready_sprites", 0x25814),
			("unknown_sprites_25898", 0x25898),
			("unknown_sprites_2591c", 0x2591c),
			("surface", 0x259a0),
			("ready_buttons", 0x25c58),
			("civs", 0x292f8),
			("players", 0x438f8),
			("chat_field", 0x5def8),
			("messages_bar", 0x5f89c),
			("rules_bar", 0x60c5c),
			("own_row", 0x6201c),
			("unknown_rects", 0x6202c),
			("number_spots", 0x6207c),
			("result", 0x620fc),
			("unknown_62100", 0x62100),
			("unknown_62103", 0x62103),
			("owes_files", 0x62104),
			("counting_down", 0x6210d),
			("setup_changed", 0x6210e),
			("unknown_6210f", 0x6210f),
			("redraw", 0x62110),
			("leaving", 0x62111),
			("custom_rules", 0x62112),
			("owes_scenario", 0x62113),
			("owes_save_query", 0x6211c),
			("messages", 0x62125),
			("message_colors", 0x72528),
			("message_lines", 0x72928),
			("session_name", 0x72d28),
			("setup_load_path", 0x72e2c),
			("text", 0x72f30),
			("first_message", 0x73f30),
			("last_message", 0x73f34),
			("messages_scroll", 0x73f38),
			("unknown_73f3c", 0x73f3c),
			("rules_scroll", 0x73f40),
			("unknown_73f44", 0x73f44),
			("countdown_began", 0x73f48),
			("last_poll", 0x73f4c),
			("unknown_73f50", 0x73f50),
			("countdown_seconds", 0x73f54),
			("owes_record", 0x73f58),
			("session_name_flag", 0x73f64),
			("opened_at", 0x73f68),
			("joined", 0x73f6c),
			("joined_at", 0x73f78),
			("ready", 0x73f9c),
			("lock", 0x73fa8),
			("unknown_73fc0", 0x73fc0),
			("unknown_73fc4", 0x73fc4),
		] {
			assert_eq!(
				civ3_base::layout::offset_of(&MpSession::LAYOUT, path),
				at,
				"{path}"
			);
		}
	}
}
