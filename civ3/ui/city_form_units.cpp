// The city screen's clicks (civ3/include/civ3/ui/city_form.h): the press
// on a tile of the city's or a citizen, the right click's Civilopedia
// topics, the commands on the units in the city (wake, fortify, disband,
// upgrade), an improvement's popup and its sale, the production button's
// right click, and the network's messages they send.

#include "platform/guest_rect.h"
#include "civ3/net/layer.h"
#include "civ3/crt/format.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/labels.h"
#include "civ3/game/map.h"
#include "civ3/game/unit.h"
#include "civ3/net/senders.h"
#include "civ3/guest/override.h"
#include "civ3/ui/city_draw.h"
#include "civ3/ui/city_citizens.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/civilopedia_entry.h"
#include "civ3/ui/context_menu.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/regions.h"

#include <cstring>

CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(tooltip_hide);
CIV3_HAND_WRITTEN(window_to_screen);
CIV3_HAND_WRITTEN(window_from_pointer);
CIV3_HAND_WRITTEN(main_screen_tile_from_point);
CIV3_HAND_WRITTEN(map_neighbor_index);
CIV3_HAND_WRITTEN(play_sound_effect);
CIV3_HAND_WRITTEN(unit_upgrade_type);
CIV3_HAND_WRITTEN(unit_select);
CIV3_HAND_WRITTEN(main_screen_confirm_disband);
CIV3_HAND_WRITTEN(main_screen_confirm_upgrade);
CIV3_HAND_WRITTEN(city_has_unprotected_improvement);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(civilopedia_find_key);
CIV3_HAND_WRITTEN(city_improvement_gold);
CIV3_HAND_WRITTEN(city_improvement_shields);
CIV3_HAND_WRITTEN(text_param_int);
CIV3_HAND_WRITTEN(building_civilopedia_kind);
CIV3_HAND_WRITTEN(button_show_tip_now);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t s32(uint32_t v) { return static_cast<int32_t>(v); }
bool yes(uint32_t al) { return static_cast<uint8_t>(al) != 0; }

bool multiplayer(rc::Cpu& c, uint32_t depth = 0) { return yes(call_at(c, depth, civ3_is_multiplayer)); }

// The player's city, or another's for anyone outside a network game with
// the debug bits' 4, which a network game clears.
bool controls(rc::Cpu& c, City city) {
	if (city.owner() == rc::rd32(c.mem, globals::screen_player)) return true;
	if (multiplayer(c)) return false;
	Game game = the_game(c);
	if (multiplayer(c)) game.debug_bits() &= ~0x0cu;
	return (game.debug_bits() & 4) == 4;
}

Form list_form(TaggedListBox list) { return list.box().window(); }

void open_pedia(rc::Cpu& c, uint32_t depth, uint32_t key) {
	call_at(c, depth, civ3_tooltip_hide);
	direct_at<civilopedia_open>(c, depth, Civilopedia(c, globals::civilopedia), key, uint8_t{1});
}

template <size_t N> bool in_rect(rc::Cpu& c, uint32_t depth, Array<Field<int32_t>, N> rect, int32_t x, int32_t y) {
	static_assert(N == 4);
	return civ3::platform_at<platform::rect::contains>(c, depth, rect.addr, u32(x), u32(y)) != 0;
}
bool in_rect(rc::Cpu& c, uint32_t depth, UiRect rect, int32_t x, int32_t y) {
	return civ3::platform_at<platform::rect::contains>(c, depth, rect.addr, u32(x), u32(y)) != 0;
}

// The network message `M` made in the original's frame and sent, with the
// fields `fill` writes past its head, where the connection is up: its kind
// is none of the few that go out in any state of it.
template <class M, class F> void send(rc::Cpu& c, MpObject self, F fill) {
	constexpr uint32_t size = sizeof(typename M::Layout), depth = size;
	const M message(c, c.esp - size);
	direct_at<net::message_make>(c, depth, net::MessageHead(c, message.addr), M::kind, size, 0u, int32_t{net::to_all});
	fill(message);
	if (self.started()) direct_at<civ3::net::message_send>(c, depth, static_cast<int32_t>(0), civ3::net::MessageHead(c, message.addr), static_cast<uint32_t>(8));
}

