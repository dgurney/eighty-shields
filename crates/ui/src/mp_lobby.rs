//! The network game's lobby (the global `mp_lobby`), which the main menu's
//! Internet and LAN choices run (`screens::front_end`): the games found on
//! the LAN, filtered and sorted by a column, the buttons Host, Join,
//! Refresh, Filters, the player's nick, the password and Direct IP, and
//! GameSpy's chat. GameSpy is dropped (`libs::gamespy`): the lobby's
//! connect to it fails as it does without GameSpy's servers, its Location
//! is then the LAN's (0), and its Internet games, chat and rooms are never
//! reached and are left out. Its result is the main menu's: 0 for none, 2
//! for a game hosted or joined; the Internet's 1 and 3 come only from
//! GameSpy's rooms.

use civ3_base::{Fields, FixedString};
use civ3_engine::flc::Sprite;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::state::EngineState;
use civ3_game::state::HeapArray;

use crate::controls::Button;
use crate::engine::form::Form;
use crate::scroll_bar::ScrollBar;
use crate::text_field::TextField;
use crate::windows::{ClassId, Embedded, Held, WindowClass, Windows};

/// `civ3::MpGame`, 0x12c bytes: a game of the lobby's lists (its
/// constructor 0x00483f40 and destructor 0x00483f80 reset it alike): the
/// network layer's record of a host found (0x0049b580's, which the list's
/// fill copies whole, 0x00481f33), whose application data is the host's
/// session description (0x0048f960).
#[derive(Fields, Clone, Copy, Debug, Default, PartialEq, Eq)]
#[save(none)]
pub struct MpGame {
	/// 0x000, the session's, "" for an empty slot
	pub name: FixedString<0x104>,
	/// 0x104, the game's kinds, -1 from the reset: its turns (0
	/// simultaneous, 1 turn based, 2 turnless, 3 hot seat, 4 play by
	/// e-mail; the row's labels from 0x1e8), its rules (0 classic, 1
	/// standard, 2 scenario and on to 10 custom; the labels from 0x194)
	/// and its state (0 open, 1 password, 2 locked, 3 in progress; the
	/// labels from 0x14c)
	pub turns: i32,
	/// 0x108
	pub rules: i32,
	/// 0x10c
	pub state: i32,
	/// 0x110, -1 from the reset
	pub players: i32,
	/// 0x114, 8 from the reset
	pub most_players: i32,
	/// 0x118, in ms, -1 from the reset
	pub ping: i32,
	/// 0x11c, the game's version, which the list takes only where it is
	/// this one's (version_major and version_minor, 0x00481f15 to
	/// 0x00481f31)
	pub version_major: i32,
	/// 0x120
	pub version_minor: i32,
	/// 0x124
	pub version_letter: u8,
	pub pad_125: [u8; 0x12c - 0x125],
}

impl MpGame {
	pub const size: u32 = 0x12c;

	/// Its constructor (0x00483f40), which resets it.
	pub fn new() -> Self {
		let mut game = Self::default();
		game.reset();
		game
	}

	/// The reset, as its constructor and destructor and the lobby's set-up
	/// and fill (inlined) reset it: no name, its kinds, players and ping -1
	/// and at most 8 players.
	pub fn reset(&mut self) {
		self.name.data_mut()[0] = 0;
		self.turns = -1;
		self.rules = -1;
		self.state = -1;
		self.players = -1;
		self.most_players = 8;
		self.ping = -1;
	}

	/// Its bytes as the original lays it out, which the network layer
	/// carries as a session's description.
	pub fn to_bytes(&self) -> Vec<u8> {
		let mut bytes = vec![0u8; Self::size as usize];
		bytes[..0x104].copy_from_slice(self.name.data());
		let mut at = 0x104;
		for value in [
			self.turns,
			self.rules,
			self.state,
			self.players,
			self.most_players,
			self.ping,
			self.version_major,
			self.version_minor,
		] {
			bytes[at..at + 4].copy_from_slice(&value.to_le_bytes());
			at += 4;
		}
		bytes[0x124] = self.version_letter;
		bytes[0x125..].copy_from_slice(&self.pad_125);
		bytes
	}

