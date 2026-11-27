// The players' names, titles and colours, and their civilizations' players
// (civ3/include/civ3/game/player.h, biq/civilization.h). A player with a
// custom leader (the new game's screen, a network game's setup) has its own
// texts where they are set, else its RACE record's, whose getters also set
// the grammar's gender and plurality for the text that follows.

#include "civ3/engine/files.h"
#include "civ3/engine/snippets.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/native/text_helpers.h"
#include "civ3/game/labels.h"
#include "civ3/game/scenario.h"
#include "civ3/crt/runtime.h"
#include "platform/cp1252.h"
#include "civ3/engine/pcx.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/override.h"
#include "civ3/guest/platform.h"

namespace {

using civ3::Player;
using civ3::biq::Civilization;
uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

Civilization race_of(const Player& p) {
	return civ3::the_scenario().civilizations()[u32(p.race())];
}

// The grammar's gender for the text that follows, in the singular.
void set_gender(int32_t gender) {
	civ3::snippet_state::default_plural() = 0;
	civ3::snippet_state::default_gender() = gender;
}

// Whether a text is set: its first byte, as the original tests it.
template <size_t N> bool set(const civ3::Text<N>& t) { return t.bytes()[0] != 0; }

CIV3_GLOBAL(player_palette_schemes, player_palettes, civ3::gaddr<civ3::Palette>[32]);

// A colour scheme's palette entry, as an opaque RGB555 pixel: the original
// asks jgl's IsRGB565 (slot 0xb4), which answers 0 (jgl/include/jgl/surface.h,
// SurfaceFormat). A scheme's palette always has its jgl palette; without one
// the original reads the bytes at address 0.
uint32_t scheme_pixel(int32_t scheme, uint32_t entry) {
	const civ3::JglPalette palette = civ3::drawing_palette(*player_palette_schemes()[u32(scheme)]);
	const civ3::Bytes rgb(palette ? palette.entry_colour(entry) : civ3::gaddr<uint8_t>(nullptr));
	const uint32_t r = rgb.at<uint8_t>(0), g = rgb.at<uint8_t>(1), b = rgb.at<uint8_t>(2);
	return ((r >> 3 | 0xffe00000u) << 5 | g >> 3) << 5 | b >> 3;
}

} // namespace

namespace civ3::players {

gaddr<char> civ_adjective(Player p) {
	if (set(p.custom_adjective())) return p.custom_adjective().ptr();
	return race_of(p).get_adjective().as<char>();
}

gaddr<char> civ_noun(Player p) {
	if (set(p.custom_noun())) return p.custom_noun().ptr();
	return race_of(p).get_noun().as<char>();
}

gaddr<char> civ_formal_name(Player p) {
	if (set(p.custom_formal_name())) return p.custom_formal_name().ptr();
	return race_of(p).get_name().as<char>();
}

gaddr<char> leader_name_text(Player p) {
	if (!set(p.custom_leader_name())) return race_of(p).get_leader_name_text().as<char>();
	set_gender(p.custom_gender());
	return p.custom_leader_name().ptr();
}
gaddr<char> leader_name(Player p) { return leader_name_text(p); }

// A custom title takes the gender of the custom leader, or of the
// civilization's where only the title is set.
gaddr<char> leader_title_text(Player p) {
	if (!set(p.custom_leader_title())) return race_of(p).get_leader_title_text().as<char>();
	set_gender(set(p.custom_leader_name()) ? p.custom_gender().get() : race_of(p).leader_gender().get());
	return p.custom_leader_title().ptr();
}
gaddr<char> leader_title(Player p) { return leader_title_text(p); }

int32_t leader_gender(Player p) {
	if (set(p.custom_leader_name())) return p.custom_gender();
	return race_of(p).leader_gender();
}

// "he" or "she" (the labels 0xe9 and 0xea), at most `size` bytes with its
// NUL, into `out`, with the default parameter's text replaced.
void leader_pronoun(Player p, gaddr<char> out, int32_t size) {
	const uint32_t key = leader_gender(p) == 1 ? 0xea : 0xe9;
	const gaddr<const char> label = civ3::text_labels()[key].get();
	const gaddr<char> text = civ3::engine::text_buffer_check_ptr(civ3::the_text_buffer(), label);
	platform::cp1252::copy_bounded(civ3::host_buffer(out), civ3::host_text(text), u32(size));
	civ3::engine::text_change_case(out, 0);
}

// "his" or "her" (the labels 0xe7 and 0xe8), as leader_pronoun.
void leader_possessive(Player p, gaddr<char> out, int32_t size) {
	const uint32_t key = leader_gender(p) == 1 ? 0xe8 : 0xe7;
	const gaddr<const char> label = civ3::text_labels()[key].get();
	const gaddr<char> text = civ3::engine::text_buffer_check_ptr(civ3::the_text_buffer(), label);
	platform::cp1252::copy_bounded(civ3::host_buffer(out), civ3::host_text(text), u32(size));
	civ3::engine::text_change_case(out, 0);
}

// Its colours: the civilization's (the scheme's entry 0x42), the dark one
// (0x43), the bright one (0x44) and the text's (0x45).
uint32_t civ_color(Player p) { return biq::civilization::civ_color(race_of(p), p.colour()); }

uint32_t dark_color(Player p) { return biq::civilization::dark_color(race_of(p), p.colour()); }

uint32_t color(Player p) { return biq::civilization::color(race_of(p), p.colour()); }

uint32_t text_color(Player p) { return biq::civilization::text_color(race_of(p), p.colour()); }

} // namespace civ3::players

namespace civ3::biq::civilization {

// The record's `this` is unread: the colours are the scheme's.
uint32_t civ_color(Civilization, int32_t scheme) { return scheme_pixel(scheme, 0x42); }
uint32_t dark_color(Civilization, int32_t scheme) { return scheme_pixel(scheme, 0x43); }
uint32_t color(Civilization, int32_t scheme) { return scheme_pixel(scheme, 0x44); }
uint32_t text_color(Civilization, int32_t scheme) { return scheme_pixel(scheme, 0x45); }

// The player that plays the civilization, of those up to the game's last, or
// -1; the original runs over all 32 and compares those alone.
int32_t player(Civilization r) {
	const int32_t last = the_game().last_player();
	for (int32_t i = 0; i < static_cast<int32_t>(Player::count); ++i)
		if (i <= last && civ3::player(u32(i)).race() == r.id()) return i;
	return -1;
}

// Its bit of the game's races in play: not 0 when a player plays it.
uint32_t in_play(Civilization r) { return (1u << (u32(r.id()) & 31)) & the_game().races(); }

} // namespace civ3::biq::civilization

namespace civ3::biq::government {

// A ruler's title of the government, for a leader of `gender` (0 or 1): one
// of its pairs drawn at random where it has more than none, the masculine
// one where the pair has no feminine. The object in ecx is unread.
gaddr<char> leader_title(gaddr<const void>, int32_t gov, int32_t gender) {
	const Government g = civ3::the_scenario().governments()[u32(gov)];
	const uint32_t pairs = u32(g.ruler_title_pairs()) & 0xffff;
	const uint32_t pair = pairs == 0 ? 0 : (u32(static_cast<int32_t>(civ3::crt::rand()) % static_cast<int32_t>(pairs)) & 0xffff);
	const Text<32> title = g.ruler_titles()[pair][u32(gender)];
	if (set(title)) return title.ptr();
	return g.ruler_titles()[pair][0].ptr();
}

} // namespace civ3::biq::government

