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

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t s32(uint32_t v) { return static_cast<int32_t>(v); }
bool yes(uint32_t al) { return static_cast<uint8_t>(al) != 0; }

bool multiplayer() { return yes(static_cast<uint32_t>(civ3::net::is_multiplayer())); }

// The player's city, or another's for anyone outside a network game with
// the debug bits' 4, which a network game clears.
bool controls(City city) {
	if (city.owner() == static_cast<uint32_t>(civ3::the_main_screen().screen_player().get())) return true;
	if (multiplayer()) return false;
	Game game = the_game();
	if (multiplayer()) game.debug_bits() &= ~0x0cu;
	return (game.debug_bits() & 4) == 4;
}

Form list_form(TaggedListBox list) { return list.box().window(); }

void open_pedia(gaddr<const char> key) {
	civ3::engine::tooltip_hide();
	civilopedia_open(civ3::the_civilopedia(), key, uint8_t{1});
}

template <size_t N> bool in_rect(uint32_t, Array<Field<int32_t>, N> rect, int32_t x, int32_t y) {
	static_assert(N == 4);
	return platform::rect::contains(civ3::rect_storage(rect.ptr()), u32(x), u32(y)) != 0;
}
bool in_rect(uint32_t, UiRect rect, int32_t x, int32_t y) {
	return platform::rect::contains(civ3::rect_storage(rect), u32(x), u32(y)) != 0;
}

