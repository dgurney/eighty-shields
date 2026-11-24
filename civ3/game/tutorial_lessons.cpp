// The tutorial's lessons of a selected unit (civ3/include/civ3/game/tutorial.h),
// its popup's slots, and its pointers at the city screen's parts.

#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/tutorial.h"
#include "civ3/game/unit.h"
#include "civ3/guest/override.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/popup.h"

CIV3_HAND_WRITTEN(tutorial_show_lesson);
CIV3_HAND_WRITTEN(tutorial_key_check);
CIV3_HAND_WRITTEN(tutorial_unit_lessons);
CIV3_HAND_WRITTEN(tutorial_city_site_lesson);
CIV3_HAND_WRITTEN(tutorial_irrigate_lesson);
CIV3_HAND_WRITTEN(tutorial_mine_lesson);
CIV3_HAND_WRITTEN(tutorial_road_lesson);
CIV3_HAND_WRITTEN(tutorial_luxury_lesson);
CIV3_HAND_WRITTEN(tutorial_one_city_lesson);
CIV3_HAND_WRITTEN(tutorial_draw_pointer);
CIV3_HAND_WRITTEN(tutorial_unit_type_needing);
CIV3_HAND_WRITTEN(tutorial_city_site_kind);
CIV3_HAND_WRITTEN(tutorial_strategic_resource_near);
CIV3_HAND_WRITTEN(tutorial_luxury_near);
CIV3_HAND_WRITTEN(tutorial_popup_close);
CIV3_HAND_WRITTEN(tutorial_popup_paint);
CIV3_HAND_WRITTEN(tutorial_popup_part_delete);
CIV3_HAND_WRITTEN(scenario_resolve);
CIV3_HAND_WRITTEN(popup_set_text_key);
CIV3_HAND_WRITTEN(popup_form_set_text);
CIV3_HAND_WRITTEN(popup_show);
CIV3_HAND_WRITTEN(popup_reset);
CIV3_HAND_WRITTEN(popup_draw_text);
CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(window_move);
CIV3_HAND_WRITTEN(window_refresh);
CIV3_HAND_WRITTEN(window_set_host);
CIV3_HAND_WRITTEN(window_show);
CIV3_HAND_WRITTEN(surface_copy_rects);
CIV3_HAND_WRITTEN(text_param_string);
CIV3_HAND_WRITTEN(game_city_site_value);
CIV3_HAND_WRITTEN(map_lake_within);
CIV3_HAND_WRITTEN(map_tile);
CIV3_HAND_WRITTEN(tile_has_city);
CIV3_HAND_WRITTEN(city_at);
CIV3_HAND_WRITTEN(find_nearest_city);
CIV3_HAND_WRITTEN(player_can_do_worker_job);
CIV3_HAND_WRITTEN(player_has_tech);
CIV3_HAND_WRITTEN(resource_is_luxury);
CIV3_HAND_WRITTEN(resource_is_tradable);
CIV3_HAND_WRITTEN(neighbor_offset);
CIV3_HAND_WRITTEN(opengl_init);
CIV3_HAND_WRITTEN(opengl_set_color);
CIV3_HAND_WRITTEN(opengl_set_line_width);
CIV3_HAND_WRITTEN(opengl_set_opacity);
CIV3_HAND_WRITTEN(opengl_draw_line);
CIV3_HAND_WRITTEN(tutorial_popup_delete);
CIV3_HAND_WRITTEN(game_popup_hide_head);

