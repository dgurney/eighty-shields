// A city's citizens as the city screen and the domestic advisor change them:
// a tile of its area worked or let go, a specialist's type cycled, and a
// citizen's menu (made a specialist, or drafted). In a network game the
// changes go to the host as messages instead. While the governor manages
// the citizens (the city's governor bit 1), the player is asked to take
// them over first.

#include "civ3/engine/files.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/ui/native/popup_setters.h"
#include "civ3/net/multiplayer.h"
#include "civ3/guest/frame.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_cancel_governor_citizens, "CANCELGOVCITIZENS");

} // namespace source_literals
} // namespace

#include "civ3/game/biq/citizen.h"
#include "civ3/game/city.h"
#include "civ3/game/id_list.h"
#include "civ3/game/labels.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/game/tile.h"
#include "civ3/net/senders.h"
#include "civ3/ui/city_citizens.h"
#include "civ3/ui/context_menu.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/popup.h"


namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t s32(uint32_t v) { return static_cast<int32_t>(v); }
int32_t times(int32_t a, int32_t b) { return s32(u32(a) * u32(b)); }
int32_t minus(int32_t a, int32_t b) { return s32(u32(a) - u32(b)); }
bool yes(uint32_t al) { return static_cast<uint8_t>(al) != 0; }

int32_t index_of(const Map m, int32_t x, int32_t y) {
	return s32((u32(times(m.width() >> 1, y)) + ((u32(x) & 0xffff) >> 1)) & 0xffff);
}

bool multiplayer(rc::Cpu& c, uint32_t depth) { return yes(static_cast<uint32_t>(civ3::direct_at<civ3::net::is_multiplayer>(c, depth))); }

int32_t default_citizen(const rc::Cpu& c) { return the_scenario(c).default_citizen(); }
int32_t citizen_kinds(const rc::Cpu& c) { return the_scenario(c).citizen_count(); }
biq::Citizen citizen_kind(const rc::Cpu& c, int32_t t) {
	return civ3::the_scenario(c).citizens()[u32(t)];
}

bool is_specialist(rc::Cpu& c, uint32_t depth, Citizen z) {
	return yes(static_cast<uint32_t>(civ3::direct_at<civ3::citizens::is_specialist>(c, depth, civ3::Citizen(c, z.addr))));
}

// Whether the city's owner knows the advance that the citizen kind needs.
bool can_be(rc::Cpu& c, uint32_t depth, City city, int32_t t) {
	return direct_at<players::has_tech>(c, depth, player(c, city.owner()), citizen_kind(c, t).required_tech());
}

// The citizen of slot `k` of the city's, or none.
Citizen citizen_at(rc::Cpu& c, City city, int32_t k) { return {c, city.citizens().object(k)}; }

// The first citizen who works the tile `index`, of those who neither
// resist nor specialize, or none.
Citizen worker_of(rc::Cpu& c, uint32_t depth, City city, int32_t index) {
	for (int32_t k = 0; k <= city.citizens().last(); ++k) {
		const Citizen z = citizen_at(c, city, k);
		if (!z || z.status() || is_specialist(c, depth, z)) continue;
		if (z.tile() == u32(index)) return z;
	}
	return {c, 0};
}

// The citizen who works the tile `index` let go of it: the first one of
// all whose tile it is, the tile no longer worked, and the city's yields
// recomputed (by `recompute`) where one did. Whether one did.
template <class F> bool let_go(rc::Cpu& c, uint32_t depth, City city, int32_t index, F recompute) {
	for (int32_t k = 0; k <= city.citizens().last(); ++k) {
		const Citizen z = citizen_at(c, city, k);
		if (!z || z.tile() != u32(index)) continue;
		z.tile() = 0;
		civ3::direct_at<civ3::cities::set_tile_worked>(c, depth, civ3::City(c, city.addr), index, false);
		recompute();
		return true;
	}
	return false;
}

