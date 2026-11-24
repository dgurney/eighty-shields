// The lobby's filters (civ3/include/civ3/ui/mp_filters.h).

#include "civ3/ui/front_end.h"
#include "civ3/engine/native/feedback.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/ui/popup.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/libs/gamespy.h"
#include "civ3/ui/native/ui_styles.h"
#include "civ3/crt/host.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/native/text_helpers.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/window_create.h"
#include "civ3/game/audio.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/ui/native/picker.h"
#include "civ3/ui/mp_lobby.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/code.h"
#include "civ3/engine/files.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/frame.h"
#include "civ3/source_literals.h"
#include "civ3/ui/source_literals.h"
#include "civ3/guest/override.h"

namespace {

CIV3_GLOBAL(mp_filter_players, mp_filter_players, uint32_t);
CIV3_GLOBAL(mp_filter_types, mp_filter_types, uint32_t);
CIV3_GLOBAL(mp_filter_rules, mp_filter_rules, uint32_t);
CIV3_GLOBAL(mp_filter_states, mp_filter_states, uint32_t);
CIV3_GLOBAL(mp_filter_ping, mp_filter_ping, int32_t);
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


namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

uint32_t label(rc::Cpu& c, uint32_t depth, uint32_t offset) {
	return civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
		civ3::StringPool(c, civ3::the_text_buffer(c).addr), civ3::text_labels(c)[(offset) / 4].get()).addr;
}

uint32_t length(const rc::Cpu& c, uint32_t text) { return static_cast<uint32_t>(::civ3::Bytes(c, text).str().size()); }

// The game's temporary string emptied and a label appended to it, as the
// originals copy one there.
uint32_t set_temp(rc::Cpu& c, uint32_t depth, uint32_t offset) {
	civ3::temp_str(c).bytes()[0] = 0;
	const uint32_t text = label(c, depth, offset);
	::civ3::Bytes(c, civ3::temp_str(c).addr + length(c, civ3::temp_str(c).addr)).strcpy(::civ3::Bytes(c, text));
	return civ3::temp_str(c).addr;
}

// A box: its label, and its place among `boxes`, which the set-up stores
// out of the boxes' order (0x0047b8ba to 0x0047b9a5). The box of
// TypeFilters' first bit, "Turnless", has none: it is never drawn, and its
// place, between the second and the fourth box, takes the pointer and the
// click without a change (0x0047ced3, 0x0047d2d7).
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

UiRect box_rect(MpFilters self, uint32_t box) { return self.boxes()[rows[box].rect]; }

// The box under (x, y), the right and bottom edges in, or -1.
int32_t box_at(MpFilters self, int32_t x, int32_t y) {
	for (uint32_t k = 0; k < MpFilters::boxes_count; ++k) {
		const UiRect r = box_rect(self, k);
		if (x >= r.left() && x <= r.right() && y <= r.bottom() && y >= r.top()) return static_cast<int32_t>(k);
	}
	return -1;
}

// The bits of the boxes from `first`, `count` of them, as the ini key's and
// the global's.
uint32_t bits(MpFilters self, uint32_t first, uint32_t count) {
	uint32_t v = 0;
	for (uint32_t k = 0; k < count; ++k)
		if (self.checked()[first + k]) v |= 1u << k;
	return v;
}

void end(rc::Cpu& c, MpFilters self) {
	::civ3::Window(c, self.addr).close(c);
	::civ3::Window(c, self.addr).end_modal(c);
}

} // namespace

MpFilters mp_filters_construct(rc::Cpu& c, MpFilters self) {
	civ3::direct<civ3::engine::form_construct>(c, civ3::Form(c, self.addr));
	civ3::direct<civ3::engine::sprite_construct>(c, civ3::Sprite(c, self.background().addr));
	direct<button_construct>(c, self.ok_button());
	direct<button_construct>(c, self.cancel_button());
	const Picker picker = self.ping_picker();
	civ3::direct<civ3::ui::picker_construct>(c, civ3::Picker(c, picker.addr));
	picker.vtable() = CIV3_VTABLE(mp_filters_picker_vtable);
	self.ping_picker_unknown() = 0;
	self.form().window().vtable() = CIV3_VTABLE(mp_filters_vtable).addr;
	self.form().surface().vtable() = CIV3_VTABLE(mp_filters_surface_vtable).addr;
	return self;
}

