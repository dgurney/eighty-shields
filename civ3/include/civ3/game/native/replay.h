#pragma once

#include "civ3/game/replay.h"
#include "civ3/guest/native.h"

namespace civ3::game {

PtrListIterator ptr_list_begin(PtrList list, PtrListIterator out);
PtrListIterator ptr_list_erase(PtrList list, PtrListIterator out, ListNode node);
PtrListIterator ptr_list_next(PtrListIterator iterator, PtrListIterator out, int32_t unused);
PtrListIterator ptr_list_insert(PtrList list, PtrListIterator out, ListNode where, gaddr<const uint32_t> value);

Replay replay_delete(Replay self, uint32_t flags);

ReplayTurn replay_turn_delete(ReplayTurn self, uint32_t flags);

ReplayEntry replay_entry_delete(ReplayEntry self, uint32_t flags);

} // namespace civ3::game

