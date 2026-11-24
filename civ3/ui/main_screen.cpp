// The main screen's methods (civ3/include/civ3/ui/main_screen.h).

#include "civ3/guest/native.h"
#include "civ3/guest/bytes.h"
#include "civ3/engine/native/form_fill.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/text_flow.h"
#include "civ3/game/biq/terrain.h"
#include "civ3/game/map_yields.h"
#include "civ3/game/native/city.h"
#include "civ3/game/unit_state.h"
#include "civ3/net/layer_globals.h"
#include "civ3/net/screen_views.h"
#include "civ3/ui/native/popup_setters.h"
#include "civ3/ui/city_form.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/files.h"
#include "civ3/engine/native/message_pump.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/native/timer.h"
#include "civ3/engine/native/window_create.h"
#include "civ3/engine/native/window_helpers.h"
#include "civ3/engine/native/window_tooltip.h"
#include "civ3/game/audio.h"
#include "civ3/game/native/audio_policy.h"
#include "civ3/game/native/turn_loop.h"
#include "civ3/ui/native/game_menu.h"
#include "civ3/ui/native/main_menu.h"
#include "civ3/ui/front_end.h"
#include "civ3/engine/arena.h"
#include "civ3/ui/native/ui_styles.h"
#include "civ3/engine/files.h"
#include "civ3/net/multiplayer.h"
#include "civ3/guest/frame.h"
#include "civ3/source_literals.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/palace.h"
#include "civ3/game/paths.h"
#include "civ3/game/prefs.h"
#include "civ3/game/save.h"
#include "civ3/game/tile.h"
#include "civ3/game/victory.h"
#include "civ3/ui/advisor_demographics.h"
#include "civ3/ui/advisor_espionage.h"
#include "civ3/ui/advisor_spaceship.h"
#include "civ3/ui/advisor_wonders.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/diplomacy_form.h"
#include "civ3/ui/governor.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/source_literals.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_abandonbase, "ABANDONBASE");
CIV3_STRING(str_bracket_paren, "] [(");
CIV3_STRING(str_civ_destroyed, "CIV_DESTROYED");
CIV3_STRING(str_civ_destroyed_by_civ, "CIV_DESTROYED_BY_CIV");
CIV3_STRING(str_civ_destroyed_by_player, "CIV_DESTROYED_BY_PLAYER");
CIV3_STRING(str_civ_destroyed_by_player_no_modal, "CIV_DESTROYED_BY_PLAYER_NO_MODAL");
CIV3_STRING(str_clean_map_prefs, "CLEAN_MAP_PREFS");
CIV3_STRING(str_close_brace, "}");
CIV3_STRING(str_confirm_abandon_city, "CONFIRM_ABANDON_CITY");
CIV3_STRING(str_debug_unit, "EDITORUNIT");
CIV3_STRING(str_editor_who, "EDITORWHO");
CIV3_STRING(str_goto_city, "GOTO_CITY");
CIV3_STRING(str_mp_abandon_city_timer, "MP_ABANDON_CITY_TIMER");
CIV3_STRING(str_open_brace, "{");
CIV3_STRING(str_open_bracket, "[");
CIV3_STRING(str_paren_bracket, ")]");
CIV3_STRING(str_rename_city, "RENAME_CITY");
CIV3_STRING(str_summary_prefix, "SUMMARY_");
CIV3_STRING(str_tile_info_pcx, "art\\TileInfo.pcx");
CIV3_STRING(str_verbose_prefix, "VERBOSE_");

} // namespace source_literals
} // namespace

#include "platform/timer.h"
#include "platform/input.h"
#include "civ3/crt/strings.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/scenario.h"
#include "civ3/game/city.h"
#include "civ3/game/id_list.h"
#include "civ3/game/labels.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/tutorial.h"
#include "civ3/game/unit.h"
#include "civ3/net/mp_keys.h"
#include "civ3/net/senders.h"
#include "civ3/ui/aerial_view.h"
#include "civ3/ui/map_renderer.h"
#include "civ3/ui/context_menu.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/native/context_menu_input.h"
#include "civ3/ui/name_list.h"
#include "civ3/ui/game_popup.h"

#include <cstring>
#include "civ3/ui/main_screen.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/palace_view.h"
#include "civ3/ui/victory_status.h"


