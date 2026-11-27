// The advisors' screens (civ3/include/civ3/ui/advisors.h).

#include "civ3/ui/native/ui_styles.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/files.h"
#include "civ3/image_strings.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/guest/code.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/engine/native/surface.h"
#include "civ3/game/audio.h"
#include "civ3/ui/native/game_popup_slots.h"
#include "civ3/ui/native/button_input.h"
#include "civ3/ui/native/scroll_bar_input.h"
#include "civ3/ui/main_screen.h"
#include "civ3/engine/native/files.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/text_fields.h"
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
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(list_part_set_bounds);
CIV3_HAND_WRITTEN(check_box_reset);
CIV3_HAND_WRITTEN(check_box_set_text);
CIV3_HAND_WRITTEN(check_box_set_checked);
CIV3_HAND_WRITTEN(scroll_bar_create);
CIV3_HAND_WRITTEN(button_set_text);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// lstrcpynA's: at most n - 1 bytes, and a NUL after them.
void copy_line(rc::Cpu& c, gaddr<char> to, gaddr<const char> from, uint32_t n) {
	const Bytes source(c, from), destination(c, to);
	uint32_t k = 0;
	for (; k + 1 < n; ++k) {
		const uint8_t b = source.at<uint8_t>(k);
		if (!b) break;
		destination.at<uint8_t>(k) = b;
	}
	destination.at<uint8_t>(k) = 0;
}

// The advisor's sound and word when shown, with its fade reset.
void announce(rc::Cpu& c, uint32_t depth, Advisor self, uint32_t sound) {
	if (self.kind_at(c, depth) == 6) return;
	civ3::direct_at<civ3::game::play_sound_effect>(c, depth, sound);
	self.said_at() = civ3::platform_at<platform::timer::milliseconds>(c, depth);
	self.fading() = 0;
	direct_at<advisor_advice>(c, depth, civ3::the_advisor_words(c),
	                          self.kind_at(c, depth));
}

// A section of Text\labels.txt, where it opens, read a line at a time
// into the destination label buffers.
template <size_t N>
void read_section(rc::Cpu& c, uint32_t depth, TextReader reader, gaddr<const char> name,
                  Array<Text<0x104>, N> lines, uint32_t count = N) {
	const gaddr<char> labels = direct_at<paths::scenario_resolve>(
	    c, depth, civ3::the_scenario(c), gaddr<const char>(::civ3::image_strings::labels_file(c).get()), true);
	if (civ3::direct_at<civ3::engine::text_reader_open>(c, depth, reader, labels, name)) return;
	for (uint32_t k = 0; k < count; ++k)
		copy_line(c, lines[k].ptr(), civ3::direct_at<civ3::engine::text_reader_read_line>(c, depth,
			reader), 0x104);
}

void destruct_reader(rc::Cpu& c, uint32_t depth, TextReader reader) {
	reader.vtable() = CIV3_VTABLE(text_reader_vtable);
	civ3::direct_at<civ3::engine::text_reader_base_destruct>(c, depth, reader);
}

// A button shown (its slot 4, with 0) or hidden (8).
// The control is a button, a check box's form or a scroll bar: a window at
// its start.
template <class Control> void show_button(rc::Cpu& c, uint32_t depth, Control button, bool shown) {
	const Window window = button.template as<Window>();
	if (shown)
		window.open_at(c, depth, 0);
	else
		window.close_at(c, depth);
}

// A picture read where the scenario resolves `name`, of the palette's
// `mode`.
void read_picture(rc::Cpu& c, uint32_t depth, Surface surface, gaddr<const char> name, uint32_t mode) {
	const gaddr<char> path =
	    direct_at<paths::scenario_resolve>(c, depth, civ3::the_scenario(c), gaddr<const char>(name), true);
	civ3::direct_at<civ3::engine::pcx_read>(c, depth, surface, path, civ3::Palette::none(c), 0, 0x100, mode);
}

// A sprite made in a block of the heap, or none.
Sprite new_sprite(rc::Cpu& c, uint32_t depth) {
	const gaddr<void> block = direct_at<crt::operator_new>(c, depth, Sprite::size);
	return block ? civ3::direct_at<civ3::engine::sprite_construct>(c, depth, Sprite(c, block.as<Sprite>())) : Sprite::none(c);
}

// An array of three sprites in a block of the heap (its count before it),
// or none.
gaddr<Sprite> new_sprites(rc::Cpu& c, uint32_t depth) {
	const gaddr<void> block = direct_at<crt::operator_new>(c, depth, 3 * Sprite::size + civ3::SpriteArray::header_size);
	if (!block) return nullptr;
	deref(c, block.as<int32_t>()) = 3;
	const gaddr<Sprite> sprites = (block.as<uint8_t>() + civ3::SpriteArray::header_size).as<Sprite>();
	direct_at<crt::eh_vector_constructor_iterator>(c, depth, sprites, Sprite::size, 3,
	                                               ::civ3::code_of<&civ3::engine::sprite_construct>(), ::civ3::code_of<&civ3::engine::sprite_destruct>());
	return sprites;
}

} // namespace

void advisors_evaluate(rc::Cpu& c, AdvisorsForm self, gaddr<char> line, gaddr<int32_t> advisor, gaddr<int32_t> mood) {
	// Its frame's 0xc bytes and four registers saved.
	constexpr uint32_t depth = 0x1c;
	if (advisor) deref(c, advisor) = 0;
	if (mood) deref(c, mood) = 0;
	bool named = false, moody = false;
	// The first of `count` texts at `at` that the line starts with, case
	// aside: the line past it and its spaces, its index kept at `out`.
	const auto match = [&](gaddr<char[260]> at, int32_t count, bool& found, gaddr<int32_t> out) {
		for (int32_t k = 0; line && !found && k < count; ++k) {
			const gaddr<char[260]> text = at.plus(k);
			const auto n = static_cast<uint32_t>(Bytes(c, text).str().size());
			if (!crt::starts_ignoring_case(c, line, text.as<const char>(), n)) continue;
			found = true;
			line += n;
			civ3::direct_at<civ3::engine::string_trim_start>(c, depth, line);
			if (out) deref(c, out) = k;
		}
	};
	for (int32_t pass = 0; line && !(named && moody) && pass < 2; ++pass) {
		match(self.tab_names().ptr(), 6, named, advisor);
		match(self.mood_names().ptr(), 4, moody, mood);
	}
}

