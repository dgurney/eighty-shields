// The advisors' screens: each an advisor's form, which its vtable's slot
// shows with its labels and art.
#pragma once

#include "civ3/by_value.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/classes.h"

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
struct AdvisorWords {
	virtual ~AdvisorWords() = default;
	static constexpr bool partial = true;

	virtual Vtable class_vtable() const;
	Vtable vtable() const { return class_vtable(); }
	// (flags): the scalar deleting destructor.
	virtual void delete_with(uint32_t flags);
	FixedString<0x100> trade_word;     // 0x004, the foreign advisor's word on trade with the diplomacy screen's other party
	int32_t kind;                      // 0x104, the foreign advisor's next word's kind on the diplomacy screen, 0 to 10
	FixedString<0x100> words[6];       // 0x108
	int32_t said[6];                   // 0x708
	CIV3_FIELDS(vtable, trade_word, kind, words, said)

	// What the advisors say (0x0042b260): its text and each advisor's word
	// emptied, the kind of the foreign advisor's next word and each advisor's
	// count 0.
	void init();

	char* word(int32_t advisor);
	// 0x0042b580
	void say_snippet(int32_t advisor, const char* snippet);

	// The foreign advisor's next word on the diplomacy screen with `other`
	// (0x0042b2a0) into its trade word: the condition's value cleared, then
	// each kind in turn after the last (0 after 10) until one is said.
	void say(int32_t other);

	// An advisor's word (0x0042b520, not for advisor 6, which has none): its
	// text emptied, then the first line of the script's section `name`, where
	// it opens.
	void say_key(int32_t advisor, const char* name);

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
	bool foreign_word(char* text, int32_t other);

	// An advisor's rare quip (0x0042a9b0), one time in 500 of
	// rand: from one of eight that rand picks, then each after it, the first
	// that applies, in the advisor's word: asleep between 23 and 6 o'clock
	// (TIMESLEEP), the cultural advisor's MYSTERIOUS, the foreign advisor's
	// GOODEVIL on another civilization the player has met (from one that rand
	// picks), the military advisor's MILITARYNUKE on a wonder that is built or
	// a city of the player's has, the domestic advisor's DISORDERNEWS on a city
	// of the player's in disorder, the science advisor's CARROT, the trade
	// advisor's ADVISORANGRY, and else ADVISORRANDDEF. Whether one was said.
	bool quip(int32_t advisor);

	// Each advisor's next word into `text`, by how many it has said
	// (civ3/ui/advisor_advice.cpp). Whether one was said.
	bool domestic_advice(char* text);
	bool trade_advice(char* text);
	bool culture_advice(char* text);
	bool science_advice(char* text);
	bool military_advice(char* text);

	// An advisor's word on its screen (0x0042b310), by advisor (0
	// domestic, 1 trade, 2 military, 3 foreign, 4 cultural, 5 science; 6 none):
	// its text emptied, then, until one is said: a rare quip, or the advisor's next word (its count kept, from 0 past
	// 5, 6, 4, 1, 6 and 3), which its own function picks and which draws rand;
	// the foreign advisor's a word waiting for it, else, on its first, its
	// text of the player's rank, or the first line of FOREIGNADVICERANK in
	// the script whose condition holds.
	void advice(int32_t advisor);
};

namespace ui {

// A section of the script said into a text, for the functions whose frames
// have what it takes (their calls go below `depth`): its lines walked for
// the first that is no condition, the conditions' values kept
// (advice_value) from AdvisorsForm::evaluate's results at `other_at` and
// `value_at`, the line's parse position at `line_at`; it returns whether
// the section opened. Or its lines skipped while script_line_skip, called
// on `self`, says so.
bool advisor_say_script(const char* name, char* into, char** line_at, int32_t* other_at, int32_t* value_at);
void advisor_say_skipping(const void* self, const char* name, char* into);

} // namespace ui
} // namespace civ3

