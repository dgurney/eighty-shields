#include "civ3/ui/main_screen.h"
#include "civ3/net/state.h"
#include "civ3/engine/state.h"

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
#include "civ3/raw.h"
#include "civ3/text.h"
#include "civ3/globals.h"
#include "civ3/by_value.h"
#include "civ3/exe_names.h"
#include "civ3/net/layer_globals.h"
#include "civ3/net/multiplayer.h"
#include "civ3/net/screens.h"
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
#include "civ3/engine/map_renderer.h"
#include "civ3/ui/palace_view.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/source_literals.h"
#include "civ3/ui/state.h"
#include "civ3/ui/ui_styles.h"
#include "platform/input.h"
#include "platform/timer.h"
#include "civ3/game/state.h"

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

CIV3_GLOBAL(debug_unit_type, debug_unit_type, int32_t);
CIV3_GLOBAL(debug_unit_all, debug_unit_all, uint32_t);
CIV3_GLOBAL_INIT(debug_unit_experience, debug_unit_experience, int32_t, 1);
CIV3_GLOBAL(menu_font, menu_font, DrawingFont*);

char* type_name(int32_t type) {
	return the_scenario().unit_types[type].name.ptr();
}

constexpr uint32_t reveal_all = 0x08;

bool reveals_all() {
	Game* game = &the_game();
	if (civ3::net::is_multiplayer()) game->debug_bits &= ~Game::debug_bits_cleared_in_multiplayer;
	return (game->debug_bits & reveal_all) != 0;
}

constexpr uint32_t none = 0xffffffffu;

} // namespace

} // namespace civ3::ui

void civ3::MainScreen::right_click_tile(int32_t x, int32_t y, int32_t sx, int32_t sy) {
	MainScreen* self = this;
	City* city = map::city_at(civ3::game_state, x, y);
	Unit* unit = self->unit_at(x, y, nullptr);
	const bool own_city = city && (city->owner == self->screen_player || ui::reveals_all());
	bool known_unit = false;
	if (unit) {
		const int32_t p = self->screen_player;
		known_unit = ui::reveals_all();
		if (!known_unit) {
			Unit* u = unit;
			uint32_t seen = 0;
			for (uint32_t k = 0; k < 3; ++k) seen |= map::tile_at(civ3::game_state, u->x, u->y)->visible[k];
			seen |= map::tile_at(civ3::game_state, u->x, u->y)->visible_by_recon;
			const uint32_t bit = 1u << (static_cast<uint32_t>(player(civ3::game_state, p)->id) & 31);
			known_unit = (seen & bit) || static_cast<uint8_t>(unit->owner_on_military_map_of(civ3::game_state, p));
		}
	}
	const bool shift = platform::input::is_key_down(platform::input::Key::shift);
	if (shift && own_city)
		self->production_menu(city, sx, sy);
	else if (own_city || known_unit)
		self->open_right_click_menu(x, y, sx, sy);
	else
		ui::open_tile_info(static_cast<Form*>(&the_tile_info()), sx, sy, self->screen_player);
	right_click_scroll().reset();
}

