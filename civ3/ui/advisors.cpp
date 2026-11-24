// The advisors' screens (civ3/include/civ3/ui/advisors.h).

#include "platform/timer.h"
#include "civ3/ui/advisors.h"
#include "civ3/ui/advisor_foreign.h"

#include "civ3/crt/runtime.h"
#include "civ3/crt/strings.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/paths.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/override.h"
#include "civ3/ui/advisor_foreign.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/ui/controls.h"

#include <cstring>
#include <utility>

CIV3_HAND_WRITTEN(text_reader_construct);
CIV3_HAND_WRITTEN(text_reader_init);
CIV3_HAND_WRITTEN(text_reader_open);
CIV3_HAND_WRITTEN(text_reader_read_line);
CIV3_HAND_WRITTEN(text_reader_base_destruct);
CIV3_HAND_WRITTEN(play_sound_effect);
CIV3_HAND_WRITTEN(rand);
CIV3_HAND_WRITTEN(text_param_string);
CIV3_HAND_WRITTEN(script_line_skip);
CIV3_HAND_WRITTEN(game_wonder_built);
CIV3_HAND_WRITTEN(player_civ_adjective);
CIV3_HAND_WRITTEN(player_civ_noun);
CIV3_HAND_WRITTEN(player_leader_name);
CIV3_HAND_WRITTEN(player_third_of_relation_1);
CIV3_HAND_WRITTEN(player_trade_route_to);
CIV3_HAND_WRITTEN(player_can_import_from);
CIV3_HAND_WRITTEN(player_best_unit);
CIV3_HAND_WRITTEN(culture_compare_text);
CIV3_HAND_WRITTEN(trade_net_resource_amount);
CIV3_HAND_WRITTEN(text_param_int);
CIV3_HAND_WRITTEN(domestic_advisor_advice);
CIV3_HAND_WRITTEN(trade_advisor_advice);
CIV3_HAND_WRITTEN(military_advisor_advice);
CIV3_HAND_WRITTEN(culture_advisor_advice);
CIV3_HAND_WRITTEN(science_advisor_advice);
CIV3_HAND_WRITTEN(text_open);
CIV3_HAND_WRITTEN(text_read_line);
CIV3_HAND_WRITTEN(script_line_condition);
CIV3_HAND_WRITTEN(process_text_snippet);
CIV3_HAND_WRITTEN(string_trim_start);
CIV3_HAND_WRITTEN(text_reader_close);
CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(surface_release);
CIV3_HAND_WRITTEN(pcx_read);
CIV3_HAND_WRITTEN(sprite_from_surface);
CIV3_HAND_WRITTEN(sprite_copy_surface);
CIV3_HAND_WRITTEN(sprite_construct);
CIV3_HAND_WRITTEN(map_view_redraw_tiles);
CIV3_HAND_WRITTEN(map_view_update);
CIV3_HAND_WRITTEN(domestic_advisor_arrange);
CIV3_HAND_WRITTEN(military_advisor_arrange);
CIV3_HAND_WRITTEN(unit_rows_erase);
CIV3_HAND_WRITTEN(int_vector_construct);
CIV3_HAND_WRITTEN(unit_row_reset);
CIV3_HAND_WRITTEN(unit_rows_resize);
CIV3_HAND_WRITTEN(int_vector_destruct);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(font_get);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(window_set_bounds);
CIV3_HAND_WRITTEN(check_box_reset);
CIV3_HAND_WRITTEN(check_box_set_text);
CIV3_HAND_WRITTEN(check_box_set_checked);
CIV3_HAND_WRITTEN(scroll_bar_create);
CIV3_HAND_WRITTEN(button_set_text);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// lstrcpynA's: at most n - 1 bytes, and a NUL after them.
void copy_line(rc::Cpu& c, uint32_t to, uint32_t from, uint32_t n) {
	uint32_t k = 0;
	for (; k + 1 < n; ++k) {
		const uint8_t b = rc::rd8(c.mem, from + k);
		if (!b) break;
		rc::wr8(c.mem, to + k, b);
	}
	rc::wr8(c.mem, to + k, 0);
}

// A form's slot that gives the advisor it is (6 for none [guess]).
constexpr uint32_t advisor_slot = 0x170;

// The advisor's shown: its sound, the time it opened (at `opened_at`, with
// the byte at `quiet_at` cleared) and its word, unless the slot says 6.
void announce(rc::Cpu& c, uint32_t depth, uint32_t self, uint32_t sound, uint32_t opened_at, uint32_t quiet_at) {
	if (virtual_at(c, depth, self, advisor_slot) == 6) return;
	call_at(c, depth, civ3_play_sound_effect, {sound});
	rc::wr32(c.mem, self + opened_at, civ3::platform_at<platform::timer::milliseconds>(c, depth));
	rc::wr8(c.mem, self + quiet_at, 0);
	direct_at<advisor_advice>(c, depth, AdvisorWords(c, globals::advisor_words),
	                          static_cast<int32_t>(virtual_at(c, depth, self, advisor_slot)));
}

// A section of Text\labels.txt, where it opens, read a line at a time
// into `lines` buffers of 0x104 bytes from `at`.
void read_section(rc::Cpu& c, uint32_t depth, uint32_t reader, uint32_t name, uint32_t at, uint32_t lines) {
	const uint32_t labels = direct_at<paths::scenario_resolve>(
	    c, depth, Scenario(c, globals::scenario), gaddr<const char>(rc::rd32(c.mem, globals::labels_file)), true).addr;
	if (method_at(c, depth, civ3_text_reader_open, reader, {labels, name})) return;
	for (uint32_t k = 0; k < lines; ++k)
		copy_line(c, at + 0x104 * k, method_at(c, depth, civ3_text_reader_read_line, reader), 0x104);
}

void destruct_reader(rc::Cpu& c, uint32_t depth, uint32_t reader) {
	Field<uint32_t>(c.mem, reader) = globals::text_reader_vtable;
	method_at(c, depth, civ3_text_reader_base_destruct, reader);
}

// A button shown (its slot 4, with 0) or hidden (8).
void show_button(rc::Cpu& c, uint32_t depth, uint32_t button, bool shown) {
	if (shown)
		virtual_at(c, depth, button, 4, {0});
	else
		virtual_at(c, depth, button, 8);
}

// A picture read where the scenario resolves `name`, of the palette's
// `mode`.
void read_picture(rc::Cpu& c, uint32_t depth, uint32_t surface, uint32_t name, uint32_t mode) {
	const uint32_t path =
	    direct_at<paths::scenario_resolve>(c, depth, Scenario(c, globals::scenario), gaddr<const char>(name), true).addr;
	method_at(c, depth, civ3_pcx_read, surface, {path, 0, 0, 0x100, mode});
}

