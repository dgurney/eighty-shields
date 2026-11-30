// The diplomacy screen (civ3/include/civ3/ui/diplomacy_form.h) as a
// window: the methods of its vtable that open and leave it, poll it and
// take its keys, and what only they call.
#pragma once

#include "civ3/ui/diplomacy_form.h"

namespace civ3 {
namespace ui {

// The deleting destructors of the form (0x00504670, slot 0x0) and of its
// surface's part (0x0051c990, the form's 0x274).

// The deleting destructors of the screen's own copy of the TripleList's
// class, the player's choices: a node's (0x0051c8d0), and the list's
// (0x0051c8f0), which deletes its nodes.
TripleNode* message_node_delete(TripleNode* self, uint32_t flags);
TripleList* message_list_delete(TripleList* self, uint32_t flags);

// A choice appended to the list (0x0051c860): a node of the message, its
// argument and its lines, of the screen's node class. A failed allocation
// leaves no node, whose links the original writes even so.
void message_list_append(TripleList* self, int32_t message, int32_t arg, int32_t lines);

uint32_t diplomacy_form_idle();

} // namespace ui

namespace net {

// The voice chat's transmission aimed at the session's player `id`
// (0x0049bd20): DVERR_NOTINITIALIZED, as voice is never up
// (civ3/include/civ3/net/layer.h).
uint32_t voice_transmit_to(uint32_t id);

} // namespace net
} // namespace civ3