namespace civ3::ui {

namespace {

CIV3_GLOBAL(turns_ended_unmoved, turns_ended_unmoved, int32_t);
CIV3_GLOBAL(tutorial_on, tutorial_on, uint8_t);
CIV3_GLOBAL(popup_player_list, popup_player_list, uint32_t);
CIV3_GLOBAL(debug_unit_type, debug_unit_type, int32_t);
CIV3_GLOBAL(debug_unit_all, debug_unit_all, uint32_t);
CIV3_GLOBAL(debug_unit_experience, debug_unit_experience, int32_t);
CIV3_GLOBAL(cursor_images_hot_x, cursor_images_hot_x, int32_t);
CIV3_GLOBAL(cursor_images_hot_y, cursor_images_hot_y, int32_t);
CIV3_GLOBAL(menu_font, menu_font, uint32_t);
CIV3_GLOBAL(governor_city, governor_city, int32_t);
CIV3_GLOBAL(start_pending, start_pending, int32_t);
CIV3_GLOBAL(clean_map_bits, clean_map_bits, uint32_t);
CIV3_GLOBAL(clean_map, clean_map, uint32_t);
CIV3_GLOBAL(editor_cursor_images, cursor_images, embed<Sprite>[10]);
CIV3_GLOBAL(the_menu_unit_items, menu_unit_items, MenuUnitItems);
CIV3_GLOBAL(unit_menu_palette, menu_item_colors, uint32_t[2]);
CIV3_GLOBAL(the_audio_preferences, preferences_screen, AudioPreferences);

struct TileInfoLayout {
	embed<Form> form;
	embed<Sprite> background;
	embed<Button> close_button;
};
static_assert(offsetof(TileInfoLayout, background) == 0x574);
static_assert(offsetof(TileInfoLayout, close_button) == 0x5a0);
struct TileInfo : View<TileInfo, TileInfoLayout> {
	using View::View;
	CIV3_FIELDS(form, background, close_button)
};
CIV3_GLOBAL(the_tile_info, tile_info, TileInfo);

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// The debug bits (Game::debug_bits) that a network game clears, and the one
// that shows everything.
constexpr uint32_t network_cleared = 0x0c, reveal_all = 0x08;
// The debug bit that main_screen_end_human_turn holds while the person's
// turn waits without a unit to move (0x004dfcf3, 0x004dfe11): the screen's
// next unit leaves out its pause for a unit off the screen (0x004dbd70),
// and the interface shows the turn's end (0x00554860, 0x00555f80).
constexpr uint32_t debug_turn_end = 0x02;

// Whether the debug bits show everything, which a network game clears in
// the game first.
bool reveals_all(rc::Cpu& c) {
	const Game game = the_game(c);
	if (civ3::direct<civ3::net::is_multiplayer>(c)) game.debug_bits() &= ~network_cleared;
	return (game.debug_bits() & reveal_all) != 0;
}

// The unit of an id in the unit list, or none.
Unit unit_of(rc::Cpu& c, int32_t id) { return find_unit(the_unit_list(c), id); }

// A node's slot 0, its deleting destructor.
void delete_node(rc::Cpu& c, uint32_t node) { UnitIdNode(c, node).delete_node(c, 1); }

// 32-bit arithmetic that wraps, as the original's, and its magnitude
// (cdq, xor, sub), which leaves INT32_MIN as it is.
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
int32_t magnitude(int32_t v) {
	const uint32_t sign = v < 0 ? 0xffffffffu : 0;
	return static_cast<int32_t>((u32(v) ^ sign) - sign);
}

// The distance the cycle orders units by, from the larger and the smaller
// of the two differences: as map_distance's, with halves rounded toward 0.
int32_t cycle_distance(int32_t dx, int32_t dy) {
	const int32_t big = dx > dy ? dx : dy, small = dx < dy ? dx : dy;
	return minus(big, plus(minus(plus(dx, dy) / 2, small), 1) / 2);
}

biq::UnitType type_of(rc::Cpu& c, Unit u) {
	return civ3::the_scenario(c).unit_types()[u32(u.type())];
}
// A unit type's name, its record's at 8.
uint32_t type_name(rc::Cpu& c, int32_t type) {
	return the_scenario(c).unit_types()[u32(type)].name().addr;
}

// A popup on the stack (a game popup, popup_at below the entry esp, where
// the originals have it; their calls go below their frames, `depth`).
constexpr uint32_t popup_at = 0x26c0, none = 0xffffffffu;

// Its destructor as each original inlines it: all of its lists' (the
// population unit's), or their arena parts only (the debug key's and the
// abandon popup's), and the buttons' members but for the debug key's OK
// button, whose destructor it calls.
using ui::Inline;
constexpr ui::GamePopupInlines population_unit_inlines{Inline::once, Inline::whole, Inline::whole, Inline::once,
                                                       Inline::once};
constexpr ui::GamePopupInlines debug_key_inlines{Inline::once, Inline::once, Inline::once, Inline::once, Inline::none};
constexpr ui::GamePopupInlines abandon_inlines{Inline::once, Inline::once, Inline::once, Inline::once, Inline::once};

} // namespace

void main_screen_map_message(rc::Cpu& c, MainScreen self, int32_t x, int32_t y, gaddr<const char> key,
                             int32_t flag) {
	civ3::direct<civ3::game::play_sound_effect>(c, 0x17);
	for (uint32_t k = 0; k < 50; ++k) {
		const MapMessage m = self.map_messages()[k];
		if (m.shown()) {
			// Shown its time: unsigned, as the clock wraps.
			if (platform::timer::milliseconds(c) - m.shown_at() <= m.duration()) continue;
			m.shown() = 0;
		}
		direct<map_message_show>(c, m, x, y, key, static_cast<uint8_t>(flag));
		return;
	}
}

void main_screen_right_click_tile(rc::Cpu& c, MainScreen self, int32_t x, int32_t y, int32_t sx, int32_t sy) {
	const City city = direct<map::city_at>(c, x, y);
	const uint32_t unit = civ3::direct<civ3::ui::main_screen_unit_at>(c, civ3::MainScreen(c, self.addr), x, y, 0);
	const bool own_city = city.addr && (city.owner() == self.screen_player() || reveals_all(c));
	bool known_unit = false;
	if (unit) {
		const int32_t p = self.screen_player();
		known_unit = reveals_all(c);
		if (!known_unit) {
			// Seen by the player now on the unit's tile, by tile_at.
			const Unit u(c, unit);
			uint32_t seen = 0;
			for (uint32_t k = 0; k < 3; ++k) seen |= direct<map::tile_at>(c, u.x(), u.y()).visible()[k];
			seen |= direct<map::tile_at>(c, u.x(), u.y()).visible_by_recon();
			const uint32_t bit = 1u << (static_cast<uint32_t>(player(c, u32(p)).id().get()) & 31);
			known_unit = (seen & bit) || static_cast<uint8_t>(civ3::direct<civ3::units::owner_on_military_map_of>(c,
				civ3::Unit(c, unit), p));
		}
	}
	const bool shift = (platform::input::asynchronous_key_state(c, 0x10) >> 8) & 0xff;
	if (shift && own_city)
		civ3::direct<civ3::ui::main_screen_production_menu>(c, civ3::MainScreen(c, self.addr),
			civ3::City(c, city.addr), sx, sy);
	else if (own_city || known_unit)
		direct<main_screen_open_right_click_menu>(c, self, x, y, sx, sy);
	else
		direct<open_tile_info>(c, the_tile_info(c).addr, sx, sy, self.screen_player());
	right_click_scroll(c).reset();
}

uint32_t main_screen_next_unit(rc::Cpu& c, MainScreen self) {
	self.completed_unit_cycle() = 0;
	const UnitIdList list = self.selectable();
	uint32_t start = self.cycle_cursor();
	uint32_t found = 0;
	for (;;) {
		const uint32_t cursor = self.cycle_cursor();
		if (!cursor) {
			self.cycle_cursor() = list.first().get();
			start = list.last();
		} else if (cursor == list.last()) {
			self.completed_unit_cycle() = 1;
			self.cycle_cursor() = list.first().get();
		} else {
			self.cycle_cursor() = UnitIdNode(c, cursor).next().get();
		}
		if (!self.cycle_cursor()) break;
		const Unit u = unit_of(c, UnitIdNode(c, self.cycle_cursor()).id());
		if (u.addr && u.owner() == self.screen_player() && static_cast<uint8_t>(civ3::direct<civ3::units::can_move>(c,
			civ3::Unit(c, u.addr)))) {
			found = u.addr;
			break;
		}
		if (self.cycle_cursor() == start) {
			self.completed_unit_cycle() = 1;
			break;
		}
	}
	const auto multiplayer = [&] { return static_cast<uint8_t>(civ3::direct<civ3::net::is_multiplayer>(c)) != 0; };
	if (!multiplayer()) {
		const bool shown = found && civ3::direct<civ3::ui::main_screen_tile_on_screen>(c,
			civ3::MainScreen(c, self.addr), Unit(c, found).x(), Unit(c, found).y(), 5, 7);
		if (!shown) {
			// The map's messages that are being drawn [guess] waited out.
			for (uint32_t k = 0; k < 50; ++k)
				while (self.map_messages()[k].waiting()) civ3::direct<civ3::engine::pump_frame>(c);
			const Game game = the_game(c);
			if (multiplayer()) game.debug_bits() &= ~network_cleared;
			if (!(game.debug_bits() & debug_turn_end)) {
				Animator(c, self.animator().addr).battle_shown() |= 1;
				if (!multiplayer())
					civ3::direct<civ3::ui::animator_wait>(c, civ3::Animator(c, self.animator().addr),
						300, 0);
				Animator(c, self.animator().addr).battle_shown() &= ~1u;
			}
		}
	}
	if (found && Unit(c, found).group_move()) {
		Unit u(c, found);
		if (direct<units::escortee>(c, u) != -1) {
			do u = unit_of(c, direct<units::escortee>(c, u));
			while (direct<units::escortee>(c, u) != -1);
		}
		found = u.addr;
	}
	return found;
}

void main_screen_assemble_units(rc::Cpu& c, MainScreen self) {
	const IdList units = the_unit_list(c);
	for (int32_t id = 0; id <= units.last(); ++id)
		if (const Unit u = unit_of(c, id); u.addr) u.unknown_24c() = 0;
	const UnitIdList list = self.selectable();
	for (uint32_t node = list.first(); node;) {
		const uint32_t next = UnitIdNode(c, node).next();
		delete_node(c, node);
		node = next;
	}
	list.first() = 0;
	list.last() = 0;
	list.count() = 0;
	const Map map = the_map(c);
	for (Unit prev(c, 0);;) {
		int32_t px, py;
		if (prev.addr) {
			px = prev.x();
			py = prev.y();
		} else {
			// The middle of the tiles shown, moved onto a tile (x and y of
			// the same parity).
			px = plus(self.screen_tile_right(), self.screen_tile_left()) / 2;
			py = plus(self.screen_tile_bottom(), self.screen_tile_top()) / 2;
			if ((px ^ py) & 1) {
				if (px & 1) --px;
				if (py & 1) ++px;
			}
		}
		Unit best(c, 0);
		bool bombarder = false, other = false;
		int32_t best_distance = 9999;
		for (int32_t id = 0; id <= units.last(); ++id) {
			const Unit u = unit_of(c, id);
			if (!u.addr || u.owner() != self.screen_player() || u.unknown_24c()) continue;
			int32_t d;
			if (type_of(c, u).bombard_strength() > 0) {
				const int32_t dx = magnitude(direct<map::distance_x>(c, map, px, u.x()));
				const int32_t dy = magnitude(direct<map::distance_y>(c, map, py, u.y()));
				d = cycle_distance(dx, dy);
				if (bombarder && d >= best_distance) continue;
				bombarder = true;
			} else {
				if (bombarder) continue;
				int32_t dx = magnitude(minus(px, u.x()));
				if ((map.wrap_flags() & Map::wraps_x) && dx > map.width() / 2) dx = minus(map.width(), dx);
				dx = magnitude(dx);
				const int32_t dy = magnitude(direct<map::distance_y>(c, map, py, u.y()));
				d = cycle_distance(dx, dy);
				if (other && d >= best_distance) continue;
				other = true;
			}
			best_distance = d;
			best = u;
		}
		if (!best.addr) break;
		best.unknown_24c() = 1;
		civ3::direct<civ3::ui::unit_id_list_append>(c, civ3::UnitIdList(c, list.addr), best.id());
		prev = best;
	}
	self.cycle_cursor() = 0;
	self.completed_unit_cycle() = 0;
}

void main_screen_select_unit(rc::Cpu& c, MainScreen self, uint32_t unit, uint32_t regroup) {
	if (self.current_unit() == unit) return;
	if (unit && Unit(c, unit).group_move() && static_cast<uint8_t>(civ3::direct<civ3::net::is_multiplayer>(c))) return;
	if (const uint32_t old = self.current_unit()) Unit(c, old).selected() = 0;
	if (unit) Unit(c, unit).selected() = 1;
	self.current_unit() = unit;
	self.site_unit() = -1;
	if (self.dragging()) {
		self.dragging() = 0;
		civ3::the_animator(c).keep_cursor() = 1;
	}
	for (uint32_t k = 0; k < 4; ++k) self.drag()[k] = -1;
	if (self.mode_5() || self.mode()) {
		// The tile under the mouse, which the callee writes into the
		// argument slot of `unit` and the local below the return address,
		// where the originals have them.
		constexpr uint32_t depth = 4;
		const Frame frame(c);
		const Local<int32_t> tile_x = frame.local<int32_t>(4), tile_y = frame.arg<int32_t>(0);
		civ3::direct_at<civ3::ui::main_screen_mode_reset>(c, depth, civ3::MainScreen(c, self.addr));
		if (self.mode())
			civ3::direct_at<civ3::ui::main_screen_mode_cursor>(c, depth, civ3::MainScreen(c, self.addr), 0,
				cursor_hot_x(c)[0].get(),
				cursor_hot_y(c)[0].get());
		self.unknown_4ed4() = -1;
		if (static_cast<uint32_t>(civ3::direct_at<civ3::ui::main_screen_tile_from_point>(c, depth, civ3::MainScreen(c, self.addr),
			self.mouse_x(), self.mouse_y(), tile_x.ptr(), tile_y.ptr()))) {
			civ3::direct_at<civ3::ui::main_screen_mode_target>(c, depth, civ3::MainScreen(c, self.addr),
				tile_x.get(), tile_y.get());
			if (self.mode() && self.mode() != MainScreen::mode_7f00)
				civ3::direct_at<civ3::ui::main_screen_mode_path>(c, depth, civ3::MainScreen(c, self.addr));
		}
		Animator(c, self.animator().addr).map_redraw() = 1;
	}
	if (!self.loading()) ::civ3::Window(c, self.main_gui().addr).refresh(c);
	if (self.unknown_4e94()) self.unknown_4e94() = 0;
	const Unit cur(c, self.current_unit());
	if (!cur.addr) return;
	const int32_t x = cur.x(), y = cur.y();
	if (!civ3::direct<civ3::ui::main_screen_tile_on_screen>(c, civ3::MainScreen(c, self.addr),
		x, y, 4, 6)) {
		self.blink() = 0;
		civ3::direct<civ3::ui::main_screen_center_on>(c, civ3::MainScreen(c, self.addr), x, y, 0, 0, 0);
		civ3::direct<civ3::engine::game_prepare_screens>(c);
	}
	const UnitIdList list = self.selectable();
	self.cycle_cursor() = list.first().get();
	if (!(regroup & 0xff)) {
		while (self.cycle_cursor() && UnitIdNode(c, self.cycle_cursor()).id() != cur.id())
			self.cycle_cursor() = UnitIdNode(c, self.cycle_cursor()).next().get();
		return;
	}
	// The unit's id put in at the first unit on its tile, the cursor on
	// the node before that one, and the unit's later node taken out.
	while (self.cycle_cursor()) {
		const UnitIdNode n(c, self.cycle_cursor());
		const Unit u = unit_of(c, n.id());
		if (u.addr && u.x() == cur.x() && u.y() == cur.y()) {
			civ3::direct<civ3::ui::unit_id_list_insert>(c, civ3::UnitIdList(c, list.addr), cur.id(),
				self.cycle_cursor());
			self.cycle_cursor() = self.cycle_cursor() ? UnitIdNode(c, self.cycle_cursor()).prev().get() : 0;
			break;
		}
		self.cycle_cursor() = n.next().get();
	}
	if (!self.cycle_cursor()) return;
	uint32_t node = UnitIdNode(c, self.cycle_cursor()).next();
	while (node && UnitIdNode(c, node).id() != cur.id()) node = UnitIdNode(c, node).next();
	if (!node) return;
	const UnitIdNode n(c, node);
	const uint32_t prev = n.prev(), next = n.next();
	if (prev) {
		UnitIdNode(c, prev).next() = next;
		if (next) UnitIdNode(c, next).prev() = prev;
		else list.last() = prev;
	} else if (next) {
		UnitIdNode(c, next).prev() = 0;
		list.first() = next;
	} else {
		list.first() = 0;
		list.last() = 0;
	}
	delete_node(c, node);
	list.count() -= 1;
}

// The person's turn on the main screen, until it ends (0x004dfb90). The
// screen player's units skip their turn where its leader sits the turn out,
// as main_screen_player_sits_out and main_screen_skip_units do it, which the
// original inlines (0x004dfba9 to 0x004dfc31), and the units that cycle are
// listed anew. Then, while the turn waits and the game does not quit, a
// round: the next unit selected; where the cycle went round, the units'
// standing orders carried out with none selected, and the unit selected
// again; the next unit selected where none is; a tutorial's lessons outside
// a network game. Without a unit, the moves waited out while the debug bits
// show the turn's end, and the turn ends where the person does not always
// wait at its end and a unit was selected in an earlier round, or where
// turns are still to end so (turns_ended_unmoved, one fewer). With one,
// while it can move, the turn waits and the game does not quit: a frame of
// the message pump, the unit's turn (Unit::take_turn_slot) and the moves waited
// out, until none is selected. A frame of the pump ends the round. At the
// end no unit is selected and, unless the game quits or a load resumes the
// turn, the units' standing orders carried out, then the workers' jobs.
void main_screen_end_human_turn(rc::Cpu& c, MainScreen self) {
	const Game game = the_game(c);
	const Animator animator = the_animator(c);
	const auto quitting = [&] { return civ3::quit_game(c) != 0; };
	const auto select_next = [&] { direct<main_screen_select_unit>(c, self, direct<main_screen_next_unit>(c, self), 0u); };
	const auto run_orders = [&](bool first) { direct<players::run_unit_orders>(c, player(c, u32(self.screen_player())), first); };
	Field<int32_t> turns_ended = turns_ended_unmoved(c);
	const int32_t screen = self.screen_player();
	self.turn_waiting() = 1;
	if (main_screen_player_sits_out(c, self, screen)) main_screen_skip_units(c, self, screen);
	direct<main_screen_assemble_units>(c, self);
	bool moved = false;
	while (self.turn_waiting() && !quitting()) {
		select_next();
		if (self.completed_unit_cycle()) {
			const uint32_t current = self.current_unit();
			direct<main_screen_select_unit>(c, self, 0u, 0u);
			run_orders(false);
			direct<main_screen_select_unit>(c, self, current, 0u);
		}
		if (!self.current_unit()) select_next();
		if (!civ3::direct<civ3::net::is_multiplayer>(c) && tutorial_on(c))
			direct<tutorial::unit_lessons>(c, the_tutorial(c));
		if (!self.current_unit()) {
			game.debug_bits() |= debug_turn_end;
			while (Animator(c, self.animator().addr).moving_count() > 0) direct<animator_run>(c, animator);
			if (!(game.preferences() & Game::wait_at_turn_end) && (moved || turns_ended > 0)) {
				self.turn_waiting() = 0;
				if (turns_ended > 0) turns_ended -= 1;
			}
		} else {
			moved = true;
			do {
				if (!direct<units::can_move>(c, Unit(c, self.current_unit())) || !self.turn_waiting() || quitting()) break;
				civ3::direct<civ3::engine::pump_frame>(c);
				if (const uint32_t u = self.current_unit()) ::civ3::Unit(c, u).take_turn(c);
				while (animator.moving_count() > 0) direct<animator_run>(c, animator);
			} while (self.current_unit());
		}
		civ3::direct<civ3::engine::pump_frame>(c);
	}
	direct<main_screen_select_unit>(c, self, 0u, 0u);
	if (!quitting() && !self.loading()) {
		run_orders(false);
		run_orders(true);
	}
	game.debug_bits() &= ~debug_turn_end;
	self.turn_waiting() = 0;
}

int32_t main_screen_confirm_population_unit(rc::Cpu& c, MainScreen, int32_t type, uint32_t city) {
	constexpr uint32_t depth = 0x26cc;
	const uint32_t popup = civ3::Frame(c).local<civ3::GamePopup>(popup_at).addr;
	ui::construct_game_popup(c, depth, GamePopup(c, popup));
	civ3::direct_at<civ3::engine::text_param_string>(c, depth, 0, City(c, city).name().addr,
		static_cast<int32_t>(none), static_cast<int32_t>(none));
	civ3::direct_at<civ3::engine::text_param_string>(c, depth, 1, type_name(c, type), static_cast<int32_t>(none),
		static_cast<int32_t>(none));
	Popup(c, popup).set_script_text_at(c, depth, civ3::script_path(c).addr, ::source_literals::str_abandonbase.ptr().addr, none, 0, 0, 0);
	const uint32_t chosen = static_cast<uint32_t>(civ3::direct_at<civ3::ui::popup_show>(c, depth, civ3::Popup(c, popup), 0, 0));
	ui::destruct_game_popup<population_unit_inlines>(c, depth, GamePopup(c, popup));
	return static_cast<int32_t>(chosen);
}

void main_screen_debug_key(rc::Cpu& c, MainScreen self) {
	// The popup and the frame's locals where the originals have them: the
	// player and the tile's y (0x26cc below the return address) and the
	// tile's x (0x26c4).
	constexpr uint32_t depth = 0x26dc;
	const Frame frame(c);
	const uint32_t popup = frame.local<GamePopup>(popup_at).addr;
	const Local<int32_t> player_at = frame.local<int32_t>(0x26cc), tile_x = frame.local<int32_t>(0x26c4);
	const Popup p(c, popup);
	ui::construct_game_popup(c, depth, GamePopup(c, popup));
	player_at.set(self.screen_player().get());
	// A choice of each name of a table, the one of `chosen` selected.
	const auto choose_from = [&](uint32_t names, uint32_t stride, int32_t count, int32_t chosen) {
		for (int32_t k = 0; k < count; ++k) {
			civ3::temp_str(c).bytes()[0] = 0;
			Bytes(c, temp_str(c).addr).strcpy(Bytes(c, names + stride * u32(k)));
			direct_at<popup_add_choice>(c, depth, p.choices(), gaddr<const char>(civ3::temp_str(c).addr), k);
			if (k == chosen) p.preset() = k;
		}
	};
	for (;;) {
		popup_player_list(c) = 6;
		direct_at<popup_form_set_text>(c, depth, p, gaddr<const char>(civ3::script_path(c).addr),
		                               gaddr<const char>(::source_literals::str_debug_unit.ptr().addr), -1, 0, Popup::cancel, 0);
		const Scenario scenario = the_scenario(c);
		for (int32_t t = 0; t < static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario(c).unit_type_count().get())); ++t) {
			civ3::temp_str(c).bytes()[0] = 0;
			Bytes(c, temp_str(c).addr).strcpy(Bytes(c, scenario.unit_types()[u32(t)].name().addr));
			direct_at<popup_add_choice>(c, depth, p.choices(), gaddr<const char>(civ3::temp_str(c).addr), t);
			if (t == debug_unit_type(c).get()) p.preset() = t;
		}
		const int32_t chosen = direct_at<popup_show>(c, depth, p, 0, 0);
		popup_player_list(c) = 0;
		if (chosen < 0) {
			ui::destroy_game_popup(c, depth, GamePopup(c, popup));
			return;
		}
		debug_unit_type(c) = chosen;
		switch (p.unknown_1fd8()) {
		case 1:
			// All: the toggle of every player's [guess].
			debug_unit_all(c) = debug_unit_all(c).get() == 0;
			continue;
		case 2: {
			const int32_t who = civ3::direct_at<civ3::ui::main_screen_choose_player>(c, depth,
				civ3::MainScreen(c, self.addr), player_at.get(), 0);
			if (who >= 0) player_at.set(who);
			continue;
		}
		case 3:
			civ3::direct_at<civ3::ui::popup_clear_choices>(c, depth, civ3::Popup(c, popup), 0, 0);
			popup_player_list(c) = 6;
			choose_from(civ3::the_scenario(c).experience().get() + 4, 0x2c, 4,
			            debug_unit_experience(c).get());
			debug_unit_experience(c) = direct_at<popup_show>(c, depth, p, 0, 0);
			continue;
		}
		// The unit to create, which the mode's click on a tile makes.
		self.debug_type() = chosen;
		self.debug_player() = player_at.get();
		self.debug_experience() = debug_unit_experience(c).get();
		constexpr int32_t create_unit = 12;
		if (self.mode() != create_unit) {
			self.mode() = create_unit;
			self.mode_5() = 0;
			direct_at<engine::window_set_cursor_image>(c, depth, Window(c, self.addr), editor_cursor_images(c)[0].addr,
			    cursor_images_hot_x(c).get(), cursor_images_hot_y(c).get());
			civ3::direct_at<civ3::engine::cursor_update>(c, depth);
		}
		self.unknown_4ed4() = -1;
		if (static_cast<uint32_t>(civ3::direct_at<civ3::ui::main_screen_tile_from_point>(c, depth, civ3::MainScreen(c, self.addr),
			self.mouse_x(), self.mouse_y(), tile_x.ptr(), player_at.ptr()))) {
			civ3::direct_at<civ3::ui::main_screen_mode_target>(c, depth, civ3::MainScreen(c, self.addr),
				tile_x.get(), player_at.get());
			if (self.mode() && self.mode() != MainScreen::mode_7f00) civ3::direct_at<civ3::ui::main_screen_mode_path>(c,
				depth, civ3::MainScreen(c, self.addr));
		}
		ui::destruct_game_popup<debug_key_inlines>(c, depth, GamePopup(c, popup));
		return;
	}
}