// A sprite made in a block of the heap, or none.
uint32_t new_sprite(rc::Cpu& c, uint32_t depth) {
	const uint32_t sprite = direct_at<crt::operator_new>(c, depth, 0x2cu).addr;
	return sprite ? method_at(c, depth, civ3_sprite_construct, sprite) : 0;
}

// An array of three sprites in a block of the heap (its count before it),
// or none.
uint32_t new_sprites(rc::Cpu& c, uint32_t depth) {
	const uint32_t block = direct_at<crt::operator_new>(c, depth, 0x88u).addr;
	if (!block) return 0;
	rc::wr32(c.mem, block, 3);
	direct_at<crt::eh_vector_constructor_iterator>(c, depth, gaddr<void>(block + 4), 0x2cu, 3,
	                                               entries::sprite_construct, entries::sprite_destruct);
	return block + 4;
}

} // namespace

void advisors_evaluate(rc::Cpu& c, AdvisorsForm self, uint32_t line, gaddr<int32_t> advisor, gaddr<int32_t> mood) {
	// Its frame's 0xc bytes and four registers saved.
	constexpr uint32_t depth = 0x1c;
	if (advisor.addr) Field<int32_t>(c.mem, advisor.addr) = 0;
	if (mood.addr) Field<int32_t>(c.mem, mood.addr) = 0;
	bool named = false, moody = false;
	// The first of `count` texts at `at` that the line starts with, case
	// aside: the line past it and its spaces, its index kept at `out`.
	const auto match = [&](uint32_t at, int32_t count, bool& found, gaddr<int32_t> out) {
		for (int32_t k = 0; line && !found && k < count; ++k) {
			const uint32_t text = at + u32(k) * 0x104;
			const auto n = static_cast<uint32_t>(std::strlen(ptr(c, text)));
			if (!crt::starts_ignoring_case(c, line, text, n)) continue;
			found = true;
			line += n;
			call_at(c, depth, civ3_string_trim_start, {line});
			if (out.addr) Field<int32_t>(c.mem, out.addr) = k;
		}
	};
	for (int32_t pass = 0; line && !(named && moody) && pass < 2; ++pass) {
		match(self.tab_names().addr, 6, named, advisor);
		match(self.mood_names().addr, 4, moody, mood);
	}
}

void advisor_say(rc::Cpu& c, AdvisorWords self, int32_t other) {
	Field<int32_t>(c.mem, globals::advice_value) = 0;
	self.trade_word().bytes()[0] = 0;
	do {
		if (++self.kind() > 10) self.kind() = 0;
	} while (!direct_at<foreign_advisor_word>(c, 0xc, self, self.trade_word().addr, other));
}

void advisor_say_key(rc::Cpu& c, AdvisorWords self, int32_t advisor, uint32_t name) {
	if (advisor == 6) return;
	constexpr uint32_t depth = 4;
	const uint32_t word = self.words()[u32(advisor)].addr;
	rc::wr8(c.mem, word, 0);
	const uint32_t script = direct_at<paths::scenario_resolve>(
	    c, depth, Scenario(c, globals::scenario), gaddr<const char>(rc::rd32(c.mem, globals::script_file)), true).addr;
	if (call_at(c, depth, civ3_text_open, {script, name})) return;
	call_at(c, depth, civ3_text_read_line);
	call_at(c, depth, civ3_process_text_snippet, {rc::rd32(c.mem, globals::prefs_value), word});
}

// The section `name` of the script, read where it opens, its lines (past
// a leading '#') walked for the first one whose condition is not one
// (script_line_condition gives -1) and that one's text made `into`; the
// conditions' values kept (advice_value) from advisors_evaluate's second
// result (at `value_at`, its first at `other_at`), with the line's parse
// position at `line_at`. Whether the section opened.
bool advisor_say_script(rc::Cpu& c, uint32_t depth, uint32_t name, uint32_t into, uint32_t line_at, uint32_t other_at,
                        uint32_t value_at) {
	const uint32_t prefs = globals::prefs_value;
	const uint32_t script = direct_at<paths::scenario_resolve>(
	    c, depth, Scenario(c, globals::scenario), gaddr<const char>(rc::rd32(c.mem, globals::script_file)), true).addr;
	if (call_at(c, depth, civ3_text_open, {script, name})) return false;
	call_at(c, depth, civ3_text_read_line);
	for (;;) {
		if (rc::rd8(c.mem, rc::rd32(c.mem, prefs)) == '#') rc::wr32(c.mem, prefs, rc::rd32(c.mem, prefs) + 1);
		rc::wr32(c.mem, line_at, rc::rd32(c.mem, prefs));
		const auto kind = static_cast<int32_t>(call_at(c, depth, civ3_script_line_condition, {line_at}));
		if (kind == -1) {
			call_at(c, depth, civ3_process_text_snippet, {rc::rd32(c.mem, prefs), into});
			return true;
		}
		if (kind == 0) {
			method_at(c, depth, civ3_advisors_evaluate, globals::advisors, {rc::rd32(c.mem, line_at), other_at, value_at});
			Field<int32_t>(c.mem, globals::advice_value) = Field<int32_t>(c.mem, value_at).get();
		}
		rc::wr32(c.mem, prefs, rc::rd32(c.mem, prefs) - 1);
		call_at(c, depth, civ3_text_read_line);
	}
}

// The section `name` of the script, its lines (past a leading '#')
// skipped while script_line_skip says so, the next one's text made `into`.
void advisor_say_skipping(rc::Cpu& c, uint32_t depth, uint32_t self, uint32_t name, uint32_t into) {
	const uint32_t prefs = globals::prefs_value;
	const uint32_t script = direct_at<paths::scenario_resolve>(
	    c, depth, Scenario(c, globals::scenario), gaddr<const char>(rc::rd32(c.mem, globals::script_file)), true).addr;
	if (call_at(c, depth, civ3_text_open, {script, name})) return;
	call_at(c, depth, civ3_text_read_line);
	const auto line = [&] {
		if (rc::rd8(c.mem, rc::rd32(c.mem, prefs)) == '#') rc::wr32(c.mem, prefs, rc::rd32(c.mem, prefs) + 1);
		return rc::rd32(c.mem, prefs);
	};
	while (static_cast<uint8_t>(method_at(c, depth, civ3_script_line_skip, self, {line()}))) {
		rc::wr32(c.mem, prefs, rc::rd32(c.mem, prefs) - 1);
		call_at(c, depth, civ3_text_read_line);
	}
	call_at(c, depth, civ3_process_text_snippet, {rc::rd32(c.mem, prefs), into});
}

