// The network game's lobby (civ3/include/civ3/ui/mp_lobby.h): its object's
// making and end, its set-up and run, its input and its list of games. Its
// drawing is civ3/ui/mp_lobby_draw.cpp's.

#include "platform/lifetime.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/libs/gamespy.h"
#include "civ3/net/layer_globals.h"
#include "civ3/ui/native/ui_styles.h"
#include "civ3/crt/host.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/surface_drawing.h"
#include "civ3/engine/native/window_create.h"
#include "civ3/game/audio.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/ui/native/edit_field.h"
#include "civ3/ui/native/scroll_bar_input.h"
#include "civ3/ui/front_end.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/timer.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/code.h"
#include "civ3/engine/files.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/frame.h"
#include "civ3/source_literals.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/source_literals.h"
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

#include <cstring>

#include "civ3/crt/runtime.h"
#include "civ3/game/labels.h"
#include "civ3/game/paths.h"
#include "civ3/game/prefs.h"
#include "civ3/game/scenario.h"
#include "civ3/net/mp_connect.h"
#include "civ3/net/mp_player.h"
#include "civ3/net/mp_setup.h"
#include "civ3/engine/pcx.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/gamespy_connecting.h"
#include "civ3/ui/mp_filters.h"
#include "civ3/ui/mp_joining.h"
#include "civ3/ui/popup.h"
#include "civ3/net/setup_resets.h"


namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

gaddr<char> label(rc::Cpu& c, uint32_t depth, uint32_t offset) {
	return civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
		civ3::the_text_buffer(c), civ3::text_labels(c)[(offset) / 4].get());
}

uint32_t length(const rc::Cpu& c, gaddr<const char> text) { return static_cast<uint32_t>(::civ3::Bytes(c, text).str().size()); }

void append(rc::Cpu& c, gaddr<char> to, gaddr<const char> text) {
	::civ3::Bytes(c, to + static_cast<int32_t>(length(c, to))).strcpy(::civ3::Bytes(c, text));
}

bool empty(const rc::Cpu& c, gaddr<const char> text) { return Bytes(c, text).at<uint8_t>(0).get() == 0; }

// The nick's spaces made '_', each character's up to its length, which the
// originals measure again after each (0x0047efc1 to 0x0047efed, 0x004833b4
// to 0x004833d6).
void underscore_spaces(rc::Cpu& c, gaddr<char> nick) {
	for (uint32_t k = 0; k < length(c, nick); ++k)
		if (Bytes(c, nick + static_cast<int32_t>(k)).at<uint8_t>(0).get() == ' ')
			Bytes(c, nick + static_cast<int32_t>(k)).at<uint8_t>(0).set('_');
}

// A popup's text from script.txt's entry `key` (its slot 0x170), and the
// popup shown.
int32_t show_popup(rc::Cpu& c, uint32_t depth, Popup popup, gaddr<const char> key, int32_t a, gaddr<const char> b,
                   uint32_t flags) {
	popup.read_script_at(c, depth, civ3::script_path(c).ptr(), key, a, b, flags, gaddr<Window>(nullptr));
	return direct_at<popup_show>(c, depth, popup, 0, 0);
}

// The game's popup form's, likewise.
int32_t show_game_popup(rc::Cpu& c, uint32_t depth, gaddr<const char> key, int32_t a, gaddr<const char> b, uint32_t flags) {
	return show_popup(c, depth, Popup(c, direct_at<get_popup_form>(c, depth)), key, a, b, flags);
}

// A game of the lobby's lists reset, as its constructor and destructor and
// the lobby's set-up and fill (inlined) reset it.
void reset_game(rc::Cpu&, MpGame g) {
	civ3::bytes_of(g).at<uint8_t>(0).set(0);
	g.turns() = -1;
	g.rules() = -1;
	g.state() = -1;
	g.players() = -1;
	g.most_players() = 8;
	g.ping() = -1;
}

// lstrcpynA's: at most n - 1 bytes, and a NUL after them.
void copy_line(rc::Cpu& c, MpGame to, gaddr<const char> from, uint32_t n) {
	uint32_t k = 0;
	for (; k + 1 < n; ++k) {
		const uint8_t b = Bytes(c, from + static_cast<int32_t>(k)).at<uint8_t>(0).get();
		if (!b) break;
		(civ3::bytes_of(to) + k).at<uint8_t>(0).set(b);
	}
	(civ3::bytes_of(to) + k).at<uint8_t>(0).set(0);
}

void end(rc::Cpu& c, MpLobby self) {
	self.as<::civ3::Window>().close(c);
	self.as<::civ3::Window>().end_modal(c);
}

// GameSpy's peer shut down where the dropped SDK says it is connected, which
// it never is (civ3/libs/gamespy.cpp); the lobby then tries it again on its
// next run.
void shut_down_connected_peer(rc::Cpu& c, MpLobby self) {
	const uint32_t peer = ::civ3::gamespy_peer(c).get();
	if (peer && civ3::direct<civ3::gamespy::peer_is_connected>(c, peer)) {
		civ3::direct<civ3::gamespy::peer_shutdown>(c, peer);
		self.gamespy_tried() = 0;
		::civ3::gamespy_peer(c) = 0;
	}
}

// The index of the game in the row at `y` of the list: its row and the rows
// scrolled past, each a game shown, the empty slots between them skipped,
// up to the list's last slot but one (0x00481a3d to 0x00481ab8, as
// 0x004814ec and 0x004826ad).
int32_t game_at(rc::Cpu& c, MpLobby self, int32_t y) {
	int32_t rows = (y - MpLobby::rows_top) / MpLobby::row_height + self.games_scrolled();
	uint32_t k = 0;
	for (; k < MpLobby::games_max - 1; ++k) {
		if (rows <= 0) break;
		if (!empty(c, self.games()[k].name().ptr())) --rows;
	}
	return static_cast<int32_t>(k);
}

bool in_list(int32_t x, int32_t y) { return x > 0xec && x < 0x3c2 && y > 0x84 && y < 0x232; }

bool in(UiRect r, int32_t x, int32_t y) { return x >= r.left() && x <= r.right() && y <= r.bottom() && y >= r.top(); }

} // namespace

MpGame mp_game_construct(rc::Cpu& c, MpGame self) {
	reset_game(c, self);
	return self;
}

void mp_game_destruct(rc::Cpu& c, MpGame self) { reset_game(c, self); }

