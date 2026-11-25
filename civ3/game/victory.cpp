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

#include "civ3/engine/flc.h"
#include "civ3/engine/native/feedback.h"
#include "civ3/engine/native/form_fill.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/native/choice_grid.h"
#include "civ3/ui/native/picker.h"
#include "civ3/ui/native/text_field_group.h"
#include "civ3/net/mp_object.h"
#include "civ3/net/screen_views.h"
#include "civ3/net/layer_globals.h"
#include "civ3/ui/front_end.h"
#include "civ3/engine/arena.h"
#include "civ3/engine/files.h"
#include "civ3/engine/native/audio.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/native/dataio.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/flc.h"
#include "civ3/engine/native/animation_ends.h"
#include "civ3/engine/native/message_pump.h"
#include "civ3/engine/native/movies.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/timer.h"
#include "civ3/ui/native/radio_list.h"
#include "civ3/ui/native/scroll_bar_input.h"
#include "civ3/game/audio.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/frame.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/native/victory.h"
#include "civ3/game/install.h"
#include "civ3/game/native/audio_policy.h"
#include "civ3/game/native/dates.h"
#include "civ3/ui/advisor_demographics.h"
#include "civ3/ui/advisor_spaceship.h"
#include "civ3/ui/check_box.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/name_list.h"
#include "civ3/ui/popup.h"
#include "civ3/game/source_literals.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"
#include "platform/guest_rect.h"
#include "civ3/net/layer.h"
#include "platform/timer.h"
#include "civ3/net/senders.h"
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
#include "civ3/game/save.h"
#include "civ3/guest/bytes.h"
#include "civ3/game/tile.h"
#include "civ3/game/victory.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/replay_screen.h"
#include "civ3/ui/victory_status.h"

#include <bit>
#include <string_view>

namespace {
namespace source_literals {

CIV3_STRING(str_end_game_loss, "END_GAME_LOSS");
CIV3_STRING(str_end_game_win, "END_GAME_WIN");
CIV3_STRING(str_race_movie, "Art\\Movies\\race.bik");
CIV3_STRING(str_really_retire, "REALLYRETIRE");
CIV3_STRING(str_retire_warning, "RETIREWARNING");
CIV3_STRING(str_time_taken_suffix, "_TT");
CIV3_STRING(str_turn_limit_suffix, "2");
CIV3_STRING(str_victory_movie_file, "Art\\Movies\\victory_movie.bik");

} // namespace source_literals
} // namespace


namespace {

using civ3::Bytes;
using civ3::City;
using civ3::Field;
using civ3::Game;
using civ3::IdList;
using civ3::Player;
using civ3::Tile;
using civ3::gaddr;
using rc::Cpu;

constexpr uint32_t none = 0xFFFFFFFFu;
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
constexpr uint32_t pending_un_vote = 0x200;
CIV3_GLOBAL(un_last_turn, un_last_turn, int32_t);
CIV3_GLOBAL(turn_limit_warned, turn_limit_warned, uint8_t);
CIV3_GLOBAL(popup_player_list, popup_player_list, int32_t);
CIV3_GLOBAL(campaign_scenario_path, scenario_file, char[0x104]);
CIV3_GLOBAL(campaign_screen, campaign_screen, civ3::CampaignScreen);
CIV3_GLOBAL(replay_screen, replay_screen, civ3::ReplayScreen);
CIV3_GLOBAL(high_scores, hall_of_fame, civ3::HallOfFame);
CIV3_GLOBAL(credits_playlist, credits_music, civ3::SoundProxy);
CIV3_GLOBAL(menu_playlist, menu_music, civ3::SoundProxy);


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

int32_t screen_player(const Cpu& c) { return civ3::the_main_screen(c).screen_player(); }
Player player_at(const Cpu& c, int32_t p) { return civ3::player(c, u32(p)); }
int32_t id_of(const Cpu& c, int32_t p) { return player_at(c, p).id(); }
bool in_game(const Cpu& c, int32_t id) { return (civ3::the_game(c).player_bits() & bit(id)) != 0; }
bool human(const Cpu& c, int32_t id) { return (civ3::the_game(c).human_players() & bit(id)) != 0; }
bool multiplayer(Cpu& c, uint32_t depth) { return static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c,
	depth)) != 0; }
// Half of the players in the game but one, rounded toward zero. The
// barbarians are included in the player bits.
int32_t majority(uint32_t bits) { return (std::popcount(bits) - 1) / 2; }

civ3::biq::GameSetup game_setup(const Cpu& c) { return civ3::the_scenario(c).game_setup(); }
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

// A score added to an alliance's sum, (float)score + sum truncated by ftol.
int32_t add_score(int32_t sum, const Player& p) {
	return civ3::ftol(static_cast<double>(sum) + static_cast<double>(p.score().get()));
}
// Whether a value is above the best so far (false on NaN, as the original's
// fcom + test of C0/C3).
bool above(double v, float best) { return v > static_cast<double>(best); }

// The game's temporary string, appended to as the original inlines strcat.
void append(Cpu& c, uint32_t text) {
	Bytes(c, civ3::temp_str(c).addr).strcat(Bytes(c, text));
}

uint32_t label(Cpu& c, uint32_t depth, uint32_t offset) {
	return civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
		civ3::the_text_buffer(c),
		civ3::text_labels(c)[offset / sizeof(uint32_t)].get()).addr;
}
uint32_t leader_name(Cpu& c, uint32_t depth, const Player& p) { return civ3::direct_at<civ3::players::leader_name>(c,
	depth, civ3::Player(c, p.addr)).addr; }

// A popup on the stack, as the original constructs it.
void construct_popup(Cpu& c, uint32_t depth, uint32_t popup) {
	civ3::ui::construct_game_popup(c, depth, civ3::GamePopup(c, popup));
}
void set_text(Cpu& c, uint32_t depth, uint32_t popup, uint32_t key, uint32_t flags = 0) {
	::civ3::Popup(c, popup).set_script_text_at(c, depth, civ3::script_path(c).addr, key, static_cast<int32_t>(none), 0, flags, 0);
}
int32_t show(Cpu& c, uint32_t depth, uint32_t popup) {
	return civ3::direct_at<civ3::ui::popup_show>(c, depth, civ3::Popup(c, popup), 0, 0);
}
// The popup's destructor where the original calls it.
void destroy_popup(Cpu& c, uint32_t depth, uint32_t popup) {
	civ3::ui::destroy_game_popup(c, depth, civ3::GamePopup(c, popup));
}

// The inlined destructors (ui::GamePopupInlines), of which the end
// popup's inlines its choices' list and lists in ways of its own.
using civ3::ui::Inline;