// The commands of the units' menu, as unit_can_perform_command and
// main_screen_issue_command take them (UnitType::Actions' word in the top
// 4 bits, the action's bit below): fortify and disband, of the orders, and
// upgrade, of the special actions.
constexpr uint32_t fortify_command = 4, disband_command = 8, upgrade_command = 0x10000100;
// The ids of the units' menu's items (MenuItem::id), and of its separator.
enum UnitItem : int32_t { wake = 0, fortify = 1, disband = 2, upgrade = 3 };
constexpr int32_t separator = 0x270f;
// The ids of the improvement's menu's items: its sale and its Civilopedia
// entries, the improvement's, its happy faces', its culture's and its
// maintenance's.
enum ImprovementItem : int32_t {
	sell = 0,
	improvement_entry = 1,
	happy_faces_entry = 2,
	culture_entry = 3,
	maintenance_entry = 4,
};

} // namespace

void mp_send_work_tile(rc::Cpu& c, MpObject self, uint32_t city, int32_t index) {
	const City cy(c, city);
	const int32_t id = cy.id();
	const uint32_t owner = cy.owner();
	send<MpWorkTile>(c, self, [&](MpWorkTile m) {
		m.owner() = owner;
		m.index() = index;
		m.city() = id;
	});
}

void mp_send_sell_improvement(rc::Cpu& c, MpObject self, int32_t city, int32_t building, uint32_t flag) {
	send<MpSellImprovement>(c, self, [&](MpSellImprovement m) {
		m.city() = city;
		m.building() = building;
		m.flag() = static_cast<uint8_t>(flag);
	});
}

void mp_send_clear_queue(rc::Cpu& c, MpObject self, int32_t city) {
	send<MpClearQueue>(c, self, [&](MpClearQueue m) { m.city() = city; });
}

bool city_form_click_tile(rc::Cpu& c, CityForm self, int32_t x, int32_t y) {
	// The tile under the mouse, locals whose addresses the original passes
	// on.
	constexpr uint32_t depth = 0x10;
	const uint32_t tile_x = c.esp - 8, tile_y = c.esp - 4;
	const auto city = [&] { return City(c, self.city()); };
	// The player's city, or another's with the debug bits' 8; a network
	// game clears the bits' 4 and 8 first.
	if (city().owner() != rc::rd32(c.mem, globals::screen_player)) {
		Game game = the_game(c);
		if (multiplayer(c, depth)) game.debug_bits() &= ~0x0cu;
		if ((game.debug_bits() & 8) != 8) return false;
	}
	if (method_at(c, depth, civ3_main_screen_tile_from_point, globals::main_screen,
	              {u32(x), u32(y), tile_x, tile_y}))
		return false;
	const Map map = the_map(c);
	const int32_t tx = s32(rc::rd32(c.mem, tile_x)), ty = s32(rc::rd32(c.mem, tile_y));
	if (tx < 0 || tx >= map.width() || ty < 0 || ty >= map.height()) return false;
	const int32_t k = s32(method_at(c, depth, civ3_map_neighbor_index, globals::map,
	                                {u32(int32_t{city().x()}), u32(int32_t{city().y()}), u32(tx), u32(ty), 0x15}));
	if (k >= 0x15 || k < 0) return false;
	if (multiplayer(c, depth)) {
		direct_at<mp_send_work_tile>(c, depth, the_mp_object(c), self.city(), k);
		return true;
	}
	call_at(c, depth, civ3_play_sound_effect, {0xa});
	direct_at<city_toggle_tile>(c, depth, city(), k);
	virtual_at(c, depth, self.addr, Window::refresh_slot);
	return true;
}