// 0x004e3680
void civ3::MainScreen::debug_key() {
	MainScreen* self = this;
	int32_t tile_x_storage{};
	int32_t player_at_storage{};
	int32_t& player_at = player_at_storage, &tile_x = tile_x_storage;
	ZeroFilled<GamePopup> popup_storage;
	GamePopup* popup = popup_storage.get();
	Popup* p = static_cast<Popup*>(popup);
	player_at = self->screen_player;
	// A choice of each name of a table, the one of `chosen` selected.
	const auto choose_from = [&](const char* names, uint32_t stride, int32_t count, int32_t chosen) {
		for (int32_t k = 0; k < count; ++k) {
			civ3::temp_str()[0] = 0;
			temp_str().assign(cstr::view((names + static_cast<int32_t>(stride * static_cast<uint32_t>(k)))));
			p->choices()->add_choice(static_cast<const char*>(civ3::temp_str().ptr()), k);
			if (k == chosen) p->preset = k;
		}
	};
	for (;;) {
		popup_player_list() = 6;
		p->form_set_text(static_cast<const char*>(civ3::script_path().ptr()), ::source_literals::str_debug_unit.ptr(), -1, nullptr, Popup::cancel, nullptr);
		Scenario* scenario = &the_scenario();
		for (int32_t t = 0; t < static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario().unit_type_count)); ++t) {
			civ3::temp_str()[0] = 0;
			temp_str().assign(scenario->unit_types[t].name.view());
			p->choices()->add_choice(static_cast<const char*>(civ3::temp_str().ptr()), t);
			if (t == ui::debug_unit_type()) p->preset = t;
		}
		const int32_t chosen = p->show(0, 0);
		popup_player_list() = 0;
		if (chosen < 0) return;
		ui::debug_unit_type() = chosen;
		switch (p->unknown_1fd8) {
		case 1:
			// All: the toggle of every player's [guess].
			ui::debug_unit_all() = ui::debug_unit_all() == 0;
			continue;
		case 2: {
			const int32_t who = self->choose_player(player_at, 0);
			if (who >= 0) player_at = who;
			continue;
		}
		case 3:
			static_cast<civ3::Popup*>(popup)->clear_choices(0, 0);
			popup_player_list() = 6;
			choose_from(reinterpret_cast<const char*>(civ3::the_scenario().experience) + 4, 0x2c, 4,
			            ui::debug_unit_experience());
			ui::debug_unit_experience() = p->show(0, 0);
			continue;
		}
		// The unit to create, which the mode's click on a tile makes.
		self->debug_type = chosen;
		self->debug_player = player_at;
		self->debug_experience = ui::debug_unit_experience();
		constexpr int32_t create_unit = 12;
		if (self->mode != create_unit) {
			self->mode = create_unit;
			self->mode_5 = 0;
			static_cast<Window*>(self)->Window::set_cursor_image(&editor_cursor_images()[0], cursor_images_hot_x(), cursor_images_hot_y());
			civ3::engine::cursor_update();
		}
		self->unknown_4ed4 = -1;
		if (static_cast<uint32_t>(self->tile_from_point(self->mouse_x, self->mouse_y, &tile_x, &player_at))) {
			self->mode_target(tile_x, player_at);
			if (self->mode && self->mode != MainScreen::mode_7f00) self->mode_path();
		}
		return;
	}
}

