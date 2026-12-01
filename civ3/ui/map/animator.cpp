// The animator (civ3/include/civ3/ui/animator.h): its frame, and its reset
// at a load.

#include "civ3/engine/window_graphics.h"
#include "civ3/engine/state.h"
#include "civ3/engine/animation.h"
#include "civ3/engine/unit_art.h"
#include "civ3/engine/window.h"
#include "civ3/raw.h"
#include "civ3/globals.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/sprites.h"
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
#include "civ3/exe_names.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/main_screen.h"
#include "civ3/engine/map_renderer.h"
#include "civ3/ui/map_view.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

#include <bit>
#include <cstring>

// Empty, as the animator's constructor inlines it. Its allocator, an empty
// class's byte that nothing reads, is not kept: the original copies a byte
// of its frame that nothing set there (a known difference).
civ3::PointerVector::PointerVector() {
	first = nullptr;
	last = nullptr;
	end = nullptr;
}
// The vector's destructor as the animator's inlines it: its storage freed
// and its pointers null (its elements' destroy is the animator's erase's).
civ3::PointerVector::~PointerVector() {
	crt::operator_delete(static_cast<void*>(first));
	first = nullptr;
	last = nullptr;
	end = nullptr;
}

void civ3::PointerVector::append(void* item) {
	if (last == end) {
		const uint32_t used = size(), capacity = used ? used * 2 : 1;
		const auto room = static_cast<void**>(crt::operator_new(capacity * sizeof(item)));
		// An empty vector has no block, and nothing is copied from it.
		if (used) std::memmove(raw_bytes(room), raw_bytes(first), used * sizeof(item));
		crt::operator_delete(first);
		first = room;
		last = (room + static_cast<int32_t>(used));
		end = (room + static_cast<int32_t>(capacity));
	}
	(*last) = item;
	last = (last + 1);
}

namespace civ3::ui {

namespace {

// A map message ended (0x004f04f0, which Animator::end_messages inlines): its
// text cleared, the later messages moved down a slot, keeping their indexes.
void end_message(Animator* self, MapMessage* m) {
	const int32_t at = m->index;
	m->text[0] = 0;
	const int32_t count = self->message_count;
	if (at < count - 1) {
		MapMessage** const from = &self->messages[at];
		std::memmove(raw_bytes(from), raw_bytes(&self->messages[static_cast<int32_t>(static_cast<uint32_t>(at) + 1)]), sizeof(MapMessage*) * static_cast<uint32_t>(count - (at + 1)));
	}
	m->shown = 0;
	self->message_count = self->message_count - 1;
}

// The animator's vectors are int vectors of pointers: to the animations it
// plays (units', cities' and effects' own), and to a battle's units.
template <class V> V** slots(PointerVector* v) { return reinterpret_cast<V**>(v->first); }
template <class V> V* element(PointerVector* v, uint32_t k) { return slots<V>(v)[k]; }
// A vector's size as the original takes it: the bytes shifted as a signed
// count, compared unsigned.
uint32_t count_of(PointerVector* v) { return static_cast<uint32_t>(static_cast<int32_t>(v->last - v->first)); }

CIV3_GLOBAL(animator_frames, animator_frames, int32_t);

// The debug bits (Game::debug_bits) that a network game clears, and the one
// that shows everything (as unit_move.cpp's).
constexpr uint32_t network_cleared = 0x0c, reveal_all = 0x08;

// Its frame's locals that the original passes on, by their places below
// the return address: the wrap flags as dwords of which the original
// writes the low byte, the animations' place on the screen and their
// offset's, the frame's changed rectangle and an animation's.

} // namespace

} // namespace civ3::ui

