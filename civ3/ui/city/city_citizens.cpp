// A city's citizens as the city screen and the domestic advisor change them:
// a tile of its area worked or let go, a specialist's type cycled, and a
// citizen's menu (made a specialist, or drafted). In a network game the
// changes go to the host as messages instead. While the governor manages
// the citizens (the city's governor bit 1), the player is asked to take
// them over first.

#include "civ3/engine/files.h"
#include "civ3/net/state.h"
#include "civ3/engine/state.h"
#include "civ3/engine/text.h"
#include "civ3/ui/popup.h"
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
#include "civ3/game/biq/civilization.h"
#include "civ3/engine/snippets.h"
#include "civ3/ui/scenario_art.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

namespace civ3::ui {

namespace {

int32_t default_citizen() { return the_scenario().default_citizen(); }
int32_t citizen_kinds() { return the_scenario().citizen_count(); }
biq::Citizen citizen_kind(int32_t t) {
	return civ3::the_scenario().citizens()[t];
}

bool is_specialist(Citizen z) {
	return (static_cast<uint8_t>(static_cast<uint32_t>(civ3::citizens::is_specialist(z))) != 0);
}

// Whether the city's owner knows the advance that the citizen kind needs.
bool can_be(City city, int32_t t) {
	return players::has_tech(player(city.owner()), citizen_kind(t).required_tech());
}

// The citizen of slot `k` of the city's, or none.
Citizen citizen_at(City city, int32_t k) { return {city.citizens().object(k).as<Citizen>()}; }

// The first citizen who works the tile `index`, of those who neither
// resist nor specialize, or none.
Citizen worker_of(City city, int32_t index) {
	for (int32_t k = 0; k <= city.citizens().last(); ++k) {
		const Citizen z = citizen_at(city, k);
		if (!z || z.status() || is_specialist(z)) continue;
		if (z.tile() == static_cast<uint32_t>(index)) return z;
	}
	return Citizen::none();
}

// The citizen who works the tile `index` let go of it: the first one of
// all whose tile it is, the tile no longer worked, and the city's yields
// recomputed (by `recompute`) where one did. Whether one did.
template <class F> bool let_go(City city, int32_t index, F recompute) {
	for (int32_t k = 0; k <= city.citizens().last(); ++k) {
		const Citizen z = citizen_at(city, k);
		if (!z || z.tile() != static_cast<uint32_t>(index)) continue;
		z.tile() = 0;
		civ3::cities::set_tile_worked(city, index, false);
		recompute();
		return true;
	}
	return false;
}

// The food the city's citizens eat and its surplus, then its other yields
// and its happiness, after a citizen's kind changed: what its tiles give
// in disorder (status bit 1), else its size less the citizens counted by
// `resisting`, times the food per citizen.
template <class F> void recompute_after_kind(City city, F resisting) {
	if (city.status() & City::civil_disorder) {
		city.yields()[City::food_eaten] = city.tile_yields()[0];
	} else {
		const int32_t size = city.population().size();
		city.yields()[City::food_eaten] =
		    (size - resisting()) * civ3::the_scenario().rules().food_per_citizen();
	}
	city.yields()[City::food_surplus] = city.tile_yields()[0] - city.yields()[City::food_eaten];
	cities::recompute_production(city);
	cities::recompute_commerce(city);
	cities::recompute_happiness(city);
}

// A citizen made of kind `t`: a specialist's mood where it is not the
// default kind.
void set_kind(Citizen z, int32_t t) {
	z.worker_type() = t;
	if (t != default_citizen()) z.mood() = Citizen::specialist;
}

// The question whether the player takes the citizens over from the
// governor, a game popup at `at` (CANCELGOVCITIZENS): its choice.
int32_t ask_governor(GamePopup popup) {
	construct_game_popup(popup);
	popup.popup().set_script_text(script_path().ptr(), ::source_literals::str_cancel_governor_citizens.ptr(), -1, 0, 0, 0);
	const int32_t chosen = popup_show(popup.popup(), 0, 0);
	destroy_game_popup(popup);
	return chosen;
}

constexpr uint32_t governs_citizens = 1;

} // namespace

void city_toggle_tile(City city, int32_t index) {
	civ3::storage_t<GamePopup> game_popup_storage{};
	// The tile's offset, locals whose addresses the original passes on.

	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage), dy = civ3::local_view<int32_t>(dy_storage);
	const Map m = the_map();
	map::neighbor_offset(index, dx.ptr(), dy.ptr());
	const int32_t x = map::wrap_x(m, int32_t{city.x()} + dx);
	const int32_t y = map::wrap_y(m, int32_t{city.y()} + dy);
	if (x < 0 || x >= m.width() || y < 0 || y >= m.height()) return;
	if (city.governor() & governs_citizens) {
		if (!civ3::net::is_multiplayer() && ask_governor(civ3::local_view<GamePopup>(game_popup_storage)) == 1) return;
		city.governor() &= ~governs_citizens;
	}
	if (index == 0) {
		city.assign_citizens(1);
		return;
	}
	const Tile tile = civ3::map::tile_at(m, x, y);
	if (tile.city_area() == city.id()) {
		const Citizen worker = worker_of(city, index);
		civ3::cities::make_specialist(city, worker, -1);
		return;
	}
	if (civ3::map::tile_at(m, x, y).city_area() != -1) return;
	if (!cities::controls_tile(city, index, true)) return;
	if (city.population().specialists() == 0) {
		const int32_t spare = static_cast<int32_t>(static_cast<uint32_t>(city.worst_worked_tile()));
		if (spare == 0) return;
		let_go(city, spare, [&] { civ3::cities::recompute_food_and_yields(city); });
	} else {
		civ3::cities::reset_specialists(city, 1, -1);
	}
	civ3::cities::start_working_tile(city, index);
}

