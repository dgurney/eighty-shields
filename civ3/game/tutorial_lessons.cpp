// The tutorial's lessons of a selected unit (civ3/include/civ3/game/tutorial.h),
// its popup's slots, and its pointers at the city screen's parts.

#include "civ3/game/image_strings.h"
#include "civ3/engine/native/startup.h"
#include "civ3/ui/main_screen.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/engine/native/surface_drawing.h"
#include "civ3/engine/native/lines.h"
#include "civ3/engine/native/window_host.h"
#include "civ3/engine/native/window_manager.h"
#include "civ3/ui/native/game_popup_slots.h"
#include "civ3/game/scenario.h"
#include "civ3/game/ai.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/map_queries.h"
#include "civ3/game/paths.h"
#include "civ3/game/tile.h"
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
#include "civ3/ui/native/screen_statics.h"
#include "civ3/ui/regions.h"

CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(window_move);
CIV3_HAND_WRITTEN(window_set_host);
CIV3_HAND_WRITTEN(window_show);
CIV3_HAND_WRITTEN(surface_copy_rects);
CIV3_HAND_WRITTEN(text_param_string);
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
uint32_t key(rc::Cpu& c, int32_t lesson) {
	return image_strings::tutorial_keys(c)[u32(lesson)].get();
}

// The tutorial's text file resolved in the scenario's folders.
uint32_t script(rc::Cpu& c, uint32_t depth) {
	return civ3::direct_at<civ3::paths::scenario_resolve>(c, depth, the_scenario(c),
		::civ3::image_strings::tutorial_file(c).get(), true).addr;
}

// A lesson as the lessons inline it where the tutorial runs: its text set
// by the popup's text slot (0x170), the lesson's flag (where `flag`) and
// the popup shown.
void show(rc::Cpu& c, uint32_t depth, Tutorial self, int32_t lesson, bool flag) {
	if (!self.on()) return;
	const uint32_t popup = self.lesson_popup().addr;
	const uint32_t path = script(c, depth);
	const uint32_t lesson_key = key(c, lesson);
	Popup(c, popup).set_script_text_at(c, depth, path, lesson_key, -1, 0, 0, 0);
	if (flag) Popup(c, popup).flags() |= lesson_flag;
	civ3::direct_at<civ3::ui::popup_show>(c, depth, civ3::Popup(c, popup), 0, 0);
}

// A unit's tile's index on the map, as the original inlines it.
uint32_t index_of(rc::Cpu& c, Unit u) {
	return (u32(the_map(c).width() >> 1) * u32(u.y()) + ((u32(u.x()) & 0xffff) >> 1)) & 0xffff;
}

// The unit's tile.
uint32_t tile_of(rc::Cpu& c, uint32_t depth, Unit u) { return civ3::direct_at<civ3::map::tile>(c, depth,
	the_map(c), static_cast<int32_t>(index_of(c, u))).addr; }

// The city nearest the unit of its owner on its landmass (find_nearest_city),
// or 0. The original pushes only the first four of its seven arguments: the
// last three are the landmass's, which the tile's slot 0xb8 leaves pushed.
// Here all seven are passed, which puts the same values in the same slots.
uint32_t nearest_city(rc::Cpu& c, uint32_t depth, Unit u) {
	const uint32_t tile = tile_of(c, depth, u);
	const int16_t landmass = Tile(c, tile).landmass_before_city_search_at(c, depth, -1, -1, 0);
	return civ3::direct_at<civ3::map::nearest_city>(c, depth, u.x(), u.y(), u.owner(), int32_t{landmass},
		static_cast<int32_t>(none), static_cast<int32_t>(none), civ3::City(c, 0)).addr;
}

// Whether the unit's owner can do the job on its tile.
bool can_do(rc::Cpu& c, uint32_t depth, Unit u, uint32_t job) {
	return static_cast<uint8_t>(civ3::direct_at<civ3::players::can_do_worker_job>(c, depth,
		civ3::Player(c, civ3::player(c, u32(u.owner())).addr), static_cast<int32_t>(job), u.x(), u.y(), false)) != 0;
}

// A text parameter set (text_param_string) to `text`.
void param(rc::Cpu& c, uint32_t depth, uint32_t index, uint32_t text) {
	civ3::direct_at<civ3::engine::text_param_string>(c, depth, index, text, static_cast<int32_t>(none),
		static_cast<int32_t>(none));
}