void main_screen_perform_action(rc::Cpu& c, MainScreen self, int32_t mode, int32_t x, int32_t y) {
	const auto multiplayer = [&] { return static_cast<uint8_t>(civ3::direct<civ3::net::is_multiplayer>(c)) != 0; };
	const auto id = [&] { return u32(Unit(c, self.current_unit()).id()); };
	const auto cur = [&] { return Unit(c, self.current_unit()); };
	if (self.current_unit()) {
		bool done = true;
		switch (mode) {
		case 1: {
			const int32_t n = civ3::direct_at<civ3::map::neighbor_index>(c, 0,
				the_map(c), cur().x(), cur().y(), x, y, 9);
			if (n == -1) {
				if (multiplayer()) {
					direct_at<net::send_goto>(c, 0, the_mp_object(c), Unit(c, self.current_unit()), x, y);
				} else {
					const Unit u = cur();
					direct<units::set_state>(c, u, 0x10);
					u.goto_x() = x;
					u.goto_y() = y;
				}
			} else if (multiplayer()) {
				direct_at<net::send_battle>(c, 0, the_mp_object(c), Unit(c, civ3::the_main_screen(c).current_unit().get()), n);
			} else {
				civ3::direct_at<civ3::ui::main_screen_move_unit>(c, 0, civ3::MainScreen(c, self.addr),
					civ3::Unit(c, self.current_unit()), n, 0);
			}
			break;
		}
		case 4:
			if (multiplayer()) direct_at<net::send_air_action>(c, 0, the_mp_object(c), id(), x, y, 0);
			else direct<units::airdrop>(c, cur(), x, y);
			break;
		case 2: case 3: case 14: {
			const uint32_t kind = mode == 2 ? 0x11 : mode == 3 ? 0x12 : 0x13;
			if (multiplayer()) direct_at<net::send_unit_target>(c, 0, the_mp_object(c), id(), x, y, kind);
			else civ3::direct_at<civ3::ui::main_screen_unit_target>(c, 0, civ3::MainScreen(c, self.addr),
				civ3::Unit(c, self.current_unit()), x, y, static_cast<int32_t>(kind));
			break;
		}
		case 6:
			if (multiplayer()) direct_at<net::send_bombard>(c, 0, the_mp_object(c), id(), x, y, 0);
			else civ3::direct_at<civ3::units::bombard>(c, 0, civ3::Unit(c, self.current_unit()), x, y);
			break;
		case 7:
			if (multiplayer()) direct_at<net::send_air_action>(c, 0, the_mp_object(c), id(), x, y, 1);
			else civ3::direct_at<civ3::units::bombard>(c, 0, civ3::Unit(c, self.current_unit()), x, y);
			break;
		case 8: case 9: case 10: case 11:
			if (multiplayer()) {
				direct_at<net::send_air_action>(c, 0, the_mp_object(c), id(), x, y, mode - 6);
			} else if (mode == 8) {
				direct<units::airlift>(c, cur(), x, y);
			} else if (mode == 9) {
				direct<units::air_recon>(c, cur(), x, y);
			} else if (mode == 10) {
				direct<units::rebase>(c, cur(), x, y);
			} else {
				direct<units::precision_strike>(c, cur(), x, y);
			}
			break;
		case 15:
			if (multiplayer()) direct_at<net::send_bombard>(c, 0, the_mp_object(c), id(), x, y, 1);
			else civ3::direct_at<civ3::ui::main_screen_unit_action>(c, 0, civ3::MainScreen(c, self.addr),
				civ3::Unit(c, self.current_unit()), x, y, 0x1f);
			break;
		case 16: case 17:
			if (multiplayer())
				direct_at<net::send_air_action>(c, 0, the_mp_object(c), id(), x, y, mode - 10);
			else
				civ3::direct_at<civ3::ui::main_screen_unit_action>(c, 0, civ3::MainScreen(c, self.addr),
					civ3::Unit(c, self.current_unit()), x, y, mode == 16 ? 0x20 : 0x21);
			break;
		case 18: case 19:
			if (multiplayer())
				direct_at<net::send_join>(c, 0, the_mp_object(c), id(), x, y, mode - 18, self.joining_ctrl());
			else if (mode == 18)
				direct<main_screen_join>(c, self, cur(), x, y, self.joining_ctrl().get());
			else
				direct<main_screen_join_air>(c, self, cur(), x, y, self.joining_ctrl().get());
			break;
		case 22: {
			// The telepad found into the slot of `mode`, where the
			// originals have it.
			const Local<uint32_t> pad = Frame(c).arg<uint32_t>(0);
			pad.set(0);
			if (!direct<units::find_telepad>(c, cur(), x, y, true, pad.ptr())) break;
			if (multiplayer())
				direct_at<net::send_teleport>(c, 0, the_mp_object(c), Unit(c, self.current_unit()),
				                              Unit(c, pad.get()), x, y);
			else
				civ3::direct_at<civ3::units::teleport_by>(c, 0, civ3::Unit(c, self.current_unit()),
					civ3::Unit(c, pad.get()), x, y);
			break;
		}
		default:
			done = false;
		}
		if (done) {
			::civ3::Window(c, self.main_gui().addr).refresh_at(c, 0);
			return;
		}
	}
	const auto city = [&] { return find_city(the_city_list(c), self.mode_city()).addr; };
	switch (mode) {
	case 12: {
		if (multiplayer()) break;
		const Game game = the_game(c);
		if (multiplayer()) game.debug_bits() &= ~network_cleared;
		if ((game.debug_bits() & 4) != 4) break;
		if ((platform::input::asynchronous_key_state(c, 0x10) >> 8) & 0xff) break;
		if ((platform::input::asynchronous_key_state(c, 0x11) >> 8) & 0xff) break;
		if (multiplayer())
			direct_at<net::send_create_unit>(c, 0, the_mp_object(c), self.debug_player(), self.debug_type(),
			                                 self.debug_experience(), x, y);
		else
			civ3::direct_at<civ3::ui::main_screen_create_unit>(c, 0, civ3::MainScreen(c, self.addr), x, y);
		break;
	}
	case 20:
		if (multiplayer()) {
			direct_at<net::send_city_rally>(c, 0, the_mp_object(c), self.mode_city(), x, y);
		} else if (const uint32_t at = city()) {
			City(c, at).rally_x() = static_cast<int16_t>(x);
			City(c, at).rally_y() = static_cast<int16_t>(y);
		}
		break;
	case 21: {
		const uint32_t at = city();
		if (multiplayer()) direct_at<net::send_landmass_rally>(c, 0, the_mp_object(c), City(c, at).id().get(), x,
		                                                       y);
		else civ3::direct_at<civ3::cities::set_landmass_rally>(c, 0, civ3::City(c, at), x, y);
		break;
	}
	default:
		return;
	}
	civ3::the_animator(c).keep_cursor() = 1;
	::civ3::Window(c, self.main_gui().addr).refresh_at(c, 0);
}

