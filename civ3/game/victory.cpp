// The victory conditions and the end of the game
// (civ3/include/civ3/game/victory.h). The original copies strings as words and
// dwords.
//
// The check's frame is some 0x4fa0 bytes, of which only the popups, the
// date of the turn limit's warning and the election's candidates and votes
// stay in guest memory, where the original has them: their addresses go to
// the popups' methods and the AIs' votes. The calls go below them. The
// popups' destructors are the original's, inlined each in its own way:
// the tester sees their calls in order.
//
// The end of the game keeps on its frame the date its bonus is counted
// with, the victory screen and the Historical Ranking, which its screens
// run on, and the campaign's name; retirement its popup.

#include "platform/guest_rect.h"
#include "platform/timer.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/drawing.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/attitude.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/hall_of_fame.h"
#include "civ3/game/id_list.h"
#include "civ3/game/labels.h"
#include "civ3/game/map.h"
#include "civ3/game/paths.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/game/score.h"
#include "civ3/game/tile.h"
#include "civ3/game/victory.h"
#include "civ3/override.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/victory_status.h"

CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(list_part_prepare);
CIV3_HAND_WRITTEN(picker_field_refresh);
CIV3_HAND_WRITTEN(scroll_bar_reset);
CIV3_HAND_WRITTEN(form_reset);
CIV3_HAND_WRITTEN(is_multiplayer_host);
CIV3_HAND_WRITTEN(dataio_construct);
CIV3_HAND_WRITTEN(dataio_destruct);
CIV3_HAND_WRITTEN(count_bits);
CIV3_HAND_WRITTEN(get_popup_form);
CIV3_HAND_WRITTEN(game_wonder_built);
CIV3_RECOMPILED(mp_close);
CIV3_RECOMPILED(mp_un_election);
CIV3_RECOMPILED(mp_request_end);
CIV3_HAND_WRITTEN(spaceship_screen_update);
CIV3_HAND_WRITTEN(main_screen_victory_movie);
CIV3_HAND_WRITTEN(game_cleanup);
CIV3_HAND_WRITTEN(movie_player_construct);
CIV3_HAND_WRITTEN(movie_player_play);
CIV3_HAND_WRITTEN(movie_player_destruct);
CIV3_HAND_WRITTEN(min_install);
CIV3_HAND_WRITTEN(pump_messages_idle);
CIV3_HAND_WRITTEN(form_clear);
CIV3_HAND_WRITTEN(sound_wave_device_direct_sound);
CIV3_HAND_WRITTEN(player_leader_name);
CIV3_HAND_WRITTEN(date_construct);
CIV3_HAND_WRITTEN(date_format);
CIV3_HAND_WRITTEN(text_param_string);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(popup_show);
CIV3_HAND_WRITTEN(form_construct);
CIV3_HAND_WRITTEN(form_destruct);
CIV3_HAND_WRITTEN(popup_form_set_text);
CIV3_HAND_WRITTEN(popup_add_choice);
CIV3_HAND_WRITTEN(popup_add_text);
CIV3_HAND_WRITTEN(list_part_destruct);
CIV3_HAND_WRITTEN(text_field_form_destruct);
CIV3_HAND_WRITTEN(choice_grid_destruct);
CIV3_HAND_WRITTEN(check_box_form_part_destruct);
CIV3_HAND_WRITTEN(radio_list_reset);
CIV3_HAND_WRITTEN(list_box_destruct);
CIV3_HAND_WRITTEN(name_list_clear);
CIV3_HAND_WRITTEN(sprite_release);
CIV3_HAND_WRITTEN(rand);
CIV3_HAND_WRITTEN(close_popups);
CIV3_HAND_WRITTEN(timer_stop);
CIV3_HAND_WRITTEN(sound_play);
CIV3_HAND_WRITTEN(sound_fade_out);
CIV3_HAND_WRITTEN(date_units_at_turn);
CIV3_HAND_WRITTEN(text_param_int);
CIV3_HAND_WRITTEN(sprite_construct);
CIV3_RECOMPILED(victory_screen_show);
CIV3_RECOMPILED(replay_screen_show);
CIV3_HAND_WRITTEN(demographics_show);
CIV3_RECOMPILED(rank_view_show);
CIV3_HAND_WRITTEN(game_has_setup_kind);
CIV3_RECOMPILED(hall_of_fame_show);
CIV3_HAND_WRITTEN(campaign_record_all_won);
CIV3_HAND_WRITTEN(campaign_screen_show);
CIV3_HAND_WRITTEN(feedback_on);
CIV3_HAND_WRITTEN(feedback_play);
CIV3_HAND_WRITTEN(play_sound_effect);

namespace {

using civ3::City;
using civ3::Field;
using civ3::Game;
using civ3::IdList;
using civ3::Player;
using civ3::Tile;
using civ3::gaddr;
using civ3::method_at;
using civ3::virtual_at;
using rc::Cpu;
namespace globals = civ3::globals;

constexpr uint32_t none = 0xFFFFFFFFu;
constexpr uint32_t player_size = sizeof(Player::Layout);
constexpr int32_t player_count = int32_t{Player::count};

// Game::flags: the victories the game allows.
constexpr uint32_t allows_domination = 0x1, allows_space_race = 0x2, allows_diplomatic = 0x4, allows_conquest = 0x8,
                   allows_culture = 0x10, allows_wonders = 0x10000, point_games = 0x26000;
// The alliances of a scenario's GAME, 1 to 4 (0 for none).
constexpr int32_t alliance_count = 5;
// The terrain type of a lake, which counts as land.
constexpr int32_t lake = 0xb;
// Game::unknown_340: the culture of a city's victory, and the domination's
// percentages of the land and the population.
constexpr uint32_t city_culture_to_win = 1, domination_land = 3, domination_population = 4;
// The wonder flag of the United Nations, and the turns between its
// elections.
constexpr uint32_t united_nations_flag = 0x2000;
constexpr int32_t election_turns = 10;
// The warning of the turn limit comes this many turns before it.
constexpr int32_t warning_turns = 20;
// mp_object's: what the host is asked (as player_government.cpp's), the
// clock of a network game's time limit (ms, timeGetTime's) and its last
// reading, whether it is stopped, whether the network's vote of the United
// Nations is under way, and whether the network has agreed on the game's
// end (the network's own call sets it and calls the check).
constexpr uint32_t mp_pending = 0x2064, pending_un_vote = 0x200;
constexpr uint32_t mp_clock = 0x24, mp_clock_last = 0x2078, mp_clock_paused = 0x213d, mp_vote_pending = 0x213f,
                   mp_end_agreed = 0x216b;

// The check's frame: its depth, and the places below the entry esp of the
// United Nations' popup (the election's question, then the vote), the
// popup that asks whether to play on, the date of the turn limit's warning,
// and the election's candidates (a byte per player) and votes.
constexpr uint32_t check_depth = 0x4fa0;
constexpr uint32_t un_popup_at = 0x26c0, end_popup_at = 0x4d74, warning_date_at = 0x4ef4, candidates_at = 0x4f14,
                   votes_at = 0x4e74;
// The hotseat vote's: its depths before it knows that the person votes and
// after (where it has saved three more registers), and the places of the
// ballot's and results' popup, the popup that asks whether to play on,
// and the copies of the game's candidates and votes.
constexpr uint32_t hotseat_start_depth = 0x4e20, hotseat_depth = 0x4e2c;
constexpr uint32_t ballot_popup_at = 0x4d74, hotseat_end_popup_at = 0x26c0, hotseat_candidates_at = 0x4e14,
                   hotseat_votes_at = 0x4df4;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
// The domination's share, as the original's imul and division by 100.
int32_t percent_of(int32_t percent, int32_t total) { return static_cast<int32_t>(u32(percent) * u32(total)) / 100; }

int32_t screen_player(const Cpu& c) { return Field<int32_t>(c.mem, globals::screen_player); }
Player player_at(const Cpu& c, int32_t p) { return civ3::player(c, u32(p)); }
// Another player's field, at the players_ global of its field, where the
// original indexes by the player.
int32_t id_of(const Cpu& c, int32_t p) { return Field<int32_t>(c.mem, globals::players_id + u32(p) * player_size); }
bool in_game(const Cpu& c, int32_t id) { return (civ3::the_game(c).player_bits() & bit(id)) != 0; }
bool human(const Cpu& c, int32_t id) { return (civ3::the_game(c).human_players() & bit(id)) != 0; }
bool multiplayer(Cpu& c, uint32_t depth) { return static_cast<uint8_t>(civ3::call_at(c, depth, civ3_is_multiplayer)) != 0; }
uint8_t& mp_byte(const Cpu& c, uint32_t at) { return civ3::ptr<uint8_t>(c, globals::mp_object + at)[0]; }
int32_t count_bits(Cpu& c, uint32_t depth, uint32_t bits) {
	return static_cast<int32_t>(civ3::call_at(c, depth, civ3_count_bits, {bits}));
}
// Half of the players in the game but one, rounded toward zero (count_bits
// counts the barbarians).
int32_t majority(Cpu& c, uint32_t depth, uint32_t bits) { return minus(count_bits(c, depth, bits), 1) / 2; }

civ3::biq::GameSetup game_setup(const Cpu& c) { return {c.mem, globals::game_setup}; }
int32_t alliance_of_race(Cpu& c, uint32_t depth, int32_t race) {
	return civ3::direct_at<civ3::biq::game_setup::civ_alliance>(c, depth, game_setup(c), race);
}
int32_t alliance_of(Cpu& c, uint32_t depth, const Player& p) { return alliance_of_race(c, depth, p.race()); }
// A player whose victories go to its alliance.
bool allied(Cpu& c, uint32_t depth, bool alliances, const Player& p) {
	return alliances && in_game(c, p.id()) && alliance_of(c, depth, p) != 0;
}

// The alliances' sums of a kind and the player each would win for: the
// screen player where it is a member, else the first member.
struct AllianceSums {
	int32_t sum[alliance_count] = {};
	int32_t winner[alliance_count] = {};
	void add(const Cpu& c, int32_t a, int32_t p) {
		if (p == screen_player(c)) winner[a] = p;
		else if (winner[a] == 0) winner[a] = p;
	}
};

// A score added to an alliance's sum as the original's x87 does it,
// (float)score + sum truncated by _ftol.
int32_t add_score(Cpu& c, uint32_t depth, int32_t sum, const Player& p) {
	rc::fpush(c, rc::ldf32(c.mem, p.score().addr));
	rc::fpush(c, static_cast<double>(sum));
	rc::farith(c, 0, FST(1), '+', false);
	const int32_t r = static_cast<int32_t>(civ3::direct_at<civ3::crt::_ftol>(c, depth));
	rc::fpop(c);
	return r;
}
// Whether a value the original loads onto the x87 is above the best so far
// (fcom and its test of C0 and C3, which an unordered result sets); it
// stays on the stack for the caller to store or drop.
bool above(Cpu& c, double v, float best) {
	rc::fpush(c, v);
	rc::fcom(c, FST(0), static_cast<double>(best));
	return !(c.fpu.sw & 0x4100);
}
// The same where the original pops it at once (fcomp).
bool above_popped(Cpu& c, double v, float best) {
	const bool r = above(c, v, best);
	rc::fpop(c);
	return r;
}
// An alliance's sum stored as the best (fstp), or dropped.
void keep_best(Cpu& c, bool keep, float& best) {
	if (keep) best = static_cast<float>(FST(0));
	rc::fpop(c);
}

// The game's temporary string, appended to as the original inlines strcat.
void append(Cpu& c, uint32_t s) {
	uint32_t end = globals::temp_str;
	while (rc::rd8(c.mem, end)) ++end;
	uint8_t b;
	do {
		b = rc::rd8(c.mem, s++);
		rc::wr8(c.mem, end++, b);
	} while (b);
}
uint32_t label(Cpu& c, uint32_t depth, uint32_t offset) {
	return method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer,
	                 {Field<uint32_t>(c.mem, Field<uint32_t>(c.mem, globals::text_labels) + offset)});
}
uint32_t leader_name(Cpu& c, uint32_t depth, const Player& p) { return method_at(c, depth, civ3_player_leader_name, p.addr); }

