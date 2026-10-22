// The game's lookup of an object in a list by id (civ3/include/civ3/game/id_list.h),
// the same code in both releases.

#include "civ3/game/id_list.h"
#include "civ3/override.h"

namespace civ3::id_list {

uint32_t object(rc::Cpu&, IdList list, int32_t id) { return list.object(id); }

} // namespace civ3::id_list

CIV3_ADAPTER(id_list_object, civ3::id_list::object);
