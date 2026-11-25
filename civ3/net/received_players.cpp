// The handlers of the network game's received messages of players and of
// the screens' state (civ3/include/civ3/net/received.h).

#include "civ3/net/received.h"

#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/palace.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/game/unit.h"
#include "civ3/game/victory.h"
#include "civ3/ui/main_screen.h"

namespace civ3::net {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// Whether the player is in the game: its id's bit of Game::player_bits, the
// test the handlers make with the player's id, not its index.
bool in_game(const rc::Cpu& c, Player p) { return (the_game(c).player_bits() >> (u32(p.id()) & 31) & 1) != 0; }

} // namespace

void receive_preferences(rc::Cpu& c, MpObject, PreferencesMessage message) {
	player(c, u32(message.player())).repeat_unit_production() = message.set().get();
}

void receive_research(rc::Cpu& c, MpObject, ResearchMessage message) {
	player(c, u32(message.player())).research_bulbs() = message.bulbs().get();
}

void receive_diplomacy(rc::Cpu& c, MpObject, DiplomacyMessage message) {
	Field<uint32_t> contact = player(c, u32(message.player())).contact()[u32(message.other())];
	if (message.clear()) contact &= ~message.bits().get();
	else contact |= message.bits().get();
}

void receive_palace(rc::Cpu& c, MpObject, PalaceMessage message) {
	const Palace palace = the_palaces(c)[u32(message.player())];
	palace.levels_built() = message.levels_built().get();
	palace.achievements() = message.achievements().get();
	palace.levels_offered() = message.levels_offered().get();
	palace.built() = message.built().get();
	for (uint32_t k = 0; k < 32; ++k) palace.parts()[k] = message.parts()[k].get();
}

void receive_unit_status(rc::Cpu& c, MpObject, UnitStatusMessage message) {
	const Unit unit = find_unit(the_unit_list(c), message.unit());
	if (unit) unit.status() |= message.bits().get();
}

void receive_contacts(rc::Cpu& c, MpObject, ContactsMessage message) {
	// Each dword cleared and then or'ed with the message's, which sets it.
	for (uint32_t p = 0; p < ContactsMessage::taken; ++p) {
		for (uint32_t k = 0; k < ContactsMessage::taken; ++k) {
			Field<uint32_t> contact = player(c, p).contact()[k];
			contact = 0;
			contact |= message.contact()[p][k].get();
		}
	}
}

void receive_abandon_city(rc::Cpu& c, MpObject, AbandonCityMessage message) {
	const MpAbandons abandons = the_mp_abandons(c);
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
		const City city = find_city(the_city_list(c), id);
		if (city) {
			const int32_t size = city.population().size();
			const int32_t town = the_scenario(c).rules().city_level_max_size()[0];
			const int32_t metropolis = the_scenario(c).rules().city_level_max_size()[1];
			abandons.steps()[k] = (size > metropolis ? 2 : size > town ? 1 : 0) + 1;
		}
		return;
	}
}

void receive_request_end(rc::Cpu& c, MpObject self, MessageHead) {
	if (self.end_requested()) return;
	self.end_requested() = 1;
	direct<victory::check>(c, true);
}

void receive_run_game(rc::Cpu& c, MpObject, RunGameMessage message) {
	direct<players::run_unit_orders>(c, player(c, u32(message.player())), false);
}

void receive_wake_transported(rc::Cpu& c, MpObject, WakeTransportedMessage message) {
	const int32_t id = message.transport();
	if (find_unit(the_unit_list(c), id)) direct<ui::main_screen_wake_transported>(c, the_main_screen(c), id);
}

void receive_check_elimination(rc::Cpu& c, MpObject self, CheckEliminationMessage message) {
	if (!in_game(c, player(c, u32(message.player())))) return;
	self.elimination_step() = self.step().get();
	direct<players::check_elimination>(c, player(c, u32(message.player())), -1, 0, true);
}

void receive_queue_add(rc::Cpu& c, MpObject, QueueAddMessage message) {
	const City city = find_city(the_city_list(c), message.city());
	if (city) direct<cities::queue_add>(c, city, message.type().get(), message.id().get(), message.index().get(), true);
}

void receive_landmass_rally(rc::Cpu& c, MpObject, LandmassRallyMessage message) {
	const City city = find_city(the_city_list(c), message.city());
	if (!city) return;
	// The words pushed as the original's loads leave their registers: x's
	// above the message's address's upper half, y's above the city's list
	// item's (0x0047a620..0x0047a629).
	const uint32_t item = city.item_vtable().addr;
	const uint32_t x = (message.addr & 0xffff0000u) | static_cast<uint16_t>(message.x().get());
	const uint32_t y = (item & 0xffff0000u) | static_cast<uint16_t>(message.y().get());
	direct<cities::set_landmass_rally>(c, city, static_cast<int32_t>(x), static_cast<int32_t>(y));
}

} // namespace civ3::net

namespace civ3::ui {

void main_screen_set_debug_unit(rc::Cpu&, MainScreen self, int32_t player, int32_t type, int32_t experience) {
	self.debug_player() = player;
	self.debug_type() = type;
	self.debug_experience() = experience;
}

} // namespace civ3::ui

CIV3_ADAPTER(mp_receive_preferences, civ3::net::receive_preferences);
CIV3_ADAPTER(mp_receive_research, civ3::net::receive_research);
CIV3_ADAPTER(mp_receive_diplomacy, civ3::net::receive_diplomacy);
CIV3_ADAPTER(mp_receive_palace, civ3::net::receive_palace);
CIV3_ADAPTER(mp_receive_unit_status, civ3::net::receive_unit_status);
CIV3_ADAPTER(mp_receive_contacts, civ3::net::receive_contacts);
CIV3_ADAPTER(mp_receive_abandon_city, civ3::net::receive_abandon_city);
CIV3_ADAPTER(mp_receive_request_end, civ3::net::receive_request_end);
CIV3_ADAPTER(mp_receive_run_game, civ3::net::receive_run_game);
CIV3_ADAPTER(mp_receive_wake_transported, civ3::net::receive_wake_transported);
CIV3_ADAPTER(mp_receive_check_elimination, civ3::net::receive_check_elimination);
CIV3_ADAPTER(mp_receive_queue_add, civ3::net::receive_queue_add);
CIV3_ADAPTER(mp_receive_landmass_rally, civ3::net::receive_landmass_rally);
CIV3_ADAPTER(main_screen_set_debug_unit, civ3::ui::main_screen_set_debug_unit);