void mp_session_describe(rc::Cpu& c) {
	const MpGame game = ::civ3::the_mp_session_game(c);
	const uint8_t made = ::civ3::mp_session_game_made(c).get();
	if (!(made & 1)) {
		::civ3::mp_session_game_made(c) = made | 1;
		direct<mp_game_destruct>(c, game);
		platform::lifetime::on_exit(&civ3::ui::mp_session_game_destroy);
	}
	copy_line(c, game, ::civ3::mp_session_address(c).ptr(), sizeof(MpGameLayout::name));
	const mp_setup::MpSetup setup = mp_setup::the_mp_setup(c);
	game.turns() = setup.game_type();
	game.rules() = setup.game_rules();
	// The slots open to a player: the machines' records that nobody plays
	// or that a machine of the session does (0x0048f9bd).
	int32_t open = 0;
	for (uint32_t k = 1; k <= mp_player::machines; ++k) {
		const int32_t kind = mp_player::record(c, k).kind();
		if (kind == mp_player::remote || kind == mp_player::open) ++open;
	}
	game.most_players() = open;
	game.players() = std::max(1, setup.machine_count().get());
	game.state() = 0;
	game.version_major() = setup.version_major();
	game.version_minor() = setup.version_minor();
	game.version_letter() = setup.version_letter();
	direct<civ3::net::set_search_reply>(c, game.ptr(), static_cast<uint32_t>(MpGame::size));
}

void mp_session_game_destroy(rc::Cpu& c) {
	const MpGame game = ::civ3::the_mp_session_game(c);
	civ3::bytes_of(game).at<uint8_t>(0).set(0);
	game.turns() = -1;
	game.rules() = -1;
	game.state() = -1;
	game.players() = -1;
	game.most_players() = 8;
	game.ping() = -1;
}

MpLobby mp_lobby_construct(rc::Cpu& c, MpLobby self) {
	civ3::direct<civ3::engine::form_construct>(c, self.as<civ3::Form>());
	direct<button_construct>(c, self.exit_button());
	for (const Sprite s : {self.background(), self.bar(), self.arrow_descending(), self.arrow_ascending()})
		civ3::direct<civ3::engine::sprite_construct>(c, s);
	direct<crt::eh_vector_constructor_iterator>(c, self.small_boxes()[0].ptr(), Sprite::size, 3,
	                                            ::civ3::code_of<&::civ3::engine::sprite_construct>(), ::civ3::code_of<&::civ3::engine::sprite_destruct>());
	civ3::direct<civ3::engine::sprite_construct>(c, self.wide_box());
	for (const MpGame list : {self.rooms()[0], self.games()[0]})
		direct<crt::eh_vector_constructor_iterator>(c, list.ptr(), MpGame::size, MpLobby::games_max,
		                                            ::civ3::code_of<&::civ3::ui::mp_game_construct>(), ::civ3::code_of<&::civ3::ui::mp_game_destruct>());
	civ3::direct<civ3::ui::text_field_construct>(c, self.chat_text());
	civ3::direct<civ3::ui::scroll_bar_construct>(c, self.chat_bar());
	civ3::direct<civ3::ui::scroll_bar_construct>(c, self.games_bar());
	self.ping_filter() = 2;
	self.player_filters() = 0;
	self.type_filters() = 0;
	self.rules_filters() = 0;
	self.state_filters() = 0;
	direct<crt::eh_vector_constructor_iterator>(c, self.direct_ip_sprites()[0].ptr(), Sprite::size, 3,
	                                            ::civ3::code_of<&::civ3::engine::sprite_construct>(), ::civ3::code_of<&::civ3::engine::sprite_destruct>());
	direct<button_construct>(c, self.direct_ip_button());
	self.form().window().vtable() = CIV3_VTABLE(mp_lobby_vtable);
	self.form().surface().vtable() = CIV3_VTABLE(mp_lobby_surface_vtable);
	self.gamespy_tried() = 0;
	return self;
}

namespace {

// A scroll bar's destructor as the lobby's inlines it: its vtables, its
// reset, its buttons (the second's members' and base's, the first's own
// destructor) and its form.
void destruct_scroll_bar(rc::Cpu& c, ScrollBar bar) {
	bar.form().window().vtable() = CIV3_VTABLE(scroll_bar_vtable);
	bar.form().surface().vtable() = CIV3_VTABLE(scroll_bar_part_vtable);
	civ3::direct<civ3::ui::scroll_bar_reset>(c, bar);
	destruct_popup_button<Inline::once>(c, 0, bar.last());
	civ3::direct<civ3::ui::button_destruct>(c, bar.first());
	civ3::direct<civ3::engine::form_destruct>(c, bar.as<civ3::Form>());
}

} // namespace

void mp_lobby_destruct(rc::Cpu& c, MpLobby self) {
	self.form().window().vtable() = CIV3_VTABLE(mp_lobby_vtable);
	self.form().surface().vtable() = CIV3_VTABLE(mp_lobby_surface_vtable);
	destruct_popup_button<Inline::once>(c, 0, self.direct_ip_button());
	direct<crt::eh_vector_destructor_iterator>(c, self.direct_ip_sprites()[0].ptr(), Sprite::size, 3,
	                                           ::civ3::code_of<&::civ3::engine::sprite_destruct>());
	self.ping_filter() = 2;
	self.player_filters() = 0;
	self.type_filters() = 0;
	self.rules_filters() = 0;
	self.state_filters() = 0;
	destruct_scroll_bar(c, self.games_bar());
	destruct_scroll_bar(c, self.chat_bar());
	// The chat's field, inlined: its vtables, its text, its caret's timer, its
	// scroll bar and its form.
	const TextField field = self.chat_text();
	const Form form = field.as<Form>();
	form.window().vtable() = CIV3_VTABLE(edit_field_vtable);
	form.surface().vtable() = CIV3_VTABLE(edit_field_surface_vtable);
	civ3::direct<civ3::ui::text_field_destroy>(c, field);
	civ3::direct<civ3::engine::timer_destruct>(c, field.blink_timer());
	civ3::direct<civ3::ui::scroll_bar_destruct>(c, field.scroll_bar());
	civ3::direct<civ3::engine::form_destruct>(c, field.as<civ3::Form>());
	for (const MpGame list : {self.games()[0], self.rooms()[0]})
		direct<crt::eh_vector_destructor_iterator>(c, list.ptr(), MpGame::size, MpLobby::games_max,
		                                           ::civ3::code_of<&::civ3::ui::mp_game_destruct>());
	// The sprites' destructors, inlined: each one's vtable, then its release.
	const auto release = [&](Sprite s) {
		s.vtable() = CIV3_VTABLE(sprite_vtable);
		civ3::direct<civ3::engine::sprite_release>(c, s);
	};
	release(self.wide_box());
	direct<crt::eh_vector_destructor_iterator>(c, self.small_boxes()[0].ptr(), Sprite::size, 3,
	                                           ::civ3::code_of<&::civ3::engine::sprite_destruct>());
	release(self.arrow_ascending());
	release(self.arrow_descending());
	release(self.bar());
	release(self.background());
	destruct_popup_button<Inline::once>(c, 0, self.exit_button());
	civ3::direct<civ3::engine::form_destruct>(c, self.as<civ3::Form>());
}

MpLobby mp_lobby_delete(rc::Cpu& c, MpLobby self, int32_t flags) {
	direct<mp_lobby_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, self.ptr());
	return self;
}

