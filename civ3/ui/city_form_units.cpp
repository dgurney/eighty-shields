// The city screen's clicks (civ3/include/civ3/ui/city_form.h): the press
// on a tile of the city's or a citizen, the right click's Civilopedia
// topics, the commands on the units in the city (wake, fortify, disband,
// upgrade), an improvement's popup and its sale, the production button's
// right click, and the network's messages they send.

#include "civ3/guest/bytes.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/ui/native/button_input.h"
#include "civ3/engine/files.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/game/audio.h"
#include "civ3/engine/native/window_host.h"
#include "civ3/engine/native/window_tooltip.h"
#include "civ3/ui/controls.h"
#include "civ3/net/multiplayer.h"
#include "civ3/guest/frame.h"
#include "civ3/ui/native/city_form_units.h"
#include "civ3/game/city.h"
#include "civ3/game/scenario.h"
#include "civ3/source_literals.h"
#include "civ3/ui/source_literals.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_gcon_corruption, "GCON_Corruption");
CIV3_STRING(str_gcon_hurry_production, "GCON_Hurry_Production");
CIV3_STRING(str_gcon_moods, "GCON_Moods");
CIV3_STRING(str_gcon_pollution, "GCON_Pollution");
CIV3_STRING(str_improvement_scrap, "IMPROVEMENT_SCRAP");
CIV3_STRING(str_s_colon_s, "%s: %s");

} // namespace source_literals
} // namespace

#include "civ3/engine/rectangle.h"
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

bool multiplayer(rc::Cpu& c, uint32_t depth = 0) { return yes(static_cast<uint32_t>(civ3::direct_at<civ3::net::is_multiplayer>(c, depth))); }

// The player's city, or another's for anyone outside a network game with
// the debug bits' 4, which a network game clears.
bool controls(rc::Cpu& c, City city) {
	if (city.owner() == static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get())) return true;
	if (multiplayer(c)) return false;
	Game game = the_game(c);
	if (multiplayer(c)) game.debug_bits() &= ~0x0cu;
	return (game.debug_bits() & 4) == 4;
}

Form list_form(TaggedListBox list) { return list.box().window(); }

void open_pedia(rc::Cpu& c, uint32_t depth, gaddr<const char> key) {
	civ3::direct_at<civ3::engine::tooltip_hide>(c, depth);
	direct_at<civilopedia_open>(c, depth, civ3::the_civilopedia(c), key, uint8_t{1});
}

template <size_t N> bool in_rect(rc::Cpu& c, uint32_t, Array<Field<int32_t>, N> rect, int32_t x, int32_t y) {
	static_assert(N == 4);
	return platform::rect::contains(civ3::rect_storage(c, rect.ptr()), u32(x), u32(y)) != 0;
}
bool in_rect(rc::Cpu& c, uint32_t, UiRect rect, int32_t x, int32_t y) {
	return platform::rect::contains(civ3::rect_storage(c, rect), u32(x), u32(y)) != 0;
}

// The network message `M` made in the original's frame and sent, with the
// fields `fill` writes past its head, where the connection is up: its kind
// is none of the few that go out in any state of it.
template <class M, class F> void send(rc::Cpu& c, MpObject self, F fill) {
	constexpr uint32_t size = sizeof(typename M::Layout), depth = size;
	typename M::Layout storage{};
	const M message = local_view<M>(storage);
	direct_at<net::message_make>(c, depth, message.template as<net::MessageHead>(), M::kind, size, 0u, int32_t{net::to_all});
	fill(message);
	if (self.started()) direct_at<civ3::net::message_send>(c, depth, static_cast<int32_t>(0), message.template as<civ3::net::MessageHead>(), static_cast<uint32_t>(8));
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

void mp_send_work_tile(rc::Cpu& c, MpObject self, City city, int32_t index) {
	const City cy = city;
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

	civ3::storage_t<int32_t> tile_y_storage{};
	civ3::storage_t<int32_t> tile_x_storage{};
	const Local<int32_t> tile_x = civ3::local_view<int32_t>(tile_x_storage), tile_y = civ3::local_view<int32_t>(tile_y_storage);
	const auto city = [&] { return City(c, self.city()); };
	// The player's city, or another's with the debug bits' 8; a network
	// game clears the bits' 4 and 8 first.
	if (city().owner() != static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get())) {
		Game game = the_game(c);
		if (multiplayer(c, depth)) game.debug_bits() &= ~0x0cu;
		if ((game.debug_bits() & 8) != 8) return false;
	}
	if (static_cast<uint32_t>(civ3::direct_at<civ3::ui::main_screen_tile_from_point>(c, depth, civ3::the_main_screen(c),
		x, y, tile_x.ptr(), tile_y.ptr())))
		return false;
	const Map map = the_map(c);
	const int32_t tx = tile_x.get(), ty = tile_y.get();
	if (tx < 0 || tx >= map.width() || ty < 0 || ty >= map.height()) return false;
	const int32_t k = s32(static_cast<uint32_t>(civ3::direct_at<civ3::map::neighbor_index>(c, depth, the_map(c),
		int32_t{city().x()}, int32_t{city().y()}, tx, ty, 0x15)));
	if (k >= 0x15 || k < 0) return false;
	if (multiplayer(c, depth)) {
		direct_at<mp_send_work_tile>(c, depth, the_mp_object(c), *self.city(), k);
		return true;
	}
	civ3::direct_at<civ3::game::play_sound_effect>(c, depth, 0xa);
	direct_at<city_toggle_tile>(c, depth, city(), k);
	self.as<::civ3::Window>().refresh_at(c, depth);
	return true;
}

