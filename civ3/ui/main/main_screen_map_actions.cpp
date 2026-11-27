#include "civ3/ui/main_screen.h"

#include "civ3/crt/runtime.h"
#include "civ3/crt/strings.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/files.h"
#include "civ3/engine/snippets.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/text.h"
#include "civ3/engine/timer.h"
#include "civ3/engine/window.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/biq/terrain.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/labels.h"
#include "civ3/game/map.h"
#include "civ3/game/map_yields.h"
#include "civ3/game/paths.h"
#include "civ3/game/player.h"
#include "civ3/game/prefs.h"
#include "civ3/game/scenario.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/game/unit_state.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/guest/native.h"
#include "civ3/guest/override.h"
#include "civ3/net/layer_globals.h"
#include "civ3/net/multiplayer.h"
#include "civ3/net/screen_views.h"
#include "civ3/net/senders.h"
#include "civ3/source_literals.h"
#include "civ3/ui/aerial_view.h"
#include "civ3/ui/advisor_espionage.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/context_menu.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/front_end.h"
#include "civ3/ui/game_menu.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/governor.h"
#include "civ3/ui/map_renderer.h"
#include "civ3/ui/palace_view.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/source_literals.h"
#include "civ3/ui/ui_styles.h"
#include "platform/input.h"
#include "platform/timer.h"

#include <cstring>

namespace {
namespace source_literals {

CIV3_STRING(str_confirm_abandon_city, "CONFIRM_ABANDON_CITY");
CIV3_STRING(str_debug_unit, "EDITORUNIT");
CIV3_STRING(str_editor_who, "EDITORWHO");
CIV3_STRING(str_mp_abandon_city_timer, "MP_ABANDON_CITY_TIMER");
CIV3_STRING(str_rename_city, "RENAME_CITY");
CIV3_STRING(str_tile_info_pcx, "art\\TileInfo.pcx");

} // namespace source_literals
} // namespace

namespace civ3::ui {
namespace {

CIV3_GLOBAL(popup_player_list, popup_player_list, uint32_t);
CIV3_GLOBAL(debug_unit_type, debug_unit_type, int32_t);
CIV3_GLOBAL(debug_unit_all, debug_unit_all, uint32_t);
CIV3_GLOBAL_INIT(debug_unit_experience, debug_unit_experience, int32_t, 1);
CIV3_GLOBAL(cursor_images_hot_x, cursor_images_hot_x, int32_t);
CIV3_GLOBAL(cursor_images_hot_y, cursor_images_hot_y, int32_t);
CIV3_GLOBAL(menu_font, menu_font, gaddr<DrawingFont>);
CIV3_GLOBAL(governor_city, governor_city, int32_t);
CIV3_GLOBAL(editor_cursor_images, cursor_images, embed<Sprite>[10]);
CIV3_GLOBAL(the_menu_unit_items, menu_unit_items, MenuUnitItems);
CIV3_GLOBAL(unit_menu_palette, menu_item_colors, uint32_t[2]);

struct TileInfoLayout {
	embed<Form> form;
	embed<Sprite> background;
	embed<Button> close_button;
};
struct TileInfo : View<TileInfo, TileInfoLayout> {
	using View::View;
	CIV3_FIELDS(form, background, close_button)
};
CIV3_GLOBAL(the_tile_info, tile_info, TileInfo);

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }

biq::UnitType type_of(Unit u) {
	return civ3::the_scenario().unit_types()[u32(u.type())];
}

gaddr<char> type_name(int32_t type) {
	return the_scenario().unit_types()[u32(type)].name().ptr();
}

constexpr uint32_t reveal_all = 0x08;

bool reveals_all() {
	const Game game = the_game();
	if (civ3::net::is_multiplayer()) game.debug_bits() &= ~Game::debug_bits_cleared_in_multiplayer;
	return (game.debug_bits() & reveal_all) != 0;
}

constexpr uint32_t none = 0xffffffffu;

} // namespace

void main_screen_right_click_tile(MainScreen self, int32_t x, int32_t y, int32_t sx, int32_t sy) {
	const City city = map::city_at(x, y);
	const Unit unit = civ3::ui::main_screen_unit_at(self, x, y, Unit::none());
	const bool own_city = city && (city.owner() == self.screen_player() || reveals_all());
	bool known_unit = false;
	if (unit) {
		const int32_t p = self.screen_player();
		known_unit = reveals_all();
		if (!known_unit) {
			const Unit u = unit;
			uint32_t seen = 0;
			for (uint32_t k = 0; k < 3; ++k) seen |= map::tile_at(u.x(), u.y()).visible()[k];
			seen |= map::tile_at(u.x(), u.y()).visible_by_recon();
			const uint32_t bit = 1u << (static_cast<uint32_t>(player(u32(p)).id().get()) & 31);
			known_unit = (seen & bit) || static_cast<uint8_t>(civ3::units::owner_on_military_map_of(unit, p));
		}
	}
	const bool shift = (platform::input::asynchronous_key_state(0x10) >> 8) & 0xff;
	if (shift && own_city)
		civ3::ui::main_screen_production_menu(self, city, sx, sy);
	else if (own_city || known_unit)
		main_screen_open_right_click_menu(self, x, y, sx, sy);
	else
		open_tile_info(the_tile_info().as<Form>(), sx, sy, self.screen_player().get());
	right_click_scroll().reset();
}