void main_screen_open_right_click_menu(rc::Cpu& c, MainScreen self, int32_t x, int32_t y, int32_t sx, int32_t sy) {
	// The originals' calls go from below their frame, whose locals the walk
	// of a tile's units, a blank item, a number's digits and the two popups
	// (the rename's at popup_at) are.
	constexpr uint32_t depth = 0x4eb4;
	const Frame frame(c);
	const Local<int32_t> next = frame.local<int32_t>(depth - 0x18);
	const MenuUnitItem blank = frame.local<MenuUnitItem>(depth - 0x44);
	const uint32_t digits = frame.local<char[4]>(depth - 0x50).addr;
	const uint32_t rename_popup = frame.local<GamePopup>(popup_at).addr;
	const uint32_t abandon_popup = frame.local<GamePopup>(depth - 0x140).addr;
	const ContextMenu menu = civ3::the_right_click_menu(c);
	const Game game = the_game(c);
	const IdList units = the_unit_list(c);
	const MenuUnitItems items = the_menu_unit_items(c);
	const auto multiplayer = [&] { return static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) != 0; };
	const auto type_count = [&] { return static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario(c).unit_type_count().get())); };
	const auto label = [&](uint32_t offset) {
		return civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
			civ3::StringPool(c, civ3::the_text_buffer(c).addr),
			text_labels(c)[offset / sizeof(uint32_t)].get()).addr;
	};
	const auto append = [&](uint32_t text) {
		Bytes(c, temp_str(c).addr).strcat(Bytes(c, text));
	};
	const auto number = [&](int32_t v) {
		civ3::crt::write_decimal(c, digits, v);
		append(digits);
	};
	const auto clear = [&] { civ3::temp_str(c).bytes()[0] = 0; };
	const auto add = [&](int32_t id) {
		direct_at<context_menu_add_item>(c, depth, menu, id, gaddr<int8_t>(civ3::temp_str(c).addr), false, 0);
	};
	const auto add_colored = [&](int32_t id, uint32_t colored) {
		civ3::direct_at<civ3::ui::context_menu_add_item_and_set_color>(c, depth, civ3::ContextMenu(c, menu.addr),
			id, civ3::temp_str(c).addr, static_cast<int32_t>(colored));
	};
	const auto separator = [&] { direct_at<context_menu_add_separator>(c, depth, menu, 0); };
	// The units of the tile of `u`, by the walk the originals inline, but
	// `u` and those the main screen hides.
	const auto others = [&](Unit u, auto&& each) {
		for (auto id = civ3::direct_at<civ3::map::first_unit_at>(c, depth, u.x(), u.y(), next.ptr());
		     id != -1;
		     id = tile_units::get(c, the_tile_units(c), next.get(), next.ptr())) {
			const uint32_t v = units.object(id);
			if (v && v != u.addr && !civ3::direct_at<civ3::ui::main_screen_hides_unit>(c,
				depth, civ3::MainScreen(c, self.addr), civ3::Unit(c, v)))
				each(v);
		}
	};
	const auto item_at = [&](uint32_t k) { return items.first()[k]; };
	const auto item_count = [&] {
		const uint32_t begin = items.first().get();
		return begin ? (items.last().get() - begin) / MenuUnitItem::size : 0;
	};

	const City city = direct_at<map::city_at>(c, depth, x, y);
	uint32_t unit = civ3::direct_at<civ3::ui::main_screen_unit_at>(c, depth, civ3::MainScreen(c, self.addr), x, y,
		0);
	bool city_menu = false;
	if (city.addr) {
		city_menu = city.owner() == self.screen_player();
		if (!city_menu) {
			if (multiplayer()) game.debug_bits() &= ~network_cleared;
			city_menu = (game.debug_bits() & reveal_all) == reveal_all;
		}
	}
	bool shows_units = false;
	if (unit) {
		const Unit u(c, unit);
		const int32_t p = self.screen_player();
		shows_units = static_cast<uint8_t>(civ3::direct_at<civ3::game::has_debug_bit>(c, depth,
			the_game(c), reveal_all)) ||
		              static_cast<uint8_t>(civ3::direct_at<civ3::players::sees_tile>(c, depth,
		    civ3::Player(c, player(c, u32(p)).addr), u.x(), u.y())) ||
		              static_cast<uint8_t>(civ3::direct_at<civ3::units::owner_on_military_map_of>(c, depth,
		    civ3::Unit(c, unit), p));
	}
	// The types of the units listed, whose Civilopedia entries it offers: a
	// strategy's under its base type.
	uint32_t types = 0;
	if (type_count()) types = civ3::direct_at<civ3::crt::operator_new>(c, depth, u32(type_count())).addr;
	for (int32_t i = 0; i < type_count(); ++i) Bytes(c, types).at<uint8_t>(u32(i)) = 0;
	self.units_listed() = 0;

	for (;;) {
		civ3::direct_at<civ3::ui::context_menu_create>(c, depth, civ3::ContextMenu(c, menu.addr), 0);
		direct_at<context_menu_add_item>(c, depth, menu, 1, gaddr<int8_t>(label(labels::terrain_info)), false, 0);
		if (shows_units) {
			separator();
			int32_t n = 1;
			others(Unit(c, civ3::direct_at<civ3::ui::main_screen_unit_at>(c, depth, civ3::MainScreen(c, self.addr),
				x, y, 0)),
			       [&](uint32_t) { ++n; });
			civ3::direct_at<civ3::ui::menu_unit_items_erase>(c, depth, items,
				items.first().get(), items.last().get());
			civ3::direct_at<civ3::ui::menu_unit_item_construct>(c, depth, blank,
				civ3::Unit(c, 0));
			civ3::direct_at<civ3::ui::menu_unit_items_resize>(c, depth, items, u32(n + 1),
				blank);
			for (uint32_t e = items.first().get(); e != items.last().get(); e += MenuUnitItem::size)
				civ3::direct_at<civ3::ui::menu_unit_item_construct>(c, depth, civ3::MenuUnitItem(c, e),
					civ3::Unit(c, 0));
			unit = civ3::direct_at<civ3::ui::main_screen_unit_at>(c, depth, civ3::MainScreen(c, self.addr), x, y, 0);
			uint32_t e = items.first().get();
			civ3::direct_at<civ3::ui::menu_unit_item_construct>(c, depth, civ3::MenuUnitItem(c, e),
				civ3::Unit(c, unit));
			e += MenuUnitItem::size;
			others(Unit(c, unit), [&](uint32_t v) {
				civ3::direct_at<civ3::ui::menu_unit_item_construct>(c, depth, civ3::MenuUnitItem(c, e),
					civ3::Unit(c, v));
				e += MenuUnitItem::size;
			});
			// Ordered by a bubble sort, the blank items last.
			bool swapped = true;
			for (uint32_t pass = 0; pass < item_count() && swapped; ++pass) {
				swapped = false;
				for (uint32_t i = 0; i + 1 < item_count(); ++i) {
					const MenuUnitItem a = item_at(i), b = item_at(i + 1);
					if (!civ3::direct_at<civ3::ui::menu_unit_item_before>(c, depth,
						civ3::MenuUnitItem(c, a.addr), civ3::MenuUnitItem(c, b.addr))) continue;
					swapped = true;
					const uint32_t u = a.unit();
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
			menu_font(c) = civ3::ui::font_get_at(c, depth, 0xe, 1, 0).addr;
			// The coloured items' colours [guess: red], RGB555's: the original
			// asks jgl's IsRGB565 (slot 0xb4), which answers 0
			// (jgl/include/jgl/surface.h, SurfaceFormat).
			unit_menu_palette(c)[1] = 0xffffffffu;
			unit_menu_palette(c)[0] = 0x80007c00u;
			for (int32_t k = 0; k < n; ++k) {
				const MenuUnitItem item = item_at(u32(k));
				const Unit v(c, item.unit());
				if (!v.addr) continue;
				const int32_t base = type_of(c, v).base_type();
				Bytes(c, types).at<uint8_t>(u32(base != -1 ? base : v.type())) = 1;
				self.units_listed() = 1;
				civ3::direct_at<civ3::ui::menu_unit_item_write_text>(c, depth, civ3::MenuUnitItem(c, item.addr));
				const uint32_t colored = item.colored() || v.captive_race() != -1;
				const int32_t id = plus(plus(type_count(), v.id()), 0x13);
				add_colored(id, colored);
				if (item.in_army()) civ3::direct_at<civ3::ui::context_menu_disable_item>(c, depth,
					civ3::ContextMenu(c, menu.addr), id);
				if (v.owner() != self.screen_player()) continue;
				if (item.idle()) ++fortify;
				else if (item.depth() > 0) transported += !item.in_army();
				else ++wake;
			}
			if (wake > 1) {
				clear();
				append(label(labels::wake_all));
				append(::civ3::source_literals::str_space.ptr().addr);
				append(::civ3::source_literals::str_open_paren.ptr().addr);
				number(wake);
				append(::civ3::source_literals::str_space.ptr().addr);
				append(label(labels::units));
				append(::civ3::source_literals::str_close_paren.ptr().addr);
				add_colored(2, 0);
			}
			if (fortify > 1) {
				clear();
				append(::civ3::source_literals::str_space.ptr().addr);
				append(label(labels::fortify_all));
				append(::civ3::source_literals::str_space.ptr().addr);
				append(::civ3::source_literals::str_open_paren.ptr().addr);
				number(fortify);
				append(::civ3::source_literals::str_space.ptr().addr);
				append(label(labels::units));
				append(::civ3::source_literals::str_close_paren.ptr().addr);
				add_colored(4, 0);
			}
			if (transported > 1) {
				clear();
				append(label(labels::wake_transported));
				append(::civ3::source_literals::str_open_paren.ptr().addr);
				number(transported);
				append(::civ3::source_literals::str_close_paren.ptr().addr);
				add_colored(3, 0);
			}
		}
		if (city_menu) {
			const uint32_t name = city.name().addr;
			const auto item = [&](int32_t id, uint32_t offset) {
				clear();
				append(label(offset));
				add(id);
			};
			separator();
			clear();
			append(label(labels::zoom));
			append(::civ3::source_literals::str_space.ptr().addr);
			append(label(labels::to));
			append(::civ3::source_literals::str_space.ptr().addr);
			append(name);
			add_colored(5, 0);
			clear();
			append(label(labels::rename));
			append(::civ3::source_literals::str_space.ptr().addr);
			append(name);
			add(6);
			if (!civ3::the_scenario(c).game_setup().unknown_1a72().get()) item(7, labels::aerial_view);
			separator();
			if (city.status() & 1) item(8, labels::disorder_report);
			item(9, labels::change_production);
			item(10, labels::hurry_production);
			if (civ3::direct_at<civ3::cities::can_draft>(c, depth, civ3::City(c, city.addr),
				civ3::Citizen(c, 0))) item(11, labels::draft_citizen);
			if (civ3::direct_at<civ3::cities::can_conduct_espionage>(c, depth,
				civ3::City(c, city.addr))) item(12, labels::conduct_espionage);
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
				bool can = player(c, u32(p)).city_count() != 1;
				for (int32_t id = 0, last = units.last(); !can && id <= last; ++id) {
					const Unit v(c, units.object(id));
					can = v.addr && v.owner() == p && ((type_of(c, v).actions()[biq::UnitType::worker_actions] >> 1) & 1);
				}
				if (can) item(18, labels::abandon_city);
			}
		}
		if (self.units_listed()) {
			separator();
			for (int32_t i = 0; i < type_count(); ++i) {
				if (!Bytes(c, types).at<uint8_t>(u32(i)).get()) continue;
				clear();
				append(label(labels::civilopedia_entry_for));
				append(::civ3::source_literals::str_space.ptr().addr);
				append(type_name(c, i));
				add_colored(plus(i, 0x13), 0);
			}
		}
		// A long menu in columns [guess].
		if (menu.count() > 0x2a) civ3::direct_at<civ3::ui::context_menu_split>(c, depth,
			civ3::ContextMenu(c, menu.addr), 0, menu.count() - 1, 0x2a);
		direct_at<context_menu_open>(c, depth, menu, sx, sy, 0);
		int32_t chosen = menu.chosen();
		if (chosen != -1 && (menu.items()[u32(chosen)].flags() & MenuItem::submenu)) chosen = -1;
		const int32_t id = chosen < ContextMenu::capacity && chosen >= 0 ? menu.items()[u32(chosen)].id().get() : -1;
		right_click_scroll(c).reset();
		const auto unit_id = [&] { return u32(Unit(c, unit).id()); };
		switch (id) {
		case -2: case -1: break;
		case 1: direct_at<open_tile_info>(c, depth, the_tile_info(c).addr, sx, sy, self.screen_player()); break;
		case 2:
			if (multiplayer()) direct_at<net::send_wake_all>(c, depth, the_mp_object(c), unit_id());
			else civ3::direct_at<civ3::ui::main_screen_wake_all>(c, depth, civ3::MainScreen(c, self.addr),
				static_cast<int32_t>(unit_id()));
			break;
		case 3:
			if (multiplayer()) direct_at<net::send_wake_transported>(c, depth, the_mp_object(c), unit_id());
			else civ3::direct_at<civ3::ui::main_screen_wake_transported>(c, depth, civ3::MainScreen(c, self.addr),
				static_cast<int32_t>(unit_id()));
			break;
		case 4:
			if (multiplayer()) direct_at<net::send_fortify_all>(c, depth, the_mp_object(c), unit_id());
			else civ3::direct_at<civ3::ui::main_screen_fortify_all>(c, depth, civ3::MainScreen(c, self.addr),
				static_cast<int32_t>(unit_id()));
			break;
		case 5: civ3::direct_at<civ3::cities::zoom_to>(c, depth, civ3::City(c, city.addr), 0); break;
		case 6: {
			const uint32_t name = city.name().addr;
			ui::construct_game_popup(c, depth, GamePopup(c, rename_popup));
			for (;;) {
				civ3::direct_at<civ3::engine::text_param_string>(c, depth, 0, name, static_cast<int32_t>(none),
					static_cast<int32_t>(none));
				Popup(c, rename_popup).set_script_text_at(c, depth, civ3::script_path(c).addr, ::source_literals::str_rename_city.ptr().addr, 0x17, name, 0x44, 0);
				// The name taken unless it is empty or another city's.
				if (static_cast<uint32_t>(civ3::direct_at<civ3::ui::popup_show>(c, depth, civ3::Popup(c, rename_popup), 0, 0))) break;
				civ3::direct_at<civ3::engine::string_trim>(c, depth, civ3::entered_text(c).addr);
				bool ok = entered_text(c).bytes()[0] != 0;
				const IdList cities = the_city_list(c);
				for (int32_t i = 0; ok && i <= cities.last(); ++i) {
					const uint32_t other = cities.object(i);
					if (other && other != city.addr && entered_text(c).bytes()[0] &&
					    crt::same_ignoring_case(c, City(c, other).name().addr, civ3::entered_text(c).addr))
						ok = false;
				}
				if (ok) break;
				Popup(c, rename_popup).set_script_text_at(c, depth, civ3::script_path(c).addr, ::civ3::source_literals::str_bad_city_name.ptr().addr, none, 0, multiplayer() ? Popup::not_now : 0u, 0);
				civ3::direct_at<civ3::ui::popup_show>(c, depth, civ3::Popup(c, rename_popup), 0, 0);
			}
			if (multiplayer()) {
				direct_at<net::send_city_name>(c, depth, the_mp_object(c), city, civ3::entered_text(c).addr);
			} else {
				// lstrcpynA's: at most 23 bytes and a NUL.
				uint32_t i = 0;
				for (; i + 1 < 0x18 && entered_text(c).bytes()[i].get(); ++i)
					Bytes(c, name).at<uint8_t>(i) = entered_text(c).bytes()[i].get();
				Bytes(c, name).at<uint8_t>(i) = 0;
				Window(c, self.addr).refresh_at(c, depth);
			}
			ui::destroy_game_popup(c, depth, GamePopup(c, rename_popup));
			break;
		}
		case 7:
			if (!civ3::the_scenario(c).game_setup().unknown_1a72().get())
				direct_at<ui::aerial_view_open>(c, depth, the_aerial_view(c), gaddr<City>(city.addr));
			break;
		case 8: civ3::direct_at<civ3::ui::main_screen_disorder_report>(c, depth, civ3::MainScreen(c, self.addr),
			civ3::City(c, city.addr), 0); break;
		case 9:
			civ3::direct_at<civ3::ui::main_screen_production_menu>(c, depth, civ3::MainScreen(c, self.addr),
				civ3::City(c, city.addr), sx, sy);
			break;
		case 10: civ3::direct_at<civ3::cities::hurry>(c, depth, civ3::City(c, city.addr), 0); break;
		case 11:
			if (multiplayer()) direct_at<net::send_city_citizens>(c, depth, the_mp_object(c), city.id(), none, none,
			                                                      none, 0);
			else civ3::direct_at<civ3::cities::draft>(c, depth, civ3::City(c, city.addr));
			break;
		case 12: civ3::direct_at<civ3::ui::city_espionage_menu>(c, depth, civ3::City(c, city.addr)); break;
		case 13:
			governor_city(c) = city.id().get();
			civ3::direct_at<civ3::ui::governor_open>(c, depth, net::screens::governor(c));
			break;
		case 14: case 15: {
			// The rally point's modes, which a click on a tile ends
			// (main_screen_perform_action).
			const int32_t mode = id == 14 ? 20 : 21;
			self.mode_city() = city.id();
			if (self.mode_5() || self.mode() != mode) {
				self.mode() = mode;
				self.mode_5() = 0;
				direct_at<engine::window_set_cursor_image>(c, depth, Window(c, self.addr),
				    editor_cursor_images(c)[id == 14 ? 8 : 9].addr, 0, 0);
				civ3::direct_at<civ3::engine::cursor_update>(c, depth);
			}
			break;
		}
		case 16:
			if (multiplayer()) {
				direct_at<net::send_city_rally>(c, depth, the_mp_object(c), self.mode_city(), none, none);
			} else {
				city.rally_x() = -1;
				city.rally_y() = -1;
			}
			break;
		case 17: civ3::direct_at<civ3::cities::set_landmass_rally>(c, depth, civ3::City(c, city.addr),
			static_cast<int32_t>(none), static_cast<int32_t>(none)); break;
		case 18: {
			const uint32_t name = city.name().addr;
			ui::construct_game_popup(c, depth, GamePopup(c, abandon_popup));
			civ3::direct_at<civ3::engine::text_param_string>(c, depth, 0, name, static_cast<int32_t>(none),
				static_cast<int32_t>(none));
			Popup(c, abandon_popup).set_script_text_at(c, depth, civ3::script_path(c).addr, ::source_literals::str_confirm_abandon_city.ptr().addr, none, 0, Popup::cancel, 0);
			if (!static_cast<uint32_t>(civ3::direct_at<civ3::ui::popup_show>(c, depth, civ3::Popup(c, abandon_popup), 0, 0))) {
				if (multiplayer()) {
					// The other players are told, with the city's size's level.
					const uint32_t form = civ3::direct_at<civ3::ui::get_popup_form>(c, depth).addr;
					civ3::direct_at<civ3::engine::text_param_string>(c, depth, 0, name, static_cast<int32_t>(none),
						static_cast<int32_t>(none));
					const int32_t size = city.population().size();
					const auto max_size = [&](uint32_t k) {
						return the_scenario(c).rules().city_level_max_size()[k].get();
					};
					const int32_t level = size > max_size(1) ? 2 : size > max_size(0) ? 1 : 0;
					civ3::direct_at<civ3::engine::text_param_int>(c, depth, 0, level + 1);
					Popup(c, form).set_script_text_at(c, depth, civ3::script_path(c).addr, ::source_literals::str_mp_abandon_city_timer.ptr().addr, none, 0,
					            multiplayer() ? Popup::not_now : 0u, 0);
					civ3::direct_at<civ3::ui::popup_show>(c, depth, civ3::Popup(c, form), 0, 0);
					direct_at<net::send_abandon_city>(c, depth, the_mp_object(c), city.id(), self.screen_player(), 0);
				} else {
					civ3::direct_at<civ3::ui::main_screen_abandon_city>(c, depth, civ3::MainScreen(c, self.addr),
						city.id(), self.screen_player());
				}
			}
			ui::destruct_game_popup<abandon_inlines>(c, depth, GamePopup(c, abandon_popup));
			break;
		}
		default: {
			// A type's Civilopedia entry, or a unit: one of the player's
			// selected (and the menu opened again with Shift held), another's
			// [guess: its info].
			const int32_t count = type_count();
			if (id < plus(count, 0x13)) {
				const uint32_t link = static_cast<uint32_t>(civ3::direct_at<civ3::ui::civilopedia_link>(c, depth,
					civ3::the_civilopedia(c), minus(id, 0x13), 9));
				civ3::direct_at<civ3::ui::civilopedia_show_entry>(c, depth,
					civ3::the_civilopedia(c), static_cast<int32_t>(link), 1);
				break;
			}
			const Unit v(c, units.object(minus(minus(id, count), 0x13)));
			if (!v.addr) break;
			if (v.owner() != self.screen_player()) {
				civ3::direct_at<civ3::ui::main_screen_other_unit>(c, depth, civ3::MainScreen(c, self.addr),
					civ3::Unit(c, v.addr), 1);
				break;
			}
			civ3::direct_at<civ3::units::select>(c, depth, civ3::Unit(c, v.addr));
			if ((civ3::platform_at<platform::input::asynchronous_key_state>(c, depth, 0x10) >> 8) & 0xff) continue;
		}
		}
		break;
	}
	if (types) civ3::direct_at<civ3::crt::operator_delete>(c, depth, types);
}