void city_form_left_up(rc::Cpu& c, CityForm self, int32_t x, int32_t y) {
	// The pointer's place on the screen, locals whose addresses the
	// original passes on (and whose results it does not read).
	constexpr uint32_t depth = 0x18;

	civ3::storage_t<int32_t> screen_y_storage{};
	civ3::storage_t<int32_t> screen_x_storage{};
	Local<int32_t> screen_x = civ3::local_view<int32_t>(screen_x_storage), screen_y = civ3::local_view<int32_t>(screen_y_storage);
	if (!controls(c, City(c, self.city()))) return;
	const auto redraw = [&] { self.as<::civ3::Window>().refresh_at(c, depth); };
	const auto close_queue = [&] {
		list_form(self.queue_list()).as<::civ3::Window>().close_at(c, depth);
		self.queue_shown() = 0;
		redraw();
	};
	self.queue_window().as<::civ3::Window>().close_at(c, depth);
	if (self.list_shown()) {
		const TaggedListBox list = self.production_list();
		if (const gaddr<uint32_t> values = list.values()) direct_at<crt::operator_delete>(c, depth, values);
		list.values() = nullptr;
		direct_at<list_box_clear>(c, depth, list.box());
		self.list_shown() = 0;
		if (civ3::direct_at<civ3::engine::window_shown>(c, depth,
			list_form(self.queue_list()).as<civ3::Window>()) && self.queue_shown()) close_queue();
	}
	if (self.queue_shown()) close_queue();
	civ3::direct_at<civ3::engine::tooltip_hide>(c, depth);
	screen_x = x;
	screen_y = y;
	civ3::direct_at<civ3::engine::window_to_screen>(c, depth, self.as<civ3::Window>(), screen_x.ptr(),
		screen_y.ptr());
	if (direct_at<city_form_click_tile>(c, depth, self, x, y)) return;
	const civ3::Array<civ3::Field<int32_t>, 4> box = self.citizens_box();
	if (!in_rect(c, depth, box, x, y)) return;
	const int32_t index = direct_at<city_citizen_at>(c, depth, City(c, self.city()), x, y, civ3::cast<UiRect>(c, box));
	const City city(c, self.city());
	const Citizen citizen(c, city.citizens().object(index).as<Citizen>());
	if (!citizen) return;
	direct_at<city_cycle_specialist_type>(c, depth, city, x, y, citizen, self.as<Window>());
	direct_at<city_form_citizen_tip>(c, depth, self, x, y, true, true);
}

