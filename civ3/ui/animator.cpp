// The animator (civ3/include/civ3/ui/animator.h): its frame, and its reset
// at a load.

#include "civ3/engine/window_graphics.h"
#include "civ3/engine/native/animation.h"
#include "civ3/engine/native/animation_step.h"
#include "civ3/engine/native/unit_art.h"
#include "civ3/engine/native/form_fill.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/engine/native/drawing_helpers.h"
#include "civ3/engine/unit_art.h"
#include "civ3/engine/animation.h"
#include "civ3/engine/native/animation_ends.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/window_redraw.h"
#include "civ3/game/int_vector.h"
#include "civ3/game/scenario.h"
#include "civ3/net/multiplayer.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/ui/unit_draw.h"
#include "civ3/engine/rectangle.h"
#include "platform/timer.h"
#include "civ3/game/map.h"
#include "civ3/game/unit.h"
#include "civ3/guest/override.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/map_renderer.h"
#include "civ3/ui/map_view.h"

#include <bit>
#include <cstring>


void civ3::PointerVector::append(rc::Cpu& c, gaddr<void> item) const {
	if (last() == end().get()) {
		const uint32_t used = size(), capacity = used ? used * 2 : 1;
		const auto room = direct<crt::operator_new>(c, capacity * sizeof(item)).as<gaddr<void>>();
		Bytes(c, room).copy(Bytes(c, first().get()), used * sizeof(item));
		direct<crt::operator_delete>(c, first().get());
		first() = room;
		last() = room.plus(used);
		end() = room.plus(capacity);
	}
	deref(c, last().get()) = item;
	last() = last().get().plus(1);
}

