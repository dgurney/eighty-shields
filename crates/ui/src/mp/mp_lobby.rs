//! The network game's lobby: its object's making and end, its set-up and
//! run, its input and its list of games; the session's description and
//! the Net Name's reads. Its drawing is `mp::mp_lobby_draw`'s.

use civ3_base::FixedString;
use civ3_base::literals::source::{
	STR_CIVILOPEDIA_DESCRIPTION_BOX, STR_NONE, VERSION_MAJOR, VERSION_MINOR,
};
use civ3_base::text::cstr;
use civ3_engine::flc::ByteAt;
use civ3_engine::pcx::Buffer;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_game::audio_policy::play_civ_sound;
use civ3_game::labels;
use civ3_game::net::mp_player;
use civ3_game::prefs;

use crate::controls::FlatButton;
use crate::controls::ui_styles::font_get;
use crate::controls::window::window_show;
use crate::dispatch;
use crate::engine::form::{GraphicWindow, SurfaceAt};
use crate::engine::window::window_statics::{ExitDestroyer, at_exit};
use crate::gamespy_connecting::GameSpyWindow;
use crate::libs::gamespy;
use crate::mp::{
	construct_sprite, copy_cut, cut, destruct_sprite, end, inside, label, read_art, release_sprite,
	set_images, set_vtables, temp, whole,
};
use crate::mp_filters::FiltersWindow;
use crate::mp_joining::ConnectionWindow;
use crate::mp_lobby::{MpGame, NetLobbyWindow};
use crate::mp_setup_screen::NetSetupWindow;
use crate::net::{layer, layer_state};
use crate::popup::popup::popup_form;
use crate::popup::popup_reset::close_popups;
use crate::popup::{BasePopup, GamePopup};
use crate::scroll_bar::ScrollBar;
use crate::source_literals::{
	STR_LOBBY_BUTTONS, STR_LOCATION, STR_MP_CONNECT_FAILED, STR_NET_NAME, STR_PING_FILTERS,
	STR_PLAYER_FILTERS, STR_RULES_FILTERS, STR_STATE_FILTERS, STR_TYPE_FILTERS,
};
use crate::state::UiCx;
use crate::text_field::EditBox;
use crate::windows::Held;

const STR_DIRECT_IP_CONNECT: &[u8] = b"DIRECT_IP_CONNECT";
const STR_DIRECT_IP_KEY: &[u8] = b"DirectIP";
const STR_GAMESPY_CONNECT_FAILED_LOG: &[u8] = b"***Error:  Connect failed.\n";

const STR_GAMESPY_NO_PEER: &[u8] = b"***Error: GameSpy Peer Object not intializing correctly.\n";

const STR_GAMESPY_WIN_FAILED: &[u8] = b"GAMESPY_WIN_FAILED";
const STR_LOBBY_BACKGROUND: &[u8] = b"art\\Multiplayer\\x_lobby background.pcx";
const STR_LOBBY_BAR: &[u8] = b"art\\Multiplayer\\x_lobbybar.pcx";
const STR_MP_CHOOSE_NICK: &[u8] = b"MP_CHOOSE_NICK";
const STR_MP_NEW_NICK: &[u8] = b"MP_NEW_NICK";
const STR_MP_NEW_NICK_BAD_CHARS: &[u8] = b"MP_NEW_NICK_BAD_CHARS";
const STR_MP_NEW_NICK_IN_USE: &[u8] = b"MP_NEW_NICK_IN_USE";
const STR_PASSWORD: &[u8] = b"Password";

pub(crate) fn lobby<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut NetLobbyWindow {
	cx.ui.windows.part_mut::<NetLobbyWindow>(id)
}

/// A name copied into the nick: the nick popups' (0x16 characters at most)
/// or the Net Name, which read_net_name cuts to fit.
fn set_nick(cx: &mut UiCx<'_>, id: WindowId, name: &[u8]) {
	lobby(cx, id).nick.assign(name);
}

/// A name copied into the session address, cut to it. The original's
/// strcpy runs a longer one on into the setup's fields after it (the
/// difficulty, the limits, the version); only a hand-edited Net Name or
/// labels.txt makes one that long.
pub fn mp_session_address_copy(cx: &mut UiCx<'_>, text: &[u8]) {
	cx.ui.net.mp_setup.session_address.assign_truncated(text);
}

/// The global text reader's line, where the preferences' reads put their
/// values.
fn reader_line<'a>(cx: &'a mut UiCx<'_>) -> &'a mut [u8] {
	cx.es
		.text_reader
		.line
		.as_deref_mut()
		.expect("the global reader has its line from its static constructor")
}

/// Where in the reader's line the preferences' value buffer (prefs_line_cursor)
/// is.
fn prefs_value_at(cx: &UiCx<'_>) -> usize {
	let ByteAt(at) = cx
		.es
		.prefs_line_cursor
		.expect("the start-up's statics point prefs_line_cursor into the reader's line");
	at as usize
}

/// What the preferences' value buffer (prefs_line_cursor) holds.
pub(crate) fn prefs_value(cx: &mut UiCx<'_>) -> Vec<u8> {
	let at = prefs_value_at(cx);
	cstr::view(&reader_line(cx)[at..]).to_vec()
}

/// conquests.ini's Net Name, read as prefs::read_string reads it
/// (`fallback` where the file has none), cut to the 31 bytes the lobby's
/// nick holds in both the read's result and prefs_value. The game's own
/// nick popups take at most 0x16 characters, but the file can give up to
/// 0xff, which the original copies on past the nick and the frames'
/// buffers it builds names in. The read's result, the reader's line.
pub fn read_net_name(cx: &mut UiCx<'_>, fallback: &[u8]) -> Vec<u8> {
	prefs::read_string(&mut cx.rules(), STR_NET_NAME, fallback, 0);
	const MOST: usize = 0x20 - 1;
	// The reader's result and its buffer, which the callers read either of.
	let value = prefs_value_at(cx);
	for at in [0, value] {
		let name = &mut reader_line(cx)[at..];
		if cstr::len(name) > MOST {
			name[MOST] = 0;
		}
	}
	cstr::view(reader_line(cx)).to_vec()
}

/// The nick's spaces made '_', each character's up to its length, which
/// the originals measure again after each (0x0047efc1 to 0x0047efed,
/// 0x004833b4 to 0x004833d6).
fn underscore_spaces(nick: &mut [u8]) {
	let mut k = 0;
	while k < cstr::len(nick) {
		if nick[k] == b' ' {
			nick[k] = b'_';
		}
		k += 1;
	}
}

