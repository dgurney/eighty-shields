// The advisors' screens (civ3/include/civ3/ui/advisors.h).

#include "civ3/ui/ui_styles.h"
#include "civ3/engine/state.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/files.h"
#include "civ3/image_strings.h"
#include "civ3/guest/global.h"
#include "civ3/text.h"
#include "civ3/engine/snippets.h"
#include "civ3/game/audio.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/ui/main_screen.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/text.h"
#include "civ3/net/multiplayer.h"
#include "civ3/source_literals.h"
#include "civ3/game/prefs.h"
#include "civ3/game/unit.h"
#include "civ3/ui/advisor_science.h"
#include "civ3/ui/art_assets.h"
#include "civ3/ui/advisor_culture.h"
#include "civ3/ui/advisor_domestic.h"
#include "civ3/ui/advisor_military.h"
#include "civ3/ui/advisor_trade.h"
#include "civ3/ui/check_box.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/map_view.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_art_advisor_cityview_icon, "art\\Advisors\\advisor_cityviewICON.pcx");
CIV3_STRING(str_art_arrowdot, "Art\\advisors\\arrowdot.pcx");
CIV3_STRING(str_art_cultureometer, "Art\\Advisors\\cultureometer.pcx");
CIV3_STRING(str_art_domestic_button, "art\\Advisors\\domesticBUTTON.pcx");
CIV3_STRING(str_art_domestic_plusminus, "art\\Advisors\\domestic_plusminus.pcx");
CIV3_STRING(str_art_leader_highlight, "art\\Advisors\\leader_highlight.pcx");
CIV3_STRING(str_art_military_nav, "Art\\advisors\\militaryNAV.pcx");
CIV3_STRING(str_culture_advisor, "CULTURE_ADVISOR");
CIV3_STRING(str_culture_advisor_buttons, "CULTURE_ADVISOR_BUTTONS");
CIV3_STRING(str_dipl_act_of_aggression, "DIPLOADVICEACTOFAGGRESSION");
CIV3_STRING(str_dipl_best_unit, "DIPLOADVICEBESTUNIT");
CIV3_STRING(str_dipl_cultural, "DIPLOADVICECULTURAL");
CIV3_STRING(str_dipl_fear, "DIPLOADVICEFEAR");
CIV3_STRING(str_dipl_foreign_betrayal, "DIPLOADVICEFOREIGN_BETRAYAL");
CIV3_STRING(str_dipl_foreign_have_not_met, "DIPLOADVICEFOREIGN_HAVE_NOT_MET");
CIV3_STRING(str_dipl_foreign_liar, "DIPLOADVICEFOREIGN_LIAR");
CIV3_STRING(str_dipl_military_equal, "DIPLOADVICEMILITARY_EQUALWITHUS");
CIV3_STRING(str_dipl_military_less, "DIPLOADVICEMILITARY_LESSTHANUS");
CIV3_STRING(str_dipl_military_more, "DIPLOADVICEMILITARY_MORETHANUS");
CIV3_STRING(str_dipl_science_equal, "DIPLOADVICESCIENCE_EQUALWITHUS");
CIV3_STRING(str_dipl_science_less, "DIPLOADVICESCIENCE_LESSTHANUS");
CIV3_STRING(str_dipl_science_more, "DIPLOADVICESCIENCE_MORETHANUS");
CIV3_STRING(str_dipl_their_cultural, "DIPLOADVICETHEIRCULTURAL");
CIV3_STRING(str_dipl_their_science_equal, "DIPLOADVICETHEIRSCIENCE_EQUALWITHUS");
CIV3_STRING(str_dipl_their_science_less, "DIPLOADVICETHEIRSCIENCE_LESSTHANUS");
CIV3_STRING(str_dipl_their_science_more, "DIPLOADVICETHEIRSCIENCE_MORETHANUS");
CIV3_STRING(str_dipl_trade_has_route, "DIPLOADVICE_TRADE_HAS_ROUTE");
CIV3_STRING(str_dipl_trade_has_route_surplus, "DIPLOADVICE_TRADE_HAS_ROUTE_SURPLUS");
CIV3_STRING(str_dipl_trade_has_route_them, "DIPLOADVICE_TRADE_HAS_ROUTE_THEM");
CIV3_STRING(str_domestic_advisor, "DOMESTIC_ADVISOR");
CIV3_STRING(str_foreign_advice_rank, "FOREIGNADVICERANK");
CIV3_STRING(str_foreign_advisor, "FOREIGN_ADVISOR");
CIV3_STRING(str_foreign_advisor_buttons, "FOREIGN_ADVISOR_BUTTONS");
CIV3_STRING(str_military_advisor, "MILITARY_ADVISOR");
CIV3_STRING(str_military_advisor_buttons, "MILITARY_ADVISOR_BUTTONS");
CIV3_STRING(str_quip_advisorangry, "ADVISORANGRY");
CIV3_STRING(str_quip_advisorranddef, "ADVISORRANDDEF");
CIV3_STRING(str_quip_carrot, "CARROT");
CIV3_STRING(str_quip_disordernews, "DISORDERNEWS");
CIV3_STRING(str_quip_goodevil, "GOODEVIL");
CIV3_STRING(str_quip_militarynuke, "MILITARYNUKE");
CIV3_STRING(str_quip_mysterious, "MYSTERIOUS");
CIV3_STRING(str_quip_timesleep, "TIMESLEEP");
CIV3_STRING(str_soren_advisor, "SOREN_ADVISOR");
CIV3_STRING(str_soren_advisor_buttons, "SOREN_ADVISOR_BUTTONS");
CIV3_STRING(str_trade_advisor, "TRADE_ADVISOR");
CIV3_STRING(str_trade_advisor_buttons, "TRADE_ADVISOR_BUTTONS");

} // namespace source_literals
} // namespace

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
#include "civ3/ui/advisors_form.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

#include <cstring>
#include <utility>