void advisor_say(rc::Cpu& c, AdvisorWords self, int32_t other) {
	civ3::the_advisors(c).mood() = 0;
	self.trade_word().bytes()[0] = 0;
	do {
		if (++self.kind() > 10) self.kind() = 0;
	} while (!direct_at<foreign_advisor_word>(c, 0xc, self, self.trade_word().ptr(), other));
}

void advisor_say_key(rc::Cpu& c, AdvisorWords self, int32_t advisor, gaddr<const char> name) {
	if (advisor == 6) return;
	constexpr uint32_t depth = 4;
	const gaddr<char> word = self.words()[u32(advisor)].ptr();
	self.words()[u32(advisor)].bytes()[0] = 0;
	const gaddr<char> script = direct_at<paths::scenario_resolve>(
	    c, depth, civ3::the_scenario(c), gaddr<const char>(::civ3::image_strings::script_file(c).get()), true);
	if (civ3::direct_at<civ3::engine::text_open>(c, depth, script, name)) return;
	civ3::direct_at<civ3::engine::text_read_line>(c, depth);
	civ3::direct_at<civ3::engine::process_text_snippet>(c, depth, prefs::value(c).get(), word);
}

// The section `name` of the script, read where it opens, its lines (past
// a leading '#') walked for the first one whose condition is not one
// (script_line_condition gives -1) and that one's text made `into`; the
// conditions' values kept (advice_value) from advisors_evaluate's second
// result (at `value_at`, its first at `other_at`), with the line's parse
// position at `line_at`. Whether the section opened.
bool advisor_say_script(rc::Cpu& c, uint32_t depth, gaddr<const char> name, gaddr<char> into, gaddr<gaddr<char>> line_at, gaddr<int32_t> other_at,
                        gaddr<int32_t> value_at) {
	const global_t<gaddr<const char>> parse = prefs::value(c);
	const gaddr<char> script = direct_at<paths::scenario_resolve>(
	    c, depth, civ3::the_scenario(c), gaddr<const char>(::civ3::image_strings::script_file(c).get()), true);
	if (civ3::direct_at<civ3::engine::text_open>(c, depth, script, name)) return false;
	civ3::direct_at<civ3::engine::text_read_line>(c, depth);
	for (;;) {
		if (Bytes(c, parse.get()).at<uint8_t>(0) == '#') parse.set(parse.get() + 1);
		deref(c, line_at) = parse.get().as<char>();
		const auto kind = civ3::direct_at<civ3::ui::script_line_condition>(c, depth, line_at);
		if (kind == -1) {
			civ3::direct_at<civ3::engine::process_text_snippet>(c, depth, parse.get(), into);
			return true;
		}
		if (kind == 0) {
			civ3::direct_at<civ3::ui::advisors_evaluate>(c, depth, civ3::the_advisors(c),
				deref(c, line_at).get(), other_at, value_at);
			civ3::the_advisors(c).mood() = deref(c, value_at).get();
		}
		parse.set(parse.get() - 1);
		civ3::direct_at<civ3::engine::text_read_line>(c, depth);
	}
}

// The section `name` of the script, its lines (past a leading '#')
// skipped while script_line_skip says so, the next one's text made `into`.
void advisor_say_skipping(rc::Cpu& c, uint32_t depth, gaddr<const void>, gaddr<const char> name, gaddr<char> into) {
	const global_t<gaddr<const char>> parse = prefs::value(c);
	const gaddr<char> script = direct_at<paths::scenario_resolve>(
	    c, depth, civ3::the_scenario(c), gaddr<const char>(::civ3::image_strings::script_file(c).get()), true);
	if (civ3::direct_at<civ3::engine::text_open>(c, depth, script, name)) return;
	civ3::direct_at<civ3::engine::text_read_line>(c, depth);
	const auto line = [&] {
		if (Bytes(c, parse.get()).at<uint8_t>(0) == '#') parse.set(parse.get() + 1);
		return parse.get();
	};
	while (static_cast<uint8_t>(direct_at<script_line_skip>(c, depth, line().as<char>()))) {
		parse.set(parse.get() - 1);
		civ3::direct_at<civ3::engine::text_read_line>(c, depth);
	}
	civ3::direct_at<civ3::engine::process_text_snippet>(c, depth, parse.get(), into);
}

namespace {

biq::Civilization player_civilization(rc::Cpu& c, int32_t player_id) {
	return the_scenario(c).civilizations()[u32(player(c, player_id).race())];
}

} // namespace