	/// The game whose bytes are `bytes`, as the list's fill copies a host's
	/// answer whole (0x00481f33); an answer shorter than a game is taken
	/// with zeros after it.
	pub fn from_bytes(bytes: &[u8]) -> Self {
		let mut whole = [0u8; Self::size as usize];
		let n = bytes.len().min(whole.len());
		whole[..n].copy_from_slice(&bytes[..n]);
		let word = |at: usize| i32::from_le_bytes(whole[at..at + 4].try_into().unwrap());
		let mut game = Self::default();
		game.name.data_mut().copy_from_slice(&whole[..0x104]);
		game.turns = word(0x104);
		game.rules = word(0x108);
		game.state = word(0x10c);
		game.players = word(0x110);
		game.most_players = word(0x114);
		game.ping = word(0x118);
		game.version_major = word(0x11c);
		game.version_minor = word(0x120);
		game.version_letter = whole[0x124];
		game.pad_125.copy_from_slice(&whole[0x125..]);
		game
	}
}

/// `civ3::MpLobby` (vtables mp_lobby_vtable, 0x00667000, and its surface's
/// mp_lobby_surface_vtable, 0x00666fec), 0x142084 bytes. Its lists of games
/// and its chat's ring are on the heap, as large as the original's arrays.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct MpLobby {
	#[hash(skip)]
	pub form: Form,
	/// 0x000574, id 4
	#[hash(skip)]
	pub exit_button: Embedded<Button>,
	/// 0x000c48, art\Multiplayer\x_lobby background.pcx
	#[hash(skip)]
	pub background: Held<Sprite>,
	/// 0x000c74, art\Multiplayer\x_lobbybar.pcx
	#[hash(skip)]
	pub bar: Held<Sprite>,
	/// 0x000ca0, of art\Multiplayer\x_all buttons.pcx: the sort's column's
	/// arrows, descending and ascending, three small boxes, behind a game's
	/// ping by how long it is (below 200 ms, below 400, more), and a wide
	/// one that nothing draws
	#[hash(skip)]
	pub arrow_descending: Held<Sprite>,
	/// 0x000ccc
	#[hash(skip)]
	pub arrow_ascending: Held<Sprite>,
	/// 0x000cf8
	#[hash(skip)]
	pub small_boxes: [Held<Sprite>; 3],
	/// 0x000d7c
	#[hash(skip)]
	pub wide_box: Held<Sprite>,
	/// 0x000da8, the places of its buttons and labels, by `MpLobby`'s spots
	pub spots: [UiRect; 14],
	/// 0x000e88, its lists of games: GameSpy's rooms' (never filled without
	/// it) and the games shown, the LAN's
	pub rooms: HeapArray<MpGame, 0x800>,
	/// 0x096e88
	pub games: HeapArray<MpGame, 0x800>,
	/// 0x12ce88, the chat's line
	#[hash(skip)]
	pub chat_field: Embedded<TextField>,
	/// 0x12e82c, the chat's scroll bar
	#[hash(skip)]
	pub chat_scroll: Embedded<ScrollBar>,
	/// 0x12fbec, the games' scroll bar
	#[hash(skip)]
	pub games_scroll: Embedded<ScrollBar>,
	/// 0x130fac, conquests.ini's Location: 0 the LAN's games, 1 GameSpy's
	pub location: i32,
	/// 0x130fb0, the filters, conquests.ini's (PingFilters, PlayerFilters,
	/// TypeFilters, RulesFilters and StateFilters), as the set-up reads them
	/// (`MpFilters` has their bits): mp_filter_ping and the others
	pub ping_filter: i32,
	/// 0x130fb4
	pub player_filters: u32,
	/// 0x130fb8
	pub type_filters: u32,
	/// 0x130fbc
	pub rules_filters: u32,
	/// 0x130fc0
	pub state_filters: u32,
	/// 0x130fc4, GameSpy's chat: a ring of 256 lines, each with its count of
	/// lines drawn, -1 until it is first drawn; never written without
	/// GameSpy
	pub chat: HeapArray<FixedString<0x104>, 256>,
	/// 0x1413c4
	pub chat_lines: [i32; 256],
	/// 0x1417c4, conquests.ini's Net Name, spaces made '_'
	pub nick: FixedString<0x20>,
	/// 0x1417e4, the game selected, an index of `games`, or -1
	pub selected: i32,
	/// 0x1417e8, the spot under the pointer (`MpLobby`'s spots), a game's
	/// (its index plus `game_spot`), or -1
	pub hovered: i32,
	/// 0x1417ec, the ring's first line
	pub chat_first: i32,
	/// 0x1417f0, and its end
	pub chat_last: i32,
	/// 0x1417f4, the chat's scroll bar's place
	pub chat_scrolled: i32,
	/// 0x1417f8, the games' scroll bar's place, the first row shown
	pub games_scrolled: i32,
	/// 0x1417fc, the games shown, as their draw counts them
	pub games_count: i32,
	/// 0x141800, the spot whose tooltip is up, or -1
	pub tip_shown: i32,
	/// 0x141804, timeGetTime's at the list's last fill
	pub refreshed_at: u32,
	/// 0x141808, the column the games are sorted by (`MpLobby`'s columns)
	pub sort_column: i32,
	/// 0x14180c, the run's (`screens::front_end`'s cases)
	pub result: i32,
	/// 0x141810, set once the run has tried GameSpy (gamespy_peer_flag)
	pub gamespy_tried: u8,
	/// 0x141811, whether GameSpy's rooms are being listed (Refresh's
	/// "Cancel Refresh"), which only GameSpy's listing sets
	pub refreshing: u8,
	pub pad_141812: u8,
	/// 0x141813, whether the sort is ascending
	pub ascending: u8,
	/// 0x141814, conquests.ini's Password: a hosted game asks for one
	pub password: u8,
	/// 0x141815, set where the chat's lines outgrew its box, which the poll
	/// redraws
	pub chat_overflowed: u8,
	pub pad_141816: [u8; 2],
	/// 0x141818, the Direct IP button's images
	#[hash(skip)]
	pub direct_ip_sprites: [Held<Sprite>; 3],
	/// 0x14189c, id 0
	#[hash(skip)]
	pub direct_ip_button: Embedded<Button>,
	/// 0x141f70, the tooltip's text, a game's name
	pub tip: FixedString<0x104>,
	/// 0x142074, where the tooltip shows
	pub tip_rect: UiRect,
}