namespace civ3::ui {

namespace {

// lstrcpynA's: at most n - 1 bytes, and a NUL after them.
void copy_line(char* to, const char* from, uint32_t n) {
	const char* const source = from;
	char* const destination = to;
	uint32_t k = 0;
	for (; k + 1 < n; ++k) {
		const char b = source[k];
		if (!b) break;
		destination[k] = b;
	}
	destination[k] = 0;
}

// The advisor's sound and word when shown, with its fade reset.
void announce(Advisor* self, uint32_t sound) {
	if (self->kind() == 6) return;
	civ3::game::play_sound_effect(sound);
	self->said_at = platform::timer::milliseconds();
	self->fading = 0;
	the_advisor_words().advice(self->kind());
}

// A section of Text\labels.txt, where it opens, read a line at a time
// into the destination label buffers.
template <size_t N>
void read_section(TextReader* reader, const char* name, civ3::FixedString<0x104> (&lines)[N], uint32_t count = N) {
	char* const labels = civ3::the_scenario().resolve(static_cast<const char*>(::civ3::image_strings::labels_file()), true);
	if (civ3::engine::text_reader_open(reader, labels, name)) return;
	for (uint32_t k = 0; k < count; ++k)
		copy_line(lines[k].ptr(), civ3::engine::text_reader_read_line(reader), 0x104);
}

void destruct_reader(TextReader* reader) {
	civ3::engine::text_reader_base_destruct(reader);
}

// A button shown (its slot 4, with 0) or hidden (8).
// The control is a button, a check box's form or a scroll bar: a window at
// its start.
template <class Control> void show_button(Control* button, bool shown) {
	Window* window = static_cast<Window*>(button);
	if (shown)
		window->open(0);
	else
		window->close();
}

// A picture read where the scenario resolves `name`, of the palette's
// `mode`.
void read_picture(Surface* surface, const char* name, uint32_t mode) {
	char* const path =
	    civ3::the_scenario().resolve(static_cast<const char*>(name), true);
	civ3::engine::pcx_read(surface, path, nullptr, 0, 0x100, mode);
}

// A sprite made in a block of the heap, or none.
Sprite* new_sprite() {
	void* const block = crt::operator_new(Sprite::size);
	return block ? civ3::engine::sprite_construct(static_cast<Sprite*>(block)) : nullptr;
}

// An array of three sprites in a block of the heap (its count before it),
// or none.
Sprite* new_sprites() {
	void* const block = crt::operator_new(3 * Sprite::size + civ3::SpriteArray::header_size);
	if (!block) return nullptr;
	(static_cast<civ3::crt::ArrayHeader*>(block))->count = static_cast<int32_t>(3);
	Sprite* sprites = reinterpret_cast<Sprite*>((static_cast<uint8_t*>(block) + static_cast<int32_t>(civ3::SpriteArray::header_size)));
	crt::eh_vector_constructor_iterator(sprites, Sprite::size, 3, &civ3::engine::sprite_construct, &civ3::engine::sprite_destruct);
	return sprites;
}

} // namespace
} // namespace civ3::ui

void civ3::AdvisorsForm::evaluate(char* line, int32_t* advisor, int32_t* mood) {
	AdvisorsForm* self = this;
	// Its frame's 0xc bytes and four registers saved.
	if (advisor) (*advisor) = 0;
	if (mood) (*mood) = 0;
	bool named = false, moody = false;
	// The first of `count` texts at `at` that the line starts with, case
	// aside: the line past it and its spaces, its index kept at `out`.
	const auto match = [&](auto names, int32_t count, bool& found, int32_t* out) {
		for (int32_t k = 0; line && !found && k < count; ++k) {
			const FixedString<260>& text = names[k];
			const auto n = static_cast<uint32_t>(std::strlen(text.data()));
			if (!crt::starts_ignoring_case(line, text.ptr(), n)) continue;
			found = true;
			line += static_cast<int32_t>(n);
			civ3::engine::string_trim_start(line);
			if (out) (*out) = k;
		}
	};
	for (int32_t pass = 0; line && !(named && moody) && pass < 2; ++pass) {
		match(self->tab_names, 6, named, advisor);
		match(self->mood_names, 4, moody, mood);
	}
}


void civ3::AdvisorWords::say(int32_t other) {
	AdvisorWords* self = this;
	the_advisors().mood = 0;
	self->trade_word[0] = 0;
	do {
		if (++self->kind > 10) self->kind = 0;
	} while (!self->foreign_word(self->trade_word.ptr(), other));
}


void civ3::AdvisorWords::say_key(int32_t advisor, const char* name) {
	AdvisorWords* self = this;
	if (advisor == 6) return;
	char* const word = self->words[advisor].ptr();
	self->words[advisor][0] = 0;
	char* const script = civ3::the_scenario().resolve(static_cast<const char*>(::civ3::image_strings::script_file()), true);
	if (civ3::engine::text_open(script, name)) return;
	civ3::engine::text_read_line();
	civ3::engine::process_text_snippet(prefs_value(), word);
}

namespace civ3::ui {

// The section `name` of the script, read where it opens, its lines (past
// a leading '#') walked for the first one whose condition is not one
// (script_line_condition gives -1) and that one's text made `into`; the
// conditions' values kept (advice_value) from AdvisorsForm::evaluate's second
// result (at `value_at`, its first at `other_at`), with the line's parse
// position at `line_at`. Whether the section opened.
bool advisor_say_script(const char* name, char* into, char** line_at, int32_t* other_at, int32_t* value_at) {
	char*& parse = prefs_value();
	char* const script = civ3::the_scenario().resolve(static_cast<const char*>(::civ3::image_strings::script_file()), true);
	if (civ3::engine::text_open(script, name)) return false;
	civ3::engine::text_read_line();
	for (;;) {
		if (parse[0] == '#') parse = parse + 1;
		(*line_at) = static_cast<char*>(parse);
		const auto kind = civ3::ui::script_line_condition(line_at);
		if (kind == -1) {
			civ3::engine::process_text_snippet(parse, into);
			return true;
		}
		if (kind == 0) {
			the_advisors().evaluate((*line_at), other_at, value_at);
			the_advisors().mood = (*value_at);
		}
		parse = parse - 1;
		civ3::engine::text_read_line();
	}
}

// The section `name` of the script, its lines (past a leading '#')
// skipped while script_line_skip says so, the next one's text made `into`.
void advisor_say_skipping(const void*, const char* name, char* into) {
	char*& parse = prefs_value();
	char* const script = civ3::the_scenario().resolve(static_cast<const char*>(::civ3::image_strings::script_file()), true);
	if (civ3::engine::text_open(script, name)) return;
	civ3::engine::text_read_line();
	const auto line = [&] {
		if (parse[0] == '#') parse = parse + 1;
		return parse;
	};
	while (static_cast<uint8_t>(script_line_skip(line()))) {
		parse = parse - 1;
		civ3::engine::text_read_line();
	}
	civ3::engine::process_text_snippet(parse, into);
}

namespace {

biq::Civilization* player_civilization(int32_t player_id) {
	return &the_scenario().civilizations[player(player_id)->race];
}

} // namespace

} // namespace civ3::ui

