// The animator (civ3/include/civ3/ui/animator.h): its frame, and its reset
// at a load.

#include "platform/guest_rect.h"
#include "platform/timer.h"
#include "civ3/game/map.h"
#include "civ3/game/unit.h"
#include "civ3/override.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/map_renderer.h"

#include <bit>
#include <cstring>

CIV3_HAND_WRITTEN(window_refresh);
CIV3_HAND_WRITTEN(map_renderer_draw_changed);
CIV3_HAND_WRITTEN(map_renderer_draw_fog);
CIV3_HAND_WRITTEN(map_list_erase);
CIV3_HAND_WRITTEN(form_clear);
CIV3_HAND_WRITTEN(form_fill_area);
CIV3_HAND_WRITTEN(main_gui_draw_messages);
CIV3_HAND_WRITTEN(main_screen_goto_path);
CIV3_HAND_WRITTEN(main_screen_mode_path);
CIV3_HAND_WRITTEN(animator_collect_units);
CIV3_HAND_WRITTEN(map_wrap_x);
CIV3_HAND_WRITTEN(map_wrap_y);
CIV3_HAND_WRITTEN(main_screen_unit_at);
CIV3_HAND_WRITTEN(player_sees_tile);
CIV3_HAND_WRITTEN(animator_queue_animations);
CIV3_HAND_WRITTEN(animation_construct);
CIV3_HAND_WRITTEN(int_vector_erase);
CIV3_HAND_WRITTEN(city_at);
CIV3_HAND_WRITTEN(animation_complete);
CIV3_HAND_WRITTEN(animations_step);
CIV3_HAND_WRITTEN(rect_set);
CIV3_HAND_WRITTEN(int_vector_size);
CIV3_HAND_WRITTEN(animation_decode_frame);
CIV3_HAND_WRITTEN(animator_place);
CIV3_HAND_WRITTEN(animation_player_palette);
CIV3_HAND_WRITTEN(sprite_draw_blended);
CIV3_HAND_WRITTEN(sprite_draw_blended_scaled);
CIV3_HAND_WRITTEN(volcano_offset);
CIV3_HAND_WRITTEN(animator_draw_animation);
CIV3_HAND_WRITTEN(flc_player_sprite);
CIV3_HAND_WRITTEN(animation_draw_extra);
CIV3_HAND_WRITTEN(animator_draw_units);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(unit_has_ability);
CIV3_HAND_WRITTEN(map_in_bounds);
CIV3_HAND_WRITTEN(tile_at);
CIV3_HAND_WRITTEN(tile_units_get);
CIV3_HAND_WRITTEN(method_set_dword_at_8);
CIV3_HAND_WRITTEN(unit_frame_rect);
CIV3_HAND_WRITTEN(unit_draw);
CIV3_HAND_WRITTEN(animator_draw_deaths);
CIV3_HAND_WRITTEN(int_vector_insert);
CIV3_HAND_WRITTEN(unit_animation_release);
CIV3_HAND_WRITTEN(tile_effect_destruct);
CIV3_HAND_WRITTEN(operator_delete);
CIV3_HAND_WRITTEN(map_tile);
CIV3_HAND_WRITTEN(tile_is_volcano);
CIV3_HAND_WRITTEN(map_message_rect);
CIV3_HAND_WRITTEN(map_message_draw);
CIV3_HAND_WRITTEN(animator_end_message);
CIV3_HAND_WRITTEN(window_present);
CIV3_HAND_WRITTEN(animator_forget_unit);

