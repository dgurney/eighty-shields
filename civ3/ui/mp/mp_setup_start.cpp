// The multiplayer game's start after the setup screen's Launch
// (civ3/include/civ3/ui/mp_setup_screen.h): the game and its map made from
// the setup, the players' records put to their players, and the wait for
// the other machines.

#include "civ3/net/layer_globals.h"
#include "civ3/net/state.h"
#include "civ3/game/audio.h"
#include "civ3/engine/window.h"
#include "civ3/game/clamp.h"
#include "civ3/game/game.h"
#include "civ3/ui/error_message.h"
#include "civ3/engine/timer.h"
#include "civ3/globals.h"
#include "civ3/net/multiplayer.h"
#include "civ3/source_literals.h"
#include "civ3/text.h"
#include "civ3/game/espionage.h"
#include "civ3/game/map_queries.h"
#include "civ3/game/map_scenario.h"
#include "civ3/game/map_slots.h"
#include "civ3/game/new_game.h"
#include "civ3/game/prefs.h"
#include "civ3/game/random.h"
#include "civ3/game/save.h"
#include "civ3/game/scenario_load.h"
#include "civ3/game/sight.h"
#include "civ3/net/message.h"
#include "civ3/net/poll.h"
#include "civ3/net/screens.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/map_view.h"
#include "civ3/exe_names.h"

namespace {
namespace source_literals {

CIV3_STRING(str_waiting_for_session, "WAITINGFORSESSION");

} // namespace source_literals
} // namespace

#include "civ3/ui/mp_setup_screen.h"

#include <bit>
#include <cstring>

#include "civ3/ui/front_end.h"
#include "civ3/ui/state.h"
#include "platform/input.h"
#include "platform/timer.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/leader.h"
#include "civ3/game/biq/world_size.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/net/layer.h"
#include "civ3/net/mp_object.h"
#include "civ3/net/setup_screen_messages.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/name_list.h"
#include "civ3/ui/popup.h"
#include "civ3/game/state.h"