// The network message `M` made in the original's frame and sent, with the
// fields `fill` writes past its head, where the connection is up: its kind
// is none of the few that go out in any state of it.
template <class M, class F> void send(MpObject self, F fill) {
	constexpr uint32_t size = sizeof(typename M::Layout);
	typename M::Layout storage{};
	const M message = local_view<M>(storage);
	net::message_make(message.template as<net::MessageHead>(), M::kind, size, 0u, int32_t{net::to_all});
	fill(message);
	if (self.started()) civ3::net::message_send(static_cast<int32_t>(0), message.template as<civ3::net::MessageHead>(), static_cast<uint32_t>(8));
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

void mp_send_work_tile(MpObject self, City city, int32_t index) {
	const City cy = city;
	const int32_t id = cy.id();
	const uint32_t owner = cy.owner();
	send<MpWorkTile>(self, [&](MpWorkTile m) {
		m.owner() = owner;
		m.index() = index;
		m.city() = id;
	});
}

void mp_send_sell_improvement(MpObject self, int32_t city, int32_t building, uint32_t flag) {
	send<MpSellImprovement>(self, [&](MpSellImprovement m) {
		m.city() = city;
		m.building() = building;
		m.flag() = static_cast<uint8_t>(flag);
	});
}

void mp_send_clear_queue(MpObject self, int32_t city) {
	send<MpClearQueue>(self, [&](MpClearQueue m) { m.city() = city; });
}

bool city_form_click_tile(CityForm self, int32_t x, int32_t y) {
	// The tile under the mouse, locals whose addresses the original passes
	// on.

	civ3::storage_t<int32_t> tile_y_storage{};
	civ3::storage_t<int32_t> tile_x_storage{};
	const Local<int32_t> tile_x = civ3::local_view<int32_t>(tile_x_storage), tile_y = civ3::local_view<int32_t>(tile_y_storage);
	const auto city = [&] { return City(self.city()); };
	// The player's city, or another's with the debug bits' 8; a network
	// game clears the bits' 4 and 8 first.
	if (city().owner() != static_cast<uint32_t>(civ3::the_main_screen().screen_player().get())) {
		Game game = the_game();
		if (multiplayer()) game.debug_bits() &= ~0x0cu;
		if ((game.debug_bits() & 8) != 8) return false;
	}
	if (static_cast<uint32_t>(civ3::ui::main_screen_tile_from_point(civ3::the_main_screen(), x, y, tile_x.ptr(), tile_y.ptr())))
		return false;
	const Map map = the_map();
	const int32_t tx = tile_x.get(), ty = tile_y.get();
	if (tx < 0 || tx >= map.width() || ty < 0 || ty >= map.height()) return false;
	const int32_t k = s32(static_cast<uint32_t>(civ3::map::neighbor_index(the_map(), int32_t{city().x()}, int32_t{city().y()}, tx, ty, 0x15)));
	if (k >= 0x15 || k < 0) return false;
	if (multiplayer()) {
		mp_send_work_tile(the_mp_object(), *self.city(), k);
		return true;
	}
	civ3::game::play_sound_effect(0xa);
	city_toggle_tile(city(), k);
	self.as<::civ3::Window>().refresh();
	return true;
}

void city_form_left_up(CityForm self, int32_t x, int32_t y) {
	// The pointer's place on the screen, locals whose addresses the
	// original passes on (and whose results it does not read).
	constexpr uint32_t depth = 0x18;

	civ3::storage_t<int32_t> screen_y_storage{};
	civ3::storage_t<int32_t> screen_x_storage{};
	Local<int32_t> screen_x = civ3::local_view<int32_t>(screen_x_storage), screen_y = civ3::local_view<int32_t>(screen_y_storage);
	if (!controls(City(self.city()))) return;
	const auto redraw = [&] { self.as<::civ3::Window>().refresh(); };
	const auto close_queue = [&] {
		list_form(self.queue_list()).as<::civ3::Window>().close();
		self.queue_shown() = 0;
		redraw();
	};
	self.queue_window().as<::civ3::Window>().close();
	if (self.list_shown()) {
		const TaggedListBox list = self.production_list();
		if (const gaddr<uint32_t> values = list.values()) crt::operator_delete(values);
		list.values() = nullptr;
		list_box_clear(list.box());
		self.list_shown() = 0;
		if (civ3::engine::window_shown(list_form(self.queue_list()).as<civ3::Window>()) && self.queue_shown()) close_queue();
	}
	if (self.queue_shown()) close_queue();
	civ3::engine::tooltip_hide();
	screen_x = x;
	screen_y = y;
	civ3::engine::window_to_screen(self.as<civ3::Window>(), screen_x.ptr(), screen_y.ptr());
	if (city_form_click_tile(self, x, y)) return;
	const civ3::Array<civ3::Field<int32_t>, 4> box = self.citizens_box();
	if (!in_rect(depth, box, x, y)) return;
	const int32_t index = city_citizen_at(City(self.city()), x, y, civ3::cast<UiRect>(box));
	const City city(self.city());
	const Citizen citizen(city.citizens().object(index).as<Citizen>());
	if (!citizen) return;
	city_cycle_specialist_type(city, x, y, citizen, self.as<Window>());
	city_form_citizen_tip(self, x, y, true, true);
}

void city_form_right_click(CityForm self, int32_t x, int32_t y) {
	// The rectangle of a part of the screen tested and the region's
	// detail, locals whose addresses the original passes on.
	constexpr uint32_t depth = 0x28;
	civ3::storage_t<UiRect> rect_storage{};
	const UiRect rect = civ3::local_view<UiRect>(rect_storage);
	civ3::storage_t<uint32_t> detail_storage{};
	const gaddr<uint32_t> detail = civ3::local_view<uint32_t>(detail_storage).ptr();
	const auto city = [&] { return City(self.city()); };
	if (!controls(city())) return;
	civ3::engine::tooltip_hide();
	// The screen's middle's offset, where its parts are drawn.
	const int32_t left = (civ3::the_scenario().screen_width() - self.background().width()) / 2;
	const int32_t top = (civ3::the_scenario().screen_height() - self.background().height()) / 2;
	const int32_t region = region_map_at(self.window().regions(), x, y, detail, gaddr<uint32_t>(nullptr));
	const auto pedia = [&](gaddr<const char> key) { open_pedia(key); };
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
	if (in_rect(depth, citizens, x, y)) {
		const uint32_t index = u32(city_citizen_at(City(self.city()), x, y, civ3::cast<UiRect>(citizens)));
		id_list::object(city().citizens(), s32(index));
		return pedia(::source_literals::str_gcon_moods.ptr());
	}
	if (in_rect(depth, self.units_box(), x, y)) {
		const int32_t row = city_form_unit_row_at(self, x, y);
		if (row >= 0) {
			city_form_unit_menu(self, x, y, self.first_unit_row() + row);
			return;
		}
	}
	if (in_rect(depth, self.culture_box(), x, y)) pedia(::civ3::source_literals::str_gcon_culture.ptr());
	const auto box = [&](int32_t l, int32_t t, int32_t r, int32_t b) {
		rect.left() = l;
		rect.top() = t;
		rect.right() = r;
		rect.bottom() = b;
		return in_rect(depth, rect, x, y);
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
	if (in_rect(depth, self.hurry_box(), x, y)) pedia(::source_literals::str_gcon_hurry_production.ptr());
}

void city_form_unit_menu(CityForm self, int32_t x, int32_t y, int32_t row) {
	// The context menu and the slot of the units' walk on the tile, locals
	// whose addresses the original passes on.
	civ3::storage_t<ContextMenu> menu_storage{};
	const ContextMenu menu = civ3::local_view<ContextMenu>(menu_storage);
	civ3::storage_t<int32_t> slot_storage{};
	Local<int32_t> slot = civ3::local_view<int32_t>(slot_storage);
	const auto city = [&] { return City(self.city()); };
	context_menu_construct(menu);
	get_popup_form();
	const int32_t units = map::count_units_at(int32_t{city().x()}, int32_t{city().y()}, 0u, -1, -1, -1);
	if (units == 0 || row > units - 1) {
		context_menu_destruct(menu);
		return;
	}
	// The unit of the row: the tile's `row`th unit of the list, or where the
	// walk finds none, the slot it ends on taken for one.
	const Map map = the_map();
	const int32_t cx = city().x(), cy = city().y();
	Unit unit(0);
	bool found = false;
	if (map::in_bounds(map, cx, cy)) {
		const int32_t index = static_cast<int32_t>((u32(map.width() >> 1) * u32(cy) + ((u32(cx) & 0xffff) >> 1)) & 0xffff);
		const Tile tile = map::tile(map, index);
		const uint32_t first = static_cast<uint32_t>(tile.get_unit());
		int32_t id = tile_units::get(the_tile_units(), s32(first), slot.ptr());
		int32_t k = 0;
		while (id != -1) {
			const Unit object = Unit(the_unit_list().object(id).as<Unit>());
			if (object) {
				if (k == row) {
					unit = object;
					found = true;
					break;
				}
				++k;
			}
			const TileUnits list = the_tile_units();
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
	if (!found) unit = civ3::Word(slot.get()).view<Unit>();
	context_menu_create(menu, nullptr);
	if (!units::containing_army(unit)) {
		bool any = false;
		int32_t items = 0;
		const auto add = [&](int32_t id, gaddr<char> text) {
			context_menu_add_item(menu, id, text.as<int8_t>(), false, Sprite::none());
		};
		const auto can = [&](uint32_t command) { return units::can_perform_command(unit, command); };
		// Woken where it sleeps or fortifies or is not the unit chosen;
		// fortified; disbanded; upgraded, named with its new type.
		if (unit.state() != 0 || civ3::the_main_screen().current_unit().get() != unit) {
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
			if (any) context_menu_add_separator(menu, separator);
			const auto append = [&](gaddr<const char> text) {
				civ3::bytes_of(civ3::temp_str()).strcat(Bytes(text));
			};
			civ3::temp_str().bytes()[0] = 0;
			append(self.garrison_texts()[4].get());
			append(::civ3::source_literals::str_space.ptr());
			const int32_t type = s32(static_cast<uint32_t>(civ3::units::upgrade_type(unit)));
			append(civ3::the_scenario().unit_types()[u32(type)].name().ptr());
			add(upgrade, civ3::temp_str().ptr());
			++items;
		}
		if (items) {
			context_menu_open(menu, x, y, 0);
			const int32_t chosen = context_menu_chosen(menu);
			if (chosen < ContextMenu::capacity && chosen >= 0) {
				const auto issue = [&](uint32_t command) {
					main_screen_issue_command(the_main_screen(), command, unit);
				};
				switch (menu.items()[u32(chosen)].id()) {
				case wake:
					if (multiplayer())
						net::unit_wake(the_mp_object(), unit);
					else
						civ3::units::select(unit);
					break;
				case fortify:
					if (multiplayer())
						net::send_unit_command(the_mp_object(), unit.id(), fortify_command);
					else
						issue(fortify_command);
					break;
				case disband:
					if (multiplayer()) {
						if (yes(static_cast<uint32_t>(civ3::ui::main_screen_confirm_disband(civ3::the_main_screen(), unit))))
							net::send_unit_command(the_mp_object(), unit.id(), disband_command);
					} else {
						issue(disband_command);
						// Its rows back to the first, as the scroll bar's change
						// to 0 would.
						self.scroll_units(0, 0);
					}
					break;
				case upgrade:
					if (multiplayer()) {
						if (yes(static_cast<uint32_t>(civ3::ui::main_screen_confirm_upgrade(civ3::the_main_screen(), unit))))
							net::send_unit_command(the_mp_object(), unit.id(), upgrade_command);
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
	self.as<::civ3::Window>().paint();
	context_menu_destruct(menu);
}

void city_form_improvement_popup(CityForm self, int32_t building) {
	// The context menu, the popup of the sale's question and the pointer's
	// place, locals whose addresses the original passes on.
	civ3::storage_t<ContextMenu> menu_storage{};
	const ContextMenu menu = civ3::local_view<ContextMenu>(menu_storage);

	civ3::storage_t<int32_t> pointer_y_storage{};
	civ3::storage_t<int32_t> pointer_x_storage{};
	const Local<int32_t> pointer_x = civ3::local_view<int32_t>(pointer_x_storage), pointer_y = civ3::local_view<int32_t>(pointer_y_storage);
	civ3::storage_t<GamePopup> popup_storage{};
	const GamePopup popup = civ3::local_view<GamePopup>(popup_storage);
	const auto label = [&](uint32_t offset) {
		return civ3::engine::text_buffer_check_ptr(civ3::the_text_buffer(), civ3::text_labels()[offset / sizeof(uint32_t)].get());
	};
	const auto add = [&](int32_t id, gaddr<char> text) {
		context_menu_add_item(menu, id, text.as<int8_t>(), false, Sprite::none());
	};
	const Civilopedia pedia = civ3::the_civilopedia();
	// A choice of "Civilopedia: <name>", the name the improvement's or the
	// Civilopedia entry's of a key.
	const auto pedia_choice = [&](int32_t id, gaddr<const char> name) {
		civ3::crt::format(civ3::temp_str().ptr(), ::source_literals::str_s_colon_s.ptr(), civ3::crt::string_arg(label(labels::civilopedia)), civ3::crt::string_arg(name));
		add(id, civ3::temp_str().ptr());
	};
	const auto entry_name = [&](gaddr<const char> key) {
		civ3::temp_str().bytes()[0] = 0;
		const int32_t entry = s32(static_cast<uint32_t>(civ3::ui::civilopedia_find_key(civ3::the_civilopedia(), key)));
		// The entries' array of pointers.
		const CivilopediaEntry e = pedia.entry(entry);
		return civilopedia_entry_name(e);
	};
	context_menu_construct(menu);
	context_menu_create(menu, nullptr);
	const uint32_t b = u32(building);
	if (yes(static_cast<uint32_t>(civ3::cities::has_unprotected_improvement(civ3::City(self.city()), static_cast<int32_t>(b))))) add(sell, label(labels::sell));
	const auto record = [&] { return civ3::the_scenario().buildings()[b]; };
	civ3::temp_str().bytes()[0] = 0;
	civ3::crt::format(civ3::temp_str().ptr(), ::source_literals::str_s_colon_s.ptr(), civ3::crt::string_arg(label(labels::civilopedia)), civ3::crt::string_arg(record().name().ptr()));
	add(improvement_entry, civ3::temp_str().ptr());
	if (record().happy_all_cities() > 0 || record().happy() > 0)
		pedia_choice(happy_faces_entry, entry_name(::civ3::source_literals::str_gcon_happy_faces.ptr()));
	if (record().maintenance() > 0) pedia_choice(maintenance_entry, entry_name(::civ3::source_literals::str_gcon_maintenance.ptr()));
	if (record().culture() > 0) pedia_choice(culture_entry, entry_name(::civ3::source_literals::str_gcon_culture.ptr()));
	civ3::engine::window_from_pointer(self.as<civ3::Window>(), pointer_x.ptr(), pointer_y.ptr());
	context_menu_open(menu, pointer_x.get(), pointer_y.get(), 0);
	const int32_t chosen = context_menu_chosen(menu);
	if (chosen < ContextMenu::capacity && chosen >= 0) {
		switch (menu.items()[u32(chosen)].id()) {
		case sell: {
			// Its sale, when the player answers the question's first choice.
			construct_game_popup(popup);
			const int32_t gold = cities::improvement_gold(City(self.city()), b);
			engine::text_param_int(0, gold);
			const int32_t shields = cities::improvement_shields(City(self.city()), b);
			engine::text_param_int(1, shields);
			popup.as<Popup>().set_script_text(civ3::script_path().ptr(), ::source_literals::str_improvement_scrap.ptr(), -1, 0, 0, 0);
			if (popup_show(popup.popup(), 0, 0) == 0) {
				if (multiplayer())
					mp_send_sell_improvement(the_mp_object(), City(self.city()).id(), building, 1u);
				else
					cities::sell_improvement(City(self.city()), building, 1u);
				self.as<::civ3::Window>().refresh();
			}
			constexpr GamePopupInlines inlines{Inline::once, Inline::all, Inline::all, Inline::once, Inline::once};
			destruct_game_popup<inlines>(popup);
			break;
		}
		case improvement_entry: {
			civ3::engine::tooltip_hide();
			const uint32_t kind = civ3::biq::building::civilopedia_kind(b);
			const int32_t link = civilopedia_link(pedia, building, s32(kind));
			civilopedia_show_entry(pedia, link, uint8_t{1});
			break;
		}
		case happy_faces_entry: open_pedia(::civ3::source_literals::str_gcon_happy_faces.ptr()); break;
		case culture_entry: open_pedia(::civ3::source_literals::str_gcon_culture.ptr()); break;
		case maintenance_entry: open_pedia(::civ3::source_literals::str_gcon_maintenance.ptr()); break;
		default: break;
		}
	}
	context_menu_destruct(menu);
}

} // namespace civ3::ui

namespace {

// The player's city, or another's outside a network game with the debug
// bits' 4, of the city the screen shows.
bool controls_shown() {
	const civ3::City city(civ3::the_city_form().city().get());
	if (city.owner() == static_cast<uint32_t>(civ3::the_main_screen().screen_player().get())) return true;
	const auto multiplayer = [&] { return static_cast<uint8_t>(civ3::net::is_multiplayer()) != 0; };
	if (multiplayer()) return false;
	civ3::Game game = civ3::the_game();
	if (multiplayer()) game.debug_bits() &= ~0x0cu;
	return (game.debug_bits() & 4) == 4;
}

} // namespace

// The improvements list's click (its form's slot 0x80, `this` its form): the
// popup of the row's improvement.
void civ3::ui::improvements_list_click(const Form form, uint32_t, uint32_t) {
	if (!controls_shown()) return;
	const civ3::TaggedListBox list = civ3::containing<civ3::TaggedListBox>(form, civ3::TaggedListBox::form_at);
	const int32_t id = civ3::ui::list_box_selected_id(list.box().base());
	civ3::ui::city_form_improvement_popup(civ3::the_city_form(), id);
	return;
}
// The production button's right click (its slot 0x80): its tip at once,
// then the Civilopedia's entry of what the city builds.
uint32_t civ3::ui::city_production_button_right_click(Button button, uint32_t x, uint32_t y) {
	if (!controls_shown()) return 0u;
	civ3::ui::button_show_tip_now(button.as<civ3::Control>(), static_cast<int32_t>(x), static_cast<int32_t>(y));
	const civ3::City city(civ3::the_city_form().city().get());
	const civ3::CityOrder order = city.order();
	const civ3::Civilopedia pedia = civ3::the_civilopedia();
	if (order.type() == civ3::City::improvement) {
		const gaddr<char> key = civ3::the_scenario().buildings()[static_cast<uint32_t>(order.id())].civilopedia().ptr();
		civ3::ui::civilopedia_open(pedia, key, uint8_t{1});
		return 0u;
	}
	if (order.type() == civ3::City::unit) {
		const gaddr<char> key = civ3::the_scenario().unit_types()[static_cast<uint32_t>(order.id())].civilopedia_entry().ptr();
		civ3::ui::civilopedia_open(pedia, key, uint8_t{1});
		return 0u;
	}
	return 0u;
}

