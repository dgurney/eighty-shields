// The network game's poll and its per-step work (civ3/include/civ3/net/poll.h).
//
// The messages these functions make are made in their frames, where the
// original's `sub esp` puts them (net::make_in_frame), and their calls go
// below them.

#include "civ3/net/poll.h"

#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/game/scenario.h"
#include "civ3/game/unit.h"
#include "civ3/net/net_queue.h"
#include "civ3/net/senders.h"
#include "civ3/net/session_messages.h"
#include "civ3/ui/animator.h"
#include "platform/process.h"
#include "platform/timer.h"

CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(is_multiplayer_host);
CIV3_HAND_WRITTEN(units_set_animations);
CIV3_HAND_WRITTEN(pump_messages_step);
CIV3_RECOMPILED(mp_layer_receive);
CIV3_RECOMPILED(mp_game_poll);

namespace civ3::net {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

int32_t game_type(const rc::Cpu& c) { return static_cast<int32_t>(rc::rd32(c.mem, globals::mp_game_type)); }
int32_t machine_count(const rc::Cpu& c) { return static_cast<int32_t>(rc::rd32(c.mem, globals::mp_machine_count)); }
int32_t turn_timer(const rc::Cpu& c) { return static_cast<int32_t>(rc::rd32(c.mem, globals::mp_turn_timer)); }
int32_t screen_player(const rc::Cpu& c) { return static_cast<int32_t>(rc::rd32(c.mem, globals::screen_player)); }

bool multiplayer(rc::Cpu& c) { return static_cast<uint8_t>(civ3::call(c, civ3_is_multiplayer)) != 0; }
bool host(rc::Cpu& c) { return static_cast<uint8_t>(civ3::call(c, civ3_is_multiplayer_host)) != 0; }

// Whether the player of the index (0 to 31) is played by a person: its id's
// bit of the game's human players.
bool human(const rc::Cpu& c, int32_t player_index) {
	const int32_t id = civ3::player(c, u32(player_index)).id();
	return (the_game(c).human_players() >> (u32(id) & 31) & 1) != 0;
}

// The slot (1 to 8) of the machine that plays the player (mp_slot_of_player,
// on the network object), `depth` below the entry esp.
int32_t slot_of(rc::Cpu& c, uint32_t depth, int32_t player) {
	return static_cast<int32_t>(method_at(c, depth, civ3_mp_slot_of_player, globals::mp_object, {u32(player)}));
}

// Whether a machine plays the record (1 to 8): its DirectPlay id, before it.
bool machine_at(const rc::Cpu& c, int32_t slot) {
	return rc::rd32(c.mem, globals::mp_player_records + u32(slot) * 0x63c - 4) != 0;
}

// The host's poll's messages sit 0x34 below its entry esp (0x00467e18).
constexpr uint32_t host_frame = 0x34;

// The step's message (kind 0x0c, a head alone) to every player, made where
// the host's poll makes it.
void send_step_to_all(rc::Cpu& c) {
	const MessageHead m(c, c.esp - host_frame);
	direct_at<message_make>(c, host_frame, m, MessageKind::step, head_size, 0u, int32_t{to_all});
	call_at(c, host_frame, civ3_mp_message_send, {u32(to_all), m.addr, guaranteed});
}

// The steps' interval of the rules' times (biq::GameSetup's mp_base_time,
// mp_unit_time and mp_city_time) for the most idle units and cities of a
// player: doubled where the setup's timer is 0 and three quarters where it
// is 2, then doubled again, and halved in a PBEM game (kind 2).
int32_t interval_of(const rc::Cpu& c, MpObject mp) {
	const biq::GameSetup rules = the_scenario(c).game_setup();
	int32_t v = rules.mp_base_time() + rules.mp_unit_time() * mp.most_idle_units() +
	            rules.mp_city_time() * mp.most_cities();
	if (turn_timer(c) == 0) v *= 2;
	else if (turn_timer(c) == 2) v = v / 4 * 3;
	v *= 2;
	if (game_type(c) == 2) v /= 2;
	return v;
}

// The animator's moves played (0x00468051..0x0046806f): the units' animations
// set, then the animator's end of its moves, its units collected and run.
void play_moves(rc::Cpu& c) {
	call(c, civ3_units_set_animations);
	const Animator animator = the_animator(c);
	direct<ui::animator_end_moves>(c, animator);
	direct<ui::animator_collect_units>(c, animator);
	direct<ui::animator_run>(c, animator);
}

} // namespace

