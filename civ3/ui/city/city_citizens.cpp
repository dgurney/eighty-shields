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
#include "civ3/globals.h"
#include "civ3/exe_names.h"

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

int32_t default_citizen() { return the_scenario().default_citizen; }
int32_t citizen_kinds() { return the_scenario().citizen_count; }
biq::Citizen* citizen_kind(int32_t t) {
	return &civ3::the_scenario().citizens[t];
}

bool is_specialist(Citizen* z) {
	return (static_cast<uint8_t>(static_cast<uint32_t>(z->is_specialist(civ3::game_state))) != 0);
}

// Whether the city's owner knows the advance that the citizen kind needs.
bool can_be(City* city, int32_t t) {
	return player(civ3::game_state, city->owner)->has_tech(civ3::game_state, citizen_kind(t)->required_tech);
}

// The citizen of slot `k` of the city's, or none.
Citizen* citizen_at(City* city, int32_t k) { return static_cast<Citizen*>(city->citizens.object(k)); }

// The first citizen who works the tile `index`, of those who neither
// resist nor specialize, or none.
Citizen* worker_of(City* city, int32_t index) {
	for (int32_t k = 0; k <= city->citizens.last; ++k) {
		Citizen* z = citizen_at(city, k);
		if (!z || z->status || is_specialist(z)) continue;
		if (z->tile == static_cast<uint32_t>(index)) return z;
	}
	return nullptr;
}

// The citizen who works the tile `index` let go of it: the first one of
// all whose tile it is, the tile no longer worked, and the city's yields
// recomputed (by `recompute`) where one did. Whether one did.
template <class F> bool let_go(City* city, int32_t index, F recompute) {
	for (int32_t k = 0; k <= city->citizens.last; ++k) {
		Citizen* z = citizen_at(city, k);
		if (!z || z->tile != static_cast<uint32_t>(index)) continue;
		z->tile = 0;
		city->set_tile_worked(civ3::game_state, index, false);
		recompute();
		return true;
	}
	return false;
}

// The food the city's citizens eat and its surplus, then its other yields
// and its happiness, after a citizen's kind changed: what its tiles give
// in disorder (status bit 1), else its size less the citizens counted by
// `resisting`, times the food per citizen.
template <class F> void recompute_after_kind(City* city, F resisting) {
	if (city->status & City::civil_disorder) {
		city->yields[City::food_eaten] = city->tile_yields[0];
	} else {
		const int32_t size = city->population.size;
		city->yields[City::food_eaten] =
		    (size - resisting()) * civ3::the_scenario().rules.food_per_citizen;
	}
	city->yields[City::food_surplus] = city->tile_yields[0] - city->yields[City::food_eaten];
	city->recompute_production(civ3::game_state);
	city->recompute_commerce(civ3::game_state);
	city->recompute_happiness(civ3::game_state);
}

// A citizen made of kind `t`: a specialist's mood where it is not the
// default kind.
void set_kind(Citizen* z, int32_t t) {
	z->worker_type = t;
	if (t != default_citizen()) z->mood = Citizen::specialist;
}

// The question whether the player takes the citizens over from the
// governor, a game popup of the caller's frame (CANCELGOVCITIZENS): its
// choice.
int32_t ask_governor() {
	ZeroFilled<GamePopup> popup_storage;
	GamePopup* popup = popup_storage.get();
	popup->set_script_text(script_path().ptr(), ::source_literals::str_cancel_governor_citizens.ptr(), -1, 0, 0, 0);
	return popup->show(0, 0);
}

constexpr uint32_t governs_citizens = 1;

} // namespace

