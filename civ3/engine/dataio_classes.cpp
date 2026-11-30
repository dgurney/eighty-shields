// The game's records' classes (their DataIO bases): each class's identity,
// its original vtable, and its methods, each the function its vtable's slot
// held.
#include "civ3/guest/override.h"
#include "civ3/engine/biq_record_destruct.h"
#include "civ3/engine/debug_trace.h"
#include "civ3/engine/file_dialog.h"
#include "civ3/engine/files.h"
#include "civ3/engine/ini_file.h"
#include "civ3/engine/animation.h"
#include "civ3/engine/audio.h"
#include "civ3/engine/window.h"
#include "civ3/engine/dataio.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/flc.h"
#include "civ3/engine/text.h"
#include "civ3/engine/movies.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/timer.h"
#include "civ3/engine/unit_art.h"
#include "civ3/game/ai.h"
#include "civ3/game/ai_diplomacy.h"
#include "civ3/game/attitude.h"
#include "civ3/game/biq/flavor.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/biq/scenario_file.h"
#include "civ3/game/city.h"
#include "civ3/game/continents.h"
#include "civ3/game/espionage.h"
#include "civ3/game/game.h"
#include "civ3/ui/hall_of_fame_screen.h"
#include "civ3/game/map.h"
#include "civ3/game/map_generation.h"
#include "civ3/game/map_life.h"
#include "civ3/game/map_placement.h"
#include "civ3/game/map_save.h"
#include "civ3/game/map_slots.h"
#include "civ3/game/campaign_entries.h"
#include "civ3/game/dates.h"
#include "civ3/game/folded_methods.h"
#include "civ3/game/game_statics.h"
#include "civ3/game/object_lifetimes.h"
#include "civ3/game/player.h"
#include "civ3/game/replay.h"
#include "civ3/game/tile.h"
#include "civ3/game/victory.h"
#include "civ3/game/new_game.h"
#include "civ3/game/scenario_life.h"
#include "civ3/ui/scenario_list.h"
#include "civ3/game/scenario_load.h"
#include "civ3/game/score.h"
#include "civ3/game/trade_net.h"
#include "civ3/game/unit.h"
#include "civ3/net/mp_object_life.h"
#include "civ3/net/net_queue.h"
#include "civ3/net/session.h"
#include "civ3/ui/advisor_demographics.h"
#include "civ3/ui/advisor_foreign.h"
#include "civ3/ui/advisor_military.h"
#include "civ3/ui/advisor_science.h"
#include "civ3/ui/advisor_trade.h"
#include "civ3/ui/advisor_tree.h"
#include "civ3/ui/advisors.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/ui/aerial_view.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/civilopedia_entry.h"
#include "civ3/ui/civilopedia_form.h"
#include "civ3/ui/civilopedia_records.h"
#include "civ3/ui/context_menu.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/credits.h"
#include "civ3/ui/diplomacy_window.h"
#include "civ3/ui/edit_field.h"
#include "civ3/ui/end_screens.h"
#include "civ3/ui/front_end.h"
#include "civ3/ui/gamespy_connecting.h"
#include "civ3/ui/gamespy_staging.h"
#include "civ3/ui/governor.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/map_renderer.h"
#include "civ3/ui/mp_filters.h"
#include "civ3/ui/mp_joining.h"
#include "civ3/ui/mp_lobby.h"
#include "civ3/ui/mp_setup_screen.h"
#include "civ3/ui/check_box.h"
#include "civ3/ui/palace_view.h"
#include "civ3/ui/picker.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/ui/player_setup.h"
#include "civ3/ui/regions.h"
#include "civ3/ui/replay_screen.h"
#include "civ3/ui/advisor_base.h"
#include "civ3/ui/screen_statics.h"
#include "civ3/guest/vtable.h"
#include "civ3/guest/native.h"

// bitmap_vtable, 0x00669018
civ3::Vtable civ3::Bitmap::dataio_class() const { return CIV3_VTABLE(bitmap_vtable); }
civ3::DataIO* civ3::Bitmap::delete_this(uint32_t a0) { return civ3::game::dataio_only_delete(static_cast<civ3::DataIO*>(this), a0); }
uint32_t civ3::Bitmap::record_size() { return static_cast<uint32_t>(civ3::map_object::record_size(reinterpret_cast<civ3::Continent*>(this))); }

