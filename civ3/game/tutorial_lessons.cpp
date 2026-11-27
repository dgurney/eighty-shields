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
gaddr<const char> key(int32_t lesson) {
	return image_strings::tutorial_keys()[u32(lesson)].get();
}

// The tutorial's text file resolved in the scenario's folders.
gaddr<char> script() {
	return civ3::paths::scenario_resolve(the_scenario(), ::civ3::image_strings::tutorial_file().get(), true);
}

// A lesson as the lessons inline it where the tutorial runs: its text set
// by the popup's text slot (0x170), the lesson's flag (where `flag`) and
// the popup shown.
void show(Tutorial self, int32_t lesson, bool flag) {
	if (!self.on()) return;
	const Popup popup = self.lesson_popup().popup();
	const gaddr<char> path = script();
	const gaddr<const char> lesson_key = key(lesson);
	popup.set_script_text(path, lesson_key, -1, 0, 0, 0);
	if (flag) popup.flags() |= lesson_flag;
	civ3::ui::popup_show(popup, 0, 0);
}

// A unit's tile's index on the map, as the original inlines it.
uint32_t index_of(Unit u) {
	return (u32(the_map().width() >> 1) * u32(u.y()) + ((u32(u.x()) & 0xffff) >> 1)) & 0xffff;
}

// The unit's tile.
Tile tile_of(Unit u) { return civ3::map::tile(the_map(), static_cast<int32_t>(index_of(u))); }

// The city nearest the unit of its owner on its landmass (find_nearest_city),
// or 0. The original pushes only the first four of its seven arguments: the
// last three are the landmass's, which the tile's slot 0xb8 leaves pushed.
// Here all seven are passed, which puts the same values in the same slots.
City nearest_city(Unit u) {
	const Tile tile = tile_of(u);
	const int16_t landmass = tile.landmass_before_city_search(-1, -1, civ3::City::none());
	return civ3::map::nearest_city(u.x(), u.y(), u.owner(), int32_t{landmass}, static_cast<int32_t>(none), static_cast<int32_t>(none), civ3::City::none());
}

// Whether the unit's owner can do the job on its tile.
bool can_do(Unit u, uint32_t job) {
	return static_cast<uint8_t>(civ3::players::can_do_worker_job(civ3::player(u32(u.owner())), static_cast<int32_t>(job), u.x(), u.y(), false)) != 0;
}

// A text parameter set (text_param_string) to `text`.
void param(uint32_t index, gaddr<char> text) {
	civ3::engine::text_param_string(index, text, static_cast<int32_t>(none), static_cast<int32_t>(none));
}

// Of the tutorial's texts, the one of a lake within the unit's reach or not
// (its 2788 and 2784).
gaddr<char> lake_text(Tutorial self, Unit u) {
	const bool lake = static_cast<uint8_t>(civ3::map::lake_within(the_map(), u.x(), u.y(), 9)) != 0;
	return self.texts()[lake ? 1 : 0];
}

// The GOOD record of a resource.
biq::Resource good(int32_t r) { return the_scenario().resources()[u32(r)]; }

// The first resource of the unit's eight neighbours and its tile, in
// neighbour order, that is a luxury or not (by `luxury`), tradable and of a
// tech its owner knows; the neighbours' offsets written to the unit's
// argument slot (its x) and below the original's frame, as their addresses
// are passed on.
int32_t resource_near(Unit u, bool luxury) {
	civ3::storage_t<int32_t> dx_storage{};

	civ3::storage_t<int32_t> dy_storage{};
	const Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage), dy = civ3::local_view<int32_t>(dy_storage);
	const Map map = the_map();
	const auto wrap = [&](int32_t v, int32_t size, uint32_t flag) {
		if (!(map.wrap_flags() & flag)) return v;
		return v < 0 ? size + v : v >= size ? v - size : v;
	};
	for (int32_t k = 0; k < 9; ++k) {
		civ3::map::neighbor_offset(k, dx.ptr(), dy.ptr());
		const int32_t x = wrap(u.x() + dx.get(), map.width(), Map::wraps_x);
		const int32_t y = wrap(u.y() + dy.get(), map.height(), Map::wraps_y);
		if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) continue;
		const uint32_t index = (u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xffff) >> 1)) & 0xffff;
		const Tile tile = civ3::map::tile(the_map(), static_cast<int32_t>(index));
		const auto r = static_cast<int32_t>(tile.get_resource());
		if (r == -1) continue;
		if ((static_cast<uint8_t>(civ3::biq::resource::is_luxury(good(r))) != 0) != luxury) continue;
		if (!civ3::biq::resource::is_tradable(good(r))) continue;
		const int32_t tech = good(r).required_tech();
		if (civ3::players::has_tech(civ3::player(u32(u.owner())), tech))
			return r;
	}
	return -1;
}