namespace civ3::ui {

namespace {

// A map message ended (0x004f04f0, which animator_end_messages inlines): its
// text cleared, the later messages moved down a slot, keeping their indexes.
void end_message(Animator self, MapMessage m) {
	const int32_t at = m.index();
	rc::wr8(m.mem, m.text().addr, 0);
	const int32_t count = self.message_count();
	if (at < count - 1) {
		const uint32_t from = self.messages().addr + 4 * static_cast<uint32_t>(at);
		civ3::guest_copy(self.mem, from, self.mem + from + 4, 4 * static_cast<uint32_t>(count - (at + 1)));
	}
	m.shown() = 0;
	self.message_count() = self.message_count() - 1;
}

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// The debug bits (Game::debug_bits) that a network game clears, and the one
// that shows everything (as unit_move.cpp's).
constexpr uint32_t network_cleared = 0x0c, reveal_all = 0x08;

// The map's form on the main screen (C3X's Units_Control, the screen's
// 0x4ed8) and its surface, the screen's surface, and the interface.
constexpr uint32_t map_form_at = 0x4ed8, gui_flags_at = 0x11238;

// Its frame's locals that the original passes on, by their places below
// the return address: the wrap flags as dwords of which the original
// writes the low byte, the animations' place on the screen and their
// offset's, the frame's changed rectangle and an animation's.
constexpr uint32_t depth = 0x54, y_wrap_at = 0x40, offset_x_at = 0x38, offset_y_at = 0x3c, x_wrap_at = 0x34,
                   place_x_at = 0x2c, place_y_at = 0x28, changed_at = 0x20, drawn_at = 0x10;

} // namespace

void animator_update(rc::Cpu& c, Animator self) {
	const uint32_t frame = c.esp;
	const MainScreen screen(c, globals::main_screen);
	const uint32_t map_form = screen.addr + map_form_at, map_surface = map_form + Form::surface_at;
	const uint32_t screen_surface = screen.addr + Form::surface_at;
	const uint32_t gui = screen.addr + MainScreen::main_gui_at;
	civ3::platform_at<platform::timer::counter>(c, depth, self.now().addr);
	// The time since the last frame, in seconds, as a float, through the
	// x87 as the original divides.
	const int64_t delta = static_cast<int64_t>(static_cast<uint64_t>(self.now()) - static_cast<uint64_t>(self.last()));
	rc::fpush(c, static_cast<double>(delta));
	rc::fpush(c, static_cast<double>(self.frequency().get()));
	rc::farith(c, 1, FST(0), '/', false);
	rc::fpop(c);
	const float elapsed = static_cast<float>(FST(0));
	rc::fpop(c);
	if (!Field<uint8_t>(c.mem, globals::turn_waiting) && !self.map_redraw() && self.moving_count() <= 0 && !self.animating())
		return;
	bool drawn = false;
	const Map map = the_map(c);
	const MapRenderer renderer(c, globals::map_renderer);
	const auto zoomed = [&] { return static_cast<uint8_t>(virtual_at(c, depth, map.addr, Map::zoomed_slot)) != 0; };
	// Whether the middle tile is past the map's end, where it wraps, by
	// the renderer's offsets of its view.
	const auto view = [&](uint32_t k) { return static_cast<int32_t>(rc::rd32(c.mem, renderer.addr + 0x3e9c + 4 * k)); };
	bool x_wrap = false, y_wrap = false;
	if (map.wrap_flags() & Map::wraps_x) {
		const int32_t cx = screen.scroll_x(), width = map.width();
		x_wrap = cx > static_cast<int32_t>(u32((zoomed() ? 0x40 : 0x80) / 2) * u32(width) - u32(view(2)) + u32(view(0)));
	}
	rc::wr8(c.mem, frame - x_wrap_at, x_wrap);
	if (map.wrap_flags() & Map::wraps_y) {
		const int32_t cy = screen.scroll_y(), height = map.height();
		y_wrap = cy > static_cast<int32_t>(u32((zoomed() ? 0x20 : 0x40) / 2) * u32(height) - u32(view(3)) + u32(view(1)));
	}
	rc::wr8(c.mem, frame - y_wrap_at, y_wrap);
	const uint32_t window = Form(c, globals::turn_window).surface().jgl_surface();
	const uint32_t state = window ? virtual_at(c, depth, window, 0xc0) : 0xff;
	for (uint32_t k = 0; k < 4; ++k) rc::wr32(c.mem, frame - changed_at + 4 * k, 0);
	const auto flush = [&] {
		Field<uint32_t>(c.mem, gui + gui_flags_at) |= 1;
		direct_at<window_refresh>(c, depth, Form(c, gui));
		method_at(c, depth, civ3_map_list_erase, globals::map_list,
		          {rc::rd32(c.mem, globals::map_list + 4), rc::rd32(c.mem, globals::map_list + 8)});
	};
	const int32_t player = Field<int32_t>(c.mem, globals::screen_player);
	if (!self.map_redraw() && self.scroll_x() == screen.scroll_x() && self.scroll_y() == screen.scroll_y()) {
		if (self.sight_redraw()) {
			method_at(c, depth, civ3_map_renderer_draw_changed, renderer.addr, {u32(player), screen_surface});
			flush();
			self.sight_redraw() = 0;
			Field<uint8_t>(c.mem, globals::city_site_drawn) = 0;
			drawn = true;
		}
	} else {
		method_at(c, depth, civ3_form_clear, map_form, {state});
		self.scroll_x() = screen.scroll_x();
		self.scroll_y() = screen.scroll_y();
		// The middle tile's places a map's width or height back, where the
		// view wraps.
		const int32_t cx = screen.scroll_x(), cy = screen.scroll_y();
		const civ3::Array<civ3::Field<int32_t>, 8> views = self.views();
		// A place a map's width (a tile's width by the zoom) or height back.
		const auto back_x = [&] { return static_cast<int32_t>(u32(cx) - u32((zoomed() ? 0x40 : 0x80) / 2) * u32(map.width())); };
		const auto back_y = [&] { return static_cast<int32_t>(u32(cy) - u32((zoomed() ? 0x20 : 0x40) / 2) * u32(map.height())); };
		views[0] = cx;
		views[1] = cy;
		if (x_wrap) {
			if (y_wrap) {
				views[3] = cy;
				views[4] = cx;
				views[2] = back_x();
				views[5] = back_y();
				views[6] = back_x();
				views[7] = back_y();
			} else {
				views[2] = back_x();
				views[3] = cy;
			}
		} else if (y_wrap) {
			views[2] = cx;
			views[3] = back_y();
		}
		virtual_at(c, depth, renderer.addr, MapRenderer::draw_screen, {u32(player), screen_surface, 0});
		method_at(c, depth, civ3_map_renderer_draw_fog, renderer.addr, {u32(player), screen_surface, 0});
		flush();
		self.map_redraw() = 0;
		self.sight_redraw() = 0;
		Field<uint8_t>(c.mem, globals::city_site_drawn) = 0;
		drawn = true;
	}
	if (!Field<int32_t>(c.mem, globals::animator_frames) || drawn) {
		method_at(c, depth, civ3_animator_collect_units, self.addr);
		method_at(c, depth, civ3_animator_queue_animations, self.addr, {self.animations().addr});
	}
	// The cursor's state by the mode, kept where the screen asks it to.
	const int32_t mode = screen.mode();
	if ((mode == 0 || mode == MainScreen::mode_7f00) && !self.keep_cursor()) {
		method_at(c, depth, civ3_form_fill_area, map_form, {self.dirty().addr, state});
	} else {
		method_at(c, depth, civ3_form_clear, map_form, {state});
		self.keep_cursor() = 0;
	}
	method_at(c, depth, civ3_main_gui_draw_messages, gui);
	if (screen.mode() != 0 && screen.mode() != MainScreen::mode_7f00) {
		if (screen.dragging() && (screen.mode() == 1 || screen.mode() == 0x12))
			method_at(c, depth, civ3_main_screen_goto_path, screen.addr);
		else
			method_at(c, depth, civ3_main_screen_mode_path, screen.addr);
	}
	// The spent timers dropped, the rest moved up.
	for (int32_t k = 0; k < self.timer_count(); ++k) {
		const uint32_t at = self.timers().addr + 4 * u32(k);
		const uint32_t t = rc::rd32(c.mem, at);
		if (!t || static_cast<int32_t>(rc::rd32(c.mem, t + 0x20)) >= 0) continue;
		if (k < self.timer_count() - 1)
			civ3::guest_copy(c, at, at + 4, u32(self.timer_count() - k - 1) * 4);
		self.timer_count() = self.timer_count() - 1;
		--k;
	}
	method_at(c, depth, civ3_animations_step, globals::unit_art,
	          {std::bit_cast<uint32_t>(elapsed), self.timers().addr, u32(self.timer_count()),
	           self.animations().addr});
	const uint32_t changed = frame - changed_at, one = frame - drawn_at;
	call_at(c, depth, civ3_rect_set, {one, 0, 0, 0, 0});
	const uint32_t x_flag = rc::rd32(c.mem, frame - x_wrap_at), y_flag = rc::rd32(c.mem, frame - y_wrap_at);
	const uint32_t place_x = frame - place_x_at, place_y = frame - place_y_at;
	const uint32_t at_x = frame - offset_x_at, at_y = frame - offset_y_at;
	const auto count = [&] { return method_at(c, depth, civ3_int_vector_size, self.animations().addr); };
	for (uint32_t k = 0; k < count(); ++k) {
		const uint32_t a = rc::rd32(c.mem, rc::rd32(c.mem, self.animations().addr + 4) + 4 * k);
		if (!rc::rd32(c.mem, a + 0xe4) || rc::rd32(c.mem, a + 0x24) == 6) continue;
		const int32_t x = static_cast<int32_t>(rc::rd32(c.mem, a + 0x10)), y = static_cast<int32_t>(rc::rd32(c.mem, a + 0x14));
		const Tile t = direct_at<map::tile_at>(c, depth, x, y);
		method_at(c, depth, civ3_animation_decode_frame, a, {0, 0xffffffff});
		method_at(c, depth, civ3_animator_place, self.addr,
		          {place_x, place_y, rc::rd32(c.mem, a + 0x10), rc::rd32(c.mem, a + 0x14), x_flag, y_flag});
		rc::wr32(c.mem, at_x, rc::rd32(c.mem, place_x));
		rc::wr32(c.mem, at_y, rc::rd32(c.mem, place_y));
		// On a volcano (0x005da570, inlined), moved with its
		// eruption.
		if (virtual_at(c, depth, t.addr, Tile::terrain_type) == Tile::volcano)
			method_at(c, depth, civ3_volcano_offset, t.addr, {at_x, at_y});
		method_at(c, depth, civ3_animator_draw_animation, self.addr, {a, one, rc::rd32(c.mem, at_x), rc::rd32(c.mem, at_y)});
		if (rc::rd32(c.mem, a + 0x24) != 1 && rc::rd8(c.mem, a + 0x184))
			method_at(c, depth, civ3_animation_draw_extra, a, {map_surface, rc::rd32(c.mem, at_x), rc::rd32(c.mem, at_y), 1});
		civ3::platform_at<platform::rect::unite>(c, depth, changed, changed, one);
	}
	method_at(c, depth, civ3_animator_draw_units, self.addr, {changed, x_flag, y_flag});
	method_at(c, depth, civ3_animator_draw_deaths, self.addr, {changed, x_flag, y_flag, 1});
	for (int32_t k = 0; k < self.message_count(); ++k) {
		const uint32_t at = self.messages().addr + 4 * u32(k);
		const uint32_t rect = method_at(c, depth, civ3_map_message_rect, rc::rd32(c.mem, at));
		if (rc::rd8(c.mem, rc::rd32(c.mem, at) + 0x25)) {
			civ3::platform_at<platform::rect::unite>(c, depth, changed, changed, rect);
			method_at(c, depth, civ3_map_message_draw, rc::rd32(c.mem, at), {map_surface, screen_surface});
		}
		const uint32_t m = rc::rd32(c.mem, at);
		const uint32_t now = civ3::platform_at<platform::timer::milliseconds>(c, depth);
		if (now - rc::rd32(c.mem, m + 0x168) > rc::rd32(c.mem, m + 0x16c))
			method_at(c, depth, civ3_animator_end_message, self.addr, {m});
	}
	const uint32_t dirty = self.dirty().addr;
	civ3::platform_at<platform::rect::unite>(c, depth, dirty, dirty, changed);
	if (drawn || self.present_all()) {
		if (self.shaking()) direct_at<screen_shake>(c, depth);
		method_at(c, depth, civ3_window_present, screen.addr, {0});
		self.present_all() = 0;
	} else if (self.shaking()) {
		direct_at<screen_shake>(c, depth);
		method_at(c, depth, civ3_window_present, screen.addr, {0});
		self.present_all() = 0;
	} else {
		method_at(c, depth, civ3_window_present, map_form, {0});
	}
	Field<int32_t> frames(c.mem, globals::animator_frames);
	frames = frames == 7 ? 0 : frames + 1;
	self.last() = self.now();
	for (uint32_t k = 0; k < 4; ++k) rc::wr32(c.mem, dirty + 4 * k, rc::rd32(c.mem, changed + 4 * k));
}

void animator_reset(rc::Cpu& c, Animator self) {
	// forget_unit takes the unit out of `timers` and moves the ones after it
	// up, so the loop steps over the next one: every other unit stays in
	// `timers` (its count is cleared below all the same), as in the original.
	for (int32_t i = 0; i < self.timer_count(); ++i) {
		const Unit unit(c.mem, self.timers()[u32(i)]);
		unit.unknown_24d() = 0;
		unit.animation().unknown_12c() = 0;
		call_method(c, civ3_animator_forget_unit, self.addr, {unit.addr});
	}
	const biq::IntVector units = self.battle_units();
	// The vector's size as the original takes it: the bytes shifted as a
	// signed count, compared unsigned.
	const auto size = [](const biq::IntVector& v) {
		return u32(static_cast<int32_t>(v.last().get() - v.first().get()) >> 2);
	};
	for (uint32_t k = 0; units.first() && k < size(units); ++k)
		Unit(c.mem, u32(units.first()[k])).unknown_24e() = 0;
	units.last() = units.first();
	self.animations().last() = self.animations().first();
	self.moving_count() = 0;
	self.timer_count() = 0;
	self.message_count() = 0;
	self.battle_shown() = 0;
	self.map_redraw() = 0;
	self.sight_redraw() = 0;
	self.keep_cursor() = 0;
	self.present_all() = 0;
	self.unknown_1910() = 0;
	self.animating() = 0;
	self.shaking() = 0;
	for (uint32_t k = 0; k < 4; ++k) self.dirty()[k] = 0;
}

void animator_add_message(rc::Cpu&, Animator self, MapMessage m) {
	if (self.message_count() >= 0x32) return;
	m.index() = self.message_count().get();
	self.messages()[u32(self.message_count())] = m.addr;
	self.message_count() = self.message_count() + 1;
}

void animator_end_message(rc::Cpu&, Animator self, MapMessage m) { end_message(self, m); }

uint32_t animator_message_over(rc::Cpu& c, Animator self, gaddr<const int32_t> rect) {
	// The first shown message whose place (worked out again) meets `rect`.
	// The meeting rectangle where the original has it, which the callee
	// writes.
	constexpr uint32_t depth = 0x20;
	const uint32_t meet = c.esp - 0x10;
	for (int32_t k = 0; k < self.message_count(); ++k) {
		const MapMessage m(c, self.messages()[u32(k)]);
		if (!m.shown()) continue;
		const uint32_t place = method_at(c, depth, civ3_map_message_rect, m.addr);
		if (civ3::platform_at<platform::rect::intersect>(c, depth, meet, rect.addr, place)) return self.messages()[u32(k)];
	}
	return 0;
}

void animator_end_messages(rc::Cpu&, Animator self) {
	for (int32_t slot = self.message_count() - 1; slot >= 0; --slot)
		end_message(self, MapMessage(self.mem, self.messages()[u32(slot)]));
}

uint32_t animator_drop_unit(rc::Cpu&, Animator self, uint32_t unit) {
	const int32_t count = self.moving_count();
	int32_t i = 0;
	while (i < count && self.moving()[u32(i)] != unit) ++i;
	if (i >= count) return u32(count > 0 ? count : 0);
	uint32_t eax = u32(i);
	if (i < count - 1) {
		const uint32_t at = self.moving().addr + 4 * u32(i);
		civ3::guest_copy(self.mem, at, self.mem + at + 4, 4 * u32(count - (i + 1)));
		eax = at;
	}
	self.moving_count() = self.moving_count() - 1;
	return eax;
}

uint32_t animator_draw_animation(rc::Cpu& c, Animator, Animation a, gaddr<int32_t> rect, int32_t x, int32_t y) {
	// The frame's sprite, asked of the animation's FLC player at each read;
	// its place halved toward the screen's middle zoomed out.
	constexpr uint32_t depth = 0x10;
	const auto sprite = [&] { return Sprite(c, method_at(c, depth, civ3_flc_player_sprite, a.addr + Animation::flc_at)); };
	int32_t left = a.x() - x, top = a.y() - y;
	const int32_t width = sprite().width(), height = sprite().height();
	const int32_t trimmed_width = sprite().trimmed_width(), trimmed_height = sprite().trimmed_height();
	if (rc::rd8(c.mem, globals::map_zoomed)) {
		const int32_t mx = static_cast<int32_t>(rc::rd32(c.mem, globals::screen_width)) >> 1;
		left = ((left - mx) >> 1) + mx;
		const int32_t my = static_cast<int32_t>(rc::rd32(c.mem, globals::screen_height)) >> 1;
		top = ((top - my) >> 1) + my;
	}
	const int32_t l = sprite().origin_x() - (width >> 1) + left;
	rc::wr32(c.mem, rect.addr, u32(l));
	const int32_t t = sprite().origin_y() - (height >> 1) + top;
	rc::wr32(c.mem, rect.addr + 8, u32(l + trimmed_width));
	rc::wr32(c.mem, rect.addr + 4, u32(t));
	rc::wr32(c.mem, rect.addr + 0xc, u32(t + trimmed_height));
	return u32(trimmed_height);
}

void animator_place(rc::Cpu& c, Animator self, gaddr<int32_t> out_x, gaddr<int32_t> out_y, int32_t x, int32_t y, uint8_t x_wrap,
                    uint8_t y_wrap) {
	// The views (Animator::views): the middle's, then a map's width back,
	// its height back, and both, as animator_update makes them.
	const Map map = the_map(c);
	const int32_t half_width = map.width() >> 1, half_height = map.height() >> 1;
	uint32_t view = 0;
	if (x_wrap && y_wrap) view = x >= half_width ? (y >= half_height ? 0 : 2) : (y >= half_height ? 1 : 3);
	else if (x_wrap) view = x >= half_width ? 0 : 1;
	else if (y_wrap) view = y >= half_height ? 0 : 1;
	rc::wr32(c.mem, out_x.addr, u32(self.views()[2 * view]));
	rc::wr32(c.mem, out_y.addr, u32(self.views()[2 * view + 1]));
}

void animator_draw_marker(rc::Cpu& c, Animator self, int32_t x, int32_t y) {
	// The marker's animation in the screen player's colours, stepped, drawn
	// blended onto the turn window's surface, with the screen's under it
	// where that has its key colour.
	constexpr uint32_t depth = 0xc;
	if (self.battle_shown() & 1) return;
	const uint32_t animation = self.marker().addr, flc = animation + Animation::flc_at;
	const uint32_t palette = method_at(c, depth, civ3_animation_player_palette, animation, {rc::rd32(c.mem, globals::screen_player)});
	method_at(c, depth, civ3_animation_decode_frame, animation, {5, 0xffffffff});
	const MainScreen screen = the_main_screen(c);
	const uint32_t under = screen.addr + Form::surface_at, onto = screen.turn_window().addr + Form::surface_at;
	const uint32_t shades = rc::rd32(c.mem, globals::explosion_shade_tables);
	const auto sprite = [&] { return Sprite(c, method_at(c, depth, civ3_flc_player_sprite, flc)); };
	const int32_t height = sprite().height(), width = sprite().width();
	if (!rc::rd8(c.mem, globals::map_zoomed)) {
		method_at(c, depth, civ3_sprite_draw_blended, sprite().addr, {under, onto, u32(x - (width >> 1)), u32(y - (height >> 1)), shades, palette});
	} else {
		method_at(c, depth, civ3_sprite_draw_blended_scaled, sprite().addr,
		          {under, onto, u32(x - (width >> 2)), u32(y - (height >> 2)), 1, 1, 2, shades, palette});
	}
}

void animator_draw_deaths(rc::Cpu& c, Animator self, uint32_t changed, uint8_t x_wrap, uint8_t y_wrap, uint8_t deaths) {
	// The frame's slots that the callees write, where the original has them:
	// the drawn rectangle, the view's corner and its copy, which the
	// volcano's shake moves.
	constexpr uint32_t depth = 0x30;
	const uint32_t drawn = c.esp - 0x10, view_x = c.esp - 0x18, view_y = c.esp - 0x14, at_x = c.esp - 0x20, at_y = c.esp - 0x24;
	for (uint32_t k = 0; k < 4; ++k) rc::wr32(c.mem, drawn + 4 * k, 0);
	const Map map = the_map(c);
	const biq::IntVector animations = self.animations();
	for (uint32_t k = 0; animations.first() && k < u32(static_cast<int32_t>(animations.last().get() - animations.first().get()) >> 2); ++k) {
		const Animation a(c, u32(animations.first()[k]));
		if (!a.info().get() || (a.kind() == Animation::death) != (deaths != 0)) continue;
		// Its tile by its x and y's words, as the original indexes it.
		const uint32_t index = (u32(static_cast<int32_t>(map.width()) >> 1) * u32(a.tile_y()) + (static_cast<uint16_t>(a.tile_x()) >> 1)) & 0xffff;
		const uint32_t tile = method_at(c, depth, civ3_map_tile, globals::map, {index});
		method_at(c, depth, civ3_animation_decode_frame, a.addr, {0, 0xffffffff});
		method_at(c, depth, civ3_animator_place, self.addr, {view_x, view_y, u32(a.tile_x()), u32(a.tile_y()), x_wrap, y_wrap});
		rc::wr32(c.mem, at_x, rc::rd32(c.mem, view_x));
		rc::wr32(c.mem, at_y, rc::rd32(c.mem, view_y));
		if (static_cast<uint8_t>(method_at(c, depth, civ3_tile_is_volcano, tile)))
			method_at(c, depth, civ3_volcano_offset, tile, {at_x, at_y});
		method_at(c, depth, civ3_animator_draw_animation, self.addr, {a.addr, drawn, rc::rd32(c.mem, at_x), rc::rd32(c.mem, at_y)});
		if (a.kind() != Animation::idle && a.unknown_184())
			method_at(c, depth, civ3_animation_draw_extra, a.addr,
			          {the_main_screen(c).turn_window().addr + Form::surface_at, rc::rd32(c.mem, at_x), rc::rd32(c.mem, at_y), 1});
		civ3::platform_at<platform::rect::unite>(c, depth, changed, changed, drawn);
	}
}

uint32_t animator_remove_animation(rc::Cpu& c, Animator self, uint32_t effect, uint8_t from_animations) {
	constexpr uint32_t depth = 0x10;
	const TileEffect e(c, effect);
	if (from_animations) {
		const biq::IntVector v = self.animations();
		const auto size = [&] { return v.first() ? u32(static_cast<int32_t>(v.last().get() - v.first().get()) >> 2) : 0; };
		for (uint32_t i = 0; v.first() && i < size(); ++i) {
			if (u32(v.first()[i]) != e.animation().addr) continue;
			// The later ones moved down, up to the slot past the last, as the
			// original moves them; then the vector resized to one fewer, which
			// only shrinks it (a found animation is in [first, last)). The
			// original's resize also writes its value, 0, over the flag's
			// argument for its insert, which a shrink never calls; every
			// caller is hand-written and reads nothing of its frame.
			const int32_t n = static_cast<int32_t>(size());
			if (static_cast<int32_t>(i) < n - 1) {
				int32_t j = static_cast<int32_t>(i);
				do {
					++j;
					v.first()[u32(j - 1)] = v.first()[u32(j)].get();
				} while (j < n);
			}
			rc::wr32(c.mem, v.addr + 8, v.first().get() + u32(n - 1) * 4);
			break;
		}
	}
	uint32_t at = rc::rd32(c.mem, globals::tile_effects);
	while (at && at != effect) at = TileEffect(c, at).next();
	if (!at) return 0;
	const uint32_t next = e.next();
	if (next) TileEffect(c, next).prev() = e.prev().get();
	if (const uint32_t prev = e.prev()) TileEffect(c, prev).next() = next;
	if (rc::rd32(c.mem, globals::tile_effects) == effect) rc::wr32(c.mem, globals::tile_effects, next);
	method_at(c, depth, civ3_unit_animation_release, globals::unit_art, {e.animation().addr});
	method_at(c, depth, civ3_tile_effect_destruct, effect);
	call_at(c, depth, civ3_operator_delete, {effect});
	return next;
}

void animator_forget_unit(rc::Cpu&, Animator self, Unit u) {
	const int32_t count = self.timer_count();
	int32_t i = 0;
	while (i < count && self.timers()[u32(i)] != u.addr) ++i;
	if (i >= count) return;
	u.unknown_24d() = 0;
	u.animation().unknown_12c() = 0;
	if (i < count - 1) {
		const uint32_t at = self.timers().addr + 4 * u32(i);
		civ3::guest_copy(self.mem, at, self.mem + at + 4, 4 * u32(count - (i + 1)));
	}
	// Out of the battle's units as remove_animation takes an animation out
	// of the animations: the later ones moved down, up to the slot past the
	// last, then the vector resized to one fewer, which only shrinks it (a
	// found unit is in [first, last)).
	const biq::IntVector v = self.battle_units();
	const auto size = [&] { return v.first() ? u32(static_cast<int32_t>(v.last().get() - v.first().get()) >> 2) : 0; };
	for (uint32_t j = 0; v.first() && j < size(); ++j) {
		if (u32(v.first()[j]) != u.addr) continue;
		const int32_t n = static_cast<int32_t>(size());
		if (static_cast<int32_t>(j) < n - 1) {
			int32_t k = static_cast<int32_t>(j);
			do {
				++k;
				v.first()[u32(k - 1)] = v.first()[u32(k)].get();
			} while (k < n);
		}
		const uint32_t to = u32(n - 1);
		if (v.first() && to < size()) rc::wr32(self.mem, v.addr + 8, v.first().get() + to * 4);
		break;
	}
	self.timer_count() = self.timer_count() - 1;
}

void animator_draw_units(rc::Cpu& c, Animator self, uint32_t changed, uint8_t x_wrap, uint8_t y_wrap) {
	// The frame's slots the callees write: the tile's chain's cursor and
	// the view's corner.
	constexpr uint32_t depth = 0x24;
	const uint32_t cursor = c.esp - 0x14, view_x = c.esp - 8, view_y = c.esp - 0xc;
	const Map map = the_map(c);
	const IdList units = the_unit_list(c);
	const TileUnits chains = the_tile_units(c);
	const auto multiplayer = [&] { return static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer)) != 0; };
	const auto has = [&](const Unit& u, uint32_t ability) {
		return static_cast<uint8_t>(method_at(c, depth, civ3_unit_has_ability, u.addr, {ability})) != 0;
	};
	// An attack's animation (kinds 3 to 5) of a unit that is network_ready.
	const auto attacking = [](const Unit& u) {
		const int32_t kind = u.animation().kind();
		return (kind == 3 || kind == 4 || kind == 5) && u.network_ready();
	};
	// The idle kind queued through the animation's folded 4-byte setter
	// (its +4's +8, queued_kind).
	const auto queue_idle = [&](const Unit& u) {
		method_at(c, depth, civ3_method_set_dword_at_8, u.animation().addr + uint32_t{offsetof(Animation::Layout, summary_vtable)}, {1});
	};
	for (int32_t k = 0; k < self.timer_count(); ++k) {
		const Unit u(c, self.timers()[u32(k)]);
		if (u.x() < 0 || u.x() >= map.width() || u.y() < 0 || u.y() >= map.height()) continue;
		if (multiplayer() && has(u, biq::UnitType::army) && attacking(u)) {
			// The army's units on its tile, by the tile's chain.
			const int32_t x = u.x(), y = u.y();
			int32_t id = -1;
			if (static_cast<uint8_t>(method_at(c, depth, civ3_map_in_bounds, globals::map, {u32(x), u32(y)}))) {
				const uint32_t tile = call_at(c, depth, civ3_tile_at, {u32(x), u32(y)});
				const uint32_t first = virtual_at(c, depth + 4, tile, Tile::get_unit);
				id = static_cast<int32_t>(method_at(c, depth, civ3_tile_units_get, globals::tile_units, {first, cursor}));
			}
			while (id != -1) {
				const Unit member(c, units.object(id));
				if (member && member.container() == u.id()) queue_idle(member);
				const int32_t at = static_cast<int32_t>(rc::rd32(c.mem, cursor));
				if (chains.slots().get() && at >= 0 && at <= chains.last()) {
					const TileUnitSlot slot = chains.slots()[u32(at)];
					rc::wr32(c.mem, cursor, u32(slot.next()));
					id = slot.unit();
				} else {
					id = chains.no_unit();
					rc::wr32(c.mem, cursor, 0xffffffff);
				}
			}
		}
		if (multiplayer() && attacking(u)) queue_idle(u);
		method_at(c, depth, civ3_animation_decode_frame, u.animation().addr, {0, 0xffffffff});
		if (has(u, biq::UnitType::army)) {
			const int32_t top = u.army_top_defender();
			if (top != -1 && top >= 0 && top <= units.last()) {
				if (const Unit defender{c, units.object(top)}) method_at(c, depth, civ3_animation_decode_frame, defender.animation().addr, {0, 0xffffffff});
				else u.army_top_defender() = -1;
			}
		}
		method_at(c, depth, civ3_animator_place, self.addr, {view_x, view_y, u32(u.x()), u32(u.y()), x_wrap, y_wrap});
		const uint32_t rect = method_at(c, depth, civ3_unit_frame_rect, u.addr, {rc::rd32(c.mem, view_x), rc::rd32(c.mem, view_y), 1});
		if (u.animation().unknown_184())
			method_at(c, depth, civ3_unit_draw, u.addr,
			          {the_main_screen(c).turn_window().addr + Form::surface_at, rc::rd32(c.mem, view_x), rc::rd32(c.mem, view_y), 1});
		civ3::platform_at<platform::rect::unite>(c, depth, changed, changed, rect);
	}
}