MpLobby mp_lobby_delete_from_surface(rc::Cpu& c, Surface surface, int32_t flags) {
	return direct<mp_lobby_delete>(c, Form::from_surface(surface).as<MpLobby>(), flags);
}

int32_t mp_lobby_static_initialize(rc::Cpu& c) {
	direct<mp_lobby_construct>(c, ::civ3::the_mp_lobby(c));
	return platform::lifetime::on_exit(&civ3::ui::mp_lobby_static_destroy);
}

void mp_lobby_static_destroy(rc::Cpu& c) { direct<mp_lobby_destruct>(c, ::civ3::the_mp_lobby(c)); }

void mp_lobby_load_art(rc::Cpu& c, MpLobby self) {
	// The surface the pictures are read into, where the original's frame has
	// it; the calls go below it.
	constexpr uint32_t depth = 0x2d0;
	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	civ3::direct_at<civ3::engine::surface_construct>(c, depth, surface);
	const auto read = [&](gaddr<const char> path) {
		const gaddr<char> file =
		    direct_at<paths::scenario_resolve>(c, depth, civ3::the_scenario(c), gaddr<const char>(path), true);
		civ3::direct_at<civ3::engine::pcx_read>(c, depth, surface, file, civ3::Palette::none(c), 0, 0x100, 2);
	};
	// A picture whole: its jgl surface's height and width (slots 0xdc and
	// 0xd8), none without one.
	const auto whole = [&](Sprite s) {
		const engine::WindowSurface jgl = surface.jgl_surface()->as<engine::WindowSurface>();
		uint32_t height = 0, width = 0;
		if (jgl) {
			height = jgl.height_at(c, depth);
			const engine::WindowSurface again = surface.jgl_surface()->as<engine::WindowSurface>();
			width = again ? again.width_at(c, depth) : 0;
		}
		civ3::direct_at<civ3::engine::sprite_from_surface>(c, depth, s,
			surface, 0, 0, static_cast<int32_t>(width), static_cast<int32_t>(height), 1, 1);
		civ3::direct_at<civ3::engine::surface_release>(c, depth, surface);
	};
	read(::source_literals::str_lobby_background.ptr());
	whole(self.background());
	read(::source_literals::str_lobby_bar.ptr());
	whole(self.bar());
	read(::civ3::source_literals::str_lobby_buttons.ptr());
	for (uint32_t k = 0; k < 3; ++k)
		civ3::direct_at<civ3::engine::sprite_from_surface>(c, depth, self.small_boxes()[k],
			surface, 0, static_cast<int32_t>(0x10 * k), 0x2b, 0x10, 1, 1);
	civ3::direct_at<civ3::engine::sprite_from_surface>(c, depth, self.arrow_ascending(),
		surface, 0, 0x3d, 0x1d, 0x18, 1, 1);
	civ3::direct_at<civ3::engine::sprite_from_surface>(c, depth, self.arrow_descending(),
		surface, 0x1d, 0x3d, 0x1d, 0x18, 1, 1);
	civ3::direct_at<civ3::engine::sprite_from_surface>(c, depth, self.wide_box(),
		surface, 0, 0xa6, 0x36, 0x10, 1, 1);
	civ3::direct_at<civ3::engine::surface_release>(c, depth, surface);
	civ3::direct_at<civ3::engine::surface_destruct>(c, depth, surface);
}