// 0x004e3680
void main_screen_debug_key(MainScreen self) {
	civ3::storage_t<GamePopup> popup_storage{};
	const GamePopup popup = civ3::local_view<GamePopup>(popup_storage);
	civ3::storage_t<int32_t> tile_x_storage{};
	civ3::storage_t<int32_t> player_at_storage{};
	const Local<int32_t> player_at = civ3::local_view<int32_t>(player_at_storage), tile_x = civ3::local_view<int32_t>(tile_x_storage);
	const Popup p = popup.as<Popup>();
	ui::construct_game_popup(popup);
	player_at.set(self.screen_player().get());
	// A choice of each name of a table, the one of `chosen` selected.
	const auto choose_from = [&](gaddr<const char> names, uint32_t stride, int32_t count, int32_t chosen) {
		for (int32_t k = 0; k < count; ++k) {
			civ3::temp_str().bytes()[0] = 0;
			civ3::bytes_of(temp_str()).strcpy(Bytes(names + static_cast<int32_t>(stride * u32(k))));
			popup_add_choice(p.choices(), civ3::temp_str().ptr().as<const char>(), k);
			if (k == chosen) p.preset() = k;
		}
	};
	for (;;) {
		popup_player_list() = 6;
		popup_form_set_text(p, civ3::script_path().ptr().as<const char>(), ::source_literals::str_debug_unit.ptr().as<const char>(), -1, nullptr, Popup::cancel, nullptr);
		const Scenario scenario = the_scenario();
		for (int32_t t = 0; t < static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario().unit_type_count().get())); ++t) {
			civ3::temp_str().bytes()[0] = 0;
			civ3::bytes_of(temp_str()).strcpy(civ3::bytes_of(scenario.unit_types()[u32(t)].name()));
			popup_add_choice(p.choices(), civ3::temp_str().ptr().as<const char>(), t);
			if (t == debug_unit_type().get()) p.preset() = t;
		}
		const int32_t chosen = popup_show(p, 0, 0);
		popup_player_list() = 0;
		if (chosen < 0) {
			ui::destroy_game_popup(popup);
			return;
		}
		debug_unit_type() = chosen;
		switch (p.unknown_1fd8()) {
		case 1:
			// All: the toggle of every player's [guess].
			debug_unit_all() = debug_unit_all().get() == 0;
			continue;
		case 2: {
			const int32_t who = civ3::ui::main_screen_choose_player(self, player_at.get(), 0);
			if (who >= 0) player_at.set(who);
			continue;
		}
		case 3:
			civ3::ui::popup_clear_choices(popup.as<civ3::Popup>(), 0, 0);
			popup_player_list() = 6;
			choose_from(civ3::the_scenario().experience().get().as<const char>() + 4, 0x2c, 4,
			            debug_unit_experience().get());
			debug_unit_experience() = popup_show(p, 0, 0);
			continue;
		}
		// The unit to create, which the mode's click on a tile makes.
		self.debug_type() = chosen;
		self.debug_player() = player_at.get();
		self.debug_experience() = debug_unit_experience().get();
		constexpr int32_t create_unit = 12;
		if (self.mode() != create_unit) {
			self.mode() = create_unit;
			self.mode_5() = 0;
			engine::window_set_cursor_image(self.as<Window>(), editor_cursor_images()[0].ptr(), cursor_images_hot_x().get(), cursor_images_hot_y().get());
			civ3::engine::cursor_update();
		}
		self.unknown_4ed4() = -1;
		if (static_cast<uint32_t>(civ3::ui::main_screen_tile_from_point(self, self.mouse_x(), self.mouse_y(), tile_x.ptr(), player_at.ptr()))) {
			civ3::ui::main_screen_mode_target(self, tile_x.get(), player_at.get());
			if (self.mode() && self.mode() != MainScreen::mode_7f00) civ3::ui::main_screen_mode_path(self);
		}
		ui::game_popup_destruct(popup);
		return;
	}
}

