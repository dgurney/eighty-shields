// The network object's queries and changes that game rules and the
// interface call behind is_multiplayer, apart from the messages' senders
// (net/senders.h): its queues of animations and of moves, the messages it
// holds, the step's numbers, and the players' records.
#pragma once

#include "civ3/game/unit.h"
#include "civ3/guest/native.h"
#include "civ3/net/mp_object.h"
#include "civ3/net/net_queue.h"
#include "civ3/guest/view.h"