void mp_filters_destruct(rc::Cpu& c, MpFilters self) {
	self.form().window().vtable() = CIV3_VTABLE(mp_filters_vtable).addr;
	self.form().surface().vtable() = CIV3_VTABLE(mp_filters_surface_vtable).addr;
	const Picker picker = self.ping_picker();
	picker.vtable() = CIV3_VTABLE(mp_filters_picker_vtable);
	self.ping_picker_unknown() = 0;
	civ3::direct<civ3::ui::picker_destruct>(c, civ3::Picker(c, picker.addr));
	destruct_popup_button<Inline::once>(c, 0, self.cancel_button());
	destruct_popup_button<Inline::once>(c, 0, self.ok_button());
	// The sprite's destructor, inlined: its vtable, then its release.
	self.background().vtable() = CIV3_VTABLE(sprite_vtable);
	civ3::direct<civ3::engine::sprite_release>(c, civ3::Sprite(c, self.background().addr));
	civ3::direct<civ3::engine::form_destruct>(c, civ3::Form(c, self.addr));
}

void mp_filters_load_background(rc::Cpu& c, MpFilters self) {
	// The surface the picture is read into, where the original's frame has
	// it; the calls go below it.
	constexpr uint32_t depth = 0x2cc;
	const uint32_t surface = Frame(c).local<Surface>(0x2c4).addr;
	civ3::direct_at<civ3::engine::surface_construct>(c, depth, civ3::Surface(c, surface));
	const gaddr<char> path = direct_at<paths::scenario_resolve>(
	    c, depth, civ3::the_scenario(c), gaddr<const char>(::source_literals::str_filters_background.ptr().addr), true);
	civ3::direct_at<civ3::engine::pcx_read>(c, depth, civ3::Surface(c, surface), path.addr, 0, 0, 0x100, 2);
	// The whole surface: its jgl surface's height (slot 0xdc) and width
	// (0xd8), none without one.
	const uint32_t jgl = Surface(c, surface).jgl_surface();
	uint32_t height = 0, width = 0;
	if (jgl) {
		height = engine::WindowSurface(c, jgl).height_at(c, depth);
		const uint32_t again = Surface(c, surface).jgl_surface();
		width = again ? engine::WindowSurface(c, again).width_at(c, depth) : 0;
	}
	civ3::direct_at<civ3::engine::sprite_from_surface>(c, depth, civ3::Sprite(c, self.background().addr),
		civ3::Surface(c, surface), 0, 0, static_cast<int32_t>(width), static_cast<int32_t>(height), 1, 1);
	civ3::direct_at<civ3::engine::surface_release>(c, depth, civ3::Surface(c, surface));
	civ3::direct_at<civ3::engine::surface_destruct>(c, depth, civ3::Surface(c, surface));
}