void civ3::Animator::update() {
	Animator* self = this;

	MainScreen* screen = &civ3::the_main_screen();
	Form* map_form = &screen->turn_window;
	Surface* map_canvas = map_form;
	Surface* map_surface = map_canvas;
	Surface* screen_surface = screen->surface();
	MainGui* gui = static_cast<MainGui*>(&screen->main_gui);
	self->now = platform::timer::counter();
	// The time since the last frame, in seconds, as a float.
	const int64_t delta = static_cast<int64_t>(static_cast<uint64_t>(self->now) - static_cast<uint64_t>(self->last));
	const float elapsed = static_cast<float>(static_cast<double>(delta) / static_cast<double>(self->frequency));
	if (!screen->turn_waiting && !self->map_redraw && self->moving_count <= 0 && !self->animating)
		return;
	bool drawn = false;
	Map* map = &the_map();
	MapRenderer* renderer = &the_map_renderer();
// Whether the middle tile is past the map's end, where it wraps, by
	// the renderer's offsets of its view.
	bool x_wrap = false, y_wrap = false;
	if (map->wrap_flags & Map::wraps_x) {
		const int32_t cx = screen->scroll_x, width = map->width;
		x_wrap = cx > static_cast<int32_t>(static_cast<uint32_t>((map->zoomed(civ3::game_state) ? 0x40 : 0x80) / 2) * static_cast<uint32_t>(width) - static_cast<uint32_t>(renderer->area_right) + static_cast<uint32_t>(renderer->area_left));
	}
	if (map->wrap_flags & Map::wraps_y) {
		const int32_t cy = screen->scroll_y, height = map->height;
		y_wrap = cy > static_cast<int32_t>(static_cast<uint32_t>((map->zoomed(civ3::game_state) ? 0x20 : 0x40) / 2) * static_cast<uint32_t>(height) - static_cast<uint32_t>(renderer->area_bottom) + static_cast<uint32_t>(renderer->area_top));
	}
	engine::WindowSurface* window = static_cast<engine::WindowSurface*>(screen->turn_window.jgl_surface);
	const uint32_t state = window ? window->get_clear_colour() : 0xff;
	int32_t changed_rect_storage[4]{};
	auto&& changed_rect = changed_rect_storage;
	for (uint32_t k = 0; k < 4; ++k) changed_rect[k] = 0;
	const auto flush = [&] {
		gui->refresh_flags() |= 1;
		ui::window_refresh(static_cast<Form*>(gui));
		civ3::ui::map_list_erase(&screen->map_list, screen->map_list.first, screen->map_list.last);
	};
	const int32_t player = civ3::the_main_screen().screen_player;
	if (!self->map_redraw && self->scroll_x == screen->scroll_x && self->scroll_y == screen->scroll_y) {
		if (self->sight_redraw) {
			renderer->draw_changed(player, screen_surface);
			flush();
			self->sight_redraw = 0;
			screen->city_site_drawn = 0;
			drawn = true;
		}
	} else {
		map_form->Form::clear(state);
		self->scroll_x = screen->scroll_x;
		self->scroll_y = screen->scroll_y;
		// The middle tile's places a map's width or height back, where the
		// view wraps.
		const int32_t cx = screen->scroll_x, cy = screen->scroll_y;
		auto& views = self->views;
		// A place a map's width (a tile's width by the zoom) or height back.
		const auto back_x = [&] { return static_cast<int32_t>(static_cast<uint32_t>(cx) - static_cast<uint32_t>((map->zoomed(civ3::game_state) ? 0x40 : 0x80) / 2) * static_cast<uint32_t>(map->width)); };
		const auto back_y = [&] { return static_cast<int32_t>(static_cast<uint32_t>(cy) - static_cast<uint32_t>((map->zoomed(civ3::game_state) ? 0x20 : 0x40) / 2) * static_cast<uint32_t>(map->height)); };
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
		renderer->draw_screen(player, screen_surface, static_cast<int32_t*>(nullptr));
		renderer->draw_screen_fog(player, screen_surface, static_cast<int32_t*>(nullptr));
		flush();
		self->map_redraw = 0;
		self->sight_redraw = 0;
		screen->city_site_drawn = 0;
		drawn = true;
	}
	if (!ui::animator_frames() || drawn) {
		collect_units();
		queue_animations(&self->animations);
	}
	// The cursor's state by the mode, kept where the screen asks it to.
	const int32_t mode = screen->mode;
	if ((mode == 0 || mode == MainScreen::mode_7f00) && !self->keep_cursor) {
		map_form->Form::fill_area(reinterpret_cast<UiRect*>(self->dirty), state);
	} else {
		map_form->Form::clear(state);
		self->keep_cursor = 0;
	}
	gui->draw_messages();
	if (screen->mode != 0 && screen->mode != MainScreen::mode_7f00) {
		if (screen->dragging && (screen->mode == 1 || screen->mode == 0x12))
			screen->goto_path();
		else
			screen->mode_path();
	}
	// The spent timers dropped, the rest moved up.
	for (int32_t k = 0; k < self->timer_count; ++k) {
		Unit** const at = &self->timers[k];
		Unit* timer(self->timers[k]);
		if (!timer || timer->id >= 0) continue;
		if (k < self->timer_count - 1)
			std::memmove(raw_bytes(at), raw_bytes(&self->timers[static_cast<int32_t>(static_cast<uint32_t>(k) + 1)]), static_cast<uint32_t>(self->timer_count - k - 1) * sizeof(Unit*));
		self->timer_count = self->timer_count - 1;
		--k;
	}
	the_unit_art().step_animations(std::bit_cast<uint32_t>(elapsed), self->timers, self->timer_count, &self->animations);
	int32_t* const changed = changed_rect;
	UiRect one_storage{};
	UiRect* one = &one_storage;
	engine::rect_set(one, 0, 0, 0, 0);
	int32_t place_y_storage{};
	int32_t place_x_storage{};
	int32_t& place_x = place_x_storage, &place_y = place_y_storage;
	int32_t at_y_storage{};
	int32_t at_x_storage{};
	int32_t& at_x = at_x_storage, &at_y = at_y_storage;
	const auto count = [&] { return self->animations.size(); };
	for (uint32_t k = 0; k < count(); ++k) {
		Animation* a = ui::element<Animation>(&self->animations, k);
		if (!a->info || a->kind == 6) continue;
		Tile* t = map::tile_at(civ3::game_state, a->tile_x, a->tile_y);
		a->decode_frame(0, -1);
		place(&place_x, &place_y, a->tile_x, a->tile_y, x_wrap, y_wrap);
		at_x = place_x;
		at_y = place_y;
		// On a volcano (0x005da570, inlined), moved with its
		// eruption.
		if (static_cast<uint32_t>(t->terrain_type()) == Tile::volcano)
			t->volcano_offset(&at_x, &at_y);
		draw_animation(a, reinterpret_cast<int32_t*>(one), at_x, at_y);
		if (a->kind != 1 && a->unknown_184)
			a->draw_extra(map_canvas, at_x, at_y, 1);
		civ3::set_rect(changed, civ3::get_rect(changed).united(civ3::get_rect(one)));
	}
	draw_units(changed, x_wrap, y_wrap);
	draw_deaths(changed, x_wrap, y_wrap, 1);
	for (int32_t k = 0; k < self->message_count; ++k) {
		// The slot read anew at each use, as the original does.
		int32_t* const rect = self->messages[k]->place();
		if (self->messages[k]->on_screen) {
			civ3::set_rect(changed, civ3::get_rect(changed).united(civ3::get_rect(rect)));
			self->messages[k]->draw(map_surface, screen_surface);
		}
		MapMessage* message = self->messages[k];
		const uint32_t now = platform::timer::milliseconds();
		if (now - message->shown_at > message->duration)
			end_message(message);
	}
	int32_t* const dirty = self->dirty;
	civ3::set_rect(dirty, civ3::get_rect(dirty).united(civ3::get_rect(changed)));
	if (drawn || self->present_all) {
		if (self->shaking) ui::screen_shake();
		static_cast<civ3::Form*>(screen)->Form::present_window(0);
		self->present_all = 0;
	} else if (self->shaking) {
		ui::screen_shake();
		static_cast<civ3::Form*>(screen)->Form::present_window(0);
		self->present_all = 0;
	} else {
		map_form->Form::present_window(0);
	}
	auto&& frames = ui::animator_frames();
	frames = frames == 7 ? 0 : frames + 1;
	self->last = self->now;
	for (uint32_t k = 0; k < 4; ++k) self->dirty[k] = changed_rect[k];
}