namespace civ3::tutorial {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

constexpr uint32_t none = 0xffffffff;

// The popup's flag that the lessons set as they show.
constexpr uint32_t lesson_flag = 0x4000;

// The worker jobs the lessons ask a player can do on the unit's tile.
constexpr uint32_t job_mine = 0, job_irrigate = 1, job_road = 3;

// The tutorial's popup and its window (the popup's 0x2138), which a lesson
// moves to where the popup wants to be.
constexpr uint32_t popup_window_at = 0x2208;

// A lesson's key (tutorial_keys).
uint32_t key(rc::Cpu& c, int32_t lesson) { return rc::rd32(c.mem, globals::tutorial_keys + 4 * u32(lesson)); }

// The tutorial's text file resolved in the scenario's folders.
uint32_t script(rc::Cpu& c, uint32_t depth) {
	return method_at(c, depth, civ3_scenario_resolve, globals::scenario, {rc::rd32(c.mem, globals::tutorial_file), 1});
}

// A lesson as the lessons inline it where the tutorial runs: its text set
// by the popup's text slot (0x170), the lesson's flag (where `flag`) and
// the popup shown.
void show(rc::Cpu& c, uint32_t depth, Tutorial self, int32_t lesson, bool flag) {
	if (!self.on()) return;
	const uint32_t popup = self.addr + Tutorial::popup_at;
	const uint32_t path = script(c, depth);
	virtual_at(c, depth, popup, Popup::text_slot, {path, key(c, lesson), none, 0, 0, 0});
	if (flag) Popup(c, popup).flags() |= lesson_flag;
	method_at(c, depth, civ3_popup_show, popup, {0, 0});
}

// A unit's tile's index on the map, as the original inlines it.
uint32_t index_of(rc::Cpu& c, Unit u) {
	return (u32(the_map(c).width() >> 1) * u32(u.y()) + ((u32(u.x()) & 0xffff) >> 1)) & 0xffff;
}

// The unit's tile.
uint32_t tile_of(rc::Cpu& c, uint32_t depth, Unit u) { return method_at(c, depth, civ3_map_tile, globals::map, {index_of(c, u)}); }

// The city nearest the unit of its owner on its landmass (find_nearest_city),
// or 0. The original pushes only the first four of its seven arguments: the
// last three are the landmass's, which the tile's slot 0xb8 leaves pushed.
// Here all seven are passed, which puts the same values in the same slots.
uint32_t nearest_city(rc::Cpu& c, uint32_t depth, Unit u) {
	const uint32_t tile = tile_of(c, depth, u);
	const auto landmass = static_cast<int16_t>(virtual_at(c, depth, tile, Tile::get_landmass_slot, {none, none, 0}));
	return call_at(c, depth, civ3_find_nearest_city,
	               {u32(u.x()), u32(u.y()), u32(u.owner()), u32(int32_t{landmass}), none, none, 0});
}

// Whether the unit's owner can do the job on its tile.
bool can_do(rc::Cpu& c, uint32_t depth, Unit u, uint32_t job) {
	return static_cast<uint8_t>(method_at(c, depth, civ3_player_can_do_worker_job, civ3::player(c, u32(u.owner())).addr,
	                                      {job, u32(u.x()), u32(u.y()), 0})) != 0;
}

// A text parameter set (text_param_string) to `text`.
void param(rc::Cpu& c, uint32_t depth, uint32_t index, uint32_t text) {
	call_at(c, depth, civ3_text_param_string, {index, text, none, none});
}

// Of the tutorial's texts, the one of a lake within the unit's reach or not
// (its 2788 and 2784).
uint32_t lake_text(rc::Cpu& c, uint32_t depth, Tutorial self, Unit u) {
	const bool lake = static_cast<uint8_t>(method_at(c, depth, civ3_map_lake_within, globals::map, {u32(u.x()), u32(u.y()), 9})) != 0;
	return self.texts()[lake ? 1 : 0];
}

// The GOOD record of a resource.
uint32_t good(rc::Cpu& c, int32_t r) { return rc::rd32(c.mem, globals::scenario_goods) + 0x5c * u32(r); }

// The first resource of the unit's eight neighbours and its tile, in
// neighbour order, that is a luxury or not (by `luxury`), tradable and of a
// tech its owner knows; the neighbours' offsets written to the unit's
// argument slot (its x) and below the original's frame, as their addresses
// are passed on.
int32_t resource_near(rc::Cpu& c, Unit u, bool luxury) {
	constexpr uint32_t depth = 0x18;
	const uint32_t dx_at = c.esp + 4, dy_at = c.esp - 4;
	const Map map = the_map(c);
	const auto wrap = [&](int32_t v, int32_t size, uint32_t flag) {
		if (!(map.wrap_flags() & flag)) return v;
		return v < 0 ? size + v : v >= size ? v - size : v;
	};
	for (int32_t k = 0; k < 9; ++k) {
		call_at(c, depth, civ3_neighbor_offset, {u32(k), dx_at, dy_at});
		const int32_t x = wrap(u.x() + static_cast<int32_t>(rc::rd32(c.mem, dx_at)), map.width(), Map::wraps_x);
		const int32_t y = wrap(u.y() + static_cast<int32_t>(rc::rd32(c.mem, dy_at)), map.height(), Map::wraps_y);
		if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) continue;
		const uint32_t index = (u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xffff) >> 1)) & 0xffff;
		const uint32_t tile = method_at(c, depth, civ3_map_tile, globals::map, {index});
		const auto r = static_cast<int32_t>(virtual_at(c, depth, tile, Tile::get_resource_slot));
		if (r == -1) continue;
		if ((static_cast<uint8_t>(method_at(c, depth, civ3_resource_is_luxury, good(c, r))) != 0) != luxury) continue;
		if (!static_cast<uint8_t>(method_at(c, depth, civ3_resource_is_tradable, good(c, r)))) continue;
		const uint32_t tech = rc::rd32(c.mem, good(c, r) + 0x4c);
		if (static_cast<uint8_t>(method_at(c, depth, civ3_player_has_tech, civ3::player(c, u32(u.owner())).addr, {tech})))
			return r;
	}
	return -1;
}

