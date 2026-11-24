// The setup screen's reset and run from the main menu, its set-up, art and
// pickers' choices (civ3/include/civ3/ui/mp_setup_screen.h).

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
#include "civ3/guest/override.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/name_list.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/ui/text_field.h"

CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(surface_release);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(surface_text_width);
CIV3_HAND_WRITTEN(pcx_read);
CIV3_HAND_WRITTEN(sprite_from_surface);
CIV3_HAND_WRITTEN(sprite_copy_surface);
CIV3_HAND_WRITTEN(sprite_release);
CIV3_HAND_WRITTEN(font_get);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(text_field_create);
CIV3_HAND_WRITTEN(text_field_set_limit);
CIV3_HAND_WRITTEN(scroll_bar_create);
CIV3_HAND_WRITTEN(picker_add);
CIV3_HAND_WRITTEN(picker_create);
CIV3_HAND_WRITTEN(picker_reset);
CIV3_HAND_WRITTEN(picker_select);
CIV3_HAND_WRITTEN(window_create);
CIV3_HAND_WRITTEN(close_popups);
CIV3_HAND_WRITTEN(gamespy_peer_shutdown);
CIV3_HAND_WRITTEN(is_multiplayer_host);
CIV3_HAND_WRITTEN(mp_reset);
CIV3_HAND_WRITTEN(mp_layer_local_id);
CIV3_HAND_WRITTEN(mp_connect_direct);
CIV3_HAND_WRITTEN(mp_joining_run_address);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

uint32_t label(rc::Cpu& c, uint32_t depth, uint32_t offset) {
	return method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer,
	                 {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + offset)});
}

bool hosts(rc::Cpu& c, uint32_t depth) { return static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer_host)) != 0; }

uint32_t font(rc::Cpu& c, uint32_t depth, int32_t size) { return call_at(c, depth, civ3_font_get, {u32(size), 0, 0}); }

// The screen's text set to `text`: its first byte cleared, then the text
// appended, as the originals' inlined strcpy and strcat.
uint32_t set_text(rc::Cpu& c, MpSession self, uint32_t text) {
	self.text().bytes()[0] = 0;
	copy_str(c, self.text().addr, text);
	return self.text().addr;
}

int32_t civ_count(const rc::Cpu& c) { return Field<int32_t>(c.mem, globals::scenario_civilization_count); }

// A picker's drop list, and its choices cleared, as the screen's fills
// inline it: the rows emptied, no row selected, and the list's top and
// lines back to 0.
ListBox drop_list(rc::Cpu& c, const MpSetupSlot& slot) { return {c.mem, slot.addr + Picker::drop_list_at}; }
void clear_choices(rc::Cpu& c, const MpSetupSlot& slot) {
	const ListBox list = drop_list(c, slot);
	direct<name_list_clear>(c, list.base().rows());
	list.base().selected() = 0;
	list.top() = 0;
	list.lines() = 0;
}

void add(rc::Cpu& c, uint32_t depth, const MpSetupSlot& slot, uint32_t text, int32_t id) {
	method_at(c, depth, civ3_picker_add, slot.addr, {text, u32(id)});
}

// The record of the local machine (1 to 8) as mp_local_player_slot finds
// it, inlined: the screen player where the network object does not match
// machines by their ids; else the record whose id is this machine's, or
// none (0).
int32_t local_slot(rc::Cpu& c, uint32_t depth) {
	if (!the_mp_object(c).unknown_1c()) return Field<int32_t>(c.mem, globals::screen_player);
	for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k)
		if (mp_player::record(c, k).id() == call_at(c, depth, civ3_mp_layer_local_id)) return k;
	return 0;
}

} // namespace