namespace civ3::ui {

namespace {

// A map message ended (0x004f04f0, which animator_end_messages inlines): its
// text cleared, the later messages moved down a slot, keeping their indexes.
void end_message(rc::Cpu& c, Animator self, MapMessage m) {
	const int32_t at = m.index();
	m.text().bytes()[0] = 0;
	const int32_t count = self.message_count();
	if (at < count - 1) {
		const gaddr<gaddr<MapMessage>> from = self.messages()[static_cast<uint32_t>(at)].ptr();
		Bytes(c, from).copy(civ3::bytes_of(self.messages()[static_cast<uint32_t>(at) + 1]), sizeof(gaddr<MapMessage>) * static_cast<uint32_t>(count - (at + 1)));
	}
	m.shown() = 0;
	self.message_count() = self.message_count() - 1;
}

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// The animator's vectors are int vectors of pointers: to the animations it
// plays (units', cities' and effects' own), and to a battle's units.
template <class V> gaddr<gaddr<V>> slots(PointerVector v) { return v.first().get().as<gaddr<V>>(); }
template <class V> V element(rc::Cpu& c, PointerVector v, uint32_t k) {
	return *deref(c, slots<V>(v).plus(static_cast<int32_t>(k)));
}
// A vector's size as the original takes it: the bytes shifted as a signed
// count, compared unsigned.
uint32_t count_of(PointerVector v) { return u32(v.last().get().elements_since(v.first().get())); }

CIV3_GLOBAL(animator_frames, animator_frames, int32_t);

// The debug bits (Game::debug_bits) that a network game clears, and the one
// that shows everything (as unit_move.cpp's).
constexpr uint32_t network_cleared = 0x0c, reveal_all = 0x08;

// Its frame's locals that the original passes on, by their places below
// the return address: the wrap flags as dwords of which the original
// writes the low byte, the animations' place on the screen and their
// offset's, the frame's changed rectangle and an animation's.
constexpr uint32_t depth = 0x54;

} // namespace

void animator_update(rc::Cpu& c, Animator self) {

	const MainScreen screen = civ3::the_main_screen(c);
	const Form map_form = screen.turn_window();
	const Surface map_canvas = map_form.surface();
	const Surface map_surface = map_canvas;
	const Surface screen_surface = screen.surface();
	const MainGui gui = civ3::cast<MainGui>(c, screen.main_gui());
	self.now() = platform::timer::counter(c);
	// The time since the last frame, in seconds, as a float.
	const int64_t delta = static_cast<int64_t>(static_cast<uint64_t>(self.now()) - static_cast<uint64_t>(self.last()));
	const float elapsed = static_cast<float>(static_cast<double>(delta) / static_cast<double>(self.frequency().get()));
	if (!screen.turn_waiting() && !self.map_redraw() && self.moving_count() <= 0 && !self.animating())
		return;
	bool drawn = false;
	const Map map = the_map(c);
	const MapRenderer renderer = the_map_renderer(c);
	const auto zoomed = [&] { return static_cast<uint8_t>(map.zoomed_at(c, depth)) != 0; };
	// Whether the middle tile is past the map's end, where it wraps, by
	// the renderer's offsets of its view.
	bool x_wrap = false, y_wrap = false;
	if (map.wrap_flags() & Map::wraps_x) {
		const int32_t cx = screen.scroll_x(), width = map.width();
		x_wrap = cx > static_cast<int32_t>(u32((zoomed() ? 0x40 : 0x80) / 2) * u32(width) - u32(renderer.area_right()) + u32(renderer.area_left()));
	}
	if (map.wrap_flags() & Map::wraps_y) {
		const int32_t cy = screen.scroll_y(), height = map.height();
		y_wrap = cy > static_cast<int32_t>(u32((zoomed() ? 0x20 : 0x40) / 2) * u32(height) - u32(renderer.area_bottom()) + u32(renderer.area_top()));
	}
	const engine::WindowSurface window = civ3::cast<engine::WindowSurface>(c, screen.turn_window().surface().jgl_surface().get());
	const uint32_t state = window ? window.clear_colour_at(c, depth) : 0xff;
	civ3::storage_t<int32_t[4]> changed_rect_storage{};
	const Array<Field<int32_t>, 4> changed_rect = civ3::local_view<int32_t[4]>(changed_rect_storage);
	for (uint32_t k = 0; k < 4; ++k) changed_rect[k] = 0;
	const auto flush = [&] {
		gui.refresh_flags() |= 1;
		direct_at<window_refresh>(c, depth, gui.as<Form>());
		civ3::direct_at<civ3::ui::map_list_erase>(c, depth, screen.map_list(),
			screen.map_list().first(), screen.map_list().last());
	};
	const int32_t player = civ3::the_main_screen(c).screen_player();
	if (!self.map_redraw() && self.scroll_x() == screen.scroll_x() && self.scroll_y() == screen.scroll_y()) {
		if (self.sight_redraw()) {
			civ3::direct_at<civ3::ui::map_renderer_draw_changed>(c, depth, renderer,
				player, screen_surface);
			flush();
			self.sight_redraw() = 0;
			screen.city_site_drawn() = 0;
			drawn = true;
		}
	} else {
		direct_at<engine::form_clear>(c, depth, map_form, state);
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
		renderer.draw_screen_at(c, depth, player, screen_surface, gaddr<int32_t>(nullptr));
		civ3::direct_at<civ3::ui::map_renderer_draw_fog>(c, depth, renderer, player,
			screen_surface, gaddr<int32_t>(nullptr));
		flush();
		self.map_redraw() = 0;
		self.sight_redraw() = 0;
		screen.city_site_drawn() = 0;
		drawn = true;
	}
	if (!animator_frames(c) || drawn) {
		civ3::direct_at<civ3::ui::animator_collect_units>(c, depth, self);
		civ3::direct_at<civ3::ui::animator_queue_animations>(c, depth, self,
			self.animations());
	}
	// The cursor's state by the mode, kept where the screen asks it to.
	const int32_t mode = screen.mode();
	if ((mode == 0 || mode == MainScreen::mode_7f00) && !self.keep_cursor()) {
		direct_at<engine::form_fill_area>(c, depth, map_form, civ3::cast<UiRect>(c, self.dirty()), state);
	} else {
		direct_at<engine::form_clear>(c, depth, map_form, state);
		self.keep_cursor() = 0;
	}
	direct_at<ui::main_gui_draw_messages>(c, depth, gui);
	if (screen.mode() != 0 && screen.mode() != MainScreen::mode_7f00) {
		if (screen.dragging() && (screen.mode() == 1 || screen.mode() == 0x12))
			civ3::direct_at<civ3::ui::main_screen_goto_path>(c, depth, screen);
		else
			civ3::direct_at<civ3::ui::main_screen_mode_path>(c, depth, screen);
	}
	// The spent timers dropped, the rest moved up.
	for (int32_t k = 0; k < self.timer_count(); ++k) {
		const gaddr<gaddr<Unit>> at = self.timers()[u32(k)].ptr();
		const Unit timer(c, self.timers()[u32(k)]);
		if (!timer || timer.id() >= 0) continue;
		if (k < self.timer_count() - 1)
			Bytes(c, at).copy(civ3::bytes_of(self.timers()[u32(k) + 1]), u32(self.timer_count() - k - 1) * sizeof(gaddr<Unit>));
		self.timer_count() = self.timer_count() - 1;
		--k;
	}
	direct_at<engine::animations_step>(c, depth, the_unit_art(c), std::bit_cast<uint32_t>(elapsed),
		self.timers().ptr(), self.timer_count(), self.animations());
	const gaddr<int32_t> changed = changed_rect.ptr();
	civ3::storage_t<UiRect> one_storage{};
	const UiRect one = civ3::local_view<UiRect>(one_storage);
	direct_at<engine::rect_set>(c, depth, one, 0, 0, 0, 0);
	civ3::storage_t<int32_t> place_y_storage{};
	civ3::storage_t<int32_t> place_x_storage{};
	const Local<int32_t> place_x = civ3::local_view<int32_t>(place_x_storage), place_y = civ3::local_view<int32_t>(place_y_storage);
	civ3::storage_t<int32_t> at_y_storage{};
	civ3::storage_t<int32_t> at_x_storage{};
	const Local<int32_t> at_x = civ3::local_view<int32_t>(at_x_storage), at_y = civ3::local_view<int32_t>(at_y_storage);
	const auto count = [&] { return self.animations().size(); };
	for (uint32_t k = 0; k < count(); ++k) {
		const Animation a = element<Animation>(c, self.animations(), k);
		if (!a.info().get() || a.kind() == 6) continue;
		const Tile t = direct_at<map::tile_at>(c, depth, a.tile_x(), a.tile_y());
		direct_at<engine::animation_decode_frame>(c, depth, a, 0, -1);
		direct_at<animator_place>(c, depth, self, place_x.ptr(), place_y.ptr(), a.tile_x(), a.tile_y(), x_wrap, y_wrap);
		at_x.set(place_x);
		at_y.set(place_y);
		// On a volcano (0x005da570, inlined), moved with its
		// eruption.
		if (static_cast<uint32_t>(t.terrain_type_at(c, depth)) == Tile::volcano)
			civ3::direct_at<civ3::tile::volcano_offset>(c, depth, t, at_x.ptr(), at_y.ptr());
		civ3::direct_at<civ3::ui::animator_draw_animation>(c, depth, self,
			a, one.ptr().as<int32_t>(), at_x.get(), at_y.get());
		if (a.kind() != 1 && a.unknown_184())
			direct_at<engine::animation_draw_extra>(c, depth, a, map_canvas, at_x.get(), at_y.get(), 1);
		platform::rect::unite(civ3::rect_storage(c, changed), civ3::rect_storage(c, changed), civ3::rect_storage(c, one));
	}
	direct_at<animator_draw_units>(c, depth, self, changed, x_wrap, y_wrap);
	direct_at<animator_draw_deaths>(c, depth, self, changed, x_wrap, y_wrap, 1);
	for (int32_t k = 0; k < self.message_count(); ++k) {
		// The slot read anew at each use, as the original does.
		const gaddr<int32_t> rect = direct_at<ui::map_message_rect>(c, depth, *self.messages()[u32(k)]);
		if (self.messages()[u32(k)]->on_screen()) {
			platform::rect::unite(civ3::rect_storage(c, changed), civ3::rect_storage(c, changed), civ3::rect_storage(c, rect));
			direct_at<ui::map_message_draw>(c, depth, *self.messages()[u32(k)], map_surface, screen_surface);
		}
		const MapMessage message = *self.messages()[u32(k)];
		const uint32_t now = platform_at<platform::timer::milliseconds>(c, depth);
		if (now - message.shown_at() > message.duration())
			direct_at<animator_end_message>(c, depth, self, message);
	}
	const gaddr<int32_t> dirty = self.dirty().ptr();
	platform::rect::unite(civ3::rect_storage(c, dirty), civ3::rect_storage(c, dirty), civ3::rect_storage(c, changed));
	if (drawn || self.present_all()) {
		if (self.shaking()) direct_at<screen_shake>(c, depth);
		civ3::direct_at<civ3::engine::window_present>(c, depth, screen.as<civ3::Form>(), 0);
		self.present_all() = 0;
	} else if (self.shaking()) {
		direct_at<screen_shake>(c, depth);
		civ3::direct_at<civ3::engine::window_present>(c, depth, screen.as<civ3::Form>(), 0);
		self.present_all() = 0;
	} else {
		civ3::direct_at<civ3::engine::window_present>(c, depth, map_form, 0);
	}
	Field<int32_t> frames = animator_frames(c);
	frames = frames == 7 ? 0 : frames + 1;
	self.last() = self.now();
	for (uint32_t k = 0; k < 4; ++k) self.dirty()[k] = changed_rect[k];
}

void animator_reset(rc::Cpu& c, Animator self) {
	// forget_unit takes the unit out of `timers` and moves the ones after it
	// up, so the loop steps over the next one: every other unit stays in
	// `timers` (its count is cleared below all the same), as in the original.
	for (int32_t i = 0; i < self.timer_count(); ++i) {
		const Unit unit(c, self.timers()[u32(i)]);
		unit.unknown_24d() = 0;
		unit.animation().unknown_12c() = 0;
		civ3::direct<civ3::ui::animator_forget_unit>(c, self, unit);
	}
	const PointerVector units = self.battle_units();
	for (uint32_t k = 0; units.first() && k < count_of(units); ++k) element<Unit>(c, units, k).unknown_24e() = 0;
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
	self.messages()[u32(self.message_count())] = m;
	self.message_count() = self.message_count() + 1;
}

void animator_end_message(rc::Cpu& c, Animator self, MapMessage m) { end_message(c, self, m); }

MapMessage animator_message_over(rc::Cpu& c, Animator self, gaddr<const int32_t> rect) {
	// The first shown message whose place (worked out again) meets `rect`.
	// The meeting rectangle where the original has it, which the callee
	// writes.
	constexpr uint32_t depth = 0x20;
	civ3::storage_t<UiRect> meet_storage{};
	const UiRect meet = civ3::local_view<UiRect>(meet_storage);
	for (int32_t k = 0; k < self.message_count(); ++k) {
		const MapMessage m(c, self.messages()[u32(k)]);
		if (!m.shown()) continue;
		const gaddr<int32_t> place = civ3::direct_at<civ3::ui::map_message_rect>(c, depth, m);
		if (platform::rect::intersect(civ3::rect_storage(c, meet), civ3::rect_storage(c, rect), civ3::rect_storage(c, place))) return *self.messages()[u32(k)];
	}
	return MapMessage::none(c);
}

void animator_end_messages(rc::Cpu& c, Animator self) {
	for (int32_t slot = self.message_count() - 1; slot >= 0; --slot)
		end_message(c, self, MapMessage(c, self.messages()[u32(slot)]));
}

Word animator_drop_unit(rc::Cpu& c, Animator self, Unit unit) {
	const int32_t count = self.moving_count();
	int32_t i = 0;
	while (i < count && self.moving()[u32(i)] != unit) ++i;
	if (i >= count) return u32(count > 0 ? count : 0);
	Word eax = u32(i);
	if (i < count - 1) {
		const gaddr<gaddr<Unit>> at = self.moving()[u32(i)].ptr();
		Bytes(c, at).copy(civ3::bytes_of(self.moving()[u32(i) + 1]), sizeof(gaddr<Unit>) * u32(count - (i + 1)));
		eax = at;
	}
	self.moving_count() = self.moving_count() - 1;
	return eax;
}

uint32_t animator_draw_animation(rc::Cpu& c, Animator, Animation a, gaddr<int32_t> rect, int32_t x, int32_t y) {
	// The frame's sprite, asked of the animation's FLC player at each read;
	// its place halved toward the screen's middle zoomed out.
	constexpr uint32_t depth = 0x10;
	const auto sprite = [&] { return (civ3::direct_at<civ3::engine::flc_player_sprite>(c, depth,
		a.player())); };
	int32_t left = a.x() - x, top = a.y() - y;
	const int32_t width = sprite().width(), height = sprite().height();
	const int32_t trimmed_width = sprite().trimmed_width(), trimmed_height = sprite().trimmed_height();
	if (civ3::the_scenario(c).map_zoomed().get()) {
		const int32_t mx = static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario(c).screen_width().get())) >> 1;
		left = ((left - mx) >> 1) + mx;
		const int32_t my = static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario(c).screen_height().get())) >> 1;
		top = ((top - my) >> 1) + my;
	}
	const int32_t l = sprite().origin_x() - (width >> 1) + left;
	const UiRect area = UiRect(c, rect.as<UiRect>());
	area.left() = l;
	const int32_t t = sprite().origin_y() - (height >> 1) + top;
	area.right() = l + trimmed_width;
	area.top() = t;
	area.bottom() = t + trimmed_height;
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
	deref(c, out_x) = self.views()[2 * view].get();
	deref(c, out_y) = self.views()[2 * view + 1].get();
}

