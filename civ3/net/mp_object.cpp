// The network object's life (civ3/include/civ3/net/mp_object_life.h).

#include "platform/lifetime.h"
#include "civ3/net/state.h"
#include "civ3/engine/dataio.h"
#include "civ3/net/layer_globals.h"
#include "civ3/net/mp_object.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/override.h"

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
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

// The peer object: its DataIO and its queue, no attacks and no offers, no
// step, clock or game type, no turn timer, "PEER" and its block, no battle.
civ3::MpObject::MpObject() {
	MpObject* self = this;
	UnitIdList* attacks = &self->attacks;
	attacks->first = 0;
	attacks->last = 0;
	attacks->count = 0;
	for (TripleList* list : {&self->pending_deal.our_offers, &self->pending_deal.their_offers}) {
		list->head = nullptr;
		list->tail = nullptr;
		list->count = 0;
	}
	self->step = 0;
	self->clock = 0;
	self->game_type = 0;
	self->turn_timer = -1;
	self->progress_from = 0;
	self->progress_to = 0;
	self->fourcc = civ3::fourcc("PEER");
	self->set_block(self, civ3::mp_object_block);
	self->battle_tiles = nullptr;
}

namespace civ3::net {

namespace {

// The deal an AI offers this machine's person, at the network object's
// MpObject::pending_deal_at (globals::mp_pending_deal).

// A list's nodes deleted by their vtable's slot 0 (the scalar deleting
// destructor, with 1), each one's next read first, and the list emptied,
// as the destructor and the reset inline it.
void empty_list(TripleList* list) {
	for (TripleNode* node = list->head; node;) {
		TripleNode* item = node;
		TripleNode* next = item->next;
		item->delete_with(1);
		node = static_cast<TripleNode*>(next);
	}
	list->head = nullptr;
	list->tail = nullptr;
	list->count = 0;
}
void empty_list(UnitIdList* list) {
	for (UnitIdNode* node = list->first; node;) {
		UnitIdNode* item = node;
		UnitIdNode* next = item->next;
		item->delete_with(1);
		node = static_cast<UnitIdNode*>(next);
	}
	list->first = 0;
	list->last = 0;
	list->count = 0;
}

} // namespace

MpObject* construct(MpObject* self) { return new (self) MpObject; }

} // namespace civ3::net

void civ3::MpObject::destruct() {
	MpObject* self = this;
	if (self->battle_tiles) crt::operator_delete(static_cast<void*>(self->battle_tiles));
	for (TripleList* list : {&self->pending_deal.their_offers, &self->pending_deal.our_offers}) {
		net::empty_list(list);
	}
	net::empty_list(&self->attacks);
	self->queue.NetQueue::destruct();
	static_cast<civ3::DataIO*>(self)->DataIO::destruct();
}

civ3::MpObject* civ3::MpObject::delete_object(uint32_t flags) {
	MpObject* self = this;
	self->MpObject::destruct();
	if (flags & 1) crt::operator_delete(self);
	return self;
}

int32_t civ3::MpObject::read_file(CrtFile* file) {
	MpObject* self = this;
	// Reading a Turnless game (type 2) restores it as Simultaneous (type 0).
	constexpr int32_t unkept_type = 2;
	const int32_t result = static_cast<int32_t>(static_cast<civ3::DataIO*>(self)->DataIO::read(file));
	if (self->game_type == unkept_type) self->game_type = 0;
	return result;
}