// Of the tutorial's texts, the one of a lake within the unit's reach or not
// (its 2788 and 2784).
uint32_t lake_text(rc::Cpu& c, uint32_t depth, Tutorial self, Unit u) {
	const bool lake = static_cast<uint8_t>(civ3::direct_at<civ3::map::lake_within>(c, depth,
		the_map(c), u.x(), u.y(), 9)) != 0;
	return self.texts()[lake ? 1 : 0];
}

// The GOOD record of a resource.
biq::Resource good(rc::Cpu& c, int32_t r) { return the_scenario(c).resources()[u32(r)]; }

// The first resource of the unit's eight neighbours and its tile, in
// neighbour order, that is a luxury or not (by `luxury`), tradable and of a
// tech its owner knows; the neighbours' offsets written to the unit's
// argument slot (its x) and below the original's frame, as their addresses
// are passed on.
int32_t resource_near(rc::Cpu& c, Unit u, bool luxury) {
	constexpr uint32_t depth = 0x18;
	const Frame frame(c);
	const Local<int32_t> dx = frame.arg<int32_t>(0), dy = frame.local<int32_t>(4);
	const Map map = the_map(c);
	const auto wrap = [&](int32_t v, int32_t size, uint32_t flag) {
		if (!(map.wrap_flags() & flag)) return v;
		return v < 0 ? size + v : v >= size ? v - size : v;
	};
	for (int32_t k = 0; k < 9; ++k) {
		civ3::direct_at<civ3::map::neighbor_offset>(c, depth, k, dx.ptr(), dy.ptr());
		const int32_t x = wrap(u.x() + dx.get(), map.width(), Map::wraps_x);
		const int32_t y = wrap(u.y() + dy.get(), map.height(), Map::wraps_y);
		if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) continue;
		const uint32_t index = (u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xffff) >> 1)) & 0xffff;
		const uint32_t tile = civ3::direct_at<civ3::map::tile>(c, depth, the_map(c),
			static_cast<int32_t>(index)).addr;
		const auto r = static_cast<int32_t>(::civ3::Tile(c, tile).get_resource_at(c, depth));
		if (r == -1) continue;
		if ((static_cast<uint8_t>(civ3::direct_at<civ3::biq::resource::is_luxury>(c, depth,
			good(c, r))) != 0) != luxury) continue;
		if (!civ3::direct_at<civ3::biq::resource::is_tradable>(c, depth,
			good(c, r))) continue;
		const int32_t tech = good(c, r).required_tech();
		if (civ3::direct_at<civ3::players::has_tech>(c, depth,
			civ3::Player(c, civ3::player(c, u32(u.owner())).addr), tech))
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
	const UiRect box = Frame(c).local<UiRect>(0x10);
	const Window popup(c, self.lesson_popup().addr);
	const CityForm form = civ3::the_city_form(c);
	const auto put = [&](int32_t left, int32_t top, int32_t right, int32_t bottom) {
		box.left() = left;
		box.top() = top;
		box.right() = right;
		box.bottom() = bottom;
	};
	const auto middle = [&] { return (popup.right() - popup.left()) / 2 + popup.left(); };
	if (self.showing()[0]) {
		const civ3::Array<civ3::Field<int32_t>, 4> b = form.production_box();
		const int32_t x1 = middle(), y1 = popup.bottom();
		const int32_t x2 = (b[2] - b[0]) / 2 + b[0], y2 = (b[3] - b[1]) / 2 + b[1];
		put(x1 - 5, y1, x2, form.unknown_687c()[1]);
		direct_at<draw_pointer>(c, depth + 4, self, x1, y1, x2, y2, form.addr, box.addr);
	}
	if (self.showing()[1]) {
		const civ3::Array<civ3::Field<int32_t>, 4> b = form.shields_stock_box();
		const int32_t x1 = middle() + 0xf, y1 = popup.bottom();
		put(x1 - 5, y1, b[0], form.unknown_687c()[1]);
		direct_at<draw_pointer>(c, depth, self, x1, y1, b[0], b[1], form.addr, box.addr);
	}
	if (self.showing()[2]) {
		const civ3::Array<civ3::Field<int32_t>, 4> b = form.citizens_box();
		const int32_t x1 = middle(), y1 = popup.bottom();
		const int32_t x2 = (b[2] - b[0]) / 2 + b[0], y2 = b[1];
		put(x1 - 5, y1, x2, y2);
		direct_at<draw_pointer>(c, depth, self, x1, y1, x2, y2, form.addr, box.addr);
	}
}

} // namespace

