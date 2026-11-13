// The network game's object (the global mp_object, C3X's p_mp_object), as
// far as the senders of its messages read it.
#pragma once

#include "civ3/view.h"

namespace civ3 {

struct MpObjectLayout {
	static constexpr bool partial = true;

	uint8_t pad0[0x2060];
	// The state of its connection, of which the senders test only whether
	// it is above `up_from`: most kinds of messages go out only then.
	int32_t connection_state;          // 0x2060
};
static_assert(offsetof(MpObjectLayout, connection_state) == 0x2060);

struct MpObject : View<MpObject, MpObjectLayout> {
	using View::View;
	CIV3_FIELDS(connection_state)

	static constexpr int32_t up_from = 2;
	// A byte that the game popups' poll tests: set, it polls the network's
	// messages; clear, the network's setup screens. 0 from the static
	// object, set by the network layer's set-up (0x004952c0) and never
	// cleared [guess: the layer is up].
	static constexpr uint32_t session_flag_at = 0x38;
	bool up() const { return connection_state() > up_from; }
};

inline MpObject the_mp_object(const rc::Cpu& c) { return {c.mem, globals::mp_object}; }

} // namespace civ3