// A popup on the stack, as the original constructs it.
void construct_popup(Cpu& c, uint32_t depth, uint32_t popup) {
	civ3::ui::construct_game_popup(c, depth, civ3::GamePopup(c, popup));
}
void set_text(Cpu& c, uint32_t depth, uint32_t popup, uint32_t key, uint32_t flags = 0) {
	virtual_at(c, depth, popup, civ3::Popup::text_slot, {globals::script_path, key, none, 0, flags, 0});
}
int32_t show(Cpu& c, uint32_t depth, uint32_t popup) {
	return static_cast<int32_t>(method_at(c, depth, civ3_popup_show, popup, {0, 0}));
}
// The popup's destructor where the original calls it.
void destroy_popup(Cpu& c, uint32_t depth, uint32_t popup) {
	civ3::ui::destroy_game_popup(c, depth, civ3::GamePopup(c, popup));
}

// The inlined destructors (ui::GamePopupInlines), of which the end
// popup's inlines its choices' list and lists in ways of its own.
using civ3::ui::Inline;

// A virtual base's vtable written where the object's table of virtual bases
// (at `vbptr`) places base k, at `extra` past it.
uint32_t vbase(const Cpu& c, uint32_t vbptr, uint32_t k) { return Field<uint32_t>(c.mem, Field<uint32_t>(c.mem, vbptr) + 4 * k); }
void set_vbase(const Cpu& c, uint32_t vbptr, uint32_t k, uint32_t extra, uint32_t value) {
	Field<uint32_t>(c.mem, vbptr + vbase(c, vbptr, k) + extra) = value;
}
// An object's deleting destructor, through its virtual base's vtable.
void delete_object(Cpu& c, uint32_t depth, uint32_t object) {
	virtual_at(c, depth, object + vbase(c, object, 1), 0, {1});
}
// A popup's list (name_list_clear, which the original calls or inlines):
// each node's object passed to the list's slot 1 and deleted, then the
// node; the list emptied where it had a head.
void clear_list(Cpu& c, uint32_t depth, uint32_t list, bool called) {
	if (called) {
		method_at(c, depth, civ3_name_list_clear, list);
		return;
	}
	uint32_t node = Field<uint32_t>(c.mem, list + 8);
	if (!node) return;
	for (int32_t i = 0; i < Field<int32_t>(c.mem, list + 0x10); ++i) {
		Field<uint32_t>(c.mem, list + 0xc) = Field<uint32_t>(c.mem, node + 0xc).get();
		const uint32_t object = Field<uint32_t>(c.mem, node + 8);
		virtual_at(c, depth, list, 4, {object});
		if (object) delete_object(c, depth, object);
		Field<uint32_t>(c.mem, Field<uint32_t>(c.mem, list + 8) + 8) = 0;
		if (const uint32_t head = Field<uint32_t>(c.mem, list + 8)) delete_object(c, depth, head);
		node = Field<uint32_t>(c.mem, list + 0xc);
		Field<uint32_t>(c.mem, list + 8) = node;
	}
	Field<uint32_t>(c.mem, list + 8) = 0;
	Field<uint32_t>(c.mem, list + 0x10) = 0;
}
// A step of a list's destructor: its class's vtables, then its nodes.
void list_step(Cpu& c, uint32_t depth, uint32_t list, uint32_t vtable, uint32_t vbase_vtable, bool called) {
	Field<uint32_t>(c.mem, list) = vtable;
	set_vbase(c, list + 4, 1, 0, vbase_vtable);
	clear_list(c, depth, list, called);
	Field<uint32_t>(c.mem, list + 0x14) = 0;
}
// The list's arena part at 0x28 hands the object arena back.
void restore_arena(Cpu& c, uint32_t arena) {
	Field<uint32_t>(c.mem, globals::object_arena) = Field<uint32_t>(c.mem, arena + 4).get();
	Field<uint32_t>(c.mem, arena) = globals::arena_object_vtable;
}
// A list's destructor inlined whole, its two steps' clears called or not.
void destruct_list(Cpu& c, uint32_t depth, uint32_t list, bool first_called, bool second_called) {
	list_step(c, depth, list, globals::name_list_vtable, globals::name_list_vbase_vtable, first_called);
	list_step(c, depth, list, globals::name_list_base_vtable, globals::name_list_base_vbase_vtable, second_called);
	restore_arena(c, list + 0x28);
}

// The United Nations' popup's destructor in the check: the member at 0x1468
// and the list at 0x13e8 called, the text's list's arena part inlined.
void destruct_un_popup(Cpu& c, uint32_t depth, uint32_t popup) {
	constexpr civ3::ui::GamePopupInlines inlines{Inline::none, Inline::once, Inline::none, Inline::none, Inline::none};
	civ3::ui::destruct_game_popup<inlines>(c, depth, civ3::GamePopup(c, popup));
}

// The end popup's in the check, all inlined: the member at 0x1468 (whose
// first call, which the linker folded with debug_trace, does nothing and is
// left out) with its virtual bases' vtables, and
// the two lists, whose clears the original calls in the first list's first
// step and the second's second where the person ends the game
// (`calls_clear`), else inlines.
void destruct_end_popup(Cpu& c, uint32_t depth, uint32_t popup, bool calls_clear) {
	const civ3::GamePopup p(c, popup);
	civ3::ui::destruct_game_popup_start(c, depth, p);
	const uint32_t member = popup + civ3::Popup::choices_at, vbptr = member + 4;
	Field<uint32_t>(c.mem, member) = globals::popup_choices_vtable;
	set_vbase(c, vbptr, 1, 0, globals::popup_choices_form_vtable);
	set_vbase(c, vbptr, 1, 0x274, globals::popup_choices_surface_vtable);
	set_vbase(c, vbptr, 2, 0, globals::popup_choices_part_vtable);
	set_vbase(c, vbptr, 1, u32(-4), vbase(c, vbptr, 1) - 0x208);
	set_vbase(c, vbptr, 2, u32(-4), vbase(c, vbptr, 2) - 0x780);
	method_at(c, depth, civ3_text_field_form_destruct, member + 0x208);
	method_at(c, depth, civ3_choice_grid_destruct, member + 0x180);
	method_at(c, depth, civ3_check_box_form_part_destruct, member + 0xa4);
	const uint32_t inner = member + 0x60;
	set_vbase(c, inner, 1, 0, globals::radio_list_form_vtable);
	set_vbase(c, inner, 1, 0x274, globals::radio_list_surface_vtable);
	set_vbase(c, inner, 2, 0, globals::radio_list_part_vtable);
	set_vbase(c, inner, 1, u32(-4), vbase(c, inner, 1) - 0x28);
	set_vbase(c, inner, 2, u32(-4), vbase(c, inner, 2) - 0x5a0);
	method_at(c, depth, civ3_radio_list_reset, inner);
	method_at(c, depth, civ3_list_box_destruct, member + 0x64);
	method_at(c, depth, civ3_list_part_destruct, member + 0x784);
	method_at(c, depth, civ3_form_destruct, member + 0x20c);
	destruct_list(c, depth, popup + civ3::Popup::texts_at, calls_clear, false);
	destruct_list(c, depth, popup + civ3::Popup::name_list_13e8_at, false, calls_clear);
	civ3::ui::destruct_game_popup_end<Inline::once, Inline::once>(c, depth, p);
}

// The hotseat vote's popups': its choices' members called, its text's list
// whole but its base's destructor called, the second list the same way
// (the ballot's) or its arena part's destructor called (`second_called`,
// the end popup's), and its buttons inlined.
void destruct_hotseat_popup(Cpu& c, uint32_t depth, uint32_t popup, bool second_called) {
	constexpr civ3::ui::GamePopupInlines ballot{Inline::once, Inline::whole, Inline::whole, Inline::once, Inline::once};
	constexpr civ3::ui::GamePopupInlines end{Inline::once, Inline::whole, Inline::once, Inline::once, Inline::once};
	if (second_called)
		civ3::ui::destruct_game_popup<end>(c, depth, civ3::GamePopup(c, popup));
	else
		civ3::ui::destruct_game_popup<ballot>(c, depth, civ3::GamePopup(c, popup));
}

