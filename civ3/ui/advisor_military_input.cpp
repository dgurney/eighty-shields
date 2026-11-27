// The military advisor's input, its menus and its making
// (civ3/include/civ3/ui/advisor_military.h).

#include "civ3/ui/art_assets.h"
#include "civ3/ui/front_end.h"
#include "civ3/engine/native/window_tooltip.h"
#include "civ3/guest/frame.h"
#include "civ3/engine/native/feedback.h"
#include "civ3/engine/files.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/game/audio.h"
#include "civ3/ui/native/scroll_bar_input.h"
#include "civ3/engine/native/window_helpers.h"
#include "civ3/game/clamp.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/labels.h"
#include "civ3/game/scenario.h"
#include "civ3/game/city.h"
#include "civ3/ui/advisor_base.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/context_menu.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/regions.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/source_literals.h"
#include "civ3/ui/source_literals.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_gcon_leaders, "GCON_Leaders");

} // namespace source_literals
} // namespace

#include "platform/input.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/player.h"
#include "civ3/game/unit.h"
#include "civ3/net/senders.h"
#include "civ3/ui/advisor_military.h"
#include "civ3/ui/advisor_military_text.h"
#include "civ3/ui/advisors_form.h"

CIV3_HAND_WRITTEN(advisor_click);
CIV3_HAND_WRITTEN(advisor_mouse_move);
CIV3_HAND_WRITTEN(advisors_hover_tabs);
CIV3_HAND_WRITTEN(city_zoom_to);
CIV3_HAND_WRITTEN(civilopedia_link);
CIV3_HAND_WRITTEN(civilopedia_open);
CIV3_HAND_WRITTEN(civilopedia_show_entry);
CIV3_HAND_WRITTEN(clamp_int);
CIV3_HAND_WRITTEN(context_menu_add_item);
CIV3_HAND_WRITTEN(context_menu_chosen);
CIV3_HAND_WRITTEN(context_menu_construct);
CIV3_HAND_WRITTEN(context_menu_destruct);
CIV3_HAND_WRITTEN(context_menu_make_window);
CIV3_HAND_WRITTEN(context_menu_open);
CIV3_HAND_WRITTEN(main_screen_center_on);
CIV3_HAND_WRITTEN(main_screen_confirm_disband);
CIV3_HAND_WRITTEN(main_screen_production_menu);
CIV3_HAND_WRITTEN(military_advisor_hit);
CIV3_HAND_WRITTEN(feedback_play);
CIV3_HAND_WRITTEN(play_sound_effect);
CIV3_HAND_WRITTEN(player_civ_formal_name);
CIV3_HAND_WRITTEN(scroll_bar_defaults_small);
CIV3_HAND_WRITTEN(region_map_add);
CIV3_HAND_WRITTEN(region_map_at);
CIV3_HAND_WRITTEN(feedback_on);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(tooltip_hide);
CIV3_HAND_WRITTEN(unit_attack_strength);
CIV3_HAND_WRITTEN(unit_can_perform_command);
CIV3_HAND_WRITTEN(unit_containing_army);
CIV3_HAND_WRITTEN(unit_defence_strength);
CIV3_HAND_WRITTEN(unit_disband);
CIV3_HAND_WRITTEN(unit_has_ability);
CIV3_HAND_WRITTEN(unit_is_leader);
CIV3_HAND_WRITTEN(unit_max_move_points);
CIV3_HAND_WRITTEN(int_vector_construct);
CIV3_HAND_WRITTEN(int_vector_destruct);
CIV3_HAND_WRITTEN(unit_row_make);
CIV3_HAND_WRITTEN(unit_row_reset);
CIV3_HAND_WRITTEN(unit_rows_erase);
CIV3_HAND_WRITTEN(unit_rows_reset);
CIV3_HAND_WRITTEN(unit_rows_resize);
CIV3_HAND_WRITTEN(unit_select);
CIV3_HAND_WRITTEN(unit_set_state);
CIV3_HAND_WRITTEN(unit_upgrade);
CIV3_HAND_WRITTEN(unit_upgrade_cost);
CIV3_HAND_WRITTEN(unit_upgrade_type);
CIV3_HAND_WRITTEN(window_close);
CIV3_HAND_WRITTEN(window_set_cursor);
CIV3_HAND_WRITTEN(window_set_cursor_image);
CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(window_to_screen);
CIV3_HAND_WRITTEN(scroll_bar_create);
CIV3_HAND_WRITTEN(button_create);
CIV3_HAND_WRITTEN(button_set_tooltip);