void mp_filters_setup(rc::Cpu& c, MpFilters self) {
	const int32_t sw = civ3::the_scenario(c).screen_width(), sh = civ3::the_scenario(c).screen_height();
	civ3::direct<civ3::engine::window_create>(c, civ3::Form(c, self.addr), (sw - 0x400) / 2, (sh - 0x300) / 2,
		0x400, 0x300, 0, 0x20, civ3::Window(c, civ3::the_main_screen(c).addr), civ3::Window(c, 0),
		civ3::engine::WindowFrameMetrics(c, 0));
	// The boxes' places, by `boxes`' index: x 0xf8 to 0x1de, and 0xe pixels
	// high from each top.
	static constexpr std::array<int32_t, MpFilters::boxes_count> tops = {
	    0xb5, 0xcc, 0x13c, 0x124, 0x10c, 0x181, 0x198, 0x1af, 0x1f9, 0x211, 0x229, 0x240, 0x257, 0x26e, 0x285};
	for (uint32_t k = 0; k < MpFilters::boxes_count; ++k) {
		const UiRect r = self.boxes()[k];
		r.left() = 0xf8;
		r.top() = tops[k];
		r.right() = 0x1de;
		r.bottom() = tops[k] + 0xe;
	}
	for (uint32_t k = 0; k < MpFilters::boxes_count; ++k) self.checked()[k] = 0;
	self.hovered() = -1;
	const auto from = [&](uint32_t v, uint32_t first, uint32_t count) {
		for (uint32_t k = 0; k < count; ++k)
			if (v & (1u << k)) self.checked()[first + k] = 1;
	};
	from(mp_filter_players(c).get(), MpFilters::players_first, 2);
	from(mp_filter_types(c).get(), MpFilters::types_first, 3);
	from(mp_filter_states(c).get(), MpFilters::states_first, 3);
	from(mp_filter_rules(c).get(), MpFilters::rules_first, 7);
	self.ping() = mp_filter_ping(c).get();
	// The picker's drop list emptied, its selection, top row and lines
	// none; then its choices, "< 200", "< 400" and "All".
	const Picker picker = self.ping_picker();
	const ListBox drop = picker.drop().box();
	direct<name_list_clear>(c, drop.base().rows());
	drop.base().selected() = 0;
	drop.top() = 0;
	drop.lines() = 0;
	static constexpr std::array<uint32_t, 3> pings = {0xe8, 0xec, 0xf0};
	for (uint32_t k = 0; k < pings.size(); ++k)
		civ3::direct<civ3::ui::picker_add>(c, picker, set_temp(c, 0, pings[k]), static_cast<int32_t>(k));
	civ3::direct<civ3::ui::picker_create>(c, picker, 0xfb, 0x6f, 0x55, 0x56,
		civ3::Window(c, self.addr), 0);
	self.ping_picker_unknown() = 0;
	civ3::direct<civ3::ui::picker_reset>(c, civ3::Picker(c, picker.addr));
	// The buttons, OK (0) and Cancel (1), each of its sprites' size, with
	// its tooltip.
	const auto button = [&](Button b, int32_t id, int32_t x, const Array<Sprite, 3>& sprites, uint32_t tip, uint32_t text) {
		const Sprite first = sprites[0];
		direct<button_create>(c, b, gaddr<const char>(0), id, x, 0x2da, first.width().get(), first.height().get(),
		                      gaddr<void>(self.addr), 0u);
		for (uint32_t k = 0; k < 3; ++k) b.images()[k] = sprites[k].addr;
		Bytes(c, tip).at<uint8_t>(0) = 0;
		::civ3::Bytes(c, tip + length(c, tip)).strcpy(::civ3::Bytes(c, label(c, 0, text)));
		direct<button_set_tooltip>(c, b, gaddr<const char>(tip));
		::civ3::Window(c, b.addr).open(c, 0);
		::civ3::Window(c, b.addr).refresh(c);
	};
	button(self.ok_button(), 0, 0x3c0, ok_button_sprites(c), self.ok_tip().addr, labels::ok);
	button(self.cancel_button(), 1, 0x3de, close_button_sprites(c), self.cancel_tip().addr, labels::cancel);
}

void mp_filters_run(rc::Cpu& c, MpFilters self) {
	direct<mp_filters_load_background>(c, self);
	direct<mp_filters_setup>(c, self);
	::civ3::Window(c, self.addr).open(c, 0);
	civ3::direct<civ3::ui::picker_select>(c, civ3::Picker(c, self.ping_picker().addr), self.ping());
	civ3::direct<civ3::ui::close_popups>(c, false);
	::civ3::Window(c, self.addr).run(c, 0, 0, 0);
	civ3::direct<civ3::engine::sprite_release>(c, civ3::Sprite(c, self.background().addr));
}

void mp_filters_apply(rc::Cpu& c, MpFilters self) {
	const uint32_t types = bits(self, MpFilters::types_first, 3);
	const uint32_t players = bits(self, MpFilters::players_first, 2);
	const uint32_t rules = bits(self, MpFilters::rules_first, 7);
	const uint32_t states = bits(self, MpFilters::states_first, 3);
	const int32_t ping = self.ping();
	direct<prefs::write_int>(c, gaddr<const char>(::civ3::source_literals::str_type_filters.ptr().addr), types, 1);
	direct<prefs::write_int>(c, gaddr<const char>(::civ3::source_literals::str_player_filters.ptr().addr), players, 1);
	direct<prefs::write_int>(c, gaddr<const char>(::civ3::source_literals::str_rules_filters.ptr().addr), rules, 1);
	direct<prefs::write_int>(c, gaddr<const char>(::civ3::source_literals::str_state_filters.ptr().addr), states, 1);
	direct<prefs::write_int>(c, gaddr<const char>(::civ3::source_literals::str_ping_filters.ptr().addr), u32(ping), 0);
	mp_filter_players(c) = players;
	mp_filter_types(c) = types;
	mp_filter_rules(c) = rules;
	mp_filter_states(c) = states;
	mp_filter_ping(c) = ping;
}

void mp_filters_draw(rc::Cpu& c, MpFilters self) {
	civ3::direct<civ3::engine::sprite_draw>(c, civ3::Sprite(c, self.background().addr),
		self.form().surface(), 0, 0, civ3::Palette(c, 0));
	direct<mp_filters_draw_headings>(c, self);
	direct<mp_filters_draw_boxes>(c, self);
}

