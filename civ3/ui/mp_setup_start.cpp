// The multiplayer game's start after the setup screen's Launch
// (civ3/include/civ3/ui/mp_setup_screen.h): the game and its map made from
// the setup, the players' records put to their players, and the wait for
// the other machines.

#include "civ3/net/layer_globals.h"
#include "civ3/game/native/audio_policy.h"
#include "civ3/engine/native/form_fill.h"
#include "civ3/guest/bytes.h"
#include "civ3/game/clamp.h"
#include "civ3/game/native/game_start.h"
#include "civ3/ui/native/error_message.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/message_pump.h"
#include "civ3/engine/native/timer.h"
#include "civ3/guest/code.h"
#include "civ3/guest/frame.h"
#include "civ3/net/multiplayer.h"
#include "civ3/source_literals.h"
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
#include "civ3/net/screen_views.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/map_view.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_waiting_for_session, "WAITINGFORSESSION");

} // namespace source_literals
} // namespace

#include "civ3/ui/mp_setup_screen.h"

#include <bit>
#include <cstring>

#include "platform/input.h"
#include "platform/timer.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/leader.h"
#include "civ3/game/biq/world_size.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/net/layer.h"
#include "civ3/net/mp_object.h"
#include "civ3/net/setup_screen_messages.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/name_list.h"
#include "civ3/ui/popup.h"


namespace civ3::ui {

namespace {

CIV3_GLOBAL(the_turn_window, turn_window, Window);
CIV3_GLOBAL(the_input_timer, input_timer, EngineTimer);
CIV3_GLOBAL(the_advisor_map_view, advisor_map_view, MapView);


uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// The start's frame: its depth after it saves four registers, and below
// the entry esp its waiting popup (a game popup of its own vtables), the
// go message, the scenario's civilizations and a neighbour's offsets.
constexpr uint32_t depth = 0x27ac;
constexpr uint32_t popup_at = 0x26c0, message_at = 0x2774, civs_at = 0x2740, dx_at = 0x2778, dy_at = 0x277c;

int32_t clamp(rc::Cpu& c, int32_t v, int32_t lo, int32_t hi) {
	return civ3::direct_at<civ3::clamp_int>(c, depth, v, lo, hi);
}

bool hosts(rc::Cpu& c) { return static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer_host>(c, depth)) != 0; }

// The local machine's record, as mp_local_player_slot finds it, inlined.
int32_t local_slot(rc::Cpu& c) {
	if (!civ3::the_mp_object(c).unknown_1c()) return civ3::the_main_screen(c).screen_player();
	for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k)
		if (mp_player::record(c, k).id() == civ3::direct_at<civ3::net::layer_local_id>(c, depth)) return k;
	return 0;
}

bool in_game(rc::Cpu& c, Player p) { return (the_game(c).player_bits() >> (u32(p.id()) & 31)) & 1; }

// A map index's tile: its row, and its column of the row's half-width,
// shifted by the row's parity, as the map's x of a diamond.
void tile_of(rc::Cpu& c, int32_t index, int32_t& x, int32_t& y) {
	const int32_t i = index & 0xffff, half = civ3::the_map(c).width() >> 1;
	y = i / half;
	x = i % half * 2 + (y & 1);
}

// The main screen opened on the game: the turn window, the screen cleared,
// the interface started and the map laid out.
void open_main_screen(rc::Cpu& c) {
	civ3::direct_at<civ3::ui::window_open>(c, depth, the_turn_window(c), 0);
	civ3::direct_at<civ3::engine::form_clear>(c, depth, civ3::Form(c, civ3::the_main_screen(c).addr), 0x80000000);
	civ3::direct_at<civ3::ui::main_gui_start>(c, depth, civ3::the_main_gui(c));
	civ3::direct_at<civ3::ui::map_view_lay_out>(c, depth, civ3::net::screens::map_view(c), -1, -1, 1);
	civ3::direct_at<civ3::ui::map_view_update>(c, depth, civ3::net::screens::map_view(c));
}

