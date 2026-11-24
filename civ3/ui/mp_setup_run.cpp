// The setup screen's reset and run from the main menu, its set-up, art and
// pickers' choices (civ3/include/civ3/ui/mp_setup_screen.h).

#include "civ3/ui/front_end.h"
#include "civ3/ui/native/ui_styles.h"
#include "civ3/engine/native/text_markup.h"
#include "civ3/libs/gamespy.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/ui/native/edit_field.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/window_create.h"
#include "civ3/ui/native/scroll_bar_input.h"
#include "civ3/ui/native/picker.h"
#include "civ3/ui/mp_lobby.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/guest/bytes.h"
#include "civ3/engine/files.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/labels.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/frame.h"
#include "civ3/game/game.h"
#include "civ3/net/layer.h"
#include "civ3/net/mp_connect.h"
#include "civ3/net/mp_object_life.h"
#include "civ3/ui/mp_joining.h"
#include "civ3/source_literals.h"
#include "civ3/ui/source_literals.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_espionage_parts2, "art\\Espionage\\x_espionage parts2.pcx");
CIV3_LITERAL(str_mp_setup_background, char[40], "art\\Multiplayer\\x_setup background.pcx");

} // namespace source_literals
} // namespace

#include "civ3/ui/mp_setup_screen.h"

#include <cstring>

#include "platform/timer.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/new_game.h"
#include "civ3/game/paths.h"
#include "civ3/game/prefs.h"
#include "civ3/game/scenario.h"
#include "civ3/game/scenario_load.h"
#include "civ3/net/mp_object.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/name_list.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/ui/text_field.h"


namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

uint32_t label(rc::Cpu& c, uint32_t depth, uint32_t offset) {
	return civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
		civ3::StringPool(c, civ3::the_text_buffer(c).addr), civ3::text_labels(c)[(offset) / 4].get()).addr;
}

bool hosts(rc::Cpu& c, uint32_t depth) { return static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer_host>(c,
	depth)) != 0; }

uint32_t font(rc::Cpu& c, uint32_t depth, int32_t size) { return civ3::ui::font_get_at(c, depth, size, 0, 0).addr; }

// The screen's text set to `text`: its first byte cleared, then the text
// appended, as the originals' inlined strcpy and strcat.
uint32_t set_text(rc::Cpu& c, MpSession self, uint32_t text) {
	self.text().bytes()[0] = 0;
	::civ3::Bytes(c, self.text().addr).strcpy(::civ3::Bytes(c, text));
	return self.text().addr;
}

int32_t civ_count(const rc::Cpu& c) { return civ3::the_scenario(c).civilization_count(); }

// A picker's drop list, and its choices cleared, as the screen's fills
// inline it: the rows emptied, no row selected, and the list's top and
// lines back to 0.
void clear_choices(rc::Cpu& c, const MpSetupSlot& slot) {
	const ListBox list = slot.picker().drop().box();
	direct<name_list_clear>(c, list.base().rows());
	list.base().selected() = 0;
	list.top() = 0;
	list.lines() = 0;
}

void add(rc::Cpu& c, uint32_t depth, const MpSetupSlot& slot, uint32_t text, int32_t id) {
	civ3::direct_at<civ3::ui::picker_add>(c, depth, slot.picker(), text, id);
}

// The record of the local machine (1 to 8) as mp_local_player_slot finds
// it, inlined: the screen player where the network object does not match
// machines by their ids; else the record whose id is this machine's, or
// none (0).
int32_t local_slot(rc::Cpu& c, uint32_t depth) {
	if (!civ3::the_mp_object(c).unknown_1c()) return civ3::the_main_screen(c).screen_player();
	for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k)
		if (mp_player::record(c, k).id() == civ3::direct_at<civ3::net::layer_local_id>(c, depth)) return k;
	return 0;
}

} // namespace