// 0x004e6db0
void civ3::MainScreen::perform_action(int32_t mode, int32_t x, int32_t y) {
	MainScreen* self = this;
	Unit* pad_storage{};
	const auto id = [&] { return static_cast<uint32_t>(static_cast<Unit*>(self->current_unit_holder.current_unit)->id); };
	const auto cur = [&] { return static_cast<Unit*>(self->current_unit_holder.current_unit); };
	if (self->current_unit_holder.current_unit) {
		bool done = true;
		switch (mode) {
		case 1: {
			const int32_t n = the_map().neighbor_index(cur()->x, cur()->y, x, y, 9);
			if (n == -1) {
				if (civ3::net::is_multiplayer()) {
					the_mp_object().MpObject::send_goto(static_cast<Unit*>(self->current_unit_holder.current_unit), x, y);
				} else {
					Unit* u = cur();
					u->set_state(civ3::game_state, 0x10);
					u->goto_x = x;
					u->goto_y = y;
				}
			} else if (civ3::net::is_multiplayer()) {
				the_mp_object().MpObject::send_battle(static_cast<Unit*>(civ3::the_main_screen().current_unit_holder.current_unit), n);
			} else {
				self->move_unit(static_cast<civ3::Unit*>(self->current_unit_holder.current_unit), n, 0);
			}
			break;
		}
		case 4:
			if (civ3::net::is_multiplayer()) the_mp_object().MpObject::send_air_action(id(), x, y, 0);
			else cur()->airdrop(civ3::game_state, x, y);
			break;
		case 2: case 3: case 14: {
			const uint32_t kind = mode == 2 ? 0x11 : mode == 3 ? 0x12 : 0x13;
			if (civ3::net::is_multiplayer()) the_mp_object().MpObject::send_unit_target(id(), x, y, kind);
			else self->unit_target(static_cast<civ3::Unit*>(self->current_unit_holder.current_unit), x, y, static_cast<int32_t>(kind));
			break;
		}
		case 6:
			if (civ3::net::is_multiplayer()) the_mp_object().MpObject::send_bombard(id(), x, y, 0);
			else static_cast<civ3::Unit*>(self->current_unit_holder.current_unit)->bombard(civ3::game_state, x, y);
			break;
		case 7:
			if (civ3::net::is_multiplayer()) the_mp_object().MpObject::send_air_action(id(), x, y, 1);
			else static_cast<civ3::Unit*>(self->current_unit_holder.current_unit)->bombard(civ3::game_state, x, y);
			break;
		case 8: case 9: case 10: case 11:
			if (civ3::net::is_multiplayer()) {
				the_mp_object().MpObject::send_air_action(id(), x, y, mode - 6);
			} else if (mode == 8) {
				cur()->airlift(civ3::game_state, x, y);
			} else if (mode == 9) {
				cur()->air_recon(civ3::game_state, x, y);
			} else if (mode == 10) {
				cur()->rebase(civ3::game_state, x, y);
			} else {
				cur()->precision_strike(civ3::game_state, x, y);
			}
			break;
		case 15:
			if (civ3::net::is_multiplayer()) the_mp_object().MpObject::send_bombard(id(), x, y, 1);
			else self->unit_action(static_cast<civ3::Unit*>(self->current_unit_holder.current_unit), x, y, 0x1f);
			break;
		case 16: case 17:
			if (civ3::net::is_multiplayer())
				the_mp_object().MpObject::send_air_action(id(), x, y, mode - 10);
			else
				self->unit_action(static_cast<civ3::Unit*>(self->current_unit_holder.current_unit), x, y, mode == 16 ? 0x20 : 0x21);
			break;
		case 18: case 19:
			if (civ3::net::is_multiplayer())
				the_mp_object().MpObject::send_join(id(), x, y, mode - 18, self->joining_ctrl);
			else if (mode == 18)
				self->join(cur(), x, y, self->joining_ctrl);
			else
				self->join_air(cur(), x, y, self->joining_ctrl);
			break;
		case 22: {
			// The telepad found into the slot of `mode`, where the
			// originals have it.
			auto&& pad = pad_storage;
			pad = nullptr;
			if (!cur()->find_telepad(civ3::game_state, x, y, true, &pad)) break;
			if (civ3::net::is_multiplayer())
				the_mp_object().MpObject::send_teleport(static_cast<Unit*>(self->current_unit_holder.current_unit), pad, x, y);
			else
				static_cast<civ3::Unit*>(self->current_unit_holder.current_unit)->teleport_by(civ3::game_state, pad, x, y);
			break;
		}
		default:
			done = false;
		}
		if (done) {
			static_cast<::civ3::Window*>(&self->main_gui)->refresh();
			return;
		}
	}
	const auto city = [&] { return find_city(&the_city_list(), self->mode_city); };
	switch (mode) {
	case 12: {
		if (civ3::net::is_multiplayer()) break;
		Game* game = &the_game();
		if (civ3::net::is_multiplayer()) game->debug_bits &= ~Game::debug_bits_cleared_in_multiplayer;
		if ((game->debug_bits & 4) != 4) break;
		if (platform::input::is_key_down(platform::input::Key::shift)) break;
		if (platform::input::is_key_down(platform::input::Key::control)) break;
		if (civ3::net::is_multiplayer())
			the_mp_object().MpObject::send_create_unit(self->debug_player, self->debug_type, self->debug_experience, x, y);
		else
			self->create_unit(x, y);
		break;
	}
	case 20:
		if (civ3::net::is_multiplayer()) {
			the_mp_object().MpObject::send_city_rally(self->mode_city, x, y);
		} else if (City* at = city()) {
			at->rally_x = static_cast<int16_t>(x);
			at->rally_y = static_cast<int16_t>(y);
		}
		break;
	case 21: {
		City* at = city();
		if (civ3::net::is_multiplayer()) the_mp_object().MpObject::send_landmass_rally(at->id, x, y);
		else at->set_landmass_rally(civ3::game_state, x, y);
		break;
	}
	default:
		return;
	}
	civ3::the_animator().keep_cursor = 1;
	static_cast<::civ3::Window*>(&self->main_gui)->refresh();
}