void city_form_right_click(rc::Cpu& c, CityForm self, int32_t x, int32_t y) {
	// The rectangle of a part of the screen tested and the region's
	// detail, locals whose addresses the original passes on.
	constexpr uint32_t depth = 0x28;
	civ3::storage_t<UiRect> rect_storage{};
	const UiRect rect = civ3::local_view<UiRect>(rect_storage);
	civ3::storage_t<uint32_t> detail_storage{};
	const gaddr<uint32_t> detail = civ3::local_view<uint32_t>(detail_storage).ptr();
	const auto city = [&] { return City(c, self.city()); };
	if (!controls(c, city())) return;
	civ3::direct_at<civ3::engine::tooltip_hide>(c, depth);
	// The screen's middle's offset, where its parts are drawn.
	const int32_t left = (civ3::the_scenario(c).screen_width() - self.background().width()) / 2;
	const int32_t top = (civ3::the_scenario(c).screen_height() - self.background().height()) / 2;
	const int32_t region = direct_at<region_map_at>(c, depth, self.window().regions(), x, y, detail, gaddr<uint32_t>(nullptr));
	const auto pedia = [&](gaddr<const char> key) { open_pedia(c, depth, key); };
	switch (region) {
	case 3:
		if (city().yields()[1]) return pedia(::source_literals::str_gcon_corruption.ptr());
		break;
	case 7:
		if (city().yields()[2]) return pedia(::source_literals::str_gcon_corruption.ptr());
		break;
	case 8: return pedia(::civ3::source_literals::str_gcon_food.ptr());
	case 9: return pedia(::civ3::source_literals::str_gcon_shields.ptr());
	case 10: return pedia(::civ3::source_literals::str_gcon_treasury.ptr());
	case 11: return pedia(::civ3::source_literals::str_gcon_research.ptr());
	case 12: return pedia(::civ3::source_literals::str_gcon_happy_faces.ptr());
	default: break;
	}
	const civ3::Array<civ3::Field<int32_t>, 4> citizens = self.citizens_box();
	if (in_rect(c, depth, citizens, x, y)) {
		const uint32_t index = u32(direct_at<city_citizen_at>(c, depth, City(c, self.city()), x, y, civ3::cast<UiRect>(c, citizens)));
		direct_at<id_list::object>(c, depth, city().citizens(), s32(index));
		return pedia(::source_literals::str_gcon_moods.ptr());
	}
	if (in_rect(c, depth, self.units_box(), x, y)) {
		const int32_t row = direct_at<city_form_unit_row_at>(c, depth, self, x, y);
		if (row >= 0) {
			direct_at<city_form_unit_menu>(c, depth, self, x, y, self.first_unit_row() + row);
			return;
		}
	}
	if (in_rect(c, depth, self.culture_box(), x, y)) pedia(::civ3::source_literals::str_gcon_culture.ptr());
	const auto box = [&](int32_t l, int32_t t, int32_t r, int32_t b) {
		rect.left() = l;
		rect.top() = t;
		rect.right() = r;
		rect.bottom() = b;
		return in_rect(c, depth, rect, x, y);
	};
	if (box(left, top, left + 0x12e, top + 0x57)) return pedia(::civ3::source_literals::str_gcon_resources_strategic.ptr());
	if (box(left + 0x9c, top + 0x1fe, left + 0x9c + 0x7d, top + 0x1fe + 0xcc)) {
		if (x > left + 0xd6 && x < left + 0x10e) return pedia(::civ3::source_literals::str_gcon_happy_faces.ptr());
		return pedia(::civ3::source_literals::str_gcon_resources_luxury.ptr());
	}
	if (box(self.commerce_box()[0], self.commerce_box()[1], left + 0x300, self.units_box()[1]))
		return pedia(::civ3::source_literals::str_gcon_commerce.ptr());
	if (box(left + 0x11a, top + 0x1fe, left + 0x38e, top + 0x22c)) return pedia(::civ3::source_literals::str_gcon_shields.ptr());
	if (box(left + 0x11a, top + 0x22e, left + 0x383, top + 0x25c)) return pedia(::civ3::source_literals::str_gcon_food.ptr());
	if (box(left + 0x9b, top + 0x2cb, left + 0x118, top + 0x2ff)) return pedia(::source_literals::str_gcon_pollution.ptr());
	if (in_rect(c, depth, self.hurry_box(), x, y)) pedia(::source_literals::str_gcon_hurry_production.ptr());
}

