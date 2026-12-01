// The held messages' switch (civ3/include/civ3/net/received.h): a held
// message handed to its kind's handler once its step has come, or handled
// here where the original's switch does it inline.

#include "civ3/net/screens.h"
#include "civ3/net/state.h"
#include "civ3/net/senders.h"
#include "civ3/engine/audio.h"
#include "civ3/text.h"
#include "civ3/net/layer_globals.h"
#include "civ3/net/mp_object.h"
#include "civ3/net/mp_setup.h"
#include "civ3/globals.h"
#include "civ3/exe_names.h"
#include "civ3/net/poll.h"

namespace {
namespace source_literals {

CIV3_STRING(str_saves_folder, "\\Saves\\");

} // namespace source_literals
} // namespace

#include "civ3/net/received.h"

#include "civ3/game/city.h"
#include "civ3/game/fighter.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/save.h"
#include "civ3/game/territory.h"
#include "civ3/game/unit.h"
#include "civ3/net/mp_queries.h"
#include "civ3/ui/city_citizens.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/diplomacy_form.h"
#include "civ3/ui/diplomacy_window.h"
#include "civ3/ui/governor.h"
#include "civ3/ui/main_screen.h"
#include "platform/file.h"
#include "platform/timer.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

namespace civ3::net {

namespace {
// The bytes of a city name message's name that its handler copies, as
// lstrcpynA takes them (its count, 0x0046fa9e).
constexpr uint32_t city_name_copied = 0x18;

// The city screen redrawn where it is shown.
void refresh_city_form() {
	if (civ3::engine::is_window_shown(&the_city_form())) ui::window_refresh(static_cast<Form*>(&the_city_form()));
}

// The unit moved to (x, y), where it is elsewhere.
void move_to(Unit* u, int32_t x, int32_t y) {
	if (u->x != x || u->y != y) u->move(civ3::game_state, x, y);
}

// The handler of a kind, which takes the message as its view.
template <auto Fn, class M> void hand(MpObject* self, MessageHead* m) { (self->*Fn)(reinterpret_cast<M*>(m)); }

// The frame's locals whose addresses the switch passes on: the save's path
// 0x17c below the entry esp (its `sub esp, 0x1c8` and four pushes), and the
// governor's two arrays, 0x1b4 and 0x78 below it.

// The save's path's room: the longest folder GetCurrentDirectoryA gives
// (0x103 characters), "\Saves\" (7) and the message's whole name (0x100
// bytes, which need not end in a NUL), and a NUL. A folder and a name of
// over 0x103 characters together run the original's on over the governor's
// production array above its 0x104 bytes, which this case leaves unused,
// and past that over its caller's frame.
constexpr size_t save_path_room = 0x103 + 7 + 0x100 + 1;

// The save's path (0x29): the current folder, "\Saves\" and the message's
// name, as GetCurrentDirectoryA (0x104 bytes at most, else nothing), the
// original's inlined strcat of the string at 0x00684c64 and its strcat of
// the name give it.
void save_path(civ3::FixedString<save_path_room>& path, std::string_view name) {
	path[0] = 0;
	const std::string folder = platform::file::current_directory();
	if (folder.size() < 0x104) path.assign(folder);
	path.append((::source_literals::str_saves_folder.ptr()));
	path.append(name);
}

// The end of a meeting (0x22, end_audience): the diplomacy screen left
// where it is open, and the marks of a deal's acceptance set.
void end_audience(MpObject* self) {
	if (diplomacy_form_is_open())
		the_diplomacy_form().leave(uint8_t{0});
	self->in_audience = 0;
	the_mp_object().we_have_not_accepted = 1;
	the_mp_object().they_have_not_accepted = 1;
}

} // namespace

} // namespace civ3::net