// 0x004e8850
void civ3::MainScreen::open_right_click_menu(int32_t x, int32_t y, int32_t sx, int32_t sy) {
	MainScreen* self = this;
	int32_t next{};
	MenuUnitItem blank_storage{};
	MenuUnitItem* blank = &blank_storage;
	civ3::FixedString<4> digits{};
	ContextMenu* menu = &the_right_click_menu();
	Game* game = &the_game();
	IdList* units = &the_unit_list();
	MenuUnitItems* items = &the_menu_unit_items();
	const auto type_count = [&] { return static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario().unit_type_count)); };
	const auto label = [&](uint32_t offset) {
		return civ3::the_text_buffer().check_ptr(text_labels()[offset / sizeof(uint32_t)]);
	};
	const auto append = [&](const char* text) {
		temp_str().append(cstr::view(text));
	};
	const auto number = [&](int32_t v) {
		civ3::crt::write_decimal(digits.ptr(), v);
		append(digits.ptr());
	};
	const auto clear = [&] { civ3::temp_str()[0] = 0; };
	const auto add = [&](int32_t id) {
		menu->add_item(id, reinterpret_cast<int8_t*>(civ3::temp_str().ptr()), false, nullptr);
	};
	const auto add_colored = [&](int32_t id, uint32_t colored) {
		menu->add_item_and_set_color(id, reinterpret_cast<int8_t*>(civ3::temp_str().ptr()), static_cast<int32_t>(colored));
	};
	const auto separator = [&] { menu->add_separator(0); };
	// The units of the tile of `u`, by the walk the originals inline, but
	// `u` and those the main screen hides.
	const auto others = [&](Unit* u, auto&& each) {
		for (auto id = civ3::map::first_unit_at(civ3::game_state, u->x, u->y, &next);
		     id != -1;
		     id = the_tile_units().get(next, &next)) {
			Unit* v = static_cast<Unit*>(units->object(id));
			if (v && v != u && !self->hides_unit(v))
				each(v);
		}
	};
	const auto item_at = [&](uint32_t k) -> auto& { return items->first[static_cast<int32_t>(k)]; };
	const auto item_count = [&] {
		MenuUnitItem* begin = items->first;
		return begin ? static_cast<uint32_t>(static_cast<int32_t>(items->last - begin)) : 0u;
	};

	City* city = map::city_at(civ3::game_state, x, y);
	Unit* unit = self->unit_at(x, y, nullptr);
	bool city_menu = false;
	if (city) {
		city_menu = city->owner == self->screen_player;
		if (!city_menu) {
			if (civ3::net::is_multiplayer()) game->debug_bits &= ~Game::debug_bits_cleared_in_multiplayer;
			city_menu = (game->debug_bits & ui::reveal_all) == ui::reveal_all;
		}
	}
	bool shows_units = false;
	if (unit) {
		Unit* u = unit;
		const int32_t p = self->screen_player;
		shows_units = static_cast<uint8_t>(the_game().has_debug_bit(ui::reveal_all)) ||
		              static_cast<uint8_t>(player(civ3::game_state, p)->sees_tile(civ3::game_state, u->x, u->y)) ||
		              static_cast<uint8_t>(unit->owner_on_military_map_of(civ3::game_state, p));
	}
	// The types of the units listed, whose Civilopedia entries it offers: a
	// strategy's under its base type.
	uint8_t* types = nullptr;
	if (type_count()) types = static_cast<uint8_t*>(civ3::crt::operator_new(static_cast<uint32_t>(type_count())));
	for (int32_t i = 0; i < type_count(); ++i) raw_bytes(types)[i] = 0;
	self->units_listed = 0;

	for (;;) {
		menu->create_menu(nullptr);
		menu->add_item(1, reinterpret_cast<int8_t*>(label(labels::terrain_info)), false, nullptr);
		if (shows_units) {
			separator();
			int32_t n = 1;
			others((self->unit_at(x, y, nullptr)),
			       [&](Unit*) { ++n; });
			items->erase(items->first, items->last);
			civ3::ui::menu_unit_item_construct(blank, nullptr);
			items->resize(static_cast<uint32_t>(n + 1), blank);
			for (MenuUnitItem* e = items->first; e != items->last; e = (e + 1))
				civ3::ui::menu_unit_item_construct(static_cast<MenuUnitItem*>(e), nullptr);
			unit = self->unit_at(x, y, nullptr);
			MenuUnitItem* e = items->first;
			civ3::ui::menu_unit_item_construct(static_cast<MenuUnitItem*>(e), unit);
			e = (e + 1);
			others(unit, [&](Unit* v) {
				civ3::ui::menu_unit_item_construct(static_cast<MenuUnitItem*>(e), v);
				e = (e + 1);
			});
			// Ordered by a bubble sort, the blank items last.
			bool swapped = true;
			for (uint32_t pass = 0; pass < item_count() && swapped; ++pass) {
				swapped = false;
				for (uint32_t i = 0; i + 1 < item_count(); ++i) {
					MenuUnitItem* a = &item_at(i), *b = &item_at(i + 1);
					if (!a->before(b)) continue;
					swapped = true;
					Unit* u = a->unit;
					const int32_t d = a->depth;
					const uint8_t in_army = a->in_army, colored = a->colored, idle = a->idle;
					a->unit = b->unit;
					a->depth = b->depth;
					a->in_army = b->in_army;
					a->colored = b->colored;
					a->idle = b->idle;
					b->unit = u;
					b->depth = d;
					b->in_army = in_army;
					b->colored = colored;
					b->idle = idle;
				}
			}
			int32_t wake = 0, fortify = 0, transported = 0;
			ui::menu_font() = civ3::ui::font_get(0xe, 1);
			// The coloured items' colours [guess: red], RGB555's: the original
			// asks jgl's IsRGB565 (slot 0xb4), which answers 0
			// (jgl/include/jgl/surface.h, SurfaceFormat).
			the_context_menu_marked_colors().shadow = -1;
			the_context_menu_marked_colors().text = static_cast<int32_t>(0x80007c00u);
			for (int32_t k = 0; k < n; ++k) {
				MenuUnitItem* item = &item_at(static_cast<uint32_t>(k));
				Unit* v(item->unit);
				if (!v) continue;
				const int32_t base = civ3::scenario::unit_type(civ3::game_state, v->type)->base_type;
				raw_bytes(types)[base != -1 ? base : v->type] = 1;
				self->units_listed = 1;
				item->write_text();
				const uint32_t colored = item->colored || v->captive_race != -1;
				const int32_t id = type_count() + v->id + 0x13;
				add_colored(id, colored);
				if (item->in_army) menu->disable_item(id);
				if (v->owner != self->screen_player) continue;
				if (item->idle) ++fortify;
				else if (item->depth > 0) transported += !item->in_army;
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
			char* const name = city->name.ptr();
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
			if (!civ3::the_scenario().game_setup.unknown_1a72) item(7, labels::aerial_view);
			separator();
			if (city->status & 1) item(8, labels::disorder_report);
			item(9, labels::change_production);
			item(10, labels::hurry_production);
			if (city->can_draft(civ3::game_state, nullptr)) item(11, labels::draft_citizen);
			if (city->can_conduct_espionage(civ3::game_state)) item(12, labels::conduct_espionage);
			item(13, labels::contact_governor);
			item(14, labels::set_rally_point);
			item(15, labels::set_continental_rally_point);
			// A rally point, read as words, where both are set.
			if (static_cast<int16_t>(city->rally_x) != -1 && static_cast<int16_t>(city->rally_y) != -1) item(16, labels::clear_rally_point);
			item(17, labels::clear_continental_rally_point);
			// Abandon City: unless the game's rules have 0x400 [guess: one
			// city challenge], where the player has another city or a unit
			// that can found one.
			if (!(game->flags & 0x400)) {
				const int32_t p = self->screen_player;
				// The player's city count, at players_city_count, which
				// the tester places apart from the players as the original
				// reads it there.
				bool can = player(civ3::game_state, p)->city_count != 1;
				for (int32_t id = 0, last = units->last; !can && id <= last; ++id) {
					Unit* v(static_cast<Unit*>(units->object(id)));
					can = v && v->owner == p && ((civ3::scenario::unit_type(civ3::game_state, v->type)->actions[biq::UnitType::worker_actions] >> 1) & 1);
				}
				if (can) item(18, labels::abandon_city);
			}
		}
		if (self->units_listed) {
			separator();
			for (int32_t i = 0; i < type_count(); ++i) {
				if (!raw_bytes(types)[i]) continue;
				clear();
				append(label(labels::civilopedia_entry_for));
				append(::civ3::source_literals::str_space.ptr());
				append(ui::type_name(i));
				add_colored(i + 0x13, 0);
			}
		}
		// A long menu in columns [guess].
		if (menu->count > 0x2a) menu->split(0, menu->count - 1, 0x2a);
		menu->run_at(sx, sy, 0);
		int32_t chosen = menu->chosen;
		if (chosen != -1 && (menu->items[chosen].flags & MenuItem::submenu)) chosen = -1;
		const int32_t id = chosen < ContextMenu::capacity && chosen >= 0 ? menu->items[chosen].id : -1;
		right_click_scroll().reset();
		const auto unit_id = [&] { return static_cast<uint32_t>(unit->id); };
		switch (id) {
		case -2: case -1: break;
		case 1: ui::open_tile_info(static_cast<Form*>(&the_tile_info()), sx, sy, self->screen_player); break;
		case 2:
			if (civ3::net::is_multiplayer()) the_mp_object().MpObject::send_wake_all(unit_id());
			else self->wake_all(static_cast<int32_t>(unit_id()));
			break;
		case 3:
			if (civ3::net::is_multiplayer()) the_mp_object().MpObject::send_wake_transported(unit_id());
			else self->wake_transported(static_cast<int32_t>(unit_id()));
			break;
		case 4:
			if (civ3::net::is_multiplayer()) the_mp_object().MpObject::send_fortify_all(unit_id());
			else self->fortify_all(static_cast<int32_t>(unit_id()));
			break;
		case 5: city->zoom_to(0); break;
		case 6: {
			char* const name = city->name.ptr();
			ZeroFilled<GamePopup> rename_popup_storage;
			Popup* rename_popup = rename_popup_storage.get();
			for (;;) {
				civ3::engine::text_param_string(0, name, static_cast<int32_t>(ui::none), static_cast<int32_t>(ui::none));
				rename_popup->set_script_text(civ3::script_path().ptr(), ::source_literals::str_rename_city.ptr(), 0x17, name, 0x44, 0);
				// The name taken unless it is empty or another city's.
				if (static_cast<uint32_t>(rename_popup->show(0, 0))) break;
				civ3::engine::string_trim(snippet_state::entered_text()[0].ptr());
				bool ok = snippet_state::entered_text()[0][0] != 0;
				IdList* cities = &the_city_list();
				for (int32_t i = 0; ok && i <= cities->last; ++i) {
					City* other = static_cast<City*>(cities->object(i));
					if (other && other != city && snippet_state::entered_text()[0][0] &&
					    crt::same_ignoring_case(other->name.ptr(), snippet_state::entered_text()[0].ptr()))
						ok = false;
				}
				if (ok) break;
				rename_popup->set_script_text(civ3::script_path().ptr(), ::civ3::source_literals::str_bad_city_name.ptr(), ui::none, 0, civ3::net::is_multiplayer() ? Popup::not_now : 0u, 0);
				rename_popup->show(0, 0);
			}
			if (civ3::net::is_multiplayer()) {
				the_mp_object().MpObject::send_city_name(city, snippet_state::entered_text()[0].ptr());
			} else {
				// lstrcpynA's: at most 23 bytes and a NUL.
				city->name.assign_capped(snippet_state::entered_text()[0].data(), 0x18);
				static_cast<Window*>(self)->refresh();
			}
			break;
		}
		case 7:
			if (!civ3::the_scenario().game_setup.unknown_1a72)
				the_aerial_view().open_on(static_cast<City*>(city));
			break;
		case 8: self->disorder_report(city, 0); break;
		case 9:
			self->production_menu(city, sx, sy);
			break;
		case 10: city->hurry(civ3::game_state, 0); break;
		case 11:
			if (civ3::net::is_multiplayer()) the_mp_object().MpObject::send_city_citizens(city->id, ui::none, ui::none, ui::none, 0);
			else city->draft(civ3::game_state);
			break;
		case 12: civ3::ui::city_espionage_menu(city); break;
		case 13:
			governor_city() = city->id;
			the_governor().open_dialog();
			break;
		case 14: case 15: {
			// The rally point's modes, which a click on a tile ends
			// (MainScreen::perform_action).
			const int32_t mode = id == 14 ? 20 : 21;
			self->mode_city = city->id;
			if (self->mode_5 || self->mode != mode) {
				self->mode = mode;
				self->mode_5 = 0;
				static_cast<Window*>(self)->Window::set_cursor_image(&editor_cursor_images()[id == 14 ? 8 : 9], 0, 0);
				civ3::engine::cursor_update();
			}
			break;
		}
		case 16:
			if (civ3::net::is_multiplayer()) {
				the_mp_object().MpObject::send_city_rally(self->mode_city, ui::none, ui::none);
			} else {
				city->rally_x = -1;
				city->rally_y = -1;
			}
			break;
		case 17: city->set_landmass_rally(civ3::game_state, static_cast<int32_t>(ui::none), static_cast<int32_t>(ui::none)); break;
		case 18: {
			char* const name = city->name.ptr();
			ZeroFilled<GamePopup> abandon_popup_storage;
			Popup* abandon_popup = abandon_popup_storage.get();
			civ3::engine::text_param_string(0, name, static_cast<int32_t>(ui::none), static_cast<int32_t>(ui::none));
			abandon_popup->set_script_text(civ3::script_path().ptr(), ::source_literals::str_confirm_abandon_city.ptr(), ui::none, 0, Popup::cancel, 0);
			if (!static_cast<uint32_t>(abandon_popup->show(0, 0))) {
				if (civ3::net::is_multiplayer()) {
					// The other players are told, with the city's size's level.
					Popup* form = static_cast<Popup*>(civ3::ui::get_popup_form());
					civ3::engine::text_param_string(0, name, static_cast<int32_t>(ui::none), static_cast<int32_t>(ui::none));
					const int32_t size = city->population.size;
					const auto max_size = [&](uint32_t k) {
						return the_scenario().rules.city_level_max_size[k];
					};
					const int32_t level = size > max_size(1) ? 2 : size > max_size(0) ? 1 : 0;
					civ3::engine::text_param_int(0, level + 1);
					form->set_script_text(civ3::script_path().ptr(), ::source_literals::str_mp_abandon_city_timer.ptr(), ui::none, 0, civ3::net::is_multiplayer() ? Popup::not_now : 0u, 0);
					form->show(0, 0);
					the_mp_object().MpObject::send_abandon_city(city->id, self->screen_player, 0);
				} else {
					self->abandon_city(city->id, self->screen_player);
				}
			}
			break;
		}
		default: {
			// A type's Civilopedia* entry, or a unit: one of the player's
			// selected (and the menu opened again with Shift held), another's
			// [guess: its info].
			const int32_t count = type_count();
			if (id < count + 0x13) {
				const uint32_t link = static_cast<uint32_t>(the_civilopedia().linked_entry(id - 0x13, 9));
				the_civilopedia().show_entry(static_cast<int32_t>(link), 1);
				break;
			}
			Unit* v(static_cast<Unit*>(units->object(id - count - 0x13)));
			if (!v) break;
			if (v->owner != self->screen_player) {
				self->other_unit(v, 1);
				break;
			}
			v->select(civ3::game_state);
			if (platform::input::is_key_down(platform::input::Key::shift)) continue;
		}
		}
		break;
	}
	if (types) civ3::crt::operator_delete(types);
}

