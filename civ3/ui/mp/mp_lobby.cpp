// The network game's lobby (civ3/include/civ3/ui/mp_lobby.h): its object's
// making and end, its set-up and run, its input and its list of games. Its
// drawing is civ3/ui/mp_lobby_draw.cpp's.

#include "platform/lifetime.h"
#include "civ3/net/state.h"
#include "civ3/engine/state.h"
#include "civ3/engine/drawing.h"
#include "civ3/libs/gamespy.h"
#include "civ3/net/layer_globals.h"
#include "civ3/ui/ui_styles.h"
#include "civ3/crt/host.h"
#include "civ3/engine/text.h"
#include "civ3/engine/window.h"
#include "civ3/game/audio.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/ui/edit_field.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/timer.h"
#include "civ3/guest/code.h"
#include "civ3/engine/files.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/frame.h"
#include "civ3/source_literals.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/source_literals.h"
#include "civ3/raw.h"
#include "civ3/text.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_direct_ip_connect, "DIRECT_IP_CONNECT");
CIV3_STRING(str_direct_ip_key, "DirectIP");
CIV3_STRING(str_gamespy_connect_failed_log, "***Error:  Connect failed.\n");
CIV3_STRING(str_gamespy_key, "h4D8Wc");
CIV3_STRING(str_gamespy_no_peer, "***Error: GameSpy Peer Object not intializing correctly.\n");
CIV3_STRING(str_gamespy_no_title, "***Error:  GameSpy did not set the room title correctly\n");
CIV3_STRING(str_gamespy_title, "civ3con");
CIV3_STRING(str_gamespy_win_failed, "GAMESPY_WIN_FAILED");
CIV3_STRING(str_lobby_background, "art\\Multiplayer\\x_lobby background.pcx");
CIV3_STRING(str_lobby_bar, "art\\Multiplayer\\x_lobbybar.pcx");
CIV3_STRING(str_mp_choose_nick, "MP_CHOOSE_NICK");
CIV3_STRING(str_mp_new_nick, "MP_NEW_NICK");
CIV3_STRING(str_mp_new_nick_bad_chars, "MP_NEW_NICK_BAD_CHARS");
CIV3_STRING(str_mp_new_nick_in_use, "MP_NEW_NICK_IN_USE");
CIV3_STRING(str_password, "Password");

} // namespace source_literals
} // namespace

#include "platform/process.h"
#include "civ3/net/layer.h"
#include "platform/timer.h"
#include "civ3/ui/mp_lobby.h"
#include "civ3/ui/text_spill.h"

#include <algorithm>
#include <cstring>

#include "civ3/crt/runtime.h"
#include "civ3/engine/snippets.h"
#include "civ3/game/labels.h"
#include "civ3/game/paths.h"
#include "civ3/game/prefs.h"
#include "civ3/game/scenario.h"
#include "civ3/net/mp_connect.h"
#include "civ3/net/mp_player.h"
#include "civ3/net/mp_setup.h"
#include "civ3/engine/pcx.h"
#include "civ3/ui/front_end.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/gamespy_connecting.h"
#include "civ3/ui/mp_filters.h"
#include "civ3/ui/mp_joining.h"
#include "civ3/ui/popup.h"
#include "civ3/net/setup_resets.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