void civ3::Animator::reset() {
	Animator* self = this;
	// forget_unit takes the unit out of `timers` and moves the ones after it
	// up, so the loop steps over the next one: every other unit stays in
	// `timers` (its count is cleared below all the same), as in the original.
	for (int32_t i = 0; i < self->timer_count; ++i) {
		Unit* unit(self->timers[i]);
		unit->unknown_24d = 0;
		unit->animation.unknown_12c = 0;
		forget_unit(unit);
	}
	PointerVector* units = &self->battle_units;
	for (uint32_t k = 0; units->first && k < ui::count_of(units); ++k) ui::element<Unit>(units, k)->unknown_24e = 0;
	units->last = units->first;
	self->animations.last = self->animations.first;
	self->moving_count = 0;
	self->timer_count = 0;
	self->message_count = 0;
	self->battle_shown = 0;
	self->map_redraw = 0;
	self->sight_redraw = 0;
	self->keep_cursor = 0;
	self->present_all = 0;
	self->unknown_1910 = 0;
	self->animating = 0;
	self->shaking = 0;
	for (uint32_t k = 0; k < 4; ++k) self->dirty[k] = 0;
}

void civ3::Animator::add_message(MapMessage* m) {
	Animator* self = this;
	if (self->message_count >= 0x32) return;
	m->index = self->message_count;
	self->messages[self->message_count] = m;
	self->message_count = self->message_count + 1;
}

void civ3::Animator::end_message(MapMessage* m) {
	Animator* self = this;
	ui::end_message(self, m);
}

civ3::MapMessage* civ3::Animator::message_over(const int32_t* rect) {
	Animator* self = this;
	// The first shown message whose place (worked out again) meets `rect`.
	// The meeting rectangle where the original has it, which the callee
	// writes.
	UiRect meet_storage{};
	UiRect* meet = &meet_storage;
	for (int32_t k = 0; k < self->message_count; ++k) {
		MapMessage* m(self->messages[k]);
		if (!m->shown) continue;
		int32_t* const place = m->place();
		if (!civ3::set_rect(meet, civ3::get_rect(rect).intersect(civ3::get_rect(place))).empty()) return self->messages[k];
	}
	return nullptr;
}

