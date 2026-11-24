// The network object's life (civ3/include/civ3/net/mp_object_life.h).

#include "civ3/guest/bytes.h"
#include "civ3/engine/native/dataio.h"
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

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// The deal an AI offers this machine's person, at the network object's
// MpObject::pending_deal_at (globals::mp_pending_deal).

// A list's nodes deleted by their vtable's slot 0 (the scalar deleting
// destructor, with 1), each one's next read first, and the list emptied,
// as the destructor and the reset inline it.
void empty_list(rc::Cpu& c, TripleList list) {
	for (uint32_t node = list.head().get(); node;) {
		const TripleNode item(c, node);
		const uint32_t next = item.next().get();
		item.delete_with(c, 1);
		node = next;
	}
	list.head() = nullptr;
	list.tail() = nullptr;
	list.count() = 0;
}
void empty_list(rc::Cpu& c, UnitIdList list) {
	for (uint32_t node = list.first(); node;) {
		const UnitIdNode item(c, node);
		const uint32_t next = item.next();
		item.delete_node(c, 1);
		node = next;
	}
	list.first() = 0;
	list.last() = 0;
	list.count() = 0;
}

} // namespace

MpObject construct(rc::Cpu& c, MpObject self) {
	civ3::direct<civ3::engine::dataio_construct>(c, civ3::DataIO(c, self.addr));
	direct<queue_construct>(c, self.queue());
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
	self.io().vtable() = CIV3_VTABLE(mp_object_vtable).addr;
	self.step() = 0;
	self.clock() = 0;
	self.game_type() = 0;
	self.turn_timer() = -1;
	self.progress_from() = 0;
	self.progress_to() = 0;
	self.io().fourcc() = fourcc("PEER");
	self.io().set_block(c, self, CIV3_SAVED(MpObject, step, progress_to));
	self.battle_tiles() = nullptr;
	return self;
}

void destruct(rc::Cpu& c, MpObject self) {
	self.io().vtable() = CIV3_VTABLE(mp_object_vtable).addr;
	if (self.battle_tiles()) direct<crt::operator_delete>(c, gaddr<void>(self.battle_tiles().get()));
	for (const TripleList list : {self.pending_deal().their_offers(), self.pending_deal().our_offers()}) {
		list.vtable() = CIV3_VTABLE(triple_list_vtable);
		empty_list(c, list);
	}
	self.attacks().vtable() = CIV3_VTABLE(unit_ids_vtable);
	empty_list(c, self.attacks());
	direct<queue_destruct>(c, self.queue());
	civ3::direct<civ3::engine::dataio_destruct>(c, civ3::DataIO(c, self.addr));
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
	const int32_t result = static_cast<int32_t>(civ3::direct<civ3::engine::dataio_read>(c,
		civ3::DataIO(c, self.addr), file.addr));
	if (self.game_type() == unkept_type) self.game_type() = 0;
	return result;
}

void reset(rc::Cpu& c, MpObject self) {
	// The latency that a game starts from (MpObject::latency's floor is 50
	// too), the end of the turn's step before any, the pauses a player has,
	// the elimination step's start and the turn timer's slow and fast.
	constexpr int32_t start_latency = 0x32, no_end_turn_step = -2, start_pauses = 3, start_elimination_step = -100;
	constexpr int32_t timer_slow = 0, timer_fast = 2;
	direct<queue_clear>(c, self.queue());
	net_globals::mp_popup(c).set(0);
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
	empty_list(c, deal.our_offers());
	empty_list(c, deal.their_offers());
	// The turn's time where the game starts from a saved game (0x0046848f),
	// else 0: the setup's base time and its times by the most cities and the
	// most units of a player (0x0046f670 counts them unless it has this step,
	// which the reset has just made it), twice that or three quarters as the
	// setup's timer is slow or fast, doubled, and halved in a game of type 2.
	int32_t interval = 0;
	if (mp_setup::the_mp_setup(c).game_kind() == mp_setup::saved_game) {
		const biq::GameSetup setup = civ3::the_scenario(c).game_setup();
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
	for (uint32_t k = 0; k < flags; ++k) net_globals::tech_flags(c)[k] = 0;
	for (uint32_t k = 0; k < flags; ++k) net_globals::city_flags(c)[k] = 1;
	const MpMeetings meetings = the_meetings(c);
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
		self.un_votes()[p] = -1;
		self.un_voted()[p] = 0;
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
	Bytes(c, meetings.kinds()[9].addr).at<uint8_t>(0) = 0;
}

int32_t init(rc::Cpu& c) {
	direct<construct>(c, the_mp_object(c));
	return static_cast<int32_t>(direct<crt::atexit>(c, code_of<&civ3::net::end>()));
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
