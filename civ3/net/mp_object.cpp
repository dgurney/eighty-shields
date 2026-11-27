// The network object's life (civ3/include/civ3/net/mp_object_life.h).

#include "platform/lifetime.h"
#include "civ3/guest/bytes.h"
#include "civ3/engine/dataio.h"
#include "civ3/net/layer_globals.h"
#include "civ3/net/mp_object.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

} // namespace source_literals
} // namespace

#include "civ3/net/mp_object_life.h"

#include "civ3/crt/runtime.h"
#include "civ3/game/animation_queue.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/net/meetings.h"
#include "civ3/net/mp_setup.h"
#include "civ3/net/net_queue.h"
#include "civ3/net/poll.h"
#include "civ3/net/received.h"
#include "civ3/net/senders.h"

namespace civ3::net {

namespace {


// The deal an AI offers this machine's person, at the network object's
// MpObject::pending_deal_at (globals::mp_pending_deal).

// A list's nodes deleted by their vtable's slot 0 (the scalar deleting
// destructor, with 1), each one's next read first, and the list emptied,
// as the destructor and the reset inline it.
void empty_list(TripleList list) {
	for (TripleNode node = *list.head(); node;) {
		const TripleNode item = node;
		const gaddr<TripleNode> next = item.next().get();
		item.delete_with(1);
		node = TripleNode(next);
	}
	list.head() = nullptr;
	list.tail() = nullptr;
	list.count() = 0;
}
void empty_list(UnitIdList list) {
	for (UnitIdNode node = *list.first(); node;) {
		const UnitIdNode item = node;
		const gaddr<UnitIdNode> next = item.next();
		item.delete_node(1);
		node = UnitIdNode(next);
	}
	list.first() = 0;
	list.last() = 0;
	list.count() = 0;
}

} // namespace

MpObject construct(MpObject self) {
	civ3::engine::dataio_construct(self.as<civ3::DataIO>());
	queue_construct(self.queue());
	const UnitIdList attacks = self.attacks();
	attacks.vtable() = CIV3_VTABLE(unit_ids_vtable);
	attacks.first() = 0;
	attacks.last() = 0;
	attacks.count() = 0;
	for (const TripleList list : {self.pending_deal().our_offers(), self.pending_deal().their_offers()}) {
		list.vtable() = CIV3_VTABLE(triple_list_vtable);
		list.head() = nullptr;
		list.tail() = nullptr;
		list.count() = 0;
	}
	self.io().vtable() = CIV3_VTABLE(mp_object_vtable);
	self.step() = 0;
	self.clock() = 0;
	self.game_type() = 0;
	self.turn_timer() = -1;
	self.progress_from() = 0;
	self.progress_to() = 0;
	self.io().fourcc() = fourcc("PEER");
	self.io().set_block(self, civ3::mp_object_block);
	self.battle_tiles() = nullptr;
	return self;
}

void destruct(MpObject self) {
	self.io().vtable() = CIV3_VTABLE(mp_object_vtable);
	if (self.battle_tiles()) crt::operator_delete(gaddr<void>(self.battle_tiles().get()));
	for (const TripleList list : {self.pending_deal().their_offers(), self.pending_deal().our_offers()}) {
		list.vtable() = CIV3_VTABLE(triple_list_vtable);
		empty_list(list);
	}
	self.attacks().vtable() = CIV3_VTABLE(unit_ids_vtable);
	empty_list(self.attacks());
	queue_destruct(self.queue());
	civ3::engine::dataio_destruct(self.as<civ3::DataIO>());
}

MpObject delete_object(MpObject self, uint32_t flags) {
	destruct(self);
	if (flags & 1) crt::operator_delete(self.ptr());
	return self;
}

int32_t read(MpObject self, gaddr<CrtFile> file) {
	// Reading a Turnless game (type 2) restores it as Simultaneous (type 0).
	constexpr int32_t unkept_type = 2;
	const int32_t result = static_cast<int32_t>(civ3::engine::dataio_read(self.as<civ3::DataIO>(), file));
	if (self.game_type() == unkept_type) self.game_type() = 0;
	return result;
}

void reset(MpObject self) {
	// The latency that a game starts from (MpObject::latency's floor is 50
	// too), the end of the turn's step before any, the pauses a player has,
	// the elimination step's start and the turn timer's slow and fast.
	constexpr int32_t start_latency = 0x32, no_end_turn_step = -2, start_pauses = 3, start_elimination_step = -100;
	constexpr int32_t timer_slow = 0, timer_fast = 2;
	queue_clear(self.queue());
	net_globals::mp_popup().set(0);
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
	self.turn_timer() = 0;
	self.game_end_running() = 0;
	self.end_requested() = 0;
	self.elimination_step() = start_elimination_step;
	const MpPendingDeal deal = self.pending_deal();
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
	empty_list(deal.our_offers());
	empty_list(deal.their_offers());
	// The turn's time where the game starts from a saved game (0x0046848f),
	// else 0: the setup's base time and its times by the most cities and the
	// most units of a player (0x0046f670 counts them unless it has this step,
	// which the reset has just made it), twice that or three quarters as the
	// setup's timer is slow or fast, doubled, and halved in a game of type 2.
	int32_t interval = 0;
	if (mp_setup::the_mp_setup().game_kind() == mp_setup::saved_game) {
		const biq::GameSetup setup = civ3::the_scenario().game_setup();
		const int32_t base = setup.mp_base_time();
		weigh_players(self);
		interval = static_cast<int32_t>(static_cast<uint32_t>(self.most_cities()) * static_cast<uint32_t>(setup.mp_city_time()) + static_cast<uint32_t>(base) +
		                                static_cast<uint32_t>(self.most_idle_units()) * static_cast<uint32_t>(setup.mp_unit_time()));
		if (setup_timer() == timer_slow)
			interval = static_cast<int32_t>(static_cast<uint32_t>(interval) * 2);
		else if (setup_timer() == timer_fast)
			interval = static_cast<int32_t>(static_cast<uint32_t>(interval / 4) * 3);
		interval = static_cast<int32_t>(static_cast<uint32_t>(interval) * 2);
		if (game_type() == game_type_2) interval /= 2;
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
	for (uint32_t k = 0; k < flags; ++k) net_globals::tech_flags()[k] = 0;
	for (uint32_t k = 0; k < flags; ++k) net_globals::city_flags()[k] = 1;
	const MpMeetings meetings = the_meetings();
	mp::reset_queues();
	for (uint32_t p = 0; p < players; ++p) {
		meetings.asked()[p] = 0;
		meetings.kinds()[p] = -1;
		self.turn_done()[p] = 0;
		self.player_marks()[p] = 1;
		self.dropped()[p] = 0;
	}
	for (uint32_t p = 0; p < decltype(self.run_sent())::count; ++p) {
		self.audience_wait()[p] = 0;
		self.un_votes()[p] = -1;
		self.un_voted()[p] = 0;
		self.run_sent()[p] = 0;
	}
	const MpAbandons abandons = the_mp_abandons();
	for (uint32_t k = 0; k < MpAbandons::count; ++k) {
		abandons.city()[k] = -1;
		abandons.steps()[k] = -1;
		abandons.player()[k] = -1;
	}
	// The low byte of the meetings' tenth kind (0x0074af60 + 0x7a29c), which
	// the reset clears alone.
	Bytes(meetings.kinds()[9].ptr()).at<uint8_t>(0) = 0;
}

int32_t init() {
	construct(the_mp_object());
	return platform::lifetime::on_exit(&civ3::net::end);
}

void end() { destruct(the_mp_object()); }

} // namespace civ3::net