void animator_draw_marker(rc::Cpu& c, Animator self, int32_t x, int32_t y) {
	// The marker's animation in the screen player's colours, stepped, drawn
	// blended onto the turn window's surface, with the screen's under it
	// where that has its key colour.
	constexpr uint32_t depth = 0xc;
	if (self.battle_shown() & 1) return;
	const Animation animation = self.marker();
	const Palette palette = direct_at<engine::animation_player_palette>(c, depth, animation, the_main_screen(c).screen_player());
	direct_at<engine::animation_decode_frame>(c, depth, animation, 5, -1);
	const MainScreen screen = the_main_screen(c);
	const Surface under = screen.surface(), onto = screen.turn_window().surface();
	const gaddr<uint8_t> shades = civ3::the_scenario(c).explosion_palette().get();
	const auto sprite = [&] { return (civ3::direct_at<civ3::engine::flc_player_sprite>(c, depth,
		animation.player())); };
	const int32_t height = sprite().height(), width = sprite().width();
	if (!civ3::the_scenario(c).map_zoomed().get()) {
		civ3::direct_at<civ3::engine::sprite_draw_blended>(c, depth, sprite(),
			under, onto, u32(x - (width >> 1)), u32(y - (height >> 1)), shades,
			palette);
	} else {
		civ3::direct_at<civ3::engine::sprite_draw_blended_scaled>(c, depth, sprite(),
			under, onto, u32(x - (width >> 2)), u32(y - (height >> 2)), 1, 1, 2,
			shades, palette);
	}
}