namespace {

// A civilization's name (Civilization::get_name_slot) or leader's title.
uint32_t race_text(rc::Cpu& c, uint32_t depth, int32_t p, uint32_t slot) {
	const uint32_t race = rc::rd32(c.mem, globals::scenario_civilizations) +
	                      u32(player(c, p).race()) * sizeof(biq::Civilization::Layout);
	return virtual_at(c, depth, race, slot);
}

} // namespace

bool foreign_advisor_word(rc::Cpu& c, AdvisorWords self, uint32_t text, int32_t other) {
	// The scripts' parse position and their conditions' results, and a
	// pronoun's buffer, where the original's frame has them; the calls go
	// below it.
	constexpr uint32_t depth = 0x120;
	const uint32_t frame = c.esp - depth;
	const uint32_t line_at = frame + 0x14, other_at = frame + 0x18, value_at = frame + 0x1c, pronoun = frame + 0x20;
	const auto me = [&] { return static_cast<int32_t>(rc::rd32(c.mem, globals::screen_player)); };
	const auto param = [&](uint32_t index, uint32_t s) { call_at(c, depth, civ3_text_param_string, {index, s, ~0u, ~0u}); };
	const auto adjective = [&](int32_t p) { return method_at(c, depth, civ3_player_civ_adjective, player(c, p).addr); };
	const auto skipping = [&](uint32_t name) {
		advisor_say_skipping(c, depth, self.addr, name, text);
		return true;
	};
	const auto script = [&](uint32_t name) {
		advisor_say_script(c, depth, name, text, line_at, other_at, value_at);
		return true;
	};
	// The more, the less or the same of a count of the two players': the
	// other's at least `more_n / more_d` of the player's, at most `less_n /
	// less_d`, or between.
	const auto compare = [&](int32_t mine, int32_t theirs, int32_t more_n, int32_t more_d, int32_t less_n, int32_t less_d,
	                         uint32_t more, uint32_t less, uint32_t equal, bool conditions) {
		uint32_t name = equal;
		if (theirs >= mine * more_n / more_d)
			name = more;
		else if (theirs <= mine * less_n / less_d)
			name = less;
		param(0, adjective(other));
		return conditions ? script(name) : skipping(name);
	};
	const Player them = player(c, other);
	switch (self.kind()) {
	case 0: // a player not met, one who broke its word, or one who betrayed
		if (!(player(c, me()).contact()[u32(other)] & 1)) return skipping(globals::str_dipl_foreign_have_not_met);
		if (player(c, me()).relations()[u32(other)][1] > 0) {
			param(0, method_at(c, depth, civ3_player_leader_name, them.addr));
			param(1, method_at(c, depth, civ3_player_leader_possessive, them.addr, {pronoun, 0xa}));
			return skipping(globals::str_dipl_foreign_liar);
		} else {
			const auto betrayed = static_cast<int32_t>(
			    method_at(c, depth, civ3_player_third_of_relation_1, them.addr, {u32(me())}));
			if (betrayed == -1) return false;
			param(0, method_at(c, depth, civ3_player_leader_name, them.addr));
			param(1, method_at(c, depth, civ3_player_civ_noun, player(c, betrayed).addr));
			return skipping(globals::str_dipl_foreign_betrayal);
		}
	case 1: { // a trade of the two: what one has to spare that the other
		      // lacks, or what the other can import
		if (!static_cast<uint8_t>(method_at(c, depth, civ3_player_trade_route_to, player(c, me()).addr, {u32(other), 1})))
			return false;
		int32_t count = 0;
		const int32_t way = static_cast<int32_t>(call_at(c, depth, civ3_rand)) % 3;
		const int32_t from = way == 1 ? other : me(), to = way == 1 ? me() : other;
		const auto goods = [&] { return Field<int32_t>(c.mem, globals::scenario_good_count).get(); };
		const auto amount = [&](int32_t g) {
			return static_cast<int32_t>(
			    method_at(c, depth, civ3_trade_net_resource_amount, globals::trade_advisor, {u32(g), u32(from), u32(to)}));
		};
		if (goods() <= 0) return false;
		for (int32_t g = 0; g < goods(); ++g)
			if (amount(g) > 1) ++count;
		if (!count) return false;
		int32_t pick = static_cast<int32_t>(call_at(c, depth, civ3_rand)) % count;
		const auto good_name = [&](int32_t g) {
			return Ptr<biq::Resource>(c.mem, globals::scenario_goods)[u32(g)].name().addr;
		};
		if (goods() <= 0) return false;
		for (int32_t g = 0; g < goods(); ++g) {
			if (amount(g) <= 1) continue;
			if (way == 2 && !static_cast<uint8_t>(method_at(c, depth, civ3_player_can_import_from, them.addr,
			                                                {u32(me()), u32(g), 0, 0, 1})))
				continue;
			if (pick) {
				--pick;
				continue;
			}
			if (way == 2) {
				const int32_t n = amount(g);
				param(0, method_at(c, depth, civ3_player_civ_noun, them.addr));
				param(1, good_name(g));
				call_at(c, depth, civ3_text_param_int, {0, u32(n)});
				return skipping(globals::str_dipl_trade_has_route_surplus);
			}
			param(0, method_at(c, depth, civ3_player_civ_noun, them.addr));
			param(1, good_name(g));
			return skipping(way == 1 ? globals::str_dipl_trade_has_route_them : globals::str_dipl_trade_has_route);
		}
		return false;
	}
	case 2: // the two militaries
		return compare(player(c, me()).military_unit_count(), them.military_unit_count(), 4, 3, 2, 3,
		               globals::str_dipl_military_more, globals::str_dipl_military_less, globals::str_dipl_military_equal,
		               false);
	case 3: // the two sciences [guess: their technologies' counts]
		return compare(player(c, me()).tech_count(), them.tech_count(), 5, 4, 3, 4, globals::str_dipl_science_more,
		               globals::str_dipl_science_less, globals::str_dipl_science_equal, true);
	case 4: // the two cultures
		param(0, method_at(c, depth, civ3_culture_compare_text, globals::unknown_00a2a7e8,
		                   {u32(them.culture().total()), u32(player(c, me()).culture().total())}));
		param(1, adjective(other));
		return script(globals::str_dipl_cultural);
	case 5: { // the other's best unit
		const auto best = static_cast<int32_t>(method_at(c, depth, civ3_player_best_unit, them.addr));
		if (best == -1) return false;
		param(0, adjective(other));
		param(1, Ptr<biq::UnitType>(c.mem, globals::scenario_unit_types)[u32(best)].name().addr);
		return script(globals::str_dipl_best_unit);
	}
	case 6: // its acts of aggression, at peace
		if (player(c, me()).at_war()[u32(other)]) return false;
		if (player(c, me()).relations()[u32(other)][5] <= 0) return false;
		param(0, adjective(other));
		return script(globals::str_dipl_act_of_aggression);
	case 7: { // the other's culture against the player's, with the
		      // condition's value turned over (0 and 2 swapped) and 0 unless
		      // the player's is below three quarters of the other's
		param(0, method_at(c, depth, civ3_culture_compare_text, globals::unknown_00a2a7e8,
		                   {u32(player(c, me()).culture().total()), u32(them.culture().total())}));
		param(1, adjective(other));
		advisor_say_script(c, depth, globals::str_dipl_their_cultural, text, line_at, other_at, value_at);
		Field<int32_t> value(c.mem, globals::advice_value);
		if (value.get() == 0)
			value = 2;
		else if (value.get() == 2)
			value = 0;
		if (static_cast<int32_t>(u32(player(c, me()).culture().total()) * 4) >=
		    static_cast<int32_t>(u32(them.culture().total()) * 3))
			value = 0;
		return true;
	}
	case 8: // the other's science
		return compare(player(c, me()).tech_count(), them.tech_count(), 5, 4, 3, 4,
		               globals::str_dipl_their_science_less, globals::str_dipl_their_science_more,
		               globals::str_dipl_their_science_equal, true);
	case 9: { // the player's best unit, which the other fears
		const auto best = static_cast<int32_t>(method_at(c, depth, civ3_player_best_unit, player(c, me()).addr));
		if (best == -1) return false;
		param(0, adjective(other));
		param(1, Ptr<biq::UnitType>(c.mem, globals::scenario_unit_types)[u32(best)].name().addr);
		return script(globals::str_dipl_fear);
	}
	default:
		return false;
	}
}

