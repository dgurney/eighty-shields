// The network object's life (civ3/include/civ3/net/mp_object_life.h).

#include "civ3/net/mp_object_life.h"

#include "civ3/crt/runtime.h"
#include "civ3/game/animation_queue.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/net/meetings.h"
#include "civ3/net/net_queue.h"
#include "civ3/net/poll.h"
#include "civ3/net/received.h"
#include "civ3/net/senders.h"

CIV3_HAND_WRITTEN(dataio_construct);
CIV3_HAND_WRITTEN(dataio_destruct);
CIV3_HAND_WRITTEN(dataio_read);
CIV3_HAND_WRITTEN(atexit);
CIV3_RECOMPILED(net_queue_construct);
CIV3_RECOMPILED(net_queue_destruct);

namespace civ3::net {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// The deal an AI offers this machine's person, at the network object's
// MpObject::pending_deal_at (globals::mp_pending_deal).
MpPendingDeal pending_deal(MpObject self) { return {self.mem, self.addr + MpObject::pending_deal_at}; }

// A list's nodes deleted by their vtable's slot 0 (the scalar deleting
// destructor, with 1), each one's next read first, and the list emptied,
// as the destructor and the reset inline it.
void empty_list(rc::Cpu& c, TripleList list) {
	for (uint32_t node = list.head().get(); node;) {
		const uint32_t next = TripleNode(c, node).next().get();
		call_virtual(c, node, 0, {1});
		node = next;
	}
	list.head() = nullptr;
	list.tail() = nullptr;
	list.count() = 0;
}
void empty_list(rc::Cpu& c, UnitIdList list) {
	for (uint32_t node = list.first(); node;) {
		const uint32_t next = UnitIdNode(c, node).next();
		call_virtual(c, node, 0, {1});
		node = next;
	}
	list.first() = 0;
	list.last() = 0;
	list.count() = 0;
}

} // namespace

MpObject construct(rc::Cpu& c, MpObject self) {
	call_method(c, civ3_dataio_construct, self.addr);
	call_method(c, civ3_net_queue_construct, self.queue().addr);
	const UnitIdList attacks = self.attacks();
	attacks.vtable() = globals::unit_ids_vtable;
	attacks.first() = 0;
	attacks.last() = 0;
	attacks.count() = 0;
	for (const TripleList list : {pending_deal(self).our_offers(), pending_deal(self).their_offers()}) {
		list.vtable() = globals::triple_list_vtable;
		list.head() = nullptr;
		list.tail() = nullptr;
		list.count() = 0;
	}
	self.io().vtable() = globals::mp_object_vtable;
	self.step() = 0;
	self.clock() = 0;
	self.game_type() = 0;
	self.unknown_2c() = -1;
	self.progress_from() = 0;
	self.progress_to() = 0;
	self.io().fourcc() = record_code(c.mem + globals::str_peer, true);
	self.io().set_block(c, self.step().addr, self.progress_to().addr, 4);
	self.battle_tiles() = nullptr;
	return self;
}

void destruct(rc::Cpu& c, MpObject self) {
	self.io().vtable() = globals::mp_object_vtable;
	if (self.battle_tiles()) direct<crt::operator_delete>(c, gaddr<void>(self.battle_tiles().get()));
	for (const TripleList list : {pending_deal(self).their_offers(), pending_deal(self).our_offers()}) {
		list.vtable() = globals::triple_list_vtable;
		empty_list(c, list);
	}
	self.attacks().vtable() = globals::unit_ids_vtable;
	empty_list(c, self.attacks());
	call_method(c, civ3_net_queue_destruct, self.queue().addr);
	call_method(c, civ3_dataio_destruct, self.addr);
}

MpObject delete_object(rc::Cpu& c, MpObject self, uint32_t flags) {
	direct<destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self;
}

int32_t read(rc::Cpu& c, MpObject self, gaddr<CrtFile> file) {
	// The game type that a load does not keep: 2 [guess: a game played
	// live], which it reads as 0.
	constexpr int32_t unkept_type = 2;
	const int32_t result = static_cast<int32_t>(call_method(c, civ3_dataio_read, self.addr, {file.addr}));
	if (self.game_type() == unkept_type) self.game_type() = 0;
	return result;
}