// The end of the game's frame: its depth before it knows that it runs (a
// network game's end runs once) and after, where it has saved three more
// registers; the places below the entry esp of the date, the victory
// screen, the Historical Ranking and the campaign's name.
constexpr uint32_t end_start_depth = 0x1628, end_depth = 0x1634;
constexpr uint32_t end_date_at = 0x1614, victory_screen_at = 0x14a0, rank_view_at = 0xba4, campaign_name_at = 0x15a4;
// Retirement's: its depth and its popup's place.
constexpr uint32_t retire_depth = 0x26d0, retire_popup_at = 0x26c0;
// The main screen's turn timer, and its flag that retirement clears where
// the game goes on [what: not known].
constexpr uint32_t main_screen_turn_timer = 0x2e164, main_screen_2e198 = 0x2e198;
// The new-game setup's preferences: the credits' music plays at the end,
// and the menu's and the credits' fade out after it [guess: the music's
// settings].
constexpr uint32_t prefs_credits_music = 0x8, prefs_fade_music = 0x1;
// Game::debug_bits: the screen player's score is cleared at the end; and
// the two bits a network game clears first.
constexpr uint32_t debug_no_score = 0x4, debug_network_bits = 0xc;
// The map music's (a sound.dll playlist's) Stop.
constexpr uint32_t sound_stop_slot = 0x20;
// The screens' objects: the victory screen's and the Historical Ranking's
// part (its vtable at 0x274), and their members (sprite_construct's),
// arrays of them and the ranking's FLCs and FLC players.
constexpr uint32_t screen_part_vtable = 0x274, member_size = 0x2c, flc_size = 0x84, flc_player_size = 0x44;
constexpr uint32_t victory_screen_member = 0x6c0, victory_screen_members = 0x6ec, victory_screen_member_count = 8;
constexpr uint32_t victory_screen_singles[] = {0x84c, 0x878, 0x8a4, 0x8d0};
constexpr uint32_t rank_view_member = 0x574, rank_view_members_2 = 0x5a0, rank_view_members_14 = 0x5f8,
                   rank_view_flcs = 0x860, rank_view_flc_players = 0xa70;
// The win's label of each kind (labels::victories), and the defeat's
// (labels::humiliating_losses, labels::embarrassing_defeats); another
// kind takes the conquest's and the plain defeat.
constexpr int32_t victory_label[] = {0, 3, 4, 2, 1, 0, 3, 5, 6};
constexpr int32_t defeat_label[] = {1, 4, 5, 3, 2, 7, 0, 6, 8};
constexpr int32_t other_victory_label = 3, other_defeat_label = 0;
// The play time's milliseconds, and its minutes' and hours' parts.
constexpr int32_t ms_per_second = 1000, sixty = 60;
// The Hall of Fame's high scores and campaign record are the default
// rules' alone: game_has_setup_kind's kind of a scenario of its own.
constexpr uint32_t setup_own_rules = 2;
constexpr uint32_t fade_ms = 2000;

template <class T> Field<T> of_player(const Cpu& c, uint32_t first, int32_t p) { return {c.mem, first + u32(p) * player_size}; }

// The time units (years) from the start to a turn by the GAME's time scale,
// on the date (which it does not read).
int32_t units_at(Cpu& c, uint32_t depth, const civ3::Date& date, int32_t turn) {
	return static_cast<int32_t>(method_at(c, depth, civ3_date_units_at_turn, date.addr, {u32(turn)}));
}

// The winner's bonus: the time units from the turn to the turn limit times
// the difficulty + 1, added to its score as the original's fild and fadd of
// a copy of it.
void add_bonus(Cpu& c, uint32_t depth, const Game& game, const civ3::Date& date, int32_t winner) {
	Field<float> score = of_player<float>(c, globals::players_score, winner);
	const double before = rc::ldf32(c.mem, score.addr);
	const int32_t now = units_at(c, depth, date, game.turn());
	const int32_t limit = units_at(c, depth, date, game.turn_limit());
	rc::fpush(c, static_cast<double>(static_cast<int32_t>(u32(minus(limit, now)) * u32(plus(game.difficulty(), 1)))));
	rc::farith(c, 0, static_cast<double>(static_cast<float>(before)), '+', false);
	score = static_cast<float>(FST(0));
	rc::fpop(c);
}

// The time taken, outside network and hotseat games and saves before the
// GAME record's version 5: the key's suffix, the play time brought up to
// now (GetTickCount since the last load or save) and its hours, minutes
// and seconds.
void time_taken(Cpu& c, uint32_t depth, const Game& game) {
	if (multiplayer(c, depth) || game.is_offline_mp() || Field<int32_t>(c.mem, globals::save_minor) < 5) return;
	append(c, globals::str_time_taken_suffix);
	const uint32_t now = civ3::platform_at<platform::timer::ticks>(c, depth);
	const uint32_t last = game.ticks_at_save();
	game.play_time() += now > last ? now - last : now - last - 1;
	game.ticks_at_save() = civ3::platform_at<platform::timer::ticks>(c, depth);
	const int32_t seconds = static_cast<int32_t>(game.play_time().get()) / ms_per_second;
	civ3::call_at(c, depth, civ3_text_param_int, {0, u32(seconds / sixty / sixty)});
	civ3::call_at(c, depth, civ3_text_param_int, {1, u32(seconds / sixty % sixty)});
	civ3::call_at(c, depth, civ3_text_param_int, {2, u32(seconds % sixty)});
}

// The popup of the end: the screen player's victory (but by retirement),
// with its kind and the winner's leader, at the turn limit a key of its
// own; else its defeat, humiliating or embarrassing by a random draw. A
// winner but by the turn limit and retirement gains its bonus.
void show_end_popup(Cpu& c, uint32_t depth, const Game& game, const civ3::Date& date, uint32_t form, int32_t kind,
                    int32_t winner) {
	const bool won = winner == screen_player(c) && kind != Game::end_retirement;
	if (kind != Game::end_retirement && kind != Game::end_score) add_bonus(c, depth, game, date, winner);
	const bool known = u32(kind) < std::size(victory_label);
	rc::wr8(c.mem, globals::temp_str, 0);
	if (won) {
		append(c, globals::str_end_game_win);
		if (kind == Game::end_score) append(c, globals::str_turn_limit_suffix);
		const int32_t k = known ? victory_label[kind] : other_victory_label;
		civ3::call_at(c, depth, civ3_text_param_string, {0, label(c, depth, civ3::labels::victories + 4 * u32(k)), none, none});
		civ3::call_at(c, depth, civ3_text_param_string, {1, leader_name(c, depth, player_at(c, winner)), none, none});
	} else {
		append(c, globals::str_end_game_loss);
		const int32_t k = known ? defeat_label[kind] : other_defeat_label;
		const bool humiliating = static_cast<int32_t>(civ3::call_at(c, depth, civ3_rand)) % 2 != 0;
		const uint32_t first = humiliating ? civ3::labels::humiliating_losses : civ3::labels::embarrassing_defeats;
		civ3::call_at(c, depth, civ3_text_param_string, {0, label(c, depth, first + 4 * u32(k)), none, none});
	}
	time_taken(c, depth, game);
	virtual_at(c, depth, form, civ3::Popup::text_slot, {globals::script_path, globals::temp_str, none, 0, 0, 0});
	show(c, depth, form);
}

// The members of the screens' objects: one constructed, an array of them
// (each a copy's, by the iterator), and their destructors.
void construct_member(Cpu& c, uint32_t depth, uint32_t at) { method_at(c, depth, civ3_sprite_construct, at); }
void destruct_member(Cpu& c, uint32_t depth, uint32_t at) {
	Field<uint32_t>(c.mem, at) = globals::sprite_vtable;
	method_at(c, depth, civ3_sprite_release, at);
}
void construct_array(Cpu& c, uint32_t depth, uint32_t at, uint32_t size, uint32_t count, uint32_t ctor, uint32_t dtor) {
	civ3::direct_at<civ3::crt::eh_vector_constructor_iterator>(c, depth, gaddr<void>(at), size, static_cast<int32_t>(count),
	                                                          ctor, dtor);
}
void destruct_array(Cpu& c, uint32_t depth, uint32_t at, uint32_t size, uint32_t count, uint32_t dtor) {
	civ3::direct_at<civ3::crt::eh_vector_destructor_iterator>(c, depth, gaddr<void>(at), size, static_cast<int32_t>(count),
	                                                         dtor);
}
void construct_members(Cpu& c, uint32_t depth, uint32_t at, uint32_t count) {
	construct_array(c, depth, at, member_size, count, civ3::entries::sprite_construct,
	                civ3::entries::sprite_destruct);
}
void destruct_members(Cpu& c, uint32_t depth, uint32_t at, uint32_t count) {
	destruct_array(c, depth, at, member_size, count, civ3::entries::sprite_destruct);
}

// The victory screen's destructor (0x004f1990), which the end inlines: its
// members in reverse, then its form.
void destruct_victory_screen(Cpu& c, uint32_t depth, uint32_t screen) {
	for (auto at = std::rbegin(victory_screen_singles); at != std::rend(victory_screen_singles); ++at)
		destruct_member(c, depth, screen + *at);
	destruct_members(c, depth, screen + victory_screen_members, victory_screen_member_count);
	destruct_member(c, depth, screen + victory_screen_member);
	method_at(c, depth, civ3_form_destruct, screen);
}

