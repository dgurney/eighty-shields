// The held messages' switch (civ3/include/civ3/net/received.h): a held
// message handed to its kind's handler once its step has come, or handled
// here where the original's switch does it inline.

#include "civ3/net/screen_views.h"
#include "civ3/net/state.h"
#include "civ3/net/senders.h"
#include "civ3/engine/audio.h"
#include "civ3/text.h"
#include "civ3/net/layer_globals.h"
#include "civ3/net/mp_object.h"
#include "civ3/net/mp_setup.h"
#include "civ3/guest/frame.h"
#include "civ3/guest/override.h"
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

// Whether the screen's window is shown: a view of a class that begins with
// its window, or a pointer to one.

// The city screen redrawn where it is shown.
void refresh_city_form() {
	if (civ3::engine::is_window_shown(&the_city_form())) ui::window_refresh(civ3::cast<Form*>(the_city_form()));
}

// The unit moved to (x, y), where it is elsewhere.
void move_to(Unit* u, int32_t x, int32_t y) {
	if (u->x != x || u->y != y) units::move(u, x, y);
}

// The handler of a kind, which takes the message as its view.
template <auto Fn, class M> void hand(MpObject* self, MessageHead* m) { Fn(self, reinterpret_cast<M*>(m)); }

// The frame's locals whose addresses the switch passes on: the save's path
// 0x17c below the entry esp (its `sub esp, 0x1c8` and four pushes), and the
// governor's two arrays, 0x1b4 and 0x78 below it.

// The save's path's room: its 0x104 bytes, and past them the governor's
// production array (0x78 bytes), which this case leaves unused, up to the
// entry esp. A folder and a name of 0x104 bytes between them run on into
// that array in the original; past it they would end its run.
constexpr size_t save_path_room = 0x104 + 0x78;

// The save's path (0x29): the current folder, "\Saves\" and the message's
// name, as GetCurrentDirectoryA (0x104 bytes at most, else nothing), the
// original's inlined strcat of the string at 0x00684c64 and its strcat of
// the name give it.
void save_path(civ3::FixedString<save_path_room>& path, std::string_view name) {
	path[0] = 0;
	const std::string folder = platform::file::current_directory();
	if (folder.size() < 0x104) path.assign(folder);
	path.append(civ3::chars(::source_literals::str_saves_folder.ptr()));
	path.append(name);
}

// The end of a meeting (0x22, end_audience): the diplomacy screen left
// where it is open, and the marks of a deal's acceptance set.
void end_audience(MpObject* self) {
	if (diplomacy_form_is_open())
		ui::diplomacy_form_leave(&the_diplomacy_form(), uint8_t{0});
	self->in_audience = 0;
	the_mp_object().we_have_not_accepted = 1;
	the_mp_object().they_have_not_accepted = 1;
}

} // namespace