// A new game's settings from the setup: the game's limits and victory
// conditions (0 for each of the first ones its default), and the map's
// generation, or a scenario's map set up with the records' civilizations.
void set_up_new_game(rc::Cpu& c) {
	const mp_setup::MpSetup setup = mp_setup::the_mp_setup(c);
	const Game game = the_game(c);
	const Map map = civ3::the_map(c);
	const auto records = [&](auto&& each) {
		for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k) each(mp_player::record(c, k), k);
	};
	civ3::the_mp_object(c).clock_started() = 0;
	civ3::the_mp_object(c).clock() = 0;
	game.human_players() = 0;
	uint32_t humans = 0;
	records([&](mp_player::Record r, int32_t) {
		if (r.civ() != -1 && r.kind() == mp_player::remote) humans |= 1u << (u32(r.slot()) & 31);
	});
	game.human_players() = humans;
	int32_t played = 0;
	records([&](mp_player::Record r, int32_t) {
		if (r.kind() == mp_player::remote || r.kind() == mp_player::ai) ++played;
	});
	civ3::the_map(c).civ_count() = clamp(c, played, 1, 0x1f);
	if (civ3::the_scenario(c).sections_loaded()[1].get() == 0) {
		civ3::direct_at<civ3::game::reset>(c, depth);
		map.world().world_size() = clamp(c, setup.world_size(), 0, 4);
		const auto size = [&] {
			return biq::WorldSize(c, civ3::the_scenario(c).world_sizes().get() +
			                             uint32_t{sizeof(biq::WorldSizeLayout)} * u32(map.world().world_size()));
		};
		map.width() = clamp(c, size().width(), 0x10, 0x16a) & ~1;
		map.height() = clamp(c, size().height(), 0x10, 0x16a) & ~1;
		map.civ_distance() = clamp(c, size().civ_distance(), 1, 0x16a);
		map.world().aridity() = clamp(c, setup.aridity(), 0, 3);
		map.world().chosen_barbarian_activity() = clamp(c, setup.barbarians(), -1, 4);
		map.world().ocean_coverage() = clamp(c, setup.ocean_coverage(), 0, 4);
		map.world().age() = clamp(c, setup.age(), 0, 3);
		map.world().landmass() = clamp(c, setup.landmass(), 0, 3);
		map.world().temperature() = clamp(c, setup.temperature(), 0, 3);
		// The records with a civilization chosen that the civilization's
		// slot 0 allows (with 7) [what: not known, its test].
		int32_t chosen = 0;
		for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k) {
			const mp_player::Record r = mp_player::record(c, k);
			const int32_t kind = r.kind(), civ = r.civ();
			if (kind == mp_player::open || kind == mp_player::closed || civ <= 0 ||
			    civ >= civ3::the_scenario(c).civilization_count())
				continue;
			const biq::Civilization record = civ3::the_scenario(c).civilizations()[u32(civ)];
			if (static_cast<uint8_t>(record.has_trait_at(c, depth, biq::Civilization::seafaring))) ++chosen;
		}
		civ3::direct_at<civ3::map::prepare_generation>(c, depth, civ3::the_map(c));
		civ3::direct_at<civ3::map::generate_world>(c, depth, civ3::the_map(c),
			static_cast<int32_t>(setup.seed()), chosen);
		return;
	}
	// A scenario's map: its start locations given to the played records'
	// civilizations, a random one as -2.
	const int32_t count = played;
	const Array<Field<int32_t>, 32> civs = Frame(c).local<int32_t[32]>(civs_at);
	for (uint32_t i = 0; i < civs.count; ++i) civs[i] = -1;
	for (int32_t i = 0; i < count; ++i) {
		const int32_t civ = mp_player::record(c, i + 1).civ();
		civs[u32(i)] = civ >= civ3::the_scenario(c).civilization_count() ? -2 : civ;
	}
	civ3::direct_at<civ3::map::set_up_scenario>(c, depth, civ3::the_map(c), count, civs.addr);
	for (int32_t i = 0; i < count; ++i) {
		const int32_t civ = civs[u32(i)].get();
		mp_player::record(c, i + 1).civ() = civ == -2 ? civ3::the_scenario(c).civilization_count().get() : civ;
	}
}

// The new game's players set up from the records, and each host's
// player's start seen: its units' sight and the tiles about its start.
void start_new_game(rc::Cpu& c, int32_t host_count) {
	set_up_new_game(c);
	civ3::the_main_screen(c).screen_player() = local_slot(c);
	direct_at<mp_start_players>(c, depth);
	const int32_t screen = civ3::the_main_screen(c).screen_player();
	civ3::direct_at<civ3::game::initialize_map_music>(c, depth, u32(screen), u32(player(c, u32(screen)).era()), 1);
	for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k) {
		const mp_player::Record r = mp_player::record(c, k);
		if (r.id() != 0) player(c, u32(k)).repeat_unit_production() = r.repeat_unit_production();
	}
	const Map map = civ3::the_map(c);
	for (int32_t p = 1; p < host_count + 1; ++p) {
		const Player who = player(c, u32(p));
		civ3::direct_at<civ3::players::refresh_unit_sight>(c, depth, civ3::Player(c, who.addr));
		if (p == civ3::the_main_screen(c).screen_player()) {
			civ3::the_main_screen(c).map_view_flags() |= 1;
			civ3::direct_at<civ3::ui::window_refresh>(c, depth, civ3::Form(c, civ3::the_main_gui(c).addr));
		}
		const int32_t start = map.start_locations()[u32(p)];
		if (start < 0) continue;
		int32_t x, y;
		tile_of(c, start, x, y);
		for (int32_t n = 0; n < 0x15; ++n) {
			const Frame frame(c);
			const Local<int32_t> dx = frame.local<int32_t>(dx_at), dy = frame.local<int32_t>(dy_at);
			civ3::direct_at<civ3::map::neighbor_offset>(c, depth, n, dx.ptr(), dy.ptr());
			const uint32_t wraps = map.wrap_flags();
			const int32_t width = map.width(), height = map.height();
			int32_t nx = dx.get() + x;
			if (wraps & Map::wraps_x) {
				if (nx < 0) nx += width;
				else if (nx >= width) nx -= width;
			}
			int32_t ny = dy.get() + y;
			if (wraps & Map::wraps_y) {
				if (ny < 0) ny += height;
				else if (ny >= height) ny -= height;
			}
			// The original keeps the low 16 bits of each, so a tile off the
			// map's top or left is past its end.
			nx &= 0xffff;
			ny &= 0xffff;
			if (nx < width && ny < height) civ3::direct_at<civ3::players::reveal_tile>(c, depth,
				civ3::Player(c, who.addr), nx, ny);
		}
	}
	const MpSession screen_ = the_mp_session(c);
	// The records' players: each machine's record its own index (and its
	// number [what: not known, unknown_620]) in a new game of its own, else
	// its number for its player.
	if ((!screen_.unknown_ccf() || mp_setup::the_mp_setup(c).game_kind() == 3) && !screen_.unknown_ccc()) {
		for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k) {
			const mp_player::Record r = mp_player::record(c, k);
			if (r.id() == 0) continue;
			r.player() = k;
			r.slot() = k;
		}
	} else {
		for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k) {
			const mp_player::Record r = mp_player::record(c, k);
			if (r.id() != 0) r.player() = r.slot();
		}
	}
}