void mp_session_load_art(rc::Cpu& c, MpSession self) {
	// The surface the art is read into, where the original's frame has it;
	// the calls go below it.
	constexpr uint32_t depth = 0x2cc;
	const Surface surface = Frame(c).local<Surface>(0x2c4);
	const Scenario scenario = civ3::the_scenario(c);
	const auto read = [&](uint32_t name, uint32_t flags) {
		const gaddr<char> path = direct_at<paths::scenario_resolve>(c, depth, scenario, gaddr<const char>(name), true);
		civ3::direct_at<civ3::engine::pcx_read>(c, depth, civ3::Surface(c, surface.addr), path.addr, 0, 0, 0x100,
			flags);
	};
	const auto cut = [&](const Sprite& sprite, int32_t x, int32_t y, int32_t w, int32_t h) {
		civ3::direct_at<civ3::engine::sprite_from_surface>(c, depth, civ3::Sprite(c, sprite.addr),
			civ3::Surface(c, surface.addr), x, y, w, h, 1, 1);
	};
	civ3::direct_at<civ3::engine::surface_construct>(c, depth, civ3::Surface(c, surface.addr));
	read(::source_literals::str_mp_setup_background.ptr().addr, 2);
	int32_t width = 0, height = 0;
	if (const uint32_t jgl = surface.jgl_surface()) {
		height = static_cast<int32_t>(engine::WindowSurface(c, jgl).height_at(c, depth));
		if (const uint32_t again = surface.jgl_surface())
			width = static_cast<int32_t>(engine::WindowSurface(c, again).width_at(c, depth));
	}
	cut(self.background(), 0, 0, width, height);
	civ3::direct_at<civ3::engine::surface_release>(c, depth, civ3::Surface(c, surface.addr));
	read(::civ3::source_literals::str_lobby_buttons.ptr().addr, 2);
	cut(self.ready_sprites()[0], 0, 0xbc, 0x18, 0x17);
	cut(self.ready_sprites()[1], 0, 0xec, 0x18, 0x17);
	cut(self.ready_sprites()[2], 0x19, 0xec, 0x18, 0x17);
	cut(self.unknown_sprites_25898()[0], 0, 0xbc, 0x18, 0x17);
	cut(self.unknown_sprites_25898()[1], 0, 0xd4, 0x18, 0x17);
	cut(self.unknown_sprites_25898()[2], 0x19, 0xd4, 0x18, 0x17);
	cut(self.unknown_sprites_2591c()[0], 0, 0xbc, 0x18, 0x17);
	civ3::direct_at<civ3::engine::surface_release>(c, depth, civ3::Surface(c, surface.addr));
	read(::source_literals::str_espionage_parts2.ptr().addr, 2);
	cut(self.unknown_sprites_2591c()[2], 0, 0, 0x18, 0x17);
	cut(self.unknown_sprites_2591c()[1], 0, 0x19, 0x18, 0x17);
	read(::civ3::source_literals::str_civilopedia_description_box.ptr().addr, 1);
	for (uint32_t k = 0; k < 3; ++k)
		(civ3::direct_at<civ3::engine::sprite_copy_surface>(c, depth, civ3::Sprite(c, self.limits_sprites()[k].addr),
			civ3::Surface(c, surface.addr), static_cast<int32_t>(1 + 0x67 * k), 1, 0x66, 0x11, 1, 1), civ3::previous_result(c));
	civ3::direct_at<civ3::engine::surface_release>(c, depth, civ3::Surface(c, surface.addr));
	civ3::direct_at<civ3::engine::surface_destruct>(c, depth, civ3::Surface(c, surface.addr));
}

namespace {

// The local player's row marked (own_row), as the run and the reset place
// it, mp_local_player_slot asked twice, inlined: nothing where the first
// finds none or the slot is none.
void place_own_row(rc::Cpu& c, MpSession self) {
	int32_t slot;
	if (!civ3::the_mp_object(c).unknown_1c()) {
		slot = civ3::the_main_screen(c).screen_player();
	} else {
		slot = 0;
		for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines) && !slot; ++k)
			if (mp_player::record(c, k).id() == civ3::direct<civ3::net::layer_local_id>(c)) slot = k;
		if (!slot) return;
	}
	if (slot <= 0) return;
	const int32_t row = local_slot(c, 0);
	const UiRect r = self.own_row();
	r.left() = 0x3c9;
	r.right() = 0x3e1;
	r.top() = 0x56 + MpSession::row_height * row;
	r.bottom() = 0x56 + MpSession::row_height * row + 0x17;
}

// The host's ready buttons, the second to the eighth, with the ready
// sprites, made closed.
void make_ready_buttons(rc::Cpu& c, MpSession self) {
	for (int32_t k = 1; k < 8; ++k) {
		const Button button = self.ready_buttons()[u32(k)];
		direct<button_create>(c, button, gaddr<const char>(0), k, 0x3a7, 0x9c + MpSession::row_height * (k - 1), 0x18, 0x17,
		                      gaddr<void>(self.addr), 0u);
		for (uint32_t s = 0; s < 3; ++s) button.images()[s] = self.ready_sprites()[s].addr;
		::civ3::Window(c, button.addr).close(c);
	}
}

} // namespace

