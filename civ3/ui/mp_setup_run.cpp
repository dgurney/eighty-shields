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

gaddr<char> label(rc::Cpu& c, uint32_t depth, uint32_t offset) {
	return civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
		civ3::the_text_buffer(c), civ3::text_labels(c)[(offset) / 4].get());
}

bool hosts(rc::Cpu& c, uint32_t depth) { return static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer_host>(c,
	depth)) != 0; }

DrawingFont font(rc::Cpu& c, uint32_t depth, int32_t size) { return civ3::ui::font_get_at(c, depth, size, 0, 0); }

// The screen's text set to `text`: its first byte cleared, then the text
// appended, as the originals' inlined strcpy and strcat.
gaddr<char> set_text(rc::Cpu& c, MpSession self, gaddr<const char> text) {
	self.text().bytes()[0] = 0;
	civ3::bytes_of(self.text()).strcpy(::civ3::Bytes(c, text));
	return self.text().ptr();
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

void add(rc::Cpu& c, uint32_t depth, const MpSetupSlot& slot, gaddr<char> text, int32_t id) {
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
	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	const Scenario scenario = civ3::the_scenario(c);
	const auto read = [&](gaddr<const char> name, uint32_t flags) {
		const gaddr<char> path = direct_at<paths::scenario_resolve>(c, depth, scenario, gaddr<const char>(name), true);
		civ3::direct_at<civ3::engine::pcx_read>(c, depth, surface, path, civ3::Palette::none(c), 0, 0x100,
			flags);
	};
	const auto cut = [&](const Sprite& sprite, int32_t x, int32_t y, int32_t w, int32_t h) {
		civ3::direct_at<civ3::engine::sprite_from_surface>(c, depth, sprite,
			surface, x, y, w, h, 1, 1);
	};
	civ3::direct_at<civ3::engine::surface_construct>(c, depth, surface);
	read(::source_literals::str_mp_setup_background.ptr(), 2);
	int32_t width = 0, height = 0;
	if (const engine::WindowSurface jgl = surface.jgl_surface()->as<engine::WindowSurface>()) {
		height = static_cast<int32_t>(jgl.height_at(c, depth));
		if (const engine::WindowSurface again = surface.jgl_surface()->as<engine::WindowSurface>())
			width = static_cast<int32_t>(again.width_at(c, depth));
	}
	cut(self.background(), 0, 0, width, height);
	civ3::direct_at<civ3::engine::surface_release>(c, depth, surface);
	read(::civ3::source_literals::str_lobby_buttons.ptr(), 2);
	cut(self.ready_sprites()[0], 0, 0xbc, 0x18, 0x17);
	cut(self.ready_sprites()[1], 0, 0xec, 0x18, 0x17);
	cut(self.ready_sprites()[2], 0x19, 0xec, 0x18, 0x17);
	cut(self.unknown_sprites_25898()[0], 0, 0xbc, 0x18, 0x17);
	cut(self.unknown_sprites_25898()[1], 0, 0xd4, 0x18, 0x17);
	cut(self.unknown_sprites_25898()[2], 0x19, 0xd4, 0x18, 0x17);
	cut(self.unknown_sprites_2591c()[0], 0, 0xbc, 0x18, 0x17);
	civ3::direct_at<civ3::engine::surface_release>(c, depth, surface);
	read(::source_literals::str_espionage_parts2.ptr(), 2);
	cut(self.unknown_sprites_2591c()[2], 0, 0, 0x18, 0x17);
	cut(self.unknown_sprites_2591c()[1], 0, 0x19, 0x18, 0x17);
	read(::civ3::source_literals::str_civilopedia_description_box.ptr(), 1);
	for (uint32_t k = 0; k < 3; ++k)
		civ3::direct_at<civ3::engine::sprite_copy_surface>(c, depth, self.limits_sprites()[k],
			surface, static_cast<int32_t>(1 + 0x67 * k), 1, 0x66, 0x11, 1, 1);
	civ3::direct_at<civ3::engine::surface_release>(c, depth, surface);
	civ3::direct_at<civ3::engine::surface_destruct>(c, depth, surface);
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
		direct<button_create>(c, button, gaddr<const char>(nullptr), k, 0x3a7, 0x9c + MpSession::row_height * (k - 1), 0x18, 0x17,
		                      self.ptr(), 0u);
		for (uint32_t s = 0; s < 3; ++s) button.images()[s] = self.ready_sprites()[s];
		button.as<::civ3::Window>().close(c);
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
			civ3::bytes_of(self.text()).strcpy(::civ3::Bytes(c, record.get_noun(c)));
			add(c, 0, slot, self.text().ptr(), civ);
		}
		set_text(c, self, label(c, 0, 0x478));
		add(c, 0, slot, self.text().ptr(), civ);
		civ3::direct_at<civ3::ui::picker_create>(c, 0, slot.picker(), 0x2ae,
			0x78 + MpSession::row_height * k, 0xea, 0x12c, self.as<civ3::Window>(), 0);
		civ3::direct_at<civ3::engine::surface_set_font>(c, 0,
			slot.picker().field().form().surface(), font(c, 0, 0xe),
			civ3::DrawingFont::none(c), civ3::DrawingFont::none(c), civ3::DrawingFont::none(c));
		slot.id() = MpSetupSlot::first_civ + k;
		// The rows' cursor on random's (the civilizations' count), inlined.
		const NameList rows = slot.picker().drop().box().base().rows();
		if (const gaddr<NameNode> first = rows.first()) {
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
		civ3::direct_at<civ3::ui::picker_reset>(c, 0, slot.as<civ3::Picker>());
		civ3::direct_at<civ3::ui::picker_select>(c, 0, slot.as<civ3::Picker>(), civ_count(c));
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
		const gaddr<char> name = k == 5 ? label(c, 0, 0x884)
		                                : civ3::the_scenario(c).world_sizes()[u32(k)].name().ptr();
		civ3::bytes_of(self.text()).strcpy(::civ3::Bytes(c, name));
		add(c, 0, setting(MpSetupSlot::world_size), self.text().ptr(), k);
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
		civ3::bytes_of(self.text()).strcpy(civ3::bytes_of(civ3::the_scenario(c).difficulties()[u32(k)].name()));
		add(c, 0, setting(MpSetupSlot::difficulty), self.text().ptr(), k);
	}
	for (int32_t k = 0; k < 11; ++k) {
		const MpSetupSlot slot = setting(k);
		civ3::direct_at<civ3::ui::picker_create>(c, 0, slot.picker(), 0x2c, 0xaa + 0x2d * k, 0x112,
			0x96, self.as<civ3::Window>(), 0);
		civ3::direct_at<civ3::engine::surface_set_font>(c, 0,
			slot.picker().field().form().surface(), font(c, 0, 0xe),
			civ3::DrawingFont::none(c), civ3::DrawingFont::none(c), civ3::DrawingFont::none(c));
		slot.id() = k;
		civ3::direct_at<civ3::ui::picker_reset>(c, 0, slot.as<civ3::Picker>());
	}
	direct<mp_session_fill_players>(c, self, 0);
	const int32_t chosen[11] = {0, 0, 1, 2, 1, 1, 1, 1, 1, 1, 2};
	for (int32_t k = 0; k < 11; ++k) civ3::direct_at<civ3::ui::picker_select>(c, 0,
		setting(k).as<civ3::Picker>(), chosen[k]);
}