// campaign_entry_vtable, 0x00668d98
civ3::Vtable civ3::CampaignEntry::dataio_class() const { return CIV3_VTABLE(campaign_entry_vtable); }

// campaign_record_vtable, 0x00668dac
civ3::Vtable civ3::CampaignRecord::dataio_class() const { return CIV3_VTABLE(campaign_record_vtable); }

// citizen_vtable, 0x00669074
civ3::Vtable civ3::Citizen::dataio_class() const { return CIV3_VTABLE(citizen_vtable); }
uint32_t civ3::Citizen::record_size() { return static_cast<uint32_t>(civ3::map_object::record_size(reinterpret_cast<civ3::Continent*>(this))); }

// city_base_vtable, 0x00668fa8
civ3::Vtable civ3::CityBase::dataio_class() const { return CIV3_VTABLE(city_base_vtable); }
uint8_t civ3::CityBase::keeps_defender(int32_t) { civ3::detail::vtable_purecall_trap("city_base_vtable", 0x28, "_purecall"); }
void civ3::CityBase::ai_manage() { civ3::detail::vtable_purecall_trap("city_base_vtable", 0x18, "_purecall"); }
void civ3::CityBase::ai_set_production(uint32_t) { civ3::detail::vtable_purecall_trap("city_base_vtable", 0x58, "_purecall"); }
void civ3::CityBase::assign_citizens(uint32_t) { civ3::detail::vtable_purecall_trap("city_base_vtable", 0x38, "_purecall"); }
int32_t civ3::CityBase::best_attacker() { civ3::detail::vtable_purecall_trap("city_base_vtable", 0x1c, "_purecall"); }
int32_t civ3::CityBase::best_defender(uint32_t, uint32_t) { civ3::detail::vtable_purecall_trap("city_base_vtable", 0x20, "_purecall"); }
int32_t civ3::CityBase::best_warship() { civ3::detail::vtable_purecall_trap("city_base_vtable", 0x24, "_purecall"); }
int32_t civ3::CityBase::best_worker_tile(Unit*, uint32_t) { civ3::detail::vtable_purecall_trap("city_base_vtable", 0x40, "_purecall"); }
void civ3::CityBase::build_costliest() { civ3::detail::vtable_purecall_trap("city_base_vtable", 0x50, "_purecall"); }
uint32_t civ3::CityBase::counts_unit(Unit*, int32_t) { civ3::detail::vtable_purecall_trap("city_base_vtable", 0x6c, "_purecall"); }
int32_t civ3::CityBase::defenders_wanted() { civ3::detail::vtable_purecall_trap("city_base_vtable", 0x5c, "_purecall"); }
uint8_t civ3::CityBase::enough_defenders() { civ3::detail::vtable_purecall_trap("city_base_vtable", 0x2c, "_purecall"); }
uint8_t civ3::CityBase::flag_needs(int32_t*, uint8_t*, uint8_t*) { civ3::detail::vtable_purecall_trap("city_base_vtable", 0x68, "_purecall"); }
uint8_t civ3::CityBase::has_polluted_tile() { civ3::detail::vtable_purecall_trap("city_base_vtable", 0x30, "_purecall"); }
int32_t civ3::CityBase::instruct_worker(int32_t, int32_t, uint32_t, Unit*) { civ3::detail::vtable_purecall_trap("city_base_vtable", 0x3c, "_purecall"); }
uint32_t civ3::CityBase::is_city_or_larger() { civ3::detail::vtable_purecall_trap("city_base_vtable", 0x64, "_purecall"); }
uint32_t civ3::CityBase::is_metropolis() { civ3::detail::vtable_purecall_trap("city_base_vtable", 0x60, "_purecall"); }
void civ3::CityBase::rush_unit() { civ3::detail::vtable_purecall_trap("city_base_vtable", 0x4c, "_purecall"); }
void civ3::CityBase::sell_replaced() { civ3::detail::vtable_purecall_trap("city_base_vtable", 0x14, "_purecall"); }
int32_t civ3::CityBase::supported_units() { civ3::detail::vtable_purecall_trap("city_base_vtable", 0x48, "_purecall"); }
void civ3::CityBase::take_wonder() { civ3::detail::vtable_purecall_trap("city_base_vtable", 0x54, "_purecall"); }
int32_t civ3::CityBase::tiles_without_jobs(uint32_t) { civ3::detail::vtable_purecall_trap("city_base_vtable", 0x44, "_purecall"); }
int32_t civ3::CityBase::worst_worked_tile() { civ3::detail::vtable_purecall_trap("city_base_vtable", 0x34, "_purecall"); }

