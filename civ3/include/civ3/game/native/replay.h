#pragma once

#include "civ3/game/replay.h"
#include "civ3/guest/native.h"

namespace civ3::game {

PtrListIterator ptr_list_begin(rc::Cpu& c, PtrList list, PtrListIterator out);
PtrListIterator ptr_list_erase(rc::Cpu& c, PtrList list, PtrListIterator out, ListNode node);
PtrListIterator ptr_list_next(rc::Cpu& c, PtrListIterator iterator, PtrListIterator out, int32_t unused);
PtrListIterator ptr_list_insert(rc::Cpu& c, PtrList list, PtrListIterator out, ListNode where,
	gaddr<const uint32_t> value);

Replay replay_delete(rc::Cpu& c, Replay self, uint32_t flags);

ReplayTurn replay_turn_delete(rc::Cpu& c, ReplayTurn self, uint32_t flags);

ReplayEntry replay_entry_delete(rc::Cpu& c, ReplayEntry self, uint32_t flags);

} // namespace civ3::game

CIV3_NATIVE(thiscall, civ3::game::ptr_list_erase, ptr_list_erase);
CIV3_NATIVE(thiscall, civ3::game::replay_delete, replay_delete);
CIV3_NATIVE(thiscall, civ3::game::replay_turn_delete, replay_turn_delete);
CIV3_NATIVE(thiscall, civ3::game::replay_entry_delete, replay_entry_delete);
CIV3_NATIVE(thiscall, civ3::game::ptr_list_begin, ptr_list_begin);
CIV3_NATIVE(thiscall, civ3::game::ptr_list_next, ptr_list_next);
CIV3_NATIVE(thiscall, civ3::game::ptr_list_insert, ptr_list_insert);