void civ3::Animator::end_messages() {
	Animator* self = this;
	for (int32_t slot = self->message_count - 1; slot >= 0; --slot)
		ui::end_message(self, static_cast<MapMessage*>(self->messages[slot]));
}

civ3::Word civ3::Animator::drop_unit(Unit* unit) {
	Animator* self = this;
	const int32_t count = self->moving_count;
	int32_t i = 0;
	while (i < count && self->moving[i] != unit) ++i;
	if (i >= count) return static_cast<uint32_t>(count > 0 ? count : 0);
	Word eax = static_cast<uint32_t>(i);
	if (i < count - 1) {
		Unit** const at = &self->moving[i];
		std::memmove(raw_bytes(at), raw_bytes(&self->moving[static_cast<int32_t>(static_cast<uint32_t>(i) + 1)]), sizeof(Unit*) * static_cast<uint32_t>(count - (i + 1)));
		eax = at;
	}
	self->moving_count = self->moving_count - 1;
	return eax;
}

uint32_t civ3::Animator::draw_animation(Animation* a, int32_t* rect, int32_t x, int32_t y) {
	// The frame's sprite, asked of the animation's FLC player at each read;
	// its place halved toward the screen's middle zoomed out.
	const auto sprite = [&] { return (a->player.FlcPlayer::loaded_sprite()); };
	int32_t left = a->x - x, top = a->y - y;
	const int32_t width = sprite()->width, height = sprite()->height;
	const int32_t trimmed_width = sprite()->trimmed_width, trimmed_height = sprite()->trimmed_height;
	if (civ3::the_scenario().map_zoomed) {
		const int32_t mx = static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario().screen_width)) >> 1;
		left = ((left - mx) >> 1) + mx;
		const int32_t my = static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario().screen_height)) >> 1;
		top = ((top - my) >> 1) + my;
	}
	const int32_t l = sprite()->origin_x - (width >> 1) + left;
	UiRect* area = reinterpret_cast<UiRect*>(rect);
	area->left = l;
	const int32_t t = sprite()->origin_y - (height >> 1) + top;
	area->right = l + trimmed_width;
	area->top = t;
	area->bottom = t + trimmed_height;
	return static_cast<uint32_t>(trimmed_height);
}

void civ3::Animator::place(int32_t* out_x, int32_t* out_y, int32_t x, int32_t y, uint8_t x_wrap, uint8_t y_wrap) {
	Animator* self = this;
	// The views (Animator::views): the middle's, then a map's width back,
	// its height back, and both, as Animator::update makes them.
	Map* map = &the_map();
	const int32_t half_width = map->width >> 1, half_height = map->height >> 1;
	uint32_t view = 0;
	if (x_wrap && y_wrap) view = x >= half_width ? (y >= half_height ? 0 : 2) : (y >= half_height ? 1 : 3);
	else if (x_wrap) view = x >= half_width ? 0 : 1;
	else if (y_wrap) view = y >= half_height ? 0 : 1;
	(*out_x) = self->views[static_cast<int32_t>(2 * view)];
	(*out_y) = self->views[static_cast<int32_t>(2 * view + 1)];
}

void civ3::Animator::draw_marker(int32_t x, int32_t y) {
	Animator* self = this;
	// The marker's animation in the screen player's colours, stepped, drawn
	// blended onto the turn window's surface, with the screen's under it
	// where that has its key colour.
	if (self->battle_shown & 1) return;
	Animation* animation = &self->marker;
	Palette* palette = animation->player_palette(the_main_screen().screen_player);
	animation->decode_frame(5, -1);
	MainScreen* screen = &the_main_screen();
	Surface* under = screen->surface(), *onto = &screen->turn_window;
	uint8_t* const shades = civ3::the_scenario().explosion_palette;
	const auto sprite = [&] { return (animation->player.FlcPlayer::loaded_sprite()); };
	const int32_t height = sprite()->height, width = sprite()->width;
	if (!civ3::the_scenario().map_zoomed) {
		sprite()->draw_blended(under, onto, static_cast<uint32_t>(x - (width >> 1)), static_cast<uint32_t>(y - (height >> 1)), shades, palette);
	} else {
		sprite()->draw_blended_scaled(under, onto, static_cast<uint32_t>(x - (width >> 2)), static_cast<uint32_t>(y - (height >> 2)), 1, 1, 2, shades, palette);
	}
}