// These lists and their nodes have the arena object as a virtual base.
struct NameArenaBaseLayout {
	civ3::vptr vtable;
};
struct NameArenaBase : civ3::View<NameArenaBase, NameArenaBaseLayout> {
	using View::View;
	CIV3_FIELDS(vtable)
	CIV3_VIRTUAL(delete_with, 0, void(uint32_t))
};

template <class ListObject> NameArenaBase arena_base(const Cpu& c, const ListObject& object) {
	const Field<uint32_t> table = object.vbtable();
	return {c, table.addr + static_cast<uint32_t>(civ3::Vbtable(c, table.get()).base().get())};
}

// The two destructor steps either call name_list_clear or inline its node
// loop. The inlined paths release the item before unlinking the head.
void clear_list(Cpu& c, uint32_t depth, civ3::NameList list, bool called) {
	if (called) {
		civ3::direct_at<civ3::ui::name_list_clear>(c, depth, list);
		return;
	}
	civ3::NameNode node(c, list.first());
	if (!node) return;
	for (int32_t i = 0; i < list.count(); ++i) {
		list.cursor() = node.next().get();
		const civ3::NameItem item = *node.item();
		list.free_item_at(c, depth, item);
		if (item) arena_base(c, item).delete_with_at(c, depth, 1u);
		civ3::NameNode(c, list.first()).item() = nullptr;
		if (list.first()) arena_base(c, civ3::NameNode(c, list.first())).delete_with_at(c, depth, 1u);
		node = civ3::NameNode(c, list.cursor());
		list.first() = node.addr;
	}
	list.first() = 0;
	list.count() = 0;
}

void list_step(Cpu& c, uint32_t depth, civ3::NameList list, civ3::Vtable type, civ3::Vtable base, bool called) {
	list.vtable() = type.addr;
	arena_base(c, list).vtable() = base;
	clear_list(c, depth, list, called);
	list.index() = 0;
}

