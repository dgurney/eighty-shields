// The network game's queues of animations and of moves
// (civ3/include/civ3/game/animation_queue.h).

#include "civ3/game/animation_queue.h"

#include "civ3/guest/override.h"

#include <iterator>

namespace civ3::mp {

namespace {

constexpr uint32_t entries = 0x2000;
// The arrays' offsets in the network object: whether an entry has started,
// then the moved ones: the unit's id, the kind, the player, three bytes and
// three dwords of what the animation does [guess], the time and a last
// dword; and one that does not move.
constexpr uint32_t started = 0x2268, times = 0x3a268, unmoved = 0x20268, flag_b = 0x1e268;
struct Array {
	uint32_t offset, size;
};
constexpr Array moved[] = {{0x4268, 4},  {0xc268, 4},  {0x14268, 4}, {0x1c268, 1}, {flag_b, 1},
                           {0x28268, 4}, {0x30268, 4}, {0x38268, 1}, {times, 4},   {0x7226c, 4}};

// The queue of moves: the unit's id, where it moves from, the step, three
// bytes (the direction it faces, two others the original clears) and the
// time, which all move; and a byte, apart, that the queue changed [guess].
constexpr uint32_t move_times = 0x6a268, move_changed = 0x72268;
constexpr Array moves[] = {{0x44268, 4}, {0x4c268, 4}, {0x54268, 4}, {0x5c268, 4},
                           {0x64268, 1}, {0x66268, 1}, {0x68268, 1}, {move_times, 4}};

uint32_t at(uint32_t array, uint32_t i, uint32_t size) { return civ3::globals::mp_object + array + size * i; }

void move_up(rc::Cpu& c, const Array a, uint32_t j) {
	if (a.size == 4)
		rc::wr32(c.mem, at(a.offset, j, 4), rc::rd32(c.mem, at(a.offset, j - 1, 4)));
	else
		rc::wr8(c.mem, at(a.offset, j, 1), rc::rd8(c.mem, at(a.offset, j - 1, 1)));
}
void put(rc::Cpu& c, const Array a, uint32_t i, uint32_t v) {
	if (a.size == 4)
		rc::wr32(c.mem, at(a.offset, i, 4), v);
	else
		rc::wr8(c.mem, at(a.offset, i, 1), static_cast<uint8_t>(v));
}

} // namespace

void queue_entry(rc::Cpu& c, int32_t unit, int32_t kind, int32_t player, uint8_t flag_b_value, uint32_t apart, uint32_t by,
                 uint32_t facing, uint8_t flag_c, uint32_t now, uint32_t last) {
	uint32_t count = 0;
	for (uint32_t i = 0; i < entries; ++i)
		if (rc::rd32(c.mem, at(times, i, 4))) count = i + 1;
	uint32_t i = 0;
	while (i < count && (rc::rd8(c.mem, at(started, i, 1)) || now >= rc::rd32(c.mem, at(times, i, 4)))) ++i;
	if (i < count) {
		for (uint32_t j = count; j > i; --j)
			for (const Array a : moved) move_up(c, a, j);
	}
	const uint32_t values[] = {static_cast<uint32_t>(unit), static_cast<uint32_t>(kind), static_cast<uint32_t>(player),
	                           0, flag_b_value, by, facing, flag_c, now, last};
	for (size_t k = 0; k < std::size(moved); ++k) {
		put(c, moved[k], i, values[k]);
		if (moved[k].offset == flag_b) rc::wr32(c.mem, at(unmoved, i, 4), apart);
	}
}

void queue_animation(rc::Cpu& c, int32_t unit, int32_t kind, int32_t player, uint32_t now, uint32_t apart, uint32_t by,
                     uint32_t facing, uint8_t flag_b_value) {
	queue_entry(c, unit, kind, player, flag_b_value, apart, by, facing, 0, now, ~0u);
}

// The original looks for the next free entry from the one after, as far as
// it takes, past the array's end into the next.
void queue_move(rc::Cpu& c, int32_t unit, int32_t x, int32_t y, int32_t step, uint8_t direction, uint32_t now) {
	uint32_t count = 0;
	for (uint32_t i = 0; i < entries; ++i)
		if (rc::rd32(c.mem, at(move_times, i, 4))) count = i + 1;
	const uint32_t values[] = {static_cast<uint32_t>(unit), static_cast<uint32_t>(x), static_cast<uint32_t>(y),
	                           static_cast<uint32_t>(step), direction, 0, 0, now};
	uint32_t i = 0;
	for (; i < count; ++i) {
		const uint32_t t = rc::rd32(c.mem, at(move_times, i, 4));
		if (t && now < t) {
			uint32_t empty = i + 1;
			while (rc::rd32(c.mem, at(move_times, empty, 4))) ++empty;
			for (uint32_t j = empty; j > i; --j)
				for (const Array a : moves) move_up(c, a, j);
			break;
		}
	}
	for (size_t k = 0; k < std::size(moves); ++k) put(c, moves[k], i, values[k]);
	rc::wr8(c.mem, civ3::globals::mp_object + move_changed, 1);
}

bool move_queued(const rc::Cpu& c, int32_t unit) {
	for (uint32_t i = 0; i < entries; ++i)
		if (rc::rd32(c.mem, at(moves[0].offset, i, 4)) == static_cast<uint32_t>(unit)) return true;
	return false;
}

void reset_queues(rc::Cpu& c) {
	rc::wr8(c.mem, civ3::globals::mp_object + move_changed, 0);
	// The other byte array, at 0x42268, which nothing here reads.
	constexpr uint32_t bytes_42268 = 0x42268;
	const uint32_t none = ~0u;
	const uint32_t words[][2] = {{0x4268, none},   {0xc268, 0},       {0x14268, none},   {unmoved, none},
	                             {0x28268, none},  {0x30268, none},   {times, 0},        {0x44268, none},
	                             {0x4c268, none},  {0x54268, none},   {0x5c268, 0},      {move_times, 0}};
	const uint32_t bytes[] = {started, bytes_42268, 0x1c268, flag_b, 0x38268, 0x64268, 0x66268, 0x68268};
	for (uint32_t i = 0; i < entries; ++i) {
		for (const auto& [offset, v] : words) rc::wr32(c.mem, at(offset, i, 4), v);
		for (const uint32_t offset : bytes) rc::wr8(c.mem, at(offset, i, 1), 0);
	}
}

void forget_unit(rc::Cpu& c, int32_t unit) {
	const uint32_t id = static_cast<uint32_t>(unit);
	for (uint32_t i = 0; i < entries; ++i) {
		if (rc::rd32(c.mem, at(moved[0].offset, i, 4)) == id) {
			// The animation's entry emptied but for its started byte, its
			// byte at 0x38268 and its last dword.
			const uint32_t cleared[][2] = {{0x4268, ~0u},   {0xc268, 0},     {0x14268, ~0u},  {unmoved, ~0u},
			                               {0x28268, ~0u}, {0x30268, ~0u}, {times, 0}};
			for (const auto& [offset, v] : cleared) rc::wr32(c.mem, at(offset, i, 4), v);
			rc::wr8(c.mem, at(0x1c268, i, 1), 0);
			rc::wr8(c.mem, at(flag_b, i, 1), 0);
		}
		if (rc::rd32(c.mem, at(moves[0].offset, i, 4)) == id) {
			const uint32_t cleared[][2] = {{0x44268, ~0u}, {0x4c268, ~0u}, {0x54268, ~0u}, {0x5c268, 0}, {move_times, 0}};
			for (const auto& [offset, v] : cleared) rc::wr32(c.mem, at(offset, i, 4), v);
			for (const uint32_t offset : {0x64268u, 0x66268u, 0x68268u}) rc::wr8(c.mem, at(offset, i, 1), 0);
		}
	}
}

bool animation_queued(const rc::Cpu& c, int32_t unit) {
	for (uint32_t i = 0; i < entries; ++i)
		if (rc::rd32(c.mem, at(moved[0].offset, i, 4)) == static_cast<uint32_t>(unit)) return true;
	return false;
}

} // namespace civ3::mp