bool city_cycle_specialist_type(City city, int32_t, int32_t, Citizen citizen, Window form) {
	if (!is_specialist(citizen)) return false;
	if (city.governor() & governs_citizens) {
		civ3::storage_t<GamePopup> popup_storage{};
		const GamePopup popup = civ3::local_view<GamePopup>(popup_storage);
		construct_game_popup(popup);
		popup.popup().set_script_text(script_path().ptr(), ::source_literals::str_cancel_governor_citizens.ptr(), -1, 0, 0, 0);
		if (popup_show(popup.popup(), 0, 0) == 1) {
			destroy_game_popup(popup);
			return false;
		}
		if (!civ3::net::is_multiplayer()) city.governor() &= ~governs_citizens;
		destroy_game_popup(popup);
	}
	for (int32_t k = 0; k < citizen_kinds() - 1; ++k) {
		const int32_t kinds = citizen_kinds();
		// At least two kinds, as the loop runs.
		const int32_t t = static_cast<int32_t>(static_cast<uint32_t>(citizen.worker_type()) + static_cast<uint32_t>(k) + 1) % kinds;
		if (t == default_citizen() || !can_be(city, t)) continue;
		if (civ3::net::is_multiplayer()) {
			net::send_specialist_type(the_mp_object(), citizen.index(), city.id(), t);
			return true;
		}
		citizen.worker_type() = t;
		if (t != default_citizen()) citizen.mood() = Citizen::specialist;
		recompute_after_kind(city, [&] {
			int32_t resisting = 0;
			for (int32_t i = 0; i <= city.citizens().last(); ++i) {
				const Citizen z = citizen_at(city, i);
				if (z && z.status()) ++resisting;
			}
			return resisting;
		});
		form.refresh();
		return true;
	}
	return false;
}