// The pointers of the city screen's lessons that show, each from the middle of the popup's bottom edge to its part of the city screen
// (the production button's middle, the shields' stock's corner a little to
// the right, the citizens' top middle), each in a box of the frame's: the
// code at 0x005b1ba0, which tutorial_popup_paint jumps to.
void draw_pointers(rc::Cpu& c, Tutorial self) {
	constexpr uint32_t depth = 0x1c;
	const uint32_t box = c.esp - 0x10;
	const Window popup(c, self.addr + Tutorial::popup_at);
	const CityForm form(c, globals::city_form);
	const auto put = [&](int32_t left, int32_t top, int32_t right, int32_t bottom) {
		rc::wr32(c.mem, box, u32(left));
		rc::wr32(c.mem, box + 4, u32(top));
		rc::wr32(c.mem, box + 8, u32(right));
		rc::wr32(c.mem, box + 0xc, u32(bottom));
	};
	const auto middle = [&] { return (popup.right() - popup.left()) / 2 + popup.left(); };
	if (self.showing()[0]) {
		const civ3::Array<civ3::Field<int32_t>, 4> b = form.production_box();
		const int32_t x1 = middle(), y1 = popup.bottom();
		const int32_t x2 = (b[2] - b[0]) / 2 + b[0], y2 = (b[3] - b[1]) / 2 + b[1];
		put(x1 - 5, y1, x2, form.unknown_687c()[1]);
		direct_at<draw_pointer>(c, depth + 4, self, x1, y1, x2, y2, form.addr, box);
	}
	if (self.showing()[1]) {
		const civ3::Array<civ3::Field<int32_t>, 4> b = form.shields_stock_box();
		const int32_t x1 = middle() + 0xf, y1 = popup.bottom();
		put(x1 - 5, y1, b[0], form.unknown_687c()[1]);
		direct_at<draw_pointer>(c, depth, self, x1, y1, b[0], b[1], form.addr, box);
	}
	if (self.showing()[2]) {
		const civ3::Array<civ3::Field<int32_t>, 4> b = form.citizens_box();
		const int32_t x1 = middle(), y1 = popup.bottom();
		const int32_t x2 = (b[2] - b[0]) / 2 + b[0], y2 = b[1];
		put(x1 - 5, y1, x2, y2);
		direct_at<draw_pointer>(c, depth, self, x1, y1, x2, y2, form.addr, box);
	}
}

} // namespace

// (0x005b0cf0) A lesson where the tutorial runs: its text by `lesson_key`,
// the popup's window moved to where the popup wants to be where `flags`'
// bit 0 says, the flags joined to the popup's, and the popup shown.
void show_lesson(rc::Cpu& c, Tutorial self, uint32_t lesson_key, uint32_t flags) {
	constexpr uint32_t depth = 0xc;
	if (!self.on()) return;
	const uint32_t popup = self.addr + Tutorial::popup_at;
	virtual_at(c, depth, popup, Popup::text_slot, {script(c, depth), lesson_key, none, 0, 0, 0});
	const Popup p(c, popup);
	if (flags & 1) method_at(c, depth, civ3_window_move, self.addr + popup_window_at, {u32(p.want_x()), u32(p.want_y())});
	p.flags() |= flags;
	method_at(c, depth, civ3_popup_show, popup, {0, 0});
}