namespace civ3::ui {

using namespace military;

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
CIV3_GLOBAL(military_cursor, city_cursor, Sprite);
CIV3_GLOBAL(military_cursor_x, city_cursor_x, int32_t);
CIV3_GLOBAL(military_cursor_y, city_cursor_y, int32_t);
CIV3_GLOBAL(military_map_image, advisor_map_view, MapView);

// A menu's chosen item's value, or -1 for no item; `menu` is its frame's
// place.
int32_t chosen_value(rc::Cpu& c, uint32_t depth, ContextMenu menu) {
	const ContextMenu items = menu;
	const int32_t i = civ3::direct_at<civ3::ui::context_menu_chosen>(c, depth, items);
	return i >= 0 && i < 0x100 ? items.items()[i].id().get() : -1;
}

// The two lists' next list starts anew: their rows, as many as the types,
// from a new row, with `make` to make the temporary one (`row`, of the frame).
void reset_table(rc::Cpu& c, uint32_t depth, UnitRows rows, UnitRow row, bool clear_only, gaddr<uint8_t> allocator) {
	rows.row_count() = 0;
	rows.player() = -1;
	if (clear_only)
		direct_at<unit_rows_clear>(c, depth, rows);
	else
		direct_at<unit_rows_erase>(c, depth, rows, rows.first().get(), rows.last().get());
	UnitRow made = row;
	if (allocator) {
		civ3::direct_at<civ3::units::int_vector_construct>(c, depth, row.as<civ3::biq::IntVector>(), allocator);
		civ3::direct_at<civ3::ui::unit_row_reset>(c, depth, row);
	} else {
		made = civ3::direct_at<civ3::ui::unit_row_make>(c, depth, row);
	}
	civ3::direct_at<civ3::ui::unit_rows_resize>(c, depth, rows,
		static_cast<uint32_t>(civ3::the_scenario(c).unit_type_count().get()), made);
	civ3::direct_at<civ3::units::int_vector_destruct>(c, depth, row.as<civ3::biq::IntVector>());
	rows.listed() = 0;
}

void close_advisors(rc::Cpu& c, uint32_t depth) {
	const Window form = civ3::the_advisors(c).as<Window>();
	if (civ3::direct_at<civ3::engine::window_shown>(c, depth, form) && direct_at<advisors_can_close>(c, depth, form.as<AdvisorsForm>())) {
		form.end_modal_at(c, depth);
		civ3::direct_at<civ3::ui::window_close>(c, depth, form);
	}
}

void center_on(rc::Cpu& c, uint32_t depth, Unit unit) {
	civ3::direct_at<civ3::ui::main_screen_center_on>(c, depth, civ3::the_main_screen(c),
		unit.x().get(), unit.y().get(), 0,
		0, 0);
}

void hide_list_bars(rc::Cpu& c, uint32_t depth, MilitaryAdvisor self) {
	for (uint32_t k = 0; k < 6; ++k) {
		self.row_bars()[0][k].form().window().close_at(c, depth);
		self.row_bars()[1][k].form().window().close_at(c, depth);
	}
}

// What a wheel's step does to a value within 0 and its limit: a step up
// lowers it. Whether it changed.
bool wheel_value(Field<int32_t> position, Field<int32_t> limit, int32_t delta) {
	const int32_t v = position.get();
	if (delta > 0) {
		if (v <= 0) return false;
		position = v - 1;
		return true;
	}
	if (delta == 0 || v >= limit.get()) return false;
	position = v + 1;
	return true;
}

void reset_row_scrolls(rc::Cpu&, MilitaryAdvisor self) {
	const MilitaryAdvisor screen = self;
	for (uint32_t list = 0; list < 4; ++list)
		for (uint32_t k = 0; k < 6; ++k) screen.row_columns()[list][k] = 0;
}

} // namespace

void military_advisor_wheel(rc::Cpu& c, MilitaryAdvisor self, int32_t delta, int32_t x, int32_t y) {
	constexpr uint32_t depth = 0x14;
	direct_at<engine::tooltip_hide>(c, depth);
	const MilitaryAdvisor screen = self;
	const uint32_t key = civ3::platform_at<platform::input::asynchronous_key_state>(c, depth, 0x10);
	const auto shown = [&](uint32_t bar) { return civ3::direct_at<civ3::engine::window_shown>(c, depth,
		screen.page_bars()[bar].as<Window>()) != 0; };
	const auto refresh = [&] { self.as<::civ3::Window>().refresh_at(c, depth); };
	const bool left = x < 0x200;
	// Without shift, the list's page, where its bars show it has one.
	if (!((key >> 8) & 0xff)) {
		const bool paged = left ? shown(0) || shown(2) : shown(1) || shown(3);
		if (paged) {
			if (!left && self.shown_player().get() == -1) return;
			const bool cities = (left ? self.our_cities() : self.shown_cities()) != 0;
			const uint32_t side = left ? 0 : 1;
			const Field<int32_t> page = (cities ? screen.first_city_row() : screen.first_type_row())[side];
			if (wheel_value(page, screen.panel_row_limits()[side + (cities ? 0u : 2u)], delta <= 0 ? -1 : 1)) {
				reset_row_scrolls(c, self);
				refresh();
			}
			return;
		}
	}
	if (!left && self.shown_player().get() == -1) return;
	// Else the row under the pointer's scroll, among all eight rectangles.
	const uint32_t side = left ? 0 : 1;
	const Array<UiRect, 6> hit_rows = left ? screen.our_hit_rows() : screen.shown_hit_rows();
	const Array<UiRect, 6> name_rows = left ? screen.our_city_names() : screen.shown_city_names();
	for (uint32_t k = 0; k < 8; ++k) {
		// The wheel also tests the first two adjacent name rectangles.
		const UiRect rect = k < 6 ? hit_rows[k] : name_rows[k - 6];
		if (x < rect.left() || x > rect.right() || y > rect.bottom() || y < rect.top()) continue;
		const bool cities = (left ? screen.our_cities() : screen.shown_cities()) != 0;
		const uint32_t column = 6 * (side + (cities ? 0 : 2)) + k;
		const Field<int32_t> position = column < 24 ? screen.row_columns()[column / 6][column % 6]
		                                             : screen.panel_columns()[column - 24];
		const uint32_t range = 6 * side + k;
		const Field<int32_t> limit = range < 12 ? screen.row_ranges()[range / 6][range % 6]
		                                        : screen.capture_ranges()[range - 12];
		if (wheel_value(position, limit, delta)) refresh();
	}
	// Or a bottom panel's.
	const bool in_y = y <= 0x2bc && y >= 0x28a;
	const int32_t first = left ? 0x86 : 0x24c, middle = left ? 0x13e : 0x304, end = left ? 0x1e6 : 0x3ac;
	const uint32_t panel = 2 * side;
	if (x >= first && x <= middle && in_y) {
		if (wheel_value(screen.panel_columns()[panel], screen.capture_ranges()[panel], delta)) refresh();
	} else if (x >= middle && x <= end && in_y) {
		if (wheel_value(screen.panel_columns()[panel + 1], screen.capture_ranges()[panel + 1], delta)) refresh();
	}
}