void civ3::Animator::draw_deaths(int32_t* changed, uint8_t x_wrap, uint8_t y_wrap, uint8_t deaths) {
	Animator* self = this;
	// The frame's slots that the callees write, where the original has them:
	// the drawn rectangle, the view's corner and its copy, which the
	// volcano's shake moves.

	int32_t drawn_storage[4]{};
	auto&& drawn = drawn_storage;
	int32_t view_y_storage{};
	int32_t view_x_storage{};
	int32_t& view_x = view_x_storage, &view_y = view_y_storage;
	int32_t at_y_storage{};
	int32_t at_x_storage{};
	int32_t& at_x = at_x_storage, &at_y = at_y_storage;
	for (uint32_t k = 0; k < 4; ++k) drawn[k] = 0;
	Map* map = &the_map();
	PointerVector* animations = &self->animations;
	for (uint32_t k = 0; animations->first && k < ui::count_of(animations); ++k) {
		Animation* a = ui::element<Animation>(animations, k);
		if (!a->info || (a->kind == Animation::death) != (deaths != 0)) continue;
		// Its tile by its x and y's words, as the original indexes it.
		const uint32_t index = (static_cast<uint32_t>(static_cast<int32_t>(map->width) >> 1) * static_cast<uint32_t>(a->tile_y) + (static_cast<uint16_t>(a->tile_x) >> 1)) & 0xffff;
		Tile* tile = civ3::the_map().tile(civ3::game_state, static_cast<int32_t>(index));
		a->decode_frame(0, -1);
		place(&view_x, &view_y, a->tile_x, a->tile_y, x_wrap, y_wrap);
		at_x = view_x;
		at_y = view_y;
		if (tile->is_volcano())
			tile->volcano_offset(&at_x, &at_y);
		draw_animation(a, drawn, at_x, at_y);
		if (a->kind != Animation::idle && a->unknown_184)
			a->draw_extra(&the_main_screen().turn_window, at_x, at_y, 1);
		civ3::set_rect(changed, civ3::get_rect(changed).united(civ3::get_rect(drawn)));
	}
}

civ3::TileEffect* civ3::Animator::remove_animation(TileEffect* effect, uint8_t from_animations) {
	Animator* self = this;
	TileEffect* e = effect;
	if (from_animations) {
		PointerVector* v = &self->animations;
		const auto size = [&] { return v->first ? ui::count_of(v) : 0; };
		for (uint32_t i = 0; v->first && i < size(); ++i) {
			if (ui::slots<Animation>(v)[i] != &e->animation) continue;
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
					ui::slots<Animation>(v)[j - 1] = ui::slots<Animation>(v)[j];
				} while (j + 1 < n);
			}
			v->last = (v->first + n - 1);
			break;
		}
	}
	TileEffect* at = tile_effects();
	while (at && at != effect) at = at->next;
	if (!at) return nullptr;
	TileEffect* next = e->next;
	if (next) next->prev = e->prev;
	if (TileEffect* prev = e->prev) prev->next = next;
	if (tile_effects() == effect) tile_effects() = next;
	civ3::the_unit_art().release_animation(&e->animation);
	std::destroy_at(e);
	civ3::crt::operator_delete(effect);
	return next;
}

void civ3::Animator::forget_unit(UnitBase* u) {
	Animator* self = this;
	const int32_t count = self->timer_count;
	int32_t i = 0;
	while (i < count && self->timers[i] != u) ++i;
	if (i >= count) return;
	u->unknown_24d = 0;
	u->animation.unknown_12c = 0;
	if (i < count - 1) {
		Unit** const at = &self->timers[i];
		std::memmove(raw_bytes(at), raw_bytes(&self->timers[static_cast<int32_t>(static_cast<uint32_t>(i) + 1)]), sizeof(Unit*) * static_cast<uint32_t>(count - (i + 1)));
	}
	// Out of the battle's units as remove_animation takes an animation out
	// of the animations: the later ones moved down, up to the slot past the
	// last, then the vector resized to one fewer, which only shrinks it (a
	// found unit is in [first, last)).
	PointerVector* v = &self->battle_units;
	const auto size = [&] { return v->first ? ui::count_of(v) : 0; };
	for (uint32_t j = 0; v->first && j < size(); ++j) {
		if (ui::slots<Unit>(v)[j] != u) continue;
		const int32_t n = static_cast<int32_t>(size());
		if (static_cast<int32_t>(j) < n - 1) {
			int32_t k = static_cast<int32_t>(j);
			do {
				++k;
				ui::slots<Unit>(v)[k - 1] = ui::slots<Unit>(v)[k];
			} while (k + 1 < n);
		}
		const uint32_t to = static_cast<uint32_t>(n - 1);
		if (v->first && to < size()) v->last = &v->first[static_cast<int32_t>(to)];
		break;
	}
	self->timer_count = self->timer_count - 1;
}

