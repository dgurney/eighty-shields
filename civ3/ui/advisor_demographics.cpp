// The demographics screen (civ3/include/civ3/ui/advisor_demographics.h).
//
// The statistics' floats are the original's x87 at Windows' 53 bits: a double
// reckoned and stored as a float, each comparison with the double unrounded.

#include "civ3/ui/advisor_demographics.h"

#include <algorithm>
#include <array>
#include <cstring>

#include "civ3/crt/runtime.h"
#include "civ3/crt/strings.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/game/paths.h"
#include "civ3/override.h"
#include "civ3/ui/screen_lifetimes.h"
#include "civ3/ui/civilopedia.h"

CIV3_HAND_WRITTEN(font_get);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(surface_text_width);
CIV3_HAND_WRITTEN(surface_draw_text);
CIV3_HAND_WRITTEN(surface_draw_text_in_rect);
CIV3_HAND_WRITTEN(surface_draw_text_centered_at);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(play_sound_effect);
CIV3_HAND_WRITTEN(player_color);
CIV3_HAND_WRITTEN(city_has_hud_icon);
CIV3_HAND_WRITTEN(city_draw_hud_icon);
CIV3_HAND_WRITTEN(city_citizens_in_mood);
CIV3_HAND_WRITTEN(player_food_cost_factor);
CIV3_HAND_WRITTEN(player_gnp);
CIV3_HAND_WRITTEN(opengl_init);
CIV3_HAND_WRITTEN(opengl_set_opacity);
CIV3_HAND_WRITTEN(opengl_set_color);
CIV3_HAND_WRITTEN(opengl_set_line_width);
CIV3_HAND_WRITTEN(opengl_draw_line);
CIV3_HAND_WRITTEN(text_spread);
CIV3_HAND_WRITTEN(form_reset);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(close_popups);
CIV3_HAND_WRITTEN(window_create);
CIV3_HAND_WRITTEN(sprite_copy_surface);
CIV3_HAND_WRITTEN(pcx_read);
CIV3_HAND_WRITTEN(sprite_construct);
CIV3_HAND_WRITTEN(window_dismiss);
CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(text_reader_base_destruct);
CIV3_HAND_WRITTEN(text_reader_close);
CIV3_HAND_WRITTEN(text_reader_read_line);
CIV3_HAND_WRITTEN(text_reader_open);
CIV3_HAND_WRITTEN(text_reader_init);
CIV3_HAND_WRITTEN(text_reader_construct);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(surface_construct);