void poll(rc::Cpu& c) {
	if (!multiplayer(c)) return;
	call(c, civ3_mp_layer_receive);
	if (host(c)) direct<host_poll>(c, the_mp_players(c));
	call_method(c, civ3_mp_game_poll, globals::mp_object);
	// The original's tail jump, with ecx still the network object.
	c.ecx = globals::mp_object;
	call(c, civ3_pump_messages_step);
}

void host_poll(rc::Cpu& c, MpPlayers self) {
	if (!host(c)) return;
	const MpObject mp = the_mp_object(c);
	if (game_type(c) == 1) {
		int32_t i = self.turn_player();
		if (self.turn_begun() == i || !mp.running()) return;
		if (i < 1) i = 0;
		for (; i <= 8; ++i) {
			if (!human(c, i) || !machine_at(c, slot_of(c, host_frame, i)) || mp.step() <= 0) continue;
			// The turn's begin, due a step later than a message's: the step
			// after the next two (0x00467e29).
			const TurnBeginMessage m(c, c.esp - host_frame);
			const int32_t step = mp.step();
			direct_at<message_make>(c, host_frame, m.head(), m.kind, u32(sizeof(TurnBeginMessage::Layout)), 0u,
			                        int32_t{to_all});
			m.player() = i;
			m.head().due_step() = u32(step + 3);
			call_at(c, host_frame, civ3_mp_message_send, {u32(slot_of(c, host_frame, i)), m.addr, guaranteed});
			method_at(c, host_frame, civ3_mp_send_step_delay, globals::mp_object, {u32(i)});
			self.turn_player() = i;
			self.turn_begun() = i;
			break;
		}
		if (i == 9 && mp.step() > 0) {
			send_step_to_all(c);
			self.turn_player() = 0;
		}
		return;
	}
	if (game_type(c) != 0 || !mp.running()) return;
	int32_t ended = 0;
	for (uint32_t k = 0; k < 9; ++k) {
		if (self.turn_ended()[k] ||
		    (Field<uint8_t>(c.mem, globals::mp_turn_done + k) && machine_count(c) != 1 && k != 1))
			++ended;
	}
	if (machine_count(c) != ended) return;
	send_step_to_all(c);
	for (uint32_t k = 0; k < 9; ++k) {
		self.turn_ended()[k] = 0;
		Field<uint8_t>(c.mem, globals::mp_turn_done + k) = 0;
	}
}

void host_go(rc::Cpu& c, MpPlayers self) {
	platform::process::debug_output(c, globals::str_go_received);
	self.gos() += 1;
	if (self.gos() == machine_count(c)) {
		const MpObject mp = the_mp_object(c);
		const int32_t step = mp.step(), player = screen_player(c);
		constexpr uint32_t frame = sizeof(GoReplyMessage::Layout);
		const GoReplyMessage m(c, c.esp - frame);
		direct_at<message_make>(c, frame, m.head(), m.kind, frame, 0u, int32_t{to_all});
		m.player() = player;
		m.step() = step;
		m.draw() = direct_at<random::draw>(c, frame, the_game(c).random(), 0x400u) & 0xffff;
		direct_at<send_message_to_all>(c, frame, mp, m.head());
		mp.clock_started() = platform::timer::milliseconds(c);
		if (mp.step() < 2) method_at(c, frame, civ3_mp_send_step, globals::mp_object, {0});
		if (game_type(c) == 2) {
			direct_at<queue_clear>(c, frame, mp.queue());
			direct_at<send_world>(c, frame, mp);
		} else if (mp.queue().head().get()) {
			direct_at<queue_clear>(c, frame, mp.queue());
		}
		direct_at<weigh_players>(c, frame, mp);
		mp.interval() = interval_of(c, mp);
		const int32_t now = mp.step();
		mp.progress_to() = now + 2 * direct_at<step_interval>(c, frame, mp, 0);
		mp.step() += 1;
	}
	play_moves(c);
}

