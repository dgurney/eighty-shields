#pragma once

#include "civ3/game/game.h"
#include "civ3/guest/native.h"

namespace civ3::game {

uint32_t plague_record_size(rc::Cpu& c, civ3::Plague p);
void plague_destruct(rc::Cpu& c, civ3::Plague p);

uint32_t plague_read(rc::Cpu& c, Plague p, gaddr<void> bytes);
uint32_t plague_write(rc::Cpu& c, Plague p, gaddr<void> bytes);
Plague plague_delete(rc::Cpu& c, Plague p, uint32_t flags);

} // namespace civ3::game

CIV3_NATIVE(thiscall, civ3::game::plague_record_size, plague_record_size);
CIV3_NATIVE(thiscall, civ3::game::plague_destruct, plague_destruct);
CIV3_NATIVE(thiscall, civ3::game::plague_read, plague_read);
CIV3_NATIVE(thiscall, civ3::game::plague_write, plague_write);
CIV3_NATIVE(thiscall, civ3::game::plague_delete, plague_delete);
