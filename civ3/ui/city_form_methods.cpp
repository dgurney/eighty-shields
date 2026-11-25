// The city screen's own methods (civ3/include/civ3/ui/city_form.h): its
// close and its walk to the next or previous city of the owner's, the
// citizens' box laid out for the city's size, the production list's and
// queue's closing, the queue's changes, the hover over a tile, a citizen
// and a unit's row, and the screen's parts that its draw draws through
// them: the header, the stocks, the luxuries, the yields of a tile, the
// improvements' list and the production's picture.
//
// Their colours are RGB555's: the originals ask jgl's IsRGB565 (slot 0xb4)
// for each, even black, which answers 0 (jgl/include/jgl/surface.h,
// SurfaceFormat).

#include "civ3/net/screen_views.h"
#include "civ3/engine/native/animation.h"
#include "civ3/engine/native/animation_step.h"
#include "civ3/engine/native/form_fill.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/ui/native/popup_setters.h"
#include "civ3/engine/native/feedback.h"
#include "civ3/ui/native/ui_styles.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/guest/bytes.h"
#include "civ3/crt/host.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/native/text_helpers.h"
#include "civ3/game/audio.h"
#include "civ3/engine/debug_trace.h"
#include "civ3/engine/files.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/window_helpers.h"
#include "civ3/engine/native/window_redraw.h"
#include "civ3/engine/native/window_tooltip.h"
#include "civ3/game/native/dates.h"
#include "civ3/game/native/int_vector.h"
#include "civ3/ui/list_box.h"
#include "civ3/net/multiplayer.h"
#include "civ3/guest/frame.h"
#include "civ3/guest/code.h"
#include "civ3/ui/native/city_form_methods.h"
#include "civ3/game/city.h"
#include "civ3/game/map_yields.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/source_literals.h"
#include "civ3/ui/source_literals.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_art_city_buildings_large, "art\\city screen\\buildings-large.pcx");
CIV3_STRING(str_art_city_buildings_small, "art\\city screen\\buildings-small.pcx");
CIV3_STRING(str_unhappiness_share, "^%d%% %s");
CIV3_STRING(str_unsigned, "%lu");

} // namespace source_literals
} // namespace

#include "platform/timer.h"
#include "platform/input.h"
#include "platform/guest_rect.h"
#include "civ3/crt/format.h"
#include "civ3/crt/runtime.h"
#include "civ3/crt/strings.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/paths.h"
#include "civ3/game/scenario.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/game.h"
#include "civ3/game/int_vector.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/net/senders.h"
#include "civ3/ui/city_draw.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/interface_art.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/list_part.h"
#include "civ3/game/labels.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/popup.h"

#include <cstring>
#include <string>

CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(window_present);
CIV3_HAND_WRITTEN(main_screen_center_on);
CIV3_HAND_WRITTEN(main_screen_scroll_to);
CIV3_HAND_WRITTEN(animator_run);
CIV3_HAND_WRITTEN(city_can_draft);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(surface_draw_text_centered_in);
CIV3_HAND_WRITTEN(play_sound_effect);
CIV3_HAND_WRITTEN(city_queue_set);
CIV3_HAND_WRITTEN(citizen_set_tip);
CIV3_HAND_WRITTEN(sort_by_values);
CIV3_HAND_WRITTEN(popup_clear_choices);
CIV3_HAND_WRITTEN(popup_set_title);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(window_show_tip);
CIV3_HAND_WRITTEN(window_present_pending);
CIV3_HAND_WRITTEN(tooltip_hide);
CIV3_HAND_WRITTEN(form_fill_area);
CIV3_HAND_WRITTEN(feedback_on);
CIV3_HAND_WRITTEN(feedback_play);
CIV3_HAND_WRITTEN(main_screen_tile_from_point);
CIV3_HAND_WRITTEN(map_neighbor_index);
CIV3_HAND_WRITTEN(city_worker_of_tile);
CIV3_HAND_WRITTEN(map_draw_tile_yields);
CIV3_HAND_WRITTEN(scroll_bar_defaults_small);
CIV3_HAND_WRITTEN(method_dword_at_4);
CIV3_HAND_WRITTEN(list_part_set_fonts);
CIV3_HAND_WRITTEN(list_set_normal_text_style);
CIV3_HAND_WRITTEN(list_set_selected_text_style);
CIV3_HAND_WRITTEN(list_set_alternate_text_style);
CIV3_HAND_WRITTEN(list_part_set_bounds_rect);
CIV3_HAND_WRITTEN(surface_draw_text_left_in_rect);
CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(pcx_read);
CIV3_HAND_WRITTEN(sprite_copy_surface);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(surface_draw_text);
CIV3_HAND_WRITTEN(surface_draw_text_centered);
CIV3_HAND_WRITTEN(player_food_cost_factor);
CIV3_HAND_WRITTEN(date_format);
CIV3_HAND_WRITTEN(date_append_text);
CIV3_HAND_WRITTEN(city_count_improvements_with_flag);
CIV3_HAND_WRITTEN(resource_is_luxury);
CIV3_HAND_WRITTEN(luxury_list_reset);
CIV3_HAND_WRITTEN(luxury_list_at);
CIV3_HAND_WRITTEN(vector_out_of_range);
CIV3_HAND_WRITTEN(lava_size);
CIV3_HAND_WRITTEN(luxury_list_construct);
CIV3_HAND_WRITTEN(luxury_list_destruct);
CIV3_HAND_WRITTEN(animation_decode_frame);
CIV3_HAND_WRITTEN(game_has_setup_kind);
CIV3_HAND_WRITTEN(animation_player_palette);
CIV3_HAND_WRITTEN(flc_player_sprite);
CIV3_HAND_WRITTEN(sprite_draw_filtered);
CIV3_HAND_WRITTEN(sprite_draw_blended);

namespace civ3::ui {

namespace {

CIV3_GLOBAL(citizen_head_width, citizen_head_width, int32_t);
CIV3_GLOBAL(plane_sprites, plane_sprites, embed<Sprite>[6]);
CIV3_GLOBAL(small_plane_sprites, small_plane_sprites, embed<Sprite>[6]);
CIV3_GLOBAL(citizen_tip_text, citizen_tip_text, char[0x104]);
CIV3_GLOBAL(unhappiness_cause_names, unhappiness_cause_names, char[City::unhappy_causes][0x104]);

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
bool yes(uint32_t al) { return static_cast<uint8_t>(al) != 0; }

bool multiplayer(rc::Cpu& c) { return yes(static_cast<uint32_t>(civ3::direct<civ3::net::is_multiplayer>(c))); }

// The player's city, or another's for anyone outside a network game with
// the debug bits' 4, which a network game clears, as the draft button's
// test inlines it.
bool controls_inline(rc::Cpu& c, City city) {
	if (city.owner() == static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get())) return true;
	if (multiplayer(c)) return false;
	Game game = the_game(c);
	if (multiplayer(c)) game.debug_bits() &= ~0x0cu;
	return (game.debug_bits() & 4) == 4;
}

// A list's virtual bases, by its vbtable from its vbptr: its form and its
// list part.
Form list_form(TaggedListBox list) { return list.box().window(); }
ListBoxBase list_part(TaggedListBox list) { return list.box().base(); }
Form queue_list_form(CityForm self) { return list_form(self.queue_list()); }

// The production queue's window's surface, or none for none, as the casts
// compile to.
uint32_t queue_surface(CityForm self) { return self.queue_window().addr ? self.queue_window().surface().addr : 0; }

// The type of the production list's row that its rows' cursor is on, its
// item's tag (City::unit or City::improvement), or none without rows.
uint32_t chosen_type(CityForm self) {
	const NameList rows = list_part(self.production_list()).rows();
	return rows.first() ? rows.current().unknown_8().get() : 0;
}

// Whether the shown city has the improvement queued or builds it.
bool queued_or_built(City city, int32_t building) {
	for (int32_t k = 0; k < city.queue_count(); ++k) {
		const CityOrder o = city.queue()[u32(k)];
		if (o.id() == building && o.type() == City::improvement) return true;
	}
	return city.order().type() == City::improvement && city.order().id() == building;
}

// The unit's animation's FLC player (its +0x58), whose sprite is its
// frame.
constexpr uint32_t animation_flc_at = 0x58;

// A record of the buildings' art (improvement_art's), its kind first and
// its row in the art's pictures second.

// The production list's window's flag (Window::flags) that its layout adds,
// which is not known.
constexpr uint32_t production_list_flag = 0x80000;

// The production queue's chosen row after a change at `row`, round the
// queue's nine.
int32_t next_row(int32_t row) { return (row + 1) % 9; }

// The screen moved on to `other`, a city of the shown one's owner: the
// production list and queue closed, the citizens' box laid out anew, the
// map centred two tiles above it, the unit it builds loaded, the citizens
// drawn and the draft button shown where the city can draft, then the
// screen refreshed. The next city's walk clears the units' first row after
// centring the map, the previous city's before.
void go_to(rc::Cpu& c, CityForm self, uint32_t other, bool rows_first) {
	::civ3::Window(c, self.queue_window().addr).close(c);
	direct<city_form_close_production>(c, self);
	direct<city_form_close_queue>(c, self);
	self.city() = other;
	direct<city_form_center>(c, self);
	map_city_shown(c).set(self.city().get());
	if (rows_first) self.first_unit_row() = 0;
	const auto city = [&] { return City(c, self.city()); };
	civ3::direct<civ3::ui::main_screen_center_on>(c, civ3::the_main_screen(c), city().x(),
		city().y() + 2, 0, 1, 1);
	if (!rows_first) self.first_unit_row() = 0;
	if (city().order().type() == City::unit) load_unit_animation(c, self);
	civ3::direct<civ3::ui::animator_run>(c, civ3::the_animator(c));
	direct<city_draw_citizens>(c, City(c, self.city()), self.form().surface().addr, UiRect(c, self.citizens_box().addr), uint8_t{0});
	const Button draft = self.draft_button();
	if (yes(static_cast<uint32_t>(civ3::direct<civ3::cities::can_draft>(c, civ3::City(c, self.city()), civ3::Citizen(c, 0)))) && controls_inline(c, city()))
		::civ3::Window(c, draft.addr).open(c, 0);
	else
		::civ3::Window(c, draft.addr).close(c);
	::civ3::Window(c, self.addr).refresh(c);
}

// Whether the city list holds another city than `self`'s one: its count
// (the slots up to the last, less the free ones) above 1.
bool more_than_one_city(const IdList& list) { return list.last() - list.free_count() + 1 > 1; }

// The city in slot `k` where it is the owner's, as the walks inline the
// list's lookup.
uint32_t owners_city(const IdList& list, int32_t k, uint8_t owner) {
	const uint32_t city = list.object(k);
	return city && City(list.mem, city).owner() == owner ? city : 0;
}

} // namespace