void turn_end_received(rc::Cpu& c, MpPlayers self, MessageHead message) {
	if (Field<uint8_t>(c.mem, globals::mp_paused)) return;
	if (game_type(c) == 1) {
		self.turn_player() += 1;
		return;
	}
	if (game_type(c) != 0) return;
	// The player's byte, past the nine where the original's index takes it.
	const int32_t player = EndTurnMessage(c, message.addr).player();
	Field<uint8_t> ended(c.mem, self.turn_ended().addr + u32(player));
	if (ended) return;
	ended = 1;
	// The original's tail jump to the delay's send, its argument the player.
	call_method(c, civ3_mp_send_step_delay, globals::mp_object, {u32(player)});
}

void send_message_to_all(rc::Cpu& c, MpObject self, MessageHead message) {
	if (self.started() || sent_before_start(message.kind()))
		call(c, civ3_mp_message_send, {u32(to_all), message.addr, guaranteed});
}

void weigh_players(rc::Cpu& c, MpObject self) {
	if (self.weighed_step() == self.step()) return;
	self.weighed_step() = self.step();
	int32_t units[32] = {}, cities[32] = {};
	const IdList unit_list = the_unit_list(c);
	for (int32_t i = 0; i <= unit_list.last(); ++i) {
		const Unit u = find_unit(unit_list, i);
		if (u && u.state() == 0) ++units[u32(u.owner().get()) & 31];
	}
	const IdList city_list = the_city_list(c);
	for (int32_t i = 0; i <= city_list.last(); ++i)
		if (const City city = find_city(city_list, i)) ++cities[city.owner()];
	int32_t most_units = 0, most_cities = 0;
	for (uint32_t p = 0; p < 32; ++p) {
		if (!units[p] && !cities[p]) continue;
		if (most_units < units[p]) most_units = units[p];
		if (most_cities < cities[p]) most_cities = cities[p];
	}
	self.most_idle_units() = most_units;
	self.most_cities() = most_cities;
}

int32_t step_interval(rc::Cpu& c, MpObject self, int32_t) { return turn_timer(c) == -1 ? -1 : self.interval(); }

void send_world(rc::Cpu& c, MpObject self) {
	const NetQueue q = self.queue();
	q.cursor().set(q.head().get());
	bool has_step = false;
	if (direct<queue_current>(c, q)) {
		do {
			if (has_step) break;
			const MessageHead m(c, direct<queue_current>(c, q));
			if (m && m.kind() == MessageKind::step) has_step = true;
			direct<queue_next_of_kind>(c, q, MessageKind::step);
		} while (direct<queue_current>(c, q));
	}
	if (!has_step) call_method(c, civ3_mp_send_step, self.addr, {0});
	const IdList unit_list = the_unit_list(c);
	for (int32_t i = 0; i <= unit_list.last(); ++i) {
		const Unit u = find_unit(unit_list, i);
		// And not the unit of 0x0046f7d0, which holds none (it answers 0).
		if (!u || !human(c, u.owner())) continue;
		call_method(c, u.state() == 0 ? civ3_mp_send_unit_moved : civ3_mp_send_unit, self.addr, {u.addr, 0});
	}
	const IdList city_list = the_city_list(c);
	for (int32_t i = 0; i <= city_list.last(); ++i) {
		const City city = find_city(city_list, i);
		if (city && human(c, city.owner())) call_method(c, civ3_mp_send_city, self.addr, {u32(city.id()), 0});
	}
}

} // namespace civ3::net

CIV3_ADAPTER(mp_poll, civ3::net::poll);
CIV3_ADAPTER(mp_host_poll, civ3::net::host_poll);
CIV3_ADAPTER(mp_host_go, civ3::net::host_go);
CIV3_ADAPTER(mp_turn_end_received, civ3::net::turn_end_received);
CIV3_ADAPTER(mp_send_to_all, civ3::net::send_message_to_all);
CIV3_ADAPTER(mp_weigh_players, civ3::net::weigh_players);
CIV3_ADAPTER(mp_step_interval, civ3::net::step_interval);
CIV3_ADAPTER(mp_send_world, civ3::net::send_world);
