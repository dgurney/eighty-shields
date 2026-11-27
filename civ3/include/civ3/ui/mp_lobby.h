// The network game's lobby (the global `mp_lobby`), which the main menu's
// Internet and LAN choices run (civ3/ui/front_end.cpp): the games found on
// the LAN, filtered and sorted by a column, the buttons Host, Join, Refresh,
// Filters, the player's nick, the password and Direct IP, and GameSpy's
// chat. GameSpy is dropped (civ3/libs/gamespy.cpp): the lobby's connect to
// it fails as it does without GameSpy's servers, its Location is then the
// LAN's (0), and its Internet games, chat and rooms are never reached
// (tools/tester/data/areas.toml, [libraries.gamespy_lobby]). Its result is
// the main menu's: 0 for none, 2 for a game hosted or joined; the
// Internet's 1 and 3 come only from GameSpy's rooms.
#pragma once

#include "civ3/engine/flc.h"
#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/regions.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/ui/text_field.h"
#include "civ3/guest/view.h"

namespace civ3 {

CIV3_GLOBAL(mp_join_connect, mp_join_connect, char[0x104]);
CIV3_GLOBAL(gamespy_peer, gamespy_peer, uint32_t);
CIV3_GLOBAL(gamespy_peer_flag, gamespy_peer_flag, uint8_t);
CIV3_GLOBAL(gamespy_connected, gamespy_connected, uint32_t);
CIV3_GLOBAL(mp_lobby_hosting, mp_lobby_hosting, uint8_t);
CIV3_GLOBAL(mp_lobby_host_pending, mp_lobby_host_pending, uint8_t);
CIV3_GLOBAL(mp_session_game_made, mp_session_game_made, uint8_t);
CIV3_GLOBAL(mp_session_joining, mp_session_joining, uint8_t);
CIV3_GLOBAL(mp_join_pending, mp_join_pending, uint8_t);
CIV3_GLOBAL(mp_join_direct, mp_join_direct, uint8_t);
CIV3_GLOBAL(mp_hotseat_chosen, mp_hotseat_chosen, uint8_t);
CIV3_GLOBAL(mp_email_chosen, mp_email_chosen, uint8_t);
CIV3_GLOBAL(mp_join_name, mp_join_name, char[0x104]);
CIV3_GLOBAL(mp_session_address, mp_session_address, char[0x100]);

// A game of the lobby's lists (its constructor 0x00483f40 and destructor
// 0x00483f80 reset it alike): the network layer's record of a host found
// (0x0049b580's, which the list's fill copies whole, 0x00481f33), whose
// application data is the host's session description (0x0048f960).
struct MpGameLayout {
	char name[0x104];                  // 0x000, the session's, "" for an empty slot
	// The game's kinds, -1 from the reset: its turns (0 simultaneous, 1 turn
	// based, 2 turnless, 3 hot seat, 4 play by e-mail; the row's labels
	// from 0x1e8), its rules (0 classic, 1 standard, 2 scenario and on to
	// 10 custom; the labels from 0x194) and its state (0 open, 1 password,
	// 2 locked, 3 in progress; the labels from 0x14c).
	int32_t turns;                     // 0x104
	int32_t rules;                     // 0x108
	int32_t state;                     // 0x10c
	int32_t players;                   // 0x110, -1 from the reset
	int32_t most_players;              // 0x114, 8 from the reset
	int32_t ping;                      // 0x118, in ms, -1 from the reset
	// The game's version, which the list takes only where it is this one's
	// (version_major and version_minor, 0x00481f15 to 0x00481f31).
	int32_t version_major;             // 0x11c
	int32_t version_minor;             // 0x120
	uint8_t version_letter;            // 0x124
	uint8_t pad_125[0x12c - 0x125];
};
static_assert(offsetof(MpGameLayout, turns) == 0x104);
static_assert(offsetof(MpGameLayout, state) == 0x10c);
static_assert(offsetof(MpGameLayout, most_players) == 0x114);
static_assert(offsetof(MpGameLayout, ping) == 0x118);
static_assert(offsetof(MpGameLayout, version_major) == 0x11c);
static_assert(offsetof(MpGameLayout, version_minor) == 0x120);
static_assert(sizeof(MpGameLayout) == 0x12c);

struct MpGame : View<MpGame, MpGameLayout> {
	using View::View;
	CIV3_FIELDS(name, turns, rules, state, players, most_players, ping, version_major, version_minor, version_letter)

