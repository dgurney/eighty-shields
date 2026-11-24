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
int32_t chosen_value(rc::Cpu& c, uint32_t depth, uint32_t menu) {
	const ContextMenu items(c, menu);
	const int32_t i = civ3::direct_at<civ3::ui::context_menu_chosen>(c, depth, items);
	return i >= 0 && i < 0x100 ? items.items()[i].id().get() : -1;
}

// The two lists' next list starts anew: their rows, as many as the types,
// from a new row, with `make` to make the temporary one (`row`, of the frame).
void reset_table(rc::Cpu& c, uint32_t depth, UnitRows rows, UnitRow row, bool clear_only, uint32_t allocator) {
	rows.row_count() = 0;
	rows.player() = -1;
	if (clear_only)
		direct_at<unit_rows_clear>(c, depth, rows.addr);
	else
		direct_at<unit_rows_erase>(c, depth, rows.addr, rows.first().get(), rows.last().get());
	uint32_t made = row.addr;
	if (allocator) {
		civ3::direct_at<civ3::units::int_vector_construct>(c, depth, civ3::biq::IntVector(c, row.addr), allocator);
		civ3::direct_at<civ3::ui::unit_row_reset>(c, depth, row);
	} else {
		made = civ3::direct_at<civ3::ui::unit_row_make>(c, depth, row).addr;
	}
	civ3::direct_at<civ3::ui::unit_rows_resize>(c, depth, rows.addr,
		static_cast<uint32_t>(civ3::the_scenario(c).unit_type_count().get()), made);
	civ3::direct_at<civ3::units::int_vector_destruct>(c, depth, civ3::biq::IntVector(c, row.addr));
	rows.listed() = 0;
}

void close_advisors(rc::Cpu& c, uint32_t depth) {
	const uint32_t form = civ3::the_advisors(c).addr;
	if (civ3::direct_at<civ3::engine::window_shown>(c, depth, civ3::Window(c, form)) && direct_at<advisors_can_close>(c, depth, AdvisorsForm(c, form))) {
		Window(c, form).end_modal_at(c, depth);
		civ3::direct_at<civ3::ui::window_close>(c, depth, civ3::Window(c, form));
	}
}

void center_on(rc::Cpu& c, uint32_t depth, uint32_t unit) {
	civ3::direct_at<civ3::ui::main_screen_center_on>(c, depth, civ3::the_main_screen(c),
		Unit(c, unit).x().get(), Unit(c, unit).y().get(), 0,
		0, 0);
}

