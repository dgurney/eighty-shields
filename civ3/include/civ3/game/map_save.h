// The map's WRLD record of a save (civ3/game/map_save.cpp).
#pragma once

#include "civ3/engine/dataio.h"
#include "civ3/guest/native.h"

namespace civ3::map {

// The record written at `bytes`, its parts each through the DataIO (the
// landmasses' count, the WMAP fields, the map's own from 0x04, its tiles'
// and its landmasses' records, and its resources' counts): the bytes
// written, or 0 where a part failed. `io` is the map's world_record.
uint32_t world_write(DataIO io, gaddr<void> bytes);
// The record read from `bytes`, as written (the map's own fields from a
// save of major 13 on); where the map's preparation for a generation says
// so, the parts after the fields are not. The bytes read, or 0 where a part
// failed.
uint32_t world_read(DataIO io, gaddr<void> bytes);
// The bytes the record's write would write.
uint32_t world_record_size(DataIO io);

} // namespace civ3::map