void city_form_unit_menu(rc::Cpu& c, CityForm self, int32_t x, int32_t y, int32_t row) {
	// The context menu and the slot of the units' walk on the tile, locals
	// whose addresses the original passes on.
	constexpr uint32_t depth = 0x21e0;
	civ3::storage_t<ContextMenu> menu_storage{};
	const ContextMenu menu = civ3::local_view<ContextMenu>(menu_storage);
	civ3::storage_t<int32_t> slot_storage{};
	Local<int32_t> slot = civ3::local_view<int32_t>(slot_storage);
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
		const uint32_t first = static_cast<uint32_t>(tile.get_unit_at(c, depth));
		int32_t id = direct_at<tile_units::get>(c, depth, the_tile_units(c), s32(first), slot.ptr());
		int32_t k = 0;
		while (id != -1) {
			const Unit object = Unit(c, the_unit_list(c).object(id).as<Unit>());
			if (object) {
				if (k == row) {
					unit = object;
					found = true;
					break;
				}
				++k;
			}
			const TileUnits list = the_tile_units(c);
			const int32_t at = slot.get();
			if (list.slots() && at >= 0 && at <= list.last()) {
				slot = list.slots()[u32(at)].next();
				id = list.slots()[u32(at)].unit();
			} else {
				slot = -1;
				id = list.no_unit();
			}
		}
	}
	if (!found) unit = civ3::Word(slot.get()).view<Unit>(c);
	direct_at<context_menu_create>(c, depth, menu, nullptr);
	if (!direct_at<units::containing_army>(c, depth, unit)) {
		bool any = false;
		int32_t items = 0;
		const auto add = [&](int32_t id, gaddr<char> text) {
			direct_at<context_menu_add_item>(c, depth, menu, id, text.as<int8_t>(), false, Sprite::none(c));
		};
		const auto can = [&](uint32_t command) { return direct_at<units::can_perform_command>(c, depth, unit, command); };
		// Woken where it sleeps or fortifies or is not the unit chosen;
		// fortified; disbanded; upgraded, named with its new type.
		if (unit.state() != 0 || civ3::the_main_screen(c).current_unit().get() != unit) {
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
			const auto append = [&](gaddr<const char> text) {
				civ3::bytes_of(civ3::temp_str(c)).strcat(Bytes(c, text));
			};
			civ3::temp_str(c).bytes()[0] = 0;
			append(self.garrison_texts()[4].get());
			append(::civ3::source_literals::str_space.ptr());
			const int32_t type = s32(static_cast<uint32_t>(civ3::direct_at<civ3::units::upgrade_type>(c, depth, unit)));
			append(civ3::the_scenario(c).unit_types()[u32(type)].name().ptr());
			add(upgrade, civ3::temp_str(c).ptr());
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
						civ3::direct_at<civ3::units::select>(c, depth, unit);
					break;
				case fortify:
					if (multiplayer(c, depth))
						direct_at<net::send_unit_command>(c, depth, the_mp_object(c), unit.id(), fortify_command);
					else
						issue(fortify_command);
					break;
				case disband:
					if (multiplayer(c, depth)) {
						if (yes(static_cast<uint32_t>(civ3::direct_at<civ3::ui::main_screen_confirm_disband>(c, depth,
							civ3::the_main_screen(c), unit))))
							direct_at<net::send_unit_command>(c, depth, the_mp_object(c), unit.id(), disband_command);
					} else {
						issue(disband_command);
						// Its rows back to the first, as the scroll bar's change
						// to 0 would.
						self.scroll_units_at(c, depth, 0, 0);
					}
					break;
				case upgrade:
					if (multiplayer(c, depth)) {
						if (yes(static_cast<uint32_t>(civ3::direct_at<civ3::ui::main_screen_confirm_upgrade>(c, depth,
							civ3::the_main_screen(c), unit))))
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
	self.as<::civ3::Window>().paint_at(c, depth);
	direct_at<context_menu_destruct>(c, depth, menu);
}

void city_form_improvement_popup(rc::Cpu& c, CityForm self, int32_t building) {
	// The context menu, the popup of the sale's question and the pointer's
	// place, locals whose addresses the original passes on.
	constexpr uint32_t depth = 0x4890;
	civ3::storage_t<ContextMenu> menu_storage{};
	const ContextMenu menu = civ3::local_view<ContextMenu>(menu_storage);

	civ3::storage_t<int32_t> pointer_y_storage{};
	civ3::storage_t<int32_t> pointer_x_storage{};
	const Local<int32_t> pointer_x = civ3::local_view<int32_t>(pointer_x_storage), pointer_y = civ3::local_view<int32_t>(pointer_y_storage);
	civ3::storage_t<GamePopup> popup_storage{};
	const GamePopup popup = civ3::local_view<GamePopup>(popup_storage);
	const auto label = [&](uint32_t offset) {
		return civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
			civ3::the_text_buffer(c),
			civ3::text_labels(c)[offset / sizeof(uint32_t)].get());
	};
	const auto add = [&](int32_t id, gaddr<char> text) {
		direct_at<context_menu_add_item>(c, depth, menu, id, text.as<int8_t>(), false, Sprite::none(c));
	};
	const Civilopedia pedia = civ3::the_civilopedia(c);
	// A choice of "Civilopedia: <name>", the name the improvement's or the
	// Civilopedia entry's of a key.
	const auto pedia_choice = [&](int32_t id, gaddr<const char> name) {
		civ3::crt::format(c, civ3::temp_str(c).ptr(), ::source_literals::str_s_colon_s.ptr(),
			civ3::crt::string_arg(c, label(labels::civilopedia)),
			civ3::crt::string_arg(c, name));
		add(id, civ3::temp_str(c).ptr());
	};
	const auto entry_name = [&](gaddr<const char> key) {
		civ3::temp_str(c).bytes()[0] = 0;
		const int32_t entry = s32(static_cast<uint32_t>(civ3::direct_at<civ3::ui::civilopedia_find_key>(c, depth,
			civ3::the_civilopedia(c), key)));
		// The entries' array of pointers.
		const CivilopediaEntry e = pedia.entry(entry);
		return direct_at<civilopedia_entry_name>(c, depth, e);
	};
	direct_at<context_menu_construct>(c, depth, menu);
	direct_at<context_menu_create>(c, depth, menu, nullptr);
	const uint32_t b = u32(building);
	if (yes(static_cast<uint32_t>(civ3::direct_at<civ3::cities::has_unprotected_improvement>(c, depth, civ3::City(c, self.city()),
		static_cast<int32_t>(b))))) add(sell, label(labels::sell));
	const auto record = [&] { return civ3::the_scenario(c).buildings()[b]; };
	civ3::temp_str(c).bytes()[0] = 0;
	civ3::crt::format(c, civ3::temp_str(c).ptr(), ::source_literals::str_s_colon_s.ptr(),
		civ3::crt::string_arg(c, label(labels::civilopedia)),
		civ3::crt::string_arg(c, record().name().ptr()));
	add(improvement_entry, civ3::temp_str(c).ptr());
	if (record().happy_all_cities() > 0 || record().happy() > 0)
		pedia_choice(happy_faces_entry, entry_name(::civ3::source_literals::str_gcon_happy_faces.ptr()));
	if (record().maintenance() > 0) pedia_choice(maintenance_entry, entry_name(::civ3::source_literals::str_gcon_maintenance.ptr()));
	if (record().culture() > 0) pedia_choice(culture_entry, entry_name(::civ3::source_literals::str_gcon_culture.ptr()));
	civ3::direct_at<civ3::engine::window_from_pointer>(c, depth, self.as<civ3::Window>(), pointer_x.ptr(), pointer_y.ptr());
	direct_at<context_menu_open>(c, depth, menu, pointer_x.get(), pointer_y.get(), 0);
	const int32_t chosen = direct_at<context_menu_chosen>(c, depth, menu);
	if (chosen < ContextMenu::capacity && chosen >= 0) {
		switch (menu.items()[u32(chosen)].id()) {
		case sell: {
			// Its sale, when the player answers the question's first choice.
			construct_game_popup(c, depth, popup);
			const int32_t gold = direct_at<cities::improvement_gold>(c, depth, City(c, self.city()), b);
			direct_at<engine::text_param_int>(c, depth, 0, gold);
			const int32_t shields = direct_at<cities::improvement_shields>(c, depth, City(c, self.city()), b);
			direct_at<engine::text_param_int>(c, depth, 1, shields);
			popup.as<Popup>().set_script_text_at(c, depth, civ3::script_path(c).ptr(), ::source_literals::str_improvement_scrap.ptr(), -1, 0, 0, 0);
			if (direct_at<popup_show>(c, depth, popup.popup(), 0, 0) == 0) {
				if (multiplayer(c, depth))
					direct_at<mp_send_sell_improvement>(c, depth, the_mp_object(c), City(c, self.city()).id(), building, 1u);
				else
					direct_at<cities::sell_improvement>(c, depth, City(c, self.city()), building, 1u);
				self.as<::civ3::Window>().refresh_at(c, depth);
			}
			constexpr GamePopupInlines inlines{Inline::once, Inline::all, Inline::all, Inline::once, Inline::once};
			destruct_game_popup<inlines>(c, depth, popup);
			break;
		}
		case improvement_entry: {
			civ3::direct_at<civ3::engine::tooltip_hide>(c, depth);
			const uint32_t kind = civ3::direct_at<civ3::biq::building::civilopedia_kind>(c, depth, b);
			const int32_t link = direct_at<civilopedia_link>(c, depth, pedia, building, s32(kind));
			direct_at<civilopedia_show_entry>(c, depth, pedia, link, uint8_t{1});
			break;
		}
		case happy_faces_entry: open_pedia(c, depth, ::civ3::source_literals::str_gcon_happy_faces.ptr()); break;
		case culture_entry: open_pedia(c, depth, ::civ3::source_literals::str_gcon_culture.ptr()); break;
		case maintenance_entry: open_pedia(c, depth, ::civ3::source_literals::str_gcon_maintenance.ptr()); break;
		default: break;
		}
	}
	direct_at<context_menu_destruct>(c, depth, menu);
}

} // namespace civ3::ui

