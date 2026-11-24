// The network object's queries and changes (civ3/include/civ3/net/mp_queries.h).

#include "civ3/ui/main_screen.h"
#include "civ3/guest/bytes.h"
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


namespace civ3::net {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

Unit current_unit(const rc::Cpu& c) { return {c, civ3::the_main_screen(c).current_unit().get()}; }


} // namespace

int32_t due_step(rc::Cpu&, MpObject self) { return static_cast<int32_t>(u32(self.step()) + 2); }

uint32_t step_time(rc::Cpu& c, MpObject self) { return platform::timer::milliseconds(c) - self.step_began(); }

bool moves_held(rc::Cpu&, MpObject, int32_t) { return false; }

bool holds_unit(rc::Cpu& c, MpObject, Unit unit) { return mp::animation_queued(c, unit.id()); }

void forget_unit(rc::Cpu& c, MpObject, int32_t unit) { mp::forget_unit(c, unit); }

void queue_build_city(rc::Cpu& c, MpObject self) {
	// The animation's kind, a city's founding [guess], and the command.
	constexpr int32_t build_city_animation = 0xc;
	constexpr uint32_t build_city_command = 0x20000002;
	if (!may_act(c, self) || self.paused() || self.steps_since_reset() <= 3) return;
	if (mp::animation_queued(c, current_unit(c).id())) return;
	if (!direct<units::can_perform_command>(c, current_unit(c), build_city_command)) return;
	const uint32_t now = platform::timer::milliseconds(c);
	const Unit unit = current_unit(c);
	if (!unit) return;
	mp::queue_entry(c, unit.id(), build_city_animation, -1, 0, 0, ~0u, ~0u, 0, now, ~0u);
}

void queue_animation(rc::Cpu& c, MpObject, Unit unit, int32_t kind, int32_t player, uint8_t flag_b, int32_t apart,
                     int32_t by, int32_t facing, uint8_t flag_c, uint32_t time, int32_t last) {
	if (!unit) return;
	mp::queue_entry(c, unit.id(), kind, player, flag_b, u32(apart), u32(by), u32(facing), flag_c, time, u32(last));
}

int32_t unit_busy(rc::Cpu& c, MpObject, int32_t unit) {
	const Unit u = find_unit(the_unit_list(c), unit);
	return u && !u.network_ready() ? 1 : 0;
}

int32_t slot_of_player(rc::Cpu& c, MpObject, int32_t player) { return mp_player::machine_of(c, player); }

void drop_player(rc::Cpu& c, MpObject, int32_t record) {
	const mp_player::Record dropped = mp_player::record(c, u32(record));
	direct<slot_add>(c, dropped.name().addr, dropped.id().get(), 1u);
}

void queue_remove(rc::Cpu& c, NetQueue q) {
	const uint32_t current = q.cursor().get();
	if (!current) return;
	const uint32_t first = q.head().get();
	if (first == current) {
		q.head().set(QueueNode(c, first).next().get());
		direct<crt::operator_delete>(c, gaddr<void>(current));
		return;
	}
	uint32_t before = first;
	while (QueueNode(c, before).next().get() != current) before = QueueNode(c, before).next().get();
	QueueNode(c, before).next().set(QueueNode(c, current).next().get());
	if (q.cursor().get()) direct<crt::operator_delete>(c, gaddr<void>(q.cursor().get()));
	q.cursor().set(before);
}

void forget_city(rc::Cpu& c, MpObject self, int32_t city) {
	const NetQueue queue = self.queue();
	queue.cursor().set(queue.head().get());
	// The walk starts past the first message: net_queue_next_of_kind before
	// each test.
	if (direct<queue_current>(c, queue)) {
		for (;;) {
			direct<queue_next_of_kind>(c, queue, MessageKind::city);
			const uint32_t at = direct<queue_current>(c, queue);
			if (!at) break;
			const MessageHead message(c, at);
			if (message.kind() != MessageKind::city || CityMessage(c, at).city() != city) continue;
			// The interval as the global's (0x0046f82f), the same object.
			const int32_t interval = setup_timer(c) == -1 ? -1 : the_mp_object(c).interval().get();
			// Compared unsigned (0x0046f83d), as the original does.
			if (u32(self.step()) + u32(interval) <= message.due_step()) continue;
			direct<queue_remove>(c, queue);
		}
	}
	const MpAbandons abandons = the_mp_abandons(c);
	for (uint32_t k = 0; k < MpAbandons::count; ++k) {
		if (abandons.city()[k] != city) continue;
		abandons.city()[k] = -1;
		abandons.player()[k] = -1;
		abandons.steps()[k] = -1;
	}
}

} // namespace civ3::net

CIV3_ADAPTER(mp_due_step, civ3::net::due_step);
CIV3_ADAPTER(mp_step_time, civ3::net::step_time);
CIV3_ADAPTER(mp_moves_held, civ3::net::moves_held);
CIV3_ADAPTER(mp_holds_unit, civ3::net::holds_unit);
CIV3_ADAPTER(mp_forget_unit, civ3::net::forget_unit);
CIV3_ADAPTER(mp_queue_animation, civ3::net::queue_animation);
CIV3_ADAPTER(mp_queue_build_city, civ3::net::queue_build_city);
CIV3_ADAPTER(mp_unit_busy, civ3::net::unit_busy);
CIV3_ADAPTER(mp_slot_of_player, civ3::net::slot_of_player);
CIV3_ADAPTER(mp_drop_player, civ3::net::drop_player);
CIV3_ADAPTER(net_queue_remove, civ3::net::queue_remove);
CIV3_ADAPTER(mp_forget_city, civ3::net::forget_city);