void city_form_left_up(rc::Cpu& c, CityForm self, int32_t x, int32_t y) {
	// The pointer's place on the screen, locals whose addresses the
	// original passes on (and whose results it does not read).
	constexpr uint32_t depth = 0x18;
	const uint32_t screen_x = c.esp - 4, screen_y = c.esp - 8;
	if (!controls(c, City(c, self.city()))) return;
	const auto redraw = [&] { virtual_at(c, depth, self.addr, Window::refresh_slot); };
	const auto close_queue = [&] {
		virtual_at(c, depth, list_form(self.queue_list()).addr, Window::close_slot);
		self.queue_shown() = 0;
		redraw();
	};
	virtual_at(c, depth, self.queue_window().addr, Window::close_slot);
	if (self.list_shown()) {
		const TaggedListBox list = self.production_list();
		if (const uint32_t values = list.values()) direct_at<crt::operator_delete>(c, depth, gaddr<void>(values));
		list.values() = 0;
		direct_at<list_box_clear>(c, depth, list.box());
		self.list_shown() = 0;
		if (method_at(c, depth, civ3_window_shown, list_form(self.queue_list()).addr) && self.queue_shown()) close_queue();
	}
	if (self.queue_shown()) close_queue();
	call_at(c, depth, civ3_tooltip_hide);
	rc::wr32(c.mem, screen_x, u32(x));
	rc::wr32(c.mem, screen_y, u32(y));
	method_at(c, depth, civ3_window_to_screen, self.addr, {screen_x, screen_y});
	if (direct_at<city_form_click_tile>(c, depth, self, x, y)) return;
	const civ3::Array<civ3::Field<int32_t>, 4> box = self.citizens_box();
	if (!in_rect(c, depth, box, x, y)) return;
	const int32_t index = direct_at<city_citizen_at>(c, depth, City(c, self.city()), x, y, UiRect(c, box.addr));
	const City city(c, self.city());
	const Citizen citizen(c, city.citizens().object(index));
	if (!citizen) return;
	direct_at<city_cycle_specialist_type>(c, depth, city, x, y, citizen, self.addr);
	direct_at<city_form_citizen_tip>(c, depth, self, x, y, true, true);
}

void city_form_right_click(rc::Cpu& c, CityForm self, int32_t x, int32_t y) {
	// The rectangle of a part of the screen tested and the region's
	// detail, locals whose addresses the original passes on.
	constexpr uint32_t depth = 0x28;
	const UiRect rect(c, c.esp - 0x10);
	const gaddr<uint32_t> detail(c.esp - 0x14);
	const auto city = [&] { return City(c, self.city()); };
	if (!controls(c, city())) return;
	call_at(c, depth, civ3_tooltip_hide);
	// The screen's middle's offset, where its parts are drawn.
	const int32_t left = (Field<int32_t>(c.mem, globals::screen_width) - self.background().width()) / 2;
	const int32_t top = (Field<int32_t>(c.mem, globals::screen_height) - self.background().height()) / 2;
	const int32_t region = direct_at<region_map_at>(c, depth, self.window().regions(), x, y, detail, gaddr<uint32_t>(0));
	const auto pedia = [&](uint32_t key) { open_pedia(c, depth, key); };
	switch (region) {
	case 3:
		if (city().yields()[1]) return pedia(globals::str_gcon_corruption);
		break;
	case 7:
		if (city().yields()[2]) return pedia(globals::str_gcon_corruption);
		break;
	case 8: return pedia(globals::str_gcon_food);
	case 9: return pedia(globals::str_gcon_shields);
	case 10: return pedia(globals::str_gcon_treasury);
	case 11: return pedia(globals::str_gcon_research);
	case 12: return pedia(globals::str_gcon_happy_faces);
	default: break;
	}
	const civ3::Array<civ3::Field<int32_t>, 4> citizens = self.citizens_box();
	if (in_rect(c, depth, citizens, x, y)) {
		const uint32_t index = u32(direct_at<city_citizen_at>(c, depth, City(c, self.city()), x, y, UiRect(c, citizens.addr)));
		direct_at<id_list::object>(c, depth, city().citizens(), s32(index));
		return pedia(globals::str_gcon_moods);
	}
	if (in_rect(c, depth, self.units_box(), x, y)) {
		const int32_t row = direct_at<city_form_unit_row_at>(c, depth, self, x, y);
		if (row >= 0) {
			direct_at<city_form_unit_menu>(c, depth, self, x, y, self.first_unit_row() + row);
			return;
		}
	}
	if (in_rect(c, depth, self.culture_box(), x, y)) pedia(globals::str_gcon_culture);
	const auto box = [&](int32_t l, int32_t t, int32_t r, int32_t b) {
		rect.left() = l;
		rect.top() = t;
		rect.right() = r;
		rect.bottom() = b;
		return in_rect(c, depth, rect, x, y);
	};
	if (box(left, top, left + 0x12e, top + 0x57)) return pedia(globals::str_gcon_resources_strategic);
	if (box(left + 0x9c, top + 0x1fe, left + 0x9c + 0x7d, top + 0x1fe + 0xcc)) {
		if (x > left + 0xd6 && x < left + 0x10e) return pedia(globals::str_gcon_happy_faces);
		return pedia(globals::str_gcon_resources_luxury);
	}
	if (box(self.commerce_box()[0], self.commerce_box()[1], left + 0x300, self.units_box()[1]))
		return pedia(globals::str_gcon_commerce);
	if (box(left + 0x11a, top + 0x1fe, left + 0x38e, top + 0x22c)) return pedia(globals::str_gcon_shields);
	if (box(left + 0x11a, top + 0x22e, left + 0x383, top + 0x25c)) return pedia(globals::str_gcon_food);
	if (box(left + 0x9b, top + 0x2cb, left + 0x118, top + 0x2ff)) return pedia(globals::str_gcon_pollution);
	if (in_rect(c, depth, self.hurry_box(), x, y)) pedia(globals::str_gcon_hurry_production);
}

