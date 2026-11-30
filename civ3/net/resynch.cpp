// A resynchronisation's saved game (civ3/include/civ3/net/session.h): the
// network object reset for it, and its load, which keeps this machine's
// rules, screen player and preferences.

#include "civ3/game/animation_queue.h"
#include "civ3/net/state.h"
#include "civ3/net/screen_views.h"
#include "civ3/net/layer_globals.h"
#include "civ3/raw.h"
#include "civ3/net/meetings.h"
#include "civ3/net/mp_object.h"
#include "civ3/net/mp_setup.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/global.h"
#include "civ3/net/source_literals.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_temp_rules_resynch, "TempRulesResynch.sav");

} // namespace source_literals
} // namespace

#include "civ3/crt/runtime.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/game/save.h"
#include "civ3/net/mp_screens.h"
#include "civ3/net/session.h"
#include "civ3/ui/map_view.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

namespace civ3::net {

namespace {

// An array of the queues with each of its bytes `byte` (0xff for -1).
template <class A> void fill(A& array, uint8_t byte) {
	std::memset(civ3::raw_bytes(&array), byte, sizeof array);
}

// The network game's queues of animations and of moves
// (civ3/game/animation_queue.cpp), in the original's order, all but the
// actions' other units.
void clear_queues(mp::Queues* q) {
	fill(q->started, 0);
	fill(q->unit, 0xff);
	fill(q->kind, 0);
	fill(q->player, 0xff);
	fill(q->played, 0);
	fill(q->flag_b, 0);
	fill(q->action, 0xff);
	fill(q->by, 0xff);
	fill(q->facing, 0xff);
	fill(q->byte_38268, 0);
	fill(q->time, 0);
	fill(q->move_started, 0);
	fill(q->move_unit, 0xff);
	fill(q->move_x, 0xff);
	fill(q->move_y, 0xff);
	fill(q->move_step, 0);
	fill(q->move_follow, 0);
	fill(q->move_fast, 0);
	fill(q->move_done, 0);
	fill(q->move_time, 0);
}

// The pending deal's two lists (mp_pending_deal's, at 0x1c and 0x2c: their
// heads, the words after and before), each node destroyed through its
// vtable's deleting destructor.
void clear_list(TripleList* list) {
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

} // namespace

} // namespace civ3::net

void civ3::MpObject::mp_restart() {
	MpObject* self = this;
	self->queue.NetQueue::clear();
	the_mp_object().online_rand_noise = 0;
	self->step = 0;
	self->latency = 50;
	self->latency_step = 0;
	self->steps_since_reset = 0;
	the_mp_object().deferred_popup = 0;
	the_mp_object().turn_player = 0;
	self->most_idle_units = 0;
	self->most_cities = 0;
	self->weighed_step = 0;
	self->clock = 0;
	self->unknown_2128 = 0;
	self->unknown_213f = 0;
	self->game_type = 0;
	self->turn_timer = 0;
	the_mp_object().game_end_running = 0;
	// The pending deal and its lists.
	net::MpPendingDeal* deal = net::the_pending_deal();
	deal->open = 0;
	deal->message = -1;
	deal->arg = -1;
	deal->civ = -1;
	deal->no_audience = 0;
	deal->meeting = 0;
	deal->their_proposal = 0;
	self->fighting = 0;
	net::clear_list(&deal->our_offers);
	net::clear_list(&deal->their_offers);
	the_mp_object().we_have_not_accepted = 1;
	the_mp_object().they_have_not_accepted = 1;
	self->in_audience = 0;
	for (uint32_t k = 0; k < 100; ++k) self->draw_kept[k] = 0;
	for (uint32_t k = 0; k < 900; ++k) {
		self->go_replied[k] = 0;
		self->draws[k] = -1;
		self->go_replied_at[k] = 0;
	}
	std::memset(civ3::raw_bytes(&net::mp_tech_flags()), 0, 0x200);
	std::memset(civ3::raw_bytes(&mp_city_flags()), 1, 0x200);
	self->animation_queues.moves_changed = 0;
	net::clear_queues(&self->animation_queues);
	// By player (0 to 8): its turn not done, its mark, its drop and its
	// meeting cleared.
	for (uint32_t k = 0; k < mp_player::records; ++k) {
		net::the_meetings()->asked[k] = 0;
		net::the_meetings()->kinds[k] = -1;
		the_mp_object().turn_done[k] = 0;
		the_mp_object().player_marks[k] = 1;
		self->dropped[k] = 0;
	}
	for (uint32_t k = 0; k < 32; ++k) {
		self->audience_wait[k] = 0;
		self->un_votes[k] = -1;
		self->un_voted[k] = 0;
	}
	// Its low byte alone, as the original writes it.
	net::the_meetings()->kinds[9] = static_cast<int32_t>(static_cast<uint32_t>(net::the_meetings()->kinds[9]) & ~0xffu);
}

void civ3::MpObject::apply_resynch(net::ResynchMessage* message) {
	MpObject* self = this;
	// The compressor's temporary file, which nothing names, so that its
	// destructor removes nothing: where the original's frame has it.
	TempFile temp_storage{};
	TempFile* temp = &temp_storage;
	save::temp_file_construct(temp);
	const uint32_t screen = static_cast<uint32_t>(civ3::the_main_screen().screen_player);
	net::scenario_write_temp(&the_scenario(), ::source_literals::str_temp_rules_resynch.ptr());
	const uint32_t preferences = the_game().preferences;
	const char* const save(::civ3::source_literals::str_resynch_save.ptr());
	crt::remove(save);
	// The original writes through the stream unchecked (0x00478f36).
	CrtFile* const stream = crt::fopen(save, ::civ3::source_literals::str_wb.ptr());
	crt::fwrite(&message->data, 1u, message->head.size - net::head_size, stream);
	crt::fclose(stream);
	self->MpObject::pump();
	self->MpObject::mp_restart();
	save::load_game_dialog(const_cast<char*>(save));
	self->resynching = 0;
	crt::remove(save);
	turn_waiting() = 1;
	civ3::the_main_screen().screen_player = static_cast<int32_t>(screen);
	net::scenario_load_temp(&the_scenario(), ::source_literals::str_temp_rules_resynch.ptr());
	the_game().preferences = preferences;
	map_view().update();
	the_game().random.state = mp_setup::the_mp_setup().seed;
	temp->TempFile::destruct();
}