void mp_lobby_setup(rc::Cpu& c, MpLobby self) {
	// The surface the Direct IP button's images are cut from, where the
	// original's frame has it; the calls go below it.
	constexpr uint32_t depth = 0x2d8;
	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	const int32_t sw = civ3::the_scenario(c).screen_width(), sh = civ3::the_scenario(c).screen_height();
	civ3::direct_at<civ3::engine::window_create>(c, depth, self.as<civ3::Form>(), (sw - 0x400) / 2,
		(sh - 0x300) / 2, 0x400, 0x300, nullptr, 0x20, civ3::the_main_screen(c).as<civ3::Window>(), civ3::Window::none(c),
		civ3::engine::WindowFrameMetrics::none(c));
	for (uint32_t k = 0; k < MpLobby::games_max; ++k) {
		reset_game(c, self.rooms()[k]);
		reset_game(c, self.games()[k]);
		self.games_count() = 0;
	}
	self.nick().bytes()[0].set(0);
	for (uint32_t k = 0; k < MpLobby::chat_ring; ++k) {
		self.chat()[k].bytes()[0] = 0;
		self.chat_lines()[k] = -1;
	}
	self.chat_first() = 0;
	self.chat_last() = 0;
	self.chat_scrolled() = 0;
	self.games_scrolled() = 0;
	self.games_count() = 0;
	self.refreshed_at() = platform_at<platform::timer::milliseconds>(c, depth);
	self.tip_shown() = -1;
	self.location() = direct_at<prefs::read_int>(c, depth, ::civ3::source_literals::str_location.ptr().as<const char>(), 1, 0);
	self.sort_column() = MpLobby::by_ping;
	self.chat_overflowed() = 0;
	self.ascending() = 1;
	// The chat's field, its colours by the display's format, which jgl's
	// IsRGB565 says is never 565 (civ3/engine/pcx.h, jgl_object): RGB555's.
	const TextField field = self.chat_text();
	civ3::direct_at<civ3::ui::text_field_create>(c, depth, field, 0x2c, 0x2d6, 0x376, 0x18,
		self.as<civ3::Window>(), 0);
	direct_at<text_field_set_text>(c, depth, field, ::civ3::source_literals::str_none.ptr().as<int8_t>());
	civ3::direct_at<civ3::ui::text_field_set_limit>(c, depth, field, 0x104);
	field.background() = static_cast<int32_t>(0x80007fdbu);
	civ3::direct_at<civ3::engine::surface_set_style0>(c, depth,
		field.form().surface(), 0x80000000, u32(-1), 2, 2);
	field.frame_dark() = static_cast<int32_t>(0x800056b2u);
	field.frame_light() = static_cast<int32_t>(0x800056b2u);
	field.selected_text() = static_cast<int32_t>(0x80000000u);
	field.selected_background() = static_cast<int32_t>(0x80005b36u);
	field.as<::civ3::Window>().set_focus_at(c, depth, 1);
	field.padding() = 4;
	const Surface font_surface = field.form().surface();
	const DrawingFont main_font = civ3::ui::font_get_at(c, depth, 0x10, 0, 0);
	direct_at<engine::surface_set_font>(c, depth, font_surface, main_font, DrawingFont::none(c), DrawingFont::none(c), DrawingFont::none(c));
	field.as<::civ3::Window>().open_at(c, depth, 0);
	field.as<::civ3::Window>().refresh_at(c, depth);
	civ3::direct_at<civ3::ui::scroll_bar_create>(c, depth, self.chat_bar(), 0x3d9, 0x25c,
		0x18, 0x60, self.as<Window>().ptr(), 0, 0);
	self.chat_bar().as<::civ3::Window>().close_at(c, depth);
	civ3::direct_at<civ3::ui::scroll_bar_create>(c, depth, self.games_bar(), 0x3d9, 0x7c,
		0x18, 0x1ba, self.as<Window>().ptr(), 1, 0);
	self.games_bar().as<::civ3::Window>().close_at(c, depth);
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
	self.tip().bytes()[0].set(0);
	self.hovered() = -1;
	self.selected() = -1;
	const auto filter = [&](gaddr<const char> key, int32_t fallback) {
		return direct_at<prefs::read_int>(c, depth, gaddr<const char>(key), fallback, 0);
	};
	self.type_filters() = u32(filter(::civ3::source_literals::str_type_filters.ptr(), 0));
	self.player_filters() = u32(filter(::civ3::source_literals::str_player_filters.ptr(), 0));
	self.rules_filters() = u32(filter(::civ3::source_literals::str_rules_filters.ptr(), 0));
	self.state_filters() = u32(filter(::civ3::source_literals::str_state_filters.ptr(), 0));
	self.ping_filter() = filter(::civ3::source_literals::str_ping_filters.ptr(), 2);
	::civ3::mp_lobby_hosting(c) = 0;
	self.password() = filter(::source_literals::str_password.ptr(), 0) != 0;
	// The exit button (4), its images the advisors' close's, its tooltip
	// "Exit".
	const Button exit = self.exit_button();
	direct_at<button_create>(c, depth, exit, nullptr, 4, 0x3b8, 0x2ce, 0x48, 0x30, self.ptr(), 0u);
	for (uint32_t k = 0; k < 3; ++k) exit.images()[k] = advisor_close_sprites(c)[k];
	civ3::temp_str(c).bytes()[0] = 0;
	append(c, civ3::temp_str(c).ptr(), label(c, depth, labels::exit_word));
	direct_at<button_set_tooltip>(c, depth, exit, civ3::temp_str(c).ptr().as<const char>());
	exit.unknown_630() = 0;
	exit.as<::civ3::Window>().close_at(c, depth);
	// The Direct IP button (0), its images from the Civilopedia's
	// description box.
	civ3::direct_at<civ3::engine::surface_construct>(c, depth, surface);
	const gaddr<char> boxes = direct_at<paths::scenario_resolve>(
	    c, depth, civ3::the_scenario(c), ::civ3::source_literals::str_civilopedia_description_box.ptr().as<const char>(), true);
	civ3::direct_at<civ3::engine::pcx_read>(c, depth, surface, boxes, civ3::Palette::none(c), 0, 0x100, 1);
	for (uint32_t k = 0; k < 3; ++k)
		civ3::direct_at<civ3::engine::sprite_copy_surface>(c, depth,
			self.direct_ip_sprites()[k], surface,
			static_cast<int32_t>(1 + 0x67 * k), 1, 0x66, 0x11, 1, 1);
	civ3::direct_at<civ3::engine::surface_release>(c, depth, surface);
	const Sprite image = self.direct_ip_sprites()[0];
	const Button direct_ip = self.direct_ip_button();
	direct_at<button_create>(c, depth, direct_ip, gaddr<const char>(label(c, depth, labels::direct_ip)), 0, 0x44, 0x1fa,
	                         image.width().get(), image.height().get(), self.ptr(), 0u);
	for (uint32_t k = 0; k < 3; ++k) direct_ip.images()[k] = self.direct_ip_sprites()[k];
	const Surface direct_ip_surface = direct_ip.control().form().surface();
	const DrawingFont direct_ip_font = civ3::ui::font_get_at(c, depth, 0xe, 0, 0);
	direct_at<engine::surface_set_font>(c, depth, direct_ip_surface, direct_ip_font, DrawingFont::none(c), DrawingFont::none(c), DrawingFont::none(c));
	direct_ip.as<::civ3::Window>().refresh_at(c, depth);
	direct_ip.as<::civ3::Window>().close_at(c, depth);
	direct_ip.as<::civ3::Window>().open_at(c, depth, 0);
	civ3::direct_at<civ3::engine::surface_destruct>(c, depth, surface);
}

void mp_lobby_connect_gamespy(rc::Cpu& c, MpLobby self) {
	// The peer's callbacks (PEERCallbacks) and the title's two arrays of
	// options are passed on from the frame, where the original has them;
	// the default nick is a line of it too. The dropped SDK reads none of
	// the callbacks, which are left out: GameSpy's rooms and chat
	// (tools/tester/data/areas.toml, [libraries.gamespy_lobby]).
	constexpr uint32_t depth = 0x198;

	civ3::storage_t<uint32_t[0x19]> callbacks_storage{};
	const Array<Field<uint32_t>, 0x19> callbacks = civ3::local_view<uint32_t[0x19]>(callbacks_storage);
	civ3::storage_t<char[0x104]> default_nick_storage{};
	const Text<0x104> default_nick = civ3::local_view<char[0x104]>(default_nick_storage);
	const gaddr<char> nick_default = default_nick.ptr();
	civ3::storage_t<uint32_t[3]> title_b_storage{};
	civ3::storage_t<uint32_t[3]> title_a_storage{};
	const Array<Field<uint32_t>, 3> title_a = civ3::local_view<uint32_t[3]>(title_a_storage), title_b = civ3::local_view<uint32_t[3]>(title_b_storage);
	for (uint32_t k = 0; k < callbacks.count; ++k) callbacks[k] = 0;
	const uint32_t peer = civ3::direct_at<civ3::gamespy::peer_initialize>(c, depth, callbacks.ptr());
	::civ3::gamespy_peer(c) = peer;
	if (!peer) {
		self.location() = 0;
		platform::process::debug_output(c, civ3::host_text(c, ::source_literals::str_gamespy_no_peer.ptr()));
		return;
	}
	default_nick.bytes()[0] = 0;
	append(c, nick_default, label(c, depth, labels::player_word));
	// The nick from the reader's buffer (0x0047eeea), not its result.
	direct_at<prefs::read_string>(c, depth, ::civ3::source_literals::str_net_name.ptr().as<const char>(), gaddr<const char>(nick_default), 0);
	const gaddr<char> nick = self.nick().ptr();
	Bytes(c, nick).at<uint8_t>(0).set(0);
	Bytes(c, nick).strcpy(Bytes(civ3::prefs::value(c)));
	// A nick asked for where conquests.ini has none, until one is given.
	if (::civ3::Bytes(c, nick).str() == ::civ3::Bytes(c, nick_default).str()) {
		do {
			civ3::entered_text(c).bytes()[0] = 0;
			show_game_popup(c, depth, ::source_literals::str_mp_choose_nick.ptr(), 0x16, nick_default, 4);
			::civ3::Bytes(c, nick).strcpy(civ3::bytes_of(civ3::entered_text(c)));
		} while (empty(c, nick));
	}
	underscore_spaces(c, nick);
	direct_at<prefs::write_string>(c, depth, ::civ3::source_literals::str_net_name.ptr().as<const char>(), gaddr<const char>(nick));
	direct_at<prefs::write_setup>(c, depth);
	for (uint32_t k = 0; k < 3; ++k) {
		title_b[k] = k == 0 ? 0 : 1;
		title_a[k] = k == 2 ? 1 : 0;
	}
	const uint32_t current = ::civ3::gamespy_peer(c).get();
	if (!current) return;
	const uint32_t titled = civ3::direct_at<civ3::gamespy::peer_set_title>(c, depth, current,
		::source_literals::str_gamespy_title.ptr(), ::source_literals::str_gamespy_key.ptr(),
		::source_literals::str_gamespy_title.ptr(), ::source_literals::str_gamespy_key.ptr(), 0x1e,
		title_b.ptr(), title_a.ptr());
	if (!titled) {
		platform::process::debug_output(c, civ3::host_text(c, ::source_literals::str_gamespy_no_title.ptr()));
		civ3::direct_at<civ3::gamespy::peer_shutdown>(c, depth, ::civ3::gamespy_peer(c).get());
		self.gamespy_tried() = 0;
		::civ3::gamespy_peer(c) = 0;
		return;
	}
	const uint8_t connected =
	    direct_at<gamespy_connecting_run>(c, depth, ::civ3::the_gamespy_connecting(c), gaddr<const char>(nick));
	::civ3::gamespy_connected(c) = connected != 0;
	if (connected) {
		// GameSpy's title room joined and its password asked after
		// (0x0047f108 on): the dropped SDK's connect always fails
		// (civ3/libs/gamespy.cpp), so the run never gets here.
		return;
	}
	show_game_popup(c, depth, ::source_literals::str_gamespy_win_failed.ptr(), -1, 0, 0);
	platform::process::debug_output(c, civ3::host_text(c, ::source_literals::str_gamespy_connect_failed_log.ptr()));
	civ3::direct_at<civ3::gamespy::peer_shutdown>(c, depth, ::civ3::gamespy_peer(c).get());
	self.gamespy_tried() = 0;
	self.location() = 0;
	::civ3::gamespy_peer(c) = 0;
}

