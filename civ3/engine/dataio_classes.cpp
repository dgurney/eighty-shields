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
civ3::DataIO* civ3::Bitmap::delete_this(uint32_t a0) { return civ3::detail::call_slot<&civ3::game::dataio_only_delete, civ3::DataIO*>(this, a0); }
uint32_t civ3::Bitmap::record_size() { return civ3::detail::call_slot<&civ3::map_object::record_size, uint32_t>(this); }

// campaign_entry_vtable, 0x00668d98
civ3::Vtable civ3::CampaignEntry::dataio_class() const { return CIV3_VTABLE(campaign_entry_vtable); }
civ3::DataIO* civ3::CampaignEntry::delete_this(uint32_t a0) { return civ3::detail::call_slot<&civ3::game::campaign_entry_delete, civ3::DataIO*>(this, a0); }
uint32_t civ3::CampaignEntry::write(void* a0) { return civ3::detail::call_slot<&civ3::game::campaign_entry_write, uint32_t>(this, a0); }
uint32_t civ3::CampaignEntry::read(void* a0) { return civ3::detail::call_slot<&civ3::game::campaign_entry_read, uint32_t>(this, a0); }
uint32_t civ3::CampaignEntry::record_size() { return civ3::detail::call_slot<&civ3::game::campaign_entry_record_size, uint32_t>(this); }

// campaign_record_vtable, 0x00668dac
civ3::Vtable civ3::CampaignRecord::dataio_class() const { return CIV3_VTABLE(campaign_record_vtable); }
civ3::DataIO* civ3::CampaignRecord::delete_this(uint32_t a0) { return civ3::detail::call_slot<&civ3::game::campaign_record_delete, civ3::DataIO*>(this, a0); }
uint32_t civ3::CampaignRecord::write(void* a0) { return civ3::detail::call_slot<&civ3::game::campaign_record_write, uint32_t>(this, a0); }
uint32_t civ3::CampaignRecord::read(void* a0) { return civ3::detail::call_slot<&civ3::game::campaign_record_read, uint32_t>(this, a0); }
uint32_t civ3::CampaignRecord::record_size() { return civ3::detail::call_slot<&civ3::game::campaign_record_record_size, uint32_t>(this); }

// citizen_vtable, 0x00669074
civ3::Vtable civ3::Citizen::dataio_class() const { return CIV3_VTABLE(citizen_vtable); }
civ3::DataIO* civ3::Citizen::delete_this(uint32_t a0) { return civ3::detail::call_slot<&civ3::game::citizen_delete, civ3::DataIO*>(this, a0); }
uint32_t civ3::Citizen::record_size() { return civ3::detail::call_slot<&civ3::map_object::record_size, uint32_t>(this); }