// A saved game's start: the screen player this machine's record's, the
// people's players, the records' names the players' leaders', the main
// screen opened, and the players out of the game that no AI's record keeps
// checked for their elimination.
void start_saved_game(rc::Cpu& c) {
	const Game game = the_game(c);
	const int32_t local = local_slot(c);
	game.random().state() = mp_setup::the_mp_setup(c).seed();
	game.human_players() = 0;
	civ3::the_main_screen(c).screen_player() = mp_player::record(c, local).player().get();
	uint32_t humans = 0;
	for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k) {
		const mp_player::Record r = mp_player::record(c, k);
		if (r.kind() == mp_player::remote) humans |= 1u << (u32(r.player()) & 31);
	}
	game.human_players() = humans;
	for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k) {
		const mp_player::Record r = mp_player::record(c, k);
		const Player p = player(c, u32(r.player()));
		if (!in_game(c, p)) continue;
		::civ3::Bytes(c, r.name().addr).strcpy(::civ3::Bytes(c, civ3::direct_at<civ3::players::leader_name>(c, depth, civ3::Player(c, p.addr)).addr));
		if (k == local_slot(c)) civ3::direct_at<civ3::net::set_player_name>(c, depth, r.name().addr);
	}
	open_main_screen(c);
	for (int32_t i = 0; i < 32; ++i) {
		const Player p = player(c, u32(i));
		const int32_t id = p.id();
		if (!((game.player_bits() >> (u32(id) & 31)) & 1) || id == 0 || ((game.human_players() >> (u32(id) & 31)) & 1)) continue;
		if (mp_setup::the_mp_setup(c).game_type() != 2) {
			bool kept = false;
			for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k) {
				const mp_player::Record r = mp_player::record(c, k);
				if (r.player() == i && r.kind() == mp_player::ai) kept = true;
			}
			if (kept) continue;
		}
		civ3::direct_at<civ3::players::check_elimination>(c, depth, civ3::Player(c, p.addr), -1, 0, true);
	}
	civ3::direct_at<civ3::ui::main_screen_select_unit>(c, depth, civ3::the_main_screen(c), 0, 0);
}

// The waiting popup's destructor, inlined: the head's, then the popup's:
// its choices' members whole, the radio list's too; its text list's own
// clear called and its base's inlined, the list at 0x13e8 the other way
// round; its buttons' members and bases.
void destruct_waiting_popup(rc::Cpu& c, GamePopup p) {
	destruct_game_popup_start(c, depth, p);
	const PopupChoicesStorage choices = Popup(c, p.addr).choices_storage();
	destruct_popup_choices_members(c, depth, choices, true);
	civ3::direct_at<civ3::ui::list_part_destruct>(c, depth, choices.part());
	civ3::direct_at<civ3::engine::form_destruct>(c, depth, choices.form());
	const auto list_end = [&](NameList list) {
		flc_object_arena(c) = list.base_arena().get();
		list.base_vtable() = CIV3_VTABLE(arena_object_vtable).addr;
	};
	// The vtables of the list and of its virtual base, which the original
	// finds by the list's vbtable: a name list's places it at 0x28
	// (globals::name_list_vbtable), as list_part.cpp's resets take it.
	const auto set_vtables = [&](NameList list, uint32_t vtable, uint32_t vbase) {
		list.vtable() = vtable;
		list.base_vtable() = vbase;
	};
	const NameList texts = p.popup().texts();
	set_vtables(texts, CIV3_VTABLE(name_list_vtable).addr, CIV3_VTABLE(name_list_vbase_vtable).addr);
	civ3::direct_at<civ3::ui::name_list_clear>(c, depth, civ3::NameList(c, texts.addr));
	texts.index() = 0;
	set_vtables(texts, CIV3_VTABLE(name_list_base_vtable).addr, CIV3_VTABLE(name_list_base_vbase_vtable).addr);
	name_list_clear(c, texts);
	texts.index() = 0;
	list_end(texts);
	const NameList other = p.popup().script_button_labels();
	set_vtables(other, CIV3_VTABLE(name_list_vtable).addr, CIV3_VTABLE(name_list_vbase_vtable).addr);
	name_list_clear(c, other);
	other.index() = 0;
	set_vtables(other, CIV3_VTABLE(name_list_base_vtable).addr, CIV3_VTABLE(name_list_base_vbase_vtable).addr);
	civ3::direct_at<civ3::ui::name_list_clear>(c, depth, civ3::NameList(c, other.addr));
	other.index() = 0;
	list_end(other);
	destruct_game_popup_end<Inline::once, Inline::once>(c, depth, p);
}

} // namespace

