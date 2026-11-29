// The network object's queries and changes (civ3/include/civ3/net/mp_queries.h).

#include "civ3/ui/main_screen.h"
#include "civ3/net/state.h"
#include "civ3/guest/frame.h"
#include "civ3/net/mp_queries.h"
#include "civ3/net/layer.h"

#include "civ3/crt/runtime.h"
#include "civ3/game/animation_queue.h"
#include "civ3/net/message.h"
#include "civ3/net/messages.h"
#include "civ3/net/mp_player.h"
#include "civ3/net/received.h"
#include "civ3/net/senders.h"
#include "platform/timer.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

namespace civ3::net {

namespace {

Unit current_unit() { return {civ3::the_main_screen().current_unit().get()}; }

} // namespace

int32_t due_step(MpObject self) { return static_cast<int32_t>(static_cast<uint32_t>(self.step()) + 2); }

uint32_t step_time(MpObject self) { return platform::timer::milliseconds() - self.step_began(); }

bool moves_held(MpObject, int32_t) { return false; }

bool holds_unit(MpObject, Unit unit) { return mp::animation_queued(unit.id()); }

void forget_unit(MpObject, int32_t unit) { mp::forget_unit(unit); }

void queue_build_city(MpObject self) {
	// The animation's kind, a city's founding [guess], and the command.
	constexpr int32_t build_city_animation = 0xc;
	constexpr uint32_t build_city_command = 0x20000002;
	if (!may_act(self) || self.paused() || self.steps_since_reset() <= 3) return;
	if (mp::animation_queued(current_unit().id())) return;
	if (!units::can_perform_command(current_unit(), build_city_command)) return;
	const uint32_t now = platform::timer::milliseconds();
	const Unit unit = current_unit();
	if (!unit) return;
	mp::queue_entry(unit.id(), build_city_animation, -1, 0, 0, ~0u, ~0u, 0, now, ~0u);
}

void queue_animation(MpObject, Unit unit, int32_t kind, int32_t player, uint8_t flag_b, int32_t apart, int32_t by, int32_t facing, uint8_t flag_c, uint32_t time, int32_t last) {
	if (!unit) return;
	mp::queue_entry(unit.id(), kind, player, flag_b, static_cast<uint32_t>(apart), static_cast<uint32_t>(by), static_cast<uint32_t>(facing), flag_c, time, static_cast<uint32_t>(last));
}

int32_t unit_busy(MpObject, int32_t unit) {
	const Unit u = find_unit(the_unit_list(), unit);
	return u && !u.network_ready() ? 1 : 0;
}

int32_t slot_of_player(MpObject, int32_t player) { return mp_player::machine_of(player); }

void drop_player(MpObject, int32_t record) {
	const mp_player::Record dropped = mp_player::record(static_cast<uint32_t>(record));
	slot_add(dropped.name().ptr(), dropped.id().get(), 1u);
}

void queue_remove(NetQueue q) {
	const QueueNode current = *q.cursor();
	if (!current) return;
	const QueueNode first = *q.head();
	if (first == current) {
		q.head().set(first.next().get());
		crt::operator_delete(current.ptr());
		return;
	}
	QueueNode before = first;
	while (before.next().get() != current) before = *before.next();
	before.next().set(current.next().get());
	if (q.cursor().get()) crt::operator_delete(q.cursor().get());
	q.cursor().set(before);
}

void forget_city(MpObject self, int32_t city) {
	const NetQueue queue = self.queue();
	queue.cursor().set(queue.head().get());
	// The walk starts past the first message: net_queue_next_of_kind before
	// each test.
	if (queue_current(queue)) {
		for (;;) {
			queue_next_of_kind(queue, MessageKind::city);
			const MessageHead at(queue_current(queue));
			if (!at) break;
			const MessageHead message = at;
			if (message.kind() != MessageKind::city || at.as<CityMessage>().city() != city) continue;
			// The interval as the global's (0x0046f82f), the same object.
			const int32_t interval = setup_timer() == -1 ? -1 : the_mp_object().interval().get();
			// Compared unsigned (0x0046f83d), as the original does.
			if (static_cast<uint32_t>(self.step()) + static_cast<uint32_t>(interval) <= message.due_step()) continue;
			queue_remove(queue);
		}
	}
	const MpAbandons abandons = the_mp_abandons();
	for (uint32_t k = 0; k < MpAbandons::count; ++k) {
		if (abandons.city()[k] != city) continue;
		abandons.city()[k] = -1;
		abandons.player()[k] = -1;
		abandons.steps()[k] = -1;
	}
}

} // namespace civ3::net