void reset(rc::Cpu& c, MpObject self) {
	// The latency that a game starts from (MpObject::latency's floor is 50
	// too), the end of the turn's step before any, the pauses a player has,
	// the elimination step's start and the setup's kind of turn limit whose turns are timed.
	constexpr int32_t start_latency = 0x32, no_end_turn_step = -2, start_pauses = 3, start_elimination_step = -100;
	constexpr int32_t timed_turns = 2, timer_slow = 0, timer_fast = 2;
	direct<queue_clear>(c, self.queue());
	Field<uint32_t>(c.mem, globals::mp_popup) = 0;
	self.unknown_1c() = 1;
	self.turn_begun() = 0;
	self.running() = 0;
	self.fought() = 0;
	self.online_rand_noise() = 0;
	self.step() = 0;
	self.latency() = start_latency;
	self.progress_from() = 0;
	self.latency_step() = 0;
	self.steps_since_reset() = 0;
	self.deferred_popup() = 0;
	self.turn_player() = 0;
	self.most_idle_units() = 0;
	self.most_cities() = 0;
	self.weighed_step() = 0;
	self.clock() = 0;
	self.clock_started() = 0;
	self.end_turn_step() = no_end_turn_step;
	for (uint32_t k = 0; k < 4; ++k) self.pauses()[k] = start_pauses;
	self.unknown_2128() = 0;
	self.paused() = 0;
	self.resynching() = 0;
	self.unknown_213f() = 0;
	self.game_type() = 0;
	self.unknown_2c() = 0;
	self.game_end_running() = 0;
	self.end_requested() = 0;
	self.elimination_step() = start_elimination_step;
	const MpPendingDeal deal = pending_deal(self);
	deal.open() = 0;
	deal.message() = -1;
	deal.arg() = -1;
	deal.civ() = -1;
	deal.no_audience() = 0;
	deal.meeting() = 0;
	deal.their_proposal() = 0;
	self.fighting() = 0;
	self.animating() = 0;
	self.waiting() = 0;
	empty_list(c, deal.our_offers());
	empty_list(c, deal.their_offers());
	// The turn's time in a game whose turns are timed: the setup's base
	// time and its times by the most cities and the most units of a player
	// (0x0046f670 counts them unless it has this step, which the reset has
	// just made it), twice that or three quarters as the setup's timer is
	// slow or fast, doubled, and halved in a game of type 2.
	int32_t interval = 0;
	if (Field<int32_t>(c.mem, globals::mp_turn_limit_kind) == timed_turns) {
		const biq::GameSetup setup(c, globals::game_setup);
		const int32_t base = setup.mp_base_time();
		direct<weigh_players>(c, self);
		interval = static_cast<int32_t>(u32(self.most_cities()) * u32(setup.mp_city_time()) + u32(base) +
		                                u32(self.most_idle_units()) * u32(setup.mp_unit_time()));
		if (setup_timer(c) == timer_slow)
			interval = static_cast<int32_t>(u32(interval) * 2);
		else if (setup_timer(c) == timer_fast)
			interval = static_cast<int32_t>(u32(interval / 4) * 3);
		interval = static_cast<int32_t>(u32(interval) * 2);
		if (game_type(c) == game_type_2) interval /= 2;
	}
	self.interval() = interval;
	self.we_have_not_accepted() = 1;
	self.they_have_not_accepted() = 1;
	self.in_audience() = 0;
	// By the step modulo 100 and the player, as `go_replied`.
	constexpr uint32_t steps = 100, players = 9;
	for (uint32_t s = 0; s < steps; ++s) {
		self.draw_kept()[s] = 0;
		for (uint32_t p = 0; p < players; ++p) {
			self.go_replied()[s * players + p] = 0;
			self.draws()[s * players + p] = -1;
			self.go_replied_at()[s * players + p] = 0;
		}
	}
	// The bytes by tech and by city (globals::mp_tech_flags, mp_city_flags).
	constexpr uint32_t flags = 0x200;
	for (uint32_t k = 0; k < flags; ++k) Field<uint8_t>(c.mem, globals::mp_tech_flags + k) = 0;
	for (uint32_t k = 0; k < flags; ++k) Field<uint8_t>(c.mem, globals::mp_city_flags + k) = 1;
	const MpMeetings meetings(c, globals::mp_meetings);
	mp::reset_queues(c);
	for (uint32_t p = 0; p < players; ++p) {
		meetings.asked()[p] = 0;
		meetings.kinds()[p] = -1;
		self.turn_done()[p] = 0;
		self.player_marks()[p] = 1;
		self.dropped()[p] = 0;
	}
	for (uint32_t p = 0; p < decltype(self.run_sent())::count; ++p) {
		self.audience_wait()[p] = 0;
		self.unknown_21a8()[p] = -1;
		self.unknown_2228()[p] = 0;
		self.run_sent()[p] = 0;
	}
	const MpAbandons abandons = the_mp_abandons(c);
	for (uint32_t k = 0; k < MpAbandons::count; ++k) {
		abandons.city()[k] = -1;
		abandons.steps()[k] = -1;
		abandons.player()[k] = -1;
	}
	// The low byte of the meetings' tenth kind (0x0074af60 + 0x7a29c), which
	// the reset clears alone.
	Field<uint8_t>(c.mem, meetings.kinds()[9].addr) = 0;
}

int32_t init(rc::Cpu& c) {
	direct<construct>(c, the_mp_object(c));
	return static_cast<int32_t>(call(c, civ3_atexit, {entries::mp_object_end}));
}

void end(rc::Cpu& c) { direct<destruct>(c, the_mp_object(c)); }

} // namespace civ3::net

CIV3_ADAPTER(mp_object_construct, civ3::net::construct);
CIV3_ADAPTER(mp_object_destruct, civ3::net::destruct);
CIV3_ADAPTER(mp_object_delete, civ3::net::delete_object);
CIV3_ADAPTER(mp_object_read, civ3::net::read);
CIV3_ADAPTER(mp_reset, civ3::net::reset);
CIV3_ADAPTER(mp_object_init, civ3::net::init);
CIV3_ADAPTER(mp_object_end, civ3::net::end);
