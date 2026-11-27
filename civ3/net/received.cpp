// The held messages' switch (civ3/include/civ3/net/received.h): a held
// message handed to its kind's handler once its step has come, or handled
// here where the original's switch does it inline.

#include "civ3/net/screen_views.h"
#include "civ3/engine/native/audio_helpers.h"
#include "civ3/guest/bytes.h"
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
#include "civ3/ui/controls.h"
#include "civ3/ui/diplomacy_window.h"
#include "civ3/ui/governor.h"
#include "civ3/ui/main_screen.h"
#include "platform/file.h"
#include "platform/timer.h"


namespace civ3::net {

namespace {
// The bytes of a city name message's name that its handler copies, as
// lstrcpynA takes them (its count, 0x0046fa9e).
constexpr uint32_t city_name_copied = 0x18;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

Unit unit_of(rc::Cpu& c, int32_t id) { return find_unit(the_unit_list(c), id); }
City city_of(rc::Cpu& c, int32_t id) { return find_city(the_city_list(c), id); }

// Whether the screen's window is shown: a view of a class that begins with
// its window, or a pointer to one.
template <class V> bool shown(rc::Cpu& c, V screen) {
	return civ3::direct<civ3::engine::window_shown>(c, screen.template as<Window>()) != 0;
}
template <class V> bool shown(rc::Cpu& c, gaddr<V> screen) { return shown(c, Window(c, screen.template as<Window>())); }

// The city screen redrawn where it is shown.
void refresh_city_form(rc::Cpu& c) {
	if (shown(c, screens::city_form(c))) direct<ui::window_refresh>(c, screens::city_form(c).as<Form>());
}

// The unit moved to (x, y), where it is elsewhere.
void move_to(rc::Cpu& c, Unit u, int32_t x, int32_t y) {
	if (u.x() != x || u.y() != y) direct<units::move>(c, u, x, y);
}

// The handler of a kind, which takes the message as its view.
template <auto Fn, class M> void hand(rc::Cpu& c, MpObject self, MessageHead m) { direct<Fn>(c, self, m.as<M>()); }

// The frame's locals whose addresses the switch passes on: the save's path
// 0x17c below the entry esp (its `sub esp, 0x1c8` and four pushes), and the
// governor's two arrays, 0x1b4 and 0x78 below it.
constexpr uint32_t frame_depth = 0x1b4;

// The save's path (0x29): the current folder, "\Saves\" and the message's
// name, as GetCurrentDirectoryA (0x104 bytes at most, else nothing), the
// original's inlined strcat of the string at 0x00684c64 and its strcat of
// the name give it.
void save_path(rc::Cpu& c, gaddr<char> path, gaddr<char> name) {
	Bytes(c, path).at<uint8_t>(0) = 0;
	const std::string folder = platform::file::current_directory(c);
	if (folder.size() < 0x104) Bytes(c, path).strcpy(folder.c_str());
	Bytes(c, path).strcat(Bytes(c, ::source_literals::str_saves_folder.ptr()));
	Bytes(c, path).strcat(Bytes(c, name));
}

// The end of a meeting (0x22, end_audience): the diplomacy screen left
// where it is open, and the marks of a deal's acceptance set.
void end_audience(rc::Cpu& c, MpObject self) {
	if (net_globals::diplomacy_form_is_open(c))
		direct<ui::diplomacy_form_leave>(c, screens::diplomacy_form(c), uint8_t{0});
	self.in_audience() = 0;
	the_mp_object(c).we_have_not_accepted() = 1;
	the_mp_object(c).they_have_not_accepted() = 1;
}

} // namespace

void handle_message(rc::Cpu& c, MpObject self, MessageHead m) {
	uint8_t path_storage[0x104]{};
	const uint32_t d = frame_depth;
	switch (m.kind().get()) {
	case MessageKind::build_city: hand<receive_found_city, FoundCityMessage>(c, self, m); return;
	case MessageKind::step: direct<receive_step>(c, self, m); return;
	case MessageKind::battle: hand<receive_battle, BattleMessage>(c, self, m); return;
	case MessageKind::unit_moved: {
		const Unit u = unit_of(c, m.as<UnitMovedMessage>().unit());
		if (!u || civ3::direct<civ3::units::opponent>(c, u.battle()) != 0) return;
		direct<units::start_turn>(c, u);
		u.take_turn(c);
		if (u.damage() > 0 && mp_setup::the_mp_setup(c).game_type() == 2 && !u.group_move())
			direct<send_unit_moved>(c, self, u, 0);
		return;
	}
	case MessageKind::production: hand<receive_production, ProductionMessage>(c, self, m); return;
	case MessageKind::unit_command: hand<receive_unit_command, UnitCommandMessage>(c, self, m); return;
	case MessageKind::unit: hand<receive_unit, UnitMessage>(c, self, m); return;
	case MessageKind::goals: hand<receive_goals, GoalsMessage>(c, self, m); return;
	case MessageKind::work_tile: {
		const WorkTileMessage w = m.as<WorkTileMessage>();
		const City city = city_of(c, w.city());
		if (!city) return;
		direct<ui::city_toggle_tile>(c, city, w.tile().get());
		if (city.owner() != civ3::the_main_screen(c).screen_player()) return;
		refresh_city_form(c);
		return;
	}
	case MessageKind::unit_wake: hand<receive_unit_wake, UnitWakeMessage>(c, self, m); return;
	case MessageKind::go_to: hand<receive_go_to, GoToMessage>(c, self, m); return;
	case MessageKind::rate_change: hand<receive_rate_change, RateChangeMessage>(c, self, m); return;
	case MessageKind::queue_set: hand<receive_queue_set, QueueSetMessage>(c, self, m); return;
	case MessageKind::city_name: {
		const CityNameMessage n = m.as<CityNameMessage>();
		const City city = city_of(c, n.city());
		if (!city) return;
		// lstrcpynA's: at most 0x17 bytes, a byte at a time, and a NUL.
		uint32_t i = 0;
		for (; i + 1 < city_name_copied && n.name().bytes()[i].get(); ++i)
			city.name().bytes()[i] = n.name().bytes()[i].get();
		city.name().bytes()[i] = 0;
		direct<ui::window_refresh>(c, civ3::the_main_screen(c).as<Form>());
		return;
	}
	case MessageKind::unit_set_state: hand<receive_unit_set_state, UnitSetStateMessage>(c, self, m); return;
	case MessageKind::hurry: {
		const HurryMessage h = m.as<HurryMessage>();
		const City city = city_of(c, h.city());
		if (!city) return;
		direct<cities::pay_hurry>(c, city, h.reason().get());
		refresh_city_form(c);
		return;
	}
	case MessageKind::specialist_type: hand<receive_specialist_type, SpecialistTypeMessage>(c, self, m); return;
	case MessageKind::end_audience: end_audience(c, self); return;
	case MessageKind::accept_deal: hand<receive_accept_deal, AcceptDealMessage>(c, self, m); return;
	case MessageKind::offer: hand<receive_offer, OfferMessage>(c, self, m); return;
	case MessageKind::deal: hand<receive_deal, DealMessage>(c, self, m); return;
	case MessageKind::espionage: hand<receive_espionage, EspionageMessage>(c, self, m); return;
	case MessageKind::unit_target: hand<receive_unit_target, UnitTargetMessage>(c, self, m); return;
	case MessageKind::unit_order: hand<receive_unit_order, BombardTileMessage>(c, self, m); return;
	case MessageKind::save_game: {
		const SaveGameMessage s = m.as<SaveGameMessage>();
		const gaddr<char> path = civ3::local_view<uint8_t[0x104]>(path_storage).ptr().as<char>();
		save_path(c, path, s.name().ptr());
		direct_at<save::save_game>(c, d, path, true, s.guid().ptr().as<const uint8_t>());
		return;
	}
	case MessageKind::start_revolution:
		direct<players::start_revolution>(c, player(c, u32(m.as<StartRevolutionMessage>().player())));
		return;
	case MessageKind::government: {
		const GovernmentMessage g = m.as<GovernmentMessage>();
		direct<players::set_government>(c, player(c, u32(g.player())), g.government().get());
		return;
	}
	case MessageKind::city_restore_order:
		if (const City city = city_of(c, m.as<CityRestoreOrderMessage>().city())) direct<cities::restore_order>(c, city);
		return;
	case MessageKind::city_citizens: hand<receive_city_citizens, CityCitizensMessage>(c, self, m); return;
	case MessageKind::city: {
		const City city = city_of(c, m.as<CityMessage>().city());
		if (!city) return;
		direct<cities::do_upkeep>(c, city);
		direct<ui::window_refresh>(c, civ3::the_main_screen(c).as<Form>());
		direct<send_city>(c, self, city.id().get(), 0);
		return;
	}
	case MessageKind::upgrade_all: {
		const UpgradeAllMessage u = m.as<UpgradeAllMessage>();
		civ3::direct<civ3::net::player_upgrade_all>(c, player(c, u32(u.player())),
			u.unit_type());
		return;
	}
	case MessageKind::mobilization: {
		const MobilizationMessage v = m.as<MobilizationMessage>();
		const Player p = player(c, u32(v.player()));
		p.mobilized() = v.mobilized().get();
		direct<players::recompute_gains>(c, p);
		return;
	}
	case MessageKind::join: hand<receive_join, JoinMessage>(c, self, m); return;
	case MessageKind::leave_group: {
		const LeaveGroupMessage l = m.as<LeaveGroupMessage>();
		const Unit u = unit_of(c, l.unit());
		if (!u || !u.group_move()) return;
		move_to(c, u, l.x(), l.y());
		direct<units::leave_group>(c, u);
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
		direct_at<ui::governor_apply>(c, d, screens::governor(c), g.city().get(), g.player().get(),
		                              general.ptr().as<int32_t>(), production.ptr().as<int32_t>());
		return;
	}
	case MessageKind::air_action: hand<receive_air_action, AirActionMessage>(c, self, m); return;
	case MessageKind::relation: {
		const RelationMessage r = m.as<RelationMessage>();
		civ3::direct<civ3::players::set_relation>(c, player(c, u32(r.from())), u32(r.to()),
			u32(r.which()), r.value());
		return;
	}
	case MessageKind::end_deals: hand<receive_end_deals, EndDealsMessage>(c, self, m); return;
	case MessageKind::war: {
		const WarMessage w = m.as<WarMessage>();
		direct<players::declare_war>(c, player(c, u32(w.player())), w.other().get(), 0);
		return;
	}
	case MessageKind::bounce_trespassers: {
		const BounceTrespassersMessage b = m.as<BounceTrespassersMessage>();
		direct<players::bounce_trespassers>(c, player(c, u32(b.player())), b.other().get());
		player(c, u32(b.other())).unknown_db0()[u32(b.player())] = 0;
		return;
	}
	case MessageKind::create_unit: {
		const CreateUnitMessage u = m.as<CreateUnitMessage>();
		const MainScreen screen = the_main_screen(c);
		direct<ui::main_screen_set_debug_unit>(c, screen, u.player().get(), u.type().get(), u.experience().get());
		direct<ui::main_screen_create_unit>(c, screen, u.x().get(), u.y().get());
		net_globals::keep_cursor(c) = 1;
		return;
	}
	case MessageKind::unit_action: {
		const UnitActionMessage a = m.as<UnitActionMessage>();
		const Unit u = unit_of(c, a.unit());
		if (!u) return;
		const uint32_t now = platform::timer::milliseconds(c);
		direct<queue_animation>(c, self, u, a.unknown_34().get(), a.other().get(), a.flag().get(), a.action().get(),
		                        a.x().get(), a.y().get(), a.flag_b().get(), now, a.target().get());
		return;
	}
	case MessageKind::step_delay: {
		const int32_t type = mp_setup::the_mp_setup(c).game_type();
		const int32_t who = m.as<StepDelayMessage>().player();
		if (type == 1) {
			const int32_t step = self.step();
			the_mp_object(c).turn_player() = who;
			self.progress_from() = step;
			const int32_t interval = civ3::direct<civ3::net::step_interval>(c,
				self, 0);
			self.progress_to() = static_cast<int32_t>(u32(step) + u32(interval) * 2);
		} else if (type == 0) {
			the_mp_object(c).turn_done()[u32(who)] = 1;
		}
		return;
	}
	case MessageKind::despawn: {
		const DespawnMessage x = m.as<DespawnMessage>();
		const Unit u = unit_of(c, x.unit());
		if (!u || !direct<map::in_bounds>(c, the_map(c), u.x().get(), u.y().get())) return;
		direct<forget_unit>(c, self, u.id().get());
		direct<units::despawn>(c, u, x.player().get(), x.count_loss() != 0, x.lose_aircraft_passengers() != 0,
		                       x.keep_landmass() != 0, x.keep_landmass_too() != 0, false, false);
		return;
	}
	case MessageKind::abandon_city: hand<receive_abandon_city, AbandonCityMessage>(c, self, m); return;
	case MessageKind::fortify_all: {
		const FortifyAllMessage f = m.as<FortifyAllMessage>();
		if (const Unit u = unit_of(c, f.unit())) move_to(c, u, f.x(), f.y());
		direct<ui::main_screen_fortify_all>(c, the_main_screen(c), f.unit().get());
		return;
	}
	case MessageKind::wake_all: {
		const WakeAllMessage w = m.as<WakeAllMessage>();
		if (const Unit u = unit_of(c, w.unit())) move_to(c, u, w.x(), w.y());
		direct<ui::main_screen_wake_all>(c, the_main_screen(c), w.unit().get());
		return;
	}
	case MessageKind::unit_name: {
		const UnitNameMessage n = m.as<UnitNameMessage>();
		const Unit u = unit_of(c, n.unit());
		if (!u) return;
		civ3::bytes_of(u.name()).strcpy(civ3::bytes_of(n.name()));
		direct<ui::window_refresh>(c, civ3::the_main_screen(c).as<Form>());
		return;
	}
	case MessageKind::city_rally: {
		const CityRallyMessage r = m.as<CityRallyMessage>();
		const City city = city_of(c, r.city());
		if (!city) return;
		// The tile's words, sign-extended (0x004701df, 0x004701ea).
		city.rally_x() = int32_t{static_cast<int16_t>(r.x().get())};
		city.rally_y() = int32_t{static_cast<int16_t>(r.y().get())};
		return;
	}
	case MessageKind::sell_improvement: {
		const SellImprovementMessage s = m.as<SellImprovementMessage>();
		if (const City city = city_of(c, s.city()))
			direct<cities::sell_improvement>(c, city, s.building().get(), uint32_t{s.set_status()});
		return;
	}
	case MessageKind::defensive_bombard: hand<receive_defensive_bombard, DefensiveBombardMessage>(c, self, m); return;
	case MessageKind::nuke: hand<receive_nuke, NukeMessage>(c, self, m); return;
	case MessageKind::missile_tile: hand<receive_missile_tile, MissileTileMessage>(c, self, m); return;
	case MessageKind::missile_bombard: {
		const MissileBombardMessage b = m.as<MissileBombardMessage>();
		if (const Unit u = unit_of(c, b.unit())) direct<fighter::missile_bombard>(c, the_fighter(c), u, b.direction().get());
		return;
	}
	case MessageKind::interception: hand<receive_interception, InterceptionMessage>(c, self, m); return;
	case MessageKind::intercepted: hand<receive_intercepted, InterceptedMessage>(c, self, m); return;
	case MessageKind::air_bombard: hand<receive_air_bombard, AirBombardMessage>(c, self, m); return;
	case MessageKind::airdrop: hand<receive_airdrop, AirdropMessage>(c, self, m); return;
	case MessageKind::queue_add: hand<receive_queue_add, QueueAddMessage>(c, self, m); return;
	case MessageKind::expression: hand<receive_expression, ExpressionMessage>(c, self, m); return;
	case MessageKind::clear_queue: hand<receive_clear_queue, ClearQueueMessage>(c, self, m); return;
	case MessageKind::preferences: hand<receive_preferences, PreferencesMessage>(c, self, m); return;
	case MessageKind::un_election: hand<receive_un_election, UnElectionMessage>(c, self, m); return;
	case MessageKind::un_vote: hand<receive_un_vote, UnVoteMessage>(c, self, m); return;
	case MessageKind::wake_transported: hand<receive_wake_transported, WakeTransportedMessage>(c, self, m); return;
	case MessageKind::run_game: hand<receive_run_game, RunGameMessage>(c, self, m); return;
	case MessageKind::city_owner: hand<receive_city_owner, CityOwnerMessage>(c, self, m); return;
	case MessageKind::interval: self.interval() = m.as<IntervalMessage>().interval().get(); return;
	case MessageKind::research: hand<receive_research, ResearchMessage>(c, self, m); return;
	case MessageKind::capture: hand<receive_capture, CaptureMessage>(c, self, m); return;
	case MessageKind::unlock_technology: hand<receive_unlock_technology, UnlockTechnologyMessage>(c, self, m); return;
	case MessageKind::clear_deal: direct<receive_clear_deal>(c, self, m); return;
	case MessageKind::check_elimination: hand<receive_check_elimination, CheckEliminationMessage>(c, self, m); return;
	case MessageKind::diplomacy: hand<receive_diplomacy, DiplomacyMessage>(c, self, m); return;
	case MessageKind::pillage: hand<receive_pillage, PillageMessage>(c, self, m); return;
	case MessageKind::palace: hand<receive_palace, PalaceMessage>(c, self, m); return;
	case MessageKind::unit_experience: hand<receive_unit_experience, UnitExperienceMessage>(c, self, m); return;
	case MessageKind::unit_status: hand<receive_unit_status, UnitStatusMessage>(c, self, m); return;
	case MessageKind::spaceship_choice: hand<receive_spaceship_choice, SpaceshipChoiceMessage>(c, self, m); return;
	case MessageKind::attack: hand<receive_attack, AttackMessage>(c, self, m); return;
	case MessageKind::end_deal_item: hand<receive_end_deal_item, EndDealItemMessage>(c, self, m); return;
	case MessageKind::request_end: direct<receive_request_end>(c, self, m); return;
	case MessageKind::capture_city: hand<receive_capture_city, CaptureCityMessage>(c, self, m); return;
	case MessageKind::contacts: hand<receive_contacts, ContactsMessage>(c, self, m); return;
	case MessageKind::teleport: civ3::direct<civ3::engine::engine_noop_argument>(c, m); return;
	case MessageKind::landmass_rally: hand<receive_landmass_rally, LandmassRallyMessage>(c, self, m); return;
	case MessageKind::alliance_peace: hand<receive_alliance_peace, AlliancePeaceMessage>(c, self, m); return;
	case MessageKind::rebase: hand<receive_rebase, RebaseMessage>(c, self, m); return;
	default: return;
	}
}

} // namespace civ3::net

CIV3_ADAPTER(mp_handle_message, civ3::net::handle_message);
