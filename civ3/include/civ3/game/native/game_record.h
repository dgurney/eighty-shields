#pragma once

#include "civ3/game/game.h"
#include "civ3/guest/native.h"

namespace civ3::game {

uint32_t plague_record_size(civ3::Plague p);
void plague_destruct(civ3::Plague p);

uint32_t plague_read(Plague p, gaddr<void> bytes);
uint32_t plague_write(Plague p, gaddr<void> bytes);
Plague plague_delete(Plague p, uint32_t flags);

} // namespace civ3::game