void civ3::Animator::draw_units(int32_t* changed, uint8_t x_wrap, uint8_t y_wrap) {
	Animator* self = this;
	// The frame's slots the callees write: the tile's chain's cursor and
	// the view's corner.

	int32_t cursor{};
	int32_t view_y_storage{};
	int32_t view_x_storage{};
	int32_t& view_x = view_x_storage, &view_y = view_y_storage;
	Map* map = &the_map();
	IdList* units = &the_unit_list();
	TileUnits* chains = &the_tile_units();
	const auto has = [&](Unit* u, uint32_t ability) {
		return static_cast<uint8_t>(u->has_ability(civ3::game_state, static_cast<int32_t>(ability))) != 0;
	};
	// An attack's animation (kinds 3 to 5) of a unit that is network_ready.
	const auto attacking = [](Unit* u) {
		const int32_t kind = u->animation.kind;
		return (kind == 3 || kind == 4 || kind == 5) && u->network_ready;
	};
	// The idle kind queued through a 4-byte setter folded with the tile
	// base's set_resource (which writes `this`+8), called on the
	// animation's summary at 4: its queued_kind.
	const auto queue_idle = [&](Unit* u) { u->animation.queued_kind = 1; };
	for (int32_t k = 0; k < self->timer_count; ++k) {
		Unit* u(self->timers[k]);
		if (u->x < 0 || u->x >= map->width || u->y < 0 || u->y >= map->height) continue;
		if (civ3::net::is_multiplayer() && has(u, biq::UnitType::army) && attacking(u)) {
			// The army's units on its tile, by the tile's chain.
			const int32_t x = u->x, y = u->y;
			int32_t id = -1;
			if (civ3::the_map().in_bounds(x, y)) {
				civ3::Tile* tile = civ3::map::tile_at(civ3::game_state, x, y);
				const uint32_t first = static_cast<uint32_t>(tile->get_unit());
				id = civ3::the_tile_units().get(static_cast<int32_t>(first), &cursor);
			}
			while (id != -1) {
				Unit* member(static_cast<Unit*>(units->object(id)));
				if (member && member->container == u->id) queue_idle(member);
				const int32_t at = cursor;
				if (chains->slots && at >= 0 && at <= chains->last) {
					TileUnitSlot* slot = &chains->slots[at];
					cursor = slot->next;
					id = slot->unit;
				} else {
					id = chains->no_unit;
					cursor = -1;
				}
			}
		}
		if (civ3::net::is_multiplayer() && attacking(u)) queue_idle(u);
		u->animation.decode_frame(0, -1);
		if (has(u, biq::UnitType::army)) {
			const int32_t top = u->army_top_defender;
			if (top != -1 && top >= 0 && top <= units->last) {
				if (Unit* defender{static_cast<Unit*>(units->object(top))}) defender->animation.decode_frame(0, -1);
				else u->army_top_defender = -1;
			}
		}
		place(&view_x, &view_y, u->x, u->y, x_wrap, y_wrap);
		const auto rect = civ3::ui::unit_frame_rect(u, view_x, view_y, 1);
		if (u->animation.unknown_184)
			civ3::ui::unit_draw(u, &the_main_screen().turn_window, view_x, view_y, 1);
		civ3::set_rect(changed, civ3::get_rect(changed).united(civ3::get_rect(rect)));
	}
}

