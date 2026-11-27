// The victory screen (civ3/include/civ3/ui/end_screens.h): the kind's
// picture with the leaders of the game around it, each by its mood toward
// the winner, and their remarks to the screen player in a bubble, one at a
// time. The remarks' draws of rand stay where the original has them, in
// its paint: the speaker, a run of draws thrown away, the next remark's
// time and the remark among those the speaker's fate allows.

#include "civ3/ui/native/ui_styles.h"
#include "civ3/ui/image_strings.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/files.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/message_pump.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/startup.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/native/text_flow.h"
#include "civ3/engine/native/text_markup.h"
#include "civ3/engine/native/window_create.h"
#include "civ3/game/audio.h"
#include "civ3/guest/bytes.h"
#include "civ3/ui/art_assets.h"
#include "civ3/ui/native/error_message.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/frame.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_angry_, "ANGRY_");
CIV3_STRING(str_happy_, "HAPPY_");
CIV3_STRING(str_hurtn_, "HURTN_");
CIV3_STRING(str_ilove_, "ILOVE_");
CIV3_STRING(str_lhurt_, "LHURT_");
CIV3_STRING(str_lkiss_, "LKISS_");
CIV3_STRING(str_loved_, "LOVED_");
CIV3_STRING(str_shapp_, "SHAPP_");
CIV3_STRING(str_skiss_, "SKISS_");
CIV3_STRING(str_textbubble_bot, "Art\\VictoryScreen\\textbubble_bot.pcx");
CIV3_STRING(str_textbubble_mid, "Art\\VictoryScreen\\textbubble_mid.pcx");
CIV3_STRING(str_textbubble_top, "Art\\VictoryScreen\\textbubble_top.pcx");
CIV3_LITERAL(victory_screen_leader_x, int32_t[80], {
	409, 281, 449, 614, 218, 371, 528, 681, 409, 281, 449, 614,
	218, 371, 528, 681, 409, 281, 449, 614, 218, 371, 528, 681,
	409, 281, 449, 614, 218, 371, 528, 681, 409, 281, 449, 614,
	218, 371, 528, 681, 409, 281, 449, 614, 218, 371, 528, 681,
	409, 450, 222, 678, 128, 765, 222, 678, 409, 450, 222, 678,
	128, 765, 222, 678, 409, 450, 222, 678, 128, 765, 222, 678,
	409, 281, 449, 614, 218, 371, 528, 681
});
CIV3_LITERAL(victory_screen_leader_y, int32_t[80], {
	67, 367, 367, 367, 541, 541, 541, 541, 67, 367, 367, 367,
	541, 541, 541, 541, 67, 367, 367, 367, 541, 541, 541, 541,
	67, 367, 367, 367, 541, 541, 541, 541, 67, 367, 367, 367,
	541, 541, 541, 541, 67, 367, 367, 367, 541, 541, 541, 541,
	302, 57, 141, 141, 355, 355, 562, 562, 302, 57, 141, 141,
	355, 355, 562, 562, 302, 57, 141, 141, 355, 355, 562, 562,
	67, 367, 367, 367, 541, 541, 541, 541
});

} // namespace source_literals
} // namespace

#include "platform/timer.h"
#include "platform/window.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/pcx.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/game.h"
#include "civ3/game/labels.h"
#include "civ3/game/map.h"
#include "civ3/game/paths.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/game/scenario.h"
#include "civ3/ui/end_screens.h"

#include <algorithm>
#include <array>
#include <bit>
#include <optional>