void military_advisor_mouse_move(rc::Cpu& c, Advisor self, int32_t x, int32_t y) {
	// What the region and the hit test leave, where the original's frame has
	// them.
	constexpr uint32_t depth = 0x1c;

	civ3::storage_t<gaddr<Unit>> unit_at_storage{};
	Ptr<Unit> unit_at = civ3::local_view<gaddr<Unit>>(unit_at_storage);
	civ3::storage_t<gaddr<City>> city_at_storage{};
	Ptr<City> city_at = civ3::local_view<gaddr<City>>(city_at_storage);
	civ3::storage_t<uint32_t> region_at_storage{};
	const Local<uint32_t> region_at = civ3::local_view<uint32_t>(region_at_storage);
	const MilitaryAdvisor advisor = self.as<MilitaryAdvisor>();
	Field<int32_t> pointed = advisor.pointed_tab(), lit = advisor.highlighted_tab();
	Field<int32_t> area = self.mouse_away();
	const auto refresh = [&] { self.as<::civ3::Window>().refresh_at(c, depth); };
	const auto sound = [&](gaddr<const char> name) {
		if (civ3::direct_at<civ3::engine::feedback_on>(c, depth)) civ3::direct_at<civ3::engine::feedback_play>(c, depth, name);
	};
	const auto pointer_cursor = [&] {
		if ((the_game(c).preferences() & 0x80000) && !self.as<MilitaryAdvisor>().map_cursor().get()) {
			civ3::direct_at<civ3::engine::window_set_cursor_image>(c, depth, self.as<civ3::Window>(),
				military_cursor(c).ptr().as<Sprite>(), military_cursor_x(c).get(), military_cursor_y(c).get());
			self.as<MilitaryAdvisor>().map_cursor() = 1;
		}
	};
	const auto tab = [&](Field<uint8_t> chooser, bool when, int32_t which) {
		if ((chooser.get() != 0) != when) return;
		pointed = which;
		area = -1;
		if (lit.get() != which) {
			lit = which;
			refresh();
		}
	};
	civ3::direct_at<civ3::ui::advisor_mouse_move>(c, depth, self, x, y);
	pointed = -1;
	// The original leaves the unit and the city at 0 before its calls.
	unit_at = nullptr;
	city_at = nullptr;
	const bool hit = civ3::direct_at<civ3::ui::region_map_at>(c, depth,
		self.as<MilitaryAdvisor>().hit_regions(), x, y, region_at.ptr(), gaddr<uint32_t>(nullptr)) != -1;
	// The original reads its local even where the map found no region and
	// left it unset (docs/re/departures.md, "The military advisor's cursor").
	const int32_t region = hit ? static_cast<int32_t>(region_at.get()) : -1;
	if (hit) {
		switch (static_cast<uint32_t>(region)) {
		case 0: tab(advisor.our_cities(), false, 0); break;
		case 1: tab(advisor.our_cities(), true, 1); break;
		case 2: tab(advisor.shown_cities(), false, 2); break;
		case 3: tab(advisor.shown_cities(), true, 3); break;
		case 4: {
			const bool was = self.as<MilitaryAdvisor>().chooser_highlighted().get() == 1;
			self.as<MilitaryAdvisor>().chooser_pointed_at() = 1;
			area = -1;
			if (was) return;
			self.as<MilitaryAdvisor>().chooser_highlighted() = 1;
			refresh();
			if (self.as<MilitaryAdvisor>().chooser_pointed_at().get()) sound(::civ3::source_literals::str_mouseoverleft.ptr());
			return;
		}
		case 6:
			pointer_cursor();
			if (area.get() == 1) return;
			area = 1;
			sound(::civ3::source_literals::str_mouseoverleftright.ptr());
			return;
		case 7:
			pointer_cursor();
			if (area.get() == 2) return;
			area = 2;
			sound(::civ3::source_literals::str_mouseoverleft.ptr());
			return;
		default: break;
		}
	}
	if (pointed.get() != lit.get()) {
		lit = pointed.get();
		refresh();
		if (pointed.get() != -1) sound(::civ3::source_literals::str_mouseoverleft.ptr());
	}
	const bool over = self.as<MilitaryAdvisor>().chooser_highlighted().get() != 0;
	self.as<MilitaryAdvisor>().chooser_pointed_at() = 0;
	if (over) {
		self.as<MilitaryAdvisor>().chooser_highlighted() = 0;
		refresh();
		if (self.as<MilitaryAdvisor>().chooser_pointed_at().get()) sound(::civ3::source_literals::str_mouseoverleft.ptr());
	}
	if (region != 6 && region != 7 && self.as<MilitaryAdvisor>().map_cursor().get()) {
		civ3::direct_at<civ3::engine::window_set_cursor>(c, depth, self.as<civ3::Window>(), 0x7f00);
		self.as<MilitaryAdvisor>().map_cursor() = 0;
	}
	civ3::direct_at<civ3::ui::military_advisor_hit>(c, depth, self.as<MilitaryAdvisor>(), x, y, unit_at.ptr(), city_at.ptr());
	const Unit unit = *unit_at;
	const City city = *city_at;
	if (self.as<MilitaryAdvisor>().hovered_unit() != unit || self.as<MilitaryAdvisor>().hovered_city() != city) {
		const int32_t who = unit ? unit.owner().get() : city ? static_cast<int32_t>(city.owner().get()) : -1;
		if (unit || city) {
			sound(who == me(c) ? ::civ3::source_literals::str_mouseoverleftright.ptr() : ::civ3::source_literals::str_mouseoverright.ptr());
			area = -1;
		}
		self.as<MilitaryAdvisor>().hovered_unit() = unit;
		self.as<MilitaryAdvisor>().hovered_city() = city;
		refresh();
	}
	civ3::direct_at<civ3::ui::advisors_hover_tabs>(c, depth, civ3::the_advisors(c), x, y);
}

