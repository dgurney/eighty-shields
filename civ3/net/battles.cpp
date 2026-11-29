// The network game's battles and animations of the poll
// (civ3/include/civ3/net/battles.h).
//
// The messages these functions make are made in their frames, where the
// original's `sub esp` puts them, and their calls go below them.

#include "civ3/engine/window_state.h"
#include "civ3/net/state.h"
#include "civ3/engine/state.h"
#include "civ3/net/screen_views.h"
#include "civ3/game/clamp.h"
#include "civ3/net/layer_globals.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/game/scenario.h"
#include "civ3/source_literals.h"
#include "civ3/net/battles.h"
#include "civ3/net/multiplayer.h"

#include "civ3/engine/animation.h"
#include "civ3/game/animation_queue.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/fighter.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map_queries.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/unit.h"
#include "civ3/net/poll.h"
#include "civ3/net/senders.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/main_screen.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

namespace civ3::net {

namespace {

// The most hit points and move points that the checks count (clamp_int's
// bound).
constexpr int32_t most_points = 9999;

// Whether this machine is the session's host (0x0047b550, the network
// interface's jump to is_multiplayer_host), `depth` below the entry esp.

// Whether a person plays the player: its id's bit of the game's human players.
bool human(int32_t owner) {
	const int32_t id = player(owner).id();
	return (the_game().human_players() >> (static_cast<uint32_t>(id) & 31) & 1) != 0;
}

// The unit's hit points left, unclamped.
int32_t hit_points(Unit u) {
	return units::max_hit_points(u) - u.damage();
}

// The other unit of the unit's network battle (unit_opponent, inlined), and
// the end of its part in it (unit_opponent_set's none).
Unit opponent(Unit u) { return find_unit(the_unit_list(), u.opponent()); }
void forget_opponent(Unit u) { u.opponent() = -1; }

// The animation's next kind (method_set_dword_at_8 on the unit's animation,
// inlined): 1 [guess: the battle's end].
constexpr int32_t battle_over = 1;
void set_kind(Unit u, int32_t kind) { u.animation().queued_kind() = kind; }

// The byte of the battle tiles' buffer (mp_object's battle_tiles) of a place:
// one a pair of tiles, by half the map's width.
uint32_t battle_tile(int32_t x, int32_t y) {
	const Map map = the_map();
	return (static_cast<uint32_t>(map.width() >> 1) * static_cast<uint32_t>(y) + ((static_cast<uint32_t>(x) & 0xffff) >> 1)) & 0xffff;
}

// mp_fight's frame: the tile's holders toward the attack at 0xa8 below the
// entry esp and those of a war's confirmation at 0x14, its messages at 0x58
// and 0x94, and the calls below 0xc4.

// A dead unit's death sent to the others where this machine plays it: its
// owner is the screen player, or on the host an AI. The original's first
// such message goes through mp_send_to_all of the network object, its second
// through the inlined test.
void send_death(int32_t id, bool inlined) {
	const Unit v = find_unit(the_unit_list(), id);
	if (!v) return;
	if (v.owner() != civ3::screen_player().get() && (!civ3::net::is_multiplayer_host() || human(v.owner()))) return;
	civ3::storage_t<DespawnMessage> m_storage{};
	const DespawnMessage m = civ3::local_view<DespawnMessage>(m_storage);
	message_make(m.head(), m.kind, static_cast<uint32_t>(sizeof(DespawnMessage::Layout)), 0u, int32_t{to_all});
	m.unit() = id;
	m.player() = 0;
	m.count_loss() = 0;
	m.lose_aircraft_passengers() = 0;
	m.keep_landmass() = 0;
	m.keep_landmass_too() = 0;
	if (inlined) send_to_all(the_mp_object(), m.head());
	else send_message_to_all(the_mp_object(), m.head());
}

// The battle of the waiting attacker `u`, where it may be fought this round.
// Whether its tiles were marked.
bool fight_one(MpObject self, Unit u) {
	if (civ3::clamp_int(hit_points(u), 0, most_points) == 0) return false;
	const Map map = the_map();
	if (map::in_bounds(map, u.x().get(), u.y().get()) && opponent(u)) {
		const Unit o = opponent(u);
		if (!map::in_bounds(map, o.x().get(), o.y().get())) return false;
	}
	self.fighting() = 1;
	civ3::storage_t<TileHolders> target_storage{};
	const TileHolders target = civ3::local_view<TileHolders>(target_storage);
	units::holders_toward(u, u.attack_direction().get(), target.ptr().as<TileHolders>());
	const MainScreen screen = the_main_screen();
	if (u == civ3::the_main_screen().current_unit().get()) ui::main_screen_select_unit(screen, Unit::none(), 0u);
	const gaddr<Unit> current = civ3::the_main_screen().current_unit().get();
	if (opponent(u) == current) ui::main_screen_select_unit(screen, Unit::none(), 0u);
	if (!self.battle_tiles().get()) return false;
	const uint32_t at = battle_tile(u.x(), u.y());
	if (self.battle_tiles()[at].get()) return false;
	if (Bytes(self.battle_tiles()).at<uint8_t>(battle_tile(target.x(), target.y())).get()) return false;
	self.battle_tiles()[at].set(1);
	Bytes(self.battle_tiles()).at<uint8_t>(battle_tile(target.x(), target.y())) = 1;
	if (!fighter::fight(the_fighter(), u, u.attack_direction().get(), Unit{0})) return true;
	set_kind(u, battle_over);
	if (opponent(u)) set_kind(opponent(u), battle_over);
	const int32_t won = units::after_win(u, target.x().get(), target.y().get(), target.holder().get());
	if (won == 2) {
		// The unit stays where it fought from, on the map, and the tile it
		// won toward is another: the host moves it in.
		const int32_t x = u.x(), y = u.y();
		if (x >= 0 && x < map.width() && y >= 0 && y < map.height() && (x != target.x() || y != target.y())) {
			const City city = map::city_at(target.x().get(), target.y().get());
			if (city) self.city_flags()[city.id()] = 0;
			if (civ3::net::is_multiplayer_host()) {
				const int32_t direction = u.attack_direction();
				const int32_t used = u.moves_used();
				if (civ3::clamp_int(units::max_move_points(u) - used, 0, most_points) != 0) {
					bool go = true;
					// Into a tile of a player at peace, only with the war
					// confirmed.
					if (units::can_move_to_adjacent_tile(u, direction, false) == 9) {
						civ3::storage_t<TileHolders> there_storage{};
						const TileHolders there = civ3::local_view<TileHolders>(there_storage);
						units::holders_toward(u, direction, there.ptr().as<TileHolders>());
						go = units::confirm_war(u, there.holder().get(), true);
					}
					if (go) {
						civ3::storage_t<CaptureMessage> m_storage{};
						const CaptureMessage m = civ3::local_view<CaptureMessage>(m_storage);
						const int32_t player = civ3::screen_player().get();
						message_make(m.head(), m.kind, static_cast<uint32_t>(sizeof(CaptureMessage::Layout)), 0u, int32_t{to_all});
						m.player() = player;
						m.unit() = u.id();
						m.direction() = direction;
						m.x() = u.x().get();
						m.y() = u.y().get();
						send_message_to_all(self, m.head());
					}
				}
			}
		}
	} else if (won == 3) {
		u.moves_used() += static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario().rules().road_movement_rate().get()));
	}
	if (opponent(u)) {
		set_kind(opponent(u), battle_over);
		forget_opponent(opponent(u));
		units::set_network_ready(opponent(u), true);
	}
	set_kind(u, battle_over);
	forget_opponent(u);
	units::set_network_ready(u, true);
	return true;
}

