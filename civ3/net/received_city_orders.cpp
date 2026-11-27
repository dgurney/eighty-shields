// The handlers of the network game's received messages of cities'
// production, queues and citizens (civ3/include/civ3/net/received.h).

#include "civ3/net/screen_views.h"
#include "civ3/engine/native/startup.h"
#include "civ3/net/layer_globals.h"
#include "civ3/ui/main_screen.h"
#include "civ3/game/scenario.h"
#include "civ3/net/received.h"

#include "civ3/game/city.h"
#include "civ3/game/id_list.h"
#include "civ3/game/player.h"
#include "civ3/ui/advisor_spaceship.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/controls.h"

namespace civ3::net {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

City city_of(int32_t id) { return find_city(the_city_list(), id); }

// Whether the screen's window is shown: a view of a class that begins with
// its window, or a pointer to one.
template <class V> bool shown(V screen) {
	return civ3::engine::window_shown(screen.template as<Window>()) != 0;
}
template <class V> bool shown(gaddr<V> screen) { return shown(Window(screen.template as<Window>())); }

// A citizen of the city by its index in the city's citizens, or none.
Citizen citizen_of(City city, int32_t index) { return {city.citizens().object(index).as<Citizen>()}; }

} // namespace

void receive_production(MpObject, ProductionMessage message) {
	const City city = city_of(message.city());
	if (!city) return;
	const int32_t type = message.type(), id = message.id();
	if ((type == City::unit && cities::can_build_unit(city, id, true, 1, 0u)) ||
	    (type == City::improvement && cities::can_build_improvement(city, id, 1u)))
		cities::set_production(city, type, id, 1u);
	const CityForm form = screens::city_form();
	if (!shown(form)) {
		net_globals::map_redraw() = 1;
		return;
	}
	ui::city_form_list_refresh(form.production_list());
	const City shown_city(form.city());
	if (shown_city.order().type() == City::unit) ui::city_form_load_unit_art(form, shown_city.order().id().get());
	ui::window_refresh(form.as<Form>());
}

void receive_queue_set(MpObject, QueueSetMessage message) {
	const City city = city_of(message.city());
	if (city)
		cities::queue_set(city, message.type().get(), message.id().get(), message.row().get(), message.add().get());
	if (city.owner() != civ3::the_main_screen().screen_player()) return;
	const CityForm form = screens::city_form();
	if (shown(form))
		ui::city_form_queue_changed(form, message.type().get(), message.id().get(), u32(message.add()), message.selected().get());
}

void receive_city_citizens(MpObject, CityCitizensMessage message) {
	const City city = city_of(message.city());
	if (!city) return;
	const int32_t kind = message.specialist();
	if (message.citizen() == -1) {
		if (message.worker() == -1) cities::draft(city);
		else cities::make_specialist(city, citizen_of(city, message.worker()), kind);
		return;
	}
	if (message.worker() == -1) {
		const Citizen z = citizen_of(city, message.citizen());
		z.worker_type() = kind;
		if (kind != civ3::the_scenario().default_citizen()) z.mood() = 4;
		cities::recompute_food_and_yields(city);
		return;
	}
	const Citizen z = citizen_of(city, message.citizen());
	const Citizen other = citizen_of(city, message.worker());
	const int32_t tile = z.tile();
	cities::stop_working_tile(city, tile);
	cities::make_specialist(city, z, message.specialist().get());
	cities::stop_working_tile(city, int32_t{other.tile()});
	cities::start_working_tile(city, tile);
}

void receive_clear_queue(MpObject, ClearQueueMessage message) {
	const City city = city_of(message.city());
	if (!city) return;
	while (city.queue_count() > 0) cities::queue_set(city, 0, -1, 0, 0);
}

void receive_spaceship_choice(MpObject, SpaceshipChoiceMessage message) {
	const City city = city_of(message.city());
	if (!city) return;
	const int32_t choice = message.choice();
	if (choice == SpaceshipChoiceMessage::show_city) {
		if (message.player() != civ3::the_main_screen().screen_player()) return;
		ui::spaceship_screen_close(screens::spaceship_screen());
		engine::window_show(the_main_screen().as<Window>());
		cities::zoom_to(city, 0);
		return;
	}
	if (choice != SpaceshipChoiceMessage::build_now && choice != SpaceshipChoiceMessage::build_next &&
	    choice != SpaceshipChoiceMessage::build_last)
		return;
	const int32_t part = message.part();
	// The part built in this city, by the choice.
	const auto build = [&] {
		if (choice == SpaceshipChoiceMessage::build_now) cities::set_production(city, City::improvement, part, 1u);
		else
			cities::queue_add(city, City::improvement, part, choice == SpaceshipChoiceMessage::build_next ? 0 : -1, true);
	};
	// The part taken from the other city: out of its queue's entry, or for
	// entry 0 from its production, which the next of its queue takes over,
	// or the AI's choice where its queue is empty. The list's look-up gives
	// none for -1 as the original's test of it does.
	const City other = city_of(message.other());
	if (other) {
		const int32_t entry = message.entry();
		if (entry != 0) {
			cities::queue_set(other, City::improvement, part, entry - 1, 0);
		} else if (!cities::next_in_queue(other)) {
			other.ai_set_production(0);
			if (choice != SpaceshipChoiceMessage::build_last) {
				build();
				return;
			}
		}
	}
	build();
}

void receive_capture_city(MpObject, CaptureCityMessage message) {
	const City city = city_of(message.city());
	if (city) players::do_capture_city(player(u32(message.player())), city, false, true);
}

} // namespace civ3::net