void military_advisor_choose_player(rc::Cpu& c, MilitaryAdvisor self) {
	// The menu, where the original's frame has it.
	constexpr uint32_t depth = 0x21e4;
	civ3::storage_t<ContextMenu> menu_storage{};
	const ContextMenu menu = civ3::local_view<ContextMenu>(menu_storage);
	const int32_t saved = self.unknown_28d38().get();
	const int32_t across = (civ3::the_scenario(c).screen_width().get() - 0x400) / 2, down = (civ3::the_scenario(c).screen_height().get() - 0x300) / 2;
	civ3::direct_at<civ3::ui::context_menu_construct>(c, depth, menu);
	self.unknown_28d38() = 4;
	self.as<::civ3::Window>().refresh_at(c, depth);
	civ3::direct_at<civ3::ui::context_menu_create>(c, depth, menu, nullptr);
	int32_t count = 0;
	for (int32_t p = 1; p < 32; ++p) {
		if (!(the_game(c).player_bits() & (1u << (player(c, p).id() & 31))) || p == me(c)) continue;
		if (!(player(c, me(c)).contact()[u32(p)] & 1)) {
			if (civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) continue;
			Game game = the_game(c);
			if (civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) game.debug_bits() &= ~0x0cu;
			if ((game.debug_bits() & 4) != 4) continue;
		}
		text_clear(c);
		text_add(c, self.labels()[2].ptr());
		text_add(c, ::civ3::source_literals::str_space.ptr());
		text_add(c, ::civ3::source_literals::str_colon_short.ptr());
		text_add(c, ::civ3::source_literals::str_space.ptr());
		text_add(c, civ3::direct_at<civ3::players::civ_formal_name>(c, depth, player(c, p)));
		civ3::direct_at<civ3::ui::context_menu_add_item>(c, depth, menu, p, civ3::temp_str(c).ptr().as<int8_t>(), false, civ3::Sprite::none(c));
		++count;
	}
	if (count) {
		civ3::direct_at<civ3::ui::context_menu_open>(c, depth, menu,
			static_cast<int32_t>(u32(self.chooser_box().right()) + u32(across)),
			static_cast<int32_t>(u32(self.chooser_box().top()) + u32(down)), 0);
		if (chosen_value(c, depth, menu) >= 0) self.shown_player() = chosen_value(c, depth, menu);
	}
	self.unknown_28d38() = saved;
	civ3::direct_at<civ3::ui::context_menu_destruct>(c, depth, menu);
}