void animator_collect_units(rc::Cpu& c, Animator self) {
	constexpr uint32_t depth = 0x24, early = 0x20;
	for (int32_t k = 0; k < self.timer_count(); ++k) {
		const Unit u(c, self.timers()[u32(k)]);
		u.unknown_24d() = 0;
		if (u.animation().holds_art()) u.animation().unknown_12c() = 0;
	}
	const IdList units = the_unit_list(c);
	if (static_cast<uint8_t>(call_at(c, early, civ3_is_multiplayer)))
		for (int32_t id = 0; id <= units.last(); ++id)
			if (const Unit u{c, units.object(id)}) u.unknown_24d() = 0;
	self.timer_count() = 0;
	const auto add = [&](const Unit& u) {
		self.timers()[u32(self.timer_count())] = u.addr;
		self.timer_count() = self.timer_count() + 1;
	};
	const Map map = the_map(c);
	const MainScreen screen = the_main_screen(c);
	const Game game = the_game(c);
	for (int32_t y = screen.screen_tile_top(); y <= screen.screen_tile_bottom(); ++y) {
		for (int32_t x = screen.screen_tile_right() - 1; x >= screen.screen_tile_left(); --x) {
			const int32_t wx = static_cast<int32_t>(method_at(c, depth, civ3_map_wrap_x, globals::map, {u32(x)}));
			const int32_t wy = static_cast<int32_t>(method_at(c, depth, civ3_map_wrap_y, globals::map, {u32(y)}));
			if (wx < 0 || wx >= map.width() || wy < 0 || wy >= map.height() || ((wx ^ wy) & 1)) continue;
			const Unit u(c, method_at(c, depth, civ3_main_screen_unit_at, screen.addr, {u32(wx), u32(wy), 0}));
			if (!u || u.spent()) continue;
			if (!u.unknown_24f() && !u.unknown_24e() &&
			    !static_cast<uint8_t>(method_at(c, depth, civ3_unit_seen_by, u.addr, {rc::rd32(c.mem, globals::screen_player), u32(wx), u32(wy)})))
				continue;
			if (self.timer_count() >= 0x3ff) continue;
			if (static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer)) && u.unknown_250()) continue;
			// The unit shown under a moving or fighting one, out of any
			// container, where the screen's player sees its tile or has its
			// owner's military map, or everything is shown.
			if (u.moving() || u.unknown_24e()) {
				const Unit under(c, method_at(c, depth, civ3_main_screen_unit_at, screen.addr, {u32(wx), u32(wy), u.addr}));
				if (under && under.container() == -1) {
					const int32_t p = static_cast<int32_t>(rc::rd32(c.mem, globals::screen_player));
					if (static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer))) game.debug_bits() = game.debug_bits() & ~network_cleared;
					bool shown = (game.debug_bits() & reveal_all) == reveal_all;
					if (!shown) {
						const int32_t ty = wy == -1 ? under.y() : wy, tx = wx == -1 ? under.x() : wx;
						shown = static_cast<uint8_t>(method_at(c, depth, civ3_player_sees_tile, player(c, u32(p)).addr, {u32(tx), u32(ty)})) ||
						        (Field<uint32_t>(c.mem, globals::players_contact + u32(p) * sizeof(PlayerLayout) + 4 * u32(under.owner())) &
						         Player::military_map);
					}
					if (shown) {
						add(under);
						under.unknown_24d() = 1;
					}
				}
			}
			u.unknown_24d() = 1;
			if (!u.unknown_24e()) add(u);
		}
	}
	const biq::IntVector battle = self.battle_units();
	for (uint32_t j = 0; battle.first() && j < u32(static_cast<int32_t>(battle.last().get() - battle.first().get()) >> 2); ++j) {
		const Unit b(c, u32(battle.first()[j]));
		if (b.id() >= 0) add(b);
	}
}