	static constexpr uint32_t size = sizeof(MpGameLayout);
};

// The lobby (vtables 0x00667000 and, of its surface, 0x00666fec).
struct MpLobbyLayout {
	embed<Form> form;                  // 0x000000
	embed<Button> exit_button;         // 0x000574, id 4
	embed<Sprite> background;          // 0x000c48, art\Multiplayer\x_lobby background.pcx
	embed<Sprite> bar;                 // 0x000c74, art\Multiplayer\x_lobbybar.pcx
	// Of art\Multiplayer\x_all buttons.pcx: the sort's column's arrows,
	// descending and ascending, three small boxes, behind a game's ping by
	// how long it is (below 200 ms, below 400, more), and a wide one that
	// nothing draws.
	embed<Sprite> arrow_descending;          // 0x000ca0
	embed<Sprite> arrow_ascending;        // 0x000ccc
	embed<Sprite> small_boxes[3];      // 0x000cf8
	embed<Sprite> wide_box;            // 0x000d7c
	// The places of its buttons and labels, by MpLobby::Spot.
	embed<UiRect> spots[14];           // 0x000da8
	// Its lists of games: GameSpy's rooms' (never filled without it) and
	// the games shown, the LAN's.
	embed<MpGame> rooms[0x800];        // 0x000e88
	embed<MpGame> games[0x800];        // 0x096e88
	uint8_t chat_field[TextField::size]; // 0x12ce88, the chat's line (a TextField)
	embed<ScrollBar> chat_scroll;       // 0x12e82c, the chat's scroll bar (a ScrollBar)
	embed<ScrollBar> games_scroll;      // 0x12fbec, the games' scroll bar (a ScrollBar)
	// conquests.ini's Location: 0 the LAN's games, 1 GameSpy's.
	int32_t location;                  // 0x130fac
	// The filters, conquests.ini's (PingFilters, PlayerFilters, TypeFilters,
	// RulesFilters and StateFilters), as the set-up reads them
	// (civ3/include/civ3/ui/mp_filters.h has their bits).
	int32_t ping_filter;               // 0x130fb0
	uint32_t player_filters;           // 0x130fb4
	uint32_t type_filters;             // 0x130fb8
	uint32_t rules_filters;            // 0x130fbc
	uint32_t state_filters;            // 0x130fc0
	// GameSpy's chat: a ring of 256 lines, each with its count of lines
	// drawn, -1 until it is first drawn; never written without GameSpy.
	char chat[256][0x104];             // 0x130fc4
	int32_t chat_lines[256];           // 0x1413c4
	char nick[0x20];                   // 0x1417c4, conquests.ini's Net Name, spaces made '_'
	int32_t selected;                  // 0x1417e4, the game selected, an index of `games`, or -1
	// The spot under the pointer (MpLobby::Spot), a game's (its index plus
	// MpLobby::game_spot), or -1; and the spot whose tooltip is shown.
	int32_t hovered;                   // 0x1417e8
	int32_t chat_first;                // 0x1417ec, the ring's first line
	int32_t chat_last;                 // 0x1417f0, and its end
	int32_t chat_scrolled;             // 0x1417f4, the chat's scroll bar's place
	int32_t games_scrolled;            // 0x1417f8, the games' scroll bar's place, the first row shown
	int32_t games_count;               // 0x1417fc, the games shown, as their draw counts them
	int32_t tip_shown;                 // 0x141800, the spot whose tooltip is up, or -1
	uint32_t refreshed_at;             // 0x141804, timeGetTime's at the list's last fill
	// The column the games are sorted by (MpLobby::Column) and whether
	// ascending.
	int32_t sort_column;               // 0x141808
	int32_t result;                    // 0x14180c, the run's (front_end.cpp's cases)
	uint8_t gamespy_tried;             // 0x141810, set once the run has tried GameSpy
	// Whether GameSpy's rooms are being listed (Refresh's "Cancel Refresh"),
	// which only GameSpy's listing sets.
	uint8_t refreshing;                // 0x141811
	uint8_t pad_141812;
	uint8_t ascending;                 // 0x141813
	uint8_t password;                  // 0x141814, conquests.ini's Password: a hosted game asks for one
	// Set where the chat's lines outgrew its box, which the poll redraws.
	uint8_t chat_overflowed;           // 0x141815
	uint8_t pad_141816[2];
	embed<Sprite> direct_ip_sprites[3]; // 0x141818, the Direct IP button's images
	embed<Button> direct_ip_button;    // 0x14189c, id 0
	char tip[0x104];                   // 0x141f70, the tooltip's text, a game's name
	embed<UiRect> tip_rect;            // 0x142074, where the tooltip shows
};
// Original MpLobbyLayout.exit_button = 0x574.
// Original MpLobbyLayout.background = 0xc48.
// Original MpLobbyLayout.bar = 0xc74.
// Original MpLobbyLayout.arrow_descending = 0xca0.
// Original MpLobbyLayout.arrow_ascending = 0xccc.
// Original MpLobbyLayout.small_boxes = 0xcf8.
// Original MpLobbyLayout.wide_box = 0xd7c.
// Original MpLobbyLayout.spots = 0xda8.
// Original MpLobbyLayout.rooms = 0xe88.
// Original MpLobbyLayout.games = 0x96e88.
// Original MpLobbyLayout.chat_field = 0x12ce88.
// Original MpLobbyLayout.chat_scroll = 0x12e82c.
// Original MpLobbyLayout.games_scroll = 0x12fbec.
// Original MpLobbyLayout.location = 0x130fac.
// Original MpLobbyLayout.state_filters = 0x130fc0.
// Original MpLobbyLayout.chat = 0x130fc4.
// Original MpLobbyLayout.chat_lines = 0x1413c4.
// Original MpLobbyLayout.nick = 0x1417c4.
// Original MpLobbyLayout.selected = 0x1417e4.
// Original MpLobbyLayout.hovered = 0x1417e8.
// Original MpLobbyLayout.games_count = 0x1417fc.
// Original MpLobbyLayout.tip_shown = 0x141800.
// Original MpLobbyLayout.sort_column = 0x141808.
// Original MpLobbyLayout.result = 0x14180c.
// Original MpLobbyLayout.gamespy_tried = 0x141810.
// Original MpLobbyLayout.refreshing = 0x141811.
// Original MpLobbyLayout.ascending = 0x141813.
// Original MpLobbyLayout.password = 0x141814.
// Original MpLobbyLayout.chat_overflowed = 0x141815.
// Original MpLobbyLayout.direct_ip_sprites = 0x141818.
// Original MpLobbyLayout.direct_ip_button = 0x14189c.
// Original MpLobbyLayout.tip = 0x141f70.
// Original MpLobbyLayout.tip_rect = 0x142074.
// Original MpLobbyLayout size = 0x142084.
struct MpLobby : View<MpLobby, MpLobbyLayout> {
	using View::View;
	CIV3_FIELDS(form, exit_button, background, bar, arrow_descending, arrow_ascending, small_boxes, wide_box, spots, rooms, games,
	            chat_field, chat_scroll, games_scroll, location, ping_filter, player_filters, type_filters,
	            rules_filters, state_filters, chat, chat_lines, nick, selected, hovered, chat_first, chat_last,
	            chat_scrolled, games_scrolled, games_count, tip_shown, refreshed_at, sort_column, result,
	            gamespy_tried, refreshing, ascending, password, chat_overflowed, direct_ip_sprites,
	            direct_ip_button, tip, tip_rect)