// The pointers of the city screen's lessons that show, each from the middle of the popup's bottom edge to its part of the city screen
// (the production button's middle, the shields' stock's corner a little to
// the right, the citizens' top middle), each in a box of the frame's: the
// code at 0x005b1ba0, which tutorial_popup_paint jumps to.
void draw_pointers(Tutorial self) {
	civ3::storage_t<UiRect> box_storage{};
	const UiRect box = civ3::local_view<UiRect>(box_storage);
	const Window popup = self.lesson_popup().as<Window>();
	const CityForm form = civ3::the_city_form();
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
		draw_pointer(self, x1, y1, x2, y2, form.as<Window>(), box.as<civ3::Clip>());
	}
	if (self.showing()[1]) {
		const civ3::Array<civ3::Field<int32_t>, 4> b = form.shields_stock_box();
		const int32_t x1 = middle() + 0xf, y1 = popup.bottom();
		put(x1 - 5, y1, b[0], form.unknown_687c()[1]);
		draw_pointer(self, x1, y1, b[0], b[1], form.as<Window>(), box.as<civ3::Clip>());
	}
	if (self.showing()[2]) {
		const civ3::Array<civ3::Field<int32_t>, 4> b = form.citizens_box();
		const int32_t x1 = middle(), y1 = popup.bottom();
		const int32_t x2 = (b[2] - b[0]) / 2 + b[0], y2 = b[1];
		put(x1 - 5, y1, x2, y2);
		draw_pointer(self, x1, y1, x2, y2, form.as<Window>(), box.as<civ3::Clip>());
	}
}

} // namespace

// (0x005b0cf0) A lesson where the tutorial runs: its text by `lesson_key`,
// the popup's window moved to where the popup wants to be where `flags`'
// bit 0 says, the flags joined to the popup's, and the popup shown.
void show_lesson(Tutorial self, gaddr<const char> lesson_key, uint32_t flags) {
	if (!self.on()) return;
	const Popup popup = self.lesson_popup().popup();
	const Popup p = popup;
	(void)p.set_script_text(script(), lesson_key, -1, 0, 0, 0);
	if (flags & 1) civ3::engine::window_move(self.member_at<civ3::Window>(popup_window_at), u32(p.want_x()), u32(p.want_y()));
	p.flags() |= flags;
	civ3::ui::popup_show(popup, 0, 0);
}

// (0x005b0d80) The lesson's popup taken down where it shows, as a key
// pressed on the main screen asks.
void key_check(Tutorial self) {
	const Window popup = self.lesson_popup().as<Window>();
	if (civ3::engine::window_shown(popup)) civ3::ui::popup_reset(popup.as<civ3::Popup>());
}

// (0x005b0da0) Where the tutorial runs, the lesson of the selected unit, any
// lesson's popup taken down first: a settler's first message, then its city
// site's; a worker's first move, then its jobs' (irrigation, mines, roads),
// a strategic resource near it with the unit type that needs it, a strategic
// luxury near it, and connecting cities once its owner has two; another
// unit's of the first military unit, if it can attack, then one city's.
void unit_lessons(Tutorial self) {
	if (!self.on()) return;
	const Window popup = the_tutorial().lesson_popup().as<Window>();
	if (civ3::engine::window_shown(popup)) civ3::ui::popup_reset(popup.as<civ3::Popup>());
	const Unit u(civ3::the_main_screen().current_unit().get());
	if (!u) return;
	const Popup own_popup = self.lesson_popup().popup();
	// The first lessons' own showing: their text by popup_set_text_key (or
	// for the first military unit popup_form_set_text), the lesson's flag
	// and the popup shown.
	const auto first = [&](int32_t lesson) {
		if (self.on()) {
			const gaddr<char> path = script();
			if (lesson == Tutorial::first_military_unit)
				civ3::ui::popup_form_set_text(own_popup, path, key(lesson), static_cast<int32_t>(none), nullptr, 0, nullptr);
			else
				civ3::ui::popup_set_text_key(own_popup, path, key(lesson), static_cast<int32_t>(none), nullptr, 0);
			own_popup.flags() |= lesson_flag;
			civ3::ui::popup_show(own_popup, 0, 0);
		}
		self.given()[lesson] += 1;
	};
	const int32_t type = u.type();
	if (type == 0) {
		if (!self.given()[Tutorial::first_message]) return first(Tutorial::first_message);
		city_site_lesson(self, u);
		return;
	}
	if (type != 1) {
		const biq::UnitType t = civ3::the_scenario().unit_types()[u32(type)];
		if (t.attack() && !self.given()[Tutorial::first_military_unit])
			return first(Tutorial::first_military_unit);
		one_city_lesson(self, u);
		return;
	}
	if (!self.given()[Tutorial::first_move]) return first(Tutorial::first_move);
	if (irrigate_lesson(self, u)) return;
	if (mine_lesson(self, u)) return;
	if (road_lesson(self, u)) return;
	if (!self.given()[Tutorial::strategic_resource]) {
		const int32_t r = strategic_resource_near(self, u);
		if (r != -1) {
			param(0, good(r).name().ptr());
			const int32_t needing = unit_type_needing(self, r);
			if (needing != -1) {
				param(1, the_scenario().unit_types()[u32(needing)].name().ptr());
				show_lesson(self, key(Tutorial::strategic_resource), lesson_flag);
				self.given()[Tutorial::strategic_resource] += 1;
				return;
			}
		}
	}
	if (luxury_lesson(self, u)) return;
	if (self.given()[Tutorial::connect_cities]) return;
	if (civ3::player(u32(u.owner())).city_count() < 2) return;
	show_lesson(self, key(Tutorial::connect_cities), lesson_flag);
	self.given()[Tutorial::connect_cities] += 1;
}