bool foreign_advisor_word(rc::Cpu& c, AdvisorWords self, gaddr<char> text, int32_t other) {
	// The scripts' parse position and their conditions' results, and a
	// pronoun's buffer, where the original's frame has them; the calls go
	// below it.
	constexpr uint32_t depth = 0x120;

	civ3::storage_t<gaddr<char>> line_at_storage{};
	const gaddr<gaddr<char>> line_at = civ3::local_view<gaddr<char>>(line_at_storage).ptr();
	civ3::storage_t<int32_t> value_at_storage{};
	civ3::storage_t<int32_t> other_at_storage{};
	const gaddr<int32_t> other_at = civ3::local_view<int32_t>(other_at_storage).ptr(), value_at = civ3::local_view<int32_t>(value_at_storage).ptr();
	civ3::storage_t<char[0xa]> pronoun_storage{};
	const gaddr<char> pronoun = civ3::local_view<char[0xa]>(pronoun_storage).ptr();
	const auto me = [&] { return civ3::the_main_screen(c).screen_player().get(); };
	const auto param = [&](uint32_t index, gaddr<char> s) { civ3::direct_at<civ3::engine::text_param_string>(c, depth,
		index, s, -1, -1); };
	const auto adjective = [&](int32_t p) { return civ3::direct_at<civ3::players::civ_adjective>(c, depth,
		player(c, p)); };
	const auto skipping = [&](gaddr<const char> name) {
		advisor_say_skipping(c, depth, self.ptr(), name, text);
		return true;
	};
	const auto script = [&](gaddr<const char> name) {
		advisor_say_script(c, depth, name, text, line_at, other_at, value_at);
		return true;
	};
	// The more, the less or the same of a count of the two players': the
	// other's at least `more_n / more_d` of the player's, at most `less_n /
	// less_d`, or between.
	const auto compare = [&](int32_t mine, int32_t theirs, int32_t more_n, int32_t more_d, int32_t less_n, int32_t less_d,
	                         gaddr<const char> more, gaddr<const char> less, gaddr<const char> equal, bool conditions) {
		gaddr<const char> name = equal;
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
		if (!(player(c, me()).contact()[u32(other)] & 1)) return skipping(::source_literals::str_dipl_foreign_have_not_met.ptr());
		if (player(c, me()).relations()[u32(other)][1] > 0) {
			param(0, civ3::direct_at<civ3::players::leader_name>(c, depth, them));
			// The possessive is written into the pronoun's buffer.
			civ3::direct_at<civ3::players::leader_possessive>(c, depth, them, pronoun, 0xa);
			param(1, pronoun);
			return skipping(::source_literals::str_dipl_foreign_liar.ptr());
		} else {
			const auto betrayed = static_cast<int32_t>(
			    static_cast<uint32_t>(civ3::direct_at<civ3::players::third_of_relation_1>(c, depth, them, me())));
			if (betrayed == -1) return false;
			param(0, civ3::direct_at<civ3::players::leader_name>(c, depth, them));
			param(1, civ3::direct_at<civ3::players::civ_noun>(c, depth, player(c, betrayed)));
			return skipping(::source_literals::str_dipl_foreign_betrayal.ptr());
		}
	case 1: { // a trade of the two: what one has to spare that the other
		      // lacks, or what the other can import
		if (!civ3::direct_at<civ3::players::trade_route_to>(c, depth,
			player(c, me()), other, true))
			return false;
		int32_t count = 0;
		const int32_t way = static_cast<int32_t>(civ3::direct_at<civ3::crt::rand>(c, depth)) % 3;
		const int32_t from = way == 1 ? other : me(), to = way == 1 ? me() : other;
		const auto goods = [&] { return civ3::the_scenario(c).resource_count().get(); };
		const auto amount = [&](int32_t g) {
			return static_cast<int32_t>(
			    civ3::direct_at<civ3::ui::trade_net_resource_amount>(c, depth, the_trade_advisor(c), g, from, to));
		};
		if (goods() <= 0) return false;
		for (int32_t g = 0; g < goods(); ++g)
			if (amount(g) > 1) ++count;
		if (!count) return false;
		int32_t pick = static_cast<int32_t>(civ3::direct_at<civ3::crt::rand>(c, depth)) % count;
		const auto good_name = [&](int32_t g) {
			return civ3::the_scenario(c).resources()[u32(g)].name().ptr();
		};
		if (goods() <= 0) return false;
		for (int32_t g = 0; g < goods(); ++g) {
			if (amount(g) <= 1) continue;
			if (way == 2 && !static_cast<uint8_t>(civ3::direct_at<civ3::players::can_import_from>(c, depth,
				them, me(), g, false, 0, true)))
				continue;
			if (pick) {
				--pick;
				continue;
			}
			if (way == 2) {
				const int32_t n = amount(g);
				param(0, civ3::direct_at<civ3::players::civ_noun>(c, depth, them));
				param(1, good_name(g));
				civ3::direct_at<civ3::engine::text_param_int>(c, depth, 0, n);
				return skipping(::source_literals::str_dipl_trade_has_route_surplus.ptr());
			}
			param(0, civ3::direct_at<civ3::players::civ_noun>(c, depth, them));
			param(1, good_name(g));
			return skipping(way == 1 ? ::source_literals::str_dipl_trade_has_route_them.ptr() : ::source_literals::str_dipl_trade_has_route.ptr());
		}
		return false;
	}
	case 2: // the two militaries
		return compare(player(c, me()).military_unit_count(), them.military_unit_count(), 4, 3, 2, 3,
		               ::source_literals::str_dipl_military_more.ptr(), ::source_literals::str_dipl_military_less.ptr(), ::source_literals::str_dipl_military_equal.ptr(),
		               false);
	case 3: // the two sciences [guess: their technologies' counts]
		return compare(player(c, me()).tech_count(), them.tech_count(), 5, 4, 3, 4, ::source_literals::str_dipl_science_more.ptr(),
		               ::source_literals::str_dipl_science_less.ptr(), ::source_literals::str_dipl_science_equal.ptr(), true);
	case 4: // the two cultures
		param(0, civ3::direct_at<civ3::ui::culture_compare_text>(c, depth, civ3::culture::opinion_receiver(c).ptr(),
			them.culture().total(), player(c, me()).culture().total()));
		param(1, adjective(other));
		return script(::source_literals::str_dipl_cultural.ptr());
	case 5: { // the other's best unit
		const auto best = civ3::direct_at<civ3::players::best_unit>(c, depth,
			them);
		if (best == -1) return false;
		param(0, adjective(other));
		param(1, civ3::the_scenario(c).unit_types()[u32(best)].name().ptr());
		return script(::source_literals::str_dipl_best_unit.ptr());
	}
	case 6: // its acts of aggression, at peace
		if (player(c, me()).at_war()[u32(other)]) return false;
		if (player(c, me()).relations()[u32(other)][5] <= 0) return false;
		param(0, adjective(other));
		return script(::source_literals::str_dipl_act_of_aggression.ptr());
	case 7: { // the other's culture against the player's, with the
		      // condition's value turned over (0 and 2 swapped) and 0 unless
		      // the player's is below three quarters of the other's
		param(0, civ3::direct_at<civ3::ui::culture_compare_text>(c, depth, civ3::culture::opinion_receiver(c).ptr(),
			player(c, me()).culture().total(), them.culture().total()));
		param(1, adjective(other));
		advisor_say_script(c, depth, ::source_literals::str_dipl_their_cultural.ptr(), text, line_at, other_at, value_at);
		Field<int32_t> value = civ3::the_advisors(c).mood();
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
		               ::source_literals::str_dipl_their_science_less.ptr(), ::source_literals::str_dipl_their_science_more.ptr(),
		               ::source_literals::str_dipl_their_science_equal.ptr(), true);
	case 9: { // the player's best unit, which the other fears
		const auto best = civ3::direct_at<civ3::players::best_unit>(c, depth,
			player(c, me()));
		if (best == -1) return false;
		param(0, adjective(other));
		param(1, civ3::the_scenario(c).unit_types()[u32(best)].name().ptr());
		return script(::source_literals::str_dipl_fear.ptr());
	}
	default:
		return false;
	}
}