void city_form_unit_menu(rc::Cpu& c, CityForm self, int32_t x, int32_t y, int32_t row) {
	// The context menu and the slot of the units' walk on the tile, locals
	// whose addresses the original passes on.
	constexpr uint32_t depth = 0x21e0;
	const ContextMenu menu(c, c.esp - 0x21c0);
	const uint32_t slot = c.esp - 0x21cc;
	const auto city = [&] { return City(c, self.city()); };
	direct_at<context_menu_construct>(c, depth, menu);
	direct_at<get_popup_form>(c, depth);
	const int32_t units = direct_at<map::count_units_at>(c, depth, int32_t{city().x()}, int32_t{city().y()}, 0u, -1, -1, -1);
	if (units == 0 || row > units - 1) {
		direct_at<context_menu_destruct>(c, depth, menu);
		return;
	}
	// The unit of the row: the tile's `row`th unit of the list, or where the
	// walk finds none, the slot it ends on taken for one.
	const Map map = the_map(c);
	const int32_t cx = city().x(), cy = city().y();
	Unit unit(c, 0);
	bool found = false;
	if (direct_at<map::in_bounds>(c, depth, map, cx, cy)) {
		const int32_t index = static_cast<int32_t>((u32(map.width() >> 1) * u32(cy) + ((u32(cx) & 0xffff) >> 1)) & 0xffff);
		const Tile tile = direct_at<map::tile>(c, depth, map, index);
		const uint32_t first = virtual_at(c, depth, tile.addr, Tile::get_unit_slot);
		int32_t id = direct_at<tile_units::get>(c, depth, the_tile_units(c), s32(first), gaddr<int32_t>(slot));
		int32_t k = 0;
		while (id != -1) {
			const uint32_t object = the_unit_list(c).object(id);
			if (object) {
				if (k == row) {
					unit = Unit(c, object);
					found = true;
					break;
				}
				++k;
			}
			const TileUnits list = the_tile_units(c);
			const int32_t at = s32(rc::rd32(c.mem, slot));
			if (list.slots() && at >= 0 && at <= list.last()) {
				rc::wr32(c.mem, slot, u32(list.slots()[u32(at)].next()));
				id = list.slots()[u32(at)].unit();
			} else {
				rc::wr32(c.mem, slot, ~0u);
				id = list.no_unit();
			}
		}
	}
	if (!found) unit = Unit(c, rc::rd32(c.mem, slot));
	direct_at<context_menu_create>(c, depth, menu, 0u);
	if (!direct_at<units::containing_army>(c, depth, unit)) {
		bool any = false;
		int32_t items = 0;
		const auto add = [&](int32_t id, uint32_t text) {
			direct_at<context_menu_add_item>(c, depth, menu, id, gaddr<int8_t>(text), false, 0);
		};
		const auto can = [&](uint32_t command) { return direct_at<units::can_perform_command>(c, depth, unit, command); };
		// Woken where it sleeps or fortifies or is not the unit chosen;
		// fortified; disbanded; upgraded, named with its new type.
		if (unit.state() != 0 || rc::rd32(c.mem, globals::current_unit) != unit.addr) {
			add(wake, self.garrison_texts()[1]);
			any = true;
			items = 1;
		}
		if (unit.state() != 1 && can(fortify_command)) {
			add(fortify, self.garrison_texts()[2]);
			any = true;
			++items;
		}
		if (can(disband_command)) {
			add(disband, self.garrison_texts()[3]);
			any = true;
			++items;
		}
		if (can(upgrade_command)) {
			if (any) direct_at<context_menu_add_separator>(c, depth, menu, separator);
			const auto append = [&](uint32_t text) {
				copy_str(c, globals::temp_str + u32(std::strlen(ptr(c, globals::temp_str))), text);
			};
			rc::wr8(c.mem, globals::temp_str, 0);
			append(self.garrison_texts()[4]);
			append(globals::str_space);
			const int32_t type = s32(method_at(c, depth, civ3_unit_upgrade_type, unit.addr));
			append(Ptr<biq::UnitType>(c.mem, globals::scenario_unit_types)[u32(type)].name().addr);
			add(upgrade, globals::temp_str);
			++items;
		}
		if (items) {
			direct_at<context_menu_open>(c, depth, menu, x, y, 0);
			const int32_t chosen = direct_at<context_menu_chosen>(c, depth, menu);
			if (chosen < ContextMenu::capacity && chosen >= 0) {
				const auto issue = [&](uint32_t command) {
					direct_at<main_screen_issue_command>(c, depth, the_main_screen(c), command, unit);
				};
				switch (menu.items()[u32(chosen)].id()) {
				case wake:
					if (multiplayer(c, depth))
						direct_at<net::unit_wake>(c, depth, the_mp_object(c), unit);
					else
						method_at(c, depth, civ3_unit_select, unit.addr);
					break;
				case fortify:
					if (multiplayer(c, depth))
						direct_at<net::send_unit_command>(c, depth, the_mp_object(c), unit.id(), fortify_command);
					else
						issue(fortify_command);
					break;
				case disband:
					if (multiplayer(c, depth)) {
						if (yes(method_at(c, depth, civ3_main_screen_confirm_disband, globals::main_screen, {unit.addr})))
							direct_at<net::send_unit_command>(c, depth, the_mp_object(c), unit.id(), disband_command);
					} else {
						issue(disband_command);
						// Its rows back to the first, as the scroll bar's change
						// to 0 would.
						virtual_at(c, depth, self.addr, CityForm::scroll_units_slot, {0, 0});
					}
					break;
				case upgrade:
					if (multiplayer(c, depth)) {
						if (yes(method_at(c, depth, civ3_main_screen_confirm_upgrade, globals::main_screen, {unit.addr})))
							direct_at<net::send_unit_command>(c, depth, the_mp_object(c), unit.id(), upgrade_command);
					} else {
						issue(upgrade_command);
					}
					break;
				default:
					break;
				}
			}
		}
	}
	virtual_at(c, depth, self.addr, Window::paint_slot);
	direct_at<context_menu_destruct>(c, depth, menu);
}

