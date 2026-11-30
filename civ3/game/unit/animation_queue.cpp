// The network game's animation and move queues.

#include "civ3/game/animation_queue.h"
#include "civ3/net/state.h"
#include "civ3/guest/override.h"

namespace civ3::mp {

namespace {

// At capacity the destination can spill into the next array. Keep the
// original's field order so that any overlapping reads see its writes.
template <class FieldArray>
void move_up(FieldArray& field, uint32_t i) {
	field[static_cast<int32_t>(i)] = field[static_cast<int32_t>(i - 1)];
}

void shift_entry(Queues* q, uint32_t i) {
	move_up(q->unit, i);
	move_up(q->kind, i);
	move_up(q->player, i);
	move_up(q->played, i);
	move_up(q->flag_b, i);
	move_up(q->by, i);
	move_up(q->facing, i);
	move_up(q->byte_38268, i);
	move_up(q->time, i);
	move_up(q->other, i);
}

void shift_move(Queues* q, uint32_t i) {
	move_up(q->move_unit, i);
	move_up(q->move_x, i);
	move_up(q->move_y, i);
	move_up(q->move_step, i);
	move_up(q->move_follow, i);
	move_up(q->move_fast, i);
	move_up(q->move_done, i);
	move_up(q->move_time, i);
}

} // namespace

void queue_entry(int32_t unit, int32_t kind, int32_t player, uint8_t flag_b_value, uint32_t apart, uint32_t by, uint32_t facing, uint8_t flag_c, uint32_t now, uint32_t last) {
	Queues* q = &civ3::the_mp_object().animation_queues;
	uint32_t count = 0;
	for (uint32_t i = 0; i < queue_entries; ++i)
		if (q->time[i]) count = i + 1;
	uint32_t i = 0;
	while (i < count && (q->started[static_cast<int32_t>(i)] || now >= q->time[static_cast<int32_t>(i)])) ++i;
	for (uint32_t j = count; j > i; --j) shift_entry(q, j);
	q->unit[static_cast<int32_t>(i)] = unit;
	q->kind[static_cast<int32_t>(i)] = kind;
	q->player[static_cast<int32_t>(i)] = player;
	q->played[static_cast<int32_t>(i)] = 0;
	q->flag_b[static_cast<int32_t>(i)] = flag_b_value;
	q->action[static_cast<int32_t>(i)] = static_cast<int32_t>(apart);
	q->by[static_cast<int32_t>(i)] = static_cast<int32_t>(by);
	q->facing[static_cast<int32_t>(i)] = static_cast<int32_t>(facing);
	q->byte_38268[static_cast<int32_t>(i)] = flag_c;
	q->time[static_cast<int32_t>(i)] = now;
	q->other[static_cast<int32_t>(i)] = static_cast<int32_t>(last);
}

void queue_animation(int32_t unit, int32_t kind, int32_t player, uint32_t now, uint32_t apart, uint32_t by, uint32_t facing, uint8_t flag_b_value) {
	queue_entry(unit, kind, player, flag_b_value, apart, by, facing, 0, now, ~0u);
}

// The original looks for the next free entry from the one after, as far as
// it takes, past the array's end into the next.
void queue_move(int32_t unit, int32_t x, int32_t y, int32_t step, uint8_t direction, uint32_t now) {
	Queues* q = &civ3::the_mp_object().animation_queues;
	uint32_t count = 0;
	for (uint32_t i = 0; i < queue_entries; ++i)
		if (q->move_time[i]) count = i + 1;
	uint32_t i = 0;
	for (; i < count; ++i) {
		const uint32_t t = q->move_time[static_cast<int32_t>(i)];
		if (t && now < t) {
			uint32_t empty = i + 1;
			while (q->move_time[static_cast<int32_t>(empty)]) ++empty;
			for (uint32_t j = empty; j > i; --j) shift_move(q, j);
			break;
		}
	}
	q->move_unit[static_cast<int32_t>(i)] = unit;
	q->move_x[static_cast<int32_t>(i)] = x;
	q->move_y[static_cast<int32_t>(i)] = y;
	q->move_step[static_cast<int32_t>(i)] = step;
	q->move_follow[static_cast<int32_t>(i)] = direction;
	q->move_fast[static_cast<int32_t>(i)] = 0;
	q->move_done[static_cast<int32_t>(i)] = 0;
	q->move_time[static_cast<int32_t>(i)] = now;
	q->moves_changed = 1;
}

bool move_queued(int32_t unit) {
	Queues* q = &civ3::the_mp_object().animation_queues;
	for (uint32_t i = 0; i < queue_entries; ++i)
		if (q->move_unit[i] == unit) return true;
	return false;
}

void reset_queues() {
	Queues* q = &civ3::the_mp_object().animation_queues;
	q->moves_changed = 0;
	for (uint32_t i = 0; i < queue_entries; ++i) {
		q->unit[i] = -1;
		q->kind[i] = 0;
		q->player[i] = -1;
		q->action[i] = -1;
		q->by[i] = -1;
		q->facing[i] = -1;
		q->time[i] = 0;
		q->move_unit[i] = -1;
		q->move_x[i] = -1;
		q->move_y[i] = -1;
		q->move_step[i] = 0;
		q->move_time[i] = 0;
		q->started[i] = 0;
		q->move_started[i] = 0;
		q->played[i] = 0;
		q->flag_b[i] = 0;
		q->byte_38268[i] = 0;
		q->move_follow[i] = 0;
		q->move_fast[i] = 0;
		q->move_done[i] = 0;
	}
}

void forget_unit(int32_t unit) {
	Queues* q = &civ3::the_mp_object().animation_queues;
	for (uint32_t i = 0; i < queue_entries; ++i) {
		if (q->unit[i] == unit) {
			q->unit[i] = -1;
			q->kind[i] = 0;
			q->player[i] = -1;
			q->action[i] = -1;
			q->by[i] = -1;
			q->facing[i] = -1;
			q->time[i] = 0;
			q->played[i] = 0;
			q->flag_b[i] = 0;
		}
		if (q->move_unit[i] == unit) {
			q->move_unit[i] = -1;
			q->move_x[i] = -1;
			q->move_y[i] = -1;
			q->move_step[i] = 0;
			q->move_time[i] = 0;
			q->move_follow[i] = 0;
			q->move_fast[i] = 0;
			q->move_done[i] = 0;
		}
	}
}

bool animation_queued(int32_t unit) {
	Queues* q = &civ3::the_mp_object().animation_queues;
	for (uint32_t i = 0; i < queue_entries; ++i)
		if (q->unit[i] == unit) return true;
	return false;
}

} // namespace civ3::mp