void civ3::Animator::collect_units() {
	Animator* self = this;
	for (int32_t k = 0; k < self->timer_count; ++k) {
		Unit* u(self->timers[k]);
		u->unknown_24d = 0;
		if (u->animation.holds_art) u->animation.unknown_12c = 0;
	}
	IdList* units = &the_unit_list();
	if (civ3::net::is_multiplayer())
		for (int32_t id = 0; id <= units->last; ++id)
			if (Unit* u{static_cast<Unit*>(units->object(id))}) u->unknown_24d = 0;
	self->timer_count = 0;
	const auto add = [&](Unit* u) {
		self->timers[self->timer_count] = u;
		self->timer_count = self->timer_count + 1;
	};
	Map* map = &the_map();
	MainScreen* screen = &the_main_screen();
	Game* game = &the_game();
	for (int32_t y = screen->screen_tile_top; y <= screen->screen_tile_bottom; ++y) {
		for (int32_t x = screen->screen_tile_right - 1; x >= screen->screen_tile_left; --x) {
			const int32_t wx = civ3::the_map().wrap_x(x);
			const int32_t wy = civ3::the_map().wrap_y(y);
			if (wx < 0 || wx >= map->width || wy < 0 || wy >= map->height || ((wx ^ wy) & 1)) continue;
			Unit* u = screen->unit_at(wx, wy, nullptr);
			if (!u || u->spent) continue;
			if (!u->unknown_24f && !u->unknown_24e &&
			    !civ3::ui::unit_seen_by(u, civ3::the_main_screen().screen_player, wx, wy))
				continue;
			if (self->timer_count >= 0x3ff) continue;
			if (civ3::net::is_multiplayer() && u->unknown_250) continue;
			// The unit shown under a moving or fighting one, out of any
			// container, where the screen's player sees its tile or has its
			// owner's military map, or everything is shown.
			if (u->moving || u->unknown_24e) {
				Unit* under = screen->unit_at(wx, wy, u);
				if (under && under->container == -1) {
					const int32_t p = civ3::the_main_screen().screen_player;
					if (civ3::net::is_multiplayer()) game->debug_bits = game->debug_bits & ~ui::network_cleared;
					bool shown = (game->debug_bits & ui::reveal_all) == ui::reveal_all;
					if (!shown) {
						const int32_t ty = wy == -1 ? under->y : wy, tx = wx == -1 ? under->x : wx;
						shown = static_cast<uint8_t>(player(civ3::game_state, p)->sees_tile(civ3::game_state, tx, ty)) ||
						        (player(civ3::game_state, p)->contact[under->owner] &
						         Player::military_map);
					}
					if (shown) {
						add(under);
						under->unknown_24d = 1;
					}
				}
			}
			u->unknown_24d = 1;
			if (!u->unknown_24e) add(u);
		}
	}
	PointerVector* battle = &self->battle_units;
	for (uint32_t j = 0; battle->first && j < ui::count_of(battle); ++j) {
		Unit* b = ui::element<Unit>(battle, j);
		if (b->id >= 0) add(b);
	}
}

void civ3::Animator::queue_animations(PointerVector* v) {
	Animator* self = this;
	// The frame's slots: the inserted value, and the tile's three masks of
	// who sees it, which the tile_at calls' pushes keep apart.
	Map* map = &the_map();
	MainScreen* screen = &the_main_screen();
	v->last = v->first;
	// Whether the screen's player sees the tile now, the original's four
	// reads of it: by index for the first (and the second, for an
	// effect's tile), then by place.
	const auto seen = [&](int32_t x, int32_t y, bool two_by_index) {
		const uint32_t index = (static_cast<uint32_t>(static_cast<int32_t>(map->width) >> 1) * static_cast<uint32_t>(y) + (static_cast<uint16_t>(x) >> 1)) & 0xffff;
		const uint32_t bit = 1u << (player(civ3::game_state, static_cast<uint32_t>(civ3::the_main_screen().screen_player))->id & 0x1f);
		const uint32_t v0 = civ3::the_map().tile(civ3::game_state, static_cast<int32_t>(index))->visible[0];
		uint32_t v1, v2, recon;
		if (two_by_index) {
			v1 = civ3::the_map().tile(civ3::game_state, static_cast<int32_t>(index))->visible[1];
			v2 = civ3::map::tile_at(civ3::game_state, x, y)->visible[2];
			recon = civ3::map::tile_at(civ3::game_state, x, y)->visible_by_recon;
		} else {
			v1 = civ3::map::tile_at(civ3::game_state, x, y)->visible[1];
			v2 = civ3::map::tile_at(civ3::game_state, x, y)->visible[2];
			recon = civ3::map::tile_at(civ3::game_state, x, y)->visible_by_recon;
		}
		return ((recon | v2 | v1 | v0) & bit) != 0;
	};
	// The screen's columns from the right, a map's width on where they wrap
	// past its edge, and its rows down to the bottom, a map's height on.
	int32_t right = screen->screen_tile_right, bottom = screen->screen_tile_bottom;
	if (screen->screen_tile_right < screen->screen_tile_left) right += map->width;
	if (screen->screen_tile_bottom < screen->screen_tile_top) bottom += map->height;
	for (int32_t y = screen->screen_tile_top; y <= bottom; ++y) {
		for (int32_t x = right - 1; x >= screen->screen_tile_left; --x) {
			const int32_t wx = civ3::the_map().wrap_x(x);
			const int32_t wy = civ3::the_map().wrap_y(y);
			if (wx < 0 || wx >= map->width || wy < 0 || wy >= map->height || ((wx ^ wy) & 1)) continue;
			City* city = civ3::map::city_at(civ3::game_state, wx, wy);
			if (!city || !seen(wx, wy, false) || city->animation_id <= 0) continue;
			v->append(&city->animation);
		}
	}
	// The screen's corners wrapped onto the map, as the effects' places are.
	const auto wrapped = [](int32_t v, int32_t size, bool wraps) { return !wraps ? v : v < 0 ? v + size : v >= size ? v - size : v; };
	const bool wx = map->wrap_flags & Map::wraps_x, wy = map->wrap_flags & Map::wraps_y;
	const int32_t left_at = wrapped(screen->screen_tile_left, map->width, wx), right_at = wrapped(screen->screen_tile_right, map->width, wx);
	const int32_t top_at = wrapped(screen->screen_tile_top, map->height, wy), bottom_at = wrapped(screen->screen_tile_bottom, map->height, wy);
	// Within [from, to], or outside (to, from) where the view wraps.
	const auto within = [](int32_t v, int32_t from, int32_t to) { return from < to ? v >= from && v <= to : v >= from || v <= to; };
	for (TileEffect* at = tile_effects(); at;) {
		TileEffect* e = at;
		if (e->unknown_194 && static_cast<uint32_t>(e->unknown_194) < platform::timer::milliseconds()) {
			at = remove_animation(at, 0);
			continue;
		}
		if (e->animation.summary()->AnimationSummary::complete() &&
		    !e->unknown_194 && !e->random_start)
			e->unknown_194 = static_cast<int32_t>(platform::timer::milliseconds() + 500);
		const int32_t x = e->x, y = e->y;
		if (x >= 0 && x < map->width && y >= 0 && y < map->height && seen(x, y, true) && within(e->x, left_at, right_at) &&
		    within(e->y, top_at, bottom_at)) {
			v->append(&e->animation);
		}
		at = e->next;
	}
	PointerVector* effects = &self->battle_effects;
	for (uint32_t j = 0; effects->first && j < ui::count_of(effects); ++j)
		v->append(effects->first[static_cast<int32_t>(j)]);
}