// 0x004e6db0
void main_screen_perform_action(MainScreen self, int32_t mode, int32_t x, int32_t y) {
	civ3::storage_t<gaddr<Unit>> pad_storage{};
	const auto multiplayer = [&] { return static_cast<uint8_t>(civ3::net::is_multiplayer()) != 0; };
	const auto id = [&] { return u32(Unit(self.current_unit()).id()); };
	const auto cur = [&] { return Unit(self.current_unit()); };
	if (self.current_unit()) {
		bool done = true;
		switch (mode) {
		case 1: {
			const int32_t n = civ3::map::neighbor_index(the_map(), cur().x(), cur().y(), x, y, 9);
			if (n == -1) {
				if (multiplayer()) {
					net::send_goto(the_mp_object(), Unit(self.current_unit()), x, y);
				} else {
					const Unit u = cur();
					units::set_state(u, 0x10);
					u.goto_x() = x;
					u.goto_y() = y;
				}
			} else if (multiplayer()) {
				net::send_battle(the_mp_object(), Unit(civ3::the_main_screen().current_unit().get()), n);
			} else {
				civ3::ui::main_screen_move_unit(self, civ3::Unit(self.current_unit()), n, 0);
			}
			break;
		}
		case 4:
			if (multiplayer()) net::send_air_action(the_mp_object(), id(), x, y, 0);
			else units::airdrop(cur(), x, y);
			break;
		case 2: case 3: case 14: {
			const uint32_t kind = mode == 2 ? 0x11 : mode == 3 ? 0x12 : 0x13;
			if (multiplayer()) net::send_unit_target(the_mp_object(), id(), x, y, kind);
			else civ3::ui::main_screen_unit_target(self, civ3::Unit(self.current_unit()), x, y, static_cast<int32_t>(kind));
			break;
		}
		case 6:
			if (multiplayer()) net::send_bombard(the_mp_object(), id(), x, y, 0);
			else civ3::units::bombard(civ3::Unit(self.current_unit()), x, y);
			break;
		case 7:
			if (multiplayer()) net::send_air_action(the_mp_object(), id(), x, y, 1);
			else civ3::units::bombard(civ3::Unit(self.current_unit()), x, y);
			break;
		case 8: case 9: case 10: case 11:
			if (multiplayer()) {
				net::send_air_action(the_mp_object(), id(), x, y, mode - 6);
			} else if (mode == 8) {
				units::airlift(cur(), x, y);
			} else if (mode == 9) {
				units::air_recon(cur(), x, y);
			} else if (mode == 10) {
				units::rebase(cur(), x, y);
			} else {
				units::precision_strike(cur(), x, y);
			}
			break;
		case 15:
			if (multiplayer()) net::send_bombard(the_mp_object(), id(), x, y, 1);
			else civ3::ui::main_screen_unit_action(self, civ3::Unit(self.current_unit()), x, y, 0x1f);
			break;
		case 16: case 17:
			if (multiplayer())
				net::send_air_action(the_mp_object(), id(), x, y, mode - 10);
			else
				civ3::ui::main_screen_unit_action(self, civ3::Unit(self.current_unit()), x, y, mode == 16 ? 0x20 : 0x21);
			break;
		case 18: case 19:
			if (multiplayer())
				net::send_join(the_mp_object(), id(), x, y, mode - 18, self.joining_ctrl());
			else if (mode == 18)
				main_screen_join(self, cur(), x, y, self.joining_ctrl().get());
			else
				main_screen_join_air(self, cur(), x, y, self.joining_ctrl().get());
			break;
		case 22: {
			// The telepad found into the slot of `mode`, where the
			// originals have it.
			const Ptr<Unit> pad = civ3::local_view<gaddr<Unit>>(pad_storage);
			pad.set(nullptr);
			if (!units::find_telepad(cur(), x, y, true, pad.ptr())) break;
			if (multiplayer())
				net::send_teleport(the_mp_object(), Unit(self.current_unit()), *pad, x, y);
			else
				civ3::units::teleport_by(civ3::Unit(self.current_unit()), *pad, x, y);
			break;
		}
		default:
			done = false;
		}
		if (done) {
			civ3::cast<::civ3::Window>(self.main_gui()).refresh();
			return;
		}
	}
	const auto city = [&] { return find_city(the_city_list(), self.mode_city()); };
	switch (mode) {
	case 12: {
		if (multiplayer()) break;
		const Game game = the_game();
		if (multiplayer()) game.debug_bits() &= ~Game::debug_bits_cleared_in_multiplayer;
		if ((game.debug_bits() & 4) != 4) break;
		if ((platform::input::asynchronous_key_state(0x10) >> 8) & 0xff) break;
		if ((platform::input::asynchronous_key_state(0x11) >> 8) & 0xff) break;
		if (multiplayer())
			net::send_create_unit(the_mp_object(), self.debug_player(), self.debug_type(), self.debug_experience(), x, y);
		else
			civ3::ui::main_screen_create_unit(self, x, y);
		break;
	}
	case 20:
		if (multiplayer()) {
			net::send_city_rally(the_mp_object(), self.mode_city(), x, y);
		} else if (const City at = city()) {
			at.rally_x() = static_cast<int16_t>(x);
			at.rally_y() = static_cast<int16_t>(y);
		}
		break;
	case 21: {
		const City at = city();
		if (multiplayer()) net::send_landmass_rally(the_mp_object(), at.id().get(), x, y);
		else civ3::cities::set_landmass_rally(at, x, y);
		break;
	}
	default:
		return;
	}
	civ3::the_animator().keep_cursor() = 1;
	civ3::cast<::civ3::Window>(self.main_gui()).refresh();
}