void mp_session_load_art(rc::Cpu& c, MpSession self) {
	// The surface the art is read into, where the original's frame has it;
	// the calls go below it.
	constexpr uint32_t depth = 0x2cc;
	const Surface surface(c, c.esp - 0x2c4);
	const Scenario scenario = the_scenario(c);
	const auto read = [&](uint32_t name, uint32_t flags) {
		const gaddr<char> path = direct_at<paths::scenario_resolve>(c, depth, scenario, gaddr<const char>(name), true);
		method_at(c, depth, civ3_pcx_read, surface.addr, {path.addr, 0, 0, 0x100, flags});
	};
	const auto cut = [&](const Sprite& sprite, int32_t x, int32_t y, int32_t w, int32_t h) {
		method_at(c, depth, civ3_sprite_from_surface, sprite.addr, {surface.addr, u32(x), u32(y), u32(w), u32(h), 1, 1});
	};
	method_at(c, depth, civ3_surface_construct, surface.addr);
	read(globals::str_mp_setup_background, 2);
	int32_t width = 0, height = 0;
	if (const uint32_t jgl = surface.jgl_surface()) {
		height = static_cast<int32_t>(virtual_at(c, depth, jgl, jgl_surface::height));
		if (const uint32_t again = surface.jgl_surface())
			width = static_cast<int32_t>(virtual_at(c, depth, again, jgl_surface::width));
	}
	cut(self.background(), 0, 0, width, height);
	method_at(c, depth, civ3_surface_release, surface.addr);
	read(globals::str_lobby_buttons, 2);
	cut(self.ready_sprites()[0], 0, 0xbc, 0x18, 0x17);
	cut(self.ready_sprites()[1], 0, 0xec, 0x18, 0x17);
	cut(self.ready_sprites()[2], 0x19, 0xec, 0x18, 0x17);
	cut(self.unknown_sprites_25898()[0], 0, 0xbc, 0x18, 0x17);
	cut(self.unknown_sprites_25898()[1], 0, 0xd4, 0x18, 0x17);
	cut(self.unknown_sprites_25898()[2], 0x19, 0xd4, 0x18, 0x17);
	cut(self.unknown_sprites_2591c()[0], 0, 0xbc, 0x18, 0x17);
	method_at(c, depth, civ3_surface_release, surface.addr);
	read(globals::str_espionage_parts2, 2);
	cut(self.unknown_sprites_2591c()[2], 0, 0, 0x18, 0x17);
	cut(self.unknown_sprites_2591c()[1], 0, 0x19, 0x18, 0x17);
	read(globals::str_civilopedia_description_box, 1);
	for (uint32_t k = 0; k < 3; ++k)
		method_at(c, depth, civ3_sprite_copy_surface, self.limits_sprites()[k].addr,
		          {surface.addr, 1 + 0x67 * k, 1, 0x66, 0x11, 1, 1});
	method_at(c, depth, civ3_surface_release, surface.addr);
	method_at(c, depth, civ3_surface_destruct, surface.addr);
}