void city_form_improvement_popup(rc::Cpu& c, CityForm self, int32_t building) {
	// The context menu, the popup of the sale's question and the pointer's
	// place, locals whose addresses the original passes on.
	constexpr uint32_t depth = 0x4890;
	const ContextMenu menu(c, c.esp - 0x21c0);
	const uint32_t pointer_x = c.esp - 0x4878, pointer_y = c.esp - 0x487c;
	const GamePopup popup(c, c.esp - 0x4874);
	const auto label = [&](uint32_t offset) {
		return method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer,
		                 {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + offset)});
	};
	const auto add = [&](int32_t id, uint32_t text) {
		direct_at<context_menu_add_item>(c, depth, menu, id, gaddr<int8_t>(text), false, 0);
	};
	const Civilopedia pedia(c, globals::civilopedia);
	// A choice of "Civilopedia: <name>", the name the improvement's or the
	// Civilopedia entry's of a key.
	const auto pedia_choice = [&](int32_t id, uint32_t name) {
		civ3::crt::format(c, globals::temp_str, globals::str_s_colon_s,
			civ3::crt::string_arg(c, label(labels::civilopedia)),
			civ3::crt::string_arg(c, name));
		add(id, globals::temp_str);
	};
	const auto entry_name = [&](uint32_t key) {
		rc::wr8(c.mem, globals::temp_str, 0);
		const int32_t entry = s32(method_at(c, depth, civ3_civilopedia_find_key, globals::civilopedia, {key}));
		// The entries' array of pointers.
		const CivilopediaEntry e(c, rc::rd32(c.mem, pedia.entries() + 4 * u32(entry)));
		return direct_at<civilopedia_entry_name>(c, depth, e).addr;
	};
	direct_at<context_menu_construct>(c, depth, menu);
	direct_at<context_menu_create>(c, depth, menu, 0u);
	const uint32_t b = u32(building);
	if (yes(method_at(c, depth, civ3_city_has_unprotected_improvement, self.city(), {b}))) add(sell, label(labels::sell));
	const auto record = [&] { return Ptr<biq::Building>(c.mem, globals::scenario_buildings)[b]; };
	rc::wr8(c.mem, globals::temp_str, 0);
	civ3::crt::format(c, globals::temp_str, globals::str_s_colon_s,
		civ3::crt::string_arg(c, label(labels::civilopedia)),
		civ3::crt::string_arg(c, record().name().addr));
	add(improvement_entry, globals::temp_str);
	if (record().happy_all_cities() > 0 || record().happy() > 0)
		pedia_choice(happy_faces_entry, entry_name(globals::str_gcon_happy_faces));
	if (record().maintenance() > 0) pedia_choice(maintenance_entry, entry_name(globals::str_gcon_maintenance));
	if (record().culture() > 0) pedia_choice(culture_entry, entry_name(globals::str_gcon_culture));
	method_at(c, depth, civ3_window_from_pointer, self.addr, {pointer_x, pointer_y});
	direct_at<context_menu_open>(c, depth, menu, s32(rc::rd32(c.mem, pointer_x)), s32(rc::rd32(c.mem, pointer_y)), 0);
	const int32_t chosen = direct_at<context_menu_chosen>(c, depth, menu);
	if (chosen < ContextMenu::capacity && chosen >= 0) {
		switch (menu.items()[u32(chosen)].id()) {
		case sell: {
			// Its sale, when the player answers the question's first choice.
			construct_game_popup(c, depth, popup);
			call_at(c, depth, civ3_text_param_int,
			        {0, method_at(c, depth, civ3_city_improvement_gold, self.city(), {b})});
			call_at(c, depth, civ3_text_param_int,
			        {1, method_at(c, depth, civ3_city_improvement_shields, self.city(), {b})});
			virtual_at(c, depth, popup.addr, Popup::text_slot,
			           {globals::script_path, globals::str_improvement_scrap, ~0u, 0, 0, 0});
			if (direct_at<popup_show>(c, depth, popup.popup(), 0, 0) == 0) {
				if (multiplayer(c, depth))
					direct_at<mp_send_sell_improvement>(c, depth, the_mp_object(c), City(c, self.city()).id(), building, 1u);
				else
					direct_at<cities::sell_improvement>(c, depth, City(c, self.city()), building, 1u);
				virtual_at(c, depth, self.addr, Window::refresh_slot);
			}
			constexpr GamePopupInlines inlines{Inline::once, Inline::all, Inline::all, Inline::once, Inline::once};
			destruct_game_popup<inlines>(c, depth, popup);
			break;
		}
		case improvement_entry: {
			call_at(c, depth, civ3_tooltip_hide);
			const uint32_t kind = call_at(c, depth, civ3_building_civilopedia_kind, {b});
			const int32_t link = direct_at<civilopedia_link>(c, depth, pedia, building, s32(kind));
			direct_at<civilopedia_show_entry>(c, depth, pedia, link, uint8_t{1});
			break;
		}
		case happy_faces_entry: open_pedia(c, depth, globals::str_gcon_happy_faces); break;
		case culture_entry: open_pedia(c, depth, globals::str_gcon_culture); break;
		case maintenance_entry: open_pedia(c, depth, globals::str_gcon_maintenance); break;
		default: break;
		}
	}
	direct_at<context_menu_destruct>(c, depth, menu);
}

} // namespace civ3::ui