// (0x005b0d80) The lesson's popup taken down where it shows, as a key
// pressed on the main screen asks.
void key_check(rc::Cpu& c, Tutorial self) {
	const uint32_t popup = self.addr + Tutorial::popup_at;
	if (method_at(c, 4, civ3_window_shown, popup)) method_at(c, 0, civ3_popup_reset, popup);
}

// (0x005b0da0) Where the tutorial runs, the lesson of the selected unit, any
// lesson's popup taken down first: a settler's first message, then its city
// site's; a worker's first move, then its jobs' (irrigation, mines, roads),
// a strategic resource near it with the unit type that needs it, a strategic
// luxury near it, and connecting cities once its owner has two; another
// unit's of the first military unit, if it can attack, then one city's.
void unit_lessons(rc::Cpu& c, Tutorial self) {
	constexpr uint32_t depth = 0xc;
	if (!self.on()) return;
	const uint32_t popup = globals::tutorial + Tutorial::popup_at;
	if (method_at(c, depth, civ3_window_shown, popup)) method_at(c, depth, civ3_popup_reset, popup);
	const Unit u(c, rc::rd32(c.mem, globals::current_unit));
	if (!u) return;
	const uint32_t own_popup = self.addr + Tutorial::popup_at;
	// The first lessons' own showing: their text by popup_set_text_key (or
	// for the first military unit popup_form_set_text), the lesson's flag
	// and the popup shown.
	const auto first = [&](int32_t lesson) {
		if (self.on()) {
			const uint32_t path = script(c, depth);
			if (lesson == Tutorial::first_military_unit)
				method_at(c, depth, civ3_popup_form_set_text, own_popup, {path, key(c, lesson), none, 0, 0, 0});
			else
				method_at(c, depth, civ3_popup_set_text_key, own_popup, {path, key(c, lesson), none, 0, 0});
			Popup(c, own_popup).flags() |= lesson_flag;
			method_at(c, depth, civ3_popup_show, own_popup, {0, 0});
		}
		self.given()[lesson] += 1;
	};
	const int32_t type = u.type();
	if (type == 0) {
		if (!self.given()[Tutorial::first_message]) return first(Tutorial::first_message);
		direct_at<city_site_lesson>(c, depth, self, u);
		return;
	}
	if (type != 1) {
		const biq::UnitType t(c, rc::rd32(c.mem, globals::scenario_unit_types) + 0x138 * u32(type));
		if (t.attack() && !self.given()[Tutorial::first_military_unit])
			return first(Tutorial::first_military_unit);
		direct_at<one_city_lesson>(c, depth, self, u);
		return;
	}
	if (!self.given()[Tutorial::first_move]) return first(Tutorial::first_move);
	if (direct_at<irrigate_lesson>(c, depth, self, u)) return;
	if (direct_at<mine_lesson>(c, depth, self, u)) return;
	if (direct_at<road_lesson>(c, depth, self, u)) return;
	if (!self.given()[Tutorial::strategic_resource]) {
		const int32_t r = direct_at<strategic_resource_near>(c, depth, self, u);
		if (r != -1) {
			param(c, depth, 0, good(c, r) + 4);
			const int32_t needing = direct_at<unit_type_needing>(c, depth, self, r);
			if (needing != -1) {
				param(c, depth, 1, rc::rd32(c.mem, globals::scenario_unit_types) + 0x138 * u32(needing) + 8);
				direct_at<show_lesson>(c, depth, self, key(c, Tutorial::strategic_resource), lesson_flag);
				self.given()[Tutorial::strategic_resource] += 1;
				return;
			}
		}
	}
	if (direct_at<luxury_lesson>(c, depth, self, u)) return;
	if (self.given()[Tutorial::connect_cities]) return;
	if (civ3::player(c, u32(u.owner())).city_count() < 2) return;
	direct_at<show_lesson>(c, depth, self, key(c, Tutorial::connect_cities), lesson_flag);
	self.given()[Tutorial::connect_cities] += 1;
}