bool advisor_quip(rc::Cpu& c, AdvisorWords self, int32_t advisor) {
	// The locals, where the original's frame has them: the city the
	// military quip saw last [guess] (read before it is set, as the
	// original does), the scripts' parse position and their conditions'
	// results, and the time; the calls go below it.
	constexpr uint32_t depth = 0x58;
	const uint32_t frame = c.esp - depth;
	const uint32_t city_at = frame + 0x10, line_at = frame + 0x18, time_at = frame + 0x48;
	const auto words = [&](int32_t k) { return self.addr + 0x108 + 0x100 * u32(k); };
	const auto rand = [&] { return static_cast<int32_t>(call_at(c, depth, civ3_rand)); };
	const auto me = [&] { return static_cast<int32_t>(rc::rd32(c.mem, globals::screen_player)); };
	// One time in 500.
	if (static_cast<int16_t>(rand() % 500) != 0) return false;
	bool said = false;
	// The quips, from one of eight by rand, then each after it, until one is
	// said; the eighth (0), the advisor's angry default, always is.
	int32_t quip = (rand() % 8) & 0xffff;
	uint32_t city = rc::rd32(c.mem, city_at);
	const auto in_game = [&](int32_t p) { return (the_game(c).player_bits() & (1u << (player(c, p).id() & 31))) != 0; };
	const auto met = [&](int32_t p) { return (player(c, me()).contact()[u32(p)] & 1) != 0; };
	const IdList cities = the_city_list(c);
	for (;;) {
		switch (quip) {
		case 1: { // asleep: between 23 and 6 o'clock
			civ3::platform_at<platform::timer::local_time>(c, depth, time_at);
			const uint16_t hour = rc::rd16(c.mem, time_at + 8);
			if (hour >= 0x17 || hour <= 6) {
				advisor_say_skipping(c, depth, self.addr, globals::str_quip_timesleep, words(advisor));
				said = true;
			}
			break;
		}
		case 2: // the cultural advisor's mystery
			if (advisor != 4) break;
			advisor_say_skipping(c, depth, self.addr, globals::str_quip_mysterious, words(4));
			said = true;
			break;
		case 3: // the foreign advisor on another civilization the player has met
			if (advisor != 3) break;
			for (int32_t p = (rand() % 32) & 0xffff, k = 0; !said && k < 32; ++k) {
				p = (p + 1) % 32;
				if (!in_game(p) || p == me() || p == 0 || !met(p)) continue;
				call_at(c, depth, civ3_text_param_string, {0, race_text(c, depth, me(), biq::Civilization::get_name_slot), ~0u, ~0u});
				call_at(c, depth, civ3_text_param_string, {1, race_text(c, depth, p, biq::Civilization::get_name_slot), ~0u, ~0u});
				advisor_say_skipping(c, depth, self.addr, globals::str_quip_goodevil, words(3));
				said = true;
			}
			break;
		case 4: { // the military advisor on a wonder that is built, or one of
		          // the player's cities has, and is not obsolete for the last
		          // city seen
			if (advisor != 2) break;
			const auto buildings = Ptr<biq::Building>(c.mem, globals::scenario_buildings);
			for (int32_t b = 0; !said && b < Field<int32_t>(c.mem, globals::scenario_building_count).get(); ++b) {
				if (city && direct_at<cities::improvement_obsolete>(c, depth, City(c, city), b)) continue;
				const biq::Building rec = buildings[u32(b)];
				if (!(rec.wonder_flags() & 0x100)) continue;
				if ((rec.characteristics() & 4) == 4) {
					if (static_cast<uint8_t>(method_at(c, depth, civ3_game_wonder_built, globals::game, {u32(b)}))) said = true;
				} else if ((rec.characteristics() & 8) == 8) {
					for (int32_t id = 0; id <= cities.last(); ++id) {
						city = cities.object(id);
						if (city && City(c, city).owner() == u32(me()) &&
						    direct_at<cities::has_improvement>(c, depth, City(c, city), b, true))
							said = true;
					}
				}
			}
			if (!said) break;
			advisor_say_script(c, depth, globals::str_quip_militarynuke, words(advisor), line_at, frame + 0x34, frame + 0x20);
			break;
		}
		case 5: // the domestic advisor on a city of the player's in disorder
			if (advisor != 0) break;
			for (int32_t id = 0; !said && id <= cities.last(); ++id) {
				city = cities.object(id);
				if (!city || City(c, city).owner() != u32(me()) || !(City(c, city).status() & 1)) continue;
				call_at(c, depth, civ3_text_param_string, {0, city + 0x1e0, ~0u, ~0u});
				advisor_say_script(c, depth, globals::str_quip_disordernews, words(0), line_at, frame + 0x38, frame + 0x24);
				said = true;
			}
			break;
		case 6: // the science advisor's carrot
			if (advisor != 5) break;
			advisor_say_script(c, depth, globals::str_quip_carrot, words(5), line_at, frame + 0x3c, frame + 0x28);
			said = true;
			break;
		case 7: // the trade advisor angry
			if (advisor != 1) break;
			advisor_say_script(c, depth, globals::str_quip_advisorangry, words(1), line_at, frame + 0x40, frame + 0x2c);
			said = true;
			break;
		default: // an advisor's default, on the player's civilization
			call_at(c, depth, civ3_text_param_string,
			        {0, race_text(c, depth, me(), biq::Civilization::get_leader_title), ~0u, ~0u});
			advisor_say_script(c, depth, globals::str_quip_advisorranddef, words(advisor), line_at, frame + 0x44, frame + 0x30);
			said = true;
			break;
		}
		rc::wr32(c.mem, city_at, city);
		if (said) return true;
		quip = (quip + 1) % 8;
	}
}