void hide_list_bars(rc::Cpu& c, uint32_t depth, uint32_t self) {
	for (uint32_t k = 0; k < 6; ++k) {
		MilitaryAdvisor(c, self).row_bars()[0][k].form().window().close_at(c, depth);
		MilitaryAdvisor(c, self).row_bars()[1][k].form().window().close_at(c, depth);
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

void reset_row_scrolls(rc::Cpu& c, uint32_t self) {
	const MilitaryAdvisor screen(c, self);
	for (uint32_t list = 0; list < 4; ++list)
		for (uint32_t k = 0; k < 6; ++k) screen.row_columns()[list][k] = 0;
}

} // namespace

void military_advisor_wheel(rc::Cpu& c, uint32_t self, int32_t delta, int32_t x, int32_t y) {
	constexpr uint32_t depth = 0x14;
	direct_at<engine::tooltip_hide>(c, depth);
	const MilitaryAdvisor screen(c, self);
	const uint32_t key = civ3::platform_at<platform::input::asynchronous_key_state>(c, depth, 0x10);
	const auto shown = [&](uint32_t bar) { return civ3::direct_at<civ3::engine::window_shown>(c, depth,
		Window(c, screen.page_bars()[bar].addr)) != 0; };
	const auto refresh = [&] { ::civ3::Window(c, self).refresh_at(c, depth); };
	const bool left = x < 0x200;
	// Without shift, the list's page, where its bars show it has one.
	if (!((key >> 8) & 0xff)) {
		const bool paged = left ? shown(0) || shown(2) : shown(1) || shown(3);
		if (paged) {
			if (!left && MilitaryAdvisor(c, self).shown_player().get() == -1) return;
			const bool cities = (left ? MilitaryAdvisor(c, self).our_cities() : MilitaryAdvisor(c, self).shown_cities()) != 0;
			const uint32_t side = left ? 0 : 1;
			const Field<int32_t> page = (cities ? screen.first_city_row() : screen.first_type_row())[side];
			if (wheel_value(page, screen.panel_row_limits()[side + (cities ? 0u : 2u)], delta <= 0 ? -1 : 1)) {
				reset_row_scrolls(c, self);
				refresh();
			}
			return;
		}
	}
	if (!left && MilitaryAdvisor(c, self).shown_player().get() == -1) return;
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

void military_advisor_mouse_move(rc::Cpu& c, uint32_t self, int32_t x, int32_t y) {
	// What the region and the hit test leave, where the original's frame has
	// them.
	constexpr uint32_t depth = 0x1c;
	const Frame frame(c);
	Local<uint32_t> unit_at = frame.local<uint32_t>(0xc), city_at = frame.local<uint32_t>(8);
	const Local<uint32_t> region_at = frame.local<uint32_t>(4);
	const MilitaryAdvisor advisor(c, self);
	Field<int32_t> pointed = advisor.pointed_tab(), lit = advisor.highlighted_tab();
	Field<int32_t> area = Advisor(c, self).mouse_away();
	const auto refresh = [&] { ::civ3::Window(c, self).refresh_at(c, depth); };
	const auto sound = [&](uint32_t name) {
		if (civ3::direct_at<civ3::engine::feedback_on>(c, depth)) civ3::direct_at<civ3::engine::feedback_play>(c, depth, name);
	};
	const auto pointer_cursor = [&] {
		if ((the_game(c).preferences() & 0x80000) && !MilitaryAdvisor(c, self).map_cursor().get()) {
			civ3::direct_at<civ3::engine::window_set_cursor_image>(c, depth, civ3::Window(c, self),
				gaddr<Sprite>(military_cursor(c).addr), military_cursor_x(c).get(), military_cursor_y(c).get());
			MilitaryAdvisor(c, self).map_cursor() = 1;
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
	civ3::direct_at<civ3::ui::advisor_mouse_move>(c, depth, civ3::Advisor(c, self), x, y);
	pointed = -1;
	// The original leaves the unit and the city at 0 before its calls.
	unit_at = 0;
	city_at = 0;
	const bool hit = civ3::direct_at<civ3::ui::region_map_at>(c, depth,
		MilitaryAdvisor(c, self).hit_regions(), x, y, region_at.ptr(), 0) != -1;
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
			const bool was = MilitaryAdvisor(c, self).chooser_highlighted().get() == 1;
			MilitaryAdvisor(c, self).chooser_pointed_at() = 1;
			area = -1;
			if (was) return;
			MilitaryAdvisor(c, self).chooser_highlighted() = 1;
			refresh();
			if (MilitaryAdvisor(c, self).chooser_pointed_at().get()) sound(::civ3::source_literals::str_mouseoverleft.ptr().addr);
			return;
		}
		case 6:
			pointer_cursor();
			if (area.get() == 1) return;
			area = 1;
			sound(::civ3::source_literals::str_mouseoverleftright.ptr().addr);
			return;
		case 7:
			pointer_cursor();
			if (area.get() == 2) return;
			area = 2;
			sound(::civ3::source_literals::str_mouseoverleft.ptr().addr);
			return;
		default: break;
		}
	}
	if (pointed.get() != lit.get()) {
		lit = pointed.get();
		refresh();
		if (pointed.get() != -1) sound(::civ3::source_literals::str_mouseoverleft.ptr().addr);
	}
	const bool over = MilitaryAdvisor(c, self).chooser_highlighted().get() != 0;
	MilitaryAdvisor(c, self).chooser_pointed_at() = 0;
	if (over) {
		MilitaryAdvisor(c, self).chooser_highlighted() = 0;
		refresh();
		if (MilitaryAdvisor(c, self).chooser_pointed_at().get()) sound(::civ3::source_literals::str_mouseoverleft.ptr().addr);
	}
	if (region != 6 && region != 7 && MilitaryAdvisor(c, self).map_cursor().get()) {
		civ3::direct_at<civ3::engine::window_set_cursor>(c, depth, civ3::Window(c, self), 0x7f00);
		MilitaryAdvisor(c, self).map_cursor() = 0;
	}
	civ3::direct_at<civ3::ui::military_advisor_hit>(c, depth, self, x, y, unit_at.addr, city_at.addr);
	const uint32_t unit = unit_at.get(), city = city_at.get();
	if (MilitaryAdvisor(c, self).hovered_unit().get() != unit || MilitaryAdvisor(c, self).hovered_city().get() != city) {
		const int32_t who = unit ? Unit(c, unit).owner().get() : city ? static_cast<int32_t>(City(c, city).owner().get()) : -1;
		if (unit || city) {
			sound(who == me(c) ? ::civ3::source_literals::str_mouseoverleftright.ptr().addr : ::civ3::source_literals::str_mouseoverright.ptr().addr);
			area = -1;
		}
		MilitaryAdvisor(c, self).hovered_unit() = unit;
		MilitaryAdvisor(c, self).hovered_city() = city;
		refresh();
	}
	civ3::direct_at<civ3::ui::advisors_hover_tabs>(c, depth, civ3::the_advisors(c), x, y);
}

void military_advisor_choose_player(rc::Cpu& c, uint32_t self) {
	// The menu, where the original's frame has it.
	constexpr uint32_t depth = 0x21e4;
	const ContextMenu menu = Frame(c).local<ContextMenu>(0x21c0);
	const int32_t saved = MilitaryAdvisor(c, self).unknown_28d38().get();
	const int32_t across = (civ3::the_scenario(c).screen_width().get() - 0x400) / 2, down = (civ3::the_scenario(c).screen_height().get() - 0x300) / 2;
	civ3::direct_at<civ3::ui::context_menu_construct>(c, depth, menu);
	MilitaryAdvisor(c, self).unknown_28d38() = 4;
	::civ3::Window(c, self).refresh_at(c, depth);
	civ3::direct_at<civ3::ui::context_menu_create>(c, depth, menu, 0);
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
		text_add(c, MilitaryAdvisor(c, self).labels()[2].addr);
		text_add(c, ::civ3::source_literals::str_space.ptr().addr);
		text_add(c, ::civ3::source_literals::str_colon_short.ptr().addr);
		text_add(c, ::civ3::source_literals::str_space.ptr().addr);
		text_add(c, civ3::direct_at<civ3::players::civ_formal_name>(c, depth, civ3::Player(c, player(c, p).addr)).addr);
		civ3::direct_at<civ3::ui::context_menu_add_item>(c, depth, menu, p, civ3::temp_str(c).addr, false, 0);
		++count;
	}
	if (count) {
		civ3::direct_at<civ3::ui::context_menu_open>(c, depth, menu,
			static_cast<int32_t>(u32(MilitaryAdvisor(c, self).chooser_box().right()) + u32(across)),
			static_cast<int32_t>(u32(MilitaryAdvisor(c, self).chooser_box().top()) + u32(down)), 0);
		if (chosen_value(c, depth, menu.addr) >= 0) MilitaryAdvisor(c, self).shown_player() = chosen_value(c, depth, menu.addr);
	}
	MilitaryAdvisor(c, self).unknown_28d38() = saved;
	civ3::direct_at<civ3::ui::context_menu_destruct>(c, depth, menu);
}