void city_form_center(rc::Cpu& c, CityForm self) {
	const int32_t free_x = civ3::the_scenario(c).screen_width() - self.background().width();
	const int32_t top = (civ3::the_scenario(c).screen_height() - self.background().height()) / 2;
	// A head for each citizen, up to 16.
	int32_t heads = 1;
	if (self.city()) {
		const int32_t size = City(c, self.city()).population().size();
		heads = (size > 15 ? 15 : size) + 1;
	}
	const Array<Field<int32_t>, 4> box = self.citizens_box();
	box[1] = top + 0x1b1;
	const int32_t left = free_x / 2 - 25 * heads + 0x200;
	box[0] = left;
	box[3] = top + 0x1e3;
	box[2] = left + (heads * 5 + 10) * 10;
}

void city_form_close_queue(rc::Cpu& c, CityForm self) {
	if (!self.queue_shown()) return;
	::civ3::Window(c, queue_list_form(self).addr).close(c);
	self.queue_shown() = 0;
	::civ3::Window(c, self.addr).refresh(c);
}

void city_form_close_production(rc::Cpu& c, CityForm self) {
	if (!self.list_shown()) return;
	direct<tagged_list_box_clear_values>(c, self.production_list());
	direct<list_box_clear>(c, self.production_list().box());
	self.list_shown() = 0;
	if (civ3::direct<civ3::engine::window_shown>(c, civ3::Window(c, queue_list_form(self).addr)) && self.queue_shown()) {
		::civ3::Window(c, queue_list_form(self).addr).close(c);
		self.queue_shown() = 0;
		::civ3::Window(c, self.addr).refresh(c);
	}
}

void city_form_close(rc::Cpu& c, CityForm self) {
	if (!self.open()) return;
	self.open() = 0;
	::civ3::Window(c, self.addr).close(c);
	// The main screen as the screen found it.
	civ3::the_scenario(c).map_zoomed() = city_form_kept_zoom(c).get();
	if (self.city()) {
		const City city(c, self.city());
		civ3::direct<civ3::ui::main_screen_center_on>(c, civ3::the_main_screen(c),
			int32_t{city.x()}, int32_t{city.y()}, 0, 1, 0);
	}
	civ3::direct<civ3::ui::animator_run>(c, civ3::the_animator(c));
	::civ3::Window(c, self.queue_window().addr).close(c);
	if (self.list_shown()) {
		direct<tagged_list_box_clear_values>(c, self.production_list());
		direct<list_box_clear>(c, self.production_list().box());
		self.list_shown() = 0;
		if (civ3::direct<civ3::engine::window_shown>(c, civ3::Window(c, queue_list_form(self).addr))) direct<city_form_close_queue>(c, self);
	}
	direct<city_form_close_queue>(c, self);
	self.city() = 0;
	direct<city_form_center>(c, self);
	the_animator(c).battle_shown() &= ~1;
	map_city_shown(c) = nullptr;
	const MainScreen screen = civ3::the_main_screen(c);
	civ3::direct<civ3::ui::main_screen_scroll_to>(c, civ3::MainScreen(c, screen.addr), screen.scroll_x(),
		screen.scroll_y(), 0, 1);
	direct<window_refresh>(c, Form(c, civ3::the_main_screen(c).addr));
	direct<window_refresh>(c, Form(c, civ3::the_main_gui(c).addr));
	civ3::direct<civ3::engine::window_present>(c, civ3::Form(c, civ3::the_main_screen(c).addr), 0);
	if (city_form_kept_log(c)) {
		for (const Form panel : {net::screens::turn_panel_1(c), net::screens::turn_panel_2(c), net::screens::turn_panel_3(c)})
			panel.window().open(c, 0);
		if (!civ3::the_main_screen(c).main_gui_open()) {
			civ3::the_main_screen(c).main_gui_open() = 1;
			::civ3::Window(c, civ3::the_main_gui(c).addr).refresh(c);
		} else {
			direct<window_open>(c, Window(c, civ3::the_main_gui(c).addr), 0u);
		}
	}
	// The key that closed it to an advisor (F1 to F6), passed on to the main
	// screen.
	if (const int32_t key = self.opener()) {
		const uint32_t window = civ3::engine::window_graphics(c)->window_handle(c);
		platform::timer::post(c, window, 0x100, u32(key), 0);
		self.opener() = 0;
	}
}

void city_form_next_city(rc::Cpu& c, CityForm self) {
	const IdList list = the_city_list(c);
	if (!more_than_one_city(list)) return;
	const City city(c, self.city());
	const int32_t id = city.id();
	// From the one after it round to it: past the last back to the first,
	// which is the shown city itself where it is the first.
	for (int32_t k = id == list.last() ? 0 : id + 1; k != id; ++k) {
		if (k > list.last()) k = 0;
		if (const uint32_t other = owners_city(list, k, city.owner())) {
			go_to(c, self, other, false);
			return;
		}
	}
}

void city_form_previous_city(rc::Cpu& c, CityForm self) {
	const IdList list = the_city_list(c);
	if (!more_than_one_city(list)) return;
	const City city(c, self.city());
	const int32_t id = city.id();
	for (int32_t k = id == 0 ? list.last() : id - 1; k != id; --k) {
		if (k < 0) k = list.last();
		if (const uint32_t other = owners_city(list, k, city.owner())) {
			go_to(c, self, other, true);
			return;
		}
	}
}

void city_form_queue_set(rc::Cpu& c, CityForm self, int32_t type, int32_t id, int32_t row, uint32_t add) {
	const City city(c, self.city());
	// In a network game the change goes to the host, with the queue's chosen
	// row; the screen shows it when the host's message comes back
	// (city_form_queue_changed).
	if (multiplayer(c)) {
		const int32_t selected = list_part(self.queue_list()).selected();
		direct<net::send_queue_set>(c, the_mp_object(c), city, type, id, row, add, selected);
		return;
	}
	::civ3::Window(c, queue_list_form(self).addr).close(c);
	civ3::direct<civ3::engine::sprite_draw>(c, civ3::Sprite(c, self.queue_box().addr),
		civ3::Surface(c, queue_surface(self)), 0, 0, civ3::Palette(c, 0));
	// An improvement that the city has queued or builds is not queued again.
	if (type == City::improvement) {
		if (queued_or_built(City(c, self.city()), id)) {
			direct<city_form_queue_fill>(c, self);
			direct<city_form_lay_out_production>(c, self);
			return;
		}
		direct<list_box_select_row>(c, self.production_list().box(), -1, 1);
	}
	civ3::direct<civ3::cities::queue_set>(c, civ3::City(c, self.city()), type, id, row, static_cast<int32_t>(add));
	if (add == 1) City(c, self.city()).queue_row() = next_row(list_part(self.queue_list()).selected());
	direct<city_form_queue_fill>(c, self);
	direct<city_form_list_refresh>(c, self.production_list());
	direct<city_form_lay_out_production>(c, self);
}

void city_form_queue_changed(rc::Cpu& c, CityForm self, int32_t type, int32_t id, uint32_t add, int32_t row) {
	if (multiplayer(c) && !civ3::direct<civ3::engine::window_shown>(c, civ3::Window(c, self.addr))) return;
	::civ3::Window(c, queue_list_form(self).addr).close(c);
	civ3::direct<civ3::engine::sprite_draw>(c, civ3::Sprite(c, self.queue_box().addr),
		civ3::Surface(c, queue_surface(self)), 0, 0, civ3::Palette(c, 0));
	if (type == City::improvement) {
		if (multiplayer(c)) City(c, self.city()).queue_row() = next_row(row);
		if (queued_or_built(City(c, self.city()), id)) {
			direct<city_form_queue_fill>(c, self);
			direct<city_form_lay_out_production>(c, self);
			return;
		}
		direct<list_box_select_row>(c, self.production_list().box(), -1, 1);
	}
	if (add == 1) City(c, self.city()).queue_row() = next_row(row);
	direct<city_form_queue_fill>(c, self);
	direct<city_form_list_refresh>(c, self.production_list());
	direct<city_form_lay_out_production>(c, self);
}

