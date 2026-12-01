// The diplomacy screen's words that are not the AI's, and the AI's mood
// (civ3/include/civ3/ui/diplomacy_form.h).

#include "civ3/engine/files.h"
#include "civ3/engine/state.h"
#include "civ3/engine/snippets.h"
#include "civ3/ui/game_popup.h"
#include "civ3/net/multiplayer.h"
#include "civ3/ui/main_screen.h"
#include "civ3/source_literals.h"
#include "civ3/ui/source_literals.h"
#include "civ3/exe_names.h"

namespace {
namespace source_literals {

CIV3_STRING(str_advice_deal_accept, "DIPLOADVICETRADE_DEAL_ACCEPT");
CIV3_STRING(str_advice_deal_neutral_reject, "DIPLOADVICETRADE_DEAL_NEUTRALREJECT");
CIV3_STRING(str_advice_deal_strong_reject, "DIPLOADVICETRADE_DEAL_STRONGREJECT");
CIV3_STRING(str_advice_deal_total_reject, "DIPLOADVICETRADE_DEAL_TOTALREJECT");
CIV3_STRING(str_advice_deal_weak_reject, "DIPLOADVICETRADE_DEAL_WEAKREJECT");

} // namespace source_literals
} // namespace

#include "platform/timer.h"
#include "civ3/ui/diplomacy_form.h"

#include <cstring>

#include "civ3/crt/strings.h"
#include "civ3/game/attitude.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/paths.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/game/prefs.h"
#include "civ3/text.h"
#include "civ3/ui/advisors.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

void civ3::DiplomacyForm::print_section(const FixedString<0x100>& section) {
	DiplomacyForm* self = this;

	char* line_at_storage{};
	char*& line_at = line_at_storage;
	const auto me = civ3::the_main_screen().screen_player;
	const int32_t other = self->other;
	// The section's lines: those of its head (#civ, #power, #mood and
	// #random, script_line_condition's 1 to 4) say how its lines group, by
	// the other's civilization's text, by the two players' power [guess]
	// and by the other's mood toward the player, each group of `count`
	// (#random) lines; its messages so far, not rand, pick one in it.
	char* const script = civ3::the_scenario().resolve(civ3::game_state, ::civ3::source_literals::str_diplomacy_file.ptr(), true)
	                            ;
	if (civ3::engine::text_open(script, section.ptr())) return;
	bool by_civ = false, by_power = false, by_mood = false;
	uint32_t count = 1;
	for (;;) {
		char* const line = civ3::engine::text_read_line();
		line_at = line;
		if (static_cast<uint8_t>(line[0]) != '#') break;
		line_at = line + 1;
		const auto value = [&] { return crt::read_decimal(line_at); };
		switch (civ3::ui::script_line_condition(reinterpret_cast<char**>(&line_at))) {
		case 1: by_civ = value() == 1; break;
		case 2: by_power = value() == 1; break;
		case 3: by_mood = value() == 1; break;
		case 4:
			if (value() < 1) count = 1;
			else count = static_cast<uint32_t>(value());
			break;
		default: break;
		}
	}
	const uint32_t moods = by_mood ? 3 : 1;
	uint32_t skip = 0;
	if (by_civ) {
		const int32_t race = player(civ3::game_state, other)->race;
		const int32_t text = civ3::the_scenario().civilizations[race].diplomacy_text;
		skip = moods * (by_power ? 3 : 1) * static_cast<uint32_t>(text >= 0 ? text : race - 1) * count;
	}
	if (by_power) {
		// The player's power [guess: a rank] against the other's: one
		// above, one below, or otherwise (but further above, which adds
		// none).
		const int32_t mine = player(civ3::game_state, me)->unknown_24, theirs = player(civ3::game_state, other)->unknown_24;
		if (mine > theirs) {
			if (mine == theirs + 1) skip += moods * count;
		} else if (mine == theirs - 1) {
			skip += moods * count;
		} else {
			skip += 2 * moods * count;
		}
	}
	if (by_mood) {
		const int32_t mood = player(civ3::game_state, other)->mood_toward(civ3::game_state, me, 0);
		if (mood == 4) skip += 2 * count;
		else if (mood != 0) skip += count;
	}
	skip += static_cast<uint32_t>(self->messages_said) % count;
	for (auto n = static_cast<int32_t>(skip); n >= 1; --n) civ3::engine::text_read_line();
	civ3::temp_str()[0] = 0;
	civ3::engine::process_text_snippet(prefs_value(), civ3::temp_str().ptr());
	if (civ3::net::is_multiplayer()) return;
	// The debugging flag that shows the section's name [guess], which a
	// network game clears.
	if (civ3::net::is_multiplayer()) the_game().debug_bits = the_game().debug_bits & ~0xcu;
	if (the_game().debug_bits & 4) {
		civ3::temp_str().append(::civ3::source_literals::str_space.get());
		civ3::temp_str().append(section.view());
	}
}