// The food the city's citizens eat and its surplus, then its other yields
// and its happiness, after a citizen's kind changed: what its tiles give
// in disorder (status bit 1), else its size less the citizens counted by
// `resisting`, times the food per citizen.
template <class F> void recompute_after_kind(rc::Cpu& c, uint32_t depth, City city, F resisting) {
	if (city.status() & City::civil_disorder) {
		city.yields()[City::food_eaten] = city.tile_yields()[0];
	} else {
		const int32_t size = city.population().size();
		city.yields()[City::food_eaten] =
		    times(minus(size, resisting()), civ3::the_scenario(c).rules().food_per_citizen());
	}
	city.yields()[City::food_surplus] = minus(city.tile_yields()[0], city.yields()[City::food_eaten]);
	direct_at<cities::recompute_production>(c, depth, city);
	direct_at<cities::recompute_commerce>(c, depth, city);
	direct_at<cities::recompute_happiness>(c, depth, city);
}

// A citizen made of kind `t`: a specialist's mood where it is not the
// default kind.
void set_kind(rc::Cpu& c, Citizen z, int32_t t) {
	z.worker_type() = t;
	if (t != default_citizen(c)) z.mood() = Citizen::specialist;
}

// The question whether the player takes the citizens over from the
// governor, a game popup at `at` (CANCELGOVCITIZENS): its choice.
int32_t ask_governor(rc::Cpu& c, uint32_t depth, GamePopup popup) {
	construct_game_popup(c, depth, popup);
	popup.popup().set_script_text_at(c, depth, script_path(c).addr,
		::source_literals::str_cancel_governor_citizens.ptr(), -1, 0, 0, 0);
	const int32_t chosen = direct_at<popup_show>(c, depth, popup.popup(), 0, 0);
	destroy_game_popup(c, depth, popup);
	return chosen;
}

constexpr uint32_t governs_citizens = 1;

} // namespace

void city_toggle_tile(rc::Cpu& c, City city, int32_t index) {
	// The tile's offset, locals whose addresses the original passes on.
	constexpr uint32_t depth = 0x26d8;
	const Frame frame(c);
	const Local<int32_t> dx = frame.local<int32_t>(0x26c4), dy = frame.local<int32_t>(0x26c8);
	const Map m = the_map(c);
	direct_at<map::neighbor_offset>(c, depth, index, dx.ptr(), dy.ptr());
	const int32_t x = direct_at<map::wrap_x>(c, depth, m, int32_t{city.x()} + dx);
	const int32_t y = direct_at<map::wrap_y>(c, depth, m, int32_t{city.y()} + dy);
	if (x < 0 || x >= m.width() || y < 0 || y >= m.height()) return;
	if (city.governor() & governs_citizens) {
		if (!multiplayer(c, depth) && ask_governor(c, depth, frame.local<GamePopup>(0x26c0)) == 1) return;
		city.governor() &= ~governs_citizens;
	}
	if (index == 0) {
		city.assign_citizens_at(c, depth, 1);
		return;
	}
	const Tile tile = direct_at<map::tile>(c, depth, m, index_of(m, x, y));
	if (tile.city_area() == city.id()) {
		const Citizen worker = worker_of(c, depth, city, index);
		civ3::direct_at<civ3::cities::make_specialist>(c, depth, civ3::City(c, city.addr),
			civ3::Citizen(c, worker.addr), -1);
		return;
	}
	if (direct_at<map::tile>(c, depth, m, index_of(m, x, y)).city_area() != -1) return;
	if (!direct_at<cities::controls_tile>(c, depth, city, index, true)) return;
	if (city.population().specialists() == 0) {
		const int32_t spare = s32(static_cast<uint32_t>(city.worst_worked_tile_at(c, depth)));
		if (spare == 0) return;
		let_go(c, depth, city, spare, [&] { civ3::direct_at<civ3::cities::recompute_food_and_yields>(c, depth,
			civ3::City(c, city.addr)); });
	} else {
		civ3::direct_at<civ3::cities::reset_specialists>(c, depth, civ3::City(c, city.addr), 1, -1);
	}
	civ3::direct_at<civ3::cities::start_working_tile>(c, depth, civ3::City(c, city.addr), index);
}