void military_advisor_unit_menu(rc::Cpu& c, uint32_t self, int32_t x, int32_t y, uint32_t unit) {
	// The menu, its place and a row with its allocator's byte, where the
	// original's frame has them.
	constexpr uint32_t depth = 0x224c;
	const Frame frame(c);
	const auto allocator = frame.local<uint8_t>(depth - 0x13);
	const UnitRow row = frame.local<UnitRow>(depth - 0x14);
	const auto at_y = frame.local<int32_t>(depth - 0x30), at_x = frame.local<int32_t>(depth - 0x34);
	const ContextMenu menu = frame.local<ContextMenu>(depth - 0x8c);
	at_y.set(y);
	at_x.set(x);
	civ3::direct_at<civ3::ui::context_menu_construct>(c, depth, menu);
	civ3::direct_at<civ3::ui::context_menu_create>(c, depth, menu, 0);
	if (unit) {
		const Unit u(c, unit);
		const auto can = [&](uint32_t command) { return static_cast<uint8_t>(civ3::direct_at<civ3::units::can_perform_command>(c,
			depth, civ3::Unit(c, unit), command)) != 0; };
		const biq::UnitType type = the_scenario(c).unit_types()[u32(u.type())];
		const uint32_t type_name = type.name().addr;
		if (u.owner() == me(c) && !civ3::direct_at<civ3::units::containing_army>(c, depth, civ3::Unit(c, unit)).addr) {
			text_clear(c);
			text_add(c, civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
				civ3::StringPool(c, civ3::the_text_buffer(c).addr),
				text_labels(c)[u.state() == 1 ? 0x100 : 0xff].get()).addr);
			text_add(c, ::civ3::source_literals::str_space.ptr().addr);
			text_add(c, u.name().bytes()[0] ? u.name().addr : type_name);
			text_add(c, ::civ3::source_literals::str_space.ptr().addr);
			text_add(c, ::civ3::source_literals::str_space.ptr().addr);
			text_add_number(c, civ3::direct_at<civ3::units::attack_strength>(c, depth,
				civ3::Unit(c, unit)));
			if (type.bombard_strength().get() > 0) {
				text_add(c, ::civ3::source_literals::str_open_paren.ptr().addr);
				text_add_number(c, type.bombard_strength().get());
				text_add(c, ::civ3::source_literals::str_close_paren.ptr().addr);
			}
			text_add(c, ::civ3::source_literals::str_dot.ptr().addr);
			text_add_number(c, civ3::direct_at<civ3::units::defence_strength>(c, depth,
				civ3::Unit(c, unit)));
			text_add(c, ::civ3::source_literals::str_dot.ptr().addr);
			const int32_t rate = the_scenario(c).rules().road_movement_rate().get(), used = u.moves_used().get();
			const int32_t max = civ3::direct_at<civ3::units::max_move_points>(c, depth,
				civ3::Unit(c, unit));
			const int32_t left = civ3::direct_at<civ3::clamp_int>(c, depth, max - used, 0,
				0x270f);
			if (rate == 0) divide_error(c, "military_advisor_unit_menu");
			text_add_number(c, (left + rate - 1) / rate);
			text_add(c, ::civ3::source_literals::str_slash.ptr().addr);
			const int32_t rate2 = the_scenario(c).rules().road_movement_rate().get();
			const int32_t most = civ3::direct_at<civ3::units::max_move_points>(c, depth,
				civ3::Unit(c, unit));
			if (rate2 == 0) divide_error(c, "military_advisor_unit_menu");
			text_add_number(c, most / rate2);
			civ3::direct_at<civ3::ui::context_menu_add_item>(c, depth, menu, 0, civ3::temp_str(c).addr, false,
				0);
			if (can(8)) civ3::direct_at<civ3::ui::context_menu_add_item>(c, depth, menu, 2,
				MilitaryAdvisor(c, self).labels()[15].addr, false, 0);
			if (u.state() != 1 && can(4)) civ3::direct_at<civ3::ui::context_menu_add_item>(c, depth,
				menu, 1, MilitaryAdvisor(c, self).labels()[16].addr, false, 0);
			if (can(0x10000100)) {
				text_clear(c);
				text_add(c, MilitaryAdvisor(c, self).labels()[17].addr);
				text_add(c, ::civ3::source_literals::str_space.ptr().addr);
				const uint32_t upgrade = static_cast<uint32_t>(civ3::direct_at<civ3::units::upgrade_type>(c, depth, civ3::Unit(c, unit)));
				text_add(c, civ3::the_scenario(c).unit_types()[upgrade].name().addr);
				text_add(c, ::civ3::source_literals::str_space.ptr().addr);
				text_add(c, MilitaryAdvisor(c, self).labels()[18].addr);
				text_add_number(c, civ3::direct_at<civ3::units::upgrade_cost>(c, depth,
					civ3::Unit(c, unit)));
				text_add(c, ::civ3::source_literals::str_space.ptr().addr);
				text_add(c, MilitaryAdvisor(c, self).labels()[19].addr);
				text_add(c, MilitaryAdvisor(c, self).labels()[20].addr);
				civ3::direct_at<civ3::ui::context_menu_add_item>(c, depth, menu, 3, civ3::temp_str(c).addr,
					false, 0);
			}
		}
		text_clear(c);
		text_add(c, MilitaryAdvisor(c, self).labels()[31].addr);
		text_add(c, ::civ3::source_literals::str_space.ptr().addr);
		text_add(c, civ3::the_scenario(c).unit_types().get() + u32(u.type()) * 0x138 + 8);
		civ3::direct_at<civ3::ui::context_menu_add_item>(c, depth, menu, 8, civ3::temp_str(c).addr, false, 0);
	}
	civ3::direct_at<civ3::engine::window_to_screen>(c, depth, civ3::Window(c, self), at_x.addr, at_y.addr);
	civ3::direct_at<civ3::ui::context_menu_open>(c, depth, menu,
		at_x.get(), at_y.get(), 0);
	const auto reset_lists = [&](bool upgraded, bool clear_second, bool refresh) {
		MilitaryAdvisor(c, self).leader_count() = 0;
		MilitaryAdvisor(c, self).first_leader() = 0;
		const uint32_t with = upgraded ? allocator.addr : 0;
		reset_table(c, depth, MilitaryAdvisor(c, self).our_rows(), row, false, with);
		reset_table(c, depth, MilitaryAdvisor(c, self).shown_rows(), row, clear_second, with);
		if (refresh) ::civ3::Window(c, self).refresh_at(c, depth);
	};
	const int32_t chosen = civ3::direct_at<civ3::ui::context_menu_chosen>(c, depth,
		menu);
	const int32_t action = chosen >= 0 && chosen < 0x100 ? menu.items()[chosen].id().get() : -1;
	const auto mp = [&] { return static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) != 0; };
	const auto send = [&](uint32_t command) {
		direct_at<net::send_unit_command>(c, depth, the_mp_object(c), u32(Unit(c, unit).id()), command);
	};
	switch (action) {
	case 0:
		close_advisors(c, depth);
		if (mp()) {
			direct_at<net::unit_wake>(c, depth, the_mp_object(c), Unit(c, unit));
		} else {
			civ3::direct_at<civ3::units::select>(c, depth, civ3::Unit(c, unit));
			center_on(c, depth, unit);
		}
		break;
	case 1:
		if (mp()) {
			send(4);
		} else {
			civ3::direct_at<civ3::units::set_state>(c, depth, civ3::Unit(c, unit), 1);
			::civ3::Window(c, self).refresh_at(c, depth);
		}
		break;
	case 2:
		if (!civ3::direct_at<civ3::ui::main_screen_confirm_disband>(c, depth,
			civ3::the_main_screen(c), civ3::Unit(c, unit))) break;
		if (mp()) {
			send(8);
			reset_lists(false, false, false);
		} else {
			civ3::direct_at<civ3::units::disband>(c, depth, civ3::Unit(c, unit));
			reset_lists(false, true, true);
		}
		break;
	case 3:
		if (mp()) {
			send(0x10000100);
			reset_lists(true, false, false);
		} else {
			civ3::direct_at<civ3::units::upgrade>(c, depth, civ3::Unit(c, unit), false);
			reset_lists(true, false, true);
		}
		break;
	case 8:
		if (civ3::direct_at<civ3::units::has_ability>(c, depth, civ3::Unit(c, unit), 0x13)) {
			civ3::direct_at<civ3::ui::civilopedia_open>(c, depth, civ3::the_civilopedia(c),
				::source_literals::str_gcon_leaders.ptr().addr, 1);
		} else {
			const uint32_t link = static_cast<uint32_t>(civ3::direct_at<civ3::ui::civilopedia_link>(c, depth,
				civ3::the_civilopedia(c), Unit(c, unit).type().get(), 9));
			civ3::direct_at<civ3::ui::civilopedia_show_entry>(c, depth, civ3::the_civilopedia(c),
				static_cast<int32_t>(link), 1);
		}
		break;
	default: break;
	}
	civ3::direct_at<civ3::ui::context_menu_destruct>(c, depth, menu);
}