void animator_queue_animations(rc::Cpu& c, Animator self, biq::IntVector v) {
	// The frame's slots: the inserted value, and the tile's three masks of
	// who sees it, which the tile_at calls' pushes keep apart.
	constexpr uint32_t depth = 0x34;
	const uint32_t value = c.esp - 4;
	const Map map = the_map(c);
	const MainScreen screen = the_main_screen(c);
	method_at(c, depth, civ3_int_vector_erase, v.addr, {v.first().get(), v.last().get()});
	// Whether the screen's player sees the tile now, the original's four
	// reads of it: by index for the first (and the second, for an
	// effect's tile), then by place.
	const auto seen = [&](int32_t x, int32_t y, bool two_by_index) {
		const uint32_t index = (u32(static_cast<int32_t>(map.width()) >> 1) * u32(y) + (static_cast<uint16_t>(x) >> 1)) & 0xffff;
		const uint32_t bit = 1u << (player(c, rc::rd32(c.mem, globals::screen_player)).id() & 0x1f);
		const uint32_t v0 = Tile(c, method_at(c, depth, civ3_map_tile, globals::map, {index})).visible()[0];
		uint32_t v1, v2, recon;
		if (two_by_index) {
			v1 = Tile(c, method_at(c, depth, civ3_map_tile, globals::map, {index})).visible()[1];
			v2 = Tile(c, call_at(c, depth, civ3_tile_at, {u32(x), u32(y)})).visible()[2];
			recon = Tile(c, call_at(c, depth + 8, civ3_tile_at, {u32(x), u32(y)})).visible_by_recon();
		} else {
			v1 = Tile(c, call_at(c, depth, civ3_tile_at, {u32(x), u32(y)})).visible()[1];
			v2 = Tile(c, call_at(c, depth + 8, civ3_tile_at, {u32(x), u32(y)})).visible()[2];
			recon = Tile(c, call_at(c, depth + 0x10, civ3_tile_at, {u32(x), u32(y)})).visible_by_recon();
		}
		return ((recon | v2 | v1 | v0) & bit) != 0;
	};
	const auto append = [&](uint32_t from) {
		const uint32_t end = v.first().get() ? v.first().get() + 4 * u32(static_cast<int32_t>(v.last().get() - v.first().get()) >> 2) : 0;
		method_at(c, depth, civ3_int_vector_insert, v.addr, {end, 1, from});
	};
	// The screen's columns from the right, a map's width on where they wrap
	// past its edge, and its rows down to the bottom, a map's height on.
	int32_t right = screen.screen_tile_right(), bottom = screen.screen_tile_bottom();
	if (screen.screen_tile_right() < screen.screen_tile_left()) right += map.width();
	if (screen.screen_tile_bottom() < screen.screen_tile_top()) bottom += map.height();
	for (int32_t y = screen.screen_tile_top(); y <= bottom; ++y) {
		for (int32_t x = right - 1; x >= screen.screen_tile_left(); --x) {
			const int32_t wx = static_cast<int32_t>(method_at(c, depth, civ3_map_wrap_x, globals::map, {u32(x)}));
			const int32_t wy = static_cast<int32_t>(method_at(c, depth, civ3_map_wrap_y, globals::map, {u32(y)}));
			if (wx < 0 || wx >= map.width() || wy < 0 || wy >= map.height() || ((wx ^ wy) & 1)) continue;
			const City city(c, call_at(c, depth, civ3_city_at, {u32(wx), u32(wy)}));
			if (!city || !seen(wx, wy, false) || city.animation_id() <= 0) continue;
			rc::wr32(c.mem, value, city.animation().addr);
			append(value);
		}
	}
	// The screen's corners wrapped onto the map, as the effects' places are.
	const auto wrapped = [](int32_t v, int32_t size, bool wraps) { return !wraps ? v : v < 0 ? v + size : v >= size ? v - size : v; };
	const bool wx = map.wrap_flags() & Map::wraps_x, wy = map.wrap_flags() & Map::wraps_y;
	const int32_t left_at = wrapped(screen.screen_tile_left(), map.width(), wx), right_at = wrapped(screen.screen_tile_right(), map.width(), wx);
	const int32_t top_at = wrapped(screen.screen_tile_top(), map.height(), wy), bottom_at = wrapped(screen.screen_tile_bottom(), map.height(), wy);
	// Within [from, to], or outside (to, from) where the view wraps.
	const auto within = [](int32_t v, int32_t from, int32_t to) { return from < to ? v >= from && v <= to : v >= from || v <= to; };
	for (uint32_t at = rc::rd32(c.mem, globals::tile_effects); at;) {
		const TileEffect e(c, at);
		if (e.unknown_194() && u32(e.unknown_194()) < civ3::platform_at<platform::timer::milliseconds>(c, depth)) {
			at = method_at(c, depth, civ3_animator_remove_animation, self.addr, {at, 0});
			continue;
		}
		if (static_cast<uint8_t>(method_at(c, depth, civ3_animation_complete, e.animation().addr + uint32_t{offsetof(Animation::Layout, summary_vtable)})) &&
		    !e.unknown_194() && !e.random_start())
			e.unknown_194() = static_cast<int32_t>(civ3::platform_at<platform::timer::milliseconds>(c, depth) + 500);
		const int32_t x = e.x(), y = e.y();
		if (x >= 0 && x < map.width() && y >= 0 && y < map.height() && seen(x, y, true) && within(e.x(), left_at, right_at) &&
		    within(e.y(), top_at, bottom_at)) {
			rc::wr32(c.mem, value, e.animation().addr);
			append(value);
		}
		at = e.next();
	}
	const biq::IntVector effects = self.battle_effects();
	for (uint32_t j = 0; effects.first() && j < u32(static_cast<int32_t>(effects.last().get() - effects.first().get()) >> 2); ++j)
		method_at(c, depth, civ3_int_vector_insert, v.addr, {v.last().get(), 1, effects.first().get() + 4 * j});
}