namespace civ3::ui {

namespace {

// The start's frame: its depth after it saves four registers, and below
// the entry esp its waiting popup (a game popup of its own vtables), the
// go message, the scenario's civilizations and a neighbour's offsets.

// The local machine's record, as mp_local_player_slot finds it, inlined.
int32_t local_slot() {
	if (!civ3::the_mp_object().unknown_1c) return civ3::the_main_screen().screen_player;
	for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k)
		if (mp_player::record(k)->id == civ3::net::layer_local_id()) return k;
	return 0;
}

bool in_game(Player* p) { return (the_game().player_bits >> (static_cast<uint32_t>(p->id) & 31)) & 1; }

// A map index's tile: its row, and its column of the row's half-width,
// shifted by the row's parity, as the map's x of a diamond.
void tile_of(int32_t index, int32_t& x, int32_t& y) {
	const int32_t i = index & 0xffff, half = civ3::the_map().width >> 1;
	y = i / half;
	x = i % half * 2 + (y & 1);
}

// The main screen opened on the game: the turn window, the screen cleared,
// the interface started and the map laid out.
void open_main_screen() {
	civ3::ui::window_open(&the_turn_window(), 0);
	static_cast<civ3::Form*>(&civ3::the_main_screen())->Form::clear(0x80000000);
	civ3::the_main_gui().start();
	map_view().lay_out(-1, -1, 1);
	map_view().update();
}

// A new game's settings from the setup: the game's limits and victory
// conditions (0 for each of the first ones its default), and the map's
// generation, or a scenario's map set up with the records' civilizations.
void set_up_new_game() {
	mp_setup::MpSetup* setup = &mp_setup::the_mp_setup();
	Game* game = &the_game();
	Map* map = &civ3::the_map();
	const auto records = [&](auto&& each) {
		for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k) each(mp_player::record(k), k);
	};
	civ3::the_mp_object().clock_started = 0;
	civ3::the_mp_object().clock = 0;
	game->human_players = 0;
	uint32_t humans = 0;
	records([&](mp_player::Record* r, int32_t) {
		if (r->civ != -1 && r->kind == mp_player::remote) humans |= 1u << (static_cast<uint32_t>(r->slot) & 31);
	});
	game->human_players = humans;
	int32_t played = 0;
	records([&](mp_player::Record* r, int32_t) {
		if (r->kind == mp_player::remote || r->kind == mp_player::ai) ++played;
	});
	civ3::the_map().civ_count = civ3::clamp_int(played, 1, 0x1f);
	if (civ3::the_scenario().sections_loaded[1] == 0) {
		civ3::game::reset(civ3::game_state);
		map->world.world_size = civ3::clamp_int(setup->world_size, 0, 4);
		const auto size = [&] {
			return (civ3::the_scenario().world_sizes + map->world.world_size);
		};
		map->width = civ3::clamp_int(size()->width, 0x10, 0x16a) & ~1;
		map->height = civ3::clamp_int(size()->height, 0x10, 0x16a) & ~1;
		map->civ_distance = civ3::clamp_int(size()->civ_distance, 1, 0x16a);
		map->world.aridity = civ3::clamp_int(setup->aridity, 0, 3);
		map->world.chosen_barbarian_activity = civ3::clamp_int(setup->barbarians, -1, 4);
		map->world.ocean_coverage = civ3::clamp_int(setup->ocean_coverage, 0, 4);
		map->world.age = civ3::clamp_int(setup->age, 0, 3);
		map->world.landmass = civ3::clamp_int(setup->landmass, 0, 3);
		map->world.temperature = civ3::clamp_int(setup->temperature, 0, 3);
		// The records with a civilization chosen that the civilization's
		// slot 0 allows (with 7) [what: not known, its test].
		int32_t chosen = 0;
		for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k) {
			mp_player::Record* r = mp_player::record(k);
			const int32_t kind = r->kind, civ = r->civ;
			if (kind == mp_player::open || kind == mp_player::closed || civ <= 0 ||
			    civ >= civ3::the_scenario().civilization_count)
				continue;
			biq::Civilization* record = &civ3::the_scenario().civilizations[civ];
			if (static_cast<uint8_t>(record->has_trait(biq::Civilization::seafaring))) ++chosen;
		}
		civ3::the_map().prepare_generation(civ3::game_state);
		civ3::the_map().generate_world(civ3::game_state, static_cast<int32_t>(setup->seed), chosen);
		return;
	}
	// A scenario's map: its start locations given to the played records'
	// civilizations, a random one as -2.
	const int32_t count = played;
	int32_t civs_storage[32]{};
	auto&& civs = civs_storage;
	for (uint32_t i = 0; i < std::size(civs); ++i) civs[i] = -1;
	for (int32_t i = 0; i < count; ++i) {
		const int32_t civ = mp_player::record(i + 1)->civ;
		civs[i] = civ >= civ3::the_scenario().civilization_count ? -2 : civ;
	}
	civ3::the_map().set_up_scenario(civ3::game_state, count, civs);
	for (int32_t i = 0; i < count; ++i) {
		const int32_t civ = civs[i];
		mp_player::record(i + 1)->civ = civ == -2 ? civ3::the_scenario().civilization_count : civ;
	}
}

