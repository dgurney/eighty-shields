// The handlers of the network game's received messages of players and of
// the screens' state (civ3/include/civ3/net/received.h).

#include "civ3/net/received.h"
#include "civ3/net/state.h"
#include "civ3/net/senders.h"

#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/palace.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/game/unit.h"
#include "civ3/game/victory.h"
#include "civ3/ui/main_screen.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

namespace civ3::net {

namespace {

// Whether the player is in the game: its id's bit of Game::player_bits, the
// test the handlers make with the player's id, not its index.
bool in_game(Player* p) { return (the_game().player_bits >> (static_cast<uint32_t>(p->id) & 31) & 1) != 0; }

} // namespace

} // namespace civ3::net

void civ3::MpObject::receive_preferences(net::PreferencesMessage* message) {
	player(civ3::game_state, message->player)->repeat_unit_production = message->set;
}

void civ3::MpObject::receive_research(net::ResearchMessage* message) {
	player(civ3::game_state, message->player)->research_bulbs = message->bulbs;
}

void civ3::MpObject::receive_diplomacy(net::DiplomacyMessage* message) {
	uint32_t& contact = player(civ3::game_state, message->player)->contact[message->other];
	if (message->clear) contact &= ~message->bits;
	else contact |= message->bits;
}

void civ3::MpObject::receive_palace(net::PalaceMessage* message) {
	Palace* palace = &the_palaces()[message->player];
	palace->levels_built = message->levels_built;
	palace->achievements = message->achievements;
	palace->levels_offered = message->levels_offered;
	palace->built = message->built;
	for (uint32_t k = 0; k < 32; ++k) palace->parts[k] = message->parts[k];
}

void civ3::MpObject::receive_unit_status(net::UnitStatusMessage* message) {
	Unit* unit = find_unit(&the_unit_list(), message->unit);
	if (unit) unit->status |= message->bits;
}

void civ3::MpObject::receive_contacts(net::ContactsMessage* message) {
	// Each dword cleared and then or'ed with the message's, which sets it.
	for (uint32_t p = 0; p < net::ContactsMessage::taken; ++p) {
		for (uint32_t k = 0; k < net::ContactsMessage::taken; ++k) {
			uint32_t& contact = player(civ3::game_state, p)->contact[k];
			contact = 0;
			contact |= message->contact[p][k];
		}
	}
}

void civ3::MpObject::receive_abandon_city(net::AbandonCityMessage* message) {
	net::MpAbandons* abandons = &net::the_mp_abandons();
	const int32_t id = message->city;
	for (uint32_t k = 0; k < net::MpAbandons::count; ++k)
		if (abandons->city[k] == id) return;
	for (uint32_t k = 0; k < net::MpAbandons::count; ++k) {
		if (abandons->city[k] != -1) continue;
		abandons->city[k] = id;
		abandons->player[k] = message->player;
		// The steps: its size level and one, the level inlined
		// (cities::size_level, 0x00427540); where the city list does not
		// hold the city they stay as they were.
		City* city = find_city(&the_city_list(), id);
		if (city) {
			const int32_t size = city->population.size;
			const int32_t town = the_scenario().rules.city_level_max_size[0];
			const int32_t metropolis = the_scenario().rules.city_level_max_size[1];
			abandons->steps[k] = (size > metropolis ? 2 : size > town ? 1 : 0) + 1;
		}
		return;
	}
}

void civ3::MpObject::receive_request_end(net::MessageHead*) {
	MpObject* self = this;
	if (self->end_requested) return;
	self->end_requested = 1;
	victory::check(civ3::game_state, true);
}

void civ3::MpObject::receive_run_game(net::RunGameMessage* message) {
	player(civ3::game_state, message->player)->run_unit_orders(civ3::game_state, false);
}

void civ3::MpObject::receive_wake_transported(net::WakeTransportedMessage* message) {
	const int32_t id = message->transport;
	if (find_unit(&the_unit_list(), id)) the_main_screen().wake_transported(id);
}

void civ3::MpObject::receive_check_elimination(net::CheckEliminationMessage* message) {
	MpObject* self = this;
	if (!net::in_game(player(civ3::game_state, message->player))) return;
	self->elimination_step = self->step;
	player(civ3::game_state, message->player)->check_elimination(civ3::game_state, -1, 0, true);
}

void civ3::MpObject::receive_queue_add(net::QueueAddMessage* message) {
	City* city = find_city(&the_city_list(), message->city);
	if (city) city->queue_add(message->type, message->id, message->index, true);
}

void civ3::MpObject::receive_landmass_rally(net::LandmassRallyMessage* message) {
	City* city = find_city(&the_city_list(), message->city);
	if (!city) return;
	city->set_landmass_rally(civ3::game_state, message->x, message->y);
}

void civ3::MainScreen::set_debug_unit(int32_t player, int32_t type, int32_t experience) {
	MainScreen* self = this;
	self->debug_player = player;
	self->debug_type = type;
	self->debug_experience = experience;
}