bool city_cycle_specialist_type(rc::Cpu& c, City city, int32_t, int32_t, Citizen citizen, uint32_t form) {
	constexpr uint32_t depth = 0x26dc;
	if (!is_specialist(c, depth, citizen)) return false;
	if (city.governor() & governs_citizens) {
		const GamePopup popup = civ3::Frame(c).local<GamePopup>(0x26c0);
		construct_game_popup(c, depth, popup);
		popup.popup().set_script_text_at(c, depth, script_path(c).addr,
		::source_literals::str_cancel_governor_citizens.ptr(), -1, 0, 0, 0);
		if (direct_at<popup_show>(c, depth, popup.popup(), 0, 0) == 1) {
			destroy_game_popup(c, depth, popup);
			return false;
		}
		if (!multiplayer(c, depth)) city.governor() &= ~governs_citizens;
		destroy_game_popup(c, depth, popup);
	}
	for (int32_t k = 0; k < citizen_kinds(c) - 1; ++k) {
		const int32_t kinds = citizen_kinds(c);
		// At least two kinds, as the loop runs.
		const int32_t t = s32(u32(citizen.worker_type()) + u32(k) + 1) % kinds;
		if (t == default_citizen(c) || !can_be(c, depth, city, t)) continue;
		if (multiplayer(c, depth)) {
			direct_at<net::send_specialist_type>(c, depth, the_mp_object(c), citizen.index(), city.id(), t);
			return true;
		}
		citizen.worker_type() = t;
		if (t != default_citizen(c)) citizen.mood() = Citizen::specialist;
		recompute_after_kind(c, depth, city, [&] {
			int32_t resisting = 0;
			for (int32_t i = 0; i <= city.citizens().last(); ++i) {
				const Citizen z = citizen_at(c, city, i);
				if (z && z.status()) ++resisting;
			}
			return resisting;
		});
		::civ3::Window(c, form).refresh_at(c, depth);
		return true;
	}
	return false;
}