void city_toggle_tile(City* city, int32_t index) {
	// The tile's offset, locals whose addresses the original passes on.

	int32_t dy_storage{};
	int32_t dx_storage{};
	int32_t& dx = dx_storage, &dy = dy_storage;
	Map* m = &the_map();
	map::neighbor_offset(index, &dx, &dy);
	const int32_t x = m->wrap_x(int32_t{city->x} + dx);
	const int32_t y = m->wrap_y(int32_t{city->y} + dy);
	if (x < 0 || x >= m->width || y < 0 || y >= m->height) return;
	if (city->governor & governs_citizens) {
		if (!civ3::net::is_multiplayer() && ask_governor() == 1) return;
		city->governor &= ~governs_citizens;
	}
	if (index == 0) {
		city->assign_citizens(civ3::game_state, 1);
		return;
	}
	Tile* tile = m->tile_at(civ3::game_state, x, y);
	if (tile->city_area == city->id) {
		Citizen* worker = worker_of(city, index);
		city->make_specialist(civ3::game_state, worker, -1);
		return;
	}
	if (m->tile_at(civ3::game_state, x, y)->city_area != -1) return;
	if (!city->controls_tile(civ3::game_state, index, true)) return;
	if (city->population.specialists == 0) {
		const int32_t spare = static_cast<int32_t>(static_cast<uint32_t>(city->worst_worked_tile(civ3::game_state)));
		if (spare == 0) return;
		let_go(city, spare, [&] { city->recompute_food_and_yields(civ3::game_state); });
	} else {
		city->reset_specialists(civ3::game_state, 1, -1);
	}
	city->start_working_tile(civ3::game_state, index);
}

bool city_cycle_specialist_type(City* city, int32_t, int32_t, Citizen* citizen, Window* form) {
	if (!is_specialist(citizen)) return false;
	if (city->governor & governs_citizens) {
		ZeroFilled<GamePopup> popup_storage;
		GamePopup* popup = popup_storage.get();
		popup->set_script_text(script_path().ptr(), ::source_literals::str_cancel_governor_citizens.ptr(), -1, 0, 0, 0);
		if (popup->show(0, 0) == 1) return false;
		if (!civ3::net::is_multiplayer()) city->governor &= ~governs_citizens;
	}
	for (int32_t k = 0; k < citizen_kinds() - 1; ++k) {
		const int32_t kinds = citizen_kinds();
		// At least two kinds, as the loop runs.
		const int32_t t = static_cast<int32_t>(static_cast<uint32_t>(citizen->worker_type) + static_cast<uint32_t>(k) + 1) % kinds;
		if (t == default_citizen() || !can_be(city, t)) continue;
		if (civ3::net::is_multiplayer()) {
			the_mp_object().MpObject::send_specialist_type(citizen->index, city->id, t);
			return true;
		}
		citizen->worker_type = t;
		if (t != default_citizen()) citizen->mood = Citizen::specialist;
		recompute_after_kind(city, [&] {
			int32_t resisting = 0;
			for (int32_t i = 0; i <= city->citizens.last; ++i) {
				Citizen* z = citizen_at(city, i);
				if (z && z->status) ++resisting;
			}
			return resisting;
		});
		form->refresh();
		return true;
	}
	return false;
}

