// The diplomacy screen's words that are not the AI's, and the AI's mood
// (civ3/include/civ3/ui/diplomacy_form.h).

#include "civ3/engine/files.h"
#include "civ3/engine/native/files.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/ui/native/game_popup_slots.h"
#include "civ3/net/multiplayer.h"
#include "civ3/ui/main_screen.h"
#include "civ3/source_literals.h"
#include "civ3/ui/source_literals.h"
#include "civ3/guest/override.h"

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
#include "civ3/guest/bytes.h"
#include "civ3/ui/advisors.h"

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

} // namespace

void diplomacy_form_print_section(DiplomacyForm self, const Text<0x100>& section) {

	civ3::storage_t<gaddr<char>> line_at_storage{};
	const auto line_at = civ3::local_view<gaddr<char>>(line_at_storage);
	const auto me = civ3::the_main_screen().screen_player().get();
	const int32_t other = self.other();
	// The section's lines: those of its head (#civ, #power, #mood and
	// #random, script_line_condition's 1 to 4) say how its lines group, by
	// the other's civilization's text, by the two players' power [guess]
	// and by the other's mood toward the player, each group of `count`
	// (#random) lines; its messages so far, not rand, pick one in it.
	const gaddr<char> script = paths::scenario_resolve(civ3::the_scenario(), ::civ3::source_literals::str_diplomacy_file.ptr().as<const char>(), true)
	                            ;
	if (civ3::engine::text_open(script, section.ptr())) return;
	bool by_civ = false, by_power = false, by_mood = false;
	uint32_t count = 1;
	for (;;) {
		const gaddr<char> line = civ3::engine::text_read_line();
		line_at.set(line);
		if (Bytes(line).at<uint8_t>(0).get() != '#') break;
		line_at.set(line + 1);
		const auto value = [&] { return crt::read_decimal(line_at.get()); };
		switch (civ3::ui::script_line_condition(line_at.ptr().as<gaddr<char>>())) {
		case 1: by_civ = value() == 1; break;
		case 2: by_power = value() == 1; break;
		case 3: by_mood = value() == 1; break;
		case 4:
			if (value() < 1) count = 1;
			else count = u32(value());
			break;
		default: break;
		}
	}
	const uint32_t moods = by_mood ? 3 : 1;
	uint32_t skip = 0;
	if (by_civ) {
		const int32_t race = player(other).race();
		const int32_t text = civ3::the_scenario().civilizations()[u32(race)].diplomacy_text();
		skip = moods * (by_power ? 3 : 1) * u32(text >= 0 ? text : race - 1) * count;
	}
	if (by_power) {
		// The player's power [guess: a rank] against the other's: one
		// above, one below, or otherwise (but further above, which adds
		// none).
		const int32_t mine = player(me).unknown_24(), theirs = player(other).unknown_24();
		if (mine > theirs) {
			if (mine == theirs + 1) skip += moods * count;
		} else if (mine == theirs - 1) {
			skip += moods * count;
		} else {
			skip += 2 * moods * count;
		}
	}
	if (by_mood) {
		const int32_t mood = players::mood_toward(player(other), me, 0);
		if (mood == 4) skip += 2 * count;
		else if (mood != 0) skip += count;
	}
	skip += u32(self.messages_said()) % count;
	for (auto n = static_cast<int32_t>(skip); n >= 1; --n) civ3::engine::text_read_line();
	civ3::temp_str().bytes()[0] = 0;
	civ3::engine::process_text_snippet(prefs::value().get(), civ3::temp_str().ptr());
	if (civ3::net::is_multiplayer()) return;
	// The debugging flag that shows the section's name [guess], which a
	// network game clears.
	if (civ3::net::is_multiplayer()) the_game().debug_bits() = the_game().debug_bits() & ~0xcu;
	if (the_game().debug_bits() & 4) {
		civ3::bytes_of(civ3::temp_str()).strcat(Bytes(::civ3::source_literals::str_space.ptr()));
		civ3::bytes_of(civ3::temp_str()).strcat(civ3::bytes_of(section));
	}
}