// Whether the attack of `u` is over: the unit ready or dead, or its opponent
// so.
bool attack_over(Unit u) {
	if (u.network_ready() || hit_points(u) <= 0) return true;
	if (!opponent(u)) return false;
	const Unit o = opponent(u);
	return o.network_ready() || hit_points(o) <= 0;
}

// The end of the over attack of `u`: both units out of the battle and ready,
// the living sent as moved, the dead as despawned.
void end_attack(MpObject self, Unit u) {
	const Unit o = opponent(u);
	if (opponent(u)) {
		forget_opponent(opponent(u));
		units::set_network_ready(opponent(u), true);
	}
	forget_opponent(u);
	units::set_network_ready(u, true);
	if (hit_points(u) > 0) {
		send_unit_moved(self, u, 0);
		forget_opponent(u);
		units::set_network_ready(u, true);
	}
	if (o && hit_points(o) > 0) {
		send_unit_moved(self, o, 0);
		forget_opponent(o);
		units::set_network_ready(o, true);
	}
	if (hit_points(u) <= 0) send_death(u.id(), false);
	if (o && hit_points(o) <= 0) send_death(o.id(), true);
}

// The node taken off the list and deleted (its slot 0, the scalar deleting
// destructor).
void remove_node(UnitIdList list, UnitIdNode node) {
	const UnitIdNode prev = *node.prev(), next = *node.next();
	if (!prev) {
		if (!next) {
			list.first() = 0;
			list.last() = 0;
		} else {
			next.prev() = 0;
			list.first() = next;
		}
	} else if (!next) {
		prev.next() = 0;
		list.last() = prev;
	} else {
		prev.next() = next;
		next.prev() = prev;
	}
	node.delete_node(1);
	list.count() -= 1;
}