// The new game's players set up from the records, and each host's
// player's start seen: its units' sight and the tiles about its start.
void start_new_game(int32_t host_count) {
	set_up_new_game();
	civ3::the_main_screen().screen_player = local_slot();
	mp_start_players();
	const int32_t screen = civ3::the_main_screen().screen_player;
	civ3::game::initialize_map_music(civ3::game_state, static_cast<uint32_t>(screen), static_cast<uint32_t>(player(civ3::game_state, screen)->era), 1);
	for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k) {
		mp_player::Record* r = mp_player::record(k);
		if (r->id != 0) player(civ3::game_state, k)->repeat_unit_production = r->repeat_unit_production;
	}
	Map* map = &civ3::the_map();
	for (int32_t p = 1; p < host_count + 1; ++p) {
		Player* who = player(civ3::game_state, p);
		who->refresh_unit_sight(civ3::game_state);
		if (p == civ3::the_main_screen().screen_player) {
			civ3::the_main_screen().map_view_flags() |= 1;
			civ3::ui::window_refresh(static_cast<civ3::Form*>(&civ3::the_main_gui()));
		}
		const int32_t start = map->start_locations[p];
		if (start < 0) continue;
		int32_t x, y;
		tile_of(start, x, y);
		for (int32_t n = 0; n < 0x15; ++n) {

			int32_t dy_storage{};
			int32_t dx_storage{};
			int32_t& dx = dx_storage, &dy = dy_storage;
			civ3::map::neighbor_offset(n, &dx, &dy);
			const uint32_t wraps = map->wrap_flags;
			const int32_t width = map->width, height = map->height;
			int32_t nx = dx + x;
			if (wraps & Map::wraps_x) {
				if (nx < 0) nx += width;
				else if (nx >= width) nx -= width;
			}
			int32_t ny = dy + y;
			if (wraps & Map::wraps_y) {
				if (ny < 0) ny += height;
				else if (ny >= height) ny -= height;
			}
			// The original keeps the low 16 bits of each, so a tile off the
			// map's top or left is past its end.
			nx &= 0xffff;
			ny &= 0xffff;
			if (nx < width && ny < height) who->reveal_tile(civ3::game_state, nx, ny);
		}
	}
	MpSession* screen_ = &the_mp_session();
	// The records' players: each machine's record its own index (and its
	// number [what: not known, unknown_620]) in a new game of its own, else
	// its number for its player.
	if ((!screen_->sends_scenario || mp_setup::the_mp_setup().game_kind == 3) && !screen_->from_save) {
		for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k) {
			mp_player::Record* r = mp_player::record(k);
			if (r->id == 0) continue;
			r->player = k;
			r->slot = k;
		}
	} else {
		for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k) {
			mp_player::Record* r = mp_player::record(k);
			if (r->id != 0) r->player = r->slot;
		}
	}
}

// A saved game's start: the screen player this machine's record's, the
// people's players, the records' names the players' leaders', the main
// screen opened, and the players out of the game that no AI's record keeps
// checked for their elimination.
void start_saved_game() {
	Game* game = &the_game();
	const int32_t local = local_slot();
	game->random.state = mp_setup::the_mp_setup().seed;
	game->human_players = 0;
	civ3::the_main_screen().screen_player = mp_player::record(local)->player;
	uint32_t humans = 0;
	for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k) {
		mp_player::Record* r = mp_player::record(k);
		if (r->kind == mp_player::remote) humans |= 1u << (static_cast<uint32_t>(r->player) & 31);
	}
	game->human_players = humans;
	for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k) {
		mp_player::Record* r = mp_player::record(k);
		Player* p = player(civ3::game_state, r->player);
		if (!in_game(p)) continue;
		r->name.assign(cstr::view((p->leader_name(civ3::game_state))));
		if (k == local_slot()) civ3::net::set_player_name(r->name.ptr());
	}
	open_main_screen();
	for (int32_t i = 0; i < 32; ++i) {
		Player* p = player(civ3::game_state, i);
		const int32_t id = p->id;
		if (!((game->player_bits >> (static_cast<uint32_t>(id) & 31)) & 1) || id == 0 || ((game->human_players >> (static_cast<uint32_t>(id) & 31)) & 1)) continue;
		if (mp_setup::the_mp_setup().game_type != 2) {
			bool kept = false;
			for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k) {
				mp_player::Record* r = mp_player::record(k);
				if (r->player == i && r->kind == mp_player::ai) kept = true;
			}
			if (kept) continue;
		}
		p->check_elimination(civ3::game_state, -1, 0, true);
	}
	civ3::the_main_screen().select_unit(nullptr, 0);
}

} // namespace