void civ3::DiplomacyForm::print_message(int32_t message, int32_t arg) {
	DiplomacyForm* self = this;
	// The name of the script's section, made where the original's frame
	// has it; the calls go below it.
	civ3::FixedString<0x100> section{};
	section[0] = 0;
	const uint32_t none = ~0u;
	const auto name = [&](const char* text) { section.assign(text); };
	const auto param = [&](char* text) { civ3::engine::text_param_string(0, text, static_cast<int32_t>(none), static_cast<int32_t>(none)); };
	// The words' parameter: the name of the other's leader, or the offers
	// of the other's list to the player (theirs) or the player's to it.
	const auto leader = [&] { param(player(civ3::game_state, self->other)->leader_name(civ3::game_state)); };
	const auto offers = [&](TripleList* list) { self->param_offers(0, list, 0); };
	const auto theirs = [&] () -> civ3::TripleList* { return &self->their_offers[self->other]; };
	const auto ours = [&] () -> civ3::TripleList* { return &self->our_offers[self->other]; };
	switch (message) {
	case 0x35: name("USERACCEPT"); break;
	case 0x36: name("USERREJECT"); break;
	case 0x37: name("USERCOUNTER"); break;
	case 0x38: name("USERTHREAT"); break;
	case 0x39: offers(theirs()), name("USERASKFORCOUNTER"); break;
	case 0x3a: leader(), name("USEROFFER"); break;
	case 0x3b: offers(theirs()), name("USERASKFORTREATY"); break;
	case 0x3c: name("USERGIFT"); break;
	case 0x3d: offers(ours()), name("USERASKFOREXCHANGE"); break;
	case 0x3e: name("USERNEVERMIND"); break;
	case 0x3f: leader(), name("USERPROPOSAL"); break;
	case 0x40: leader(), name("USERUNDERSTAND"); break;
	case 0x41: name("USERASKFORLOAN"); break;
	case 0x42: name("USERMAPTRADE"); break;
	case 0x43:
		// With the city that `arg` names (its name's place past none,
		// where there is no such city), or without one.
		if (arg == -1) {
			name("USERPEACETREATYTHREAT");
		} else {
			param(find_city(&the_city_list(), arg)->name.ptr());
			name("USERPEACETREATYTHREATCITY");
		}
		break;
	case 0x44: name("USERPEACETREATY"); break;
	case 0x45: name("USERAUTORIGHTOFPASSAGE"); break;
	case 0x46: name("USERBORDERWARNING"); break;
	case 0x47: name("USERBORDERWAR"); break;
	case 0x48: leader(), name("USERWILLGIVETRIBUTE"); break;
	case 0x49: name("USERWILLNOTGIVETRIBUTE"); break;
	case 0x4a: name("USERWILLRETREAT"); break;
	case 0x4b: name("USERWILLRETURNHOME"); break;
	case 0x4c: name("USERWAR"); break;
	case 0x4d: leader(), name("USEREXIT"); break;
	default: break;
	}
	self->print_section(section);
}

void civ3::DiplomacyForm::ai_answer() {
	DiplomacyForm* self = this;
	// The script's line parse position and AdvisorsForm::evaluate's two results,
	// where the original's frame has them; the calls go below it.

	char* line_at_storage{};
	char*& line_at = line_at_storage;
	int32_t other_at_storage{};
	int32_t value_at_storage{};
	int32_t& value_at = value_at_storage, &other_at = other_at_storage;
	AdvisorWords* words = &the_advisor_words();
	words->trade_word[0] = 0;
	const auto me = civ3::the_main_screen().screen_player;
	TripleList* ours = &self->our_offers[self->other], *theirs = &self->their_offers[self->other];
	const int32_t answer = player(civ3::game_state, self->other)->consider_trade(civ3::game_state, ours, theirs, me, 0u, 1u, false, false, static_cast<int32_t*>(nullptr), static_cast<int32_t*>(nullptr), static_cast<int32_t*>(nullptr));
	char* const into = words->trade_word.ptr();
	switch (answer) {
	case 0x24: ui::advisor_say_script(::source_literals::str_advice_deal_accept.ptr(), into, &line_at, &other_at, &value_at); break;
	case 0x25: ui::advisor_say_script(::source_literals::str_advice_deal_weak_reject.ptr(), into, &line_at, &other_at, &value_at); break;
	case 0x26: ui::advisor_say_script(::source_literals::str_advice_deal_neutral_reject.ptr(), into, &line_at, &other_at, &value_at); break;
	case 0x27: ui::advisor_say_script(::source_literals::str_advice_deal_strong_reject.ptr(), into, &line_at, &other_at, &value_at); break;
	default: ui::advisor_say_skipping(self, ::source_literals::str_advice_deal_total_reject.ptr(), into); break;
	}
	self->advice_stays = 1;
	self->advice_time = platform::timer::milliseconds();
}

void civ3::DiplomacyForm::ai_mood() {
	DiplomacyForm* self = this;
	const auto me = civ3::the_main_screen().screen_player;
	int32_t mood = 0x32 - 3 * player(civ3::game_state, self->other)->attitude_toward(civ3::game_state, me, false);
	mood = mood < 0x14 ? 0x14 : mood > 0x50 ? 0x50 : mood;
	TripleList* ours = &self->our_offers[self->other], *theirs = &self->their_offers[self->other];
	// The AI's answer to the trade, as a message: its acceptance, or one of
	// its four rejections.
	switch (player(civ3::game_state, self->other)->consider_trade(civ3::game_state, ours, theirs, me, 0u, 1u, false, false, static_cast<int32_t*>(nullptr), static_cast<int32_t*>(nullptr), static_cast<int32_t*>(nullptr))) {
	case 0x24: mood += 0x14; break;
	case 0x25: break;
	case 0x27: mood -= 0x14; break;
	default: mood -= 0xa; break;
	}
	mood = mood < 0 ? 0 : mood > 100 ? 100 : mood;
	self->leader.set_mood(mood);
}