namespace civ3::ui {

namespace {

using D = Demographics;
using PerPlayerF = std::array<float, 32>;
using PerPlayerI = std::array<int32_t, 32>;

constexpr uint32_t label_exit = 0x6f0;  // "Exit"
// A jgl surface's fill of a rectangle at an alpha.
constexpr uint32_t fill_slot = 0x48;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

int32_t me(rc::Cpu& c) { return static_cast<int32_t>(rc::rd32(c.mem, globals::screen_player)); }

// Each city of the game, in the list's order.
template <class Fn> void each_city(rc::Cpu& c, Fn fn) {
	const IdList cities = the_city_list(c);
	for (int32_t id = 0; id <= cities.last(); ++id)
		if (const uint32_t city = cities.object(id)) fn(City(c, city));
}

// The others ranked with the screen's player: in the game, past the
// barbarians.
bool ranked(rc::Cpu& c, int32_t p) {
	const uint32_t id = u32(player(c, p).id());
	return (the_game(c).player_bits() & (1u << (id & 31))) && p != me(c) && id != 0;
}

// The rank: one more for each other for whom `better(p)` holds.
template <class Fn> int32_t rank_where(rc::Cpu& c, Fn better) {
	int32_t rank = 1;
	for (int32_t p = 0; p < 32; ++p)
		if (ranked(c, p) && better(p)) ++rank;
	return rank;
}

// Each tile that a player holds, with that player. Its territory is asked
// anew for each use, as the original asks it.
template <class Fn> void each_held_tile(rc::Cpu& c, Fn fn) {
	const Map map = the_map(c);
	for (int32_t i = 0; i < map.tile_count(); ++i) {
		const auto tile = [&] { return direct<map::tile>(c, map, i).addr; };
		if (static_cast<uint8_t>(call_virtual(c, tile(), 0x98))) fn(tile);
	}
}

int32_t territory(rc::Cpu& c, uint32_t tile) { return static_cast<uint8_t>(call_virtual(c, tile, 0x98)); }

// The original's comparisons, whose condition codes it leaves in the status
// word as it finds them.
bool above(rc::Cpu& c, double a, double b) {
	rc::fcom(c, a, b);
	return a > b;
}
bool below(rc::Cpu& c, double a, double b) {
	rc::fcom(c, a, b);
	return a < b;
}

double at_most_99(rc::Cpu& c, float v) { return below(c, v, 99.0) ? static_cast<double>(v) : 99.0; }

// A building's part in literacy and life expectancy.
constexpr double a_third = 0x1.5555555555555p-2;

} // namespace

double demographics_approval(rc::Cpu& c, D, gaddr<int32_t> rank) {
	PerPlayerF rate{};
	PerPlayerI citizens{};
	each_city(c, [&](City city) {
		const int32_t size = city.population().size();
		citizens[city.owner()] += size;
		const int32_t idle = static_cast<int32_t>(call_method(c, civ3_city_citizens_in_mood, city.addr, {2}));
		const int32_t content = static_cast<int32_t>(call_method(c, civ3_city_citizens_in_mood, city.addr, {0}));
		float& r = rate[city.owner()];
		r = static_cast<float>(static_cast<double>(size - idle + content) + r);
	});
	const int32_t mine = me(c);
	const float own = static_cast<float>(static_cast<double>(rate[u32(mine)]) * 50.0 /
	                                     static_cast<double>(std::max(citizens[u32(mine)], 1)));
	rc::wr32(c.mem, rank.addr, u32(rank_where(c, [&](int32_t p) {
		return above(c, static_cast<double>(rate[u32(p)]) * 50.0 / static_cast<double>(citizens[u32(p)]), own);
	})));
	return own;
}

double demographics_population(rc::Cpu& c, D, gaddr<int32_t> rank) {
	PerPlayerF people{};
	each_city(c, [&](City city) {
		const double size = static_cast<float>(city.population().size().get());
		const int32_t factor = static_cast<int32_t>(
		    call_method(c, civ3_player_food_cost_factor, player(c, city.owner()).addr, {0}));
		if (!factor) divide_error(c, "demographics_population");
		const int32_t stored = static_cast<int32_t>(u32(city.food()) * 10000u) / factor;
		float& v = people[city.owner()];
		v = static_cast<float>(static_cast<double>(stored) + (size + 1.0) * size * 0.5 * 10000.0 + v);
	});
	const float own = people[u32(me(c))];
	rc::wr32(c.mem, rank.addr, u32(rank_where(c, [&](int32_t p) { return above(c, people[u32(p)], own); })));
	return own;
}

double demographics_gnp(rc::Cpu& c, D, gaddr<int32_t> rank) {
	PerPlayerF gnp{};
	for (int32_t p = 0; p < 32; ++p)
		if (the_game(c).player_bits() & (1u << (u32(player(c, p).id()) & 31)))
			gnp[u32(p)] = static_cast<float>(static_cast<int32_t>(call_method(c, civ3_player_gnp, player(c, p).addr)));
	const float own = gnp[u32(me(c))];
	rc::wr32(c.mem, rank.addr, u32(rank_where(c, [&](int32_t p) { return above(c, gnp[u32(p)], own); })));
	return own;
}

double demographics_goods(rc::Cpu& c, D, gaddr<int32_t> rank) {
	PerPlayerF goods{};
	each_city(c, [&](City city) {
		float& v = goods[city.owner()];
		v = static_cast<float>(static_cast<double>(city.yields()[City::shields_net].get()) + v);
	});
	const float own = goods[u32(me(c))];
	rc::wr32(c.mem, rank.addr, u32(rank_where(c, [&](int32_t p) { return above(c, goods[u32(p)], own); })));
	return own;
}

double demographics_land(rc::Cpu& c, D, gaddr<int32_t> rank) {
	PerPlayerI tiles{};
	each_held_tile(c, [&](auto tile) { ++tiles[u32(territory(c, tile()))]; });
	const int32_t own = tiles[u32(me(c))];
	rc::wr32(c.mem, rank.addr, u32(rank_where(c, [&](int32_t p) { return tiles[u32(p)] > own; })));
	return static_cast<double>(static_cast<int32_t>(u32(own) * 100u));
}

double demographics_literacy(rc::Cpu& c, D, gaddr<int32_t> rank) {
	std::array<uint8_t, 32> has_university{}, checked{};
	PerPlayerI people{};
	PerPlayerF literate{};
	each_city(c, [&](City city) {
		const uint32_t owner = city.owner();
		const int32_t size = city.population().size();
		people[owner] += size;
		const auto buildings = Ptr<biq::Building>(c.mem, globals::scenario_buildings);
		for (int32_t b = 0; b < Field<int32_t>(c.mem, globals::scenario_building_count).get(); ++b) {
			const biq::Building rec = buildings[u32(b)];
			if (!(rec.characteristics() & 0x20)) continue;
			if (direct<cities::has_improvement>(c, city, b, true) && !direct<cities::improvement_obsolete>(c, city, b)) {
				const double part = rec.characteristics() & 4 ? 1.0 : rec.characteristics() & 8 ? 0.5 : a_third;
				literate[owner] = static_cast<float>(static_cast<double>(size) * part + literate[owner]);
			}
			if (!checked[owner] && (rec.characteristics() & 4) &&
			    direct<players::has_tech>(c, player(c, owner), rec.required_tech())) {
				has_university[owner] = 1;
				checked[owner] = 1;
			}
		}
	});
	for (uint32_t p = 0; p < 32; ++p)
		if (has_university[p])
			literate[p] = static_cast<float>(static_cast<double>(people[p]) * 3.0 * 0.01 + literate[p]);
	const uint32_t mine = u32(me(c));
	const float rate = static_cast<float>(literate[mine] / static_cast<double>(std::max(people[mine], 1)));
	const float own = static_cast<float>(static_cast<double>(rate) * 100.0);
	rc::wr32(c.mem, rank.addr, u32(rank_where(c, [&](int32_t p) {
		return above(c, literate[u32(p)] / static_cast<double>(std::max(people[u32(p)], 1)) * 100.0, own);
	})));
	return at_most_99(c, own);
}

double demographics_disease(rc::Cpu& c, D, gaddr<int32_t> rank) {
	PerPlayerI tiles{};
	PerPlayerF sick{};
	each_held_tile(c, [&](auto tile) {
		++tiles[u32(territory(c, tile()))];
		// The jungle's and the marsh's [guess].
		if (call_virtual(c, tile(), 0xc8) == 8 || call_virtual(c, tile(), 0xc8) == 4) {
			float& v = sick[u32(territory(c, tile()))];
			v = static_cast<float>(static_cast<double>(v) + 1.0);
		}
	});
	const auto share = [&](uint32_t p) {
		return static_cast<double>(sick[p]) * 100.0 / static_cast<double>(std::max(tiles[p], 1));
	};
	const float own = static_cast<float>(share(u32(me(c))));
	rc::wr32(c.mem, rank.addr, u32(rank_where(c, [&](int32_t p) { return below(c, share(u32(p)), own); })));
	return own;
}

double demographics_pollution(rc::Cpu& c, D, gaddr<int32_t> rank) {
	PerPlayerF dirty{};
	each_held_tile(c, [&](auto tile) {
		if (!static_cast<uint8_t>(call_virtual(c, tile(), 0x50, {0}))) return;
		float& v = dirty[u32(territory(c, tile()))];
		v = static_cast<float>(static_cast<double>(v) + 1.0);
	});
	const float own = dirty[u32(me(c))];
	rc::wr32(c.mem, rank.addr, u32(rank_where(c, [&](int32_t p) { return below(c, dirty[u32(p)], own); })));
	return own;
}

double demographics_life_expectancy(rc::Cpu& c, D, gaddr<int32_t> rank) {
	PerPlayerF people{}, helped{};
	each_city(c, [&](City city) {
		const uint32_t owner = city.owner();
		const auto add = [&](float& v, double part) {
			v = static_cast<float>(static_cast<double>(city.population().size().get()) * part + v);
		};
		add(people[owner], 1.0);
		const auto buildings = Ptr<biq::Building>(c.mem, globals::scenario_buildings);
		for (int32_t b = 0; b < Field<int32_t>(c.mem, globals::scenario_building_count).get(); ++b) {
			if (!direct<cities::has_improvement>(c, city, b, true) || direct<cities::improvement_obsolete>(c, city, b))
				continue;
			const biq::Building rec = buildings[u32(b)];
			if (rec.flags() & 0x200) add(helped[owner], a_third);
			if (rec.wonder_flags() & 0x200) add(helped[owner], 1.0);
			if (rec.flags() & 0x800) add(helped[owner], a_third);
			if (rec.flags() & 0x1000) add(helped[owner], a_third);
		}
	});
	const auto people_of = [&](uint32_t p) { return below(c, people[p], 1.0) ? 1.0 : static_cast<double>(people[p]); };
	const uint32_t mine = u32(me(c));
	const float own = static_cast<float>(helped[mine] / people_of(mine) * 80.0 + 20.0);
	rc::wr32(c.mem, rank.addr, u32(rank_where(c, [&](int32_t p) {
		return above(c, 80.0 / people_of(u32(p)) * helped[u32(p)] + 20.0, own);
	})));
	return at_most_99(c, own);
}

double demographics_family_size(rc::Cpu& c, D, gaddr<int32_t> rank) {
	PerPlayerF children{};
	PerPlayerI cities{};
	each_city(c, [&](City city) {
		++cities[city.owner()];
		const double half = static_cast<double>(city.yields()[City::food_surplus].get()) * 0.5;
		float& v = children[city.owner()];
		v = static_cast<float>(v + (above(c, half, 1.0) ? half : 1.0));
	});
	const auto mean = [&](uint32_t p) { return static_cast<double>(children[p]) / static_cast<double>(cities[p]); };
	const float own = static_cast<float>(mean(u32(me(c))));
	rc::wr32(c.mem, rank.addr, u32(rank_where(c, [&](int32_t p) { return above(c, mean(u32(p)), own); })));
	return own;
}

double demographics_military(rc::Cpu& c, D, gaddr<int32_t> rank) {
	PerPlayerF units{};
	PerPlayerI people{};
	for (int32_t p = 0; p < 32; ++p)
		if (the_game(c).player_bits() & (1u << (u32(player(c, p).id()) & 31)))
			units[u32(p)] = static_cast<float>(player(c, p).military_unit_count().get());
	each_city(c, [&](City city) { people[city.owner()] += city.population().size(); });
	const auto per_person = [&](uint32_t p) {
		return static_cast<double>(units[p]) * 10.0 / static_cast<double>(std::max(people[p], 1));
	};
	const float own = static_cast<float>(per_person(u32(me(c))));
	rc::wr32(c.mem, rank.addr, u32(rank_where(c, [&](int32_t p) { return above(c, per_person(u32(p)), own); })));
	return own;
}

double demographics_income(rc::Cpu& c, D, gaddr<int32_t> rank) {
	PerPlayerF income{};
	PerPlayerI people{};
	each_city(c, [&](City city) {
		const uint32_t owner = city.owner();
		const int32_t size = city.population().size();
		const int32_t goods = Field<int32_t>(c.mem, globals::scenario_good_count);
		if (goods > 0) {
			double sum = income[owner];
			for (int32_t g = 0; g < goods; ++g)
				if (city.resources() & (1u << (g & 31))) sum += static_cast<double>(size);
			income[owner] = static_cast<float>(sum);
		}
		income[owner] = static_cast<float>(static_cast<double>(size) + income[owner]);
		people[owner] += size;
	});
	const auto per_person = [&](uint32_t p) { return static_cast<double>(income[p]) / static_cast<double>(people[p]); };
	const float own = static_cast<float>(per_person(u32(me(c))));
	rc::wr32(c.mem, rank.addr, u32(rank_where(c, [&](int32_t p) { return above(c, per_person(u32(p)), own); })));
	return own;
}

double demographics_productivity(rc::Cpu& c, D, gaddr<int32_t> rank) {
	PerPlayerI output{};
	each_city(c, [&](City city) {
		output[city.owner()] += city.yields()[City::commerce_net].get() + city.yields()[City::shields_net].get() +
		                        city.yields()[City::food_surplus].get();
	});
	const int32_t own = output[u32(me(c))];
	rc::wr32(c.mem, rank.addr, u32(rank_where(c, [&](int32_t p) { return output[u32(p)] > own; })));
	return static_cast<double>(own);
}

void demographics_reckon(rc::Cpu& c, D self) {
	const auto reckon = [&](uint32_t k, auto statistic) {
		const uint32_t rank = self.addr + offsetof(DemographicsLayout, ranks) + k * 4;
		self.values()[k] = static_cast<float>(statistic(rank));
	};
	reckon(0, [&](uint32_t r) { return direct<demographics_approval>(c, self, gaddr<int32_t>(r)); });
	reckon(1, [&](uint32_t r) { return direct<demographics_population>(c, self, gaddr<int32_t>(r)); });
	reckon(2, [&](uint32_t r) { return direct<demographics_gnp>(c, self, gaddr<int32_t>(r)); });
	reckon(3, [&](uint32_t r) { return direct<demographics_goods>(c, self, gaddr<int32_t>(r)); });
	reckon(4, [&](uint32_t r) { return direct<demographics_land>(c, self, gaddr<int32_t>(r)); });
	reckon(5, [&](uint32_t r) { return direct<demographics_literacy>(c, self, gaddr<int32_t>(r)); });
	reckon(6, [&](uint32_t r) { return direct<demographics_disease>(c, self, gaddr<int32_t>(r)); });
	reckon(7, [&](uint32_t r) { return direct<demographics_pollution>(c, self, gaddr<int32_t>(r)); });
	reckon(8, [&](uint32_t r) { return direct<demographics_life_expectancy>(c, self, gaddr<int32_t>(r)); });
	reckon(9, [&](uint32_t r) { return direct<demographics_family_size>(c, self, gaddr<int32_t>(r)); });
	reckon(10, [&](uint32_t r) { return direct<demographics_military>(c, self, gaddr<int32_t>(r)); });
	reckon(11, [&](uint32_t r) { return direct<demographics_income>(c, self, gaddr<int32_t>(r)); });
	reckon(12, [&](uint32_t r) { return direct<demographics_productivity>(c, self, gaddr<int32_t>(r)); });
}

void demographics_draw_statistics(rc::Cpu& c, D self) {
	const uint32_t surface = self.addr + Form::surface_at, temp = globals::temp_str;
	const auto label = [&](uint32_t k) { return self.addr + offsetof(DemographicsLayout, labels) + k * 0x104; };
	const auto rgb565 = [&] { return call_virtual(c, rc::rd32(c.mem, globals::jgl), 0xb4) == 1; };
	const auto style = [&](uint32_t color) { call_method(c, civ3_surface_set_style0, surface, {color, ~0u, 2, 2}); };
	const auto plain_font = [&] { call_method(c, civ3_surface_set_font, surface, {call(c, civ3_font_get, {0xa, 0, 0}), 0, 0, 0}); };
	const auto end_of_temp = [&] { return temp + static_cast<uint32_t>(std::strlen(ptr(c, temp))); };
	const auto append = [&](uint32_t text) { copy_str(c, end_of_temp(), text); };
	const auto append_space = [&] { std::memcpy(ptr(c, end_of_temp()), " ", 2); };
	const auto draw_temp = [&](uint32_t x, uint32_t y) {
		call_method(c, civ3_surface_draw_text_centered_at, surface,
		            {temp, x, y, static_cast<uint32_t>(std::strlen(ptr(c, temp)))});
	};
	constexpr uint32_t names_x = 0x26c, values_x = 0x31e, ranks_x = 0x39a;

	direct<demographics_reckon>(c, self);
	plain_font();
	rc::wr8(c.mem, temp, 0);
	append(label(D::rank));
	style(rgb565() ? 0x8000f800u : 0x80007c00u);
	draw_temp(ranks_x, 0x6e);
	plain_font();

	// What each row's value has before it and after it.
	static constexpr struct {
		bool dollars, space_after_dollars;
		uint32_t unit;
	} rows[D::statistic_count] = {
	    {false, false, D::percent}, {false, false, 0},           {true, false, D::million}, {false, false, D::megatons},
	    {false, false, D::square_miles}, {false, false, D::percent}, {false, false, D::percent}, {false, false, D::tons},
	    {false, false, D::years},   {false, false, D::children}, {false, false, D::years},  {true, true, D::per_capita},
	    {false, false, 0},
	};
	for (uint32_t k = 0; k < D::statistic_count; ++k) {
		const uint32_t y = 0x98 + k * 0x2a;
		// The first in rank stands out.
		if (self.ranks()[k] == 1)
			style(rgb565() ? 0x80000397u : 0x800001d7u);
		else {
			call_virtual(c, rc::rd32(c.mem, globals::jgl), 0xb4);
			style(0x80000000u);
		}
		rc::wr8(c.mem, temp, 0);
		append(label(D::statistics + k));
		draw_temp(names_x, y);
		if (self.ranks()[k] == -1) continue;
		rc::wr8(c.mem, temp, 0);
		if (rows[k].dollars) append(label(D::dollars));
		if (rows[k].space_after_dollars) append_space();
		rc::fpush(c, static_cast<double>(self.values()[k].get()));
		crt::write_decimal(c, end_of_temp(), static_cast<int32_t>(direct<crt::_ftol>(c)));
		if (rows[k].unit) {
			append_space();
			append(label(rows[k].unit));
		}
		draw_temp(values_x, y);
		rc::wr8(c.mem, temp, 0);
		crt::write_decimal(c, temp, self.ranks()[k]);
		draw_temp(ranks_x, y);
	}
}

void demographics_draw_headings(rc::Cpu& c, D self) {
	const uint32_t surface = self.addr + Form::surface_at, temp = globals::temp_str;
	const auto label = [&](uint32_t k) { return self.addr + offsetof(DemographicsLayout, labels) + k * 0x104; };
	call_method(c, civ3_surface_set_font, surface, {call(c, civ3_font_get, {0x18, 0, 0}), 0, 0, 0});
	call_virtual(c, rc::rd32(c.mem, globals::jgl), 0xb4);
	call_method(c, civ3_surface_set_style0, surface, {0x80000000u, ~0u, 2, 2});
	const auto heading = [&](uint32_t text, uint32_t x) {
		rc::wr8(c.mem, temp, 0);
		copy_str(c, temp, text);
		call(c, civ3_text_spread, {temp, 0x104, 0x20, 2});
		call_method(c, civ3_surface_draw_text, surface, {temp, x, 0x23, static_cast<uint32_t>(std::strlen(ptr(c, temp)))});
	};
	heading(label(D::top_cities), 0x7a);
	heading(label(D::title), 0x240);
	const Button exit = self.exit();
	direct<button_create>(c, exit, gaddr<const char>(0), 0, 0x3b8, 0x2ce, 0x48, 0x30, gaddr<void>(self.addr), 0u);
	for (uint32_t k = 0; k < 3; ++k) exit.images()[k] = globals::advisor_close_sprites + 0x2c * k;
	rc::wr8(c.mem, temp, 0);
	copy_str(c, temp, call_method(c, civ3_text_buffer_check_ptr, globals::text_buffer,
	                              {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + label_exit)}));
	direct<button_set_tooltip>(c, exit, gaddr<const char>(temp));
	call_virtual(c, exit.addr, Window::refresh);
}