void advisor_advice(rc::Cpu& c, AdvisorWords self, int32_t advisor) {
	if (advisor == 6) return;
	// The line's parse position and the condition's two results [guess],
	// where the original's frame has them (the first in the argument's
	// slot, which thiscall pops); the calls go below it.
	constexpr uint32_t depth = 0x18;
	const uint32_t line_at = c.esp + 4, value_at = c.esp - 8, other_at = c.esp - 4;
	const uint32_t text = self.addr + 0x108 + 0x100 * u32(advisor);
	rc::wr8(c.mem, text, 0);
	Field<int32_t>(c.mem, globals::advice_value) = 0;
	// How many of each advisor's words it says before starting over.
	static constexpr int32_t limits[] = {5, 6, 4, 1, 6, 3};
	static const rc::HostFn words[] = {civ3_domestic_advisor_advice, civ3_trade_advisor_advice,
	                                   civ3_military_advisor_advice, nullptr,
	                                   civ3_culture_advisor_advice, civ3_science_advisor_advice};
	const uint32_t prefs = globals::prefs_value;
	for (;;) {
		if (direct_at<advisor_quip>(c, depth, self, advisor)) return;
		Field<int32_t> said(c.mem, self.addr + 0x708 + 4 * u32(advisor));
		said = said.get() + 1;
		const bool known = advisor >= 0 && advisor <= 5;
		if (said.get() > (known ? limits[advisor] : 0)) said = 0;
		if (!known) return;
		bool done;
		if (advisor != 3) {
			done = static_cast<uint8_t>(method_at(c, depth, words[advisor], self.addr, {text}));
		} else {
			// The foreign advisor: a word of its own where one waits; else,
			// the first time round, its text of the player's rank, or the
			// line of FOREIGNADVICERANK in the script whose condition holds.
			if (const uint32_t pending = method_at(c, depth, civ3_foreign_advisor_first_spoken, globals::foreign_advisor)) {
				method_at(c, depth, civ3_foreign_advice_text, globals::foreign_advisor,
				          {pending, method_at(c, depth, civ3_foreign_advisor_next_word_kind, globals::foreign_advisor)});
				return;
			}
			done = false;
			if (!rc::rd32(c.mem, self.addr + 0x714)) {
				done = true;
				if (!static_cast<uint8_t>(method_at(c, depth, civ3_foreign_advice_text, globals::foreign_advisor, {~0u, 0}))) {
					const uint32_t script = direct_at<paths::scenario_resolve>(
					    c, depth, Scenario(c, globals::scenario), gaddr<const char>(rc::rd32(c.mem, globals::script_file)),
					    true).addr;
					if (!call_at(c, depth, civ3_text_open, {script, globals::str_foreign_advice_rank})) {
						call_at(c, depth, civ3_text_read_line);
						for (;;) {
							if (rc::rd8(c.mem, rc::rd32(c.mem, prefs)) == '#') rc::wr32(c.mem, prefs, rc::rd32(c.mem, prefs) + 1);
							rc::wr32(c.mem, line_at, rc::rd32(c.mem, prefs));
							const auto kind = static_cast<int32_t>(call_at(c, depth, civ3_script_line_condition, {line_at}));
							if (kind == -1) {
								call_at(c, depth, civ3_process_text_snippet, {rc::rd32(c.mem, prefs), text});
								break;
							}
							if (kind == 0) {
								method_at(c, depth, civ3_advisors_evaluate, globals::advisors,
								          {rc::rd32(c.mem, line_at), other_at, value_at});
								Field<int32_t>(c.mem, globals::advice_value) = Field<int32_t>(c.mem, value_at).get();
							}
							rc::wr32(c.mem, prefs, rc::rd32(c.mem, prefs) - 1);
							call_at(c, depth, civ3_text_read_line);
						}
					}
				}
			}
		}
		if (done) return;
	}
}

bool trade_advisor_show(rc::Cpu& c, uint32_t self) {
	// The text reader, where the original's frame has it; the calls go
	// below it.
	constexpr uint32_t depth = 0x238;
	const uint32_t reader = c.esp - 0x228;
	method_at(c, depth, civ3_text_reader_construct, reader);
	method_at(c, depth, civ3_text_reader_init, reader, {0x104});
	read_section(c, depth, reader, globals::str_trade_advisor, self + 0x5b8, 0x17);
	read_section(c, depth, reader, globals::str_trade_advisor_buttons, self + 0x1d14, 4);
	announce(c, depth, self, 0x15, 0x5ac, 0x57c);
	virtual_at(c, depth, self, advisor_slot);
	virtual_at(c, depth, self + 0x22e8, 4, {0});
	const bool shown = rc::rd8(c.mem, self + 0x22e5) == 0;
	destruct_reader(c, depth, reader);
	return shown;
}

bool science_advisor_show(rc::Cpu& c, uint32_t self) {
	// The text reader, where the original's frame has it; the calls go
	// below it.
	constexpr uint32_t depth = 0x238;
	const uint32_t reader = c.esp - 0x228;
	method_at(c, depth, civ3_text_reader_construct, reader);
	method_at(c, depth, civ3_text_reader_init, reader, {0x104});
	read_section(c, depth, reader, globals::str_soren_advisor, self + 0x5b8, 0xe);
	read_section(c, depth, reader, globals::str_soren_advisor_buttons, self + 0x13f0, 4);
	method_at(c, depth, civ3_text_reader_close, reader);
	announce(c, depth, self, 0x15, 0x5ac, 0x57c);
	virtual_at(c, depth, self, advisor_slot);
	// The other players in the game, whose pages its arrows turn [guess]:
	// the first shown (0x25dc) and their list (0x25e0, as many as 0x25de).
	Field<int16_t> first(c.mem, self + 0x25dc), count(c.mem, self + 0x25de);
	first = 0;
	count = 0;
	const int32_t me = static_cast<int32_t>(rc::rd32(c.mem, globals::screen_player));
	for (int32_t p = 1; p < 32; ++p) {
		if (!(the_game(c).player_bits() & (1u << (player(c, p).id() & 31))) || p == me) continue;
		rc::wr16(c.mem, self + 0x25e0 + 2 * u32(count.get()), static_cast<uint16_t>(p));
		count = static_cast<int16_t>(count.get() + 1);
	}
	show_button(c, depth, self + 0x1ed4, first.get() != 0);
	show_button(c, depth, self + 0x1800, first.get() + 8 < count.get());
	destruct_reader(c, depth, reader);
	return true;
}