namespace civ3::ui {

namespace {

CIV3_GLOBAL(gamespy_connected, gamespy_connected, uint32_t);
CIV3_GLOBAL(mp_lobby_hosting, mp_lobby_hosting, uint8_t);
CIV3_GLOBAL(mp_lobby_host_pending, mp_lobby_host_pending, uint8_t);
CIV3_GLOBAL(mp_session_game_made, mp_session_game_made, uint8_t);
CIV3_GLOBAL(the_mp_session_game, mp_session_game, MpGame);

void append(gaddr<char> to, gaddr<const char> text) {
	cstr::append(chars(to), cstr::view(chars(text)));
}
template <size_t N> void append(FixedString<N>& to, gaddr<const char> text) { to.append(cstr::view(chars(text))); }

bool empty(gaddr<const char> text) { return chars(text)[0] == 0; }

// A name copied into the nick as the original's strcpy: a longer one (the
// Net Name reads up to 0xff bytes) runs on into the lobby's numbers after
// it, as their bytes, as far as its last padding; past that are the Direct
// IP button's sprites, whose vtables and pointers no text can make, so the
// game ends there.
void set_nick(civ3::MpLobby self, std::string_view name) {
	civ3::ui::TextSpill spill(name);
	spill.into(self.nick()).into(self.selected()).into(self.hovered()).into(self.chat_first()).into(self.chat_last());
	spill.into(self.chat_scrolled()).into(self.games_scrolled()).into(self.games_count()).into(self.tip_shown());
	spill.into(self.refreshed_at()).into(self.sort_column()).into(self.result()).into(self.gamespy_tried());
	// pad_141812 (1 byte at 0x141812) and pad_141816 (2 bytes at 0x141816):
	// nothing reads them, so their bytes are passed over.
	spill.into(self.refreshing()).skip(sizeof(civ3::MpLobby::Layout::pad_141812)).into(self.ascending()).into(self.password());
	spill.into(self.chat_overflowed()).skip(sizeof(civ3::MpLobby::Layout::pad_141816));
	spill.end("MpLobby::pad_141816");
}

} // namespace

void mp_session_address_copy(std::string_view text) {
	const civ3::mp_setup::MpSetup setup = civ3::mp_setup::the_mp_setup();
	civ3::ui::TextSpill spill(text);
	spill.into(setup.session_address()).into(setup.difficulty()).into(setup.turn_limit()).into(setup.victory_points());
	spill.into(setup.time_limit()).into(setup.ai_patrol()).into(setup.version_major()).into(setup.version_minor());
	// pad1 (0x359, 3 bytes): nothing reads it.
	spill.into(setup.version_letter()).skip(sizeof(civ3::mp_setup::MpSetup::Layout::pad1));
	spill.end("MpSetup::pad1");
}

namespace {

// The nick's spaces made '_', each character's up to its length, which the
// originals measure again after each (0x0047efc1 to 0x0047efed, 0x004833b4
// to 0x004833d6).
void underscore_spaces(gaddr<char> nick) {
	char* const s = chars(nick);
	for (uint32_t k = 0; k < static_cast<uint32_t>(std::strlen(s)); ++k)
		if (s[static_cast<int32_t>(k)] == ' ') s[static_cast<int32_t>(k)] = '_';
}

// A popup's text from script.txt's entry `key` (its slot 0x170), and the
// popup shown.
int32_t show_popup(Popup popup, gaddr<const char> key, int32_t a, gaddr<const char> b, uint32_t flags) {
	popup.read_script(civ3::script_path().ptr(), key, a, b, flags, gaddr<Window>(nullptr));
	return popup_show(popup, 0, 0);
}

// The game's popup form's, likewise.
int32_t show_game_popup(gaddr<const char> key, int32_t a, gaddr<const char> b, uint32_t flags) {
	return show_popup(Popup(get_popup_form()), key, a, b, flags);
}

// A game of the lobby's lists reset, as its constructor and destructor and
// the lobby's set-up and fill (inlined) reset it.
void reset_game(MpGame g) {
	g.name()[0] = 0;
	g.turns() = -1;
	g.rules() = -1;
	g.state() = -1;
	g.players() = -1;
	g.most_players() = 8;
	g.ping() = -1;
}

// lstrcpynA's: at most n - 1 bytes, and a NUL after them.
void copy_line(MpGame to, gaddr<const char> from, uint32_t n) {
	char* const out = to.name().data();
	const char* const in = chars(from);
	uint32_t k = 0;
	for (; k + 1 < n; ++k) {
		const char b = in[static_cast<int32_t>(k)];
		if (!b) break;
		out[static_cast<int32_t>(k)] = b;
	}
	out[static_cast<int32_t>(k)] = 0;
}

void end(MpLobby self) {
	self.as<::civ3::Window>().close();
	self.as<::civ3::Window>().end_modal();
}

// GameSpy's peer shut down where the dropped SDK says it is connected, which
// it never is (civ3/libs/gamespy.cpp); the lobby then tries it again on its
// next run.
void shut_down_connected_peer(MpLobby self) {
	const uint32_t peer = ::civ3::gamespy_peer().get();
	if (peer && civ3::gamespy::peer_is_connected(peer)) {
		civ3::gamespy::peer_shutdown(peer);
		self.gamespy_tried() = 0;
		::civ3::gamespy_peer() = 0;
	}
}

// The index of the game in the row at `y` of the list: its row and the rows
// scrolled past, each a game shown, the empty slots between them skipped,
// up to the list's last slot but one (0x00481a3d to 0x00481ab8, as
// 0x004814ec and 0x004826ad).
int32_t game_at(MpLobby self, int32_t y) {
	int32_t rows = (y - MpLobby::rows_top) / MpLobby::row_height + self.games_scrolled();
	uint32_t k = 0;
	for (; k < MpLobby::games_max - 1; ++k) {
		if (rows <= 0) break;
		if (!empty(self.games()[k].name().ptr())) --rows;
	}
	return static_cast<int32_t>(k);
}

bool in_list(int32_t x, int32_t y) { return x > 0xec && x < 0x3c2 && y > 0x84 && y < 0x232; }

bool in(UiRect r, int32_t x, int32_t y) { return x >= r.left() && x <= r.right() && y <= r.bottom() && y >= r.top(); }

} // namespace

MpGame mp_game_construct(MpGame self) {
	reset_game(self);
	return self;
}

void mp_game_destruct(MpGame self) { reset_game(self); }

void mp_session_describe() {
	const MpGame game = the_mp_session_game();
	const uint8_t made = mp_session_game_made().get();
	if (!(made & 1)) {
		mp_session_game_made() = made | 1;
		mp_game_destruct(game);
		platform::lifetime::on_exit(&civ3::ui::mp_session_game_destroy);
	}
	copy_line(game, ::civ3::mp_setup::the_mp_setup().session_address().ptr(), sizeof(MpGameLayout::name));
	const mp_setup::MpSetup setup = mp_setup::the_mp_setup();
	game.turns() = setup.game_type();
	game.rules() = setup.game_rules();
	// The slots open to a player: the machines' records that nobody plays
	// or that a machine of the session does (0x0048f9bd).
	int32_t open = 0;
	for (uint32_t k = 1; k <= mp_player::machines; ++k) {
		const int32_t kind = mp_player::record(k).kind();
		if (kind == mp_player::remote || kind == mp_player::open) ++open;
	}
	game.most_players() = open;
	game.players() = std::max(1, setup.machine_count().get());
	game.state() = 0;
	game.version_major() = setup.version_major();
	game.version_minor() = setup.version_minor();
	game.version_letter() = setup.version_letter();
	civ3::net::set_search_reply(game.ptr(), static_cast<uint32_t>(MpGame::size));
}

void mp_session_game_destroy() {
	const MpGame game = the_mp_session_game();
	game.name()[0] = 0;
	game.turns() = -1;
	game.rules() = -1;
	game.state() = -1;
	game.players() = -1;
	game.most_players() = 8;
	game.ping() = -1;
}

MpLobby mp_lobby_construct(MpLobby self) {
	civ3::engine::form_construct(self.as<civ3::Form>());
	button_construct(self.exit_button());
	for (const Sprite s : {self.background(), self.bar(), self.arrow_descending(), self.arrow_ascending()})
		civ3::engine::sprite_construct(s);
	crt::eh_vector_constructor_iterator(self.small_boxes()[0].ptr(), Sprite::size, 3, ::civ3::code_of<&::civ3::engine::sprite_construct>(), ::civ3::code_of<&::civ3::engine::sprite_destruct>());
	civ3::engine::sprite_construct(self.wide_box());
	for (const MpGame list : {self.rooms()[0], self.games()[0]})
		crt::eh_vector_constructor_iterator(list.ptr(), MpGame::size, MpLobby::games_max, ::civ3::code_of<&::civ3::ui::mp_game_construct>(), ::civ3::code_of<&::civ3::ui::mp_game_destruct>());
	civ3::ui::text_field_construct(self.chat_text());
	civ3::ui::scroll_bar_construct(self.chat_bar());
	civ3::ui::scroll_bar_construct(self.games_bar());
	self.ping_filter() = 2;
	self.player_filters() = 0;
	self.type_filters() = 0;
	self.rules_filters() = 0;
	self.state_filters() = 0;
	crt::eh_vector_constructor_iterator(self.direct_ip_sprites()[0].ptr(), Sprite::size, 3, ::civ3::code_of<&::civ3::engine::sprite_construct>(), ::civ3::code_of<&::civ3::engine::sprite_destruct>());
	button_construct(self.direct_ip_button());
	self.form().window().vtable() = CIV3_VTABLE(mp_lobby_vtable);
	self.form().surface().vtable() = CIV3_VTABLE(mp_lobby_surface_vtable);
	self.gamespy_tried() = 0;
	return self;
}

namespace {

// A scroll bar's destructor as the lobby's inlines it: its vtables, its
// reset, its buttons (the second's members' and base's, the first's own
// destructor) and its form.
void destruct_scroll_bar(ScrollBar bar) {
	bar.form().window().vtable() = CIV3_VTABLE(scroll_bar_vtable);
	bar.form().surface().vtable() = CIV3_VTABLE(scroll_bar_part_vtable);
	civ3::ui::scroll_bar_reset(bar);
	button_destruct(bar.last());
	civ3::ui::button_destruct(bar.first());
	civ3::engine::form_destruct(bar.as<civ3::Form>());
}

} // namespace

void mp_lobby_destruct(MpLobby self) {
	self.form().window().vtable() = CIV3_VTABLE(mp_lobby_vtable);
	self.form().surface().vtable() = CIV3_VTABLE(mp_lobby_surface_vtable);
	button_destruct(self.direct_ip_button());
	crt::eh_vector_destructor_iterator(self.direct_ip_sprites()[0].ptr(), Sprite::size, 3, ::civ3::code_of<&::civ3::engine::sprite_destruct>());
	self.ping_filter() = 2;
	self.player_filters() = 0;
	self.type_filters() = 0;
	self.rules_filters() = 0;
	self.state_filters() = 0;
	destruct_scroll_bar(self.games_bar());
	destruct_scroll_bar(self.chat_bar());
	// The chat's field, inlined: its vtables, its text, its caret's timer, its
	// scroll bar and its form.
	const TextField field = self.chat_text();
	const Form form = field.as<Form>();
	form.window().vtable() = CIV3_VTABLE(edit_field_vtable);
	form.surface().vtable() = CIV3_VTABLE(edit_field_surface_vtable);
	civ3::ui::text_field_destroy(field);
	civ3::engine::timer_destruct(field.blink_timer());
	civ3::ui::scroll_bar_destruct(field.scroll_bar());
	civ3::engine::form_destruct(field.as<civ3::Form>());
	for (const MpGame list : {self.games()[0], self.rooms()[0]})
		crt::eh_vector_destructor_iterator(list.ptr(), MpGame::size, MpLobby::games_max, ::civ3::code_of<&::civ3::ui::mp_game_destruct>());
	// The sprites' destructors, inlined: each one's vtable, then its release.
	const auto release = [&](Sprite s) {
		s.vtable() = CIV3_VTABLE(sprite_vtable);
		civ3::engine::sprite_release(s);
	};
	release(self.wide_box());
	crt::eh_vector_destructor_iterator(self.small_boxes()[0].ptr(), Sprite::size, 3, ::civ3::code_of<&::civ3::engine::sprite_destruct>());
	release(self.arrow_ascending());
	release(self.arrow_descending());
	release(self.bar());
	release(self.background());
	button_destruct(self.exit_button());
	civ3::engine::form_destruct(self.as<civ3::Form>());
}

MpLobby mp_lobby_delete(MpLobby self, int32_t flags) {
	mp_lobby_destruct(self);
	if (flags & 1) crt::operator_delete(self.ptr());
	return self;
}

MpLobby mp_lobby_delete_from_surface(Surface surface, int32_t flags) {
	return mp_lobby_delete(Form::from_surface(surface).as<MpLobby>(), flags);
}

int32_t mp_lobby_static_initialize() {
	mp_lobby_construct(::civ3::the_mp_lobby());
	return platform::lifetime::on_exit(&civ3::ui::mp_lobby_static_destroy);
}

void mp_lobby_static_destroy() { mp_lobby_destruct(::civ3::the_mp_lobby()); }

void mp_lobby_load_art(MpLobby self) {
	// The surface the pictures are read into, where the original's frame has
	// it; the calls go below it.
	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	civ3::engine::surface_construct(surface);
	const auto read = [&](gaddr<const char> path) {
		const gaddr<char> file =
		    paths::scenario_resolve(civ3::the_scenario(), gaddr<const char>(path), true);
		civ3::engine::pcx_read(surface, file, civ3::Palette::none(), 0, 0x100, 2);
	};
	// A picture whole: its jgl surface's height and width (slots 0xdc and
	// 0xd8), none without one.
	const auto whole = [&](Sprite s) {
		const engine::WindowSurface jgl = surface.jgl_surface()->as<engine::WindowSurface>();
		uint32_t height = 0, width = 0;
		if (jgl) {
			height = jgl.height();
			const engine::WindowSurface again = surface.jgl_surface()->as<engine::WindowSurface>();
			width = again ? again.width() : 0;
		}
		civ3::engine::sprite_from_surface(s, surface, 0, 0, static_cast<int32_t>(width), static_cast<int32_t>(height), 1, 1);
		civ3::engine::surface_release(surface);
	};
	read(::source_literals::str_lobby_background.ptr());
	whole(self.background());
	read(::source_literals::str_lobby_bar.ptr());
	whole(self.bar());
	read(::civ3::source_literals::str_lobby_buttons.ptr());
	for (uint32_t k = 0; k < 3; ++k)
		civ3::engine::sprite_from_surface(self.small_boxes()[k], surface, 0, static_cast<int32_t>(0x10 * k), 0x2b, 0x10, 1, 1);
	civ3::engine::sprite_from_surface(self.arrow_ascending(), surface, 0, 0x3d, 0x1d, 0x18, 1, 1);
	civ3::engine::sprite_from_surface(self.arrow_descending(), surface, 0x1d, 0x3d, 0x1d, 0x18, 1, 1);
	civ3::engine::sprite_from_surface(self.wide_box(), surface, 0, 0xa6, 0x36, 0x10, 1, 1);
	civ3::engine::surface_release(surface);
	civ3::engine::surface_destruct(surface);
}

void mp_lobby_setup(MpLobby self) {
	// The surface the Direct IP button's images are cut from, where the
	// original's frame has it; the calls go below it.
	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	const int32_t sw = civ3::the_scenario().screen_width(), sh = civ3::the_scenario().screen_height();
	civ3::engine::window_create(self.as<civ3::Form>(), (sw - 0x400) / 2, (sh - 0x300) / 2, 0x400, 0x300, nullptr, 0x20, civ3::the_main_screen().as<civ3::Window>(), civ3::Window::none(), civ3::engine::WindowFrameMetrics::none());
	for (uint32_t k = 0; k < MpLobby::games_max; ++k) {
		reset_game(self.rooms()[k]);
		reset_game(self.games()[k]);
		self.games_count() = 0;
	}
	self.nick()[0] = 0;
	for (uint32_t k = 0; k < MpLobby::chat_ring; ++k) {
		self.chat()[k][0] = 0;
		self.chat_lines()[k] = -1;
	}
	self.chat_first() = 0;
	self.chat_last() = 0;
	self.chat_scrolled() = 0;
	self.games_scrolled() = 0;
	self.games_count() = 0;
	self.refreshed_at() = platform::timer::milliseconds();
	self.tip_shown() = -1;
	self.location() = prefs::read_int(::civ3::source_literals::str_location.ptr().as<const char>(), 1, 0);
	self.sort_column() = MpLobby::by_ping;
	self.chat_overflowed() = 0;
	self.ascending() = 1;
	// The chat's field, its colours by the display's format, which jgl's
	// IsRGB565 says is never 565 (civ3/engine/pcx.h, jgl_object): RGB555's.
	const TextField field = self.chat_text();
	civ3::ui::text_field_create(field, 0x2c, 0x2d6, 0x376, 0x18, self.as<civ3::Window>(), 0);
	text_field_set_text(field, ::civ3::source_literals::str_none.ptr().as<int8_t>());
	civ3::ui::text_field_set_limit(field, 0x104);
	field.background() = static_cast<int32_t>(0x80007fdbu);
	civ3::engine::surface_set_style0(field.form().surface(), 0x80000000, static_cast<uint32_t>(-1), 2, 2);
	field.frame_dark() = static_cast<int32_t>(0x800056b2u);
	field.frame_light() = static_cast<int32_t>(0x800056b2u);
	field.selected_text() = static_cast<int32_t>(0x80000000u);
	field.selected_background() = static_cast<int32_t>(0x80005b36u);
	field.as<::civ3::Window>().set_focus(1);
	field.padding() = 4;
	const Surface font_surface = field.form().surface();
	const DrawingFont main_font = civ3::ui::font_get(0x10, 0);
	engine::surface_set_font(font_surface, main_font, DrawingFont::none(), DrawingFont::none(), DrawingFont::none());
	field.as<::civ3::Window>().open(0);
	field.as<::civ3::Window>().refresh();
	civ3::ui::scroll_bar_create(self.chat_bar(), 0x3d9, 0x25c, 0x18, 0x60, self.as<Window>().ptr(), 0, 0);
	self.chat_bar().as<::civ3::Window>().close();
	civ3::ui::scroll_bar_create(self.games_bar(), 0x3d9, 0x7c, 0x18, 0x1ba, self.as<Window>().ptr(), 1, 0);
	self.games_bar().as<::civ3::Window>().close();
	self.result() = 0;
	self.refreshing() = 0;
	// The spots' places (MpLobby::Spot): left, top, right, bottom.
	static constexpr int32_t spots[14][4] = {
	    {0x19, 0x90, 0xcd, 0xa8},   {0x19, 0xb1, 0xcd, 0xc9},   {0x19, 0xd2, 0xcd, 0xea},
	    {0x19, 0xf3, 0xcd, 0x10b},  {0x19, 0x114, 0xcd, 0x12c}, {0x19, 0x135, 0xcd, 0x14d},
	    {0xe4, 0x5a, 0x1a3, 0x72},  {0x1aa, 0x5a, 0x232, 0x72}, {0x239, 0x5a, 0x2c1, 0x72},
	    {0x2c7, 0x5a, 0x31f, 0x72}, {0x327, 0x5a, 0x37e, 0x72}, {0x385, 0x5a, 0x3c9, 0x72},
	    {0x19, 0x5a, 0xcd, 0x72},   {0x1a, 0x48, 0x2a, 0x58}};
	for (uint32_t k = 0; k < 14; ++k) {
		const UiRect r = self.spots()[k];
		r.left() = spots[k][0];
		r.top() = spots[k][1];
		r.right() = spots[k][2];
		r.bottom() = spots[k][3];
	}
	self.tip_rect().left() = 0;
	self.tip_rect().top() = 0;
	self.tip_rect().right() = 0;
	self.tip_rect().bottom() = 0;
	self.tip()[0] = 0;
	self.hovered() = -1;
	self.selected() = -1;
	const auto filter = [&](gaddr<const char> key, int32_t fallback) {
		return prefs::read_int(gaddr<const char>(key), fallback, 0);
	};
	self.type_filters() = static_cast<uint32_t>(filter(::civ3::source_literals::str_type_filters.ptr(), 0));
	self.player_filters() = static_cast<uint32_t>(filter(::civ3::source_literals::str_player_filters.ptr(), 0));
	self.rules_filters() = static_cast<uint32_t>(filter(::civ3::source_literals::str_rules_filters.ptr(), 0));
	self.state_filters() = static_cast<uint32_t>(filter(::civ3::source_literals::str_state_filters.ptr(), 0));
	self.ping_filter() = filter(::civ3::source_literals::str_ping_filters.ptr(), 2);
	mp_lobby_hosting() = 0;
	self.password() = filter(::source_literals::str_password.ptr(), 0) != 0;
	// The exit button (4), its images the advisors' close's, its tooltip
	// "Exit".
	const Button exit = self.exit_button();
	button_create(exit, nullptr, 4, 0x3b8, 0x2ce, 0x48, 0x30, self.ptr(), 0u);
	for (uint32_t k = 0; k < 3; ++k) exit.images()[k] = advisor_close_sprites()[k];
	civ3::temp_str()[0] = 0;
	append(civ3::temp_str(), civ3::labels::get(labels::exit_word));
	button_set_tooltip(exit, civ3::temp_str().ptr().as<const char>());
	exit.unknown_630() = 0;
	exit.as<::civ3::Window>().close();
	// The Direct IP button (0), its images from the Civilopedia's
	// description box.
	civ3::engine::surface_construct(surface);
	const gaddr<char> boxes = paths::scenario_resolve(civ3::the_scenario(), ::civ3::source_literals::str_civilopedia_description_box.ptr().as<const char>(), true);
	civ3::engine::pcx_read(surface, boxes, civ3::Palette::none(), 0, 0x100, 1);
	for (uint32_t k = 0; k < 3; ++k)
		civ3::engine::sprite_copy_surface(self.direct_ip_sprites()[k], surface, static_cast<int32_t>(1 + 0x67 * k), 1, 0x66, 0x11, 1, 1);
	civ3::engine::surface_release(surface);
	const Sprite image = self.direct_ip_sprites()[0];
	const Button direct_ip = self.direct_ip_button();
	button_create(direct_ip, gaddr<const char>(civ3::labels::get(labels::direct_ip)), 0, 0x44, 0x1fa, image.width().get(), image.height().get(), self.ptr(), 0u);
	for (uint32_t k = 0; k < 3; ++k) direct_ip.images()[k] = self.direct_ip_sprites()[k];
	const Surface direct_ip_surface = direct_ip.control().form().surface();
	const DrawingFont direct_ip_font = civ3::ui::font_get(0xe, 0);
	engine::surface_set_font(direct_ip_surface, direct_ip_font, DrawingFont::none(), DrawingFont::none(), DrawingFont::none());
	direct_ip.as<::civ3::Window>().refresh();
	direct_ip.as<::civ3::Window>().close();
	direct_ip.as<::civ3::Window>().open(0);
	civ3::engine::surface_destruct(surface);
}

void mp_lobby_connect_gamespy(MpLobby self) {
	// The peer's callbacks (PEERCallbacks) and the title's two arrays of
	// options are passed on from the frame, where the original has them;
	// the default nick is a line of it too. The dropped SDK reads none of
	// the callbacks, which are left out with GameSpy's rooms and chat.

	civ3::storage_t<uint32_t[0x19]> callbacks_storage{};
	const Array<Field<uint32_t>, 0x19> callbacks = civ3::local_view<uint32_t[0x19]>(callbacks_storage);
	civ3::FixedString<0x104> default_nick{};
	const gaddr<char> nick_default = default_nick.ptr();
	civ3::storage_t<uint32_t[3]> title_b_storage{};
	civ3::storage_t<uint32_t[3]> title_a_storage{};
	const Array<Field<uint32_t>, 3> title_a = civ3::local_view<uint32_t[3]>(title_a_storage), title_b = civ3::local_view<uint32_t[3]>(title_b_storage);
	for (uint32_t k = 0; k < callbacks.count; ++k) callbacks[k] = 0;
	const uint32_t peer = civ3::gamespy::peer_initialize(callbacks.ptr());
	::civ3::gamespy_peer() = peer;
	if (!peer) {
		self.location() = 0;
		platform::process::debug_output(civ3::host_text(::source_literals::str_gamespy_no_peer.ptr()));
		return;
	}
	default_nick[0] = 0;
	append(nick_default, civ3::labels::get(labels::player_word));
	// The nick from the reader's buffer (0x0047eeea), not its result.
	prefs::read_string(::civ3::source_literals::str_net_name.ptr().as<const char>(), gaddr<const char>(nick_default), 0);
	const gaddr<char> nick = self.nick().ptr();
	chars(nick)[0] = 0;
	set_nick(self, cstr::view(chars(civ3::prefs_value())));
	// A nick asked for where conquests.ini has none, until one is given.
	if (cstr::view(chars(nick)) == default_nick.view()) {
		do {
			snippet_state::entered_text()[0][0] = 0;
			show_game_popup(::source_literals::str_mp_choose_nick.ptr(), 0x16, nick_default, 4);
			set_nick(self, snippet_state::entered_text()[0].view());
		} while (empty(nick));
	}
	underscore_spaces(nick);
	prefs::write_string(::civ3::source_literals::str_net_name.ptr().as<const char>(), gaddr<const char>(nick));
	prefs::write_setup();
	for (uint32_t k = 0; k < 3; ++k) {
		title_b[k] = k == 0 ? 0 : 1;
		title_a[k] = k == 2 ? 1 : 0;
	}
	const uint32_t current = ::civ3::gamespy_peer().get();
	if (!current) return;
	const uint32_t titled = civ3::gamespy::peer_set_title(current, ::source_literals::str_gamespy_title.ptr(), ::source_literals::str_gamespy_key.ptr(), ::source_literals::str_gamespy_title.ptr(), ::source_literals::str_gamespy_key.ptr(), 0x1e, title_b.ptr(), title_a.ptr());
	if (!titled) {
		platform::process::debug_output(civ3::host_text(::source_literals::str_gamespy_no_title.ptr()));
		civ3::gamespy::peer_shutdown(::civ3::gamespy_peer().get());
		self.gamespy_tried() = 0;
		::civ3::gamespy_peer() = 0;
		return;
	}
	const uint8_t connected =
	    gamespy_connecting_run(::civ3::the_gamespy_connecting(), gaddr<const char>(nick));
	gamespy_connected() = connected != 0;
	if (connected) {
		// GameSpy's title room joined and its password asked after
		// (0x0047f108 on): the dropped SDK's connect always fails
		// (civ3/libs/gamespy.cpp), so the run never gets here.
		return;
	}
	show_game_popup(::source_literals::str_gamespy_win_failed.ptr(), -1, 0, 0);
	platform::process::debug_output(civ3::host_text(::source_literals::str_gamespy_connect_failed_log.ptr()));
	civ3::gamespy::peer_shutdown(::civ3::gamespy_peer().get());
	self.gamespy_tried() = 0;
	self.location() = 0;
	::civ3::gamespy_peer() = 0;
}

int32_t mp_lobby_run(MpLobby self) {
	mp_lobby_load_art(self);
	mp_lobby_setup(self);
	const gaddr<char> net_name =
	    prefs::read_string(::civ3::source_literals::str_net_name.ptr().as<const char>(), ::civ3::source_literals::str_none.ptr().as<const char>(), 0);
	set_nick(self, cstr::view(chars(net_name)));
	if (!self.gamespy_tried()) {
		mp_lobby_connect_gamespy(self);
		self.gamespy_tried() = 1;
	}
	mp_setup::the_mp_setup().game_rules() = 0;
	mp_lobby_fill(self);
	if (civ3::quit_game().get()) return 0;
	window_open(self.as<Window>(), 0u);
	self.as<::civ3::Window>().open(0);
	self.exit_button().as<::civ3::Window>().open(0);
	civ3::ui::close_popups(false);
	self.as<::civ3::Window>().run(0, 0, 0);
	civ3::engine::sprite_release(self.background());
	return self.result();
}

int32_t mp_lobby_poll(MpLobby self) {
	civ3::engine::surface_reset_links(self.form().surface());
	if (self.chat_overflowed()) {
		self.chat_overflowed() = 0;
		self.as<::civ3::Window>().refresh();
	}
	if (const uint32_t peer = ::civ3::gamespy_peer().get())
		if (civ3::gamespy::peer_is_connected(peer)) civ3::gamespy::peer_think(peer);
	if (platform::timer::milliseconds() - self.refreshed_at() > MpLobby::refresh_ms && self.location() == 0)
		mp_lobby_fill(self);
	return 1;
}

int32_t mp_lobby_on_key(MpLobby self, int32_t unused, int32_t key) {
	(void)unused;
	if (key == 0xd) {
		mp_lobby_send_chat(self);
	} else if (key == 0x1b) {
		end(self);
		shut_down_connected_peer(self);
		self.gamespy_tried() = 0;
	}
	return 1;
}

void mp_lobby_on_double_click(MpLobby self, int32_t x, int32_t y) {
	if (!in_list(x, y)) return;
	const int32_t game = game_at(self, y);
	self.selected() = game;
	if (game > -1 && !empty(self.games()[game].name().ptr())) mp_lobby_join(self);
}

void mp_lobby_on_left_click(MpLobby self, int32_t x, int32_t y) {
	const auto spot = [&](int32_t k) { return in(self.spots()[k], x, y); };
	const auto click = [&] { civ3::game::play_sound_effect(0x1b); };
	if (spot(MpLobby::host)) {
		click();
		mp_lobby_host(self);
		return;
	}
	if (spot(MpLobby::refresh)) {
		click();
		mp_lobby_fill(self);
		self.as<::civ3::Window>().refresh();
		return;
	}
	if (spot(MpLobby::join)) {
		click();
		mp_lobby_join(self);
		return;
	}
	if (spot(MpLobby::location_button)) {
		// The Location switches only where GameSpy's peer is connected,
		// which it never is (civ3/libs/gamespy.cpp): otherwise it is the
		// LAN's, and the list is filled again.
		const uint32_t peer = ::civ3::gamespy_peer().get();
		if (peer && civ3::gamespy::peer_is_connected(peer)) {
			self.location() = self.location() == 0 ? 1 : 0;
			prefs::write_int(::civ3::source_literals::str_location.ptr().as<const char>(), static_cast<uint32_t>(self.location()), 0);
			click();
		} else {
			self.location() = 0;
			prefs::write_int(::civ3::source_literals::str_location.ptr().as<const char>(), 0u, 0);
		}
		mp_lobby_fill(self);
		self.as<::civ3::Window>().refresh();
		return;
	}
	if (spot(MpLobby::filters)) {
		click();
		mp_filters_run(::civ3::the_mp_filters());
		mp_lobby_fill(self);
		self.as<::civ3::Window>().refresh();
		return;
	}
	if (spot(MpLobby::nick_spot)) {
		mp_lobby_change_nick(self, 0, 0);
		self.as<::civ3::Window>().refresh();
		return;
	}
	// A column's heading sorts by it, again the other way where it already
	// does; a new column ascending but the name's.
	for (int32_t column = MpLobby::by_name; column <= MpLobby::by_ping; ++column) {
		if (!spot(MpLobby::sort_name + column)) continue;
		click();
		if (self.sort_column() == column) self.ascending() = self.ascending() == 0;
		else self.ascending() = 1;
		self.sort_column() = column;
		mp_lobby_sort(self);
		self.selected() = -1;
		self.as<::civ3::Window>().refresh();
		return;
	}
	if (spot(MpLobby::password_spot)) {
		civ3::game::play_sound_effect(0xd);
		self.password() = self.password() == 0;
		self.location() = 1;
		prefs::write_int(::source_literals::str_password.ptr().as<const char>(), static_cast<uint32_t>(self.password().get()), 0);
		return;
	}
	if (!in_list(x, y)) return;
	const int32_t was = self.selected();
	click();
	const int32_t game = game_at(self, y);
	self.selected() = game;
	if (empty(self.games()[game].name().ptr())) self.selected() = -1;
	if (self.selected() != was) self.as<::civ3::Window>().refresh();
}

void mp_lobby_host(MpLobby self) {
	// The player's and the session's names, made in the frame where the
	// original has them, as their addresses are passed on; the calls go
	// below them.
	civ3::FixedString<0x104> session{};
	civ3::FixedString<0x104> player{};
	civ3::FixedString<0x104> fallback{};
	const gaddr<Popup> popup = get_popup_form();
	session[0] = 0;
	player[0] = 0;
	fallback[0] = 0;
	fallback.append(cstr::view(chars(civ3::labels::get(labels::player_word))));
	prefs::read_string(::civ3::source_literals::str_net_name.ptr().as<const char>(), gaddr<const char>(fallback.ptr()), 0);
	player.assign(cstr::view(chars(civ3::prefs_value())));
	session.assign(player.view());
	civ3::temp_str()[0] = 0;
	append(civ3::temp_str(), civ3::labels::get(labels::s_game));
	session.append(civ3::temp_str().view());
	mp_session_address_copy(session.view());
	mp_session_describe();
	mp_lobby_hosting() = 1;
	snippet_state::entered_text()[0][0] = 0;
	mp_lobby_host_pending() = 1;
	if (self.location() == 0) {
		net::player_records_clear(the_mp_session());
		civ3::net::host_session(civ3::gaddr<const char>(player.ptr()), civ3::gaddr<const char>(session.ptr()));
		self.result() = 2;
	} else if (const uint32_t peer = ::civ3::gamespy_peer().get()) {
		// A room of GameSpy's hosted (0x00481cde on), only where the peer is
		// connected, which it never is (civ3/libs/gamespy.cpp).
		civ3::gamespy::peer_is_connected(peer);
	}
	(void)popup;
	self.as<::civ3::Window>().close();
	self.as<::civ3::Window>().end_modal();
}

void mp_lobby_fill(MpLobby self) {
	if (self.refreshing() && ::civ3::gamespy_peer().get() && self.location()) {
		// GameSpy's listing cancelled (0x00481e6d), only where the peer is
		// connected, which it never is (civ3/libs/gamespy.cpp).
		civ3::gamespy::peer_is_connected(::civ3::gamespy_peer().get());
	}
	for (uint32_t k = 0; k < MpLobby::games_max; ++k) {
		reset_game(self.rooms()[k]);
		reset_game(self.games()[k]);
		self.games_count() = 0;
	}
	if (self.location() == 0) {
		// The LAN's hosts, by their index in the network layer's list, each
		// of this version and not filtered out in its slot; the slots of the
		// rest, and all after the list's end, emptied.
		civ3::net::hosts_expire();
		bool more = true;
		for (uint32_t k = 0; k < MpLobby::games_max; ++k) {
			const MpGame slot = self.games()[k];
			gaddr<const void> host = nullptr;
			if (more) {
				host = civ3::net::host_reply(static_cast<int32_t>(k));
				more = static_cast<bool>(host);
			}
			const MpGame reported(host.as<MpGame>());
			if (host && reported.version_minor() == ::civ3::source_literals::version_minor.get() &&
			    reported.version_major() == ::civ3::source_literals::version_major.get() &&
			    !mp_lobby_filtered(the_mp_lobby(), by_value<MpGame>{reported})) {
				std::memmove(raw_bytes(slot.ptr()), raw_bytes(reported.ptr()), MpGame::size);
				slot.ping() = static_cast<int32_t>(civ3::net::host_round_trip(static_cast<int32_t>(k)));
				continue;
			}
			copy_line(slot, ::civ3::source_literals::str_none.ptr(), sizeof(MpGameLayout::name));
		}
		self.refreshing() = 0;
	} else if (const uint32_t peer = ::civ3::gamespy_peer().get()) {
		// GameSpy's rooms listed (0x00481fd2), only where the peer is
		// connected, which it never is (civ3/libs/gamespy.cpp).
		civ3::gamespy::peer_is_connected(peer);
	}
	self.as<::civ3::Window>().refresh();
	self.refreshed_at() = platform::timer::milliseconds();
	if (self.location()) self.refreshing() = self.refreshing() == 0;
}

void mp_lobby_join(MpLobby self) {
	// The player's name and the session's password, made in the frame where
	// the original has them, as their addresses are passed on; the calls go
	// below them.
	civ3::FixedString<0x104> player{};
	civ3::FixedString<0x104> fallback{};
	if (self.selected() == -1) return;
	get_popup_form();
	mp_lobby_hosting() = 0;
	const MpGame game = self.games()[self.selected()];
	if (empty(game.name().ptr())) return;
	player[0] = 0;
	fallback[0] = 0;
	fallback.append(cstr::view(chars(civ3::labels::get(labels::player_word))));
	prefs::read_string(::civ3::source_literals::str_net_name.ptr().as<const char>(), gaddr<const char>(fallback.ptr()), 0);
	player.assign(cstr::view(chars(civ3::prefs_value())));
	mp_session_address_copy(game.name().view());
	if (self.location() == 0) {
		const uint8_t joined = mp_joining_run_listed(::civ3::the_mp_joining(), gaddr<const char>(player.ptr()), self.selected());
		if (!joined) return;
		self.result() = 2;
		mp_lobby_host_pending() = 0;
	} else if (const uint32_t peer = ::civ3::gamespy_peer().get()) {
		// A room of GameSpy's joined (0x0048228c on), only where the peer is
		// connected, which it never is (civ3/libs/gamespy.cpp).
		if (civ3::gamespy::peer_is_connected(peer)) return;
	}
	self.as<::civ3::Window>().close();
	self.as<::civ3::Window>().end_modal();
}

void mp_lobby_send_chat(MpLobby self) {
	// The line, at most 0xb4 characters of the field's, copied into the
	// frame where the original has it, as its address would be passed on to
	// GameSpy's chat.
	civ3::FixedString<260> line{};
	const TextField field = self.chat_text();
	const gaddr<int8_t> text = field.text().get();
	if (empty(text.as<const char>())) return;
	const char* const from = chars(text.as<const char>());
	const uint32_t n = std::min<uint32_t>(static_cast<uint32_t>(std::strlen(from)), 0xb4);
	for (uint32_t k = 0; k < n; ++k) line[k] = from[k];
	line[std::min<uint32_t>(static_cast<uint32_t>(std::strlen(chars(field.text().get().as<const char>()))), 0xb4)] = 0;
	text_field_set_text(field, ::civ3::source_literals::str_none.ptr().as<int8_t>());
	// The line sent to the room (0x00482a09), only where GameSpy's peer is
	// connected, which it never is (civ3/libs/gamespy.cpp).
	if (const uint32_t peer = ::civ3::gamespy_peer().get()) civ3::gamespy::peer_is_connected(peer);
}

void mp_lobby_on_scroll(MpLobby self, int32_t bar, int32_t place) {
	if (bar == 0) {
		self.chat_scrolled() = place;
		scroll_bar_set_position(self.chat_bar(), place);
	} else if (bar == 1) {
		self.games_scrolled() = place;
		scroll_bar_set_position(self.games_bar(), place);
	}
	self.as<::civ3::Window>().refresh();
}

void mp_lobby_on_wheel(MpLobby self, int32_t delta, int32_t x, int32_t y) {
	if (x > 0xe && y > 0x256 && x < 0x3f8 && y < 0x2c2) {
		const int32_t at = self.chat_bar().position();
		if (delta > 0) {
			if (at > 0) self.scroll_dispatch(0, at - 1);
		} else {
			const int32_t lines = (self.chat_last() - self.chat_first() + 0x100) % 0x100;
			if (at < lines) self.scroll_dispatch(0, at + 1);
		}
		return;
	}
	if (x > 0xdc && y > 0x74 && x < 0x3f8 && y < 0x23c) {
		const int32_t at = self.games_bar().position();
		if (delta > 0) {
			if (at > 0) self.scroll_dispatch(1, at - 1);
		} else if (at < self.games_count() - MpLobby::rows) {
			self.scroll_dispatch(1, at + 1);
		}
	}
}

void mp_lobby_change_nick(MpLobby self, int32_t kind, int32_t unused) {
	civ3::FixedString<0x104> nick{};
	(void)unused;
	// The nick asked for is copied into the frame, where the original has
	// it, as its address is passed on; the calls go below it.
	const gaddr<Popup> popup = get_popup_form();
	// The kinds but 0 are GameSpy's nick errors' (0x00483490, 0x0053a580),
	// which the dropped SDK never reports.
	const gaddr<const char> key = kind == 0 ? ::source_literals::str_mp_new_nick.ptr()
	                     : kind == 1 ? ::source_literals::str_mp_new_nick_in_use.ptr()
	                                 : ::source_literals::str_mp_new_nick_bad_chars.ptr();
	do {
		nick[0] = 0;
		snippet_state::entered_text()[0][0] = 0;
		show_popup(Popup(popup), key, 0x14, self.nick().ptr(), 4);
		nick.assign(snippet_state::entered_text()[0].view());
	} while (nick.empty());
	underscore_spaces(nick.ptr());
	const uint32_t peer = ::civ3::gamespy_peer().get();
	if (kind == 0) {
		// GameSpy's nick changed (0x0048340e) only where its peer is
		// connected, which it never is (civ3/libs/gamespy.cpp).
		if (!peer || !civ3::gamespy::peer_is_connected(peer)) self.nick().assign(nick.view());
	}
	prefs::write_string(::civ3::source_literals::str_net_name.ptr().as<const char>(), gaddr<const char>(nick.ptr()));
}

void mp_lobby_sort(MpLobby self) {
	// The column's value of a game.
	const auto value = [&](MpGame g) -> int32_t {
		switch (self.sort_column()) {
		case MpLobby::by_turns: return g.turns();
		case MpLobby::by_rules: return g.rules();
		case MpLobby::by_state: return g.state();
		case MpLobby::by_players: return g.players();
		default: return g.ping();
		}
	};
	// From the list's last slot down, each with the slot after it, the last
	// with the 0x12c bytes after the list, the chat's field (0x00483528),
	// as the original does; both must hold a game.
	bool sorted;
	do {
		sorted = true;
		for (uint32_t k = MpLobby::games_max; k-- > 0;) {
			const MpGame a = self.games()[k], b = self.games()[k + 1];
			if (empty(b.name().ptr()) || empty(a.name().ptr())) continue;
			const int32_t column = self.sort_column();
			bool swap = false;
			if (column == MpLobby::by_name) {
				// The slot after the list is not a game, so its name is read to its first NUL wherever that is.
				const int r = cstr::view(chars(b.name().ptr())).compare(cstr::view(chars(a.name().ptr())));
				swap = self.ascending() ? r < 0 : r > 0;
			} else if (column >= MpLobby::by_turns && column <= MpLobby::by_ping) {
				const int32_t x = value(a), y = value(b);
				swap = self.ascending() ? y < x : x < y;
			}
			if (!swap) continue;
			sorted = false;
			const auto held = raw_span(a.ptr(), MpGame::size);
			std::swap_ranges(held.begin(), held.end(), raw_bytes(b.ptr()));
		}
	} while (!sorted);
}

uint8_t mp_lobby_filtered(MpLobby self, by_value<MpGame> in) {
		const MpGame game = in.in;
	// Of each filter that has a kind on: 1 where the game is of one of them,
	// 2 where of none. A game is filtered out where a filter is 2.
	const auto fits = [](uint8_t& v, bool match) {
		if (match) v = 1;
		else if (v != 1) v = 2;
	};
	uint8_t rules = 0, turns = 0, state = 0, ping = 0;
	int32_t players = 0;
	const uint32_t r = self.rules_filters();
	if (r & 1) rules = game.rules() != 0 ? 2 : 1;
	static constexpr int32_t rule_kinds[6] = {4, 5, 6, 7, 8, 1};
	for (uint32_t k = 0; k < 6; ++k)
		if (r & (2u << k)) fits(rules, game.rules() == rule_kinds[k]);
	const uint32_t t = self.type_filters();
	if (t & 1) turns = game.turns() != 2 ? 2 : 1;
	if (t & 2) fits(turns, game.turns() == 0);
	if (t & 4) fits(turns, game.turns() == 1);
	const uint32_t s = self.state_filters();
	if (s & 1) state = game.state() != 0 ? 2 : 1;
	if (s & 2) fits(state, game.state() == 2);
	if (s & 4) fits(state, game.state() == 1);
	if (self.ping_filter() == 0) ping = game.ping() > 199 ? 2 : 1;
	if (self.ping_filter() == 1) fits(ping, game.ping() < 400);
	if (self.player_filters() & 1) players = game.players() != 1 ? 1 : 2;
	if (self.player_filters() & 2) {
		if (game.players() != game.most_players()) players = 1;
		else if (players != 1) players = 2;
	}
	return rules < 2 && turns < 2 && state < 2 && ping < 2 && players < 2 ? 0 : 1;
}

void mp_lobby_on_button(MpLobby self, int32_t id) {
	civ3::FixedString<0x104> fallback{};
	civ3::FixedString<0x104> player{};
	if (id == 4) {
		self.as<::civ3::Window>().close();
		civ3::game::play_sound_effect(1);
		self.as<::civ3::Window>().end_modal();
		if (const uint32_t peer = ::civ3::gamespy_peer().get()) {
			civ3::gamespy::peer_shutdown(peer);
			self.gamespy_tried() = 0;
			::civ3::gamespy_peer() = 0;
		}
		self.gamespy_tried() = 0;
		return;
	}
	if (id != 0) return;
	// The Direct IP button: a game popup made in the frame, where the
	// original has it, which asks for the address (conquests.ini's DirectIP
	// the default); then the join of it, as the player's Net Name, whose
	// name is made in the frame too. The calls go below them.
	civ3::storage_t<GamePopup> popup_storage{};
	const GamePopup popup = civ3::local_view<GamePopup>(popup_storage);
	construct_game_popup(popup);
	snippet_state::entered_text()[0][0] = 0;
	const gaddr<char> last =
	    prefs::read_string(::source_literals::str_direct_ip_key.ptr().as<const char>(), ::civ3::source_literals::str_none.ptr().as<const char>(), 0);
	snippet_state::entered_text()[0].assign(cstr::view(chars(last)));
	popup_form_set_text(popup.as<Popup>(), civ3::script_path().ptr().as<const char>(), ::source_literals::str_direct_ip_connect.ptr().as<const char>(), 0x103, nullptr, 0x44u, nullptr);
	if (popup_show(popup.as<Popup>(), 0, 0) != 0 || empty(snippet_state::entered_text()[0].ptr())) {
		destroy_game_popup(popup);
		return;
	}
	prefs::write_string(::source_literals::str_direct_ip_key.ptr().as<const char>(), snippet_state::entered_text()[0].ptr().as<const char>());
	prefs::write_setup();
	fallback[0] = 0;
	player[0] = 0;
	fallback.append(cstr::view(chars(civ3::labels::get(labels::player_word))));
	prefs::read_string(::civ3::source_literals::str_net_name.ptr().as<const char>(), gaddr<const char>(fallback.ptr()), 0);
	player.assign(cstr::view(chars(civ3::prefs_value())));
	if (net::connect_direct(civ3::the_mp_joining(), gaddr<const char>(player.ptr()), snippet_state::entered_text()[0].ptr().as<const char>())) {
		self.result() = 2;
	} else {
		self.result() = 0;
		show_popup(popup.popup(), ::civ3::source_literals::str_mp_connect_failed.ptr(), -1, 0, 0);
	}
	if (const uint32_t peer = ::civ3::gamespy_peer().get()) {
		if (civ3::gamespy::peer_is_connected(peer)) {
			civ3::gamespy::peer_shutdown(peer);
			self.gamespy_tried() = 0;
			::civ3::gamespy_peer() = 0;
		}
	}
	self.as<::civ3::Window>().close();
	self.as<::civ3::Window>().end_modal();
	game_popup_destruct(popup);
}

} // namespace civ3::ui