void city_form_lay_out_production(rc::Cpu& c, CityForm self) {
	const Form window = self.queue_window();
	const uint32_t window_jgl = window.surface().jgl_surface();
	const int32_t height = window_jgl ? static_cast<int32_t>(::civ3::JglSurface(c, window_jgl).height(c)) : 0;
	// What the queue leaves of the window's height, which the list takes.
	const int32_t room = height - queue_list_form(self).window().area_bottom() - 0x1e;
	const Form list = list_form(self.production_list());
	::civ3::Window(c, list.addr).close(c);
	const uint32_t font = civ3::ui::font_get_at(c, 0, 0xa, 1, 0).addr;
	civ3::direct<civ3::engine::sprite_draw>(c, civ3::Sprite(c, self.queue_box().addr),
		civ3::Surface(c, queue_surface(self)), 0, 0, civ3::Palette(c, 0));
	// The queue's title, red with Shift held (its orders then go into the
	// queue rather than the city's production).
	const bool shift = civ3::city_form_shift_held(c) != 0;
	const uint32_t color = shift ? 0x80007c00u : 0x80000000u;
	const Surface surface = window.surface();
	civ3::direct<civ3::engine::surface_set_style0>(c, civ3::Surface(c, surface.addr), color, ~0u, 2, 2);
	// The original reads the rectangle without a test, as the queue's window
	// always has a jgl surface.
	const UiRect rect(c, surface.jgl_surface() ? civ3::engine::WindowSurface(c, surface.jgl_surface()).bounds(c).addr : 0);
	if (const uint32_t title = self.queue_texts()[shift ? 1 : 0]) {
		const int32_t width = rect.right() - rect.left();
		civ3::direct<civ3::engine::surface_draw_text_centered_in>(c, civ3::Surface(c, surface.addr),
			civ3::DrawingFont(c, font), title, 5, 0xb, u32(width), Bytes(c, title).str().size());
	}
	// The list laid out below the queue, as wide as its window was.
	const uint32_t list_jgl = list.surface().jgl_surface();
	const int32_t width = list_jgl ? static_cast<int32_t>(civ3::engine::WindowSurface(c, list_jgl).width(c)) : 0;
	::civ3::Window(c, list.addr).resize(c, width, room, 0, 0);
	const ListBoxBase part = list_part(self.production_list());
	part.height() = list.window().area_bottom() - list.window().area_top();
	const ListBox box = self.production_list().box();
	box.on_select() = 0;
	const int32_t top = queue_list_form(self).window().area_bottom() + 0x14;
	part.attach_to(c, window.window(), 5, top, 0x20);
	list.window().flags() |= production_list_flag;
	box.on_select() = code_of<&city_form_production_choose>().addr;
	::civ3::Window(c, list.addr).open(c, 0);
	::civ3::Window(c, window.addr).refresh(c);
	const int32_t bottom = queue_list_form(self).window().area_bottom();
	civ3::direct<civ3::engine::sprite_draw>(c, civ3::Sprite(c, self.queue_bar().addr),
		civ3::Surface(c, queue_surface(self)), 3, u32(bottom + 0xa), civ3::Palette(c, 0));
	::civ3::Window(c, window.addr).present(c);
}

void city_form_choose_order(rc::Cpu& c, CityForm self, int32_t id) {
	civ3::direct<civ3::game::play_sound_effect>(c, 5);
	if ((platform::input::asynchronous_key_state(c, 0x10) >> 8) & 0xff) self.adding_to_queue() = 1;
	if (self.adding_to_queue()) {
		// Into the queue at its chosen row, at most just past its last.
		const int32_t count = City(c, self.city()).queue_count();
		if (list_part(self.queue_list()).selected() > count)
			direct<list_box_select_row>(c, self.queue_list().box(), count, 1);
		const int32_t row = list_part(self.queue_list()).selected();
		direct<city_form_queue_set>(c, self, static_cast<int32_t>(chosen_type(self)), id, row, 1u);
		self.adding_to_queue() = 0;
		return;
	}
	// An improvement the city has queued or builds is not chosen again.
	if (chosen_type(self) == City::improvement && queued_or_built(City(c, self.city()), id)) return;
	if (multiplayer(c)) {
		direct<net::send_production>(c, the_mp_object(c), City(c, self.city()), chosen_type(self), id);
		self.adding_to_queue() = 0;
		return;
	}
	direct<cities::set_production>(c, City(c, self.city()), static_cast<int32_t>(chosen_type(self)), id, 1u);
	self.adding_to_queue() = 0;
}

void city_form_after_draft(rc::Cpu& c, CityForm self) {
	if (!yes(static_cast<uint32_t>(civ3::direct<civ3::cities::can_draft>(c, civ3::City(c, self.city()), civ3::Citizen(c, 0)))))
		::civ3::Window(c, self.draft_button().addr).close(c);
	::civ3::Window(c, self.addr).refresh(c);
}

int32_t city_form_citizen_place(rc::Cpu& c, CityForm self, Citizen citizen) {
	const City city(c, self.city());
	const int32_t last = city.citizens().last();
	int32_t place = 0;
	// The heads by mood, a place apart between moods that have any.
	for (int32_t mood = 0; mood < 5; ++mood) {
		bool any = false;
		for (int32_t k = 0; k <= last; ++k) {
			if (!city.citizens().slots().get() || k < 0 || k > last) continue;
			const uint32_t item = city.citizens().slots()[u32(k)].item();
			if (!item || item == IdList::item_base) continue;
			const Citizen z(c, item - IdList::item_base);
			if (z.mood() != mood) continue;
			any = true;
			if (z == citizen) return place;
			++place;
		}
		if (any) ++place;
	}
	return -1;
}

void city_form_citizen_tip(rc::Cpu& c, CityForm self, int32_t x, int32_t y, bool popup, bool again) {
	// The tip's rectangle, the causes' indexes and shares as the sort takes
	// them, and a line of the popup, where the original's frame has them;
	// the calls go below it.
	constexpr uint32_t depth = 0x178;
	const Frame frame(c);
	const UiRect rect = frame.local<UiRect>(0x158);
	const Array<Field<int32_t>, 9> causes = frame.local<int32_t[9]>(0x148), shares = frame.local<int32_t[9]>(0x124);
	const Text<0x100> line = frame.local<char[0x100]>(0x100);
	const uint32_t box = self.citizens_box().addr;
	bool hide = false;
	if (civ3::platform_at<platform::rect::contains>(c, depth, box, u32(x), u32(y))) {
		const auto at = [&] { return direct_at<city_citizen_at>(c, depth, City(c, self.city()), x, y, UiRect(c, box)); };
		const int32_t n = at();
		if (n == self.hover_citizen() && !again) return;
		const Citizen citizen(c, direct_at<id_list::object>(c, depth, City(c, self.city()).citizens(), at()));
		if (citizen) {
			direct_at<city_form_citizen_place>(c, depth, self, citizen);
			rect.left() = x;
			rect.top() = self.citizens_box()[1];
			rect.right() = x + citizen_head_width(c);
			rect.bottom() = rect.top() + 0x19;
			// An unhappy citizen's popup of the causes of the city's unhappiness,
			// by their shares.
			if (citizen.mood() == Citizen::unhappy && popup) {
				const Popup form(c, direct_at<get_popup_form>(c, depth).addr);
				int32_t listed = 0;
				const City city(c, self.city());
				for (uint32_t k = 0; k < 9; ++k) {
					const uint8_t share = city.unhappiness()[k];
					if (share) ++listed;
					causes[k] = static_cast<int32_t>(k);
					shares[k] = share;
				}
				civ3::direct_at<civ3::engine::sort_by_values>(c, depth, 9, causes.addr, shares.addr, true);
				civ3::direct_at<civ3::ui::popup_clear_choices>(c, depth, civ3::Popup(c, form.addr), 0, 0);
				const uint32_t title = civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
					civ3::StringPool(c, civ3::the_text_buffer(c).addr),
					text_labels(c)[labels::unhappiness_causes / sizeof(uint32_t)].get()).addr;
				civ3::direct_at<civ3::ui::popup_set_title>(c, depth, civ3::Popup(c, form.addr), title);
				for (int32_t k = 0; k < listed; ++k) {
					const uint32_t cause = u32(causes[u32(k)]);
					civ3::crt::format(c, line.addr, ::source_literals::str_unhappiness_share.ptr().addr,
						shares[u32(k)].get(),
						civ3::crt::string_arg(c, unhappiness_cause_names(c)[cause].addr));
					direct_at<popup_add_text>(c, depth, form, gaddr<const char>(line.addr), false);
				}
				direct_at<popup_show>(c, depth, form, 0, 0);
			}
			civ3::direct_at<civ3::citizens::set_tip>(c, depth, civ3::Citizen(c, citizen.addr));
			Bytes(c, citizen_tip_text(c).addr).strcpy(Bytes(c, citizen.tip().addr));
			civ3::direct_at<civ3::engine::window_show_tip>(c, depth, civ3::Window(c, self.addr),
				citizen_tip_text(c).addr, civ3::UiRect(c, rect.addr));
			civ3::direct_at<civ3::engine::window_present_pending>(c, depth);
			self.tip_shown() = 1;
			self.hover_citizen() = n;
		} else if (self.hover_citizen() != -1) {
			hide = true;
		}
	} else {
		hide = true;
	}
	if (self.hover_citizen() != -1 && hide) {
		civ3::direct_at<civ3::engine::tooltip_hide>(c, depth);
		self.hover_citizen() = -1;
		self.unknown_19d0() = 0;
	}
}

namespace {

// The map's zoom (its slot 0x28), by which a tile is drawn 0x80 by 0x40
// pixels, or 0x40 by 0x20 zoomed out.
bool zoomed(rc::Cpu& c, uint32_t depth) {
	return static_cast<uint8_t>(the_map(c).zoomed_at(c, depth)) != 0;
}
int32_t tile_width(rc::Cpu& c, uint32_t depth) { return zoomed(c, depth) ? 0x40 : 0x80; }
int32_t tile_height(rc::Cpu& c, uint32_t depth) { return zoomed(c, depth) ? 0x20 : 0x40; }

// The map's tile at (x, y), its index as the original computes it inline.
int32_t tile_index(const Map& map, int32_t x, int32_t y) {
	return static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xffff) >> 1)) & 0xffff);
}

// The player's city, or another's for anyone outside a network game with
// the debug bits' `bit`, which a network game clears.
bool owner_or_debug(rc::Cpu& c, uint32_t owner, uint32_t bit) {
	if (owner == static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get())) return true;
	Game game = the_game(c);
	if (multiplayer(c)) game.debug_bits() &= ~0x0cu;
	return (game.debug_bits() & bit) == bit;
}

} // namespace