void open_tile_info(rc::Cpu& c, uint32_t self, int32_t sx, int32_t sy, int32_t player) {
	// The surface the picture is read into, the tile, and the yields and
	// the digits of a number, where the originals have them; the screen's
	// place of the tile goes into the argument slots of (sx, sy).
	constexpr uint32_t depth = 0x33c;
	const Frame frame(c);
	const Surface art = frame.local<Surface>(0x2c4);
	const Local<int32_t> tile_x = frame.local<int32_t>(0x32c), tile_y = frame.local<int32_t>(0x328);
	const Local<int32_t> food = frame.local<int32_t>(0x318), shields = frame.local<int32_t>(0x314);
	const Local<int32_t> commerce = frame.local<int32_t>(0x310);
	const uint32_t digits = frame.local<char[4]>(0x30c).addr;
	const Local<int32_t> at_x = frame.arg<int32_t>(0), at_y = frame.arg<int32_t>(1);
	const TileInfo info(c, self);
	const Sprite sprite = info.background();
	const Button button = info.close_button();
	const Surface box = info.form().surface();
	civ3::direct_at<civ3::engine::surface_construct>(c, depth, art);
	const uint32_t path = civ3::direct_at<civ3::paths::scenario_resolve>(c, depth,
		the_scenario(c), ::source_literals::str_tile_info_pcx.ptr().addr, true).addr;
	civ3::direct_at<civ3::engine::pcx_read>(c, depth, art, path, 0, 0, 0x100, 2);
	civ3::direct_at<civ3::engine::sprite_from_surface>(c, depth, sprite, art,
		0, 0, 0x100, 0xad, 1, 1);
	civ3::direct_at<civ3::engine::surface_release>(c, depth, art);
	// Nothing where the point gives no tile (0 is the place's, here).
	if (static_cast<uint32_t>(civ3::direct_at<civ3::ui::main_screen_tile_from_point>(c, depth, civ3::the_main_screen(c),
		sx, sy, tile_x.ptr(), tile_y.ptr()))) {
		civ3::direct_at<civ3::engine::surface_destruct>(c, depth, art);
		return;
	}
	const int32_t x = tile_x.get(), y = tile_y.get();
	direct_at<main_screen_tile_to_point>(c, depth, civ3::the_main_screen(c), x, y, at_x.ptr(), at_y.ptr());
	const auto zoomed = [&] { return the_map(c).zoomed_at(c, depth); };
	int32_t left = minus(at_x.get(), (zoomed() ? 0x40 : 0x80) >> 1);
	int32_t top = plus(at_y.get(), 9 - ((zoomed() ? 0x20 : 0x40) >> 1));
	if (left < 0) left = 0;
	const int32_t width = static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario(c).screen_width().get()));
	if (plus(left, 0x100) > width) left = minus(width, 0x100);
	if (top < 0) top = 0;
	const int32_t height = static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario(c).screen_height().get()));
	if (plus(top, 0xad) > height) top = minus(height, 0xad);
	at_x.set(left);
	at_y.set(top);
	civ3::direct_at<civ3::engine::window_create>(c, depth, civ3::Form(c, self), left, top, 0x100, 0xad,
		::civ3::source_literals::str_none.ptr().addr, 0x20, civ3::Window(c, civ3::the_main_screen(c).addr),
		civ3::Window(c, 0), civ3::engine::WindowFrameMetrics(c, 0));
	direct_at<engine::form_clear>(c, depth, Form(c, self), 0x80000000u);
	// The close button, of the sprites' size, at the top right.
	const uint32_t bw = close_button_sprites(c)[0].width().get();
	const uint32_t bh = close_button_sprites(c)[0].height().get();
	direct_at<button_create>(c, depth, button, gaddr<const char>(0), 0xa, minus(0xf6, static_cast<int32_t>(bw)),
	                         0xa, static_cast<int32_t>(bw), static_cast<int32_t>(bh), gaddr<void>(self), 0);
	for (uint32_t k = 0; k < 3; ++k) button.images()[k] = close_button_sprites(c)[k].addr;
	Window(c, button.addr).close_at(c, depth);
	const Map map = the_map(c);
	const auto tile = [&] {
		const uint32_t index = (u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xffff) >> 1)) & 0xffff;
		return direct_at<map::tile>(c, depth, map, static_cast<int32_t>(index)).addr;
	};
	const auto multiplayer = [&] { return static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) != 0; };
	const Game game = the_game(c);
	const auto debug = [&](uint32_t bit) {
		if (multiplayer()) game.debug_bits() &= ~network_cleared;
		return (game.debug_bits() & bit) == bit;
	};
	const auto style = [&] {
		const uint32_t font = civ3::ui::font_get_at(c, depth, 0xc, 0, 0).addr;
		civ3::direct_at<civ3::engine::surface_set_font>(c, depth, box, civ3::DrawingFont(c, font),
			civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0));
		civ3::direct_at<civ3::engine::surface_set_style0>(c, depth, box, 0x80000000, 0xffffffff,
			2, 2);
	};
	const auto label = [&](uint32_t offset) {
		return civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
			civ3::StringPool(c, civ3::the_text_buffer(c).addr),
			text_labels(c)[offset / sizeof(uint32_t)].get()).addr;
	};
	const auto append = [&](uint32_t text) {
		Bytes(c, temp_str(c).addr).strcat(Bytes(c, text));
	};
	const auto number = [&](int32_t v) {
		civ3::crt::write_decimal(c, digits, v);
		append(digits);
	};
	const auto draw = [&](int32_t at_left, int32_t at_top) {
		const uint32_t n = static_cast<uint32_t>(Bytes(c, temp_str(c).addr).str().size());
		direct_at<engine::surface_draw_text>(c, depth, box, temp_str(c).addr, u32(at_left), u32(at_top), static_cast<int32_t>(n));
	};
	const uint32_t bit = 1u << (static_cast<uint32_t>(civ3::player(c, u32(player)).id().get()) & 31);
	const bool explored = (Tile(c, tile()).explored() & bit) || (!multiplayer() && debug(4));
	if (!explored) {
		civ3::direct_at<civ3::engine::sprite_draw>(c, depth, sprite,
			Surface(c, self ? box.addr : 0), 0, 0, civ3::Palette(c, 0));
		style();
		civ3::temp_str(c).bytes()[0] = 0;
		append(label(labels::no_information));
		draw(0x1e, 0x7e);
	} else {
		const uint8_t was_zoomed = civ3::the_scenario(c).map_zoomed().get();
		the_scenario(c).map_zoomed() = 0;
		the_map_renderer(c).draw_info_tile_at(c, depth, the_main_screen(c).screen_player().get(), 0x80, 0x37,
		    self ? box.addr : 0, x, y);
		the_scenario(c).map_zoomed() = was_zoomed;
		civ3::direct_at<civ3::engine::sprite_draw>(c, depth, sprite,
			Surface(c, self ? box.addr : 0), 0, 0, civ3::Palette(c, 0));
		const auto yield = [&]<auto Fn> {
			const int32_t owner = the_main_screen(c).screen_player();
			const int32_t terrain = Tile(c, tile()).terrain_type_at(c, depth);
			return direct_at<Fn>(c, depth, map, x, y, terrain, owner, 0, City(c, 0));
		};
		food.set(yield.operator()<map::food_yield_at>());
		shields.set(yield.operator()<map::shield_yield_at>());
		commerce.set(yield.operator()<map::commerce_yield_at>());
		style();
		civ3::temp_str(c).bytes()[0] = 0;
		append(label(labels::food));
		append(::civ3::source_literals::str_space.ptr().addr);
		number(food.get());
		append(::civ3::source_literals::str_space.ptr().addr);
		append(::civ3::source_literals::str_space.ptr().addr);
		append(label(labels::gold_yield));
		append(::civ3::source_literals::str_space.ptr().addr);
		number(commerce.get());
		draw(0x62, 0x7c);
		civ3::temp_str(c).bytes()[0] = 0;
		append(label(labels::shields));
		append(::civ3::source_literals::str_space.ptr().addr);
		number(shields.get());
		draw(0x6e, 0x8a);
		const uint32_t t = tile();
		civ3::temp_str(c).bytes()[0] = 0;
		const bool landmark = static_cast<uint8_t>(::civ3::Tile(c, t).is_landmark_at(c, depth)) != 0;
		const biq::Terrain terrain = the_scenario(c).terrains()[u32(Tile(c, t).terrain_type_at(c, depth))];
		append((landmark ? direct_at<biq::terrain::landmark_name>(c, depth, terrain)
		                 : direct_at<biq::terrain::name>(c, depth, terrain)).addr);
		draw(0x1e, 0x6e);
		const int32_t resource = static_cast<int32_t>(
			debug(8) ? static_cast<uint32_t>(::civ3::Tile(c, t).get_resource_at(c, depth))
			         : static_cast<uint32_t>(civ3::direct_at<civ3::tile::resource_visible_to>(c, depth, civ3::Tile(c, t), player)));
		if (resource != -1) {
			civ3::temp_str(c).bytes()[0] = 0;
			append(the_scenario(c).resources()[u32(resource)].name().addr);
			draw(0x1e, 0x8a);
		}
	}
	if (!multiplayer() && debug(4)) {
		// The tile's place, in the middle of its picture's width.
		style();
		civ3::temp_str(c).bytes()[0] = 0;
		append(::civ3::source_literals::str_open_paren.ptr().addr);
		number(x);
		append(::civ3::source_literals::str_comma_space.ptr().addr);
		number(y);
		append(::civ3::source_literals::str_close_paren.ptr().addr);
		const uint32_t w = zoomed() ? 0x40 : 0x80;
		const uint32_t n = static_cast<uint32_t>(Bytes(c, temp_str(c).addr).str().size());
		direct_at<engine::surface_draw_text_in>(c, depth, box, temp_str(c).addr, w, 0, 0x1e, 0xf, static_cast<int32_t>(n));
	}
	direct_at<close_popups>(c, depth, false);
	::civ3::Window(c, self).open_at(c, depth, 0);
	Window(c, button.addr).open_at(c, depth, 0);
	::civ3::Window(c, self).run_at(c, depth, 0, 0, 0);
	civ3::direct_at<civ3::engine::surface_destruct>(c, depth, art);
}