void mp_session_fill_players(rc::Cpu& c, MpSession self, int32_t) {
	const Surface surface = self.form().surface();
	const auto width = [&](gaddr<const char> text) {
		return static_cast<int32_t>(civ3::direct_at<civ3::engine::surface_text_width>(c, 0,
			surface, text));
	};
	// Whether the name fits the field with the ellipsis after it.
	const auto fits = [&] {
		const int32_t room = 0xfb - width(::civ3::source_literals::str_ellipsis.ptr());
		return width(self.text().ptr()) <= room;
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
				civ3::bytes_of(self.text()).strcpy(civ3::bytes_of(record.name()));
				if (!fits()) {
					if (!fits()) {
						do {
							const uint32_t length = static_cast<uint32_t>(civ3::bytes_of(self.text()).str().size());
							self.text().bytes()[length - 1] = 0;
						} while (!fits());
					}
					const gaddr<char> end = self.text().ptr() + static_cast<uint32_t>(civ3::bytes_of(self.text()).str().size());
					::civ3::Bytes(c, end).strcpy(::civ3::Bytes(c, ::civ3::source_literals::str_ellipsis.ptr()));
				}
			} else {
				civ3::bytes_of(self.text()).strcpy(::civ3::Bytes(c, label(c, 0, 0xa8)));
			}
			add(c, 0, slot, self.text().ptr(), mp_player::person);
		}
		civ3::direct_at<civ3::ui::picker_create>(c, 0, slot.picker(), 0x194,
			0x78 + MpSession::row_height * k, 0x111, 0x82, self.as<civ3::Window>(), 0);
		civ3::direct_at<civ3::engine::surface_set_font>(c, 0,
			slot.picker().field().form().surface(), font(c, 0, 0xe),
			civ3::DrawingFont::none(c), civ3::DrawingFont::none(c), civ3::DrawingFont::none(c));
		slot.id() = MpSetupSlot::first_player + k;
		civ3::direct_at<civ3::ui::picker_reset>(c, 0, slot.as<civ3::Picker>());
		civ3::direct_at<civ3::ui::picker_select>(c, 0, slot.as<civ3::Picker>(), record.kind());
	}
}