// city_base_vtable, 0x00668fa8
civ3::Vtable civ3::CityBase::dataio_class() const { return CIV3_VTABLE(city_base_vtable); }
civ3::DataIO* civ3::CityBase::delete_this(uint32_t a0) { return civ3::detail::call_slot<&civ3::game::city_base_delete, civ3::DataIO*>(this, a0); }
uint32_t civ3::CityBase::write(void* a0) { return civ3::detail::call_slot<&civ3::game::city_write, uint32_t>(this, a0); }
uint32_t civ3::CityBase::read(void* a0) { return civ3::detail::call_slot<&civ3::game::city_read, uint32_t>(this, a0); }
uint32_t civ3::CityBase::record_size() { return civ3::detail::call_slot<&civ3::game::city_record_size, uint32_t>(this); }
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
civ3::DataIO* civ3::City::delete_this(uint32_t a0) { return civ3::detail::call_slot<&civ3::game::city_delete, civ3::DataIO*>(this, a0); }
uint8_t civ3::City::keeps_defender(int32_t a0) { return civ3::detail::call_slot<&civ3::cities::ai_keeps, uint8_t>(this, a0); }
void civ3::City::ai_manage() { return civ3::detail::call_slot<&civ3::cities::ai_manage, void>(this); }
void civ3::City::ai_set_production(uint32_t a0) { return civ3::detail::call_slot<&civ3::cities::ai_set_production, void>(this, a0); }
void civ3::City::assign_citizens(uint32_t a0) { return civ3::detail::call_slot<&civ3::cities::assign_citizens, void>(this, a0); }
int32_t civ3::City::best_attacker() { return civ3::detail::call_slot<&civ3::cities::best_attacker, int32_t>(this); }
int32_t civ3::City::best_defender(uint32_t a0, uint32_t a1) { return civ3::detail::call_slot<&civ3::cities::best_defender, int32_t>(this, a0, a1); }
int32_t civ3::City::best_warship() { return civ3::detail::call_slot<&civ3::cities::best_warship, int32_t>(this); }
int32_t civ3::City::best_worker_tile(Unit* a0, uint32_t a1) { return civ3::detail::call_slot<&civ3::cities::best_worker_tile, int32_t>(this, a0, a1); }
void civ3::City::build_costliest() { return civ3::detail::call_slot<&civ3::cities::build_costliest, void>(this); }
uint32_t civ3::City::counts_unit(Unit* a0, int32_t a1) { return civ3::detail::call_slot<&civ3::cities::ai_counts_unit, uint32_t>(this, a0, a1); }
int32_t civ3::City::defenders_wanted() { return civ3::detail::call_slot<&civ3::cities::defenders_wanted, int32_t>(this); }
uint8_t civ3::City::enough_defenders() { return civ3::detail::call_slot<&civ3::cities::ai_enough_defenders, uint8_t>(this); }
uint8_t civ3::City::flag_needs(int32_t* a0, uint8_t* a1, uint8_t* a2) { return civ3::detail::call_slot<&civ3::cities::ai_flags, uint8_t>(this, a0, a1, a2); }
uint8_t civ3::City::has_polluted_tile() { return civ3::detail::call_slot<&civ3::cities::ai_has_polluted_tile, uint8_t>(this); }
int32_t civ3::City::instruct_worker(int32_t a0, int32_t a1, uint32_t a2, Unit* a3) { return civ3::detail::call_slot<&civ3::cities::instruct_worker, int32_t>(this, a0, a1, a2, a3); }
uint32_t civ3::City::is_city_or_larger() { return civ3::detail::call_slot<&civ3::game::city_is_city_or_larger, uint32_t>(this); }
uint32_t civ3::City::is_metropolis() { return civ3::detail::call_slot<&civ3::game::city_is_metropolis, uint32_t>(this); }
void civ3::City::rush_unit() { return civ3::detail::call_slot<&civ3::cities::ai_rush_unit, void>(this); }
void civ3::City::sell_replaced() { return civ3::detail::call_slot<&civ3::cities::sell_replaced, void>(this); }
int32_t civ3::City::supported_units() { return civ3::detail::call_slot<&civ3::cities::supported_units, int32_t>(this); }
void civ3::City::take_wonder() { return civ3::detail::call_slot<&civ3::cities::ai_take_wonder, void>(this); }
int32_t civ3::City::tiles_without_jobs(uint32_t a0) { return civ3::detail::call_slot<&civ3::cities::ai_tiles_without_jobs, int32_t>(this, a0); }
int32_t civ3::City::worst_worked_tile() { return civ3::detail::call_slot<&civ3::cities::worst_worked_tile, int32_t>(this); }

// city_buildings_vtable, 0x00669044
civ3::Vtable civ3::CityBuildings::dataio_class() const { return CIV3_VTABLE(city_buildings_vtable); }
civ3::DataIO* civ3::CityBuildings::delete_this(uint32_t a0) { return civ3::detail::call_slot<&civ3::game::city_buildings_delete, civ3::DataIO*>(this, a0); }
uint32_t civ3::CityBuildings::write(void* a0) { return civ3::detail::call_slot<&civ3::game::city_buildings_write, uint32_t>(this, a0); }
uint32_t civ3::CityBuildings::read(void* a0) { return civ3::detail::call_slot<&civ3::game::city_buildings_read, uint32_t>(this, a0); }
uint32_t civ3::CityBuildings::record_size() { return civ3::detail::call_slot<&civ3::game::city_buildings_record_size, uint32_t>(this); }

// city_ctpg_vtable, 0x00668f8c
civ3::Vtable civ3::CityCtpg::dataio_class() const { return CIV3_VTABLE(city_ctpg_vtable); }
civ3::DataIO* civ3::CityCtpg::delete_this(uint32_t a0) { return civ3::detail::call_slot<&civ3::game::dataio_only_delete, civ3::DataIO*>(this, a0); }
uint32_t civ3::CityCtpg::write(void* a0) { return civ3::detail::call_slot<&civ3::game::city_ctpg_write, uint32_t>(this, a0); }
uint32_t civ3::CityCtpg::read(void* a0) { return civ3::detail::call_slot<&civ3::game::city_ctpg_read, uint32_t>(this, a0); }
uint32_t civ3::CityCtpg::record_size() { return civ3::detail::call_slot<&civ3::game::city_ctpg_record_size, uint32_t>(this); }