namespace {

namespace globals = civ3::globals;

// The player's city, or another's outside a network game with the debug
// bits' 4, of the city the screen shows.
bool controls_shown(rc::Cpu& c) {
	const civ3::City city(c, rc::rd32(c.mem, globals::city_form_city));
	if (city.owner() == rc::rd32(c.mem, globals::screen_player)) return true;
	const auto multiplayer = [&] { return static_cast<uint8_t>(civ3::call(c, civ3_is_multiplayer)) != 0; };
	if (multiplayer()) return false;
	civ3::Game game = civ3::the_game(c);
	if (multiplayer()) game.debug_bits() &= ~0x0cu;
	return (game.debug_bits() & 4) == 4;
}

} // namespace

// The improvements list's click (its form's slot 0x80, `this` its form): the
// popup of the row's improvement.
CIV3_THISCALL(improvements_list_click, 2) {
	const uint32_t form = c.ecx;
	if (!controls_shown(c)) return c.eax;
	const civ3::TaggedListBox list(c, form - civ3::TaggedListBox::form_at);
	const int32_t id = civ3::direct<civ3::ui::list_box_selected_id>(c, list.box().base());
	civ3::direct<civ3::ui::city_form_improvement_popup>(c, civ3::CityForm(c, globals::city_form), id);
	return c.eax;
}

