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

// civilization_vtable, 0x0066ea24
civ3::Vtable civ3::biq::Civilization::class_vtable() const { return CIV3_VTABLE(civilization_vtable); }

// government_vtable, 0x00665454
civ3::Vtable civ3::biq::Government::class_vtable() const { return CIV3_VTABLE(government_vtable); }

// rules_vtable, 0x0066a650
civ3::Vtable civ3::biq::Rules::class_vtable() const { return CIV3_VTABLE(rules_vtable); }

// flavors_vtable, 0x0066c900
civ3::Vtable civ3::biq::Flavors::class_vtable() const { return CIV3_VTABLE(flavors_vtable); }

// path_finder_vtable, 0x0066c8f8
civ3::Vtable civ3::PathFinder::class_vtable() const { return CIV3_VTABLE(path_finder_vtable); }

// trade_net_vtable, 0x0066e280
civ3::Vtable civ3::TradeNet::class_vtable() const { return CIV3_VTABLE(trade_net_vtable); }