bool city_form_draw_highlighted_yields(rc::Cpu& c, CityForm self, int32_t x, int32_t y, int32_t n) {
	// The city's place on the screen and the tile's offset, where the
	// original's frame has them; the calls go below it.
	constexpr uint32_t depth = 0x20;
	const Frame frame(c);
	Local<int32_t> sx = frame.local<int32_t>(0x14), sy = frame.local<int32_t>(0x10);
	const Local<int32_t> dx = frame.local<int32_t>(8), dy = frame.local<int32_t>(4);
	const City city(c, self.city());
	direct_at<main_screen_tile_to_point>(c, depth, civ3::the_main_screen(c), int32_t{city.x()},
	                                     int32_t{city.y()}, sx.ptr(), sy.ptr());
	sx = sx.get() + tile_width(c, depth) / 2;
	sy = sy.get() + tile_height(c, depth) / 2;
	direct_at<map::neighbor_offset>(c, depth, n, dx.ptr(), dy.ptr());
	const int32_t px = tile_width(c, depth) / 2 * dx.get() + sx.get();
	const int32_t py = tile_height(c, depth) / 2 * dy.get() + sy.get();
	const Map map = the_map(c);
	const auto tile = [&] { return direct_at<map::tile>(c, depth, map, tile_index(map, x, y)); };
	const uint32_t surface = self.form().surface().addr;
	// A tile of another city's area marked as worked elsewhere.
	if (!direct_at<tile::has_city>(c, depth, tile()) && tile().city_area() != -1 &&
	    tile().city_area() != City(c, self.city()).id()) {
		const int32_t w = tile_width(c, depth) / 2;
		const int32_t h = tile_height(c, depth) / 2;
		civ3::direct_at<civ3::engine::sprite_draw>(c, depth, worked_elsewhere_marker(c),
			civ3::Surface(c, surface), u32(px - w), u32(py - h), civ3::Palette(c, 0));
	}
	// The tile highlighted before, unless it is this one, given back its
	// yields.
	if (self.hover_tile()) {
		if (self.hover_tile() == tile().addr) return true;
		direct_at<city_form_draw_yields>(c, depth, self);
	}
	if (tile().city_area() != City(c, self.city()).id()) return false;
	civ3::direct_at<civ3::map::draw_tile_yields>(c, depth, the_map(c), civ3::Surface(c, surface), x,
		y, px, py, static_cast<int32_t>(City(c, self.city()).owner()), true);
	::civ3::Window(c, self.addr).present(c);
	return true;
}

bool city_form_hover_tile(rc::Cpu& c, CityForm self, int32_t x, int32_t y) {
	// The tile's place, where the original's frame has it; the calls go
	// below it.
	constexpr uint32_t depth = 0x14;
	const Frame frame(c);
	const Local<int32_t> tx_at = frame.local<int32_t>(4), ty_at = frame.local<int32_t>(8);
	const auto city = [&] { return City(c, self.city()); };
	// The player's city, or another's with the debug bits' 8.
	if (!owner_or_debug(c, city().owner(), 8)) return false;
	if (static_cast<uint32_t>(civ3::direct_at<civ3::ui::main_screen_tile_from_point>(c, depth, civ3::the_main_screen(c),
		x, y, tx_at.ptr(), ty_at.ptr())))
		return false;
	const Map map = the_map(c);
	const int32_t tx = tx_at.get(), ty = ty_at.get();
	if (tx < 0 || tx >= map.width() || ty < 0 || ty >= map.height()) return false;
	const auto n = civ3::direct_at<civ3::map::neighbor_index>(c, depth,
		the_map(c), int32_t{city().x()}, int32_t{city().y()}, tx, ty, 21);
	if (n >= 21 || n < 0) return false;
	// The tile's worker among the city's citizens.
	const Citizen worker(c, civ3::direct_at<civ3::cities::worker_of_tile>(c, depth, civ3::City(c, self.city()),
		u32(n)).addr);
	if (!worker) return false;
	if (!direct_at<city_form_draw_highlighted_yields>(c, depth, self, tx, ty, n) && self.hover_tile()) {
		self.hover_tile() = 0;
		return true;
	}
	// The citizens drawn again, the worker's head highlighted.
	const uint32_t box = self.citizens_box().addr;
	const uint32_t jgl = self.form().surface().jgl_surface();
	civ3::direct_at<civ3::engine::form_fill_area>(c, depth, civ3::Form(c, self.addr), civ3::UiRect(c, box),
		jgl ? civ3::engine::WindowSurface(c, jgl).clear_colour_at(c, depth) : 0xff);
	direct_at<city_draw_citizens>(c, depth, City(c, self.city()), self.form().surface().addr, UiRect(c, box), uint8_t{0});
	self.hover_tile() = direct_at<map::tile>(c, depth, map, tile_index(map, tx, ty)).addr;
	const int32_t place = direct_at<city_form_citizen_place>(c, depth, self, worker);
	if (place <= -1) return true;
	const Array<Field<int32_t>, 4> heads = self.citizens_box();
	const int32_t room = heads[2] - heads[0], w = citizen_head_width(c);
	const int32_t count = city().population().size() + 4;
	int32_t step = w;
	if (count > 1 && w * count > room) {
		step = (room - w) / (count - 1);
		step = w < 1 || step < 1 ? 1 : step > w ? w : step;
	}
	civ3::direct_at<civ3::engine::sprite_draw>(c, depth, civ3::Sprite(c, self.citizens_head().addr),
		civ3::Surface(c, self.form().surface().addr), u32(step * place + heads[0]), u32(heads[1].get()),
		civ3::Palette(c, 0));
	self.citizens_due() = 1;
	if (city().owner() != static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get())) {
		if (multiplayer(c)) return true;
		if (!owner_or_debug(c, city().owner(), 4)) return true;
	}
	// The mouse's region the worker's, with the sound of the mouse onto it.
	const int32_t region = -0x17 - worker.index();
	if (self.hover_region() != region) {
		self.hover_region() = region;
		if (civ3::direct_at<civ3::engine::feedback_on>(c, depth)) civ3::direct_at<civ3::engine::feedback_play>(c, depth,
			::civ3::source_literals::str_mouseoverleft.ptr().addr);
	}
	return true;
}

int32_t city_form_unit_row_at(rc::Cpu& c, CityForm self, int32_t x, int32_t y) {
	// The row's rectangle, where the original's frame has it; the calls go
	// below it.
	constexpr uint32_t depth = 0x20;
	const UiRect rect = Frame(c).local<UiRect>(0x10);
	const Array<Field<int32_t>, 4> box = self.units_box();
	rect.left() = box[0];
	rect.top() = box[1];
	rect.right() = box[0] + 0x20;
	rect.bottom() = box[3];
	const City city(c, self.city());
	const int16_t cx = city.x();
	const int32_t cy = city.y();
	const Map map = the_map(c);
	int32_t row = 0;
	if (cx < 0 || cx >= map.width() || cy < 0 || cy >= map.height()) return -1;
	const Tile t = direct_at<map::tile>(c, depth, map, tile_index(map, cx, cy));
	// The units of the city's tile, as the original inlines tile_units_get:
	// a row of 0x20 pixels each, from the left of the units' box.
	const TileUnits slots = the_tile_units(c);
	int32_t next = 0;
	const auto get = [&](int32_t slot) {
		if (slots.slots().get() && slot >= 0 && slot <= slots.last()) {
			const TileUnitSlot s = slots.slots()[u32(slot)];
			next = s.next();
			return s.unit().get();
		}
		next = -1;
		return slots.no_unit().get();
	};
	for (int32_t id = get(static_cast<int32_t>(t.get_unit_at(c, depth))); id != -1; id = get(next)) {
		if (!the_unit_list(c).object(id)) continue;
		if (civ3::platform_at<platform::rect::contains>(c, depth, rect.addr, u32(x), u32(y))) return row;
		civ3::platform_at<platform::rect::offset>(c, depth, rect.addr, 0x20, 0);
		++row;
	}
	return -1;
}

void city_form_list_refresh(rc::Cpu& c, TaggedListBox self) {
	const NameList rows = list_part(self).rows();
	rows.rewind();
	// Each improvement's row's value: 1 where the shown city cannot build it
	// yet (it would be second in the queue), has it queued or builds it, 0
	// where it can; 0 for every row with Shift held.
	for (int32_t k = 0; k < rows.count(); ++k) {
		if (rows.first() && rows.current().unknown_8() == City::improvement) {
			uint32_t value = 0;
			if (!civ3::city_form_shift_held(c)) {
				const City city(c, civ3::the_city_form(c).city().get());
				const auto id = [&] { return rows.first() ? rows.at_cursor().id().get() : 0; };
				if (!direct<cities::can_build_improvement>(c, city, id(), 1u))
					value = 1;
				else
					value = queued_or_built(City(c, civ3::the_city_form(c).city().get()), id()) ? 1 : 0;
			}
			Bytes(c, self.values()).at<uint32_t>(sizeof(uint32_t) * u32(k)).set(value);
		}
		rows.advance();
	}
	::civ3::Window(c, list_form(self).addr).refresh(c);
}

void tagged_list_box_set_rect(rc::Cpu& c, TaggedListBox self, gaddr<void> rect, uint32_t flag) {
	direct<list_box_clear>(c, self.box());
	civ3::direct<civ3::ui::list_part_set_bounds_rect>(c, civ3::ListBoxBase(c, list_part(self).addr),
		civ3::UiRect(c, rect.addr), static_cast<int32_t>(flag));
}

Sprite city_form_building_icon(rc::Cpu& c, CityForm self, int32_t building, bool large) {
	direct<city_form_load_improvement_art>(c, self);
	const Ptr<Sprite> icons = large ? self.improvement_icons_large() : self.improvement_icons_small();
	return icons[u32(building)];
}