void demographics_draw_cities(rc::Cpu& c, D self) {
	// The rectangles the jgl surface fills and the text is drawn in, on the
	// stack; the calls go below them.
	constexpr uint32_t depth = 0x70;
	const uint32_t rect = c.esp - 0x60;
	const uint32_t surface = self.addr + Form::surface_at, temp = globals::temp_str, gl = globals::opengl_renderer;
	const auto rgb565 = [&] { return virtual_at(c, depth, rc::rd32(c.mem, globals::jgl), 0xb4) == 1; };
	const auto style = [&](uint32_t color) { method_at(c, depth, civ3_surface_set_style0, surface, {color, ~0u, 2, 2}); };
	const auto font = [&](uint32_t size) {
		method_at(c, depth, civ3_surface_set_font, surface, {call_at(c, depth, civ3_font_get, {size, 0, 0}), 0, 0, 0});
	};
	const auto set_rect = [&](int32_t left, int32_t top, int32_t right, int32_t bottom) {
		rc::wr32(c.mem, rect, u32(left));
		rc::wr32(c.mem, rect + 4, u32(top));
		rc::wr32(c.mem, rect + 8, u32(right));
		rc::wr32(c.mem, rect + 12, u32(bottom));
	};
	const auto fill_rect = [&](uint32_t color, uint32_t alpha) {
		if (const uint32_t s = self.form().surface().jgl_surface())
			virtual_at(c, depth, s, fill_slot, {rect, color, alpha});
	};
	const auto text_in_rect = [&] {
		method_at(c, depth, civ3_surface_draw_text_in_rect, surface,
		          {temp, rect, static_cast<uint32_t>(std::strlen(ptr(c, temp)))});
	};
	const auto line = [&](int32_t x0, int32_t y0, int32_t x1, int32_t y1) {
		method_at(c, depth, civ3_opengl_draw_line, gl, {u32(x0), u32(y0), u32(x1), u32(y1)});
	};
	const auto owner_color = [&](City city) { return method_at(c, depth, civ3_player_color, player(c, city.owner()).addr); };
	method_at(c, depth, civ3_opengl_set_opacity, gl, {0xff});
	virtual_at(c, depth, rc::rd32(c.mem, globals::jgl), 0xb4);
	method_at(c, depth, civ3_opengl_set_color, gl, {0x80000000u});
	method_at(c, depth, civ3_opengl_set_line_width, gl, {1});
	for (uint32_t k = 0; k < 5; ++k) {
		const int32_t y = 0xbc + static_cast<int32_t>(k) * 0x7a;
		const int32_t id = self.best_cities()[k];
		if (id == -1) continue;
		const City city(c, the_city_list(c).object(id));
		method_at(c, depth, civ3_city_draw_framed, city.addr, {surface, 0x89, u32(y - 0x23), 0, 1, 1, 1});
		rc::wr8(c.mem, temp, 0);
		font(0xa);
		copy_str(c, temp, city.addr + offsetof(CityLayout, name));
		const int32_t half = static_cast<int32_t>(method_at(c, depth, civ3_surface_text_width, surface, {temp})) / 2;
		const bool icon = static_cast<uint8_t>(method_at(c, depth, civ3_city_has_hud_icon, city.addr));
		const int32_t left = 0x6d - half, right = (icon ? 0x1c : 5) + half + 0x89, bottom = y + 0x15;
		line(left, y, right, y);
		line(left, y, left, bottom);
		line(right, y, right, bottom);
		line(left, bottom, right, bottom);
		const int32_t name_left = 0x85 - half, name_right = 0x8d + half;
		set_rect(name_left, y, name_right, y + 0xa);
		style(rgb565() ? 0x8000ffffu : 0x80007fffu);
		virtual_at(c, depth, rc::rd32(c.mem, globals::jgl), 0xb4);
		fill_rect(0x80000000u, 0x32);
		text_in_rect();
		set_rect(name_left, y + 0xa, name_right, y + 0xb);
		fill_rect(owner_color(city), 0x19);
		set_rect(name_left, y + 0xb, name_right, bottom);
		fill_rect(rgb565() ? 0x80004945u : 0x800024a5u, 0x19);
		set_rect(left, y, name_left, bottom);
		fill_rect(owner_color(city), 0x19);
		font(0x10);
		// The size in the colour of the food it has over.
		const int32_t surplus = city.yields()[City::food_surplus];
		const uint32_t color = surplus > 0    ? (rgb565() ? 0x8000ffffu : 0x80007fffu)
		                       : surplus == 0 ? (rgb565() ? 0x8000ffe0u : 0x80007fe0u)
		                                      : (rgb565() ? 0x8000f800u : 0x80007c00u);
		style(color);
		rc::wr8(c.mem, temp, 0);
		crt::write_decimal(c, temp, city.population().size());
		text_in_rect();
		if (icon) {
			set_rect(name_right, y, half + 0xa5, bottom);
			fill_rect(owner_color(city), 0x19);
			method_at(c, depth, civ3_city_draw_hud_icon, city.addr, {surface, u32(half + 0x8f), u32(y + 2)});
		}
		// Its wonders, eight to a row.
		const auto buildings = Ptr<biq::Building>(c.mem, globals::scenario_buildings);
		int32_t wonders = 0;
		for (int32_t b = 0; b < Field<int32_t>(c.mem, globals::scenario_building_count).get(); ++b) {
			if (!(buildings[u32(b)].characteristics() & 4) || !direct_at<cities::has_improvement>(c, depth, city, b, true))
				continue;
			const Civilopedia pedia(c, globals::civilopedia);
			const int32_t entry = direct_at<civilopedia_link>(c, depth, pedia, b, CivilopediaEntry::great_wonder);
			virtual_at(c, depth, pedia.entry(entry).addr, CivilopediaEntry::icon_slot,
			           {u32(wonders % 8 * 0x21 + 0xe6), u32(y - 0xbc + wonders / 8 * 0x21 + 0x64), self.addr});
			++wonders;
		}
	}
}