void mp_session_place_own_row(rc::Cpu& c, MpSession self) { place_own_row(c, self); }

void mp_session_make_ready_buttons(rc::Cpu& c, MpSession self) {
	if (hosts(c, 0)) make_ready_buttons(c, self);
}

void mp_session_fill_civs(rc::Cpu& c, MpSession self) {
	for (int32_t k = 0; k < 8; ++k) {
		const MpSetupSlot slot = self.civs()[u32(k)];
		clear_choices(c, slot);
		civ3::temp_str(c).bytes()[0] = 0;
		int32_t civ = 1;
		for (; civ < civ_count(c); ++civ) {
			self.text().bytes()[0] = 0;
			const biq::Civilization record = civ3::the_scenario(c).civilizations()[u32(civ)];
			::civ3::Bytes(c, self.text().addr).strcpy(::civ3::Bytes(c, record.get_noun(c).addr));
			add(c, 0, slot, self.text().addr, civ);
		}
		set_text(c, self, label(c, 0, 0x478));
		add(c, 0, slot, self.text().addr, civ);
		civ3::direct_at<civ3::ui::picker_create>(c, 0, slot.picker(), 0x2ae,
			0x78 + MpSession::row_height * k, 0xea, 0x12c, civ3::Window(c, self.addr), 0);
		civ3::direct_at<civ3::engine::surface_set_font>(c, 0,
			civ3::Surface(c, slot.picker().field().form().surface().addr), civ3::DrawingFont(c, font(c, 0, 0xe)),
			civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0));
		slot.id() = MpSetupSlot::first_civ + k;
		// The rows' cursor on random's (the civilizations' count), inlined.
		const NameList rows = slot.picker().drop().box().base().rows();
		if (const uint32_t first = rows.first()) {
			rows.index() = 0;
			rows.cursor() = first;
			const int32_t count = rows.count();
			for (int32_t i = 0; i < count; ++i) {
				const NameNode node(c, rows.cursor());
				if (node.id() == civ_count(c)) break;
				rows.index() += 1;
				rows.cursor() = node.next();
			}
		}
		civ3::direct_at<civ3::ui::picker_reset>(c, 0, civ3::Picker(c, slot.addr));
		civ3::direct_at<civ3::ui::picker_select>(c, 0, civ3::Picker(c, slot.addr), civ_count(c));
	}
}


