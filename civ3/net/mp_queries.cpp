// The network object's queries and changes (civ3/include/civ3/net/mp_queries.h).

#include "civ3/ui/main_screen.h"
#include "civ3/net/state.h"
#include "civ3/globals.h"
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

Unit* current_unit() { return civ3::the_main_screen().current_unit_holder.current_unit; }

} // namespace

} // namespace civ3::net

int32_t civ3::MpObject::due_step() {
	MpObject* self = this;
	return static_cast<int32_t>(static_cast<uint32_t>(self->step) + 2);
}

uint32_t civ3::MpObject::step_time() {
	MpObject* self = this;
	return platform::timer::milliseconds() - self->step_began;
}

bool civ3::MpObject::moves_held(int32_t) {
	return false;
}

bool civ3::MpObject::holds_unit(Unit* unit) {
	return mp::animation_queued(unit->id);
}

void civ3::MpObject::forget_unit(int32_t unit) {
	mp::forget_unit(unit);
}

void civ3::MpObject::queue_build_city() {
	MpObject* self = this;
	// The animation's kind, a city's founding [guess], and the command.
	constexpr int32_t build_city_animation = 0xc;
	constexpr uint32_t build_city_command = 0x20000002;
	if (!net::may_act(self) || self->paused || self->steps_since_reset <= 3) return;
	if (mp::animation_queued(net::current_unit()->id)) return;
	if (!net::current_unit()->can_perform_command(civ3::game_state, build_city_command)) return;
	const uint32_t now = platform::timer::milliseconds();
	Unit* unit = net::current_unit();
	if (!unit) return;
	mp::queue_entry(unit->id, build_city_animation, -1, 0, 0, ~0u, ~0u, 0, now, ~0u);
}

void civ3::MpObject::queue_animation(Unit* unit, int32_t kind, int32_t player, uint8_t flag_b, int32_t apart, int32_t by, int32_t facing, uint8_t flag_c, uint32_t time, int32_t last) {
	if (!unit) return;
	mp::queue_entry(unit->id, kind, player, flag_b, static_cast<uint32_t>(apart), static_cast<uint32_t>(by), static_cast<uint32_t>(facing), flag_c, time, static_cast<uint32_t>(last));
}

int32_t civ3::MpObject::unit_busy(int32_t unit) {
	Unit* u = find_unit(&the_unit_list(), unit);
	return u && !u->network_ready ? 1 : 0;
}

int32_t civ3::MpObject::slot_of_player(int32_t player) {
	return mp_player::machine_of(player);
}

void civ3::MpObject::drop_player(int32_t record) {
	mp_player::Record* dropped = mp_player::record(static_cast<uint32_t>(record));
	net::slot_add(dropped->name.ptr(), dropped->id, 1u);
}

void civ3::net::NetQueue::remove() {
	NetQueue* q = this;
	QueueNode* current = q->cursor;
	if (!current) return;
	QueueNode* first = q->head;
	if (first == current) {
		q->head = first->next;
		crt::operator_delete(current);
		return;
	}
	QueueNode* before = first;
	while (before->next != current) before = before->next;
	before->next = current->next;
	if (q->cursor) crt::operator_delete(q->cursor);
	q->cursor = before;
}

void civ3::MpObject::forget_city(int32_t city) {
	MpObject* self = this;
	net::NetQueue* queue = &self->queue;
	queue->cursor = queue->head;
	// The walk starts past the first message: net_queue_next_of_kind before
	// each test.
	if (queue->NetQueue::current()) {
		for (;;) {
			queue->NetQueue::next_of_kind(net::MessageKind::city);
			net::MessageHead* at(queue->NetQueue::current());
			if (!at) break;
			net::MessageHead* message = at;
			if (message->kind != net::MessageKind::city || reinterpret_cast<net::CityMessage*>(at)->city != city) continue;
			// The interval as the global's (0x0046f82f), the same object.
			const int32_t interval = net::setup_timer() == -1 ? -1 : the_mp_object().interval;
			// Compared unsigned (0x0046f83d), as the original does.
			if (static_cast<uint32_t>(self->step) + static_cast<uint32_t>(interval) <= message->due_step) continue;
			queue->NetQueue::remove();
		}
	}
	net::MpAbandons* abandons = &net::the_mp_abandons();
	for (uint32_t k = 0; k < net::MpAbandons::count; ++k) {
		if (abandons->city[k] != city) continue;
		abandons->city[k] = -1;
		abandons->player[k] = -1;
		abandons->steps[k] = -1;
	}
}