void demographics_draw(rc::Cpu& c, D self) {
	const uint32_t surface = self.addr + Form::surface_at;
	call_method(c, civ3_opengl_init, globals::opengl_renderer, {surface});
	call_method(c, civ3_sprite_draw, self.background(), {surface, 0, 0, 0});
	direct<demographics_draw_headings>(c, self);
	direct<demographics_draw_cities>(c, self);
	direct<demographics_draw_statistics>(c, self);
}

int32_t demographics_key(rc::Cpu& c, D self, int32_t, int32_t key) {
	const bool leave = key == 0xd || key == 0x1b;
	if (!leave && (key < 0x70 || key > 0x79)) return 1;
	if (leave) call(c, civ3_play_sound_effect, {0x15});
	if (self.background()) call_virtual(c, self.background(), 0, {1});
	call_virtual(c, self.addr, Window::end_modal);
	call_virtual(c, self.addr, Window::close);
	call_method(c, civ3_form_reset, self.addr);
	if (!leave) self.key_after() = key;
	return 1;
}

void demographics_button(rc::Cpu& c, D self, int32_t id) {
	if (id) return;
	call_virtual(c, self.addr, Window::end_modal);
	call_virtual(c, self.addr, Window::close);
	call_method(c, civ3_form_reset, self.addr);
	if (self.background()) call_virtual(c, self.background(), 0, {1});
}