namespace {


// The player's city, or another's outside a network game with the debug
// bits' 4, of the city the screen shows.
bool controls_shown(rc::Cpu& c) {
	const civ3::City city(c, civ3::the_city_form(c).city().get());
	if (city.owner() == static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get())) return true;
	const auto multiplayer = [&] { return static_cast<uint8_t>(civ3::direct<civ3::net::is_multiplayer>(c)) != 0; };
	if (multiplayer()) return false;
	civ3::Game game = civ3::the_game(c);
	if (multiplayer()) game.debug_bits() &= ~0x0cu;
	return (game.debug_bits() & 4) == 4;
}

} // namespace

// The improvements list's click (its form's slot 0x80, `this` its form): the
// popup of the row's improvement.
void civ3::ui::improvements_list_click(rc::Cpu& c, const Form form, uint32_t, uint32_t) {
	if (!controls_shown(c)) return;
	const civ3::TaggedListBox list = civ3::containing<civ3::TaggedListBox>(form, civ3::TaggedListBox::form_at);
	const int32_t id = civ3::direct<civ3::ui::list_box_selected_id>(c, list.box().base());
	civ3::direct<civ3::ui::city_form_improvement_popup>(c, civ3::the_city_form(c), id);
	return;
}
CIV3_ADAPTER(improvements_list_click, civ3::ui::improvements_list_click);