bool civ3::AdvisorWords::foreign_word(char* text, int32_t other) {
	AdvisorWords* self = this;
	// The scripts' parse position and their conditions' results, and a
	// pronoun's buffer, where the original's frame has them; the calls go
	// below it.

	char* line_at_storage{};
	char** const line_at = &line_at_storage;
	int32_t value_at_storage{};
	int32_t other_at_storage{};
	int32_t* const other_at = &other_at_storage, *value_at = &value_at_storage;
	civ3::FixedString<0xa> pronoun_storage{};
	char* const pronoun = pronoun_storage.ptr();
	const auto me = [&] { return civ3::the_main_screen().screen_player; };
	const auto param = [&](uint32_t index, char* s) { civ3::engine::text_param_string(index, s, -1, -1); };
	const auto adjective = [&](int32_t p) { return player(p)->civ_adjective(); };
	const auto skipping = [&](const char* name) {
		ui::advisor_say_skipping(self, name, text);
		return true;
	};
	const auto script = [&](const char* name) {
		ui::advisor_say_script(name, text, line_at, other_at, value_at);
		return true;
	};
	// The more, the less or the same of a count of the two players': the
	// other's at least `more_n / more_d` of the player's, at most `less_n /
	// less_d`, or between.
	const auto compare = [&](int32_t mine, int32_t theirs, int32_t more_n, int32_t more_d, int32_t less_n, int32_t less_d,
	                         const char* more, const char* less, const char* equal, bool conditions) {
		const char* name = equal;
		if (theirs >= mine * more_n / more_d)
			name = more;
		else if (theirs <= mine * less_n / less_d)
			name = less;
		param(0, adjective(other));
		return conditions ? script(name) : skipping(name);
	};
	Player* them = player(other);
	switch (self->kind) {
	case 0: // a player not met, one who broke its word, or one who betrayed
		if (!(player(me())->contact[other] & 1)) return skipping(::source_literals::str_dipl_foreign_have_not_met.ptr());
		if (player(me())->relations[other][1] > 0) {
			param(0, them->leader_name());
			// The possessive is written into the pronoun's buffer.
			them->leader_possessive(pronoun, 0xa);
			param(1, pronoun);
			return skipping(::source_literals::str_dipl_foreign_liar.ptr());
		} else {
			const auto betrayed = static_cast<int32_t>(
			    static_cast<uint32_t>(them->third_of_relation_1(me())));
			if (betrayed == -1) return false;
			param(0, them->leader_name());
			param(1, player(betrayed)->civ_noun());
			return skipping(::source_literals::str_dipl_foreign_betrayal.ptr());
		}
	case 1: { // a trade of the two: what one has to spare that the other
		      // lacks, or what the other can import
		if (!player(me())->trade_route_to(other, true))
			return false;
		int32_t count = 0;
		const int32_t way = static_cast<int32_t>(civ3::crt::rand()) % 3;
		const int32_t from = way == 1 ? other : me(), to = way == 1 ? me() : other;
		const auto goods = [&] { return civ3::the_scenario().resource_count; };
		const auto amount = [&](int32_t g) {
			return static_cast<int32_t>(
			    the_trade_advisor().net_resource_amount(g, from, to));
		};
		if (goods() <= 0) return false;
		for (int32_t g = 0; g < goods(); ++g)
			if (amount(g) > 1) ++count;
		if (!count) return false;
		int32_t pick = static_cast<int32_t>(civ3::crt::rand()) % count;
		const auto good_name = [&](int32_t g) {
			return civ3::the_scenario().resources[g].name.ptr();
		};
		if (goods() <= 0) return false;
		for (int32_t g = 0; g < goods(); ++g) {
			if (amount(g) <= 1) continue;
			if (way == 2 && !static_cast<uint8_t>(them->can_import_from(me(), g, false, 0, true)))
				continue;
			if (pick) {
				--pick;
				continue;
			}
			if (way == 2) {
				const int32_t n = amount(g);
				param(0, them->civ_noun());
				param(1, good_name(g));
				civ3::engine::text_param_int(0, n);
				return skipping(::source_literals::str_dipl_trade_has_route_surplus.ptr());
			}
			param(0, them->civ_noun());
			param(1, good_name(g));
			return skipping(way == 1 ? ::source_literals::str_dipl_trade_has_route_them.ptr() : ::source_literals::str_dipl_trade_has_route.ptr());
		}
		return false;
	}
	case 2: // the two militaries
		return compare(player(me())->military_unit_count, them->military_unit_count, 4, 3, 2, 3,
		               ::source_literals::str_dipl_military_more.ptr(), ::source_literals::str_dipl_military_less.ptr(), ::source_literals::str_dipl_military_equal.ptr(),
		               false);
	case 3: // the two sciences [guess: their technologies' counts]
		return compare(player(me())->tech_count, them->tech_count, 5, 4, 3, 4, ::source_literals::str_dipl_science_more.ptr(),
		               ::source_literals::str_dipl_science_less.ptr(), ::source_literals::str_dipl_science_equal.ptr(), true);
	case 4: // the two cultures
		param(0, civ3::ui::culture_compare_text(&culture::opinion_receiver(), them->culture.total, player(me())->culture.total));
		param(1, adjective(other));
		return script(::source_literals::str_dipl_cultural.ptr());
	case 5: { // the other's best unit
		const auto best = them->best_unit();
		if (best == -1) return false;
		param(0, adjective(other));
		param(1, civ3::the_scenario().unit_types[best].name.ptr());
		return script(::source_literals::str_dipl_best_unit.ptr());
	}
	case 6: // its acts of aggression, at peace
		if (player(me())->at_war[other]) return false;
		if (player(me())->relations[other][5] <= 0) return false;
		param(0, adjective(other));
		return script(::source_literals::str_dipl_act_of_aggression.ptr());
	case 7: { // the other's culture against the player's, with the
		      // condition's value turned over (0 and 2 swapped) and 0 unless
		      // the player's is below three quarters of the other's
		param(0, civ3::ui::culture_compare_text(&culture::opinion_receiver(), player(me())->culture.total, them->culture.total));
		param(1, adjective(other));
		ui::advisor_say_script(::source_literals::str_dipl_their_cultural.ptr(), text, line_at, other_at, value_at);
		int32_t& value = the_advisors().mood;
		if (value == 0)
			value = 2;
		else if (value == 2)
			value = 0;
		if (static_cast<int32_t>(static_cast<uint32_t>(player(me())->culture.total) * 4) >=
		    static_cast<int32_t>(static_cast<uint32_t>(them->culture.total) * 3))
			value = 0;
		return true;
	}
	case 8: // the other's science
		return compare(player(me())->tech_count, them->tech_count, 5, 4, 3, 4,
		               ::source_literals::str_dipl_their_science_less.ptr(), ::source_literals::str_dipl_their_science_more.ptr(),
		               ::source_literals::str_dipl_their_science_equal.ptr(), true);
	case 9: { // the player's best unit, which the other fears
		const auto best = player(me())->best_unit();
		if (best == -1) return false;
		param(0, adjective(other));
		param(1, civ3::the_scenario().unit_types[best].name.ptr());
		return script(::source_literals::str_dipl_fear.ptr());
	}
	default:
		return false;
	}
}