impl MpLobby {
	pub const size: u32 = 0x142084;

	pub const games_max: u32 = 0x800;
	/// The rows of games shown at once, and the place of the list: rows of
	/// 0x18 pixels from y 0x84.
	pub const rows: i32 = 0x12;
	pub const row_height: i32 = 0x18;
	pub const rows_top: i32 = 0x84;

	// MpLobby::Spot: the buttons and labels by their place in `spots`.
	pub const host: i32 = 0;
	pub const join: i32 = 1;
	pub const refresh: i32 = 2;
	pub const location_button: i32 = 3;
	/// Drawn, and takes the pointer without a change.
	pub const location_label: i32 = 4;
	pub const filters: i32 = 5;
	/// The six columns' headings, 6 to 11.
	pub const sort_name: i32 = 6;
	pub const nick_spot: i32 = 12;
	pub const password_spot: i32 = 13;
	/// A game's spot: its index plus this.
	pub const game_spot: i32 = 0xe;

	// MpLobby::Column
	pub const by_name: i32 = 0;
	pub const by_turns: i32 = 1;
	pub const by_rules: i32 = 2;
	pub const by_state: i32 = 3;
	pub const by_players: i32 = 4;
	pub const by_ping: i32 = 5;

	pub const chat_ring: u32 = 256;
	/// The list's refresh, in ms.
	pub const refresh_ms: u32 = 5000;
	/// Its vtable's slot of a scroll bar's move (`MpLobby::on_scroll`).
	pub const scroll_slot: u32 = 0xe8;
}

fn held_sprite(es: &mut EngineState) -> Held<Sprite> {
	Held(es.sprites.insert(Sprite::default()))
}