// mp_play_animations' frame: its messages, by the case that makes them, and
// the holders and the neighbour's offsets that its callees fill, all below
// the entry esp; the calls below 0x2d4.

// The unit's attack's animation toward a direction of its own, and the
// animations of the kinds that hide the unit's other drawing while they play
// (animating, unknown_1dc) [what: 12].
constexpr int32_t kind_12 = 12;
// The command that an action 4's message sends [what: 0x10000008].
constexpr uint32_t action_4_command = 0x10000008;
constexpr int32_t facing_down = 3;

// A queued animation's own message kinds: a unit's order (0x0047a990's), a
// defensive bombard's, an interception's and an airdrop's (inlined).
struct OrderMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t unit;                      // 0x30
	int32_t by;                        // 0x34
	int32_t facing;                    // 0x38
	uint8_t flag;                      // 0x3c
	uint8_t pad3d[3];
	int32_t x;                         // 0x40
	int32_t y;                         // 0x44
};
static_assert(sizeof(OrderMessageLayout) == 0x48);
struct OrderMessage : View<OrderMessage, OrderMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, unit, by, facing, flag, x, y)
	static constexpr MessageKind kind = MessageKind::unit_order;
};

struct PairMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t unit;                      // 0x30
	int32_t other;                     // 0x34
};
static_assert(sizeof(PairMessageLayout) == 0x38);
struct PairMessage : View<PairMessage, PairMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, unit, other)
};

struct CommandMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t player;                    // 0x30
	int32_t unit;                      // 0x34
	uint32_t command;                  // 0x38
	int32_t x;                         // 0x3c
	int32_t y;                         // 0x40
};
static_assert(sizeof(CommandMessageLayout) == 0x44);
struct CommandMessage : View<CommandMessage, CommandMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, player, unit, command, x, y)
	static constexpr MessageKind kind = MessageKind::unit_command;
};

struct InterceptedMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t unit;                      // 0x30
	int32_t other;                     // 0x34
	int32_t x;                         // 0x38
	int32_t y;                         // 0x3c
	uint8_t flag;                      // 0x40
	uint8_t pad41[3];
};
static_assert(sizeof(InterceptedMessageLayout) == 0x44);
struct InterceptedMessage : View<InterceptedMessage, InterceptedMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, unit, other, x, y, flag)
	static constexpr MessageKind kind = MessageKind::intercepted;
};

struct AirdropMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t unit;                      // 0x30
	int32_t x;                         // 0x34
	int32_t y;                         // 0x38
	uint8_t flag;                      // 0x3c
	uint8_t pad3d[3];
};
static_assert(sizeof(AirdropMessageLayout) == 0x40);
struct AirdropMessage : View<AirdropMessage, AirdropMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, unit, x, y, flag)
	static constexpr MessageKind kind = MessageKind::airdrop;
};