// city_population_vtable, 0x0066902c
civ3::Vtable civ3::CityPopulation::dataio_class() const { return CIV3_VTABLE(city_population_vtable); }
civ3::DataIO* civ3::CityPopulation::delete_this(uint32_t a0) { return civ3::detail::call_slot<&civ3::game::city_population_delete, civ3::DataIO*>(this, a0); }
uint32_t civ3::CityPopulation::write(void* a0) { return civ3::detail::call_slot<&civ3::game::city_population_write, uint32_t>(this, a0); }
uint32_t civ3::CityPopulation::read(void* a0) { return civ3::detail::call_slot<&civ3::game::city_population_read, uint32_t>(this, a0); }
uint32_t civ3::CityPopulation::record_size() { return civ3::detail::call_slot<&civ3::game::city_population_record_size, uint32_t>(this); }

// continent_vtable, 0x0067050c
civ3::Vtable civ3::Continent::dataio_class() const { return CIV3_VTABLE(continent_vtable); }
civ3::DataIO* civ3::Continent::delete_this(uint32_t a0) { return civ3::detail::call_slot<&civ3::map_object::vector_deleting_destructor, civ3::DataIO*>(this, a0); }
uint32_t civ3::Continent::record_size() { return civ3::detail::call_slot<&civ3::map_object::record_size, uint32_t>(this); }

// culture_vtable, 0x0066cbe4
civ3::Vtable civ3::Culture::dataio_class() const { return CIV3_VTABLE(culture_vtable); }
civ3::DataIO* civ3::Culture::delete_this(uint32_t a0) { return civ3::detail::call_slot<&civ3::game::culture_delete, civ3::DataIO*>(this, a0); }
uint32_t civ3::Culture::record_size() { return civ3::detail::call_slot<&civ3::map_object::record_size, uint32_t>(this); }

// date_vtable, 0x00668f74
civ3::Vtable civ3::Date::dataio_class() const { return CIV3_VTABLE(date_vtable); }
civ3::DataIO* civ3::Date::delete_this(uint32_t a0) { return civ3::detail::call_slot<&civ3::game::dataio_only_delete, civ3::DataIO*>(this, a0); }
uint32_t civ3::Date::write(void* a0) { return civ3::detail::call_slot<&civ3::game::date_write, uint32_t>(this, a0); }
uint32_t civ3::Date::read(void* a0) { return civ3::detail::call_slot<&civ3::game::date_read, uint32_t>(this, a0); }
uint32_t civ3::Date::record_size() { return civ3::detail::call_slot<&civ3::game::date_record_size, uint32_t>(this); }
uint32_t civ3::Date::read_old_record(const void* a0) { return civ3::detail::call_slot<&civ3::game::date_copy_record, uint32_t>(this, a0); }

// espionage_base_vtable, 0x0066cbf8
civ3::Vtable civ3::Espionage::dataio_class() const { return CIV3_VTABLE(espionage_base_vtable); }
civ3::DataIO* civ3::Espionage::delete_this(uint32_t a0) { return civ3::detail::call_slot<&civ3::game::espionage_delete, civ3::DataIO*>(this, a0); }
uint32_t civ3::Espionage::record_size() { return civ3::detail::call_slot<&civ3::map_object::record_size, uint32_t>(this); }
uint8_t civ3::Espionage::can_run_mission() { civ3::detail::vtable_purecall_trap("espionage_base_vtable", 0x14, "_purecall"); }

// espionage_vtable_1, 0x0066dc54
civ3::Vtable civ3::DiplomatEspionage::dataio_class() const { return CIV3_VTABLE(espionage_vtable_1); }
uint8_t civ3::DiplomatEspionage::can_run_mission() { return civ3::detail::call_slot<&civ3::espionage::diplomat_can_act, uint8_t>(this); }

// espionage_vtable_2, 0x0066dc38
civ3::Vtable civ3::SpyEspionage::dataio_class() const { return CIV3_VTABLE(espionage_vtable_2); }
uint8_t civ3::SpyEspionage::can_run_mission() { return civ3::detail::call_slot<&civ3::espionage::spy_can_act, uint8_t>(this); }

// game_base_vtable, 0x0066cb04
civ3::Vtable civ3::GameBase::dataio_class() const { return CIV3_VTABLE(game_base_vtable); }
civ3::DataIO* civ3::GameBase::delete_this(uint32_t a0) { return civ3::detail::call_slot<&civ3::game::game_base_delete, civ3::DataIO*>(this, a0); }
uint32_t civ3::GameBase::write(void* a0) { return civ3::detail::call_slot<&civ3::game::write, uint32_t>(this, a0); }
uint32_t civ3::GameBase::read(void* a0) { return civ3::detail::call_slot<&civ3::game::read, uint32_t>(this, a0); }
uint32_t civ3::GameBase::record_size() { return civ3::detail::call_slot<&civ3::game::record_size, uint32_t>(this); }

// game_vtable, 0x0066cb20
civ3::Vtable civ3::Game::dataio_class() const { return CIV3_VTABLE(game_vtable); }
civ3::DataIO* civ3::Game::delete_this(uint32_t a0) { return civ3::detail::call_slot<&civ3::game::game_delete, civ3::DataIO*>(this, a0); }