uint32_t mp_setup_screen(rc::Cpu& c, int32_t, int32_t) {
	const MpSession screen = the_mp_session(c);
	const mp_setup::MpSetup setup = mp_setup::the_mp_setup(c);
	const Game game = the_game(c);
	civ3::direct_at<civ3::ui::input_resume>(c, depth);
	if (!screen.unknown_ccc() && !screen.unknown_ccf())
		for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k) mp_player::record(c, k).player() = k;
	if (setup.game_kind() == 0) {
		civ3::direct_at<civ3::scenario::load_default>(c, depth, civ3::the_scenario(c), false);
		civ3::direct_at<civ3::game::reset>(c, depth);
		civ3::the_map(c).civ_count() = clamp(c, 8, 1, 0x1f);
	}
	if (!screen.unknown_ccc()) {
		// The setup's limits and victory conditions, each of the first 0
		// for its default.
		game.difficulty() = setup.difficulty();
		game.flags() = setup.rules();
		game.turn_limit() = clamp(c, setup.turn_limit() == 0 ? 540 : setup.turn_limit().get(), 1, 1000);
		game.victory_point_limit() = setup.victory_points() == 0 ? 50000 : setup.victory_points().get();
		game.time_limit() = setup.time_limit() != 0 ? u32(setup.time_limit()) * 60000 : 0;
		const Array<Field<int32_t>, 11> victory = game.unknown_340();
		const auto or_default = [](int32_t v, int32_t d) { return v == 0 ? d : v; };
		victory[0] = or_default(setup.victory()[0], 1);
		victory[1] = or_default(setup.victory()[1], 20000);
		victory[2] = or_default(setup.victory()[2], 100000);
		victory[3] = or_default(setup.victory()[3], 66);
		victory[4] = or_default(setup.victory()[4], 66);
		victory[5] = setup.victory()[5].get();
		victory[6] = setup.victory()[6].get();
		victory[7] = setup.victory()[7].get();
		victory[8] = setup.victory()[8].get();
		victory[9] = setup.victory()[9].get();
		victory[10] = setup.victory()[10].get();
		game.gold_for_capture() = setup.gold_for_capture();
		game.aggression() = setup.aggression();
	}
	const int32_t host_count = setup.machine_count();
	direct_at<mp_sort_player_records>(c, depth);
	game.random().state() = setup.seed();
	if (screen.unknown_ccc()) start_saved_game(c);
	else start_new_game(c, host_count);

	// The wait for the other machines, under the popup that says so.
	const GamePopup popup = Frame(c).local<GamePopup>(popup_at);
	civ3::the_mp_object(c).unknown_1c() = 0;
	civ3::direct_at<civ3::ui::popup_construct>(c, depth, civ3::Popup(c, popup.addr));
	civ3::direct_at<civ3::engine::form_construct>(c, depth, popup.head());
	const Form form = Popup(c, popup.addr).form();
	form.window().vtable() = CIV3_VTABLE(mp_waiting_popup_vtable).addr;
	form.surface().vtable() = CIV3_VTABLE(mp_waiting_popup_part_vtable).addr;
	popup.with_advisor() = 0;
	popup.popup().set_script_text_at(c, depth, script_path(c).addr, ::source_literals::str_waiting_for_session.ptr(), -1, 0, 0, 0);
	Popup(c, popup.addr).flags() = 0x16040;
	direct_at<popup_show>(c, depth, Popup(c, popup.addr), 0, 0);
	civ3::direct_at<civ3::ui::main_screen_start_turns>(c, depth, civ3::the_main_screen(c));
	civ3::direct_at<civ3::ui::map_view_lay_out>(c, depth, the_advisor_map_view(c), 0x12c, 0x91,
		1);
	// The view on this machine's start, or its current unit (the flag just
	// cleared, the screen player's start).
	int32_t x, y;
	tile_of(c, civ3::the_map(c).start_locations()[u32(local_slot(c))], x, y);
	if (!screen.unknown_ccc()) open_main_screen(c);
	const uint32_t unit = civ3::the_main_screen(c).current_unit().get();
	if (unit) {
		const Unit u(c, unit);
		civ3::direct_at<civ3::ui::main_screen_center_on>(c, depth, civ3::the_main_screen(c), u.x(),
			u.y(), 0, 0, 0);
	} else {
		civ3::direct_at<civ3::ui::main_screen_center_on>(c, depth, civ3::the_main_screen(c),
			x & 0xffff, y & 0xffff, 0, 0, 0);
	}
	civ3::direct_at<civ3::map::reveal>(c, depth, civ3::the_map(c),
		static_cast<bool>(civ3::the_scenario(c).game_setup().map_visible()));
	if (civ3::the_scenario(c).sections_loaded()[1].get() != 0 && !screen.unknown_ccc()) {
		civ3::direct_at<civ3::map::place_scenario_things>(c, depth, civ3::the_map(c));
		if (civ3::the_main_screen(c).cursor_busy_flag().get() || civ3::direct_at<civ3::engine::window_shown>(c, depth,
			civ3::Window(c, civ3::the_main_screen(c).cursor_object().addr))) {
			civ3::platform_at<platform::input::set_cursor>(c, depth, civ3::the_main_screen(c).cursor_handle().get());
			civ3::the_main_screen(c).cursor_busy_flag() = 0;
		}
		civ3::direct_at<civ3::engine::form_reset>(c, depth, civ3::Form(c, civ3::the_main_screen(c).cursor_object().addr));
	}
	const MpObject object = civ3::the_mp_object(c);
	if (object.battle_tiles()) civ3::direct_at<civ3::crt::operator_delete>(c, depth, object.battle_tiles().get());
	object.battle_tiles().set(civ3::direct_at<civ3::crt::operator_new>(c, depth, u32(civ3::the_map(c).tile_count())).addr);
	const net::GoMessage go = Frame(c).local<net::GoMessage>(message_at);
	const auto send_go = [&](uint32_t to, int32_t player) {
		civ3::direct_at<civ3::net::message_make>(c, depth, civ3::net::MessageHead(c, go.addr),
			static_cast<civ3::net::MessageKind>(static_cast<uint32_t>(net::MessageKind::go)), 0x34, 0, 0);
		go.player() = player;
		civ3::direct_at<civ3::net::message_send>(c, depth, static_cast<int32_t>(to),
			civ3::net::MessageHead(c, go.addr), 8);
	};
	// A client tells the host it waits; the host waits for each client's
	// go, then tells them all, and the game runs.
	if (!hosts(c)) send_go(~0u, local_slot(c));
	for (;;) {
		bool waiting;
		if (hosts(c)) waiting = the_mp_players(c).gos() < setup.machine_count() - 1;
		else waiting = !object.running();
		if (!waiting) break;
		if (civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) {
			civ3::direct_at<civ3::net::departures_handle>(c, depth);
			if (hosts(c)) civ3::direct_at<civ3::net::host_poll>(c, depth,
				civ3::the_mp_players(c));
			civ3::direct_at<civ3::net::game_poll>(c, depth, civ3::the_mp_object(c));
			civ3::direct_at<civ3::engine::pump_messages_step>(c, depth);
		}
		civ3::direct_at<civ3::engine::pump_frame>(c, depth);
	}
	if (hosts(c)) {
		send_go(0, local_slot(c));
		const auto now = [&] { return civ3::platform_at<platform::timer::milliseconds>(c, depth); };
		the_mp_players(c).started_at() = now();
		mp_setup::clear_slots(c);
		object.running() = 1;
		object.go_at() = now();
		object.step_began() = now();
	}
	civ3::the_main_screen(c).turn_waiting() = 1;
	civ3::direct_at<civ3::engine::timer_set>(c, depth, the_input_timer(c),
		TimerCallback(code_of<&input_tick>().addr), 1, 0x42, 0x42);
	civ3::direct_at<civ3::ui::animator_collect_units>(c, depth, civ3::the_animator(c));
	civ3::direct_at<civ3::ui::popup_reset>(c, depth, civ3::Popup(c, popup.addr));
	const uint32_t result = civ3::net::net_globals::quit_game(c) == 0;
	destruct_waiting_popup(c, popup);
	return result;
}