void military_advisor_right_click(rc::Cpu& c, uint32_t self, int32_t x, int32_t y) {
	// The hit's unit and city, where the original's frame has them, and the
	// region in `y`'s slot, which it pops.
	constexpr uint32_t depth = 0x14;
	const Frame frame(c);
	Local<uint32_t> unit_at = frame.local<uint32_t>(8), city_at = frame.local<uint32_t>(4);
	const Local<uint32_t> region_at = frame.arg<uint32_t>(1);
	unit_at = 0;
	city_at = 0;
	civ3::direct_at<civ3::ui::military_advisor_hit>(c, depth, self, x, y, unit_at.addr, city_at.addr);
	if (civ3::direct_at<civ3::ui::region_map_at>(c, depth, MilitaryAdvisor(c, self).hit_regions(),
		x, y, region_at.ptr(), 0) != -1) {
		const int32_t region = region_at.get();
		if (region == 6) {
			const uint32_t link = static_cast<uint32_t>(civ3::direct_at<civ3::ui::civilopedia_link>(c, depth,
				civ3::the_civilopedia(c), player(c, me(c)).government(), 4));
			civ3::direct_at<civ3::ui::civilopedia_show_entry>(c, depth, civ3::the_civilopedia(c),
				static_cast<int32_t>(link), 1);
		} else if (region == 7 && !unit_at.get()) {
			civ3::direct_at<civ3::ui::civilopedia_open>(c, depth, civ3::the_civilopedia(c),
				::source_literals::str_gcon_leaders.ptr().addr, 1);
		}
	}
	if (const uint32_t unit = unit_at.get()) {
		direct_at<military_advisor_unit_menu>(c, depth, self, x, y, unit);
	} else if (const uint32_t city = city_at.get(); city && City(c, city).owner().get() == me(c)) {
		civ3::direct_at<civ3::ui::main_screen_production_menu>(c, depth, civ3::the_main_screen(c),
			civ3::City(c, city), x, y);
	}
}