// 0x004ee7c0: its vectors empty and its marker's animation made, by their
// constructors; then its counts and flags cleared.
civ3::Animator::Animator() {
	Animator* self = this;
	self->moving_count = 0;
	self->timer_count = 0;
	self->message_count = 0;
	self->battle_shown = 0;
	self->map_redraw = 0;
	self->sight_redraw = 0;
	self->keep_cursor = 0;
	self->present_all = 0;
	self->unknown_1910 = 0;
	self->animating = 0;
	self->shaking = 0;
	for (uint32_t k = 0; k < 4; ++k) self->dirty[k] = 0;
}

namespace civ3::ui {

Point16* map_list_erase(MapRedrawList* list, Point16* first, Point16* last) {
	Point16* end = list->last;
	Point16* to = first;
	// Each place moves as the dword the original copies, its x and y words together.
	for (Point16* from = last; from != end; from = (from + 1), to = (to + 1))
		std::memcpy(to, from, sizeof(uint32_t));
	for (Point16* at = to; at != end; at = (at + 1)) std::memset(at, 0xff, sizeof(uint32_t));
	list->last = to;
	return first;
}

// Whether `player` sees the unit at (x, y), its own place for -1: where the
// game shows everything (debug_bits' 8, which a network game first clears
// with 4), else where the tile is seen by the player (any of its visible
// masks or its reconnaissance), else where the player has the owner's
// military map. The tile is the map's of the diagonal index, asked anew for
// each mask, as the original's.
uint8_t unit_seen_by(Unit* u, int32_t player, int32_t x, int32_t y) {
	Game* game = &the_game();
	if (civ3::net::is_multiplayer()) game->debug_bits = game->debug_bits & ~0xcu;
	if ((game->debug_bits & 8) == 8) return 1;
	if (y == -1) y = u->y;
	if (x == -1) x = u->x;
	Map* map = &the_map();
	const auto tile = [&] {
		const uint32_t index = (static_cast<uint32_t>(map->width >> 1) * static_cast<uint32_t>(y) + ((static_cast<uint32_t>(x) & 0xffff) >> 1)) & 0xffff;
		return map->tile(civ3::game_state, static_cast<int32_t>(index));
	};
	uint32_t seen = tile()->visible[0];
	seen |= tile()->visible[1];
	seen |= tile()->visible[2];
	seen |= tile()->visible_by_recon;
	Player* viewer = civ3::player(civ3::game_state, player);
	const uint32_t id = static_cast<uint32_t>(viewer->id);
	if (seen & (1u << (id & 31))) return 1;
	const uint32_t contact = viewer->contact[u->owner];
	return (contact & Player::military_map) ? 1 : 0;
}

} // namespace civ3::ui

// Animator::add_moving(unit): the unit added to the units whose moves it
// animates, while it has room for them (0x200).
int32_t civ3::Animator::add_moving(Unit* u) {
	Animator* a = this;
	const int32_t n = a->moving_count;
	if (n >= 0x200) return n;
	a->moving[n] = u;
	a->moving_count = a->moving_count + 1;
	return a->moving_count;
}