void animator_draw_deaths(rc::Cpu& c, Animator self, gaddr<int32_t> changed, uint8_t x_wrap, uint8_t y_wrap, uint8_t deaths) {
	// The frame's slots that the callees write, where the original has them:
	// the drawn rectangle, the view's corner and its copy, which the
	// volcano's shake moves.
	constexpr uint32_t depth = 0x30;

	civ3::storage_t<int32_t[4]> drawn_storage{};
	const Array<Field<int32_t>, 4> drawn = civ3::local_view<int32_t[4]>(drawn_storage);
	civ3::storage_t<int32_t> view_y_storage{};
	civ3::storage_t<int32_t> view_x_storage{};
	const Local<int32_t> view_x = civ3::local_view<int32_t>(view_x_storage), view_y = civ3::local_view<int32_t>(view_y_storage);
	civ3::storage_t<int32_t> at_y_storage{};
	civ3::storage_t<int32_t> at_x_storage{};
	const Local<int32_t> at_x = civ3::local_view<int32_t>(at_x_storage), at_y = civ3::local_view<int32_t>(at_y_storage);
	for (uint32_t k = 0; k < 4; ++k) drawn[k] = 0;
	const Map map = the_map(c);
	const PointerVector animations = self.animations();
	for (uint32_t k = 0; animations.first() && k < count_of(animations); ++k) {
		const Animation a = element<Animation>(c, animations, k);
		if (!a.info().get() || (a.kind() == Animation::death) != (deaths != 0)) continue;
		// Its tile by its x and y's words, as the original indexes it.
		const uint32_t index = (u32(static_cast<int32_t>(map.width()) >> 1) * u32(a.tile_y()) + (static_cast<uint16_t>(a.tile_x()) >> 1)) & 0xffff;
		const Tile tile = civ3::direct_at<civ3::map::tile>(c, depth, civ3::the_map(c),
			static_cast<int32_t>(index));
		direct_at<engine::animation_decode_frame>(c, depth, a, 0, -1);
		direct_at<animator_place>(c, depth, self, view_x.ptr(), view_y.ptr(), a.tile_x(), a.tile_y(), x_wrap, y_wrap);
		at_x.set(view_x);
		at_y.set(view_y);
		if (civ3::direct_at<civ3::tile::is_volcano>(c, depth, tile))
			civ3::direct_at<civ3::tile::volcano_offset>(c, depth, tile, at_x.ptr(), at_y.ptr());
		civ3::direct_at<civ3::ui::animator_draw_animation>(c, depth, self,
			a, drawn.ptr(), at_x.get(), at_y.get());
		if (a.kind() != Animation::idle && a.unknown_184())
			direct_at<engine::animation_draw_extra>(c, depth, a, the_main_screen(c).turn_window().surface(), at_x.get(), at_y.get(), 1);
		platform::rect::unite(civ3::rect_storage(c, changed), civ3::rect_storage(c, changed), civ3::rect_storage(c, drawn.ptr()));
	}
}

