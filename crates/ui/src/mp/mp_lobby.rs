//! The network game's lobby: its object's making and end, its set-up and
//! run, its input and its list of games; the session's description and
//! the Net Name's reads. Its drawing is `mp::mp_lobby_draw`'s.

use civ3_base::FixedString;
use civ3_base::literals::source::{
	str_civilopedia_description_box, str_none, version_major, version_minor,
};
use civ3_base::text::cstr;
use civ3_engine::flc::ByteAt;
use civ3_engine::pcx::Surface;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_game::audio_policy::play_sound_effect;
use civ3_game::labels;
use civ3_game::net::mp_player;
use civ3_game::prefs;

use crate::controls::Button;
use crate::controls::ui_styles::font_get;
use crate::controls::window::window_open;
use crate::dispatch;
use crate::engine::form::{Form, SurfaceAt};
use crate::engine::window::window_statics::{ExitDestroyer, at_exit};
use crate::gamespy_connecting::GamespyConnecting;
use crate::libs::gamespy;
use crate::mp::{
	construct_sprite, copy_cut, cut, destruct_sprite, end, inside, label, read_art, release_sprite,
	set_images, set_vtables, temp, whole,
};
use crate::mp_filters::MpFilters;
use crate::mp_joining::MpJoining;
use crate::mp_lobby::{MpGame, MpLobby};
use crate::mp_setup_screen::MpSession;
use crate::net::{layer, layer_state};
use crate::popup::popup::get_popup_form;
use crate::popup::popup_reset::close_popups;
use crate::popup::{GamePopup, Popup};
use crate::scroll_bar::ScrollBar;
use crate::source_literals::{
	str_lobby_buttons, str_location, str_mp_connect_failed, str_net_name, str_ping_filters,
	str_player_filters, str_rules_filters, str_state_filters, str_type_filters,
};
use crate::state::UiCx;
use crate::text_field::TextField;
use crate::windows::Held;

civ3_base::string!(str_direct_ip_connect = b"DIRECT_IP_CONNECT");
civ3_base::string!(str_direct_ip_key = b"DirectIP");
civ3_base::string!(str_gamespy_connect_failed_log = b"***Error:  Connect failed.\n");
civ3_base::string!(str_gamespy_key = b"h4D8Wc");
civ3_base::string!(
	str_gamespy_no_peer = b"***Error: GameSpy Peer Object not intializing correctly.\n"
);
civ3_base::string!(
	str_gamespy_no_title = b"***Error:  GameSpy did not set the room title correctly\n"
);
civ3_base::string!(str_gamespy_title = b"civ3con");
civ3_base::string!(str_gamespy_win_failed = b"GAMESPY_WIN_FAILED");
civ3_base::string!(str_lobby_background = b"art\\Multiplayer\\x_lobby background.pcx");
civ3_base::string!(str_lobby_bar = b"art\\Multiplayer\\x_lobbybar.pcx");
civ3_base::string!(str_mp_choose_nick = b"MP_CHOOSE_NICK");
civ3_base::string!(str_mp_new_nick = b"MP_NEW_NICK");
civ3_base::string!(str_mp_new_nick_bad_chars = b"MP_NEW_NICK_BAD_CHARS");
civ3_base::string!(str_mp_new_nick_in_use = b"MP_NEW_NICK_IN_USE");
civ3_base::string!(str_password = b"Password");