bool advisor_quip(rc::Cpu& c, AdvisorWords self, int32_t advisor) {
	// The locals, where the original's frame has them: the city the
	// military quip saw last [guess] (read before it is set, as the
	// original does), the scripts' parse position and their conditions'
	// results.
	constexpr uint32_t depth = 0x58;
	int32_t other = 0, value = 0;
	civ3::storage_t<gaddr<City>> last_city_storage{};
	Ptr<City> last_city = civ3::local_view<gaddr<City>>(last_city_storage);
	civ3::storage_t<gaddr<char>> line_at_storage{};
	const gaddr<gaddr<char>> line_at = civ3::local_view<gaddr<char>>(line_at_storage).ptr();
	const auto words = [&](int32_t k) { return self.words()[u32(k)].ptr(); };
	const auto rand = [&] { return static_cast<int32_t>(civ3::direct_at<civ3::crt::rand>(c, depth)); };
	const auto me = [&] { return civ3::the_main_screen(c).screen_player().get(); };
	// One time in 500.
	if (static_cast<int16_t>(rand() % 500) != 0) return false;
	bool said = false;
	// The quips, from one of eight by rand, then each after it, until one is
	// said; the eighth (0), the advisor's angry default, always is.
	int32_t quip = (rand() % 8) & 0xffff;
	City city = *last_city;
	const auto in_game = [&](int32_t p) { return (the_game(c).player_bits() & (1u << (player(c, p).id() & 31))) != 0; };
	const auto met = [&](int32_t p) { return (player(c, me()).contact()[u32(p)] & 1) != 0; };
	const IdList cities = the_city_list(c);
	for (;;) {
		switch (quip) {
		case 1: { // asleep: between 23 and 6 o'clock
			const int hour = platform::timer::local_time(c).fields.tm_hour;
			if (hour >= 0x17 || hour <= 6) {
				advisor_say_skipping(c, depth, self.ptr(), ::source_literals::str_quip_timesleep.ptr(), words(advisor));
				said = true;
			}
			break;
		}
		case 2: // the cultural advisor's mystery
			if (advisor != 4) break;
			advisor_say_skipping(c, depth, self.ptr(), ::source_literals::str_quip_mysterious.ptr(), words(4));
			said = true;
			break;
		case 3: // the foreign advisor on another civilization the player has met
			if (advisor != 3) break;
			for (int32_t p = (rand() % 32) & 0xffff, k = 0; !said && k < 32; ++k) {
				p = (p + 1) % 32;
				if (!in_game(p) || p == me() || p == 0 || !met(p)) continue;
				civ3::direct_at<civ3::engine::text_param_string>(c, depth, 0,
					player_civilization(c, me()).get_name_at(c, depth), -1, -1);
				civ3::direct_at<civ3::engine::text_param_string>(c, depth, 1,
					player_civilization(c, p).get_name_at(c, depth), -1, -1);
				advisor_say_skipping(c, depth, self.ptr(), ::source_literals::str_quip_goodevil.ptr(), words(3));
				said = true;
			}
			break;
		case 4: { // the military advisor on a wonder that is built, or one of
		          // the player's cities has, and is not obsolete for the last
		          // city seen
			if (advisor != 2) break;
			const auto buildings = civ3::the_scenario(c).buildings();
			for (int32_t b = 0; !said && b < civ3::the_scenario(c).building_count().get(); ++b) {
				if (city && direct_at<cities::improvement_obsolete>(c, depth, city, b)) continue;
				const biq::Building rec = buildings[u32(b)];
				if (!(rec.wonder_flags() & 0x100)) continue;
				if ((rec.characteristics() & 4) == 4) {
					if (civ3::direct_at<civ3::game::wonder_built>(c, depth,
						the_game(c), b)) said = true;
				} else if ((rec.characteristics() & 8) == 8) {
					for (int32_t id = 0; id <= cities.last(); ++id) {
						city = cities.at_address<City>(cities.object(id));
						if (city && city.owner() == u32(me()) &&
						    direct_at<cities::has_improvement>(c, depth, city, b, true))
							said = true;
					}
				}
			}
			if (!said) break;
			advisor_say_script(c, depth, ::source_literals::str_quip_militarynuke.ptr(), words(advisor), line_at, civ3::local_view<int32_t>(other).ptr(), civ3::local_view<int32_t>(value).ptr());
			break;
		}
		case 5: // the domestic advisor on a city of the player's in disorder
			if (advisor != 0) break;
			for (int32_t id = 0; !said && id <= cities.last(); ++id) {
				city = cities.at_address<City>(cities.object(id));
				if (!city || city.owner() != u32(me()) || !(city.status() & 1)) continue;
				civ3::direct_at<civ3::engine::text_param_string>(c, depth, 0, city.name().ptr(), -1, -1);
				advisor_say_script(c, depth, ::source_literals::str_quip_disordernews.ptr(), words(0), line_at, civ3::local_view<int32_t>(other).ptr(), civ3::local_view<int32_t>(value).ptr());
				said = true;
			}
			break;
		case 6: // the science advisor's carrot
			if (advisor != 5) break;
			advisor_say_script(c, depth, ::source_literals::str_quip_carrot.ptr(), words(5), line_at, civ3::local_view<int32_t>(other).ptr(), civ3::local_view<int32_t>(value).ptr());
			said = true;
			break;
		case 7: // the trade advisor angry
			if (advisor != 1) break;
			advisor_say_script(c, depth, ::source_literals::str_quip_advisorangry.ptr(), words(1), line_at, civ3::local_view<int32_t>(other).ptr(), civ3::local_view<int32_t>(value).ptr());
			said = true;
			break;
		default: // an advisor's default, on the player's civilization
			civ3::direct_at<civ3::engine::text_param_string>(c, depth, 0,
				player_civilization(c, me()).get_leader_title_text_at(c, depth), -1, -1);
			advisor_say_script(c, depth, ::source_literals::str_quip_advisorranddef.ptr(), words(advisor), line_at, civ3::local_view<int32_t>(other).ptr(), civ3::local_view<int32_t>(value).ptr());
			said = true;
			break;
		}
		last_city = city;
		if (said) return true;
		quip = (quip + 1) % 8;
	}
}

