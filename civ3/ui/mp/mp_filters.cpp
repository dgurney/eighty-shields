#include "platform/lifetime.h"
#include "civ3/engine/state.h"
#include "civ3/ui/front_end.h"
#include "civ3/engine/startup.h"
#include "civ3/engine/drawing.h"
#include "civ3/ui/popup.h"
#include "civ3/engine/text.h"
#include "civ3/libs/gamespy.h"
#include "civ3/ui/ui_styles.h"
#include "civ3/crt/host.h"
#include "civ3/engine/window.h"
#include "civ3/game/audio.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/ui/picker.h"
#include "civ3/ui/mp_lobby.h"
#include "civ3/engine/sprites.h"
#include "civ3/guest/code.h"
#include "civ3/engine/files.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/frame.h"
#include "civ3/source_literals.h"
#include "civ3/ui/source_literals.h"
#include "civ3/text.h"
#include "civ3/guest/override.h"

namespace {

namespace source_literals {

CIV3_STRING(str_filters_background, "art\\Multiplayer\\x_filters background.pcx");

} // namespace source_literals
} // namespace

#include "civ3/ui/mp_filters.h"

#include <array>
#include <cstring>

#include "civ3/crt/runtime.h"
#include "civ3/engine/pcx.h"
#include "civ3/game/labels.h"
#include "civ3/game/paths.h"
#include "civ3/game/prefs.h"
#include "civ3/game/scenario.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/name_list.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