// (0x005b1050) Of a settler, while fewer than two of the good city site's
// lessons were given: the one its tile's site value (game_city_site_value)
// calls for (city_site_kind), the fresh water's with whether a lake is near;
// whether one was. The kind writes its other answer over the unit's
// argument slot, as the original passes it.
bool city_site_lesson(Tutorial self, Unit u) {
	civ3::storage_t<int32_t> other_storage{};

	civ3::storage_t<int32_t[11]> site_storage{};
	const auto site = civ3::local_view<int32_t[11]>(site_storage);
	const Local<int32_t> other = civ3::local_view<int32_t>(other_storage);
	for (uint32_t k = 0; k < 11; ++k) site[k] = 0;
	int32_t given = 0;
	for (int32_t k = Tutorial::good_city_site; k < Tutorial::good_city_site + 5; ++k) given += self.given()[k];
	if (given >= 2) return false;
	civ3::ai::city_site_value(the_game(), u.x(), u.y(), u.owner(), false, site.ptr().as<int32_t>());
	const int32_t lesson = city_site_kind(self, site.ptr().as<int32_t>(), other.ptr());
	if (lesson >= 22) return false;
	if (lesson == Tutorial::good_city_site + 3) param(0, lake_text(self, u));
	show(self, lesson, true);
	return true;
}

// (0x005b1170) Of a worker whose owner can irrigate its tile, the first
// time: with the nearest city's name and whether a lake is near. The unit's
// x is written over its argument slot, as the original keeps it there.
bool irrigate_lesson(Tutorial self, Unit u) {
	civ3::storage_t<int32_t> result_storage{};
	if (self.given()[Tutorial::irrigate]) return false;
	if (!can_do(u, job_irrigate)) return false;
	civ3::local_view<int32_t>(result_storage) = u.x().get();
	const City city = nearest_city(u);
	if (!city) return false;
	param(0, city.name().ptr());
	param(1, lake_text(self, u));
	show(self, Tutorial::irrigate, true);
	self.given()[Tutorial::irrigate] += 1;
	return true;
}

// (0x005b12d0) Of a worker whose owner can mine its tile of mountains or
// hills, the first time: with the terrain's text (its 2790 and 278c) and
// the nearest city's name.
bool mine_lesson(Tutorial self, Unit u) {
	if (self.given()[Tutorial::mine]) return false;
	if (!can_do(u, job_mine)) return false;
	const auto terrain = [&] { return static_cast<int32_t>(tile_of(u).terrain_type()); };
	gaddr<char> text;
	if (terrain() == Tile::mountains) text = self.texts()[3];
	else if (terrain() == Tile::hills) text = self.texts()[2];
	else return false;
	param(0, text);
	const City city = nearest_city(u);
	if (!city) return false;
	param(1, city.name().ptr());
	show(self, Tutorial::mine, true);
	self.given()[Tutorial::mine] += 1;
	return true;
}

// (0x005b1480) Of a worker off a city whose owner can build a road on its
// tile, the first time: with the nearest city's name.
bool road_lesson(Tutorial self, Unit u) {
	if (civ3::map::city_at(u.x(), u.y())) return false;
	if (self.given()[Tutorial::road]) return false;
	if (!can_do(u, job_road)) return false;
	if (civ3::tile::has_city(tile_of(u))) return false;
	const City city = nearest_city(u);
	if (!city) return false;
	param(0, city.name().ptr());
	show(self, Tutorial::road, true);
	self.given()[Tutorial::road] += 1;
	return true;
}

