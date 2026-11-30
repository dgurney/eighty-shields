// The scenario's records' and the game's other objects' classes: each
// class's identity, its original vtable, and the methods called through
// it, each the function its vtable's slot holds.
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/flavor.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/path_finder.h"
#include "civ3/game/trade_net.h"
#include "civ3/guest/override.h"
#include "civ3/guest/vtable.h"

// civilization_base_vtable, 0x0066545c
civ3::Vtable civ3::biq::CivilizationBase::class_vtable() const { return CIV3_VTABLE(civilization_base_vtable); }
// The slot is a function folded with others that give the address at 0x74 (method_address_of_0x74).
const char* civ3::biq::CivilizationBase::get_adjective() { return adjective.ptr(); }
int32_t civ3::biq::CivilizationBase::get_free_tech(int32_t a0) { return static_cast<int32_t>(civ3::game::civilization_base_get_free_tech(static_cast<civ3::biq::Civilization*>(this), static_cast<uint32_t>(a0))); }
const char* civ3::biq::CivilizationBase::get_leader_name_text() { return static_cast<const char*>(civ3::game::civilization_base_get_leader_name(static_cast<civ3::biq::Civilization*>(this))); }
const char* civ3::biq::CivilizationBase::get_leader_title_text() { return static_cast<const char*>(civ3::game::civilization_base_get_leader_title(static_cast<civ3::biq::Civilization*>(this))); }
const char* civ3::biq::CivilizationBase::get_name() { return static_cast<const char*>(civ3::game::civilization_base_get_name(static_cast<civ3::biq::Civilization*>(this))); }
const char* civ3::biq::CivilizationBase::get_noun() { return static_cast<const char*>(civ3::game::civilization_base_get_noun(static_cast<civ3::biq::Civilization*>(this))); }
uint32_t civ3::biq::CivilizationBase::has_trait(int32_t a0) { return civ3::game::civilization_base_has_trait(static_cast<civ3::biq::Civilization*>(this), static_cast<uint32_t>(a0)); }

// civilization_vtable, 0x0066ea24
civ3::Vtable civ3::biq::Civilization::class_vtable() const { return CIV3_VTABLE(civilization_vtable); }
int32_t civ3::biq::Civilization::get_free_tech(int32_t a0) { return static_cast<int32_t>(civ3::game::civilization_get_free_tech(this, static_cast<uint32_t>(a0))); }
const char* civ3::biq::Civilization::get_leader_name_text() { return static_cast<const char*>(civ3::game::civilization_get_leader_name(this)); }
const char* civ3::biq::Civilization::get_leader_title_text() { return static_cast<const char*>(civ3::game::civilization_get_leader_title(this)); }
const char* civ3::biq::Civilization::get_name() { return static_cast<const char*>(civ3::game::civilization_get_name(this)); }
const char* civ3::biq::Civilization::get_noun() { return static_cast<const char*>(civ3::game::civilization_get_noun(this)); }
uint32_t civ3::biq::Civilization::has_trait(int32_t a0) { return civ3::game::civilization_has_trait(this, static_cast<uint32_t>(a0)); }
int32_t civ3::biq::Civilization::effective_aggression() { return static_cast<int32_t>(civ3::game::civilization_effective_aggression(this)); }

// government_vtable, 0x00665454
civ3::Vtable civ3::biq::Government::class_vtable() const { return CIV3_VTABLE(government_vtable); }
void* civ3::biq::Government::delete_records(uint32_t a0) { return civ3::game::biq_government_delete(this, a0); }

// rules_vtable, 0x0066a650
civ3::Vtable civ3::biq::Rules::class_vtable() const { return CIV3_VTABLE(rules_vtable); }

// flavors_vtable, 0x0066c900
civ3::Vtable civ3::biq::Flavors::class_vtable() const { return CIV3_VTABLE(flavors_vtable); }
civ3::biq::Flavors* civ3::biq::Flavors::delete_with(uint32_t a0) { return civ3::biq::flavors::scalar_deleting_destructor(this, a0); }

// path_finder_vtable, 0x0066c8f8
civ3::Vtable civ3::PathFinder::class_vtable() const { return CIV3_VTABLE(path_finder_vtable); }

// trade_net_vtable, 0x0066e280
civ3::Vtable civ3::TradeNet::class_vtable() const { return CIV3_VTABLE(trade_net_vtable); }