int32_t mp_lobby_run(rc::Cpu& c, MpLobby self) {
	direct<mp_lobby_load_art>(c, self);
	direct<mp_lobby_setup>(c, self);
	const gaddr<char> net_name =
	    direct<prefs::read_string>(c, ::civ3::source_literals::str_net_name.ptr().as<const char>(), ::civ3::source_literals::str_none.ptr().as<const char>(), 0);
	civ3::bytes_of(self.nick()).strcpy(::civ3::Bytes(c, net_name));
	if (!self.gamespy_tried()) {
		direct<mp_lobby_connect_gamespy>(c, self);
		self.gamespy_tried() = 1;
	}
	mp_setup::the_mp_setup(c).game_rules() = 0;
	direct<mp_lobby_fill>(c, self);
	if (civ3::net::net_globals::quit_game(c).get()) return 0;
	direct<window_open>(c, self.as<Window>(), 0u);
	self.as<::civ3::Window>().open(c, 0);
	self.exit_button().as<::civ3::Window>().open(c, 0);
	civ3::direct<civ3::ui::close_popups>(c, false);
	self.as<::civ3::Window>().run(c, 0, 0, 0);
	civ3::direct<civ3::engine::sprite_release>(c, self.background());
	return self.result();
}

int32_t mp_lobby_poll(rc::Cpu& c, MpLobby self) {
	civ3::direct<civ3::engine::surface_reset_links>(c, self.form().surface());
	if (self.chat_overflowed()) {
		self.chat_overflowed() = 0;
		self.as<::civ3::Window>().refresh(c);
	}
	if (const uint32_t peer = ::civ3::gamespy_peer(c).get())
		if (civ3::direct<civ3::gamespy::peer_is_connected>(c, peer)) civ3::direct<civ3::gamespy::peer_think>(c, peer);
	if (platform::timer::milliseconds(c) - self.refreshed_at() > MpLobby::refresh_ms && self.location() == 0)
		direct<mp_lobby_fill>(c, self);
	return 1;
}

int32_t mp_lobby_on_key(rc::Cpu& c, MpLobby self, int32_t unused, int32_t key) {
	(void)unused;
	if (key == 0xd) {
		direct<mp_lobby_send_chat>(c, self);
	} else if (key == 0x1b) {
		end(c, self);
		shut_down_connected_peer(c, self);
		self.gamespy_tried() = 0;
	}
	return 1;
}

void mp_lobby_on_double_click(rc::Cpu& c, MpLobby self, int32_t x, int32_t y) {
	if (!in_list(x, y)) return;
	const int32_t game = game_at(c, self, y);
	self.selected() = game;
	if (game > -1 && !empty(c, self.games()[u32(game)].name().ptr())) direct<mp_lobby_join>(c, self);
}

void mp_lobby_on_left_click(rc::Cpu& c, MpLobby self, int32_t x, int32_t y) {
	const auto spot = [&](int32_t k) { return in(self.spots()[u32(k)], x, y); };
	const auto click = [&] { civ3::direct<civ3::game::play_sound_effect>(c, 0x1b); };
	if (spot(MpLobby::host)) {
		click();
		direct<mp_lobby_host>(c, self);
		return;
	}
	if (spot(MpLobby::refresh)) {
		click();
		direct<mp_lobby_fill>(c, self);
		self.as<::civ3::Window>().refresh(c);
		return;
	}
	if (spot(MpLobby::join)) {
		click();
		direct<mp_lobby_join>(c, self);
		return;
	}
	if (spot(MpLobby::location_button)) {
		// The Location switches only where GameSpy's peer is connected,
		// which it never is (civ3/libs/gamespy.cpp): otherwise it is the
		// LAN's, and the list is filled again.
		const uint32_t peer = ::civ3::gamespy_peer(c).get();
		if (peer && civ3::direct<civ3::gamespy::peer_is_connected>(c, peer)) {
			self.location() = self.location() == 0 ? 1 : 0;
			direct<prefs::write_int>(c, ::civ3::source_literals::str_location.ptr().as<const char>(), u32(self.location()), 0);
			click();
		} else {
			self.location() = 0;
			direct<prefs::write_int>(c, ::civ3::source_literals::str_location.ptr().as<const char>(), 0u, 0);
		}
		direct<mp_lobby_fill>(c, self);
		self.as<::civ3::Window>().refresh(c);
		return;
	}
	if (spot(MpLobby::filters)) {
		click();
		direct<mp_filters_run>(c, ::civ3::the_mp_filters(c));
		direct<mp_lobby_fill>(c, self);
		self.as<::civ3::Window>().refresh(c);
		return;
	}
	if (spot(MpLobby::nick_spot)) {
		direct<mp_lobby_change_nick>(c, self, 0, 0);
		self.as<::civ3::Window>().refresh(c);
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
		direct<mp_lobby_sort>(c, self);
		self.selected() = -1;
		self.as<::civ3::Window>().refresh(c);
		return;
	}
	if (spot(MpLobby::password_spot)) {
		civ3::direct<civ3::game::play_sound_effect>(c, 0xd);
		self.password() = self.password() == 0;
		self.location() = 1;
		direct<prefs::write_int>(c, ::source_literals::str_password.ptr().as<const char>(), u32(self.password().get()), 0);
		return;
	}
	if (!in_list(x, y)) return;
	const int32_t was = self.selected();
	click();
	const int32_t game = game_at(c, self, y);
	self.selected() = game;
	if (empty(c, self.games()[u32(game)].name().ptr())) self.selected() = -1;
	if (self.selected() != was) self.as<::civ3::Window>().refresh(c);
}