void diplomacy_form_print_message(DiplomacyForm self, int32_t message, int32_t arg) {
	// The name of the script's section, made where the original's frame
	// has it; the calls go below it.
	civ3::storage_t<char[0x100]> section_storage{};
	const auto section = civ3::local_view<char[0x100]>(section_storage);
	section.bytes()[0] = 0;
	const uint32_t none = ~0u;
	const auto name = [&](const char* text) { civ3::bytes_of(section).strcpy(text); };
	const auto param = [&](gaddr<char> text) { civ3::engine::text_param_string(0, text, static_cast<int32_t>(none), static_cast<int32_t>(none)); };
	// The words' parameter: the name of the other's leader, or the offers
	// of the other's list to the player (theirs) or the player's to it.
	const auto leader = [&] { param(civ3::players::leader_name(player(self.other()))); };
	const auto offers = [&](TripleList list) { civ3::ui::diplomacy_form_param_offers(self, 0, list, 0); };
	const auto theirs = [&] () -> civ3::TripleList { return self.their_offers()[u32(self.other())]; };
	const auto ours = [&] () -> civ3::TripleList { return self.our_offers()[u32(self.other())]; };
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
			param(find_city(the_city_list(), arg).name().ptr());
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
	diplomacy_form_print_section(self, section);
}

void diplomacy_form_ai_answer(DiplomacyForm self) {
	// The script's line parse position and advisors_evaluate's two results,
	// where the original's frame has them; the calls go below it.

	civ3::storage_t<gaddr<char>> line_at_storage{};
	const auto line_at = civ3::local_view<gaddr<char>>(line_at_storage);
	civ3::storage_t<int32_t> other_at_storage{};
	civ3::storage_t<int32_t> value_at_storage{};
	const auto value_at = civ3::local_view<int32_t>(value_at_storage), other_at = civ3::local_view<int32_t>(other_at_storage);
	const AdvisorWords words = the_advisor_words();
	words.trade_word().bytes()[0] = 0;
	const auto me = civ3::the_main_screen().screen_player().get();
	const TripleList ours = self.our_offers()[u32(self.other())], theirs = self.their_offers()[u32(self.other())];
	const int32_t answer = players::consider_trade(player(self.other()), ours, theirs, me, 0u, 1u, false, false, gaddr<int32_t>(nullptr), gaddr<int32_t>(nullptr), gaddr<int32_t>(nullptr));
	const gaddr<char> into = words.trade_word().ptr();
	switch (answer) {
	case 0x24: advisor_say_script(::source_literals::str_advice_deal_accept.ptr(), into, line_at.ptr(), other_at.ptr(), value_at.ptr()); break;
	case 0x25: advisor_say_script(::source_literals::str_advice_deal_weak_reject.ptr(), into, line_at.ptr(), other_at.ptr(), value_at.ptr()); break;
	case 0x26: advisor_say_script(::source_literals::str_advice_deal_neutral_reject.ptr(), into, line_at.ptr(), other_at.ptr(), value_at.ptr()); break;
	case 0x27: advisor_say_script(::source_literals::str_advice_deal_strong_reject.ptr(), into, line_at.ptr(), other_at.ptr(), value_at.ptr()); break;
	default: advisor_say_skipping(self.ptr(), ::source_literals::str_advice_deal_total_reject.ptr(), into); break;
	}
	self.advice_stays() = 1;
	self.advice_time() = platform::timer::milliseconds();
}

void diplomacy_form_ai_mood(DiplomacyForm self) {
	const auto me = civ3::the_main_screen().screen_player().get();
	int32_t mood = 0x32 - 3 * players::attitude_toward(player(self.other()), me, false);
	mood = mood < 0x14 ? 0x14 : mood > 0x50 ? 0x50 : mood;
	const TripleList ours = self.our_offers()[u32(self.other())], theirs = self.their_offers()[u32(self.other())];
	// The AI's answer to the trade, as a message: its acceptance, or one of
	// its four rejections.
	switch (players::consider_trade(player(self.other()), ours, theirs, me, 0u, 1u, false, false, gaddr<int32_t>(nullptr), gaddr<int32_t>(nullptr), gaddr<int32_t>(nullptr))) {
	case 0x24: mood += 0x14; break;
	case 0x25: break;
	case 0x27: mood -= 0x14; break;
	default: mood -= 0xa; break;
	}
	mood = mood < 0 ? 0 : mood > 100 ? 100 : mood;
	leader_art_set_mood(self.leader(), mood);
}

} // namespace civ3::ui