// (0x005b1050) Of a settler, while fewer than two of the good city site's
// lessons were given: the one its tile's site value (game_city_site_value)
// calls for (city_site_kind), the fresh water's with whether a lake is near;
// whether one was. The kind writes its other answer over the unit's
// argument slot, as the original passes it.
bool city_site_lesson(rc::Cpu& c, Tutorial self, Unit u) {
	constexpr uint32_t depth = 0x38;
	const uint32_t site = c.esp - 0x2c, other_at = c.esp + 4;
	for (uint32_t k = 0; k < 11; ++k) rc::wr32(c.mem, site + 4 * k, 0);
	int32_t given = 0;
	for (int32_t k = Tutorial::good_city_site; k < Tutorial::good_city_site + 5; ++k) given += self.given()[k];
	if (given >= 2) return false;
	method_at(c, depth, civ3_game_city_site_value, globals::game, {u32(u.x()), u32(u.y()), u32(u.owner()), 0, site});
	const int32_t lesson = direct_at<city_site_kind>(c, depth, self, gaddr<int32_t>(site), gaddr<int32_t>(other_at));
	if (lesson >= 22) return false;
	if (lesson == Tutorial::good_city_site + 3) param(c, depth, 0, lake_text(c, depth, self, u));
	show(c, depth, self, lesson, true);
	return true;
}

// (0x005b1170) Of a worker whose owner can irrigate its tile, the first
// time: with the nearest city's name and whether a lake is near. The unit's
// x is written over its argument slot, as the original keeps it there.
bool irrigate_lesson(rc::Cpu& c, Tutorial self, Unit u) {
	constexpr uint32_t depth = 0xc;
	if (self.given()[Tutorial::irrigate]) return false;
	if (!can_do(c, depth, u, job_irrigate)) return false;
	rc::wr32(c.mem, c.esp + 4, u32(u.x()));
	const uint32_t city = nearest_city(c, depth + 4, u);
	if (!city) return false;
	param(c, depth, 0, City(c, city).name().addr);
	param(c, depth, 1, lake_text(c, depth, self, u));
	show(c, depth, self, Tutorial::irrigate, true);
	self.given()[Tutorial::irrigate] += 1;
	return true;
}

// (0x005b12d0) Of a worker whose owner can mine its tile of mountains or
// hills, the first time: with the terrain's text (its 2790 and 278c) and
// the nearest city's name.
bool mine_lesson(rc::Cpu& c, Tutorial self, Unit u) {
	constexpr uint32_t depth = 0xc;
	if (self.given()[Tutorial::mine]) return false;
	if (!can_do(c, depth, u, job_mine)) return false;
	const auto terrain = [&] { return static_cast<int32_t>(virtual_at(c, depth, tile_of(c, depth, u), Tile::terrain_type_slot)); };
	uint32_t text;
	if (terrain() == Tile::mountains) text = self.texts()[3];
	else if (terrain() == Tile::hills) text = self.texts()[2];
	else return false;
	param(c, depth, 0, text);
	const uint32_t city = nearest_city(c, depth + 4, u);
	if (!city) return false;
	param(c, depth, 1, City(c, city).name().addr);
	show(c, depth, self, Tutorial::mine, true);
	self.given()[Tutorial::mine] += 1;
	return true;
}

// (0x005b1480) Of a worker off a city whose owner can build a road on its
// tile, the first time: with the nearest city's name.
bool road_lesson(rc::Cpu& c, Tutorial self, Unit u) {
	constexpr uint32_t depth = 0xc;
	if (call_at(c, depth, civ3_city_at, {u32(u.x()), u32(u.y())})) return false;
	if (self.given()[Tutorial::road]) return false;
	if (!can_do(c, depth, u, job_road)) return false;
	if (static_cast<uint8_t>(method_at(c, depth, civ3_tile_has_city, tile_of(c, depth, u)))) return false;
	const uint32_t city = nearest_city(c, depth + 4, u);
	if (!city) return false;
	param(c, depth, 0, City(c, city).name().addr);
	show(c, depth, self, Tutorial::road, true);
	self.given()[Tutorial::road] += 1;
	return true;
}

// (0x005b15f0) Of a worker near a strategic luxury (luxury_near), the first
// time: with its name and the nearest city's.
bool luxury_lesson(rc::Cpu& c, Tutorial self, Unit u) {
	constexpr uint32_t depth = 0xc;
	if (self.given()[Tutorial::strategic_luxury]) return false;
	const int32_t r = direct_at<luxury_near>(c, depth, self, u);
	if (r == -1) return false;
	param(c, depth + 4, 0, good(c, r) + 4);
	const uint32_t city = nearest_city(c, depth + 4, u);
	if (!city) return false;
	param(c, depth, 1, City(c, city).name().addr);
	show(c, depth, self, Tutorial::strategic_luxury, true);
	self.given()[Tutorial::strategic_luxury] += 1;
	return true;
}