// The Historical Ranking (art\RankView), constructed on the frame, run and
// destroyed.
void show_rank_view(Cpu& c, uint32_t depth) {
	const uint32_t view = c.esp - rank_view_at;
	method_at(c, depth, civ3_form_construct, view);
	construct_member(c, depth, view + rank_view_member);
	construct_members(c, depth, view + rank_view_members_2, 2);
	construct_members(c, depth, view + rank_view_members_14, 14);
	construct_array(c, depth, view + rank_view_flcs, flc_size, 4, civ3::entries::flc_construct, civ3::entries::flc_destruct);
	construct_array(c, depth, view + rank_view_flc_players, flc_player_size, 4, civ3::entries::flc_player_construct,
	                civ3::entries::flc_player_destruct);
	Field<uint32_t>(c.mem, view) = globals::rank_view_vtable;
	Field<uint32_t>(c.mem, view + screen_part_vtable) = globals::rank_view_part_vtable;
	method_at(c, depth, civ3_rank_view_show, view);
	destruct_array(c, depth, view + rank_view_flc_players, flc_player_size, 4, civ3::entries::flc_player_destruct);
	destruct_array(c, depth, view + rank_view_flcs, flc_size, 4, civ3::entries::flc_destruct);
	destruct_members(c, depth, view + rank_view_members_14, 14);
	destruct_members(c, depth, view + rank_view_members_2, 2);
	destruct_member(c, depth, view + rank_view_member);
	method_at(c, depth, civ3_form_destruct, view);
}

// A campaign's win, where the screen player won but by retirement and the
// GAME has unknown_1b94: the scenario's file name without its folder and
// extension, and its score (its victory points in a game of them), added to
// the campaigns' record; where the record took it, the Campaigns screen,
// after the victory movie once every campaign is won.
void add_campaign_win(Cpu& c, uint32_t depth, const Game& game) {
	const int32_t screen = screen_player(c);
	if (screen != game.winner() || game.end_kind() == Game::end_retirement) return;
	const int32_t campaign = Field<int32_t>(c.mem, globals::game_setup_unknown_1b94);
	if (!campaign) return;
	const uint32_t name = c.esp - campaign_name_at;
	// The scenario's path always has a backslash: the folder it is in.
	uint32_t from = civ3::addr(c, std::strrchr(civ3::ptr(c, globals::scenario_file), '\\')) + 1;
	for (uint32_t to = name;; ++from, ++to) {
		const uint8_t b = rc::rd8(c.mem, from);
		rc::wr8(c.mem, to, b);
		if (!b) break;
	}
	if (char* dot = std::strrchr(civ3::ptr(c, name), '.')) *dot = 0;
	int32_t score;
	if (game.flags() & point_games) {
		score = of_player<int32_t>(c, globals::players_victory_points, screen);
	} else {
		rc::fpush(c, rc::ldf32(c.mem, globals::players_score + u32(screen) * player_size));
		score = static_cast<int32_t>(civ3::direct_at<civ3::crt::_ftol>(c, depth));
	}
	const int32_t race = of_player<int32_t>(c, globals::players_race, screen);
	const civ3::CampaignRecord record{c.mem, globals::campaign_record};
	if (!civ3::direct_at<civ3::hall_of_fame::record_add>(c, depth, record, campaign, gaddr<const char>(name), race, score,
	                                                     int32_t{of_player<int32_t>(c, globals::players_difficulty, screen)},
	                                                     int32_t{game.end_kind()}, race))
		return;
	if (static_cast<uint8_t>(method_at(c, depth, civ3_campaign_record_all_won, record.addr)))
		method_at(c, depth, civ3_main_screen_victory_movie, globals::main_screen, {0});
	method_at(c, depth, civ3_campaign_screen_show, globals::campaign_screen, {0});
}

// What follows the popup: the screen player's score cleared in debug mode
// (the GAME's, or Game::debug_bits'); the victory screen on the frame, the
// replay, the demographics, the victory status and, unless the GAME's
// unknown_1a72, the Historical Ranking; the high scores and the Hall of
// Fame for the default rules; a campaign's win; the music faded out; the
// victory screen destroyed.
void show_end_screens(Cpu& c, uint32_t depth, const Game& game, int32_t kind, int32_t winner) {
	bool clear = Field<int32_t>(c.mem, globals::game_setup_debug_mode) != 0;
	if (!clear) {
		if (multiplayer(c, depth)) game.debug_bits() &= ~debug_network_bits;
		clear = (game.debug_bits() & debug_no_score) != 0;
	}
	if (clear) of_player<int32_t>(c, globals::players_score, screen_player(c)) = 0;

	const uint32_t screen = c.esp - victory_screen_at;
	method_at(c, depth, civ3_form_construct, screen);
	construct_member(c, depth, screen + victory_screen_member);
	construct_members(c, depth, screen + victory_screen_members, victory_screen_member_count);
	for (const uint32_t at : victory_screen_singles) construct_member(c, depth, screen + at);
	Field<uint32_t>(c.mem, screen) = globals::victory_screen_vtable;
	Field<uint32_t>(c.mem, screen + screen_part_vtable) = globals::victory_screen_part_vtable;
	method_at(c, depth, civ3_victory_screen_show, screen, {u32(kind), u32(winner)});
	method_at(c, depth, civ3_replay_screen_show, globals::replay_screen);
	method_at(c, depth, civ3_demographics_show, globals::demographics);
	civ3::direct_at<civ3::ui::victory_status_show>(c, depth, civ3::VictoryStatus(c, globals::victory_status));
	if (!rc::rd8(c.mem, globals::game_setup_unknown_1a72)) show_rank_view(c, depth);

	if (!static_cast<uint8_t>(method_at(c, depth, civ3_game_has_setup_kind, globals::game, {setup_own_rules}))) {
		const bool won = game.winner() == screen_player(c) && game.end_kind() != Game::end_retirement;
		const civ3::HallOfFame hall{c.mem, globals::hall_of_fame};
		civ3::direct_at<civ3::hall_of_fame::scores_write>(c, depth, hall, int32_t{game.end_kind()}, int32_t{won});
		method_at(c, depth, civ3_hall_of_fame_show, hall.addr);
	}
	add_campaign_win(c, depth, game);
	if (civ3::the_new_game(c).preferences() & prefs_fade_music) {
		method_at(c, depth, civ3_sound_fade_out, globals::menu_music, {fade_ms});
		method_at(c, depth, civ3_sound_fade_out, globals::credits_music, {fade_ms});
	}

	destruct_victory_screen(c, depth, screen);
}

// The map's music stopped, through its playlist's vtable, where it has one.
void stop_map_music(Cpu& c, uint32_t depth) {
	if (const uint32_t music = Field<uint32_t>(c.mem, globals::map_music)) virtual_at(c, depth, music, sound_stop_slot);
}

// The popup that asks whether to play on, of the check and the hotseat
// vote: the person's 0 ends the game (back to the menu).
bool ask_game_over(Cpu& c, uint32_t depth, uint32_t popup) {
	construct_popup(c, depth, popup);
	set_text(c, depth, popup, globals::str_game_over_man);
	const bool over = show(c, depth, popup) == 0;
	if (over) {
		Field<uint8_t>(c.mem, globals::back_to_menu) = 1;
		Field<int32_t>(c.mem, globals::quit_game) = 1;
	}
	return over;
}

// The election's results on the popup, a line per player in the game: its
// leader and its vote, then the popup shown.
void show_results(Cpu& c, uint32_t depth, uint32_t popup, uint32_t votes) {
	set_text(c, depth, popup, globals::str_diplo_victory_vote_results);
	for (int32_t p = 1; p < player_count; ++p) {
		const Player pl = player_at(c, p);
		if (!in_game(c, pl.id())) continue;
		rc::wr8(c.mem, globals::temp_str, 0);
		append(c, globals::str_caret);
		append(c, leader_name(c, depth, pl));
		append(c, globals::str_space);
		const int32_t choice = Field<int32_t>(c.mem, votes + 4 * u32(p));
		if (choice == 0) {
			append(c, label(c, depth, civ3::labels::abstains));
		} else {
			append(c, label(c, depth, civ3::labels::votes_for));
			append(c, globals::str_space);
			append(c, leader_name(c, depth, player_at(c, choice)));
		}
		append(c, globals::str_period_spaces);
		method_at(c, depth, civ3_popup_add_text, popup, {globals::temp_str, 0});
	}
	show(c, depth, popup);
}
// The winner of the election: the first candidate with more votes than
// half of the players in the game but one.
void count_votes(Cpu& c, uint32_t depth, uint32_t candidates, uint32_t votes) {
	const Game game = civ3::the_game(c);
	for (int32_t p = 1; p < player_count; ++p) {
		if (!in_game(c, player_at(c, p).id()) || !rc::rd8(c.mem, candidates + u32(p))) continue;
		int32_t n = 0;
		for (int32_t q = 1; q < player_count; ++q)
			if (in_game(c, player_at(c, q).id()) && Field<int32_t>(c.mem, votes + 4 * u32(q)) == p) ++n;
		if (n > majority(c, depth, game.player_bits())) {
			game.end_kind() = Game::end_diplomatic;
			game.winner() = p;
			return;
		}
	}
}
// The popup's text that no one won, with a network game's flag.
void tell_no_winner(Cpu& c, uint32_t depth, uint32_t popup) {
	set_text(c, depth, popup, globals::str_no_diplo_victory, multiplayer(c, depth) ? civ3::Popup::not_now : 0u);
	show(c, depth, popup);
}
// A person's ballot: abstain or a candidate, by the leaders' names.
void add_ballot(Cpu& c, uint32_t depth, uint32_t popup, uint32_t candidates) {
	method_at(c, depth, civ3_popup_add_choice, civ3::Popup(c, popup).choices().addr, {label(c, depth, civ3::labels::abstain), 0});
	for (int32_t q = 1; q < player_count; ++q) {
		const Player pl = player_at(c, q);
		if (in_game(c, pl.id()) && rc::rd8(c.mem, candidates + u32(q)))
			method_at(c, depth, civ3_popup_add_choice, civ3::Popup(c, popup).choices().addr, {leader_name(c, depth, pl), u32(q)});
	}
}

// The kinds of victory of the check, each while none is set (but the
// per-player passes of victory points and culture, which follow their
// alliances' even where those set one). `land` and `people` are the land
// tiles (and lakes) and the cities' citizens by owner.
struct Check {
	Cpu& c;
	Game game;
	bool alliances;
	const int32_t* land;
	const int32_t* people;
	int32_t total_land, total_people;
	// The game's popup (get_popup_form), the turn limit's warning's.
	uint32_t form;
	static constexpr uint32_t depth = check_depth;