void civ3::MpObject::reset() {
	MpObject* self = this;
	// The latency that a game starts from (MpObject::latency's floor is 50
	// too), the end of the turn's step before any, the pauses a player has,
	// the elimination step's start and the turn timer's slow and fast.
	constexpr int32_t start_latency = 0x32, no_end_turn_step = -2, start_pauses = 3, start_elimination_step = -100;
	constexpr int32_t timer_slow = 0, timer_fast = 2;
	self->queue.NetQueue::clear();
	mp_popup() = 0;
	self->unknown_1c = 1;
	self->turn_begun = 0;
	self->running = 0;
	self->fought = 0;
	self->online_rand_noise = 0;
	self->step = 0;
	self->latency = start_latency;
	self->progress_from = 0;
	self->latency_step = 0;
	self->steps_since_reset = 0;
	self->deferred_popup = 0;
	self->turn_player = 0;
	self->most_idle_units = 0;
	self->most_cities = 0;
	self->weighed_step = 0;
	self->clock = 0;
	self->clock_started = 0;
	self->end_turn_step = no_end_turn_step;
	for (uint32_t k = 0; k < 4; ++k) self->pauses[k] = start_pauses;
	self->unknown_2128 = 0;
	self->paused = 0;
	self->resynching = 0;
	self->unknown_213f = 0;
	self->game_type = 0;
	self->turn_timer = 0;
	self->game_end_running = 0;
	self->end_requested = 0;
	self->elimination_step = start_elimination_step;
	net::MpPendingDeal* deal = &self->pending_deal;
	deal->open = 0;
	deal->message = -1;
	deal->arg = -1;
	deal->civ = -1;
	deal->no_audience = 0;
	deal->meeting = 0;
	deal->their_proposal = 0;
	self->fighting = 0;
	self->animating = 0;
	self->waiting = 0;
	net::empty_list(&deal->our_offers);
	net::empty_list(&deal->their_offers);
	// The turn's time where the game starts from a saved game (0x0046848f),
	// else 0: the setup's base time and its times by the most cities and the
	// most units of a player (0x0046f670 counts them unless it has this step,
	// which the reset has just made it), twice that or three quarters as the
	// setup's timer is slow or fast, doubled, and halved in a game of type 2.
	int32_t interval = 0;
	if (mp_setup::the_mp_setup().game_kind == mp_setup::saved_game) {
		biq::GameSetup* setup = &civ3::the_scenario().game_setup;
		const int32_t base = setup->mp_base_time;
		self->MpObject::weigh_players();
		interval = static_cast<int32_t>(static_cast<uint32_t>(self->most_cities) * static_cast<uint32_t>(setup->mp_city_time) + static_cast<uint32_t>(base) +
		                                static_cast<uint32_t>(self->most_idle_units) * static_cast<uint32_t>(setup->mp_unit_time));
		if (net::setup_timer() == timer_slow)
			interval = static_cast<int32_t>(static_cast<uint32_t>(interval) * 2);
		else if (net::setup_timer() == timer_fast)
			interval = static_cast<int32_t>(static_cast<uint32_t>(interval / 4) * 3);
		interval = static_cast<int32_t>(static_cast<uint32_t>(interval) * 2);
		if (net::game_type() == net::game_type_2) interval /= 2;
	}
	self->interval = interval;
	self->we_have_not_accepted = 1;
	self->they_have_not_accepted = 1;
	self->in_audience = 0;
	// By the step modulo 100 and the player, as `go_replied`.
	constexpr uint32_t steps = 100, players = 9;
	for (uint32_t s = 0; s < steps; ++s) {
		self->draw_kept[s] = 0;
		for (uint32_t p = 0; p < players; ++p) {
			self->go_replied[static_cast<int32_t>(s * players + p)] = 0;
			self->draws[static_cast<int32_t>(s * players + p)] = -1;
			self->go_replied_at[static_cast<int32_t>(s * players + p)] = 0;
		}
	}
	// The bytes by tech and by city (globals::mp_tech_flags, mp_city_flags).
	constexpr uint32_t flags = 0x200;
	for (uint32_t k = 0; k < flags; ++k) net::mp_tech_flags()[k] = 0;
	for (uint32_t k = 0; k < flags; ++k) mp_city_flags()[k] = 1;
	net::MpMeetings* meetings = net::the_meetings();
	mp::reset_queues();
	for (uint32_t p = 0; p < players; ++p) {
		meetings->asked[p] = 0;
		meetings->kinds[p] = -1;
		self->turn_done[p] = 0;
		self->player_marks[p] = 1;
		self->dropped[p] = 0;
	}
	for (uint32_t p = 0; p < std::size(self->run_sent); ++p) {
		self->audience_wait[p] = 0;
		self->un_votes[p] = -1;
		self->un_voted[p] = 0;
		self->run_sent[p] = 0;
	}
	net::MpAbandons* abandons = &net::the_mp_abandons();
	for (uint32_t k = 0; k < net::MpAbandons::count; ++k) {
		abandons->city[k] = -1;
		abandons->steps[k] = -1;
		abandons->player[k] = -1;
	}
	// The low byte of the meetings' tenth kind (0x0074af60 + 0x7a29c), which
	// the reset clears alone.
	meetings->kinds[9] = static_cast<int32_t>(static_cast<uint32_t>(meetings->kinds[9]) & ~0xffu);
}

namespace civ3::net {

int32_t init() {
	construct(&the_mp_object());
	return platform::lifetime::on_exit(&civ3::net::end);
}

void end() { the_mp_object().MpObject::destruct(); }

} // namespace civ3::net