uint8_t mp_session_set_up(rc::Cpu& c, MpSession self) {
	// The popup of a failed join, where the original's frame has it; the
	// calls go below it.
	constexpr uint32_t depth = 0x26d4;
	self.unknown_73f50() = -1;
	self.unknown_73f44() = -1;
	self.countdown_seconds() = -1;
	self.custom_rules() = 0;
	self.redraw() = 0;
	self.result() = 0;
	self.from_save() = 0;
	self.sends_scenario() = 0;
	self.unknown_62100() = 0;
	self.unknown_62101() = 0;
	self.unknown_62102() = 0;
	self.unknown_62103() = 0;
	self.counting_down() = 0;
	self.unknown_ccd() = 1;
	self.setup_changed() = 0;
	self.unknown_6210f() = 0;
	self.leaving() = 0;
	self.setup_load_path().bytes()[0] = 0;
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
		self.joined()[k] = 0;
		self.joined_at()[k] = -1;
		self.owes_record()[k] = 1;
		self.ready()[k] = 1;
		self.owes_scenario()[k] = 0;
		self.owes_save_query()[k] = 0;
	}
	self.hosting() = 0;
	self.opened_at() = civ3::platform_at<platform::timer::milliseconds>(c, depth);
	if (hosts(c, depth)) self.joined()[1] = 1;
	// The chat's field across the foot of the screen, in the RGB555 colours
	// that the original picks after asking jgl (IsRGB565, pcx.h).
	const TextField field = self.chat_field();
	civ3::direct_at<civ3::ui::text_field_create>(c, depth, field, 0x2c, 0x2d6, 0x376, 0x18,
		self.as<civ3::Window>(), 0);
	direct_at<text_field_set_text>(c, depth, field, ::civ3::source_literals::str_none.ptr().as<int8_t>());
	civ3::direct_at<civ3::ui::text_field_set_limit>(c, depth, field, 0x104);
	const Surface field_surface = field.form().surface();
	field.background() = static_cast<int32_t>(0x80007fdbu);
	civ3::direct_at<civ3::engine::surface_set_style0>(c, depth, field_surface, 0x80000000u, ~0u,
		2, 2);
	field.frame_dark() = static_cast<int32_t>(0x800056b2u);
	field.frame_light() = static_cast<int32_t>(0x800056b2u);
	field.selected_text() = static_cast<int32_t>(0x80000000u);
	field.selected_background() = static_cast<int32_t>(0x80005b36u);
	field.as<::civ3::Window>().set_focus_at(c, depth, 1);
	field.padding() = 4;
	civ3::direct_at<civ3::engine::surface_set_font>(c, depth, field_surface,
		font(c, depth, 0x10), civ3::DrawingFont::none(c), civ3::DrawingFont::none(c),
		civ3::DrawingFont::none(c));
	field.as<::civ3::Window>().open_at(c, depth, 0);
	field.as<::civ3::Window>().refresh_at(c, depth);
	// The messages' and the rules' scroll bars.
	civ3::direct_at<civ3::ui::scroll_bar_create>(c, depth, self.messages_bar(), 0x3d0,
		0x260, 0x16, 0x5e, self.as<civ3::Window>().ptr(), 0, 0);
	self.messages_bar().as<::civ3::Window>().close_at(c, depth);
	self.rules_scroll() = 0;
	civ3::direct_at<civ3::ui::scroll_bar_create>(c, depth, self.rules_bar(), 0x3d0, 0x1c6,
		0x16, 0x82, self.as<civ3::Window>().ptr(), 1, 0);
	direct_at<scroll_bar_set_range>(c, depth, self.rules_bar(), 0, 4);
	direct_at<scroll_bar_set_position>(c, depth, self.rules_bar(), self.rules_scroll().get());
	self.rules_bar().as<::civ3::Window>().open_at(c, depth, 0);
	for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k) {
		self.owes_files()[u32(k)] = 0;
		mp_player::record(c, k).player() = k;
	}
	for (uint32_t k = 0; k < MpSession::messages_count; ++k) {
		self.messages()[k].bytes()[0] = 0;
		self.message_colors()[k] = 0;
		self.message_lines()[k] = -1;
	}
	self.unknown_73f3c() = -1;
	self.countdown_began() = -1;
	self.first_message() = 0;
	self.last_message() = 0;
	self.messages_scroll() = 0;
	// Game Limits, below the settings.
	const Button limits = self.limits_button();
	const int32_t w = self.limits_sprites()[0].width(), h = self.limits_sprites()[0].height();
	direct_at<button_create>(c, depth, limits, gaddr<const char>(label(c, depth, 0x8c)), 0x10, 0x7d, 0x299, w, h,
	                         self.ptr(), 0u);
	for (uint32_t k = 0; k < 3; ++k) limits.images()[k] = self.limits_sprites()[k];
	civ3::direct_at<civ3::engine::surface_set_font>(c, depth,
		limits.control().form().surface(), font(c, depth, 0xe),
		civ3::DrawingFont::none(c), civ3::DrawingFont::none(c), civ3::DrawingFont::none(c));
	limits.as<::civ3::Window>().refresh_at(c, depth);
	limits.as<::civ3::Window>().close_at(c, depth);
	limits.as<::civ3::Window>().open_at(c, depth, 0);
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
				civ3::the_mp_joining(c), ::civ3::mp_join_name(c).ptr(), mp_join_connect(c).ptr());
		else
			joined = civ3::direct_at<civ3::ui::mp_joining_run_address>(c, depth,
				::civ3::the_mp_joining(c), self.session_name().ptr(), u32(self.session_name_flag()));
		// The join's names forgotten: the name cleared, nothing appended to
		// the connection's (the original's strcat of "").
		const auto forget = [&] {
			::civ3::mp_join_name(c).bytes()[0] = 0;
			civ3::bytes_of(mp_join_connect(c)).strcat(Bytes(c, ::civ3::source_literals::str_none.ptr()));
			::civ3::mp_join_direct(c) = 0;
			::civ3::mp_join_pending(c) = 0;
			self.session_joining() = 0;
		};
		if (!joined) {
			civ3::storage_t<GamePopup> popup_storage{};
			const GamePopup popup = civ3::local_view<GamePopup>(popup_storage);
			construct_game_popup(c, depth, popup);
			// This call selects the base table even when the popup has a derived vtable.
			using ReadScript = Code<int32_t(Popup, gaddr<const char>, gaddr<const char>, int32_t, uint32_t, uint32_t, uint32_t),
			                        Convention::thiscall>;
			const ReadScript read_script = civ3::class_method<int32_t(Popup, gaddr<const char>, gaddr<const char>, int32_t, uint32_t,
			                                                          uint32_t, uint32_t)>(c, CIV3_VTABLE(popup_vtable), Popup::text_slot);
			read_script.at(c, depth, popup.popup(), script_path(c).ptr(),
			               ::civ3::source_literals::str_mp_connect_failed.ptr(), -1, 0, 0, 0);
			direct_at<popup_show>(c, depth, popup.as<Popup>(), 0, 0);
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
	direct_at<button_create>(c, depth, close, gaddr<const char>(nullptr), 0x11, 0x3b8, 0x2ce, 0x48, 0x30, self.ptr(),
	                         0u);
	for (uint32_t k = 0; k < 3; ++k) close.images()[k] = advisor_close_sprites(c)[k];
	set_text(c, self, label(c, depth, 0x6f0));
	direct_at<button_set_tooltip>(c, depth, close, self.text().ptr().as<const char>());
	close.as<::civ3::Window>().close_at(c, depth);
	return 1;
}