	bool open() const { return game.end_kind() == Game::end_none; }
	void end(int32_t kind, int32_t winner) const {
		game.end_kind() = kind;
		game.winner() = winner;
	}
	int32_t alliance(const Player& p) const { return alliance_of(c, depth, p); }

	void victory_points() const {
		const int32_t limit = game.victory_point_limit();
		if (alliances) {
			AllianceSums s;
			for (int32_t p = 1; p < player_count; ++p) {
				const Player pl = player_at(c, p);
				if (!in_game(c, pl.id())) continue;
				const int32_t a = alliance(pl);
				if (!a) continue;
				s.sum[a] = plus(s.sum[a], pl.victory_points()[0]);
				s.add(c, a, p);
			}
			for (int32_t a = 1; a < alliance_count; ++a) {
				if (s.sum[a] >= limit) {
					end(Game::end_victory_points, s.winner[a]);
					break;
				}
			}
		}
		for (int32_t p = 0; p < player_count; ++p) {
			const Player pl = player_at(c, p);
			if (allied(c, depth, alliances, pl)) continue;
			if (pl.victory_points()[0] >= limit) {
				end(Game::end_victory_points, p);
				return;
			}
		}
	}

	// One player left, with the barbarians; or one alliance, won for the
	// screen player where it is in the game, else its last member.
	void conquest() const {
		const uint32_t bits = game.player_bits();
		if (minus(count_bits(c, depth, bits), 1) == 1) {
			for (int32_t p = 1; p < player_count; ++p) {
				if (in_game(c, player_at(c, p).id())) {
					end(Game::end_conquest, p);
					return;
				}
			}
			return;
		}
		if (!civ3::direct_at<civ3::biq::game_setup::has_alliances>(c, depth, game_setup(c))) return;
		int32_t only = -1, last = 0;
		for (int32_t p = 1; p < player_count; ++p) {
			const Player pl = player_at(c, p);
			if (!in_game(c, pl.id())) continue;
			const int32_t a = alliance(pl);
			last = p;
			if (a == 0) return;
			if (only == -1) only = a;
			else if (a != only) return;
		}
		if (only <= 0) return;
		const int32_t screen = screen_player(c);
		end(Game::end_conquest, in_game(c, id_of(c, screen)) ? screen : last);
	}

	void space_race() const {
		const int32_t parts = Field<int32_t>(c.mem, globals::scenario_spaceship_part_count);
		if (parts <= 0) return;
		for (int32_t p = 1; p < player_count; ++p) {
			const Player pl = player_at(c, p);
			if (!in_game(c, pl.id())) continue;
			const civ3::Ptr<civ3::Field<int32_t>> needed = civ3::the_scenario(c).rules().spaceship_parts();
			int32_t j = 0;
			for (; j < parts; ++j) {
				const int32_t have = pl.spaceship_parts()[u32(j)];
				if (have < needed[u32(j)]) break;
			}
			if (j == parts) {
				end(Game::end_space_race, p);
				return;
			}
		}
	}

	// Every great wonder built: the highest score, or victory points, of a
	// player or an alliance.
	void wonders() const {
		uint8_t all = 1;
		for (int32_t b = 0; b < Field<int32_t>(c.mem, globals::scenario_building_count); ++b) {
			const civ3::biq::Building building = civ3::Ptr<civ3::biq::Building>(c.mem, globals::scenario_buildings)[u32(b)];
			if (building.characteristics() & civ3::biq::Building::wonder)
				all &= static_cast<uint8_t>(method_at(c, depth, civ3_game_wonder_built, globals::game, {u32(b)}));
		}
		if (!all) return;
		int32_t winner = 0;
		float best = 0.0f;
		const auto points = [&] { return (game.flags() & point_games) != 0; };
		if (alliances) {
			AllianceSums s;
			for (int32_t p = 1; p < player_count; ++p) {
				const Player pl = player_at(c, p);
				if (!in_game(c, pl.id())) continue;
				const int32_t a = alliance(pl);
				if (!a) continue;
				s.sum[a] = points() ? plus(s.sum[a], pl.victory_points()[0]) : add_score(c, depth, s.sum[a], pl);
				s.add(c, a, p);
			}
			for (int32_t a = 1; a < alliance_count; ++a) {
				const bool more = above(c, s.sum[a], best);
				keep_best(c, more, best);
				if (more) winner = s.winner[a];
			}
		}
		for (int32_t p = 1; p < player_count; ++p) {
			const Player pl = player_at(c, p);
			if (allied(c, depth, alliances, pl) || !in_game(c, pl.id())) continue;
			if (points()) {
				const int32_t vp = pl.victory_points()[0];
				if (!above_popped(c, vp, best)) continue;
				rc::fpush(c, vp);
				keep_best(c, true, best);
			} else {
				if (!above_popped(c, rc::ldf32(c.mem, pl.score().addr), best)) continue;
				best = pl.score();
			}
			winner = p;
		}
		end(Game::end_wonders, winner);
	}

	// Land and population above the shares of all of them.
	void domination() const {
		const auto land_limit = [&] { return percent_of(game.unknown_340()[domination_land], total_land); };
		const auto people_limit = [&] { return percent_of(game.unknown_340()[domination_population], total_people); };
		if (alliances) {
			AllianceSums lands, peoples;
			for (int32_t p = 1; p < player_count; ++p) {
				const Player pl = player_at(c, p);
				if (!in_game(c, pl.id())) continue;
				const int32_t a = alliance(pl);
				if (!a) continue;
				lands.sum[a] = plus(lands.sum[a], land[p]);
				peoples.sum[a] = plus(peoples.sum[a], people[p]);
				lands.add(c, a, p);
			}
			for (int32_t a = 1; a < alliance_count; ++a) {
				if (lands.sum[a] <= land_limit() || peoples.sum[a] <= people_limit()) continue;
				const int32_t screen = screen_player(c);
				const int32_t race = Field<int32_t>(c.mem, globals::players_race + u32(screen) * player_size);
				if (alliance_of_race(c, depth, race) == a) lands.winner[a] = screen_player(c);
				end(Game::end_domination, lands.winner[a]);
				break;
			}
		}
		if (!open()) return;
		for (int32_t p = 1; p < player_count; ++p) {
			const Player pl = player_at(c, p);
			if (allied(c, depth, alliances, pl) || !in_game(c, pl.id())) continue;
			if (land[p] > land_limit() && people[p] > people_limit()) {
				end(Game::end_domination, p);
				return;
			}
		}
	}

	// A city's culture, or a civilization's (an alliance's) at what the
	// map's size asks and above twice every other's.
	void culture() const {
		const int32_t needed = game.unknown_340()[city_culture_to_win];
		const IdList cities = civ3::the_city_list(c);
		for (int32_t id = 0; id <= cities.last(); ++id) {
			const City city{c.mem, cities.object(id)};
			if (city && city.culture()[city.owner()] >= needed) {
				end(Game::end_culture, city.owner());
				break;
			}
		}
		if (!open()) return;
		const auto to_win = [&] { return civ3::direct_at<civ3::score::culture_to_win>(c, depth, civ3::the_game(c)); };
		if (alliances) {
			AllianceSums s;
			for (int32_t p = 1; p < player_count; ++p) {
				const Player pl = player_at(c, p);
				if (!in_game(c, pl.id())) continue;
				const int32_t a = alliance(pl);
				if (!a) continue;
				s.sum[a] = plus(s.sum[a], pl.culture().total());
				s.add(c, a, p);
			}
			for (int32_t a = 1; a < alliance_count; ++a) {
				const int32_t mine = s.sum[a];
				if (mine < to_win()) continue;
				bool twice = true;
				for (int32_t b = 1; b < alliance_count; ++b)
					if (b != a && s.sum[b] > mine / 2) twice = false;
				if (twice) {
					end(Game::end_culture, s.winner[a]);
					break;
				}
			}
		}
		for (int32_t p = 1; p < player_count; ++p) {
			const Player pl = player_at(c, p);
			if (!in_game(c, pl.id()) || allied(c, depth, alliances, pl)) continue;
			const int32_t mine = pl.culture().total();
			if (mine < to_win()) continue;
			bool twice = true;
			for (int32_t q = 1; q < player_count; ++q) {
				const Player other = player_at(c, q);
				if (in_game(c, other.id()) && q != p && other.culture().total() > mine / 2) twice = false;
			}
			if (twice) {
				end(Game::end_culture, p);
				return;
			}
		}
	}