bool civ3::AdvisorWords::quip(int32_t advisor) {
	AdvisorWords* self = this;
	// The locals, where the original's frame has them: the city the
	// military quip saw last [guess] (read before it is set, as the
	// original does), the scripts' parse position and their conditions'
	// results.
	int32_t other = 0, value = 0;
	City* last_city_storage{};
	auto&& last_city = last_city_storage;
	char* line_at_storage{};
	char** line_at = &line_at_storage;
	const auto words = [&](int32_t k) { return self->words[k].ptr(); };
	const auto rand = [&] { return static_cast<int32_t>(civ3::crt::rand()); };
	const auto me = [&] { return civ3::the_main_screen().screen_player; };
	// One time in 500.
	if (static_cast<int16_t>(rand() % 500) != 0) return false;
	bool said = false;
	// The quips, from one of eight by rand, then each after it, until one is
	// said; the eighth (0), the advisor's angry default, always is.
	int32_t quip = (rand() % 8) & 0xffff;
	City* city = last_city;
	const auto in_game = [&](int32_t p) { return (the_game().player_bits & (1u << (player(p)->id & 31))) != 0; };
	const auto met = [&](int32_t p) { return (player(me())->contact[p] & 1) != 0; };
	IdList* cities = &the_city_list();
	for (;;) {
		switch (quip) {
		case 1: { // asleep: between 23 and 6 o'clock
			const int hour = platform::timer::local_time().fields.tm_hour;
			if (hour >= 0x17 || hour <= 6) {
				ui::advisor_say_skipping(self, ::source_literals::str_quip_timesleep.ptr(), words(advisor));
				said = true;
			}
			break;
		}
		case 2: // the cultural advisor's mystery
			if (advisor != 4) break;
			ui::advisor_say_skipping(self, ::source_literals::str_quip_mysterious.ptr(), words(4));
			said = true;
			break;
		case 3: // the foreign advisor on another civilization the player has met
			if (advisor != 3) break;
			for (int32_t p = (rand() % 32) & 0xffff, k = 0; !said && k < 32; ++k) {
				p = (p + 1) % 32;
				if (!in_game(p) || p == me() || p == 0 || !met(p)) continue;
				civ3::engine::text_param_string(0, ui::player_civilization(me())->get_name(), -1, -1);
				civ3::engine::text_param_string(1, ui::player_civilization(p)->get_name(), -1, -1);
				ui::advisor_say_skipping(self, ::source_literals::str_quip_goodevil.ptr(), words(3));
				said = true;
			}
			break;
		case 4: { // the military advisor on a wonder that is built, or one of
		          // the player's cities has, and is not obsolete for the last
		          // city seen
			if (advisor != 2) break;
			const auto buildings = civ3::the_scenario().buildings;
			for (int32_t b = 0; !said && b < civ3::the_scenario().building_count; ++b) {
				if (city && city->improvement_obsolete(b)) continue;
				biq::Building* rec = &buildings[b];
				if (!(rec->wonder_flags & 0x100)) continue;
				if ((rec->characteristics & 4) == 4) {
					if (the_game().wonder_built(b)) said = true;
				} else if ((rec->characteristics & 8) == 8) {
					for (int32_t id = 0; id <= cities->last; ++id) {
						city = static_cast<City*>(cities->object(id));
						if (city && city->owner == static_cast<uint32_t>(me()) &&
						    city->has_improvement(b, true))
							said = true;
					}
				}
			}
			if (!said) break;
			ui::advisor_say_script(::source_literals::str_quip_militarynuke.ptr(), words(advisor), line_at, &other, &value);
			break;
		}
		case 5: // the domestic advisor on a city of the player's in disorder
			if (advisor != 0) break;
			for (int32_t id = 0; !said && id <= cities->last; ++id) {
				city = static_cast<City*>(cities->object(id));
				if (!city || city->owner != static_cast<uint32_t>(me()) || !(city->status & 1)) continue;
				civ3::engine::text_param_string(0, city->name.ptr(), -1, -1);
				ui::advisor_say_script(::source_literals::str_quip_disordernews.ptr(), words(0), line_at, &other, &value);
				said = true;
			}
			break;
		case 6: // the science advisor's carrot
			if (advisor != 5) break;
			ui::advisor_say_script(::source_literals::str_quip_carrot.ptr(), words(5), line_at, &other, &value);
			said = true;
			break;
		case 7: // the trade advisor angry
			if (advisor != 1) break;
			ui::advisor_say_script(::source_literals::str_quip_advisorangry.ptr(), words(1), line_at, &other, &value);
			said = true;
			break;
		default: // an advisor's default, on the player's civilization
			civ3::engine::text_param_string(0, ui::player_civilization(me())->get_leader_title_text(), -1, -1);
			ui::advisor_say_script(::source_literals::str_quip_advisorranddef.ptr(), words(advisor), line_at, &other, &value);
			said = true;
			break;
		}
		last_city = city;
		if (said) return true;
		quip = (quip + 1) % 8;
	}
}