TileEffect animator_remove_animation(rc::Cpu& c, Animator self, TileEffect effect, uint8_t from_animations) {
	constexpr uint32_t depth = 0x10;
	const TileEffect e = effect;
	if (from_animations) {
		const PointerVector v = self.animations();
		const auto size = [&] { return v.first() ? count_of(v) : 0; };
		for (uint32_t i = 0; v.first() && i < size(); ++i) {
			if (deref(c, slots<Animation>(v).plus(static_cast<int32_t>(i))) != e.animation()) continue;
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
					deref(c, slots<Animation>(v).plus(j - 1)) = deref(c, slots<Animation>(v).plus(j)).get();
				} while (j + 1 < n);
			}
			v.last() = v.first().get().plus(n - 1);
			break;
		}
	}
	TileEffect at = *first_tile_effect(c);
	while (at && at != effect) at = *at.next();
	if (!at) return TileEffect::none(c);
	const TileEffect next = *e.next();
	if (next) next.prev() = e.prev().get();
	if (const TileEffect prev = *e.prev()) prev.next() = next;
	if (first_tile_effect(c) == effect) first_tile_effect(c) = next;
	civ3::direct_at<civ3::engine::unit_animation_release>(c, depth, civ3::the_unit_art(c),
		e.animation());
	direct_at<engine::tile_effect_destruct>(c, depth, e);
	civ3::direct_at<civ3::crt::operator_delete>(c, depth, effect.ptr());
	return next;
}

void animator_forget_unit(rc::Cpu& c, Animator self, Unit u) {
	const int32_t count = self.timer_count();
	int32_t i = 0;
	while (i < count && self.timers()[u32(i)] != u) ++i;
	if (i >= count) return;
	u.unknown_24d() = 0;
	u.animation().unknown_12c() = 0;
	if (i < count - 1) {
		const gaddr<gaddr<Unit>> at = self.timers()[u32(i)].ptr();
		Bytes(c, at).copy(civ3::bytes_of(self.timers()[u32(i) + 1]), sizeof(gaddr<Unit>) * u32(count - (i + 1)));
	}
	// Out of the battle's units as remove_animation takes an animation out
	// of the animations: the later ones moved down, up to the slot past the
	// last, then the vector resized to one fewer, which only shrinks it (a
	// found unit is in [first, last)).
	const PointerVector v = self.battle_units();
	const auto size = [&] { return v.first() ? count_of(v) : 0; };
	for (uint32_t j = 0; v.first() && j < size(); ++j) {
		if (deref(c, slots<Unit>(v).plus(static_cast<int32_t>(j))) != u) continue;
		const int32_t n = static_cast<int32_t>(size());
		if (static_cast<int32_t>(j) < n - 1) {
			int32_t k = static_cast<int32_t>(j);
			do {
				++k;
				deref(c, slots<Unit>(v).plus(k - 1)) = deref(c, slots<Unit>(v).plus(k)).get();
			} while (k + 1 < n);
		}
		const uint32_t to = u32(n - 1);
		if (v.first() && to < size()) v.last().set(v.first()[to].ptr());
		break;
	}
	self.timer_count() = self.timer_count() - 1;
}