pub(crate) fn lobby<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut MpLobby {
	cx.ui.windows.part_mut::<MpLobby>(id)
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

/// Where in the reader's line the preferences' value buffer (prefs_value)
/// is.
fn prefs_value_at(cx: &UiCx<'_>) -> usize {
	let ByteAt(at) = cx
		.es
		.prefs_value
		.expect("the start-up's statics point prefs_value into the reader's line");
	at as usize
}

/// What the preferences' value buffer (prefs_value) holds.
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
	prefs::read_string(&mut cx.rules(), str_net_name.get(), fallback, 0);
	const most: usize = 0x20 - 1;
	// The reader's result and its buffer, which the callers read either of.
	let value = prefs_value_at(cx);
	for at in [0, value] {
		let name = &mut reader_line(cx)[at..];
		if cstr::len(name) > most {
			name[most] = 0;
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
	dispatch::set_script_text(cx, popup, &script, key, a, b, flags, None);
	Popup::show(cx, popup, 0, None)
}

/// The game's popup form's, likewise.
fn show_game_popup(cx: &mut UiCx<'_>, key: &[u8], a: i32, b: Option<&[u8]>, flags: u32) -> i32 {
	let popup = get_popup_form(cx);
	show_popup(cx, popup, key, a, b, flags)
}

/// lstrcpynA's: at most n - 1 bytes, and a NUL after them.
fn copy_line(to: &mut MpGame, from: &[u8], n: usize) {
	to.name.assign_capped(from, n);
}

/// GameSpy's peer shut down where the dropped SDK says it is connected,
/// which it never is (`libs::gamespy`); the lobby then tries it again on
/// its next run.
fn shut_down_connected_peer(cx: &mut UiCx<'_>, id: WindowId) {
	let peer = cx.ui.gamespy_peer;
	if peer != 0 && gamespy::peer_is_connected(cx, peer) != 0 {
		gamespy::peer_shutdown(cx, peer);
		lobby(cx, id).gamespy_tried = 0;
		cx.ui.gamespy_peer = 0;
	}
}

/// The index of the game in the row at `y` of the list: its row and the
/// rows scrolled past, each a game shown, the empty slots between them
/// skipped, up to the list's last slot but one (0x00481a3d to 0x00481ab8,
/// as 0x004814ec and 0x004826ad).
pub(crate) fn game_at(l: &MpLobby, y: i32) -> i32 {
	let mut rows = (y - MpLobby::rows_top) / MpLobby::row_height + l.games_scrolled;
	let mut k = 0u32;
	while k < MpLobby::games_max - 1 {
		if rows <= 0 {
			break;
		}
		if !l.games[k as usize].name.is_empty() {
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
		at_exit(cx, ExitDestroyer::mp_session_game_destroy);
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
	for k in 1..=mp_player::machines {
		let kind = cx.ui.net.record(k).kind;
		if kind == mp_player::remote || kind == mp_player::open {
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
		civ3_base::vtable!(mp_lobby_vtable),
		civ3_base::vtable!(mp_lobby_surface_vtable),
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
	let l = lobby(cx, id);
	let mut sprites = vec![l.background, l.bar, l.arrow_descending, l.arrow_ascending];
	sprites.extend(l.small_boxes);
	sprites.push(l.wide_box);
	Members {
		exit_button: l.exit_button.id,
		sprites,
		chat_field: l.chat_field.id,
		chat_scroll: l.chat_scroll.id,
		games_scroll: l.games_scroll.id,
		direct_ip_sprites: l.direct_ip_sprites,
		direct_ip_button: l.direct_ip_button.id,
	}
}

/// The filters' defaults, as the constructor and the destructor set them.
fn filter_defaults(l: &mut MpLobby) {
	l.ping_filter = 2;
	l.player_filters = 0;
	l.type_filters = 0;
	l.rules_filters = 0;
	l.state_filters = 0;
}

impl MpLobby {
	/// The constructor (0x0047dfe0): its form's, its buttons', its sprites',
	/// its lists' games', its chat's field and its scroll bars, and its
	/// filters' defaults; then its vtables and GameSpy not tried.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		Form::construct(cx, id);
		let m = members(cx, id);
		Button::construct(cx, m.exit_button);
		for &sprite in &m.sprites {
			construct_sprite(cx, sprite);
		}
		let l = lobby(cx, id);
		for game in l.rooms.iter_mut().chain(l.games.iter_mut()) {
			*game = MpGame::new();
		}
		TextField::construct(cx, m.chat_field);
		ScrollBar::construct(cx, m.chat_scroll);
		ScrollBar::construct(cx, m.games_scroll);
		for sprite in m.direct_ip_sprites {
			construct_sprite(cx, sprite);
		}
		Button::construct(cx, m.direct_ip_button);
		filter_defaults(lobby(cx, id));
		vtables(cx, id);
		lobby(cx, id).gamespy_tried = 0;
	}

	/// The destructor (0x0047e1a0): the same, back.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		vtables(cx, id);
		filter_defaults(lobby(cx, id));
		let m = members(cx, id);
		Button::destruct(cx, m.direct_ip_button);
		for sprite in m.direct_ip_sprites.into_iter().rev() {
			destruct_sprite(cx, sprite);
		}
		ScrollBar::destruct(cx, m.games_scroll);
		ScrollBar::destruct(cx, m.chat_scroll);
		TextField::destruct(cx, m.chat_field);
		let l = lobby(cx, id);
		for game in l.games.iter_mut().rev().chain(l.rooms.iter_mut().rev()) {
			game.reset();
		}
		for &sprite in m.sprites.iter().rev() {
			destruct_sprite(cx, sprite);
		}
		Button::destruct(cx, m.exit_button);
		Form::destruct(cx, id);
	}

	/// `void delete_instance(uint32_t)`, slot 0x0: the destructor, and the
	/// storage freed where `flags` has 1.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		MpLobby::destruct(cx, id);
		if flags & 1 != 0 {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		MpLobby::delete_instance(cx, id, flags);
	}

	/// Its art read (0x0047e4a0): the background, the bar and the buttons'
	/// parts, from a surface where the original's frame has it.
	pub fn load_art(cx: &mut UiCx<'_>, id: WindowId) {
		let mut surface = Surface::new(cx);
		let (background, bar, ascending, descending, small, wide) = {
			let l = lobby(cx, id);
			(
				l.background,
				l.bar,
				l.arrow_ascending,
				l.arrow_descending,
				l.small_boxes,
				l.wide_box,
			)
		};
		// A picture whole, its surface let go after it.
		read_art(cx, &mut surface, str_lobby_background.get(), 2);
		whole(cx, &surface, background);
		surface.release_surface(cx.es);
		read_art(cx, &mut surface, str_lobby_bar.get(), 2);
		whole(cx, &surface, bar);
		surface.release_surface(cx.es);
		read_art(cx, &mut surface, str_lobby_buttons.get(), 2);
		for (k, sprite) in small.into_iter().enumerate() {
			cut(cx, &surface, sprite, 0, 0x10 * k as i32, 0x2b, 0x10);
		}
		cut(cx, &surface, ascending, 0, 0x3d, 0x1d, 0x18);
		cut(cx, &surface, descending, 0x1d, 0x3d, 0x1d, 0x18);
		cut(cx, &surface, wide, 0, 0xa6, 0x36, 0x10);
		surface.release_surface(cx.es);
		surface.destruct(cx);
	}

	/// The set-up (0x0047e6a0): its window; the lists, the chat and the
	/// scroll places emptied; the Location and the filters read; the chat's
	/// field, its scroll bars, the spots, the exit button, the password and
	/// the Direct IP button.
	pub fn setup(cx: &mut UiCx<'_>, id: WindowId) {
		let (sw, sh) = (cx.gs.scenario.screen_width, cx.gs.scenario.screen_height);
		let main = cx.ui.main_screen.id;
		Form::create(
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
		let l = lobby(cx, id);
		for k in 0..MpLobby::games_max as usize {
			l.rooms[k].reset();
			l.games[k].reset();
			l.games_count = 0;
		}
		l.nick.data_mut()[0] = 0;
		for k in 0..MpLobby::chat_ring as usize {
			l.chat[k].data_mut()[0] = 0;
			l.chat_lines[k] = -1;
		}
		l.chat_first = 0;
		l.chat_last = 0;
		l.chat_scrolled = 0;
		l.games_scrolled = 0;
		l.games_count = 0;
		l.refreshed_at = now;
		l.tip_shown = -1;
		let location = prefs::read_int(&mut cx.rules(), str_location.get(), 1, 0);
		let l = lobby(cx, id);
		l.location = location;
		l.sort_column = MpLobby::by_ping;
		l.chat_overflowed = 0;
		l.ascending = 1;
		// The chat's field, its colours by the display's format, which jgl's
		// IsRGB565 says is never 565: RGB555's.
		let field = l.chat_field.id;
		TextField::create(cx, field, 0x2c, 0x2d6, 0x376, 0x18, Some(id), 0);
		TextField::set_text(cx, field, Some(&mut str_none.get().to_vec()));
		TextField::set_limit(cx, field, 0x104);
		let f = cx.ui.windows.part_mut::<TextField>(field);
		f.background = 0x80007fdb_u32 as i32;
		f.form.surface.set_style0(0x80000000, !0, 2, 2);
		f.frame_dark = 0x800056b2_u32 as i32;
		f.frame_light = 0x800056b2_u32 as i32;
		f.selected_text = 0x80000000_u32 as i32;
		f.selected_background = 0x80005b36_u32 as i32;
		dispatch::set_focus(cx, field, 1);
		cx.ui.windows.part_mut::<TextField>(field).padding = 4;
		let font = font_get(cx, 0x10, 0);
		let es = &*cx.es;
		cx.ui
			.windows
			.part_mut::<Form>(field)
			.surface
			.set_font(es, font, None, None, None);
		dispatch::open(cx, field, 0);
		dispatch::refresh(cx, field);
		let (chat_scroll, games_scroll) = {
			let l = lobby(cx, id);
			(l.chat_scroll.id, l.games_scroll.id)
		};
		ScrollBar::create(cx, chat_scroll, 0x3d9, 0x25c, 0x18, 0x60, Some(id), 0, 0);
		dispatch::close(cx, chat_scroll);
		ScrollBar::create(cx, games_scroll, 0x3d9, 0x7c, 0x18, 0x1ba, Some(id), 1, 0);
		dispatch::close(cx, games_scroll);
		let l = lobby(cx, id);
		l.result = 0;
		l.refreshing = 0;
		// The spots' places (MpLobby's spots): left, top, right, bottom.
		const spots: [[i32; 4]; 14] = [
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
		for (k, [left, top, right, bottom]) in spots.into_iter().enumerate() {
			l.spots[k] = UiRect {
				left,
				top,
				right,
				bottom,
			};
		}
		l.tip_rect = UiRect::default();
		l.tip.data_mut()[0] = 0;
		l.hovered = -1;
		l.selected = -1;
		let filter = |cx: &mut UiCx<'_>, key: &[u8], fallback: i32| {
			prefs::read_int(&mut cx.rules(), key, fallback, 0)
		};
		let types = filter(cx, str_type_filters.get(), 0) as u32;
		lobby(cx, id).type_filters = types;
		let players = filter(cx, str_player_filters.get(), 0) as u32;
		lobby(cx, id).player_filters = players;
		let rules = filter(cx, str_rules_filters.get(), 0) as u32;
		lobby(cx, id).rules_filters = rules;
		let states = filter(cx, str_state_filters.get(), 0) as u32;
		lobby(cx, id).state_filters = states;
		let ping = filter(cx, str_ping_filters.get(), 2);
		lobby(cx, id).ping_filter = ping;
		cx.ui.mp_lobby_hosting = 0;
		let password = filter(cx, str_password.get(), 0) != 0;
		lobby(cx, id).password = u8::from(password);
		// The exit button (4), its images the advisors' close's, its
		// tooltip "Exit".
		let exit = lobby(cx, id).exit_button.id;
		Button::create_button(cx, exit, None, 4, 0x3b8, 0x2ce, 0x48, 0x30, Some(id), 0);
		let close = cx.ui.advisor_close_sprites;
		set_images(cx, exit, close);
		cx.es.temp_str.data_mut()[0] = 0;
		let word = label(cx, labels::exit_word);
		cx.es.temp_str.append(&word);
		let tip = temp(cx);
		Button::set_tooltip(cx, exit, Some(&tip));
		cx.ui.windows.part_mut::<Button>(exit).unknown_630 = 0;
		dispatch::close(cx, exit);
		// The Direct IP button (0), its images from the Civilopedia's
		// description box, cut from a surface where the original's frame
		// has it.
		let mut surface = Surface::new(cx);
		read_art(cx, &mut surface, str_civilopedia_description_box.get(), 1);
		let (sprites, direct_ip) = {
			let l = lobby(cx, id);
			(l.direct_ip_sprites, l.direct_ip_button.id)
		};
		for (k, sprite) in sprites.into_iter().enumerate() {
			copy_cut(cx, &mut surface, sprite, 1 + 0x67 * k as i32, 1, 0x66, 0x11);
		}
		surface.release_surface(cx.es);
		let (w, h) = {
			let image = &cx.es.sprites[sprites[0].0];
			(image.width, image.height)
		};
		let text = label(cx, labels::direct_ip);
		Button::create_button(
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
			.part_mut::<Form>(direct_ip)
			.surface
			.set_font(es, font, None, None, None);
		dispatch::refresh(cx, direct_ip);
		dispatch::close(cx, direct_ip);
		dispatch::open(cx, direct_ip, 0);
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
	pub fn connect_gamespy(cx: &mut UiCx<'_>, id: WindowId) {
		let callbacks = [0u32; 0x19];
		let mut default_nick = FixedString::<0x104>::new();
		let mut title_b = [0u32; 3];
		let mut title_a = [0u32; 3];
		let peer = gamespy::peer_initialize(cx, &callbacks);
		cx.ui.gamespy_peer = peer;
		if peer == 0 {
			lobby(cx, id).location = 0;
			civ3_core::process::debug_output(str_gamespy_no_peer.get());
			return;
		}
		default_nick.data_mut()[0] = 0;
		default_nick.append(&label(cx, labels::player_word));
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
				show_game_popup(
					cx,
					str_mp_choose_nick.get(),
					0x16,
					Some(default_nick.view()),
					4,
				);
				let entered = cx.es.entered_text[0].view().to_vec();
				set_nick(cx, id, &entered);
				if !lobby(cx, id).nick.is_empty() {
					break;
				}
			}
		}
		underscore_spaces(lobby(cx, id).nick.data_mut());
		let nick = lobby(cx, id).nick.view().to_vec();
		prefs::write_string(cx.gs, str_net_name.get(), &nick);
		prefs::write_setup(&mut cx.rules());
		for k in 0..3 {
			title_b[k] = u32::from(k != 0);
			title_a[k] = u32::from(k == 2);
		}
		let current = cx.ui.gamespy_peer;
		if current == 0 {
			return;
		}
		let titled = gamespy::peer_set_title(
			cx,
			current,
			str_gamespy_title.get(),
			str_gamespy_key.get(),
			str_gamespy_title.get(),
			str_gamespy_key.get(),
			0x1e,
			&title_b,
			&title_a,
		);
		if titled == 0 {
			civ3_core::process::debug_output(str_gamespy_no_title.get());
			let peer = cx.ui.gamespy_peer;
			gamespy::peer_shutdown(cx, peer);
			lobby(cx, id).gamespy_tried = 0;
			cx.ui.gamespy_peer = 0;
			return;
		}
		let connecting = cx.ui.gamespy_connecting.id;
		let connected = GamespyConnecting::run_screen(cx, connecting, &nick);
		cx.ui.gamespy_connected = u32::from(connected != 0);
		if connected != 0 {
			// GameSpy's title room joined and its password asked after
			// (0x0047f108 on): the dropped SDK's connect always fails, so
			// the run never gets here.
			return;
		}
		show_game_popup(cx, str_gamespy_win_failed.get(), -1, None, 0);
		civ3_core::process::debug_output(str_gamespy_connect_failed_log.get());
		let peer = cx.ui.gamespy_peer;
		gamespy::peer_shutdown(cx, peer);
		let l = lobby(cx, id);
		l.gamespy_tried = 0;
		l.location = 0;
		cx.ui.gamespy_peer = 0;
	}

	/// The run (0x0047f3e0): art, set-up, nick, GameSpy once, the list
	/// filled, and the lobby opened and run unless the game quits. Its
	/// result.
	pub fn run_screen(cx: &mut UiCx<'_>, id: WindowId) -> i32 {
		MpLobby::load_art(cx, id);
		MpLobby::setup(cx, id);
		let net_name = read_net_name(cx, str_none.get());
		set_nick(cx, id, &net_name);
		if lobby(cx, id).gamespy_tried == 0 {
			MpLobby::connect_gamespy(cx, id);
			lobby(cx, id).gamespy_tried = 1;
		}
		cx.ui.net.mp_setup.game_rules = 0;
		MpLobby::fill(cx, id);
		if cx.gs.quit_game != 0 {
			return 0;
		}
		window_open(cx, id, 0);
		dispatch::open(cx, id, 0);
		let exit = lobby(cx, id).exit_button.id;
		dispatch::open(cx, exit, 0);
		close_popups(cx, false);
		dispatch::run(cx, id, 0, None, None);
		let background = lobby(cx, id).background;
		release_sprite(cx, background);
		lobby(cx, id).result
	}

	/// A poll (slot 0x118): the links reset, the chat redrawn where it
	/// grew, GameSpy's think, and the list filled every five seconds. 1.
	pub fn poll(cx: &mut UiCx<'_>, id: WindowId) -> i32 {
		cx.with_surface(SurfaceAt::Form(id), |calls, s| s.reset_links(calls));
		if lobby(cx, id).chat_overflowed != 0 {
			lobby(cx, id).chat_overflowed = 0;
			dispatch::refresh(cx, id);
		}
		let peer = cx.ui.gamespy_peer;
		if peer != 0 && gamespy::peer_is_connected(cx, peer) != 0 {
			gamespy::peer_think(cx, peer);
		}
		let (refreshed_at, location) = {
			let l = lobby(cx, id);
			(l.refreshed_at, l.location)
		};
		if civ3_core::timer::milliseconds().wrapping_sub(refreshed_at) > MpLobby::refresh_ms
			&& location == 0
		{
			MpLobby::fill(cx, id);
		}
		1
	}

	/// A key (slot 0x8c): RETURN sends the chat's line, ESC leaves the
	/// lobby (GameSpy's peer shut down where it is connected). 1.
	pub fn on_key(cx: &mut UiCx<'_>, id: WindowId, unused: i32, key: i32) -> i32 {
		if key == 0xd {
			MpLobby::send_chat(cx, id);
		} else if key == 0x1b {
			end(cx, id);
			shut_down_connected_peer(cx, id);
			lobby(cx, id).gamespy_tried = 0;
		}
		1
	}

	/// A double click (slot 0x78): a game's row joins it.
	pub fn on_double_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		if !in_list(x, y) {
			return;
		}
		let l = lobby(cx, id);
		let game = game_at(l, y);
		l.selected = game;
		if game > -1 && !l.games[game as usize].name.is_empty() {
			MpLobby::join_game(cx, id);
		}
	}

	/// A click (slot 0x74): the spots' actions and a game's selection.
	pub fn on_left_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		let spots = lobby(cx, id).spots;
		let spot = |k: i32| inside(&spots[k as usize], x, y);
		let click = |cx: &mut UiCx<'_>| {
			play_sound_effect(&mut cx.rules(), 0x1b);
		};
		if spot(MpLobby::host) {
			click(cx);
			MpLobby::host_game(cx, id);
			return;
		}
		if spot(MpLobby::refresh) {
			click(cx);
			MpLobby::fill(cx, id);
			dispatch::refresh(cx, id);
			return;
		}
		if spot(MpLobby::join) {
			click(cx);
			MpLobby::join_game(cx, id);
			return;
		}
		if spot(MpLobby::location_button) {
			// The Location switches only where GameSpy's peer is connected,
			// which it never is: otherwise it is the LAN's, and the list is
			// filled again.
			let peer = cx.ui.gamespy_peer;
			if peer != 0 && gamespy::peer_is_connected(cx, peer) != 0 {
				let l = lobby(cx, id);
				l.location = i32::from(l.location == 0);
				let location = l.location;
				prefs::write_int(&mut cx.rules(), str_location.get(), location as u32, 0);
				click(cx);
			} else {
				lobby(cx, id).location = 0;
				prefs::write_int(&mut cx.rules(), str_location.get(), 0, 0);
			}
			MpLobby::fill(cx, id);
			dispatch::refresh(cx, id);
			return;
		}
		if spot(MpLobby::filters) {
			click(cx);
			let filters = cx.ui.mp_filters.id;
			MpFilters::run_screen(cx, filters);
			MpLobby::fill(cx, id);
			dispatch::refresh(cx, id);
			return;
		}
		if spot(MpLobby::nick_spot) {
			MpLobby::change_nick(cx, id, 0, 0);
			dispatch::refresh(cx, id);
			return;
		}
		// A column's heading sorts by it, again the other way where it
		// already does; a new column ascending but the name's.
		for column in MpLobby::by_name..=MpLobby::by_ping {
			if !spot(MpLobby::sort_name + column) {
				continue;
			}
			click(cx);
			let l = lobby(cx, id);
			if l.sort_column == column {
				l.ascending = u8::from(l.ascending == 0);
			} else {
				l.ascending = 1;
			}
			l.sort_column = column;
			MpLobby::sort(cx, id);
			lobby(cx, id).selected = -1;
			dispatch::refresh(cx, id);
			return;
		}
		if spot(MpLobby::password_spot) {
			play_sound_effect(&mut cx.rules(), 0xd);
			let l = lobby(cx, id);
			l.password = u8::from(l.password == 0);
			l.location = 1;
			let password = l.password;
			prefs::write_int(&mut cx.rules(), str_password.get(), u32::from(password), 0);
			return;
		}
		if !in_list(x, y) {
			return;
		}
		let was = lobby(cx, id).selected;
		click(cx);
		let l = lobby(cx, id);
		let game = game_at(l, y);
		l.selected = game;
		if l.games[game as usize].name.is_empty() {
			l.selected = -1;
		}
		if l.selected != was {
			dispatch::refresh(cx, id);
		}
	}

	/// The Host button (0x00481b30): the session hosted on the LAN, the
	/// run's result 2. The player's and the session's names are made in
	/// the frame where the original has them.
	pub fn host_game(cx: &mut UiCx<'_>, id: WindowId) {
		let mut session = FixedString::<0x104>::new();
		let mut player = FixedString::<0x104>::new();
		let mut fallback = FixedString::<0x104>::new();
		get_popup_form(cx);
		fallback.append(&label(cx, labels::player_word));
		read_net_name(cx, fallback.view());
		player.assign(&prefs_value(cx));
		session.assign(player.view());
		cx.es.temp_str.data_mut()[0] = 0;
		let s_game = label(cx, labels::s_game);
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
			let screen = cx.ui.mp_session.id;
			MpSession::clear_player_records(cx, screen);
			layer::host_session(cx, player.view(), session.view());
			lobby(cx, id).result = 2;
		} else {
			// A room of GameSpy's hosted (0x00481cde on), only where the
			// peer is connected, which it never is.
			let peer = cx.ui.gamespy_peer;
			if peer != 0 {
				gamespy::peer_is_connected(cx, peer);
			}
		}
		dispatch::close(cx, id);
		dispatch::end_modal(cx, id);
	}

	/// The list filled (0x00481e30): the LAN's hosts of this version,
	/// filtered; then the lobby drawn and the time kept.
	pub fn fill(cx: &mut UiCx<'_>, id: WindowId) {
		let peer = cx.ui.gamespy_peer;
		let (refreshing, location) = {
			let l = lobby(cx, id);
			(l.refreshing, l.location)
		};
		if refreshing != 0 && peer != 0 && location != 0 {
			// GameSpy's listing cancelled (0x00481e6d), only where the peer
			// is connected, which it never is.
			gamespy::peer_is_connected(cx, peer);
		}
		let l = lobby(cx, id);
		for k in 0..MpLobby::games_max as usize {
			l.rooms[k].reset();
			l.games[k].reset();
			l.games_count = 0;
		}
		if location == 0 {
			// The LAN's hosts, by their index in the network layer's list,
			// each of this version and not filtered out in its slot; the
			// slots of the rest, and all after the list's end, emptied.
			layer_state::hosts_expire(cx);
			let mut more = true;
			for k in 0..MpLobby::games_max as i32 {
				let mut host = None;
				if more {
					host = layer_state::host_reply(cx, k);
					more = host.is_some();
				}
				if let Some(reply) = host {
					let reported = MpGame::from_bytes(&reply);
					let global = cx.ui.mp_lobby.id;
					if reported.version_minor == *version_minor.get()
						&& reported.version_major == *version_major.get()
						&& MpLobby::filtered(cx, global, &reported) == 0
					{
						let ping = layer_state::host_round_trip(cx, k) as i32;
						let slot = &mut lobby(cx, id).games[k as usize];
						*slot = reported;
						slot.ping = ping;
						continue;
					}
				}
				copy_line(&mut lobby(cx, id).games[k as usize], str_none.get(), 0x104);
			}
			lobby(cx, id).refreshing = 0;
		} else if peer != 0 {
			// GameSpy's rooms listed (0x00481fd2), only where the peer is
			// connected, which it never is.
			gamespy::peer_is_connected(cx, peer);
		}
		dispatch::refresh(cx, id);
		let l = lobby(cx, id);
		l.refreshed_at = civ3_core::timer::milliseconds();
		if l.location != 0 {
			l.refreshing = u8::from(l.refreshing == 0);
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
		get_popup_form(cx);
		cx.ui.mp_lobby_hosting = 0;
		let selected = lobby(cx, id).selected;
		let name = lobby(cx, id).games[selected as usize].name;
		if name.is_empty() {
			return;
		}
		fallback.append(&label(cx, labels::player_word));
		read_net_name(cx, fallback.view());
		player.assign(&prefs_value(cx));
		mp_session_address_copy(cx, name.view());
		if lobby(cx, id).location == 0 {
			let joining = cx.ui.mp_connecting.id;
			let joined = MpJoining::run_listed(cx, joining, player.view(), selected);
			if joined == 0 {
				return;
			}
			lobby(cx, id).result = 2;
			cx.ui.mp_lobby_host_pending = 0;
		} else {
			// A room of GameSpy's joined (0x0048228c on), only where the
			// peer is connected, which it never is.
			let peer = cx.ui.gamespy_peer;
			if peer != 0 && gamespy::peer_is_connected(cx, peer) != 0 {
				return;
			}
		}
		dispatch::close(cx, id);
		dispatch::end_modal(cx, id);
	}

	/// The chat's line sent (0x00482920): at most 0xb4 characters of the
	/// field's, copied into the frame where the original has it, as its
	/// address would be passed on to GameSpy's chat; the field emptied.
	pub fn send_chat(cx: &mut UiCx<'_>, id: WindowId) {
		let mut line = FixedString::<260>::new();
		let field = lobby(cx, id).chat_field.id;
		let text = cx.ui.windows.part::<TextField>(field).text_bytes().to_vec();
		if cstr::view(&text).is_empty() {
			return;
		}
		let from = cstr::view(&text);
		let n = from.len().min(0xb4);
		line.data_mut()[..n].copy_from_slice(&from[..n]);
		line.data_mut()[n] = 0;
		TextField::set_text(cx, field, Some(&mut str_none.get().to_vec()));
		// The line sent to the room (0x00482a09), only where GameSpy's peer
		// is connected, which it never is.
		let peer = cx.ui.gamespy_peer;
		if peer != 0 {
			gamespy::peer_is_connected(cx, peer);
		}
	}

	/// A scroll bar moved (slot 0xe8): `bar` 0 the chat's, 1 the games'.
	pub fn on_scroll(cx: &mut UiCx<'_>, id: WindowId, bar: i32, place: i32) {
		if bar == 0 {
			let l = lobby(cx, id);
			l.chat_scrolled = place;
			let scroll = l.chat_scroll.id;
			ScrollBar::set_position(cx, scroll, place);
		} else if bar == 1 {
			let l = lobby(cx, id);
			l.games_scrolled = place;
			let scroll = l.games_scroll.id;
			ScrollBar::set_position(cx, scroll, place);
		}
		dispatch::refresh(cx, id);
	}

	/// The wheel (slot 0x80): the list under the pointer scrolled by a row.
	pub fn on_wheel(cx: &mut UiCx<'_>, id: WindowId, delta: i32, x: i32, y: i32) {
		if x > 0xe && y > 0x256 && x < 0x3f8 && y < 0x2c2 {
			let (scroll, first, last) = {
				let l = lobby(cx, id);
				(l.chat_scroll.id, l.chat_first, l.chat_last)
			};
			let at = cx.ui.windows.part::<ScrollBar>(scroll).position;
			if delta > 0 {
				if at > 0 {
					dispatch::scroll_moved(cx, id, 0, at - 1);
				}
			} else {
				let lines = (last - first + 0x100) % 0x100;
				if at < lines {
					dispatch::scroll_moved(cx, id, 0, at + 1);
				}
			}
			return;
		}
		if x > 0xdc && y > 0x74 && x < 0x3f8 && y < 0x23c {
			let (scroll, count) = {
				let l = lobby(cx, id);
				(l.games_scroll.id, l.games_count)
			};
			let at = cx.ui.windows.part::<ScrollBar>(scroll).position;
			if delta > 0 {
				if at > 0 {
					dispatch::scroll_moved(cx, id, 1, at - 1);
				}
			} else if at < count - MpLobby::rows {
				dispatch::scroll_moved(cx, id, 1, at + 1);
			}
		}
	}

	/// The nick asked again (0x00483310) of `kind` 0, the Nick button's (the
	/// other kinds are GameSpy's nick errors', 0x00483490, 0x0053a580,
	/// which the dropped SDK never reports): kept, spaces made '_', and in
	/// conquests.ini's Net Name. The nick asked for is copied into the
	/// frame, where the original has it.
	pub fn change_nick(cx: &mut UiCx<'_>, id: WindowId, kind: i32, unused: i32) {
		let mut nick = FixedString::<0x104>::new();
		let popup = get_popup_form(cx);
		let key = match kind {
			0 => str_mp_new_nick.get(),
			1 => str_mp_new_nick_in_use.get(),
			_ => str_mp_new_nick_bad_chars.get(),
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
		let peer = cx.ui.gamespy_peer;
		if kind == 0 {
			// GameSpy's nick changed (0x0048340e) only where its peer is
			// connected, which it never is.
			if peer == 0 || gamespy::peer_is_connected(cx, peer) == 0 {
				lobby(cx, id).nick.assign(nick.view());
			}
		}
		prefs::write_string(cx.gs, str_net_name.get(), nick.view());
	}

	/// The games sorted (0x00483500) by the column, a pass at a time until
	/// none swaps: from the list's last slot down, each with the slot after
	/// it, where both hold a game. The original's last slot's compares with
	/// the 0x12c bytes past the list, the chat field's; that is no game
	/// here.
	pub fn sort(cx: &mut UiCx<'_>, id: WindowId) {
		let l = lobby(cx, id);
		// The column's value of a game.
		let column = l.sort_column;
		let value = |g: &MpGame| match column {
			MpLobby::by_turns => g.turns,
			MpLobby::by_rules => g.rules,
			MpLobby::by_state => g.state,
			MpLobby::by_players => g.players,
			_ => g.ping,
		};
		loop {
			let mut sorted = true;
			for k in (0..MpLobby::games_max as usize).rev() {
				let Some(b) = l.games.get(k + 1) else {
					continue;
				};
				let a = &l.games[k];
				if b.name.is_empty() || a.name.is_empty() {
					continue;
				}
				let swap = if column == MpLobby::by_name {
					let r = b.name.view().cmp(a.name.view());
					if l.ascending != 0 {
						r.is_lt()
					} else {
						r.is_gt()
					}
				} else if (MpLobby::by_turns..=MpLobby::by_ping).contains(&column) {
					let (x, y) = (value(a), value(b));
					if l.ascending != 0 { y < x } else { x < y }
				} else {
					false
				};
				if !swap {
					continue;
				}
				sorted = false;
				l.games.swap(k, k + 1);
			}
			if sorted {
				break;
			}
		}
	}

	/// Whether a game is filtered out (0x00483730): of any filter on, the
	/// game fits none of its kinds. 1 where it is. Of each filter that has a
	/// kind on: 1 where the game is of one of them, 2 where of none.
	pub fn filtered(cx: &mut UiCx<'_>, id: WindowId, game: &MpGame) -> u8 {
		let l = lobby(cx, id);
		let fits = |v: &mut u8, matched: bool| {
			if matched {
				*v = 1;
			} else if *v != 1 {
				*v = 2;
			}
		};
		let (mut rules, mut turns, mut state, mut ping) = (0u8, 0u8, 0u8, 0u8);
		let mut players = 0i32;
		let r = l.rules_filters;
		if r & 1 != 0 {
			rules = if game.rules != 0 { 2 } else { 1 };
		}
		const rule_kinds: [i32; 6] = [4, 5, 6, 7, 8, 1];
		for (k, kind) in rule_kinds.into_iter().enumerate() {
			if r & (2 << k) != 0 {
				fits(&mut rules, game.rules == kind);
			}
		}
		let t = l.type_filters;
		if t & 1 != 0 {
			turns = if game.turns != 2 { 2 } else { 1 };
		}
		if t & 2 != 0 {
			fits(&mut turns, game.turns == 0);
		}
		if t & 4 != 0 {
			fits(&mut turns, game.turns == 1);
		}
		let s = l.state_filters;
		if s & 1 != 0 {
			state = if game.state != 0 { 2 } else { 1 };
		}
		if s & 2 != 0 {
			fits(&mut state, game.state == 2);
		}
		if s & 4 != 0 {
			fits(&mut state, game.state == 1);
		}
		if l.ping_filter == 0 {
			ping = if game.ping > 199 { 2 } else { 1 };
		}
		if l.ping_filter == 1 {
			fits(&mut ping, game.ping < 400);
		}
		if l.player_filters & 1 != 0 {
			players = if game.players != 1 { 1 } else { 2 };
		}
		if l.player_filters & 2 != 0 {
			if game.players != game.most_players {
				players = 1;
			} else if players != 1 {
				players = 2;
			}
		}
		u8::from(!(rules < 2 && turns < 2 && state < 2 && ping < 2 && players < 2))
	}

	/// A button's press (slot 0xd4): the Direct IP button (0) joins an
	/// address; the exit button (4) leaves.
	pub fn on_button(cx: &mut UiCx<'_>, id: WindowId, button: i32) {
		let mut fallback = FixedString::<0x104>::new();
		let mut player = FixedString::<0x104>::new();
		if button == 4 {
			dispatch::close(cx, id);
			play_sound_effect(&mut cx.rules(), 1);
			dispatch::end_modal(cx, id);
			let peer = cx.ui.gamespy_peer;
			if peer != 0 {
				gamespy::peer_shutdown(cx, peer);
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
		MpLobby::direct_ip(cx, id, popup, &mut fallback, &mut player);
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
		let last = prefs::read_string(&mut cx.rules(), str_direct_ip_key.get(), str_none.get(), 0);
		cx.es.entered_text[0].assign(&last);
		let script = cx.ui.script_path.view().to_vec();
		Popup::form_set_text(
			cx,
			popup,
			&script,
			str_direct_ip_connect.get(),
			0x103,
			None,
			0x44,
			None,
		);
		if Popup::show(cx, popup, 0, None) != 0 || cx.es.entered_text[0].is_empty() {
			return;
		}
		let address = cx.es.entered_text[0].view().to_vec();
		prefs::write_string(cx.gs, str_direct_ip_key.get(), &address);
		prefs::write_setup(&mut cx.rules());
		fallback.data_mut()[0] = 0;
		player.data_mut()[0] = 0;
		fallback.append(&label(cx, labels::player_word));
		read_net_name(cx, fallback.view());
		player.assign(&prefs_value(cx));
		let joining = cx.ui.mp_connecting.id;
		let address = cx.es.entered_text[0].view().to_vec();
		if MpJoining::connect_direct(cx, joining, player.view(), &address) != 0 {
			lobby(cx, id).result = 2;
		} else {
			lobby(cx, id).result = 0;
			show_popup(cx, popup, str_mp_connect_failed.get(), -1, None, 0);
		}
		let peer = cx.ui.gamespy_peer;
		if peer != 0 && gamespy::peer_is_connected(cx, peer) != 0 {
			gamespy::peer_shutdown(cx, peer);
			lobby(cx, id).gamespy_tried = 0;
			cx.ui.gamespy_peer = 0;
		}
		dispatch::close(cx, id);
		dispatch::end_modal(cx, id);
	}
}

/// The static constructor of the global, in the C runtime's table of
/// initialisers: the constructor, and atexit given the static destructor,
/// whose result it returns.
pub fn mp_lobby_static_initialize(cx: &mut UiCx<'_>) -> i32 {
	let id = cx.ui.mp_lobby.id;
	MpLobby::construct(cx, id);
	at_exit(cx, ExitDestroyer::mp_lobby_static_destroy) as i32
}

pub fn mp_lobby_static_destroy(cx: &mut UiCx<'_>) {
	let id = cx.ui.mp_lobby.id;
	MpLobby::destruct(cx, id);
}