void mp_lobby_host(rc::Cpu& c, MpLobby self) {
	uint8_t session_storage[0x104]{};
	uint8_t player_storage[0x104]{};
	uint8_t fallback_storage[0x104]{};
	// The player's and the session's names, made in the frame where the
	// original has them, as their addresses are passed on; the calls go
	// below them.
	constexpr uint32_t depth = 0x428;
	const gaddr<char> session = civ3::local_view<uint8_t[0x104]>(session_storage).ptr().as<char>(), player = civ3::local_view<uint8_t[0x104]>(player_storage).ptr().as<char>(), fallback = civ3::local_view<uint8_t[0x104]>(fallback_storage).ptr().as<char>();
	const gaddr<Popup> popup = direct_at<get_popup_form>(c, depth);
	Bytes(c, session).at<uint8_t>(0).set(0);
	Bytes(c, player).at<uint8_t>(0).set(0);
	Bytes(c, fallback).at<uint8_t>(0).set(0);
	append(c, fallback, label(c, depth, labels::player_word));
	direct_at<prefs::read_string>(c, depth, ::civ3::source_literals::str_net_name.ptr().as<const char>(), gaddr<const char>(fallback), 0);
	Bytes(c, player).strcpy(Bytes(civ3::prefs::value(c)));
	::civ3::Bytes(c, session).strcpy(::civ3::Bytes(c, player));
	civ3::temp_str(c).bytes()[0] = 0;
	append(c, civ3::temp_str(c).ptr(), label(c, depth, labels::s_game));
	append(c, session, civ3::temp_str(c).ptr());
	civ3::bytes_of(::civ3::mp_session_address(c)).strcpy(::civ3::Bytes(c, session));
	direct_at<mp_session_describe>(c, depth);
	::civ3::mp_lobby_hosting(c) = 1;
	civ3::entered_text(c).bytes()[0] = 0;
	::civ3::mp_lobby_host_pending(c) = 1;
	if (self.location() == 0) {
		direct_at<net::player_records_clear>(c, depth, net::the_mp_session(c));
		direct_at<civ3::net::host_session>(c, depth, civ3::gaddr<const char>(player), civ3::gaddr<const char>(session));
		self.result() = 2;
	} else if (const uint32_t peer = ::civ3::gamespy_peer(c).get()) {
		// A room of GameSpy's hosted (0x00481cde on), only where the peer is
		// connected, which it never is (civ3/libs/gamespy.cpp).
		civ3::direct_at<civ3::gamespy::peer_is_connected>(c, depth, peer);
	}
	(void)popup;
	self.as<::civ3::Window>().close_at(c, depth);
	self.as<::civ3::Window>().end_modal_at(c, depth);
}

void mp_lobby_fill(rc::Cpu& c, MpLobby self) {
	if (self.refreshing() && ::civ3::gamespy_peer(c).get() && self.location()) {
		// GameSpy's listing cancelled (0x00481e6d), only where the peer is
		// connected, which it never is (civ3/libs/gamespy.cpp).
		civ3::direct<civ3::gamespy::peer_is_connected>(c, ::civ3::gamespy_peer(c).get());
	}
	for (uint32_t k = 0; k < MpLobby::games_max; ++k) {
		reset_game(c, self.rooms()[k]);
		reset_game(c, self.games()[k]);
		self.games_count() = 0;
	}
	if (self.location() == 0) {
		// The LAN's hosts, by their index in the network layer's list, each
		// of this version and not filtered out in its slot; the slots of the
		// rest, and all after the list's end, emptied.
		direct<civ3::net::hosts_expire>(c);
		bool more = true;
		for (uint32_t k = 0; k < MpLobby::games_max; ++k) {
			const MpGame slot = self.games()[k];
			gaddr<const void> host = nullptr;
			if (more) {
				host = direct<civ3::net::host_reply>(c, static_cast<int32_t>(k));
				more = static_cast<bool>(host);
			}
			const MpGame reported(c, host.as<MpGame>());
			if (host && reported.version_minor() == ::civ3::source_literals::version_minor.get() &&
			    reported.version_major() == ::civ3::source_literals::version_major.get() &&
			    !direct<mp_lobby_filtered>(c, the_mp_lobby(c), by_value<MpGame>{reported})) {
				civ3::bytes_of(slot).copy(civ3::bytes_of(reported), MpGame::size);
				slot.ping() = static_cast<int32_t>(direct<civ3::net::host_round_trip>(c, static_cast<int32_t>(k)));
				continue;
			}
			copy_line(c, slot, ::civ3::source_literals::str_none.ptr(), sizeof(MpGameLayout::name));
		}
		self.refreshing() = 0;
	} else if (const uint32_t peer = ::civ3::gamespy_peer(c).get()) {
		// GameSpy's rooms listed (0x00481fd2), only where the peer is
		// connected, which it never is (civ3/libs/gamespy.cpp).
		civ3::direct<civ3::gamespy::peer_is_connected>(c, peer);
	}
	self.as<::civ3::Window>().refresh(c);
	self.refreshed_at() = platform::timer::milliseconds(c);
	if (self.location()) self.refreshing() = self.refreshing() == 0;
}

void mp_lobby_join(rc::Cpu& c, MpLobby self) {
	uint8_t player_storage[0x104]{};
	uint8_t fallback_storage[0x104]{};
	// The player's name and the session's password, made in the frame where
	// the original has them, as their addresses are passed on; the calls go
	// below them.
	constexpr uint32_t depth = 0x324;
	const gaddr<char> player = civ3::local_view<uint8_t[0x104]>(player_storage).ptr().as<char>(), fallback = civ3::local_view<uint8_t[0x104]>(fallback_storage).ptr().as<char>();
	if (self.selected() == -1) return;
	direct_at<get_popup_form>(c, depth);
	::civ3::mp_lobby_hosting(c) = 0;
	const MpGame game = self.games()[u32(self.selected())];
	if (empty(c, game.name().ptr())) return;
	Bytes(c, player).at<uint8_t>(0).set(0);
	Bytes(c, fallback).at<uint8_t>(0).set(0);
	append(c, fallback, label(c, depth, labels::player_word));
	direct_at<prefs::read_string>(c, depth, ::civ3::source_literals::str_net_name.ptr().as<const char>(), gaddr<const char>(fallback), 0);
	Bytes(c, player).strcpy(Bytes(civ3::prefs::value(c)));
	civ3::bytes_of(::civ3::mp_session_address(c)).strcpy(civ3::bytes_of(game));
	if (self.location() == 0) {
		const uint8_t joined = direct_at<mp_joining_run_listed>(c, depth, ::civ3::the_mp_joining(c),
		                                                        gaddr<const char>(player), self.selected());
		if (!joined) return;
		self.result() = 2;
		::civ3::mp_lobby_host_pending(c) = 0;
	} else if (const uint32_t peer = ::civ3::gamespy_peer(c).get()) {
		// A room of GameSpy's joined (0x0048228c on), only where the peer is
		// connected, which it never is (civ3/libs/gamespy.cpp).
		if (civ3::direct_at<civ3::gamespy::peer_is_connected>(c, depth, peer)) return;
	}
	self.as<::civ3::Window>().close_at(c, depth);
	self.as<::civ3::Window>().end_modal_at(c, depth);
}