void handle_message(MpObject* self, MessageHead* m) {
	civ3::FixedString<save_path_room> path{};
	switch (m->kind) {
	case MessageKind::build_city: hand<receive_found_city, FoundCityMessage>(self, m); return;
	case MessageKind::step: receive_step(self, m); return;
	case MessageKind::battle: hand<receive_battle, BattleMessage>(self, m); return;
	case MessageKind::unit_moved: {
		Unit* u = civ3::find_unit(civ3::cast<UnitMovedMessage*>(m)->unit);
		if (!u || civ3::units::opponent(u->battle()) != 0) return;
		units::start_turn(u);
		u->take_turn();
		if (u->damage > 0 && mp_setup::the_mp_setup().game_type == 2 && !u->group_move)
			send_unit_moved(self, u, 0);
		return;
	}
	case MessageKind::production: hand<receive_production, ProductionMessage>(self, m); return;
	case MessageKind::unit_command: hand<receive_unit_command, UnitCommandMessage>(self, m); return;
	case MessageKind::unit: hand<receive_unit, UnitMessage>(self, m); return;
	case MessageKind::goals: hand<receive_goals, GoalsMessage>(self, m); return;
	case MessageKind::work_tile: {
		WorkTileMessage* w = civ3::cast<WorkTileMessage*>(m);
		City* city = civ3::find_city(w->city);
		if (!city) return;
		ui::city_toggle_tile(city, w->tile);
		if (city->owner != civ3::the_main_screen().screen_player) return;
		refresh_city_form();
		return;
	}
	case MessageKind::unit_wake: hand<receive_unit_wake, UnitWakeMessage>(self, m); return;
	case MessageKind::go_to: hand<receive_go_to, GoToMessage>(self, m); return;
	case MessageKind::rate_change: hand<receive_rate_change, RateChangeMessage>(self, m); return;
	case MessageKind::queue_set: hand<receive_queue_set, QueueSetMessage>(self, m); return;
	case MessageKind::city_name: {
		CityNameMessage* n = civ3::cast<CityNameMessage*>(m);
		City* city = civ3::find_city(n->city);
		if (!city) return;
		// lstrcpynA's: at most 0x17 bytes, a byte at a time, and a NUL.
		city->name.assign_capped(n->name.data(), city_name_copied);
		ui::window_refresh(civ3::cast<Form*>(civ3::the_main_screen()));
		return;
	}
	case MessageKind::unit_set_state: hand<receive_unit_set_state, UnitSetStateMessage>(self, m); return;
	case MessageKind::hurry: {
		HurryMessage* h = civ3::cast<HurryMessage*>(m);
		City* city = civ3::find_city(h->city);
		if (!city) return;
		cities::pay_hurry(city, h->reason);
		refresh_city_form();
		return;
	}
	case MessageKind::specialist_type: hand<receive_specialist_type, SpecialistTypeMessage>(self, m); return;
	case MessageKind::end_audience: end_audience(self); return;
	case MessageKind::accept_deal: hand<receive_accept_deal, AcceptDealMessage>(self, m); return;
	case MessageKind::offer: hand<receive_offer, OfferMessage>(self, m); return;
	case MessageKind::deal: hand<receive_deal, DealMessage>(self, m); return;
	case MessageKind::espionage: hand<receive_espionage, EspionageMessage>(self, m); return;
	case MessageKind::unit_target: hand<receive_unit_target, UnitTargetMessage>(self, m); return;
	case MessageKind::unit_order: hand<receive_unit_order, BombardTileMessage>(self, m); return;
	case MessageKind::save_game: {
		SaveGameMessage* s = civ3::cast<SaveGameMessage*>(m);
		save_path(path, s->name.view());
		save::save_game(path.ptr(), true, reinterpret_cast<const uint8_t*>(&s->guid));
		return;
	}
	case MessageKind::start_revolution:
		players::start_revolution(player(civ3::cast<StartRevolutionMessage*>(m)->player));
		return;
	case MessageKind::government: {
		GovernmentMessage* g = civ3::cast<GovernmentMessage*>(m);
		players::set_government(player(g->player), g->government);
		return;
	}
	case MessageKind::city_restore_order:
		if (City* city = civ3::find_city(civ3::cast<CityRestoreOrderMessage*>(m)->city)) cities::restore_order(city);
		return;
	case MessageKind::city_citizens: hand<receive_city_citizens, CityCitizensMessage>(self, m); return;
	case MessageKind::city: {
		City* city = civ3::find_city(civ3::cast<CityMessage*>(m)->city);
		if (!city) return;
		cities::do_upkeep(city);
		ui::window_refresh(civ3::cast<Form*>(civ3::the_main_screen()));
		send_city(self, city->id, 0);
		return;
	}
	case MessageKind::upgrade_all: {
		UpgradeAllMessage* u = civ3::cast<UpgradeAllMessage*>(m);
		civ3::net::player_upgrade_all(player(u->player), u->unit_type);
		return;
	}
	case MessageKind::mobilization: {
		MobilizationMessage* v = civ3::cast<MobilizationMessage*>(m);
		Player* p = player(v->player);
		p->mobilized = v->mobilized;
		players::recompute_gains(p);
		return;
	}
	case MessageKind::join: hand<receive_join, JoinMessage>(self, m); return;
	case MessageKind::leave_group: {
		LeaveGroupMessage* l = civ3::cast<LeaveGroupMessage*>(m);
		Unit* u = civ3::find_unit(l->unit);
		if (!u || !u->group_move) return;
		move_to(u, l->x, l->y);
		units::leave_group(u);
		return;
	}
	case MessageKind::governor: {
		GovernorMessage* g = civ3::cast<GovernorMessage*>(m);
		// Its two arrays copied into the frame, as governor_apply takes them.
		civ3::storage_t<int32_t[14]> general_storage{};
		auto&& general = civ3::local_view<int32_t[14]>(general_storage);
		civ3::storage_t<int32_t[30]> production_storage{};
		auto&& production = civ3::local_view<int32_t[30]>(production_storage);
		for (uint32_t k = 0; k < 30; ++k) production[k] = g->production[k];
		for (uint32_t k = 0; k < 14; ++k) general[k] = g->general[k];
		ui::governor_apply(&the_governor(), g->city, g->player, general.ptr().as<int32_t>(), production.ptr().as<int32_t>());
		return;
	}
	case MessageKind::air_action: hand<receive_air_action, AirActionMessage>(self, m); return;
	case MessageKind::relation: {
		RelationMessage* r = civ3::cast<RelationMessage*>(m);
		civ3::players::set_relation(player(r->from), static_cast<uint32_t>(r->to), static_cast<uint32_t>(r->which), r->value);
		return;
	}
	case MessageKind::end_deals: hand<receive_end_deals, EndDealsMessage>(self, m); return;
	case MessageKind::war: {
		WarMessage* w = civ3::cast<WarMessage*>(m);
		players::declare_war(player(w->player), w->other, 0);
		return;
	}
	case MessageKind::bounce_trespassers: {
		BounceTrespassersMessage* b = civ3::cast<BounceTrespassersMessage*>(m);
		players::bounce_trespassers(player(b->player), b->other);
		player(b->other)->unknown_db0[b->player] = 0;
		return;
	}
	case MessageKind::create_unit: {
		CreateUnitMessage* u = civ3::cast<CreateUnitMessage*>(m);
		MainScreen* screen = &the_main_screen();
		ui::main_screen_set_debug_unit(screen, u->player, u->type, u->experience);
		ui::main_screen_create_unit(screen, u->x, u->y);
		keep_cursor() = 1;
		return;
	}
	case MessageKind::unit_action: {
		UnitActionMessage* a = civ3::cast<UnitActionMessage*>(m);
		Unit* u = civ3::find_unit(a->unit);
		if (!u) return;
		const uint32_t now = platform::timer::milliseconds();
		queue_animation(self, u, a->unknown_34, a->other, a->flag, a->action, a->x, a->y, a->flag_b, now, a->target);
		return;
	}
	case MessageKind::step_delay: {
		const int32_t type = mp_setup::the_mp_setup().game_type;
		const int32_t who = civ3::cast<StepDelayMessage*>(m)->player;
		if (type == 1) {
			const int32_t step = self->step;
			the_mp_object().turn_player = who;
			self->progress_from = step;
			const int32_t interval = civ3::net::step_interval(self, 0);
			self->progress_to = static_cast<int32_t>(static_cast<uint32_t>(step) + static_cast<uint32_t>(interval) * 2);
		} else if (type == 0) {
			the_mp_object().turn_done[who] = 1;
		}
		return;
	}
	case MessageKind::despawn: {
		DespawnMessage* x = civ3::cast<DespawnMessage*>(m);
		Unit* u = civ3::find_unit(x->unit);
		if (!u || !map::in_bounds(&the_map(), u->x, u->y)) return;
		forget_unit(self, u->id);
		units::despawn(u, x->player, x->count_loss != 0, x->lose_aircraft_passengers != 0, x->keep_landmass != 0, x->keep_landmass_too != 0, false, false);
		return;
	}
	case MessageKind::abandon_city: hand<receive_abandon_city, AbandonCityMessage>(self, m); return;
	case MessageKind::fortify_all: {
		FortifyAllMessage* f = civ3::cast<FortifyAllMessage*>(m);
		if (Unit* u = civ3::find_unit(f->unit)) move_to(u, f->x, f->y);
		ui::main_screen_fortify_all(&the_main_screen(), f->unit);
		return;
	}
	case MessageKind::wake_all: {
		WakeAllMessage* w = civ3::cast<WakeAllMessage*>(m);
		if (Unit* u = civ3::find_unit(w->unit)) move_to(u, w->x, w->y);
		ui::main_screen_wake_all(&the_main_screen(), w->unit);
		return;
	}
	case MessageKind::unit_name: {
		UnitNameMessage* n = civ3::cast<UnitNameMessage*>(m);
		Unit* u = civ3::find_unit(n->unit);
		if (!u) return;
		// The sender's rename field takes 0x38 characters.
		u->name.assign(n->name.view());
		ui::window_refresh(civ3::cast<Form*>(civ3::the_main_screen()));
		return;
	}
	case MessageKind::city_rally: {
		CityRallyMessage* r = civ3::cast<CityRallyMessage*>(m);
		City* city = civ3::find_city(r->city);
		if (!city) return;
		// The tile's words, sign-extended (0x004701df, 0x004701ea).
		city->rally_x = int32_t{static_cast<int16_t>(r->x)};
		city->rally_y = int32_t{static_cast<int16_t>(r->y)};
		return;
	}
	case MessageKind::sell_improvement: {
		SellImprovementMessage* s = civ3::cast<SellImprovementMessage*>(m);
		if (City* city = civ3::find_city(s->city))
			cities::sell_improvement(city, s->building, uint32_t{s->set_status});
		return;
	}
	case MessageKind::defensive_bombard: hand<receive_defensive_bombard, DefensiveBombardMessage>(self, m); return;
	case MessageKind::nuke: hand<receive_nuke, NukeMessage>(self, m); return;
	case MessageKind::missile_tile: hand<receive_missile_tile, MissileTileMessage>(self, m); return;
	case MessageKind::missile_bombard: {
		MissileBombardMessage* b = civ3::cast<MissileBombardMessage*>(m);
		if (Unit* u = civ3::find_unit(b->unit)) fighter::missile_bombard(&the_fighter(), u, b->direction);
		return;
	}
	case MessageKind::interception: hand<receive_interception, InterceptionMessage>(self, m); return;
	case MessageKind::intercepted: hand<receive_intercepted, InterceptedMessage>(self, m); return;
	case MessageKind::air_bombard: hand<receive_air_bombard, AirBombardMessage>(self, m); return;
	case MessageKind::airdrop: hand<receive_airdrop, AirdropMessage>(self, m); return;
	case MessageKind::queue_add: hand<receive_queue_add, QueueAddMessage>(self, m); return;
	case MessageKind::expression: hand<receive_expression, ExpressionMessage>(self, m); return;
	case MessageKind::clear_queue: hand<receive_clear_queue, ClearQueueMessage>(self, m); return;
	case MessageKind::preferences: hand<receive_preferences, PreferencesMessage>(self, m); return;
	case MessageKind::un_election: hand<receive_un_election, UnElectionMessage>(self, m); return;
	case MessageKind::un_vote: hand<receive_un_vote, UnVoteMessage>(self, m); return;
	case MessageKind::wake_transported: hand<receive_wake_transported, WakeTransportedMessage>(self, m); return;
	case MessageKind::run_game: hand<receive_run_game, RunGameMessage>(self, m); return;
	case MessageKind::city_owner: hand<receive_city_owner, CityOwnerMessage>(self, m); return;
	case MessageKind::interval: self->interval = civ3::cast<IntervalMessage*>(m)->interval; return;
	case MessageKind::research: hand<receive_research, ResearchMessage>(self, m); return;
	case MessageKind::capture: hand<receive_capture, CaptureMessage>(self, m); return;
	case MessageKind::unlock_technology: hand<receive_unlock_technology, UnlockTechnologyMessage>(self, m); return;
	case MessageKind::clear_deal: receive_clear_deal(self, m); return;
	case MessageKind::check_elimination: hand<receive_check_elimination, CheckEliminationMessage>(self, m); return;
	case MessageKind::diplomacy: hand<receive_diplomacy, DiplomacyMessage>(self, m); return;
	case MessageKind::pillage: hand<receive_pillage, PillageMessage>(self, m); return;
	case MessageKind::palace: hand<receive_palace, PalaceMessage>(self, m); return;
	case MessageKind::unit_experience: hand<receive_unit_experience, UnitExperienceMessage>(self, m); return;
	case MessageKind::unit_status: hand<receive_unit_status, UnitStatusMessage>(self, m); return;
	case MessageKind::spaceship_choice: hand<receive_spaceship_choice, SpaceshipChoiceMessage>(self, m); return;
	case MessageKind::attack: hand<receive_attack, AttackMessage>(self, m); return;
	case MessageKind::end_deal_item: hand<receive_end_deal_item, EndDealItemMessage>(self, m); return;
	case MessageKind::request_end: receive_request_end(self, m); return;
	case MessageKind::capture_city: hand<receive_capture_city, CaptureCityMessage>(self, m); return;
	case MessageKind::contacts: hand<receive_contacts, ContactsMessage>(self, m); return;
	case MessageKind::teleport: civ3::engine::engine_noop_argument(m); return;
	case MessageKind::landmass_rally: hand<receive_landmass_rally, LandmassRallyMessage>(self, m); return;
	case MessageKind::alliance_peace: hand<receive_alliance_peace, AlliancePeaceMessage>(self, m); return;
	case MessageKind::rebase: hand<receive_rebase, RebaseMessage>(self, m); return;
	default: return;
	}
}

} // namespace civ3::net

