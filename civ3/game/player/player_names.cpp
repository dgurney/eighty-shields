// The players' names, titles and colours, and their civilizations' players
// (civ3/include/civ3/game/player.h, biq/civilization.h). A player with a
// custom leader (the new game's screen, a network game's setup) has its own
// texts where they are set, else its RACE record's, whose getters also set
// the grammar's gender and plurality for the text that follows.

#include "civ3/engine/files.h"
#include "civ3/engine/state.h"
#include "civ3/engine/snippets.h"
#include "civ3/engine/text.h"
#include "civ3/game/labels.h"
#include "civ3/game/scenario.h"
#include "civ3/crt/runtime.h"
#include "platform/cp1252.h"
#include "civ3/engine/pcx.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/guest/frame.h"
#include "civ3/guest/override.h"
#include "civ3/guest/platform.h"
#include "civ3/game/state.h"
#include "civ3/raw.h"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <iterator>
#include <string_view>
#include <utility>

namespace {

using civ3::Player;
using civ3::biq::Civilization;

Civilization race_of(const Player& p) {
	return civ3::the_scenario().civilizations()[p.race()];
}

// The grammar's gender for the text that follows, in the singular.
void set_gender(int32_t gender) {
	civ3::text_param_default_plural() = 0;
	civ3::text_param_default_gender() = gender;
}

// Whether a text is set: its first byte, as the original tests it.
template <size_t N> bool set(civ3::FixedString<N>& t) { return t[0] != 0; }

// A colour scheme's palette entry, as an opaque RGB555 pixel: the original
// asks jgl's IsRGB565 (slot 0xb4), which answers 0 (jgl/include/jgl/surface.h,
// SurfaceFormat). A scheme's palette always has its jgl palette; without one
// the original reads the bytes at address 0.
uint32_t scheme_pixel(int32_t scheme, uint32_t entry) {
	const civ3::JglPalette palette = civ3::drawing_palette(*civ3::player_palettes()[scheme]);
	const uint8_t* const rgb = civ3::raw_bytes(palette ? palette.entry_colour(entry) : civ3::gaddr<uint8_t>(nullptr));
	const uint32_t r = rgb[0], g = rgb[1], b = rgb[2];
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
	platform::cp1252::copy_bounded(civ3::host_buffer(out), civ3::host_text(text), static_cast<uint32_t>(size));
	civ3::engine::text_change_case(out, 0);
}

// "his" or "her" (the labels 0xe7 and 0xe8), as leader_pronoun.
void leader_possessive(Player p, gaddr<char> out, int32_t size) {
	const uint32_t key = leader_gender(p) == 1 ? 0xe8 : 0xe7;
	const gaddr<const char> label = civ3::text_labels()[key].get();
	const gaddr<char> text = civ3::engine::text_buffer_check_ptr(civ3::the_text_buffer(), label);
	platform::cp1252::copy_bounded(civ3::host_buffer(out), civ3::host_text(text), static_cast<uint32_t>(size));
	civ3::engine::text_change_case(out, 0);
}

// Its colours: the civilization's (the scheme's entry 0x42), the dark one
// (0x43), the bright one (0x44) and the text's (0x45).
uint32_t civ_color(Player p) { return biq::civilization::civ_color(race_of(p), p.colour()); }

uint32_t dark_color(Player p) { return biq::civilization::dark_color(race_of(p), p.colour()); }

uint32_t color(Player p) { return biq::civilization::color(race_of(p), p.colour()); }

uint32_t text_color(Player p) { return biq::civilization::text_color(race_of(p), p.colour()); }

// The hotseat setup copies its records' texts (0x104 bytes each) with strcpy
// into the custom leader's fields of 0x18 to 0x28 bytes. A longer text runs
// on, its NUL included, into the fields after it in the player, as far as
// hotseat_accepted: 0x104 bytes from custom_leader_name end at 0x1200,
// before password. Those fields are saved, so the spill is written into each
// in turn.
void copy_custom_text(Player p, CustomText field, std::string_view text) {
	text = text.substr(0, text.find('\0'));
	const auto bytes = [](auto&& f) { return std::pair{civ3::raw_bytes(f.ptr()), uint32_t{sizeof(f)}}; };
	// pad1 (0x11b6, 2 bytes) comes after destroyed_by; nothing reads it, so
	// its bytes are passed over (no address).
	const auto pad1 = std::pair{static_cast<uint8_t*>(nullptr), uint32_t{sizeof(Player::Layout::pad1)}};
	const std::pair<uint8_t*, uint32_t> fields[] = {
		bytes(p.custom_leader_name()), bytes(p.custom_leader_title()), bytes(p.custom_formal_name()), bytes(p.custom_noun()),
		bytes(p.custom_adjective()),
		{civ3::raw_bytes(p.custom_gender().ptr()), 4}, {civ3::raw_bytes(p.custom_198().ptr()), 4},
		{civ3::raw_bytes(p.arrays_allocated().ptr()), 1}, {civ3::raw_bytes(p.destroyed_by().ptr()), 1}, pad1,
		{civ3::raw_bytes(p.score_parts().ptr()), 16}, {civ3::raw_bytes(p.airbase_count().ptr()), 4},
		{civ3::raw_bytes(p.victory_points().ptr()), 16}, {civ3::raw_bytes(p.radar_tower_count().ptr()), 4},
		{civ3::raw_bytes(p.outpost_count().ptr()), 4}, {civ3::raw_bytes(p.hotseat_accepted().ptr()), 32},
	};
	size_t at = 0;
	const size_t total = text.size() + 1;
	for (size_t k = static_cast<size_t>(field); k < std::size(fields) && at < total; ++k) {
		const auto [to, size] = fields[k];
		const size_t n = std::min<size_t>(size, total - at);
		if (to && at < text.size()) std::memcpy(to, text.data() + at, std::min(n, text.size() - at));
		if (to && at + n == total) to[n - 1] = 0;
		at += n;
	}
	if (at < total) platform::fatal("a custom leader's text past Player::hotseat_accepted");
}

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
		if (i <= last && civ3::player(i).race() == r.id()) return i;
	return -1;
}

// Its bit of the game's races in play: not 0 when a player plays it.
uint32_t in_play(Civilization r) { return (1u << (static_cast<uint32_t>(r.id()) & 31)) & the_game().races(); }

} // namespace civ3::biq::civilization

namespace civ3::biq::government {

// A ruler's title of the government, for a leader of `gender` (0 or 1): one
// of its pairs drawn at random where it has more than none, the masculine
// one where the pair has no feminine. The object in ecx is unread.
gaddr<char> leader_title(gaddr<const void>, int32_t gov, int32_t gender) {
	const Government g = civ3::the_scenario().governments()[gov];
	const uint32_t pairs = static_cast<uint32_t>(g.ruler_title_pairs()) & 0xffff;
	const uint32_t pair = pairs == 0 ? 0 : (static_cast<uint32_t>(static_cast<int32_t>(civ3::crt::rand()) % static_cast<int32_t>(pairs)) & 0xffff);
	civ3::FixedString<32>& title = g.ruler_titles()[pair][gender];
	if (set(title)) return title.ptr();
	return g.ruler_titles()[pair][0].ptr();
}

} // namespace civ3::biq::government