void city_form_load_improvement_art(rc::Cpu& c, CityForm self) {
	// The picture's surface, where the original's frame has it; the calls go
	// below it.
	constexpr uint32_t depth = 0x2dc;
	const Surface surface = Frame(c).local<Surface>(0x2c4);
	civ3::direct_at<civ3::engine::surface_construct>(c, depth, civ3::Surface(c, surface.addr));
	// The era and the culture group of the shown city's owner, or the screen
	// player's without a city, which the art's columns are of.
	const uint32_t owner = self.city() ? uint32_t{City(c, self.city()).owner()} : static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get());
	self.era() = player(c, owner).era();
	const biq::Civilization civ = civ3::the_scenario(c).civilizations()[u32(player(c, owner).race())];
	self.culture_group() = civ.culture_group();
	bool changed = false;
	if (self.era() != self.art_era() || self.culture_group() != self.art_culture_group()) {
		self.art_era() = self.era();
		changed = true;
		self.art_culture_group() = self.culture_group();
	}
	const auto count = [&] { return civ3::the_scenario(c).building_count().get(); };
	const auto delete_array = [&](Ptr<Sprite> array) {
		if (const uint32_t old = array.get()) {
			Sprite(c, old).delete_vector_at(c, depth, 3);
			array = nullptr;
		}
	};
	// Read again where they are missing or the era or culture changed.
	if (self.improvement_icons_small() && self.improvement_icons_large() && !changed) {
		civ3::direct_at<civ3::engine::surface_destruct>(c, depth, civ3::Surface(c, surface.addr));
		return;
	}
	delete_array(self.improvement_icons_small());
	delete_array(self.improvement_icons_large());
	// An array of the heap of `n` sprites, new[]'s, its count before it.
	const auto sprites = [&](int32_t n) -> uint32_t {
		const uint32_t block = direct_at<crt::operator_new>(c, depth, u32(n) * Sprite::size + 4).addr;
		if (!block) return 0;
		Bytes(c, block).at<int32_t>(0).set(n);
		direct_at<crt::eh_vector_constructor_iterator>(c, depth, gaddr<void>(block + 4), Sprite::size, n,
		                                               ::civ3::code_of<&civ3::engine::sprite_construct>().addr, ::civ3::code_of<&civ3::engine::sprite_destruct>().addr);
		return block + 4;
	};
	const auto read = [&](uint32_t name) {
		const uint32_t path =
		    direct_at<paths::scenario_resolve>(c, depth, civ3::the_scenario(c), gaddr<const char>(name), true).addr;
		civ3::direct_at<civ3::engine::pcx_read>(c, depth, civ3::Surface(c, surface.addr), path, 0, 0, 0x100, 1);
	};
	// A building's column in the art: of its era, of its culture group, or the
	// first, by its art's kind; its row its art's.
	const auto column = [&](ImprovementArt art) -> int32_t {
		switch (art.kind()) {
		case 1: return self.era();
		case 2: return self.culture_group();
		default: return 0;
		}
	};

	const auto cut = [&](Sprite sprite, int32_t x, int32_t y, int32_t w, int32_t h) {
		civ3::direct_at<civ3::engine::sprite_copy_surface>(c, depth, sprite,
			civ3::Surface(c, surface.addr), x, y, w, h, 1, 1);
	};
	if (const int32_t n = count()) self.improvement_icons_small().set(sprites(n));
	read(::source_literals::str_art_city_buildings_small.ptr().addr);
	for (int32_t b = 0; b < count(); ++b) {
		const ImprovementArt art = the_improvement_art(c)[b];
		const int32_t row = art.number(), col = column(art);
		cut(self.improvement_icons_small()[u32(b)], (col + 1) * 0x21, (row + 1) * 0x21, 0x20, 0x20);
	}
	self.improvement_icons_large().set(sprites(count()));
	if (count()) read(::source_literals::str_art_city_buildings_large.ptr().addr);
	for (int32_t b = 0; b < count(); ++b) {
		const ImprovementArt art = the_improvement_art(c)[b];
		const int32_t row = art.number(), col = column(art);
		cut(self.improvement_icons_large()[u32(b)], col * 0x33 + 0x21, row * 0x29 + 0x21, 0x32, 0x28);
	}
	civ3::direct_at<civ3::engine::surface_destruct>(c, depth, civ3::Surface(c, surface.addr));
}

uint32_t city_form_draw_improvement_text(rc::Cpu& c, uint32_t form, int32_t id, int32_t, UiRect box, gaddr<const char> text) {
	// The text's box, where the original's frame has it; the call goes below
	// it.
	constexpr uint32_t depth = 0x14;
	const UiRect rect = Frame(c).local<UiRect>(0x10);
	rect.left() = box.left();
	rect.top() = box.top();
	rect.right() = box.right();
	rect.bottom() = (box.bottom() - box.top()) / 2 + box.top();
	direct_at<city_form_load_improvement_art>(c, depth, civ3::the_city_form(c));
	// Right of the icon, two pixels down and to the right.
	const int32_t width = building_icons(c)[u32(id)].width();
	rect.left() = rect.left() + width + 2;
	rect.top() = rect.top() + 2;
	rect.right() = rect.right() + 2;
	rect.bottom() = rect.bottom() + 2;
	if (text.addr)
		civ3::direct_at<civ3::engine::surface_draw_text_left_in_rect>(c, depth,
			Form(c, form).surface(), text.addr, civ3::Clip(c, rect.addr),
			Bytes(c, text.addr).str().size());
	return 1;
}

void city_form_fill_improvements(rc::Cpu& c, CityForm self) {
	// The list's box, where the original's frame has it; the calls go below
	// it.
	constexpr uint32_t depth = 0x28;
	const UiRect rect = Frame(c).local<UiRect>(0x10);
	const Array<Field<int32_t>, 4> area = self.improvements_box();
	rect.left() = area[0];
	rect.top() = area[1];
	rect.right() = area[2];
	rect.bottom() = area[3];
	civ3::direct_at<civ3::ui::scroll_bar_defaults_small>(c, depth);
	// Below its heading.
	rect.top() = rect.top() + 0x10;
	const TaggedListBox list = self.improvements_list();
	const auto count = [&] { return civ3::the_scenario(c).building_count().get(); };
	list.parent() = self.addr;
	list.capacity() = count();
	if (!list.values()) list.values() = direct_at<crt::operator_new>(c, depth, u32(count()) * 4).addr;
	list.count() = 0;
	direct_at<tagged_list_box_set_rect>(c, depth, list, gaddr<void>(rect.addr), 0u);
	const ListBox box = list.box();
	box.row_draw() = ::civ3::code_of<&civ3::ui::city_form_draw_improvement_icons>().addr;
	box.draw_entire_row() = ::civ3::code_of<&civ3::ui::city_form_draw_improvement_text>().addr;
	const ListBoxBase part = list_part(list);
	part.unknown_4c() = 0x20;
	const uint32_t a = civ3::ui::font_get_at(c, depth, 0xa, 0, 0).addr;
	const uint32_t b = civ3::ui::font_get_at(c, depth, 0xa, 0, 0).addr;
	const uint32_t f = civ3::ui::font_get_at(c, depth, 0xa, 0, 0).addr;
	civ3::direct_at<civ3::ui::list_part_set_fonts>(c, depth, civ3::ListBoxBase(c, part.addr), civ3::DrawingFont(c, f),
		b, a);
	civ3::direct_at<civ3::ui::list_set_normal_text_style>(c, depth, civ3::ListBoxBase(c, part.addr),
		static_cast<int32_t>(0x80000000u), -1, 1, 1);
	civ3::direct_at<civ3::ui::list_set_selected_text_style>(c, depth, civ3::ListBoxBase(c, part.addr),
		static_cast<int32_t>(0x80000000u), -1, 1, 1);
	civ3::direct_at<civ3::ui::list_set_alternate_text_style>(c, depth, civ3::ListBoxBase(c, part.addr),
		static_cast<int32_t>(0x80000000u), -1, 1, 1);
	const uint32_t chosen = 0x800001d7u;
	box.unknown_40() = 0;
	box.unknown_18() = static_cast<int32_t>(chosen);
	box.row_color() = ~0u;
	box.unknown_20() = 0;
	box.unknown_44() = static_cast<int32_t>(::civ3::source_literals::str_mouseoverright.ptr().addr);
	part.unknown_b8() = 0;
	part.text_indent() = 0x20;
	part.gap() = 0;
	box.on_select() = ::civ3::code_of<&civ3::engine::debug_trace>().addr;
	// The city's improvements: the plain ones, those of the capitalization's
	// kind, the wonders, the small wonders and the spaceship's parts, each a
	// row of its name, of a value and a tag of 0.
	using Building = biq::Building;
	const Ptr<Building> buildings = civ3::the_scenario(c).buildings();
	const auto add = [&](int32_t k) {
		if (!direct_at<cities::has_improvement>(c, depth, City(c, self.city()), k, true)) return;
		civ3::temp_str(c).bytes()[0] = 0;
		Bytes(c, civ3::temp_str(c).addr).strcpy(Bytes(c, buildings[u32(k)].name().addr));
		direct_at<tagged_list_box_add>(c, depth, list, gaddr<const char>(civ3::temp_str(c).addr), k, 0u, 0u);
	};
	const auto plain = [&](const Building r) {
		return !(r.characteristics() & Building::wonder) && !(r.characteristics() & Building::small_wonder) &&
		       r.spaceship_part() == -1;
	};
	for (int32_t k = 0; k < count(); ++k)
		if (plain(buildings[u32(k)]) && !(buildings[u32(k)].flags() & Building::capitalization)) add(k);
	for (int32_t k = 0; k < count(); ++k)
		if (plain(buildings[u32(k)]) && (buildings[u32(k)].flags() & Building::capitalization)) add(k);
	for (int32_t k = 0; k < count(); ++k)
		if ((buildings[u32(k)].characteristics() & Building::wonder) && buildings[u32(k)].spaceship_part() == -1) add(k);
	for (int32_t k = 0; k < count(); ++k)
		if ((buildings[u32(k)].characteristics() & Building::small_wonder) && buildings[u32(k)].spaceship_part() == -1)
			add(k);
	for (int32_t k = 0; k < count(); ++k)
		if (buildings[u32(k)].spaceship_part() != -1) add(k);
	// Attached to the screen where its part is placed; nothing chosen.
	direct_at<list_box_attach>(c, depth, box.standalone_part(), self.addr, part.x().get(),
	                           part.y().get(), 0x20u);
	direct_at<list_box_select_row>(c, depth, box, -1, 1);
	list_form(list).window().flags() |= production_list_flag;
	::civ3::Window(c, list_form(list).addr).open_at(c, depth, 0);
}