void advisor_advice(rc::Cpu& c, AdvisorWords self, int32_t advisor) {
	civ3::storage_t<gaddr<char>> line_at_storage{};
	if (advisor == 6) return;
	// The line's parse position and the condition's two results [guess],
	// where the original's frame has them (the first in the argument's
	// slot, which thiscall pops); the calls go below it.
	constexpr uint32_t depth = 0x18;

	const auto line_at = civ3::local_view<gaddr<char>>(line_at_storage);
	civ3::storage_t<int32_t> other_at_storage{};
	civ3::storage_t<int32_t> value_at_storage{};
	const auto value_at = civ3::local_view<int32_t>(value_at_storage), other_at = civ3::local_view<int32_t>(other_at_storage);
	const auto word = self.words()[u32(advisor)];
	const gaddr<char> text = word.ptr();
	word.bytes()[0] = 0;
	civ3::the_advisors(c).mood() = 0;
	// How many of each advisor's words it says before starting over.
	static constexpr int32_t limits[] = {5, 6, 4, 1, 6, 3};
	const auto prefs = civ3::prefs::value(c);
	for (;;) {
		if (direct_at<advisor_quip>(c, depth, self, advisor)) return;
		Field<int32_t> said = self.said()[u32(advisor)];
		said = said.get() + 1;
		const bool known = advisor >= 0 && advisor <= 5;
		if (said.get() > (known ? limits[advisor] : 0)) said = 0;
		if (!known) return;
		bool done;
		if (advisor != 3) {
			switch (advisor) {
			case 0: done = direct_at<domestic_advisor_advice>(c, depth, self, text); break;
			case 1: done = direct_at<trade_advisor_advice>(c, depth, self, text); break;
			case 2: done = direct_at<military_advisor_advice>(c, depth, self, text); break;
			case 4: done = direct_at<culture_advisor_advice>(c, depth, self, text); break;
			default: done = direct_at<science_advisor_advice>(c, depth, self, text); break;
			}
		} else {
			// The foreign advisor: a word of its own where one waits; else,
			// the first time round, its text of the player's rank, or the
			// line of FOREIGNADVICERANK in the script whose condition holds.
			if (const uint32_t pending = static_cast<uint32_t>(civ3::direct_at<civ3::ui::foreign_advisor_first_spoken>(c, depth,
				the_foreign_advisor(c)))) {
				direct_at<foreign_advice_text>(c, depth, the_foreign_advisor(c).as<Advisor>(), static_cast<int32_t>(pending),
				                              direct_at<foreign_advisor_next_word_kind>(c, depth, the_foreign_advisor(c)));
				return;
			}
			done = false;
			if (!self.said()[3]) {
				done = true;
				if (!civ3::direct_at<civ3::ui::foreign_advice_text>(c, depth,
					the_foreign_advisor(c).as<Advisor>(), -1, 0)) {
					const gaddr<char> script = direct_at<paths::scenario_resolve>(
					    c, depth, civ3::the_scenario(c), gaddr<const char>(::civ3::image_strings::script_file(c).get()),
					    true);
					if (!civ3::direct_at<civ3::engine::text_open>(c, depth, script,
						::source_literals::str_foreign_advice_rank.ptr())) {
						civ3::direct_at<civ3::engine::text_read_line>(c, depth);
						for (;;) {
							if (Bytes(c, prefs.get()).at<uint8_t>(0) == '#') prefs.set(prefs.get() + 1);
							line_at.set(prefs.get().as<char>());
							const auto kind = civ3::direct_at<civ3::ui::script_line_condition>(c,
								depth, line_at.ptr().as<gaddr<char>>());
							if (kind == -1) {
								civ3::direct_at<civ3::engine::process_text_snippet>(c, depth,
									prefs.get(), text);
								break;
							}
							if (kind == 0) {
								civ3::direct_at<civ3::ui::advisors_evaluate>(c, depth,
									civ3::the_advisors(c), line_at.get(), other_at.ptr(),
									value_at.ptr());
								civ3::the_advisors(c).mood() = value_at.get();
							}
							prefs.set(prefs.get() - 1);
							civ3::direct_at<civ3::engine::text_read_line>(c, depth);
						}
					}
				}
			}
		}
		if (done) return;
	}
}

bool trade_advisor_show(rc::Cpu& c, Advisor self) {
	// The text reader, where the original's frame has it; the calls go
	// below it.
	constexpr uint32_t depth = 0x238;
	const TradeAdvisor screen = self.as<TradeAdvisor>();
	civ3::storage_t<TextReader> reader_storage{};
	const TextReader reader = civ3::local_view<TextReader>(reader_storage);
	civ3::direct_at<civ3::engine::text_reader_construct>(c, depth, reader);
	civ3::direct_at<civ3::engine::text_reader_init>(c, depth, reader, 0x104);
	read_section(c, depth, reader, ::source_literals::str_trade_advisor.ptr(), screen.labels());
	read_section(c, depth, reader, ::source_literals::str_trade_advisor_buttons.ptr(), screen.button_text());
	announce(c, depth, self, 0x15);
	self.kind_at(c, depth);
	screen.close().control().form().window().open_at(c, depth, 0);
	const bool shown = screen.busy().get() == 0;
	destruct_reader(c, depth, reader);
	return shown;
}

bool science_advisor_show(rc::Cpu& c, Advisor self) {
	// The text reader, where the original's frame has it; the calls go
	// below it.
	constexpr uint32_t depth = 0x238;
	const ScienceAdvisor screen = self.as<ScienceAdvisor>();
	civ3::storage_t<TextReader> reader_storage{};
	const TextReader reader = civ3::local_view<TextReader>(reader_storage);
	civ3::direct_at<civ3::engine::text_reader_construct>(c, depth, reader);
	civ3::direct_at<civ3::engine::text_reader_init>(c, depth, reader, 0x104);
	read_section(c, depth, reader, ::source_literals::str_soren_advisor.ptr(), screen.player_texts());
	read_section(c, depth, reader, ::source_literals::str_soren_advisor_buttons.ptr(), screen.arrow_texts());
	civ3::direct_at<civ3::engine::text_reader_close>(c, depth, reader);
	announce(c, depth, self, 0x15);
	self.kind_at(c, depth);
	// The other players in the game, whose pages its arrows turn [guess]:
	// the first shown (0x25dc) and their list (0x25e0, as many as 0x25de).
	Field<int16_t> first = screen.first(), count = screen.count();
	first = 0;
	count = 0;
	const int32_t me = civ3::the_main_screen(c).screen_player().get();
	for (int32_t p = 1; p < 32; ++p) {
		if (!(the_game(c).player_bits() & (1u << (player(c, p).id() & 31))) || p == me) continue;
		// Reset fills 16 dwords, but the active list holds 32 halfwords.
		elements(c, screen.players().ptr().as<int16_t>())[u32(count.get())] = static_cast<int16_t>(p);
		count = static_cast<int16_t>(count.get() + 1);
	}
	show_button(c, depth, screen.back_arrow(), first.get() != 0);
	show_button(c, depth, screen.next_arrow(), first.get() + 8 < count.get());
	destruct_reader(c, depth, reader);
	return true;
}