namespace civ3::ui {

// 0x005aa820
void open_tile_info(Form* self, int32_t sx, int32_t sy, int32_t player) {
	int32_t sx_slot_storage = sx;
	int32_t sy_slot_storage = sy;
	int32_t tile_y_storage{};
	int32_t tile_x_storage{};
	int32_t& tile_x = tile_x_storage, &tile_y = tile_y_storage;
	int32_t shields_storage{};
	int32_t food_storage{};
	int32_t& food = food_storage, &shields = shields_storage;
	int32_t commerce{};
	civ3::FixedString<4> digits{};
	int32_t& at_x = sx_slot_storage, &at_y = sy_slot_storage;
	TileInfo* info = static_cast<TileInfo*>(self);
	Sprite* sprite = &info->background;
	Button* button = &info->close_button;
	Surface* box = info;
	ZeroFilled<Surface> art_storage;
	Surface* art = art_storage.get();
	char* const path = the_scenario().resolve(civ3::game_state, ::source_literals::str_tile_info_pcx.ptr(), true);
	art->Surface::read_pcx(path, nullptr, 0, 0x100, 2);
	sprite->from_surface(art, 0, 0, 0x100, 0xad, 1, 1);
	art->Surface::release_surface();
	// Nothing where the point gives no tile (0 is the place's, here).
	if (static_cast<uint32_t>(civ3::the_main_screen().tile_from_point(sx, sy, &tile_x, &tile_y))) return;
	const int32_t x = tile_x, y = tile_y;
	civ3::the_main_screen().tile_to_point(x, y, &at_x, &at_y);
int32_t left = at_x - ((the_map().zoomed(civ3::game_state) ? 0x40 : 0x80) >> 1);
	int32_t top = at_y + 9 - ((the_map().zoomed(civ3::game_state) ? 0x20 : 0x40) >> 1);
	if (left < 0) left = 0;
	const int32_t width = static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario().screen_width));
	if (left + 0x100 > width) left = width - 0x100;
	if (top < 0) top = 0;
	const int32_t height = static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario().screen_height));
	if (top + 0xad > height) top = height - 0xad;
	at_x = left;
	at_y = top;
	self->Form::create(left, top, 0x100, 0xad, ::civ3::source_literals::str_none.ptr(), 0x20, static_cast<civ3::Window*>(&civ3::the_main_screen()), nullptr, nullptr);
	self->Form::clear(0x80000000u);
	// The close button, of the sprites' size, at the top right.
	const uint32_t bw = close_button_sprites()[0].width;
	const uint32_t bh = close_button_sprites()[0].height;
	button->create_button(nullptr, 0xa, 0xf6 - (static_cast<int32_t>(bw)), 0xa, static_cast<int32_t>(bw), static_cast<int32_t>(bh), self, 0);
	for (uint32_t k = 0; k < 3; ++k) button->images[k] = &close_button_sprites()[k];
	static_cast<Window*>(button)->close();
	Map* map = &the_map();
	const auto tile = [&] {
		const uint32_t index = (static_cast<uint32_t>(map->width >> 1) * static_cast<uint32_t>(y) + ((static_cast<uint32_t>(x) & 0xffff) >> 1)) & 0xffff;
		return map->tile(civ3::game_state, static_cast<int32_t>(index));
	};