bool culture_advisor_show(rc::Cpu& c, uint32_t self) {
	// The picture's surface and the text reader, where the original's frame
	// has them; the calls go below it.
	constexpr uint32_t depth = 0x4f0;
	const uint32_t surface = c.esp - 0x2c4, reader = c.esp - 0x4e0;
	method_at(c, depth, civ3_surface_construct, surface);
	method_at(c, depth, civ3_text_reader_construct, reader);
	method_at(c, depth, civ3_map_view_redraw_tiles, rc::rd32(c.mem, self + 0x5c40), {0});
	method_at(c, depth, civ3_map_view_update, rc::rd32(c.mem, self + 0x5c40));
	announce(c, depth, self, 0x15, 0x5ac, 0x57c);
	virtual_at(c, depth, self, advisor_slot);
	// Its labels and art, unless it has them (0x31c9): the city view's
	// button's three pictures (an array of the heap, 0x5c3c), the arrow's
	// dot (0x5c34) and the meter (0x5c38).
	if (!rc::rd8(c.mem, self + 0x31c9)) {
		method_at(c, depth, civ3_text_reader_init, reader, {0x104});
		read_section(c, depth, reader, globals::str_culture_advisor, self + 0x5b8, 0x1e);
		read_section(c, depth, reader, globals::str_culture_advisor_buttons, self + 0x2430, 4);
		rc::wr32(c.mem, self + 0x5c3c, new_sprites(c, depth));
		read_picture(c, depth, surface, globals::str_art_advisor_cityview_icon, 2);
		for (int32_t k = 0, x = 1; x < 0x70; ++k, x += 0x25)
			method_at(c, depth, civ3_sprite_from_surface, rc::rd32(c.mem, self + 0x5c3c) + 0x2c * u32(k),
			          {surface, u32(x), 1, 0x24, 0x1a, 1, 1});
		rc::wr32(c.mem, self + 0x5c34, new_sprite(c, depth));
		read_picture(c, depth, surface, globals::str_art_arrowdot, 1);
		method_at(c, depth, civ3_sprite_copy_surface, rc::rd32(c.mem, self + 0x5c34), {surface, 0, 0, 0x32, 0xd, 1, 1});
		rc::wr32(c.mem, self + 0x5c38, new_sprite(c, depth));
		read_picture(c, depth, surface, globals::str_art_cultureometer, 1);
		method_at(c, depth, civ3_sprite_copy_surface, rc::rd32(c.mem, self + 0x5c38), {surface, 1, 1, 0x49, 0xd, 1, 1});
		method_at(c, depth, civ3_surface_release, surface);
	}
	// The city view's button, made anew with its pictures and hidden, shown
	// but in the game set-up's 0x1a72; and the other button (0x53f0) shown.
	const Button city_view(c, self + 0x4d1c);
	direct_at<button_create>(c, depth, city_view, gaddr<const char>(0), 0, 0x38e, 0xfd, 0x24, 0x1a, gaddr<void>(self), 0u);
	const uint32_t icons = rc::rd32(c.mem, self + 0x5c3c);
	for (uint32_t k = 0; k < 3; ++k) city_view.images()[k] = icons + 0x2c * k;
	show_button(c, depth, city_view.addr, false);
	show_button(c, depth, self + 0x53f0, true);
	show_button(c, depth, city_view.addr, !Field<uint8_t>(c.mem, globals::game_setup_unknown_1a72));
	const bool shown = rc::rd8(c.mem, self + 0x31c9) == 0;
	destruct_reader(c, depth, reader);
	method_at(c, depth, civ3_surface_destruct, surface);
	return shown;
}

bool domestic_advisor_show(rc::Cpu& c, uint32_t self) {
	// The picture's surface and the text reader, where the original's frame
	// has them; the calls go below it.
	constexpr uint32_t depth = 0x4ec;
	const uint32_t surface = c.esp - 0x2c4, reader = c.esp - 0x4e0;
	method_at(c, depth, civ3_surface_construct, surface);
	method_at(c, depth, civ3_text_reader_construct, reader);
	announce(c, depth, self, 0x15, 0x5ac, 0x57c);
	virtual_at(c, depth, self, advisor_slot);
	// Its labels and art, unless it has them (0x7c04): the plus's and the
	// minus's three pictures each (arrays of the heap, 0x59cc and 0x59c8),
	// and the three buttons' (0x459c, from one picture read anew for each).
	if (!rc::rd8(c.mem, self + 0x7c04)) {
		method_at(c, depth, civ3_text_reader_init, reader, {0x104});
		read_section(c, depth, reader, globals::str_domestic_advisor, self + 0x5b8, 0x37);
		method_at(c, depth, civ3_text_reader_close, reader);
		rc::wr32(c.mem, self + 0x59cc, new_sprites(c, depth));
		rc::wr32(c.mem, self + 0x59c8, new_sprites(c, depth));
		read_picture(c, depth, surface, globals::str_art_domestic_plusminus, 2);
		for (int32_t k = 0, x = 1; x < 0x25; ++k, x += 0xc) {
			method_at(c, depth, civ3_sprite_from_surface, rc::rd32(c.mem, self + 0x59cc) + 0x2c * u32(k),
			          {surface, u32(x), 2, 0xc, 6, 1, 1});
			method_at(c, depth, civ3_sprite_from_surface, rc::rd32(c.mem, self + 0x59c8) + 0x2c * u32(k),
			          {surface, u32(x), 9, 0xc, 0xc, 1, 1});
		}
		method_at(c, depth, civ3_surface_release, surface);
		for (uint32_t k = 0, y = 0; y < 0x4e; ++k, y += 0x1a) {
			const uint32_t at = self + 0x459c + 4 * k;
			rc::wr32(c.mem, at, new_sprite(c, depth));
			read_picture(c, depth, surface, globals::str_art_domestic_button, 2);
			method_at(c, depth, civ3_sprite_from_surface, rc::rd32(c.mem, at), {surface, 0, y, 0x92, 0x1a, 1, 1});
			method_at(c, depth, civ3_surface_release, surface);
		}
	}
	method_at(c, depth, civ3_domestic_advisor_arrange, self);
	for (const uint32_t at : {0x59d0u, 0x6778u, 0x60a4u, 0x6e4cu, 0x7520u}) show_button(c, depth, self + at, true);
	const bool shown = rc::rd8(c.mem, self + 0x7c04) == 0;
	destruct_reader(c, depth, reader);
	method_at(c, depth, civ3_surface_destruct, surface);
	return shown;
}