// The production button's right click (its slot 0x80): its tip at once,
// then the Civilopedia's entry of what the city builds.
uint32_t civ3::ui::city_production_button_right_click(rc::Cpu& c, Button button, uint32_t x, uint32_t y) {
	if (!controls_shown(c)) return 0u;
	civ3::direct<civ3::ui::button_show_tip_now>(c, button.as<civ3::Control>(), static_cast<int32_t>(x),
		static_cast<int32_t>(y));
	const civ3::City city(c, civ3::the_city_form(c).city().get());
	const civ3::CityOrder order = city.order();
	const civ3::Civilopedia pedia = civ3::the_civilopedia(c);
	if (order.type() == civ3::City::improvement) {
		const gaddr<char> key = civ3::the_scenario(c).buildings()[static_cast<uint32_t>(order.id())].civilopedia().ptr();
		civ3::direct<civ3::ui::civilopedia_open>(c, pedia, key, uint8_t{1});
		return 0u;
	}
	if (order.type() == civ3::City::unit) {
		const gaddr<char> key = civ3::the_scenario(c).unit_types()[static_cast<uint32_t>(order.id())].civilopedia_entry().ptr();
		civ3::direct<civ3::ui::civilopedia_open>(c, pedia, key, uint8_t{1});
		return 0u;
	}
	return 0u;
}

CIV3_ADAPTER(city_production_button_right_click, civ3::ui::city_production_button_right_click);
CIV3_ADAPTER(mp_send_work_tile, civ3::ui::mp_send_work_tile);
CIV3_ADAPTER(mp_send_sell_improvement, civ3::ui::mp_send_sell_improvement);
CIV3_ADAPTER(mp_send_clear_queue, civ3::ui::mp_send_clear_queue);
CIV3_ADAPTER(city_form_click_tile, civ3::ui::city_form_click_tile);
CIV3_ADAPTER(city_form_left_up, civ3::ui::city_form_left_up);
CIV3_ADAPTER(city_form_right_click, civ3::ui::city_form_right_click);
CIV3_ADAPTER(city_form_unit_menu, civ3::ui::city_form_unit_menu);
CIV3_ADAPTER(city_form_improvement_popup, civ3::ui::city_form_improvement_popup);