void city_citizen_menu(rc::Cpu& c, City city, int32_t x, int32_t y, Citizen citizen, bool offer) {
	// The context menu, a local whose address the original passes on.
	constexpr uint32_t depth = 0x21e0;
	const ContextMenu menu = civ3::Frame(c).local<ContextMenu>(0x21c0);
	enum : int32_t { convert = 6, draft = 7 };
	const auto label = [&](uint32_t at) {
		return direct_at<engine::text_buffer_check_ptr>(c, depth, the_text_buffer(c),
			text_labels(c)[at / sizeof(uint32_t)].get());
	};
	const auto recompute_food = [&] {
		civ3::direct_at<civ3::cities::update_food_consumption>(c, depth, civ3::City(c, city.addr));
		direct_at<cities::recompute_production>(c, depth, city);
		direct_at<cities::recompute_commerce>(c, depth, city);
		direct_at<cities::recompute_happiness>(c, depth, city);
	};
	const auto add = [&](int32_t id, gaddr<char> text) {
		direct_at<context_menu_add_item>(c, depth, menu, id, text.as<int8_t>(), false, 0);
	};
	direct_at<context_menu_construct>(c, depth, menu);
	const Popup popup = deref(c, direct_at<get_popup_form>(c, depth));
	direct_at<context_menu_create>(c, depth, menu, 0u);
	int32_t items = 0;
	if (offer && citizen.status() == 0) {
		add(convert, label(labels::convert_to_specialist));
		items = 1;
	}
	if (yes(static_cast<uint32_t>(civ3::direct_at<civ3::cities::can_draft>(c, depth, civ3::City(c, city.addr),
		civ3::Citizen(c, citizen.addr))))) {
		add(draft, label(labels::draft_citizen));
		++items;
	}
	const auto done = [&] { direct_at<context_menu_destruct>(c, depth, menu); };
	if (items == 0) return done();
	direct_at<context_menu_open>(c, depth, menu, x, y, 0);
	const int32_t row = direct_at<context_menu_chosen>(c, depth, menu);
	const int32_t chosen = row < ContextMenu::capacity && row >= 0 ? menu.items()[u32(row)].id().get() : -1;
	if (chosen == draft) {
		if (multiplayer(c, depth))
			direct_at<net::send_city_citizens>(c, depth, the_mp_object(c), city.id(), ~0u, ~0u, ~0u, 0);
		else
			civ3::direct_at<civ3::cities::draft>(c, depth, civ3::City(c, city.addr));
		return done();
	}
	if (chosen != convert) return done();
	civ3::direct_at<civ3::ui::popup_clear_choices>(c, depth, civ3::Popup(c, popup.addr), 0x40, 0);
	direct_at<popup_set_title>(c, depth, popup, label(labels::select_specialist).as<const char>());
	for (int32_t t = 0; t < citizen_kinds(c); ++t) {
		if (citizen.worker_type() == t || default_citizen(c) == t || !can_be(c, depth, city, t)) continue;
		direct_at<popup_add_choice>(c, depth, popup.choices(), gaddr<const char>(citizen_kind(c, t).name().addr), t);
	}
	const int32_t kind = direct_at<popup_show>(c, depth, popup, 0, 0);
	if (kind < 0) return done();
	if (is_specialist(c, depth, citizen)) {
		if (multiplayer(c, depth)) {
			direct_at<net::send_city_citizens>(c, depth, the_mp_object(c), city.id(), kind, citizen.index(), ~0u, 1);
			return done();
		}
		set_kind(c, citizen, kind);
		recompute_after_kind(c, depth, city,
		                     [&] { return s32(static_cast<uint32_t>(civ3::direct_at<civ3::cities::resisting_citizens>(c, depth,
		    civ3::City(c, city.addr), -1))); });
		return done();
	}
	const int32_t spare = s32(static_cast<uint32_t>(city.worst_worked_tile_at(c, depth)));
	const Citizen worker = worker_of(c, depth, city, spare);
	if (!worker) return done();
	const bool network = multiplayer(c, depth);
	if (worker.addr == citizen.addr) {
		if (network)
			direct_at<net::send_city_citizens>(c, depth, the_mp_object(c), city.id(), kind, ~0u, worker.index(), 0);
		else
			civ3::direct_at<civ3::cities::make_specialist>(c, depth, civ3::City(c, city.addr),
				civ3::Citizen(c, worker.addr), kind);
		return done();
	}
	if (network) {
		direct_at<net::send_city_citizens>(c, depth, the_mp_object(c), city.id(), kind, citizen.index(), worker.index(),
		                                   0);
		return done();
	}
	const int32_t freed = int32_t{citizen.tile()};
	if (freed) let_go(c, depth, city, freed, recompute_food);
	civ3::direct_at<civ3::cities::make_specialist>(c, depth, civ3::City(c, city.addr),
		civ3::Citizen(c, citizen.addr), kind);
	if (const int32_t other = int32_t{worker.tile()}) let_go(c, depth, city, other, recompute_food);
	for (int32_t k = 0; k <= city.citizens().last(); ++k) {
		const Citizen z = citizen_at(c, city, k);
		if (!z || z.status() || is_specialist(c, depth, z) || z.tile()) continue;
		z.tile() = static_cast<uint8_t>(freed);
		civ3::direct_at<civ3::cities::set_tile_worked>(c, depth, civ3::City(c, city.addr), freed, true);
		civ3::direct_at<civ3::cities::recompute_food_and_yields>(c, depth, civ3::City(c, city.addr));
		break;
	}
	return done();
}

} // namespace civ3::ui

CIV3_ADAPTER(city_toggle_tile, civ3::ui::city_toggle_tile);
CIV3_ADAPTER(city_cycle_specialist_type, civ3::ui::city_cycle_specialist_type);
CIV3_ADAPTER(city_citizen_menu, civ3::ui::city_citizen_menu);
