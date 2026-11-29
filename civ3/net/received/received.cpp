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
	if (civ3::engine::is_window_shown(the_city_form())) ui::window_refresh(the_city_form().as<Form>());
}

// The unit moved to (x, y), where it is elsewhere.
void move_to(Unit u, int32_t x, int32_t y) {
	if (u.x() != x || u.y() != y) units::move(u, x, y);
}

// The handler of a kind, which takes the message as its view.
template <auto Fn, class M> void hand(MpObject self, MessageHead m) { Fn(self, m.as<M>()); }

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
void end_audience(MpObject self) {
	if (diplomacy_form_is_open())
		ui::diplomacy_form_leave(the_diplomacy_form(), uint8_t{0});
	self.in_audience() = 0;
	the_mp_object().we_have_not_accepted() = 1;
	the_mp_object().they_have_not_accepted() = 1;
}

} // namespace

void handle_message(MpObject self, MessageHead m) {
	civ3::FixedString<save_path_room> path{};
	switch (m.kind().get()) {
	case MessageKind::build_city: hand<receive_found_city, FoundCityMessage>(self, m); return;
	case MessageKind::step: receive_step(self, m); return;
	case MessageKind::battle: hand<receive_battle, BattleMessage>(self, m); return;
	case MessageKind::unit_moved: {
		const Unit u = civ3::find_unit(m.as<UnitMovedMessage>().unit());
		if (!u || civ3::units::opponent(u.battle()) != 0) return;
		units::start_turn(u);
		u.take_turn();
		if (u.damage() > 0 && mp_setup::the_mp_setup().game_type() == 2 && !u.group_move())
			send_unit_moved(self, u, 0);
		return;
	}
	case MessageKind::production: hand<receive_production, ProductionMessage>(self, m); return;
	case MessageKind::unit_command: hand<receive_unit_command, UnitCommandMessage>(self, m); return;
	case MessageKind::unit: hand<receive_unit, UnitMessage>(self, m); return;
	case MessageKind::goals: hand<receive_goals, GoalsMessage>(self, m); return;
	case MessageKind::work_tile: {
		const WorkTileMessage w = m.as<WorkTileMessage>();
		const City city = civ3::find_city(w.city());
		if (!city) return;
		ui::city_toggle_tile(city, w.tile().get());
		if (city.owner() != civ3::the_main_screen().screen_player()) return;
		refresh_city_form();
		return;
	}
	case MessageKind::unit_wake: hand<receive_unit_wake, UnitWakeMessage>(self, m); return;
	case MessageKind::go_to: hand<receive_go_to, GoToMessage>(self, m); return;
	case MessageKind::rate_change: hand<receive_rate_change, RateChangeMessage>(self, m); return;
	case MessageKind::queue_set: hand<receive_queue_set, QueueSetMessage>(self, m); return;
	case MessageKind::city_name: {
		const CityNameMessage n = m.as<CityNameMessage>();
		const City city = civ3::find_city(n.city());
		if (!city) return;
		// lstrcpynA's: at most 0x17 bytes, a byte at a time, and a NUL.
		city.name().assign_capped(n.name().data(), city_name_copied);
		ui::window_refresh(civ3::the_main_screen().as<Form>());
		return;
	}
	case MessageKind::unit_set_state: hand<receive_unit_set_state, UnitSetStateMessage>(self, m); return;
	case MessageKind::hurry: {
		const HurryMessage h = m.as<HurryMessage>();
		const City city = civ3::find_city(h.city());
		if (!city) return;
		cities::pay_hurry(city, h.reason().get());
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
		const SaveGameMessage s = m.as<SaveGameMessage>();
		save_path(path, s.name().view());
		save::save_game(path.ptr(), true, s.guid().ptr().as<const uint8_t>());
		return;
	}
	case MessageKind::start_revolution:
		players::start_revolution(player(m.as<StartRevolutionMessage>().player()));
		return;
	case MessageKind::government: {
		const GovernmentMessage g = m.as<GovernmentMessage>();
		players::set_government(player(g.player()), g.government().get());
		return;
	}
	case MessageKind::city_restore_order:
		if (const City city = civ3::find_city(m.as<CityRestoreOrderMessage>().city())) cities::restore_order(city);
		return;
	case MessageKind::city_citizens: hand<receive_city_citizens, CityCitizensMessage>(self, m); return;
	case MessageKind::city: {
		const City city = civ3::find_city(m.as<CityMessage>().city());
		if (!city) return;
		cities::do_upkeep(city);
		ui::window_refresh(civ3::the_main_screen().as<Form>());
		send_city(self, city.id().get(), 0);
		return;
	}
	case MessageKind::upgrade_all: {
		const UpgradeAllMessage u = m.as<UpgradeAllMessage>();
		civ3::net::player_upgrade_all(player(u.player()), u.unit_type());
		return;
	}
	case MessageKind::mobilization: {
		const MobilizationMessage v = m.as<MobilizationMessage>();
		const Player p = player(v.player());
		p.mobilized() = v.mobilized().get();
		players::recompute_gains(p);
		return;
	}
	case MessageKind::join: hand<receive_join, JoinMessage>(self, m); return;
	case MessageKind::leave_group: {
		const LeaveGroupMessage l = m.as<LeaveGroupMessage>();
		const Unit u = civ3::find_unit(l.unit());
		if (!u || !u.group_move()) return;
		move_to(u, l.x(), l.y());
		units::leave_group(u);
		return;
	}
	case MessageKind::governor: {
		const GovernorMessage g = m.as<GovernorMessage>();
		// Its two arrays copied into the frame, as governor_apply takes them.
		civ3::storage_t<int32_t[14]> general_storage{};
		const Array<Field<int32_t>, 14> general = civ3::local_view<int32_t[14]>(general_storage);
		civ3::storage_t<int32_t[30]> production_storage{};
		const Array<Field<int32_t>, 30> production = civ3::local_view<int32_t[30]>(production_storage);
		for (uint32_t k = 0; k < 30; ++k) production[k] = g.production()[k].get();
		for (uint32_t k = 0; k < 14; ++k) general[k] = g.general()[k].get();
		ui::governor_apply(the_governor(), g.city().get(), g.player().get(), general.ptr().as<int32_t>(), production.ptr().as<int32_t>());
		return;
	}
	case MessageKind::air_action: hand<receive_air_action, AirActionMessage>(self, m); return;
	case MessageKind::relation: {
		const RelationMessage r = m.as<RelationMessage>();
		civ3::players::set_relation(player(r.from()), static_cast<uint32_t>(r.to()), static_cast<uint32_t>(r.which()), r.value());
		return;
	}
	case MessageKind::end_deals: hand<receive_end_deals, EndDealsMessage>(self, m); return;
	case MessageKind::war: {
		const WarMessage w = m.as<WarMessage>();
		players::declare_war(player(w.player()), w.other().get(), 0);
		return;
	}
	case MessageKind::bounce_trespassers: {
		const BounceTrespassersMessage b = m.as<BounceTrespassersMessage>();
		players::bounce_trespassers(player(b.player()), b.other().get());
		player(b.other()).unknown_db0()[b.player()] = 0;
		return;
	}
	case MessageKind::create_unit: {
		const CreateUnitMessage u = m.as<CreateUnitMessage>();
		const MainScreen screen = the_main_screen();
		ui::main_screen_set_debug_unit(screen, u.player().get(), u.type().get(), u.experience().get());
		ui::main_screen_create_unit(screen, u.x().get(), u.y().get());
		keep_cursor() = 1;
		return;
	}
	case MessageKind::unit_action: {
		const UnitActionMessage a = m.as<UnitActionMessage>();
		const Unit u = civ3::find_unit(a.unit());
		if (!u) return;
		const uint32_t now = platform::timer::milliseconds();
		queue_animation(self, u, a.unknown_34().get(), a.other().get(), a.flag().get(), a.action().get(), a.x().get(), a.y().get(), a.flag_b().get(), now, a.target().get());
		return;
	}
	case MessageKind::step_delay: {
		const int32_t type = mp_setup::the_mp_setup().game_type();
		const int32_t who = m.as<StepDelayMessage>().player();
		if (type == 1) {
			const int32_t step = self.step();
			the_mp_object().turn_player() = who;
			self.progress_from() = step;
			const int32_t interval = civ3::net::step_interval(self, 0);
			self.progress_to() = static_cast<int32_t>(static_cast<uint32_t>(step) + static_cast<uint32_t>(interval) * 2);
		} else if (type == 0) {
			the_mp_object().turn_done()[who] = 1;
		}
		return;
	}
	case MessageKind::despawn: {
		const DespawnMessage x = m.as<DespawnMessage>();
		const Unit u = civ3::find_unit(x.unit());
		if (!u || !map::in_bounds(the_map(), u.x().get(), u.y().get())) return;
		forget_unit(self, u.id().get());
		units::despawn(u, x.player().get(), x.count_loss() != 0, x.lose_aircraft_passengers() != 0, x.keep_landmass() != 0, x.keep_landmass_too() != 0, false, false);
		return;
	}
	case MessageKind::abandon_city: hand<receive_abandon_city, AbandonCityMessage>(self, m); return;
	case MessageKind::fortify_all: {
		const FortifyAllMessage f = m.as<FortifyAllMessage>();
		if (const Unit u = civ3::find_unit(f.unit())) move_to(u, f.x(), f.y());
		ui::main_screen_fortify_all(the_main_screen(), f.unit().get());
		return;
	}
	case MessageKind::wake_all: {
		const WakeAllMessage w = m.as<WakeAllMessage>();
		if (const Unit u = civ3::find_unit(w.unit())) move_to(u, w.x(), w.y());
		ui::main_screen_wake_all(the_main_screen(), w.unit().get());
		return;
	}
	case MessageKind::unit_name: {
		const UnitNameMessage n = m.as<UnitNameMessage>();
		const Unit u = civ3::find_unit(n.unit());
		if (!u) return;
		// The sender's rename field takes 0x38 characters.
		u.name().assign(n.name().view());
		ui::window_refresh(civ3::the_main_screen().as<Form>());
		return;
	}
	case MessageKind::city_rally: {
		const CityRallyMessage r = m.as<CityRallyMessage>();
		const City city = civ3::find_city(r.city());
		if (!city) return;
		// The tile's words, sign-extended (0x004701df, 0x004701ea).
		city.rally_x() = int32_t{static_cast<int16_t>(r.x().get())};
		city.rally_y() = int32_t{static_cast<int16_t>(r.y().get())};
		return;
	}
	case MessageKind::sell_improvement: {
		const SellImprovementMessage s = m.as<SellImprovementMessage>();
		if (const City city = civ3::find_city(s.city()))
			cities::sell_improvement(city, s.building().get(), uint32_t{s.set_status()});
		return;
	}
	case MessageKind::defensive_bombard: hand<receive_defensive_bombard, DefensiveBombardMessage>(self, m); return;
	case MessageKind::nuke: hand<receive_nuke, NukeMessage>(self, m); return;
	case MessageKind::missile_tile: hand<receive_missile_tile, MissileTileMessage>(self, m); return;
	case MessageKind::missile_bombard: {
		const MissileBombardMessage b = m.as<MissileBombardMessage>();
		if (const Unit u = civ3::find_unit(b.unit())) fighter::missile_bombard(the_fighter(), u, b.direction().get());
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
	case MessageKind::interval: self.interval() = m.as<IntervalMessage>().interval().get(); return;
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

