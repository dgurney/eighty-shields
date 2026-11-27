// A resynchronisation's saved game (civ3/include/civ3/net/session.h): the
// network object reset for it, and its load, which keeps this machine's
// rules, screen player and preferences.

#include "civ3/game/animation_queue.h"
#include "civ3/net/screen_views.h"
#include "civ3/net/layer_globals.h"
#include "civ3/guest/bytes.h"
#include "civ3/net/meetings.h"
#include "civ3/net/mp_object.h"
#include "civ3/net/mp_setup.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/frame.h"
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


namespace civ3::net {

namespace {

// The network game's queues of animations and of moves
// (civ3/game/animation_queue.cpp), 0x2000 entries each in arrays of the
// network object: their offsets in it, their elements' size, and the byte
// each byte of them takes (0xff for -1); and the queue of moves' change mark.
struct Fill {
	uint32_t at, size;
	uint8_t byte;
};
constexpr uint32_t queue = 0x2000;
constexpr Fill queues[] = {
	{0x02268, 1, 0}, {0x04268, 4, 0xff}, {0x0c268, 4, 0},    {0x14268, 4, 0xff}, {0x1c268, 1, 0},
	{0x1e268, 1, 0}, {0x20268, 4, 0xff}, {0x28268, 4, 0xff}, {0x30268, 4, 0xff}, {0x38268, 1, 0},
	{0x3a268, 4, 0}, {0x42268, 1, 0},    {0x44268, 4, 0xff}, {0x4c268, 4, 0xff}, {0x54268, 4, 0xff},
	{0x5c268, 4, 0}, {0x64268, 1, 0},    {0x66268, 1, 0},    {0x68268, 1, 0},    {0x6a268, 4, 0},
};

// The pending deal's two lists (mp_pending_deal's, at 0x1c and 0x2c: their
// heads, the words after and before), each node destroyed through its
// vtable's deleting destructor.
void clear_list(rc::Cpu& c, TripleList list) {
	for (TripleNode node = *list.head(); node;) {
		const TripleNode item = node;
		const gaddr<TripleNode> next = item.next().get();
		item.delete_with(c, 1);
		node = TripleNode(c, next);
	}
	list.head() = nullptr;
	list.tail() = nullptr;
	list.count() = 0;
}

} // namespace

void mp_restart(rc::Cpu& c, MpObject self) {
	direct<net::queue_clear>(c, self.queue());
	the_mp_object(c).online_rand_noise() = 0;
	self.step() = 0;
	self.latency() = 50;
	self.latency_step() = 0;
	self.steps_since_reset() = 0;
	the_mp_object(c).deferred_popup() = 0;
	the_mp_object(c).turn_player() = 0;
	self.most_idle_units() = 0;
	self.most_cities() = 0;
	self.weighed_step() = 0;
	self.clock() = 0;
	self.unknown_2128() = 0;
	self.unknown_213f() = 0;
	self.game_type() = 0;
	self.turn_timer() = 0;
	the_mp_object(c).game_end_running() = 0;
	// The pending deal and its lists.
	const MpPendingDeal deal = the_pending_deal(c);
	deal.open() = 0;
	deal.message() = -1;
	deal.arg() = -1;
	deal.civ() = -1;
	deal.no_audience() = 0;
	deal.meeting() = 0;
	deal.their_proposal() = 0;
	self.fighting() = 0;
	clear_list(c, deal.our_offers());
	clear_list(c, deal.their_offers());
	the_mp_object(c).we_have_not_accepted() = 1;
	the_mp_object(c).they_have_not_accepted() = 1;
	self.in_audience() = 0;
	for (uint32_t k = 0; k < 100; ++k) self.draw_kept()[k] = 0;
	for (uint32_t k = 0; k < 900; ++k) {
		self.go_replied()[k] = 0;
		self.draws()[k] = -1;
		self.go_replied_at()[k] = 0;
	}
	civ3::bytes_of(net_globals::tech_flags(c)).fill(0, 0x200);
	civ3::bytes_of(net_globals::city_flags(c)).fill(1, 0x200);
	self.animation_queues().moves_changed() = 0;
	for (const Fill& f : queues) (civ3::bytes_of(self) + f.at).fill(f.byte, f.size * queue);
	// By player (0 to 8): its turn not done, its mark, its drop and its
	// meeting cleared.
	for (uint32_t k = 0; k < mp_player::records; ++k) {
		the_meetings(c).asked()[k] = 0;
		the_meetings(c).kinds()[k] = -1;
		the_mp_object(c).turn_done()[k] = 0;
		the_mp_object(c).player_marks()[k] = 1;
		self.dropped()[k] = 0;
	}
	for (uint32_t k = 0; k < 32; ++k) {
		self.audience_wait()[k] = 0;
		self.un_votes()[k] = -1;
		self.un_voted()[k] = 0;
	}
	civ3::bytes_of(the_meetings(c).kinds()[9]).at<uint8_t>(0) = 0;
}

void apply_resynch(rc::Cpu& c, MpObject self, ResynchMessage message) {
	// The compressor's temporary file, which nothing names, so that its
	// destructor removes nothing: where the original's frame has it.
	constexpr uint32_t temp_at = 0x40c;
	civ3::storage_t<TempFile> temp_storage{};
	const TempFile temp = civ3::local_view<TempFile>(temp_storage);
	direct_at<save::temp_file_construct>(c, temp_at, temp);
	const uint32_t screen = static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get());
	direct_at<scenario_write_temp>(c, temp_at, the_scenario(c), ::source_literals::str_temp_rules_resynch.ptr().as<const char>());
	const uint32_t preferences = the_game(c).preferences();
	const gaddr<const char> save(::civ3::source_literals::str_resynch_save.ptr());
	direct_at<crt::remove>(c, temp_at, save);
	// The original writes through the stream unchecked (0x00478f36).
	const gaddr<CrtFile> stream = direct_at<crt::fopen>(c, temp_at, save, ::civ3::source_literals::str_wb.ptr().as<const char>());
	direct_at<crt::fwrite>(c, temp_at, message.data().ptr(), 1u, message.head().size() - head_size,
	                       stream);
	direct_at<crt::fclose>(c, temp_at, stream);
	direct_at<pump>(c, temp_at, self);
	direct_at<mp_restart>(c, temp_at, self);
	direct_at<save::load_game_dialog>(c, temp_at, save.as<char>());
	self.resynching() = 0;
	direct_at<crt::remove>(c, temp_at, save);
	net_globals::turn_waiting(c) = 1;
	civ3::the_main_screen(c).screen_player() = static_cast<int32_t>(screen);
	direct_at<scenario_load_temp>(c, temp_at, the_scenario(c), ::source_literals::str_temp_rules_resynch.ptr().as<const char>());
	the_game(c).preferences() = preferences;
	direct_at<ui::map_view_update>(c, temp_at, screens::map_view(c));
	the_game(c).random().state() = mp_setup::the_mp_setup(c).seed().get();
	direct_at<save::temp_file_destruct>(c, temp_at, temp);
}

} // namespace civ3::net

CIV3_ADAPTER(mp_restart, civ3::net::mp_restart);
CIV3_ADAPTER(mp_apply_resynch, civ3::net::apply_resynch);