namespace {

// The local player's row marked (own_row), as the run and the reset place
// it, mp_local_player_slot asked twice, inlined: nothing where the first
// finds none or the slot is none.
void place_own_row(rc::Cpu& c, MpSession self) {
	int32_t slot;
	if (!the_mp_object(c).unknown_1c()) {
		slot = Field<int32_t>(c.mem, globals::screen_player);
	} else {
		slot = 0;
		for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines) && !slot; ++k)
			if (mp_player::record(c, k).id() == call(c, civ3_mp_layer_local_id)) slot = k;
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
		call_virtual(c, button.addr, Window::close_slot);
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
		Field<uint8_t>(c.mem, globals::temp_str) = 0;
		int32_t civ = 1;
		for (; civ < civ_count(c); ++civ) {
			self.text().bytes()[0] = 0;
			const uint32_t record = rc::rd32(c.mem, globals::scenario_civilizations) + 0x974 * u32(civ);
			copy_str(c, self.text().addr, call_virtual(c, record, 0x18));
			add(c, 0, slot, self.text().addr, civ);
		}
		set_text(c, self, label(c, 0, 0x478));
		add(c, 0, slot, self.text().addr, civ);
		method_at(c, 0, civ3_picker_create, slot.addr, {0x2ae, u32(0x78 + MpSession::row_height * k), 0xea, 0x12c, self.addr, 0});
		method_at(c, 0, civ3_surface_set_font, slot.picker().field().form().surface().addr, {font(c, 0, 0xe), 0, 0, 0});
		slot.id() = MpSetupSlot::first_civ + k;
		// The rows' cursor on random's (the civilizations' count), inlined.
		const NameList rows = drop_list(c, slot).base().rows();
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
		method_at(c, 0, civ3_picker_reset, slot.addr);
		method_at(c, 0, civ3_picker_select, slot.addr, {u32(civ_count(c))});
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
		                             : rc::rd32(c.mem, globals::scenario_world_sizes) + 0x54 * u32(k) + 0x24;
		copy_str(c, self.text().addr, name);
		add(c, 0, setting(MpSetupSlot::world_size), self.text().addr, k);
	}
	for (int32_t k = -1; k <= 4; ++k) add_label(MpSetupSlot::barbarians, k == 4 ? 0x884 : 0x81c + 4 * u32(k), k + 1);
	for (int32_t k = 0; k <= 3; ++k) add_label(MpSetupSlot::land_mass, k == 3 ? 0x884 : 0x844 - 4 * u32(k), k);
	for (int32_t k = 0; k <= 3; ++k) add_label(MpSetupSlot::water, k == 3 ? 0x884 : 0x830 + 4 * u32(k), k);
	for (int32_t k = 0; k <= 3; ++k) add_label(MpSetupSlot::climate, k == 3 ? 0x884 : 0x84c + 4 * u32(k), k);
	for (int32_t k = 0; k <= 3; ++k) add_label(MpSetupSlot::temperature, k == 3 ? 0x884 : 0x864 - 4 * u32(k), k);
	for (int32_t k = 0; k <= 3; ++k) add_label(MpSetupSlot::age, k == 3 ? 0x884 : 0x86c + 4 * u32(k), k);
	// The scenario's difficulties, by their records' names.
	for (int32_t k = 0; k < Field<int32_t>(c.mem, globals::scenario_difficulty_count); ++k) {
		self.text().bytes()[0] = 0;
		copy_str(c, self.text().addr, rc::rd32(c.mem, globals::scenario_difficulties) + 0x7c * u32(k) + 4);
		add(c, 0, setting(MpSetupSlot::difficulty), self.text().addr, k);
	}
	for (int32_t k = 0; k < 11; ++k) {
		const MpSetupSlot slot = setting(k);
		method_at(c, 0, civ3_picker_create, slot.addr, {0x2c, u32(0xaa + 0x2d * k), 0x112, 0x96, self.addr, 0});
		method_at(c, 0, civ3_surface_set_font, slot.picker().field().form().surface().addr, {font(c, 0, 0xe), 0, 0, 0});
		slot.id() = k;
		method_at(c, 0, civ3_picker_reset, slot.addr);
	}
	direct<mp_session_fill_players>(c, self, 0);
	const int32_t chosen[11] = {0, 0, 1, 2, 1, 1, 1, 1, 1, 1, 2};
	for (int32_t k = 0; k < 11; ++k) method_at(c, 0, civ3_picker_select, setting(k).addr, {u32(chosen[k])});
}