// city_vtable, 0x0066dc78
civ3::Vtable civ3::City::dataio_class() const { return CIV3_VTABLE(city_vtable); }

// city_buildings_vtable, 0x00669044
civ3::Vtable civ3::CityBuildings::dataio_class() const { return CIV3_VTABLE(city_buildings_vtable); }

// city_ctpg_vtable, 0x00668f8c
civ3::Vtable civ3::CityCtpg::dataio_class() const { return CIV3_VTABLE(city_ctpg_vtable); }
civ3::DataIO* civ3::CityCtpg::delete_this(uint32_t a0) { return civ3::game::dataio_only_delete(static_cast<civ3::DataIO*>(this), a0); }

// city_population_vtable, 0x0066902c
civ3::Vtable civ3::CityPopulation::dataio_class() const { return CIV3_VTABLE(city_population_vtable); }

// continent_vtable, 0x0067050c
civ3::Vtable civ3::Continent::dataio_class() const { return CIV3_VTABLE(continent_vtable); }
civ3::DataIO* civ3::Continent::delete_this(uint32_t a0) { return static_cast<civ3::DataIO*>(civ3::map_object::vector_deleting_destructor(this, a0)); }
uint32_t civ3::Continent::record_size() { return static_cast<uint32_t>(civ3::map_object::record_size(this)); }

// culture_vtable, 0x0066cbe4
civ3::Vtable civ3::Culture::dataio_class() const { return CIV3_VTABLE(culture_vtable); }
uint32_t civ3::Culture::record_size() { return static_cast<uint32_t>(civ3::map_object::record_size(reinterpret_cast<civ3::Continent*>(this))); }

// date_vtable, 0x00668f74
civ3::Vtable civ3::Date::dataio_class() const { return CIV3_VTABLE(date_vtable); }
civ3::DataIO* civ3::Date::delete_this(uint32_t a0) { return civ3::game::dataio_only_delete(static_cast<civ3::DataIO*>(this), a0); }

// espionage_base_vtable, 0x0066cbf8
civ3::Vtable civ3::Espionage::dataio_class() const { return CIV3_VTABLE(espionage_base_vtable); }
uint32_t civ3::Espionage::record_size() { return static_cast<uint32_t>(civ3::map_object::record_size(reinterpret_cast<civ3::Continent*>(this))); }
uint8_t civ3::Espionage::can_run_mission() { civ3::detail::vtable_purecall_trap("espionage_base_vtable", 0x14, "_purecall"); }

// espionage_vtable_1, 0x0066dc54
civ3::Vtable civ3::DiplomatEspionage::dataio_class() const { return CIV3_VTABLE(espionage_vtable_1); }

// espionage_vtable_2, 0x0066dc38
civ3::Vtable civ3::SpyEspionage::dataio_class() const { return CIV3_VTABLE(espionage_vtable_2); }

// game_base_vtable, 0x0066cb04
civ3::Vtable civ3::GameBase::dataio_class() const { return CIV3_VTABLE(game_base_vtable); }

// game_vtable, 0x0066cb20
civ3::Vtable civ3::Game::dataio_class() const { return CIV3_VTABLE(game_vtable); }

// history_vtable, 0x0066d500
civ3::Vtable civ3::History::dataio_class() const { return CIV3_VTABLE(history_vtable); }

// mp_object_vtable, 0x00666b18
civ3::Vtable civ3::MpObject::dataio_class() const { return CIV3_VTABLE(mp_object_vtable); }
civ3::DataIO* civ3::MpObject::delete_this(uint32_t a0) { return static_cast<civ3::DataIO*>(civ3::net::delete_object(this, a0)); }
uint32_t civ3::MpObject::read(void* a0) { return static_cast<uint32_t>(civ3::net::read(this, static_cast<civ3::CrtFile*>(a0))); }
uint32_t civ3::MpObject::record_size() { return static_cast<uint32_t>(civ3::map_object::record_size(reinterpret_cast<civ3::Continent*>(this))); }