// A death's message (0x0047aa60, inlined) of the unit, `at` below the entry
// esp, sent through mp_send_to_all.
void send_despawn(MpObject self, int32_t id, int32_t player, uint8_t flag_1) {
	DespawnMessage::Layout storage{};
	const DespawnMessage m = make_message<DespawnMessage>(storage);
	m.unit() = id;
	m.player() = player;
	m.count_loss() = 0;
	m.lose_aircraft_passengers() = flag_1;
	m.keep_landmass() = 0;
	m.keep_landmass_too() = 0;
	send_message_to_all(self, m.head());
}

bool window_open(Window window) { return civ3::engine::window_shown(window) != 0; }

// The direction of an offset, whose callee at 0x004066e0 takes two stack
// arguments.
int32_t direction_of(int32_t dx, int32_t dy) {
	return map::direction(dx, dy);
}

// Whether this machine plays the unit's owner: it is the screen player, or on
// the host an AI's (the human bit first, as the original tests it).
bool plays(Unit u) {
	return u.owner() == civ3::screen_player().get() || (!human(u.owner()) && civ3::net::is_multiplayer_host());
}

// The state of the two queues' walk that its entries share: the other unit
// of an action 3 or 6, which the original keeps in a local of its frame from
// one entry to the next (0x0046c19a, 0x0046c274, 0x0046c651).
struct Walk {
		MpObject self;
	mp::Queues q;
	IdList units;
	Unit other{0};
	bool other_set = false;

	Unit unit(int32_t id) const { return find_unit(units, id); }
	void set_other(Unit o) {
		other = o;
		other_set = true;
	}

	void play(uint32_t a);
	void after(uint32_t a, Unit u);
	void move(uint32_t m);
	void clear(uint32_t a);
	void clear_move(uint32_t m);
};

void Walk::clear(uint32_t a) {
	q.unit()[a] = -1;
	q.kind()[a] = 0;
	q.player()[a] = -1;
	q.played()[a] = 0;
	q.flag_b()[a] = 0;
	q.action()[a] = -1;
	q.by()[a] = -1;
	q.facing()[a] = -1;
	q.byte_38268()[a] = 0;
	q.time()[a] = 0;
	q.started()[a] = 0;
}

void Walk::clear_move(uint32_t m) {
	q.move_unit()[m] = -1;
	q.move_x()[m] = -1;
	q.move_y()[m] = -1;
	q.move_step()[m] = 0;
	q.move_follow()[m] = 0;
	q.move_fast()[m] = 0;
	q.move_done()[m] = 0;
	q.move_time()[m] = 0;
	q.move_started()[m] = 0;
}