	TextField chat_text() const { return member_at<TextField>(static_cast<uint32_t>(offsetof(MpLobbyLayout, chat_field))); }
	ScrollBar chat_bar() const { return member_at<ScrollBar>(static_cast<uint32_t>(offsetof(MpLobbyLayout, chat_scroll))); }
	ScrollBar games_bar() const { return member_at<ScrollBar>(static_cast<uint32_t>(offsetof(MpLobbyLayout, games_scroll))); }

	static constexpr uint32_t games_max = 0x800;
	// The rows of games shown at once, and the place of the list: rows of
	// 0x18 pixels from y 0x84.
	static constexpr int32_t rows = 0x12, row_height = 0x18, rows_top = 0x84;
	// The spots: the buttons and labels by their place in `spots`.
	enum Spot : int32_t {
		host = 0,
		join = 1,
		refresh = 2,
		location_button = 3,
		location_label = 4,            // drawn, and takes the pointer without a change
		filters = 5,
		sort_name = 6,                 // the six columns' headings, 6 to 11
		nick_spot = 12,
		password_spot = 13,
	};
	// A game's spot: its index plus this.
	static constexpr int32_t game_spot = 0xe;
	enum Column : int32_t { by_name = 0, by_turns = 1, by_rules = 2, by_state = 3, by_players = 4, by_ping = 5 };
	static constexpr uint32_t chat_ring = 256;
	// The list's refresh, in ms.
	static constexpr uint32_t refresh_ms = 5000;
	// Its vtable's slot of a scroll bar's move (mp_lobby_on_scroll).
	static constexpr uint32_t scroll_slot = 0xe8;
	CIV3_VIRTUAL(scroll_dispatch, scroll_slot, void(int32_t, int32_t))
};

CIV3_GLOBAL(the_mp_lobby, mp_lobby, MpLobby);
CIV3_GLOBAL_ALIAS(gamespy_peer_flag, mp_lobby, the_mp_lobby(::civ3::GlobalMemory{}).native().gamespy_tried);
CIV3_GLOBAL_ALIAS(mp_filter_ping, mp_lobby, the_mp_lobby(::civ3::GlobalMemory{}).native().ping_filter);
CIV3_GLOBAL_ALIAS(mp_filter_players, mp_lobby, the_mp_lobby(::civ3::GlobalMemory{}).native().player_filters);
CIV3_GLOBAL_ALIAS(mp_filter_rules, mp_lobby, the_mp_lobby(::civ3::GlobalMemory{}).native().rules_filters);
CIV3_GLOBAL_ALIAS(mp_filter_states, mp_lobby, the_mp_lobby(::civ3::GlobalMemory{}).native().state_filters);
CIV3_GLOBAL_ALIAS(mp_filter_types, mp_lobby, the_mp_lobby(::civ3::GlobalMemory{}).native().type_filters);
CIV3_GLOBAL(the_mp_session_game, mp_session_game, MpGame);

namespace ui {

// A game's constructor (0x00483f40), and its destructor (0x00483f80), which
// resets it alike: no name, its kinds, players and ping -1 and at most 8
// players. The constructor's `this`.
MpGame mp_game_construct(rc::Cpu& c, MpGame self);
void mp_game_destruct(rc::Cpu& c, MpGame self);
// The session's description (0x0048f960), a game of the lobby's kind at
// mp_session_game, made once (its destructor given atexit, 0x0048fa30): the
// session's name, kinds, players and version, given to the network layer.
void mp_session_describe(rc::Cpu& c);
void mp_session_game_destroy(rc::Cpu& c);

// The constructor (0x0047dfe0): its form's, its buttons', its sprites', its
// lists' games', its chat's field and its scroll bars, and its filters'
// defaults; then its vtables and GameSpy not tried. Its `this`.
MpLobby mp_lobby_construct(rc::Cpu& c, MpLobby self);
// The destructor (0x0047e1a0): the same, back.
void mp_lobby_destruct(rc::Cpu& c, MpLobby self);
MpLobby mp_lobby_delete(rc::Cpu& c, MpLobby self, int32_t flags);
MpLobby mp_lobby_delete_from_surface(rc::Cpu& c, Surface surface, int32_t flags);
int32_t mp_lobby_static_initialize(rc::Cpu& c);
void mp_lobby_static_destroy(rc::Cpu& c);

// Its art read (0x0047e4a0): the background, the bar and the buttons' parts.
void mp_lobby_load_art(rc::Cpu& c, MpLobby self);
// The set-up (0x0047e6a0): its window; the lists, the chat and the scroll
// places emptied; the Location and the filters read; the chat's field, its
// scroll bars, the spots, the exit button, the password and the Direct IP
// button.
void mp_lobby_setup(rc::Cpu& c, MpLobby self);
// The lobby's GameSpy connect (0x0047ede0), which the run makes once:
// peerInitialize, the player's nick (asked where conquests.ini has none,
// spaces made '_'), peerSetTitle and the connect's popup, which the dropped
// SDK fails: GAMESPY_WIN_FAILED, the peer shut down and Location the LAN's.
void mp_lobby_connect_gamespy(rc::Cpu& c, MpLobby self);
// The run (0x0047f3e0): art, set-up, nick, GameSpy once, the list filled,
// and the lobby opened and run unless the game quits. Its result.
int32_t mp_lobby_run(rc::Cpu& c, MpLobby self);
// A poll (slot 0x118): the links reset, the chat redrawn where it grew,
// GameSpy's think, and the list filled every five seconds. 1.
int32_t mp_lobby_poll(rc::Cpu& c, MpLobby self);
// The lobby drawn (slot 0x58): the background, its texts, the games and
// the chat.
void mp_lobby_draw(rc::Cpu& c, MpLobby self);
// Its texts and buttons (0x0047f560): the title, the nick, the columns'
// headings with the sort's arrow, the buttons' labels, the filters' summary.
void mp_lobby_draw_texts(rc::Cpu& c, MpLobby self);
// The chat drawn (0x00480b80), from its last line up.
void mp_lobby_draw_chat(rc::Cpu& c, MpLobby self);
// The games drawn (0x00480ec0): the rows shown, counted, and the scroll
// bar's range.
void mp_lobby_draw_games(rc::Cpu& c, MpLobby self);
// A game's row (0x00480ff0): the game of index `game` in row `row`, of its
// place `shown` among the games, highlighted where it is the selected one.
void mp_lobby_draw_game(rc::Cpu& c, MpLobby self, int32_t game, int32_t row, int32_t shown);
// A key (slot 0x8c): RETURN sends the chat's line, ESC leaves the lobby
// (GameSpy's peer shut down where it is connected). 1.
int32_t mp_lobby_on_key(rc::Cpu& c, MpLobby self, int32_t unused, int32_t key);
// A double click (slot 0x78): a game's row joins it.
void mp_lobby_on_double_click(rc::Cpu& c, MpLobby self, int32_t x, int32_t y);
// A click (slot 0x74): the spots' actions and a game's selection.
void mp_lobby_on_left_click(rc::Cpu& c, MpLobby self, int32_t x, int32_t y);
// The Host button (0x00481b30): the session hosted on the LAN, the run's
// result 2.
void mp_lobby_host(rc::Cpu& c, MpLobby self);
// The list filled (0x00481e30): the LAN's hosts of this version, filtered;
// then the lobby drawn and the time kept.
void mp_lobby_fill(rc::Cpu& c, MpLobby self);
// The Join button (0x00482110): the selected game joined, the run's result
// 2 where it connects.
void mp_lobby_join(rc::Cpu& c, MpLobby self);
// The pointer's move (slot 0x6c): the spot or game under it, with its
// tooltip and sound.
void mp_lobby_on_mouse_move(rc::Cpu& c, MpLobby self, int32_t x, int32_t y);
// The chat's line sent (0x00482920): taken from its field, which is
// emptied; GameSpy would send it.
void mp_lobby_send_chat(rc::Cpu& c, MpLobby self);
// A scroll bar moved (slot 0xe8): `bar` 0 the chat's, 1 the games'.
void mp_lobby_on_scroll(rc::Cpu& c, MpLobby self, int32_t bar, int32_t place);
// The wheel (slot 0x80): the list under the pointer scrolled by a row.
void mp_lobby_on_wheel(rc::Cpu& c, MpLobby self, int32_t delta, int32_t x, int32_t y);
// The nick asked again (0x00483310) of `kind` 0, the Nick button's (the
// other kinds are GameSpy's nick errors'): kept, spaces made '_', and in
// conquests.ini's Net Name.
void mp_lobby_change_nick(rc::Cpu& c, MpLobby self, int32_t kind, int32_t unused);
// The games sorted (0x00483500) by the column, a pass at a time until none
// swaps.
void mp_lobby_sort(rc::Cpu& c, MpLobby self);
// Whether a game is filtered out (0x00483730): of any filter on, the game
// fits none of its kinds. 1 where it is.
uint8_t mp_lobby_filtered(rc::Cpu& c, MpLobby self, by_value<MpGame> game);
// A button's press (slot 0xd4): the Direct IP button (0) joins an address;
// the exit button (4) leaves.
void mp_lobby_on_button(rc::Cpu& c, MpLobby self, int32_t id);

} // namespace ui
} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ui::mp_game_construct, mp_game_construct);
CIV3_NATIVE(thiscall, civ3::ui::mp_game_destruct, mp_game_destruct);
CIV3_NATIVE(cdecl, civ3::ui::mp_session_describe, mp_session_describe);
CIV3_NATIVE(cdecl, civ3::ui::mp_session_game_destroy, mp_session_game_destroy);
CIV3_NATIVE(thiscall, civ3::ui::mp_lobby_construct, mp_lobby_construct);
CIV3_NATIVE(thiscall, civ3::ui::mp_lobby_destruct, mp_lobby_destruct);
CIV3_NATIVE(thiscall, civ3::ui::mp_lobby_delete, mp_lobby_delete);
CIV3_NATIVE(thiscall, civ3::ui::mp_lobby_delete_from_surface, mp_lobby_delete_from_surface);
CIV3_NATIVE(cdecl, civ3::ui::mp_lobby_static_initialize, mp_lobby_static_initialize);
CIV3_NATIVE(cdecl, civ3::ui::mp_lobby_static_destroy, mp_lobby_static_destroy);
CIV3_NATIVE(thiscall, civ3::ui::mp_lobby_load_art, mp_lobby_load_art);
CIV3_NATIVE(thiscall, civ3::ui::mp_lobby_setup, mp_lobby_setup);
CIV3_NATIVE(thiscall, civ3::ui::mp_lobby_connect_gamespy, mp_lobby_connect_gamespy);
CIV3_NATIVE(thiscall, civ3::ui::mp_lobby_run, mp_lobby_run);
CIV3_NATIVE(thiscall, civ3::ui::mp_lobby_poll, mp_lobby_poll);
CIV3_NATIVE(thiscall, civ3::ui::mp_lobby_draw, mp_lobby_draw);
CIV3_NATIVE(thiscall, civ3::ui::mp_lobby_draw_texts, mp_lobby_draw_texts);
CIV3_NATIVE(thiscall, civ3::ui::mp_lobby_draw_chat, mp_lobby_draw_chat);
CIV3_NATIVE(thiscall, civ3::ui::mp_lobby_draw_games, mp_lobby_draw_games);
CIV3_NATIVE(thiscall, civ3::ui::mp_lobby_draw_game, mp_lobby_draw_game);
CIV3_NATIVE(thiscall, civ3::ui::mp_lobby_on_key, mp_lobby_on_key);
CIV3_NATIVE(thiscall, civ3::ui::mp_lobby_on_double_click, mp_lobby_on_double_click);
CIV3_NATIVE(thiscall, civ3::ui::mp_lobby_on_left_click, mp_lobby_on_left_click);
CIV3_NATIVE(thiscall, civ3::ui::mp_lobby_host, mp_lobby_host);
CIV3_NATIVE(thiscall, civ3::ui::mp_lobby_fill, mp_lobby_fill);
CIV3_NATIVE(thiscall, civ3::ui::mp_lobby_join, mp_lobby_join);
CIV3_NATIVE(thiscall, civ3::ui::mp_lobby_on_mouse_move, mp_lobby_on_mouse_move);
CIV3_NATIVE(thiscall, civ3::ui::mp_lobby_send_chat, mp_lobby_send_chat);
CIV3_NATIVE(thiscall, civ3::ui::mp_lobby_on_scroll, mp_lobby_on_scroll);
CIV3_NATIVE(thiscall, civ3::ui::mp_lobby_on_wheel, mp_lobby_on_wheel);
CIV3_NATIVE(thiscall, civ3::ui::mp_lobby_change_nick, mp_lobby_change_nick);
CIV3_NATIVE(thiscall, civ3::ui::mp_lobby_sort, mp_lobby_sort);
CIV3_NATIVE(thiscall, civ3::ui::mp_lobby_filtered, mp_lobby_filtered);
CIV3_NATIVE(thiscall, civ3::ui::mp_lobby_on_button, mp_lobby_on_button);
