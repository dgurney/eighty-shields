// The victory screen (civ3/include/civ3/ui/end_screens.h): the kind's
// picture with the leaders of the game around it, each by its mood toward
// the winner, and their remarks to the screen player in a bubble, one at a
// time. The remarks' draws of rand stay where the original has them, in
// its paint: the speaker, a run of draws thrown away, the next remark's
// time and the remark among those the speaker's fate allows.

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
#include "civ3/override.h"
#include "civ3/ui/end_screens.h"

#include <algorithm>
#include <array>
#include <bit>
#include <optional>

CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(surface_init);
CIV3_HAND_WRITTEN(pcx_read);
CIV3_HAND_WRITTEN(sprite_copy_surface);
CIV3_HAND_WRITTEN(sprite_copy_surface_scaled);
CIV3_HAND_WRITTEN(sprite_release);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(sprite_draw_tinted);
CIV3_HAND_WRITTEN(window_set_rect);
CIV3_HAND_WRITTEN(window_show);
CIV3_HAND_WRITTEN(form_reset);
CIV3_HAND_WRITTEN(pump_keyboard);
CIV3_HAND_WRITTEN(pump_mouse);
CIV3_HAND_WRITTEN(text_reader_construct);
CIV3_HAND_WRITTEN(text_reader_init);
CIV3_HAND_WRITTEN(text_reader_open);
CIV3_HAND_WRITTEN(text_reader_read_line);
CIV3_HAND_WRITTEN(text_reader_base_destruct);
CIV3_HAND_WRITTEN(text_param_string);
CIV3_HAND_WRITTEN(error_message);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(font_get);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(surface_wrap);
CIV3_HAND_WRITTEN(surface_draw_wrapped_at);
CIV3_HAND_WRITTEN(play_sound_effect);
CIV3_HAND_WRITTEN(rand);