void demographics_rank_cities(rc::Cpu& c, Demographics self) {
	const civ3::Array<civ3::Field<int32_t>, 5> best = self.best_cities();
	for (uint32_t k = 0; k < 5; ++k) best[k] = -1;
	const IdList cities = the_city_list(c);
	// Its owner's culture in it.
	const auto culture = [](City city) { return city.culture()[city.owner()].get(); };
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const uint32_t at = cities.object(id);
		if (!at) continue;
		const City city(c, at);
		for (uint32_t k = 0; k < 5; ++k) {
			if (best[k] == -1) {
				best[k] = id;
				break;
			}
			const City other(c, cities.object(best[k]));
			if (culture(city) < culture(other) ||
			    (culture(city) == culture(other) && city.population().size() < other.population().size()))
				continue;
			for (uint32_t j = 4; j > k; --j) best[j] = best[j - 1].get();
			best[k] = id;
			break;
		}
	}
}

void demographics_show(rc::Cpu& c, Demographics self) {
	// The surface and the text reader, where the original's frame has them;
	// the calls go below its frame.
	constexpr uint32_t depth = 0x4ec;
	const uint32_t surface = c.esp - 0x2c4, reader = c.esp - 0x4e0;
	method_at(c, depth, civ3_surface_construct, surface);
	method_at(c, depth, civ3_text_reader_construct, reader);
	if (static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer)) &&
	    method_at(c, depth, civ3_window_shown, globals::right_click_menu))
		method_at(c, depth, civ3_window_dismiss, globals::right_click_menu);
	method_at(c, depth, civ3_text_reader_init, reader, {0x104});
	const auto resolve = [&](uint32_t name) {
		return direct_at<paths::scenario_resolve>(c, depth, Scenario(c, globals::scenario), gaddr<const char>(name), true).addr;
	};
	if (!method_at(c, depth, civ3_text_reader_open, reader, {resolve(rc::rd32(c.mem, globals::labels_file)), globals::str_demo_win})) {
		for (uint32_t k = 0; k < 25; ++k) {
			const uint32_t line = method_at(c, depth + 0xc, civ3_text_reader_read_line, reader);
			import_at(c, depth + 8, imports::lstrcpynA, {self.labels()[k].addr, line, 0x104});
		}
	}
	method_at(c, depth, civ3_text_reader_close, reader);
	const uint32_t block = direct_at<crt::operator_new>(c, depth, 0x2cu).addr;
	self.background() = block ? method_at(c, depth, civ3_sprite_construct, block) : 0;
	self.key_after() = 0;
	call_at(c, depth, civ3_play_sound_effect, {0x15});
	method_at(c, depth, civ3_pcx_read, surface, {resolve(globals::str_art_demographics), 0, 0, 0x100, 1});
	method_at(c, depth, civ3_sprite_copy_surface, self.background(), {surface, 0, 0, 0x400, 0x300, 1, 1});
	const auto centred = [&](uint32_t global, int32_t size) { return u32((static_cast<int32_t>(rc::rd32(c.mem, global)) - size) / 2); };
	method_at(c, depth, civ3_window_create, self.addr,
	          {centred(globals::screen_width, 0x400), centred(globals::screen_height, 0x300), 0x400, 0x300, 0, 0x20,
	           globals::main_screen, 0, 0});
	direct_at<demographics_rank_cities>(c, depth, self);
	direct_at<window_open>(c, depth, Window(c, self.addr), 0u);
	call_at(c, depth, civ3_close_popups, {0});
	virtual_at(c, depth, self.addr, Window::run, {0, 0, 0});
	if (const int32_t key = self.key_after()) {
		const uint32_t window = virtual_at(c, depth, rc::rd32(c.mem, globals::jgl), jgl_object::window);
		import_at(c, depth, imports::PostMessageA, {window, 0x100, u32(key), 0});
		self.key_after() = 0;
	}
	Field<uint32_t>(c.mem, reader) = globals::text_reader_vtable;
	method_at(c, depth, civ3_text_reader_base_destruct, reader);
	method_at(c, depth, civ3_surface_destruct, surface);
}