// The animation entry `a`: played once, its unit's first.
void Walk::play(uint32_t a) {
	const int32_t id = q.unit()[a];
	if (id == -1 || q.played()[a]) return;
	for (uint32_t k = 0; k < a; ++k)
		if (q.unit()[k] == id) return;
	const Unit u = unit(id);
	q.started()[a] = 1;
	if (u) {
		const int32_t kind = q.kind()[a];
		if (kind == kind_12 || kind == Animation::fortify) {
			animating() = 1;
			u.unknown_1dc() = 1;
		}
		q.played()[a] = 1;
		const int32_t action = q.action()[a];
		const bool attack_like = action == 1 || action == 3 || action == 4 || action == 5 || action == 9 ||
		                         action == 6 || action == 7 || action == 8;
		if (attack_like) {
			if (!window_open(the_city_form().as<Window>()) && !window_open(the_advisors().as<Window>()) &&
			    !units::has_ability(u, int32_t{biq::UnitType::nuclear}) &&
			    !units::has_ability(u, int32_t{biq::UnitType::cruise_missile})) {
				u.unknown_1dc() = 1;
				switch (q.action()[a]) {
				case 1: {
					const int32_t dx = q.by()[a] - u.x(), dy = q.facing()[a] - u.y();
					units::play_attack_animation(u, direction_of(dx, dy));
					u.unknown_1dc() = 0;
					break;
				}
				case 3: {
					const Unit o = unit(q.by()[a]);
					set_other(o);
					if (o) {
						const int32_t dx = o.x() - u.x(), dy = o.y() - u.y();
						units::play_attack_animation(u, direction_of(dx, dy));
					}
					u.unknown_1dc() = 0;
					break;
				}
				case 4:
					units::play_attack_animation(u, facing_down);
					u.unknown_1dc() = 0;
					break;
				case 5:
				case 9:
					if (u.owner() == civ3::screen_player().get())
						ui::main_screen_map_message(the_main_screen(), q.by()[a].get(), q.facing()[a].get(), gaddr<const char>(q.action()[a] == 5 ? ::civ3::source_literals::str_air_sam_intercepted.ptr()
						                                         : ::civ3::source_literals::str_air_flak_intercepted.ptr()), 0);
					break;
				case 6: set_other(unit(q.other()[a])); break;
				default: break;
				}
			}
		} else if (!window_open(the_city_form().as<Window>()) && !window_open(the_advisors().as<Window>())) {
			ui::animator_play_unit(the_animator(), u, q.kind()[a].get(), uint8_t{0});
		}
		after(a, u);
	}
	clear(a);
}

// An animation's end: the unit's drawing back, a fortifying's run, and what
// the other machines are sent, where this one plays the unit.
void Walk::after(uint32_t a, Unit u) {
	civ3::storage_t<TileHolders> there_storage{};
	const int32_t kind = q.kind()[a];
	if (kind == kind_12 || kind == Animation::fortify || q.action()[a] == 1) {
		u.unknown_1dc() = 0;
		animating() = 0;
	}
	if (q.flag_b()[a] && q.kind()[a] != kind_12 && q.action()[a] != 6) {
		set_kind(u, battle_over);
		ui::animator_run(the_animator());
		animating() = 0;
	}
	if (q.player()[a] != -1 && plays(u)) {
		const int32_t player = q.player()[a], id = u.id();
		const Unit v = unit(id);
		if (v && (v.owner() == civ3::screen_player().get() ||
		          (civ3::net::is_multiplayer_host() &&
		           !(civ3::players::is_human(civ3::player(v.owner())) & 0xff))))
			send_despawn(self, id, player, 0);
	}
	if (q.unit()[a] == -1 || !plays(u)) return;
	switch (q.action()[a]) {
	case 0:
		if (self.steps_since_reset() > 3) send_build_city(self, u);
		else set_kind(u, battle_over);
		break;
	case 1: {
		const int32_t id = u.id();
		const int32_t y = unit(id).y();
		const int32_t x = Unit(id_list::object(the_unit_list(), id).as<Unit>()).x();
		OrderMessage::Layout storage{};
		const OrderMessage m = make_message<OrderMessage>(storage);
		m.unit() = id;
		m.by() = q.by()[a];
		m.facing() = q.facing()[a];
		m.flag() = q.byte_38268()[a];
		m.x() = x;
		m.y() = y;
		send_message_to_all(self, m.head());
		break;
	}
	case 2: {
		const Unit o = unit(q.by()[a]);
		if (!o) break;
		const int32_t direction = q.facing()[a];
		const int32_t used = o.moves_used();
		if (civ3::clamp_int(units::max_move_points(o) - used, 0, most_points) == 0) break;
		if (units::can_move_to_adjacent_tile(o, direction, false) == 9) {
			const TileHolders there = civ3::local_view<TileHolders>(there_storage);
			units::holders_toward(o, direction, there.ptr().as<TileHolders>());
			if (!units::confirm_war(o, there.holder().get(), true)) break;
		}
		const int32_t player = civ3::screen_player().get();
		CaptureMessage::Layout storage{};
		const CaptureMessage m = make_message<CaptureMessage>(storage);
		m.player() = player;
		m.unit() = o.id();
		m.direction() = direction;
		m.x() = o.x();
		m.y() = o.y();
		send_message_to_all(self, m.head());
		break;
	}
	case 3: {
		const Unit o = unit(q.by()[a]);
		set_other(o);
		if (hit_points(u) <= 0 || !o || hit_points(o) <= 0) break;
		PairMessage::Layout storage{};
		const PairMessage m = make_message<PairMessage>(storage, MessageKind::defensive_bombard);
		m.unit() = u.id();
		m.other() = o.id();
		send_message_to_all(self, m.head());
		break;
	}
	case 4: {
		const int32_t player = civ3::screen_player().get();
		CommandMessage::Layout storage{};
		const CommandMessage m = make_message<CommandMessage>(storage);
		m.player() = player;
		m.unit() = u.id();
		m.command() = action_4_command;
		m.x() = u.x();
		m.y() = u.y();
		send_to_all(self, m.head());
		break;
	}
	case 5:
	case 9: {
		const Unit v = unit(u.id());
		if (v && (v.owner() == civ3::screen_player().get() || (civ3::net::is_multiplayer_host() && !human(v.owner()))))
			send_despawn(self, u.id(), 0, 1);
		break;
	}
	case 6: {
		// The other unit's id, from the local that the walk's last look-up
		// set (0x0046c8a8, 0x0046c8bf): where that look-up found no unit
		// (0x0046c19a, 0x0046c27a, 0x0046c64d) it is 0, and the read at its
		// 0x20 faults as the original's does (a bug kept). Where no look-up
		// of this call set it, the original reads its frame's unset local;
		// the rewrite takes the entry's own other unit, or -1 for none.
		int32_t other_id;
		if (other_set) {
			other_id = other.id().get();
		} else {
			const Unit own = unit(q.other()[a]);
			other_id = own ? own.id().get() : -1;
		}
		InterceptedMessage::Layout storage{};
		const InterceptedMessage m = make_message<InterceptedMessage>(storage);
		m.unit() = u.id();
		m.other() = other_id;
		m.x() = q.by()[a];
		m.y() = q.facing()[a];
		m.flag() = q.flag_b()[a];
		send_to_all(self, m.head());
		break;
	}
	case 7:
	case 8: {
		AirdropMessage::Layout storage{};
		const AirdropMessage m = make_message<AirdropMessage>(storage);
		m.unit() = u.id();
		m.x() = q.by()[a];
		m.y() = q.facing()[a];
		m.flag() = q.action()[a] == 7 ? 1 : 0;
		send_to_all(self, m.head());
		break;
	}
	default: break;
	}
}