// The production button's right click (its slot 0x80): its tip at once,
// then the Civilopedia's entry of what the city builds.
CIV3_THISCALL(city_production_button_right_click, 2) {
	const uint32_t button = c.ecx;
	if (!controls_shown(c)) return c.eax;
	civ3::call_method(c, civ3_button_show_tip_now, button, {A(0), A(1)});
	const civ3::City city(c, rc::rd32(c.mem, globals::city_form_city));
	const civ3::CityOrder order = city.order();
	const civ3::Civilopedia pedia(c, globals::civilopedia);
	if (order.type() == civ3::City::improvement) {
		const uint32_t key = civ3::Ptr<civ3::biq::Building>(c.mem, globals::scenario_buildings)[static_cast<uint32_t>(order.id())].civilopedia().addr;
		civ3::direct<civ3::ui::civilopedia_open>(c, pedia, key, uint8_t{1});
		return c.eax;
	}
	if (order.type() == civ3::City::unit) {
		const uint32_t key = civ3::Ptr<civ3::biq::UnitType>(c.mem, globals::scenario_unit_types)[static_cast<uint32_t>(order.id())].civilopedia_entry().addr;
		civ3::direct<civ3::ui::civilopedia_open>(c, pedia, key, uint8_t{1});
		return c.eax;
	}
	return c.eax;
}

CIV3_ADAPTER(mp_send_work_tile, civ3::ui::mp_send_work_tile);
CIV3_ADAPTER(mp_send_sell_improvement, civ3::ui::mp_send_sell_improvement);
CIV3_ADAPTER(mp_send_clear_queue, civ3::ui::mp_send_clear_queue);
CIV3_ADAPTER(city_form_click_tile, civ3::ui::city_form_click_tile);
CIV3_ADAPTER(city_form_left_up, civ3::ui::city_form_left_up);
CIV3_ADAPTER(city_form_right_click, civ3::ui::city_form_right_click);
CIV3_ADAPTER(city_form_unit_menu, civ3::ui::city_form_unit_menu);
CIV3_ADAPTER(city_form_improvement_popup, civ3::ui::city_form_improvement_popup);