void mp_filters_draw_headings(rc::Cpu& c, MpFilters self) {
	const uint32_t surface = self.form().surface().addr;
	civ3::direct<civ3::engine::surface_set_style0>(c, civ3::Surface(c, surface), 0x80000000, u32(-1), 2, 2);
	const Surface font_surface(c, surface);
	const DrawingFont main_font = civ3::ui::font_get_at(c, 0, 0x18, 0, 0);
	direct<engine::surface_set_font>(c, font_surface, main_font, DrawingFont(c, 0), DrawingFont(c, 0), DrawingFont(c, 0));
	::civ3::Window(c, self.ok_button().addr).refresh(c);
	::civ3::Window(c, self.cancel_button().addr).refresh(c);
	// "FILTERS", spread out and centred across the top.
	const uint32_t temp = set_temp(c, 0, 0xd8);
	civ3::direct<civ3::engine::text_spread>(c, temp, 0x104, 0x20, 2);
	civ3::direct<civ3::engine::surface_draw_text_centered>(c, civ3::Surface(c, surface), temp, 0, 0x1a, 0x400,
		static_cast<int32_t>(length(c, temp)));
	// The headings: "HOST PERFORMANCE", "PLAYERS", "TYPE", "STATE" and
	// "MODE".
	static constexpr std::array<std::pair<uint32_t, int32_t>, 5> headings = {
	    {{0xdc, 0x55}, {0x12c, 0x9d}, {0x120, 0xf7}, {0x128, 0x16c}, {0x124, 0x1e3}}};
	for (const auto& [text, y] : headings) {
		set_temp(c, 0, text);
		civ3::direct<civ3::engine::surface_draw_text>(c, civ3::Surface(c, surface), temp, 100, u32(y),
			static_cast<int32_t>(length(c, temp)));
	}
}

void mp_filters_draw_boxes(rc::Cpu& c, MpFilters self) {
	const uint32_t surface = self.form().surface().addr;
	const Surface font_surface(c, surface);
	const DrawingFont main_font = civ3::ui::font_get_at(c, 0, 0xe, 0, 0);
	direct<engine::surface_set_font>(c, font_surface, main_font, DrawingFont(c, 0), DrawingFont(c, 0), DrawingFont(c, 0));
	// The labels' colour by the display's format, which jgl's IsRGB565 says
	// is never 565 (civ3/engine/pcx.h, jgl_object): RGB555's.
	civ3::direct<civ3::engine::surface_set_style0>(c, civ3::Surface(c, surface), 0x80007ff9u, u32(-1), 2, 2);
	for (uint32_t k = 0; k < MpFilters::boxes_count; ++k) {
		if (k == turnless) continue;
		const uint32_t temp = set_temp(c, 0, rows[k].label);
		// The box's sprite: under the pointer, checked or not.
		const uint32_t sprite = self.hovered() == static_cast<int32_t>(k) ? check_box_sprites(c)[1].addr
		                        : self.checked()[k]                     ? check_box_sprites(c)[2].addr
		                                                                : check_box_sprites(c)[0].addr;
		const UiRect r = box_rect(self, k);
		civ3::direct<civ3::engine::sprite_draw>(c, civ3::Sprite(c, sprite), civ3::Surface(c, surface),
			u32(r.left()), u32(r.top()), civ3::Palette(c, 0));
		civ3::direct<civ3::engine::surface_draw_text>(c, civ3::Surface(c, surface), temp, u32(r.left() + 0x16),
			u32(r.top()), static_cast<int32_t>(length(c, temp)));
	}
}

void mp_filters_on_mouse_move(rc::Cpu& c, MpFilters self, int32_t x, int32_t y) {
	const int32_t box = box_at(self, x, y);
	if (box == static_cast<int32_t>(turnless)) return;
	if (self.hovered() == box) return;
	self.hovered() = box;
	if (box != -1 && civ3::direct<civ3::engine::feedback_on>(c))
		civ3::direct<civ3::engine::feedback_play>(c, ::civ3::source_literals::str_mouseoverleft.ptr());
	::civ3::Window(c, self.addr).refresh(c);
}