uint32_t mp_setup_screen(int32_t, int32_t) {
	MpSession* screen = &the_mp_session();
	mp_setup::MpSetup* setup = &mp_setup::the_mp_setup();
	Game* game = &the_game();
	civ3::ui::input_resume();
	if (!screen->from_save && !screen->sends_scenario)
		for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k) mp_player::record(k)->player = k;
	if (setup->game_kind == 0) {
		civ3::the_scenario().load_default(civ3::game_state, false);
		civ3::game::reset(civ3::game_state);
		civ3::the_map().civ_count = civ3::clamp_int(8, 1, 0x1f);
	}
	if (!screen->from_save) {
		// The setup's limits and victory conditions, each of the first 0
		// for its default.
		game->difficulty = setup->difficulty;
		game->flags = setup->rules;
		game->turn_limit = civ3::clamp_int(setup->turn_limit == 0 ? 540 : setup->turn_limit, 1, 1000);
		game->victory_point_limit = setup->victory_points == 0 ? 50000 : setup->victory_points;
		game->time_limit = setup->time_limit != 0 ? static_cast<uint32_t>(setup->time_limit) * 60000 : 0;
		auto& victory = game->unknown_340;
		const auto or_default = [](int32_t v, int32_t d) { return v == 0 ? d : v; };
		victory[0] = or_default(setup->victory[0], 1);
		victory[1] = or_default(setup->victory[1], 20000);
		victory[2] = or_default(setup->victory[2], 100000);
		victory[3] = or_default(setup->victory[3], 66);
		victory[4] = or_default(setup->victory[4], 66);
		victory[5] = setup->victory[5];
		victory[6] = setup->victory[6];
		victory[7] = setup->victory[7];
		victory[8] = setup->victory[8];
		victory[9] = setup->victory[9];
		victory[10] = setup->victory[10];
		game->gold_for_capture = setup->gold_for_capture;
		game->aggression = setup->aggression;
	}
	const int32_t host_count = setup->machine_count;
	mp_sort_player_records();
	game->random.state = setup->seed;
	if (screen->from_save) start_saved_game();
	else start_new_game(host_count);

	// The wait for the other machines, under the popup that says so, which
	// the original constructs inline in its frame.
	civ3::the_mp_object().unknown_1c = 0;
	ZeroFilled<MpWaitingPopup> popup_storage;
	MpWaitingPopup* popup = popup_storage.get();
	popup->set_script_text(script_path().ptr(), ::source_literals::str_waiting_for_session.ptr(), -1, 0, 0, 0);
	static_cast<Popup*>(popup)->flags = 0x16040;
	static_cast<Popup*>(popup)->show(0, 0);
	civ3::the_main_screen().start_turns();
	the_advisor_map_view().lay_out(0x12c, 0x91, 1);
	// The view on this machine's start, or its current unit (the flag just
	// cleared, the screen player's start).
	int32_t x, y;
	tile_of(civ3::the_map().start_locations[local_slot()], x, y);
	if (!screen->from_save) open_main_screen();
	Unit* unit = civ3::the_main_screen().current_unit_holder.current_unit;
	if (unit) {
		Unit* u = unit;
		civ3::the_main_screen().center_on(u->x, u->y, 0, 0, 0);
	} else {
		civ3::the_main_screen().center_on(x & 0xffff, y & 0xffff, 0, 0, 0);
	}
	civ3::the_map().reveal(civ3::game_state, static_cast<bool>(civ3::the_scenario().game_setup.map_visible));
	if (civ3::the_scenario().sections_loaded[1] != 0 && !screen->from_save) {
		civ3::the_map().place_scenario_things(civ3::game_state);
		if (civ3::the_main_screen().cursor_busy_flag() || static_cast<civ3::Window*>(civ3::the_main_screen().cursor_object())->Window::shown()) {
			platform::input::set_cursor(static_cast<platform::input::SystemCursor>(civ3::the_main_screen().cursor_handle()));
			civ3::the_main_screen().cursor_busy_flag() = 0;
		}
		static_cast<civ3::Form*>(civ3::the_main_screen().cursor_object())->Form::reset_form();
	}
	MpObject* object = &civ3::the_mp_object();
	if (object->battle_tiles) civ3::crt::operator_delete(object->battle_tiles);
	object->battle_tiles = static_cast<uint8_t*>(civ3::crt::operator_new(static_cast<uint32_t>(civ3::the_map().tile_count)));
	net::GoMessage go_storage{};
	net::GoMessage* go = &go_storage;
	const auto send_go = [&](uint32_t to, int32_t player) {
		(reinterpret_cast<civ3::net::MessageHead*>(go))->MessageHead::make(static_cast<civ3::net::MessageKind>(static_cast<uint32_t>(net::MessageKind::go)), 0x34, 0, 0);
		go->player = player;
		civ3::net::message_send(static_cast<int32_t>(to), reinterpret_cast<civ3::net::MessageHead*>(go), 8);
	};
	// A client tells the host it waits; the host waits for each client's
	// go, then tells them all, and the game runs.
	if (!civ3::net::is_multiplayer_host()) send_go(~0u, local_slot());
	for (;;) {
		bool waiting;
		if (civ3::net::is_multiplayer_host()) waiting = the_mp_players().gos < setup->machine_count - 1;
		else waiting = !object->running;
		if (!waiting) break;
		if (civ3::net::is_multiplayer()) {
			civ3::net::departures_handle();
			if (civ3::net::is_multiplayer_host()) civ3::the_mp_players().MpPlayers::host_poll();
			civ3::the_mp_object().MpObject::game_poll();
			civ3::engine::pump_messages_step();
		}
		civ3::engine::pump_frame();
	}
	if (civ3::net::is_multiplayer_host()) {
		send_go(0, local_slot());
		const auto now = [&] { return platform::timer::milliseconds(); };
		the_mp_players().started_at = now();
		mp_setup::clear_slots();
		object->running = 1;
		object->go_at = now();
		object->step_began = now();
	}
	civ3::the_main_screen().turn_waiting = 1;
	input_timer().set(&input_tick, 1, 0x42, 0x42);
	civ3::the_animator().collect_units();
	static_cast<civ3::Popup*>(popup)->reset_popup();
	return civ3::quit_game() == 0;
}