void city_form_draw_stock(rc::Cpu& c, CityForm self, int32_t kind, UiRect box, int32_t cols, int32_t rows, int32_t amount,
                          int32_t mark) {
	const Sprite icon = self.icons()[u32(kind)];
	// The icon of what the stock lacks: an empty food or shield.
	const uint32_t empty = kind == 6   ? self.icons()[CityForm::empty_food_icon].addr
	                       : kind == 4 ? self.icons()[CityForm::empty_shield_icon].addr
	                                   : 0;
	const bool food = kind == 6;
	const uint32_t surface = self.addr ? self.form().surface().addr : 0;
	// The grid's steps: the icon's size, or squeezed to fit the box, and the
	// columns centred where they fit.
	int32_t dx = icon.trimmed_width(), dy = icon.trimmed_height();
	int32_t indent = 0;
	const int32_t width = box.right() - box.left();
	if (width >= dx * cols)
		indent = (box.right() - dx * cols - box.left()) / 2;
	else if (cols > 1)
		dx = (box.right() - box.left() - dx) / (cols - 1);
	if (rows > 1) dy = (box.bottom() - box.top() - dy) / (rows - 1);
	const auto at_x = [&](int32_t x) { return box.left() - icon.origin_x() + x + indent; };
	const auto at_y = [&](int32_t y) { return box.top() - icon.origin_y() + y; };
	const auto draw = [&](uint32_t sprite, int32_t x, int32_t y) {
		civ3::direct<civ3::engine::sprite_draw>(c, civ3::Sprite(c, sprite), civ3::Surface(c, surface), u32(x),
			u32(y), civ3::Palette(c, 0));
	};
	if (mark == -1) {
		// Row by row: the amount's icons, then the empty ones; a starving
		// city's food beyond what it keeps (its surplus is negative) lost.
		for (int32_t r = 0, first = 0, y = 0; r < rows; ++r, y += dy, first += cols) {
			for (int32_t k = 0, n = first, x = 0; k < cols; ++k, ++n, x += dx) {
				const int32_t px = at_x(x), py = at_y(y);
				if (n < amount) {
					if (food && n >= City(c, self.city()).yields()[City::food_surplus] + amount)
						civ3::direct<civ3::engine::sprite_draw>(c,
							civ3::Sprite(c, self.icons()[CityForm::lost_food_icon].addr),
							civ3::Surface(c, self.form().surface().addr), u32(px), u32(py), civ3::Palette(c, 0));
					else
						draw(icon.addr, px, py);
				} else if (empty) {
					draw(empty, px, py);
				}
			}
		}
		return;
	}
	// The mark's icons in all, a column more where the grid holds fewer: the
	// amount's, then the empty ones.
	if (cols * rows < mark) ++cols;
	for (int32_t r = 0, n = 0, y = 0; r < rows; ++r, y += dy) {
		for (int32_t k = 0, x = 0; k < cols; ++k, x += dx) {
			if (n >= mark) continue;
			const int32_t px = at_x(x), py = at_y(y);
			if (n < amount)
				draw(icon.addr, px, py);
			else if (empty)
				draw(empty, px, py);
			++n;
		}
	}
}

void city_form_draw_header(rc::Cpu& c, CityForm self, int32_t x, int32_t y) {
	// The treasury's and the population's digits, where the original's frame
	// has them; the calls go below it.
	constexpr uint32_t depth = 0x274;
	const Frame frame(c);
	const Text<12> gold_digits = frame.local<char[12]>(0x250), population_digits = frame.local<char[12]>(0x204);
	const uint32_t temp = civ3::temp_str(c).addr;
	const Surface surface = self.form().surface();
	const auto city = [&] { return City(c, self.city()); };
	const auto owner = [&] { return player(c, city().owner()); };
	const int32_t cost_factor = civ3::direct_at<civ3::players::food_cost_factor>(c, depth,
		civ3::Player(c, owner().addr), false);
	// The right column's and the far right's places.
	const int32_t left = x + 0x1a9, right = x + 0x20c;
	const auto font = [&](uint32_t size) {
		civ3::direct_at<civ3::engine::surface_set_font>(c, depth, civ3::Surface(c, surface.addr),
			civ3::ui::font_get_at(c, depth, size, 0, 0), civ3::DrawingFont(c, 0),
			civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0));
	};
	const auto style = [&](uint32_t color) { civ3::direct_at<civ3::engine::surface_set_style0>(c, depth,
		civ3::Surface(c, surface.addr), color, ~0u, 2, 2); };
	const auto len = [&](uint32_t text) { return u32(Bytes(c, text).str().size()); };
	const auto append = [&](uint32_t text) { Bytes(c, temp).strcat(Bytes(c, text)); };
	const auto centred = [&](uint32_t text, int32_t at) {
		civ3::direct_at<civ3::engine::surface_draw_text_centered>(c, depth, civ3::Surface(c, surface.addr), text, 0,
			u32(at), static_cast<uint32_t>(civ3::the_scenario(c).screen_width().get()),
			static_cast<int32_t>(len(text)));
	};
	const auto text = [&](int32_t at_x, int32_t at_y) {
		civ3::direct_at<civ3::engine::surface_draw_text>(c, depth, civ3::Surface(c, surface.addr), temp, u32(at_x),
			u32(at_y), static_cast<int32_t>(len(temp)));
	};
	// The city's name, across the screen.
	font(0x18);
	style(0x80000000);
	if (const uint32_t name = city().name().addr) centred(name, y);
	// Its founding.
	font(0xc);
	style(0x80002108u);
	civ3::temp_str(c).bytes()[0] = 0;
	append(self.city_name_texts()[0]);
	append(::civ3::source_literals::str_space.ptr().addr);
	civ3::direct_at<civ3::game::date_format>(c, depth, temp, civ3::Date(c, city().founded().addr));
	centred(temp, y + 0x1b);
	// Its owner's treasury.
	civ3::temp_str(c).bytes()[0] = 0;
	style(0x80000000);
	crt::write_decimal(c, gold_digits.addr, owner().gold_key() + owner().gold_rest());
	append(gold_digits.addr);
	append(::civ3::source_literals::str_space.ptr().addr);
	append(self.city_name_texts()[2]);
	crt::upper_case(c, temp);
	text(left, y + 0x2b);
	// Its population: of each of its sizes a city's ten thousand times the
	// size, and its food's share of the next, with commas between the
	// thousands.
	civ3::temp_str(c).bytes()[0] = 0;
	append(self.city_name_texts()[1]);
	append(::civ3::source_literals::str_space.ptr().addr);
	append(::civ3::source_literals::str_space.ptr().addr);
	const int32_t size = city().population().size();
	const int32_t food = city().food() * 10000;
	if (cost_factor == 0 || (cost_factor == -1 && food == INT32_MIN)) divide_error(c, "city_form_draw_header");
	const uint32_t people = u32(size * (size + 1) / 2 * 10000) + u32(food / cost_factor);
	civ3::crt::format(c, population_digits.addr, ::source_literals::str_unsigned.ptr().addr, static_cast<unsigned long>(people));
	std::string digits(Bytes(c, population_digits.addr).str());
	for (size_t k = digits.size(), n = 0; k > 0; --k, ++n)
		if (n == 3) {
			digits.insert(k, 1, ',');
			n = 0;
		}
	Bytes(c, temp).strcat(digits.c_str());
	crt::upper_case(c, temp);
	text(left, y + 0x3c);
	// Its owner's government and the date.
	civ3::temp_str(c).bytes()[0] = 0;
	const biq::Government government = civ3::the_scenario(c).governments()[u32(owner().government())];
	append(government.name().addr);
	crt::upper_case(c, temp);
	text(right, y + 0x2b);
	civ3::temp_str(c).bytes()[0] = 0;
	civ3::direct_at<civ3::game::date_append_text>(c, depth);
	crt::upper_case(c, temp);
	text(right, y + 0x3c);
}

void luxury_entry_set(rc::Cpu& c, LuxuryEntry self, int32_t good) {
	self.good() = good;
	self.icon() = civ3::the_scenario(c).resources()[u32(good)].icon();
}

void luxury_list_sort(rc::Cpu& c, LuxuryList self) {
	bool swapped = true;
	for (int32_t pass = 0; self.first().get() && pass < self.size() && swapped; ++pass) {
		swapped = false;
		for (int32_t k = 0; k < self.size() - 1; ++k) {
			const LuxuryEntry a = self.first()[u32(k)], b = self.first()[u32(k + 1)];
			if (a.icon() <= b.icon()) continue;
			swapped = true;
			const int32_t good = a.good(), icon = a.icon();
			a.good() = b.good().get();
			a.icon() = b.icon().get();
			b.good() = good;
			b.icon() = icon;
		}
	}
	(void)c;
}