void mp_filters_on_left_click(rc::Cpu& c, MpFilters self, int32_t x, int32_t y) {
	const int32_t box = box_at(self, x, y);
	if (box == -1) return;
	if (box != static_cast<int32_t>(turnless)) {
		Field<uint8_t> checked = self.checked()[u32(box)];
		checked = checked.get() == 0;
	}
	civ3::direct<civ3::game::play_sound_effect>(c, 0xd);
	::civ3::Window(c, self.addr).refresh(c);
}

int32_t mp_filters_on_key(rc::Cpu& c, MpFilters self, int32_t unused, int32_t key) {
	(void)unused;
	if (key == 0x1b || key == 0xd) {
		if (key == 0xd) direct<mp_filters_apply>(c, self);
		end(c, self);
	}
	return 1;
}

void mp_filters_on_button(rc::Cpu& c, MpFilters self, int32_t id) {
	if (id != 0 && id != 1) return;
	if (id == 0) direct<mp_filters_apply>(c, self);
	::civ3::Window(c, self.addr).close(c);
	civ3::direct<civ3::game::play_sound_effect>(c, u32(id));
	::civ3::Window(c, self.addr).end_modal(c);
}

int32_t mp_filters_ping_chosen(rc::Cpu& c, Picker self) {
	(void)self;
	civ3::direct<civ3::game::play_sound_effect>(c, 0x1b);
	const MpFilters filters = ::civ3::the_mp_filters(c);
	const int32_t chosen = filters.ping_picker().chosen();
	if (chosen != filters.ping()) filters.ping() = chosen;
	return chosen;
}

int32_t mp_filters_poll(rc::Cpu& c, MpFilters self) {
	(void)self;
	if (const uint32_t peer = ::civ3::gamespy_peer(c).get()) civ3::direct<civ3::gamespy::peer_think>(c, peer);
	return 1;
}

uint32_t mp_filters_delete(rc::Cpu& c, MpFilters self, int32_t flags) {
	direct<mp_filters_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self.addr;
}

uint32_t mp_filters_delete_from_surface(rc::Cpu& c, uint32_t surface, int32_t flags) {
	return direct<mp_filters_delete>(c, MpFilters(c, Form::from_surface(Surface(c, surface)).addr), flags);
}

int32_t mp_filters_static_initialize(rc::Cpu& c) {
	direct<mp_filters_construct>(c, ::civ3::the_mp_filters(c));
	return civ3::direct<civ3::crt::atexit>(c, civ3::code_of<&civ3::ui::mp_filters_static_destroy>());
}

void mp_filters_static_destroy(rc::Cpu& c) { direct<mp_filters_destruct>(c, ::civ3::the_mp_filters(c)); }

} // namespace civ3::ui

CIV3_ADAPTER(mp_filters_construct, civ3::ui::mp_filters_construct);
CIV3_ADAPTER(mp_filters_destruct, civ3::ui::mp_filters_destruct);
CIV3_ADAPTER(mp_filters_load_background, civ3::ui::mp_filters_load_background);
CIV3_ADAPTER(mp_filters_setup, civ3::ui::mp_filters_setup);
CIV3_ADAPTER(mp_filters_run, civ3::ui::mp_filters_run);
CIV3_ADAPTER(mp_filters_apply, civ3::ui::mp_filters_apply);
CIV3_ADAPTER(mp_filters_draw, civ3::ui::mp_filters_draw);
CIV3_ADAPTER(mp_filters_draw_headings, civ3::ui::mp_filters_draw_headings);
CIV3_ADAPTER(mp_filters_draw_boxes, civ3::ui::mp_filters_draw_boxes);
CIV3_ADAPTER(mp_filters_on_mouse_move, civ3::ui::mp_filters_on_mouse_move);
CIV3_ADAPTER(mp_filters_on_left_click, civ3::ui::mp_filters_on_left_click);
CIV3_ADAPTER(mp_filters_on_key, civ3::ui::mp_filters_on_key);
CIV3_ADAPTER(mp_filters_on_button, civ3::ui::mp_filters_on_button);
CIV3_ADAPTER(mp_filters_poll, civ3::ui::mp_filters_poll);
CIV3_ADAPTER(mp_filters_ping_chosen, civ3::ui::mp_filters_ping_chosen);
CIV3_ADAPTER(mp_filters_delete, civ3::ui::mp_filters_delete);
CIV3_ADAPTER(mp_filters_delete_from_surface, civ3::ui::mp_filters_delete_from_surface);
CIV3_ADAPTER(mp_filters_static_initialize, civ3::ui::mp_filters_static_initialize);
CIV3_ADAPTER(mp_filters_static_destroy, civ3::ui::mp_filters_static_destroy);