Animator animator_construct(rc::Cpu& c, Animator self) {
	// The vectors empty, their allocators (an empty class's byte, which
	// nothing reads) 0: the original's copy a byte of its frame that nothing
	// set (a known difference), which the shadow check is told of.
	constexpr uint32_t depth = 0x1c;
	for (const biq::IntVector v : {self.animations(), self.battle_effects(), self.battle_units()}) {
		v.allocator() = 0;
		dead_stack_copied(c, v.addr, 1);
		rc::wr32(c.mem, v.addr + 4, 0);
		rc::wr32(c.mem, v.addr + 8, 0);
		rc::wr32(c.mem, v.addr + 0xc, 0);
	}
	method_at(c, depth, civ3_animation_construct, self.marker().addr);
	self.moving_count() = 0;
	self.timer_count() = 0;
	self.message_count() = 0;
	self.battle_shown() = 0;
	self.map_redraw() = 0;
	self.sight_redraw() = 0;
	self.keep_cursor() = 0;
	self.present_all() = 0;
	self.unknown_1910() = 0;
	self.animating() = 0;
	self.shaking() = 0;
	for (uint32_t k = 0; k < 4; ++k) self.dirty()[k] = 0;
	return self;
}

uint32_t map_list_erase(rc::Cpu& c, uint32_t list, uint32_t first, uint32_t last) {
	const uint32_t end = rc::rd32(c.mem, list + 8);
	uint32_t to = first;
	for (uint32_t from = last; from != end; from += 4, to += 4) rc::wr32(c.mem, to, rc::rd32(c.mem, from));
	for (uint32_t at = to; at != end; at += 4) rc::wr32(c.mem, at, 0xffffffff);
	rc::wr32(c.mem, list + 8, to);
	return first;
}