bool military_advisor_show(rc::Cpu& c, uint32_t self) {
	// The picture's surface, the text reader, and a row and its allocator's
	// byte, where the original's frame has them; the calls go below it.
	constexpr uint32_t depth = 0x510;
	const uint32_t surface = c.esp - 0x2c4, reader = c.esp - 0x4e0, row = c.esp - 0x4fc, allocator = c.esp - 0x4fd;
	method_at(c, depth, civ3_surface_construct, surface);
	method_at(c, depth, civ3_text_reader_construct, reader);
	// The navigation's three arrows.
	read_picture(c, depth, surface, globals::str_art_military_nav, 2);
	for (uint32_t k = 0; k < 3; ++k)
		method_at(c, depth, civ3_sprite_from_surface, self + 0x10160 + 0x2c * k, {surface, 0xc * k, 0xc, 0xc, 0x15, 1, 1});
	method_at(c, depth, civ3_text_reader_init, reader, {0x104});
	read_section(c, depth, reader, globals::str_military_advisor, self + 0x5f8, 0x26);
	read_section(c, depth, reader, globals::str_military_advisor_buttons, self + 0x2c90, 8);
	method_at(c, depth, civ3_map_view_redraw_tiles, rc::rd32(c.mem, self + 0x3600), {0});
	method_at(c, depth, civ3_map_view_update, rc::rd32(c.mem, self + 0x3600));
	// The player it shows (0x35c4): kept while in the game, else the first
	// other player in it that the player has met, or any outside a network
	// game with the debug bits' 4.
	Field<int32_t> shown(c.mem, self + 0x35c4);
	rc::wr32(c.mem, self + 0x28d38, 2);
	const auto in_game = [&](int32_t p) { return (the_game(c).player_bits() & (1u << (player(c, p).id() & 31))) != 0; };
	if (shown.get() != -1 && !in_game(shown.get())) shown = -1;
	if (shown.get() == -1) {
		const auto multiplayer = [&] { return static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer)) != 0; };
		const auto debug = [&] {
			Game game = the_game(c);
			if (multiplayer()) game.debug_bits() &= ~0x0cu;
			return (game.debug_bits() & 4) == 4;
		};
		for (int32_t p = 1; p < 32; ++p) {
			const int32_t me = static_cast<int32_t>(rc::rd32(c.mem, globals::screen_player));
			if (!in_game(p) || p == me) continue;
			if ((player(c, me).contact()[u32(p)] & 1) || (!multiplayer() && debug())) {
				shown = p;
				break;
			}
		}
	}
	method_at(c, depth, civ3_military_advisor_arrange, self);
	announce(c, depth, self, 0x15, 0x5ac, 0x57c);
	virtual_at(c, depth, self, advisor_slot);
	show_button(c, depth, self + 0x3604, true);
	rc::wr32(c.mem, self + 0x5f4, 0);
	rc::wr32(c.mem, self + 0x5f0, 0);
	// Its two tables of the unit types, emptied and made a row per type
	// anew.
	for (const uint32_t at : {0x5b8u, 0x5d4u}) {
		const uint32_t rows = self + at;
		const uint32_t first = rc::rd32(c.mem, rows + 4), last = rc::rd32(c.mem, rows + 8);
		rc::wr32(c.mem, rows + 0x14, 0);
		rc::wr32(c.mem, rows + 0x18, ~0u);
		method_at(c, depth, civ3_unit_rows_erase, rows, {first, last});
		method_at(c, depth, civ3_int_vector_construct, row, {allocator});
		method_at(c, depth, civ3_unit_row_reset, row);
		method_at(c, depth, civ3_unit_rows_resize, rows, {rc::rd32(c.mem, globals::scenario_unit_type_count), row});
		method_at(c, depth, civ3_int_vector_destruct, row);
		rc::wr8(c.mem, rows + 0x10, 0);
	}
	const bool result = rc::rd8(c.mem, self + 0x28d35) == 0;
	destruct_reader(c, depth, reader);
	method_at(c, depth, civ3_surface_destruct, surface);
	return result;
}