void military_advisor_unit_menu(rc::Cpu& c, MilitaryAdvisor self, int32_t x, int32_t y, Unit unit) {
	civ3::storage_t<uint8_t> allocator_storage{};
	// The menu, its place and a row with its allocator's byte, where the
	// original's frame has them.
	constexpr uint32_t depth = 0x224c;

	const auto allocator = civ3::local_view<uint8_t>(allocator_storage);
	civ3::storage_t<UnitRow> row_storage{};
	const UnitRow row = civ3::local_view<UnitRow>(row_storage);
	civ3::storage_t<int32_t> at_x_storage{};
	civ3::storage_t<int32_t> at_y_storage{};
	const auto at_y = civ3::local_view<int32_t>(at_y_storage), at_x = civ3::local_view<int32_t>(at_x_storage);
	civ3::storage_t<ContextMenu> menu_storage{};
	const ContextMenu menu = civ3::local_view<ContextMenu>(menu_storage);
	at_y.set(y);
	at_x.set(x);
	civ3::direct_at<civ3::ui::context_menu_construct>(c, depth, menu);
	civ3::direct_at<civ3::ui::context_menu_create>(c, depth, menu, nullptr);
	if (unit) {
		const Unit u = unit;
		const auto can = [&](uint32_t command) { return static_cast<uint8_t>(civ3::direct_at<civ3::units::can_perform_command>(c,
			depth, unit, command)) != 0; };
		const biq::UnitType type = the_scenario(c).unit_types()[u32(u.type())];
		const gaddr<char> type_name = type.name().ptr();
		if (u.owner() == me(c) && !civ3::direct_at<civ3::units::containing_army>(c, depth, unit)) {
			text_clear(c);
			text_add(c, civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
				civ3::the_text_buffer(c),
				text_labels(c)[u.state() == 1 ? 0x100 : 0xff].get()));
			text_add(c, ::civ3::source_literals::str_space.ptr());
			text_add(c, u.name().bytes()[0] ? u.name().ptr() : type_name);
			text_add(c, ::civ3::source_literals::str_space.ptr());
			text_add(c, ::civ3::source_literals::str_space.ptr());
			text_add_number(c, civ3::direct_at<civ3::units::attack_strength>(c, depth,
				unit));
			if (type.bombard_strength().get() > 0) {
				text_add(c, ::civ3::source_literals::str_open_paren.ptr());
				text_add_number(c, type.bombard_strength().get());
				text_add(c, ::civ3::source_literals::str_close_paren.ptr());
			}
			text_add(c, ::civ3::source_literals::str_dot.ptr());
			text_add_number(c, civ3::direct_at<civ3::units::defence_strength>(c, depth,
				unit));
			text_add(c, ::civ3::source_literals::str_dot.ptr());
			const int32_t rate = the_scenario(c).rules().road_movement_rate().get(), used = u.moves_used().get();
			const int32_t max = civ3::direct_at<civ3::units::max_move_points>(c, depth,
				unit);
			const int32_t left = civ3::direct_at<civ3::clamp_int>(c, depth, max - used, 0,
				0x270f);
			if (rate == 0) divide_error(c, "military_advisor_unit_menu");
			text_add_number(c, (left + rate - 1) / rate);
			text_add(c, ::civ3::source_literals::str_slash.ptr());
			const int32_t rate2 = the_scenario(c).rules().road_movement_rate().get();
			const int32_t most = civ3::direct_at<civ3::units::max_move_points>(c, depth,
				unit);
			if (rate2 == 0) divide_error(c, "military_advisor_unit_menu");
			text_add_number(c, most / rate2);
			civ3::direct_at<civ3::ui::context_menu_add_item>(c, depth, menu, 0, civ3::temp_str(c).ptr().as<int8_t>(), false,
				civ3::Sprite::none(c));
			if (can(8)) civ3::direct_at<civ3::ui::context_menu_add_item>(c, depth, menu, 2,
				self.labels()[15].ptr().as<int8_t>(), false, civ3::Sprite::none(c));
			if (u.state() != 1 && can(4)) civ3::direct_at<civ3::ui::context_menu_add_item>(c, depth,
				menu, 1, self.labels()[16].ptr().as<int8_t>(), false, civ3::Sprite::none(c));
			if (can(0x10000100)) {
				text_clear(c);
				text_add(c, self.labels()[17].ptr());
				text_add(c, ::civ3::source_literals::str_space.ptr());
				const uint32_t upgrade = static_cast<uint32_t>(civ3::direct_at<civ3::units::upgrade_type>(c, depth, unit));
				text_add(c, civ3::the_scenario(c).unit_types()[upgrade].name().ptr());
				text_add(c, ::civ3::source_literals::str_space.ptr());
				text_add(c, self.labels()[18].ptr());
				text_add_number(c, civ3::direct_at<civ3::units::upgrade_cost>(c, depth,
					unit));
				text_add(c, ::civ3::source_literals::str_space.ptr());
				text_add(c, self.labels()[19].ptr());
				text_add(c, self.labels()[20].ptr());
				civ3::direct_at<civ3::ui::context_menu_add_item>(c, depth, menu, 3, civ3::temp_str(c).ptr().as<int8_t>(),
					false, civ3::Sprite::none(c));
			}
		}
		text_clear(c);
		text_add(c, self.labels()[31].ptr());
		text_add(c, ::civ3::source_literals::str_space.ptr());
		text_add(c, civ3::the_scenario(c).unit_types()[u32(u.type())].name().ptr());
		civ3::direct_at<civ3::ui::context_menu_add_item>(c, depth, menu, 8, civ3::temp_str(c).ptr().as<int8_t>(), false,
			civ3::Sprite::none(c));
	}
	civ3::direct_at<civ3::engine::window_to_screen>(c, depth, self.as<Window>(), at_x.ptr(), at_y.ptr());
	civ3::direct_at<civ3::ui::context_menu_open>(c, depth, menu,
		at_x.get(), at_y.get(), 0);
	const auto reset_lists = [&](bool upgraded, bool clear_second, bool refresh) {
		self.leader_count() = 0;
		self.first_leader() = nullptr;
		const gaddr<uint8_t> with = upgraded ? allocator.ptr() : gaddr<uint8_t>(nullptr);
		reset_table(c, depth, self.our_rows(), row, false, with);
		reset_table(c, depth, self.shown_rows(), row, clear_second, with);
		if (refresh) self.as<Window>().refresh_at(c, depth);
	};
	const int32_t chosen = civ3::direct_at<civ3::ui::context_menu_chosen>(c, depth,
		menu);
	const int32_t action = chosen >= 0 && chosen < 0x100 ? menu.items()[chosen].id().get() : -1;
	const auto mp = [&] { return static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) != 0; };
	const auto send = [&](uint32_t command) {
		direct_at<net::send_unit_command>(c, depth, the_mp_object(c), u32(unit.id()), command);
	};
	switch (action) {
	case 0:
		close_advisors(c, depth);
		if (mp()) {
			direct_at<net::unit_wake>(c, depth, the_mp_object(c), unit);
		} else {
			civ3::direct_at<civ3::units::select>(c, depth, unit);
			center_on(c, depth, unit);
		}
		break;
	case 1:
		if (mp()) {
			send(4);
		} else {
			civ3::direct_at<civ3::units::set_state>(c, depth, unit, 1);
			self.as<Window>().refresh_at(c, depth);
		}
		break;
	case 2:
		if (!civ3::direct_at<civ3::ui::main_screen_confirm_disband>(c, depth,
			civ3::the_main_screen(c), unit)) break;
		if (mp()) {
			send(8);
			reset_lists(false, false, false);
		} else {
			civ3::direct_at<civ3::units::disband>(c, depth, unit);
			reset_lists(false, true, true);
		}
		break;
	case 3:
		if (mp()) {
			send(0x10000100);
			reset_lists(true, false, false);
		} else {
			civ3::direct_at<civ3::units::upgrade>(c, depth, unit, false);
			reset_lists(true, false, true);
		}
		break;
	case 8:
		if (civ3::direct_at<civ3::units::has_ability>(c, depth, unit, 0x13)) {
			civ3::direct_at<civ3::ui::civilopedia_open>(c, depth, civ3::the_civilopedia(c),
				::source_literals::str_gcon_leaders.ptr(), 1);
		} else {
			const uint32_t link = static_cast<uint32_t>(civ3::direct_at<civ3::ui::civilopedia_link>(c, depth,
				civ3::the_civilopedia(c), unit.type().get(), 9));
			civ3::direct_at<civ3::ui::civilopedia_show_entry>(c, depth, civ3::the_civilopedia(c),
				static_cast<int32_t>(link), 1);
		}
		break;
	default: break;
	}
	civ3::direct_at<civ3::ui::context_menu_destruct>(c, depth, menu);
}