// history_vtable, 0x0066d500
civ3::Vtable civ3::History::dataio_class() const { return CIV3_VTABLE(history_vtable); }
civ3::DataIO* civ3::History::delete_this(uint32_t a0) { return civ3::detail::call_slot<&civ3::game::history_delete, civ3::DataIO*>(this, a0); }
uint32_t civ3::History::write(void* a0) { return civ3::detail::call_slot<&civ3::history::write, uint32_t>(this, a0); }
uint32_t civ3::History::read(void* a0) { return civ3::detail::call_slot<&civ3::history::read, uint32_t>(this, a0); }
uint32_t civ3::History::record_size() { return civ3::detail::call_slot<&civ3::history::record_size, uint32_t>(this); }

// mp_object_vtable, 0x00666b18
civ3::Vtable civ3::MpObject::dataio_class() const { return CIV3_VTABLE(mp_object_vtable); }
civ3::DataIO* civ3::MpObject::delete_this(uint32_t a0) { return civ3::detail::call_slot<&civ3::net::delete_object, civ3::DataIO*>(this, a0); }
uint32_t civ3::MpObject::read(void* a0) { return civ3::detail::call_slot<&civ3::net::read, uint32_t>(this, a0); }
uint32_t civ3::MpObject::record_size() { return civ3::detail::call_slot<&civ3::map_object::record_size, uint32_t>(this); }

// net_queue_vtable, 0x006672fc
civ3::Vtable civ3::net::NetQueue::dataio_class() const { return CIV3_VTABLE(net_queue_vtable); }
civ3::DataIO* civ3::net::NetQueue::delete_this(uint32_t a0) { return civ3::detail::call_slot<&civ3::net::queue_delete, civ3::DataIO*>(this, a0); }
uint32_t civ3::net::NetQueue::write(void* a0) { return civ3::detail::call_slot<&civ3::net::queue_write, uint32_t>(this, a0); }
uint32_t civ3::net::NetQueue::read(void* a0) { return civ3::detail::call_slot<&civ3::net::queue_read, uint32_t>(this, a0); }
uint32_t civ3::net::NetQueue::record_size() { return civ3::detail::call_slot<&civ3::net::queue_record_size, uint32_t>(this); }

// palace_vtable, 0x0066e268
civ3::Vtable civ3::Palace::dataio_class() const { return CIV3_VTABLE(palace_vtable); }
civ3::DataIO* civ3::Palace::delete_this(uint32_t a0) { return civ3::detail::call_slot<&civ3::game::dataio_only_delete, civ3::DataIO*>(this, a0); }
uint32_t civ3::Palace::record_size() { return civ3::detail::call_slot<&civ3::map_object::record_size, uint32_t>(this); }

// plague_vtable, 0x0066caf0
civ3::Vtable civ3::Plague::dataio_class() const { return CIV3_VTABLE(plague_vtable); }
civ3::DataIO* civ3::Plague::delete_this(uint32_t a0) { return civ3::detail::call_slot<&civ3::game::plague_delete, civ3::DataIO*>(this, a0); }
uint32_t civ3::Plague::write(void* a0) { return civ3::detail::call_slot<&civ3::game::plague_write, uint32_t>(this, a0); }
uint32_t civ3::Plague::read(void* a0) { return civ3::detail::call_slot<&civ3::game::plague_read, uint32_t>(this, a0); }
uint32_t civ3::Plague::record_size() { return civ3::detail::call_slot<&civ3::game::plague_record_size, uint32_t>(this); }