void mp_session_fill_players(rc::Cpu& c, MpSession self, int32_t) {
	const Surface surface = self.form().surface();
	const auto width = [&](uint32_t text) {
		return static_cast<int32_t>(method_at(c, 0, civ3_surface_text_width, surface.addr, {text}));
	};
	// Whether the name fits the field with the ellipsis after it.
	const auto fits = [&] {
		const int32_t room = 0xfb - width(globals::str_ellipsis);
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
				copy_str(c, self.text().addr, record.name().addr);
				if (!fits()) {
					if (!fits()) {
						do {
							const uint32_t length = static_cast<uint32_t>(std::strlen(ptr(c, self.text().addr)));
							self.text().bytes()[length - 1] = 0;
						} while (!fits());
					}
					const uint32_t end = self.text().addr + static_cast<uint32_t>(std::strlen(ptr(c, self.text().addr)));
					copy_str(c, end, globals::str_ellipsis);
				}
			} else {
				copy_str(c, self.text().addr, label(c, 0, 0xa8));
			}
			add(c, 0, slot, self.text().addr, mp_player::person);
		}
		method_at(c, 0, civ3_picker_create, slot.addr,
		          {0x194, u32(0x78 + MpSession::row_height * k), 0x111, 0x82, self.addr, 0});
		method_at(c, 0, civ3_surface_set_font, slot.picker().field().form().surface().addr, {font(c, 0, 0xe), 0, 0, 0});
		slot.id() = MpSetupSlot::first_player + k;
		method_at(c, 0, civ3_picker_reset, slot.addr);
		method_at(c, 0, civ3_picker_select, slot.addr, {u32(record.kind())});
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
	method_at(c, depth, civ3_text_field_create, field.addr, {0x2c, 0x2d6, 0x376, 0x18, self.addr, 0});
	direct_at<text_field_set_text>(c, depth, field, gaddr<int8_t>(globals::str_none));
	method_at(c, depth, civ3_text_field_set_limit, field.addr, {0x104});
	const uint32_t field_surface = field.addr + TextField::surface_at;
	field.background() = static_cast<int32_t>(0x80007fdbu);
	method_at(c, depth, civ3_surface_set_style0, field_surface, {0x80000000u, ~0u, 2, 2});
	field.frame_dark() = static_cast<int32_t>(0x800056b2u);
	field.frame_light() = static_cast<int32_t>(0x800056b2u);
	field.selected_text() = static_cast<int32_t>(0x80000000u);
	field.selected_background() = static_cast<int32_t>(0x80005b36u);
	virtual_at(c, depth, field.addr, Window::set_focus_slot, {1});
	field.padding() = 4;
	method_at(c, depth, civ3_surface_set_font, field_surface, {font(c, depth, 0x10), 0, 0, 0});
	virtual_at(c, depth, field.addr, Window::open_slot, {0});
	virtual_at(c, depth, field.addr, Window::refresh_slot);
	// The messages' and the rules' scroll bars.
	method_at(c, depth, civ3_scroll_bar_create, self.messages_bar().addr, {0x3d0, 0x260, 0x16, 0x5e, self.addr, 0, 0});
	virtual_at(c, depth, self.messages_bar().addr, Window::close_slot);
	self.rules_scroll() = 0;
	method_at(c, depth, civ3_scroll_bar_create, self.rules_bar().addr, {0x3d0, 0x1c6, 0x16, 0x82, self.addr, 1, 0});
	direct_at<scroll_bar_set_range>(c, depth, self.rules_bar(), 0, 4);
	direct_at<scroll_bar_set_position>(c, depth, self.rules_bar(), self.rules_scroll().get());
	virtual_at(c, depth, self.rules_bar().addr, Window::open_slot, {0});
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
	method_at(c, depth, civ3_surface_set_font, limits.control().form().surface().addr, {font(c, depth, 0xe), 0, 0, 0});
	virtual_at(c, depth, limits.addr, Window::refresh_slot);
	virtual_at(c, depth, limits.addr, Window::close_slot);
	virtual_at(c, depth, limits.addr, Window::open_slot, {0});
	// The host's rules: the new game's, or the scenario's where it has rules
	// or victory conditions of its own, the victory's bits apart.
	if (hosts(c, depth)) {
		const biq::GameSetup setup(c, globals::game_setup);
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
		if (rc::rd8(c.mem, globals::mp_join_pending))
			joined = static_cast<uint8_t>(method_at(c, depth, civ3_mp_connect_direct, globals::mp_connecting,
			                                        {globals::mp_join_name, globals::mp_join_connect}));
		else
			joined = static_cast<uint8_t>(method_at(c, depth, civ3_mp_joining_run_address, globals::mp_connecting,
			                                        {self.session_name().addr, u32(self.session_name_flag())}));
		// The join's names forgotten: the name cleared, nothing appended to
		// the connection's (the original's strcat of "").
		const auto forget = [&] {
			Field<uint8_t>(c.mem, globals::mp_join_name) = 0;
			copy_str(c, globals::mp_join_connect + static_cast<uint32_t>(std::strlen(ptr(c, globals::mp_join_connect))),
			         globals::str_none);
			Field<uint8_t>(c.mem, globals::mp_join_direct) = 0;
			Field<uint8_t>(c.mem, globals::mp_join_pending) = 0;
			self.session_joining() = 0;
		};
		if (!joined) {
			const GamePopup popup(c, c.esp - 0x26c0);
			construct_game_popup(c, depth, popup);
			c.ecx = popup.addr;
			call_indirect_at(c, depth, Field<uint32_t>(c.mem, globals::popup_vtable + Popup::text_slot),
			                 {globals::script_path, globals::str_mp_connect_failed, ~0u, 0, 0, 0});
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
	for (uint32_t k = 0; k < 3; ++k) close.images()[k] = globals::advisor_close_sprites + Sprite::size * k;
	set_text(c, self, label(c, depth, 0x6f0));
	direct_at<button_set_tooltip>(c, depth, close, gaddr<const char>(self.text().addr));
	virtual_at(c, depth, close.addr, Window::close_slot);
	return 1;
}

uint8_t mp_session_reset(rc::Cpu& c, MpSession self) {
	direct<mp_session_load_art>(c, self);
	const int32_t x = (Field<int32_t>(c.mem, globals::screen_width) - 0x400) / 2;
	const int32_t y = (Field<int32_t>(c.mem, globals::screen_height) - 0x300) / 2;
	method_at(c, 0, civ3_window_create, self.addr, {u32(x), u32(y), 0x400, 0x300, 0, 0x20, globals::main_screen, 0, 0});
	if (!direct<mp_session_set_up>(c, self)) return 0;
	if (hosts(c, 0)) direct<mp_session_fill_settings>(c, self);
	if (hosts(c, 0)) make_ready_buttons(c, self);
	direct<mp_session_fill_civs>(c, self);
	place_own_row(c, self);
	return 1;
}

int32_t mp_session_run(rc::Cpu& c, MpSession self) {
	mp_setup::the_mp_setup(c).turn_timer() = Field<int32_t>(c.mem, globals::mp_object_turn_timer).get();
	mp_setup::the_mp_setup(c).game_type() = Field<int32_t>(c.mem, globals::mp_object_game_type).get();
	direct<game::reset>(c);
	if (rc::rd8(c.mem, globals::mp_email_chosen)) mp_setup::the_mp_setup(c).game_type() = 4;
	else if (rc::rd8(c.mem, globals::mp_hotseat_chosen)) mp_setup::the_mp_setup(c).game_type() = 3;
	direct<mp_session_load_art>(c, self);
	const int32_t y = (Field<int32_t>(c.mem, globals::screen_height) - 0x300) / 2;
	const int32_t x = (Field<int32_t>(c.mem, globals::screen_width) - 0x400) / 2;
	method_at(c, 0, civ3_window_create, self.addr, {u32(x), u32(y), 0x400, 0x300, 0, 0x20, globals::main_screen, 0, 0});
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
		method_at(c, 0, civ3_picker_select, slot.addr, {u32(mode)});
		call_virtual(c, slot.addr, Window::close_slot);
		if (mode == 2) call_virtual(c, self.players()[2].addr, Window::close_slot);
	}
	direct<window_open>(c, self.form().window(), 0u);
	call_virtual(c, self.addr, Window::open_slot, {0});
	call_virtual(c, self.close_button().addr, Window::open_slot, {0});
	call(c, civ3_close_popups, {0});
	call_virtual(c, self.addr, Window::run_slot, {0, 0, 0});
	call_virtual(c, self.addr, Window::close_slot);
	call_method(c, civ3_sprite_release, self.background().addr);
	the_new_game(c).rules() = mp_setup::the_mp_setup(c).rules() & ~0x20000u;
	const biq::GameSetup setup(c, globals::game_setup);
	if (setup.default_victory_conditions() == 0 || setup.use_default_rules() == 0) direct<prefs::read_setup>(c, 0);
	else direct<prefs::write_setup>(c);
	Field<int32_t>(c.mem, globals::mp_object_game_type) = mp_setup::the_mp_setup(c).game_type().get();
	Field<int32_t>(c.mem, globals::mp_object_turn_timer) = mp_setup::the_mp_setup(c).turn_timer().get();
	mp_setup::the_mp_setup(c).ai_patrol() = rc::rd8(c.mem, globals::ai_patrol);
	if (const uint32_t peer = rc::rd32(c.mem, globals::gamespy_peer)) {
		call(c, civ3_gamespy_peer_shutdown, {peer});
		Field<uint8_t>(c.mem, globals::gamespy_peer_flag) = 0;
		Field<uint32_t>(c.mem, globals::gamespy_peer) = 0;
	}
	Field<uint8_t>(c.mem, globals::mp_join_name) = 0;
	copy_str(c, globals::mp_join_connect + static_cast<uint32_t>(std::strlen(ptr(c, globals::mp_join_connect))),
	         globals::str_none);
	Field<uint8_t>(c.mem, globals::mp_join_direct) = 0;
	Field<uint8_t>(c.mem, globals::mp_join_pending) = 0;
	const int32_t result = self.result();
	self.session_joining() = 0;
	if (result != 1) {
		direct<scenario::load_default>(c, the_scenario(c), false);
		direct<game::reset>(c);
		method_at(c, 0, civ3_mp_reset, globals::mp_object);
		Field<uint8_t>(c.mem, globals::loading) = 0;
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