// Its form and its button (0x1f5c), and its vtables.
Demographics demographics_construct(rc::Cpu& c, Demographics self) {
	call_method(c, civ3_form_construct, self.addr);
	construct_button(c, self.addr + 0x1f5c);
	set_form_vtables(c, self.addr, globals::demographics_vtable, globals::demographics_part_vtable);
	return self;
}
void demographics_destruct(rc::Cpu& c, Demographics self) {
	set_form_vtables(c, self.addr, globals::demographics_vtable, globals::demographics_part_vtable);
	destruct_button_inline(c, self.addr + 0x1f5c);
	call_method(c, civ3_form_destruct, self.addr);
}

D demographics_delete(rc::Cpu& c, D self, uint32_t flags) {
	direct<demographics_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self;
}

D demographics_surface_delete(rc::Cpu& c, uint32_t surface, uint32_t flags) {
	return direct<demographics_delete>(c, D(c, surface - Form::surface_at), flags);
}

} // namespace civ3::ui

CIV3_ADAPTER(demographics_approval, civ3::ui::demographics_approval);
CIV3_ADAPTER(demographics_population, civ3::ui::demographics_population);
CIV3_ADAPTER(demographics_gnp, civ3::ui::demographics_gnp);
CIV3_ADAPTER(demographics_goods, civ3::ui::demographics_goods);
CIV3_ADAPTER(demographics_land, civ3::ui::demographics_land);
CIV3_ADAPTER(demographics_literacy, civ3::ui::demographics_literacy);
CIV3_ADAPTER(demographics_disease, civ3::ui::demographics_disease);
CIV3_ADAPTER(demographics_pollution, civ3::ui::demographics_pollution);
CIV3_ADAPTER(demographics_life_expectancy, civ3::ui::demographics_life_expectancy);
CIV3_ADAPTER(demographics_family_size, civ3::ui::demographics_family_size);
CIV3_ADAPTER(demographics_military, civ3::ui::demographics_military);
CIV3_ADAPTER(demographics_income, civ3::ui::demographics_income);
CIV3_ADAPTER(demographics_productivity, civ3::ui::demographics_productivity);
CIV3_ADAPTER(demographics_reckon, civ3::ui::demographics_reckon);
CIV3_ADAPTER(demographics_draw, civ3::ui::demographics_draw);
CIV3_ADAPTER(demographics_draw_headings, civ3::ui::demographics_draw_headings);
CIV3_ADAPTER(demographics_draw_cities, civ3::ui::demographics_draw_cities);
CIV3_ADAPTER(demographics_draw_statistics, civ3::ui::demographics_draw_statistics);
CIV3_ADAPTER(demographics_key, civ3::ui::demographics_key);
CIV3_ADAPTER(demographics_button, civ3::ui::demographics_button);
CIV3_ADAPTER(demographics_construct, civ3::ui::demographics_construct);
CIV3_ADAPTER(demographics_destruct, civ3::ui::demographics_destruct);
CIV3_ADAPTER(demographics_rank_cities, civ3::ui::demographics_rank_cities);
CIV3_ADAPTER(demographics_show, civ3::ui::demographics_show);
CIV3_ADAPTER(demographics_delete, civ3::ui::demographics_delete);
CIV3_ADAPTER(demographics_surface_delete, civ3::ui::demographics_surface_delete);