// player_base_vtable, 0x0066cc30
civ3::Vtable civ3::PlayerBase::dataio_class() const { return CIV3_VTABLE(player_base_vtable); }
civ3::DataIO* civ3::PlayerBase::delete_this(uint32_t a0) { return civ3::detail::call_slot<&civ3::players::delete_base, civ3::DataIO*>(this, a0); }
uint32_t civ3::PlayerBase::write(void* a0) { return civ3::detail::call_slot<&civ3::game::player_write, uint32_t>(this, a0); }
uint32_t civ3::PlayerBase::read(void* a0) { return civ3::detail::call_slot<&civ3::game::player_read, uint32_t>(this, a0); }
uint32_t civ3::PlayerBase::record_size() { return civ3::detail::call_slot<&civ3::game::player_record_size, uint32_t>(this); }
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
civ3::DataIO* civ3::Player::delete_this(uint32_t a0) { return civ3::detail::call_slot<&civ3::players::delete_with, civ3::DataIO*>(this, a0); }
uint8_t civ3::Player::accepts_converted_city(City* a0) { return civ3::detail::call_slot<&civ3::players::accepts_converted_city, uint8_t>(this, a0); }
int32_t civ3::Player::attitude_toward(int32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::players::attitude_toward, int32_t>(this, a0, a1); }
void civ3::Player::balance_rates() { return civ3::detail::call_slot<&civ3::players::balance_rates, void>(this); }
int32_t civ3::Player::best_government() { return civ3::detail::call_slot<&civ3::players::best_government, int32_t>(this); }
int32_t civ3::Player::choose_research(uint32_t a0) { return civ3::detail::call_slot<&civ3::players::suggest_research, int32_t>(this, a0); }
void civ3::Player::cities_rush_unit() { return civ3::detail::call_slot<&civ3::players::cities_rush_unit, void>(this); }
int32_t civ3::Player::compare_races(int32_t a0) { return civ3::detail::call_slot<&civ3::players::compare_races, int32_t>(this, a0); }
void civ3::Player::consider_mobilization() { return civ3::detail::call_slot<&civ3::players::consider_mobilization, void>(this); }
void civ3::Player::consider_revolution() { return civ3::detail::call_slot<&civ3::players::consider_revolution, void>(this); }
int32_t civ3::Player::consider_trade(TripleList* a0, TripleList* a1, int32_t a2, uint32_t a3, uint32_t a4, bool a5, bool a6, int32_t* a7, int32_t* a8, int32_t* a9) { return civ3::detail::call_slot<&civ3::players::consider_trade, int32_t>(this, a0, a1, a2, a3, a4, a5, a6, a7, a8, a9); }
uint8_t civ3::Player::deal_ends(TripleNode* a0, TripleNode* a1, int32_t a2) { return civ3::detail::call_slot<&civ3::players::deal_ends, uint8_t>(this, a0, a1, a2); }
int32_t civ3::Player::eight() { return civ3::detail::call_slot<&civ3::players::eight, int32_t>(this); }
void civ3::Player::expire_deals() { return civ3::detail::call_slot<&civ3::players::expire_deals, void>(this); }
void civ3::Player::hold_meeting(int32_t a0, bool a1) { return civ3::detail::call_slot<&civ3::players::hold_meeting, void>(this, a0, a1); }
void civ3::Player::make_alliance_peace(int32_t a0) { return civ3::detail::call_slot<&civ3::players::make_alliance_peace, void>(this, a0); }
int32_t civ3::Player::map_value(int32_t a0, bool a1) { return civ3::detail::call_slot<&civ3::players::map_value, int32_t>(this, a0, a1); }
int32_t civ3::Player::mood_toward(int32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::players::mood_toward, int32_t>(this, a0, a1); }
void civ3::Player::negotiate_with(int32_t a0) { return civ3::detail::call_slot<&civ3::players::negotiate_with, void>(this, a0); }
void civ3::Player::plan_espionage() { return civ3::detail::call_slot<&civ3::players::plan_espionage, void>(this); }
void civ3::Player::propose_treaties(int32_t a0) { return civ3::detail::call_slot<&civ3::players::propose_treaties, void>(this, a0); }
uint8_t civ3::Player::razes_captured_city(City* a0) { return civ3::detail::call_slot<&civ3::players::razes_captured_city, uint8_t>(this, a0); }
void civ3::Player::recompute_landmasses(bool a0) { return civ3::detail::call_slot<&civ3::players::recompute_landmasses, void>(this, a0); }
int32_t civ3::Player::relation_score(int32_t a0) { return civ3::detail::call_slot<&civ3::players::relation_score, int32_t>(this, a0); }
uint8_t civ3::Player::roll_to_declare_war(int32_t a0) { return civ3::detail::call_slot<&civ3::players::roll_to_declare_war, uint8_t>(this, a0); }
int32_t civ3::Player::tech_value(int32_t a0, bool a1, bool a2) { return civ3::detail::call_slot<&civ3::players::tech_value, int32_t>(this, a0, a1, a2); }
civ3::Unit* civ3::Player::unit_to_disband() { return civ3::detail::call_slot<&civ3::players::unit_to_disband, civ3::Unit*>(this); }
void civ3::Player::update_government() { return civ3::detail::call_slot<&civ3::players::update_government, void>(this); }
int32_t civ3::Player::weakest_target_city(int32_t a0) { return civ3::detail::call_slot<&civ3::players::weakest_target_city, int32_t>(this, a0); }
uint8_t civ3::Player::would_trade_tech(int32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::players::would_trade_tech, uint8_t>(this, a0, a1); }