// net_queue_vtable, 0x006672fc
civ3::Vtable civ3::net::NetQueue::dataio_class() const { return CIV3_VTABLE(net_queue_vtable); }
civ3::DataIO* civ3::net::NetQueue::delete_this(uint32_t a0) { return static_cast<civ3::DataIO*>(civ3::net::queue_delete(this, a0)); }
uint32_t civ3::net::NetQueue::write(void* a0) { return civ3::net::queue_write(this, a0); }
uint32_t civ3::net::NetQueue::read(void* a0) { return civ3::net::queue_read(this, static_cast<const void*>(a0)); }
uint32_t civ3::net::NetQueue::record_size() { return civ3::net::queue_record_size(this); }

// palace_vtable, 0x0066e268
civ3::Vtable civ3::Palace::dataio_class() const { return CIV3_VTABLE(palace_vtable); }
civ3::DataIO* civ3::Palace::delete_this(uint32_t a0) { return civ3::game::dataio_only_delete(static_cast<civ3::DataIO*>(this), a0); }
uint32_t civ3::Palace::record_size() { return static_cast<uint32_t>(civ3::map_object::record_size(reinterpret_cast<civ3::Continent*>(this))); }

// plague_vtable, 0x0066caf0
civ3::Vtable civ3::Plague::dataio_class() const { return CIV3_VTABLE(plague_vtable); }

// player_base_vtable, 0x0066cc30
civ3::Vtable civ3::PlayerBase::dataio_class() const { return CIV3_VTABLE(player_base_vtable); }
uint8_t civ3::PlayerBase::accepts_converted_city(City*) { civ3::detail::vtable_purecall_trap("player_base_vtable", 0x14, "_purecall"); }
int32_t civ3::PlayerBase::attitude_toward(int32_t, int32_t) { civ3::detail::vtable_purecall_trap("player_base_vtable", 0x84, "_purecall"); }
void civ3::PlayerBase::balance_rates() { civ3::detail::vtable_purecall_trap("player_base_vtable", 0x2c, "_purecall"); }
int32_t civ3::PlayerBase::best_government() { civ3::detail::vtable_purecall_trap("player_base_vtable", 0x1c, "_purecall"); }
int32_t civ3::PlayerBase::choose_research(uint32_t) { civ3::detail::vtable_purecall_trap("player_base_vtable", 0x58, "_purecall"); }
void civ3::PlayerBase::cities_rush_unit() { civ3::detail::vtable_purecall_trap("player_base_vtable", 0x48, "_purecall"); }
void civ3::PlayerBase::consider_mobilization() { civ3::detail::vtable_purecall_trap("player_base_vtable", 0x28, "_purecall"); }
void civ3::PlayerBase::consider_revolution() { civ3::detail::vtable_purecall_trap("player_base_vtable", 0x24, "_purecall"); }
int32_t civ3::PlayerBase::consider_trade(TripleList*, TripleList*, int32_t, uint32_t, uint32_t, bool, bool, int32_t*, int32_t*, int32_t*) { civ3::detail::vtable_purecall_trap("player_base_vtable", 0x94, "_purecall"); }
uint8_t civ3::PlayerBase::deal_ends(TripleNode*, TripleNode*, int32_t) { civ3::detail::vtable_purecall_trap("player_base_vtable", 0x38, "_purecall"); }
int32_t civ3::PlayerBase::eight() { civ3::detail::vtable_purecall_trap("player_base_vtable", 0x9c, "_purecall"); }
void civ3::PlayerBase::expire_deals() { civ3::detail::vtable_purecall_trap("player_base_vtable", 0x70, "_purecall"); }
void civ3::PlayerBase::hold_meeting(int32_t, bool) { civ3::detail::vtable_purecall_trap("player_base_vtable", 0x74, "_purecall"); }
void civ3::PlayerBase::make_alliance_peace(int32_t) { civ3::detail::vtable_purecall_trap("player_base_vtable", 0xa0, "_purecall"); }
int32_t civ3::PlayerBase::map_value(int32_t, bool) { civ3::detail::vtable_purecall_trap("player_base_vtable", 0x5c, "_purecall"); }
int32_t civ3::PlayerBase::mood_toward(int32_t, int32_t) { civ3::detail::vtable_purecall_trap("player_base_vtable", 0x88, "_purecall"); }
void civ3::PlayerBase::negotiate_with(int32_t) { civ3::detail::vtable_purecall_trap("player_base_vtable", 0x7c, "_purecall"); }
void civ3::PlayerBase::plan_espionage() { civ3::detail::vtable_purecall_trap("player_base_vtable", 0x30, "_purecall"); }
void civ3::PlayerBase::propose_treaties(int32_t) { civ3::detail::vtable_purecall_trap("player_base_vtable", 0x78, "_purecall"); }
uint8_t civ3::PlayerBase::razes_captured_city(City*) { civ3::detail::vtable_purecall_trap("player_base_vtable", 0x18, "_purecall"); }
void civ3::PlayerBase::recompute_landmasses(bool) { civ3::detail::vtable_purecall_trap("player_base_vtable", 0x44, "_purecall"); }
int32_t civ3::PlayerBase::relation_score(int32_t) { civ3::detail::vtable_purecall_trap("player_base_vtable", 0x98, "_purecall"); }
uint8_t civ3::PlayerBase::roll_to_declare_war(int32_t) { civ3::detail::vtable_purecall_trap("player_base_vtable", 0x8c, "_purecall"); }
int32_t civ3::PlayerBase::tech_value(int32_t, bool, bool) { civ3::detail::vtable_purecall_trap("player_base_vtable", 0x54, "_purecall"); }
civ3::Unit* civ3::PlayerBase::unit_to_disband() { civ3::detail::vtable_purecall_trap("player_base_vtable", 0x34, "_purecall"); }
void civ3::PlayerBase::update_government() { civ3::detail::vtable_purecall_trap("player_base_vtable", 0x20, "_purecall"); }
int32_t civ3::PlayerBase::weakest_target_city(int32_t) { civ3::detail::vtable_purecall_trap("player_base_vtable", 0x4c, "_purecall"); }

