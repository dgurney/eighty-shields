// A resynchronisation's saved game (civ3/include/civ3/net/session.h): the
// network object reset for it, and its load, which keeps this machine's
// rules, screen player and preferences.

#include "civ3/crt/runtime.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/game/save.h"
#include "civ3/net/session.h"
#include "civ3/ui/map_view.h"

CIV3_RECOMPILED(mp_held_clear);
CIV3_RECOMPILED(mp_pump);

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
constexpr uint32_t move_changed = 0x72268;

// The pending deal's two lists (mp_pending_deal's, at 0x1c and 0x2c: their
// heads, the words after and before), each node destroyed through its
// vtable's deleting destructor.
void clear_list(rc::Cpu& c, TripleList list) {
	for (uint32_t node = list.head().get(); node;) {
		const uint32_t next = TripleNode{c.mem, node}.next().get();
		call_virtual(c, node, 0, {1});
		node = next;
	}
	list.head() = nullptr;
	list.tail() = nullptr;
	list.count() = 0;
}

} // namespace

void mp_restart(rc::Cpu& c, MpObject self) {
	call_method(c, civ3_mp_held_clear, self.held().addr);
	Field<uint8_t>(c.mem, globals::online_rand_noise) = 0;
	self.step() = 0;
	self.latency() = 50;
	self.latency_step() = 0;
	self.steps_since_reset() = 0;
	Field<int32_t>(c.mem, globals::mp_diplomacy_request) = 0;
	Field<int32_t>(c.mem, globals::mp_turn_player) = 0;
	self.interval_factor_a() = 0;
	self.interval_factor_b() = 0;
	self.unknown_2088() = 0;
	self.clock() = 0;
	self.unknown_2128() = 0;
	self.unknown_213f() = 0;
	self.unknown_28() = 0;
	self.unknown_2c() = 0;
	Field<uint8_t>(c.mem, globals::game_end_running) = 0;
	// The pending deal and its lists.
	const uint32_t deal = globals::mp_pending_deal;
	Field<uint8_t>(c.mem, deal) = 0;
	for (uint32_t k = 0; k < 3; ++k) Field<int32_t>(c.mem, deal + 4 + 4 * k) = -1;
	for (uint32_t k = 0; k < 3; ++k) Field<uint8_t>(c.mem, deal + 0x10 + k) = 0;
	self.unknown_2168() = 0;
	clear_list(c, TripleList(c.mem, deal + 0x14));
	clear_list(c, TripleList(c.mem, deal + 0x24));
	Field<int32_t>(c.mem, globals::mp_we_have_not_accepted) = 1;
	Field<int32_t>(c.mem, globals::mp_they_have_not_accepted) = 1;
	self.unknown_423() = 0;
	for (uint32_t k = 0; k < 100; ++k) self.unknown_3bf()[k] = 0;
	for (uint32_t k = 0; k < 900; ++k) {
		self.go_replied()[k] = 0;
		self.unknown_1240()[k] = -1;
		self.go_replied_at()[k] = 0;
	}
	guest_fill(c, globals::mp_unknown_bytes, 0, 0x200);
	guest_fill(c, globals::mp_city_flags, 1, 0x200);
	Field<uint8_t>(c.mem, self.addr + move_changed) = 0;
	for (const Fill& f : queues) guest_fill(c, self.addr + f.at, f.byte, f.size * queue);
	// By player (0 to 8): its turn not done, its mark, its drop and its
	// meeting cleared.
	for (uint32_t k = 0; k < mp_player::records; ++k) {
		Field<uint8_t>(c.mem, globals::mp_meetings + k) = 0;
		Field<int32_t>(c.mem, globals::mp_meetings + 0xc + 4 * k) = -1;
		Field<uint8_t>(c.mem, globals::mp_turn_done + k) = 0;
		Field<uint8_t>(c.mem, globals::mp_player_marks + k) = 1;
		self.dropped()[k] = 0;
	}
	for (uint32_t k = 0; k < 32; ++k) {
		self.unknown_209c()[k] = 0;
		self.unknown_21a8()[k] = -1;
		self.unknown_2228()[k] = 0;
	}
	Field<uint8_t>(c.mem, globals::mp_meetings + 0x30) = 0;
}

void apply_resynch(rc::Cpu& c, MpObject self, ResynchMessage message) {
	// The compressor's temporary file, which nothing names, so that its
	// destructor removes nothing: where the original's frame has it.
	constexpr uint32_t temp_at = 0x40c;
	const TempFile temp(c, c.esp - temp_at);
	direct_at<save::temp_file_construct>(c, temp_at, temp);
	const uint32_t screen = rc::rd32(c.mem, globals::screen_player);
	direct_at<scenario_write_temp>(c, temp_at, the_scenario(c), gaddr<const char>(globals::str_temp_rules_resynch));
	const uint32_t preferences = the_game(c).preferences();
	const gaddr<const char> save(globals::str_resynch_save);
	direct_at<crt::remove>(c, temp_at, save);
	// The original writes through the stream unchecked (0x00478f36).
	const gaddr<CrtFile> stream = direct_at<crt::fopen>(c, temp_at, save, gaddr<const char>(globals::str_wb));
	direct_at<crt::fwrite>(c, temp_at, gaddr<const void>(message.data().addr), 1u, message.head().size() - head_size,
	                       stream);
	direct_at<crt::fclose>(c, temp_at, stream);
	method_at(c, temp_at, civ3_mp_pump, self.addr);
	direct_at<mp_restart>(c, temp_at, self);
	direct_at<save::load_game_dialog>(c, temp_at, gaddr<char>(save.addr));
	self.unknown_213e() = 0;
	direct_at<crt::remove>(c, temp_at, save);
	rc::wr8(c.mem, globals::turn_waiting, 1);
	rc::wr32(c.mem, globals::screen_player, screen);
	direct_at<scenario_load_temp>(c, temp_at, the_scenario(c), gaddr<const char>(globals::str_temp_rules_resynch));
	the_game(c).preferences() = preferences;
	direct_at<ui::map_view_update>(c, temp_at, MapView(c.mem, globals::map_view));
	the_game(c).random().state() = mp_setup::the_mp_setup(c).seed().get();
	direct_at<save::temp_file_destruct>(c, temp_at, temp);
}

} // namespace civ3::net

CIV3_ADAPTER(mp_restart, civ3::net::mp_restart);
CIV3_ADAPTER(mp_apply_resynch, civ3::net::apply_resynch);