Game* game = &the_game();
	const auto debug = [&](uint32_t bit) {
		if (civ3::net::is_multiplayer()) game->debug_bits &= ~Game::debug_bits_cleared_in_multiplayer;
		return (game->debug_bits & bit) == bit;
	};
	const auto style = [&] {
		DrawingFont* font = civ3::ui::font_get(0xc, 0);
		box->Surface::set_font(font, nullptr, nullptr, nullptr);
		box->Surface::set_style0(0x80000000, 0xffffffff, 2, 2);
	};
	const auto label = [&](uint32_t offset) {
		return civ3::the_text_buffer().check_ptr(text_labels()[offset / sizeof(uint32_t)]);
	};
	const auto append = [&](const char* text) {
		temp_str().append(cstr::view(text));
	};
	const auto number = [&](int32_t v) {
		civ3::crt::write_decimal(digits.ptr(), v);
		append(digits.ptr());
	};
	const auto draw = [&](int32_t at_left, int32_t at_top) {
		const uint32_t n = static_cast<uint32_t>(temp_str().size());
		box->Surface::draw_text(temp_str().ptr(), static_cast<uint32_t>(at_left), static_cast<uint32_t>(at_top), static_cast<int32_t>(n));
	};
	const uint32_t bit = 1u << (static_cast<uint32_t>(civ3::player(civ3::game_state, player)->id) & 31);
	const bool explored = (tile()->explored & bit) || (!civ3::net::is_multiplayer() && debug(4));
	if (!explored) {
		sprite->draw(self ? box : nullptr, 0, 0, nullptr);
		style();
		civ3::temp_str()[0] = 0;
		append(label(labels::no_information));
		draw(0x1e, 0x7e);
	} else {
		const uint8_t was_zoomed = civ3::the_scenario().map_zoomed;
		the_scenario().map_zoomed = 0;
		the_map_renderer().draw_info_tile(the_main_screen().screen_player, 0x80, 0x37, self ? box : nullptr, x, y);
		the_scenario().map_zoomed = was_zoomed;
		sprite->draw(self ? box : nullptr, 0, 0, nullptr);
		const auto yield = [&]<auto Fn> {
			const int32_t owner = the_main_screen().screen_player;
			const int32_t terrain = tile()->terrain_type();
			return (map->*Fn)(civ3::game_state, x, y, terrain, owner, 0, nullptr);
		};
		food = yield.operator()<&Map::food_yield_at>();
		shields = yield.operator()<&Map::shield_yield_at>();
		commerce = yield.operator()<&Map::commerce_yield_at>();
		style();
		civ3::temp_str()[0] = 0;
		append(label(labels::food));
		append(::civ3::source_literals::str_space.ptr());
		number(food);
		append(::civ3::source_literals::str_space.ptr());
		append(::civ3::source_literals::str_space.ptr());
		append(label(labels::gold_yield));
		append(::civ3::source_literals::str_space.ptr());
		number(commerce);
		draw(0x62, 0x7c);
		civ3::temp_str()[0] = 0;
		append(label(labels::shields));
		append(::civ3::source_literals::str_space.ptr());
		number(shields);
		draw(0x6e, 0x8a);
		Tile* t = tile();
		civ3::temp_str()[0] = 0;
		const bool landmark = static_cast<uint8_t>(t->is_landmark()) != 0;
		biq::Terrain* terrain = &the_scenario().terrains[t->terrain_type()];
		append((landmark ? terrain->get_landmark_name()
		                 : terrain->get_name()));
		draw(0x1e, 0x6e);
		const int32_t resource = static_cast<int32_t>(
			debug(8) ? static_cast<uint32_t>(t->get_resource())
			         : static_cast<uint32_t>(t->resource_visible_to(civ3::game_state, player)));
		if (resource != -1) {
			civ3::temp_str()[0] = 0;
			append(the_scenario().resources[resource].name.ptr());
			draw(0x1e, 0x8a);
		}
	}
	if (!civ3::net::is_multiplayer() && debug(4)) {
		// The tile's place, in the middle of its picture's width.
		style();
		civ3::temp_str()[0] = 0;
		append(::civ3::source_literals::str_open_paren.ptr());
		number(x);
		append(::civ3::source_literals::str_comma_space.ptr());
		number(y);
		append(::civ3::source_literals::str_close_paren.ptr());
		const uint32_t w = the_map().zoomed(civ3::game_state) ? 0x40 : 0x80;
		const uint32_t n = static_cast<uint32_t>(temp_str().size());
		box->Surface::draw_text_in(temp_str().ptr(), w, 0, 0x1e, 0xf, static_cast<int32_t>(n));
	}
	close_popups(false);
	static_cast<::civ3::Window*>(self)->open(0);
	static_cast<Window*>(button)->open(0);
	static_cast<::civ3::Window*>(self)->run(0, 0, 0);
}

} // namespace civ3::ui

int32_t civ3::MainScreen::choose_player(int32_t chosen, int32_t first) {
	ZeroFilled<GamePopup> popup_storage;
	Popup* popup = popup_storage.get();
	popup_player_list() = 6;
	// The game popup's own slot, called explicitly.
	static_cast<GamePopup*>(popup)->GamePopup::set_script_text(script_path().ptr(), ::source_literals::str_editor_who.ptr(), -1, 0, 0x40, 0);
	Game* game = &the_game();
	for (int32_t p = first; p < static_cast<int32_t>(Player::count); ++p) {
		Player* who = player(civ3::game_state, p);
		if (!(game->player_bits & (1u << (who->id & 0x1f)))) continue;
		char* const noun = who->civ_noun(civ3::game_state);
		popup->choices()->add_choice(noun, p);
	}
	if (chosen >= 0) popup->preset = chosen;
	const int32_t picked = popup->show(0, 0);
	popup_player_list() = 0;
	return picked;
}