void city_citizen_menu(City city, int32_t x, int32_t y, Citizen citizen, bool offer) {
	// The context menu, a local whose address the original passes on.
	civ3::storage_t<ContextMenu> menu_storage{};
	const ContextMenu menu = civ3::local_view<ContextMenu>(menu_storage);
	enum : int32_t { convert = 6, draft = 7 };
	const auto label = [&](uint32_t at) {
		return engine::text_buffer_check_ptr(the_text_buffer(), text_labels()[at / sizeof(uint32_t)].get());
	};
	const auto recompute_food = [&] {
		civ3::cities::update_food_consumption(city);
		cities::recompute_production(city);
		cities::recompute_commerce(city);
		cities::recompute_happiness(city);
	};
	const auto add = [&](int32_t id, gaddr<char> text) {
		context_menu_add_item(menu, id, text.as<int8_t>(), false, civ3::Sprite::none());
	};
	context_menu_construct(menu);
	const Popup popup = deref(get_popup_form());
	context_menu_create(menu, nullptr);
	int32_t items = 0;
	if (offer && citizen.status() == 0) {
		add(convert, label(labels::convert_to_specialist));
		items = 1;
	}
	if ((static_cast<uint8_t>(static_cast<uint32_t>(civ3::cities::can_draft(city, citizen))) != 0)) {
		add(draft, label(labels::draft_citizen));
		++items;
	}
	const auto done = [&] { context_menu_destruct(menu); };
	if (items == 0) return done();
	context_menu_open(menu, x, y, 0);
	const int32_t row = context_menu_chosen(menu);
	const int32_t chosen = row < ContextMenu::capacity && row >= 0 ? menu.items()[row].id().get() : -1;
	if (chosen == draft) {
		if (civ3::net::is_multiplayer())
			net::send_city_citizens(the_mp_object(), city.id(), ~0u, ~0u, ~0u, 0);
		else
			civ3::cities::draft(city);
		return done();
	}
	if (chosen != convert) return done();
	civ3::ui::popup_clear_choices(popup, 0x40, 0);
	popup_set_title(popup, label(labels::select_specialist).as<const char>());
	for (int32_t t = 0; t < citizen_kinds(); ++t) {
		if (citizen.worker_type() == t || default_citizen() == t || !can_be(city, t)) continue;
		popup_add_choice(popup.choices(), citizen_kind(t).name().ptr().as<const char>(), t);
	}
	const int32_t kind = popup_show(popup, 0, 0);
	if (kind < 0) return done();
	if (is_specialist(citizen)) {
		if (civ3::net::is_multiplayer()) {
			net::send_city_citizens(the_mp_object(), city.id(), kind, citizen.index(), ~0u, 1);
			return done();
		}
		set_kind(citizen, kind);
		recompute_after_kind(city, [&] { return static_cast<int32_t>(static_cast<uint32_t>(civ3::cities::resisting_citizens(city, -1))); });
		return done();
	}
	const int32_t spare = static_cast<int32_t>(static_cast<uint32_t>(city.worst_worked_tile()));
	const Citizen worker = worker_of(city, spare);
	if (!worker) return done();
	const bool network = civ3::net::is_multiplayer();
	if (worker == citizen) {
		if (network)
			net::send_city_citizens(the_mp_object(), city.id(), kind, ~0u, worker.index(), 0);
		else
			civ3::cities::make_specialist(city, worker, kind);
		return done();
	}
	if (network) {
		net::send_city_citizens(the_mp_object(), city.id(), kind, citizen.index(), worker.index(), 0);
		return done();
	}
	const int32_t freed = int32_t{citizen.tile()};
	if (freed) let_go(city, freed, recompute_food);
	civ3::cities::make_specialist(city, citizen, kind);
	if (const int32_t other = int32_t{worker.tile()}) let_go(city, other, recompute_food);
	for (int32_t k = 0; k <= city.citizens().last(); ++k) {
		const Citizen z = citizen_at(city, k);
		if (!z || z.status() || is_specialist(z) || z.tile()) continue;
		z.tile() = static_cast<uint8_t>(freed);
		civ3::cities::set_tile_worked(city, freed, true);
		civ3::cities::recompute_food_and_yields(city);
		break;
	}
	return done();
}

// The citizen's tip (0x004abce0): its kind's name and its nation's in the
// citizens' art's template of its mood, or a specialist's.
void citizen_set_tip(Citizen z) {
	constexpr int32_t specialist_template = 4;
	constexpr uint32_t none = 0xFFFFFFFFu;
	z.tip().bytes()[0] = 0;
	const auto ctzn = civ3::the_scenario().citizens()[z.worker_type()];
	civ3::engine::text_param_string(0, ctzn.name().ptr(), static_cast<int32_t>(none), static_cast<int32_t>(none));
	const uint32_t q = static_cast<uint32_t>(civ3::biq::civilization::player(civ3::the_scenario().civilizations()[z.race()]));
	const gaddr<char> formal = civ3::players::civ_formal_name(civ3::player(q));
	civ3::engine::text_param_string(1, formal, static_cast<int32_t>(none), static_cast<int32_t>(none));
	const int32_t k = z.worker_type() != the_scenario().default_citizen() ? specialist_template : z.mood().get();
	civ3::engine::process_text_snippet(the_citizen_art().description_templates()[k].ptr(), z.tip().ptr());
}

} // namespace civ3::ui