void mp_session_fill_settings(rc::Cpu& c, MpSession self) {
	const auto setting = [&](int32_t k) { return MpSetupSlot(self.settings()[u32(k)]); };
	for (int32_t k = 0; k < 11; ++k) clear_choices(c, setting(k));
	const auto add_label = [&](int32_t k, uint32_t offset, int32_t id) {
		add(c, 0, setting(k), set_text(c, self, label(c, 0, offset)), id);
	};
	// The game's types: Simultaneous Moves, Turn Based, Hotseat and Play
	// By Email, their ids those of mp_game_type (2 left out).
	for (int32_t id = 0; id < 5; ++id)
		if (id != 2) add_label(MpSetupSlot::game_type, 0x1e8 + 4 * u32(id), id);
	for (int32_t id = 0; id < 4; ++id) add_label(MpSetupSlot::game_mode, 0x198 + 4 * u32(id), id);
	for (int32_t id = 0; id < 3; ++id) add_label(MpSetupSlot::turn_timer, 0xc4 + 4 * u32(id), id);
	if (mp_setup::the_mp_setup(c).game_type() != 2) add_label(MpSetupSlot::turn_timer, 0x1e0, 3);
	// The world's sizes, by their records' names, and random (0x884) last.
	for (int32_t k = 0; k <= 5; ++k) {
		self.text().bytes()[0] = 0;
		const uint32_t name = k == 5 ? label(c, 0, 0x884)
		                             : civ3::the_scenario(c).world_sizes().get() + 0x54 * u32(k) + 0x24;
		::civ3::Bytes(c, self.text().addr).strcpy(::civ3::Bytes(c, name));
		add(c, 0, setting(MpSetupSlot::world_size), self.text().addr, k);
	}
	for (int32_t k = -1; k <= 4; ++k) add_label(MpSetupSlot::barbarians, k == 4 ? 0x884 : 0x81c + 4 * u32(k), k + 1);
	for (int32_t k = 0; k <= 3; ++k) add_label(MpSetupSlot::land_mass, k == 3 ? 0x884 : 0x844 - 4 * u32(k), k);
	for (int32_t k = 0; k <= 3; ++k) add_label(MpSetupSlot::water, k == 3 ? 0x884 : 0x830 + 4 * u32(k), k);
	for (int32_t k = 0; k <= 3; ++k) add_label(MpSetupSlot::climate, k == 3 ? 0x884 : 0x84c + 4 * u32(k), k);
	for (int32_t k = 0; k <= 3; ++k) add_label(MpSetupSlot::temperature, k == 3 ? 0x884 : 0x864 - 4 * u32(k), k);
	for (int32_t k = 0; k <= 3; ++k) add_label(MpSetupSlot::age, k == 3 ? 0x884 : 0x86c + 4 * u32(k), k);
	// The scenario's difficulties, by their records' names.
	for (int32_t k = 0; k < civ3::the_scenario(c).difficulty_count(); ++k) {
		self.text().bytes()[0] = 0;
		::civ3::Bytes(c, self.text().addr).strcpy(::civ3::Bytes(c, civ3::the_scenario(c).difficulties()[u32(k)].name().addr));
		add(c, 0, setting(MpSetupSlot::difficulty), self.text().addr, k);
	}
	for (int32_t k = 0; k < 11; ++k) {
		const MpSetupSlot slot = setting(k);
		civ3::direct_at<civ3::ui::picker_create>(c, 0, slot.picker(), 0x2c, 0xaa + 0x2d * k, 0x112,
			0x96, civ3::Window(c, self.addr), 0);
		civ3::direct_at<civ3::engine::surface_set_font>(c, 0,
			civ3::Surface(c, slot.picker().field().form().surface().addr), civ3::DrawingFont(c, font(c, 0, 0xe)),
			civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0));
		slot.id() = k;
		civ3::direct_at<civ3::ui::picker_reset>(c, 0, civ3::Picker(c, slot.addr));
	}
	direct<mp_session_fill_players>(c, self, 0);
	const int32_t chosen[11] = {0, 0, 1, 2, 1, 1, 1, 1, 1, 1, 2};
	for (int32_t k = 0; k < 11; ++k) civ3::direct_at<civ3::ui::picker_select>(c, 0,
		civ3::Picker(c, setting(k).addr), chosen[k]);
}

void mp_session_fill_players(rc::Cpu& c, MpSession self, int32_t) {
	const Surface surface = self.form().surface();
	const auto width = [&](uint32_t text) {
		return static_cast<int32_t>(civ3::direct_at<civ3::engine::surface_text_width>(c, 0,
			civ3::Surface(c, surface.addr), text));
	};
	// Whether the name fits the field with the ellipsis after it.
	const auto fits = [&] {
		const int32_t room = 0xfb - width(::civ3::source_literals::str_ellipsis.ptr().addr);
		return width(self.text().addr) <= room;
	};
	const int32_t type = mp_setup::the_mp_setup(c).game_type();
	for (int32_t k = 0; k < 8; ++k) {
		const MpSetupSlot slot = self.players()[u32(k)];
		const mp_player::Record record = mp_player::record(c, k + 1);
		clear_choices(c, slot);
		add(c, 0, slot, set_text(c, self, label(c, 0, 0x18c)), mp_player::open);
		add(c, 0, slot, set_text(c, self, label(c, 0, 0x190)), mp_player::closed);
		add(c, 0, slot, set_text(c, self, label(c, 0, 0x1e4)), mp_player::ai);
		if (type == 3 || type == 4) {
			self.text().bytes()[0] = 0;
			if (!record.name().get().empty()) {
				// The leader's name, cut to fit with the ellipsis.
				::civ3::Bytes(c, self.text().addr).strcpy(::civ3::Bytes(c, record.name().addr));
				if (!fits()) {
					if (!fits()) {
						do {
							const uint32_t length = static_cast<uint32_t>(::civ3::Bytes(c, self.text().addr).str().size());
							self.text().bytes()[length - 1] = 0;
						} while (!fits());
					}
					const uint32_t end = self.text().addr + static_cast<uint32_t>(::civ3::Bytes(c, self.text().addr).str().size());
					::civ3::Bytes(c, end).strcpy(::civ3::Bytes(c, ::civ3::source_literals::str_ellipsis.ptr().addr));
				}
			} else {
				::civ3::Bytes(c, self.text().addr).strcpy(::civ3::Bytes(c, label(c, 0, 0xa8)));
			}
			add(c, 0, slot, self.text().addr, mp_player::person);
		}
		civ3::direct_at<civ3::ui::picker_create>(c, 0, slot.picker(), 0x194,
			0x78 + MpSession::row_height * k, 0x111, 0x82, civ3::Window(c, self.addr), 0);
		civ3::direct_at<civ3::engine::surface_set_font>(c, 0,
			civ3::Surface(c, slot.picker().field().form().surface().addr), civ3::DrawingFont(c, font(c, 0, 0xe)),
			civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0));
		slot.id() = MpSetupSlot::first_player + k;
		civ3::direct_at<civ3::ui::picker_reset>(c, 0, civ3::Picker(c, slot.addr));
		civ3::direct_at<civ3::ui::picker_select>(c, 0, civ3::Picker(c, slot.addr), record.kind());
	}
}