void mp_lobby_send_chat(rc::Cpu& c, MpLobby self) {
	// The line, at most 0xb4 characters of the field's, copied into the
	// frame where the original has it, as its address would be passed on to
	// GameSpy's chat.
	constexpr uint32_t depth = 0x114;
	civ3::storage_t<char[260]> line_storage{};
	const gaddr<char> line = civ3::local_view<char[260]>(line_storage).ptr();
	const TextField field = self.chat_text();
	const gaddr<int8_t> text = field.text().get();
	if (empty(c, text.as<const char>())) return;
	const uint32_t n = std::min<uint32_t>(length(c, text.as<const char>()), 0xb4);
	for (uint32_t k = 0; k < n; ++k)
		Bytes(c, line + static_cast<int32_t>(k)).at<uint8_t>(0).set(Bytes(c, text + static_cast<int32_t>(k)).at<uint8_t>(0).get());
	Bytes(c, line).at<uint8_t>(std::min<uint32_t>(length(c, field.text().get().as<const char>()), 0xb4)) = 0;
	direct_at<text_field_set_text>(c, depth, field, ::civ3::source_literals::str_none.ptr().as<int8_t>());
	// The line sent to the room (0x00482a09), only where GameSpy's peer is
	// connected, which it never is (civ3/libs/gamespy.cpp).
	if (const uint32_t peer = ::civ3::gamespy_peer(c).get()) civ3::direct_at<civ3::gamespy::peer_is_connected>(c,
		depth, peer);
}

void mp_lobby_on_scroll(rc::Cpu& c, MpLobby self, int32_t bar, int32_t place) {
	if (bar == 0) {
		self.chat_scrolled() = place;
		direct<scroll_bar_set_position>(c, self.chat_bar(), place);
	} else if (bar == 1) {
		self.games_scrolled() = place;
		direct<scroll_bar_set_position>(c, self.games_bar(), place);
	}
	self.as<::civ3::Window>().refresh(c);
}

void mp_lobby_on_wheel(rc::Cpu& c, MpLobby self, int32_t delta, int32_t x, int32_t y) {
	if (x > 0xe && y > 0x256 && x < 0x3f8 && y < 0x2c2) {
		const int32_t at = self.chat_bar().position();
		if (delta > 0) {
			if (at > 0) self.scroll_dispatch(c, 0, at - 1);
		} else {
			const int32_t lines = (self.chat_last() - self.chat_first() + 0x100) % 0x100;
			if (at < lines) self.scroll_dispatch(c, 0, at + 1);
		}
		return;
	}
	if (x > 0xdc && y > 0x74 && x < 0x3f8 && y < 0x23c) {
		const int32_t at = self.games_bar().position();
		if (delta > 0) {
			if (at > 0) self.scroll_dispatch(c, 1, at - 1);
		} else if (at < self.games_count() - MpLobby::rows) {
			self.scroll_dispatch(c, 1, at + 1);
		}
	}
}

void mp_lobby_change_nick(rc::Cpu& c, MpLobby self, int32_t kind, int32_t unused) {
	uint8_t nick_storage[0x104]{};
	(void)unused;
	// The nick asked for is copied into the frame, where the original has
	// it, as its address is passed on; the calls go below it.
	constexpr uint32_t depth = 0x114;
	const gaddr<char> nick = civ3::local_view<uint8_t[0x104]>(nick_storage).ptr().as<char>();
	const gaddr<Popup> popup = direct_at<get_popup_form>(c, depth);
	// The kinds but 0 are GameSpy's nick errors' (0x00483490, 0x0053a580),
	// which the dropped SDK never reports.
	const gaddr<const char> key = kind == 0 ? ::source_literals::str_mp_new_nick.ptr()
	                     : kind == 1 ? ::source_literals::str_mp_new_nick_in_use.ptr()
	                                 : ::source_literals::str_mp_new_nick_bad_chars.ptr();
	do {
		Bytes(c, nick).at<uint8_t>(0).set(0);
		civ3::entered_text(c).bytes()[0] = 0;
		show_popup(c, depth, Popup(c, popup), key, 0x14, self.nick().ptr(), 4);
		::civ3::Bytes(c, nick).strcpy(civ3::bytes_of(civ3::entered_text(c)));
	} while (empty(c, nick));
	underscore_spaces(c, nick);
	const uint32_t peer = ::civ3::gamespy_peer(c).get();
	if (kind == 0) {
		// GameSpy's nick changed (0x0048340e) only where its peer is
		// connected, which it never is (civ3/libs/gamespy.cpp).
		if (!peer || !civ3::direct_at<civ3::gamespy::peer_is_connected>(c, depth, peer)) civ3::bytes_of(self.nick()).strcpy(::civ3::Bytes(c, nick));
	}
	direct_at<prefs::write_string>(c, depth, ::civ3::source_literals::str_net_name.ptr().as<const char>(), gaddr<const char>(nick));
}

void mp_lobby_sort(rc::Cpu& c, MpLobby self) {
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
			if (empty(c, b.name().ptr()) || empty(c, a.name().ptr())) continue;
			const int32_t column = self.sort_column();
			bool swap = false;
			if (column == MpLobby::by_name) {
				const int r = civ3::bytes_of(b).str().compare(civ3::bytes_of(a).str());
				swap = self.ascending() ? r < 0 : r > 0;
			} else if (column >= MpLobby::by_turns && column <= MpLobby::by_ping) {
				const int32_t x = value(a), y = value(b);
				swap = self.ascending() ? y < x : x < y;
			}
			if (!swap) continue;
			sorted = false;
			civ3::bytes_of(a).swap(civ3::bytes_of(b), MpGame::size);
		}
	} while (!sorted);
}