void city_form_draw_luxuries(rc::Cpu& c, CityForm self) {
	// The digits of a spare count, where the original's frame has them; the
	// calls go below it.
	constexpr uint32_t depth = 0x98;
	const Text<12> digits = Frame(c).local<char[12]>(0x50);
	const uint32_t temp = civ3::temp_str(c).addr;
	const Surface surface = self.form().surface();
	const int32_t left = (civ3::the_scenario(c).screen_width() - self.background().width()) / 2;
	const int32_t top = (civ3::the_scenario(c).screen_height() - self.background().height()) / 2;
	// The luxuries' column: their icons and counts from its left, their faces
	// from the middle to its right; a row each, of a ninth of its height.
	const int32_t column = left + 0x9e, faces_left = left + 0xce, right = left + 0x118;
	civ3::direct_at<civ3::engine::surface_set_font>(c, depth, civ3::Surface(c, surface.addr),
		civ3::ui::font_get_at(c, depth, 0xc, 0, 0), civ3::DrawingFont(c, 0),
		civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0));
	civ3::direct_at<civ3::engine::surface_set_style0>(c, depth, civ3::Surface(c, surface.addr), 0x80000000u, ~0u, 2,
		2);
	if (const uint32_t heading = self.section_labels()[CityForm::luxuries_label])
		civ3::direct_at<civ3::engine::surface_draw_text>(c, depth, civ3::Surface(c, surface.addr), heading,
			u32(left + 0xa2), u32(top + 0x202), Bytes(c, heading).str().size());
	const int32_t row_height = (0xbe) / 8;
	int32_t y = top + 0x20c + 3;
	const bool marketplace =
	    civ3::direct_at<civ3::cities::count_improvements_with_flag>(c, depth,
		civ3::City(c, self.city()), 0x400) > 0;
	// The luxuries of the scenario, by their icons.
	const LuxuryList list = the_luxury_list(c);
	const auto goods = [&] { return civ3::the_scenario(c).resource_count().get(); };
	const auto good = [&](int32_t g) { return civ3::the_scenario(c).resources()[u32(g)]; };
	const auto luxury = [&](int32_t g) { return yes(static_cast<uint32_t>(civ3::direct_at<civ3::biq::resource::is_luxury>(c, depth,
		civ3::biq::Resource(c, good(g).addr)))); };
	civ3::direct_at<civ3::ui::luxury_list_reset>(c, depth, civ3::biq::IntVector(c, list.addr), u32(goods() + 1));
	for (int32_t g = 0, n = 0; g < goods(); ++g) {
		if (!luxury(g)) continue;
		const int32_t k = n++;
		if (static_cast<int32_t>(civ3::direct_at<civ3::int_vector::lava_size>(c, depth,
			civ3::biq::IntVector(c, list.addr))) <= k)
			civ3::direct_at<civ3::game::vector_out_of_range>(c, depth, list.addr);
		direct_at<luxury_entry_set>(c, depth, list.first()[u32(k)], g);
	}
	direct_at<luxury_list_sort>(c, depth, list);
	const auto& face_counts = ::civ3::source_literals::marketplace_luxury_faces;
	using FaceCounts = std::remove_reference_t<decltype(face_counts.get())>;
	const auto faces = deref(c, gaddr<FaceCounts>(face_counts.ptr().addr));
	uint32_t luxuries = 0;
	const City city(c, self.city());
	for (int32_t g = 0; g < goods(); ++g) {
		luxury(g);
		if (!direct_at<cities::has_resource>(c, depth, city, g) || !luxury(g) || luxuries == faces.count - 1) continue;
		++luxuries;
		// Its place among the sorted ones, its icon's.
		int32_t index = -1;
		for (int32_t k = 0; list.first().get() && k < list.size(); ++k) {
			if (LuxuryEntry(c, civ3::direct_at<civ3::ui::luxury_list_at>(c, depth,
				civ3::biq::IntVector(c, list.addr), u32(k))).good() == g) {
				index = k;
				break;
			}
		}
		civ3::direct<civ3::engine::sprite_draw>(c, self.luxury_icons()[u32(index)],
			civ3::Surface(c, surface.addr), u32(column + 0xc), u32(y), civ3::Palette(c, 0));
		// "(n)": the owner's spare copies, plus one.
		civ3::temp_str(c).bytes()[0] = 0;
		const uint8_t spare = player(c, city.owner()).spare_resources()[u32(g)];
		Bytes(c, temp).strcpy(Bytes(c, ::civ3::source_literals::str_open_paren.ptr().addr));
		crt::write_decimal(c, digits.addr, spare + 1);
		Bytes(c, temp).strcat(Bytes(c, digits.addr));
		Bytes(c, temp).strcat(Bytes(c, ::civ3::source_literals::str_close_paren.ptr().addr));
		civ3::direct_at<civ3::engine::surface_draw_text>(c, depth, civ3::Surface(c, surface.addr), temp,
			u32(column), u32(y + 8), Bytes(c, temp).str().size());
		const Sprite face = self.icons()[CityForm::luxury_icon];
		if (marketplace) {
			// The marketplace's faces of this luxury, the table's step.
			const int32_t n = faces[luxuries].get() - faces[luxuries - 1].get();
			const int32_t room = (right - column) / 2, w = face.width() / 2;
			int32_t step = w;
			if (n > 1 && w * n > room) {
				step = (room - w) / (n - 1);
				step = w < 1 || step < 1 ? 1 : step > w ? w : step;
			}
			for (int32_t k = n, x = faces_left; k > 0; --k, x += step)
				civ3::direct<civ3::engine::sprite_draw>(c, civ3::Sprite(c, face.addr),
					civ3::Surface(c, surface.addr), u32(x), u32(y), civ3::Palette(c, 0));
		} else {
			civ3::direct<civ3::engine::sprite_draw>(c, civ3::Sprite(c, face.addr), civ3::Surface(c, surface.addr),
				u32(faces_left), u32(y), civ3::Palette(c, 0));
		}
		y += row_height;
	}
}

void city_form_draw_unit_art(rc::Cpu& c, CityForm self, uint32_t, uint32_t, uint32_t surface_addr, int32_t type) {
	// The colours of the owner's palette, where the original's frame has
	// them; the calls go below it.
	constexpr uint32_t depth = 0x318;
	const Array<Field<uint8_t>, 0x300> colours = Frame(c).local<uint8_t[0x300]>(0x304);
	const Animation animation = self.unit_animation();
	if (!animation.holds_art()) return;
	civ3::direct_at<civ3::engine::animation_decode_frame>(c, depth, civ3::Animation(c, animation.addr), 3, 0);
	// The city screen draws only when the art's version is nonzero.
	if (!UnitTypeArt(c, animation.info().get()).version()) return;
	const Surface surface(c, surface_addr);
	// The surface's rectangle (its jgl surface's), read without a test for
	// none as the original reads it.
	const auto bounds = [&] {
		const uint32_t jgl = surface.jgl_surface();
		return UiRect(c, jgl ? civ3::engine::WindowSurface(c, jgl).bounds_at(c, depth).addr : 0);
	};
	const uint32_t shades = civ3::the_scenario(c).explosion_palette().get();
	// The six planes of planes.pcx (types 41 to 46) as their sprites, with
	// their shadows, in the owner's colours, but in a game of the setup's
	// kind 2.
	if (!yes(static_cast<uint32_t>(civ3::direct_at<civ3::game::has_setup_kind>(c, depth, the_game(c), 2))) && type > 0x28 && type < 0x2f) {
		const Sprite shadow = small_plane_sprites(c)[u32(type - 0x29)];
		const Sprite plane = plane_sprites(c)[u32(type - 0x29)];
		const UiRect a = bounds(), b = bounds();
		const int32_t x = (b.right() - b.left()) / 2 - plane.origin_x() - plane.trimmed_width() / 2 + a.left();
		const UiRect d = bounds(), e = bounds();
		const int32_t y = (e.bottom() - e.top()) / 2 - plane.origin_y() - plane.trimmed_height() / 2 + d.top() - 5;
		const City city(c, self.city());
		recolour_icon(c, depth, player_palette(c, player(c, city.owner()).colour()), plane, colours.addr);
		civ3::direct_at<civ3::engine::sprite_draw_filtered>(c, depth, civ3::Sprite(c, shadow.addr),
			civ3::Surface(c, surface.addr), u32(x), u32(y), shades, civ3::Palette(c, 0));
		civ3::direct_at<civ3::engine::sprite_draw>(c, depth, civ3::Sprite(c, plane.addr),
			civ3::Surface(c, surface.addr), u32(x), u32(y), civ3::Palette(c, 0));
		return;
	}
	// The animation's frame in the owner's colours, centred, three pixels
	// down.
	const uint32_t palette =
	    civ3::direct_at<civ3::engine::animation_player_palette>(c, depth, civ3::Animation(c, animation.addr),
	        static_cast<int32_t>(City(c, self.city()).owner())).addr;
	const Sprite sprite(c, civ3::direct_at<civ3::engine::flc_player_sprite>(c, depth,
		civ3::FlcPlayer(c, animation.addr + animation_flc_at)));
	const UiRect a = bounds();
	const int32_t x = (a.right() - sprite.width() - a.left()) / 2;
	const UiRect b = bounds();
	const int32_t y = (b.bottom() - b.top() - sprite.height()) / 2 + 3;
	civ3::direct_at<civ3::engine::sprite_draw_blended>(c, depth, civ3::Sprite(c, sprite.addr),
		civ3::Surface(c, surface.addr), civ3::Surface(c, surface.addr), u32(x), u32(y), shades,
		civ3::Palette(c, palette));
}