impl WindowClass for MpLobby {
	const CLASS: ClassId = ClassId::MpLobby;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		let form = Form::zeroed(windows, es);
		let exit_button = windows.make::<Button>(es);
		let background = held_sprite(es);
		let bar = held_sprite(es);
		let arrow_descending = held_sprite(es);
		let arrow_ascending = held_sprite(es);
		let small_boxes = std::array::from_fn(|_| held_sprite(es));
		let wide_box = held_sprite(es);
		let chat_field = windows.make::<TextField>(es);
		let chat_scroll = windows.make::<ScrollBar>(es);
		let games_scroll = windows.make::<ScrollBar>(es);
		let direct_ip_sprites = std::array::from_fn(|_| held_sprite(es));
		let direct_ip_button = windows.make::<Button>(es);
		Self {
			form,
			exit_button,
			background,
			bar,
			arrow_descending,
			arrow_ascending,
			small_boxes,
			wide_box,
			spots: [UiRect::default(); 14],
			rooms: HeapArray::default(),
			games: HeapArray::default(),
			chat_field,
			chat_scroll,
			games_scroll,
			location: 0,
			ping_filter: 0,
			player_filters: 0,
			type_filters: 0,
			rules_filters: 0,
			state_filters: 0,
			chat: HeapArray::default(),
			chat_lines: [0; 256],
			nick: FixedString::new(),
			selected: 0,
			hovered: 0,
			chat_first: 0,
			chat_last: 0,
			chat_scrolled: 0,
			games_scrolled: 0,
			games_count: 0,
			tip_shown: 0,
			refreshed_at: 0,
			sort_column: 0,
			result: 0,
			gamespy_tried: 0,
			refreshing: 0,
			pad_141812: 0,
			ascending: 0,
			password: 0,
			chat_overflowed: 0,
			pad_141816: [0; 2],
			direct_ip_sprites,
			direct_ip_button,
			tip: FixedString::new(),
			tip_rect: UiRect::default(),
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.form.embedded(out);
		out.extend([
			self.exit_button.id,
			self.chat_field.id,
			self.chat_scroll.id,
			self.games_scroll.id,
			self.direct_ip_button.id,
		]);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.form.dropped(es);
		let sprites = [
			self.background,
			self.bar,
			self.arrow_descending,
			self.arrow_ascending,
			self.wide_box,
		];
		for sprite in sprites
			.iter()
			.chain(&self.small_boxes)
			.chain(&self.direct_ip_sprites)
		{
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
		assert_eq!(MpGame::LAYOUT.size, MpGame::size);
		for (path, at) in [
			("turns", 0x104),
			("state", 0x10c),
			("most_players", 0x114),
			("ping", 0x118),
			("version_major", 0x11c),
			("version_minor", 0x120),
			("version_letter", 0x124),
		] {
			assert_eq!(
				civ3_base::layout::offset_of(&MpGame::LAYOUT, path),
				at,
				"{path}"
			);
		}
		assert_eq!(MpLobby::LAYOUT.size, MpLobby::size);
		for (path, at) in [
			("exit_button", 0x000574),
			("background", 0x000c48),
			("bar", 0x000c74),
			("arrow_descending", 0x000ca0),
			("arrow_ascending", 0x000ccc),
			("small_boxes", 0x000cf8),
			("wide_box", 0x000d7c),
			("spots", 0x000da8),
			("rooms", 0x000e88),
			("games", 0x096e88),
			("chat_field", 0x12ce88),
			("chat_scroll", 0x12e82c),
			("games_scroll", 0x12fbec),
			("location", 0x130fac),
			("ping_filter", 0x130fb0),
			("player_filters", 0x130fb4),
			("type_filters", 0x130fb8),
			("rules_filters", 0x130fbc),
			("state_filters", 0x130fc0),
			("chat", 0x130fc4),
			("chat_lines", 0x1413c4),
			("nick", 0x1417c4),
			("selected", 0x1417e4),
			("hovered", 0x1417e8),
			("chat_first", 0x1417ec),
			("chat_last", 0x1417f0),
			("chat_scrolled", 0x1417f4),
			("games_scrolled", 0x1417f8),
			("games_count", 0x1417fc),
			("tip_shown", 0x141800),
			("refreshed_at", 0x141804),
			("sort_column", 0x141808),
			("result", 0x14180c),
			("gamespy_tried", 0x141810),
			("refreshing", 0x141811),
			("ascending", 0x141813),
			("password", 0x141814),
			("chat_overflowed", 0x141815),
			("direct_ip_sprites", 0x141818),
			("direct_ip_button", 0x14189c),
			("tip", 0x141f70),
			("tip_rect", 0x142074),
		] {
			assert_eq!(
				civ3_base::layout::offset_of(&MpLobby::LAYOUT, path),
				at,
				"{path}"
			);
		}
	}

	#[test]
	fn a_game_keeps_its_bytes() {
		let mut game = MpGame::new();
		game.name.assign(b"Host's game");
		game.players = 3;
		game.version_minor = 22;
		game.version_letter = b' ';
		let bytes = game.to_bytes();
		assert_eq!(bytes.len(), MpGame::size as usize);
		assert_eq!(&bytes[0x110..0x114], &3i32.to_le_bytes());
		assert_eq!(MpGame::from_bytes(&bytes), game);
	}
}