uint8_t mp_session_set_up(rc::Cpu& c, MpSession self) {
	// The popup of a failed join, where the original's frame has it; the
	// calls go below it.
	constexpr uint32_t depth = 0x26d4;
	self.unknown_73f50() = -1;
	self.unknown_73f44() = -1;
	self.unknown_73f54() = -1;
	self.unknown_62112() = 0;
	self.redraw() = 0;
	self.result() = 0;
	self.unknown_ccc() = 0;
	self.unknown_ccf() = 0;
	self.unknown_62100() = 0;
	self.unknown_62101() = 0;
	self.unknown_62102() = 0;
	self.unknown_62103() = 0;
	self.unknown_6210d() = 0;
	self.unknown_ccd() = 1;
	self.unknown_6210e() = 0;
	self.unknown_6210f() = 0;
	self.unknown_62111() = 0;
	self.unknown_72e2c() = 0;
	const int32_t rects[5][4] = {{0x17d, 0x18f, 0x28f, 0x1a6}, {0x29f, 0x18f, 0x38b, 0x1a6}, {0x168, 0x1be, 0x3ec, 0x24e},
	                             {0x12, 0x25c, 0x3ec, 0x2c6}, {0x2a, 0x74, 0x13d, 0x90}};
	const auto set_rect = [](const UiRect& r, int32_t left, int32_t top, int32_t right, int32_t bottom) {
		r.left() = left;
		r.top() = top;
		r.right() = right;
		r.bottom() = bottom;
	};
	for (uint32_t k = 0; k < 5; ++k) set_rect(self.unknown_rects()[k], rects[k][0], rects[k][1], rects[k][2], rects[k][3]);
	set_rect(self.own_row(), 0, 0, 0, 0);
	for (uint32_t k = 0; k <= 8; ++k) {
		if (k != 8) {
			const int32_t top = 0x78 + MpSession::row_height * static_cast<int32_t>(k);
			set_rect(self.number_spots()[k], 0x172, top, 0x188, top + 0x16);
		}
		self.unknown_73f6c()[k] = 0;
		self.unknown_73f78()[k] = -1;
		self.unknown_73f58()[k] = 1;
		self.unknown_73f9c()[k] = 1;
		self.unknown_62113()[k] = 0;
		self.unknown_6211c()[k] = 0;
	}
	self.hosting() = 0;
	self.opened_at() = civ3::platform_at<platform::timer::milliseconds>(c, depth);
	if (hosts(c, depth)) self.unknown_73f6c()[1] = 1;
	// The chat's field across the foot of the screen, in the RGB555 colours
	// that the original picks after asking jgl (IsRGB565, pcx.h).
	const TextField field = self.chat_field();
	civ3::direct_at<civ3::ui::text_field_create>(c, depth, civ3::TextField(c, field.addr), 0x2c, 0x2d6, 0x376, 0x18,
		self.addr, 0);
	direct_at<text_field_set_text>(c, depth, field, gaddr<int8_t>(::civ3::source_literals::str_none.ptr().addr));
	civ3::direct_at<civ3::ui::text_field_set_limit>(c, depth, civ3::TextField(c, field.addr), 0x104);
	const uint32_t field_surface = field.form().surface().addr;
	field.background() = static_cast<int32_t>(0x80007fdbu);
	civ3::direct_at<civ3::engine::surface_set_style0>(c, depth, civ3::Surface(c, field_surface), 0x80000000u, ~0u,
		2, 2);
	field.frame_dark() = static_cast<int32_t>(0x800056b2u);
	field.frame_light() = static_cast<int32_t>(0x800056b2u);
	field.selected_text() = static_cast<int32_t>(0x80000000u);
	field.selected_background() = static_cast<int32_t>(0x80005b36u);
	::civ3::Window(c, field.addr).set_focus_at(c, depth, 1);
	field.padding() = 4;
	civ3::direct_at<civ3::engine::surface_set_font>(c, depth, civ3::Surface(c, field_surface),
		civ3::DrawingFont(c, font(c, depth, 0x10)), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0),
		civ3::DrawingFont(c, 0));
	::civ3::Window(c, field.addr).open_at(c, depth, 0);
	::civ3::Window(c, field.addr).refresh_at(c, depth);
	// The messages' and the rules' scroll bars.
	civ3::direct_at<civ3::ui::scroll_bar_create>(c, depth, civ3::ScrollBar(c, self.messages_bar().addr), 0x3d0,
		0x260, 0x16, 0x5e, self.addr, 0, 0);
	::civ3::Window(c, self.messages_bar().addr).close_at(c, depth);
	self.rules_scroll() = 0;
	civ3::direct_at<civ3::ui::scroll_bar_create>(c, depth, civ3::ScrollBar(c, self.rules_bar().addr), 0x3d0, 0x1c6,
		0x16, 0x82, self.addr, 1, 0);
	direct_at<scroll_bar_set_range>(c, depth, self.rules_bar(), 0, 4);
	direct_at<scroll_bar_set_position>(c, depth, self.rules_bar(), self.rules_scroll().get());
	::civ3::Window(c, self.rules_bar().addr).open_at(c, depth, 0);
	for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k) {
		self.unknown_62104()[u32(k)] = 0;
		mp_player::record(c, k).player() = k;
	}
	for (uint32_t k = 0; k < MpSession::messages_count; ++k) {
		self.messages()[k].bytes()[0] = 0;
		self.message_colors()[k] = 0;
		self.message_lines()[k] = -1;
	}
	self.unknown_73f3c() = -1;
	self.unknown_73f48() = -1;
	self.first_message() = 0;
	self.last_message() = 0;
	self.messages_scroll() = 0;
	// Game Limits, below the settings.
	const Button limits = self.limits_button();
	const int32_t w = self.limits_sprites()[0].width(), h = self.limits_sprites()[0].height();
	direct_at<button_create>(c, depth, limits, gaddr<const char>(label(c, depth, 0x8c)), 0x10, 0x7d, 0x299, w, h,
	                         gaddr<void>(self.addr), 0u);
	for (uint32_t k = 0; k < 3; ++k) limits.images()[k] = self.limits_sprites()[k].addr;
	civ3::direct_at<civ3::engine::surface_set_font>(c, depth,
		civ3::Surface(c, limits.control().form().surface().addr), civ3::DrawingFont(c, font(c, depth, 0xe)),
		civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0));
	::civ3::Window(c, limits.addr).refresh_at(c, depth);
	::civ3::Window(c, limits.addr).close_at(c, depth);
	::civ3::Window(c, limits.addr).open_at(c, depth, 0);
	// The host's rules: the new game's, or the scenario's where it has rules
	// or victory conditions of its own, the victory's bits apart.
	if (hosts(c, depth)) {
		const biq::GameSetup setup = civ3::the_scenario(c).game_setup();
		const NewGame new_game = the_new_game(c);
		Field<uint32_t> rules = mp_setup::the_mp_setup(c).rules();
		if (setup.default_victory_conditions() != 0 && setup.use_default_rules() != 0) {
			new_game.rules() &= ~0x20000u;
			rules = new_game.rules();
		} else {
			const uint32_t victory = setup.default_victory_conditions() != 0 ? new_game.rules() : setup.rules();
			const uint32_t other = setup.use_default_rules() != 0 ? new_game.rules() : setup.rules();
			rules = (victory & 0x1001f) | (other & 0x6ffe0);
		}
	}
	if (self.session_joining()) {
		uint8_t joined;
		if (::civ3::mp_join_pending(c).get())
			joined = civ3::direct_at<civ3::net::connect_direct>(c, depth,
				civ3::net::MpConnecting(c, civ3::the_mp_joining(c).addr), ::civ3::mp_join_name(c).addr, mp_join_connect(c).addr);
		else
			joined = civ3::direct_at<civ3::ui::mp_joining_run_address>(c, depth,
				::civ3::the_mp_joining(c), self.session_name().addr, u32(self.session_name_flag()));
		// The join's names forgotten: the name cleared, nothing appended to
		// the connection's (the original's strcat of "").
		const auto forget = [&] {
			::civ3::mp_join_name(c).bytes()[0] = 0;
			Bytes(c, mp_join_connect(c).addr).strcat(Bytes(c, ::civ3::source_literals::str_none.ptr().addr));
			::civ3::mp_join_direct(c) = 0;
			::civ3::mp_join_pending(c) = 0;
			self.session_joining() = 0;
		};
		if (!joined) {
			const GamePopup popup = Frame(c).local<GamePopup>(0x26c0);
			construct_game_popup(c, depth, popup);
			// This call selects the base table even when the popup has a derived vtable.
			using ReadScript = Code<int32_t(Popup, gaddr<const char>, gaddr<const char>, int32_t, uint32_t, uint32_t, uint32_t),
			                        Convention::thiscall>;
			const ReadScript read_script = Bytes(c, CIV3_VTABLE(popup_vtable).addr).at<ReadScript>(Popup::text_slot).get();
			read_script.at(c, depth, popup.popup(), script_path(c).addr,
			               ::civ3::source_literals::str_mp_connect_failed.ptr(), -1, 0, 0, 0);
			direct_at<popup_show>(c, depth, Popup(c, popup.addr), 0, 0);
			forget();
			constexpr GamePopupInlines inlines{Inline::none, Inline::once, Inline::none, Inline::none, Inline::none};
			destruct_game_popup<inlines>(c, depth, popup);
			return 0;
		}
		forget();
	}
	// A mode's victory (4 to 8) as the rules' bit of it, the others'
	// cleared.
	const int32_t mode = mp_setup::the_mp_setup(c).game_rules();
	if (mode != -1) {
		Field<uint32_t> rules = mp_setup::the_mp_setup(c).rules();
		rules &= 0xffff83ffu;
		if (u32(mode - 4) <= 4) rules |= 0x400u << u32(mode - 4);
	}
	// The close box.
	const Button close = self.close_button();
	direct_at<button_create>(c, depth, close, gaddr<const char>(0), 0x11, 0x3b8, 0x2ce, 0x48, 0x30, gaddr<void>(self.addr),
	                         0u);
	for (uint32_t k = 0; k < 3; ++k) close.images()[k] = advisor_close_sprites(c)[k].addr;
	set_text(c, self, label(c, depth, 0x6f0));
	direct_at<button_set_tooltip>(c, depth, close, gaddr<const char>(self.text().addr));
	::civ3::Window(c, close.addr).close_at(c, depth);
	return 1;
}