void civ3::AdvisorWords::advice(int32_t advisor) {
	AdvisorWords* self = this;
	char* line_at_storage{};
	if (advisor == 6) return;
	// The line's parse position and the condition's two results [guess],
	// where the original's frame has them (the first in the argument's
	// slot, which thiscall pops); the calls go below it.

	char*& line_at = line_at_storage;
	int32_t other_at_storage{};
	int32_t value_at_storage{};
	int32_t& value_at = value_at_storage, &other_at = other_at_storage;
	FixedString<0x100>& word = self->words[advisor];
	// Every advisor's kind is 0 to 6, but GCC's bounds check finds a path
	// with a seventh and refuses the plain subscript.
	int32_t& said = *(std::data(self->said) + advisor);
	char* const text = word.ptr();
	word[0] = 0;
	the_advisors().mood = 0;
	// How many of each advisor's words it says before starting over.
	static constexpr int32_t limits[] = {5, 6, 4, 1, 6, 3};
	char*& prefs = civ3::prefs_value();
	for (;;) {
		if (self->quip(advisor)) return;
		said = said + 1;
		const bool known = advisor >= 0 && advisor <= 5;
		if (said > (known ? limits[advisor] : 0)) said = 0;
		if (!known) return;
		bool done;
		if (advisor != 3) {
			switch (advisor) {
			case 0: done = self->domestic_advice(text); break;
			case 1: done = self->trade_advice(text); break;
			case 2: done = self->military_advice(text); break;
			case 4: done = self->culture_advice(text); break;
			default: done = self->science_advice(text); break;
			}
		} else {
			// The foreign advisor: a word of its own where one waits; else,
			// the first time round, its text of the player's rank, or the
			// line of FOREIGNADVICERANK in the script whose condition holds.
			if (const uint32_t pending = static_cast<uint32_t>(ui::the_foreign_advisor().first_spoken())) {
				ui::the_foreign_advisor().advice_text(static_cast<int32_t>(pending), ui::the_foreign_advisor().next_word_kind());
				return;
			}
			done = false;
			if (!self->said[3]) {
				done = true;
				if (!ui::the_foreign_advisor().advice_text(-1, 0)) {
					char* const script = civ3::the_scenario().resolve(static_cast<const char*>(::civ3::image_strings::script_file()), true);
					if (!civ3::engine::text_open(script, ::source_literals::str_foreign_advice_rank.ptr())) {
						civ3::engine::text_read_line();
						for (;;) {
							if (prefs[0] == '#') prefs = prefs + 1;
							line_at = static_cast<char*>(prefs);
							const auto kind = civ3::ui::script_line_condition(reinterpret_cast<char**>(&line_at));
							if (kind == -1) {
								civ3::engine::process_text_snippet(prefs, text);
								break;
							}
							if (kind == 0) {
								the_advisors().evaluate(line_at, &other_at, &value_at);
								the_advisors().mood = value_at;
							}
							prefs = prefs - 1;
							civ3::engine::text_read_line();
						}
					}
				}
			}
		}
		if (done) return;
	}
}


// The trade advisor's screen shown (0x005ac900): its labels' sections
// (#TRADE_ADVISOR, 23
// lines of 0x104 bytes at 0x5b8, and #TRADE_ADVISOR_BUTTONS, 4 at 0x1d14)
// read from Text\labels.txt where it opens; where the screen's slot 0x170
// says another advisor than 6, its sound (0x15), the time it opened
// (0x5ac) and the advisor's word on it (advisor_advice, by that slot's
// advisor); its button (0x22e8) shown. It returns whether 0x22e5 is 0.
uint8_t civ3::TradeAdvisor::show_self() {
	Advisor* self = this;
	// The text reader, where the original's frame has it; the calls go
	// below it.
	TradeAdvisor* screen = this;
	TextReader reader_storage{};
	TextReader* reader = &reader_storage;
	civ3::engine::text_reader_construct(reader);
	civ3::engine::text_reader_init(reader, 0x104);
	ui::read_section(reader, ::source_literals::str_trade_advisor.ptr(), screen->labels);
	ui::read_section(reader, ::source_literals::str_trade_advisor_buttons.ptr(), screen->button_text);
	ui::announce(self, 0x15);
	self->kind();
	screen->close.open(0);
	const bool shown = screen->busy == 0;
	ui::destruct_reader(reader);
	return shown;
}

// The science advisor's screen shown (0x005a2e40): #SOREN_ADVISOR (14
// lines at 0x5b8) and
// #SOREN_ADVISOR_BUTTONS (4 at 0x13f0) read, the advisor announced as the
// trade advisor's is; the other players in the game listed (0x25e0, their
// count at 0x25de) from the first (0x25dc, cleared), its back button
// (0x1ed4) shown past the first and its next (0x1800) where more than 8
// follow. It returns 1.
uint8_t civ3::ScienceAdvisor::show_self() {
	Advisor* self = this;
	// The text reader, where the original's frame has it; the calls go
	// below it.
	ScienceAdvisor* screen = this;
	TextReader reader_storage{};
	TextReader* reader = &reader_storage;
	civ3::engine::text_reader_construct(reader);
	civ3::engine::text_reader_init(reader, 0x104);
	ui::read_section(reader, ::source_literals::str_soren_advisor.ptr(), screen->player_texts);
	ui::read_section(reader, ::source_literals::str_soren_advisor_buttons.ptr(), screen->arrow_texts);
	civ3::engine::text_reader_close(reader);
	ui::announce(self, 0x15);
	self->kind();
	// The other players in the game, whose pages its arrows turn [guess]:
	// the first shown (0x25dc) and their list (0x25e0, as many as 0x25de).
	int16_t &first = screen->first, &count = screen->count;
	first = 0;
	count = 0;
	const int32_t me = civ3::the_main_screen().screen_player;
	for (int32_t p = 1; p < 32; ++p) {
		if (!(the_game().player_bits & (1u << (player(p)->id & 31))) || p == me) continue;
		// Reset fills 16 dwords, but the active list holds 32 halfwords.
		reinterpret_cast<int16_t*>(&screen->players)[count] = static_cast<int16_t>(p);
		count = static_cast<int16_t>(count + 1);
	}
	ui::show_button(screen->back_arrow(), first != 0);
	ui::show_button(screen->next_arrow(), first + 8 < count);
	ui::destruct_reader(reader);
	return true;
}