/// A popup's text from script.txt's entry `key` (its slot 0x170), and the
/// popup shown.
fn show_popup(
	cx: &mut UiCx<'_>,
	popup: WindowId,
	key: &[u8],
	a: i32,
	b: Option<&[u8]>,
	flags: u32,
) -> i32 {
	let script = cx.ui.script_path.view().to_vec();
	dispatch::start_popup(cx, popup, &script, key, a, b, flags, None);
	BasePopup::exec(cx, popup, 0, None)
}

/// The game's popup form's, likewise.
fn show_game_popup(cx: &mut UiCx<'_>, key: &[u8], a: i32, b: Option<&[u8]>, flags: u32) -> i32 {
	let popup = popup_form(cx);
	show_popup(cx, popup, key, a, b, flags)
}

/// lstrcpynA's: at most n - 1 bytes, and a NUL after them.
fn copy_line(to: &mut MpGame, from: &[u8], n: usize) {
	to.name.assign_capped(from, n);
}

/// The index of the game in the row at `y` of the list: its row and the
/// rows scrolled past, each a game shown, the empty slots between them
/// skipped, up to the list's last slot but one (0x00481a3d to 0x00481ab8,
/// as 0x004814ec and 0x004826ad).
pub(crate) fn game_at(lobby: &NetLobbyWindow, y: i32) -> i32 {
	let mut rows =
		(y - NetLobbyWindow::ROWS_TOP) / NetLobbyWindow::ROW_HEIGHT + lobby.games_scrolled;
	let mut k = 0u32;
	while k < NetLobbyWindow::GAMES_MAX - 1 {
		if rows <= 0 {
			break;
		}
		if !lobby.games[k as usize].name.is_empty() {
			rows -= 1;
		}
		k += 1;
	}
	k as i32
}

pub(crate) fn in_list(x: i32, y: i32) -> bool {
	x > 0xec && x < 0x3c2 && y > 0x84 && y < 0x232
}

/// The session's description (0x0048f960), a game of the lobby's kind at
/// mp_session_game, made once (its destructor given atexit, 0x0048fa30):
/// the session's name, kinds, players and version, given to the network
/// layer. The name is lstrcpynA's of 0x103 bytes from the session address,
/// which one of 0x100 bytes without its NUL takes on into the difficulty's
/// bytes after it.
pub fn mp_session_describe(cx: &mut UiCx<'_>) {
	let made = cx.ui.mp_session_game_made;
	if made & 1 == 0 {
		cx.ui.mp_session_game_made = made | 1;
		cx.ui.mp_session_game = MpGame::new();
		at_exit(cx, ExitDestroyer::MpSessionGameDestroy);
	}
	let setup = &cx.ui.net.mp_setup;
	let mut name = setup.session_address.data().to_vec();
	name.extend_from_slice(&setup.difficulty.to_le_bytes());
	let (turns, rules, machines) = (setup.game_type, setup.game_rules, setup.machine_count);
	let version = (
		setup.version_major,
		setup.version_minor,
		setup.version_letter,
	);
	// The slots open to a player: the machines' records that nobody plays
	// or that a machine of the session does (0x0048f9bd).
	let mut open = 0;
	for k in 1..=mp_player::MACHINES {
		let kind = cx.ui.net.record(k).kind;
		if kind == mp_player::REMOTE || kind == mp_player::OPEN {
			open += 1;
		}
	}
	let game = &mut cx.ui.mp_session_game;
	copy_line(game, &name, 0x104);
	game.turns = turns;
	game.rules = rules;
	game.most_players = open;
	game.players = machines.max(1);
	game.state = 0;
	game.version_major = version.0;
	game.version_minor = version.1;
	game.version_letter = version.2;
	let reply = game.to_bytes();
	layer_state::set_search_reply(cx, Some(reply));
}

/// The session's description's destructor (0x0048fa30), which resets it.
pub fn mp_session_game_destroy(cx: &mut UiCx<'_>) {
	cx.ui.mp_session_game.reset();
}

fn vtables(cx: &mut UiCx<'_>, id: WindowId) {
	set_vtables(
		cx,
		id,
		civ3_base::vtable!(NET_LOBBY_WINDOW_VTABLE),
		civ3_base::vtable!(NET_LOBBY_WINDOW_SURFACE_VTABLE),
	);
}

/// Its members, in the order of their places.
struct Members {
	exit_button: WindowId,
	sprites: Vec<Held<civ3_engine::flc::Sprite>>,
	chat_field: WindowId,
	chat_scroll: WindowId,
	games_scroll: WindowId,
	direct_ip_sprites: [Held<civ3_engine::flc::Sprite>; 3],
	direct_ip_button: WindowId,
}

fn members(cx: &mut UiCx<'_>, id: WindowId) -> Members {
	let lobby_data = lobby(cx, id);
	let mut sprites = vec![
		lobby_data.background,
		lobby_data.bar,
		lobby_data.arrow_descending,
		lobby_data.arrow_ascending,
	];
	sprites.extend(lobby_data.small_boxes);
	sprites.push(lobby_data.wide_box);
	Members {
		exit_button: lobby_data.exit_button.id,
		sprites,
		chat_field: lobby_data.chat_field.id,
		chat_scroll: lobby_data.chat_scroll.id,
		games_scroll: lobby_data.games_scroll.id,
		direct_ip_sprites: lobby_data.direct_ip_sprites,
		direct_ip_button: lobby_data.direct_ip_button.id,
	}
}

/// The filters' defaults, as the constructor and the destructor set them.
fn filter_defaults(lobby: &mut NetLobbyWindow) {
	lobby.ping_filter = 2;
	lobby.player_filters = 0;
	lobby.type_filters = 0;
	lobby.rules_filters = 0;
	lobby.state_filters = 0;
}