int32_t main_screen_key_down(rc::Cpu& c, MainScreen self, int32_t ch, int32_t key) {
	// The originals' calls go from below their frame, whose locals the
	// arrows' tile size goes into (4 and 8 below the return address); the
	// space's tile goes into the argument slots.
	constexpr uint32_t depth = 0x1c;
	const Frame frame(c);
	const Local<int32_t> tile_w = frame.local<int32_t>(4), tile_h = frame.local<int32_t>(8);
	const Local<int32_t> tile_x = frame.arg<int32_t>(0), tile_y = frame.arg<int32_t>(1);
	const auto multiplayer = [&] { return static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) != 0; };
	const Game game = the_game(c);
	const auto debug = [&](uint32_t bit) {
		if (multiplayer()) game.debug_bits() &= ~network_cleared;
		return (game.debug_bits() & bit) == bit;
	};
	const auto issue = [&](uint32_t command, uint32_t unit = 0) {
		return direct_at<main_screen_issue_command>(c, depth, self, command, Unit(c, unit));
	};
	const auto refresh = [&](uint32_t form) { ::civ3::Window(c, form).refresh_at(c, depth); };
	const auto strategy = [&](uint32_t unit, uint32_t bit) { return (type_of(c, Unit(c, unit)).ai_strategies() >> bit) & 1; };
	const auto unit_class = [&](uint32_t unit) { return type_of(c, Unit(c, unit)).unit_class().get(); };
	// The tile of a unit, by map_tile's index.
	const auto tile_of = [&](uint32_t unit) {
		const Unit u(c, unit);
		const Map map = the_map(c);
		const uint32_t index = (u32(map.width() >> 1) * u32(u.y()) + ((u32(u.x()) & 0xffff) >> 1)) & 0xffff;
		return direct_at<map::tile>(c, depth, map, static_cast<int32_t>(index)).addr;
	};
	const auto has_city = [&](uint32_t tile) {
		return static_cast<uint8_t>(civ3::direct_at<civ3::tile::has_city>(c, depth, civ3::Tile(c, tile))) != 0;
	};
	// The city of an id, or none.
	const auto city_of = [&](int32_t id) { return find_city(the_city_list(c), id).addr; };
	const auto centre = [&](int32_t x, int32_t y, uint32_t a, uint32_t b, uint32_t c3) {
		direct_at<main_screen_center_on>(c, depth, self, x, y, static_cast<int32_t>(a), static_cast<int32_t>(b), static_cast<uint8_t>(c3));
	};
	// A mode's target redone at the tile under the mouse, where it is in one.
	const auto retarget = [&] {
		self.unknown_4ed4() = -1;
		if (static_cast<uint32_t>(civ3::direct_at<civ3::ui::main_screen_tile_from_point>(c, depth, civ3::MainScreen(c, self.addr),
			self.mouse_x(), self.mouse_y(), tile_x.ptr(), tile_y.ptr()))) {
			civ3::direct_at<civ3::ui::main_screen_mode_target>(c, depth, civ3::MainScreen(c, self.addr),
				tile_x.get(), tile_y.get());
			if (self.mode() && self.mode() != MainScreen::mode_7f00)
				civ3::direct_at<civ3::ui::main_screen_mode_path>(c, depth, civ3::MainScreen(c, self.addr));
		}
	};
	const auto end_mode = [&] {
		self.mode() = 0;
		self.mode_5() = 0;
		civ3::direct_at<civ3::engine::window_set_cursor>(c, depth, civ3::Window(c, self.addr),
			static_cast<int32_t>(MainScreen::mode_7f00));
		civ3::direct_at<civ3::engine::cursor_update>(c, depth);
	};

	bool shift = false, ctrl = false;
	if (civ3::direct_at<civ3::engine::window_shown>(c, depth, civ3::Window(c, civ3::the_city_form(c).addr))) return 1;
	civ3::direct_at<civ3::tutorial::key_check>(c, depth, civ3::the_tutorial(c));
	civ3::direct_at<civ3::ui::get_popup_form>(c, depth);
	civ3::direct_at<civ3::engine::tooltip_hide>(c, depth);
	civ3::direct_at<civ3::engine::timer_reset>(c, depth, MainGui(c, self.main_gui().addr).timer());
	if (civ3::quit_game(c).get()) return 1;
	if (main_menu_shown(c).get()) {
		switch (key) {
		case 0x0d: civ3::direct_at<civ3::ui::main_menu_pick>(c, depth, self.main_menu_line()); break;
		case 0x26: {
			const int32_t line = self.main_menu_line() - 1;
			self.main_menu_line() = line < 0 ? 0 : line;
			civ3::direct_at<civ3::ui::main_menu_draw>(c, depth);
			break;
		}
		case 0x28: {
			const int32_t line = self.main_menu_line() + 1;
			self.main_menu_line() = line > 10 ? 10 : line;
			civ3::direct_at<civ3::ui::main_menu_draw>(c, depth);
			break;
		}
		case 0x1b:
			self.main_menu_line() = 10;
			civ3::direct_at<civ3::ui::main_menu_pick>(c, depth, 10);
			break;
		}
		return 1;
	}
	if (multiplayer()) {
		direct_at<net::key_down>(c, depth, the_mp_object(c), ch, key);
		return 1;
	}
	if (key & 0x20000) ctrl = true;
	if (key & 0x10000) shift = true;
	key &= ~0x30000;
	ch = static_cast<int32_t>(crt::to_upper(u32(key >= 'A' && key <= 'Z' ? key : ch)));
	if (!shift) {
		ch = static_cast<int32_t>(crt::to_lower(u32(ch)));
		civ3::direct_at<civ3::ui::context_menu_reset>(c, depth, civ3::the_right_click_menu(c));
	}
	if (key_swallowed(c).get()) {
		key_swallowed(c) = 0;
		return 1;
	}
	if (main_screen_input_disabled(c).get()) return 1;
	if (((civ3::platform_at<platform::input::asynchronous_key_state>(c, depth, 0x10) >> 8) & 0xff) &&
	    right_click_scroll(c).split()) {
		// Shift, with the right-click menu split into pages (its scroll's
		// 0x8), turns the scroll's direction round and shows it on its More
		// item (-2).
		const int32_t dir = right_click_scroll(c).direction() >= 0 ? -1 : 1;
		right_click_scroll(c).direction() = dir;
		const uint32_t state = menu_scroll_icons(c)[dir > 0 ? 1 : 0].addr;
		civ3::direct_at<civ3::ui::context_menu_set_state>(c, depth, civ3::the_right_click_menu(c),
			static_cast<int32_t>(0xfffffffe), state);
		const uint32_t item = static_cast<uint32_t>(civ3::direct_at<civ3::ui::context_menu_find>(c, depth,
			civ3::the_right_click_menu(c), static_cast<int32_t>(0xfffffffe)));
		direct_at<context_menu_draw_item>(c, depth, the_right_click_menu(c), static_cast<int32_t>(item), 0);
	}
	if (!key || key == 0x12) return 1;
	if (key == 0x1b) {
		if (debug(1)) {
			game.debug_bits() &= ~1u;
			refresh(self.addr);
			return 1;
		}
		refresh(self.addr);
		refresh(self.main_gui().addr);
		civ3::direct_at<civ3::ui::main_screen_cancel>(c, depth, civ3::MainScreen(c, self.addr));
		return 1;
	}
	const auto select_none = [&] {
		civ3::direct_at<civ3::ui::main_screen_select_unit>(c, depth, civ3::MainScreen(c, self.addr), 0, 0);
		self.turn_waiting() = 0;
		return 1;
	};
	if (key == 0x0d) {
		const NoticePopup notice = net::screens::notice_popup(c);
		const Window notice_window(c, notice.addr);
		if (direct_at<engine::window_shown>(c, depth, notice_window)) {
			direct_at<engine::timer_stop>(c, depth, notice.timer());
			direct_at<window_close>(c, depth, notice_window);
			if (const uint32_t companion = notice_window.companion()) Window(c, companion).close_at(c, depth);
			notice.flags() |= 1;
		}
		if (debug(2) || shift) return select_none();
		const int32_t id = last_zoom_city(c).get();
		if (id != -1) {
			if (const City city(c, city_of(id)); city.addr && city.owner() == static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get())) {
				civ3::direct_at<civ3::cities::zoom_to>(c, depth, civ3::City(c, city.addr), 0);
				return 1;
			}
		}
		const uint32_t cur = self.current_unit();
		if (!cur) return 1;
		const City city = direct_at<map::city_at>(c, depth, Unit(c, cur).x(), Unit(c, cur).y());
		if (!city.addr) return 1;
		if (!debug(8) && city.owner() != self.screen_player()) return 1;
		civ3::direct_at<civ3::cities::zoom_to>(c, depth, civ3::City(c, city.addr), 0);
		return 1;
	}
	if (key == 0x08) {
		direct_at<units_control_toggle>(c, depth, MainGui(c, self.main_gui().addr),
		                                self.main_gui_units_control() ^ 1);
		return 1;
	}
	if (key >= 0x70 && key <= 0x7a) {
		switch (key) {
		case 0x70:
			if (shift) {
				if (multiplayer()) return 1;
				if (debug(4)) direct_at<main_screen_debug_key>(c, depth, self);
				return 1;
			}
			civ3::direct_at<civ3::ui::advisors_open>(c, depth, civ3::the_advisors(c), 0);
			return 1;
		case 0x71: case 0x72: case 0x73: case 0x74: case 0x75:
			civ3::direct_at<civ3::ui::advisors_open>(c, depth, civ3::the_advisors(c), key - 0x70);
			return 1;
		case 0x76: civ3::direct_at<civ3::ui::wonders_screen_show>(c, depth, net::screens::wonders_screen(c)); return 1;
		case 0x77: direct_at<victory_status_show>(c, depth, net::screens::victory_status(c)); return 1;
		case 0x78:
			if (civ3::the_scenario(c).game_setup().unknown_1a72().get()) return 1;
			direct_at<palace_view_show>(c, depth, net::screens::palace_view(c),
			                            the_palaces(c)[u32(self.screen_player())]);
			return 1;
		case 0x79: civ3::direct_at<civ3::ui::spaceship_screen_update>(c, depth,
			net::screens::spaceship_screen(c), false); return 1;
		default: civ3::direct_at<civ3::ui::demographics_show>(c, depth,
			net::screens::demographics(c)); return 1;
		}
	}
	if (key == 0x2e) {
		const uint32_t control = self.main_gui().addr;
		if (self.main_gui_open()) {
			direct_at<main_gui_close>(c, depth, MainGui(c, control), uint8_t{0});
		} else {
			for (const uint32_t part : {0x98d8u, 0x8b30u, 0x845cu}) ::civ3::Window(c, control + part).open_at(c, depth, 0);
			if (!self.main_gui_open()) {
				self.main_gui_open() = 1;
				refresh(control);
			} else {
				direct_at<window_open>(c, depth, Window(c, control), 0u);
			}
		}
	}
	if (civ3::platform_at<platform::input::key_state>(c, depth, 0x90) & 1) {
		// Num Lock: the arrows move the map by a screen's tiles.
		const int32_t x = self.scroll_x(), y = self.scroll_y();
		civ3::direct_at<civ3::ui::main_screen_tile_size>(c, depth, civ3::MainScreen(c, self.addr), tile_w.ptr(), tile_h.ptr());
		const int32_t w = tile_w.get(), h = tile_h.get();
		int32_t to_x = x, to_y = y;
		bool arrow = true;
		switch (key) {
		case 0x25: to_x = minus(x, w); break;
		case 0x26: to_y = minus(y, h); break;
		case 0x27: to_x = plus(x, w); break;
		case 0x28: to_y = plus(y, h); break;
		default: arrow = false;
		}
		if (arrow) {
			civ3::direct_at<civ3::ui::main_screen_scroll_to>(c, depth, civ3::MainScreen(c, self.addr), to_x, to_y,
				1, 0);
			return 1;
		}
	}
	// The keypad's and the arrows' directions.
	int32_t direction = 0;
	switch (key) {
	case 0x21: case 0x69: direction = 1; break;
	case 0x27: case 0x66: direction = 2; break;
	case 0x22: case 0x63: direction = 3; break;
	case 0x28: case 0x62: direction = 4; break;
	case 0x23: case 0x61: direction = 5; break;
	case 0x25: case 0x64: direction = 6; break;
	case 0x24: case 0x67: direction = 7; break;
	case 0x26: case 0x68: direction = 8; break;
	}
	if (civ3::direct_at<civ3::ui::main_screen_move_unit>(c, depth,
		civ3::MainScreen(c, self.addr), civ3::Unit(c, self.current_unit()), direction, 0))
		return 1;
	const uint32_t cur = self.current_unit();
	const auto civilopedia = [&] {
		const uint32_t link = static_cast<uint32_t>(civ3::direct_at<civ3::ui::civilopedia_link>(c, depth,
			civ3::the_civilopedia(c), 0, 0xd));
		civ3::direct_at<civ3::ui::civilopedia_show_entry>(c, depth, civ3::the_civilopedia(c),
			static_cast<int32_t>(link), 1);
		return 1;
	};
	const auto capital = [&] { return city_of(player(c, u32(self.screen_player())).capital()); };
	// J and X: the command with the unit, its 0x4e95 set meanwhile.
	const auto join = [&] {
		if (!cur) return 1;
		const int32_t cls = unit_class(cur);
		self.joining() = 1;
		self.joining_ctrl() = ctrl;
		issue(cls == 2 ? 0x30000008 : 0x10, cur);
		self.joining() = 0;
		return 1;
	};
	switch (ch) {
	case 'a':
		if (!cur) return 1;
		issue(direct_at<units::can_perform_command>(c, depth, Unit(c, cur), 0x20000800) ? 0x20000800 : 0x10000020);
		return 1;
	case 'A':
		if (!cur || !strategy(cur, 12)) return 1;
		issue(ctrl ? 0x20002000 : 0x40000800);
		return 1;
	case 'B': case 'b':
		if (ctrl) {
			if (cur) issue(0x40000004);
			return 1;
		}
		if (!cur) return 1;
		if (direct_at<units::can_perform_command>(c, depth, Unit(c, cur), 0x20000002) ||
		    direct_at<units::can_perform_command>(c, depth, Unit(c, cur), 0x20001000)) {
			issue(has_city(tile_of(cur)) ? 0x20001000 : 0x20000002);
		} else if (strategy(cur, 12)) {
			issue(has_city(tile_of(cur)) ? 0x20001000 : 0x20000001);
		} else if (strategy(cur, 14)) {
			issue(0x10000040);
		} else if (unit_class(cur) == 2) {
			issue(ch == 'b' ? 0x30000001 : 0x40001000);
		} else {
			issue(ch == 'b' ? 0x10000010 : 0x40000002);
		}
		return 1;
	case 'c':
		if (ctrl) return civilopedia();
		if (cur) centre(Unit(c, cur).x(), Unit(c, cur).y(), 0, 0, 0);
		return 1;
	case 'C': {
		if (ctrl) return civilopedia();
		if (!cur) return 1;
		const uint32_t tile = tile_of(cur);
		if (static_cast<uint8_t>(::civ3::Tile(c, tile).has_pollution_or_craters_at(c, depth, 0))) {
			issue(0x20000400);
		} else if (static_cast<uint32_t>(::civ3::Tile(c, tile).terrain_type_at(c, depth)) == 7) {
			issue(0x20000080);
		} else if (static_cast<uint32_t>(::civ3::Tile(c, tile).terrain_type_at(c, depth)) == 8 || static_cast<uint32_t>(::civ3::Tile(c, tile).terrain_type_at(c, depth)) == 9) {
			issue(0x20000100);
		}
		return 1;
	}
	case 'd':
		if (cur) issue(8);
		return 1;
	case 'D':
		if (!ctrl && cur && strategy(cur, 12)) {
			issue(0x40000200);
			return 1;
		}
		civ3::direct_at<civ3::ui::diplomacy_form_do_diplomacy>(c, depth,
			civ3::the_diplomacy_form(c), static_cast<int32_t>(none), 0,
			static_cast<int32_t>(none), 1, 0, 0, 0, 0);
		return 1;
	case 'e':
		if (cur) issue(0x20);
		return 1;
	case 'E':
		if (capital()) civ3::direct_at<civ3::ui::espionage_screen_open>(c, depth, net::screens::espionage_screen(c).addr,
			static_cast<int32_t>(none));
		return 1;
	case 'f':
		if (!cur) return 1;
		if (ctrl) {
			if (!issue(0x20000010)) issue(0x20010000);
		} else {
			issue(4);
		}
		return 1;
	case 'F':
		if (cur && strategy(cur, 12)) issue(0x40000080);
		return 1;
	case 'g':
		if (ctrl) {
			the_map_renderer(c).toggle_grid_at(c, depth);
			refresh(self.addr);
		} else if (cur) {
			issue(0x10);
		}
		return 1;
	case 'G':
		if (ctrl) issue(0x40008000);
		else civ3::direct_at<civ3::main_screen::confirm_revolution>(c, depth, self.addr);
		return 1;
	case 'H': case 'h':
		if (ctrl) {
			if (cur) issue(0x10000080);
		} else if (const City city(c, capital()); city.addr) {
			centre(city.x(), city.y(), 0, 0, 0);
		}
		return 1;
	case 'i':
		if (cur) issue(ctrl ? 0x40000040 : 0x20000040);
		return 1;
	case 'I':
		if (cur) issue(ctrl ? 0x40004000 : 0x40000400);
		return 1;
	case 'j': case 'x':
		return join();
	case 'J': case 'X':
		civ3::direct_at<civ3::ui::message_log_jump>(c, depth, civ3::the_main_gui(c));
		return 1;
	case 'l': {
		if (ctrl) {
			if (game.is_offline_mp() || !self.turn_waiting()) return 1;
			if (static_cast<uint32_t>(civ3::direct_at<civ3::save::load_game_dialog>(c, depth, 0))) return 1;
			if (start_pending(c).get()) civ3::direct_at<civ3::game::game_prepare_start>(c, depth);
			const uint32_t zoom = static_cast<uint32_t>(civ3::direct_at<civ3::prefs::read_int>(c, depth,
				::civ3::source_literals::str_map_zoom.ptr().addr, 0, 0));
			the_scenario(c).map_zoomed() = zoom != 0;
			Animator(c, self.animator().addr).map_redraw() = 1;
			return 1;
		}
		if (!cur) return 1;
		const Unit u(c, cur);
		int32_t capacity = type_of(c, u).capacity();
		if (civ3::direct_at<civ3::units::has_ability>(c, depth, civ3::Unit(c, cur), 0x12) &&
		    civ3::direct_at<civ3::players::count_wonders_with_small_flag>(c, depth,
		    civ3::Player(c, player(c, u32(u.owner())).addr), 4, civ3::City(c, 0)) > 0)
			capacity = plus(type_of(c, u).capacity(), 1);
		if (capacity > 0 && !static_cast<uint8_t>(civ3::direct_at<civ3::units::has_ability>(c, depth,
			civ3::Unit(c, self.current_unit()), 0x12)))
			issue(0x10000002);
		else
			issue(0x10000001);
		return 1;
	}
	case 'L': civ3::direct_at<civ3::ui::main_screen_cities_popup>(c, depth, civ3::MainScreen(c, self.addr)); return 1;
	case 'm':
		if (ctrl) civ3::direct_at<civ3::ui::game_menu_show>(c, depth, civ3::ui::the_game_menu(c));
		else if (cur) issue(0x20000020);
		return 1;
	case 'M':
		if (!ctrl) {
			civ3::direct_at<civ3::ui::main_screen_m_key>(c, depth, civ3::MainScreen(c, self.addr));
			return 1;
		}
		clean_map_bits(c) = civ3::the_new_game(c).clean_map().get();
		if (debug(1)) game.debug_bits() &= ~1u;
		else game.debug_bits() |= 1;
		refresh(self.addr);
		return 1;
	case 'n':
		if (!cur) return 1;
		if (ctrl) {
			if (strategy(cur, 12)) issue(0x40000020);
		} else {
			issue(0x20000200);
		}
		return 1;
	case 'N':
		if (ctrl) civ3::direct_at<civ3::ui::main_screen_clean_map_popup>(c, depth, civ3::MainScreen(c, self.addr));
		else issue(0x40010000);
		return 1;
	case 'o':
		if (ctrl && cur) issue(0x20008000);
		return 1;
	case 'p':
		if (ctrl) {
			civ3::direct_at<civ3::game::preferences_run>(c, depth,
				the_audio_preferences(c));
			if (self.main_gui_open()) refresh(self.main_gui().addr);
			return 1;
		}
		if (cur) issue(unit_class(cur) == 2 ? 0x30000010 : 0x10000020);
		return 1;
	case 'P':
		if (ctrl) {
			direct_at<player_change_password>(c, depth, player(c, static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get())));
			return 1;
		}
		if (cur) issue(unit_class(cur) == 2 ? 0x40002000 : 0x10000008);
		return 1;
	case 'q':
		if (ctrl) civ3::direct_at<civ3::main_screen::retire>(c, depth, self.addr);
		return 1;
	case 'Q':
		if (!ctrl) return 1;
		civ3::direct_at<civ3::ui::main_screen_cancel>(c, depth, civ3::MainScreen(c, self.addr));
		if (civ3::quit_game(c).get()) net::net_globals::back_to_menu(c) = 1;
		return 1;
	case 'r':
		if (!cur) return 1;
		if (ctrl) issue(0x40000008);
		else if (unit_class(cur) == 2) issue(0x30000002);
		else issue(static_cast<uint8_t>(::civ3::Tile(c, tile_of(cur)).has_road_at(c, depth, 0)) ? 0x20000008 : 0x20000004);
		return 1;
	case 'R':
		if (!cur) return 1;
		if (ctrl) issue(0x40000010);
		else issue(unit_class(cur) == 2 ? 0x30000008 : 0x20000008);
		return 1;
	case 's':
		if (ctrl) {
			if (!game.is_pbem()) civ3::direct_at<civ3::save::save_game_dialog>(c, depth);
			return 1;
		}
		if (cur && unit_class(cur) == 2) issue(0x30000004);
		return 1;
	case 'S': issue(0x10000200); return 1;
	case 't':
		if (ctrl && cur) issue(0x20004000);
		return 1;
	case 'T':
		if (cur) issue(0x10000004);
		return 1;
	case 'u':
		if (cur) issue(0x10000100);
		return 1;
	case 'U':
		if (cur) direct_at<main_screen_upgrade_all_units>(c, depth, self, Unit(c, cur).type().get());
		return 1;
	case 'w':
		if (cur) issue(2);
		return 1;
	case 'W':
		if (cur && strategy(cur, 12)) issue(0x40000100);
		return 1;
	case 'y':
		if (cur) issue(0x40);
		return 1;
	case 'Y':
		if (cur) issue(0x40000001);
		return 1;
	case 'Z': case 'z': {
		// The map zoomed in or out about the middle of the tiles shown.
		int32_t x = plus(self.screen_tile_right(), self.screen_tile_left()) / 2;
		const int32_t y = plus(self.screen_tile_bottom(), self.screen_tile_top()) / 2;
		if ((x ^ y) & 1) {
			if (x & 1) --x;
			if (y & 1) ++x;
		}
		const uint8_t zoomed = !civ3::the_scenario(c).map_zoomed().get();
		the_scenario(c).map_zoomed() = zoomed;
		civ3::direct_at<civ3::prefs::write_int>(c, depth, ::civ3::source_literals::str_map_zoom.ptr().addr,
			zoomed ? 1u : 0u, 0);
		centre(minus(x, 1), minus(y, 1), 0, 1, 0);
		return 1;
	}
	case '$': {
		if (multiplayer() || !debug(4) || multiplayer()) return 1;
		// The debug treasury: 100 more, its key part a number of the clock.
		const Player p = player(c, u32(self.screen_player()));
		int32_t total = plus(plus(p.gold_rest(), p.gold_key()), 100);
		uint32_t part;
		if (total > 0) {
			part = civ3::platform_at<platform::timer::milliseconds>(c, depth) % u32(total) - 0x3039;
		} else {
			total = 0;
			part = civ3::platform_at<platform::timer::milliseconds>(c, depth) % 0xd431 - 0x8235;
		}
		p.gold_key() = static_cast<int32_t>(part);
		p.gold_rest() = minus(total, static_cast<int32_t>(part));
		refresh(self.main_gui().addr);
		return 1;
	}
	case '-': case '_': {
		const int32_t v = self.scroll_speed() - 1;
		self.scroll_speed() = v < 0 ? 0 : v > 2 ? 2 : v;
		return 1;
	}
	case '+': case '=': {
		const int32_t v = self.scroll_speed() + 1;
		self.scroll_speed() = v < 0 ? 0 : v > 2 ? 2 : v;
		return 1;
	}
	case ' ':
		if (self.dragging()) {
			self.dragging() = 0;
			civ3::the_animator(c).keep_cursor() = 1;
		}
		for (uint32_t k = 0; k < 4; ++k) self.drag()[k] = -1;
		if (self.mode_5() || self.mode()) {
			const bool redraw = map_range_shown(c).get() != 0;
			if (self.mode()) end_mode();
			retarget();
			map_range_shown(c) = 0;
			if (redraw) refresh(self.addr);
			if (self.mode()) end_mode();
			retarget();
			Animator(c, self.animator().addr).map_redraw() = 1;
		}
		if (self.current_unit()) {
			issue(1);
			return 1;
		}
		if (debug(2)) self.turn_waiting() = 0;
		return 1;
	case '<': civ3::direct_at<civ3::ui::main_screen_zoom_key>(c, depth, civ3::MainScreen(c, self.addr), 1, 1); return 1;
	case ',': civ3::direct_at<civ3::ui::main_screen_zoom_key>(c, depth, civ3::MainScreen(c, self.addr), 1, 0); return 1;
	case '>': civ3::direct_at<civ3::ui::main_screen_zoom_key>(c, depth, civ3::MainScreen(c, self.addr), 0, 1); return 1;
	case '.': civ3::direct_at<civ3::ui::main_screen_zoom_key>(c, depth, civ3::MainScreen(c, self.addr), 0, 0); return 1;
	case '{': civ3::direct_at<civ3::ui::main_screen_bracket_key>(c, depth, civ3::MainScreen(c, self.addr), 1, 1); return 1;
	case '[': civ3::direct_at<civ3::ui::main_screen_bracket_key>(c, depth, civ3::MainScreen(c, self.addr), 1, 0); return 1;
	case '}': civ3::direct_at<civ3::ui::main_screen_bracket_key>(c, depth, civ3::MainScreen(c, self.addr), 0, 1); return 1;
	case ']': civ3::direct_at<civ3::ui::main_screen_bracket_key>(c, depth, civ3::MainScreen(c, self.addr), 0, 0); return 1;
	}
	return 1;
}