// player_vtable, 0x0066cb38
civ3::Vtable civ3::Player::dataio_class() const { return CIV3_VTABLE(player_vtable); }

// replay_entry_vtable, 0x0066e7e0
civ3::Vtable civ3::ReplayEntry::dataio_class() const { return CIV3_VTABLE(replay_entry_vtable); }

// replay_turn_vtable, 0x0066e7f4
civ3::Vtable civ3::ReplayTurn::dataio_class() const { return CIV3_VTABLE(replay_turn_vtable); }

// replay_vtable, 0x0066e808
civ3::Vtable civ3::Replay::dataio_class() const { return CIV3_VTABLE(replay_vtable); }

// scenario_base_vtable, 0x0066a654
civ3::Vtable civ3::ScenarioBase::dataio_class() const { return CIV3_VTABLE(scenario_base_vtable); }

// scenario_vtable, 0x0066a63c
civ3::Vtable civ3::Scenario::dataio_class() const { return CIV3_VTABLE(scenario_vtable); }

// tutorial_vtable, 0x0066f8e8
civ3::Vtable civ3::Tutorial::dataio_class() const { return CIV3_VTABLE(tutorial_vtable); }
civ3::DataIO* civ3::Tutorial::delete_this(uint32_t a0) { return static_cast<civ3::DataIO*>(civ3::ui::tutorial_delete(this, a0)); }
uint32_t civ3::Tutorial::record_size() { return static_cast<uint32_t>(civ3::map_object::record_size(reinterpret_cast<civ3::Continent*>(this))); }