bool foreign_advisor_show(rc::Cpu& c, uint32_t self) {
	// The picture's surface and the text reader, where the original's frame
	// has them; the calls go below it.
	constexpr uint32_t depth = 0x4fc;
	const uint32_t surface = c.esp - 0x2c4, reader = c.esp - 0x4e0;
	method_at(c, depth, civ3_surface_construct, surface);
	method_at(c, depth, civ3_text_reader_construct, reader);
	// Its labels and art, unless it has them (0x37f0): the leader's
	// highlight, twice (0x35f4, 0x35f8), from one picture read anew.
	if (!rc::rd8(c.mem, self + 0x37f0)) {
		method_at(c, depth, civ3_text_reader_init, reader, {0x104});
		read_section(c, depth, reader, globals::str_foreign_advisor, self + 0x62c, 0x2c);
		const uint32_t labels = direct_at<paths::scenario_resolve>(
		    c, depth, Scenario(c, globals::scenario), gaddr<const char>(rc::rd32(c.mem, globals::labels_file)), true).addr;
		if (!method_at(c, depth, civ3_text_reader_open, reader, {labels, globals::str_foreign_advisor_buttons})) {
			copy_line(c, self + 0x32dc, method_at(c, depth, civ3_text_reader_read_line, reader), 0x104);
			copy_line(c, self + 0x33e0, method_at(c, depth, civ3_text_reader_read_line, reader), 0x104);
		}
		method_at(c, depth, civ3_text_reader_close, reader);
		for (const auto& [at, x] : {std::pair{0x35f4u, 0x80u}, std::pair{0x35f8u, 1u}}) {
			rc::wr32(c.mem, self + at, new_sprite(c, depth));
			read_picture(c, depth, surface, globals::str_art_leader_highlight, 1);
			method_at(c, depth, civ3_sprite_copy_surface, rc::rd32(c.mem, self + at), {surface, x, 1, 0x7e, 0x7e, 1, 1});
		}
		method_at(c, depth, civ3_surface_release, surface);
	}
	// Its button (0x38f0) made anew in its box (0x38e0) with the advisors'
	// button's pictures, its font of size 0xc, its text and tooltip, and
	// hidden.
	rc::wr32(c.mem, self + 0x37ec, 0);
	static constexpr int32_t box[] = {0x50, 0x64, 0xe4, 0x7e};
	for (uint32_t k = 0; k < 4; ++k) rc::wr32(c.mem, self + 0x38e0 + 4 * k, u32(box[k]));
	const auto field = [&](uint32_t at) { return static_cast<int32_t>(rc::rd32(c.mem, self + at)); };
	const Button button(c, self + 0x38f0);
	direct_at<button_create>(c, depth, button, gaddr<const char>(0), 0x16, field(0x38e0), field(0x38e4),
	                         field(0x38e8) - field(0x38e0), field(0x38ec) - field(0x38e4), gaddr<void>(self), 0u);
	for (uint32_t k = 0; k < 3; ++k) button.images()[k] = globals::advisor_button_sprites + 0x2c * k;
	method_at(c, depth, civ3_surface_set_font, button.addr + Form::surface_at,
	          {call_at(c, depth, civ3_font_get, {0xc, 0, 0}), 0, 0, 0});
	virtual_at(c, depth, button.addr, 0x124);
	method_at(c, depth, civ3_button_set_text, button.addr, {self + 0x32dc});
	direct_at<button_set_tooltip>(c, depth, button, gaddr<const char>(self + 0x33e0));
	show_button(c, depth, button.addr, false);

	// The players it compares (0x5d8, eight, -1 for none), each with two
	// flags (0x5f8 and 0x37f1, a byte each): the screen's player first,
	// swapped with the first's place where it was listed; then those not in
	// the game or not met dropped, and those listed twice; the flags of the
	// empty places cleared; and, where a player met is not listed, the
	// empty places filled with those, in order.
	const auto me = [&] { return static_cast<int32_t>(rc::rd32(c.mem, globals::screen_player)); };
	const auto slot = [&](uint32_t k) { return Field<int32_t>(c.mem, self + 0x5d8 + 4 * k); };
	const auto in_game = [&](int32_t p) { return (the_game(c).player_bits() & (1u << (player(c, p).id() & 31))) != 0; };
	const auto met = [&](int32_t p) { return (player(c, me()).contact()[u32(p)] & 1) != 0; };
	if (const int32_t first = slot(0).get(); first != -1 && first != me()) {
		for (uint32_t k = 0; k < 8; ++k) {
			if (slot(k).get() != me()) continue;
			slot(k) = first;
			rc::wr8(c.mem, self + 0x5f8 + k, rc::rd8(c.mem, self + 0x5f8));
			rc::wr8(c.mem, self + 0x37f1 + k, rc::rd8(c.mem, self + 0x37f1));
			break;
		}
	}
	slot(0) = me();
	for (uint32_t k = 0; k < 8; ++k) {
		const int32_t p = slot(k).get();
		if (p < 0 || !in_game(p) || (!met(p) && p != me())) slot(k) = -1;
	}
	for (uint32_t k = 0, seen = 0; k < 8; ++k) {
		const int32_t p = slot(k).get();
		if (p == -1) continue;
		const uint32_t bit = 1u << (p & 31);
		if (seen & bit)
			slot(k) = -1;
		else
			seen |= bit;
	}
	for (uint32_t k = 0; k < 8; ++k) {
		const int32_t p = slot(k).get();
		if (p != -1) {
			if (in_game(p)) continue;
			slot(k) = -1;
		}
		rc::wr8(c.mem, self + 0x5f8 + k, 0);
		rc::wr8(c.mem, self + 0x37f1 + k, 0);
	}
	const auto listable = [&](int32_t p) { return in_game(p) && player(c, p).id() != 0 && p != me() && met(p); };
	const auto listed = [&](int32_t p) {
		for (uint32_t k = 0; k < 8; ++k)
			if (slot(k).get() == p) return true;
		return false;
	};
	bool complete = true;
	for (int32_t p = 0; p < 32; ++p)
		if (listable(p) && !listed(p)) complete = false;
	if (!complete) {
		for (int32_t p = 0; p < 32; ++p) {
			if (!listable(p) || listed(p)) continue;
			for (uint32_t k = 0; k < 8; ++k)
				if (slot(k).get() == -1) {
					slot(k) = p;
					break;
				}
		}
	}
	// Two groups of check boxes, their flags from 0x600 and 0x606, the
	// first shown in mode 0 (0x5d4) and the second in mode 1.
	static constexpr struct { uint32_t at, flags; int32_t end, mode; } groups[] = {
	    {0x4698, 0x600, 0x20f, 0}, {0x6e10, 0x606, 0x1ac, 1}};
	for (const auto& g : groups) {
		uint32_t box_at = self + g.at, flag = self + g.flags;
		for (int32_t y = 0x149; y < g.end; y += 0x21, box_at += 0x694, ++flag) {
			const auto base = [&](uint32_t slot_at) { return box_at + rc::rd32(c.mem, rc::rd32(c.mem, box_at) + slot_at); };
			method_at(c, depth, civ3_check_box_reset, box_at);
			method_at(c, depth, civ3_window_set_bounds, base(8), {0x2e9, u32(y), 0x1c, 0x23, 0});
			method_at(c, depth, civ3_check_box_set_text, box_at, {globals::str_none, 0, 1});
			virtual_at(c, depth, base(8), 4, {self, 0x2e9, u32(y), 0x1000120});
			show_button(c, depth, base(4), static_cast<int32_t>(rc::rd32(c.mem, self + 0x5d4)) == g.mode);
			method_at(c, depth, civ3_check_box_set_checked, box_at, {rc::rd8(c.mem, flag)});
		}
	}
	const uint32_t bar = self + 0x81cc;
	method_at(c, depth, civ3_scroll_bar_create, bar, {0x3bd, 0x155, 0x14, 0xb2, self, 0, 0});
	show_button(c, depth, bar, false);
	announce(c, depth, self, 0x15, 0x5ac, 0x57c);
	virtual_at(c, depth, self, advisor_slot);
	direct_at<foreign_advisor_arrange>(c, depth, self);
	virtual_at(c, depth, self, 0x124);
	const bool result = rc::rd8(c.mem, self + 0x37f0) == 0;
	destruct_reader(c, depth, reader);
	method_at(c, depth, civ3_surface_destruct, surface);
	return result;
}

} // namespace civ3::ui

CIV3_ADAPTER(advisors_evaluate, civ3::ui::advisors_evaluate);
CIV3_ADAPTER(advisor_say, civ3::ui::advisor_say);
CIV3_ADAPTER(advisor_say_key, civ3::ui::advisor_say_key);
CIV3_ADAPTER(foreign_advisor_word, civ3::ui::foreign_advisor_word);
CIV3_ADAPTER(advisor_quip, civ3::ui::advisor_quip);
CIV3_ADAPTER(advisor_advice, civ3::ui::advisor_advice);
CIV3_ADAPTER(trade_advisor_show, civ3::ui::trade_advisor_show);
CIV3_ADAPTER(science_advisor_show, civ3::ui::science_advisor_show);
CIV3_ADAPTER(culture_advisor_show, civ3::ui::culture_advisor_show);
CIV3_ADAPTER(domestic_advisor_show, civ3::ui::domestic_advisor_show);
CIV3_ADAPTER(military_advisor_show, civ3::ui::military_advisor_show);
CIV3_ADAPTER(foreign_advisor_show, civ3::ui::foreign_advisor_show);