bool culture_advisor_show(rc::Cpu& c, Advisor self) {
	// The picture's surface and the text reader, where the original's frame
	// has them; the calls go below it.
	constexpr uint32_t depth = 0x4f0;

	const CultureAdvisor screen = self.as<CultureAdvisor>();
	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	civ3::storage_t<TextReader> reader_storage{};
	const TextReader reader = civ3::local_view<TextReader>(reader_storage);
	civ3::direct_at<civ3::engine::surface_construct>(c, depth, surface);
	civ3::direct_at<civ3::engine::text_reader_construct>(c, depth, reader);
	civ3::direct_at<civ3::ui::map_view_redraw_tiles>(c, depth, civ3::MapView(c, screen.map().get()), 0);
	civ3::direct_at<civ3::ui::map_view_update>(c, depth, civ3::MapView(c, screen.map().get()));
	announce(c, depth, self, 0x15);
	self.kind_at(c, depth);
	// Its labels and art, unless it has them (0x31c9): the city view's
	// button's three pictures (an array of the heap, 0x5c3c), the arrow's
	// dot (0x5c34) and the meter (0x5c38).
	if (!screen.keeps_art().get()) {
		civ3::direct_at<civ3::engine::text_reader_init>(c, depth, reader, 0x104);
		read_section(c, depth, reader, ::source_literals::str_culture_advisor.ptr(), screen.labels());
		read_section(c, depth, reader, ::source_literals::str_culture_advisor_buttons.ptr(), screen.button_text());
		screen.view_icons() = new_sprites(c, depth);
		read_picture(c, depth, surface, ::source_literals::str_art_advisor_cityview_icon.ptr(), 2);
		for (int32_t k = 0, x = 1; x < 0x70; ++k, x += 0x25)
			civ3::direct_at<civ3::engine::sprite_from_surface>(c, depth,
				screen.city_view_sprites()[u32(k)], surface, x, 1,
				0x24, 0x1a, 1, 1);
		screen.arrow() = new_sprite(c, depth);
		read_picture(c, depth, surface, ::source_literals::str_art_arrowdot.ptr(), 1);
		civ3::direct_at<civ3::engine::sprite_copy_surface>(c, depth,
			civ3::Sprite(c, screen.arrow().get()), surface, 0, 0, 0x32, 0xd, 1, 1);
		screen.meter() = new_sprite(c, depth);
		read_picture(c, depth, surface, ::source_literals::str_art_cultureometer.ptr(), 1);
		civ3::direct_at<civ3::engine::sprite_copy_surface>(c, depth,
			civ3::Sprite(c, screen.meter().get()), surface, 1, 1, 0x49, 0xd, 1, 1);
		civ3::direct_at<civ3::engine::surface_release>(c, depth, surface);
	}
	// The city view's button, made anew with its pictures and hidden, shown
	// but in the game set-up's 0x1a72; and the other button (0x53f0) shown.
	const Button city_view = screen.view_button();
	direct_at<button_create>(c, depth, city_view, gaddr<const char>(nullptr), 0, 0x38e, 0xfd, 0x24, 0x1a, self.ptr(), 0u);
	const Array<Sprite, 3> icons = screen.city_view_sprites();
	for (uint32_t k = 0; k < icons.count; ++k) city_view.images()[k] = icons[k];
	show_button(c, depth, city_view, false);
	show_button(c, depth, screen.close_button(), true);
	show_button(c, depth, city_view, !civ3::the_scenario(c).game_setup().unknown_1a72());
	const bool shown = screen.keeps_art().get() == 0;
	destruct_reader(c, depth, reader);
	civ3::direct_at<civ3::engine::surface_destruct>(c, depth, surface);
	return shown;
}

bool domestic_advisor_show(rc::Cpu& c, Advisor self) {
	// The picture's surface and the text reader, where the original's frame
	// has them; the calls go below it.
	constexpr uint32_t depth = 0x4ec;

	const DomesticAdvisor screen = self.as<DomesticAdvisor>();
	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	civ3::storage_t<TextReader> reader_storage{};
	const TextReader reader = civ3::local_view<TextReader>(reader_storage);
	civ3::direct_at<civ3::engine::surface_construct>(c, depth, surface);
	civ3::direct_at<civ3::engine::text_reader_construct>(c, depth, reader);
	announce(c, depth, self, 0x15);
	self.kind_at(c, depth);
	// Its labels and art, unless it has them (0x7c04): the plus's and the
	// minus's three pictures each (arrays of the heap, 0x59cc and 0x59c8),
	// and the three buttons' (0x459c, from one picture read anew for each).
	if (!screen.keeps_art().get()) {
		civ3::direct_at<civ3::engine::text_reader_init>(c, depth, reader, 0x104);
		read_section(c, depth, reader, ::source_literals::str_domestic_advisor.ptr(), screen.labels());
		civ3::direct_at<civ3::engine::text_reader_close>(c, depth, reader);
		screen.plus_art().set(new_sprites(c, depth));
		screen.minus_art().set(new_sprites(c, depth));
		read_picture(c, depth, surface, ::source_literals::str_art_domestic_plusminus.ptr(), 2);
		for (int32_t k = 0, x = 1; x < 0x25; ++k, x += 0xc) {
			civ3::direct_at<civ3::engine::sprite_from_surface>(c, depth,
				screen.plus_art()[u32(k)], surface, x, 2,
				0xc, 6, 1, 1);
			civ3::direct_at<civ3::engine::sprite_from_surface>(c, depth,
				screen.minus_art()[u32(k)], surface, x, 9,
				0xc, 0xc, 1, 1);
		}
		civ3::direct_at<civ3::engine::surface_release>(c, depth, surface);
		for (uint32_t k = 0, y = 0; y < 0x4e; ++k, y += 0x1a) {
			const Ptr<Sprite> icon = screen.button_art()[k];
			icon.set(new_sprite(c, depth));
			read_picture(c, depth, surface, ::source_literals::str_art_domestic_button.ptr(), 2);
			civ3::direct_at<civ3::engine::sprite_from_surface>(c, depth, *icon,
				surface, 0, static_cast<int32_t>(y), 0x92, 0x1a, 1, 1);
			civ3::direct_at<civ3::engine::surface_release>(c, depth, surface);
		}
	}
	civ3::direct_at<civ3::ui::domestic_advisor_arrange>(c, depth, self.as<civ3::Form>());
	for (const uint32_t index : {0u, 2u, 1u, 3u, 4u})
		show_button(c, depth, (index < 4 ? screen.arrows()[index] : screen.close_button()), true);
	const bool shown = screen.keeps_art().get() == 0;
	destruct_reader(c, depth, reader);
	civ3::direct_at<civ3::engine::surface_destruct>(c, depth, surface);
	return shown;
}