// 0x004e8850
void main_screen_open_right_click_menu(MainScreen self, int32_t x, int32_t y, int32_t sx, int32_t sy) {
	civ3::storage_t<int32_t> next_storage{};
	const Local<int32_t> next = civ3::local_view<int32_t>(next_storage);
	civ3::storage_t<MenuUnitItem> blank_storage{};
	const MenuUnitItem blank = civ3::local_view<MenuUnitItem>(blank_storage);
	civ3::storage_t<char[4]> digits_storage{};
	const gaddr<char> digits = civ3::local_view<char[4]>(digits_storage).ptr();
	civ3::storage_t<GamePopup> rename_popup_storage{};
	const Popup rename_popup = civ3::local_view<GamePopup>(rename_popup_storage).popup();
	civ3::storage_t<GamePopup> abandon_popup_storage{};
	const Popup abandon_popup = civ3::local_view<GamePopup>(abandon_popup_storage).popup();
	const ContextMenu menu = civ3::the_right_click_menu();
	const Game game = the_game();
	const IdList units = the_unit_list();
	const MenuUnitItems items = the_menu_unit_items();
	const auto multiplayer = [&] { return static_cast<uint8_t>(civ3::net::is_multiplayer()) != 0; };
	const auto type_count = [&] { return static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario().unit_type_count().get())); };
	const auto label = [&](uint32_t offset) {
		return civ3::engine::text_buffer_check_ptr(civ3::the_text_buffer(), text_labels()[offset / sizeof(uint32_t)].get());
	};
	const auto append = [&](gaddr<const char> text) {
		civ3::bytes_of(temp_str()).strcat(Bytes(text));
	};
	const auto number = [&](int32_t v) {
		civ3::crt::write_decimal(digits.as<char>(), v);
		append(digits);
	};
	const auto clear = [&] { civ3::temp_str().bytes()[0] = 0; };
	const auto add = [&](int32_t id) {
		context_menu_add_item(menu, id, civ3::temp_str().ptr().as<int8_t>(), false, civ3::Sprite::none());
	};
	const auto add_colored = [&](int32_t id, uint32_t colored) {
		civ3::ui::context_menu_add_item_and_set_color(menu, id, civ3::temp_str().ptr().as<int8_t>(), static_cast<int32_t>(colored));
	};
	const auto separator = [&] { context_menu_add_separator(menu, 0); };
	// The units of the tile of `u`, by the walk the originals inline, but
	// `u` and those the main screen hides.
	const auto others = [&](Unit u, auto&& each) {
		for (auto id = civ3::map::first_unit_at(u.x(), u.y(), next.ptr());
		     id != -1;
		     id = tile_units::get(the_tile_units(), next.get(), next.ptr())) {
			const Unit v = Unit(units.object(id).as<Unit>());
			if (v && v != u && !civ3::ui::main_screen_hides_unit(self, v))
				each(v);
		}
	};
	const auto item_at = [&](uint32_t k) { return items.first()[k]; };
	const auto item_count = [&] {
		const gaddr<MenuUnitItem> begin = items.first().get();
		return begin ? static_cast<uint32_t>(items.last().get().elements_since(begin)) : 0u;
	};

	const City city = map::city_at(x, y);
	Unit unit = civ3::ui::main_screen_unit_at(self, x, y, Unit::none());
	bool city_menu = false;
	if (city) {
		city_menu = city.owner() == self.screen_player();
		if (!city_menu) {
			if (multiplayer()) game.debug_bits() &= ~Game::debug_bits_cleared_in_multiplayer;
			city_menu = (game.debug_bits() & reveal_all) == reveal_all;
		}
	}
	bool shows_units = false;
	if (unit) {
		const Unit u = unit;
		const int32_t p = self.screen_player();
		shows_units = static_cast<uint8_t>(civ3::game::has_debug_bit(the_game(), reveal_all)) ||
		              static_cast<uint8_t>(civ3::players::sees_tile(player(u32(p)), u.x(), u.y())) ||
		              static_cast<uint8_t>(civ3::units::owner_on_military_map_of(unit, p));
	}
	// The types of the units listed, whose Civilopedia entries it offers: a
	// strategy's under its base type.
	gaddr<void> types = nullptr;
	if (type_count()) types = civ3::crt::operator_new(u32(type_count()));
	for (int32_t i = 0; i < type_count(); ++i) Bytes(types).at<uint8_t>(u32(i)) = 0;
	self.units_listed() = 0;

	for (;;) {
		civ3::ui::context_menu_create(menu, nullptr);
		context_menu_add_item(menu, 1, label(labels::terrain_info).as<int8_t>(), false, civ3::Sprite::none());
		if (shows_units) {
			separator();
			int32_t n = 1;
			others((civ3::ui::main_screen_unit_at(self, x, y, Unit::none())),
			       [&](Unit) { ++n; });
			civ3::ui::menu_unit_items_erase(items, items.first().get(), items.last().get());
			civ3::ui::menu_unit_item_construct(blank, civ3::Unit::none());
			civ3::ui::menu_unit_items_resize(items, u32(n + 1), blank);
			for (gaddr<MenuUnitItem> e = items.first(); e != items.last().get(); e = e.plus(1))
				civ3::ui::menu_unit_item_construct(MenuUnitItem(e), civ3::Unit::none());
			unit = civ3::ui::main_screen_unit_at(self, x, y, Unit::none());
			gaddr<MenuUnitItem> e = items.first();
			civ3::ui::menu_unit_item_construct(MenuUnitItem(e), unit);
			e = e.plus(1);
			others(unit, [&](Unit v) {
				civ3::ui::menu_unit_item_construct(MenuUnitItem(e), v);
				e = e.plus(1);
			});
			// Ordered by a bubble sort, the blank items last.
			bool swapped = true;
			for (uint32_t pass = 0; pass < item_count() && swapped; ++pass) {
				swapped = false;
				for (uint32_t i = 0; i + 1 < item_count(); ++i) {
					const MenuUnitItem a = item_at(i), b = item_at(i + 1);
					if (!civ3::ui::menu_unit_item_before(a, b)) continue;
					swapped = true;
					const gaddr<Unit> u = a.unit();
					const int32_t d = a.depth();
					const uint8_t in_army = a.in_army(), colored = a.colored(), idle = a.idle();
					a.unit() = b.unit().get();
					a.depth() = b.depth().get();
					a.in_army() = b.in_army().get();
					a.colored() = b.colored().get();
					a.idle() = b.idle().get();
					b.unit() = u;
					b.depth() = d;
					b.in_army() = in_army;
					b.colored() = colored;
					b.idle() = idle;
				}
			}
			int32_t wake = 0, fortify = 0, transported = 0;
			menu_font() = civ3::ui::font_get(0xe, 1).ptr();
			// The coloured items' colours [guess: red], RGB555's: the original
			// asks jgl's IsRGB565 (slot 0xb4), which answers 0
			// (jgl/include/jgl/surface.h, SurfaceFormat).
			unit_menu_palette()[1] = 0xffffffffu;
			unit_menu_palette()[0] = 0x80007c00u;
			for (int32_t k = 0; k < n; ++k) {
				const MenuUnitItem item = item_at(u32(k));
				const Unit v(item.unit());
				if (!v) continue;
				const int32_t base = type_of(v).base_type();
				Bytes(types).at<uint8_t>(u32(base != -1 ? base : v.type())) = 1;
				self.units_listed() = 1;
				civ3::ui::menu_unit_item_write_text(item);
				const uint32_t colored = item.colored() || v.captive_race() != -1;
				const int32_t id = plus(plus(type_count(), v.id()), 0x13);
				add_colored(id, colored);
				if (item.in_army()) civ3::ui::context_menu_disable_item(menu, id);
				if (v.owner() != self.screen_player()) continue;
				if (item.idle()) ++fortify;
				else if (item.depth() > 0) transported += !item.in_army();
				else ++wake;
			}
			if (wake > 1) {
				clear();
				append(label(labels::wake_all));
				append(::civ3::source_literals::str_space.ptr());
				append(::civ3::source_literals::str_open_paren.ptr());
				number(wake);
				append(::civ3::source_literals::str_space.ptr());
				append(label(labels::units));
				append(::civ3::source_literals::str_close_paren.ptr());
				add_colored(2, 0);
			}
			if (fortify > 1) {
				clear();
				append(::civ3::source_literals::str_space.ptr());
				append(label(labels::fortify_all));
				append(::civ3::source_literals::str_space.ptr());
				append(::civ3::source_literals::str_open_paren.ptr());
				number(fortify);
				append(::civ3::source_literals::str_space.ptr());
				append(label(labels::units));
				append(::civ3::source_literals::str_close_paren.ptr());
				add_colored(4, 0);
			}
			if (transported > 1) {
				clear();
				append(label(labels::wake_transported));
				append(::civ3::source_literals::str_open_paren.ptr());
				number(transported);
				append(::civ3::source_literals::str_close_paren.ptr());
				add_colored(3, 0);
			}
		}
		if (city_menu) {
			const gaddr<char> name = city.name().ptr();
			const auto item = [&](int32_t id, uint32_t offset) {
				clear();
				append(label(offset));
				add(id);
			};
			separator();
			clear();
			append(label(labels::zoom));
			append(::civ3::source_literals::str_space.ptr());
			append(label(labels::to));
			append(::civ3::source_literals::str_space.ptr());
			append(name);
			add_colored(5, 0);
			clear();
			append(label(labels::rename));
			append(::civ3::source_literals::str_space.ptr());
			append(name);
			add(6);
			if (!civ3::the_scenario().game_setup().unknown_1a72().get()) item(7, labels::aerial_view);
			separator();
			if (city.status() & 1) item(8, labels::disorder_report);
			item(9, labels::change_production);
			item(10, labels::hurry_production);
			if (civ3::cities::can_draft(city, civ3::Citizen(0))) item(11, labels::draft_citizen);
			if (civ3::cities::can_conduct_espionage(city)) item(12, labels::conduct_espionage);
			item(13, labels::contact_governor);
			item(14, labels::set_rally_point);
			item(15, labels::set_continental_rally_point);
			// A rally point, read as words, where both are set.
			if (static_cast<int16_t>(city.rally_x()) != -1 && static_cast<int16_t>(city.rally_y()) != -1) item(16, labels::clear_rally_point);
			item(17, labels::clear_continental_rally_point);
			// Abandon City: unless the game's rules have 0x400 [guess: one
			// city challenge], where the player has another city or a unit
			// that can found one.
			if (!(game.flags() & 0x400)) {
				const int32_t p = self.screen_player();
				// The player's city count, at players_city_count, which
				// the tester places apart from the players as the original
				// reads it there.
				bool can = player(u32(p)).city_count() != 1;
				for (int32_t id = 0, last = units.last(); !can && id <= last; ++id) {
					const Unit v(units.object(id).as<Unit>());
					can = v && v.owner() == p && ((type_of(v).actions()[biq::UnitType::worker_actions] >> 1) & 1);
				}
				if (can) item(18, labels::abandon_city);
			}
		}
		if (self.units_listed()) {
			separator();
			for (int32_t i = 0; i < type_count(); ++i) {
				if (!Bytes(types).at<uint8_t>(u32(i)).get()) continue;
				clear();
				append(label(labels::civilopedia_entry_for));
				append(::civ3::source_literals::str_space.ptr());
				append(type_name(i));
				add_colored(plus(i, 0x13), 0);
			}
		}
		// A long menu in columns [guess].
		if (menu.count() > 0x2a) civ3::ui::context_menu_split(menu, 0, menu.count() - 1, 0x2a);
		context_menu_open(menu, sx, sy, 0);
		int32_t chosen = menu.chosen();
		if (chosen != -1 && (menu.items()[u32(chosen)].flags() & MenuItem::submenu)) chosen = -1;
		const int32_t id = chosen < ContextMenu::capacity && chosen >= 0 ? menu.items()[u32(chosen)].id().get() : -1;
		right_click_scroll().reset();
		const auto unit_id = [&] { return u32(unit.id()); };
		switch (id) {
		case -2: case -1: break;
		case 1: open_tile_info(the_tile_info().as<Form>(), sx, sy, self.screen_player().get()); break;
		case 2:
			if (multiplayer()) net::send_wake_all(the_mp_object(), unit_id());
			else civ3::ui::main_screen_wake_all(self, static_cast<int32_t>(unit_id()));
			break;
		case 3:
			if (multiplayer()) net::send_wake_transported(the_mp_object(), unit_id());
			else civ3::ui::main_screen_wake_transported(self, static_cast<int32_t>(unit_id()));
			break;
		case 4:
			if (multiplayer()) net::send_fortify_all(the_mp_object(), unit_id());
			else civ3::ui::main_screen_fortify_all(self, static_cast<int32_t>(unit_id()));
			break;
		case 5: civ3::cities::zoom_to(city, 0); break;
		case 6: {
			const gaddr<char> name = city.name().ptr();
			ui::construct_game_popup(rename_popup.as<GamePopup>());
			for (;;) {
				civ3::engine::text_param_string(0, name, static_cast<int32_t>(none), static_cast<int32_t>(none));
				rename_popup.set_script_text(civ3::script_path().ptr(), ::source_literals::str_rename_city.ptr(), 0x17, name, 0x44, 0);
				// The name taken unless it is empty or another city's.
				if (static_cast<uint32_t>(civ3::ui::popup_show(rename_popup, 0, 0))) break;
				civ3::engine::string_trim(civ3::entered_text().ptr());
				bool ok = entered_text().bytes()[0] != 0;
				const IdList cities = the_city_list();
				for (int32_t i = 0; ok && i <= cities.last(); ++i) {
					const City other = City(cities.object(i).as<City>());
					if (other && other != city && entered_text().bytes()[0] &&
					    crt::same_ignoring_case(other.name().ptr(), civ3::entered_text().ptr()))
						ok = false;
				}
				if (ok) break;
				rename_popup.set_script_text(civ3::script_path().ptr(), ::civ3::source_literals::str_bad_city_name.ptr(), none, 0, multiplayer() ? Popup::not_now : 0u, 0);
				civ3::ui::popup_show(rename_popup, 0, 0);
			}
			if (multiplayer()) {
				net::send_city_name(the_mp_object(), city, civ3::entered_text().ptr());
			} else {
				// lstrcpynA's: at most 23 bytes and a NUL.
				uint32_t i = 0;
				for (; i + 1 < 0x18 && entered_text().bytes()[i].get(); ++i)
					Bytes(name).at<uint8_t>(i) = entered_text().bytes()[i].get();
				Bytes(name).at<uint8_t>(i) = 0;
				self.as<Window>().refresh();
			}
			ui::destroy_game_popup(rename_popup.as<GamePopup>());
			break;
		}
		case 7:
			if (!civ3::the_scenario().game_setup().unknown_1a72().get())
				ui::aerial_view_open(the_aerial_view(), city.ptr().as<City>());
			break;
		case 8: civ3::ui::main_screen_disorder_report(self, city, 0); break;
		case 9:
			civ3::ui::main_screen_production_menu(self, city, sx, sy);
			break;
		case 10: civ3::cities::hurry(city, 0); break;
		case 11:
			if (multiplayer()) net::send_city_citizens(the_mp_object(), city.id(), none, none, none, 0);
			else civ3::cities::draft(city);
			break;
		case 12: civ3::ui::city_espionage_menu(city); break;
		case 13:
			governor_city() = city.id().get();
			civ3::ui::governor_open(net::screens::governor());
			break;
		case 14: case 15: {
			// The rally point's modes, which a click on a tile ends
			// (main_screen_perform_action).
			const int32_t mode = id == 14 ? 20 : 21;
			self.mode_city() = city.id();
			if (self.mode_5() || self.mode() != mode) {
				self.mode() = mode;
				self.mode_5() = 0;
				engine::window_set_cursor_image(self.as<Window>(), editor_cursor_images()[id == 14 ? 8 : 9].ptr(), 0, 0);
				civ3::engine::cursor_update();
			}
			break;
		}
		case 16:
			if (multiplayer()) {
				net::send_city_rally(the_mp_object(), self.mode_city(), none, none);
			} else {
				city.rally_x() = -1;
				city.rally_y() = -1;
			}
			break;
		case 17: civ3::cities::set_landmass_rally(city, static_cast<int32_t>(none), static_cast<int32_t>(none)); break;
		case 18: {
			const gaddr<char> name = city.name().ptr();
			ui::construct_game_popup(abandon_popup.as<GamePopup>());
			civ3::engine::text_param_string(0, name, static_cast<int32_t>(none), static_cast<int32_t>(none));
			abandon_popup.set_script_text(civ3::script_path().ptr(), ::source_literals::str_confirm_abandon_city.ptr(), none, 0, Popup::cancel, 0);
			if (!static_cast<uint32_t>(civ3::ui::popup_show(abandon_popup, 0, 0))) {
				if (multiplayer()) {
					// The other players are told, with the city's size's level.
					const Popup form = Popup(civ3::ui::get_popup_form());
					civ3::engine::text_param_string(0, name, static_cast<int32_t>(none), static_cast<int32_t>(none));
					const int32_t size = city.population().size();
					const auto max_size = [&](uint32_t k) {
						return the_scenario().rules().city_level_max_size()[k].get();
					};
					const int32_t level = size > max_size(1) ? 2 : size > max_size(0) ? 1 : 0;
					civ3::engine::text_param_int(0, level + 1);
					form.set_script_text(civ3::script_path().ptr(), ::source_literals::str_mp_abandon_city_timer.ptr(), none, 0, multiplayer() ? Popup::not_now : 0u, 0);
					civ3::ui::popup_show(form, 0, 0);
					net::send_abandon_city(the_mp_object(), city.id(), self.screen_player(), 0);
				} else {
					civ3::ui::main_screen_abandon_city(self, city.id(), self.screen_player());
				}
			}
			ui::game_popup_destruct(abandon_popup.as<GamePopup>());
			break;
		}
		default: {
			// A type's Civilopedia entry, or a unit: one of the player's
			// selected (and the menu opened again with Shift held), another's
			// [guess: its info].
			const int32_t count = type_count();
			if (id < plus(count, 0x13)) {
				const uint32_t link = static_cast<uint32_t>(civ3::ui::civilopedia_link(civ3::the_civilopedia(), minus(id, 0x13), 9));
				civ3::ui::civilopedia_show_entry(civ3::the_civilopedia(), static_cast<int32_t>(link), 1);
				break;
			}
			const Unit v(units.object(minus(minus(id, count), 0x13)).as<Unit>());
			if (!v) break;
			if (v.owner() != self.screen_player()) {
				civ3::ui::main_screen_other_unit(self, v, 1);
				break;
			}
			civ3::units::select(v);
			if ((platform::input::asynchronous_key_state(0x10) >> 8) & 0xff) continue;
		}
		}
		break;
	}
	if (types) civ3::crt::operator_delete(types);
}

