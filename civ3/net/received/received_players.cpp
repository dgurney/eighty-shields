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
bool in_game(Player p) { return (the_game().player_bits() >> (static_cast<uint32_t>(p.id()) & 31) & 1) != 0; }

} // namespace

void receive_preferences(MpObject, PreferencesMessage message) {
	player(message.player()).repeat_unit_production() = message.set().get();
}

void receive_research(MpObject, ResearchMessage message) {
	player(message.player()).research_bulbs() = message.bulbs().get();
}

void receive_diplomacy(MpObject, DiplomacyMessage message) {
	Field<uint32_t> contact = player(message.player()).contact()[message.other()];
	if (message.clear()) contact &= ~message.bits().get();
	else contact |= message.bits().get();
}

void receive_palace(MpObject, PalaceMessage message) {
	const Palace palace = the_palaces()[message.player()];
	palace.levels_built() = message.levels_built().get();
	palace.achievements() = message.achievements().get();
	palace.levels_offered() = message.levels_offered().get();
	palace.built() = message.built().get();
	for (uint32_t k = 0; k < 32; ++k) palace.parts()[k] = message.parts()[k].get();
}

void receive_unit_status(MpObject, UnitStatusMessage message) {
	const Unit unit = find_unit(the_unit_list(), message.unit());
	if (unit) unit.status() |= message.bits().get();
}

void receive_contacts(MpObject, ContactsMessage message) {
	// Each dword cleared and then or'ed with the message's, which sets it.
	for (uint32_t p = 0; p < ContactsMessage::taken; ++p) {
		for (uint32_t k = 0; k < ContactsMessage::taken; ++k) {
			Field<uint32_t> contact = player(p).contact()[k];
			contact = 0;
			contact |= message.contact()[p][k].get();
		}
	}
}

void receive_abandon_city(MpObject, AbandonCityMessage message) {
	const MpAbandons abandons = the_mp_abandons();
	const int32_t id = message.city();
	for (uint32_t k = 0; k < MpAbandons::count; ++k)
		if (abandons.city()[k] == id) return;
	for (uint32_t k = 0; k < MpAbandons::count; ++k) {
		if (abandons.city()[k] != -1) continue;
		abandons.city()[k] = id;
		abandons.player()[k] = message.player().get();
		// The steps: its size level and one, the level inlined
		// (cities::size_level, 0x00427540); where the city list does not
		// hold the city they stay as they were.
		const City city = find_city(the_city_list(), id);
		if (city) {
			const int32_t size = city.population().size();
			const int32_t town = the_scenario().rules().city_level_max_size()[0];
			const int32_t metropolis = the_scenario().rules().city_level_max_size()[1];
			abandons.steps()[k] = (size > metropolis ? 2 : size > town ? 1 : 0) + 1;
		}
		return;
	}
}

void receive_request_end(MpObject self, MessageHead) {
	if (self.end_requested()) return;
	self.end_requested() = 1;
	victory::check(true);
}

void receive_run_game(MpObject, RunGameMessage message) {
	players::run_unit_orders(player(message.player()), false);
}

void receive_wake_transported(MpObject, WakeTransportedMessage message) {
	const int32_t id = message.transport();
	if (find_unit(the_unit_list(), id)) ui::main_screen_wake_transported(the_main_screen(), id);
}

void receive_check_elimination(MpObject self, CheckEliminationMessage message) {
	if (!in_game(player(message.player()))) return;
	self.elimination_step() = self.step().get();
	players::check_elimination(player(message.player()), -1, 0, true);
}

void receive_queue_add(MpObject, QueueAddMessage message) {
	const City city = find_city(the_city_list(), message.city());
	if (city) cities::queue_add(city, message.type().get(), message.id().get(), message.index().get(), true);
}

void receive_landmass_rally(MpObject, LandmassRallyMessage message) {
	const City city = find_city(the_city_list(), message.city());
	if (!city) return;
	cities::set_landmass_rally(city, message.x().get(), message.y().get());
}

} // namespace civ3::net

namespace civ3::ui {

void main_screen_set_debug_unit(MainScreen self, int32_t player, int32_t type, int32_t experience) {
	self.debug_player() = player;
	self.debug_type() = type;
	self.debug_experience() = experience;
}

} // namespace civ3::ui