// A civilization destroyed, as the screen's player hears of it. The texts'
// parameters: the dead one's noun, the killer's adjective (none for the
// barbarians), the screen player's title and the dead one's culture level.
// The killer's own screen shows CIV_DESTROYED_BY_PLAYER, whose first answer
// opens the foreign advisor; in a network game the game's popup shows
// CIV_DESTROYED_BY_PLAYER_NO_MODAL instead. Any other screen gets the
// screen's popup set to VERBOSE_ and a summary SUMMARY_ of
// CIV_DESTROYED_BY_CIV (by a killer it has met) or CIV_DESTROYED, whose click
// opens the advisor. A dead one that was in play gives the killer's palace
// its upgrade 0x8000000. The popup and the keys' texts are the original's
// locals, 0x26c0, 0x2700 and 0x2740 below the entry esp.
void main_screen_civ_destroyed(rc::Cpu& c, MainScreen self, int32_t dead, int32_t killer) {
	constexpr uint32_t depth = 0x2754;
	const Frame frame(c);
	const GamePopup popup = frame.local<GamePopup>(popup_at);
	const Bytes key(c, frame.local<char[64]>(0x2700).addr);
	const Bytes text(c, frame.local<char[64]>(0x2740).addr);
	const auto param = [&](uint32_t index, gaddr<const char> value) {
		direct_at<engine::text_param_string>(c, depth, index, value, -1, -1);
	};
	const auto player_of = [&](int32_t id) { return player(c, u32(id)); };
	// The text's parameters' two -1s go first, the names' calls below them.
	param(0, direct_at<players::civ_noun>(c, depth + 8, player_of(dead)).addr);
	if (killer > 0) param(1, direct_at<players::civ_adjective>(c, depth + 8, player_of(killer)).addr);
	const int32_t s = self.screen_player();
	const int32_t gov = player_of(s).government();
	const int32_t gender = direct_at<players::leader_gender>(c, depth + 8, player_of(s));
	param(2, direct_at<biq::government::leader_title>(c, depth + 8, leader_titles(c).addr, gov, gender).addr);
	const int32_t level = player_of(dead).culture().level();
	param(3, u32(level) * 64 + the_scenario(c).rules().culture_level_names().get());

	if (killer == self.screen_player()) {
		ui::construct_game_popup(c, depth, popup);
		if (static_cast<uint32_t>(civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) & 0xff) {
			const uint32_t form = civ3::direct_at<civ3::ui::get_popup_form>(c, depth).addr;
			civ3::direct_at<civ3::ui::popup_form_set_text>(c, depth, civ3::Popup(c, form), civ3::script_path(c).addr,
				::source_literals::str_civ_destroyed_by_player_no_modal.ptr().addr, static_cast<int32_t>(none), 0,
				0x4000, 0);
			civ3::direct_at<civ3::ui::popup_show>(c, depth, civ3::Popup(c, form), 0, 0);
		} else {
			Popup(c, popup.addr).set_script_text_at(c, depth, civ3::script_path(c).addr, ::source_literals::str_civ_destroyed_by_player.ptr().addr, none, 0, 0, 0);
			if (static_cast<uint32_t>(civ3::direct_at<civ3::ui::popup_show>(c, depth, civ3::Popup(c, popup.addr), 0, 0)) == 0) civ3::direct_at<civ3::ui::advisors_open>(c,
				depth, civ3::the_advisors(c), 3);
		}
		ui::destroy_game_popup(c, depth, popup);
	} else {
		const bool met = killer > 0 && (player_of(s).contact()[u32(killer)] & Player::has_contact);
		key.strcpy(met ? ::source_literals::str_civ_destroyed_by_civ.get() : ::source_literals::str_civ_destroyed.get());
		text.strcpy(::source_literals::str_verbose_prefix.get());
		text.strcat(key);
		self.game_popup().set_script_text_at(c, depth, script_path(c).addr, text.ptr<const char>(), -1, 0, 0, 0);
		text.strcpy(::source_literals::str_summary_prefix.get());
		text.strcat(key);
		direct_at<main_gui_show_notice>(c, depth, MainGui(c, self.main_gui().addr), text.ptr<const char>(),
		    code_of<&game::summary_open_foreign_advisor>());
	}
	if (player_of(dead).id() != 0)
		civ3::direct_at<civ3::palaces::earn_upgrade>(c, depth,
			the_palaces(c)[u32(killer)], 0x8000000);
}

namespace {

// The player popup's destructor as the original inlines it: the choices'
// list's members, its text's list whole and its other list's arena part, and
// both buttons' members.
constexpr GamePopupInlines player_inlines{Inline::once, Inline::whole, Inline::once, Inline::once, Inline::once};

} // namespace

namespace {

// The clean map popup's destructor as the original inlines it: the choices'
// list's members, both lists' arena parts and both buttons' members.
constexpr GamePopupInlines clean_map_inlines{Inline::once, Inline::once, Inline::once, Inline::once, Inline::once};
// Its check boxes in order, each with the clean map's bits it stands for
// (the first the three of 1 to 3 together).
constexpr uint32_t clean_map_boxes[] = {0xe, 0x10, 0x4000, 0x20, 0x80, 0x400, 0x800, 0x1000, 0x40, 0x8000, 0x200, 0x2000, 0x10000};
// The debug bit of the clean map's being on.
constexpr uint32_t clean_map_on = 1;

} // namespace

void main_screen_clean_map_popup(rc::Cpu& c, MainScreen self) {
	// A popup on the stack where the original has it (CLEAN_MAP_PREFS),
	// its boxes checked by the map's bits; what was chosen becomes the
	// map's bits and the game's, which the setup's file keeps. With the
	// clean map on, the map is drawn anew where they changed; else it is
	// turned on and the screen redrawn.
	constexpr uint32_t depth = 0x26d0, popup_at = 0x26c0;
	const uint32_t popup = civ3::Frame(c).local<civ3::GamePopup>(popup_at).addr;
	construct_game_popup(c, depth, GamePopup(c, popup));
	const uint32_t old = clean_map_bits(c).get();
	civ3::direct_at<civ3::ui::popup_form_set_text>(c, depth, civ3::Popup(c, popup), civ3::script_path(c).addr,
		::source_literals::str_clean_map_prefs.ptr().addr, static_cast<int32_t>(0xffffffff), 0, 0x41, 0);
	for (uint32_t k = 0; k < std::size(clean_map_boxes); ++k) {
		const uint32_t checked = direct_at<popup_checked>(c, depth, Popup(c, popup));
		const uint32_t bit = 1u << k;
		direct_at<popup_set_checked>(c, depth, Popup(c, popup), old & clean_map_boxes[k] ? checked | bit : checked & ~bit);
	}
	if (civ3::direct_at<civ3::ui::popup_show>(c, depth, civ3::Popup(c, popup), 0, 0) >= 0) {
		uint32_t bits = old;
		for (uint32_t k = 0; k < std::size(clean_map_boxes); ++k) {
			const uint32_t checked = direct_at<popup_checked>(c, depth, Popup(c, popup));
			bits = (checked >> k) & 1 ? bits | clean_map_boxes[k] : bits & ~clean_map_boxes[k];
		}
		clean_map_bits(c) = bits;
		clean_map(c) = bits;
		civ3::direct_at<civ3::prefs::write_setup>(c, depth);
		const Game game = the_game(c);
		const auto network = [&] {
			if (civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) game.debug_bits() = game.debug_bits() & ~0x0cu;
		};
		network();
		if (game.debug_bits() & clean_map_on) {
			if (bits != old) Animator(c, self.animator().addr).map_redraw() = 1;
		} else {
			clean_map_bits(c) = civ3::the_new_game(c).clean_map().get();
			network();
			game.debug_bits() = game.debug_bits() & clean_map_on ? game.debug_bits() & ~clean_map_on : game.debug_bits() | clean_map_on;
			Window(c, self.addr).refresh_at(c, depth);
		}
	}
	destruct_game_popup<clean_map_inlines>(c, depth, GamePopup(c, popup));
}

// The clean map turned on or off (Ctrl-M's, the game menu's): the map's
// bits the game's, the network game's debug bits 2 and 3 cleared, the debug
// bit of the clean map toggled, and the screen redrawn (its slot 0x124, a
// tail call), as the clean map's popup does where it was off.
void main_screen_toggle_clean_map(rc::Cpu& c, MainScreen self) {
	clean_map_bits(c) = civ3::the_new_game(c).clean_map().get();
	const Game game = the_game(c);
	if (civ3::direct_at<civ3::net::is_multiplayer>(c, 4)) game.debug_bits() = game.debug_bits() & ~0x0cu;
	game.debug_bits() = game.debug_bits() & clean_map_on ? game.debug_bits() & ~clean_map_on : game.debug_bits() | clean_map_on;
	Window(c, self.addr).refresh(c);
}

// The game menu's load: where the turn waits for its end, the Load dialog;
// where it loaded nothing, the start's preparation where one is pending,
// the map's zoom from the preferences, and the map to be drawn anew.
void main_screen_load_game(rc::Cpu& c, MainScreen self) {
	constexpr uint32_t depth = 4;
	if (!self.turn_waiting()) return;
	if (static_cast<uint32_t>(civ3::direct_at<civ3::save::load_game_dialog>(c, depth, 0))) return;
	if (start_pending(c).get()) civ3::direct_at<civ3::game::game_prepare_start>(c, depth);
	const auto zoom = static_cast<uint32_t>(civ3::direct_at<civ3::prefs::read_int>(c, depth,
		::civ3::source_literals::str_map_zoom.ptr().addr, 0, 0));
	the_scenario(c).map_zoomed() = zoom != 0 ? 1 : 0;
	Animator(c, self.animator().addr).map_redraw() = 1;
}

void main_screen_cities_popup(rc::Cpu& c, MainScreen self) {
	// A popup of the cities on tiles the screen's player has explored, by
	// name (a name list on the stack sorts them), another player's within
	// brackets and its owner after it, a capital's name within braces; or a
	// text that there are none. The city picked is centred on. The list and
	// the popup are where the original has them.
	constexpr uint32_t depth = 0x2718, after = 0x2708, list_at = 0x26fc, popup_at = 0x26c0;
	constexpr uint32_t no_cities = 0x7dc, title = 0x7d8;
	const NameList list = civ3::Frame(c).local<NameList>(list_at);
	const uint32_t popup = civ3::Frame(c).local<civ3::GamePopup>(popup_at).addr;
	list.vbtable() = CIV3_VTABLE(name_list_vbtable).addr;
	list.base_vtable() = CIV3_VTABLE(arena_object_vtable).addr;
	list.base_arena() = civ3::object_arena(c).get();
	civ3::object_arena(c).set(0);
	civ3::direct_at<civ3::ui::name_list_base_construct>(c, depth, civ3::NameList(c, list.addr), 0);
	list.vtable() = CIV3_VTABLE(name_list_vtable).addr;
	deref(c, gaddr<vptr>(list.vbtable().addr)).virtual_base<VptrField>(1).set(CIV3_VTABLE(name_list_vbase_vtable));
	construct_game_popup(c, depth, GamePopup(c, popup));
	civ3::direct_at<civ3::ui::popup_clear_choices>(c, depth, civ3::Popup(c, popup), 0x42, 0);
	const IdList cities = the_city_list(c);
	const auto label = [&](uint32_t at) {
		return civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
			civ3::StringPool(c, civ3::the_text_buffer(c).addr), text_labels(c)[at / sizeof(uint32_t)].get()).addr;
	};
	bool none = true;
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const City city(c, cities.object(id));
		if (!city) continue;
		const Tile t(c, civ3::direct_at<civ3::map::tile_at>(c, depth, city.x(), city.y()).addr);
		if (!(t.explored() & (1u << (player(c, u32(self.screen_player())).id() & 0x1f)))) continue;
		list.name().set(city.name().addr);
		list.unknown_20() = 0;
		list.tag() = 0;
		direct_at<name_list_add>(c, depth, list, id);
		none = false;
	}
	if (none) {
		civ3::direct_at<civ3::ui::popup_add_text>(c, depth, civ3::Popup(c, popup), label(no_cities), false);
	} else {
		civ3::direct_at<civ3::ui::name_list_sort>(c, depth, civ3::NameList(c, list.addr), 0);
		if (list.count() - 1 >= 0) {
			list.index() = 0;
			list.cursor() = list.first().get();
		}
		const auto at_cursor = [&] { return list.first() ? list.at_cursor().id().get() : 0; };
		const auto append = [&](uint32_t text) {
			Bytes(c, temp_str(c).addr).strcat(Bytes(c, text));
		};
		for (int32_t k = 0; k < list.count(); ++k) {
			const City city(c, cities.object(at_cursor()));
			civ3::temp_str(c).bytes()[0] = 0;
			const int32_t owner = city.owner();
			const bool others = owner != self.screen_player();
			const bool capital = city.id() == player(c, u32(owner)).capital();
			if (others) append(::source_literals::str_open_bracket.ptr().addr);
			if (capital) append(::source_literals::str_open_brace.ptr().addr);
			append(city.name().addr);
			if (capital) append(::source_literals::str_close_brace.ptr().addr);
			if (others) {
				append(::source_literals::str_bracket_paren.ptr().addr);
				append(civ3::direct_at<civ3::players::civ_formal_name>(c, depth,
					civ3::Player(c, player(c, u32(owner)).addr)).addr);
				append(::source_literals::str_paren_bracket.ptr().addr);
			}
			civ3::direct_at<civ3::ui::popup_add_choice>(c, depth, Popup(c, popup).choices(), civ3::temp_str(c).addr,
				at_cursor());
			civ3::direct_at<civ3::ui::name_list_next>(c, depth, civ3::NameList(c, list.addr));
		}
	}
	direct_at<popup_set_title>(c, depth, Popup(c, popup), label(title));
	const int32_t picked = civ3::direct_at<civ3::ui::popup_show>(c, depth,
		civ3::Popup(c, popup), 0, 0);
	if (picked >= 0)
		if (const City city{c, cities.object(picked)})
			civ3::direct_at<civ3::ui::main_screen_center_on>(c, after, civ3::MainScreen(c, self.addr), city.x(),
				city.y(), 0, 0, 0);
	destroy_game_popup(c, after, GamePopup(c, popup));
	list.vtable() = CIV3_VTABLE(name_list_vtable).addr;
	deref(c, gaddr<vptr>(list.vbtable().addr)).virtual_base<VptrField>(1).set(CIV3_VTABLE(name_list_vbase_vtable));
	civ3::direct_at<civ3::ui::name_list_clear>(c, after, civ3::NameList(c, list.addr));
	list.index() = 0;
	direct_at<name_list_virtual_base_destruct>(c, after, list.base_entry());
	civ3::object_arena(c).set(list.base_arena());
}