// 0x005aa820
void open_tile_info(Form self, int32_t sx, int32_t sy, int32_t player) {
	int32_t sx_slot_storage = sx;
	int32_t sy_slot_storage = sy;
	civ3::storage_t<Surface> art_storage{};
	const Surface art = civ3::local_view<Surface>(art_storage);
	civ3::storage_t<int32_t> tile_y_storage{};
	civ3::storage_t<int32_t> tile_x_storage{};
	const Local<int32_t> tile_x = civ3::local_view<int32_t>(tile_x_storage), tile_y = civ3::local_view<int32_t>(tile_y_storage);
	civ3::storage_t<int32_t> shields_storage{};
	civ3::storage_t<int32_t> food_storage{};
	const Local<int32_t> food = civ3::local_view<int32_t>(food_storage), shields = civ3::local_view<int32_t>(shields_storage);
	civ3::storage_t<int32_t> commerce_storage{};
	const Local<int32_t> commerce = civ3::local_view<int32_t>(commerce_storage);
	civ3::storage_t<char[4]> digits_storage{};
	const gaddr<char> digits = civ3::local_view<char[4]>(digits_storage).ptr();
	const Local<int32_t> at_x = civ3::local_view<int32_t>(sx_slot_storage), at_y = civ3::local_view<int32_t>(sy_slot_storage);
	const TileInfo info = self.as<TileInfo>();
	const Sprite sprite = info.background();
	const Button button = info.close_button();
	const Surface box = info.form().surface();
	civ3::engine::surface_construct(art);
	const gaddr<char> path = civ3::paths::scenario_resolve(the_scenario(), ::source_literals::str_tile_info_pcx.ptr(), true);
	civ3::engine::pcx_read(art, path, civ3::Palette::none(), 0, 0x100, 2);
	civ3::engine::sprite_from_surface(sprite, art, 0, 0, 0x100, 0xad, 1, 1);
	civ3::engine::surface_release(art);
	// Nothing where the point gives no tile (0 is the place's, here).
	if (static_cast<uint32_t>(civ3::ui::main_screen_tile_from_point(civ3::the_main_screen(), sx, sy, tile_x.ptr(), tile_y.ptr()))) {
		civ3::engine::surface_destruct(art);
		return;
	}
	const int32_t x = tile_x.get(), y = tile_y.get();
	main_screen_tile_to_point(civ3::the_main_screen(), x, y, at_x.ptr(), at_y.ptr());
	const auto zoomed = [&] { return the_map().zoomed(); };
	int32_t left = minus(at_x.get(), (zoomed() ? 0x40 : 0x80) >> 1);
	int32_t top = plus(at_y.get(), 9 - ((zoomed() ? 0x20 : 0x40) >> 1));
	if (left < 0) left = 0;
	const int32_t width = static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario().screen_width().get()));
	if (plus(left, 0x100) > width) left = minus(width, 0x100);
	if (top < 0) top = 0;
	const int32_t height = static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario().screen_height().get()));
	if (plus(top, 0xad) > height) top = minus(height, 0xad);
	at_x.set(left);
	at_y.set(top);
	civ3::engine::window_create(self, left, top, 0x100, 0xad, ::civ3::source_literals::str_none.ptr(), 0x20, civ3::the_main_screen().as<civ3::Window>(), civ3::Window::none(), civ3::engine::WindowFrameMetrics::none());
	engine::form_clear(self, 0x80000000u);
	// The close button, of the sprites' size, at the top right.
	const uint32_t bw = close_button_sprites()[0].width().get();
	const uint32_t bh = close_button_sprites()[0].height().get();
	button_create(button, nullptr, 0xa, minus(0xf6, static_cast<int32_t>(bw)), 0xa, static_cast<int32_t>(bw), static_cast<int32_t>(bh), self.ptr(), 0);
	for (uint32_t k = 0; k < 3; ++k) button.images()[k] = close_button_sprites()[k];
	button.as<Window>().close();
	const Map map = the_map();
	const auto tile = [&] {
		const uint32_t index = (u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xffff) >> 1)) & 0xffff;
		return map::tile(map, static_cast<int32_t>(index));
	};
	const auto multiplayer = [&] { return static_cast<uint8_t>(civ3::net::is_multiplayer()) != 0; };
	const Game game = the_game();
	const auto debug = [&](uint32_t bit) {
		if (multiplayer()) game.debug_bits() &= ~Game::debug_bits_cleared_in_multiplayer;
		return (game.debug_bits() & bit) == bit;
	};
	const auto style = [&] {
		const DrawingFont font = civ3::ui::font_get(0xc, 0);
		civ3::engine::surface_set_font(box, font, civ3::DrawingFont::none(), civ3::DrawingFont::none(), civ3::DrawingFont::none());
		civ3::engine::surface_set_style0(box, 0x80000000, 0xffffffff, 2, 2);
	};
	const auto label = [&](uint32_t offset) {
		return civ3::engine::text_buffer_check_ptr(civ3::the_text_buffer(), text_labels()[offset / sizeof(uint32_t)].get());
	};
	const auto append = [&](gaddr<const char> text) {
		civ3::bytes_of(temp_str()).strcat(Bytes(text));
	};
	const auto number = [&](int32_t v) {
		civ3::crt::write_decimal(digits.as<char>(), v);
		append(digits);
	};
	const auto draw = [&](int32_t at_left, int32_t at_top) {
		const uint32_t n = static_cast<uint32_t>(civ3::bytes_of(temp_str()).str().size());
		engine::surface_draw_text(box, temp_str().ptr(), u32(at_left), u32(at_top), static_cast<int32_t>(n));
	};
	const uint32_t bit = 1u << (static_cast<uint32_t>(civ3::player(u32(player)).id().get()) & 31);
	const bool explored = (tile().explored() & bit) || (!multiplayer() && debug(4));
	if (!explored) {
		civ3::engine::sprite_draw(sprite, self ? box : Surface::none(), 0, 0, civ3::Palette::none());
		style();
		civ3::temp_str().bytes()[0] = 0;
		append(label(labels::no_information));
		draw(0x1e, 0x7e);
	} else {
		const uint8_t was_zoomed = civ3::the_scenario().map_zoomed().get();
		the_scenario().map_zoomed() = 0;
		the_map_renderer().draw_info_tile(the_main_screen().screen_player().get(), 0x80, 0x37, self ? box : Surface::none(), x, y);
		the_scenario().map_zoomed() = was_zoomed;
		civ3::engine::sprite_draw(sprite, self ? box : Surface::none(), 0, 0, civ3::Palette::none());
		const auto yield = [&]<auto Fn> {
			const int32_t owner = the_main_screen().screen_player();
			const int32_t terrain = tile().terrain_type();
			return Fn(map, x, y, terrain, owner, 0, City::none());
		};
		food.set(yield.operator()<map::food_yield_at>());
		shields.set(yield.operator()<map::shield_yield_at>());
		commerce.set(yield.operator()<map::commerce_yield_at>());
		style();
		civ3::temp_str().bytes()[0] = 0;
		append(label(labels::food));
		append(::civ3::source_literals::str_space.ptr());
		number(food.get());
		append(::civ3::source_literals::str_space.ptr());
		append(::civ3::source_literals::str_space.ptr());
		append(label(labels::gold_yield));
		append(::civ3::source_literals::str_space.ptr());
		number(commerce.get());
		draw(0x62, 0x7c);
		civ3::temp_str().bytes()[0] = 0;
		append(label(labels::shields));
		append(::civ3::source_literals::str_space.ptr());
		number(shields.get());
		draw(0x6e, 0x8a);
		const Tile t = tile();
		civ3::temp_str().bytes()[0] = 0;
		const bool landmark = static_cast<uint8_t>(t.is_landmark()) != 0;
		const biq::Terrain terrain = the_scenario().terrains()[u32(t.terrain_type())];
		append((landmark ? biq::terrain::landmark_name(terrain)
		                 : biq::terrain::name(terrain)));
		draw(0x1e, 0x6e);
		const int32_t resource = static_cast<int32_t>(
			debug(8) ? static_cast<uint32_t>(t.get_resource())
			         : static_cast<uint32_t>(civ3::tile::resource_visible_to(t, player)));
		if (resource != -1) {
			civ3::temp_str().bytes()[0] = 0;
			append(the_scenario().resources()[u32(resource)].name().ptr());
			draw(0x1e, 0x8a);
		}
	}
	if (!multiplayer() && debug(4)) {
		// The tile's place, in the middle of its picture's width.
		style();
		civ3::temp_str().bytes()[0] = 0;
		append(::civ3::source_literals::str_open_paren.ptr());
		number(x);
		append(::civ3::source_literals::str_comma_space.ptr());
		number(y);
		append(::civ3::source_literals::str_close_paren.ptr());
		const uint32_t w = zoomed() ? 0x40 : 0x80;
		const uint32_t n = static_cast<uint32_t>(civ3::bytes_of(temp_str()).str().size());
		engine::surface_draw_text_in(box, temp_str().ptr(), w, 0, 0x1e, 0xf, static_cast<int32_t>(n));
	}
	close_popups(false);
	self.as<::civ3::Window>().open(0);
	button.as<Window>().open(0);
	self.as<::civ3::Window>().run(0, 0, 0);
	civ3::engine::surface_destruct(art);
}