// (0x005b1710) Of a unit whose owner has one city, of more than three
// citizens, the first time: with the city's name; the only lesson that
// leaves the popup's flags.
bool one_city_lesson(rc::Cpu& c, Tutorial self, Unit u) {
	constexpr uint32_t depth = 0xc;
	if (self.given()[Tutorial::one_city]) return false;
	if (civ3::player(c, u32(u.owner())).city_count() != 1) return false;
	const uint32_t city = nearest_city(c, depth + 4, u);
	if (!city) return false;
	const IdList citizens = City(c, city).citizens();
	if (citizens.last() - citizens.free_count() + 1 <= 3) return false;
	param(c, depth, 0, City(c, city).name().addr);
	show(c, depth, self, Tutorial::one_city, false);
	self.given()[Tutorial::one_city] += 1;
	return true;
}

// (0x005b1ac0) After the city screen's lessons, a red line 4 pixels wide
// from (x1, y1) to (x2, y2) on `window`'s surface, the screen's surface put
// back over `box` first and the window made the host while it draws; the
// main screen the host after.
void draw_pointer(rc::Cpu& c, Tutorial self, int32_t x1, int32_t y1, int32_t x2, int32_t y2, uint32_t window, uint32_t box) {
	constexpr uint32_t depth = 4;
	if (!self.city_lessons_given()) return;
	const uint32_t screen = globals::main_screen + Form::surface_at;
	if (box) method_at(c, depth, civ3_surface_copy_rects, screen, {window ? window + Form::surface_at : 0, box, box});
	if (!window) return;
	const uint32_t lines = globals::opengl_renderer;
	call_at(c, depth, civ3_window_set_host, {window});
	call_at(c, depth + 4, civ3_window_show, {window});
	method_at(c, depth, civ3_opengl_init, lines, {window + Form::surface_at});
	method_at(c, depth, civ3_opengl_set_line_width, lines, {4});
	// Red, RGB555's: the original asks jgl's IsRGB565 (slot 0xb4), which
	// answers 0 (jgl/include/jgl/surface.h, SurfaceFormat).
	method_at(c, depth, civ3_opengl_set_color, lines, {0x80007c00u});
	method_at(c, depth, civ3_opengl_set_opacity, lines, {0xff});
	method_at(c, depth, civ3_opengl_draw_line, lines, {u32(x1), u32(y1), u32(x2), u32(y2)});
	call_at(c, depth, civ3_window_set_host, {globals::main_screen});
	call_at(c, depth + 4, civ3_window_show, {globals::main_screen});
}

// (0x005b1d10) The first unit type that needs `resource` among its three,
// or -1; its tutorial is unread.
int32_t unit_type_needing(rc::Cpu& c, Tutorial, int32_t resource) {
	const uint32_t types = rc::rd32(c.mem, globals::scenario_unit_types);
	const auto count = static_cast<int32_t>(rc::rd32(c.mem, globals::scenario_unit_type_count));
	for (int32_t t = 0; t < count; ++t) {
		const biq::UnitType type(c, types + 0x138 * u32(t));
		for (uint32_t k = 0; k < 3; ++k)
			if (type.required_resources()[k] == resource) return t;
	}
	return -1;
}