void city_citizen_menu(City* city, int32_t x, int32_t y, Citizen* citizen, bool offer) {
	// The context menu, a local whose address the original passes on.
	ZeroFilled<ContextMenu> menu_storage;
	ContextMenu* menu = menu_storage.get();
	enum : int32_t { convert = 6, draft = 7 };
	const auto label = [&](uint32_t at) {
		return the_text_buffer().check_ptr(text_labels()[at / sizeof(uint32_t)]);
	};
	const auto recompute_food = [&] {
		city->update_food_consumption(civ3::game_state);
		city->recompute_production(civ3::game_state);
		city->recompute_commerce(civ3::game_state);
		city->recompute_happiness(civ3::game_state);
	};
	const auto add = [&](int32_t id, char* text) {
		menu->add_item(id, reinterpret_cast<int8_t*>(text), false, nullptr);
	};
	Popup* popup = static_cast<Popup*>(get_popup_form());
	menu->create_menu(nullptr);
	int32_t items = 0;
	if (offer && citizen->status == 0) {
		add(convert, label(labels::convert_to_specialist));
		items = 1;
	}
	if ((static_cast<uint8_t>(static_cast<uint32_t>(city->can_draft(civ3::game_state, citizen))) != 0)) {
		add(draft, label(labels::draft_citizen));
		++items;
	}
	if (items == 0) return;
	menu->run_at(x, y, 0);
	const int32_t row = menu->get_chosen();
	const int32_t chosen = row < ContextMenu::capacity && row >= 0 ? menu->items[row].id : -1;
	if (chosen == draft) {
		if (civ3::net::is_multiplayer())
			the_mp_object().MpObject::send_city_citizens(city->id, ~0u, ~0u, ~0u, 0);
		else
			city->draft(civ3::game_state);
		return;
	}
	if (chosen != convert) return;
	popup->clear_choices(0x40, 0);
	popup->set_title(static_cast<const char*>(label(labels::select_specialist)));
	for (int32_t t = 0; t < citizen_kinds(); ++t) {
		if (citizen->worker_type == t || default_citizen() == t || !can_be(city, t)) continue;
		popup->choices()->add_choice(static_cast<const char*>(citizen_kind(t)->name.ptr()), t);
	}
	const int32_t kind = popup->show(0, 0);
	if (kind < 0) return;
	if (is_specialist(citizen)) {
		if (civ3::net::is_multiplayer()) {
			the_mp_object().MpObject::send_city_citizens(city->id, kind, citizen->index, ~0u, 1);
			return;
		}
		set_kind(citizen, kind);
		recompute_after_kind(city, [&] { return static_cast<int32_t>(static_cast<uint32_t>(city->resisting_citizens(-1))); });
		return;
	}
	const int32_t spare = static_cast<int32_t>(static_cast<uint32_t>(city->worst_worked_tile(civ3::game_state)));
	Citizen* worker = worker_of(city, spare);
	if (!worker) return;
	const bool network = civ3::net::is_multiplayer();
	if (worker == citizen) {
		if (network)
			the_mp_object().MpObject::send_city_citizens(city->id, kind, ~0u, worker->index, 0);
		else
			city->make_specialist(civ3::game_state, worker, kind);
		return;
	}
	if (network) {
		the_mp_object().MpObject::send_city_citizens(city->id, kind, citizen->index, worker->index, 0);
		return;
	}
	const int32_t freed = int32_t{citizen->tile};
	if (freed) let_go(city, freed, recompute_food);
	city->make_specialist(civ3::game_state, citizen, kind);
	if (const int32_t other = int32_t{worker->tile}) let_go(city, other, recompute_food);
	for (int32_t k = 0; k <= city->citizens.last; ++k) {
		Citizen* z = citizen_at(city, k);
		if (!z || z->status || is_specialist(z) || z->tile) continue;
		z->tile = static_cast<uint8_t>(freed);
		city->set_tile_worked(civ3::game_state, freed, true);
		city->recompute_food_and_yields(civ3::game_state);
		break;
	}
}

// The citizen's tip (0x004abce0): its kind's name and its nation's in the
// citizens' art's template of its mood, or a specialist's.
void citizen_set_tip(Citizen* z) {
	constexpr int32_t specialist_template = 4;
	constexpr uint32_t none = 0xFFFFFFFFu;
	z->tip[0] = 0;
	auto& ctzn = civ3::the_scenario().citizens[z->worker_type];
	civ3::engine::text_param_string(0, ctzn.name.ptr(), static_cast<int32_t>(none), static_cast<int32_t>(none));
	const uint32_t q = static_cast<uint32_t>(civ3::the_scenario().civilizations[z->race].player(civ3::game_state));
	char* const formal = civ3::player(civ3::game_state, q)->civ_formal_name(civ3::game_state);
	civ3::engine::text_param_string(1, formal, static_cast<int32_t>(none), static_cast<int32_t>(none));
	const int32_t k = z->worker_type != the_scenario().default_citizen ? specialist_template : z->mood;
	civ3::engine::process_text_snippet(the_citizen_art().description_templates[k].ptr(), z->tip.ptr());
}

} // namespace civ3::ui