void military_advisor_left_click(rc::Cpu& c, uint32_t self, int32_t x, int32_t y) {
	// The hit's unit and city and the region, as in the right click.
	constexpr uint32_t depth = 0x18;
	const Frame frame(c);
	Local<uint32_t> unit_at = frame.local<uint32_t>(8), city_at = frame.local<uint32_t>(4);
	const Local<uint32_t> region_at = frame.arg<uint32_t>(1);
	unit_at = 0;
	city_at = 0;
	civ3::direct_at<civ3::ui::advisor_click>(c, depth, civ3::Advisor(c, self), x, y);
	const auto refresh = [&] { ::civ3::Window(c, self).refresh_at(c, depth); };
	const UiRect panel = MilitaryAdvisor(c, self).leaders_panel();
	// The leaders' panel: the map centred on each of the player's leaders.
	if (x >= panel.left().get() && x <= panel.right().get() && y <= panel.bottom().get() && y >= panel.top().get()) {
		const IdList units = the_unit_list(c);
		for (int32_t id = 0; id <= units.last(); ++id) {
			const uint32_t u = units.object(id);
			if (!u || !static_cast<uint8_t>(civ3::direct_at<civ3::units::is_leader>(c, depth, civ3::Unit(c, u))) || Unit(c, u).owner() != me(c)) continue;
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
		MilitaryAdvisor(c, self).leader_count() = 0;
		MilitaryAdvisor(c, self).first_leader() = 0;
		civ3::direct_at<civ3::ui::unit_rows_reset>(c, depth, MilitaryAdvisor(c, self).our_rows());
		civ3::direct_at<civ3::ui::unit_rows_reset>(c, depth, MilitaryAdvisor(c, self).shown_rows());
	};
	if (civ3::direct_at<civ3::ui::region_map_at>(c, depth, MilitaryAdvisor(c, self).hit_regions(),
		x, y, region_at.ptr(), 0) != -1) {
		switch (static_cast<uint32_t>(region_at.get())) {
		case 0:
			if (MilitaryAdvisor(c, self).our_cities().get()) return;
			MilitaryAdvisor(c, self).our_cities() = 1;
			tab_sound();
			return;
		case 1:
			if (!MilitaryAdvisor(c, self).our_cities().get()) return;
			MilitaryAdvisor(c, self).our_cities() = 0;
			reset_lists();
			tab_sound();
			return;
		case 2:
			if (MilitaryAdvisor(c, self).shown_cities().get()) return;
			MilitaryAdvisor(c, self).shown_cities() = 1;
			reset_lists();
			tab_sound();
			return;
		case 3:
			if (!MilitaryAdvisor(c, self).shown_cities().get()) return;
			MilitaryAdvisor(c, self).shown_cities() = 0;
			tab_sound();
			return;
		case 4:
			direct_at<military_advisor_choose_player>(c, depth, self);
			MilitaryAdvisor(c, self).first_city_row()[1] = 0;
			MilitaryAdvisor(c, self).first_type_row()[1] = 0;
			for (uint32_t k = 0; k < 6; ++k) {
				MilitaryAdvisor(c, self).row_bars()[1][k].form().window().close_at(c, depth);
				MilitaryAdvisor(c, self).row_columns()[1][k] = 0;
				MilitaryAdvisor(c, self).row_columns()[3][k] = 0;
			}
			hide_list_bars(c, depth, self);
			refresh();
			return;
		default: return;
		}
	}
	civ3::direct_at<civ3::ui::military_advisor_hit>(c, depth, self, x, y, unit_at.addr, city_at.addr);
	const uint32_t unit = unit_at.get();
	if (unit) {
		const int32_t owner = Unit(c, unit).owner().get();
		if (owner == me(c) || debug_bit(c, depth, 8) || (player(c, me(c)).contact()[u32(owner)] & Player::military_map)) {
			close_advisors(c, depth);
			center_on(c, depth, unit_at.get());
			return;
		}
	}
	if (const uint32_t city = city_at.get(); city && City(c, city).owner().get() == me(c)) {
		Window(c, self).close_at(c, depth);
		civ3::direct_at<civ3::cities::zoom_to>(c, depth, civ3::City(c, city_at.get()), 0x72);
	}
}

void military_advisor_reset(rc::Cpu& c, uint32_t self) {
	constexpr uint32_t depth = 0x14;
	const MilitaryAdvisor screen(c, self);
	const Advisor base(c, self);
	screen.leader_count() = 0;
	screen.first_leader() = 0;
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
		                          rect.left(), rect.top(), rect.right() - rect.left(), rect.bottom() - rect.top(), 0);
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
		direct_at<scroll_bar_create>(c, depth, bar, x, y, w, h, self, id, 0);
	};
	for (uint32_t k = 0; k < 6; ++k) {
		const int32_t x = screen.our_type_scrolls()[k][0];
		const ScrollBar bar = screen.row_bars()[0][k];
		make_bar(bar, x, screen.our_type_scrolls()[k][1].get() - 2,
		         screen.our_city_scrolls()[k][0].get() - x, 0xa, static_cast<int32_t>(k + 4));
		bar.colors()[1] = art_assets::list_bar_sprite(c).addr;
		Window(c, bar.addr).close_at(c, depth);
		const int32_t other_x = screen.shown_type_scrolls()[k][0];
		const ScrollBar other = screen.row_bars()[1][k];
		make_bar(other, other_x, screen.shown_type_scrolls()[k][1].get() - 2,
		         screen.shown_city_scrolls()[k][0].get() - other_x - 8, 0xa, static_cast<int32_t>(k + 0xc));
		other.colors()[1] = art_assets::list_bar_sprite(c).addr;
		Window(c, other.addr).close_at(c, depth);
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
		bar.colors()[1] = art_assets::list_bar_sprite(c).addr;
	}
	const Button button = screen.close_button();
	direct_at<button_create>(c, depth, button, 0, 0x17, 0x3b8, 0x2ce, 0x48, 0x30, self, 0);
	for (uint32_t k = 0; k < 3; ++k) button.images()[k] = advisor_close_sprites(c)[k].addr;
	text_clear(c);
	text_add(c, civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
		civ3::StringPool(c, civ3::the_text_buffer(c).addr), civ3::text_labels(c)[0x6f0 / sizeof(uint32_t)].get()).addr);
	civ3::direct_at<civ3::ui::button_set_tooltip>(c, depth, button, civ3::temp_str(c).addr);
	Window(c, button.addr).close_at(c, depth);
}

} // namespace civ3::ui

CIV3_ADAPTER(military_advisor_wheel, civ3::ui::military_advisor_wheel);
CIV3_ADAPTER(military_advisor_mouse_move, civ3::ui::military_advisor_mouse_move);
CIV3_ADAPTER(military_advisor_choose_player, civ3::ui::military_advisor_choose_player);
CIV3_ADAPTER(military_advisor_unit_menu, civ3::ui::military_advisor_unit_menu);
CIV3_ADAPTER(military_advisor_right_click, civ3::ui::military_advisor_right_click);
CIV3_ADAPTER(military_advisor_left_click, civ3::ui::military_advisor_left_click);
CIV3_ADAPTER(military_advisor_reset, civ3::ui::military_advisor_reset);