bool military_advisor_show(rc::Cpu& c, Advisor self) {
	civ3::storage_t<uint8_t> allocator_storage{};
	// The picture's surface, the text reader, and a row and its allocator's
	// byte, where the original's frame has them; the calls go below it.
	constexpr uint32_t depth = 0x510;

	const MilitaryAdvisor military = self.as<MilitaryAdvisor>();
	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	civ3::storage_t<TextReader> reader_storage{};
	const TextReader reader = civ3::local_view<TextReader>(reader_storage);
	civ3::storage_t<UnitRow> row_storage{};
	const UnitRow row = civ3::local_view<UnitRow>(row_storage);
	const auto allocator = civ3::local_view<uint8_t>(allocator_storage);
	civ3::direct_at<civ3::engine::surface_construct>(c, depth, surface);
	civ3::direct_at<civ3::engine::text_reader_construct>(c, depth, reader);
	// The navigation's three arrows.
	read_picture(c, depth, surface, ::source_literals::str_art_military_nav.ptr(), 2);
	for (uint32_t k = 0; k < 3; ++k)
		civ3::direct_at<civ3::engine::sprite_from_surface>(c, depth, military.navigation()[k],
			surface, static_cast<int32_t>(0xc * k), 0xc, 0xc, 0x15, 1, 1);
	civ3::direct_at<civ3::engine::text_reader_init>(c, depth, reader, 0x104);
	read_section(c, depth, reader, ::source_literals::str_military_advisor.ptr(), military.section_labels());
	read_section(c, depth, reader, ::source_literals::str_military_advisor_buttons.ptr(), military.button_text());
	civ3::direct_at<civ3::ui::map_view_redraw_tiles>(c, depth, *military.map_view(), 0);
	civ3::direct_at<civ3::ui::map_view_update>(c, depth, *military.map_view());
	// The player it shows (0x35c4): kept while in the game, else the first
	// other player in it that the player has met, or any outside a network
	// game with the debug bits' 4.
	Field<int32_t> shown = military.shown_player();
	military.unknown_28d38() = 2;
	const auto in_game = [&](int32_t p) { return (the_game(c).player_bits() & (1u << (player(c, p).id() & 31))) != 0; };
	if (shown.get() != -1 && !in_game(shown.get())) shown = -1;
	if (shown.get() == -1) {
		const auto multiplayer = [&] { return static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c,
			depth)) != 0; };
		const auto debug = [&] {
			Game game = the_game(c);
			if (multiplayer()) game.debug_bits() &= ~0x0cu;
			return (game.debug_bits() & 4) == 4;
		};
		for (int32_t p = 1; p < 32; ++p) {
			const int32_t me = civ3::the_main_screen(c).screen_player().get();
			if (!in_game(p) || p == me) continue;
			if ((player(c, me).contact()[u32(p)] & 1) || (!multiplayer() && debug())) {
				shown = p;
				break;
			}
		}
	}
	civ3::direct_at<civ3::ui::military_advisor_arrange>(c, depth, self.as<MilitaryAdvisor>());
	announce(c, depth, self, 0x15);
	self.kind_at(c, depth);
	show_button(c, depth, military.close_button(), true);
	military.leader_count() = 0;
	military.first_leader() = nullptr;
	// Its two tables of the unit types, emptied and made a row per type
	// anew.
	for (const UnitRows rows : {military.our_rows(), military.shown_rows()}) {
		const gaddr<UnitRow> first = rows.first().get(), last = rows.last().get();
		rows.row_count() = 0;
		rows.player() = -1;
		civ3::direct_at<civ3::ui::unit_rows_erase>(c, depth, rows, first, last);
		civ3::direct_at<civ3::units::int_vector_construct>(c, depth, row.as<civ3::biq::IntVector>(), allocator.ptr());
		civ3::direct_at<civ3::ui::unit_row_reset>(c, depth, row);
		civ3::direct_at<civ3::ui::unit_rows_resize>(c, depth, rows,
			static_cast<uint32_t>(civ3::the_scenario(c).unit_type_count().get()), row);
		civ3::direct_at<civ3::units::int_vector_destruct>(c, depth, row.as<civ3::biq::IntVector>());
		rows.listed() = 0;
	}
	const bool result = military.closing().get() == 0;
	destruct_reader(c, depth, reader);
	civ3::direct_at<civ3::engine::surface_destruct>(c, depth, surface);
	return result;
}