uint8_t mp_session_reset(rc::Cpu& c, MpSession self) {
	direct<mp_session_load_art>(c, self);
	const int32_t x = (civ3::the_scenario(c).screen_width() - 0x400) / 2;
	const int32_t y = (civ3::the_scenario(c).screen_height() - 0x300) / 2;
	civ3::direct_at<civ3::engine::window_create>(c, 0, civ3::Form(c, self.addr), x, y, 0x400, 0x300, 0, 0x20,
		civ3::Window(c, civ3::the_main_screen(c).addr), civ3::Window(c, 0), civ3::engine::WindowFrameMetrics(c, 0));
	if (!direct<mp_session_set_up>(c, self)) return 0;
	if (hosts(c, 0)) direct<mp_session_fill_settings>(c, self);
	if (hosts(c, 0)) make_ready_buttons(c, self);
	direct<mp_session_fill_civs>(c, self);
	place_own_row(c, self);
	return 1;
}

int32_t mp_session_run(rc::Cpu& c, MpSession self) {
	mp_setup::the_mp_setup(c).turn_timer() = civ3::the_mp_object(c).turn_timer().get();
	mp_setup::the_mp_setup(c).game_type() = civ3::the_mp_object(c).game_type().get();
	direct<game::reset>(c);
	if (::civ3::mp_email_chosen(c).get()) mp_setup::the_mp_setup(c).game_type() = 4;
	else if (::civ3::mp_hotseat_chosen(c).get()) mp_setup::the_mp_setup(c).game_type() = 3;
	direct<mp_session_load_art>(c, self);
	const int32_t y = (civ3::the_scenario(c).screen_height() - 0x300) / 2;
	const int32_t x = (civ3::the_scenario(c).screen_width() - 0x400) / 2;
	civ3::direct_at<civ3::engine::window_create>(c, 0, civ3::Form(c, self.addr), x, y, 0x400, 0x300, 0, 0x20,
		civ3::Window(c, civ3::the_main_screen(c).addr), civ3::Window(c, 0), civ3::engine::WindowFrameMetrics(c, 0));
	if (!direct<mp_session_set_up>(c, self)) return self.result();
	if (hosts(c, 0)) {
		direct<mp_session_fill_settings>(c, self);
		direct<mp_session_make_ready_buttons>(c, self);
	}
	direct<mp_session_fill_civs>(c, self);
	direct<mp_session_place_own_row>(c, self);
	if (hosts(c, 0)) self.hosting() = 1;
	// The game mode's picker on a scenario's, a loaded game's or a
	// tournament's, closed; with a loaded game's, the third player's slot
	// too [what: why the third].
	const int32_t mode = mp_setup::the_mp_setup(c).game_rules();
	if (mode >= 1 && mode <= 3) {
		const MpSetupSlot slot = self.settings()[MpSetupSlot::game_mode];
		civ3::direct_at<civ3::ui::picker_select>(c, 0, civ3::Picker(c, slot.addr), mode);
		::civ3::Window(c, slot.addr).close(c);
		if (mode == 2) ::civ3::Window(c, self.players()[2].addr).close(c);
	}
	direct<window_open>(c, self.form().window(), 0u);
	::civ3::Window(c, self.addr).open(c, 0);
	::civ3::Window(c, self.close_button().addr).open(c, 0);
	civ3::direct<civ3::ui::close_popups>(c, false);
	::civ3::Window(c, self.addr).run(c, 0, 0, 0);
	::civ3::Window(c, self.addr).close(c);
	civ3::direct<civ3::engine::sprite_release>(c, civ3::Sprite(c, self.background().addr));
	the_new_game(c).rules() = mp_setup::the_mp_setup(c).rules() & ~0x20000u;
	const biq::GameSetup setup = civ3::the_scenario(c).game_setup();
	if (setup.default_victory_conditions() == 0 || setup.use_default_rules() == 0) direct<prefs::read_setup>(c, 0);
	else direct<prefs::write_setup>(c);
	civ3::the_mp_object(c).game_type() = mp_setup::the_mp_setup(c).game_type().get();
	civ3::the_mp_object(c).turn_timer() = mp_setup::the_mp_setup(c).turn_timer().get();
	mp_setup::the_mp_setup(c).ai_patrol() = civ3::the_game(c).ai_patrol().get();
	if (const uint32_t peer = ::civ3::gamespy_peer(c).get()) {
		civ3::direct<civ3::gamespy::peer_shutdown>(c, peer);
		::civ3::gamespy_peer_flag(c) = 0;
		::civ3::gamespy_peer(c) = 0;
	}
	::civ3::mp_join_name(c).bytes()[0] = 0;
	Bytes(c, mp_join_connect(c).addr).strcat(Bytes(c, ::civ3::source_literals::str_none.ptr().addr));
	::civ3::mp_join_direct(c) = 0;
	::civ3::mp_join_pending(c) = 0;
	const int32_t result = self.result();
	self.session_joining() = 0;
	if (result != 1) {
		direct<scenario::load_default>(c, civ3::the_scenario(c), false);
		direct<game::reset>(c);
		civ3::direct_at<civ3::net::reset>(c, 0, civ3::the_mp_object(c));
		civ3::the_main_screen(c).loading() = 0;
	}
	return self.result();
}

} // namespace civ3::ui

CIV3_ADAPTER(mp_session_load_art, civ3::ui::mp_session_load_art);
CIV3_ADAPTER(mp_session_make_ready_buttons, civ3::ui::mp_session_make_ready_buttons);
CIV3_ADAPTER(mp_session_place_own_row, civ3::ui::mp_session_place_own_row);
CIV3_ADAPTER(mp_session_fill_civs, civ3::ui::mp_session_fill_civs);
CIV3_ADAPTER(mp_session_fill_settings, civ3::ui::mp_session_fill_settings);
CIV3_ADAPTER(mp_session_fill_players, civ3::ui::mp_session_fill_players);
CIV3_ADAPTER(mp_session_set_up, civ3::ui::mp_session_set_up);
CIV3_ADAPTER(mp_session_reset, civ3::ui::mp_session_reset);
CIV3_ADAPTER(mp_session_run, civ3::ui::mp_session_run);
