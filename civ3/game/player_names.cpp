// The players' names, titles and colours, and their civilizations' players
// (civ3/include/civ3/game/player.h, biq/civilization.h). A player with a
// custom leader (the new game's screen, a network game's setup) has its own
// texts where they are set, else its RACE record's, whose getters also set
// the grammar's gender and plurality for the text that follows.

#include "civ3/engine/pcx.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/override.h"

CIV3_HAND_WRITTEN(rand);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(text_change_case);

namespace {

using civ3::Player;
using civ3::biq::Civilization;
using rc::Cpu;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

Civilization race_of(const Cpu& c, const Player& p) {
	return civ3::Ptr<Civilization>(c.mem, civ3::globals::scenario_civilizations)[u32(p.race())];
}

// One of the RACE record's getters, through its vtable.
civ3::gaddr<char> from_race(Cpu& c, const Player& p, uint32_t slot) {
	return civ3::call_virtual(c, race_of(c, p).addr, slot);
}

// The grammar's gender for the text that follows, in the singular.
void set_gender(Cpu& c, int32_t gender) {
	rc::wr32(c.mem, civ3::globals::text_param_default_plural, 0);
	rc::wr32(c.mem, civ3::globals::text_param_default_gender, u32(gender));
}

// Whether a text is set: its first byte, as the original tests it.
template <size_t N> bool set(const civ3::Text<N>& t) { return rc::rd8(t.mem, t.addr) != 0; }

// A colour scheme's palette entry, as an opaque pixel of the screen's format
// (jgl's IsRGB565). A scheme's palette always has its jgl palette; without
// one the original reads the bytes at address 0.
uint32_t scheme_pixel(Cpu& c, int32_t scheme, uint32_t entry) {
	const uint32_t palette = rc::rd32(c.mem, rc::rd32(c.mem, civ3::globals::player_palettes + 4 * u32(scheme)) + 4);
	const uint32_t rgb = palette ? civ3::call_virtual(c, palette, 0x20, {entry}) : 0;
	const uint32_t r = rc::rd8(c.mem, rgb), g = rc::rd8(c.mem, rgb + 1), b = rc::rd8(c.mem, rgb + 2);
	const bool rgb565 = civ3::call_virtual(c, rc::rd32(c.mem, civ3::globals::jgl), civ3::jgl_object::is_rgb565) == 1;
	if (rgb565) return ((r >> 3 | 0xfff00000u) << 6 | g >> 2) << 5 | b >> 3;
	return ((r >> 3 | 0xffe00000u) << 5 | g >> 3) << 5 | b >> 3;
}

} // namespace

namespace civ3::players {

gaddr<char> civ_adjective(Cpu& c, Player p) {
	if (set(p.custom_adjective())) return p.custom_adjective().addr;
	return from_race(c, p, Civilization::get_adjective);
}

gaddr<char> civ_noun(Cpu& c, Player p) {
	if (set(p.custom_noun())) return p.custom_noun().addr;
	return from_race(c, p, Civilization::get_noun);
}

gaddr<char> civ_formal_name(Cpu& c, Player p) {
	if (set(p.custom_formal_name())) return p.custom_formal_name().addr;
	return from_race(c, p, Civilization::get_name);
}

gaddr<char> leader_name_text(Cpu& c, Player p) {
	if (!set(p.custom_leader_name())) return from_race(c, p, Civilization::get_leader_name);
	set_gender(c, p.custom_gender());
	return p.custom_leader_name().addr;
}
gaddr<char> leader_name(Cpu& c, Player p) { return leader_name_text(c, p); }

// A custom title takes the gender of the custom leader, or of the
// civilization's where only the title is set.
gaddr<char> leader_title_text(Cpu& c, Player p) {
	if (!set(p.custom_leader_title())) return from_race(c, p, Civilization::get_leader_title);
	set_gender(c, set(p.custom_leader_name()) ? p.custom_gender().get() : race_of(c, p).leader_gender().get());
	return p.custom_leader_title().addr;
}
gaddr<char> leader_title(Cpu& c, Player p) { return leader_title_text(c, p); }

int32_t leader_gender(Cpu& c, Player p) {
	if (set(p.custom_leader_name())) return p.custom_gender();
	return race_of(c, p).leader_gender();
}

// "he" or "she" (the labels 0xe9 and 0xea), at most `size` bytes with its
// NUL, into `out`, with the default parameter's text replaced.
void leader_pronoun(Cpu& c, Player p, gaddr<char> out, int32_t size) {
	const uint32_t key = leader_gender(c, p) == 1 ? 0xea : 0xe9;
	const uint32_t label = rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + 4 * key);
	const uint32_t text = call_method(c, civ3_text_buffer_check_ptr, globals::text_buffer, {label});
	call_import(c, imports::lstrcpynA, {out.addr, text, u32(size)});
	call(c, civ3_text_change_case, {out.addr, 0});
}