// replay_entry_vtable, 0x0066e7e0
civ3::Vtable civ3::ReplayEntry::dataio_class() const { return CIV3_VTABLE(replay_entry_vtable); }
civ3::DataIO* civ3::ReplayEntry::delete_this(uint32_t a0) { return civ3::detail::call_slot<&civ3::game::replay_entry_delete, civ3::DataIO*>(this, a0); }
uint32_t civ3::ReplayEntry::write(void* a0) { return civ3::detail::call_slot<&civ3::replay::write_entry, uint32_t>(this, a0); }
uint32_t civ3::ReplayEntry::read(void* a0) { return civ3::detail::call_slot<&civ3::replay::read_entry, uint32_t>(this, a0); }
uint32_t civ3::ReplayEntry::record_size() { return civ3::detail::call_slot<&civ3::replay::entry_size, uint32_t>(this); }

// replay_turn_vtable, 0x0066e7f4
civ3::Vtable civ3::ReplayTurn::dataio_class() const { return CIV3_VTABLE(replay_turn_vtable); }
civ3::DataIO* civ3::ReplayTurn::delete_this(uint32_t a0) { return civ3::detail::call_slot<&civ3::game::replay_turn_delete, civ3::DataIO*>(this, a0); }
uint32_t civ3::ReplayTurn::write(void* a0) { return civ3::detail::call_slot<&civ3::replay::write_turn, uint32_t>(this, a0); }
uint32_t civ3::ReplayTurn::read(void* a0) { return civ3::detail::call_slot<&civ3::replay::read_turn, uint32_t>(this, a0); }
uint32_t civ3::ReplayTurn::record_size() { return civ3::detail::call_slot<&civ3::replay::turn_size, uint32_t>(this); }

// replay_vtable, 0x0066e808
civ3::Vtable civ3::Replay::dataio_class() const { return CIV3_VTABLE(replay_vtable); }
civ3::DataIO* civ3::Replay::delete_this(uint32_t a0) { return civ3::detail::call_slot<&civ3::game::replay_delete, civ3::DataIO*>(this, a0); }
uint32_t civ3::Replay::write(void* a0) { return civ3::detail::call_slot<&civ3::replay::write, uint32_t>(this, a0); }
uint32_t civ3::Replay::read(void* a0) { return civ3::detail::call_slot<&civ3::replay::read, uint32_t>(this, a0); }
uint32_t civ3::Replay::record_size() { return civ3::detail::call_slot<&civ3::replay::size, uint32_t>(this); }

// scenario_base_vtable, 0x0066a654
civ3::Vtable civ3::ScenarioBase::dataio_class() const { return CIV3_VTABLE(scenario_base_vtable); }
civ3::DataIO* civ3::ScenarioBase::delete_this(uint32_t a0) { return civ3::detail::call_slot<&civ3::scenario::base_delete, civ3::DataIO*>(this, a0); }
uint32_t civ3::ScenarioBase::write(void* a0) { return civ3::detail::call_slot<&civ3::biq::write_bic_record, uint32_t>(this, a0); }
uint32_t civ3::ScenarioBase::read(void* a0) { return civ3::detail::call_slot<&civ3::biq::read_bic_record, uint32_t>(this, a0); }
uint32_t civ3::ScenarioBase::record_size() { return civ3::detail::call_slot<&civ3::scenario::record_size, uint32_t>(this); }

// scenario_vtable, 0x0066a63c
civ3::Vtable civ3::Scenario::dataio_class() const { return CIV3_VTABLE(scenario_vtable); }
civ3::DataIO* civ3::Scenario::delete_this(uint32_t a0) { return civ3::detail::call_slot<&civ3::scenario::scalar_deleting_destructor, civ3::DataIO*>(this, a0); }

// tutorial_vtable, 0x0066f8e8
civ3::Vtable civ3::Tutorial::dataio_class() const { return CIV3_VTABLE(tutorial_vtable); }
civ3::DataIO* civ3::Tutorial::delete_this(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::tutorial_delete, civ3::DataIO*>(this, a0); }
uint32_t civ3::Tutorial::record_size() { return civ3::detail::call_slot<&civ3::map_object::record_size, uint32_t>(this); }