	// The United Nations: every 10 turns its owner (the last player with
	// the wonder) calls an election, which an AI accepts or not and a person
	// on the screen is asked; the candidates are the players with the
	// wonder or a quarter of the land or of the population, with the most
	// populous other where there is one alone; each player votes, a person
	// on a popup, and the results are shown.
	void united_nations() const {
		const uint32_t candidates = c.esp - candidates_at, votes = c.esp - votes_at, popup = c.esp - un_popup_at;
		for (uint32_t k = 0; k < Player::count; ++k) {
			Field<int32_t>(c.mem, votes + 4 * k) = 0;
			rc::wr8(c.mem, candidates + k, 0);
		}
		int32_t owner = -1, count = 0;
		for (int32_t p = 1; p < player_count; ++p) {
			const Player pl = player_at(c, p);
			if (!in_game(c, pl.id())) continue;
			if (civ3::direct_at<civ3::players::count_wonders_with_flag>(c, depth, pl, united_nations_flag, City{c.mem, 0})) {
				owner = p;
			} else if (land[p] <= total_land / 4 && people[p] <= total_people / 4) {
				continue;
			}
			rc::wr8(c.mem, candidates + u32(p), 1);
			++count;
			game.un_candidates()[u32(p)] = 1;
		}
		if (owner == -1) return;
		if (game.un_countdown() > 0) {
			if (multiplayer(c, depth)) {
				Field<int32_t> last(c.mem, globals::un_last_turn);
				if (last.get() == game.turn()) return;
				last = game.turn();
			}
			game.un_countdown() -= 1;
			return;
		}
		game.un_countdown() = election_turns;
		bool accepted;
		if (human(c, id_of(c, owner))) {
			if (owner == screen_player(c)) {
				if (multiplayer(c, depth)) {
					const uint32_t pending = globals::mp_object + mp_pending;
					rc::wr32(c.mem, pending, pending_un_vote);
					for (uint32_t k = 1; k < 5; ++k) rc::wr32(c.mem, pending + 4 * k, none);
					mp_byte(c, mp_vote_pending) = 1;
					accepted = false;
				} else {
					construct_popup(c, depth, popup);
					set_text(c, depth, popup, globals::str_diplo_victory_vote_option);
					accepted = show(c, depth, popup) == 0;
					destroy_popup(c, depth, popup);
				}
			} else {
				accepted = !multiplayer(c, depth) && !game.is_offline_mp();
			}
		} else {
			accepted = civ3::direct_at<civ3::victory::accepts_election>(c, depth, player_at(c, owner));
		}
		game.un_accepted() = accepted;
		game.un_owner() = owner;
		if (game.is_offline_mp()) {
			civ3::direct_at<civ3::victory::hotseat_vote>(c, depth, screen_player(c));
			accepted = false;
		}
		if (multiplayer(c, depth)) {
			if (accepted && !human(c, id_of(c, owner)) &&
			    static_cast<uint8_t>(method_at(c, depth, civ3_is_multiplayer_host, globals::mp_host)))
				method_at(c, depth, civ3_mp_un_election, globals::mp_object);
			return;
		}
		if (!accepted) return;
		construct_popup(c, depth, popup);
		if (count == 1) {
			int32_t most = 0, other = -1;
			for (int32_t p = 1; p < player_count; ++p) {
				if (in_game(c, player_at(c, p).id()) && !rc::rd8(c.mem, candidates + u32(p)) && people[p] > most) {
					most = people[p];
					other = p;
				}
			}
			if (other != -1) {
				rc::wr8(c.mem, candidates + u32(other), 1);
				game.un_candidates()[u32(other)] = 1;
			}
		}
		for (int32_t p = 1; p < player_count; ++p) {
			const Player pl = player_at(c, p);
			if (!in_game(c, pl.id())) continue;
			if (p != screen_player(c)) {
				civ3::direct_at<civ3::victory::vote>(c, depth, pl, candidates, votes);
				continue;
			}
			Field<int32_t>(c.mem, globals::popup_player_list) = 6;
			set_text(c, depth, popup, globals::str_diplo_victory_vote);
			add_ballot(c, depth, popup, candidates);
			const int32_t choice = show(c, depth, popup);
			Field<int32_t>(c.mem, votes + 4 * u32(p)) = choice;
			game.un_votes()[u32(p)] = choice;
			Field<int32_t>(c.mem, globals::popup_player_list) = 0;
			game.un_voted()[u32(screen_player(c))] = 1;
		}
		show_results(c, depth, popup, votes);
		count_votes(c, depth, candidates, votes);
		if (open()) tell_no_winner(c, depth, popup);
		destruct_un_popup(c, depth, popup);
	}

	// The warning 20 turns before the turn limit, with its date.
	void warn_of_turn_limit() const {
		const int32_t limit = game.turn_limit();
		if (rc::rd8(c.mem, globals::turn_limit_warned) || game.turn() != minus(limit, warning_turns)) return;
		rc::wr8(c.mem, globals::temp_str, 0);
		const civ3::Date date{c.mem, c.esp - warning_date_at};
		method_at(c, depth, civ3_dataio_construct, date.addr);
		date.io().vtable() = globals::date_vtable;
		method_at(c, depth, civ3_date_construct, date.addr);
		civ3::direct_at<civ3::date::set_turn>(c, depth, date, limit);
		civ3::call_at(c, depth, civ3_date_format, {globals::temp_str, date.addr});
		civ3::call_at(c, depth, civ3_text_param_string, {0, globals::temp_str, none, none});
		const uint32_t flags = multiplayer(c, depth) ? civ3::Popup::not_now : 0u;
		set_text(c, depth, form, globals::str_retire_warning, flags);
		show(c, depth, form);
		rc::wr8(c.mem, globals::turn_limit_warned, 1);
		method_at(c, depth, civ3_dataio_destruct, date.addr);
	}

	// The turn limit, or a network game's time limit by its clock: the most
	// victory points (of a player or an alliance) where any has some, and
	// of those tied the highest score; else the highest score. False where
	// the game goes on, or a network game asks the host to end it.
	bool score() const {
		if (game.turn() != game.turn_limit()) {
			if (!multiplayer(c, depth) || game.time_limit() == 0) return false;
			Field<uint32_t> clock(c.mem, globals::mp_object + mp_clock), last(c.mem, globals::mp_object + mp_clock_last);
			if (last.get() != 0) {
				if (!mp_byte(c, mp_clock_paused)) {
					const uint32_t now = civ3::platform_at<platform::timer::milliseconds>(c, depth);
					clock += now - last.get();
				}
				last = civ3::platform_at<platform::timer::milliseconds>(c, depth);
			}
			if (clock.get() < game.time_limit()) return false;
		}
		if (multiplayer(c, depth) && !mp_byte(c, mp_end_agreed)) {
			if (multiplayer(c, depth)) method_at(c, depth, civ3_mp_request_end, globals::mp_object);
			return false;
		}
		float best = 0.0f;
		int32_t by_score = 0, by_points = 0, most = 0;
		uint32_t tied = 0;
		if (alliances) {
			AllianceSums s;
			const bool points = (game.flags() & point_games) != 0;
			for (int32_t p = 1; p < player_count; ++p) {
				const Player pl = player_at(c, p);
				if (!in_game(c, pl.id())) continue;
				const int32_t a = alliance(pl);
				if (!a) continue;
				s.sum[a] = points ? plus(s.sum[a], pl.victory_points()[0]) : add_score(c, depth, s.sum[a], pl);
				s.add(c, a, p);
			}
			for (int32_t a = 1; a < alliance_count; ++a) {
				if (points) {
					if (s.sum[a] > most) {
						most = s.sum[a];
						by_points = s.winner[a];
					}
					continue;
				}
				const bool more = above(c, s.sum[a], best);
				keep_best(c, more, best);
				if (more) by_score = s.winner[a];
			}
		}
		for (int32_t p = 1; p < player_count; ++p) {
			const Player pl = player_at(c, p);
			if (allied(c, depth, alliances, pl) || !in_game(c, pl.id())) continue;
			if (above_popped(c, rc::ldf32(c.mem, pl.score().addr), best)) {
				by_score = p;
				best = pl.score();
			}
			const int32_t vp = pl.victory_points()[0];
			if (most > 0 && vp == most) {
				tied |= 1u << u32(p);
			} else if (vp > most) {
				most = vp;
				by_points = p;
				tied = 1u << u32(p);
			}
		}
		game.end_kind() = Game::end_score;
		if (most <= 0) {
			game.winner() = by_score;
		} else if (!(tied & (tied - 1))) {
			game.winner() = by_points;
		} else {
			// The highest score of those tied, from 0 (the image's 0.0f),
			// the later of equals not taking it. The original's test of the
			// comparison is C0 without C2, which a NaN score would fail; a
			// score is never NaN, an average of integers.
			int32_t winner = 0;
			rc::fpush(c, 0.0);
			for (int32_t p = 1; p < player_count; ++p) {
				const Player pl = player_at(c, p);
				if (!in_game(c, pl.id()) || !(tied & (1u << u32(p)))) continue;
				const double s = rc::ldf32(c.mem, pl.score().addr);
				rc::fcom(c, FST(0), s);
				if (!(FST(0) < s)) continue;
				rc::fpop(c);
				rc::fpush(c, s);
				winner = p;
			}
			rc::fpop(c);
			game.winner() = winner;
		}
		return true;
	}
};

} // namespace

namespace civ3::victory {

bool check(Cpu& c, bool from_network) {
	constexpr uint32_t depth = check_depth;
	const Game game = the_game(c);
	const bool network_game = multiplayer(c, depth);
	if (multiplayer(c, depth) && mp_byte(c, mp_vote_pending) && !from_network) return false;
	const uint32_t form = call_at(c, depth, civ3_get_popup_form);
	if (Field<int32_t>(c.mem, globals::quit_game) != 0) return true;
	if (game.end_kind() != Game::end_none) return false;

	// The owners' citizens and land, two arrays of 32 one after the other
	// on the original's frame, the land 64 dwords after the citizens. An
	// owner past the 32 players, which the game never has, counts past its
	// array where the original's does, an owner's citizens from 64 on in
	// the land; past both, into what nothing reads before writing it.
	int32_t counts[0x40 + 0x100] = {};
	int32_t* const people = counts;
	int32_t* const land = counts + 0x40;
	int32_t total_land = 0, total_people = 0;
	const Map map = the_map(c);
	for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i) {
		const Tile t = direct_at<map::tile>(c, depth, map, i);
		if (static_cast<uint8_t>(t.call_virtual(c, Tile::is_water)) && static_cast<int32_t>(t.call_virtual(c, Tile::terrain_type)) != lake)
			continue;
		++land[t.call_virtual(c, Tile::get_territory) & 0xFF];
		++total_land;
	}
	const IdList cities = the_city_list(c);
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const City city{c.mem, cities.object(id)};
		if (!city) continue;
		const int32_t citizens = city.population().size();
		people[city.owner()] = plus(people[city.owner()], citizens);
		total_people = plus(total_people, citizens);
	}
	const bool alliances = direct_at<biq::game_setup::has_alliances>(c, depth, game_setup(c)) &&
	                       Field<int32_t>(c.mem, globals::game_setup_alliance_victory_type) != 0;
	const Check k{c, game, alliances, land, people, total_land, total_people, form};

	if ((game.flags() & point_games) && k.open()) k.victory_points();
	if ((game.flags() & allows_conquest) && k.open()) k.conquest();
	if ((game.flags() & allows_space_race) && k.open()) k.space_race();
	if ((game.flags() & allows_wonders) && k.open()) k.wonders();
	if ((game.flags() & allows_domination) && k.open()) k.domination();
	if ((game.flags() & allows_culture) && k.open()) k.culture();
	if ((game.flags() & allows_diplomatic) && !(multiplayer(c, depth) && mp_byte(c, mp_vote_pending)) && k.open())
		k.united_nations();
	if (k.open()) {
		k.warn_of_turn_limit();
		if (k.open() && !k.score()) return false;
	}
	if (k.open()) return false;

	const int32_t kind = game.end_kind();
	if (kind == Game::end_space_race && game.winner() == screen_player(c) && !multiplayer(c, depth)) {
		method_at(c, depth, civ3_spaceship_screen_update, globals::spaceship_screen, {1});
		method_at(c, depth, civ3_main_screen_victory_movie, globals::main_screen, {1});
	}
	if (multiplayer(c, depth)) call_at(c, depth, civ3_mp_close);
	direct_at<end>(c, depth, int32_t{game.end_kind()}, int32_t{game.winner()});
	rc::wr8(c.mem, globals::turn_limit_warned, 0);
	if (multiplayer(c, depth) || network_game) {
		Field<uint8_t>(c.mem, globals::back_to_menu) = 1;
		Field<int32_t>(c.mem, globals::quit_game) = 1;
		return true;
	}
	const uint32_t popup = c.esp - end_popup_at;
	const bool over = ask_game_over(c, depth, popup);
	destruct_end_popup(c, depth, popup, over);
	return over;
}