// "his" or "her" (the labels 0xe7 and 0xe8), as leader_pronoun.
void leader_possessive(Cpu& c, Player p, gaddr<char> out, int32_t size) {
	const uint32_t key = leader_gender(c, p) == 1 ? 0xe8 : 0xe7;
	const uint32_t label = rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + 4 * key);
	const uint32_t text = call_method(c, civ3_text_buffer_check_ptr, globals::text_buffer, {label});
	call_import(c, imports::lstrcpynA, {out.addr, text, u32(size)});
	call(c, civ3_text_change_case, {out.addr, 0});
}

// Its colours: the civilization's (the scheme's entry 0x42), the dark one
// (0x43), the bright one (0x44) and the text's (0x45).
uint32_t civ_color(Cpu& c, Player p) { return direct<biq::civilization::civ_color>(c, race_of(c, p), p.colour()); }

uint32_t dark_color(Cpu& c, Player p) { return direct<biq::civilization::dark_color>(c, race_of(c, p), p.colour()); }

uint32_t color(Cpu& c, Player p) { return direct<biq::civilization::color>(c, race_of(c, p), p.colour()); }

uint32_t text_color(Cpu& c, Player p) { return direct<biq::civilization::text_color>(c, race_of(c, p), p.colour()); }

} // namespace civ3::players

namespace civ3::biq::civilization {

// The record's `this` is unread: the colours are the scheme's.
uint32_t civ_color(Cpu& c, Civilization, int32_t scheme) { return scheme_pixel(c, scheme, 0x42); }
uint32_t dark_color(Cpu& c, Civilization, int32_t scheme) { return scheme_pixel(c, scheme, 0x43); }
uint32_t color(Cpu& c, Civilization, int32_t scheme) { return scheme_pixel(c, scheme, 0x44); }
uint32_t text_color(Cpu& c, Civilization, int32_t scheme) { return scheme_pixel(c, scheme, 0x45); }

// The player that plays the civilization, of those up to the game's last, or
// -1; the original runs over all 32 and compares those alone.
int32_t player(Cpu& c, Civilization r) {
	const int32_t last = the_game(c).last_player();
	for (int32_t i = 0; i < static_cast<int32_t>(Player::count); ++i)
		if (i <= last && civ3::player(c, u32(i)).race() == r.id()) return i;
	return -1;
}

// Its bit of the game's races in play: not 0 when a player plays it.
uint32_t in_play(Cpu& c, Civilization r) { return (1u << (u32(r.id()) & 31)) & the_game(c).races(); }

} // namespace civ3::biq::civilization

namespace civ3::biq::government {

// A ruler's title of the government, for a leader of `gender` (0 or 1): one
// of its pairs drawn at random where it has more than none, the masculine
// one where the pair has no feminine. The object in ecx is unread.
gaddr<char> leader_title(Cpu& c, uint32_t, int32_t gov, int32_t gender) {
	const Government g = Ptr<Government>(c.mem, globals::scenario_governments)[u32(gov)];
	const uint32_t pairs = u32(g.ruler_title_pairs()) & 0xffff;
	const uint32_t pair = pairs == 0 ? 0 : (u32(static_cast<int32_t>(call(c, civ3_rand)) % static_cast<int32_t>(pairs)) & 0xffff);
	const uint32_t titles = g.ruler_titles().addr;
	const uint32_t title = titles + (u32(gender) + pair * 2) * 0x20;
	if (rc::rd8(c.mem, title)) return title;
	return titles + pair * 0x40;
}

} // namespace civ3::biq::government

CIV3_ADAPTER(player_civ_adjective, civ3::players::civ_adjective);
CIV3_ADAPTER(player_civ_noun, civ3::players::civ_noun);
CIV3_ADAPTER(player_civ_formal_name, civ3::players::civ_formal_name);
CIV3_ADAPTER(player_leader_name, civ3::players::leader_name);
CIV3_ADAPTER(player_leader_title, civ3::players::leader_title);
CIV3_ADAPTER(player_leader_gender, civ3::players::leader_gender);
CIV3_ADAPTER(player_leader_pronoun, civ3::players::leader_pronoun);
CIV3_ADAPTER(player_leader_possessive, civ3::players::leader_possessive);
CIV3_ADAPTER(player_civ_color, civ3::players::civ_color);
CIV3_ADAPTER(player_color, civ3::players::color);
CIV3_ADAPTER(player_text_color, civ3::players::text_color);
CIV3_ADAPTER(civilization_civ_color, civ3::biq::civilization::civ_color);
CIV3_ADAPTER(player_dark_color, civ3::players::dark_color);
CIV3_ADAPTER(civilization_dark_color, civ3::biq::civilization::dark_color);
CIV3_ADAPTER(civilization_color, civ3::biq::civilization::color);
CIV3_ADAPTER(civilization_text_color, civ3::biq::civilization::text_color);
CIV3_ADAPTER(race_player, civ3::biq::civilization::player);
CIV3_ADAPTER(race_in_play, civ3::biq::civilization::in_play);
CIV3_ADAPTER(government_leader_title, civ3::biq::government::leader_title);
