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

City city_of(rc::Cpu& c, int32_t id) { return find_city(the_city_list(c), id); }

// Whether the screen's window is shown: a view of a class that begins with
// its window, or a pointer to one.
template <class V> bool shown(rc::Cpu& c, V screen) {
	return civ3::direct<civ3::engine::window_shown>(c, screen.template as<Window>()) != 0;
}
template <class V> bool shown(rc::Cpu& c, gaddr<V> screen) { return shown(c, Window(c, screen.template as<Window>())); }

// A citizen of the city by its index in the city's citizens, or none.
Citizen citizen_of(rc::Cpu& c, City city, int32_t index) { return {c, city.citizens().object(index).as<Citizen>()}; }

} // namespace

void receive_production(rc::Cpu& c, MpObject, ProductionMessage message) {
	const City city = city_of(c, message.city());
	if (!city) return;
	const int32_t type = message.type(), id = message.id();
	if ((type == City::unit && direct<cities::can_build_unit>(c, city, id, true, 1, 0u)) ||
	    (type == City::improvement && direct<cities::can_build_improvement>(c, city, id, 1u)))
		direct<cities::set_production>(c, city, type, id, 1u);
	const CityForm form = screens::city_form(c);
	if (!shown(c, form)) {
		net_globals::map_redraw(c) = 1;
		return;
	}
	direct<ui::city_form_list_refresh>(c, form.production_list());
	const City shown_city(c, form.city());
	if (shown_city.order().type() == City::unit) direct<ui::city_form_load_unit_art>(c, form, shown_city.order().id().get());
	direct<ui::window_refresh>(c, form.as<Form>());
}

void receive_queue_set(rc::Cpu& c, MpObject, QueueSetMessage message) {
	const City city = city_of(c, message.city());
	if (city)
		direct<cities::queue_set>(c, city, message.type().get(), message.id().get(), message.row().get(),
		                          message.add().get());
	if (city.owner() != civ3::the_main_screen(c).screen_player()) return;
	const CityForm form = screens::city_form(c);
	if (shown(c, form))
		direct<ui::city_form_queue_changed>(c, form, message.type().get(), message.id().get(), u32(message.add()),
		                                    message.selected().get());
}

void receive_city_citizens(rc::Cpu& c, MpObject, CityCitizensMessage message) {
	const City city = city_of(c, message.city());
	if (!city) return;
	const int32_t kind = message.specialist();
	if (message.citizen() == -1) {
		if (message.worker() == -1) direct<cities::draft>(c, city);
		else direct<cities::make_specialist>(c, city, citizen_of(c, city, message.worker()), kind);
		return;
	}
	if (message.worker() == -1) {
		const Citizen z = citizen_of(c, city, message.citizen());
		z.worker_type() = kind;
		if (kind != civ3::the_scenario(c).default_citizen()) z.mood() = 4;
		direct<cities::recompute_food_and_yields>(c, city);
		return;
	}
	const Citizen z = citizen_of(c, city, message.citizen());
	const Citizen other = citizen_of(c, city, message.worker());
	const int32_t tile = z.tile();
	direct<cities::stop_working_tile>(c, city, tile);
	direct<cities::make_specialist>(c, city, z, message.specialist().get());
	direct<cities::stop_working_tile>(c, city, int32_t{other.tile()});
	direct<cities::start_working_tile>(c, city, tile);
}

void receive_clear_queue(rc::Cpu& c, MpObject, ClearQueueMessage message) {
	const City city = city_of(c, message.city());
	if (!city) return;
	while (city.queue_count() > 0) direct<cities::queue_set>(c, city, 0, -1, 0, 0);
}

void receive_spaceship_choice(rc::Cpu& c, MpObject, SpaceshipChoiceMessage message) {
	const City city = city_of(c, message.city());
	if (!city) return;
	const int32_t choice = message.choice();
	if (choice == SpaceshipChoiceMessage::show_city) {
		if (message.player() != civ3::the_main_screen(c).screen_player()) return;
		direct<ui::spaceship_screen_close>(c, screens::spaceship_screen(c));
		direct<engine::window_show>(c, the_main_screen(c).as<Window>());
		direct<cities::zoom_to>(c, city, 0);
		return;
	}
	if (choice != SpaceshipChoiceMessage::build_now && choice != SpaceshipChoiceMessage::build_next &&
	    choice != SpaceshipChoiceMessage::build_last)
		return;
	const int32_t part = message.part();
	// The part built in this city, by the choice.
	const auto build = [&] {
		if (choice == SpaceshipChoiceMessage::build_now) direct<cities::set_production>(c, city, City::improvement, part, 1u);
		else
			direct<cities::queue_add>(c, city, City::improvement, part, choice == SpaceshipChoiceMessage::build_next ? 0 : -1,
			                          true);
	};
	// The part taken from the other city: out of its queue's entry, or for
	// entry 0 from its production, which the next of its queue takes over,
	// or the AI's choice where its queue is empty. The list's look-up gives
	// none for -1 as the original's test of it does.
	const City other = city_of(c, message.other());
	if (other) {
		const int32_t entry = message.entry();
		if (entry != 0) {
			direct<cities::queue_set>(c, other, City::improvement, part, entry - 1, 0);
		} else if (!direct<cities::next_in_queue>(c, other)) {
			other.ai_set_production(c, 0);
			if (choice != SpaceshipChoiceMessage::build_last) {
				build();
				return;
			}
		}
	}
	build();
}

void receive_capture_city(rc::Cpu& c, MpObject, CaptureCityMessage message) {
	const City city = city_of(c, message.city());
	if (city) direct<players::do_capture_city>(c, player(c, u32(message.player())), city, false, true);
}

} // namespace civ3::net

CIV3_ADAPTER(mp_receive_production, civ3::net::receive_production);
CIV3_ADAPTER(mp_receive_queue_set, civ3::net::receive_queue_set);
CIV3_ADAPTER(mp_receive_city_citizens, civ3::net::receive_city_citizens);
CIV3_ADAPTER(mp_receive_clear_queue, civ3::net::receive_clear_queue);
CIV3_ADAPTER(mp_receive_spaceship_choice, civ3::net::receive_spaceship_choice);
CIV3_ADAPTER(mp_receive_capture_city, civ3::net::receive_capture_city);