// The ballot is the person's where its owner called the election in a
// hotseat game and it has not voted: its vote adds to what the game holds
// (0 before it). Once every person has voted, the AIs vote on copies of the
// game's candidates and votes, and the results are shown.
void hotseat_vote(Cpu& c, int32_t player) {
	constexpr uint32_t depth = hotseat_depth;
	const Game game = the_game(c);
	const uint32_t popup = c.esp - ballot_popup_at;
	construct_popup(c, hotseat_start_depth, popup);
	if (!human(c, id_of(c, player)) || !game.un_accepted() || !game.is_offline_mp() || game.un_voted()[u32(player)]) {
		destroy_popup(c, hotseat_start_depth, popup);
		return;
	}
	const int32_t screen = screen_player(c);
	for (int32_t q = 1; q < player_count; ++q) {
		if (!in_game(c, player_at(c, q).id()) || q != screen) continue;
		Field<int32_t>(c.mem, globals::popup_player_list) = 6;
		method_at(c, depth, civ3_popup_form_set_text, popup,
		          {globals::script_path, globals::str_diplo_victory_vote, none, 0, 0, 0});
		add_ballot(c, depth, popup, game.un_candidates().addr);
		const int32_t before = game.un_votes()[u32(q)];
		const int32_t choice = show(c, depth, popup);
		Field<int32_t>(c.mem, globals::popup_player_list) = 0;
		game.un_votes()[u32(q)] = plus(choice, before);
		game.un_voted()[u32(screen_player(c))] = 1;
	}
	const uint32_t candidates = c.esp - hotseat_candidates_at, votes = c.esp - hotseat_votes_at;
	for (uint32_t k = 0; k < Player::count; ++k) {
		rc::wr8(c.mem, candidates + k, game.un_candidates()[k]);
		Field<int32_t>(c.mem, votes + 4 * k) = game.un_votes()[k].get();
	}
	int32_t voted = 0, people = 0;
	for (uint32_t k = 0; k < Player::count; ++k) {
		if (game.un_voted()[k]) ++voted;
		const int32_t id = civ3::player(c, k).id();
		if (in_game(c, id) && human(c, id)) ++people;
	}
	if (voted >= people) {
		for (int32_t q = 1; q < player_count; ++q) {
			const Player pl = player_at(c, q);
			if (in_game(c, pl.id()) && !human(c, pl.id())) direct_at<vote>(c, depth, pl, candidates, votes);
		}
		show_results(c, depth, popup, votes);
		count_votes(c, depth, candidates, votes);
		if (game.end_kind() == Game::end_none) tell_no_winner(c, depth, popup);
		if (game.end_kind() != Game::end_none) {
			direct_at<end>(c, depth, int32_t{game.end_kind()}, int32_t{game.winner()});
			const uint32_t end_popup = c.esp - hotseat_end_popup_at;
			ask_game_over(c, depth, end_popup);
			destruct_hotseat_popup(c, depth, end_popup, true);
		}
	}
	destruct_hotseat_popup(c, depth, popup, false);
}

// The count starts at 1, for the owner itself.
bool accepts_election(Cpu& c, Player p) {
	int32_t friends = 1;
	for (int32_t q = 1; q < player_count; ++q) {
		const Player other = player_at(c, q);
		if (!in_game(c, other.id()) || q == p.id()) continue;
		if (direct<players::mood_toward>(c, other, p.id(), 1) == 0) ++friends;
	}
	return friends > majority(c, 0, the_game(c).player_bits());
}

void vote(Cpu& c, Player p, gaddr<uint8_t> candidates, gaddr<int32_t> votes) {
	int32_t lowest = 0, choice = 0;
	for (int32_t q = 1; q < player_count; ++q) {
		if (!in_game(c, player_at(c, q).id()) || !rc::rd8(c.mem, candidates.addr + u32(q))) continue;
		if (q == p.id()) {
			Field<int32_t>(c.mem, votes.addr + 4 * u32(p.id())) = q;
			return;
		}
		const int32_t attitude = static_cast<int32_t>(p.call_virtual(c, Player::attitude_toward, {u32(q), 1}));
		if (attitude < lowest) {
			lowest = attitude;
			choice = q;
		}
	}
	Field<int32_t>(c.mem, votes.addr + 4 * u32(p.id())) = choice;
}

// The end runs once in a network game (game_end_running). It and its
// screens need the history to have counted two players or more.
void end(Cpu& c, int32_t kind, int32_t winner) {
	const Game game = the_game(c);
	const Date date{c.mem, c.esp - end_date_at};
	method_at(c, end_start_depth, civ3_dataio_construct, date.addr);
	date.io().vtable() = globals::date_vtable;
	method_at(c, end_start_depth, civ3_date_construct, date.addr);
	Field<uint8_t> running(c.mem, globals::game_end_running);
	if (multiplayer(c, end_start_depth)) {
		if (running) {
			method_at(c, end_start_depth, civ3_dataio_destruct, date.addr);
			return;
		}
		running = 1;
	}
	constexpr uint32_t depth = end_depth;
	call_at(c, depth, civ3_close_popups, {1});
	const uint32_t form = call_at(c, depth, civ3_get_popup_form);
	if (game.is_offline_mp() && kind != Game::end_retirement && human(c, id_of(c, winner)) && winner != screen_player(c))
		Field<int32_t>(c.mem, globals::screen_player) = winner;
	const uint32_t counted = History{c.mem, globals::history}.players();
	if (counted & (counted - 1)) {
		method_at(c, depth, civ3_timer_stop, globals::turn_timer);
		stop_map_music(c, depth);
		if (the_new_game(c).preferences() & prefs_credits_music) method_at(c, depth, civ3_sound_play, globals::credits_music);
		show_end_popup(c, depth, game, date, form, kind, winner);
		show_end_screens(c, depth, game, kind, winner);
	}
	if (multiplayer(c, depth)) running = 0;
	method_at(c, end_start_depth, civ3_dataio_destruct, date.addr);
}

} // namespace civ3::victory