// Whether `player` sees the unit at (x, y), its own place for -1: where the
// game shows everything (debug_bits' 8, which a network game first clears
// with 4), else where the tile is seen by the player (any of its visible
// masks or its reconnaissance), else where the player has the owner's
// military map. The tile is the map's of the diagonal index, asked anew for
// each mask, as the original's.
uint8_t unit_seen_by(rc::Cpu& c, Unit u, int32_t player, int32_t x, int32_t y) {
	constexpr uint32_t depth = 0xc, player_size = 0x20e4;
	Game game = the_game(c);
	if (static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer))) game.debug_bits() = game.debug_bits() & ~0xcu;
	if ((game.debug_bits() & 8) == 8) return 1;
	if (y == -1) y = u.y();
	if (x == -1) x = u.x();
	const Map map = the_map(c);
	const auto tile = [&] {
		const uint32_t index = (static_cast<uint32_t>(map.width() >> 1) * static_cast<uint32_t>(y) + ((static_cast<uint32_t>(x) & 0xffff) >> 1)) & 0xffff;
		return direct_at<map::tile>(c, depth + 8, map, static_cast<int32_t>(index));
	};
	uint32_t seen = tile().visible()[0];
	seen |= tile().visible()[1];
	seen |= tile().visible()[2];
	seen |= tile().visible_by_recon();
	const uint32_t id = rc::rd32(c.mem, globals::players_id + player_size * static_cast<uint32_t>(player));
	if (seen & (1u << (id & 31))) return 1;
	const uint32_t contact = rc::rd32(c.mem, globals::players_contact + 4 * (static_cast<uint32_t>(player) * (player_size / 4) + static_cast<uint32_t>(u.owner().get())));
	return (contact & Player::military_map) ? 1 : 0;
}

} // namespace civ3::ui

