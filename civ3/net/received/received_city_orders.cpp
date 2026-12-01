// The handlers of the network game's received messages of cities'
// production, queues and citizens (civ3/include/civ3/net/received.h).

#include "civ3/net/screens.h"
#include "civ3/net/senders.h"
#include "civ3/engine/startup.h"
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
#include "civ3/ui/state.h"
#include "civ3/game/state.h"

namespace civ3::net {

namespace {

// A citizen of the city by its index in the city's citizens, or none.
Citizen* citizen_of(City* city, int32_t index) { return static_cast<Citizen*>(city->citizens.object(index)); }

} // namespace

} // namespace civ3::net

void civ3::MpObject::receive_production(net::ProductionMessage* message) {
	City* city = civ3::find_city(civ3::game_state, message->city);
	if (!city) return;
	const int32_t type = message->type, id = message->id;
	if ((type == City::unit && city->can_build_unit(civ3::game_state, id, true, 1, 0u)) ||
	    (type == City::improvement && city->can_build_improvement(civ3::game_state, id, 1u)))
		city->set_production(civ3::game_state, type, id, 1u);
	CityForm* form = &the_city_form();
	if (!civ3::engine::is_window_shown(form)) {
		map_redraw() = 1;
		return;
	}
	form->production_list.city_refresh();
	City* shown_city(form->city);
	if (shown_city->order.type == City::unit) form->load_unit_art(shown_city->order.id);
	ui::window_refresh(static_cast<Form*>(form));
}

void civ3::MpObject::receive_queue_set(net::QueueSetMessage* message) {
	City* city = civ3::find_city(civ3::game_state, message->city);
	if (city)
		city->queue_set(message->type, message->id, message->row, message->add);
	if (city->owner != civ3::the_main_screen().screen_player) return;
	CityForm* form = &the_city_form();
	if (civ3::engine::is_window_shown(form))
		form->queue_changed(message->type, message->id, static_cast<uint32_t>(message->add), message->selected);
}

void civ3::MpObject::receive_city_citizens(net::CityCitizensMessage* message) {
	City* city = civ3::find_city(civ3::game_state, message->city);
	if (!city) return;
	const int32_t kind = message->specialist;
	if (message->citizen == -1) {
		if (message->worker == -1) city->draft(civ3::game_state);
		else city->make_specialist(civ3::game_state, net::citizen_of(city, message->worker), kind);
		return;
	}
	if (message->worker == -1) {
		Citizen* z = net::citizen_of(city, message->citizen);
		z->worker_type = kind;
		if (kind != civ3::the_scenario().default_citizen) z->mood = 4;
		city->recompute_food_and_yields(civ3::game_state);
		return;
	}
	Citizen* z = net::citizen_of(city, message->citizen);
	Citizen* other = net::citizen_of(city, message->worker);
	const int32_t tile = z->tile;
	city->stop_working_tile(civ3::game_state, tile);
	city->make_specialist(civ3::game_state, z, message->specialist);
	city->stop_working_tile(civ3::game_state, int32_t{other->tile});
	city->start_working_tile(civ3::game_state, tile);
}

void civ3::MpObject::receive_clear_queue(net::ClearQueueMessage* message) {
	City* city = civ3::find_city(civ3::game_state, message->city);
	if (!city) return;
	while (city->queue_count > 0) city->queue_set(0, -1, 0, 0);
}

void civ3::MpObject::receive_spaceship_choice(net::SpaceshipChoiceMessage* message) {
	City* city = civ3::find_city(civ3::game_state, message->city);
	if (!city) return;
	const int32_t choice = message->choice;
	if (choice == net::SpaceshipChoiceMessage::show_city) {
		if (message->player != civ3::the_main_screen().screen_player) return;
		the_spaceship_screen().close_screen();
		static_cast<Window*>(&the_main_screen())->Window::show();
		city->zoom_to(0);
		return;
	}
	if (choice != net::SpaceshipChoiceMessage::build_now && choice != net::SpaceshipChoiceMessage::build_next &&
	    choice != net::SpaceshipChoiceMessage::build_last)
		return;
	const int32_t part = message->part;
	// The part built in this city, by the choice.
	const auto build = [&] {
		if (choice == net::SpaceshipChoiceMessage::build_now) city->set_production(civ3::game_state, City::improvement, part, 1u);
		else
			city->queue_add(City::improvement, part, choice == net::SpaceshipChoiceMessage::build_next ? 0 : -1, true);
	};
	// The part taken from the other city: out of its queue's entry, or for
	// entry 0 from its production, which the next of its queue takes over,
	// or the AI's choice where its queue is empty. The list's look-up gives
	// none for -1 as the original's test of it does.
	City* other = civ3::find_city(civ3::game_state, message->other);
	if (other) {
		const int32_t entry = message->entry;
		if (entry != 0) {
			other->queue_set(City::improvement, part, entry - 1, 0);
		} else if (!other->next_in_queue(civ3::game_state)) {
			other->ai_set_production(civ3::game_state, 0);
			if (choice != net::SpaceshipChoiceMessage::build_last) {
				build();
				return;
			}
		}
	}
	build();
}

void civ3::MpObject::receive_capture_city(net::CaptureCityMessage* message) {
	City* city = civ3::find_city(civ3::game_state, message->city);
	if (city) player(civ3::game_state, message->player)->do_capture_city(civ3::game_state, city, false, true);
}