namespace civ3::ui {

namespace {

using rc::Cpu;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
constexpr int32_t default_text_parameter = -1;
constexpr uint32_t no_shadow = 0xffffffffu;

// Treaties' bit of an alliance of the scenario's (game_start.cpp).
constexpr uint32_t treaty_alliance = 4;
// The remark's sound, its margin in its bubble, and the close box's place
// on the picture.
constexpr uint32_t remark_sound = 0x13;
constexpr int32_t margin = 0xc, close_x = 0x3cc, close_y = 0xf;
// The remark's times in ms: from its first, which the run sets, to the
// next, at random (0 or 0x200 later); the fade after 0x1400 and its end
// at 0x1800.
constexpr int32_t first_after = 0x600, next_after = 0x1a00, fade_from = 0x1400, gone_at = 0x1800;
// Its fade's share a ms (1/1024), the colour that the remark's text fades
// toward (233, 224, 198), drawn while the share is below a half, and the
// surface's default colour that it goes back to (style 0's RGB black).
constexpr float fade_a_ms = 0x1p-10f, red = 233.0f, green = 224.0f, blue = 198.0f;
constexpr uint32_t default_colour = 0x80000000u;

// The leaders' moods (Text\PediaIcons.txt's keys, then the civilization's
// Civilopedia entry), by what the leader saw.
gaddr<const char> mood_key(int32_t kind, bool shown_player, bool alive, bool allied) {
	if (shown_player) {
		if (allied) return ::source_literals::str_happy_.ptr();
		switch (kind) {
		case VictoryScreen::culture:
		case VictoryScreen::diplomatic: return ::source_literals::str_lkiss_.ptr();
		case VictoryScreen::retirement:
		case VictoryScreen::defeat: return ::source_literals::str_lhurt_.ptr();
		default: return ::source_literals::str_happy_.ptr();
		}
	}
	if (!alive) return ::source_literals::str_hurtn_.ptr();
	if (allied) return ::source_literals::str_skiss_.ptr();
	switch (kind) {
	case VictoryScreen::conquest: return ::source_literals::str_hurtn_.ptr();
	case VictoryScreen::culture: return ::source_literals::str_ilove_.ptr();
	case VictoryScreen::diplomatic: return ::source_literals::str_skiss_.ptr();
	case VictoryScreen::retirement:
	case VictoryScreen::defeat: return ::source_literals::str_shapp_.ptr();
	default: return ::source_literals::str_angry_.ptr();
	}
}

gaddr<const char> civilopedia_of(Cpu& c, int32_t race) {
	return the_scenario(c).civilizations()[u32(race)].civilopedia().ptr();
}
bool in_game(Cpu& c, int32_t p) {
	return (the_game(c).player_bits() & (1u << (u32(player(c, u32(p)).id()) & 31))) != 0;
}
int32_t leader_x(Cpu& c, int32_t kind, uint32_t slot) {
	return elements(c, ::source_literals::victory_screen_leader_x.ptr())[slot + u32(kind) * VictoryScreen::leader_slots];
}
int32_t leader_y(Cpu& c, int32_t kind, uint32_t slot) {
	return elements(c, ::source_literals::victory_screen_leader_y.ptr())[slot + u32(kind) * VictoryScreen::leader_slots];
}
int32_t screen_player(Cpu& c) { return civ3::the_main_screen(c).screen_player(); }

void draw_at(Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y) {
	direct<engine::sprite_draw>(c, sprite, surface, u32(x), u32(y), Palette::none(c));
}
void draw_tinted(Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y, uint32_t tint) {
	direct<engine::sprite_draw_tinted>(c, sprite, surface, u32(x), u32(y), tint, Palette::none(c), 0);
}
int32_t rand_mod(Cpu& c, int32_t n) {
	const int32_t r = static_cast<int32_t>(civ3::direct<civ3::crt::rand>(c));
	if (!n || (r == INT32_MIN && n == -1)) divide_error(c, "victory_screen_draw");
	return r % n;
}

// The remark's bubble, its top, a middle for each of its lines and its
// bottom, drawn as `draw` does each, then its text.
template <class Draw> void bubble(VictoryScreen self, Draw draw) {
	draw(self.bubble_top(), self.bubble_x(), self.bubble_y());
	for (int32_t k = 0; k < self.remark_lines(); ++k)
		draw(self.bubble_middle(), self.bubble_x(), self.bubble_middle().height() * k + self.bubble_y() + self.bubble_top().height());
	draw(self.bubble_bottom(), self.bubble_x(),
	     self.bubble_middle().height() * self.remark_lines() + self.bubble_top().height() + self.bubble_y());
}
void draw_remark(Cpu& c, VictoryScreen self) {
	direct<engine::surface_draw_wrapped_at>(c, self.form().surface(), self.remark().ptr(),
		self.bubble_x() + margin, self.bubble_y() + margin, self.bubble_top().width() - 2 * margin);
}

// The labels a new remark is drawn from, as the paint lists them: each the
// byte offset of a label (labels::remarks_*), some listed more than once to
// weigh them.
struct Remarks {
	std::array<uint32_t, 0x3c> at;
	int32_t n = 0;
	Remarks() { at.fill(0xffffffffu); }
	void add(uint32_t first, int32_t count) {
		for (int32_t k = 0; k < count; ++k) at[u32(n++)] = first + 4 * u32(k);
	}
	void repeat(uint32_t label, int32_t count) {
		for (int32_t k = 0; k < count; ++k) at[u32(n++)] = label;
	}
};

// The labels of the speaker `p`'s remark, by the end's kind and its fate.
Remarks remarks_of(Cpu& c, VictoryScreen self, int32_t p) {
	Remarks r;
	const int32_t kind = self.kind(), sp = screen_player(c);
	const Player who = player(c, u32(p));
	if (self.winner() == sp && kind != VictoryScreen::retirement) {
		// To the screen player's victory.
		if (direct<biq::game_setup::has_alliances>(c, civ3::the_scenario(c).game_setup())) {
			if (who.treaties()[u32(self.winner())] & treaty_alliance) r.add(labels::remarks_winning_alliance, 5);
			else r.add(labels::remarks_losing_alliance, 5);
			return r;
		}
		const bool alive = in_game(c, p);
		if (alive && (kind == VictoryScreen::culture || kind == VictoryScreen::diplomatic)) {
			r.add(labels::remarks_peaceful_victory, 10);
			return r;
		}
		r.add(labels::remarks_beaten, 10);
		if (alive) {
			// The pairs' loops count down the kind itself (0x005ceca2, 0x005cecc7):
			// three of the space race's, four of the domination's.
			if (kind == VictoryScreen::space_race) {
				for (int k = 0; k < 3; ++k) r.add(labels::remarks_space_race, 2);
			} else if (kind == VictoryScreen::domination) {
				for (int k = 0; k < 4; ++k) r.add(labels::remarks_domination, 2);
			}
		} else if (who.destroyed_by() == screen_player(c)) {
			for (int k = 0; k < 2; ++k) r.add(labels::remarks_eliminated, 4);
			if (kind == VictoryScreen::diplomatic) r.repeat(labels::remark_needed_no_allies, 8);
			if (kind == VictoryScreen::culture) r.repeat(labels::remark_assimilated, 8);
		} else if (!(player(c, u32(sp)).contact()[u32(p)] & Player::has_contact)) {
			for (int k = 0; k < 2; ++k) r.add(labels::remarks_never_met, 2);
		}
		return r;
	}
	if (kind == VictoryScreen::retirement) {
		r.add(labels::remarks_retirement, 10);
		if (!in_game(c, p)) {
			const uint32_t pair = who.destroyed_by() == sp ? labels::remarks_retired_killer : labels::remarks_retired_survivor;
			for (int k = 0; k < 3; ++k) r.add(pair, 2);
		}
		return r;
	}
	// To the screen player's defeat. The original adds more by the kind of
	// the defeat here (0x005ced8a to 0x005ceea3: a diplomatic, a cultural, a
	// conquest's or a score's), but tests the screen's kind, which is 7 in
	// every defeat (victory_screen_show, 0x005ce830), so they never come.
	r.add(labels::remarks_defeat, 10);
	if (!in_game(c, p)) r.repeat(who.destroyed_by() == screen_player(c) ? labels::remark_killed_off : labels::remark_together, 4);
	return r;
}

// The draw's still at the reading `reading` (platform::window::Still): the
// reading until which its remark's part stays the same, from its compares of
// the reading with the remark's times, all signed (victory_screen_draw,
// 0x005cea75, 0x005cf0ba, 0x005cf0c8, 0x005cf2a4), whose sums wrap as its leas
// do. None at a new remark and while the remark fades; the rest of the draw
// does not change with the time. None too after the round whose draw made the
// remark at this reading, its next time 0x1a00 or 0x1c00 on from it
// (0x005ceae7): that draw drew the new bubble at once, which a draw at the
// reading with the times it left need not (none at the remark's own time, a
// fade or nothing where it came late), so the next round need not repeat it.
std::optional<uint32_t> remark_still(VictoryScreen self, uint32_t reading) {
	const int64_t t = static_cast<int32_t>(reading), next = static_cast<int32_t>(self.next_change()),
	              last = static_cast<int32_t>(self.last_change()),
	              fade = static_cast<int32_t>(self.last_change() + u32(fade_from)),
	              gone = static_cast<int32_t>(self.last_change() + u32(gone_at));
	if (t >= next) return std::nullopt; // a new remark
	const uint32_t ahead = self.next_change() - reading;
	if (ahead == u32(next_after) || ahead == u32(next_after) + 0x200) return std::nullopt;
	int64_t end;
	if (t > fade) {
		if (t < gone) return std::nullopt; // its fade
		end = next;                        // gone until the next
	} else if (t > last) {
		end = std::min(fade + 1, next); // the bubble until its fade
	} else {
		// Nothing until the remark's time, or its fade where the sum wrapped
		// below it.
		end = std::min({last + 1, fade + 1, next});
	}
	// Where the signed reading wraps, which turns every compare.
	end = std::min<int64_t>(end, int64_t{INT32_MAX} + 1);
	return reading + static_cast<uint32_t>(std::min<int64_t>(end - t, INT32_MAX));
}

} // namespace

void victory_screen_show(rc::Cpu& c, VictoryScreen self, int32_t kind, int32_t winner) {
	const uint64_t invocation = platform::window::begin_round_loop();
	// The generator of the first remark's time, seeded by the map: on the
	// original's frame, as random_step is given its address.
	constexpr uint32_t depth = 4;
	civ3::storage_t<Random> rng_storage{};
	const Random rng = civ3::local_view<Random>(rng_storage);
	direct_at<engine::window_show>(c, depth, self.form().window());
	self.winner() = winner;
	self.done() = 0;
	rng.state() = u32(the_map(c).seed()) * 31u;
	direct_at<random::step>(c, depth, rng);
	direct_at<random::step>(c, depth, rng);
	if (winner == screen_player(c)) {
		// The screen player's victory, by the end's kind (Game::EndKind).
		static constexpr int32_t kinds[] = {VictoryScreen::domination, VictoryScreen::conquest, VictoryScreen::culture,
		                                    VictoryScreen::diplomatic,  VictoryScreen::space_race, VictoryScreen::score,
		                                    VictoryScreen::retirement,  VictoryScreen::wonders,    VictoryScreen::victory_points};
		if (u32(kind) < std::size(kinds)) self.kind() = kinds[kind];
	} else {
		self.kind() = kind == Game::end_retirement ? VictoryScreen::retirement : VictoryScreen::defeat;
	}
	direct_at<victory_screen_set_up>(c, depth, self);
	const uint32_t delay = u32(direct_at<random::draw>(c, depth, rng, 0x200u)) & 0xffff;
	const uint32_t first = delay + platform_at<platform::timer::milliseconds>(c, depth) + first_after;
	self.next_change() = first;
	self.last_change() = first;
	direct_at<window_open>(c, depth, self.as<Window>(), 0u);
	self.as<::civ3::Window>().present_at(c, depth);
	// Until a click or a key ends it.
	while (!self.done()) {
		self.as<::civ3::Window>().refresh_at(c, depth);
		self.as<::civ3::Window>().present_at(c, depth);
		direct_at<engine::pump_mouse>(c, depth);
		direct_at<engine::pump_keyboard>(c, depth);
		// The only change from the original, which goes round again at once
		// here (0x005ce8a9): the round waited out where it repeats.
		platform_at<platform::window::frame_wait>(c, depth, rounds::Proven::victory_screen_show_round, invocation, [self](uint32_t t) { return remark_still(self, t); });
	}
	direct_at<engine::window_show>(c, depth, the_main_screen(c).as<Window>());
	direct_at<engine::sprite_release>(c, depth, self.picture());
	for (uint32_t k = 0; k < VictoryScreen::leader_slots; ++k) direct_at<engine::sprite_release>(c, depth, self.leader_pictures()[k]);
	direct_at<engine::sprite_release>(c, depth, self.loved());
	direct<engine::form_reset>(c, self.form());
}

void victory_screen_set_up(rc::Cpu& c, VictoryScreen self) {
	constexpr uint32_t depth = 0x4f0;

	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	civ3::storage_t<TextReader> reader_storage{};
	const TextReader reader = civ3::local_view<TextReader>(reader_storage);
	civ3::storage_t<UiRect> rect_storage{};
	const UiRect rect = civ3::local_view<UiRect>(rect_storage);
	direct_at<engine::surface_construct>(c, depth, surface);
	direct_at<engine::text_reader_construct>(c, depth, reader);
	const bool alliances = direct_at<biq::game_setup::has_alliances>(c, depth, civ3::the_scenario(c).game_setup());
	const int32_t sw = civ3::the_scenario(c).screen_width(), sh = civ3::the_scenario(c).screen_height();
	rect.left() = 0;
	rect.top() = 0;
	rect.right() = sw;
	rect.bottom() = sh;
	const auto end = [&] {
		reader.vtable() = CIV3_VTABLE(text_reader_vtable);
		direct_at<engine::text_reader_base_destruct>(c, depth, reader);
		direct_at<engine::surface_destruct>(c, depth, surface);
	};
	if (direct_at<engine::window_set_rect>(c, depth, self.form(), rect, nullptr, 0u, Window::none(c), Window::none(c),
		engine::WindowFrameMetrics::none(c))) {
		end();
		return;
	}
	self.hovered() = -1;
	direct_at<engine::text_reader_init>(c, depth, reader, 0x400);
	direct_at<engine::surface_init>(c, depth, surface, u32(sw), u32(sh), 0, 1, 0, 0);
	const auto resolve = [&](gaddr<const char> name) {
		return direct_at<paths::scenario_resolve>(c, depth, the_scenario(c), name, true).as<const char>();
	};
	// A picture read, and its size, its height asked first.
	const auto read = [&](gaddr<const char> name, uint32_t& w, uint32_t& h) {
		direct_at<engine::pcx_read>(c, depth, surface, resolve(name), civ3::Palette::none(c), 0, 0x100, 1);
		w = h = 0;
		if (!surface.jgl_surface()) return;
		h = drawing_surface(c, surface).height_at(c, depth);
		if (surface.jgl_surface()) w = drawing_surface(c, surface).width_at(c, depth);
	};
	const auto load = [&](gaddr<const char> name, Sprite sprite) {
		uint32_t w, h;
		read(name, w, h);
		direct_at<engine::sprite_copy_surface>(c, depth, sprite, surface, 0, 0, w, h, 1, 1);
	};
	// The key's entry of Text\PediaIcons.txt read: the art's path, or its
	// error, which ends the game.
	const Bytes key_text = civ3::bytes_of(temp_str(c));
	const gaddr<const char> pedia_icons = ::civ3::source_literals::str_pedia_icons.ptr();
	const auto report_missing_entry = [&] {
		direct_at<engine::text_param_string>(c, depth, 0, resolve(pedia_icons), default_text_parameter, default_text_parameter);
		direct_at<engine::text_param_string>(c, depth, 1, key_text.ptr<const char>(), default_text_parameter, default_text_parameter);
		direct_at<error_message>(c, depth, ::civ3::source_literals::str_pedia_icons_missing_entry.ptr(), 1);
	};
	const auto entry_of = [&]() -> gaddr<const char> {
		if (!direct_at<engine::text_reader_open>(c, depth, reader, resolve(pedia_icons), key_text.ptr<const char>()))
			return direct_at<engine::text_reader_read_line>(c, depth, reader);
		report_missing_entry();
		return 0;
	};
	load(image_strings::victory_screen_pictures(c)[u32(self.kind())].get(), self.picture());
	load(::source_literals::str_textbubble_top.ptr(), self.bubble_top());
	load(::source_literals::str_textbubble_bot.ptr(), self.bubble_bottom());
	load(::source_literals::str_textbubble_mid.ptr(), self.bubble_middle());
	for (uint32_t k = 0; k < VictoryScreen::leader_slots; ++k) self.leaders()[k] = -1;
	self.leader_count() = 0;
	// The leaders but the barbarians': the screen player's in place 0, the
	// others in turn, the winner in place 1 of a defeat's.
	int32_t next = 1;
	for (int32_t k = 1; k < int32_t{Player::count}; ++k) {
		if (next >= int32_t{VictoryScreen::leader_slots} && k >= self.winner()) break;
		if (k > the_game(c).last_player()) continue;
		const int32_t sp = screen_player(c), w = self.winner(), kind = self.kind();
		int32_t slot = next;
		key_text.at<uint8_t>(0) = 0;
		const bool allied = k != w && alliances && (player(c, u32(w)).treaties()[u32(k)] & treaty_alliance);
		gaddr<const char> key;
		if (sp == k) {
			slot = 0;
			key = mood_key(kind, true, true, allied);
		} else {
			if (kind == VictoryScreen::defeat || (kind == VictoryScreen::retirement && w != sp)) {
				if (k == w) slot = 1;
				else if (k < w) ++slot;
			}
			const bool alive = in_game(c, k);
			key = mood_key(kind, false, alive, alive && allied);
		}
		key_text.strcat(Bytes(c, key));
		key_text.strcat(Bytes(c, civilopedia_of(c, player(c, u32(k)).race())));
		const gaddr<const char> path = entry_of();
		if (slot != 0) {
			if (slot >= int32_t{VictoryScreen::leader_slots}) continue;
			++next;
		}
		if (slot >= int32_t{VictoryScreen::leader_slots}) continue;
		self.leader_count() += 1;
		self.leaders()[u32(slot)] = k;
		load(path, self.leader_pictures()[u32(slot)]);
	}
	if (self.kind() == VictoryScreen::culture) {
		// The winner's civilization's icon, keyed, over the leaders.
		key_text.at<uint8_t>(0) = 0;
		key_text.strcat(Bytes(c, ::source_literals::str_loved_.ptr()));
		key_text.strcat(Bytes(c, civilopedia_of(c, player(c, u32(self.winner())).race())));
		if (const gaddr<const char> line = entry_of(); line) {
			uint32_t w, h;
			read(line, w, h);
			direct_at<engine::sprite_copy_surface_scaled>(c, depth, self.loved(), surface, 0, 0, w, h, 0xfe, 0xef, 0xff, 1, 1);
		}
	}
	end();
}

void victory_screen_draw(rc::Cpu& c, VictoryScreen self) {
	const Surface surface = self.form().surface();
	const int32_t left = (civ3::the_scenario(c).screen_width() - self.picture().width()) / 2;
	const int32_t top = (civ3::the_scenario(c).screen_height() - self.picture().height()) / 2;
	const DrawingFont font = font_get_at(c, 0, 0xc, 0, 0), fallback(c, 0);
	direct<engine::surface_set_font>(c, surface, font, fallback, fallback, fallback);
	draw_at(c, self.picture(), surface, left, top);
	for (uint32_t k = 0; k < VictoryScreen::leader_slots; ++k) {
		const int32_t p = self.leaders()[k];
		if (p <= -1) continue;
		draw_at(c, self.leader_pictures()[k], surface, leader_x(c, self.kind(), k) + left, leader_y(c, self.kind(), k) + top);
		if (self.kind() == VictoryScreen::culture && k > 0 && in_game(c, self.leaders()[k]))
			draw_at(c, self.loved(), surface, leader_x(c, VictoryScreen::culture, k) + left, leader_y(c, VictoryScreen::culture, k) + top);
	}
	const int32_t now = static_cast<int32_t>(platform_at<platform::timer::milliseconds>(c, 0));
	if (now >= static_cast<int32_t>(self.next_change())) {
		// A new remark: its speaker (any leader but the screen player's
		// place), a run of draws thrown away, the next one's time.
		self.speaker() = rand_mod(c, self.leader_count() - 1) + 1;
		self.last_change() = self.next_change();
		if (rand_mod(c, 0x1f) >= 0) {
			int32_t thrown = 0;
			do {
				civ3::direct<civ3::crt::rand>(c);
				++thrown;
			} while (thrown <= rand_mod(c, 0x1f));
		}
		const uint32_t late = civ3::direct<civ3::crt::rand>(c) & 0x200;
		self.remark().bytes()[0].set(0);
		self.next_change() = late + u32(now) + u32(next_after);
		const Remarks r = remarks_of(c, self, self.leaders()[u32(self.speaker())]);
		const uint32_t at = r.at[u32(rand_mod(c, r.n))];
		const gaddr<const char> label = civ3::text_labels(c)[at / sizeof(uint32_t)].get();
		const gaddr<char> text = direct<engine::text_buffer_check_ptr>(c, the_text_buffer(c), label);
		civ3::bytes_of(self.remark()).strcat(Bytes(c, text));
		direct<engine::surface_wrap>(c, surface, self.remark().ptr(), self.bubble_top().width() - 2 * margin, nullptr, nullptr);
		// The bubble over the speaker, centred on its place, but not above the
		// screen's top.
		const int32_t lines = static_cast<int32_t>(surface.lines().get());
		self.remark_lines() = lines;
		const int32_t height = self.bubble_middle().height() * lines + self.bubble_bottom().height() + self.bubble_top().height();
		const int32_t y = leader_y(c, self.kind(), u32(self.speaker())) - height / 2 + top;
		self.bubble_y() = y < 0 ? 0 : y;
		self.bubble_x() = leader_x(c, self.kind(), u32(self.speaker())) - self.bubble_top().width() / 2 + left;
		bubble(self, [&](Sprite sprite, int32_t x, int32_t yy) { draw_at(c, sprite, surface, x, yy); });
		direct<game::play_sound_effect>(c, remark_sound);
		draw_remark(c, self);
	} else if (now > static_cast<int32_t>(self.last_change() + u32(fade_from))) {
		if (now < static_cast<int32_t>(self.last_change() + u32(gone_at))) {
			// The bubble fades out, and its text from its colour toward the
			// background's while the bubble's share is above a half.
			const float faded =
			    static_cast<float>(static_cast<double>(now - static_cast<int32_t>(self.last_change()) - fade_from) *
			                       static_cast<double>(fade_a_ms));
			const uint32_t tint = std::bit_cast<uint32_t>(static_cast<float>(1.0 - static_cast<double>(faded)));
			bubble(self, [&](Sprite sprite, int32_t x, int32_t yy) { draw_tinted(c, sprite, surface, x, yy, tint); });
			if (static_cast<double>(faded) < 0.5) {
				const uint32_t r = u32(civ3::ftol(static_cast<double>(faded) * static_cast<double>(red))) & 0xff;
				const uint32_t g = u32(civ3::ftol(static_cast<double>(faded) * static_cast<double>(green))) & 0xff;
				const uint32_t b = u32(civ3::ftol(static_cast<double>(faded) * static_cast<double>(blue))) & 0xff;
				// An RGB colour (bit 31) of the display's format.
				uint32_t colour;
				if ((*jgl_object_ptr(c)).is_rgb565(c) == 1) colour = ((r >> 3 | 0xfff00000u) << 6 | g >> 2) << 5 | b >> 3;
				else colour = ((r >> 3 | 0xffe00000u) << 5 | g >> 3) << 5 | b >> 3;
				direct<engine::surface_set_style0>(c, surface, colour, no_shadow, 2, 2);
				draw_remark(c, self);
				(*jgl_object_ptr(c)).is_rgb565(c);
				direct<engine::surface_set_style0>(c, surface, default_colour, no_shadow, 2, 2);
			}
		}
	} else if (now > static_cast<int32_t>(self.last_change())) {
		bubble(self, [&](Sprite sprite, int32_t x, int32_t yy) { draw_at(c, sprite, surface, x, yy); });
		draw_remark(c, self);
	}
	const Sprite box = art_assets::exit_x_sprites(c)[self.hovered() == VictoryScreen::close_box ? 1 : 0];
	draw_at(c, box, surface, left + close_x, top + close_y);
}

} // namespace civ3::ui

CIV3_ADAPTER(victory_screen_show, civ3::ui::victory_screen_show);
CIV3_ADAPTER(victory_screen_set_up, civ3::ui::victory_screen_set_up);
CIV3_ADAPTER(victory_screen_draw, civ3::ui::victory_screen_draw);