CIV3_ADAPTER(animator_update, civ3::ui::animator_update);
CIV3_ADAPTER(animator_reset, civ3::ui::animator_reset);
CIV3_ADAPTER(animator_end_messages, civ3::ui::animator_end_messages);
CIV3_ADAPTER(animator_add_message, civ3::ui::animator_add_message);
CIV3_ADAPTER(animator_end_message, civ3::ui::animator_end_message);
CIV3_ADAPTER(animator_message_over, civ3::ui::animator_message_over);
CIV3_ADAPTER(animator_drop_unit, civ3::ui::animator_drop_unit);
CIV3_ADAPTER(animator_draw_animation, civ3::ui::animator_draw_animation);
CIV3_ADAPTER(map_list_erase, civ3::ui::map_list_erase);
CIV3_ADAPTER(animator_place, civ3::ui::animator_place);
CIV3_ADAPTER(animator_draw_marker, civ3::ui::animator_draw_marker);
CIV3_ADAPTER(animator_draw_deaths, civ3::ui::animator_draw_deaths);
CIV3_ADAPTER(animator_remove_animation, civ3::ui::animator_remove_animation);
CIV3_ADAPTER(animator_forget_unit, civ3::ui::animator_forget_unit);
CIV3_ADAPTER(animator_draw_units, civ3::ui::animator_draw_units);
CIV3_ADAPTER(animator_collect_units, civ3::ui::animator_collect_units);
CIV3_ADAPTER(animator_queue_animations, civ3::ui::animator_queue_animations);
CIV3_ADAPTER(animator_construct, civ3::ui::animator_construct);
CIV3_ADAPTER(unit_seen_by, civ3::ui::unit_seen_by);

// animator_add_moving(unit): the unit added to the units whose moves it
// animates, while it has room for them (0x200).
CIV3_THISCALL(animator_add_moving, 1) {
	const civ3::Animator a(c, c.ecx);
	const int32_t n = a.moving_count();
	if (n >= 0x200) return static_cast<uint32_t>(n);
	a.moving()[static_cast<uint32_t>(n)] = A(0);
	a.moving_count() = a.moving_count() + 1;
	return static_cast<uint32_t>(a.moving_count().get());
}