void military_advisor_right_click(rc::Cpu& c, MilitaryAdvisor self, int32_t x, int32_t y) {
	civ3::storage_t<uint32_t> region_at_storage = static_cast<uint32_t>(y);
	// The hit's unit and city, where the original's frame has them, and the
	// region in `y`'s slot, which it pops.
	constexpr uint32_t depth = 0x14;

	civ3::storage_t<gaddr<Unit>> unit_at_storage{};
	Ptr<Unit> unit_at = civ3::local_view<gaddr<Unit>>(unit_at_storage);
	civ3::storage_t<gaddr<City>> city_at_storage{};
	Ptr<City> city_at = civ3::local_view<gaddr<City>>(city_at_storage);
	const Local<uint32_t> region_at = civ3::local_view<uint32_t>(region_at_storage);
	unit_at = nullptr;
	city_at = nullptr;
	civ3::direct_at<civ3::ui::military_advisor_hit>(c, depth, self.as<MilitaryAdvisor>(), x, y, unit_at.ptr(), city_at.ptr());
	if (civ3::direct_at<civ3::ui::region_map_at>(c, depth, self.hit_regions(),
		x, y, region_at.ptr(), gaddr<uint32_t>(nullptr)) != -1) {
		const int32_t region = region_at.get();
		if (region == 6) {
			const uint32_t link = static_cast<uint32_t>(civ3::direct_at<civ3::ui::civilopedia_link>(c, depth,
				civ3::the_civilopedia(c), player(c, me(c)).government(), 4));
			civ3::direct_at<civ3::ui::civilopedia_show_entry>(c, depth, civ3::the_civilopedia(c),
				static_cast<int32_t>(link), 1);
		} else if (region == 7 && !unit_at) {
			civ3::direct_at<civ3::ui::civilopedia_open>(c, depth, civ3::the_civilopedia(c),
				::source_literals::str_gcon_leaders.ptr(), 1);
		}
	}
	if (const Unit unit = *unit_at) {
		direct_at<military_advisor_unit_menu>(c, depth, self, x, y, unit);
	} else if (const City city = *city_at; city && city.owner().get() == me(c)) {
		civ3::direct_at<civ3::ui::main_screen_production_menu>(c, depth, civ3::the_main_screen(c),
			city, x, y);
	}
}

void military_advisor_left_click(rc::Cpu& c, MilitaryAdvisor self, int32_t x, int32_t y) {
	civ3::storage_t<uint32_t> region_at_storage = static_cast<uint32_t>(y);
	// The hit's unit and city and the region, as in the right click.
	constexpr uint32_t depth = 0x18;

	civ3::storage_t<gaddr<Unit>> unit_at_storage{};
	Ptr<Unit> unit_at = civ3::local_view<gaddr<Unit>>(unit_at_storage);
	civ3::storage_t<gaddr<City>> city_at_storage{};
	Ptr<City> city_at = civ3::local_view<gaddr<City>>(city_at_storage);
	const Local<uint32_t> region_at = civ3::local_view<uint32_t>(region_at_storage);
	unit_at = nullptr;
	city_at = nullptr;
	civ3::direct_at<civ3::ui::advisor_click>(c, depth, self.as<civ3::Advisor>(), x, y);
	const auto refresh = [&] { self.as<::civ3::Window>().refresh_at(c, depth); };
	const UiRect panel = self.leaders_panel();
	// The leaders' panel: the map centred on each of the player's leaders.
	if (x >= panel.left().get() && x <= panel.right().get() && y <= panel.bottom().get() && y >= panel.top().get()) {
		const IdList units = the_unit_list(c);
		for (int32_t id = 0; id <= units.last(); ++id) {
			const Unit u = units.at_address<Unit>(units.object(id));
			if (!u || !static_cast<uint8_t>(civ3::direct_at<civ3::units::is_leader>(c, depth, u)) || u.owner() != me(c)) continue;
			close_advisors(c, depth);
			center_on(c, depth, u);
		}
		return;
	}
	const auto tab_sound = [&] {
		civ3::direct_at<civ3::game::play_sound_effect>(c, depth, 0x1a);
		hide_list_bars(c, depth, self);
		refresh();
	};
	const auto reset_lists = [&] {
		self.leader_count() = 0;
		self.first_leader() = nullptr;
		civ3::direct_at<civ3::ui::unit_rows_reset>(c, depth, self.our_rows());
		civ3::direct_at<civ3::ui::unit_rows_reset>(c, depth, self.shown_rows());
	};
	if (civ3::direct_at<civ3::ui::region_map_at>(c, depth, self.hit_regions(),
		x, y, region_at.ptr(), gaddr<uint32_t>(nullptr)) != -1) {
		switch (static_cast<uint32_t>(region_at.get())) {
		case 0:
			if (self.our_cities().get()) return;
			self.our_cities() = 1;
			tab_sound();
			return;
		case 1:
			if (!self.our_cities().get()) return;
			self.our_cities() = 0;
			reset_lists();
			tab_sound();
			return;
		case 2:
			if (self.shown_cities().get()) return;
			self.shown_cities() = 1;
			reset_lists();
			tab_sound();
			return;
		case 3:
			if (!self.shown_cities().get()) return;
			self.shown_cities() = 0;
			tab_sound();
			return;
		case 4:
			direct_at<military_advisor_choose_player>(c, depth, self);
			self.first_city_row()[1] = 0;
			self.first_type_row()[1] = 0;
			for (uint32_t k = 0; k < 6; ++k) {
				self.row_bars()[1][k].form().window().close_at(c, depth);
				self.row_columns()[1][k] = 0;
				self.row_columns()[3][k] = 0;
			}
			hide_list_bars(c, depth, self);
			refresh();
			return;
		default: return;
		}
	}
	civ3::direct_at<civ3::ui::military_advisor_hit>(c, depth, self.as<MilitaryAdvisor>(), x, y, unit_at.ptr(), city_at.ptr());
	const Unit unit = *unit_at;
	if (unit) {
		const int32_t owner = unit.owner().get();
		if (owner == me(c) || debug_bit(c, depth, 8) || (player(c, me(c)).contact()[u32(owner)] & Player::military_map)) {
			close_advisors(c, depth);
			center_on(c, depth, *unit_at);
			return;
		}
	}
	if (const City city = *city_at; city && city.owner().get() == me(c)) {
		self.as<Window>().close_at(c, depth);
		civ3::direct_at<civ3::cities::zoom_to>(c, depth, *city_at, 0x72);
	}
}