// unit_base_vtable, 0x0066fae0
civ3::Vtable civ3::UnitBase::dataio_class() const { return CIV3_VTABLE(unit_base_vtable); }
void civ3::UnitBase::ai_pillage(int32_t, int32_t) { civ3::detail::vtable_purecall_trap("unit_base_vtable", 0x28, "_purecall"); }
void civ3::UnitBase::set_target(int32_t, int32_t) { civ3::detail::vtable_purecall_trap("unit_base_vtable", 0x60, "_purecall"); }
int32_t civ3::UnitBase::adjacent_sea() { civ3::detail::vtable_purecall_trap("unit_base_vtable", 0x34, "_purecall"); }
int32_t civ3::UnitBase::ai_site_value(int32_t, int32_t, City*) { civ3::detail::vtable_purecall_trap("unit_base_vtable", 0x2c, "_purecall"); }
int32_t civ3::UnitBase::ai_target_value(Unit*) { civ3::detail::vtable_purecall_trap("unit_base_vtable", 0x6c, "_purecall"); }
int32_t civ3::UnitBase::ai_tile_value(int32_t, int32_t) { civ3::detail::vtable_purecall_trap("unit_base_vtable", 0x30, "_purecall"); }
void civ3::UnitBase::ai_upgrade() { civ3::detail::vtable_purecall_trap("unit_base_vtable", 0x44, "_purecall"); }
uint8_t civ3::UnitBase::carry_out_orders() { civ3::detail::vtable_purecall_trap("unit_base_vtable", 0x5c, "_purecall"); }
void civ3::UnitBase::clear_orders() { civ3::detail::vtable_purecall_trap("unit_base_vtable", 0x68, "_purecall"); }
uint8_t civ3::UnitBase::escorter_here() { civ3::detail::vtable_purecall_trap("unit_base_vtable", 0x64, "_purecall"); }
int32_t civ3::UnitBase::escorts_needed() { civ3::detail::vtable_purecall_trap("unit_base_vtable", 0x14, "_purecall"); }
void civ3::UnitBase::escorts_with_it(uint8_t*, uint8_t*) { civ3::detail::vtable_purecall_trap("unit_base_vtable", 0x24, "_purecall"); }
uint8_t civ3::UnitBase::has_enough_escorts() { civ3::detail::vtable_purecall_trap("unit_base_vtable", 0x20, "_purecall"); }
uint8_t civ3::UnitBase::has_strong_escorts(Unit*) { civ3::detail::vtable_purecall_trap("unit_base_vtable", 0x48, "_purecall"); }
uint8_t civ3::UnitBase::is_enemy_of_player(int32_t, uint32_t) { civ3::detail::vtable_purecall_trap("unit_base_vtable", 0x3c, "_purecall"); }
uint8_t civ3::UnitBase::is_enemy_of_unit(Unit*, bool) { civ3::detail::vtable_purecall_trap("unit_base_vtable", 0x40, "_purecall"); }
void civ3::UnitBase::standing_orders(int32_t) { civ3::detail::vtable_purecall_trap("unit_base_vtable", 0x58, "_purecall"); }
int32_t civ3::UnitBase::step(int32_t, bool) { civ3::detail::vtable_purecall_trap("unit_base_vtable", 0x4c, "_purecall"); }
void civ3::UnitBase::take_turn() { civ3::detail::vtable_purecall_trap("unit_base_vtable", 0x54, "_purecall"); }
uint8_t civ3::UnitBase::takes_aboard(Unit*) { civ3::detail::vtable_purecall_trap("unit_base_vtable", 0x38, "_purecall"); }
int32_t civ3::UnitBase::teleport(int32_t, int32_t, Unit*) { civ3::detail::vtable_purecall_trap("unit_base_vtable", 0x50, "_purecall"); }

// unit_vtable, 0x0066dcf0
civ3::Vtable civ3::Unit::dataio_class() const { return CIV3_VTABLE(unit_vtable); }

// unit_escorters_vtable, 0x0066fac4
civ3::Vtable civ3::UnitEscorters::dataio_class() const { return CIV3_VTABLE(unit_escorters_vtable); }

// colony_vtable, 0x00670318
civ3::Vtable civ3::Colony::dataio_class() const { return CIV3_VTABLE(colony_vtable); }
civ3::DataIO* civ3::Colony::delete_this(uint32_t a0) { return static_cast<civ3::DataIO*>(civ3::map_object::scalar_deleting_destructor(reinterpret_cast<civ3::Continent*>(this), a0)); }
uint32_t civ3::Colony::record_size() { return static_cast<uint32_t>(civ3::map_object::record_size(reinterpret_cast<civ3::Continent*>(this))); }