// unit_base_vtable, 0x0066fae0
civ3::Vtable civ3::UnitBase::dataio_class() const { return CIV3_VTABLE(unit_base_vtable); }
civ3::DataIO* civ3::UnitBase::delete_this(uint32_t a0) { return civ3::detail::call_slot<&civ3::units::base_delete, civ3::DataIO*>(this, a0); }
uint32_t civ3::UnitBase::write(void* a0) { return civ3::detail::call_slot<&civ3::units::write, uint32_t>(this, a0); }
uint32_t civ3::UnitBase::read(void* a0) { return civ3::detail::call_slot<&civ3::units::read, uint32_t>(this, a0); }
uint32_t civ3::UnitBase::record_size() { return civ3::detail::call_slot<&civ3::units::record_size, uint32_t>(this); }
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
civ3::DataIO* civ3::Unit::delete_this(uint32_t a0) { return civ3::detail::call_slot<&civ3::units::delete_unit, civ3::DataIO*>(this, a0); }
void civ3::Unit::ai_pillage(int32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::units::ai_pillage_at, void>(this, a0, a1); }
void civ3::Unit::set_target(int32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::units::set_target, void>(this, a0, a1); }
int32_t civ3::Unit::adjacent_sea() { return civ3::detail::call_slot<&civ3::units::adjacent_sea, int32_t>(this); }
int32_t civ3::Unit::ai_site_value(int32_t a0, int32_t a1, City* a2) { return civ3::detail::call_slot<&civ3::units::ai_site_value, int32_t>(this, a0, a1, a2); }
int32_t civ3::Unit::ai_target_value(Unit* a0) { return civ3::detail::call_slot<&civ3::units::ai_target_value, int32_t>(this, a0); }
int32_t civ3::Unit::ai_tile_value(int32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::units::ai_tile_value, int32_t>(this, a0, a1); }
void civ3::Unit::ai_upgrade() { return civ3::detail::call_slot<&civ3::units::ai_upgrade, void>(this); }
uint8_t civ3::Unit::carry_out_orders() { return civ3::detail::call_slot<&civ3::units::carry_out_orders, uint8_t>(this); }
void civ3::Unit::clear_orders() { return civ3::detail::call_slot<&civ3::units::clear_orders, void>(this); }
uint8_t civ3::Unit::escorter_here() { return civ3::detail::call_slot<&civ3::units::escorter_here, uint8_t>(this); }
int32_t civ3::Unit::escorts_needed() { return civ3::detail::call_slot<&civ3::units::escorts_needed, int32_t>(this); }
void civ3::Unit::escorts_with_it(uint8_t* a0, uint8_t* a1) { return civ3::detail::call_slot<&civ3::units::escorts_with_it, void>(this, a0, a1); }
uint8_t civ3::Unit::has_enough_escorts() { return civ3::detail::call_slot<&civ3::units::has_enough_escorts, uint8_t>(this); }
uint8_t civ3::Unit::has_strong_escorts(Unit* a0) { return civ3::detail::call_slot<&civ3::units::has_strong_escorts, uint8_t>(this, a0); }
uint8_t civ3::Unit::is_enemy_of_player(int32_t a0, uint32_t a1) { return civ3::detail::call_slot<&civ3::units::is_enemy_of_player, uint8_t>(this, a0, a1); }
uint8_t civ3::Unit::is_enemy_of_unit(Unit* a0, bool a1) { return civ3::detail::call_slot<&civ3::units::is_enemy_of_unit, uint8_t>(this, a0, a1); }
void civ3::Unit::standing_orders(int32_t a0) { return civ3::detail::call_slot<&civ3::units::standing_orders, void>(this, a0); }
int32_t civ3::Unit::step(int32_t a0, bool a1) { return civ3::detail::call_slot<&civ3::units::escorted_step, int32_t>(this, a0, a1); }
void civ3::Unit::take_turn() { return civ3::detail::call_slot<&civ3::units::take_turn, void>(this); }
uint8_t civ3::Unit::takes_aboard(Unit* a0) { return civ3::detail::call_slot<&civ3::units::takes_aboard, uint8_t>(this, a0); }
int32_t civ3::Unit::teleport(int32_t a0, int32_t a1, Unit* a2) { return civ3::detail::call_slot<&civ3::units::escorted_teleport, int32_t>(this, a0, a1, a2); }

// unit_escorters_vtable, 0x0066fac4
civ3::Vtable civ3::UnitEscorters::dataio_class() const { return CIV3_VTABLE(unit_escorters_vtable); }
civ3::DataIO* civ3::UnitEscorters::delete_this(uint32_t a0) { return civ3::detail::call_slot<&civ3::units::escorters_delete, civ3::DataIO*>(this, a0); }
uint32_t civ3::UnitEscorters::write(void* a0) { return civ3::detail::call_slot<&civ3::units::escorters_write, uint32_t>(this, a0); }
uint32_t civ3::UnitEscorters::read(void* a0) { return civ3::detail::call_slot<&civ3::units::escorters_read, uint32_t>(this, a0); }
uint32_t civ3::UnitEscorters::record_size() { return civ3::detail::call_slot<&civ3::units::escorters_record_size, uint32_t>(this); }

// colony_vtable, 0x00670318
civ3::Vtable civ3::Colony::dataio_class() const { return CIV3_VTABLE(colony_vtable); }
civ3::DataIO* civ3::Colony::delete_this(uint32_t a0) { return civ3::detail::call_slot<&civ3::map_object::scalar_deleting_destructor, civ3::DataIO*>(this, a0); }
uint32_t civ3::Colony::record_size() { return civ3::detail::call_slot<&civ3::map_object::record_size, uint32_t>(this); }

