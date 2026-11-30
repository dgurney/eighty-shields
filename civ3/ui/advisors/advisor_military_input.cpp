// The military advisor's input, its menus and its making
// (civ3/include/civ3/ui/advisor_military.h).

#include "civ3/ui/art_assets.h"
#include "civ3/net/state.h"
#include "civ3/engine/state.h"
#include "civ3/ui/front_end.h"
#include "civ3/engine/window.h"
#include "civ3/guest/frame.h"
#include "civ3/engine/startup.h"
#include "civ3/engine/files.h"
#include "civ3/engine/text.h"
#include "civ3/game/audio.h"
#include "civ3/ui/scroll_bar.h"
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
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

namespace civ3::ui {

using namespace military;

namespace {

// A menu's chosen item's value, or -1 for no item; `menu` is its frame's
// place.
int32_t chosen_value(ContextMenu* menu) {
	ContextMenu* items = menu;
	const int32_t i = civ3::ui::context_menu_chosen(items);
	return i >= 0 && i < 0x100 ? items->items[i].id : -1;
}

// The two lists' next list starts anew: their rows, as many as the types,
// from a new row, with `make` to make the temporary one (`row`, of the frame).
void reset_table(UnitRows* rows, UnitRow* row, bool clear_only, gaddr<uint8_t> allocator) {
	rows->row_count = 0;
	rows->player = -1;
	if (clear_only)
		unit_rows_clear(rows);
	else
		unit_rows_erase(rows, rows->first, rows->last);
	UnitRow* made = row;
	if (allocator) {
		civ3::units::int_vector_construct(civ3::cast<civ3::biq::IntVector*>(row), allocator);
		civ3::ui::unit_row_reset(row);
	} else {
		made = civ3::ui::unit_row_make(row);
	}
	civ3::ui::unit_rows_resize(rows, static_cast<uint32_t>(civ3::the_scenario().unit_type_count), made);
	civ3::units::int_vector_destruct(civ3::cast<civ3::biq::IntVector*>(row));
	rows->listed = 0;
}

void close_advisors() {
	Window* form = civ3::cast<Window*>(the_advisors());
	if (civ3::engine::window_shown(form) && advisors_can_close(civ3::cast<AdvisorsForm*>(form))) {
		form->end_modal();
		civ3::ui::window_close(form);
	}
}

void center_on(Unit* unit) {
	civ3::ui::main_screen_center_on(&civ3::the_main_screen(), unit->x, unit->y, 0, 0, 0);
}

void hide_list_bars(MilitaryAdvisor* self) {
	for (uint32_t k = 0; k < 6; ++k) {
		self->row_bars[0][k].form.window.close();
		self->row_bars[1][k].form.window.close();
	}
}

// What a wheel's step does to a value within 0 and its limit: a step up
// lowers it. Whether it changed.
bool wheel_value(int32_t& position, int32_t& limit, int32_t delta) {
	const int32_t v = position;
	if (delta > 0) {
		if (v <= 0) return false;
		position = v - 1;
		return true;
	}
	if (delta == 0 || v >= limit) return false;
	position = v + 1;
	return true;
}

void reset_row_scrolls(MilitaryAdvisor* self) {
	MilitaryAdvisor* screen = self;
	for (uint32_t list = 0; list < 4; ++list)
		for (uint32_t k = 0; k < 6; ++k) screen->row_columns[list][k] = 0;
}

} // namespace

void military_advisor_wheel(MilitaryAdvisor* self, int32_t delta, int32_t x, int32_t y) {
	engine::tooltip_hide();
	MilitaryAdvisor* screen = self;
	const bool shift = platform::input::is_key_down(platform::input::Key::shift);
	const auto shown = [&](uint32_t bar) { return civ3::engine::window_shown(civ3::cast<Window*>(screen->page_bars[static_cast<int32_t>(bar)])) != 0; };
	const auto refresh = [&] { civ3::cast<::civ3::Window*>(self)->refresh(); };
	const bool left = x < 0x200;
	// Without shift, the list's page, where its bars show it has one.
	if (!shift) {
		const bool paged = left ? shown(0) || shown(2) : shown(1) || shown(3);
		if (paged) {
			if (!left && self->shown_player == -1) return;
			const bool cities = (left ? self->our_cities : self->shown_cities) != 0;
			const uint32_t side = left ? 0 : 1;
			int32_t& page = (cities ? screen->first_city_row : screen->first_type_row)[static_cast<int32_t>(side)];
			if (wheel_value(page, screen->panel_row_limits[static_cast<int32_t>(side + (cities ? 0u : 2u))], delta <= 0 ? -1 : 1)) {
				reset_row_scrolls(self);
				refresh();
			}
			return;
		}
	}
	if (!left && self->shown_player == -1) return;
	// Else the row under the pointer's scroll, among all eight rectangles.
	const uint32_t side = left ? 0 : 1;
	auto& hit_rows = left ? screen->our_hit_rows : screen->shown_hit_rows;
	auto& name_rows = left ? screen->our_city_names : screen->shown_city_names;
	for (uint32_t k = 0; k < 8; ++k) {
		// The wheel also tests the first two adjacent name rectangles.
		UiRect* rect = k < 6 ? &hit_rows[k] : &name_rows[static_cast<int32_t>(k - 6)];
		if (x < rect->left || x > rect->right || y > rect->bottom || y < rect->top) continue;
		const bool cities = (left ? screen->our_cities : screen->shown_cities) != 0;
		const uint32_t column = 6 * (side + (cities ? 0 : 2)) + k;
		int32_t& position = column < 24 ? screen->row_columns[static_cast<int32_t>(column / 6)][column % 6]
		                                             : screen->panel_columns[static_cast<int32_t>(column - 24)];
		const uint32_t range = 6 * side + k;
		int32_t& limit = range < 12 ? screen->row_ranges[static_cast<int32_t>(range / 6)][range % 6]
		                                        : screen->capture_ranges[static_cast<int32_t>(range - 12)];
		if (wheel_value(position, limit, delta)) refresh();
	}
	// Or a bottom panel's.
	const bool in_y = y <= 0x2bc && y >= 0x28a;
	const int32_t first = left ? 0x86 : 0x24c, middle = left ? 0x13e : 0x304, end = left ? 0x1e6 : 0x3ac;
	const uint32_t panel = 2 * side;
	if (x >= first && x <= middle && in_y) {
		if (wheel_value(screen->panel_columns[static_cast<int32_t>(panel)], screen->capture_ranges[static_cast<int32_t>(panel)], delta)) refresh();
	} else if (x >= middle && x <= end && in_y) {
		if (wheel_value(screen->panel_columns[static_cast<int32_t>(panel + 1)], screen->capture_ranges[static_cast<int32_t>(panel + 1)], delta)) refresh();
	}
}

void military_advisor_mouse_move(Advisor* self, int32_t x, int32_t y) {
	// What the region and the hit test leave, where the original's frame has
	// them.

	civ3::storage_t<Unit*> unit_at_storage{};
	auto&& unit_at = civ3::local_view<Unit*>(unit_at_storage);
	civ3::storage_t<City*> city_at_storage{};
	auto&& city_at = civ3::local_view<City*>(city_at_storage);
	civ3::storage_t<uint32_t> region_at_storage{};
	const Local<uint32_t> region_at = civ3::local_view<uint32_t>(region_at_storage);
	MilitaryAdvisor* advisor = civ3::cast<MilitaryAdvisor*>(self);
	int32_t &pointed = advisor->pointed_tab, &lit = advisor->highlighted_tab;
	int32_t& area = self->mouse_away;
	const auto refresh = [&] { civ3::cast<::civ3::Window*>(self)->refresh(); };
	const auto sound = [&](gaddr<const char> name) {
		if (civ3::engine::feedback_on()) civ3::engine::feedback_play(name);
	};
	const auto pointer_cursor = [&] {
		if ((the_game().preferences & 0x80000) && !civ3::cast<MilitaryAdvisor*>(self)->map_cursor) {
			civ3::engine::window_set_cursor_image(civ3::cast<civ3::Window*>(self), civ3::cast<Sprite*>(the_city_cursor()), city_cursor_x(), city_cursor_y());
			civ3::cast<MilitaryAdvisor*>(self)->map_cursor = 1;
		}
	};
	const auto tab = [&](uint8_t& chooser, bool when, int32_t which) {
		if ((chooser != 0) != when) return;
		pointed = which;
		area = -1;
		if (lit != which) {
			lit = which;
			refresh();
		}
	};
	civ3::ui::advisor_mouse_move(self, x, y);
	pointed = -1;
	// The original leaves the unit and the city at 0 before its calls.
	unit_at = nullptr;
	city_at = nullptr;
	const bool hit = civ3::ui::region_map_at(&civ3::cast<MilitaryAdvisor*>(self)->hit_regions, x, y, region_at.ptr(), gaddr<uint32_t>(nullptr)) != -1;
	// The original reads its local even where the map found no region and
	// left it unset; use -1 instead.
	const int32_t region = hit ? static_cast<int32_t>(region_at.get()) : -1;
	if (hit) {
		switch (static_cast<uint32_t>(region)) {
		case 0: tab(advisor->our_cities, false, 0); break;
		case 1: tab(advisor->our_cities, true, 1); break;
		case 2: tab(advisor->shown_cities, false, 2); break;
		case 3: tab(advisor->shown_cities, true, 3); break;
		case 4: {
			const bool was = civ3::cast<MilitaryAdvisor*>(self)->chooser_highlighted == 1;
			civ3::cast<MilitaryAdvisor*>(self)->chooser_pointed_at = 1;
			area = -1;
			if (was) return;
			civ3::cast<MilitaryAdvisor*>(self)->chooser_highlighted = 1;
			refresh();
			if (civ3::cast<MilitaryAdvisor*>(self)->chooser_pointed_at) sound(::civ3::source_literals::str_mouseoverleft.ptr());
			return;
		}
		case 6:
			pointer_cursor();
			if (area == 1) return;
			area = 1;
			sound(::civ3::source_literals::str_mouseoverleftright.ptr());
			return;
		case 7:
			pointer_cursor();
			if (area == 2) return;
			area = 2;
			sound(::civ3::source_literals::str_mouseoverleft.ptr());
			return;
		default: break;
		}
	}
	if (pointed != lit) {
		lit = pointed;
		refresh();
		if (pointed != -1) sound(::civ3::source_literals::str_mouseoverleft.ptr());
	}
	const bool over = civ3::cast<MilitaryAdvisor*>(self)->chooser_highlighted != 0;
	civ3::cast<MilitaryAdvisor*>(self)->chooser_pointed_at = 0;
	if (over) {
		civ3::cast<MilitaryAdvisor*>(self)->chooser_highlighted = 0;
		refresh();
		if (civ3::cast<MilitaryAdvisor*>(self)->chooser_pointed_at) sound(::civ3::source_literals::str_mouseoverleft.ptr());
	}
	if (region != 6 && region != 7 && civ3::cast<MilitaryAdvisor*>(self)->map_cursor) {
		civ3::engine::window_set_cursor(civ3::cast<civ3::Window*>(self), 0x7f00);
		civ3::cast<MilitaryAdvisor*>(self)->map_cursor = 0;
	}
	civ3::ui::military_advisor_hit(civ3::cast<MilitaryAdvisor*>(self), x, y, &unit_at, &city_at);
	Unit* unit = &*unit_at;
	City* city = &*city_at;
	if (civ3::cast<MilitaryAdvisor*>(self)->hovered_unit != unit || civ3::cast<MilitaryAdvisor*>(self)->hovered_city != city) {
		const int32_t who = unit ? unit->owner : city ? static_cast<int32_t>(city->owner) : -1;
		if (unit || city) {
			sound(who == civ3::screen_player() ? ::civ3::source_literals::str_mouseoverleftright.ptr() : ::civ3::source_literals::str_mouseoverright.ptr());
			area = -1;
		}
		civ3::cast<MilitaryAdvisor*>(self)->hovered_unit = unit;
		civ3::cast<MilitaryAdvisor*>(self)->hovered_city = city;
		refresh();
	}
	civ3::ui::advisors_hover_tabs(&the_advisors(), x, y);
}

void military_advisor_choose_player(MilitaryAdvisor* self) {
	// The menu, where the original's frame has it.
	ContextMenu menu_storage{};
	ContextMenu* menu = civ3::local_view<ContextMenu>(menu_storage);
	const int32_t saved = self->unknown_28d38;
	const int32_t across = (civ3::the_scenario().screen_width - 0x400) / 2, down = (civ3::the_scenario().screen_height - 0x300) / 2;
	civ3::ui::context_menu_construct(menu);
	self->unknown_28d38 = 4;
	civ3::cast<::civ3::Window*>(self)->refresh();
	civ3::ui::context_menu_create(menu, nullptr);
	int32_t count = 0;
	for (int32_t p = 1; p < 32; ++p) {
		if (!(the_game().player_bits & (1u << (player(p)->id & 31))) || p == civ3::screen_player()) continue;
		if (!(player(civ3::screen_player())->contact[p] & 1)) {
			if (civ3::net::is_multiplayer()) continue;
			Game* game = &the_game();
			if (civ3::net::is_multiplayer()) game->debug_bits &= ~0x0cu;
			if ((game->debug_bits & 4) != 4) continue;
		}
		text_clear();
		text_add(self->labels()[2].ptr());
		text_add(::civ3::source_literals::str_space.ptr());
		text_add(::civ3::source_literals::str_colon_short.ptr());
		text_add(::civ3::source_literals::str_space.ptr());
		text_add(civ3::players::civ_formal_name(player(p)));
		civ3::ui::context_menu_add_item(menu, p, civ3::temp_str().ptr().as<int8_t>(), false, nullptr);
		++count;
	}
	if (count) {
		civ3::ui::context_menu_open(menu, static_cast<int32_t>(static_cast<uint32_t>(self->chooser_box.right) + static_cast<uint32_t>(across)), static_cast<int32_t>(static_cast<uint32_t>(self->chooser_box.top) + static_cast<uint32_t>(down)), 0);
		if (chosen_value(menu) >= 0) self->shown_player = chosen_value(menu);
	}
	self->unknown_28d38 = saved;
	civ3::ui::context_menu_destruct(menu);
}

void military_advisor_unit_menu(MilitaryAdvisor* self, int32_t x, int32_t y, Unit* unit) {
	civ3::storage_t<uint8_t> allocator_storage{};
	// The menu, its place and a row with its allocator's byte, where the
	// original's frame has them.

	const auto allocator = civ3::local_view<uint8_t>(allocator_storage);
	UnitRow row_storage{};
	UnitRow* row = civ3::local_view<UnitRow>(row_storage);
	civ3::storage_t<int32_t> at_x_storage{};
	civ3::storage_t<int32_t> at_y_storage{};
	const auto at_y = civ3::local_view<int32_t>(at_y_storage), at_x = civ3::local_view<int32_t>(at_x_storage);
	ContextMenu menu_storage{};
	ContextMenu* menu = civ3::local_view<ContextMenu>(menu_storage);
	at_y.set(y);
	at_x.set(x);
	civ3::ui::context_menu_construct(menu);
	civ3::ui::context_menu_create(menu, nullptr);
	if (unit) {
		Unit* u = unit;
		const auto can = [&](uint32_t command) { return static_cast<uint8_t>(civ3::units::can_perform_command(unit, command)) != 0; };
		biq::UnitType* type = &the_scenario().unit_types[u->type];
		const gaddr<char> type_name = type->name.ptr();
		if (u->owner == civ3::screen_player() && !civ3::units::containing_army(unit)) {
			text_clear();
			text_add(civ3::engine::text_buffer_check_ptr(&civ3::the_text_buffer(), text_labels()[u->state == 1 ? 0x100 : 0xff]));
			text_add(::civ3::source_literals::str_space.ptr());
			text_add(u->name[0] ? u->name.ptr() : type_name);
			text_add(::civ3::source_literals::str_space.ptr());
			text_add(::civ3::source_literals::str_space.ptr());
			text_add_number(civ3::units::attack_strength(unit));
			if (type->bombard_strength > 0) {
				text_add(::civ3::source_literals::str_open_paren.ptr());
				text_add_number(type->bombard_strength);
				text_add(::civ3::source_literals::str_close_paren.ptr());
			}
			text_add(::civ3::source_literals::str_dot.ptr());
			text_add_number(civ3::units::defence_strength(unit));
			text_add(::civ3::source_literals::str_dot.ptr());
			const int32_t rate = the_scenario().rules.road_movement_rate, used = u->moves_used;
			const int32_t max = civ3::units::max_move_points(unit);
			const int32_t left = civ3::clamp_int(max - used, 0, 0x270f);
			if (rate == 0) divide_error("military_advisor_unit_menu");
			text_add_number((left + rate - 1) / rate);
			text_add(::civ3::source_literals::str_slash.ptr());
			const int32_t rate2 = the_scenario().rules.road_movement_rate;
			const int32_t most = civ3::units::max_move_points(unit);
			if (rate2 == 0) divide_error("military_advisor_unit_menu");
			text_add_number(most / rate2);
			civ3::ui::context_menu_add_item(menu, 0, civ3::temp_str().ptr().as<int8_t>(), false, nullptr);
			if (can(8)) civ3::ui::context_menu_add_item(menu, 2, self->labels()[15].ptr().as<int8_t>(), false, nullptr);
			if (u->state != 1 && can(4)) civ3::ui::context_menu_add_item(menu, 1, self->labels()[16].ptr().as<int8_t>(), false, nullptr);
			if (can(0x10000100)) {
				text_clear();
				text_add(self->labels()[17].ptr());
				text_add(::civ3::source_literals::str_space.ptr());
				const uint32_t upgrade = static_cast<uint32_t>(civ3::units::upgrade_type(unit));
				text_add(civ3::the_scenario().unit_types[upgrade].name.ptr());
				text_add(::civ3::source_literals::str_space.ptr());
				text_add(self->labels()[18].ptr());
				text_add_number(civ3::units::upgrade_cost(unit));
				text_add(::civ3::source_literals::str_space.ptr());
				text_add(self->labels()[19].ptr());
				text_add(self->labels()[20].ptr());
				civ3::ui::context_menu_add_item(menu, 3, civ3::temp_str().ptr().as<int8_t>(), false, nullptr);
			}
		}
		text_clear();
		text_add(self->labels()[31].ptr());
		text_add(::civ3::source_literals::str_space.ptr());
		text_add(civ3::the_scenario().unit_types[u->type].name.ptr());
		civ3::ui::context_menu_add_item(menu, 8, civ3::temp_str().ptr().as<int8_t>(), false, nullptr);
	}
	civ3::engine::window_to_screen(civ3::cast<Window*>(self), at_x.ptr(), at_y.ptr());
	civ3::ui::context_menu_open(menu, at_x.get(), at_y.get(), 0);
	const auto reset_lists = [&](bool upgraded, bool clear_second, bool refresh) {
		self->leader_count = 0;
		self->first_leader = nullptr;
		const gaddr<uint8_t> with = upgraded ? allocator.ptr() : gaddr<uint8_t>(nullptr);
		reset_table(&self->our_rows, row, false, with);
		reset_table(&self->shown_rows, row, clear_second, with);
		if (refresh) civ3::cast<Window*>(self)->refresh();
	};
	const int32_t chosen = civ3::ui::context_menu_chosen(menu);
	const int32_t action = chosen >= 0 && chosen < 0x100 ? menu->items[chosen].id : -1;
	const auto mp = [&] { return static_cast<uint8_t>(civ3::net::is_multiplayer()) != 0; };
	const auto send = [&](uint32_t command) {
		net::send_unit_command(&the_mp_object(), static_cast<uint32_t>(unit->id), command);
	};
	switch (action) {
	case 0:
		close_advisors();
		if (mp()) {
			net::unit_wake(&the_mp_object(), unit);
		} else {
			civ3::units::select(unit);
			center_on(unit);
		}
		break;
	case 1:
		if (mp()) {
			send(4);
		} else {
			civ3::units::set_state(unit, 1);
			civ3::cast<Window*>(self)->refresh();
		}
		break;
	case 2:
		if (!civ3::ui::main_screen_confirm_disband(&civ3::the_main_screen(), unit)) break;
		if (mp()) {
			send(8);
			reset_lists(false, false, false);
		} else {
			civ3::units::disband(unit);
			reset_lists(false, true, true);
		}
		break;
	case 3:
		if (mp()) {
			send(0x10000100);
			reset_lists(true, false, false);
		} else {
			civ3::units::upgrade(unit, false);
			reset_lists(true, false, true);
		}
		break;
	case 8:
		if (civ3::units::has_ability(unit, 0x13)) {
			civ3::ui::civilopedia_open(&the_civilopedia(), ::source_literals::str_gcon_leaders.ptr(), 1);
		} else {
			const uint32_t link = static_cast<uint32_t>(civ3::ui::civilopedia_link(&the_civilopedia(), unit->type, 9));
			civ3::ui::civilopedia_show_entry(&the_civilopedia(), static_cast<int32_t>(link), 1);
		}
		break;
	default: break;
	}
	civ3::ui::context_menu_destruct(menu);
}

void military_advisor_right_click(MilitaryAdvisor* self, int32_t x, int32_t y) {
	civ3::storage_t<uint32_t> region_at_storage = static_cast<uint32_t>(y);
	// The hit's unit and city, where the original's frame has them, and the
	// region in `y`'s slot, which it pops.

	civ3::storage_t<Unit*> unit_at_storage{};
	auto&& unit_at = civ3::local_view<Unit*>(unit_at_storage);
	civ3::storage_t<City*> city_at_storage{};
	auto&& city_at = civ3::local_view<City*>(city_at_storage);
	const Local<uint32_t> region_at = civ3::local_view<uint32_t>(region_at_storage);
	unit_at = nullptr;
	city_at = nullptr;
	civ3::ui::military_advisor_hit(civ3::cast<MilitaryAdvisor*>(self), x, y, &unit_at, &city_at);
	if (civ3::ui::region_map_at(&self->hit_regions, x, y, region_at.ptr(), gaddr<uint32_t>(nullptr)) != -1) {
		const int32_t region = region_at.get();
		if (region == 6) {
			const uint32_t link = static_cast<uint32_t>(civ3::ui::civilopedia_link(&the_civilopedia(), player(civ3::screen_player())->government, 4));
			civ3::ui::civilopedia_show_entry(&the_civilopedia(), static_cast<int32_t>(link), 1);
		} else if (region == 7 && !unit_at) {
			civ3::ui::civilopedia_open(&the_civilopedia(), ::source_literals::str_gcon_leaders.ptr(), 1);
		}
	}
	if (Unit* unit = &*unit_at) {
		military_advisor_unit_menu(self, x, y, unit);
	} else if (City* city = &*city_at; city && city->owner == civ3::screen_player()) {
		civ3::ui::main_screen_production_menu(&civ3::the_main_screen(), city, x, y);
	}
}

void military_advisor_left_click(MilitaryAdvisor* self, int32_t x, int32_t y) {
	civ3::storage_t<uint32_t> region_at_storage = static_cast<uint32_t>(y);
	// The hit's unit and city and the region, as in the right click.

	civ3::storage_t<Unit*> unit_at_storage{};
	auto&& unit_at = civ3::local_view<Unit*>(unit_at_storage);
	civ3::storage_t<City*> city_at_storage{};
	auto&& city_at = civ3::local_view<City*>(city_at_storage);
	const Local<uint32_t> region_at = civ3::local_view<uint32_t>(region_at_storage);
	unit_at = nullptr;
	city_at = nullptr;
	civ3::ui::advisor_click(civ3::cast<civ3::Advisor*>(self), x, y);
	const auto refresh = [&] { civ3::cast<::civ3::Window*>(self)->refresh(); };
	UiRect* panel = &self->leaders_panel;
	// The leaders' panel: the map centred on each of the player's leaders.
	if (x >= panel->left && x <= panel->right && y <= panel->bottom && y >= panel->top) {
		IdList* units = &the_unit_list();
		for (int32_t id = 0; id <= units->last; ++id) {
			Unit* u = civ3::cast<Unit*>(units->object(id));
			if (!u || !static_cast<uint8_t>(civ3::units::is_leader(u)) || u->owner != civ3::screen_player()) continue;
			close_advisors();
			center_on(u);
		}
		return;
	}
	const auto tab_sound = [&] {
		civ3::game::play_sound_effect(0x1a);
		hide_list_bars(self);
		refresh();
	};
	const auto reset_lists = [&] {
		self->leader_count = 0;
		self->first_leader = nullptr;
		civ3::ui::unit_rows_reset(&self->our_rows);
		civ3::ui::unit_rows_reset(&self->shown_rows);
	};
	if (civ3::ui::region_map_at(&self->hit_regions, x, y, region_at.ptr(), gaddr<uint32_t>(nullptr)) != -1) {
		switch (static_cast<uint32_t>(region_at.get())) {
		case 0:
			if (self->our_cities) return;
			self->our_cities = 1;
			tab_sound();
			return;
		case 1:
			if (!self->our_cities) return;
			self->our_cities = 0;
			reset_lists();
			tab_sound();
			return;
		case 2:
			if (self->shown_cities) return;
			self->shown_cities = 1;
			reset_lists();
			tab_sound();
			return;
		case 3:
			if (!self->shown_cities) return;
			self->shown_cities = 0;
			tab_sound();
			return;
		case 4:
			military_advisor_choose_player(self);
			self->first_city_row[1] = 0;
			self->first_type_row[1] = 0;
			for (uint32_t k = 0; k < 6; ++k) {
				self->row_bars[1][k].form.window.close();
				self->row_columns[1][k] = 0;
				self->row_columns[3][k] = 0;
			}
			hide_list_bars(self);
			refresh();
			return;
		default: return;
		}
	}
	civ3::ui::military_advisor_hit(civ3::cast<MilitaryAdvisor*>(self), x, y, &unit_at, &city_at);
	Unit* unit = &*unit_at;
	if (unit) {
		const int32_t owner = unit->owner;
		if (owner == civ3::screen_player() || debug_bit(8) || (player(civ3::screen_player())->contact[owner] & Player::military_map)) {
			close_advisors();
			center_on(unit_at);
			return;
		}
	}
	if (City* city = &*city_at; city && city->owner == civ3::screen_player()) {
		civ3::cast<Window*>(self)->close();
		civ3::cities::zoom_to(&*city_at, 0x72);
	}
}

void military_advisor_reset(MilitaryAdvisor* self) {
	MilitaryAdvisor* screen = self;
	Advisor* base = civ3::cast<Advisor*>(self);
	screen->leader_count = 0;
	screen->first_leader = nullptr;
	unit_rows_reset(&screen->our_rows);
	unit_rows_reset(&screen->shown_rows);
	screen->unknown_34b0 = 0;
	screen->map_cursor = 0;
	screen->closing = 0;
	base->said_at = 0;
	base->faded_at = 0;
	base->fade = 0;
	base->fading = 0;
	screen->sounded_unit = 0;
	screen->sounded_city = 0;
	screen->pointed_tab = -1;
	screen->highlighted_tab = -1;
	base->mouse_away = -1;
	screen->screen_left = (the_scenario().screen_width - 0x400) / 2;
	for (uint32_t k = 0; k < 4; ++k) screen->panel_row_limits[k] = 0;
	for (uint32_t k = 0; k < 4; ++k) screen->capture_ranges[k] = 0;
	screen->screen_top = (the_scenario().screen_height - 0x300) / 2;
	scroll_bar_defaults_small();
	for (uint32_t k = 0; k < 6; ++k) {
		screen->row_ranges[0][k] = 0;
		screen->row_ranges[1][k] = 0;
	}
	screen->caption_font = get_font(0xa);
	const auto set_rect = [](UiRect* rect, int32_t l, int32_t t, int32_t r, int32_t b) {
		rect->left = l;
		rect->top = t;
		rect->right = r;
		rect->bottom = b;
	};
	set_rect(&screen->leader_controls[0], 0x184, 0x5c, 0x21a, 0x8a);
	set_rect(&screen->leader_controls[1], 0x184, 0x8e, 0x21a, 0xbc);
	set_rect(&screen->leader_controls[2], 0x224, 0x6e, 0x320, 0xd0);
	set_rect(&screen->our_heading, 0x4f, 0xf9, 0x211, 0x121);
	set_rect(&screen->shown_heading, 0x230, 0xf9, 0x3bb, 0x121);
	set_rect(&screen->tabs[0], 0x9d, 0x141, 0xb5, 0x14d);
	set_rect(&screen->tabs[1], 0xc2, 0x141, 0xda, 0x14d);
	set_rect(&screen->tabs[2], 0x25a, 0x141, 0x272, 0x14d);
	set_rect(&screen->tabs[3], 0x27f, 0x141, 0x297, 0x14d);
	set_rect(&screen->unknown_10008, 0x29a, 0, 0x42a, 0x7d);
	set_rect(&screen->leaders_panel, 0x26e, 0x90, 0x322, 0xc5);
	set_rect(&screen->leader_controls[3], 0x238, 0x104, 0x244, 0x11c);
	set_rect(&screen->chooser_box, 0x24c, 0x104, 0x260, 0x118);
	set_rect(&screen->capture_panels[0], 0x9c, 0x2a9, 0x136, 0x2c9);
	set_rect(&screen->capture_panels[1], 0x154, 0x2a9, 0x1ac, 0x2c9);
	set_rect(&screen->capture_panels[2], 0x262, 0x2a9, 0x2fc, 0x2c9);
	set_rect(&screen->capture_panels[3], 0x31a, 0x2a9, 0x372, 0x2c9);
	UiRect* const regions[] = {&screen->tabs[0], &screen->tabs[1], &screen->tabs[2], &screen->tabs[3],
	                           &screen->shown_heading, &screen->leader_controls[0], &screen->leader_controls[1],
	                           &screen->leader_controls[2]};
	for (uint32_t k = 0; k < 8; ++k) {
		UiRect* rect = regions[k];
		region_map_add(&screen->hit_regions, static_cast<int32_t>(k), 0, rect->left, rect->top, rect->right - rect->left, rect->bottom - rect->top, gaddr<const char>(nullptr));
	}
	for (uint32_t k = 0; k < 6; ++k) {
		const int32_t top = 0x165 + 0x2d * static_cast<int32_t>(k), bottom = top + 0x2d;
		set_rect(&screen->our_hit_rows[k], 0x67, top, 0x211, bottom);
		set_rect(&screen->our_city_names[k], 0x67, top, 0xb7, bottom);
		set_rect(&screen->our_unit_rows[k], 0xb7, top, 0x211, bottom);
		set_rect(&screen->shown_hit_rows[k], 0x225, top, 0x3b0, bottom);
		set_rect(&screen->shown_city_names[k], 0x22c, top, 0x27c, bottom);
		set_rect(&screen->shown_unit_rows[k], 0x27c, top, 0x3b0, bottom);
	}
	reset_row_scrolls(self);
	screen->shown_player = -1;
	screen->hovered_unit = 0;
	screen->hovered_city = 0;
	military_advisor_lay_out_rows(self);
	for (uint32_t k = 0; k < 2; ++k) screen->first_type_row[k] = 0;
	for (uint32_t k = 0; k < 2; ++k) screen->type_row_count[k] = 0;
	for (uint32_t k = 0; k < 2; ++k) screen->first_city_row[k] = 0;
	for (uint32_t k = 0; k < 2; ++k) screen->city_row_count[k] = 0;
	for (uint32_t k = 0; k < 4; ++k) screen->panel_columns[k] = 0;
	screen->our_cities = 1;
	screen->shown_cities = 0;
	screen->map_view = &the_advisor_map_view();
	screen->chooser_pointed_at = 0;
	screen->chooser_highlighted = 0;
	const auto make_bar = [&](ScrollBar* bar, int32_t x, int32_t y, int32_t w, int32_t h, int32_t id) {
		scroll_bar_create(bar, x, y, w, h, civ3::cast<Window*>(self), id, 0);
	};
	for (uint32_t k = 0; k < 6; ++k) {
		const int32_t x = screen->our_type_scrolls[k][0];
		ScrollBar* bar = &screen->row_bars[0][k];
		make_bar(bar, x, screen->our_type_scrolls[k][1] - 2,
		         screen->our_city_scrolls[k][0] - x, 0xa, static_cast<int32_t>(k + 4));
		bar->colors[1] = &art_assets::list_bar_sprite();
		civ3::cast<Window*>(bar)->close();
		const int32_t other_x = screen->shown_type_scrolls[k][0];
		ScrollBar* other = &screen->row_bars[1][k];
		make_bar(other, other_x, screen->shown_type_scrolls[k][1] - 2,
		         screen->shown_city_scrolls[k][0] - other_x - 8, 0xa, static_cast<int32_t>(k + 0xc));
		other->colors[1] = &art_assets::list_bar_sprite();
		civ3::cast<Window*>(other)->close();
	}
	for (uint32_t k = 0; k < 4; ++k) {
		UiRect* box = k % 2 ? &screen->right_list_edge : &screen->left_list_edge;
		make_bar(&screen->page_bars[k], box->left, box->top, 0xa, 0x11e, static_cast<int32_t>(k));
	}
	constexpr int32_t capture_x[] = {0x94, 0x14c, 0x25a, 0x312};
	constexpr int32_t capture_width[] = {0x9e, 0x8c, 0x9e, 0x8c};
	for (uint32_t k = 0; k < 4; ++k) {
		ScrollBar* bar = &screen->capture_bars[k];
		make_bar(bar, capture_x[k], 0x2da, capture_width[k], 0xa, static_cast<int32_t>(k + 0x14));
		bar->colors[1] = &art_assets::list_bar_sprite();
	}
	Button* button = &screen->close_button;
	button_create(button, nullptr, 0x17, 0x3b8, 0x2ce, 0x48, 0x30, self, 0u);
	for (uint32_t k = 0; k < 3; ++k) button->images[k] = &advisor_close_sprites()[k];
	text_clear();
	text_add(civ3::engine::text_buffer_check_ptr(&civ3::the_text_buffer(), civ3::text_labels()[0x6f0 / sizeof(uint32_t)]));
	civ3::ui::button_set_tooltip(button, civ3::temp_str().ptr());
	civ3::cast<Window*>(button)->close();
}

} // namespace civ3::ui

