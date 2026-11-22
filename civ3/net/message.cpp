// A network message's head (civ3/include/civ3/net/message.h).

#include "civ3/net/message.h"

#include "civ3/net/mp_object.h"

#include "platform/timer.h"

namespace civ3::net {

MessageHead message_make(rc::Cpu& c, MessageHead message, MessageKind kind, uint32_t size, uint32_t flags,
                         int32_t to) {
	// The layer's part (0x0049aff0): the size, 0 taken for 0x28 there and
	// then for the head alone here (0x0047b443); the dwords that
	// mp_message_send and the layer's send fill are left.
	message.size() = size ? size : head_size;
	message.kind() = kind;
	message.send_flags() = flags;
	message.to() = to;
	message.from() = 0;
	message.to_id() = 0;
	message.unknown_20() = 0;
	message.label() = 0;
	// The network object's (0x0046f640, 0x0046f650, on mp_object).
	const MpObject mp = the_mp_object(c);
	message.due_step() = static_cast<uint32_t>(mp.step().get()) + 2;
	message.time() = platform::timer::milliseconds(c) - mp.step_began();
	return message;
}

} // namespace civ3::net

CIV3_ADAPTER(mp_message_make, civ3::net::message_make);