void civ3::MpObject::handle_message(net::MessageHead* m) {
	MpObject* self = this;
	civ3::FixedString<net::save_path_room> path{};
	switch (m->kind) {
	case net::MessageKind::build_city: net::hand<&MpObject::receive_found_city, net::FoundCityMessage>(self, m); return;
	case net::MessageKind::step: self->MpObject::receive_step(m); return;
	case net::MessageKind::battle: net::hand<&MpObject::receive_battle, net::BattleMessage>(self, m); return;
	case net::MessageKind::unit_moved: {
		Unit* u = civ3::find_unit(civ3::game_state, reinterpret_cast<net::UnitMovedMessage*>(m)->unit);
		if (!u || u->get_opponent(civ3::game_state) != nullptr) return;
		u->start_turn(civ3::game_state);
		u->take_turn(civ3::game_state);
		if (u->damage > 0 && mp_setup::the_mp_setup().game_type == 2 && !u->group_move)
			self->MpObject::send_unit_moved(u, 0);
		return;
	}
	case net::MessageKind::production: net::hand<&MpObject::receive_production, net::ProductionMessage>(self, m); return;
	case net::MessageKind::unit_command: net::hand<&MpObject::receive_unit_command, net::UnitCommandMessage>(self, m); return;
	case net::MessageKind::unit: net::hand<&MpObject::receive_unit, net::UnitMessage>(self, m); return;
	case net::MessageKind::goals: net::hand<&MpObject::receive_goals, net::GoalsMessage>(self, m); return;
	case net::MessageKind::work_tile: {
		net::WorkTileMessage* w = reinterpret_cast<net::WorkTileMessage*>(m);
		City* city = civ3::find_city(civ3::game_state, w->city);
		if (!city) return;
		ui::city_toggle_tile(city, w->tile);
		if (city->owner != civ3::the_main_screen().screen_player) return;
		net::refresh_city_form();
		return;
	}
	case net::MessageKind::unit_wake: net::hand<&MpObject::receive_unit_wake, net::UnitWakeMessage>(self, m); return;
	case net::MessageKind::go_to: net::hand<&MpObject::receive_go_to, net::GoToMessage>(self, m); return;
	case net::MessageKind::rate_change: net::hand<&MpObject::receive_rate_change, net::RateChangeMessage>(self, m); return;
	case net::MessageKind::queue_set: net::hand<&MpObject::receive_queue_set, net::QueueSetMessage>(self, m); return;
	case net::MessageKind::city_name: {
		net::CityNameMessage* n = reinterpret_cast<net::CityNameMessage*>(m);
		City* city = civ3::find_city(civ3::game_state, n->city);
		if (!city) return;
		// lstrcpynA's: at most 0x17 bytes, a byte at a time, and a NUL.
		city->name.assign_capped(n->name.data(), net::city_name_copied);
		ui::window_refresh(static_cast<Form*>(&civ3::the_main_screen()));
		return;
	}
	case net::MessageKind::unit_set_state: net::hand<&MpObject::receive_unit_set_state, net::UnitSetStateMessage>(self, m); return;
	case net::MessageKind::hurry: {
		net::HurryMessage* h = reinterpret_cast<net::HurryMessage*>(m);
		City* city = civ3::find_city(civ3::game_state, h->city);
		if (!city) return;
		city->pay_hurry(civ3::game_state, h->reason);
		net::refresh_city_form();
		return;
	}
	case net::MessageKind::specialist_type: net::hand<&MpObject::receive_specialist_type, net::SpecialistTypeMessage>(self, m); return;
	case net::MessageKind::end_audience: net::end_audience(self); return;
	case net::MessageKind::accept_deal: net::hand<&MpObject::receive_accept_deal, net::AcceptDealMessage>(self, m); return;
	case net::MessageKind::offer: net::hand<&MpObject::receive_offer, net::OfferMessage>(self, m); return;
	case net::MessageKind::deal: net::hand<&MpObject::receive_deal, net::DealMessage>(self, m); return;
	case net::MessageKind::espionage: net::hand<&MpObject::receive_espionage, net::EspionageMessage>(self, m); return;
	case net::MessageKind::unit_target: net::hand<&MpObject::receive_unit_target, net::UnitTargetMessage>(self, m); return;
	case net::MessageKind::unit_order: net::hand<&MpObject::receive_unit_order, net::BombardTileMessage>(self, m); return;
	case net::MessageKind::save_game: {
		net::SaveGameMessage* s = reinterpret_cast<net::SaveGameMessage*>(m);
		net::save_path(path, s->name.view());
		save::save_game(civ3::game_state, path.ptr(), true, reinterpret_cast<const uint8_t*>(&s->guid));
		return;
	}
	case net::MessageKind::start_revolution:
		player(civ3::game_state, reinterpret_cast<net::StartRevolutionMessage*>(m)->player)->start_revolution(civ3::game_state);
		return;
	case net::MessageKind::government: {
		net::GovernmentMessage* g = reinterpret_cast<net::GovernmentMessage*>(m);
		player(civ3::game_state, g->player)->set_government(civ3::game_state, g->government);
		return;
	}
	case net::MessageKind::city_restore_order:
		if (City* city = civ3::find_city(civ3::game_state, reinterpret_cast<net::CityRestoreOrderMessage*>(m)->city)) city->restore_order(civ3::game_state);
		return;
	case net::MessageKind::city_citizens: net::hand<&MpObject::receive_city_citizens, net::CityCitizensMessage>(self, m); return;
	case net::MessageKind::city: {
		City* city = civ3::find_city(civ3::game_state, reinterpret_cast<net::CityMessage*>(m)->city);
		if (!city) return;
		city->do_upkeep(civ3::game_state);
		ui::window_refresh(static_cast<Form*>(&civ3::the_main_screen()));
		self->MpObject::send_city(city->id, 0);
		return;
	}
	case net::MessageKind::upgrade_all: {
		net::UpgradeAllMessage* u = reinterpret_cast<net::UpgradeAllMessage*>(m);
		civ3::net::player_upgrade_all(player(civ3::game_state, u->player), u->unit_type);
		return;
	}
	case net::MessageKind::mobilization: {
		net::MobilizationMessage* v = reinterpret_cast<net::MobilizationMessage*>(m);
		Player* p = player(civ3::game_state, v->player);
		p->mobilized = v->mobilized;
		p->recompute_gains(civ3::game_state);
		return;
	}
	case net::MessageKind::join: net::hand<&MpObject::receive_join, net::JoinMessage>(self, m); return;
	case net::MessageKind::leave_group: {
		net::LeaveGroupMessage* l = reinterpret_cast<net::LeaveGroupMessage*>(m);
		Unit* u = civ3::find_unit(civ3::game_state, l->unit);
		if (!u || !u->group_move) return;
		net::move_to(u, l->x, l->y);
		u->leave_group(civ3::game_state);
		return;
	}
	case net::MessageKind::governor: {
		net::GovernorMessage* g = reinterpret_cast<net::GovernorMessage*>(m);
		// Its two arrays copied into the frame, as Governor::apply takes them.
		int32_t general_storage[14]{};
		auto&& general = general_storage;
		int32_t production_storage[30]{};
		auto&& production = production_storage;
		for (uint32_t k = 0; k < 30; ++k) production[k] = g->production[k];
		for (uint32_t k = 0; k < 14; ++k) general[k] = g->general[k];
		the_governor().apply(g->city, g->player, static_cast<int32_t*>(general), static_cast<int32_t*>(production));
		return;
	}
	case net::MessageKind::air_action: net::hand<&MpObject::receive_air_action, net::AirActionMessage>(self, m); return;
	case net::MessageKind::relation: {
		net::RelationMessage* r = reinterpret_cast<net::RelationMessage*>(m);
		player(civ3::game_state, r->from)->set_relation(static_cast<uint32_t>(r->to), static_cast<uint32_t>(r->which), r->value);
		return;
	}
	case net::MessageKind::end_deals: net::hand<&MpObject::receive_end_deals, net::EndDealsMessage>(self, m); return;
	case net::MessageKind::war: {
		net::WarMessage* w = reinterpret_cast<net::WarMessage*>(m);
		player(civ3::game_state, w->player)->declare_war(civ3::game_state, w->other, 0);
		return;
	}
	case net::MessageKind::bounce_trespassers: {
		net::BounceTrespassersMessage* b = reinterpret_cast<net::BounceTrespassersMessage*>(m);
		player(civ3::game_state, b->player)->bounce_trespassers(civ3::game_state, b->other);
		player(civ3::game_state, b->other)->unknown_db0[b->player] = 0;
		return;
	}
	case net::MessageKind::create_unit: {
		net::CreateUnitMessage* u = reinterpret_cast<net::CreateUnitMessage*>(m);
		MainScreen* screen = &the_main_screen();
		screen->set_debug_unit(u->player, u->type, u->experience);
		screen->create_unit(u->x, u->y);
		keep_cursor() = 1;
		return;
	}
	case net::MessageKind::unit_action: {
		net::UnitActionMessage* a = reinterpret_cast<net::UnitActionMessage*>(m);
		Unit* u = civ3::find_unit(civ3::game_state, a->unit);
		if (!u) return;
		const uint32_t now = platform::timer::milliseconds();
		self->MpObject::queue_animation(u, a->unknown_34, a->other, a->flag, a->action, a->x, a->y, a->flag_b, now, a->target);
		return;
	}
	case net::MessageKind::step_delay: {
		const int32_t type = mp_setup::the_mp_setup().game_type;
		const int32_t who = reinterpret_cast<net::StepDelayMessage*>(m)->player;
		if (type == 1) {
			const int32_t step = self->step;
			the_mp_object().turn_player = who;
			self->progress_from = step;
			const int32_t interval = self->MpObject::step_interval(0);
			self->progress_to = static_cast<int32_t>(static_cast<uint32_t>(step) + static_cast<uint32_t>(interval) * 2);
		} else if (type == 0) {
			the_mp_object().turn_done[who] = 1;
		}
		return;
	}
	case net::MessageKind::despawn: {
		net::DespawnMessage* x = reinterpret_cast<net::DespawnMessage*>(m);
		Unit* u = civ3::find_unit(civ3::game_state, x->unit);
		if (!u || !the_map().in_bounds(u->x, u->y)) return;
		self->MpObject::forget_unit(u->id);
		u->despawn(civ3::game_state, x->player, x->count_loss != 0, x->lose_aircraft_passengers != 0, x->keep_landmass != 0, x->keep_landmass_too != 0, false, false);
		return;
	}
	case net::MessageKind::abandon_city: net::hand<&MpObject::receive_abandon_city, net::AbandonCityMessage>(self, m); return;
	case net::MessageKind::fortify_all: {
		net::FortifyAllMessage* f = reinterpret_cast<net::FortifyAllMessage*>(m);
		if (Unit* u = civ3::find_unit(civ3::game_state, f->unit)) net::move_to(u, f->x, f->y);
		the_main_screen().fortify_all(f->unit);
		return;
	}
	case net::MessageKind::wake_all: {
		net::WakeAllMessage* w = reinterpret_cast<net::WakeAllMessage*>(m);
		if (Unit* u = civ3::find_unit(civ3::game_state, w->unit)) net::move_to(u, w->x, w->y);
		the_main_screen().wake_all(w->unit);
		return;
	}
	case net::MessageKind::unit_name: {
		net::UnitNameMessage* n = reinterpret_cast<net::UnitNameMessage*>(m);
		Unit* u = civ3::find_unit(civ3::game_state, n->unit);
		if (!u) return;
		// The sender's rename field takes 0x38 characters.
		u->name.assign(n->name.view());
		ui::window_refresh(static_cast<Form*>(&civ3::the_main_screen()));
		return;
	}
	case net::MessageKind::city_rally: {
		net::CityRallyMessage* r = reinterpret_cast<net::CityRallyMessage*>(m);
		City* city = civ3::find_city(civ3::game_state, r->city);
		if (!city) return;
		// The tile's words, sign-extended (0x004701df, 0x004701ea).
		city->rally_x = int32_t{static_cast<int16_t>(r->x)};
		city->rally_y = int32_t{static_cast<int16_t>(r->y)};
		return;
	}
	case net::MessageKind::sell_improvement: {
		net::SellImprovementMessage* s = reinterpret_cast<net::SellImprovementMessage*>(m);
		if (City* city = civ3::find_city(civ3::game_state, s->city))
			city->sell_improvement(civ3::game_state, s->building, uint32_t{s->set_status});
		return;
	}
	case net::MessageKind::defensive_bombard: net::hand<&MpObject::receive_defensive_bombard, net::DefensiveBombardMessage>(self, m); return;
	case net::MessageKind::nuke: net::hand<&MpObject::receive_nuke, net::NukeMessage>(self, m); return;
	case net::MessageKind::missile_tile: net::hand<&MpObject::receive_missile_tile, net::MissileTileMessage>(self, m); return;
	case net::MessageKind::missile_bombard: {
		net::MissileBombardMessage* b = reinterpret_cast<net::MissileBombardMessage*>(m);
		if (Unit* u = civ3::find_unit(civ3::game_state, b->unit)) the_fighter().missile_bombard(civ3::game_state, u, b->direction);
		return;
	}
	case net::MessageKind::interception: net::hand<&MpObject::receive_interception, net::InterceptionMessage>(self, m); return;
	case net::MessageKind::intercepted: net::hand<&MpObject::receive_intercepted, net::InterceptedMessage>(self, m); return;
	case net::MessageKind::air_bombard: net::hand<&MpObject::receive_air_bombard, net::AirBombardMessage>(self, m); return;
	case net::MessageKind::airdrop: net::hand<&MpObject::receive_airdrop, net::AirdropMessage>(self, m); return;
	case net::MessageKind::queue_add: net::hand<&MpObject::receive_queue_add, net::QueueAddMessage>(self, m); return;
	case net::MessageKind::expression: net::hand<&MpObject::receive_expression, net::ExpressionMessage>(self, m); return;
	case net::MessageKind::clear_queue: net::hand<&MpObject::receive_clear_queue, net::ClearQueueMessage>(self, m); return;
	case net::MessageKind::preferences: net::hand<&MpObject::receive_preferences, net::PreferencesMessage>(self, m); return;
	case net::MessageKind::un_election: net::hand<&MpObject::receive_un_election, net::UnElectionMessage>(self, m); return;
	case net::MessageKind::un_vote: net::hand<&MpObject::receive_un_vote, net::UnVoteMessage>(self, m); return;
	case net::MessageKind::wake_transported: net::hand<&MpObject::receive_wake_transported, net::WakeTransportedMessage>(self, m); return;
	case net::MessageKind::run_game: net::hand<&MpObject::receive_run_game, net::RunGameMessage>(self, m); return;
	case net::MessageKind::city_owner: net::hand<&MpObject::receive_city_owner, net::CityOwnerMessage>(self, m); return;
	case net::MessageKind::interval: self->interval = reinterpret_cast<net::IntervalMessage*>(m)->interval; return;
	case net::MessageKind::research: net::hand<&MpObject::receive_research, net::ResearchMessage>(self, m); return;
	case net::MessageKind::capture: net::hand<&MpObject::receive_capture, net::CaptureMessage>(self, m); return;
	case net::MessageKind::unlock_technology: net::hand<&MpObject::receive_unlock_technology, net::UnlockTechnologyMessage>(self, m); return;
	case net::MessageKind::clear_deal: self->MpObject::receive_clear_deal(m); return;
	case net::MessageKind::check_elimination: net::hand<&MpObject::receive_check_elimination, net::CheckEliminationMessage>(self, m); return;
	case net::MessageKind::diplomacy: net::hand<&MpObject::receive_diplomacy, net::DiplomacyMessage>(self, m); return;
	case net::MessageKind::pillage: net::hand<&MpObject::receive_pillage, net::PillageMessage>(self, m); return;
	case net::MessageKind::palace: net::hand<&MpObject::receive_palace, net::PalaceMessage>(self, m); return;
	case net::MessageKind::unit_experience: net::hand<&MpObject::receive_unit_experience, net::UnitExperienceMessage>(self, m); return;
	case net::MessageKind::unit_status: net::hand<&MpObject::receive_unit_status, net::UnitStatusMessage>(self, m); return;
	case net::MessageKind::spaceship_choice: net::hand<&MpObject::receive_spaceship_choice, net::SpaceshipChoiceMessage>(self, m); return;
	case net::MessageKind::attack: net::hand<&MpObject::receive_attack, net::AttackMessage>(self, m); return;
	case net::MessageKind::end_deal_item: net::hand<&MpObject::receive_end_deal_item, net::EndDealItemMessage>(self, m); return;
	case net::MessageKind::request_end: self->MpObject::receive_request_end(m); return;
	case net::MessageKind::capture_city: net::hand<&MpObject::receive_capture_city, net::CaptureCityMessage>(self, m); return;
	case net::MessageKind::contacts: net::hand<&MpObject::receive_contacts, net::ContactsMessage>(self, m); return;
	case net::MessageKind::teleport: civ3::engine::engine_noop_argument(m); return;
	case net::MessageKind::landmass_rally: net::hand<&MpObject::receive_landmass_rally, net::LandmassRallyMessage>(self, m); return;
	case net::MessageKind::alliance_peace: net::hand<&MpObject::receive_alliance_peace, net::AlliancePeaceMessage>(self, m); return;
	case net::MessageKind::rebase: net::hand<&MpObject::receive_rebase, net::RebaseMessage>(self, m); return;
	default: return;
	}
}