void animator_draw_units(rc::Cpu& c, Animator self, gaddr<int32_t> changed, uint8_t x_wrap, uint8_t y_wrap) {
	// The frame's slots the callees write: the tile's chain's cursor and
	// the view's corner.
	constexpr uint32_t depth = 0x24;

	civ3::storage_t<int32_t> cursor_storage{};
	const Local<int32_t> cursor = civ3::local_view<int32_t>(cursor_storage);
	civ3::storage_t<int32_t> view_y_storage{};
	civ3::storage_t<int32_t> view_x_storage{};
	const Local<int32_t> view_x = civ3::local_view<int32_t>(view_x_storage), view_y = civ3::local_view<int32_t>(view_y_storage);
	const Map map = the_map(c);
	const IdList units = the_unit_list(c);
	const TileUnits chains = the_tile_units(c);
	const auto multiplayer = [&] { return static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) != 0; };
	const auto has = [&](const Unit& u, uint32_t ability) {
		return static_cast<uint8_t>(civ3::direct_at<civ3::units::has_ability>(c, depth, u,
			static_cast<int32_t>(ability))) != 0;
	};
	// An attack's animation (kinds 3 to 5) of a unit that is network_ready.
	const auto attacking = [](const Unit& u) {
		const int32_t kind = u.animation().kind();
		return (kind == 3 || kind == 4 || kind == 5) && u.network_ready();
	};
	// The idle kind queued through the animation's folded 4-byte setter
	// (its +4's +8, queued_kind).
	const auto queue_idle = [&](const Unit& u) {
		civ3::direct_at<civ3::tile::base::set_resource>(c, depth,
			u.animation().member_at<civ3::Tile>(offsetof(Animation::Layout, summary_vtable)), 1);
	};
	for (int32_t k = 0; k < self.timer_count(); ++k) {
		const Unit u(c, self.timers()[u32(k)]);
		if (u.x() < 0 || u.x() >= map.width() || u.y() < 0 || u.y() >= map.height()) continue;
		if (multiplayer() && has(u, biq::UnitType::army) && attacking(u)) {
			// The army's units on its tile, by the tile's chain.
			const int32_t x = u.x(), y = u.y();
			int32_t id = -1;
			if (civ3::direct_at<civ3::map::in_bounds>(c, depth, civ3::the_map(c), x,
				y)) {
				const civ3::Tile tile = civ3::direct_at<civ3::map::tile_at>(c, depth, x, y);
				const uint32_t first = static_cast<uint32_t>(tile.get_unit_at(c, depth + 4));
				id = civ3::direct_at<civ3::tile_units::get>(c, depth,
					civ3::the_tile_units(c), static_cast<int32_t>(first), cursor.ptr());
			}
			while (id != -1) {
				const Unit member(c, units.object(id).as<Unit>());
				if (member && member.container() == u.id()) queue_idle(member);
				const int32_t at = cursor.get();
				if (chains.slots().get() && at >= 0 && at <= chains.last()) {
					const TileUnitSlot slot = chains.slots()[u32(at)];
					cursor.set(slot.next());
					id = slot.unit();
				} else {
					id = chains.no_unit();
					cursor.set(-1);
				}
			}
		}
		if (multiplayer() && attacking(u)) queue_idle(u);
		direct_at<engine::animation_decode_frame>(c, depth, u.animation(), 0, -1);
		if (has(u, biq::UnitType::army)) {
			const int32_t top = u.army_top_defender();
			if (top != -1 && top >= 0 && top <= units.last()) {
				if (const Unit defender{c, units.object(top).as<Unit>()}) direct_at<engine::animation_decode_frame>(c, depth, defender.animation(), 0, -1);
				else u.army_top_defender() = -1;
			}
		}
		direct_at<animator_place>(c, depth, self, view_x.ptr(), view_y.ptr(), u.x(), u.y(), x_wrap, y_wrap);
		const auto rect = civ3::direct_at<civ3::ui::unit_frame_rect>(c, depth, u,
			view_x.get(), view_y.get(), 1);
		if (u.animation().unknown_184())
			civ3::direct_at<civ3::ui::unit_draw>(c, depth, u,
				the_main_screen(c).turn_window().surface(),
				view_x.get(), view_y.get(), 1);
		platform::rect::unite(civ3::rect_storage(c, changed), civ3::rect_storage(c, changed), civ3::rect_storage(c, rect));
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
	if (civ3::direct_at<civ3::net::is_multiplayer>(c, early))
		for (int32_t id = 0; id <= units.last(); ++id)
			if (const Unit u{c, units.object(id).as<Unit>()}) u.unknown_24d() = 0;
	self.timer_count() = 0;
	const auto add = [&](const Unit& u) {
		self.timers()[u32(self.timer_count())] = u;
		self.timer_count() = self.timer_count() + 1;
	};
	const Map map = the_map(c);
	const MainScreen screen = the_main_screen(c);
	const Game game = the_game(c);
	for (int32_t y = screen.screen_tile_top(); y <= screen.screen_tile_bottom(); ++y) {
		for (int32_t x = screen.screen_tile_right() - 1; x >= screen.screen_tile_left(); --x) {
			const int32_t wx = civ3::direct_at<civ3::map::wrap_x>(c, depth,
				civ3::the_map(c), x);
			const int32_t wy = civ3::direct_at<civ3::map::wrap_y>(c, depth,
				civ3::the_map(c), y);
			if (wx < 0 || wx >= map.width() || wy < 0 || wy >= map.height() || ((wx ^ wy) & 1)) continue;
			const Unit u = civ3::direct_at<civ3::ui::main_screen_unit_at>(c, depth,
				screen, wx, wy, Unit::none(c));
			if (!u || u.spent()) continue;
			if (!u.unknown_24f() && !u.unknown_24e() &&
			    !civ3::direct_at<civ3::ui::unit_seen_by>(c, depth, u,
			    civ3::the_main_screen(c).screen_player().get(), wx, wy))
				continue;
			if (self.timer_count() >= 0x3ff) continue;
			if (civ3::direct_at<civ3::net::is_multiplayer>(c, depth) && u.unknown_250()) continue;
			// The unit shown under a moving or fighting one, out of any
			// container, where the screen's player sees its tile or has its
			// owner's military map, or everything is shown.
			if (u.moving() || u.unknown_24e()) {
				const Unit under = civ3::direct_at<civ3::ui::main_screen_unit_at>(c, depth,
					screen, wx, wy, u);
				if (under && under.container() == -1) {
					const int32_t p = civ3::the_main_screen(c).screen_player().get();
					if (civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) game.debug_bits() = game.debug_bits() & ~network_cleared;
					bool shown = (game.debug_bits() & reveal_all) == reveal_all;
					if (!shown) {
						const int32_t ty = wy == -1 ? under.y() : wy, tx = wx == -1 ? under.x() : wx;
						shown = static_cast<uint8_t>(civ3::direct_at<civ3::players::sees_tile>(c, depth,
							player(c, u32(p)), tx, ty)) ||
						        (player(c, u32(p)).contact()[u32(under.owner())] &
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
	const PointerVector battle = self.battle_units();
	for (uint32_t j = 0; battle.first() && j < count_of(battle); ++j) {
		const Unit b = element<Unit>(c, battle, j);
		if (b.id() >= 0) add(b);
	}
}

void animator_queue_animations(rc::Cpu& c, Animator self, PointerVector v) {
	// The frame's slots: the inserted value, and the tile's three masks of
	// who sees it, which the tile_at calls' pushes keep apart.
	constexpr uint32_t depth = 0x34;
	const Map map = the_map(c);
	const MainScreen screen = the_main_screen(c);
	v.last() = v.first().get();
	// Whether the screen's player sees the tile now, the original's four
	// reads of it: by index for the first (and the second, for an
	// effect's tile), then by place.
	const auto seen = [&](int32_t x, int32_t y, bool two_by_index) {
		const uint32_t index = (u32(static_cast<int32_t>(map.width()) >> 1) * u32(y) + (static_cast<uint16_t>(x) >> 1)) & 0xffff;
		const uint32_t bit = 1u << (player(c, static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get())).id() & 0x1f);
		const uint32_t v0 = civ3::direct_at<civ3::map::tile>(c, depth, civ3::the_map(c),
			static_cast<int32_t>(index)).visible()[0];
		uint32_t v1, v2, recon;
		if (two_by_index) {
			v1 = civ3::direct_at<civ3::map::tile>(c, depth, civ3::the_map(c),
				static_cast<int32_t>(index)).visible()[1];
			v2 = civ3::direct_at<civ3::map::tile_at>(c, depth, x, y).visible()[2];
			recon = civ3::direct_at<civ3::map::tile_at>(c, depth + 8, x, y).visible_by_recon();
		} else {
			v1 = civ3::direct_at<civ3::map::tile_at>(c, depth, x, y).visible()[1];
			v2 = civ3::direct_at<civ3::map::tile_at>(c, depth + 8, x, y).visible()[2];
			recon = civ3::direct_at<civ3::map::tile_at>(c, depth + 0x10, x, y).visible_by_recon();
		}
		return ((recon | v2 | v1 | v0) & bit) != 0;
	};
	// The screen's columns from the right, a map's width on where they wrap
	// past its edge, and its rows down to the bottom, a map's height on.
	int32_t right = screen.screen_tile_right(), bottom = screen.screen_tile_bottom();
	if (screen.screen_tile_right() < screen.screen_tile_left()) right += map.width();
	if (screen.screen_tile_bottom() < screen.screen_tile_top()) bottom += map.height();
	for (int32_t y = screen.screen_tile_top(); y <= bottom; ++y) {
		for (int32_t x = right - 1; x >= screen.screen_tile_left(); --x) {
			const int32_t wx = civ3::direct_at<civ3::map::wrap_x>(c, depth,
				civ3::the_map(c), x);
			const int32_t wy = civ3::direct_at<civ3::map::wrap_y>(c, depth,
				civ3::the_map(c), y);
			if (wx < 0 || wx >= map.width() || wy < 0 || wy >= map.height() || ((wx ^ wy) & 1)) continue;
			const City city = civ3::direct_at<civ3::map::city_at>(c, depth, wx, wy);
			if (!city || !seen(wx, wy, false) || city.animation_id() <= 0) continue;
			v.append(c, city.animation().ptr());
		}
	}
	// The screen's corners wrapped onto the map, as the effects' places are.
	const auto wrapped = [](int32_t v, int32_t size, bool wraps) { return !wraps ? v : v < 0 ? v + size : v >= size ? v - size : v; };
	const bool wx = map.wrap_flags() & Map::wraps_x, wy = map.wrap_flags() & Map::wraps_y;
	const int32_t left_at = wrapped(screen.screen_tile_left(), map.width(), wx), right_at = wrapped(screen.screen_tile_right(), map.width(), wx);
	const int32_t top_at = wrapped(screen.screen_tile_top(), map.height(), wy), bottom_at = wrapped(screen.screen_tile_bottom(), map.height(), wy);
	// Within [from, to], or outside (to, from) where the view wraps.
	const auto within = [](int32_t v, int32_t from, int32_t to) { return from < to ? v >= from && v <= to : v >= from || v <= to; };
	for (TileEffect at = *first_tile_effect(c); at;) {
		const TileEffect e = at;
		if (e.unknown_194() && u32(e.unknown_194()) < civ3::platform_at<platform::timer::milliseconds>(c, depth)) {
			at = civ3::direct_at<civ3::ui::animator_remove_animation>(c, depth, self, at, 0);
			continue;
		}
		if (civ3::direct_at<civ3::engine::animation_complete>(c, depth,
			e.animation().member_at<civ3::AnimationSummary>(offsetof(Animation::Layout, summary_vtable))) &&
		    !e.unknown_194() && !e.random_start())
			e.unknown_194() = static_cast<int32_t>(civ3::platform_at<platform::timer::milliseconds>(c, depth) + 500);
		const int32_t x = e.x(), y = e.y();
		if (x >= 0 && x < map.width() && y >= 0 && y < map.height() && seen(x, y, true) && within(e.x(), left_at, right_at) &&
		    within(e.y(), top_at, bottom_at)) {
			v.append(c, e.animation().ptr());
		}
		at = *e.next();
	}
	const PointerVector effects = self.battle_effects();
	for (uint32_t j = 0; effects.first() && j < count_of(effects); ++j)
		v.append(c, effects.first()[j].get());
}

Animator animator_construct(rc::Cpu& c, Animator self) {
	// The vectors empty, their allocators (an empty class's byte, which
	// nothing reads) 0: the original's copy a byte of its frame that nothing
	// set (a known difference), which the shadow check is told of.
	constexpr uint32_t depth = 0x1c;
	for (const PointerVector v : {self.animations(), self.battle_effects(), self.battle_units()}) {
		v.first() = nullptr;
		v.last() = nullptr;
		v.end() = nullptr;
	}
	civ3::direct_at<civ3::engine::animation_construct>(c, depth, self.marker());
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

gaddr<Point16> map_list_erase(rc::Cpu& c, MapRedrawList list, gaddr<Point16> first, gaddr<Point16> last) {
	const gaddr<Point16> end = list.last();
	gaddr<Point16> to = first;
	// Each place moves as the dword the original copies, its x and y words together.
	for (gaddr<Point16> from = last; from != end; from = from.plus(1), to = to.plus(1))
		deref(c, to.as<uint32_t>()) = deref(c, from.as<uint32_t>()).get();
	for (gaddr<Point16> at = to; at != end; at = at.plus(1)) deref(c, at.as<uint32_t>()) = 0xffffffffu;
	list.last() = to;
	return first;
}

// Whether `player` sees the unit at (x, y), its own place for -1: where the
// game shows everything (debug_bits' 8, which a network game first clears
// with 4), else where the tile is seen by the player (any of its visible
// masks or its reconnaissance), else where the player has the owner's
// military map. The tile is the map's of the diagonal index, asked anew for
// each mask, as the original's.
uint8_t unit_seen_by(rc::Cpu& c, Unit u, int32_t player, int32_t x, int32_t y) {
	constexpr uint32_t depth = 0xc;
	Game game = the_game(c);
	if (civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) game.debug_bits() = game.debug_bits() & ~0xcu;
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
	const Player viewer = civ3::player(c, u32(player));
	const uint32_t id = u32(viewer.id());
	if (seen & (1u << (id & 31))) return 1;
	const uint32_t contact = viewer.contact()[u32(u.owner())];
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
int32_t civ3::ui::animator_add_moving(rc::Cpu&, Animator a, Unit u) {
	const int32_t n = a.moving_count();
	if (n >= 0x200) return n;
	a.moving()[static_cast<uint32_t>(n)] = u;
	a.moving_count() = a.moving_count() + 1;
	return a.moving_count();
}
CIV3_ADAPTER(animator_add_moving, civ3::ui::animator_add_moving);