int32_t main_screen_choose_player(MainScreen, int32_t chosen, int32_t first) {
	civ3::storage_t<civ3::GamePopup> popup_storage{};
	const Popup popup = civ3::local_view<civ3::GamePopup>(popup_storage).popup();
	construct_game_popup(popup.as<GamePopup>());
	popup_player_list() = 6;
	const auto set_text = class_method<int32_t(Popup, gaddr<const char>, gaddr<const char>, int32_t,
	                                           uint32_t, uint32_t, uint32_t)>(CIV3_VTABLE(popup_vtable), Popup::text_slot);
	set_text(popup, script_path().ptr(), ::source_literals::str_editor_who.ptr(), -1, 0, 0x40, 0);
	const Game game = the_game();
	for (int32_t p = first; p < static_cast<int32_t>(Player::count); ++p) {
		const Player who = player(u32(p));
		if (!(game.player_bits() & (1u << (who.id() & 0x1f)))) continue;
		const gaddr<char> noun = civ3::players::civ_noun(who);
		civ3::ui::popup_add_choice(popup.choices(), noun, p);
	}
	if (chosen >= 0) popup.preset() = chosen;
	const int32_t picked = civ3::ui::popup_show(popup, 0, 0);
	popup_player_list() = 0;
	game_popup_destruct(popup.as<GamePopup>());
	return picked;
}

} // namespace civ3::ui