// (0x005b0cf0) A lesson where the tutorial runs: its text by `lesson_key`,
// the popup's window moved to where the popup wants to be where `flags`'
// bit 0 says, the flags joined to the popup's, and the popup shown.
void show_lesson(rc::Cpu& c, Tutorial self, uint32_t lesson_key, uint32_t flags) {
	constexpr uint32_t depth = 0xc;
	if (!self.on()) return;
	const uint32_t popup = self.lesson_popup().addr;
	const Popup p(c, popup);
	(void)p.set_script_text_at(c, depth, script(c, depth), lesson_key, -1, 0, 0, 0);
	if (flags & 1) civ3::direct_at<civ3::engine::window_move>(c, depth,
		civ3::Window(c, self.addr + popup_window_at), u32(p.want_x()), u32(p.want_y()));
	p.flags() |= flags;
	civ3::direct_at<civ3::ui::popup_show>(c, depth, civ3::Popup(c, popup), 0, 0);
}

// (0x005b0d80) The lesson's popup taken down where it shows, as a key
// pressed on the main screen asks.
void key_check(rc::Cpu& c, Tutorial self) {
	const uint32_t popup = self.lesson_popup().addr;
	if (civ3::direct_at<civ3::engine::window_shown>(c, 4, civ3::Window(c, popup))) civ3::direct_at<civ3::ui::popup_reset>(c, 0,
		civ3::Popup(c, popup));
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
	const uint32_t popup = the_tutorial(c).lesson_popup().addr;
	if (civ3::direct_at<civ3::engine::window_shown>(c, depth, civ3::Window(c, popup))) civ3::direct_at<civ3::ui::popup_reset>(c, depth,
		civ3::Popup(c, popup));
	const Unit u(c, civ3::the_main_screen(c).current_unit().get());
	if (!u) return;
	const uint32_t own_popup = self.lesson_popup().addr;
	// The first lessons' own showing: their text by popup_set_text_key (or
	// for the first military unit popup_form_set_text), the lesson's flag
	// and the popup shown.
	const auto first = [&](int32_t lesson) {
		if (self.on()) {
			const uint32_t path = script(c, depth);
			if (lesson == Tutorial::first_military_unit)
				civ3::direct_at<civ3::ui::popup_form_set_text>(c, depth, civ3::Popup(c, own_popup), path,
					key(c, lesson), static_cast<int32_t>(none), 0, 0, 0);
			else
				civ3::direct_at<civ3::ui::popup_set_text_key>(c, depth, civ3::Popup(c, own_popup), path,
					key(c, lesson), static_cast<int32_t>(none), 0, 0);
			Popup(c, own_popup).flags() |= lesson_flag;
			civ3::direct_at<civ3::ui::popup_show>(c, depth, civ3::Popup(c, own_popup), 0, 0);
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
		const biq::UnitType t(c, civ3::the_scenario(c).unit_types().get() + 0x138 * u32(type));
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
			param(c, depth, 0, good(c, r).name().addr);
			const int32_t needing = direct_at<unit_type_needing>(c, depth, self, r);
			if (needing != -1) {
				param(c, depth, 1, the_scenario(c).unit_types()[u32(needing)].name().addr);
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
	const Frame frame(c);
	const auto site = frame.local<int32_t[11]>(0x2c);
	const Local<int32_t> other = frame.arg<int32_t>(0);
	for (uint32_t k = 0; k < 11; ++k) site[k] = 0;
	int32_t given = 0;
	for (int32_t k = Tutorial::good_city_site; k < Tutorial::good_city_site + 5; ++k) given += self.given()[k];
	if (given >= 2) return false;
	civ3::direct_at<civ3::ai::city_site_value>(c, depth, the_game(c), u.x(), u.y(), u.owner(),
		false, gaddr<int32_t>(site.addr));
	const int32_t lesson = direct_at<city_site_kind>(c, depth, self, gaddr<int32_t>(site.addr), other.ptr());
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
	Frame(c).arg<int32_t>(0) = u.x().get();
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
	const auto terrain = [&] { return static_cast<int32_t>(::civ3::Tile(c, tile_of(c, depth, u)).terrain_type_at(c, depth)); };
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
	if (civ3::direct_at<civ3::map::city_at>(c, depth, u.x(), u.y()).addr) return false;
	if (self.given()[Tutorial::road]) return false;
	if (!can_do(c, depth, u, job_road)) return false;
	if (civ3::direct_at<civ3::tile::has_city>(c, depth, civ3::Tile(c, tile_of(c, depth, u)))) return false;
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
	param(c, depth + 4, 0, good(c, r).name().addr);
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
	const Form target(c, window);
	const Surface surface = target ? target.surface() : Surface(c, 0);
	if (box) civ3::direct_at<civ3::engine::surface_copy_rects>(c, depth, civ3::the_main_screen(c).surface(),
		surface, civ3::Clip(c, box), civ3::Clip(c, box));
	if (!window) return;
	const LineRenderer lines = the_line_renderer(c);
	civ3::direct_at<civ3::engine::window_set_host>(c, depth, civ3::Window(c, window));
	civ3::direct_at<civ3::engine::window_show>(c, depth + 4, civ3::Window(c, window));
	civ3::direct_at<civ3::engine::opengl_init>(c, depth, lines, surface);
	civ3::direct_at<civ3::engine::opengl_set_line_width>(c, depth, lines, 4);
	// Red, RGB555's: the original asks jgl's IsRGB565 (slot 0xb4), which
	// answers 0 (jgl/include/jgl/surface.h, SurfaceFormat).
	civ3::direct_at<civ3::engine::opengl_set_color>(c, depth, lines, 0x80007c00u);
	civ3::direct_at<civ3::engine::opengl_set_opacity>(c, depth, lines, 0xff);
	civ3::direct_at<civ3::engine::opengl_draw_line>(c, depth, lines, x1, y1, x2, y2);
	civ3::direct_at<civ3::engine::window_set_host>(c, depth, civ3::Window(c, civ3::the_main_screen(c).addr));
	civ3::direct_at<civ3::engine::window_show>(c, depth + 4, civ3::Window(c, civ3::the_main_screen(c).addr));
}

// (0x005b1d10) The first unit type that needs `resource` among its three,
// or -1; its tutorial is unread.
int32_t unit_type_needing(rc::Cpu& c, Tutorial, int32_t resource) {
	const Scenario scenario = the_scenario(c);
	const int32_t count = scenario.unit_type_count();
	for (int32_t t = 0; t < count; ++t) {
		const biq::UnitType type = scenario.unit_types()[u32(t)];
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
	const auto values = elements(c, site);
	const auto at = [&](uint32_t k) { return values[k].get(); };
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
			deref(c, other) = 4;
			return no_lesson;
		}
	}
	int32_t most = 0;
	for (uint32_t k = 0; k < 3; ++k)
		if (at(5 + u32(most)) < at(5 + k)) most = static_cast<int32_t>(k);
	deref(c, other) = most;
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
	if (civ3::direct_at<civ3::engine::window_shown>(c, 4, civ3::Window(c, popup)) && civ3::direct_at<civ3::engine::window_shown>(c, 4,
		civ3::the_city_form(c).form().window()))
		civ3::direct_at<civ3::ui::window_refresh>(c, 4, civ3::the_city_form(c).form());
	civ3::direct_at<civ3::ui::game_popup_hide_head>(c, 0, civ3::GamePopup(c, popup));
}

// (0x005b2140, the popup's slot 0x58) Its text drawn, then the lessons'
// pointers.
void popup_paint(rc::Cpu& c, uint32_t popup) {
	civ3::direct_at<civ3::ui::popup_draw_text>(c, 0, civ3::Popup(c, popup));
	draw_pointers(c, the_tutorial(c));
}

// (0x005b2150, the popup's part's slot 0xc) The popup's deletion, of the
// popup the part (at its 0x274) belongs to.
uint32_t popup_part_delete(rc::Cpu& c, uint32_t part, uint32_t flags) {
	return direct<ui::tutorial_popup_delete>(c, GamePopup(c, Form::from_surface(Surface(c, part)).addr), flags).addr;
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
