// The advisors' screens: each an advisor's form, which its vtable's slot
// shows with its labels and art.
#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/guest/view.h"

namespace civ3 {
struct Advisor;
}

namespace civ3 {
struct DiplomacyForm;
}

namespace civ3 {

// What the advisors say (the global advisor_words), as far as their
// hand-written functions read it: each advisor's word (0x108, 0x100 bytes
// each) and how many times each has spoken (0x708) [guess].
struct AdvisorWordsLayout {
	static constexpr bool partial = true;

	vptr vtable;                       // 0x000
	char trade_word[0x100];            // 0x004, the foreign advisor's word on trade with the diplomacy screen's other party
	int32_t kind;                      // 0x104, the foreign advisor's next word's kind on the diplomacy screen, 0 to 10
	char words[6][0x100];              // 0x108
	int32_t said[6];                   // 0x708
};
static_assert(offsetof(AdvisorWordsLayout, trade_word) == 0x004);
static_assert(offsetof(AdvisorWordsLayout, kind) == 0x104);
static_assert(offsetof(AdvisorWordsLayout, words) == 0x108);
static_assert(offsetof(AdvisorWordsLayout, said) == 0x708);

struct AdvisorWords : View<AdvisorWords, AdvisorWordsLayout> {
	using View::View;
	CIV3_FIELDS(vtable, trade_word, kind, words, said)
};

CIV3_GLOBAL(the_advisor_words, advisor_words, AdvisorWords);

namespace ui {

// A section of the script said into a text, for the functions whose frames
// have what it takes (their calls go below `depth`): its lines walked for
// the first that is no condition, the conditions' values kept
// (advice_value) from advisors_evaluate's results at `other_at` and
// `value_at`, the line's parse position at `line_at`; it returns whether
// the section opened. Or its lines skipped while script_line_skip, called
// on `self`, says so.
bool advisor_say_script(rc::Cpu& c, uint32_t depth, gaddr<const char> name, gaddr<char> into, gaddr<gaddr<char>> line_at, gaddr<int32_t> other_at,
                        gaddr<int32_t> value_at);
void advisor_say_skipping(rc::Cpu& c, uint32_t depth, gaddr<const void> self, gaddr<const char> name, gaddr<char> into);

// A script line's condition (0x0049dca0) read from `line`: up to twice,
// an advisor's name (one of the six tabs') and a mood (one of the four),
// each where the line starts with it, case aside, and then skipped with
// the spaces after it; their indexes kept at `advisor` and `mood` (0 where
// none is found), either of which may be null.
void advisors_evaluate(rc::Cpu& c, AdvisorsForm self, gaddr<char> line, gaddr<int32_t> advisor, gaddr<int32_t> mood);

// The foreign advisor's next word on the diplomacy screen with `other`
// (0x0042b2a0) into its trade word: the condition's value cleared, then
// each kind in turn after the last (0 after 10) until one is said.
void advisor_say(rc::Cpu& c, AdvisorWords self, int32_t other);

// An advisor's word (0x0042b520, not for advisor 6, which has none): its
// text emptied, then the first line of the script's section `name`, where
// it opens.
void advisor_say_key(rc::Cpu& c, AdvisorWords self, int32_t advisor, gaddr<const char> name);

// The foreign advisor's word on the diplomacy screen with `other`
// (0x00427fc0) into `text`, of the kind its turn has (0x104):
// a player not met, a liar or a betrayal (0); a trade route's goods (1,
// what one has to spare that the other lacks, or what the other can
// import, rand picking which and the good); the militaries (2) and the
// sciences (3) compared; the two cultures (4); the other's best unit (5);
// its acts of aggression at peace (6); its culture against the player's
// (7, the condition's value turned over and kept only below three
// quarters); its science (8); and the player's best unit, which it fears
// (9). Each is a section of the script (DIPLOADVICE...), its parameters
// set first. Whether one was said.
bool foreign_advisor_word(rc::Cpu& c, AdvisorWords self, gaddr<char> text, int32_t other);

// An advisor's rare quip (0x0042a9b0), one time in 500 of
// rand: from one of eight that rand picks, then each after it, the first
// that applies, in the advisor's word: asleep between 23 and 6 o'clock
// (TIMESLEEP), the cultural advisor's MYSTERIOUS, the foreign advisor's
// GOODEVIL on another civilization the player has met (from one that rand
// picks), the military advisor's MILITARYNUKE on a wonder that is built or
// a city of the player's has, the domestic advisor's DISORDERNEWS on a city
// of the player's in disorder, the science advisor's CARROT, the trade
// advisor's ADVISORANGRY, and else ADVISORRANDDEF. Whether one was said.
bool advisor_quip(rc::Cpu& c, AdvisorWords self, int32_t advisor);

// Each advisor's next word into `text`, by how many it has said
// (civ3/ui/advisor_advice.cpp). Whether one was said.
bool domestic_advisor_advice(rc::Cpu& c, AdvisorWords self, gaddr<char> text);
bool trade_advisor_advice(rc::Cpu& c, AdvisorWords self, gaddr<char> text);
bool culture_advisor_advice(rc::Cpu& c, AdvisorWords self, gaddr<char> text);
bool science_advisor_advice(rc::Cpu& c, AdvisorWords self, gaddr<char> text);
bool military_advisor_advice(rc::Cpu& c, AdvisorWords self, gaddr<char> text);

// An advisor's word on its screen (0x0042b310), by advisor (0
// domestic, 1 trade, 2 military, 3 foreign, 4 cultural, 5 science; 6 none):
// its text emptied, then, until one is said: a rare quip, or the advisor's next word (its count kept, from 0 past
// 5, 6, 4, 1, 6 and 3), which its own function picks and which draws rand;
// the foreign advisor's a word waiting for it, else, on its first, its
// text of the player's rank, or the first line of FOREIGNADVICERANK in
// the script whose condition holds.
void advisor_advice(rc::Cpu& c, AdvisorWords self, int32_t advisor);

// The trade advisor's screen shown (0x005ac900): its labels' sections
// (#TRADE_ADVISOR, 23
// lines of 0x104 bytes at 0x5b8, and #TRADE_ADVISOR_BUTTONS, 4 at 0x1d14)
// read from Text\labels.txt where it opens; where the screen's slot 0x170
// says another advisor than 6, its sound (0x15), the time it opened
// (0x5ac) and the advisor's word on it (advisor_advice, by that slot's
// advisor); its button (0x22e8) shown. It returns whether 0x22e5 is 0.
bool trade_advisor_show(rc::Cpu& c, Advisor self);

// The science advisor's screen shown (0x005a2e40): #SOREN_ADVISOR (14
// lines at 0x5b8) and
// #SOREN_ADVISOR_BUTTONS (4 at 0x13f0) read, the advisor announced as the
// trade advisor's is; the other players in the game listed (0x25e0, their
// count at 0x25de) from the first (0x25dc, cleared), its back button
// (0x1ed4) shown past the first and its next (0x1800) where more than 8
// follow. It returns 1.
bool science_advisor_show(rc::Cpu& c, Advisor self);

// The cultural advisor's screen shown (0x004fa4f0): its map view's tiles
// redrawn and updated, the
// advisor announced as the trade advisor's is; where it has not its art
// (0x31c9), #CULTURE_ADVISOR (30 lines at 0x5b8) and
// #CULTURE_ADVISOR_BUTTONS (4 at 0x2430) read and its pictures cut (the
// city view's button's three, the arrow's dot, the culture meter); the city
// view's button made with them, shown unless the game set-up's 0x1a72, and
// the other button (0x53f0) shown. It returns whether 0x31c9 is 0.
bool culture_advisor_show(rc::Cpu& c, Advisor self);

// The domestic advisor's screen shown (0x00522440): the advisor announced
// as the trade advisor's
// is; where it has not its art (0x7c04), #DOMESTIC_ADVISOR (55 lines at
// 0x5b8) read and its pictures cut (the plus's and the minus's three each,
// three buttons' from one picture read anew each time); its parts arranged
// (domestic_advisor_arrange) and five buttons shown. It returns whether
// 0x7c04 is 0.
bool domestic_advisor_show(rc::Cpu& c, Advisor self);

// The military advisor's screen shown (0x0056e420): its navigation's three
// arrows cut,
// #MILITARY_ADVISOR (38 lines at 0x5f8) and #MILITARY_ADVISOR_BUTTONS (8
// at 0x2c90) read, its map view's tiles redrawn and updated; the player it
// shows (0x35c4) kept while in the game, else the first other in it that
// the player has met (or any, outside a network game with the debug bits'
// 4); its parts arranged, the advisor announced as the trade advisor's is,
// a button (0x3604) shown, and its two tables of the unit types (0x5b8,
// 0x5d4) made a row per type anew. It returns whether 0x28d35 is 0.
bool military_advisor_show(rc::Cpu& c, Advisor self);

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
bool foreign_advisor_show(rc::Cpu& c, Advisor self);

} // namespace ui
} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ui::foreign_advisor_word, foreign_advisor_word);
CIV3_NATIVE(thiscall, civ3::ui::advisor_quip, advisor_quip);
CIV3_NATIVE(thiscall, civ3::ui::advisor_advice, advisor_advice);
CIV3_NATIVE(thiscall, civ3::ui::trade_advisor_show, trade_advisor_show);
CIV3_NATIVE(thiscall, civ3::ui::science_advisor_show, science_advisor_show);
CIV3_NATIVE(thiscall, civ3::ui::culture_advisor_show, culture_advisor_show);
CIV3_NATIVE(thiscall, civ3::ui::domestic_advisor_show, domestic_advisor_show);
CIV3_NATIVE(thiscall, civ3::ui::military_advisor_show, military_advisor_show);
CIV3_NATIVE(thiscall, civ3::ui::foreign_advisor_show, foreign_advisor_show);
CIV3_NATIVE(thiscall, civ3::ui::domestic_advisor_advice, domestic_advisor_advice);
CIV3_NATIVE(thiscall, civ3::ui::trade_advisor_advice, trade_advisor_advice);
CIV3_NATIVE(thiscall, civ3::ui::culture_advisor_advice, culture_advisor_advice);
CIV3_NATIVE(thiscall, civ3::ui::science_advisor_advice, science_advisor_advice);
CIV3_NATIVE(thiscall, civ3::ui::military_advisor_advice, military_advisor_advice);
CIV3_NATIVE(thiscall, civ3::ui::advisors_evaluate, advisors_evaluate);
CIV3_NATIVE(thiscall, civ3::ui::advisor_say, advisor_say);
CIV3_NATIVE(thiscall, civ3::ui::advisor_say_key, advisor_say_key);