// airfield_vtable, 0x00670330
civ3::Vtable civ3::Airfield::dataio_class() const { return CIV3_VTABLE(airfield_vtable); }
civ3::DataIO* civ3::Airfield::delete_this(uint32_t a0) { return civ3::detail::call_slot<&civ3::map_object::scalar_deleting_destructor, civ3::DataIO*>(this, a0); }
uint32_t civ3::Airfield::record_size() { return civ3::detail::call_slot<&civ3::map_object::record_size, uint32_t>(this); }

// outpost_vtable, 0x00670348
civ3::Vtable civ3::Outpost::dataio_class() const { return CIV3_VTABLE(outpost_vtable); }
civ3::DataIO* civ3::Outpost::delete_this(uint32_t a0) { return civ3::detail::call_slot<&civ3::map_object::scalar_deleting_destructor, civ3::DataIO*>(this, a0); }
uint32_t civ3::Outpost::record_size() { return civ3::detail::call_slot<&civ3::map_object::record_size, uint32_t>(this); }

// radar_tower_vtable, 0x00670360
civ3::Vtable civ3::RadarTower::dataio_class() const { return CIV3_VTABLE(radar_tower_vtable); }
civ3::DataIO* civ3::RadarTower::delete_this(uint32_t a0) { return civ3::detail::call_slot<&civ3::map_object::scalar_deleting_destructor, civ3::DataIO*>(this, a0); }
uint32_t civ3::RadarTower::record_size() { return civ3::detail::call_slot<&civ3::map_object::record_size, uint32_t>(this); }

// victory_location_vtable, 0x00670300
civ3::Vtable civ3::VictoryLocation::dataio_class() const { return CIV3_VTABLE(victory_location_vtable); }
civ3::DataIO* civ3::VictoryLocation::delete_this(uint32_t a0) { return civ3::detail::call_slot<&civ3::map_object::scalar_deleting_destructor, civ3::DataIO*>(this, a0); }
uint32_t civ3::VictoryLocation::record_size() { return civ3::detail::call_slot<&civ3::map_object::record_size, uint32_t>(this); }

// tile_dataio_vtable, 0x006701b0
civ3::Vtable civ3::TileIO::dataio_class() const { return CIV3_VTABLE(tile_dataio_vtable); }
civ3::DataIO* civ3::TileIO::delete_this(uint32_t a0) { return civ3::detail::call_slot<&civ3::tile::io_delete, civ3::DataIO*>(this, a0); }
uint32_t civ3::TileIO::write(void* a0) { return civ3::detail::call_slot<&civ3::game::tile_write, uint32_t>(this, a0); }
uint32_t civ3::TileIO::read(void* a0) { return civ3::detail::call_slot<&civ3::game::tile_read, uint32_t>(this, a0); }
uint32_t civ3::TileIO::record_size() { return civ3::detail::call_slot<&civ3::game::tile_record_size, uint32_t>(this); }

// map_io_vtable, 0x0067010c
civ3::Vtable civ3::WorldRecord::dataio_class() const { return CIV3_VTABLE(map_io_vtable); }
civ3::DataIO* civ3::WorldRecord::delete_this(uint32_t a0) { return civ3::detail::call_slot<&civ3::map::io_delete, civ3::DataIO*>(this, a0); }
uint32_t civ3::WorldRecord::write(void* a0) { return civ3::detail::call_slot<&civ3::map::world_write, uint32_t>(this, a0); }
uint32_t civ3::WorldRecord::read(void* a0) { return civ3::detail::call_slot<&civ3::map::world_read, uint32_t>(this, a0); }
uint32_t civ3::WorldRecord::record_size() { return civ3::detail::call_slot<&civ3::map::world_record_size, uint32_t>(this); }

// main_screen_cnsl_vtable, 0x0066b3b0
civ3::Vtable civ3::ConsoleRecord::dataio_class() const { return CIV3_VTABLE(main_screen_cnsl_vtable); }
civ3::DataIO* civ3::ConsoleRecord::delete_this(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::main_screen_dataio_delete, civ3::DataIO*>(this, a0); }
uint32_t civ3::ConsoleRecord::record_size() { return civ3::detail::call_slot<&civ3::ui::main_screen_record_size, uint32_t>(this); }

// foreign_advisor_dataio_vtable, 0x0066c908
civ3::Vtable civ3::ForeignRecord::dataio_class() const { return CIV3_VTABLE(foreign_advisor_dataio_vtable); }
civ3::DataIO* civ3::ForeignRecord::delete_this(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::foreign_advisor_dataio_delete, civ3::DataIO*>(this, a0); }
uint32_t civ3::ForeignRecord::record_size() { return civ3::detail::call_slot<&civ3::map_object::record_size, uint32_t>(this); }