namespace civ3::ui {

// The cultural advisor's screen shown (0x004fa4f0): its map view's tiles
// redrawn and updated, the
// advisor announced as the trade advisor's is; where it has not its art
// (0x31c9), #CULTURE_ADVISOR (30 lines at 0x5b8) and
// #CULTURE_ADVISOR_BUTTONS (4 at 0x2430) read and its pictures cut (the
// city view's button's three, the arrow's dot, the culture meter); the city
// view's button made with them, shown unless the game set-up's 0x1a72, and
// the other button (0x53f0) shown. It returns whether 0x31c9 is 0.
uint8_t CultureAdvisor::show_self() {
	Advisor* self = this;
	// The picture's surface and the text reader, where the original's frame
	// has them; the calls go below it.

	CultureAdvisor* screen = static_cast<CultureAdvisor*>(self);
	Surface surface_storage{};
	Surface* surface = &surface_storage;
	TextReader reader_storage{};
	TextReader* reader = &reader_storage;
	civ3::engine::surface_construct(surface);
	civ3::engine::text_reader_construct(reader);
	static_cast<civ3::MapView*>(screen->map)->redraw_tiles(0);
	static_cast<civ3::MapView*>(screen->map)->update();
	announce(self, 0x15);
	self->kind();
	// Its labels and art, unless it has them (0x31c9): the city view's
	// button's three pictures (an array of the heap, 0x5c3c), the arrow's
	// dot (0x5c34) and the meter (0x5c38).
	if (!screen->keeps_art) {
		civ3::engine::text_reader_init(reader, 0x104);
		read_section(reader, ::source_literals::str_culture_advisor.ptr(), screen->labels);
		read_section(reader, ::source_literals::str_culture_advisor_buttons.ptr(), screen->button_text);
		screen->view_icons = new_sprites();
		read_picture(surface, ::source_literals::str_art_advisor_cityview_icon.ptr(), 2);
		for (int32_t k = 0, x = 1; x < 0x70; ++k, x += 0x25)
			civ3::engine::sprite_from_surface(&screen->city_view_sprites()[k], surface, x, 1, 0x24, 0x1a, 1, 1);
		screen->arrow = new_sprite();
		read_picture(surface, ::source_literals::str_art_arrowdot.ptr(), 1);
		civ3::engine::sprite_copy_surface(static_cast<civ3::Sprite*>(screen->arrow), surface, 0, 0, 0x32, 0xd, 1, 1);
		screen->meter = new_sprite();
		read_picture(surface, ::source_literals::str_art_cultureometer.ptr(), 1);
		civ3::engine::sprite_copy_surface(static_cast<civ3::Sprite*>(screen->meter), surface, 1, 1, 0x49, 0xd, 1, 1);
		civ3::engine::surface_release(surface);
	}
	// The city view's button, made anew with its pictures and hidden, shown
	// but in the game set-up's 0x1a72; and the other button (0x53f0) shown.
	Button* city_view = &screen->view_button;
	city_view->create_button(static_cast<const char*>(nullptr), 0, 0x38e, 0xfd, 0x24, 0x1a, self, 0u);
	Sprite* icons = screen->city_view_sprites();
	for (uint32_t k = 0; k < 3; ++k) city_view->images[k] = &icons[k];
	show_button(city_view, false);
	show_button(&screen->close_button, true);
	show_button(city_view, !civ3::the_scenario().game_setup.unknown_1a72);
	const bool shown = screen->keeps_art == 0;
	destruct_reader(reader);
	civ3::engine::surface_destruct(surface);
	return shown;
}

// The domestic advisor's screen shown (0x00522440): the advisor announced
// as the trade advisor's
// is; where it has not its art (0x7c04), #DOMESTIC_ADVISOR (55 lines at
// 0x5b8) read and its pictures cut (the plus's and the minus's three each,
// three buttons' from one picture read anew each time); its parts arranged
// (DomesticAdvisor::arrange) and five buttons shown. It returns whether
// 0x7c04 is 0.
uint8_t DomesticAdvisor::show_self() {
	Advisor* self = this;
	// The picture's surface and the text reader, where the original's frame
	// has them; the calls go below it.

	DomesticAdvisor* screen = static_cast<DomesticAdvisor*>(self);
	Surface surface_storage{};
	Surface* surface = &surface_storage;
	TextReader reader_storage{};
	TextReader* reader = &reader_storage;
	civ3::engine::surface_construct(surface);
	civ3::engine::text_reader_construct(reader);
	announce(self, 0x15);
	self->kind();
	// Its labels and art, unless it has them (0x7c04): the plus's and the
	// minus's three pictures each (arrays of the heap, 0x59cc and 0x59c8),
	// and the three buttons' (0x459c, from one picture read anew for each).
	if (!screen->keeps_art) {
		civ3::engine::text_reader_init(reader, 0x104);
		read_section(reader, ::source_literals::str_domestic_advisor.ptr(), screen->labels);
		civ3::engine::text_reader_close(reader);
		screen->plus_art = new_sprites();
		screen->minus_art = new_sprites();
		read_picture(surface, ::source_literals::str_art_domestic_plusminus.ptr(), 2);
		for (int32_t k = 0, x = 1; x < 0x25; ++k, x += 0xc) {
			civ3::engine::sprite_from_surface(&screen->plus_art[k], surface, x, 2, 0xc, 6, 1, 1);
			civ3::engine::sprite_from_surface(&screen->minus_art[k], surface, x, 9, 0xc, 0xc, 1, 1);
		}
		civ3::engine::surface_release(surface);
		for (uint32_t k = 0, y = 0; y < 0x4e; ++k, y += 0x1a) {
			Sprite*& icon = screen->button_art[static_cast<int32_t>(k)];
			icon = new_sprite();
			read_picture(surface, ::source_literals::str_art_domestic_button.ptr(), 2);
			civ3::engine::sprite_from_surface(icon, surface, 0, static_cast<int32_t>(y), 0x92, 0x1a, 1, 1);
			civ3::engine::surface_release(surface);
		}
	}
	arrange();
	for (const uint32_t index : {0u, 2u, 1u, 3u, 4u})
		show_button(&(index < 4 ? screen->arrows[index] : screen->close_button), true);
	const bool shown = screen->keeps_art == 0;
	destruct_reader(reader);
	civ3::engine::surface_destruct(surface);
	return shown;
}

// The military advisor's screen shown (0x0056e420): its navigation's three
// arrows cut,
// #MILITARY_ADVISOR (38 lines at 0x5f8) and #MILITARY_ADVISOR_BUTTONS (8
// at 0x2c90) read, its map view's tiles redrawn and updated; the player it
// shows (0x35c4) kept while in the game, else the first other in it that
// the player has met (or any, outside a network game with the debug bits'
// 4); its parts arranged, the advisor announced as the trade advisor's is,
// a button (0x3604) shown, and its two tables of the unit types (0x5b8,
// 0x5d4) made a row per type anew. It returns whether 0x28d35 is 0.
uint8_t MilitaryAdvisor::show_self() {
	Advisor* self = this;
	// The picture's surface and the text reader, where the original's frame
	// has them; the calls go below it.
	MilitaryAdvisor* military = static_cast<MilitaryAdvisor*>(self);
	Surface surface_storage{};
	Surface* surface = &surface_storage;
	TextReader reader_storage{};
	TextReader* reader = &reader_storage;
	civ3::engine::surface_construct(surface);
	civ3::engine::text_reader_construct(reader);
	// The navigation's three arrows.
	read_picture(surface, ::source_literals::str_art_military_nav.ptr(), 2);
	for (uint32_t k = 0; k < 3; ++k)
		civ3::engine::sprite_from_surface(&military->navigation[k], surface, static_cast<int32_t>(0xc * k), 0xc, 0xc, 0x15, 1, 1);
	civ3::engine::text_reader_init(reader, 0x104);
	read_section(reader, ::source_literals::str_military_advisor.ptr(), military->section_labels);
	read_section(reader, ::source_literals::str_military_advisor_buttons.ptr(), military->button_text);
	military->map_view->redraw_tiles(0);
	military->map_view->update();
	// The player it shows (0x35c4): kept while in the game, else the first
	// other player in it that the player has met, or any outside a network
	// game with the debug bits' 4.
	int32_t& shown = military->shown_player;
	military->unknown_28d38 = 2;
	const auto in_game = [&](int32_t p) { return (the_game().player_bits & (1u << (player(p)->id & 31))) != 0; };
	if (shown != -1 && !in_game(shown)) shown = -1;
	if (shown == -1) {
		const auto debug = [&] {
			Game* game = &the_game();
			if (civ3::net::is_multiplayer()) game->debug_bits &= ~0x0cu;
			return (game->debug_bits & 4) == 4;
		};
		for (int32_t p = 1; p < 32; ++p) {
			const int32_t me = civ3::the_main_screen().screen_player;
			if (!in_game(p) || p == me) continue;
			if ((player(me)->contact[p] & 1) || (!civ3::net::is_multiplayer() && debug())) {
				shown = p;
				break;
			}
		}
	}
	arrange();
	announce(self, 0x15);
	self->kind();
	show_button(&military->close_button, true);
	military->leader_count = 0;
	military->first_leader = nullptr;
	// Its two tables of the unit types, emptied and made a row per type
	// anew.
	for (UnitRows* rows : {&military->our_rows.value, &military->shown_rows.value}) civ3::ui::unit_rows_reset(rows);
	const bool result = military->closing == 0;
	destruct_reader(reader);
	civ3::engine::surface_destruct(surface);
	return result;
}

// The foreign advisor's screen shown (0x00533290): where it has not its art
// (0x37f0),
// #FOREIGN_ADVISOR (44 lines at 0x62c) and the two lines of
// #FOREIGN_ADVISOR_BUTTONS (0x32dc, 0x33e0) read, the leader's highlight
// cut twice; its button made anew with the two lines as text and tooltip,
// and hidden; its eight players compared (0x5d8) put in order: the
// screen's player first, the others in the game that the player has met,
// once each, and the empty places filled with those not listed; its two
// groups of check boxes set up, shown by its mode (0x5d4); its scroll bar
// made, hidden; the advisor announced as the trade advisor's is; and its
// parts arranged and refreshed. It returns whether 0x37f0 is 0.
uint8_t ForeignAdvisor::show_self() {
	Advisor* self = this;
	// The picture's surface and the text reader, where the original's frame
	// has them; the calls go below it.

	ForeignAdvisor* screen = static_cast<ForeignAdvisor*>(self);
	Surface surface_storage{};
	Surface* surface = &surface_storage;
	TextReader reader_storage{};
	TextReader* reader = &reader_storage;
	civ3::engine::surface_construct(surface);
	civ3::engine::text_reader_construct(reader);
	// Its labels and art, unless it has them (0x37f0): the leader's
	// highlight, twice (0x35f4, 0x35f8), from one picture read anew.
	if (!screen->in_diplomacy) {
		civ3::engine::text_reader_init(reader, 0x104);
		read_section(reader, ::source_literals::str_foreign_advisor.ptr(), screen->labels, 0x2c);
		char* const labels = civ3::the_scenario().resolve(static_cast<const char*>(::civ3::image_strings::labels_file()), true);
		if (!civ3::engine::text_reader_open(reader, labels, ::source_literals::str_foreign_advisor_buttons.ptr())) {
			copy_line(screen->labels[44].ptr(), civ3::engine::text_reader_read_line(reader), 0x104);
			copy_line(screen->labels[45].ptr(), civ3::engine::text_reader_read_line(reader), 0x104);
		}
		civ3::engine::text_reader_close(reader);
		for (const auto& [highlight, x] : {std::pair{&screen->highlight, 0x80}, std::pair{&screen->highlight_hover, 1}}) {
			*highlight = new_sprite();
			read_picture(surface, ::source_literals::str_art_leader_highlight.ptr(), 1);
			civ3::engine::sprite_copy_surface(*highlight, surface, x, 1, 0x7e, 0x7e, 1, 1);
		}
		civ3::engine::surface_release(surface);
	}
	// Its button (0x38f0) made anew in its box (0x38e0) with the advisors'
	// button's pictures, its font of size 0xc, its text and tooltip, and
	// hidden.
	screen->deals_scroll = 0;
	UiRect* box = &screen->more_civs_box;
	box->left = 0x50;
	box->top = 0x64;
	box->right = 0xe4;
	box->bottom = 0x7e;
	Button* button = &screen->more_civs_button;
	button->create_button(static_cast<const char*>(nullptr), 0x16, box->left, box->top, box->right - box->left, box->bottom - box->top, self, 0u);
	for (uint32_t k = 0; k < 3; ++k) button->images[k] = &civ3::art_assets::advisor_button_sprites()[k];
	civ3::engine::surface_set_font(button, civ3::ui::font_get(0xc, 0), nullptr, nullptr, nullptr);
	static_cast<Window*>(button)->refresh();
	static_cast<civ3::Button*>(button)->set_text(static_cast<const char*>(screen->labels[44].ptr()));
	button->set_tooltip(static_cast<const char*>(screen->labels[45].ptr()));
	show_button(button, false);

	// The players it compares (0x5d8, eight, -1 for none), each with two
	// flags (0x5f8 and 0x37f1, a byte each): the screen's player first,
	// swapped with the first's place where it was listed; then those not in
	// the game or not met dropped, and those listed twice; the flags of the
	// empty places cleared; and, where a player met is not listed, the
	// empty places filled with those, in order.
	const auto me = [&] { return civ3::the_main_screen().screen_player; };
	ForeignRecord* record = screen;
	const auto slot = [&](uint32_t k) -> auto& { return record->compared[static_cast<int32_t>(k)]; };
	const auto in_game = [&](int32_t p) { return (the_game().player_bits & (1u << (player(p)->id & 31))) != 0; };
	const auto met = [&](int32_t p) { return (player(me())->contact[p] & 1) != 0; };
	if (const int32_t first = slot(0); first != -1 && first != me()) {
		for (uint32_t k = 0; k < 8; ++k) {
			if (slot(k) != me()) continue;
			slot(k) = first;
			record->compared_flags[k] = record->compared_flags[0];
			screen->spoken[k] = screen->spoken[0];
			break;
		}
	}
	slot(0) = me();
	for (uint32_t k = 0; k < 8; ++k) {
		const int32_t p = slot(k);
		if (p < 0 || !in_game(p) || (!met(p) && p != me())) slot(k) = -1;
	}
	for (uint32_t k = 0, seen = 0; k < 8; ++k) {
		const int32_t p = slot(k);
		if (p == -1) continue;
		const uint32_t bit = 1u << (p & 31);
		if (seen & bit)
			slot(k) = -1;
		else
			seen |= bit;
	}
	for (uint32_t k = 0; k < 8; ++k) {
		const int32_t p = slot(k);
		if (p != -1) {
			if (in_game(p)) continue;
			slot(k) = -1;
		}
		record->compared_flags[k] = 0;
		screen->spoken[k] = 0;
	}
	const auto listable = [&](int32_t p) { return in_game(p) && player(p)->id != 0 && p != me() && met(p); };
	const auto listed = [&](int32_t p) {
		for (uint32_t k = 0; k < 8; ++k)
			if (slot(k) == p) return true;
		return false;
	};
	bool complete = true;
	for (int32_t p = 0; p < 32; ++p)
		if (listable(p) && !listed(p)) complete = false;
	if (!complete) {
		for (int32_t p = 0; p < 32; ++p) {
			if (!listable(p) || listed(p)) continue;
			for (uint32_t k = 0; k < 8; ++k)
				if (slot(k) == -1) {
					slot(k) = p;
					break;
				}
		}
	}
	// Two groups of check boxes, their flags from 0x600 and 0x606, the
	// first shown in mode 0 (0x5d4) and the second in mode 1.
	static constexpr struct { uint32_t first; int32_t end, mode; } groups[] = {
	    {0, 0x20f, 0}, {6, 0x1ac, 1}};
	for (const auto& g : groups) {
		uint32_t index = 0;
		for (int32_t y = 0x149; y < g.end; y += 0x21, ++index) {
			CheckBox* checkbox = &screen->check_boxes[static_cast<int32_t>(g.first + index)];
			checkbox->reset_control();
			civ3::ui::list_part_set_bounds(checkbox->base(), 0x2e9, y, 0x1c, 0x23, 0);
			checkbox->set_text(::civ3::source_literals::str_none.ptr(), 0, 1);
			checkbox->base()->attach_to(screen->form(), 0x2e9, y, 0x1000120);
			show_button(checkbox->window(), record->mode == g.mode);
			checkbox->set_checked(g.mode == 0 ? record->mode_0_boxes[static_cast<int32_t>(index)] : record->mode_1_boxes[static_cast<int32_t>(index)]);
		}
	}
	ScrollBar* bar = &screen->deals_bar;
	bar->create(0x3bd, 0x155, 0x14, 0xb2, static_cast<Window*>(self), 0, 0);
	show_button(bar, false);
	announce(self, 0x15);
	self->kind();
	arrange();
	static_cast<Window*>(self)->refresh();
	const bool result = screen->in_diplomacy == 0;
	destruct_reader(reader);
	civ3::engine::surface_destruct(surface);
	return result;
}

} // namespace civ3::ui