void military_advisor_reset(rc::Cpu& c, MilitaryAdvisor self) {
	constexpr uint32_t depth = 0x14;
	const MilitaryAdvisor screen = self;
	const Advisor base = self.as<Advisor>();
	screen.leader_count() = 0;
	screen.first_leader() = nullptr;
	direct_at<unit_rows_reset>(c, depth, screen.our_rows());
	direct_at<unit_rows_reset>(c, depth, screen.shown_rows());
	screen.unknown_34b0() = 0;
	screen.map_cursor() = 0;
	screen.closing() = 0;
	base.said_at() = 0;
	base.faded_at() = 0;
	base.fade() = 0;
	base.fading() = 0;
	screen.sounded_unit() = 0;
	screen.sounded_city() = 0;
	screen.pointed_tab() = -1;
	screen.highlighted_tab() = -1;
	base.mouse_away() = -1;
	screen.screen_left() = (the_scenario(c).screen_width().get() - 0x400) / 2;
	for (uint32_t k = 0; k < 4; ++k) screen.panel_row_limits()[k] = 0;
	for (uint32_t k = 0; k < 4; ++k) screen.capture_ranges()[k] = 0;
	screen.screen_top() = (the_scenario(c).screen_height().get() - 0x300) / 2;
	direct_at<scroll_bar_defaults_small>(c, depth);
	for (uint32_t k = 0; k < 6; ++k) {
		screen.row_ranges()[0][k] = 0;
		screen.row_ranges()[1][k] = 0;
	}
	screen.caption_font().set(get_font(c, depth, 0xa));
	const auto set_rect = [](UiRect rect, int32_t l, int32_t t, int32_t r, int32_t b) {
		rect.left() = l;
		rect.top() = t;
		rect.right() = r;
		rect.bottom() = b;
	};
	set_rect(screen.leader_controls()[0], 0x184, 0x5c, 0x21a, 0x8a);
	set_rect(screen.leader_controls()[1], 0x184, 0x8e, 0x21a, 0xbc);
	set_rect(screen.leader_controls()[2], 0x224, 0x6e, 0x320, 0xd0);
	set_rect(screen.our_heading(), 0x4f, 0xf9, 0x211, 0x121);
	set_rect(screen.shown_heading(), 0x230, 0xf9, 0x3bb, 0x121);
	set_rect(screen.tabs()[0], 0x9d, 0x141, 0xb5, 0x14d);
	set_rect(screen.tabs()[1], 0xc2, 0x141, 0xda, 0x14d);
	set_rect(screen.tabs()[2], 0x25a, 0x141, 0x272, 0x14d);
	set_rect(screen.tabs()[3], 0x27f, 0x141, 0x297, 0x14d);
	set_rect(screen.unknown_10008(), 0x29a, 0, 0x42a, 0x7d);
	set_rect(screen.leaders_panel(), 0x26e, 0x90, 0x322, 0xc5);
	set_rect(screen.leader_controls()[3], 0x238, 0x104, 0x244, 0x11c);
	set_rect(screen.chooser_box(), 0x24c, 0x104, 0x260, 0x118);
	set_rect(screen.capture_panels()[0], 0x9c, 0x2a9, 0x136, 0x2c9);
	set_rect(screen.capture_panels()[1], 0x154, 0x2a9, 0x1ac, 0x2c9);
	set_rect(screen.capture_panels()[2], 0x262, 0x2a9, 0x2fc, 0x2c9);
	set_rect(screen.capture_panels()[3], 0x31a, 0x2a9, 0x372, 0x2c9);
	const UiRect regions[] = {screen.tabs()[0], screen.tabs()[1], screen.tabs()[2], screen.tabs()[3],
	                          screen.shown_heading(), screen.leader_controls()[0], screen.leader_controls()[1],
	                          screen.leader_controls()[2]};
	for (uint32_t k = 0; k < 8; ++k) {
		const UiRect rect = regions[k];
		direct_at<region_map_add>(c, depth, screen.hit_regions(), static_cast<int32_t>(k), 0,
		                          rect.left(), rect.top(), rect.right() - rect.left(), rect.bottom() - rect.top(), gaddr<const char>(nullptr));
	}
	for (uint32_t k = 0; k < 6; ++k) {
		const int32_t top = 0x165 + 0x2d * static_cast<int32_t>(k), bottom = top + 0x2d;
		set_rect(screen.our_hit_rows()[k], 0x67, top, 0x211, bottom);
		set_rect(screen.our_city_names()[k], 0x67, top, 0xb7, bottom);
		set_rect(screen.our_unit_rows()[k], 0xb7, top, 0x211, bottom);
		set_rect(screen.shown_hit_rows()[k], 0x225, top, 0x3b0, bottom);
		set_rect(screen.shown_city_names()[k], 0x22c, top, 0x27c, bottom);
		set_rect(screen.shown_unit_rows()[k], 0x27c, top, 0x3b0, bottom);
	}
	reset_row_scrolls(c, self);
	screen.shown_player() = -1;
	screen.hovered_unit() = 0;
	screen.hovered_city() = 0;
	direct_at<military_advisor_lay_out_rows>(c, depth, self);
	for (uint32_t k = 0; k < 2; ++k) screen.first_type_row()[k] = 0;
	for (uint32_t k = 0; k < 2; ++k) screen.type_row_count()[k] = 0;
	for (uint32_t k = 0; k < 2; ++k) screen.first_city_row()[k] = 0;
	for (uint32_t k = 0; k < 2; ++k) screen.city_row_count()[k] = 0;
	for (uint32_t k = 0; k < 4; ++k) screen.panel_columns()[k] = 0;
	screen.our_cities() = 1;
	screen.shown_cities() = 0;
	screen.map_view() = military_map_image(c);
	screen.chooser_pointed_at() = 0;
	screen.chooser_highlighted() = 0;
	const auto make_bar = [&](ScrollBar bar, int32_t x, int32_t y, int32_t w, int32_t h, int32_t id) {
		direct_at<scroll_bar_create>(c, depth, bar, x, y, w, h, self.ptr().as<Window>(), id, 0);
	};
	for (uint32_t k = 0; k < 6; ++k) {
		const int32_t x = screen.our_type_scrolls()[k][0];
		const ScrollBar bar = screen.row_bars()[0][k];
		make_bar(bar, x, screen.our_type_scrolls()[k][1].get() - 2,
		         screen.our_city_scrolls()[k][0].get() - x, 0xa, static_cast<int32_t>(k + 4));
		bar.colors()[1] = art_assets::list_bar_sprite(c);
		bar.as<Window>().close_at(c, depth);
		const int32_t other_x = screen.shown_type_scrolls()[k][0];
		const ScrollBar other = screen.row_bars()[1][k];
		make_bar(other, other_x, screen.shown_type_scrolls()[k][1].get() - 2,
		         screen.shown_city_scrolls()[k][0].get() - other_x - 8, 0xa, static_cast<int32_t>(k + 0xc));
		other.colors()[1] = art_assets::list_bar_sprite(c);
		other.as<Window>().close_at(c, depth);
	}
	for (uint32_t k = 0; k < 4; ++k) {
		const UiRect box = k % 2 ? screen.right_list_edge() : screen.left_list_edge();
		make_bar(screen.page_bars()[k], box.left(), box.top(), 0xa, 0x11e, static_cast<int32_t>(k));
	}
	constexpr int32_t capture_x[] = {0x94, 0x14c, 0x25a, 0x312};
	constexpr int32_t capture_width[] = {0x9e, 0x8c, 0x9e, 0x8c};
	for (uint32_t k = 0; k < 4; ++k) {
		const ScrollBar bar = screen.capture_bars()[k];
		make_bar(bar, capture_x[k], 0x2da, capture_width[k], 0xa, static_cast<int32_t>(k + 0x14));
		bar.colors()[1] = art_assets::list_bar_sprite(c);
	}
	const Button button = screen.close_button();
	direct_at<button_create>(c, depth, button, nullptr, 0x17, 0x3b8, 0x2ce, 0x48, 0x30, self.ptr(), 0u);
	for (uint32_t k = 0; k < 3; ++k) button.images()[k] = advisor_close_sprites(c)[k];
	text_clear(c);
	text_add(c, civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
		civ3::the_text_buffer(c), civ3::text_labels(c)[0x6f0 / sizeof(uint32_t)].get()));
	civ3::direct_at<civ3::ui::button_set_tooltip>(c, depth, button, civ3::temp_str(c).ptr());
	button.as<Window>().close_at(c, depth);
}

} // namespace civ3::ui

CIV3_ADAPTER(military_advisor_wheel, civ3::ui::military_advisor_wheel);
CIV3_ADAPTER(military_advisor_mouse_move, civ3::ui::military_advisor_mouse_move);
CIV3_ADAPTER(military_advisor_choose_player, civ3::ui::military_advisor_choose_player);
CIV3_ADAPTER(military_advisor_unit_menu, civ3::ui::military_advisor_unit_menu);
CIV3_ADAPTER(military_advisor_right_click, civ3::ui::military_advisor_right_click);
CIV3_ADAPTER(military_advisor_left_click, civ3::ui::military_advisor_left_click);
CIV3_ADAPTER(military_advisor_reset, civ3::ui::military_advisor_reset);