void mp_start_players() {
	constexpr platform::input::SystemCursor idc_wait = platform::input::SystemCursor::wait;
	Game* game = &the_game();
	Map* map = &civ3::the_map();
	biq::GameSetup* setup = &civ3::the_scenario().game_setup;
	const auto civ_count = [&] { return civ3::the_scenario().civilization_count; };
	const auto civilization = [&](int32_t civ) {
		return (civ3::the_scenario().civilizations + civ);
	};
	const auto leader = [&](int32_t k) {
		return (civ3::the_scenario().leaders + k);
	};
	const auto leaders = [&] {
		return civ3::the_scenario().leader_count > 0 &&
		       civ3::the_scenario().first_human_player > -1;
	};
	const auto start = [&](int32_t k) -> int32_t& { return map->start_locations[k]; };
	const auto played = [](int32_t kind) { return kind == mp_player::remote || kind == mp_player::ai; };
	// The busy cursor while it works.
	const platform::input::SystemCursor old_cursor = platform::input::cursor();
	platform::input::set_cursor(idc_wait);
	civ3::game::save_version_reset(civ3::game_state);
	bool taken[32] = {};
	int32_t count = 0;
	for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k)
		if (played(mp_player::record(k)->kind)) ++count;
	civ3::game::reset(civ3::game_state);
	game->is_offline_mp = 0;
	game->is_pbem = 0;
	civ3::save::remove_autosaves(civ3::game_state);
	civ3::prefs::write_string(civ3::game_state, ::civ3::source_literals::str_latest_save.ptr(), ::civ3::source_literals::str_none.ptr());
	for (uint32_t p = 0; p < Player::count; ++p) player(civ3::game_state, p)->start(civ3::game_state, -1);
	game->races |= 1;
	game->player_bits |= 1;
	player(civ3::game_state, 0)->start(civ3::game_state, 0);
	// The records' custom names given to their players: the hosts' and the
	// AI's (only the hosts' in a game of type 2) with a start location; a
	// host without one is told so.
	for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k) {
		mp_player::Record* r = mp_player::record(k);
		Player* p = player(civ3::game_state, k);
		const int32_t kind = r->kind;
		if (kind == mp_player::closed || kind == mp_player::open) continue;
		if (mp_setup::the_mp_setup().game_type == 2 && kind != mp_player::remote) continue;
		if (start(k) < 0) {
			if (kind == mp_player::remote) civ3::ui::error_message(::civ3::source_literals::str_start_loc_error.ptr(), 1);
			continue;
		}
		using CustomText = civ3::Player::CustomText;
		const auto take = [&](char* from, CustomText into) {
			if (cstr::view(from) == cstr::view((::civ3::source_literals::str_none.ptr()))) return false;
			p->copy_custom_text(into, cstr::view(from));
			return true;
		};
		take(r->adjective.ptr(), CustomText::adjective);
		take(r->formal_name.ptr(), CustomText::formal_name);
		if (take(r->name.ptr(), CustomText::leader_name)) p->custom_gender = r->gender;
		take(r->noun.ptr(), CustomText::noun);
		take(r->title.ptr(), CustomText::leader_title);
	}
	uint32_t humans = game->human_players;
	for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k)
		if (mp_player::record(k)->kind == mp_player::remote) humans |= bit(k);
	game->human_players = humans;
	// The civilizations chosen, then a random one for each played record of
	// random: of a culture whose players share a landmass with it where the
	// culturally linked starts are on, else any not yet in play.
	uint32_t races = game->races;
	for (int32_t i = 1; i <= count; ++i) {
		const int32_t civ = mp_player::record(i)->civ;
		if (taken[i] || start(i) < 0 || civ >= civ_count()) continue;
		taken[i] = true;
		races |= bit(civ);
	}
	game->races = races;
	const auto random_civ = [&](auto&& fits) {
		const int32_t n = civ_count();
		const int32_t from = static_cast<int32_t>(static_cast<uint32_t>(game->random.draw(static_cast<uint32_t>(n - 1))) & 0xffff);
		for (int32_t j = 1; j < civ_count(); ++j) {
			const int32_t civ = (j + from) % (civ_count() - 1) + 1;
			if (!civ3::the_scenario().game_setup.is_playable(civ)) continue;
			if (civilization(civ)->in_play(civ3::game_state)) continue;
			if (fits(civ)) return civ;
		}
		return -1;
	};
	for (int32_t i = 1; i <= count; ++i) {
		mp_player::Record* r = mp_player::record(i);
		if (!played(r->kind) || start(i) < 0 || r->civ < civ_count()) continue;
		int32_t civ = -1;
		if (game->flags & 0x40) {
			civ = random_civ([&](int32_t candidate) {
				for (int32_t m = 1; m <= count; ++m) {
					if (m == i || !taken[m]) continue;
					if (civilization(mp_player::record(m)->civ)->culture_group != civilization(candidate)->culture_group) continue;
					Tile* here = civ3::the_map().tile(civ3::game_state, start(i));
					Tile* there = civ3::the_map().tile(civ3::game_state, start(m));
					const int16_t theirs = there->get_landmass();
					if (here->get_landmass() == theirs) return true;
				}
				return false;
			});
		}
		if (civ < 0) civ = random_civ([](int32_t) { return true; });
		if (civ >= 0) {
			r->civ = civ;
			game->races |= bit(civ);
			taken[i] = true;
			continue;
		}
		// None left: the record has none, and a host's machine is listed as
		// left the game. (The original's trace of it, a call of an empty
		// function, is left out.)
		r->civ = -1;
		if (r->kind != mp_player::remote) continue;
		// mp_slot_add, inlined.
		net::slot_add(static_cast<const char*>(r->name.ptr()), r->id, 0);
	}
	// The starts by a sea of more than 20 tiles; without the scenario's own
	// start locations, the coastal civilizations' (slot 0 with 7) hosts', then
	// their AI's, starts moved to them.
	bool coastal[32] = {};
	for (int32_t p = 1; p < 32; ++p) {
		if (start(p) < 0) continue;
		int32_t x, y;
		tile_of(start(p), x, y);
		const int32_t sea =
		    civ3::the_map().largest_adjacent_sea(x & 0xffff, y & 0xffff);
		if (sea == -1) continue;
		Continent* continent = &the_map().continents[sea];
		if (continent->tile_count > 0x14) coastal[p] = true;
	}
	const auto seafaring = [&](mp_player::Record* r) {
		const int32_t civ = r->civ;
		return civ != 0 && civ != -1 && static_cast<uint8_t>(civilization(civ)->has_trait(biq::Civilization::seafaring));
	};
	if (civ3::the_scenario().start_location_count == 0) {
		for (int32_t i = 1; i <= count; ++i) {
			mp_player::Record* r = mp_player::record(i);
			if (r->kind == mp_player::remote && seafaring(r) && start(i) >= 0 && coastal[i]) coastal[i] = false;
		}
		for (int32_t i = 1; i <= count; ++i) {
			mp_player::Record* r = mp_player::record(i);
			if (!played(r->kind) || !seafaring(r) || start(i) < 0) continue;
			if (coastal[i]) {
				coastal[i] = false;
				continue;
			}
			for (int32_t m = 1; m <= 8; ++m) {
				if (!coastal[m]) continue;
				const int32_t held = start(m);
				map->start_locations[m] = start(i);
				map->start_locations[i] = held;
				coastal[m] = false;
				break;
			}
		}
	}
	for (int32_t i = 1; i <= count; ++i) {
		const int32_t civ = mp_player::record(i)->civ;
		if (!taken[i] || start(i) < 0 || civ >= civ_count()) continue;
		game->player_bits |= bit(i);
		player(civ3::game_state, i)->start(civ3::game_state, civ);
	}
	game->last_player = std::popcount(game->player_bits) - 1;
	// The players' colours: a scenario's leaders' own, then each
	// civilization's default, else its unique one (or the default holder's
	// trade), else the first left.
	uint32_t used = 0, doubled = 0, left = 0, assigned = 0;
	if (leaders()) {
		for (int32_t p = 1; p <= count; ++p) {
			biq::Leader* l = leader(p - 1);
			if (l->custom_civ_data == 0) continue;
			const int32_t colour = l->color;
			if (used & bit(colour)) continue;
			player(civ3::game_state, p)->colour = colour;
			assigned |= bit(p);
			used |= bit(colour);
		}
	}
	for (int32_t p = 0; p <= count; ++p) {
		if (assigned & bit(p)) continue;
		const int32_t colour = civilization(player(civ3::game_state, p)->race)->default_colour;
		if (used & bit(colour)) {
			doubled |= bit(p);
		} else {
			used |= bit(colour);
			player(civ3::game_state, p)->colour = colour;
		}
	}
	if (doubled) {
		for (int32_t p = 0; p <= count; ++p) {
			if (!(doubled & bit(p))) continue;
			biq::Civilization* civ = civilization(player(civ3::game_state, p)->race);
			const int32_t unique = civ->unique_colour;
			if (!(used & bit(unique))) {
				player(civ3::game_state, p)->colour = unique;
				used |= bit(civ->unique_colour);
				continue;
			}
			int32_t q = 0;
			if (p > 0)
				for (; q < p; ++q)
					if (!(doubled & bit(q)) && player(civ3::game_state, q)->colour == civ->default_colour) break;
			const int32_t theirs = civilization(player(civ3::game_state, q)->race)->unique_colour;
			if ((used & bit(theirs)) || (assigned & bit(q))) {
				left |= bit(p);
				continue;
			}
			player(civ3::game_state, p)->colour = unique;
			player(civ3::game_state, q)->colour = civilization(player(civ3::game_state, q)->race)->unique_colour;
			used |= bit(player(civ3::game_state, q)->colour);
		}
		if (left) {
			for (int32_t p = 0; p <= count; ++p) {
				if (!(left & bit(p))) continue;
				for (int32_t colour = 0; colour < 32; ++colour) {
					if (used & bit(colour)) continue;
					left &= ~bit(p);
					player(civ3::game_state, p)->colour = colour;
					used |= bit(colour);
					break;
				}
			}
		}
	}
	// The scenario's alliances: allies in contact with a pact, alliances at
	// war at war.
	for (int32_t p = 0; p <= count; ++p) {
		if (setup->playable_civ_count <= 0) break;
		Player* me = player(civ3::game_state, p);
		const int32_t mine = civ3::the_scenario().game_setup.civ_alliance(me->race);
		if (!mine) continue;
		for (int32_t q = 0; q <= count; ++q) {
			if (q == p) continue;
			const int32_t theirs =
			    civ3::the_scenario().game_setup.civ_alliance(player(civ3::game_state, q)->race);
			if (mine == theirs) {
				me->treaties[q] |= 4;
				me->contact[q] |= 1;
				me->contact[q] |= 2;
			} else if (setup->alliance_wars[mine][theirs] != 0) {
				me->relations[q][0] += 1;
				me->at_war[q] = 1;
				me->contact[q] |= 1;
				me->unknown_bb0[q] = 1000000;
				TripleList* deals = &me->lists[q];
				for (TripleNode* node = deals->head; node;) {
					TripleNode* next = node->next;
					node->delete_with(1);
					node = static_cast<TripleNode*>(next);
				}
				deals->head = nullptr;
				deals->tail = nullptr;
				deals->count = 0;
				me->unknown_cb0[q] += 0x78;
			}
		}
	}
	// A scenario's leaders of starting embassies: each pair of them in
	// contact with embassies.
	if (leaders()) {
		const auto embassies = [&](int32_t k) {
			int32_t id = player(civ3::game_state, k)->id;
			if (id >= 0) --id;
			return leader(id)->start_embassies != 0;
		};
		for (int32_t p = 0; p <= count; ++p) {
			if (setup->playable_civ_count <= 0) break;
			if (!embassies(p)) continue;
			for (int32_t q = 0; q <= count; ++q) {
				if (q == p || !embassies(q)) continue;
				player(civ3::game_state, q)->contact[p] |= 1;
				player(civ3::game_state, q)->establish_embassy(civ3::game_state, p);
				player(civ3::game_state, p)->establish_embassy(civ3::game_state, q);
			}
		}
	}
	if (mp_setup::the_mp_setup().game_kind == 1) setup->unknown_1a72 = 1;
	platform::input::set_cursor(old_cursor);
}

MpWaitingPopup* mp_waiting_popup_delete(MpWaitingPopup* self, int32_t flags) {
	self->~MpWaitingPopup();
	if (flags & 1) crt::operator_delete(self);
	return self;
}

MpWaitingPopup* mp_waiting_popup_surface_delete(Surface* surface, int32_t flags) {
	return mp_waiting_popup_delete(static_cast<MpWaitingPopup*>(Form::from_surface(surface)), flags);
}

} // namespace civ3::ui