uint8_t mp_lobby_filtered(rc::Cpu& c, MpLobby self, by_value<MpGame> in) {
	(void)c;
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

void mp_lobby_on_button(rc::Cpu& c, MpLobby self, int32_t id) {
	uint8_t fallback_storage[0x104]{};
	uint8_t player_storage[0x104]{};
	if (id == 4) {
		self.as<::civ3::Window>().close(c);
		civ3::direct<civ3::game::play_sound_effect>(c, 1);
		self.as<::civ3::Window>().end_modal(c);
		if (const uint32_t peer = ::civ3::gamespy_peer(c).get()) {
			civ3::direct<civ3::gamespy::peer_shutdown>(c, peer);
			self.gamespy_tried() = 0;
			::civ3::gamespy_peer(c) = 0;
		}
		self.gamespy_tried() = 0;
		return;
	}
	if (id != 0) return;
	// The Direct IP button: a game popup made in the frame, where the
	// original has it, which asks for the address (conquests.ini's DirectIP
	// the default); then the join of it, as the player's Net Name, whose
	// name is made in the frame too. The calls go below them.
	constexpr uint32_t depth = 0x28d4;
	civ3::storage_t<GamePopup> popup_storage{};
	const GamePopup popup = civ3::local_view<GamePopup>(popup_storage);
	const gaddr<char> fallback = civ3::local_view<uint8_t[0x104]>(fallback_storage).ptr().as<char>(), player = civ3::local_view<uint8_t[0x104]>(player_storage).ptr().as<char>();
	construct_game_popup(c, depth, popup);
	civ3::entered_text(c).bytes()[0] = 0;
	const gaddr<char> last =
	    direct_at<prefs::read_string>(c, depth, ::source_literals::str_direct_ip_key.ptr().as<const char>(), ::civ3::source_literals::str_none.ptr().as<const char>(), 0);
	civ3::bytes_of(civ3::entered_text(c)).strcpy(::civ3::Bytes(c, last));
	direct_at<popup_form_set_text>(c, depth, popup.as<Popup>(), civ3::script_path(c).ptr().as<const char>(),
	                               ::source_literals::str_direct_ip_connect.ptr().as<const char>(), 0x103, nullptr, 0x44u, nullptr);
	if (direct_at<popup_show>(c, depth, popup.as<Popup>(), 0, 0) != 0 || empty(c, civ3::entered_text(c).ptr())) {
		destroy_game_popup(c, depth, popup);
		return;
	}
	direct_at<prefs::write_string>(c, depth, ::source_literals::str_direct_ip_key.ptr().as<const char>(), civ3::entered_text(c).ptr().as<const char>());
	direct_at<prefs::write_setup>(c, depth);
	Bytes(c, fallback).at<uint8_t>(0).set(0);
	Bytes(c, player).at<uint8_t>(0).set(0);
	append(c, fallback, label(c, depth, labels::player_word));
	direct_at<prefs::read_string>(c, depth, ::civ3::source_literals::str_net_name.ptr().as<const char>(), gaddr<const char>(fallback), 0);
	Bytes(c, player).strcpy(Bytes(civ3::prefs::value(c)));
	if (direct_at<net::connect_direct>(c, depth, civ3::the_mp_joining(c), gaddr<const char>(player),
	                                 civ3::entered_text(c).ptr().as<const char>())) {
		self.result() = 2;
	} else {
		self.result() = 0;
		show_popup(c, depth, popup.popup(), ::civ3::source_literals::str_mp_connect_failed.ptr(), -1, 0, 0);
	}
	if (const uint32_t peer = ::civ3::gamespy_peer(c).get()) {
		if (civ3::direct_at<civ3::gamespy::peer_is_connected>(c, depth, peer)) {
			civ3::direct_at<civ3::gamespy::peer_shutdown>(c, depth, peer);
			self.gamespy_tried() = 0;
			::civ3::gamespy_peer(c) = 0;
		}
	}
	self.as<::civ3::Window>().close_at(c, depth);
	self.as<::civ3::Window>().end_modal_at(c, depth);
	constexpr GamePopupInlines inlines{Inline::once, Inline::once, Inline::once, Inline::once, Inline::once};
	destruct_game_popup<inlines>(c, depth, popup);
}

} // namespace civ3::ui

CIV3_ADAPTER(mp_game_construct, civ3::ui::mp_game_construct);
CIV3_ADAPTER(mp_game_destruct, civ3::ui::mp_game_destruct);
CIV3_ADAPTER(mp_session_describe, civ3::ui::mp_session_describe);
CIV3_ADAPTER(mp_session_game_destroy, civ3::ui::mp_session_game_destroy);
CIV3_ADAPTER(mp_lobby_construct, civ3::ui::mp_lobby_construct);
CIV3_ADAPTER(mp_lobby_destruct, civ3::ui::mp_lobby_destruct);
CIV3_ADAPTER(mp_lobby_delete, civ3::ui::mp_lobby_delete);
CIV3_ADAPTER(mp_lobby_delete_from_surface, civ3::ui::mp_lobby_delete_from_surface);
CIV3_ADAPTER(mp_lobby_static_initialize, civ3::ui::mp_lobby_static_initialize);
CIV3_ADAPTER(mp_lobby_static_destroy, civ3::ui::mp_lobby_static_destroy);
CIV3_ADAPTER(mp_lobby_load_art, civ3::ui::mp_lobby_load_art);
CIV3_ADAPTER(mp_lobby_setup, civ3::ui::mp_lobby_setup);
CIV3_ADAPTER(mp_lobby_connect_gamespy, civ3::ui::mp_lobby_connect_gamespy);
CIV3_ADAPTER(mp_lobby_run, civ3::ui::mp_lobby_run);
CIV3_ADAPTER(mp_lobby_poll, civ3::ui::mp_lobby_poll);
CIV3_ADAPTER(mp_lobby_on_key, civ3::ui::mp_lobby_on_key);
CIV3_ADAPTER(mp_lobby_on_double_click, civ3::ui::mp_lobby_on_double_click);
CIV3_ADAPTER(mp_lobby_on_left_click, civ3::ui::mp_lobby_on_left_click);
CIV3_ADAPTER(mp_lobby_host, civ3::ui::mp_lobby_host);
CIV3_ADAPTER(mp_lobby_fill, civ3::ui::mp_lobby_fill);
CIV3_ADAPTER(mp_lobby_join, civ3::ui::mp_lobby_join);
CIV3_ADAPTER(mp_lobby_send_chat, civ3::ui::mp_lobby_send_chat);
CIV3_ADAPTER(mp_lobby_on_scroll, civ3::ui::mp_lobby_on_scroll);
CIV3_ADAPTER(mp_lobby_on_wheel, civ3::ui::mp_lobby_on_wheel);
CIV3_ADAPTER(mp_lobby_change_nick, civ3::ui::mp_lobby_change_nick);
CIV3_ADAPTER(mp_lobby_sort, civ3::ui::mp_lobby_sort);
CIV3_ADAPTER(mp_lobby_filtered, civ3::ui::mp_lobby_filtered);
CIV3_ADAPTER(mp_lobby_on_button, civ3::ui::mp_lobby_on_button);