// The move entry `m`: played once, its unit put at the tile it moves to.
void Walk::move(uint32_t m) {
	civ3::storage_t<int32_t> dx_storage{};
	civ3::storage_t<int32_t> dy_storage{};
	const int32_t id = q.move_unit()[m];
	if (id == -1 || q.move_done()[m]) return;
	for (uint32_t k = 0; k < m; ++k)
		if (q.move_unit()[k] == id) return;
	const Unit u = unit(id);
	q.move_started()[m] = 1;
	if (u) {
		q.move_done()[m] = 1;
		// The original passes the queued bytes as full stack words.
		units::animate_move(u, q.move_x()[m], q.move_y()[m], q.move_step()[m], q.move_follow()[m], q.move_fast()[m]);
		if (q.move_unit()[m] != -1) {
			const Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage), dy = civ3::local_view<int32_t>(dy_storage);
			map::neighbor_offset(q.move_step()[m].get(), dx.ptr(), dy.ptr());
			const Map map = the_map();
			int32_t x = static_cast<int32_t>(static_cast<uint32_t>(q.move_x()[m]) + static_cast<uint32_t>(dx.get()));
			if (map.wrap_flags() & Map::wraps_x) {
				if (x < 0) x = static_cast<int32_t>(static_cast<uint32_t>(map.width()) + static_cast<uint32_t>(x));
				else if (x >= map.width()) x = x - map.width();
			}
			int32_t y = static_cast<int32_t>(static_cast<uint32_t>(q.move_y()[m]) + static_cast<uint32_t>(dy.get()));
			if (map.wrap_flags() & Map::wraps_y) {
				if (y < 0) y = static_cast<int32_t>(static_cast<uint32_t>(y) + static_cast<uint32_t>(map.height()));
				else if (y >= map.height()) y = y - map.height();
			}
			const int32_t py = static_cast<int32_t>(static_cast<uint32_t>(y) << 6) / 2, px = static_cast<int32_t>(static_cast<uint32_t>(x) << 7) / 2;
			engine::animation_set_position(u.animation(), px, py);
			animations::set_target(u.animation(), px, py);
			if (units::has_ability(u, int32_t{biq::UnitType::army})) {
				const int32_t top = u.army_top_defender();
				if (top != -1) {
					const Unit d = unit(top);
					if (d) {
						animations::set_target(d.animation(), px, py);
						set_kind(d, battle_over);
					}
				}
			}
		}
	}
	clear_move(m);
	if (!u) return;
	for (uint32_t i = 0; i < mp::queue_entries; ++i)
		if (q.move_unit()[i] == u.id() || q.unit()[i] == u.id()) return;
	const Animation an = u.animation();
	const bool centred = an.x() == static_cast<int32_t>(static_cast<uint32_t>(u.x()) << 7) / 2 + 0x40 &&
	                     an.y() == static_cast<int32_t>(static_cast<uint32_t>(u.y()) << 6) / 2 + 0x20;
	if (!centred || (an.queued_kind() != Animation::idle && an.queued_kind() != 0))
		units::animate_battle_move(u, u.x().get(), u.y().get(), 1, 1);
}

} // namespace