// (0x005b15f0) Of a worker near a strategic luxury (luxury_near), the first
// time: with its name and the nearest city's.
bool luxury_lesson(Tutorial self, Unit u) {
	if (self.given()[Tutorial::strategic_luxury]) return false;
	const int32_t r = luxury_near(self, u);
	if (r == -1) return false;
	param(0, good(r).name().ptr());
	const City city = nearest_city(u);
	if (!city) return false;
	param(1, city.name().ptr());
	show(self, Tutorial::strategic_luxury, true);
	self.given()[Tutorial::strategic_luxury] += 1;
	return true;
}

// (0x005b1710) Of a unit whose owner has one city, of more than three
// citizens, the first time: with the city's name; the only lesson that
// leaves the popup's flags.
bool one_city_lesson(Tutorial self, Unit u) {
	if (self.given()[Tutorial::one_city]) return false;
	if (civ3::player(u32(u.owner())).city_count() != 1) return false;
	const City city = nearest_city(u);
	if (!city) return false;
	const IdList citizens = city.citizens();
	if (citizens.last() - citizens.free_count() + 1 <= 3) return false;
	param(0, city.name().ptr());
	show(self, Tutorial::one_city, false);
	self.given()[Tutorial::one_city] += 1;
	return true;
}

// (0x005b1ac0) After the city screen's lessons, a red line 4 pixels wide
// from (x1, y1) to (x2, y2) on `window`'s surface, the screen's surface put
// back over `box` first and the window made the host while it draws; the
// main screen the host after.
void draw_pointer(Tutorial self, int32_t x1, int32_t y1, int32_t x2, int32_t y2, Window window, Clip box) {
	if (!self.city_lessons_given()) return;
	const Form target = window.as<Form>();
	const Surface surface = target ? target.surface() : Surface(0);
	if (box) civ3::engine::surface_copy_rects(civ3::the_main_screen().surface(), surface, box, box);
	if (!window) return;
	const LineRenderer lines = the_line_renderer();
	civ3::engine::window_set_host(window);
	civ3::engine::window_show(window);
	civ3::engine::opengl_init(lines, surface);
	civ3::engine::opengl_set_line_width(lines, 4);
	// Red, RGB555's: the original asks jgl's IsRGB565 (slot 0xb4), which
	// answers 0 (jgl/include/jgl/surface.h, SurfaceFormat).
	civ3::engine::opengl_set_color(lines, 0x80007c00u);
	civ3::engine::opengl_set_opacity(lines, 0xff);
	civ3::engine::opengl_draw_line(lines, x1, y1, x2, y2);
	civ3::engine::window_set_host(civ3::the_main_screen().as<civ3::Window>());
	civ3::engine::window_show(civ3::the_main_screen().as<civ3::Window>());
}

// (0x005b1d10) The first unit type that needs `resource` among its three,
// or -1; its tutorial is unread.
int32_t unit_type_needing(Tutorial, int32_t resource) {
	const Scenario scenario = the_scenario();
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
int32_t city_site_kind(Tutorial self, gaddr<int32_t> site, gaddr<int32_t> other) {
	const auto values = elements(site);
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
			deref(other) = 4;
			return no_lesson;
		}
	}
	int32_t most = 0;
	for (uint32_t k = 0; k < 3; ++k)
		if (at(5 + u32(most)) < at(5 + k)) most = static_cast<int32_t>(k);
	deref(other) = most;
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
int32_t strategic_resource_near(Tutorial, Unit u) { return resource_near(u, false); }
int32_t luxury_near(Tutorial, Unit u) { return resource_near(u, true); }

// (0x005b2110, the popup's slot 0x1a4) The city screen refreshed where it
// shows while the popup does, then the game popup's own (game_popup_hide_head).
void popup_close(Window popup) {
	if (civ3::engine::window_shown(popup) && civ3::engine::window_shown(civ3::the_city_form().form().window()))
		civ3::ui::window_refresh(civ3::the_city_form().form());
	civ3::ui::game_popup_hide_head(popup.as<civ3::GamePopup>());
}

// (0x005b2140, the popup's slot 0x58) Its text drawn, then the lessons'
// pointers.
void popup_paint(Popup popup) {
	civ3::ui::popup_draw_text(popup);
	draw_pointers(the_tutorial());
}

// (0x005b2150, the popup's part's slot 0xc) The popup's deletion, of the
// popup the part (at its 0x274) belongs to.
GamePopup popup_part_delete(Surface part, uint32_t flags) {
	return ui::tutorial_popup_delete(Form::from_surface(part).as<GamePopup>(), flags);
}

} // namespace civ3::tutorial