namespace civ3::main_screen {

// The movie of a win (thiscall on the main screen): the space race's
// (Art\Movies\race.bik) or the campaigns' (victory_movie.bik), after the
// game's clean-up, played at 640 by 480 where the JGL can set that mode
// (its slot 0x6c, and 0x70 after), else in the middle of the screen, with
// the map's music faded out around it and the screen cleared after. The
// player and the path are where the original's frame has them, the calls
// below it. Min_Install is asked as the original asks it; the remaster's is
// never a minimal install (civ3/game/install.cpp), so the movie is the
// install's and the CD's never looked for.
void victory_movie(rc::Cpu& c, gaddr<void> screen, uint8_t race) {
	constexpr uint32_t depth = 0x138;
	const MoviePlayer player(c, c.esp - 0x12c);
	const uint32_t path = c.esp - 0x110;
	call_at(c, depth, civ3_game_cleanup);
	method_at(c, depth, civ3_movie_player_construct, player.addr);
	player.window() = virtual_at(c, depth, rc::rd32(c.mem, globals::jgl), 0x20);
	call_at(c, depth, civ3_min_install);
	const uint32_t movie = race ? globals::str_race_movie : globals::str_victory_movie_file;
	const uint32_t file = direct_at<paths::scenario_resolve>(c, depth, the_scenario(c), gaddr<const char>(movie), false).addr;
	for (uint32_t from = file, to = path;; ++from, ++to) {
		const uint8_t b = rc::rd8(c.mem, from);
		rc::wr8(c.mem, to, b);
		if (!b) break;
	}
	const uint32_t jgl = rc::rd32(c.mem, globals::jgl);
	// Black: the original asks jgl's IsRGB565 (slot 0xb4) first and doesn't
	// use the answer.
	const auto clear = [&](uint32_t form) { method_at(c, depth, civ3_form_clear, form, {0x80000000u}); };
	const auto fade = [&](uint32_t from, uint32_t to) {
		if (const uint32_t music = rc::rd32(c.mem, globals::map_music)) virtual_at(c, depth, music, 0x34, {from, to, 0x7d0});
	};
	call_at(c, depth, civ3_pump_messages_idle);
	clear(screen.addr);
	virtual_at(c, depth, screen.addr, 0x128);
	fade(0, 0xffffffffu);
	call_at(c, depth, civ3_pump_messages_idle);
	if (virtual_at(c, depth, jgl, 0x6c, {0x280, 0x1e0}) == 0) {
		const uint32_t sound = method_at(c, depth, civ3_sound_wave_device_direct_sound, globals::sound_wave_manager);
		method_at(c, depth, civ3_movie_player_play, player.addr, {path, 0, 0x3c, sound});
		virtual_at(c, depth, rc::rd32(c.mem, globals::jgl), 0x70);
	} else {
		const int32_t height = Field<int32_t>(c.mem, globals::screen_height), width = Field<int32_t>(c.mem, globals::screen_width);
		const uint32_t sound = method_at(c, depth, civ3_sound_wave_device_direct_sound, globals::sound_wave_manager);
		method_at(c, depth, civ3_movie_player_play, player.addr, {path, u32((width - 0x280) / 2), u32((height - 0x168) / 2), sound});
	}
	fade(0xffffffffu, 0);
	clear(screen.addr);
	if (multiplayer(c, depth)) clear(screen.addr + 0x4ed8);
	call_at(c, depth, civ3_pump_messages_idle);
	method_at(c, depth, civ3_movie_player_destruct, player.addr);
}

// On any answer but the first the game goes back to the menu, but in a
// hotseat game where another person is in the game. The winner is the
// highest score of the players up to Game::last_player, from -1.0f, the
// higher index of equals (the loop goes down from 31), as the original's
// x87 (its test of fcom would refuse a NaN score; a score is never one),
// else none (-1). The game ends with it where
// it had not; where the game goes on the screen player is out of it
// (check_elimination, forced) and it has no end kind again.
void retire(Cpu& c, gaddr<void> screen) {
	constexpr uint32_t depth = retire_depth;
	const Game game = the_game(c);
	const uint32_t popup = c.esp - retire_popup_at;
	construct_popup(c, depth, popup);
	c.ecx = popup;
	call_indirect_at(c, depth, Field<uint32_t>(c.mem, globals::popup_vtable + civ3::Popup::text_slot),
	                 {globals::script_path, globals::str_really_retire, none, 0, 0, 0});
	if (show(c, depth, popup) != 0) {
		Field<uint8_t> back(c.mem, globals::back_to_menu);
		Field<int32_t> quit(c.mem, globals::quit_game);
		back = 1;
		quit = 1;
		if (game.is_offline_mp()) {
			for (int32_t k = 1; k < player_count; ++k) {
				const int32_t id = id_of(c, k);
				if (k != screen_player(c) && human(c, id) && in_game(c, id)) {
					quit = 0;
					back = 0;
				}
			}
		}
		int32_t winner = -1;
		rc::fpush(c, rc::ldf32(c.mem, globals::float_minus_1));
		for (int32_t k = player_count - 1; k >= 1; --k) {
			if (k > game.last_player()) continue;
			const double s = rc::ldf32(c.mem, globals::players_score + u32(k) * player_size);
			rc::fcom(c, FST(0), s);
			if (!(FST(0) < s)) continue;
			rc::fpop(c);
			rc::fpush(c, s);
			winner = k;
		}
		rc::fpop(c);
		method_at(c, depth, civ3_timer_stop, screen.addr + main_screen_turn_timer);
		stop_map_music(c, depth);
		const int32_t was = game.end_kind();
		game.end_kind() = Game::end_retirement;
		game.winner() = winner;
		if (was == Game::end_none) {
			if (multiplayer(c, depth)) call_at(c, depth, civ3_mp_close);
			direct_at<victory::end>(c, depth, int32_t{Game::end_retirement}, winner);
		}
		if (quit == 0) {
			Field<uint8_t>(c.mem, screen.addr + main_screen_2e198) = 0;
			direct_at<players::check_elimination>(c, depth, player_at(c, screen_player(c)), -1, 0, true);
			game.end_kind() = Game::end_none;
		}
	}
	destruct_hotseat_popup(c, depth, popup, true);
}

} // namespace civ3::main_screen

namespace {

// The victory screen's close box, a square of 0x2a at (0x3cc, 0xf) of its
// picture centred on the screen, in the original's frame at `rect` (its
// address goes to PtInRect); whether (x, y) is in it.
bool in_close_box(Cpu& c, uint32_t depth, civ3::VictoryScreen self, uint32_t rect, int32_t x, int32_t y) {
	const int32_t top = (Field<int32_t>(c.mem, globals::screen_height) - self.picture().height()) / 2 + 0xf;
	const int32_t left = (Field<int32_t>(c.mem, globals::screen_width) - self.picture().width()) / 2 + 0x3cc;
	const int32_t box[] = {left, top, left + 0x2a, top + 0x2a};
	for (uint32_t k = 0; k < 4; ++k) rc::wr32(c.mem, rect + 4 * k, u32(box[k]));
	return civ3::platform_at<platform::rect::contains>(c, depth, rect, u32(x), u32(y)) != 0;
}

} // namespace

namespace civ3::victory {

// Their frames: 0x10 bytes of the rectangle and esi.
void screen_mouse_move(rc::Cpu& c, VictoryScreen self, int32_t x, int32_t y) {
	constexpr uint32_t depth = 0x14;
	if (in_close_box(c, depth, self, c.esp - 0x10, x, y)) {
		if (self.hovered() == VictoryScreen::close_box) return;
		if (call_at(c, depth, civ3_feedback_on)) call_at(c, depth, civ3_feedback_play, {globals::str_mouseoverleft});
		self.hovered() = VictoryScreen::close_box;
	} else {
		if (self.hovered() == -1) return;
		self.hovered() = -1;
	}
	virtual_at(c, depth, self.addr, 0x124);
}

void screen_click(rc::Cpu& c, VictoryScreen self, int32_t x, int32_t y) {
	constexpr uint32_t depth = 0x14;
	if (!in_close_box(c, depth, self, c.esp - 0x10, x, y)) return;
	call_at(c, depth, civ3_play_sound_effect, {1});
	self.done() = 1;
}

int32_t screen_key_down(rc::Cpu& c, VictoryScreen self, uint32_t, uint32_t key) {
	if (key == 0xd) {
		self.next_change() = civ3::platform_at<platform::timer::milliseconds>(c, 4);
	} else if (key == 0x1b) {
		call_at(c, 4, civ3_play_sound_effect, {1});
		self.done() = 1;
	}
	return 0;
}

} // namespace civ3::victory

// The victory screen's destructor, its deleting destructor (its vtable's
// slot 0) and its surface part's (`this` 0x274 into it).
CIV3_THISCALL(victory_screen_destruct, 0) {
	destruct_victory_screen(c, 0x14, c.ecx);
	return c.eax;
}
CIV3_HAND_WRITTEN(victory_screen_destruct);
CIV3_THISCALL(victory_screen_delete, 1) {
	const uint32_t self = c.ecx;
	method_at(c, 4, civ3_victory_screen_destruct, self);
	if (A(0) & 1) civ3::direct_at<civ3::crt::operator_delete>(c, 4, gaddr<void>(self));
	return self;
}
CIV3_HAND_WRITTEN(victory_screen_delete);
CIV3_THISCALL(victory_screen_part_delete, 1) {
	return civ3::call_method(c, civ3_victory_screen_delete, c.ecx - screen_part_vtable, {A(0)});
}

// The victory status screen's reset (0x00542e70), which its key and button
// slots call as they change its page: its list's part made ready (the list
// at 0x4e4c, a virtual base's at its vbtable's 8), its picker's field
// refreshed, its two sprites released and its 0x5f4 cleared; its scroll
// bar (0x5f8) reset where it lists more than 16 players, those the
// history has counted (but the barbarians) that the screen's player sees:
// all where the debug bit 4 is set outside a network game, or the flag at
// 0x208d is, else itself and those it has contact with; then the cursor
// redrawn and that flag cleared.
CIV3_THISCALL(victory_status_reset, 0) {
	const uint32_t self = c.ecx;
	const uint32_t list = self + 0x4e4c;
	civ3::call_method(c, civ3_list_part_prepare, list + rc::rd32(c.mem, rc::rd32(c.mem, list) + 8));
	civ3::call_method(c, civ3_picker_field_refresh, self + 0x2090);
	civ3::call_method(c, civ3_sprite_release, self + 0x5b4);
	civ3::call_method(c, civ3_sprite_release, self + 0x588);
	rc::wr32(c.mem, self + 0x5f4, 0);
	int32_t listed = 0;
	for (uint32_t k = 1; k < 32; ++k) {
		if (!(civ3::History(c, civ3::globals::history).players() & (1u << k))) continue;
		const bool all = !static_cast<uint8_t>(civ3::call(c, civ3_is_multiplayer)) &&
		                 civ3::direct<civ3::game::has_debug_bit>(c, civ3::the_game(c), 4u);
		const uint32_t sp = rc::rd32(c.mem, civ3::globals::screen_player);
		const uint32_t contact = rc::rd32(c.mem, civ3::globals::players + static_cast<uint32_t>(sizeof(civ3::PlayerLayout)) * sp +
		                                             static_cast<uint32_t>(offsetof(civ3::PlayerLayout, contact)) + 4 * k);
		if (all || rc::rd8(c.mem, self + 0x208d) || k == sp || (contact & 1)) ++listed;
	}
	if (listed > 16) civ3::call_method(c, civ3_scroll_bar_reset, self + 0x5f8);
	civ3::call_method(c, civ3_form_reset, self);
	rc::wr8(c.mem, self + 0x208d, 0);
	return c.eax;
}

CIV3_ADAPTER(game_check_victory, civ3::victory::check);
CIV3_ADAPTER(game_united_nations_vote, civ3::victory::hotseat_vote);
CIV3_ADAPTER(player_accepts_un_election, civ3::victory::accepts_election);
CIV3_ADAPTER(player_un_vote, civ3::victory::vote);
CIV3_ADAPTER(game_end, civ3::victory::end);
CIV3_ADAPTER(victory_screen_mouse_move, civ3::victory::screen_mouse_move);
CIV3_ADAPTER(victory_screen_click, civ3::victory::screen_click);
CIV3_ADAPTER(victory_screen_key_down, civ3::victory::screen_key_down);
CIV3_ADAPTER(main_screen_retire, civ3::main_screen::retire);
CIV3_ADAPTER(main_screen_victory_movie, civ3::main_screen::victory_movie);