uint8_t mp_session_reset(rc::Cpu& c, MpSession self) {
	direct<mp_session_load_art>(c, self);
	const int32_t x = (civ3::the_scenario(c).screen_width() - 0x400) / 2;
	const int32_t y = (civ3::the_scenario(c).screen_height() - 0x300) / 2;
	civ3::direct_at<civ3::engine::window_create>(c, 0, self.as<civ3::Form>(), x, y, 0x400, 0x300, nullptr, 0x20,
		civ3::the_main_screen(c).as<civ3::Window>(), civ3::Window::none(c), civ3::engine::WindowFrameMetrics::none(c));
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
	civ3::direct_at<civ3::engine::window_create>(c, 0, self.as<civ3::Form>(), x, y, 0x400, 0x300, nullptr, 0x20,
		civ3::the_main_screen(c).as<civ3::Window>(), civ3::Window::none(c), civ3::engine::WindowFrameMetrics::none(c));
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
		civ3::direct_at<civ3::ui::picker_select>(c, 0, slot.as<civ3::Picker>(), mode);
		slot.as<::civ3::Window>().close(c);
		if (mode == 2) self.players()[2].as<::civ3::Window>().close(c);
	}
	direct<window_open>(c, self.form().window(), 0u);
	self.as<::civ3::Window>().open(c, 0);
	self.close_button().as<::civ3::Window>().open(c, 0);
	civ3::direct<civ3::ui::close_popups>(c, false);
	self.as<::civ3::Window>().run(c, 0, 0, 0);
	self.as<::civ3::Window>().close(c);
	civ3::direct<civ3::engine::sprite_release>(c, self.background());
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
	civ3::bytes_of(mp_join_connect(c)).strcat(Bytes(c, ::civ3::source_literals::str_none.ptr()));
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