void main_screen_go_to_city_popup(rc::Cpu& c, MainScreen self, Unit u) {
	// The screen player's cities `u` can go to, in a popup (GOTO_CITY) by
	// name (a name list on the stack sorts them): a land unit's on its
	// landmass; a sea unit's beside a water landmass of those beside it, or
	// beside its own where it is on one but none beside it is; an air unit's
	// it can rebase to. The one picked is its go-to's end (an air unit
	// rebases there). The list, the popup and the landmasses found are where
	// the original has them; the original keeps 4 of those before the popup,
	// whose first bytes the rest take, and reads them back after it made it.
	constexpr uint32_t depth = 0x2738, inner = 0x2740, list_at = 0x270c, popup_at = 0x26c0, found_at = 0x26d0;
	constexpr uint32_t dx = 0x2718, dy = 0x271c;
	constexpr uint32_t sea_label = 0x7e8, air_label = 0x7e0, land_label = 0x7e4;
	const NameList list = civ3::Frame(c).local<NameList>(list_at);
	const Frame frame(c);
	const uint32_t popup = frame.local<GamePopup>(popup_at).addr;
	const Array<Field<int32_t>, 8> landmasses = frame.local<int32_t[8]>(found_at);
	const Local<int32_t> offset_x = frame.local<int32_t>(dx), offset_y = frame.local<int32_t>(dy);
	list.vbtable() = CIV3_VTABLE(name_list_vbtable).addr;
	list.base_vtable() = CIV3_VTABLE(arena_object_vtable).addr;
	list.base_arena() = civ3::object_arena(c).get();
	civ3::object_arena(c).set(0);
	civ3::direct_at<civ3::ui::name_list_base_construct>(c, depth, civ3::NameList(c, list.addr), 0);
	list.vtable() = CIV3_VTABLE(name_list_vtable).addr;
	const auto vbase = [&] { return deref(c, gaddr<vptr>(list.vbtable().addr)).virtual_base<VptrField>(1); };
	vbase().set(CIV3_VTABLE(name_list_vbase_vtable));
	if (!u) {
		direct_at<arena_list_destruct>(c, depth, gaddr<void>(list.base_vtable().addr));
		civ3::object_arena(c).set(list.base_arena());
		return;
	}
	const Map map = the_map(c);
	const auto tile = [&](int32_t x, int32_t y) {
		const uint32_t index = (u32(static_cast<int32_t>(map.width()) >> 1) * u32(y) + (static_cast<uint16_t>(x) >> 1)) & 0xffff;
		return Tile(c, civ3::direct_at<civ3::map::tile>(c, inner, the_map(c),
			static_cast<int32_t>(index)).addr);
	};
	const auto landmass = [&](const Tile& t) { return static_cast<int32_t>(static_cast<int16_t>(::civ3::Tile(c, t.addr).get_landmass_at(c, inner))); };
	const auto water = [&](const Tile& t) { return static_cast<uint8_t>(::civ3::Tile(c, t.addr).is_water_at(c, inner)) != 0; };
	const auto neighbor = [&](int32_t k, int32_t x, int32_t y, int32_t& nx, int32_t& ny) {
		civ3::direct_at<civ3::map::neighbor_offset>(c, inner, k, offset_x.ptr(), offset_y.ptr());
		nx = civ3::direct_at<civ3::map::wrap_x>(c, inner, the_map(c),
			x + offset_x.get());
		ny = civ3::direct_at<civ3::map::wrap_y>(c, inner, the_map(c),
			y + offset_y.get());
	};
	const auto found_at_index = [&](int32_t j) { return landmasses[u32(j)].get(); };
	const int32_t x = u.x(), y = u.y();
	const int32_t kind = civ3::the_scenario(c).unit_types()[u32(u.type())].unit_class();
	int32_t count = 0;
	// A sea unit off the land's waters: the water landmasses beside it.
	if (kind == biq::UnitType::sea && (map.largest_sea() == -1 || landmass(tile(x, y)) < map.largest_sea())) {
		for (int32_t k = 1; k < 9; ++k) {
			int32_t nx, ny;
			neighbor(k, x, y, nx, ny);
			if (!civ3::direct_at<civ3::map::in_bounds>(c, inner, the_map(c),
				nx, ny)) continue;
			if (!water(tile(nx, ny))) continue;
			bool fresh = true;
			for (int32_t j = 0; j < count; ++j)
				if (landmass(tile(nx, ny)) == found_at_index(j)) fresh = false;
			if (!fresh) continue;
			landmasses[u32(count)] = landmass(tile(nx, ny));
			++count;
		}
	}
	construct_game_popup(c, inner, GamePopup(c, popup));
	civ3::direct_at<civ3::ui::popup_form_set_text>(c, inner, civ3::Popup(c, popup), civ3::script_path(c).addr,
		::source_literals::str_goto_city.ptr().addr, static_cast<int32_t>(0xffffffff), 0, 0x40, 0);
	const IdList cities = the_city_list(c);
	const int32_t screen = self.screen_player();
	bool none = true;
	const auto add = [&](const City& city, int32_t id) {
		list.name().set(city.name().addr);
		list.unknown_20() = 0;
		list.tag() = 0;
		none = false;
		direct_at<name_list_add>(c, inner, list, id);
	};
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const City city(c, cities.object(id));
		if (!city || int32_t{city.owner()} != screen) continue;
		const int32_t cx = city.x(), cy = city.y();
		if (kind == biq::UnitType::land) {
			const Tile there = tile(cx, cy), here = tile(x, y);
			const int16_t theirs = static_cast<int16_t>(landmass(there));
			if (theirs == static_cast<int16_t>(landmass(here))) add(city, id);
		} else if (kind == biq::UnitType::sea) {
			bool open = true;
			for (int32_t k = 1; k < 9; ++k) {
				int32_t nx, ny;
				neighbor(k, cx, cy, nx, ny);
				if (nx < 0 || nx >= map.width() || ny < 0 || ny >= map.height() || !open) continue;
				if (!water(tile(nx, ny))) continue;
				if (count) {
					for (int32_t j = 0; j < count; ++j) {
						if (landmass(tile(nx, ny)) == found_at_index(j)) {
							add(city, id);
							open = false;
						}
					}
				} else {
					const Tile there = tile(nx, ny), here = tile(x, y);
					const int16_t theirs = static_cast<int16_t>(landmass(there));
					if (theirs == static_cast<int16_t>(landmass(here))) {
						add(city, id);
						open = false;
					}
				}
			}
		} else if (kind == biq::UnitType::air) {
			if (civ3::direct_at<civ3::units::check_rebase_target>(c, inner,
				civ3::Unit(c, u.addr), cx, cy)) add(city, id);
		}
	}
	const auto label = [&](uint32_t at) {
		return civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, inner,
			civ3::StringPool(c, civ3::the_text_buffer(c).addr), text_labels(c)[at / sizeof(uint32_t)].get()).addr;
	};
	if (none) {
		const uint32_t at = kind == biq::UnitType::sea ? sea_label : kind == biq::UnitType::air ? air_label : land_label;
		civ3::direct_at<civ3::ui::popup_add_text>(c, inner, civ3::Popup(c, popup), label(at), false);
	} else {
		civ3::direct_at<civ3::ui::name_list_sort>(c, inner, civ3::NameList(c, list.addr), 0);
		if (list.count() - 1 >= 0) {
			list.index() = 0;
			list.cursor() = list.first().get();
		}
		for (int32_t k = 0; k < list.count(); ++k) {
			uint32_t id = 0, text = 0;
			if (list.first()) {
				id = u32(list.at_cursor().id().get());
				text = list.current().name().get();
			}
			civ3::direct_at<civ3::ui::popup_add_choice>(c, inner, Popup(c, popup).choices(), text,
				static_cast<int32_t>(id));
			civ3::direct_at<civ3::ui::name_list_next>(c, inner, civ3::NameList(c, list.addr));
		}
	}
	const int32_t picked = civ3::direct_at<civ3::ui::popup_show>(c, inner,
		civ3::Popup(c, popup), 0, 0);
	if (const City city{c, cities.object(picked)}; city && !none) {
		const auto multiplayer = [&] { return static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c,
			inner)) != 0; };
		const int32_t cx = city.x(), cy = city.y();
		if (kind == biq::UnitType::air) {
			if (multiplayer())
				direct_at<net::send_air_action>(c, inner, the_mp_object(c), u.id(), cx, cy, 4);
			else
				civ3::direct_at<civ3::units::rebase>(c, inner, civ3::Unit(c, u.addr), cx, cy);
		} else if (multiplayer()) {
			direct_at<net::send_goto>(c, inner, the_mp_object(c), u, cx, cy);
		} else {
			civ3::direct_at<civ3::units::set_state>(c, inner, civ3::Unit(c, u.addr),
				static_cast<int32_t>(Unit::go_to));
			u.goto_x() = cx;
			u.goto_y() = cy;
		}
	}
	destruct_game_popup<clean_map_inlines>(c, inner, GamePopup(c, popup));
	// The list's destructor inlined whole: its own vtables and clear, then its
	// base's and clear again.
	list.vtable() = CIV3_VTABLE(name_list_vtable).addr;
	vbase().set(CIV3_VTABLE(name_list_vbase_vtable));
	civ3::direct_at<civ3::ui::name_list_clear>(c, inner, civ3::NameList(c, list.addr));
	list.index() = 0;
	list.vtable() = CIV3_VTABLE(name_list_base_vtable).addr;
	vbase().set(CIV3_VTABLE(name_list_base_vbase_vtable));
	civ3::direct_at<civ3::ui::name_list_clear>(c, inner, civ3::NameList(c, list.addr));
	civ3::object_arena(c).set(list.base_arena());
}

int32_t main_screen_choose_player(rc::Cpu& c, MainScreen, int32_t chosen, int32_t first) {
	// A popup on the stack where the original has it ("EDITORWHO"), of the
	// civilizations' nouns of the players in the game from `first` on,
	// `chosen` selected where it is one; gives the player picked, or -1.
	constexpr uint32_t depth = 0x26d0, popup_at = 0x26c0;
	const uint32_t popup = civ3::Frame(c).local<civ3::GamePopup>(popup_at).addr;
	construct_game_popup(c, depth, GamePopup(c, popup));
	popup_player_list(c) = 6;
	const auto set_text = class_method<int32_t(Popup, gaddr<const char>, gaddr<const char>, int32_t,
	                                           uint32_t, uint32_t, uint32_t)>(
	    c, CIV3_VTABLE(popup_vtable), Popup::text_slot);
	set_text.at(c, depth, Popup(c, popup), script_path(c).addr, ::source_literals::str_editor_who.ptr(), -1, 0, 0x40, 0);
	const Game game = the_game(c);
	for (int32_t p = first; p < static_cast<int32_t>(Player::count); ++p) {
		const Player who = player(c, u32(p));
		if (!(game.player_bits() & (1u << (who.id() & 0x1f)))) continue;
		const uint32_t noun = civ3::direct_at<civ3::players::civ_noun>(c, depth, civ3::Player(c, who.addr)).addr;
		civ3::direct_at<civ3::ui::popup_add_choice>(c, depth, Popup(c, popup).choices(), noun, p);
	}
	if (chosen >= 0) Popup(c, popup).preset() = chosen;
	const int32_t picked = civ3::direct_at<civ3::ui::popup_show>(c, depth,
		civ3::Popup(c, popup), 0, 0);
	popup_player_list(c) = 0;
	destruct_game_popup<player_inlines>(c, depth, GamePopup(c, popup));
	return picked;
}

// (0x0056b040) The screen player's password changed (Ctrl+P), in a
// hotseat or email game: where it has one, it is asked for first
// (MP_RETRIEVE_PASSWORD), and a cancel ends it, an answer that is neither
// its password nor the game's (MP_INVALID_PASSWORD) too; then the new one
// is asked for (MP_ENTER_PASSWORD), which a cancel clears. The prompts
// name the player by its custom formal name, else its civilization's
// name.
void player_change_password(rc::Cpu& c, Player self) {
	constexpr uint32_t depth = 0x14;
	const uint32_t popup = civ3::direct_at<civ3::ui::get_popup_form>(c, depth).addr;
	const Game game = the_game(c);
	if (!game.is_offline_mp() && !game.is_pbem()) return;
	const auto me = [&] { return player(c, static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get())); };
	const auto name = [&] {
		const Player p = me();
		if (p.custom_formal_name().bytes()[0].get()) return p.custom_formal_name().addr;
		return the_scenario(c).civilizations()[u32(p.race())].get_name_at(c, depth).addr;
	};
	const auto text = [&](uint32_t at) { return Bytes(c, at).str(); };
	if (text(self.password().addr) != ::civ3::source_literals::str_none.get()) {
		civ3::direct_at<civ3::engine::text_param_string>(c, depth, 1, name(), -1, -1);
		civ3::direct_at<civ3::ui::popup_form_set_text>(c, depth, civ3::Popup(c, popup), civ3::script_path(c).addr,
			::civ3::source_literals::str_mp_retrieve_password.ptr().addr, 0xe4,
			static_cast<int32_t>(::civ3::source_literals::str_none.ptr().addr), 0x44, 0);
		if (static_cast<uint32_t>(civ3::direct_at<civ3::ui::popup_show>(c, depth, civ3::Popup(c, popup), 0, 0))) return;
		if (text(entered_text(c).addr) != text(me().password().addr) &&
		    text(entered_text(c).addr) != text(game.password().addr)) {
			Popup(c, popup).set_script_text_at(c, depth, civ3::script_path(c).addr, ::civ3::source_literals::str_mp_invalid_password.ptr().addr, ~0u, 0, 0, 0);
			civ3::direct_at<civ3::ui::popup_show>(c, depth, civ3::Popup(c, popup), 0, 0);
			return;
		}
	}
	civ3::direct_at<civ3::engine::text_param_string>(c, depth, 1, name(), -1, -1);
	Popup(c, popup).set_script_text_at(c, depth, civ3::script_path(c).addr, ::civ3::source_literals::str_mp_enter_password.ptr().addr, 0xe4, ::civ3::source_literals::str_none.ptr().addr, 0x44, 0);
	const bool cancelled = static_cast<uint32_t>(civ3::direct_at<civ3::ui::popup_show>(c, depth, civ3::Popup(c, popup), 0, 0)) != 0;
	const Bytes destination(c, me().password().addr);
	if (cancelled) destination.strcpy(::civ3::source_literals::str_none.get());
	else destination.strcpy(Bytes(c, entered_text(c).addr));
}

} // namespace civ3::ui

CIV3_ADAPTER(main_screen_map_message, civ3::ui::main_screen_map_message);
CIV3_ADAPTER(main_screen_choose_player, civ3::ui::main_screen_choose_player);
CIV3_ADAPTER(main_screen_cities_popup, civ3::ui::main_screen_cities_popup);
CIV3_ADAPTER(main_screen_go_to_city_popup, civ3::ui::main_screen_go_to_city_popup);
CIV3_ADAPTER(main_screen_clean_map_popup, civ3::ui::main_screen_clean_map_popup);
CIV3_ADAPTER(main_screen_toggle_clean_map, civ3::ui::main_screen_toggle_clean_map);
CIV3_ADAPTER(main_screen_load_game, civ3::ui::main_screen_load_game);
CIV3_ADAPTER(main_screen_right_click_tile, civ3::ui::main_screen_right_click_tile);
CIV3_ADAPTER(main_screen_next_unit, civ3::ui::main_screen_next_unit);
CIV3_ADAPTER(main_screen_assemble_units, civ3::ui::main_screen_assemble_units);
CIV3_ADAPTER(main_screen_select_unit, civ3::ui::main_screen_select_unit);
CIV3_ADAPTER(main_screen_end_human_turn, civ3::ui::main_screen_end_human_turn);
CIV3_ADAPTER(main_screen_confirm_population_unit, civ3::ui::main_screen_confirm_population_unit);
CIV3_ADAPTER(main_screen_key_down, civ3::ui::main_screen_key_down);
CIV3_ADAPTER(main_screen_debug_key, civ3::ui::main_screen_debug_key);
CIV3_ADAPTER(main_screen_perform_action, civ3::ui::main_screen_perform_action);
CIV3_ADAPTER(main_screen_civ_destroyed, civ3::ui::main_screen_civ_destroyed);
CIV3_ADAPTER(main_screen_open_right_click_menu, civ3::ui::main_screen_open_right_click_menu);
CIV3_ADAPTER(open_tile_info, civ3::ui::open_tile_info);
CIV3_ADAPTER(player_change_password, civ3::ui::player_change_password);

// The deleting destructor (its vtable's only slot) of the main screen's
// member at 0x4d70, a class of that vtable and the current unit (0x4d74):
// its vtable put back and the unit cleared, as its destructor does
// (0x004ee550), then operator delete where bit 0 of the flags is set.
namespace civ3::ui {

CurrentUnitHolder current_unit_holder_delete(rc::Cpu& c, CurrentUnitHolder self, uint32_t flags) {
	self.vtable() = CIV3_VTABLE(current_unit_holder_vtable);
	self.current_unit() = 0;
	if (flags & 1) direct<crt::operator_delete>(c, self.addr);
	return self;
}

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::current_unit_holder_delete, current_unit_holder_delete);
CIV3_ADAPTER(current_unit_holder_delete, civ3::ui::current_unit_holder_delete);