impl NetLobbyWindow {
	/// The constructor (0x0047dfe0): its form's, its buttons', its sprites',
	/// its lists' games', its chat's field and its scroll bars, and its
	/// filters' defaults; then its vtables and GameSpy not tried.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		GraphicWindow::construct(cx, id);
		let m = members(cx, id);
		FlatButton::construct(cx, m.exit_button);
		for &sprite in &m.sprites {
			construct_sprite(cx, sprite);
		}
		let lobby_data = lobby(cx, id);
		for game in lobby_data
			.rooms
			.iter_mut()
			.chain(lobby_data.games.iter_mut())
		{
			*game = MpGame::new();
		}
		EditBox::construct(cx, m.chat_field);
		ScrollBar::construct(cx, m.chat_scroll);
		ScrollBar::construct(cx, m.games_scroll);
		for sprite in m.direct_ip_sprites {
			construct_sprite(cx, sprite);
		}
		FlatButton::construct(cx, m.direct_ip_button);
		filter_defaults(lobby(cx, id));
		vtables(cx, id);
		lobby(cx, id).gamespy_tried = 0;
	}

	/// The destructor (0x0047e1a0): the same, back.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		vtables(cx, id);
		filter_defaults(lobby(cx, id));
		let m = members(cx, id);
		FlatButton::destruct(cx, m.direct_ip_button);
		for sprite in m.direct_ip_sprites.into_iter().rev() {
			destruct_sprite(cx, sprite);
		}
		ScrollBar::destruct(cx, m.games_scroll);
		ScrollBar::destruct(cx, m.chat_scroll);
		EditBox::destruct(cx, m.chat_field);
		let lobby_data = lobby(cx, id);
		for game in lobby_data
			.games
			.iter_mut()
			.rev()
			.chain(lobby_data.rooms.iter_mut().rev())
		{
			game.reset();
		}
		for &sprite in m.sprites.iter().rev() {
			destruct_sprite(cx, sprite);
		}
		FlatButton::destruct(cx, m.exit_button);
		GraphicWindow::destruct(cx, id);
	}

	/// `void delete_instance(uint32_t)`, slot 0x0: the destructor, and the
	/// storage freed where `flags` has 1.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		NetLobbyWindow::destruct(cx, id);
		if free {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		NetLobbyWindow::delete_instance(cx, id, free);
	}

	/// Its art read (0x0047e4a0): the background, the bar and the buttons'
	/// parts, from a surface where the original's frame has it.
	pub fn initialize_art(cx: &mut UiCx<'_>, id: WindowId) {
		let mut surface = Buffer::new(cx);
		let (background, bar, ascending, descending, small, wide) = {
			let lobby_data = lobby(cx, id);
			(
				lobby_data.background,
				lobby_data.bar,
				lobby_data.arrow_ascending,
				lobby_data.arrow_descending,
				lobby_data.small_boxes,
				lobby_data.wide_box,
			)
		};
		// A picture whole, its surface let go after it.
		read_art(cx, &mut surface, STR_LOBBY_BACKGROUND, 2);
		whole(cx, &surface, background);
		surface.close(cx.es);
		read_art(cx, &mut surface, STR_LOBBY_BAR, 2);
		whole(cx, &surface, bar);
		surface.close(cx.es);
		read_art(cx, &mut surface, STR_LOBBY_BUTTONS, 2);
		for (k, sprite) in small.into_iter().enumerate() {
			cut(cx, &surface, sprite, 0, 0x10 * k as i32, 0x2b, 0x10);
		}
		cut(cx, &surface, ascending, 0, 0x3d, 0x1d, 0x18);
		cut(cx, &surface, descending, 0x1d, 0x3d, 0x1d, 0x18);
		cut(cx, &surface, wide, 0, 0xa6, 0x36, 0x10);
		surface.close(cx.es);
		surface.destruct(cx);
	}

	/// The set-up (0x0047e6a0): its window; the lists, the chat and the
	/// scroll places emptied; the Location and the filters read; the chat's
	/// field, its scroll bars, the spots, the exit button, the password and
	/// the Direct IP button.
	pub fn initialize_variables(cx: &mut UiCx<'_>, id: WindowId) {
		let (sw, sh) = (cx.gs.scenario.screen_width, cx.gs.scenario.screen_height);
		let main = cx.ui.console.id;
		GraphicWindow::init(
			cx,
			id,
			(sw - 0x400) / 2,
			(sh - 0x300) / 2,
			0x400,
			0x300,
			None,
			0x20,
			Some(main),
			None,
			None,
		);
		let now = civ3_core::timer::milliseconds();
		let lobby_data = lobby(cx, id);
		for k in 0..NetLobbyWindow::GAMES_MAX as usize {
			lobby_data.rooms[k].reset();
			lobby_data.games[k].reset();
			lobby_data.games_count = 0;
		}
		lobby_data.nick.data_mut()[0] = 0;
		for k in 0..NetLobbyWindow::CHAT_RING as usize {
			lobby_data.chat[k].data_mut()[0] = 0;
			lobby_data.chat_lines[k] = -1;
		}
		lobby_data.chat_first = 0;
		lobby_data.chat_last = 0;
		lobby_data.chat_scrolled = 0;
		lobby_data.games_scrolled = 0;
		lobby_data.games_count = 0;
		lobby_data.refreshed_at = now;
		lobby_data.tip_shown = -1;
		let location = prefs::read_int(&mut cx.rules(), STR_LOCATION, 1, 0);
		let lobby_data = lobby(cx, id);
		lobby_data.location = location;
		lobby_data.sort_column = NetLobbyWindow::BY_PING;
		lobby_data.chat_overflowed = 0;
		lobby_data.ascending = 1;
		// The chat's field, its colours by the display's format, which jgl's
		// `JGLSys::screen_mask` says is never 565: RGB555's.
		let field = lobby_data.chat_field.id;
		EditBox::init(cx, field, 0x2c, 0x2d6, 0x376, 0x18, Some(id), 0);
		EditBox::set_text(cx, field, Some(&mut STR_NONE.to_vec()));
		EditBox::set_text_limit(cx, field, 0x104);
		let edit = cx.ui.windows.part_mut::<EditBox>(field);
		edit.background = 0x80007fdb_u32 as i32;
		edit.form.surface.set_text_color(0x80000000, !0, 2, 2);
		edit.frame_dark = 0x800056b2_u32 as i32;
		edit.frame_light = 0x800056b2_u32 as i32;
		edit.selected_text = 0x80000000_u32 as i32;
		edit.selected_background = 0x80005b36_u32 as i32;
		dispatch::on_dialog_focus(cx, field, 1);
		cx.ui.windows.part_mut::<EditBox>(field).padding = 4;
		let font = font_get(cx, 0x10, 0);
		let es = &*cx.es;
		cx.ui
			.windows
			.part_mut::<GraphicWindow>(field)
			.surface
			.set_font(es, font, None, None, None);
		dispatch::show(cx, field, 0);
		dispatch::redraw(cx, field);
		let (chat_scroll, games_scroll) = {
			let lobby_data = lobby(cx, id);
			(lobby_data.chat_scroll.id, lobby_data.games_scroll.id)
		};
		ScrollBar::create(cx, chat_scroll, 0x3d9, 0x25c, 0x18, 0x60, Some(id), 0, 0);
		dispatch::hide(cx, chat_scroll);
		ScrollBar::create(cx, games_scroll, 0x3d9, 0x7c, 0x18, 0x1ba, Some(id), 1, 0);
		dispatch::hide(cx, games_scroll);
		let lobby_data = lobby(cx, id);
		lobby_data.result = 0;
		lobby_data.refreshing = 0;
		// The spots' places (NetLobbyWindow's spots): left, top, right, bottom.
		const SPOTS: [[i32; 4]; 14] = [
			[0x19, 0x90, 0xcd, 0xa8],
			[0x19, 0xb1, 0xcd, 0xc9],
			[0x19, 0xd2, 0xcd, 0xea],
			[0x19, 0xf3, 0xcd, 0x10b],
			[0x19, 0x114, 0xcd, 0x12c],
			[0x19, 0x135, 0xcd, 0x14d],
			[0xe4, 0x5a, 0x1a3, 0x72],
			[0x1aa, 0x5a, 0x232, 0x72],
			[0x239, 0x5a, 0x2c1, 0x72],
			[0x2c7, 0x5a, 0x31f, 0x72],
			[0x327, 0x5a, 0x37e, 0x72],
			[0x385, 0x5a, 0x3c9, 0x72],
			[0x19, 0x5a, 0xcd, 0x72],
			[0x1a, 0x48, 0x2a, 0x58],
		];
		for (k, [left, top, right, bottom]) in SPOTS.into_iter().enumerate() {
			lobby_data.spots[k] = UiRect {
				left,
				top,
				right,
				bottom,
			};
		}
		lobby_data.tip_rect = UiRect::default();
		lobby_data.tip.data_mut()[0] = 0;
		lobby_data.hovered = -1;
		lobby_data.selected = -1;
		let filter = |cx: &mut UiCx<'_>, key: &[u8], fallback: i32| {
			prefs::read_int(&mut cx.rules(), key, fallback, 0)
		};
		let types = filter(cx, STR_TYPE_FILTERS, 0) as u32;
		lobby(cx, id).type_filters = types;
		let players = filter(cx, STR_PLAYER_FILTERS, 0) as u32;
		lobby(cx, id).player_filters = players;
		let rules = filter(cx, STR_RULES_FILTERS, 0) as u32;
		lobby(cx, id).rules_filters = rules;
		let states = filter(cx, STR_STATE_FILTERS, 0) as u32;
		lobby(cx, id).state_filters = states;
		let ping = filter(cx, STR_PING_FILTERS, 2);
		lobby(cx, id).ping_filter = ping;
		cx.ui.mp_lobby_hosting = 0;
		let password = filter(cx, STR_PASSWORD, 0) != 0;
		lobby(cx, id).password = u8::from(password);
		// The exit button (4), its images the advisors' close's, its
		// tooltip "Exit".
		let exit = lobby(cx, id).exit_button.id;
		FlatButton::create_button(cx, exit, None, 4, 0x3b8, 0x2ce, 0x48, 0x30, Some(id), 0);
		let close = cx.ui.advisor_close_sprites;
		set_images(cx, exit, close);
		cx.es.temp_str.data_mut()[0] = 0;
		let word = label(cx, labels::EXIT_WORD);
		cx.es.temp_str.append(&word);
		let tip = temp(cx);
		FlatButton::set_bubble_text(cx, exit, Some(&tip));
		cx.ui.windows.part_mut::<FlatButton>(exit).tooltip_delay_ms = 0;
		dispatch::hide(cx, exit);
		// The Direct IP button (0), its images from the Civilopedia's
		// description box, cut from a surface where the original's frame
		// has it.
		let mut surface = Buffer::new(cx);
		read_art(cx, &mut surface, STR_CIVILOPEDIA_DESCRIPTION_BOX, 1);
		let (sprites, direct_ip) = {
			let lobby_data = lobby(cx, id);
			(lobby_data.direct_ip_sprites, lobby_data.direct_ip_button.id)
		};
		for (k, sprite) in sprites.into_iter().enumerate() {
			copy_cut(cx, &mut surface, sprite, 1 + 0x67 * k as i32, 1, 0x66, 0x11);
		}
		surface.close(cx.es);
		let (w, h) = {
			let image = &cx.es.sprites[sprites[0].0];
			(image.width, image.height)
		};
		let text = label(cx, labels::DIRECT_IP);
		FlatButton::create_button(
			cx,
			direct_ip,
			Some(&text),
			0,
			0x44,
			0x1fa,
			w,
			h,
			Some(id),
			0,
		);
		set_images(cx, direct_ip, sprites.map(|s| s.0));
		let font = font_get(cx, 0xe, 0);
		let es = &*cx.es;
		cx.ui
			.windows
			.part_mut::<GraphicWindow>(direct_ip)
			.surface
			.set_font(es, font, None, None, None);
		dispatch::redraw(cx, direct_ip);
		dispatch::hide(cx, direct_ip);
		dispatch::show(cx, direct_ip, 0);
		surface.destruct(cx);
	}

	/// The lobby's GameSpy connect (0x0047ede0), which the run makes once:
	/// peerInitialize, the player's nick (asked where conquests.ini has
	/// none, spaces made '_'), peerSetTitle and the connect's popup, which
	/// the dropped SDK fails: GAMESPY_WIN_FAILED, the peer shut down and
	/// Location the LAN's. The peer's callbacks (PEERCallbacks) and the
	/// title's two arrays of options are passed on from the frame, where the
	/// original has them; the default nick is a line of it too. The dropped
	/// SDK reads none of the callbacks, which are left out with GameSpy's
	/// rooms and chat.
	pub fn initialize_peer(cx: &mut UiCx<'_>, id: WindowId) {
		let _callbacks = [0u32; 0x19];
		let mut default_nick = FixedString::<0x104>::new();
		let mut title_b = [0u32; 3];
		let mut title_a = [0u32; 3];
		let peer = gamespy::peer_initialize(cx);
		cx.ui.gamespy_peer = peer;
		if peer == 0 {
			lobby(cx, id).location = 0;
			civ3_core::process::debug_output(STR_GAMESPY_NO_PEER);
			return;
		}
		default_nick.data_mut()[0] = 0;
		default_nick.append(&label(cx, labels::PLAYER_WORD));
		// The nick from the reader's buffer (0x0047eeea), not its result.
		read_net_name(cx, default_nick.view());
		lobby(cx, id).nick.data_mut()[0] = 0;
		let value = prefs_value(cx);
		set_nick(cx, id, &value);
		// A nick asked for where conquests.ini has none, until one is
		// given.
		if lobby(cx, id).nick.view() == default_nick.view() {
			loop {
				cx.es.entered_text[0].data_mut()[0] = 0;
				show_game_popup(cx, STR_MP_CHOOSE_NICK, 0x16, Some(default_nick.view()), 4);
				let entered = cx.es.entered_text[0].view().to_vec();
				set_nick(cx, id, &entered);
				if !lobby(cx, id).nick.is_empty() {
					break;
				}
			}
		}
		underscore_spaces(lobby(cx, id).nick.data_mut());
		let nick = lobby(cx, id).nick.view().to_vec();
		prefs::write_string(cx.gs, STR_NET_NAME, &nick);
		prefs::write_setup(&mut cx.rules());
		for k in 0..3 {
			title_b[k] = u32::from(k != 0);
			title_a[k] = u32::from(k == 2);
		}
		let current = cx.ui.gamespy_peer;
		if current == 0 {
			return;
		}
		let connecting = cx.ui.game_spy_window.id;
		let connected = GameSpyWindow::show(cx, connecting, &nick);
		cx.ui.gamespy_connected = u32::from(connected != 0);
		if connected != 0 {
			// GameSpy's title room joined and its password asked after
			// (0x0047f108 on): the dropped SDK's connect always fails, so
			// the run never gets here.
			return;
		}
		show_game_popup(cx, STR_GAMESPY_WIN_FAILED, -1, None, 0);
		civ3_core::process::debug_output(STR_GAMESPY_CONNECT_FAILED_LOG);
		gamespy::peer_shutdown(cx);
		let lobby_data = lobby(cx, id);
		lobby_data.gamespy_tried = 0;
		lobby_data.location = 0;
		cx.ui.gamespy_peer = 0;
	}

	/// The run (0x0047f3e0): art, set-up, nick, GameSpy once, the list
	/// filled, and the lobby opened and run unless the game quits. Its
	/// result.
	pub fn run_screen(cx: &mut UiCx<'_>, id: WindowId) -> i32 {
		NetLobbyWindow::initialize_art(cx, id);
		NetLobbyWindow::initialize_variables(cx, id);
		let net_name = read_net_name(cx, STR_NONE);
		set_nick(cx, id, &net_name);
		if lobby(cx, id).gamespy_tried == 0 {
			NetLobbyWindow::initialize_peer(cx, id);
			lobby(cx, id).gamespy_tried = 1;
		}
		cx.ui.net.mp_setup.game_rules = 0;
		NetLobbyWindow::refresh(cx, id);
		if cx.gs.quit_game != 0 {
			return 0;
		}
		window_show(cx, id, 0);
		dispatch::show(cx, id, 0);
		let exit = lobby(cx, id).exit_button.id;
		dispatch::show(cx, exit, 0);
		close_popups(cx, false);
		dispatch::set_modal(cx, id, 0, None, None);
		let background = lobby(cx, id).background;
		release_sprite(cx, background);
		lobby(cx, id).result
	}

	/// A poll (slot 0x118): the links reset, the chat redrawn where it
	/// grew, GameSpy's think, and the list filled every five seconds. 1.
	pub fn poll(cx: &mut UiCx<'_>, id: WindowId) -> i32 {
		cx.with_surface(SurfaceAt::Form(id), |calls, s| s.clear_links(calls));
		if lobby(cx, id).chat_overflowed != 0 {
			lobby(cx, id).chat_overflowed = 0;
			dispatch::redraw(cx, id);
		}
		let (refreshed_at, location) = {
			let lobby_data = lobby(cx, id);
			(lobby_data.refreshed_at, lobby_data.location)
		};
		if civ3_core::timer::milliseconds().wrapping_sub(refreshed_at) > NetLobbyWindow::REFRESH_MS
			&& location == 0
		{
			NetLobbyWindow::refresh(cx, id);
		}
		1
	}

	/// A key (slot 0x8c): RETURN sends the chat's line, ESC leaves the
	/// lobby. 1.
	pub fn on_key(cx: &mut UiCx<'_>, id: WindowId, key: i32) -> i32 {
		if key == 0xd {
			NetLobbyWindow::send_chat(cx, id);
		} else if key == 0x1b {
			end(cx, id);
			lobby(cx, id).gamespy_tried = 0;
		}
		1
	}

	/// A double click (slot 0x78): a game's row joins it.
	pub fn on_double_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		if !in_list(x, y) {
			return;
		}
		let lobby_data = lobby(cx, id);
		let game = game_at(lobby_data, y);
		lobby_data.selected = game;
		if game > -1 && !lobby_data.games[game as usize].name.is_empty() {
			NetLobbyWindow::join_game(cx, id);
		}
	}

	/// A click (slot 0x74): the spots' actions and a game's selection.
	pub fn handle_left_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		let spots = lobby(cx, id).spots;
		let spot = |k: i32| inside(&spots[k as usize], x, y);
		let click = |cx: &mut UiCx<'_>| {
			play_civ_sound(&mut cx.rules(), 0x1b);
		};
		if spot(NetLobbyWindow::HOST) {
			click(cx);
			NetLobbyWindow::host_game(cx, id);
			return;
		}
		if spot(NetLobbyWindow::REFRESH) {
			click(cx);
			NetLobbyWindow::refresh(cx, id);
			dispatch::redraw(cx, id);
			return;
		}
		if spot(NetLobbyWindow::JOIN) {
			click(cx);
			NetLobbyWindow::join_game(cx, id);
			return;
		}
		if spot(NetLobbyWindow::LOCATION_BUTTON) {
			// The Location switches only where GameSpy's peer is connected,
			// which it never is: otherwise it is the LAN's, and the list is
			// filled again.
			lobby(cx, id).location = 0;
			prefs::write_int(&mut cx.rules(), STR_LOCATION, 0, 0);
			NetLobbyWindow::refresh(cx, id);
			dispatch::redraw(cx, id);
			return;
		}
		if spot(NetLobbyWindow::FILTERS) {
			click(cx);
			let filters = cx.ui.filters_window.id;
			FiltersWindow::run_screen(cx, filters);
			NetLobbyWindow::refresh(cx, id);
			dispatch::redraw(cx, id);
			return;
		}
		if spot(NetLobbyWindow::NICK_SPOT) {
			NetLobbyWindow::change_nick(cx, id, 0);
			dispatch::redraw(cx, id);
			return;
		}
		// A column's heading sorts by it, again the other way where it
		// already does; a new column ascending but the name's.
		for column in NetLobbyWindow::BY_NAME..=NetLobbyWindow::BY_PING {
			if !spot(NetLobbyWindow::SORT_NAME + column) {
				continue;
			}
			click(cx);
			let lobby_data = lobby(cx, id);
			if lobby_data.sort_column == column {
				lobby_data.ascending = u8::from(lobby_data.ascending == 0);
			} else {
				lobby_data.ascending = 1;
			}
			lobby_data.sort_column = column;
			NetLobbyWindow::sort(cx, id);
			lobby(cx, id).selected = -1;
			dispatch::redraw(cx, id);
			return;
		}
		if spot(NetLobbyWindow::PASSWORD_SPOT) {
			play_civ_sound(&mut cx.rules(), 0xd);
			let lobby_data = lobby(cx, id);
			lobby_data.password = u8::from(lobby_data.password == 0);
			lobby_data.location = 1;
			let password = lobby_data.password;
			prefs::write_int(&mut cx.rules(), STR_PASSWORD, u32::from(password), 0);
			return;
		}
		if !in_list(x, y) {
			return;
		}
		let game = game_at(lobby(cx, id), y);
		Self::select_game(cx, id, game);
	}

	pub(crate) fn select_game(cx: &mut UiCx<'_>, id: WindowId, game: i32) {
		play_civ_sound(&mut cx.rules(), 0x1b);
		let lobby_data = lobby(cx, id);
		let was = lobby_data.selected;
		lobby_data.selected = game;
		if lobby_data.games[game as usize].name.is_empty() {
			lobby_data.selected = -1;
		}
		if lobby_data.selected != was {
			dispatch::redraw(cx, id);
		}
	}

	/// The Host button (0x00481b30): the session hosted on the LAN, the
	/// run's result 2. The player's and the session's names are made in
	/// the frame where the original has them.
	pub fn host_game(cx: &mut UiCx<'_>, id: WindowId) {
		let mut session = FixedString::<0x104>::new();
		let mut player = FixedString::<0x104>::new();
		let mut fallback = FixedString::<0x104>::new();
		popup_form(cx);
		fallback.append(&label(cx, labels::PLAYER_WORD));
		read_net_name(cx, fallback.view());
		player.assign(&prefs_value(cx));
		session.assign(player.view());
		cx.es.temp_str.data_mut()[0] = 0;
		let s_game = label(cx, labels::S_GAME);
		cx.es.temp_str.append(&s_game);
		// Cut to the name's buffer, which a long labels.txt label runs the
		// original's on past.
		session.append_truncated(cx.es.temp_str.view());
		mp_session_address_copy(cx, session.view());
		mp_session_describe(cx);
		cx.ui.mp_lobby_hosting = 1;
		cx.es.entered_text[0].data_mut()[0] = 0;
		cx.ui.mp_lobby_host_pending = 1;
		if lobby(cx, id).location == 0 {
			NetSetupWindow::initialize_players(cx);
			layer::host_game(cx, player.view(), session.view());
			lobby(cx, id).result = 2;
		} else {
			// A room of GameSpy's hosted (0x00481cde on), only where the
			// peer is connected, which it never is.
			let peer = cx.ui.gamespy_peer;
			if peer != 0 {}
		}
		dispatch::hide(cx, id);
		dispatch::release_modal(cx, id);
	}

	/// The list filled (0x00481e30): the LAN's hosts of this version,
	/// filtered; then the lobby drawn and the time kept.
	pub fn refresh(cx: &mut UiCx<'_>, id: WindowId) {
		let peer = cx.ui.gamespy_peer;
		let (refreshing, location) = {
			let lobby_data = lobby(cx, id);
			(lobby_data.refreshing, lobby_data.location)
		};
		if refreshing != 0 && peer != 0 && location != 0 {
			// GameSpy's listing cancelled (0x00481e6d), only where the peer
			// is connected, which it never is.
		}
		let lobby_data = lobby(cx, id);
		for k in 0..NetLobbyWindow::GAMES_MAX as usize {
			lobby_data.rooms[k].reset();
			lobby_data.games[k].reset();
			lobby_data.games_count = 0;
		}
		if location == 0 {
			// The LAN's hosts, by their index in the network layer's list,
			// each of this version and not filtered out in its slot; the
			// slots of the rest, and all after the list's end, emptied.
			layer_state::hosts_expire(cx);
			let mut more = true;
			for k in 0..NetLobbyWindow::GAMES_MAX as i32 {
				let mut host = None;
				if more {
					host = layer_state::host_reply(cx, k);
					more = host.is_some();
				}
				if let Some(reply) = host {
					let reported = MpGame::from_bytes(&reply);
					let global = cx.ui.net_lobby.id;
					if reported.version_minor == VERSION_MINOR
						&& reported.version_major == *VERSION_MAJOR.get()
						&& !NetLobbyWindow::filtered(cx, global, &reported)
					{
						let ping = layer_state::host_round_trip(cx, k) as i32;
						let slot = &mut lobby(cx, id).games[k as usize];
						*slot = reported;
						slot.ping = ping;
						continue;
					}
				}
				copy_line(&mut lobby(cx, id).games[k as usize], STR_NONE, 0x104);
			}
			lobby(cx, id).refreshing = 0;
		} else if peer != 0 {
			// GameSpy's rooms listed (0x00481fd2), only where the peer is
			// connected, which it never is.
		}
		dispatch::redraw(cx, id);
		let lobby_data = lobby(cx, id);
		lobby_data.refreshed_at = civ3_core::timer::milliseconds();
		if lobby_data.location != 0 {
			lobby_data.refreshing = u8::from(lobby_data.refreshing == 0);
		}
	}

	/// The Join button (0x00482110): the selected game joined, the run's
	/// result 2 where it connects. The player's name is made in the frame
	/// where the original has it.
	pub fn join_game(cx: &mut UiCx<'_>, id: WindowId) {
		let mut player = FixedString::<0x104>::new();
		let mut fallback = FixedString::<0x104>::new();
		if lobby(cx, id).selected == -1 {
			return;
		}
		popup_form(cx);
		cx.ui.mp_lobby_hosting = 0;
		let selected = lobby(cx, id).selected;
		let name = lobby(cx, id).games[selected as usize].name;
		if name.is_empty() {
			return;
		}
		fallback.append(&label(cx, labels::PLAYER_WORD));
		read_net_name(cx, fallback.view());
		player.assign(&prefs_value(cx));
		mp_session_address_copy(cx, name.view());
		if lobby(cx, id).location == 0 {
			let joining = cx.ui.connection_window.id;
			let joined = ConnectionWindow::run_listed(cx, joining, player.view(), selected);
			if joined == 0 {
				return;
			}
			lobby(cx, id).result = 2;
			cx.ui.mp_lobby_host_pending = 0;
		} else {
			// A room of GameSpy's joined (0x0048228c on), only where the
			// peer is connected, which it never is.
		}
		dispatch::hide(cx, id);
		dispatch::release_modal(cx, id);
	}

	/// The chat's line sent (0x00482920): at most 0xb4 characters of the
	/// field's, copied into the frame where the original has it, as its
	/// address would be passed on to GameSpy's chat; the field emptied.
	pub fn send_chat(cx: &mut UiCx<'_>, id: WindowId) {
		let mut line = FixedString::<260>::new();
		let field = lobby(cx, id).chat_field.id;
		let text = cx.ui.windows.part::<EditBox>(field).text_bytes().to_vec();
		if cstr::view(&text).is_empty() {
			return;
		}
		let from = cstr::view(&text);
		let n = from.len().min(0xb4);
		line.data_mut()[..n].copy_from_slice(&from[..n]);
		line.data_mut()[n] = 0;
		EditBox::set_text(cx, field, Some(&mut STR_NONE.to_vec()));
		// The line sent to the room (0x00482a09), only where GameSpy's peer
		// is connected, which it never is.
		let peer = cx.ui.gamespy_peer;
		if peer != 0 {}
	}

	/// A scroll bar moved (slot 0xe8): `bar` 0 the chat's, 1 the games'.
	pub fn on_scroll(cx: &mut UiCx<'_>, id: WindowId, bar: i32, place: i32) {
		if bar == 0 {
			let lobby_data = lobby(cx, id);
			lobby_data.chat_scrolled = place;
			let scroll = lobby_data.chat_scroll.id;
			ScrollBar::set_position(cx, scroll, place);
		} else if bar == 1 {
			let lobby_data = lobby(cx, id);
			lobby_data.games_scrolled = place;
			let scroll = lobby_data.games_scroll.id;
			ScrollBar::set_position(cx, scroll, place);
		}
		dispatch::redraw(cx, id);
	}

	/// The wheel (slot 0x80): the list under the pointer scrolled by a row.
	pub fn on_wheel(cx: &mut UiCx<'_>, id: WindowId, delta: i32, x: i32, y: i32) {
		if x > 0xe && y > 0x256 && x < 0x3f8 && y < 0x2c2 {
			let (scroll, first, last) = {
				let lobby_data = lobby(cx, id);
				(
					lobby_data.chat_scroll.id,
					lobby_data.chat_first,
					lobby_data.chat_last,
				)
			};
			let at = cx.ui.windows.part::<ScrollBar>(scroll).position;
			if delta > 0 {
				if at > 0 {
					dispatch::on_scrolling(cx, id, 0, at - 1);
				}
			} else {
				let lines = (last - first + 0x100) % 0x100;
				if at < lines {
					dispatch::on_scrolling(cx, id, 0, at + 1);
				}
			}
			return;
		}
		if x > 0xdc && y > 0x74 && x < 0x3f8 && y < 0x23c {
			let (scroll, count) = {
				let lobby_data = lobby(cx, id);
				(lobby_data.games_scroll.id, lobby_data.games_count)
			};
			let at = cx.ui.windows.part::<ScrollBar>(scroll).position;
			if delta > 0 {
				if at > 0 {
					dispatch::on_scrolling(cx, id, 1, at - 1);
				}
			} else if at < count - NetLobbyWindow::ROWS {
				dispatch::on_scrolling(cx, id, 1, at + 1);
			}
		}
	}

	/// The nick asked again (0x00483310) of `kind` 0, the Nick button's (the
	/// other kinds are GameSpy's nick errors', 0x00483490, 0x0053a580,
	/// which the dropped SDK never reports): kept, spaces made '_', and in
	/// conquests.ini's Net Name. The nick asked for is copied into the
	/// frame, where the original has it.
	pub fn change_nick(cx: &mut UiCx<'_>, id: WindowId, kind: i32) {
		let mut nick = FixedString::<0x104>::new();
		let popup = popup_form(cx);
		let key = match kind {
			0 => STR_MP_NEW_NICK,
			1 => STR_MP_NEW_NICK_IN_USE,
			_ => STR_MP_NEW_NICK_BAD_CHARS,
		};
		loop {
			nick.data_mut()[0] = 0;
			cx.es.entered_text[0].data_mut()[0] = 0;
			let shown = lobby(cx, id).nick;
			show_popup(cx, popup, key, 0x14, Some(shown.view()), 4);
			nick.assign(cx.es.entered_text[0].view());
			if !nick.is_empty() {
				break;
			}
		}
		underscore_spaces(nick.data_mut());
		if kind == 0 {
			// GameSpy's nick changed (0x0048340e) only where its peer is
			// connected, which it never is.
			lobby(cx, id).nick.assign(nick.view());
		}
		prefs::write_string(cx.gs, STR_NET_NAME, nick.view());
	}

	/// The games sorted (0x00483500) by the column, a pass at a time until
	/// none swaps: from the list's last slot down, each with the slot after
	/// it, where both hold a game. The original's last slot's compares with
	/// the 0x12c bytes past the list, the chat field's; that is no game
	/// here.
	pub fn sort(cx: &mut UiCx<'_>, id: WindowId) {
		let lobby_data = lobby(cx, id);
		// The column's value of a game.
		let column = lobby_data.sort_column;
		let value = |g: &MpGame| match column {
			NetLobbyWindow::BY_TURNS => g.turns,
			NetLobbyWindow::BY_RULES => g.rules,
			NetLobbyWindow::BY_STATE => g.state,
			NetLobbyWindow::BY_PLAYERS => g.players,
			_ => g.ping,
		};
		loop {
			let mut sorted = true;
			for k in (0..NetLobbyWindow::GAMES_MAX as usize).rev() {
				let Some(b) = lobby_data.games.get(k + 1) else {
					continue;
				};
				let a = &lobby_data.games[k];
				if b.name.is_empty() || a.name.is_empty() {
					continue;
				}
				let swap = if column == NetLobbyWindow::BY_NAME {
					let view = b.name.view().cmp(a.name.view());
					if lobby_data.ascending != 0 {
						view.is_lt()
					} else {
						view.is_gt()
					}
				} else if (NetLobbyWindow::BY_TURNS..=NetLobbyWindow::BY_PING).contains(&column) {
					let (x, y) = (value(a), value(b));
					if lobby_data.ascending != 0 {
						y < x
					} else {
						x < y
					}
				} else {
					false
				};
				if !swap {
					continue;
				}
				sorted = false;
				lobby_data.games.swap(k, k + 1);
			}
			if sorted {
				break;
			}
		}
	}

	/// Whether a game is filtered out (0x00483730): of any filter on, the
	/// game fits none of its kinds. 1 where it is. Of each filter that has a
	/// kind on: 1 where the game is of one of them, 2 where of none.
	pub fn filtered(cx: &mut UiCx<'_>, id: WindowId, game: &MpGame) -> bool {
		let lobby_data = lobby(cx, id);
		let fits = |v: &mut u8, matched: bool| {
			if matched {
				*v = 1;
			} else if *v != 1 {
				*v = 2;
			}
		};
		let (mut rules, mut turns, mut state, mut ping) = (0u8, 0u8, 0u8, 0u8);
		let mut players = 0i32;
		let r = lobby_data.rules_filters;
		if r & 1 != 0 {
			rules = if game.rules != 0 { 2 } else { 1 };
		}
		const RULE_KINDS: [i32; 6] = [4, 5, 6, 7, 8, 1];
		for (k, kind) in RULE_KINDS.into_iter().enumerate() {
			if r & (2 << k) != 0 {
				fits(&mut rules, game.rules == kind);
			}
		}
		let t = lobby_data.type_filters;
		if t & 1 != 0 {
			turns = if game.turns != 2 { 2 } else { 1 };
		}
		if t & 2 != 0 {
			fits(&mut turns, game.turns == 0);
		}
		if t & 4 != 0 {
			fits(&mut turns, game.turns == 1);
		}
		let s = lobby_data.state_filters;
		if s & 1 != 0 {
			state = if game.state != 0 { 2 } else { 1 };
		}
		if s & 2 != 0 {
			fits(&mut state, game.state == 2);
		}
		if s & 4 != 0 {
			fits(&mut state, game.state == 1);
		}
		if lobby_data.ping_filter == 0 {
			ping = if game.ping > 199 { 2 } else { 1 };
		}
		if lobby_data.ping_filter == 1 {
			fits(&mut ping, game.ping < 400);
		}
		if lobby_data.player_filters & 1 != 0 {
			players = if game.players != 1 { 1 } else { 2 };
		}
		if lobby_data.player_filters & 2 != 0 {
			if game.players != game.most_players {
				players = 1;
			} else if players != 1 {
				players = 2;
			}
		}
		!(rules < 2 && turns < 2 && state < 2 && ping < 2 && players < 2)
	}

	/// A button's press (slot 0xd4): the Direct IP button (0) joins an
	/// address; the exit button (4) leaves.
	pub fn on_button(cx: &mut UiCx<'_>, id: WindowId, button: i32) {
		let mut fallback = FixedString::<0x104>::new();
		let mut player = FixedString::<0x104>::new();
		if button == 4 {
			dispatch::hide(cx, id);
			play_civ_sound(&mut cx.rules(), 1);
			dispatch::release_modal(cx, id);
			let peer = cx.ui.gamespy_peer;
			if peer != 0 {
				gamespy::peer_shutdown(cx);
				lobby(cx, id).gamespy_tried = 0;
				cx.ui.gamespy_peer = 0;
			}
			lobby(cx, id).gamespy_tried = 0;
			return;
		}
		if button != 0 {
			return;
		}
		// The Direct IP button: a game popup made in the frame, where the
		// original has it, which asks for the address (conquests.ini's
		// DirectIP the default); then the join of it, as the player's Net
		// Name, whose name is made in the frame too.
		let popup = cx.ui.windows.make::<GamePopup>(cx.es).id;
		GamePopup::construct(cx, popup);
		NetLobbyWindow::direct_ip(cx, id, popup, &mut fallback, &mut player);
		GamePopup::destruct(cx, popup);
		cx.ui.windows.free(cx.es, popup);
	}

	/// The Direct IP button's join through the frame's popup.
	fn direct_ip(
		cx: &mut UiCx<'_>,
		id: WindowId,
		popup: WindowId,
		fallback: &mut FixedString<0x104>,
		player: &mut FixedString<0x104>,
	) {
		cx.es.entered_text[0].data_mut()[0] = 0;
		let last = prefs::read_string(&mut cx.rules(), STR_DIRECT_IP_KEY, STR_NONE, 0);
		cx.es.entered_text[0].assign(&last);
		let script = cx.ui.script_path.view().to_vec();
		BasePopup::form_set_text(
			cx,
			popup,
			&script,
			STR_DIRECT_IP_CONNECT,
			0x103,
			None,
			0x44,
			None,
		);
		if BasePopup::exec(cx, popup, 0, None) != 0 || cx.es.entered_text[0].is_empty() {
			return;
		}
		let address = cx.es.entered_text[0].view().to_vec();
		prefs::write_string(cx.gs, STR_DIRECT_IP_KEY, &address);
		prefs::write_setup(&mut cx.rules());
		fallback.data_mut()[0] = 0;
		player.data_mut()[0] = 0;
		fallback.append(&label(cx, labels::PLAYER_WORD));
		read_net_name(cx, fallback.view());
		player.assign(&prefs_value(cx));
		let joining = cx.ui.connection_window.id;
		let address = cx.es.entered_text[0].view().to_vec();
		if ConnectionWindow::show_ip(cx, joining, player.view(), &address) != 0 {
			lobby(cx, id).result = 2;
		} else {
			lobby(cx, id).result = 0;
			show_popup(cx, popup, STR_MP_CONNECT_FAILED, -1, None, 0);
		}
		dispatch::hide(cx, id);
		dispatch::release_modal(cx, id);
	}
}

/// The static constructor of the global, in the C runtime's table of
/// initialisers: the constructor, and atexit given the static destructor,
/// whose result it returns.
pub fn mp_lobby_static_initialize(cx: &mut UiCx<'_>) {
	let id = cx.ui.net_lobby.id;
	NetLobbyWindow::construct(cx, id);
	at_exit(cx, ExitDestroyer::NetLobbyWindowStaticDestroy);
}

pub fn mp_lobby_static_destroy(cx: &mut UiCx<'_>) {
	let id = cx.ui.net_lobby.id;
	NetLobbyWindow::destruct(cx, id);
}