void play_animations(MpObject self) {
	self.animating() = 1;
	const UnitIdList attacks = self.attacks();
	const auto modal = [&] { return engine::window_system().modal_count() != 0; };
	if (!modal() && attacks.count() == 0) ui::main_screen_mp_tick(the_main_screen());
	if (attacks.count() != 0) ui::animator_run(the_animator());
	if (!modal()) civ3::ui::main_screen_edge_scroll(civ3::the_main_screen());
	Walk w{self, self.animation_queues(), the_unit_list()};
	const mp::Queues q = w.q;
	uint32_t last_move = 0, last = 0;
	for (uint32_t i = 0; i < mp::queue_entries; ++i) {
		if (q.move_time()[i]) last_move = i;
		if (q.time()[i]) last = i;
	}
	uint32_t a = 0, m = 0;
	q.moves_changed() = 0;
	for (;;) {
		if (m >= mp::queue_entries || (m > last_move && a > last)) break;
		const uint32_t move_time = q.move_time()[m];
		if (a > last || (q.time()[a] >= move_time && move_time != 0)) w.move(m++);
		else w.play(a++);
		if (q.moves_changed()) {
			a = m = 0;
			q.moves_changed() = 0;
			continue;
		}
		if (a >= mp::queue_entries) break;
	}
	self.animating() = 0;
}

bool fight_attacks(MpObject self, bool again) {
	bool fought = false;
	if (self.fought() && !again) return false;
	if (!self.battle_tiles().get() || self.animating()) return true;
	const gaddr<uint8_t> tiles = self.battle_tiles().get();
	const uint32_t n = the_map().tile_count();
	Bytes(tiles).fill(0, n);
	const UnitIdList list = self.attacks();
	const IdList units = the_unit_list();
	for (UnitIdNode at = *list.first(); at; at = *at.next()) {
		const Unit u = find_unit(units, at.id());
		if (u && fight_one(self, u)) fought = true;
	}
	for (UnitIdNode at = *list.first(); at;) {
		const UnitIdNode node = at;
		const Unit u = find_unit(units, node.id());
		if (u && !attack_over(u)) {
			at = *node.next();
			continue;
		}
		if (u) end_attack(self, u);
		at = *node.next();
		remove_node(list, node);
	}
	self.fighting() = 0;
	self.fought() = 1;
	return fought;
}

} // namespace civ3::net