namespace civ3::ui {

namespace {

using rc::Cpu;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
constexpr uint32_t none = 0xffffffffu;

// The jgl surface's height and width (slots 0xdc and 0xd8), and jgl's
// pixel format, 1 for RGB565 (0xb4).
constexpr uint32_t height_slot = 0xdc, width_slot = 0xd8, rgb565_slot = 0xb4;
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
uint32_t mood_key(int32_t kind, bool shown_player, bool alive, bool allied) {
	if (shown_player) {
		if (allied) return globals::str_happy_;
		switch (kind) {
		case VictoryScreen::culture:
		case VictoryScreen::diplomatic: return globals::str_lkiss_;
		case VictoryScreen::retirement:
		case VictoryScreen::defeat: return globals::str_lhurt_;
		default: return globals::str_happy_;
		}
	}
	if (!alive) return globals::str_hurtn_;
	if (allied) return globals::str_skiss_;
	switch (kind) {
	case VictoryScreen::conquest: return globals::str_hurtn_;
	case VictoryScreen::culture: return globals::str_ilove_;
	case VictoryScreen::diplomatic: return globals::str_skiss_;
	case VictoryScreen::retirement:
	case VictoryScreen::defeat: return globals::str_shapp_;
	default: return globals::str_angry_;
	}
}

uint32_t civilopedia_of(Cpu& c, int32_t race) {
	return rc::rd32(c.mem, globals::scenario_civilizations) + u32(race) * uint32_t{sizeof(biq::CivilizationLayout)} +
	       uint32_t{offsetof(biq::CivilizationLayout, civilopedia)};
}
bool in_game(Cpu& c, int32_t p) {
	return (the_game(c).player_bits() & (1u << (u32(player(c, u32(p)).id()) & 31))) != 0;
}
int32_t leader_x(Cpu& c, int32_t kind, uint32_t slot) {
	return static_cast<int32_t>(rc::rd32(c.mem, globals::victory_screen_leader_x + 4 * (slot + u32(kind) * 8)));
}
int32_t leader_y(Cpu& c, int32_t kind, uint32_t slot) {
	return static_cast<int32_t>(rc::rd32(c.mem, globals::victory_screen_leader_y + 4 * (slot + u32(kind) * 8)));
}
int32_t screen_player(Cpu& c) { return Field<int32_t>(c.mem, globals::screen_player); }

void draw_at(Cpu& c, uint32_t sprite, uint32_t surface, int32_t x, int32_t y) {
	call_method(c, civ3_sprite_draw, sprite, {surface, u32(x), u32(y), 0});
}
void draw_tinted(Cpu& c, uint32_t sprite, uint32_t surface, int32_t x, int32_t y, uint32_t tint) {
	call_method(c, civ3_sprite_draw_tinted, sprite, {surface, u32(x), u32(y), tint, 0, 0});
}
int32_t ftol(Cpu& c, double v) {
	rc::fpush(c, v);
	return static_cast<int32_t>(direct<crt::_ftol>(c));
}
int32_t rand_mod(Cpu& c, int32_t n) {
	const int32_t r = static_cast<int32_t>(call(c, civ3_rand));
	if (!n || (r == INT32_MIN && n == -1)) divide_error(c, "victory_screen_draw");
	return r % n;
}

// The remark's bubble, its top, a middle for each of its lines and its
// bottom, drawn as `draw` does each, then its text.
template <class Draw> void bubble(VictoryScreen self, Draw draw) {
	draw(self.bubble_top().addr, self.bubble_x(), self.bubble_y());
	for (int32_t k = 0; k < self.remark_lines(); ++k)
		draw(self.bubble_middle().addr, self.bubble_x(), self.bubble_middle().height() * k + self.bubble_y() + self.bubble_top().height());
	draw(self.bubble_bottom().addr, self.bubble_x(),
	     self.bubble_middle().height() * self.remark_lines() + self.bubble_top().height() + self.bubble_y());
}
void draw_remark(Cpu& c, VictoryScreen self) {
	call_method(c, civ3_surface_draw_wrapped_at, self.addr + VictoryScreen::surface_at,
	            {self.remark().addr, u32(self.bubble_x() + margin), u32(self.bubble_y() + margin), u32(self.bubble_top().width() - 2 * margin)});
}

// The labels a new remark is drawn from, as the paint lists them: each the
// byte offset of a label (labels::remarks_*), some listed more than once to
// weigh them.
struct Remarks {
	std::array<uint32_t, 0x3c> at;
	int32_t n = 0;
	Remarks() { at.fill(none); }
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
		if (direct<biq::game_setup::has_alliances>(c, biq::GameSetup(c, globals::game_setup))) {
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
	// The generator of the first remark's time, seeded by the map: on the
	// original's frame, as random_step is given its address.
	constexpr uint32_t depth = 4;
	const Random rng(c, c.esp - 4);
	call_at(c, depth, civ3_window_show, {self.addr});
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
	direct_at<window_open>(c, depth, Window(c, self.addr), 0u);
	virtual_at(c, depth, self.addr, Window::present);
	// Until a click or a key ends it.
	while (!self.done()) {
		virtual_at(c, depth, self.addr, Window::refresh);
		virtual_at(c, depth, self.addr, Window::present);
		call_at(c, depth, civ3_pump_mouse);
		call_at(c, depth, civ3_pump_keyboard);
		// The only change from the original, which goes round again at once
		// here (0x005ce8a9): the round waited out where it repeats.
		platform_at<platform::window::frame_wait>(c, depth, rounds::Proven::victory_screen_show_round, [self](uint32_t t) { return remark_still(self, t); });
	}
	call_at(c, depth, civ3_window_show, {globals::main_screen});
	method_at(c, depth, civ3_sprite_release, self.picture().addr);
	for (uint32_t k = 0; k < VictoryScreen::leader_slots; ++k) method_at(c, depth, civ3_sprite_release, self.leader_pictures()[k].addr);
	method_at(c, depth, civ3_sprite_release, self.loved().addr);
	call_method(c, civ3_form_reset, self.addr);
}

void victory_screen_set_up(rc::Cpu& c, VictoryScreen self) {
	constexpr uint32_t depth = 0x4f0;
	const uint32_t entry = c.esp;
	const Surface surface(c, entry - 0x4e0);
	const uint32_t reader = entry - 0x228, rect = entry - 0x4f0;
	method_at(c, depth, civ3_surface_construct, surface.addr);
	method_at(c, depth, civ3_text_reader_construct, reader);
	const bool alliances = direct_at<biq::game_setup::has_alliances>(c, depth, biq::GameSetup(c, globals::game_setup));
	const int32_t sw = Field<int32_t>(c.mem, globals::screen_width), sh = Field<int32_t>(c.mem, globals::screen_height);
	const int32_t box[] = {0, 0, sw, sh};
	for (uint32_t k = 0; k < 4; ++k) rc::wr32(c.mem, rect + 4 * k, u32(box[k]));
	const auto end = [&] {
		rc::wr32(c.mem, reader, globals::text_reader_vtable);
		method_at(c, depth, civ3_text_reader_base_destruct, reader);
		method_at(c, depth, civ3_surface_destruct, surface.addr);
	};
	if (method_at(c, depth, civ3_window_set_rect, self.addr, {rect, 0, 0, 0, 0, 0}) != 0) {
		end();
		return;
	}
	self.hovered() = -1;
	method_at(c, depth, civ3_text_reader_init, reader, {0x400});
	method_at(c, depth, civ3_surface_init, surface.addr, {u32(sw), u32(sh), 0, 1, 0, 0});
	const auto resolve = [&](uint32_t name) {
		return direct_at<paths::scenario_resolve>(c, depth, the_scenario(c), gaddr<const char>(name), true).addr;
	};
	// A picture read, and its size, its height asked first.
	const auto read = [&](uint32_t name, uint32_t& w, uint32_t& h) {
		method_at(c, depth, civ3_pcx_read, surface.addr, {resolve(name), 0, 0, 0x100, 1});
		w = h = 0;
		if (!surface.jgl_surface()) return;
		h = virtual_at(c, depth, surface.jgl_surface(), height_slot);
		if (surface.jgl_surface()) w = virtual_at(c, depth, surface.jgl_surface(), width_slot);
	};
	const auto load = [&](uint32_t name, Sprite sprite) {
		uint32_t w, h;
		read(name, w, h);
		method_at(c, depth, civ3_sprite_copy_surface, sprite.addr, {surface.addr, 0, 0, w, h, 1, 1});
	};
	// The key's entry of Text\PediaIcons.txt read: the art's path, or its
	// error, which ends the game.
	const auto entry_of = [&]() -> uint32_t {
		if (method_at(c, depth, civ3_text_reader_open, reader, {resolve(globals::str_pedia_icons), globals::temp_str}) == 0)
			return method_at(c, depth, civ3_text_reader_read_line, reader);
		call_at(c, depth, civ3_text_param_string, {0, resolve(globals::str_pedia_icons), none, none});
		call_at(c, depth, civ3_text_param_string, {1, globals::temp_str, none, none});
		call_at(c, depth, civ3_error_message, {globals::str_pedia_icons_missing_entry, 1});
		return 0;
	};
	load(rc::rd32(c.mem, globals::victory_screen_pictures + 4 * u32(self.kind())), self.picture());
	load(globals::str_textbubble_top, self.bubble_top());
	load(globals::str_textbubble_bot, self.bubble_bottom());
	load(globals::str_textbubble_mid, self.bubble_middle());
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
		rc::wr8(c.mem, globals::temp_str, 0);
		const bool allied = k != w && alliances && (player(c, u32(w)).treaties()[u32(k)] & treaty_alliance);
		uint32_t key;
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
		guest_strcat(c, globals::temp_str, key);
		guest_strcat(c, globals::temp_str, civilopedia_of(c, player(c, u32(k)).race()));
		const uint32_t path = entry_of();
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
		rc::wr8(c.mem, globals::temp_str, 0);
		guest_strcat(c, globals::temp_str, globals::str_loved_);
		guest_strcat(c, globals::temp_str, civilopedia_of(c, player(c, u32(self.winner())).race()));
		if (method_at(c, depth, civ3_text_reader_open, reader, {resolve(globals::str_pedia_icons), globals::temp_str}) != 0) {
			call_at(c, depth, civ3_text_param_string, {0, resolve(globals::str_pedia_icons), none, none});
			call_at(c, depth, civ3_text_param_string, {1, globals::temp_str, none, none});
			call_at(c, depth, civ3_error_message, {globals::str_pedia_icons_missing_entry, 1});
		} else if (const uint32_t line = method_at(c, depth, civ3_text_reader_read_line, reader)) {
			uint32_t w, h;
			read(line, w, h);
			method_at(c, depth, civ3_sprite_copy_surface_scaled, self.loved().addr, {surface.addr, 0, 0, w, h, 0xfe, 0xef, 0xff, 1, 1});
		}
	}
	end();
}

void victory_screen_draw(rc::Cpu& c, VictoryScreen self) {
	const uint32_t s = self.addr + VictoryScreen::surface_at;
	const int32_t left = (Field<int32_t>(c.mem, globals::screen_width) - self.picture().width()) / 2;
	const int32_t top = (Field<int32_t>(c.mem, globals::screen_height) - self.picture().height()) / 2;
	call_method(c, civ3_surface_set_font, s, {call(c, civ3_font_get, {0xc, 0, 0}), 0, 0, 0});
	draw_at(c, self.picture().addr, s, left, top);
	for (uint32_t k = 0; k < VictoryScreen::leader_slots; ++k) {
		const int32_t p = self.leaders()[k];
		if (p <= -1) continue;
		draw_at(c, self.leader_pictures()[k].addr, s, leader_x(c, self.kind(), k) + left, leader_y(c, self.kind(), k) + top);
		if (self.kind() == VictoryScreen::culture && k > 0 && in_game(c, self.leaders()[k]))
			draw_at(c, self.loved().addr, s, leader_x(c, VictoryScreen::culture, k) + left, leader_y(c, VictoryScreen::culture, k) + top);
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
				call(c, civ3_rand);
				++thrown;
			} while (thrown <= rand_mod(c, 0x1f));
		}
		const uint32_t late = call(c, civ3_rand) & 0x200;
		rc::wr8(c.mem, self.remark().addr, 0);
		self.next_change() = late + u32(now) + u32(next_after);
		const Remarks r = remarks_of(c, self, self.leaders()[u32(self.speaker())]);
		const uint32_t at = r.at[u32(rand_mod(c, r.n))];
		const uint32_t text = call_method(c, civ3_text_buffer_check_ptr, globals::text_buffer,
		                                  {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + at)});
		guest_strcat(c, self.remark().addr, text);
		call_method(c, civ3_surface_wrap, s, {self.remark().addr, u32(self.bubble_top().width() - 2 * margin), 0, 0});
		// The bubble over the speaker, centred on its place, but not above the
		// screen's top.
		const int32_t lines = static_cast<int32_t>(Surface(c, s).lines().get());
		self.remark_lines() = lines;
		const int32_t height = self.bubble_middle().height() * lines + self.bubble_bottom().height() + self.bubble_top().height();
		const int32_t y = leader_y(c, self.kind(), u32(self.speaker())) - height / 2 + top;
		self.bubble_y() = y < 0 ? 0 : y;
		self.bubble_x() = leader_x(c, self.kind(), u32(self.speaker())) - self.bubble_top().width() / 2 + left;
		bubble(self, [&](uint32_t sprite, int32_t x, int32_t yy) { draw_at(c, sprite, s, x, yy); });
		call(c, civ3_play_sound_effect, {remark_sound});
		draw_remark(c, self);
	} else if (now > static_cast<int32_t>(self.last_change() + u32(fade_from))) {
		if (now < static_cast<int32_t>(self.last_change() + u32(gone_at))) {
			// The bubble fades out, and its text from its colour toward the
			// background's while the bubble's share is above a half.
			const float faded = static_cast<float>(rc::fop(c, static_cast<double>(now - static_cast<int32_t>(self.last_change()) - fade_from),
			                                               static_cast<double>(fade_a_ms), '*'));
			const uint32_t tint = std::bit_cast<uint32_t>(static_cast<float>(rc::fop(c, 1.0, static_cast<double>(faded), '-')));
			bubble(self, [&](uint32_t sprite, int32_t x, int32_t yy) { draw_tinted(c, sprite, s, x, yy, tint); });
			rc::fcom(c, static_cast<double>(faded), 0.5);
			if (static_cast<double>(faded) < 0.5) {
				const uint32_t r = u32(ftol(c, rc::fop(c, static_cast<double>(faded), static_cast<double>(red), '*'))) & 0xff;
				const uint32_t g = u32(ftol(c, rc::fop(c, static_cast<double>(faded), static_cast<double>(green), '*'))) & 0xff;
				const uint32_t b = u32(ftol(c, rc::fop(c, static_cast<double>(faded), static_cast<double>(blue), '*'))) & 0xff;
				const uint32_t jgl = rc::rd32(c.mem, globals::jgl);
				// An RGB colour (bit 31) of the display's format.
				uint32_t colour;
				if (call_virtual(c, jgl, rgb565_slot) == 1) colour = ((r >> 3 | 0xfff00000u) << 6 | g >> 2) << 5 | b >> 3;
				else colour = ((r >> 3 | 0xffe00000u) << 5 | g >> 3) << 5 | b >> 3;
				call_method(c, civ3_surface_set_style0, s, {colour, none, 2, 2});
				draw_remark(c, self);
				call_virtual(c, rc::rd32(c.mem, globals::jgl), rgb565_slot);
				call_method(c, civ3_surface_set_style0, s, {default_colour, none, 2, 2});
			}
		}
	} else if (now > static_cast<int32_t>(self.last_change())) {
		bubble(self, [&](uint32_t sprite, int32_t x, int32_t yy) { draw_at(c, sprite, s, x, yy); });
		draw_remark(c, self);
	}
	const uint32_t box = globals::exit_x_sprites + (self.hovered() == VictoryScreen::close_box ? Sprite::size : 0u);
	draw_at(c, box, s, left + close_x, top + close_y);
}

} // namespace civ3::ui

CIV3_ADAPTER(victory_screen_show, civ3::ui::victory_screen_show);
CIV3_ADAPTER(victory_screen_set_up, civ3::ui::victory_screen_set_up);
CIV3_ADAPTER(victory_screen_draw, civ3::ui::victory_screen_draw);