namespace civ3::ui {

namespace {

gaddr<char> set_temp(uint32_t offset) {
	civ3::temp_str()[0] = 0;
	const gaddr<char> text = civ3::labels::get(offset);
	civ3::temp_str().append(cstr::view(chars(text)));
	return civ3::temp_str().ptr();
}

// Label offset and rect index in `boxes` (stored out of order, 0x0047b8ba).
// "Turnless" is never drawn; hovering or clicking its rect is a no-op (0x0047ced3, 0x0047d2d7).
struct BoxRow {
	uint32_t label;
	uint32_t rect;
};
constexpr uint32_t turnless = 2;
constexpr std::array<BoxRow, MpFilters::boxes_count> rows = {{
    {0xf4, 0},  // "Non-Empty Games"
    {0xf8, 1},  // "Non-Full Games"
    {0xfc, 4},  // "Turnless", not drawn
    {0x100, 3}, // "Simultaneous"
    {0x1ec, 2}, // "Turn Based"
    {0x18c, 5}, // "Open"
    {0xe0, 6},  // "Locked"
    {0xe4, 7},  // "Passworded"
    {0x194, 8}, // "Classic"
    {0x1a8, 9}, // "Elimination"
    {0x1ac, 10}, // "Regicide"
    {0x1b0, 11}, // "Mass Regicide"
    {0x1b4, 12}, // "Victory Point Scoring"
    {0x1b8, 13}, // "Capture the Princess"
    {0x19c, 14}, // "Scenario"
}};

UiRect* box_rect(MpFilters* self, uint32_t box) { return &self->boxes[static_cast<int32_t>(rows[box].rect)]; }

int32_t box_at(MpFilters* self, int32_t x, int32_t y) {
	for (uint32_t k = 0; k < MpFilters::boxes_count; ++k) {
		UiRect* r = box_rect(self, k);
		if (x >= r->left && x <= r->right && y <= r->bottom && y >= r->top) return static_cast<int32_t>(k);
	}
	return -1;
}

uint32_t bits(MpFilters* self, uint32_t first, uint32_t count) {
	uint32_t v = 0;
	for (uint32_t k = 0; k < count; ++k)
		if (self->checked[static_cast<int32_t>(first + k)]) v |= 1u << k;
	return v;
}

void end(MpFilters* self) {
	civ3::cast<::civ3::Window*>(self)->close();
	civ3::cast<::civ3::Window*>(self)->end_modal();
}

} // namespace

MpFilters* mp_filters_construct(MpFilters* self) {
	civ3::engine::form_construct(civ3::cast<civ3::Form*>(self));
	civ3::engine::sprite_construct(&self->background);
	button_construct(&self->ok_button);
	button_construct(&self->cancel_button);
	Picker* picker = &self->ping_picker;
	civ3::ui::picker_construct(picker);
	picker->vtable = CIV3_VTABLE(mp_filters_picker_vtable);
	self->ping_picker_unknown = 0;
	self->form.window.vtable = CIV3_VTABLE(mp_filters_vtable);
	self->form.surface.vtable = CIV3_VTABLE(mp_filters_surface_vtable);
	return self;
}

void mp_filters_destruct(MpFilters* self) {
	self->form.window.vtable = CIV3_VTABLE(mp_filters_vtable);
	self->form.surface.vtable = CIV3_VTABLE(mp_filters_surface_vtable);
	Picker* picker = &self->ping_picker;
	picker->vtable = CIV3_VTABLE(mp_filters_picker_vtable);
	self->ping_picker_unknown = 0;
	civ3::ui::picker_destruct(picker);
	button_destruct(&self->cancel_button);
	button_destruct(&self->ok_button);
	self->background.vtable = CIV3_VTABLE(sprite_vtable);
	civ3::engine::sprite_release(&self->background);
	civ3::engine::form_destruct(civ3::cast<civ3::Form*>(self));
}

void mp_filters_load_background(MpFilters* self) {
	Surface surface_storage{};
	Surface* surface = civ3::local_view<Surface>(surface_storage);
	civ3::engine::surface_construct(surface);
	const gaddr<char> path = paths::scenario_resolve(&civ3::the_scenario(), ::source_literals::str_filters_background.ptr().as<const char>(), true);
	civ3::engine::pcx_read(surface, path, nullptr, 0, 0x100, 2);
	engine::WindowSurface* jgl = civ3::cast<engine::WindowSurface*>(surface->jgl_surface);
	uint32_t height = 0, width = 0;
	if (jgl) {
		height = jgl->height();
		engine::WindowSurface* again = civ3::cast<engine::WindowSurface*>(surface->jgl_surface);
		width = again ? again->width() : 0;
	}
	civ3::engine::sprite_from_surface(&self->background, surface, 0, 0, static_cast<int32_t>(width), static_cast<int32_t>(height), 1, 1);
	civ3::engine::surface_release(surface);
	civ3::engine::surface_destruct(surface);
}

void mp_filters_setup(MpFilters* self) {
	const int32_t sw = civ3::the_scenario().screen_width, sh = civ3::the_scenario().screen_height;
	civ3::engine::window_create(civ3::cast<civ3::Form*>(self), (sw - 0x400) / 2, (sh - 0x300) / 2, 0x400, 0x300, nullptr, 0x20, civ3::cast<civ3::Window*>(civ3::the_main_screen()), nullptr, nullptr);
	static constexpr std::array<int32_t, MpFilters::boxes_count> tops = {
	    0xb5, 0xcc, 0x13c, 0x124, 0x10c, 0x181, 0x198, 0x1af, 0x1f9, 0x211, 0x229, 0x240, 0x257, 0x26e, 0x285};
	for (uint32_t k = 0; k < MpFilters::boxes_count; ++k) {
		UiRect* r = &self->boxes[k];
		r->left = 0xf8;
		r->top = tops[k];
		r->right = 0x1de;
		r->bottom = tops[k] + 0xe;
	}
	for (uint32_t k = 0; k < MpFilters::boxes_count; ++k) self->checked[k] = 0;
	self->hovered = -1;
	const auto from = [&](uint32_t v, uint32_t first, uint32_t count) {
		for (uint32_t k = 0; k < count; ++k)
			if (v & (1u << k)) self->checked[static_cast<int32_t>(first + k)] = 1;
	};
	from(mp_filter_players(), MpFilters::players_first, 2);
	from(mp_filter_types(), MpFilters::types_first, 3);
	from(mp_filter_states(), MpFilters::states_first, 3);
	from(mp_filter_rules(), MpFilters::rules_first, 7);
	self->ping = mp_filter_ping();
	Picker* picker = &self->ping_picker;
	ListBox* drop = picker->drop()->box();
	name_list_clear(&drop->base()->rows);
	drop->base()->selected = 0;
	drop->top() = 0;
	drop->lines() = 0;
	// "< 200", "< 400", "All"
	static constexpr std::array<uint32_t, 3> pings = {0xe8, 0xec, 0xf0};
	for (uint32_t k = 0; k < pings.size(); ++k)
		civ3::ui::picker_add(picker, set_temp(pings[k]), static_cast<int32_t>(k));
	civ3::ui::picker_create(picker, 0xfb, 0x6f, 0x55, 0x56, civ3::cast<civ3::Window*>(self), 0);
	self->ping_picker_unknown = 0;
	civ3::ui::picker_reset(picker);
	const auto button = [&](Button* b, int32_t id, int32_t x, Sprite (&sprites)[3], gaddr<char> tip, uint32_t text) {
		Sprite* first = &sprites[0];
		button_create(b, gaddr<const char>(nullptr), id, x, 0x2da, first->width, first->height, self, 0u);
		for (uint32_t k = 0; k < 3; ++k) b->images[k] = &sprites[k];
		char* const s = chars(tip);
		s[0] = 0;
		cstr::append(s, cstr::view(chars(civ3::labels::get(text))));
		button_set_tooltip(b, gaddr<const char>(tip));
		civ3::cast<::civ3::Window*>(b)->open(0);
		civ3::cast<::civ3::Window*>(b)->refresh();
	};
	button(&self->ok_button, 0, 0x3c0, ok_button_sprites(), self->ok_tip.ptr(), labels::ok);
	button(&self->cancel_button, 1, 0x3de, close_button_sprites(), self->cancel_tip.ptr(), labels::cancel);
}

void mp_filters_run(MpFilters* self) {
	mp_filters_load_background(self);
	mp_filters_setup(self);
	civ3::cast<::civ3::Window*>(self)->open(0);
	civ3::ui::picker_select(&self->ping_picker, self->ping);
	civ3::ui::close_popups(false);
	civ3::cast<::civ3::Window*>(self)->run(0, 0, 0);
	civ3::engine::sprite_release(&self->background);
}

void mp_filters_apply(MpFilters* self) {
	const uint32_t types = bits(self, MpFilters::types_first, 3);
	const uint32_t players = bits(self, MpFilters::players_first, 2);
	const uint32_t rules = bits(self, MpFilters::rules_first, 7);
	const uint32_t states = bits(self, MpFilters::states_first, 3);
	const int32_t ping = self->ping;
	prefs::write_int(::civ3::source_literals::str_type_filters.ptr().as<const char>(), types, 1);
	prefs::write_int(::civ3::source_literals::str_player_filters.ptr().as<const char>(), players, 1);
	prefs::write_int(::civ3::source_literals::str_rules_filters.ptr().as<const char>(), rules, 1);
	prefs::write_int(::civ3::source_literals::str_state_filters.ptr().as<const char>(), states, 1);
	prefs::write_int(::civ3::source_literals::str_ping_filters.ptr().as<const char>(), static_cast<uint32_t>(ping), 0);
	mp_filter_players() = players;
	mp_filter_types() = types;
	mp_filter_rules() = rules;
	mp_filter_states() = states;
	mp_filter_ping() = ping;
}

void mp_filters_draw(MpFilters* self) {
	civ3::engine::sprite_draw(&self->background, &self->form.surface, 0, 0, nullptr);
	mp_filters_draw_headings(self);
	mp_filters_draw_boxes(self);
}

void mp_filters_draw_headings(MpFilters* self) {
	Surface* surface = &self->form.surface;
	civ3::engine::surface_set_style0(surface, 0x80000000, static_cast<uint32_t>(-1), 2, 2);
	Surface* font_surface = surface;
	DrawingFont* main_font = civ3::ui::font_get(0x18, 0);
	engine::surface_set_font(font_surface, main_font, nullptr, nullptr, nullptr);
	civ3::cast<::civ3::Window*>(self->ok_button)->refresh();
	civ3::cast<::civ3::Window*>(self->cancel_button)->refresh();
	// "FILTERS"
	const gaddr<char> temp = set_temp(0xd8);
	civ3::engine::text_spread(temp, 0x104, 0x20, 2);
	civ3::engine::surface_draw_text_centered(surface, temp, 0, 0x1a, 0x400, static_cast<int32_t>(std::strlen(chars(temp))));
	// "HOST PERFORMANCE", "PLAYERS", "TYPE", "STATE", "MODE"
	static constexpr std::array<std::pair<uint32_t, int32_t>, 5> headings = {
	    {{0xdc, 0x55}, {0x12c, 0x9d}, {0x120, 0xf7}, {0x128, 0x16c}, {0x124, 0x1e3}}};
	for (const auto& [text, y] : headings) {
		set_temp(text);
		civ3::engine::surface_draw_text(surface, temp, 100, static_cast<uint32_t>(y), static_cast<int32_t>(std::strlen(chars(temp))));
	}
}

void mp_filters_draw_boxes(MpFilters* self) {
	Surface* surface = &self->form.surface;
	Surface* font_surface = surface;
	DrawingFont* main_font = civ3::ui::font_get(0xe, 0);
	engine::surface_set_font(font_surface, main_font, nullptr, nullptr, nullptr);
	// RGB555 color (jgl IsRGB565 is always false).
	civ3::engine::surface_set_style0(surface, 0x80007ff9u, static_cast<uint32_t>(-1), 2, 2);
	for (uint32_t k = 0; k < MpFilters::boxes_count; ++k) {
		if (k == turnless) continue;
		const gaddr<char> temp = set_temp(rows[k].label);
		Sprite* sprite = self->hovered == static_cast<int32_t>(k) ? &check_box_sprites()[1]
		                        : self->checked[k]                     ? &check_box_sprites()[2]
		                                                                : &check_box_sprites()[0];
		UiRect* r = box_rect(self, k);
		civ3::engine::sprite_draw(sprite, surface, static_cast<uint32_t>(r->left), static_cast<uint32_t>(r->top), nullptr);
		civ3::engine::surface_draw_text(surface, temp, static_cast<uint32_t>(r->left + 0x16), static_cast<uint32_t>(r->top), static_cast<int32_t>(std::strlen(chars(temp))));
	}
}

void mp_filters_on_mouse_move(MpFilters* self, int32_t x, int32_t y) {
	const int32_t box = box_at(self, x, y);
	if (box == static_cast<int32_t>(turnless)) return;
	if (self->hovered == box) return;
	self->hovered = box;
	if (box != -1 && civ3::engine::feedback_on())
		civ3::engine::feedback_play(::civ3::source_literals::str_mouseoverleft.ptr());
	civ3::cast<::civ3::Window*>(self)->refresh();
}

void mp_filters_on_left_click(MpFilters* self, int32_t x, int32_t y) {
	const int32_t box = box_at(self, x, y);
	if (box == -1) return;
	if (box != static_cast<int32_t>(turnless)) {
		uint8_t& checked = self->checked[box];
		checked = checked == 0;
	}
	civ3::game::play_sound_effect(0xd);
	civ3::cast<::civ3::Window*>(self)->refresh();
}

int32_t mp_filters_on_key(MpFilters* self, int32_t unused, int32_t key) {
	(void)unused;
	if (key == 0x1b || key == 0xd) {
		if (key == 0xd) mp_filters_apply(self);
		end(self);
	}
	return 1;
}

void mp_filters_on_button(MpFilters* self, int32_t id) {
	if (id != 0 && id != 1) return;
	if (id == 0) mp_filters_apply(self);
	civ3::cast<::civ3::Window*>(self)->close();
	civ3::game::play_sound_effect(static_cast<uint32_t>(id));
	civ3::cast<::civ3::Window*>(self)->end_modal();
}

int32_t mp_filters_ping_chosen(Picker* self) {
	(void)self;
	civ3::game::play_sound_effect(0x1b);
	MpFilters* filters = &::civ3::the_mp_filters();
	const int32_t chosen = filters->ping_picker.chosen;
	if (chosen != filters->ping) filters->ping = chosen;
	return chosen;
}

int32_t mp_filters_poll(MpFilters* self) {
	(void)self;
	if (const uint32_t peer = ::civ3::gamespy_peer()) civ3::gamespy::peer_think(peer);
	return 1;
}

MpFilters* mp_filters_delete(MpFilters* self, int32_t flags) {
	mp_filters_destruct(self);
	if (flags & 1) crt::operator_delete(self);
	return self;
}

MpFilters* mp_filters_delete_from_surface(Surface* surface, int32_t flags) {
	return mp_filters_delete(civ3::cast<MpFilters*>(Form::from_surface(surface)), flags);
}

int32_t mp_filters_static_initialize() {
	mp_filters_construct(&::civ3::the_mp_filters());
	return platform::lifetime::on_exit(&civ3::ui::mp_filters_static_destroy);
}

void mp_filters_static_destroy() { mp_filters_destruct(&::civ3::the_mp_filters()); }

} // namespace civ3::ui