void destruct_list(Cpu& c, uint32_t depth, civ3::NameList list, bool first_called, bool second_called) {
	list_step(c, depth, list, CIV3_VTABLE(name_list_vtable), CIV3_VTABLE(name_list_vbase_vtable), first_called);
	list_step(c, depth, list, CIV3_VTABLE(name_list_base_vtable), CIV3_VTABLE(name_list_base_vbase_vtable), second_called);
	civ3::object_arena(c).set(list.base_arena());
	list.base_vtable() = CIV3_VTABLE(arena_object_vtable).addr;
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
	const civ3::Popup base = p.popup();
	const civ3::PopupChoicesStorage choices = base.choices_storage();
	civ3::ui::destruct_popup_choices_members(c, depth, choices, true);
	civ3::direct_at<civ3::ui::list_part_destruct>(c, depth, choices.part());
	civ3::direct_at<civ3::engine::form_destruct>(c, depth, choices.form());
	destruct_list(c, depth, base.texts(), calls_clear, false);
	destruct_list(c, depth, base.script_button_labels(), false, calls_clear);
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

// The new-game setup's preferences: the credits' music plays at the end,
// and the menu's and the credits' fade out after it [guess: the music's
// settings].
constexpr uint32_t prefs_credits_music = 0x8, prefs_fade_music = 0x1;
// Game::debug_bits: the screen player's score is cleared at the end; and
// the two bits a network game clears first.
constexpr uint32_t debug_no_score = 0x4, debug_network_bits = 0xc;
// The map music's (a sound.dll playlist's) Stop.
// The screens' objects: the victory screen's and the Historical Ranking's
// part (its vtable at 0x274), and their members (sprite_construct's),
// arrays of them and the ranking's FLCs and FLC players.
constexpr int32_t victory_label[] = {0, 3, 4, 2, 1, 0, 3, 5, 6};
constexpr int32_t defeat_label[] = {1, 4, 5, 3, 2, 7, 0, 6, 8};
constexpr int32_t other_victory_label = 3, other_defeat_label = 0;
constexpr int32_t ms_per_second = 1000, sixty = 60;
constexpr uint32_t setup_own_rules = 2;
constexpr uint32_t fade_ms = 2000;


// The time units (years) from the start to a turn by the GAME's time scale,
// on the date (which it does not read).
int32_t units_at(Cpu& c, uint32_t depth, const civ3::Date& date, int32_t turn) {
	return civ3::direct_at<civ3::date::units_at_turn>(c, depth, civ3::Date(c, date.addr),
		u32(turn));
}

// The winner's bonus: the time units from the turn to the turn limit times
// the difficulty + 1, added to its score as the original's fild and fadd of
// a copy of it.
void add_bonus(Cpu& c, uint32_t depth, const Game& game, const civ3::Date& date, int32_t winner) {
	Field<float> score = player_at(c, winner).score();
	const float before = score.get();
	const int32_t now = units_at(c, depth, date, game.turn());
	const int32_t limit = units_at(c, depth, date, game.turn_limit());
	score = static_cast<float>(
		static_cast<double>(static_cast<int32_t>(u32(minus(limit, now)) * u32(plus(game.difficulty(), 1)))) +
		static_cast<double>(before));
}

// The time taken, outside network and hotseat games and saves before the
// GAME record's version 5: the key's suffix, the play time brought up to
// now (GetTickCount since the last load or save) and its hours, minutes
// and seconds.
void time_taken(Cpu& c, uint32_t depth, const Game& game) {
	if (multiplayer(c, depth) || game.is_offline_mp() || civ3::save_minor(c) < 5) return;
	append(c, ::source_literals::str_time_taken_suffix.ptr().addr);
	const uint32_t now = civ3::platform_at<platform::timer::ticks>(c, depth);
	const uint32_t last = game.ticks_at_save();
	game.play_time() += now > last ? now - last : now - last - 1;
	game.ticks_at_save() = civ3::platform_at<platform::timer::ticks>(c, depth);
	const int32_t seconds = static_cast<int32_t>(game.play_time().get()) / ms_per_second;
	civ3::direct_at<civ3::engine::text_param_int>(c, depth, 0, seconds / sixty / sixty);
	civ3::direct_at<civ3::engine::text_param_int>(c, depth, 1, seconds / sixty % sixty);
	civ3::direct_at<civ3::engine::text_param_int>(c, depth, 2, seconds % sixty);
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
	civ3::temp_str(c).bytes()[0] = 0;
	if (won) {
		append(c, ::source_literals::str_end_game_win.ptr().addr);
		if (kind == Game::end_score) append(c, ::source_literals::str_turn_limit_suffix.ptr().addr);
		const int32_t k = known ? victory_label[kind] : other_victory_label;
		civ3::direct_at<civ3::engine::text_param_string>(c, depth, 0,
			label(c, depth, civ3::labels::victories + 4 * u32(k)), static_cast<int32_t>(none),
			static_cast<int32_t>(none));
		civ3::direct_at<civ3::engine::text_param_string>(c, depth, 1, leader_name(c, depth, player_at(c, winner)),
			static_cast<int32_t>(none), static_cast<int32_t>(none));
	} else {
		append(c, ::source_literals::str_end_game_loss.ptr().addr);
		const int32_t k = known ? defeat_label[kind] : other_defeat_label;
		const bool humiliating = static_cast<int32_t>(civ3::direct_at<civ3::crt::rand>(c, depth)) % 2 != 0;
		const uint32_t first = humiliating ? civ3::labels::humiliating_losses : civ3::labels::embarrassing_defeats;
		civ3::direct_at<civ3::engine::text_param_string>(c, depth, 0, label(c, depth, first + 4 * u32(k)),
			static_cast<int32_t>(none), static_cast<int32_t>(none));
	}
	time_taken(c, depth, game);
	::civ3::Popup(c, form).set_script_text_at(c, depth, civ3::script_path(c).addr, civ3::temp_str(c).addr, static_cast<int32_t>(none), 0, 0, 0);
	show(c, depth, form);
}

template <auto Construct, auto Destroy, class Item, size_t N>
void construct_array(Cpu& c, uint32_t depth, const civ3::Array<Item, N>& items) {
	civ3::direct_at<civ3::crt::eh_vector_constructor_iterator>(c, depth, gaddr<void>(items.addr),
		sizeof(typename Item::Layout), N, civ3::code_of<Construct>().addr, civ3::code_of<Destroy>().addr);
}

template <auto Destroy, class Item, size_t N>
void destruct_array(Cpu& c, uint32_t depth, const civ3::Array<Item, N>& items) {
	civ3::direct_at<civ3::crt::eh_vector_destructor_iterator>(c, depth, gaddr<void>(items.addr),
		sizeof(typename Item::Layout), N, civ3::code_of<Destroy>().addr);
}

// The inlined destructor of a screen's sprite, as it ends a member.
void destruct_member(Cpu& c, uint32_t depth, civ3::Sprite sprite) {
	sprite.vtable() = CIV3_VTABLE(sprite_vtable);
	civ3::direct_at<civ3::engine::sprite_release>(c, depth, sprite);
}

// The victory screen's destructor (0x004f1990), which the end inlines: its
// members in reverse, then its form.
void destruct_victory_screen(Cpu& c, uint32_t depth, civ3::VictoryScreen screen) {
	for (const civ3::Sprite sprite : {screen.bubble_top(), screen.bubble_middle(), screen.bubble_bottom(), screen.loved()})
		destruct_member(c, depth, sprite);
	destruct_array<&civ3::engine::sprite_destruct>(c, depth, screen.leader_pictures());
	destruct_member(c, depth, screen.picture());
	civ3::direct_at<civ3::engine::form_destruct>(c, depth, screen.form());
}

// The Historical Ranking (art\RankView), constructed on the frame, run and
// destroyed.
void show_rank_view(Cpu& c, uint32_t depth) {
	using namespace civ3::engine;
	const civ3::RankView view = civ3::Frame(c).local<civ3::RankView>(rank_view_at);
	civ3::direct_at<form_construct>(c, depth, view.form());
	civ3::direct_at<sprite_construct>(c, depth, view.background());
	construct_array<&sprite_construct, &sprite_destruct>(c, depth, view.banners());
	construct_array<&sprite_construct, &sprite_destruct>(c, depth, view.bulbs());
	construct_array<&flc_construct, &flc_destruct>(c, depth, view.flcs());
	construct_array<&flc_player_construct, &flc_player_destruct>(c, depth, view.players());
	view.form().window().vtable() = CIV3_VTABLE(rank_view_vtable).addr;
	view.form().surface().vtable() = CIV3_VTABLE(rank_view_part_vtable).addr;
	civ3::direct_at<civ3::ui::rank_view_show>(c, depth, view);
	destruct_array<&flc_player_destruct>(c, depth, view.players());
	destruct_array<&flc_destruct>(c, depth, view.flcs());
	destruct_array<&sprite_destruct>(c, depth, view.bulbs());
	destruct_array<&sprite_destruct>(c, depth, view.banners());
	destruct_member(c, depth, view.background());
	civ3::direct_at<form_destruct>(c, depth, view.form());
}

// A campaign's win, where the screen player won but by retirement and the
// GAME has unknown_1b94: the scenario's file name without its folder and
// extension, and its score (its victory points in a game of them), added to
// the campaigns' record; where the record took it, the Campaigns screen,
// after the victory movie once every campaign is won.
void add_campaign_win(Cpu& c, uint32_t depth, const Game& game) {
	const int32_t screen = screen_player(c);
	if (screen != game.winner() || game.end_kind() == Game::end_retirement) return;
	const int32_t campaign = civ3::the_scenario(c).game_setup().unknown_1b94();
	if (!campaign) return;
	const Bytes name(c, civ3::Frame(c).local<char[0x104]>(campaign_name_at).addr);
	const std::string_view file = campaign_scenario_path(c).get();
	const std::string_view basename = file.substr(file.rfind('\\') + 1);
	name.copy(basename.data(), basename.size());
	name.at<uint8_t>(static_cast<uint32_t>(basename.size())) = 0;
	if (const size_t dot = basename.rfind('.'); dot != std::string_view::npos)
		name.at<uint8_t>(static_cast<uint32_t>(dot)) = 0;
	int32_t score;
	if (game.flags() & point_games) {
		score = civ3::player(c, screen).victory_points()[0];
	} else {
		score = civ3::ftol(static_cast<double>(player_at(c, screen).score().get()));
	}
	const int32_t race = civ3::player(c, screen).race();
	const civ3::CampaignRecord record = civ3::the_campaign_record(c);
	if (!civ3::direct_at<civ3::hall_of_fame::record_add>(c, depth, record, campaign, name.ptr<const char>(), race, score,
	                                                     int32_t{civ3::player(c, screen).difficulty()},
	                                                     int32_t{game.end_kind()}, race))
		return;
	if (civ3::direct_at<civ3::hall_of_fame::record_all_won>(c, depth,
		civ3::CampaignRecord(c, record.addr)))
		(civ3::direct_at<civ3::main_screen::victory_movie>(c, depth, civ3::the_main_screen(c).addr, 0), civ3::previous_result(c));
	civ3::direct_at<civ3::hall_of_fame::screen_show>(c, depth, campaign_screen(c), 0);
}

// What follows the popup: the screen player's score cleared in debug mode
// (the GAME's, or Game::debug_bits'); the victory screen on the frame, the
// replay, the demographics, the victory status and, unless the GAME's
// unknown_1a72, the Historical Ranking; the high scores and the Hall of
// Fame for the default rules; a campaign's win; the music faded out; the
// victory screen destroyed.
void show_end_screens(Cpu& c, uint32_t depth, const Game& game, int32_t kind, int32_t winner) {
	bool clear = civ3::the_scenario(c).game_setup().debug_mode() != 0;
	if (!clear) {
		if (multiplayer(c, depth)) game.debug_bits() &= ~debug_network_bits;
		clear = (game.debug_bits() & debug_no_score) != 0;
	}
	if (clear) player_at(c, screen_player(c)).score() = 0.0f;

	const civ3::VictoryScreen screen = civ3::Frame(c).local<civ3::VictoryScreen>(victory_screen_at);
	civ3::direct_at<civ3::engine::form_construct>(c, depth, screen.form());
	civ3::direct_at<civ3::engine::sprite_construct>(c, depth, screen.picture());
	construct_array<&civ3::engine::sprite_construct, &civ3::engine::sprite_destruct>(c, depth, screen.leader_pictures());
	for (const civ3::Sprite sprite : {screen.loved(), screen.bubble_bottom(), screen.bubble_middle(), screen.bubble_top()})
		civ3::direct_at<civ3::engine::sprite_construct>(c, depth, sprite);
	screen.form().window().vtable() = CIV3_VTABLE(victory_screen_vtable).addr;
	screen.form().surface().vtable() = CIV3_VTABLE(victory_screen_part_vtable).addr;
	civ3::direct_at<civ3::ui::victory_screen_show>(c, depth, screen, kind, winner);
	civ3::direct_at<civ3::ui::replay_screen_show>(c, depth, replay_screen(c));
	civ3::direct_at<civ3::ui::demographics_show>(c, depth, civ3::net::screens::demographics(c));
	civ3::direct_at<civ3::ui::victory_status_show>(c, depth, civ3::net::screens::victory_status(c));
	if (!civ3::the_scenario(c).game_setup().unknown_1a72().get()) show_rank_view(c, depth);

	if (!civ3::direct_at<civ3::game::has_setup_kind>(c, depth, civ3::the_game(c), setup_own_rules)) {
		const bool won = game.winner() == screen_player(c) && game.end_kind() != Game::end_retirement;
		const civ3::HallOfFame hall = high_scores(c);
		civ3::direct_at<civ3::hall_of_fame::scores_write>(c, depth, hall, int32_t{game.end_kind()}, int32_t{won});
		civ3::direct_at<civ3::hall_of_fame::hall_show>(c, depth, hall);
	}
	add_campaign_win(c, depth, game);
	if (civ3::the_new_game(c).preferences() & prefs_fade_music) {
		civ3::direct_at<civ3::engine::sound_fade_out>(c, depth, menu_playlist(c).addr, fade_ms);
		civ3::direct_at<civ3::engine::sound_fade_out>(c, depth, credits_playlist(c).addr, fade_ms);
	}

	destruct_victory_screen(c, depth, screen);
}

// The map's music stopped, through its playlist's vtable, where it has one.
void stop_map_music(Cpu& c, uint32_t depth) {
	if (const civ3::SoundProxy music = *civ3::map_music(c)) music.stop_at(c, depth);
}

// The popup that asks whether to play on, of the check and the hotseat
// vote: the person's 0 ends the game (back to the menu).
bool ask_game_over(Cpu& c, uint32_t depth, uint32_t popup) {
	construct_popup(c, depth, popup);
	set_text(c, depth, popup, ::civ3::source_literals::str_game_over_man.ptr().addr);
	const bool over = show(c, depth, popup) == 0;
	if (over) {
		civ3::net::net_globals::back_to_menu(c) = 1;
		civ3::quit_game(c) = 1;
	}
	return over;
}

// The election's results on the popup, a line per player in the game: its
// leader and its vote, then the popup shown.
void show_results(Cpu& c, uint32_t depth, uint32_t popup, uint32_t votes) {
	set_text(c, depth, popup, ::civ3::source_literals::str_diplo_victory_vote_results.ptr().addr);
	for (int32_t p = 1; p < player_count; ++p) {
		const Player pl = player_at(c, p);
		if (!in_game(c, pl.id())) continue;
		civ3::temp_str(c).bytes()[0] = 0;
		append(c, ::civ3::source_literals::str_caret.ptr().addr);
		append(c, leader_name(c, depth, pl));
		append(c, ::civ3::source_literals::str_space.ptr().addr);
		const int32_t choice = civ3::Bytes(c, votes).at<int32_t>(4 * u32(p));
		if (choice == 0) {
			append(c, label(c, depth, civ3::labels::abstains));
		} else {
			append(c, label(c, depth, civ3::labels::votes_for));
			append(c, ::civ3::source_literals::str_space.ptr().addr);
			append(c, leader_name(c, depth, player_at(c, choice)));
		}
		append(c, ::civ3::source_literals::str_period_spaces.ptr().addr);
		civ3::direct_at<civ3::ui::popup_add_text>(c, depth, civ3::Popup(c, popup), civ3::temp_str(c).addr, false);
	}
	show(c, depth, popup);
}
// The winner of the election: the first candidate with more votes than
// half of the players in the game but one.
void count_votes(Cpu& c, uint32_t candidates, uint32_t votes) {
	const Game game = civ3::the_game(c);
	for (int32_t p = 1; p < player_count; ++p) {
		if (!in_game(c, player_at(c, p).id()) || !civ3::Bytes(c, candidates).at<uint8_t>(u32(p)).get()) continue;
		int32_t n = 0;
		for (int32_t q = 1; q < player_count; ++q)
			if (in_game(c, player_at(c, q).id()) && civ3::Bytes(c, votes).at<int32_t>(4 * u32(q)) == p) ++n;
		if (n > majority(game.player_bits())) {
			game.end_kind() = Game::end_diplomatic;
			game.winner() = p;
			return;
		}
	}
}
// The popup's text that no one won, with a network game's flag.
void tell_no_winner(Cpu& c, uint32_t depth, uint32_t popup) {
	set_text(c, depth, popup, ::civ3::source_literals::str_no_diplo_victory.ptr().addr, multiplayer(c, depth) ? civ3::Popup::not_now : 0u);
	show(c, depth, popup);
}
// A person's ballot: abstain or a candidate, by the leaders' names.
void add_ballot(Cpu& c, uint32_t depth, uint32_t popup, uint32_t candidates) {
	civ3::direct_at<civ3::ui::popup_add_choice>(c, depth, civ3::Popup(c, popup).choices().addr,
		label(c, depth, civ3::labels::abstain), 0);
	for (int32_t q = 1; q < player_count; ++q) {
		const Player pl = player_at(c, q);
		if (in_game(c, pl.id()) && civ3::Bytes(c, candidates).at<uint8_t>(u32(q)).get())
			civ3::direct_at<civ3::ui::popup_add_choice>(c, depth, civ3::Popup(c, popup).choices().addr,
				leader_name(c, depth, pl), q);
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
		if (std::popcount(bits) == 2) {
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
		const int32_t parts = civ3::the_scenario(c).rules().spaceship_part_count();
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
		for (int32_t b = 0; b < civ3::the_scenario(c).building_count(); ++b) {
			const civ3::biq::Building building = civ3::the_scenario(c).buildings()[u32(b)];
			if (building.characteristics() & civ3::biq::Building::wonder)
				all &= civ3::direct_at<civ3::game::wonder_built>(c, depth,
					civ3::the_game(c), b);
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
				s.sum[a] = points() ? plus(s.sum[a], pl.victory_points()[0]) : add_score(s.sum[a], pl);
				s.add(c, a, p);
			}
			for (int32_t a = 1; a < alliance_count; ++a) {
				if (above(static_cast<double>(s.sum[a]), best)) {
					best = static_cast<float>(static_cast<double>(s.sum[a]));
					winner = s.winner[a];
				}
			}
		}
		for (int32_t p = 1; p < player_count; ++p) {
			const Player pl = player_at(c, p);
			if (allied(c, depth, alliances, pl) || !in_game(c, pl.id())) continue;
			if (points()) {
				const int32_t vp = pl.victory_points()[0];
				if (!above(static_cast<double>(vp), best)) continue;
				best = static_cast<float>(static_cast<double>(vp));
			} else {
				const float sc = pl.score();
				if (!above(static_cast<double>(sc), best)) continue;
				best = sc;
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
				const int32_t race = player_at(c, screen).race();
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
			const City city(c, cities.object(id));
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
		const civ3::Frame frame(c);
		const civ3::Array<Field<uint8_t>, Player::count> candidates = frame.local<uint8_t[Player::count]>(candidates_at);
		const civ3::Array<Field<int32_t>, Player::count> votes = frame.local<int32_t[Player::count]>(votes_at);
		const uint32_t popup = frame.local<civ3::GamePopup>(un_popup_at).addr;
		for (uint32_t k = 0; k < Player::count; ++k) {
			votes[k] = 0;
			candidates[k] = 0;
		}
		int32_t owner = -1, count = 0;
		for (int32_t p = 1; p < player_count; ++p) {
			const Player pl = player_at(c, p);
			if (!in_game(c, pl.id())) continue;
			if (civ3::direct_at<civ3::players::count_wonders_with_flag>(c, depth, pl, united_nations_flag, City(c, 0))) {
				owner = p;
			} else if (land[p] <= total_land / 4 && people[p] <= total_people / 4) {
				continue;
			}
			candidates[u32(p)] = 1;
			++count;
			game.un_candidates()[u32(p)] = 1;
		}
		if (owner == -1) return;
		if (game.un_countdown() > 0) {
			if (multiplayer(c, depth)) {
				Field<int32_t> last = un_last_turn(c);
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
					const civ3::MpObject deferred_owner = civ3::the_mp_object(c);
					deferred_owner.deferred_popup() = pending_un_vote;
					for (uint32_t k = 1; k < 5; ++k) deferred_owner.deferred_args()[k - 1] = static_cast<int32_t>(none);
					civ3::the_mp_object(c).unknown_213f() = 1;
					accepted = false;
				} else {
					construct_popup(c, depth, popup);
					set_text(c, depth, popup, ::civ3::source_literals::str_diplo_victory_vote_option.ptr().addr);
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
			    civ3::direct_at<civ3::net::is_multiplayer_host>(c, depth))
				civ3::direct_at<civ3::net::un_election>(c, depth, civ3::the_mp_object(c));
			return;
		}
		if (!accepted) return;
		construct_popup(c, depth, popup);
		if (count == 1) {
			int32_t most = 0, other = -1;
			for (int32_t p = 1; p < player_count; ++p) {
				if (in_game(c, player_at(c, p).id()) && !candidates[u32(p)] && people[p] > most) {
					most = people[p];
					other = p;
				}
			}
			if (other != -1) {
				candidates[u32(other)] = 1;
				game.un_candidates()[u32(other)] = 1;
			}
		}
		for (int32_t p = 1; p < player_count; ++p) {
			const Player pl = player_at(c, p);
			if (!in_game(c, pl.id())) continue;
			if (p != screen_player(c)) {
				civ3::direct_at<civ3::victory::vote>(c, depth, pl, candidates.addr, votes.addr);
				continue;
			}
			popup_player_list(c) = 6;
			set_text(c, depth, popup, ::civ3::source_literals::str_diplo_victory_vote.ptr().addr);
			add_ballot(c, depth, popup, candidates.addr);
			const int32_t choice = show(c, depth, popup);
			votes[u32(p)] = choice;
			game.un_votes()[u32(p)] = choice;
			popup_player_list(c) = 0;
			game.un_voted()[u32(screen_player(c))] = 1;
		}
		show_results(c, depth, popup, votes.addr);
		count_votes(c, candidates.addr, votes.addr);
		if (open()) tell_no_winner(c, depth, popup);
		destruct_un_popup(c, depth, popup);
	}

	// The warning 20 turns before the turn limit, with its date.
	void warn_of_turn_limit() const {
		const int32_t limit = game.turn_limit();
		if (turn_limit_warned(c).get() || game.turn() != minus(limit, warning_turns)) return;
		civ3::temp_str(c).bytes()[0] = 0;
		const civ3::Date date = civ3::Frame(c).local<civ3::Date>(warning_date_at);
		civ3::direct_at<civ3::engine::dataio_construct>(c, depth, civ3::DataIO(c, date.addr));
		date.io().vtable() = CIV3_VTABLE(date_vtable).addr;
		civ3::direct_at<civ3::date::construct>(c, depth, civ3::Date(c, date.addr));
		civ3::direct_at<civ3::date::set_turn>(c, depth, date, limit);
		civ3::direct_at<civ3::game::date_format>(c, depth, civ3::temp_str(c).addr, civ3::Date(c, date.addr));
		civ3::direct_at<civ3::engine::text_param_string>(c, depth, 0, civ3::temp_str(c).addr,
			static_cast<int32_t>(none), static_cast<int32_t>(none));
		const uint32_t flags = multiplayer(c, depth) ? civ3::Popup::not_now : 0u;
		set_text(c, depth, form, ::source_literals::str_retire_warning.ptr().addr, flags);
		show(c, depth, form);
		turn_limit_warned(c) = 1;
		civ3::direct_at<civ3::engine::dataio_destruct>(c, depth, civ3::DataIO(c, date.addr));
	}

	// The turn limit, or a network game's time limit by its clock: the most
	// victory points (of a player or an alliance) where any has some, and
	// of those tied the highest score; else the highest score. False where
	// the game goes on, or a network game asks the host to end it.
	bool score() const {
		if (game.turn() != game.turn_limit()) {
			if (!multiplayer(c, depth) || game.time_limit() == 0) return false;
			const civ3::MpObject mp = civ3::the_mp_object(c);
			Field<int32_t> clock = mp.clock();
			Field<uint32_t> last = mp.clock_started();
			if (last.get() != 0) {
				if (!mp.paused()) {
					const uint32_t now = civ3::platform_at<platform::timer::milliseconds>(c, depth);
					clock += static_cast<int32_t>(now - last.get());
				}
				last = civ3::platform_at<platform::timer::milliseconds>(c, depth);
			}
			if (u32(clock) < game.time_limit()) return false;
		}
		if (multiplayer(c, depth) && !civ3::the_mp_object(c).end_requested()) {
			if (multiplayer(c, depth)) civ3::direct_at<civ3::net::request_end>(c, depth, civ3::the_mp_object(c));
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
				s.sum[a] = points ? plus(s.sum[a], pl.victory_points()[0]) : add_score(s.sum[a], pl);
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
				if (above(static_cast<double>(s.sum[a]), best)) {
					best = static_cast<float>(static_cast<double>(s.sum[a]));
					by_score = s.winner[a];
				}
			}
		}
		for (int32_t p = 1; p < player_count; ++p) {
			const Player pl = player_at(c, p);
			if (allied(c, depth, alliances, pl) || !in_game(c, pl.id())) continue;
			if (const float sc = pl.score(); above(static_cast<double>(sc), best)) {
				by_score = p;
				best = sc;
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
			// the later of equals not taking it; NaN is skipped too.
			int32_t winner = 0;
			double best_tied = 0.0;
			for (int32_t p = 1; p < player_count; ++p) {
				const Player pl = player_at(c, p);
				if (!in_game(c, pl.id()) || !(tied & (1u << u32(p)))) continue;
				const double s = static_cast<double>(pl.score().get());
				if (!(best_tied < s)) continue;
				best_tied = s;
				winner = p;
			}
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
	if (multiplayer(c, depth) && civ3::the_mp_object(c).unknown_213f() && !from_network) return false;
	const uint32_t form = civ3::direct_at<civ3::ui::get_popup_form>(c, depth).addr;
	if (civ3::quit_game(c) != 0) return true;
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
		if (static_cast<uint8_t>(t.is_water(c)) && static_cast<int32_t>(t.terrain_type(c)) != lake)
			continue;
		++land[static_cast<uint32_t>(t.get_territory(c)) & 0xFF];
		++total_land;
	}
	const IdList cities = the_city_list(c);
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const City city(c, cities.object(id));
		if (!city) continue;
		const int32_t citizens = city.population().size();
		people[city.owner()] = plus(people[city.owner()], citizens);
		total_people = plus(total_people, citizens);
	}
	const bool alliances = direct_at<biq::game_setup::has_alliances>(c, depth, game_setup(c)) &&
	                       civ3::the_scenario(c).game_setup().alliance_victory_type() != 0;
	const Check k{c, game, alliances, land, people, total_land, total_people, form};

	if ((game.flags() & point_games) && k.open()) k.victory_points();
	if ((game.flags() & allows_conquest) && k.open()) k.conquest();
	if ((game.flags() & allows_space_race) && k.open()) k.space_race();
	if ((game.flags() & allows_wonders) && k.open()) k.wonders();
	if ((game.flags() & allows_domination) && k.open()) k.domination();
	if ((game.flags() & allows_culture) && k.open()) k.culture();
	if ((game.flags() & allows_diplomatic) && !(multiplayer(c, depth) && civ3::the_mp_object(c).unknown_213f()) && k.open())
		k.united_nations();
	if (k.open()) {
		k.warn_of_turn_limit();
		if (k.open() && !k.score()) return false;
	}
	if (k.open()) return false;

	const int32_t kind = game.end_kind();
	if (kind == Game::end_space_race && game.winner() == screen_player(c) && !multiplayer(c, depth)) {
		civ3::direct_at<civ3::ui::spaceship_screen_update>(c, depth, civ3::net::screens::spaceship_screen(c), true);
		civ3::direct_at<civ3::main_screen::victory_movie>(c, depth, civ3::the_main_screen(c).addr, 1);
	}
	if (multiplayer(c, depth)) direct_at<civ3::net::close>(c, depth);
	direct_at<end>(c, depth, int32_t{game.end_kind()}, int32_t{game.winner()});
	turn_limit_warned(c) = 0;
	if (multiplayer(c, depth) || network_game) {
		civ3::net::net_globals::back_to_menu(c) = 1;
		civ3::quit_game(c) = 1;
		return true;
	}
	const uint32_t popup = civ3::Frame(c).local<civ3::GamePopup>(end_popup_at).addr;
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
	const uint32_t popup = civ3::Frame(c).local<civ3::GamePopup>(ballot_popup_at).addr;
	construct_popup(c, hotseat_start_depth, popup);
	if (!human(c, id_of(c, player)) || !game.un_accepted() || !game.is_offline_mp() || game.un_voted()[u32(player)]) {
		destroy_popup(c, hotseat_start_depth, popup);
		return;
	}
	const int32_t screen = screen_player(c);
	for (int32_t q = 1; q < player_count; ++q) {
		if (!in_game(c, player_at(c, q).id()) || q != screen) continue;
		popup_player_list(c) = 6;
		civ3::direct_at<civ3::ui::popup_form_set_text>(c, depth, civ3::Popup(c, popup), civ3::script_path(c).addr,
			::civ3::source_literals::str_diplo_victory_vote.ptr().addr, static_cast<int32_t>(none), 0, 0, 0);
		add_ballot(c, depth, popup, game.un_candidates().addr);
		const int32_t before = game.un_votes()[u32(q)];
		const int32_t choice = show(c, depth, popup);
		popup_player_list(c) = 0;
		game.un_votes()[u32(q)] = plus(choice, before);
		game.un_voted()[u32(screen_player(c))] = 1;
	}
	const Frame frame(c);
	const Array<Field<uint8_t>, Player::count> candidates = frame.local<uint8_t[Player::count]>(hotseat_candidates_at);
	const Array<Field<int32_t>, Player::count> votes = frame.local<int32_t[Player::count]>(hotseat_votes_at);
	for (uint32_t k = 0; k < Player::count; ++k) {
		candidates[k] = game.un_candidates()[k];
		votes[k] = game.un_votes()[k].get();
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
			if (in_game(c, pl.id()) && !human(c, pl.id())) direct_at<vote>(c, depth, pl, candidates.addr, votes.addr);
		}
		show_results(c, depth, popup, votes.addr);
		count_votes(c, candidates.addr, votes.addr);
		if (game.end_kind() == Game::end_none) tell_no_winner(c, depth, popup);
		if (game.end_kind() != Game::end_none) {
			direct_at<end>(c, depth, int32_t{game.end_kind()}, int32_t{game.winner()});
			const uint32_t end_popup = civ3::Frame(c).local<civ3::GamePopup>(hotseat_end_popup_at).addr;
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
	return friends > majority(the_game(c).player_bits());
}

void vote(Cpu& c, Player p, gaddr<uint8_t> candidates, gaddr<int32_t> votes) {
	int32_t lowest = 0, choice = 0;
	for (int32_t q = 1; q < player_count; ++q) {
		if (!in_game(c, player_at(c, q).id()) || !Bytes(c, candidates).at<uint8_t>(u32(q)).get()) continue;
		if (q == p.id()) {
			Bytes(c, votes).at<int32_t>(4 * u32(p.id())) = q;
			return;
		}
		const int32_t attitude = static_cast<int32_t>(::civ3::Player(c, p.addr).attitude_toward(c, q, true));
		if (attitude < lowest) {
			lowest = attitude;
			choice = q;
		}
	}
	Bytes(c, votes).at<int32_t>(4 * u32(p.id())) = choice;
}

// The end runs once in a network game (game_end_running). It and its
// screens need the history to have counted two players or more.
void end(Cpu& c, int32_t kind, int32_t winner) {
	const Game game = the_game(c);
	const Date date = civ3::Frame(c).local<Date>(end_date_at);
	civ3::direct_at<civ3::engine::dataio_construct>(c, end_start_depth, civ3::DataIO(c, date.addr));
	date.io().vtable() = CIV3_VTABLE(date_vtable).addr;
	civ3::direct_at<civ3::date::construct>(c, end_start_depth, civ3::Date(c, date.addr));
	Field<uint8_t> running = the_mp_object(c).game_end_running();
	if (multiplayer(c, end_start_depth)) {
		if (running) {
			civ3::direct_at<civ3::engine::dataio_destruct>(c, end_start_depth, civ3::DataIO(c, date.addr));
			return;
		}
		running = 1;
	}
	constexpr uint32_t depth = end_depth;
	direct_at<ui::close_popups>(c, depth, true);
	const uint32_t form = civ3::direct_at<civ3::ui::get_popup_form>(c, depth).addr;
	if (game.is_offline_mp() && kind != Game::end_retirement && human(c, id_of(c, winner)) && winner != screen_player(c))
		civ3::the_main_screen(c).screen_player() = winner;
	const uint32_t counted = the_history(c).players();
	if (counted & (counted - 1)) {
		civ3::direct_at<civ3::engine::timer_stop>(c, depth, civ3::EngineTimer(c, civ3::the_main_screen(c).turn_timer().addr));
		stop_map_music(c, depth);
		if (the_new_game(c).preferences() & prefs_credits_music) civ3::direct_at<civ3::engine::sound_play>(c, depth,
			credits_playlist(c));
		show_end_popup(c, depth, game, date, form, kind, winner);
		show_end_screens(c, depth, game, kind, winner);
	}
	if (multiplayer(c, depth)) running = 0;
	civ3::direct_at<civ3::engine::dataio_destruct>(c, end_start_depth, civ3::DataIO(c, date.addr));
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
	const MoviePlayer player = civ3::Frame(c).local<MoviePlayer>(0x12c);
	const Bytes path(c, civ3::Frame(c).local<char[0x104]>(0x110).addr);
	civ3::direct_at<civ3::game::game_cleanup>(c, depth);
	civ3::direct_at<civ3::engine::movie_player_construct>(c, depth, player);
	player.window() = civ3::jgl_object_ptr(c)->window_handle_at(c, depth);
	civ3::direct_at<civ3::install::min_install>(c, depth);
	const gaddr<const char> movie = race ? ::source_literals::str_race_movie.ptr() : ::source_literals::str_victory_movie_file.ptr();
	const gaddr<char> file = direct_at<paths::scenario_resolve>(c, depth, the_scenario(c), movie, false);
	path.strcpy(Bytes(c, file));
	const civ3::JglObject graphics = *civ3::jgl_object_ptr(c);
	const auto clear = [&](civ3::Form form) {
		civ3::direct_at<civ3::engine::form_clear>(c, depth, form, 0x80000000u);
	};
	const auto fade = [&](uint32_t from, uint32_t to) {
		if (const civ3::SoundProxy music = *civ3::map_music(c)) music.set_fade_parameters_at(c, depth, from, to, 0x7d0);
	};
	civ3::direct_at<civ3::engine::pump_messages_idle>(c, depth);
	const civ3::Form form(c, screen.addr);
	clear(form);
	form.window().present_at(c, depth);
	fade(0, 0xffffffffu);
	civ3::direct_at<civ3::engine::pump_messages_idle>(c, depth);
	const auto play = [&](int32_t x, int32_t y) {
		const uint32_t sound = civ3::direct_at<civ3::engine::sound_wave_device_direct_sound>(
			c, depth, civ3::the_sound_wave_manager(c).addr);
		civ3::direct_at<civ3::engine::movie_player_play>(c, depth, player, path.ptr<const char>(), x, y, gaddr<void>{sound});
	};
	if (graphics.set_movie_mode_at(c, depth, 0x280, 0x1e0) == 0) {
		play(0, 0x3c);
		civ3::jgl_object_ptr(c)->restore_movie_mode_at(c, depth);
	} else {
		const int32_t height = civ3::the_scenario(c).screen_height(), width = civ3::the_scenario(c).screen_width();
		play((width - 0x280) / 2, (height - 0x168) / 2);
	}
	fade(0xffffffffu, 0);
	clear(form);
	if (multiplayer(c, depth)) clear(civ3::MainScreen(c, screen.addr).turn_window());
	civ3::direct_at<civ3::engine::pump_messages_idle>(c, depth);
	civ3::direct_at<civ3::engine::movie_player_destruct>(c, depth, civ3::MoviePlayer(c, player.addr));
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
	const uint32_t popup = civ3::Frame(c).local<civ3::GamePopup>(retire_popup_at).addr;
	construct_popup(c, depth, popup);
	// Retirement explicitly calls the base class's slot, even after the
	// constructor has installed the game popup's overriding table.
	using ScriptText = uint32_t(civ3::Popup, gaddr<const char>, gaddr<const char>, int32_t, uint32_t, uint32_t, uint32_t);
	const auto base_text = civ3::class_method<ScriptText>(c, CIV3_VTABLE(popup_vtable), civ3::Popup::text_slot);
	base_text.at(c, depth, civ3::Popup(c, popup), civ3::script_path(c).addr,
	             ::source_literals::str_really_retire.ptr(), -1, 0u, 0u, 0u);
	if (show(c, depth, popup) != 0) {
		Field<uint8_t> back = civ3::net::net_globals::back_to_menu(c);
		Field<int32_t> quit = civ3::quit_game(c);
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
		double best = static_cast<double>(::civ3::source_literals::float_minus_1.get());
		for (int32_t k = player_count - 1; k >= 1; --k) {
			if (k > game.last_player()) continue;
			const double s = static_cast<double>(player_at(c, k).score().get());
			if (!(best < s)) continue;
			best = s;
			winner = k;
		}
		civ3::direct_at<civ3::engine::timer_stop>(c, depth,
			civ3::EngineTimer(c, civ3::MainScreen(c, screen.addr).turn_timer().addr));
		stop_map_music(c, depth);
		const int32_t was = game.end_kind();
		game.end_kind() = Game::end_retirement;
		game.winner() = winner;
		if (was == Game::end_none) {
			if (multiplayer(c, depth)) direct_at<civ3::net::close>(c, depth);
			direct_at<victory::end>(c, depth, int32_t{Game::end_retirement}, winner);
		}
		if (quit == 0) {
			civ3::MainScreen(c, screen.addr).turn_waiting() = 0;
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
bool in_close_box(Cpu& c, uint32_t depth, civ3::VictoryScreen self, civ3::UiRect rect, int32_t x, int32_t y) {
	const int32_t top = (civ3::the_scenario(c).screen_height() - self.picture().height()) / 2 + 0xf;
	const int32_t left = (civ3::the_scenario(c).screen_width() - self.picture().width()) / 2 + 0x3cc;
	rect.left() = left;
	rect.top() = top;
	rect.right() = left + 0x2a;
	rect.bottom() = top + 0x2a;
	return civ3::platform_at<platform::rect::contains>(c, depth, rect.addr, u32(x), u32(y)) != 0;
}

} // namespace

namespace civ3::victory {

// Their frames: 0x10 bytes of the rectangle and esi.
void screen_mouse_move(rc::Cpu& c, VictoryScreen self, int32_t x, int32_t y) {
	constexpr uint32_t depth = 0x14;
	if (in_close_box(c, depth, self, Frame(c).local<UiRect>(0x10), x, y)) {
		if (self.hovered() == VictoryScreen::close_box) return;
		if (civ3::direct_at<civ3::engine::feedback_on>(c, depth)) civ3::direct_at<civ3::engine::feedback_play>(c, depth,
			::civ3::source_literals::str_mouseoverleft.ptr().addr);
		self.hovered() = VictoryScreen::close_box;
	} else {
		if (self.hovered() == -1) return;
		self.hovered() = -1;
	}
	self.form().window().refresh_at(c, depth);
}

void screen_click(rc::Cpu& c, VictoryScreen self, int32_t x, int32_t y) {
	constexpr uint32_t depth = 0x14;
	if (!in_close_box(c, depth, self, Frame(c).local<UiRect>(0x10), x, y)) return;
	civ3::direct_at<civ3::game::play_sound_effect>(c, depth, 1);
	self.done() = 1;
}

int32_t screen_key_down(rc::Cpu& c, VictoryScreen self, uint32_t, uint32_t key) {
	if (key == 0xd) {
		self.next_change() = civ3::platform_at<platform::timer::milliseconds>(c, 4);
	} else if (key == 0x1b) {
		civ3::direct_at<civ3::game::play_sound_effect>(c, 4, 1);
		self.done() = 1;
	}
	return 0;
}

} // namespace civ3::victory

// The victory screen's destructor, its deleting destructor (its vtable's
// slot 0) and its surface part's (`this` 0x274 into it).
void civ3::game::victory_screen_destruct(rc::Cpu& c, VictoryScreen self) {
	destruct_victory_screen(c, 0x14, self);
}
CIV3_ADAPTER(victory_screen_destruct, civ3::game::victory_screen_destruct);

civ3::VictoryScreen civ3::game::victory_screen_delete(rc::Cpu& c, VictoryScreen self, uint32_t flags) {
	direct_at<victory_screen_destruct>(c, 4, self);
	if (flags & 1) direct_at<crt::operator_delete>(c, 4, gaddr<void>(self.addr));
	return self;
}
CIV3_ADAPTER(victory_screen_delete, civ3::game::victory_screen_delete);

civ3::VictoryScreen civ3::game::victory_screen_part_delete(rc::Cpu& c, Surface surface, uint32_t flags) {
	return direct<victory_screen_delete>(c, VictoryScreen(c, Form::from_surface(surface).addr), flags);
}
CIV3_ADAPTER(victory_screen_part_delete, civ3::game::victory_screen_part_delete);

// The victory status screen's reset (0x00542e70), which its key and button
// slots call as they change its page: its list's part made ready (the list
// at 0x4e4c, a virtual base's at its vbtable's 8), its picker's field
// refreshed, its two sprites released and its 0x5f4 cleared; its scroll
// bar (0x5f8) reset where it lists more than 16 players, those the
// history has counted (but the barbarians) that the screen's player sees:
// all where the debug bit 4 is set outside a network game, or the flag at
// 0x208d is, else itself and those it has contact with; then the cursor
// redrawn and that flag cleared.
void civ3::game::victory_status_reset(rc::Cpu& c, VictoryStatus self) {
	const Picker picker = self.pickers()[0].picker();
	const ListBox list = picker.drop().box();
	direct<ui::list_part_prepare>(c, list.base());
	civ3::direct<civ3::ui::picker_field_refresh>(c, civ3::Picker(c, picker.addr));
	direct<engine::sprite_release>(c, self.histograph_art());
	direct<engine::sprite_release>(c, self.status_art());
	self.scroll() = 0;
	int32_t listed = 0;
	for (uint32_t k = 1; k < Player::count; ++k) {
		if (!(the_history(c).players() & (1u << k))) continue;
		const bool all = !direct<net::is_multiplayer>(c) && direct<game::has_debug_bit>(c, the_game(c), 4u);
		const uint32_t sp = u32(the_main_screen(c).screen_player());
		const uint32_t contact = player(c, sp).contact()[k];
		if (all || self.game_over() || k == sp || (contact & Player::has_contact)) ++listed;
	}
	if (listed > VictoryStatus::ranking_rows) direct<ui::scroll_bar_reset>(c, self.scroll_bar());
	direct<engine::form_reset>(c, self.form());
	self.game_over() = 0;
}
CIV3_ADAPTER(victory_status_reset, civ3::game::victory_status_reset);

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