// (0x005b1d60) Of a site's value's counts (game_city_site_value's record),
// the lesson of the good city site that the largest of its first five calls
// for, or 22 for none: none where they make fewer than 3; where its next
// three make less than its last two and more than one lesson was given,
// none, and its fresh water's for `other`; else `other` the largest of its next
// three, and the lesson by the largest of the five (or the next three's
// first above 3): the resources', the food's, the commerce's, the fresh
// water's, the coast's, or for a first count of the three the resources'
// where it is set.
int32_t city_site_kind(rc::Cpu& c, Tutorial self, gaddr<int32_t> site, gaddr<int32_t> other) {
	const auto at = [&](uint32_t k) { return static_cast<int32_t>(rc::rd32(c.mem, site.addr + 4 * k)); };
	int32_t best = 0, sum = at(0);
	for (uint32_t k = 1; k < 5; ++k) {
		if (at(u32(best)) < at(k)) best = static_cast<int32_t>(k);
		sum += at(k);
	}
	constexpr int32_t no_lesson = 22;
	if (sum == 0 || sum < 3) return no_lesson;
	if (at(5) > 3) best = 5;
	if (at(8) + at(7) + at(6) < at(10) + at(9)) {
		int32_t given = 0;
		for (uint32_t k = 0; k < 22; ++k) given += self.given()[k];
		if (given > 1) {
			rc::wr32(c.mem, other.addr, 4);
			return no_lesson;
		}
	}
	int32_t most = 0;
	for (uint32_t k = 0; k < 3; ++k)
		if (at(5 + u32(most)) < at(5 + k)) most = static_cast<int32_t>(k);
	rc::wr32(c.mem, other.addr, u32(most));
	switch (best) {
	case 0: return 2;
	case 2: return 3;
	case 3: return 4;
	case 4: return 5;
	case 1:
	case 5: return at(5) ? 1 : no_lesson;
	default: return no_lesson;
	}
}

// (0x005b1e90, 0x005b1fd0) A strategic resource or luxury near the unit.
int32_t strategic_resource_near(rc::Cpu& c, Tutorial, Unit u) { return resource_near(c, u, false); }
int32_t luxury_near(rc::Cpu& c, Tutorial, Unit u) { return resource_near(c, u, true); }

// (0x005b2110, the popup's slot 0x1a4) The city screen refreshed where it
// shows while the popup does, then the game popup's own (game_popup_hide_head).
void popup_close(rc::Cpu& c, uint32_t popup) {
	if (method_at(c, 4, civ3_window_shown, popup) && method_at(c, 4, civ3_window_shown, globals::city_form))
		method_at(c, 4, civ3_window_refresh, globals::city_form);
	method_at(c, 0, civ3_game_popup_hide_head, popup);
}

// (0x005b2140, the popup's slot 0x58) Its text drawn, then the lessons'
// pointers.
void popup_paint(rc::Cpu& c, uint32_t popup) {
	method_at(c, 0, civ3_popup_draw_text, popup);
	draw_pointers(c, the_tutorial(c));
}

// (0x005b2150, the popup's part's slot 0xc) The popup's deletion, of the
// popup the part (at its 0x274) belongs to.
uint32_t popup_part_delete(rc::Cpu& c, uint32_t part, uint32_t flags) {
	return method_at(c, 0, civ3_tutorial_popup_delete, part - Form::surface_at, {flags});
}

} // namespace civ3::tutorial

CIV3_ADAPTER(tutorial_show_lesson, civ3::tutorial::show_lesson);
CIV3_ADAPTER(tutorial_key_check, civ3::tutorial::key_check);
CIV3_ADAPTER(tutorial_unit_lessons, civ3::tutorial::unit_lessons);
CIV3_ADAPTER(tutorial_city_site_lesson, civ3::tutorial::city_site_lesson);
CIV3_ADAPTER(tutorial_irrigate_lesson, civ3::tutorial::irrigate_lesson);
CIV3_ADAPTER(tutorial_mine_lesson, civ3::tutorial::mine_lesson);
CIV3_ADAPTER(tutorial_road_lesson, civ3::tutorial::road_lesson);
CIV3_ADAPTER(tutorial_luxury_lesson, civ3::tutorial::luxury_lesson);
CIV3_ADAPTER(tutorial_one_city_lesson, civ3::tutorial::one_city_lesson);
CIV3_ADAPTER(tutorial_draw_pointer, civ3::tutorial::draw_pointer);
CIV3_ADAPTER(tutorial_unit_type_needing, civ3::tutorial::unit_type_needing);
CIV3_ADAPTER(tutorial_city_site_kind, civ3::tutorial::city_site_kind);
CIV3_ADAPTER(tutorial_strategic_resource_near, civ3::tutorial::strategic_resource_near);
CIV3_ADAPTER(tutorial_luxury_near, civ3::tutorial::luxury_near);
CIV3_ADAPTER(tutorial_popup_close, civ3::tutorial::popup_close);
CIV3_ADAPTER(tutorial_popup_paint, civ3::tutorial::popup_paint);
CIV3_ADAPTER(tutorial_popup_part_delete, civ3::tutorial::popup_part_delete);