bool foreign_advisor_show(rc::Cpu& c, Advisor self) {
	// The picture's surface and the text reader, where the original's frame
	// has them; the calls go below it.
	constexpr uint32_t depth = 0x4fc;

	const ForeignAdvisor screen = self.as<ForeignAdvisor>();
	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	civ3::storage_t<TextReader> reader_storage{};
	const TextReader reader = civ3::local_view<TextReader>(reader_storage);
	civ3::direct_at<civ3::engine::surface_construct>(c, depth, surface);
	civ3::direct_at<civ3::engine::text_reader_construct>(c, depth, reader);
	// Its labels and art, unless it has them (0x37f0): the leader's
	// highlight, twice (0x35f4, 0x35f8), from one picture read anew.
	if (!screen.in_diplomacy().get()) {
		civ3::direct_at<civ3::engine::text_reader_init>(c, depth, reader, 0x104);
		read_section(c, depth, reader, ::source_literals::str_foreign_advisor.ptr(), screen.labels(), 0x2c);
		const gaddr<char> labels = direct_at<paths::scenario_resolve>(
		    c, depth, civ3::the_scenario(c), gaddr<const char>(::civ3::image_strings::labels_file(c).get()), true);
		if (!civ3::direct_at<civ3::engine::text_reader_open>(c, depth, reader, labels,
			::source_literals::str_foreign_advisor_buttons.ptr())) {
			copy_line(c, screen.labels()[44].ptr(), civ3::direct_at<civ3::engine::text_reader_read_line>(c, depth,
				reader), 0x104);
			copy_line(c, screen.labels()[45].ptr(), civ3::direct_at<civ3::engine::text_reader_read_line>(c, depth,
				reader), 0x104);
		}
		civ3::direct_at<civ3::engine::text_reader_close>(c, depth, reader);
		for (const auto& [highlight, x] : {std::pair{screen.highlight(), 0x80}, std::pair{screen.highlight_hover(), 1}}) {
			highlight.set(new_sprite(c, depth));
			read_picture(c, depth, surface, ::source_literals::str_art_leader_highlight.ptr(), 1);
			civ3::direct_at<civ3::engine::sprite_copy_surface>(c, depth,
				*highlight, surface, x, 1,
				0x7e, 0x7e, 1, 1);
		}
		civ3::direct_at<civ3::engine::surface_release>(c, depth, surface);
	}
	// Its button (0x38f0) made anew in its box (0x38e0) with the advisors'
	// button's pictures, its font of size 0xc, its text and tooltip, and
	// hidden.
	screen.deals_scroll() = 0;
	const UiRect box = screen.more_civs_box();
	box.left() = 0x50;
	box.top() = 0x64;
	box.right() = 0xe4;
	box.bottom() = 0x7e;
	const Button button = screen.more_civs_button();
	direct_at<button_create>(c, depth, button, gaddr<const char>(nullptr), 0x16, box.left().get(), box.top().get(),
	                         box.right().get() - box.left().get(), box.bottom().get() - box.top().get(), self.ptr(), 0u);
	for (uint32_t k = 0; k < 3; ++k) button.images()[k] = civ3::art_assets::advisor_button_sprites(c)[k];
	civ3::direct_at<civ3::engine::surface_set_font>(c, depth, button.control().form().surface(),
		civ3::ui::font_get_at(c, depth, 0xc, 0, 0), civ3::DrawingFont::none(c),
		civ3::DrawingFont::none(c), civ3::DrawingFont::none(c));
	button.as<Window>().refresh_at(c, depth);
	direct_at<button_set_text>(c, depth, button.control(), screen.labels()[44].ptr().as<const char>());
	direct_at<button_set_tooltip>(c, depth, button, screen.labels()[45].ptr().as<const char>());
	show_button(c, depth, button, false);

	// The players it compares (0x5d8, eight, -1 for none), each with two
	// flags (0x5f8 and 0x37f1, a byte each): the screen's player first,
	// swapped with the first's place where it was listed; then those not in
	// the game or not met dropped, and those listed twice; the flags of the
	// empty places cleared; and, where a player met is not listed, the
	// empty places filled with those, in order.
	const auto me = [&] { return civ3::the_main_screen(c).screen_player().get(); };
	const ForeignRecord record = screen.record();
	const auto slot = [&](uint32_t k) { return record.compared()[k]; };
	const auto in_game = [&](int32_t p) { return (the_game(c).player_bits() & (1u << (player(c, p).id() & 31))) != 0; };
	const auto met = [&](int32_t p) { return (player(c, me()).contact()[u32(p)] & 1) != 0; };
	if (const int32_t first = slot(0).get(); first != -1 && first != me()) {
		for (uint32_t k = 0; k < 8; ++k) {
			if (slot(k).get() != me()) continue;
			slot(k) = first;
			record.compared_flags()[k] = record.compared_flags()[0].get();
			screen.spoken()[k] = screen.spoken()[0].get();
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
		record.compared_flags()[k] = 0;
		screen.spoken()[k] = 0;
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
	static constexpr struct { uint32_t first; int32_t end, mode; } groups[] = {
	    {0, 0x20f, 0}, {6, 0x1ac, 1}};
	for (const auto& g : groups) {
		uint32_t index = 0;
		for (int32_t y = 0x149; y < g.end; y += 0x21, ++index) {
			const CheckBox checkbox = screen.check_boxes()[g.first + index];
			civ3::direct_at<civ3::ui::check_box_reset>(c, depth, checkbox);
			civ3::direct_at<civ3::ui::list_part_set_bounds>(c, depth, checkbox.base(), 0x2e9, y, 0x1c,
				0x23, 0);
			civ3::direct_at<civ3::ui::check_box_set_text>(c, depth, checkbox,
				::civ3::source_literals::str_none.ptr(), 0, 1);
			checkbox.base().attach_to_at(c, depth, screen.form().window(), 0x2e9, y, 0x1000120);
			show_button(c, depth, checkbox.window(), record.mode().get() == g.mode);
			civ3::direct_at<civ3::ui::check_box_set_checked>(c, depth, checkbox,
				g.mode == 0 ? record.mode_0_boxes()[index].get() : record.mode_1_boxes()[index].get());
		}
	}
	const ScrollBar bar = screen.deals_bar();
	civ3::direct_at<civ3::ui::scroll_bar_create>(c, depth, bar, 0x3bd, 0x155, 0x14, 0xb2, self.ptr().as<Window>(),
		0, 0);
	show_button(c, depth, bar, false);
	announce(c, depth, self, 0x15);
	self.kind_at(c, depth);
	direct_at<foreign_advisor_arrange>(c, depth, self.as<ForeignAdvisor>());
	self.as<Window>().refresh_at(c, depth);
	const bool result = screen.in_diplomacy().get() == 0;
	destruct_reader(c, depth, reader);
	civ3::direct_at<civ3::engine::surface_destruct>(c, depth, surface);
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