// airfield_vtable, 0x00670330
civ3::Vtable civ3::Airfield::dataio_class() const { return CIV3_VTABLE(airfield_vtable); }
civ3::DataIO* civ3::Airfield::delete_this(uint32_t a0) { return static_cast<civ3::DataIO*>(civ3::map_object::scalar_deleting_destructor(reinterpret_cast<civ3::Continent*>(this), a0)); }
uint32_t civ3::Airfield::record_size() { return static_cast<uint32_t>(civ3::map_object::record_size(reinterpret_cast<civ3::Continent*>(this))); }

// outpost_vtable, 0x00670348
civ3::Vtable civ3::Outpost::dataio_class() const { return CIV3_VTABLE(outpost_vtable); }
civ3::DataIO* civ3::Outpost::delete_this(uint32_t a0) { return static_cast<civ3::DataIO*>(civ3::map_object::scalar_deleting_destructor(reinterpret_cast<civ3::Continent*>(this), a0)); }
uint32_t civ3::Outpost::record_size() { return static_cast<uint32_t>(civ3::map_object::record_size(reinterpret_cast<civ3::Continent*>(this))); }

// radar_tower_vtable, 0x00670360
civ3::Vtable civ3::RadarTower::dataio_class() const { return CIV3_VTABLE(radar_tower_vtable); }
civ3::DataIO* civ3::RadarTower::delete_this(uint32_t a0) { return static_cast<civ3::DataIO*>(civ3::map_object::scalar_deleting_destructor(reinterpret_cast<civ3::Continent*>(this), a0)); }
uint32_t civ3::RadarTower::record_size() { return static_cast<uint32_t>(civ3::map_object::record_size(reinterpret_cast<civ3::Continent*>(this))); }

// victory_location_vtable, 0x00670300
civ3::Vtable civ3::VictoryLocation::dataio_class() const { return CIV3_VTABLE(victory_location_vtable); }
civ3::DataIO* civ3::VictoryLocation::delete_this(uint32_t a0) { return static_cast<civ3::DataIO*>(civ3::map_object::scalar_deleting_destructor(reinterpret_cast<civ3::Continent*>(this), a0)); }
uint32_t civ3::VictoryLocation::record_size() { return static_cast<uint32_t>(civ3::map_object::record_size(reinterpret_cast<civ3::Continent*>(this))); }

// tile_dataio_vtable, 0x006701b0
civ3::Vtable civ3::TileIO::dataio_class() const { return CIV3_VTABLE(tile_dataio_vtable); }
uint32_t civ3::TileIO::write(void* a0) { return civ3::game::tile_write(static_cast<civ3::DataIO*>(this), a0); }
uint32_t civ3::TileIO::read(void* a0) { return civ3::game::tile_read(static_cast<civ3::DataIO*>(this), a0); }
uint32_t civ3::TileIO::record_size() { return civ3::game::tile_record_size(static_cast<civ3::DataIO*>(this)); }

// map_io_vtable, 0x0067010c
civ3::Vtable civ3::WorldRecord::dataio_class() const { return CIV3_VTABLE(map_io_vtable); }

// main_screen_cnsl_vtable, 0x0066b3b0
civ3::Vtable civ3::ConsoleRecord::dataio_class() const { return CIV3_VTABLE(main_screen_cnsl_vtable); }
civ3::DataIO* civ3::ConsoleRecord::delete_this(uint32_t a0) { return static_cast<civ3::DataIO*>(civ3::ui::main_screen_dataio_delete(static_cast<civ3::DataIO*>(this), a0)); }
uint32_t civ3::ConsoleRecord::record_size() { return civ3::ui::main_screen_record_size(static_cast<civ3::DataIO*>(this)); }

// foreign_advisor_dataio_vtable, 0x0066c908
civ3::Vtable civ3::ForeignRecord::dataio_class() const { return CIV3_VTABLE(foreign_advisor_dataio_vtable); }
civ3::DataIO* civ3::ForeignRecord::delete_this(uint32_t a0) { return static_cast<civ3::DataIO*>(civ3::ui::foreign_advisor_dataio_delete(static_cast<civ3::DataIO*>(this), a0)); }
uint32_t civ3::ForeignRecord::record_size() { return static_cast<uint32_t>(civ3::map_object::record_size(reinterpret_cast<civ3::Continent*>(this))); }