void city_form_draw_production_art(rc::Cpu& c, CityForm self, int32_t type, int32_t id, uint32_t form) {
	// Three surfaces of the original's frame, made and destroyed unused.
	constexpr uint32_t depth = 0x838;
	const Array<Surface, 3> surfaces = Frame(c).local<embed<Surface>[3]>(0x834);
	direct_at<crt::eh_vector_constructor_iterator>(c, depth, gaddr<void>(surfaces.addr), Surface::size, 3,
	                                               code_of<&engine::surface_construct>().addr, code_of<&engine::surface_destruct>().addr);
	if (type == City::improvement) {
		// The improvement's large icon, centred on the form, 0x13 pixels up.
		direct_at<city_form_load_improvement_art>(c, depth, civ3::the_city_form(c));
		const Sprite icon = civ3::the_city_form(c).improvement_icons_large()[u32(id)];
		const Surface surface = Form(c, form).surface();
		const uint32_t jgl = surface.jgl_surface();
		icon.origin_x() = ((jgl ? static_cast<int32_t>(civ3::engine::WindowSurface(c, jgl).width_at(c, depth)) : 0) - icon.trimmed_width()) / 2;
		const uint32_t jgl2 = surface.jgl_surface();
		icon.origin_y() =
		    ((jgl2 ? static_cast<int32_t>(civ3::engine::WindowSurface(c, jgl2).height_at(c, depth)) : 0) - icon.trimmed_height()) / 2 - 0x13;
		civ3::direct_at<civ3::engine::sprite_draw>(c, depth, civ3::Sprite(c, icon.addr),
			civ3::Surface(c, form ? surface.addr : 0), 0, 0, civ3::Palette(c, 0));
	} else if (type == City::unit) {
		direct_at<city_form_draw_unit_art>(c, depth, self, 0u, 4u, form ? Form(c, form).surface().addr : 0, id);
	}
	direct_at<crt::eh_vector_destructor_iterator>(c, depth, gaddr<void>(surfaces.addr), Surface::size, 3, code_of<&engine::surface_destruct>().addr);
}

} // namespace civ3::ui

// The production list's choice (its on_select, cdecl), of the global screen.
uint32_t civ3::ui::city_form_production_choose(rc::Cpu& c, int32_t id) {
	direct<city_form_choose_order>(c, the_city_form(c), id);
	return previous_result(c);
}
CIV3_ADAPTER(city_form_production_choose, civ3::ui::city_form_production_choose);

CIV3_ADAPTER(city_form_center, civ3::ui::city_form_center);
CIV3_ADAPTER(city_form_close_queue, civ3::ui::city_form_close_queue);
CIV3_ADAPTER(city_form_close_production, civ3::ui::city_form_close_production);
CIV3_ADAPTER(city_form_close, civ3::ui::city_form_close);
CIV3_ADAPTER(city_form_next_city, civ3::ui::city_form_next_city);
CIV3_ADAPTER(city_form_previous_city, civ3::ui::city_form_previous_city);
CIV3_ADAPTER(city_form_queue_set, civ3::ui::city_form_queue_set);
CIV3_ADAPTER(city_form_queue_changed, civ3::ui::city_form_queue_changed);
CIV3_ADAPTER(city_form_lay_out_production, civ3::ui::city_form_lay_out_production);
CIV3_ADAPTER(city_form_choose_order, civ3::ui::city_form_choose_order);
CIV3_ADAPTER(city_form_after_draft, civ3::ui::city_form_after_draft);
CIV3_ADAPTER(city_form_citizen_place, civ3::ui::city_form_citizen_place);
CIV3_ADAPTER(city_form_citizen_tip, civ3::ui::city_form_citizen_tip);
CIV3_ADAPTER(city_form_draw_highlighted_yields, civ3::ui::city_form_draw_highlighted_yields);
CIV3_ADAPTER(city_form_hover_tile, civ3::ui::city_form_hover_tile);
CIV3_ADAPTER(city_form_unit_row_at, civ3::ui::city_form_unit_row_at);
CIV3_ADAPTER(city_form_list_refresh, civ3::ui::city_form_list_refresh);
CIV3_ADAPTER(tagged_list_box_set_rect, civ3::ui::tagged_list_box_set_rect);
CIV3_ADAPTER(city_form_building_icon, civ3::ui::city_form_building_icon);
CIV3_ADAPTER(city_form_load_improvement_art, civ3::ui::city_form_load_improvement_art);
CIV3_ADAPTER(city_form_draw_improvement_text, civ3::ui::city_form_draw_improvement_text);
CIV3_ADAPTER(city_form_fill_improvements, civ3::ui::city_form_fill_improvements);
CIV3_ADAPTER(city_form_draw_stock, civ3::ui::city_form_draw_stock);
CIV3_ADAPTER(city_form_draw_header, civ3::ui::city_form_draw_header);
CIV3_ADAPTER(luxury_entry_set, civ3::ui::luxury_entry_set);
CIV3_ADAPTER(luxury_list_sort, civ3::ui::luxury_list_sort);
CIV3_ADAPTER(city_form_draw_luxuries, civ3::ui::city_form_draw_luxuries);
CIV3_ADAPTER(city_form_draw_unit_art, civ3::ui::city_form_draw_unit_art);
CIV3_ADAPTER(city_form_draw_production_art, civ3::ui::city_form_draw_production_art);

// The luxuries' list's static constructor, entry 0x00680010 of the C
// runtime's table of initialisers, and the destructor it gives atexit.
uint32_t civ3::ui::luxury_list_static_initialize(rc::Cpu& c) {
	civ3::direct<civ3::ui::luxury_list_construct>(c, civ3::biq::IntVector(c, civ3::the_luxury_list(c).addr));
	return static_cast<uint32_t>(civ3::direct<civ3::crt::atexit>(c, civ3::Code<void()>(civ3::code_of<&civ3::ui::luxury_list_static_destroy>().addr)));
}
CIV3_ADAPTER(luxury_list_static_initialize, civ3::ui::luxury_list_static_initialize);
uint32_t civ3::ui::luxury_list_static_destroy(rc::Cpu& c) {
	return civ3::direct<civ3::ui::luxury_list_destruct>(c, civ3::biq::IntVector(c, civ3::the_luxury_list(c).addr));
}
CIV3_ADAPTER(luxury_list_static_destroy, civ3::ui::luxury_list_static_destroy);

// The luxuries' list's own methods, the C++ library's vector of pairs as
// MSVC 6 instantiates it: its constructor (100 reset entries), destructor,
// reset (to `n` reset entries) and checked subscript. The vector's insert
// and erase are the lava's (civ3/game/int_vector.cpp), with the pair's
// copy and construction (0x0041c7b0, 0x00426cd0) inlined, as the original
// inlines them elsewhere. A reset entry is no good and the icon 1000.
namespace {

using civ3::biq::IntVector;
constexpr int32_t reset_good = -1, reset_icon = 1000;

// Every entry from first to last reset.
void reset_all(rc::Cpu& c, IntVector v) {
	for (uint32_t at = v.first().get(); at != v.last().get(); at += sizeof(civ3::LuxuryEntryLayout)) {
		const civ3::LuxuryEntry e(c, at);
		e.good() = reset_good;
		e.icon() = reset_icon;
	}
}

// The vector made `n` long by the original's resize: the reset entry at
// `value` (a local of the caller's frame, its calls `depth` below c.esp)
// added at the end, or the entries past `n` erased.
void resize(rc::Cpu& c, IntVector v, uint32_t n, civ3::LuxuryEntry entry, uint32_t depth) {
	entry.good() = reset_good;
	entry.icon() = reset_icon;
	const uint32_t size = civ3::int_vector::pairs_count(c, v);
	if (size < n) {
		civ3::int_vector::pairs_insert(c, v, v.last().get(), n - size, entry.addr, depth);
	} else if (v.first().get() && n < size) {
		civ3::int_vector::pairs_erase(c, v, v.first().get() + n * sizeof(civ3::LuxuryEntryLayout), v.last().get());
	}
}

} // namespace

// The allocator's byte, an empty class's, which the original copies from
// its frame where nothing set it ([esp+3] at 0x0041c868), is the empty
// allocator's 0 (#350, dead-copies.toml).
civ3::biq::IntVector civ3::ui::luxury_list_construct(rc::Cpu& c, IntVector v) {
	constexpr uint32_t depth = 0x24;
	const LuxuryEntry initial = Frame(c).local<LuxuryEntry>(0x14);
	v.allocator() = 0;
	civ3::dead_stack_copied(c, v.allocator().addr, 1);
	v.first() = nullptr;
	v.last() = nullptr;
	v.end() = nullptr;
	resize(c, v, 100, initial, depth);
	reset_all(c, v);
	return v;
}
CIV3_ADAPTER(luxury_list_construct, civ3::ui::luxury_list_construct);

// Its entries' destruction (none to do), its storage freed and the vector
// emptied.
uint32_t civ3::ui::luxury_list_destruct(rc::Cpu& c, const civ3::biq::IntVector v) {
	v.last().set(v.first().get());
	civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(v.first().get()));
	v.first() = nullptr;
	v.last() = nullptr;
	v.end() = nullptr;
	return 0;
}
CIV3_ADAPTER(luxury_list_destruct, civ3::ui::luxury_list_destruct);

// The vector emptied, then made `n` reset entries long. Its one caller
// reads nothing of eax.
uint32_t civ3::ui::luxury_list_reset(rc::Cpu& c, IntVector v, uint32_t count) {
	constexpr uint32_t depth = 0x18;
	const LuxuryEntry initial = Frame(c).local<LuxuryEntry>(8);
	v.last().set(v.first().get());
	resize(c, v, count, initial, depth);
	reset_all(c, v);
	return previous_result(c);
}
CIV3_ADAPTER(luxury_list_reset, civ3::ui::luxury_list_reset);

// The checked subscript: the place of entry `i`, after the vectors' range
// error (which the original's copy of it, 0x00425ee0, throws alike) for one
// past the end.
uint32_t civ3::ui::luxury_list_at(rc::Cpu& c, const civ3::biq::IntVector v, const uint32_t i) {
	if (!v.first().get() || civ3::int_vector::pairs_count(c, v) <= i) civ3::direct<civ3::game::vector_out_of_range>(c,
		v.addr);
	return v.first().get() + i * sizeof(civ3::LuxuryEntryLayout);
}
CIV3_ADAPTER(luxury_list_at, civ3::ui::luxury_list_at);