void mp_start_players(rc::Cpu& c) {
	constexpr uint32_t d = 0xdc;
	constexpr uint32_t idc_wait = 0x7f02;
	const Game game = the_game(c);
	const Map map = civ3::the_map(c);
	const biq::GameSetup setup = civ3::the_scenario(c).game_setup();
	const auto civ_count = [&] { return civ3::the_scenario(c).civilization_count().get(); };
	const auto civilization = [&](int32_t civ) {
		return biq::Civilization(c, civ3::the_scenario(c).civilizations().get() +
		                                uint32_t{sizeof(biq::CivilizationLayout)} * u32(civ));
	};
	const auto leader = [&](int32_t k) {
		return biq::Leader(c, civ3::the_scenario(c).leaders().get() + uint32_t{sizeof(biq::LeaderLayout)} * u32(k));
	};
	const auto leaders = [&] {
		return civ3::the_scenario(c).leader_count() > 0 &&
		       civ3::the_scenario(c).first_human_player() > -1;
	};
	const auto start = [&](int32_t k) -> Field<int32_t> { return map.start_locations()[u32(k)]; };
	const auto bit = [](int32_t k) { return 1u << (u32(k) & 31); };
	const auto played = [](int32_t kind) { return kind == mp_player::remote || kind == mp_player::ai; };
	// The busy cursor while it works.
	const uint32_t old_cursor = civ3::platform_at<platform::input::cursor>(c, d);
	civ3::platform_at<platform::input::set_cursor>(c, d, civ3::platform_at<platform::input::load_cursor>(c, d, 0, idc_wait));
	civ3::direct_at<civ3::game::save_version_reset>(c, d);
	bool taken[32] = {};
	int32_t count = 0;
	for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k)
		if (played(mp_player::record(c, k).kind())) ++count;
	civ3::direct_at<civ3::game::reset>(c, d);
	game.is_offline_mp() = 0;
	game.is_pbem() = 0;
	civ3::direct_at<civ3::save::remove_autosaves>(c, d);
	civ3::direct_at<civ3::prefs::write_string>(c, d, ::civ3::source_literals::str_latest_save.ptr().addr,
		::civ3::source_literals::str_none.ptr().addr);
	for (uint32_t p = 0; p < Player::count; ++p) civ3::direct_at<civ3::players::start>(c, d,
		civ3::Player(c, player(c, p).addr), -1);
	game.races() |= 1;
	game.player_bits() |= 1;
	civ3::direct_at<civ3::players::start>(c, d, civ3::Player(c, player(c, 0).addr), 0);
	// The records' custom names given to their players: the hosts' and the
	// AI's (only the hosts' in a game of type 2) with a start location; a
	// host without one is told so.
	for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k) {
		const mp_player::Record r = mp_player::record(c, k);
		const Player p = player(c, u32(k));
		const int32_t kind = r.kind();
		if (kind == mp_player::closed || kind == mp_player::open) continue;
		if (mp_setup::the_mp_setup(c).game_type() == 2 && kind != mp_player::remote) continue;
		if (start(k) < 0) {
			if (kind == mp_player::remote) civ3::direct_at<civ3::ui::error_message>(c, d,
				::civ3::source_literals::str_start_loc_error.ptr().addr, 1);
			continue;
		}
		const auto take = [&](uint32_t from, uint32_t into) {
			if (::civ3::Bytes(c, from).str() == ::civ3::Bytes(c, ::civ3::source_literals::str_none.ptr().addr).str()) return false;
			::civ3::Bytes(c, into).strcpy(::civ3::Bytes(c, from));
			return true;
		};
		take(r.adjective().addr, p.custom_adjective().addr);
		take(r.formal_name().addr, p.custom_formal_name().addr);
		if (take(r.name().addr, p.custom_leader_name().addr)) p.custom_gender() = r.gender();
		take(r.noun().addr, p.custom_noun().addr);
		take(r.title().addr, p.custom_leader_title().addr);
	}
	uint32_t humans = game.human_players();
	for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k)
		if (mp_player::record(c, k).kind() == mp_player::remote) humans |= bit(k);
	game.human_players() = humans;
	// The civilizations chosen, then a random one for each played record of
	// random: of a culture whose players share a landmass with it where the
	// culturally linked starts are on, else any not yet in play.
	uint32_t races = game.races();
	for (int32_t i = 1; i <= count; ++i) {
		const int32_t civ = mp_player::record(c, i).civ();
		if (taken[i] || start(i) < 0 || civ >= civ_count()) continue;
		taken[i] = true;
		races |= bit(civ);
	}
	game.races() = races;
	const auto random_civ = [&](auto&& fits) {
		const int32_t n = civ_count();
		const int32_t from = static_cast<int32_t>(static_cast<uint32_t>(civ3::direct_at<civ3::random::draw>(c, d,
			civ3::Random(c, game.random().addr), u32(n - 1))) & 0xffff);
		for (int32_t j = 1; j < civ_count(); ++j) {
			const int32_t civ = (j + from) % (civ_count() - 1) + 1;
			if (!civ3::direct_at<civ3::biq::game_setup::is_playable>(c, d,
				civ3::the_scenario(c).game_setup(), civ)) continue;
			if (civ3::direct_at<civ3::biq::civilization::in_play>(c, d,
				civ3::biq::Civilization(c, civilization(civ).addr))) continue;
			if (fits(civ)) return civ;
		}
		return -1;
	};
	for (int32_t i = 1; i <= count; ++i) {
		const mp_player::Record r = mp_player::record(c, i);
		if (!played(r.kind()) || start(i) < 0 || r.civ() < civ_count()) continue;
		int32_t civ = -1;
		if (game.flags() & 0x40) {
			civ = random_civ([&](int32_t candidate) {
				for (int32_t m = 1; m <= count; ++m) {
					if (m == i || !taken[m]) continue;
					if (civilization(mp_player::record(c, m).civ()).culture_group() != civilization(candidate).culture_group()) continue;
					const Tile here = civ3::direct_at<civ3::map::tile>(c, d, civ3::the_map(c),
						start(i));
					const Tile there = civ3::direct_at<civ3::map::tile>(c, d, civ3::the_map(c),
						start(m));
					const int16_t theirs = there.get_landmass_at(c, d);
					if (here.get_landmass_at(c, d) == theirs) return true;
				}
				return false;
			});
		}
		if (civ < 0) civ = random_civ([](int32_t) { return true; });
		if (civ >= 0) {
			r.civ() = civ;
			game.races() |= bit(civ);
			taken[i] = true;
			continue;
		}
		// None left: the record has none, and a host's machine is listed as
		// left the game. (The original's trace of it, a call of an empty
		// function, is left out.)
		r.civ() = -1;
		if (r.kind() != mp_player::remote) continue;
		// mp_slot_add, inlined.
		direct<net::slot_add>(c, gaddr<const char>(r.name().addr), r.id(), 0);
	}
	// The starts by a sea of more than 20 tiles; without the scenario's own
	// start locations, the coastal civilizations' (slot 0 with 7) hosts', then
	// their AI's, starts moved to them.
	bool coastal[32] = {};
	for (int32_t p = 1; p < 32; ++p) {
		if (start(p) < 0) continue;
		int32_t x, y;
		tile_of(c, start(p), x, y);
		const int32_t sea =
		    civ3::direct_at<civ3::map::largest_adjacent_sea>(c, d, civ3::the_map(c),
		    x & 0xffff, y & 0xffff);
		if (sea == -1) continue;
		const Continent continent = the_map(c).continents()[u32(sea)];
		if (continent.tile_count() > 0x14) coastal[p] = true;
	}
	const auto seafaring = [&](const mp_player::Record& r) {
		const int32_t civ = r.civ();
		return civ != 0 && civ != -1 && static_cast<uint8_t>(civilization(civ).has_trait_at(c, d, biq::Civilization::seafaring));
	};
	if (civ3::the_scenario(c).start_location_count() == 0) {
		for (int32_t i = 1; i <= count; ++i) {
			const mp_player::Record r = mp_player::record(c, i);
			if (r.kind() == mp_player::remote && seafaring(r) && start(i) >= 0 && coastal[i]) coastal[i] = false;
		}
		for (int32_t i = 1; i <= count; ++i) {
			const mp_player::Record r = mp_player::record(c, i);
			if (!played(r.kind()) || !seafaring(r) || start(i) < 0) continue;
			if (coastal[i]) {
				coastal[i] = false;
				continue;
			}
			for (int32_t m = 1; m <= 8; ++m) {
				if (!coastal[m]) continue;
				const int32_t held = start(m);
				map.start_locations()[u32(m)] = start(i);
				map.start_locations()[u32(i)] = held;
				coastal[m] = false;
				break;
			}
		}
	}
	for (int32_t i = 1; i <= count; ++i) {
		const int32_t civ = mp_player::record(c, i).civ();
		if (!taken[i] || start(i) < 0 || civ >= civ_count()) continue;
		game.player_bits() |= bit(i);
		civ3::direct_at<civ3::players::start>(c, d, civ3::Player(c, player(c, u32(i)).addr), civ);
	}
	game.last_player() = std::popcount(game.player_bits().get()) - 1;
	// The players' colours: a scenario's leaders' own, then each
	// civilization's default, else its unique one (or the default holder's
	// trade), else the first left.
	uint32_t used = 0, doubled = 0, left = 0, assigned = 0;
	if (leaders()) {
		for (int32_t p = 1; p <= count; ++p) {
			const biq::Leader l = leader(p - 1);
			if (l.custom_civ_data() == 0) continue;
			const int32_t colour = l.color();
			if (used & bit(colour)) continue;
			player(c, u32(p)).colour() = colour;
			assigned |= bit(p);
			used |= bit(colour);
		}
	}
	for (int32_t p = 0; p <= count; ++p) {
		if (assigned & bit(p)) continue;
		const int32_t colour = civilization(player(c, u32(p)).race()).default_colour();
		if (used & bit(colour)) {
			doubled |= bit(p);
		} else {
			used |= bit(colour);
			player(c, u32(p)).colour() = colour;
		}
	}
	if (doubled) {
		for (int32_t p = 0; p <= count; ++p) {
			if (!(doubled & bit(p))) continue;
			const biq::Civilization civ = civilization(player(c, u32(p)).race());
			const int32_t unique = civ.unique_colour();
			if (!(used & bit(unique))) {
				player(c, u32(p)).colour() = unique;
				used |= bit(civ.unique_colour());
				continue;
			}
			int32_t q = 0;
			if (p > 0)
				for (; q < p; ++q)
					if (!(doubled & bit(q)) && player(c, u32(q)).colour() == civ.default_colour()) break;
			const int32_t theirs = civilization(player(c, u32(q)).race()).unique_colour();
			if ((used & bit(theirs)) || (assigned & bit(q))) {
				left |= bit(p);
				continue;
			}
			player(c, u32(p)).colour() = unique;
			player(c, u32(q)).colour() = civilization(player(c, u32(q)).race()).unique_colour().get();
			used |= bit(player(c, u32(q)).colour());
		}
		if (left) {
			for (int32_t p = 0; p <= count; ++p) {
				if (!(left & bit(p))) continue;
				for (int32_t colour = 0; colour < 32; ++colour) {
					if (used & bit(colour)) continue;
					left &= ~bit(p);
					player(c, u32(p)).colour() = colour;
					used |= bit(colour);
					break;
				}
			}
		}
	}
	// The scenario's alliances: allies in contact with a pact, alliances at
	// war at war.
	for (int32_t p = 0; p <= count; ++p) {
		if (setup.playable_civ_count() <= 0) break;
		const Player me = player(c, u32(p));
		const int32_t mine = civ3::direct_at<civ3::biq::game_setup::civ_alliance>(c, d,
			civ3::the_scenario(c).game_setup(), me.race());
		if (!mine) continue;
		for (int32_t q = 0; q <= count; ++q) {
			if (q == p) continue;
			const int32_t theirs =
			    civ3::direct_at<civ3::biq::game_setup::civ_alliance>(c, d,
			    civ3::the_scenario(c).game_setup(), player(c, u32(q)).race());
			if (mine == theirs) {
				me.treaties()[u32(q)] |= 4;
				me.contact()[u32(q)] |= 1;
				me.contact()[u32(q)] |= 2;
			} else if (setup.alliance_wars()[u32(mine)][u32(theirs)].get() != 0) {
				me.relations()[u32(q)][0] += 1;
				me.at_war()[u32(q)] = 1;
				me.contact()[u32(q)] |= 1;
				me.unknown_bb0()[u32(q)] = 1000000;
				const TripleList deals = me.lists()[u32(q)];
				for (uint32_t node = deals.head().get(); node;) {
					const uint32_t next = TripleNode(c, node).next().get();
					TripleNode(c, node).delete_with(c, 1);
					node = next;
				}
				deals.head() = 0;
				deals.tail() = 0;
				deals.count() = 0;
				me.unknown_cb0()[u32(q)] += 0x78;
			}
		}
	}
	// A scenario's leaders of starting embassies: each pair of them in
	// contact with embassies.
	if (leaders()) {
		const auto embassies = [&](int32_t k) {
			int32_t id = player(c, u32(k)).id();
			if (id >= 0) --id;
			return leader(id).start_embassies() != 0;
		};
		for (int32_t p = 0; p <= count; ++p) {
			if (setup.playable_civ_count() <= 0) break;
			if (!embassies(p)) continue;
			for (int32_t q = 0; q <= count; ++q) {
				if (q == p || !embassies(q)) continue;
				player(c, u32(q)).contact()[u32(p)] |= 1;
				civ3::direct_at<civ3::players::establish_embassy>(c, d, civ3::Player(c, player(c, u32(q)).addr), p);
				civ3::direct_at<civ3::players::establish_embassy>(c, d, civ3::Player(c, player(c, u32(p)).addr), q);
			}
		}
	}
	if (mp_setup::the_mp_setup(c).game_kind() == 1) setup.unknown_1a72() = 1;
	civ3::platform_at<platform::input::set_cursor>(c, d, old_cursor);
}

void mp_waiting_popup_destruct(rc::Cpu& c, GamePopup self) {
	// Its frame: the handler's record and five registers.
	constexpr uint32_t depth = 0x20;
	destruct_game_popup<popup_destruct_inlines>(c, depth, self);
}

uint32_t mp_waiting_popup_delete(rc::Cpu& c, GamePopup self, int32_t flags) {
	direct<mp_waiting_popup_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self.addr;
}

uint32_t mp_waiting_popup_surface_delete(rc::Cpu& c, uint32_t surface, int32_t flags) {
	return direct<mp_waiting_popup_delete>(c, GamePopup(c, Form::from_surface(Surface(c, surface)).addr), flags);
}

} // namespace civ3::ui

CIV3_ADAPTER(mp_setup_screen, civ3::ui::mp_setup_screen);
CIV3_ADAPTER(mp_start_players, civ3::ui::mp_start_players);
CIV3_ADAPTER(mp_waiting_popup_destruct, civ3::ui::mp_waiting_popup_destruct);
CIV3_ADAPTER(mp_waiting_popup_delete, civ3::ui::mp_waiting_popup_delete);
CIV3_ADAPTER(mp_waiting_popup_surface_delete, civ3::ui::mp_waiting_popup_surface_delete);
