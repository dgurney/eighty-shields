#pragma once

#include "civ3/engine/dataio.h"
#include "civ3/guest/native.h"

namespace civ3::map {

// WRLD record serialization; io is the map's world_record DataIO.
uint32_t world_write(DataIO* io, gaddr<void> bytes);
uint32_t world_read(DataIO* io, gaddr<void> bytes);
uint32_t world_record_size(DataIO* io);

} // namespace civ3::map
