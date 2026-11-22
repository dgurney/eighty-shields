// The network game's battles and animations of the poll
// (civ3/include/civ3/net/battles.h).
//
// The messages these functions make are made in their frames, where the
// original's `sub esp` puts them, and their calls go below them.

#include "civ3/net/battles.h"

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
#include "civ3/ui/animator.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/main_screen.h"

CIV3_HAND_WRITTEN(is_multiplayer_host);
CIV3_HAND_WRITTEN(clamp_int);
CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(main_screen_edge_scroll);
CIV3_HAND_WRITTEN(animation_set_position);
CIV3_HAND_WRITTEN(player_is_human);
CIV3_HAND_WRITTEN(unit_animate_move);

namespace civ3::net {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
int32_t screen_player(const rc::Cpu& c) { return static_cast<int32_t>(rc::rd32(c.mem, globals::screen_player)); }

// The most hit points and move points that the checks count (clamp_int's
// bound).
constexpr int32_t most_points = 9999;

// Whether this machine is the session's host (0x0047b550, the network
// interface's jump to is_multiplayer_host), `depth` below the entry esp.
bool host(rc::Cpu& c, uint32_t depth) {
	return static_cast<uint8_t>(method_at(c, depth, civ3_is_multiplayer_host, globals::mp_host)) != 0;
}

// Whether a person plays the player: its id's bit of the game's human players.
bool human(const rc::Cpu& c, int32_t owner) {
	const int32_t id = player(c, u32(owner)).id();
	return (the_game(c).human_players() >> (u32(id) & 31) & 1) != 0;
}

int32_t clamped(rc::Cpu& c, uint32_t depth, int32_t v) {
	return static_cast<int32_t>(call_at(c, depth, civ3_clamp_int, {u32(v), 0, u32(most_points)}));
}

// The unit's hit points left, unclamped.
int32_t hit_points(rc::Cpu& c, uint32_t depth, Unit u) {
	return minus(direct_at<units::max_hit_points>(c, depth, u), u.damage());
}

// The other unit of the unit's network battle (unit_opponent, inlined), and
// the end of its part in it (unit_opponent_set's none).
Unit opponent(const rc::Cpu& c, Unit u) { return find_unit(the_unit_list(c), u.opponent()); }
void forget_opponent(Unit u) { u.opponent() = -1; }

// The animation's next kind (method_set_dword_at_8 on the unit's animation,
// inlined): 1 [guess: the battle's end].
constexpr int32_t battle_over = 1;
void set_kind(Unit u, int32_t kind) { u.animation().queued_kind() = kind; }

// The byte of the battle tiles' buffer (mp_object's battle_tiles) of a place:
// one a pair of tiles, by half the map's width.
uint32_t battle_tile(const rc::Cpu& c, int32_t x, int32_t y) {
	const Map map = the_map(c);
	return (u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xffff) >> 1)) & 0xffff;
}

// mp_fight's frame: the tile's holders toward the attack at 0xa8 below the
// entry esp and those of a war's confirmation at 0x14, its messages at 0x58
// and 0x94, and the calls below 0xc4.
constexpr uint32_t fight_depth = 0xc4, holders_at = 0xa8, war_holders_at = 0x14, message_at = 0x58,
                   second_message_at = 0x94;

// A dead unit's death sent to the others where this machine plays it: its
// owner is the screen player, or on the host an AI. The original's first
// such message goes through mp_send_to_all of the network object, its second
// through the inlined test.
void send_death(rc::Cpu& c, int32_t id, bool inlined) {
	const Unit v = find_unit(the_unit_list(c), id);
	if (!v) return;
	if (v.owner() != screen_player(c) && (!host(c, fight_depth) || human(c, v.owner()))) return;
	const DespawnMessage m(c, c.esp - (inlined ? second_message_at : message_at));
	direct_at<message_make>(c, fight_depth, m.head(), m.kind, u32(sizeof(DespawnMessage::Layout)), 0u,
	                        int32_t{to_all});
	m.unit() = id;
	m.player() = 0;
	m.count_loss() = 0;
	m.lose_aircraft_passengers() = 0;
	m.keep_landmass() = 0;
	m.keep_landmass_too() = 0;
	if (inlined) send_to_all(c, fight_depth, the_mp_object(c), m.head());
	else direct_at<send_message_to_all>(c, fight_depth, the_mp_object(c), m.head());
}

// The battle of the waiting attacker `u`, where it may be fought this round.
// Whether its tiles were marked.
bool fight_one(rc::Cpu& c, MpObject self, Unit u) {
	const uint32_t depth = fight_depth;
	if (clamped(c, depth, hit_points(c, depth, u)) == 0) return false;
	const Map map = the_map(c);
	if (direct_at<map::in_bounds>(c, depth, map, u.x().get(), u.y().get()) && opponent(c, u)) {
		const Unit o = opponent(c, u);
		if (!direct_at<map::in_bounds>(c, depth, map, o.x().get(), o.y().get())) return false;
	}
	self.fighting() = 1;
	const TileHolders target(c, c.esp - holders_at);
	direct_at<units::holders_toward>(c, depth, u, u.unknown_230().get(), gaddr<TileHolders>(target.addr));
	const MainScreen screen = the_main_screen(c);
	if (u.addr == rc::rd32(c.mem, globals::current_unit)) direct_at<ui::main_screen_select_unit>(c, depth, screen, 0u, 0u);
	const uint32_t current = rc::rd32(c.mem, globals::current_unit);
	if (opponent(c, u).addr == current) direct_at<ui::main_screen_select_unit>(c, depth, screen, 0u, 0u);
	if (!self.battle_tiles().get()) return false;
	const uint32_t at = battle_tile(c, u.x(), u.y());
	if (rc::rd8(c.mem, self.battle_tiles().get() + at)) return false;
	if (rc::rd8(c.mem, self.battle_tiles().get() + battle_tile(c, target.x(), target.y()))) return false;
	rc::wr8(c.mem, self.battle_tiles().get() + at, 1);
	rc::wr8(c.mem, self.battle_tiles().get() + battle_tile(c, target.x(), target.y()), 1);
	if (!direct_at<fighter::fight>(c, depth, the_fighter(c), u, u.unknown_230().get(), Unit{c, 0})) return true;
	set_kind(u, battle_over);
	if (opponent(c, u)) set_kind(opponent(c, u), battle_over);
	const int32_t won = direct_at<units::after_win>(c, depth, u, target.x().get(), target.y().get(), target.holder().get());
	if (won == 2) {
		// The unit stays where it fought from, on the map, and the tile it
		// won toward is another: the host moves it in.
		const int32_t x = u.x(), y = u.y();
		if (x >= 0 && x < map.width() && y >= 0 && y < map.height() && (x != target.x() || y != target.y())) {
			const City city = direct_at<map::city_at>(c, depth, target.x().get(), target.y().get());
			if (city) Field<uint8_t>(c.mem, self.addr + MpObject::city_flags_at + u32(city.id())) = 0;
			if (host(c, depth)) {
				const int32_t direction = u.unknown_230();
				const int32_t used = u.moves_used();
				if (clamped(c, depth, minus(direct_at<units::max_move_points>(c, depth, u), used)) != 0) {
					bool go = true;
					// Into a tile of a player at peace, only with the war
					// confirmed.
					if (direct_at<units::can_move_to_adjacent_tile>(c, depth, u, direction, false) == 9) {
						const TileHolders there(c, c.esp - war_holders_at);
						direct_at<units::holders_toward>(c, depth, u, direction, gaddr<TileHolders>(there.addr));
						go = direct_at<units::confirm_war>(c, depth, u, there.holder().get(), true);
					}
					if (go) {
						const CaptureMessage m(c, c.esp - message_at);
						const int32_t player = screen_player(c);
						direct_at<message_make>(c, depth, m.head(), m.kind, u32(sizeof(CaptureMessage::Layout)), 0u,
						                        int32_t{to_all});
						m.player() = player;
						m.unit() = u.id();
						m.direction() = direction;
						m.x() = u.x().get();
						m.y() = u.y().get();
						direct_at<send_message_to_all>(c, depth, self, m.head());
					}
				}
			}
		}
	} else if (won == 3) {
		u.moves_used() += static_cast<int32_t>(rc::rd32(c.mem, globals::scenario_road_movement_rate));
	}
	if (opponent(c, u)) {
		set_kind(opponent(c, u), battle_over);
		forget_opponent(opponent(c, u));
		direct_at<units::set_network_ready>(c, depth, opponent(c, u), true);
	}
	set_kind(u, battle_over);
	forget_opponent(u);
	direct_at<units::set_network_ready>(c, depth, u, true);
	return true;
}

// Whether the attack of `u` is over: the unit ready or dead, or its opponent
// so.
bool attack_over(rc::Cpu& c, Unit u) {
	const uint32_t depth = fight_depth;
	if (u.network_ready() || hit_points(c, depth, u) <= 0) return true;
	if (!opponent(c, u)) return false;
	const Unit o = opponent(c, u);
	return o.network_ready() || hit_points(c, depth, o) <= 0;
}

// The end of the over attack of `u`: both units out of the battle and ready,
// the living sent as moved, the dead as despawned.
void end_attack(rc::Cpu& c, MpObject self, Unit u) {
	const uint32_t depth = fight_depth;
	const Unit o = opponent(c, u);
	if (opponent(c, u)) {
		forget_opponent(opponent(c, u));
		direct_at<units::set_network_ready>(c, depth, opponent(c, u), true);
	}
	forget_opponent(u);
	direct_at<units::set_network_ready>(c, depth, u, true);
	if (hit_points(c, depth, u) > 0) {
		direct_at<send_unit_moved>(c, depth, self, u, 0);
		forget_opponent(u);
		direct_at<units::set_network_ready>(c, depth, u, true);
	}
	if (o && hit_points(c, depth, o) > 0) {
		direct_at<send_unit_moved>(c, depth, self, o, 0);
		forget_opponent(o);
		direct_at<units::set_network_ready>(c, depth, o, true);
	}
	if (hit_points(c, depth, u) <= 0) send_death(c, u.id(), false);
	if (o && hit_points(c, depth, o) <= 0) send_death(c, o.id(), true);
}

// The node taken off the list and deleted (its slot 0, the scalar deleting
// destructor).
void remove_node(rc::Cpu& c, UnitIdList list, UnitIdNode node) {
	const uint32_t prev = node.prev(), next = node.next();
	if (!prev) {
		if (!next) {
			list.first() = 0;
			list.last() = 0;
		} else {
			UnitIdNode(c, next).prev() = 0;
			list.first() = next;
		}
	} else if (!next) {
		UnitIdNode(c, prev).next() = 0;
		list.last() = prev;
	} else {
		UnitIdNode(c, prev).next() = next;
		UnitIdNode(c, next).prev() = prev;
	}
	virtual_at(c, fight_depth, node.addr, 0, {1});
	list.count() -= 1;
}

// mp_play_animations' frame: its messages, by the case that makes them, and
// the holders and the neighbour's offsets that its callees fill, all below
// the entry esp; the calls below 0x2d4.
constexpr uint32_t play_depth = 0x2d4;
constexpr uint32_t end_message_at = 0x84, order_at = 0x48, capture_at = 0x18c, capture_holders_at = 0x148,
                   bombard_at = 0x134, command_at = 0x294, despawn5_at = 0xc0, despawn9_at = 0xfc, intercepted_at = 0x250,
                   airdrop_at = 0x20c, airdrop_off_at = 0x1cc, dx_at = 0x29c, dy_at = 0x2a0;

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

template <class M> M make_at(rc::Cpu& c, uint32_t at, MessageKind kind) {
	const M m(c, c.esp - at);
	direct_at<message_make>(c, play_depth, m.head(), kind, u32(sizeof(typename M::Layout)), 0u, int32_t{to_all});
	return m;
}

// A death's message (0x0047aa60, inlined) of the unit, `at` below the entry
// esp, sent through mp_send_to_all.
void send_despawn(rc::Cpu& c, MpObject self, uint32_t at, int32_t id, int32_t player, uint8_t flag_1) {
	const DespawnMessage m = make_at<DespawnMessage>(c, at, DespawnMessage::kind);
	m.unit() = id;
	m.player() = player;
	m.count_loss() = 0;
	m.lose_aircraft_passengers() = flag_1;
	m.keep_landmass() = 0;
	m.keep_landmass_too() = 0;
	direct_at<send_message_to_all>(c, play_depth, self, m.head());
}

bool window_open(rc::Cpu& c, uint32_t window) { return method_at(c, play_depth, civ3_window_shown, window) != 0; }

// The direction of an offset, called as the original calls it, with the
// unit art in ecx (0x0046c164).
int32_t direction_of(rc::Cpu& c, int32_t dx, int32_t dy) {
	c.ecx = globals::unit_art;
	return direct_at<map::direction>(c, play_depth, dx, dy);
}

// Whether this machine plays the unit's owner: it is the screen player, or on
// the host an AI's (the human bit first, as the original tests it).
bool plays(rc::Cpu& c, Unit u) {
	return u.owner() == screen_player(c) || (!human(c, u.owner()) && host(c, play_depth));
}

// The state of the two queues' walk that its entries share: the other unit
// of an action 3 or 6, which the original keeps in a local of its frame from
// one entry to the next (0x0046c19a, 0x0046c274, 0x0046c651).
struct Walk {
	rc::Cpu& c;
	MpObject self;
	mp::Queues q;
	IdList units;
	Unit other{c, 0};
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
			Field<uint8_t>(c.mem, globals::animating) = 1;
			u.unknown_1dc() = 1;
		}
		q.played()[a] = 1;
		const int32_t action = q.action()[a];
		const bool attack_like = action == 1 || action == 3 || action == 4 || action == 5 || action == 9 ||
		                         action == 6 || action == 7 || action == 8;
		if (attack_like) {
			if (!window_open(c, globals::city_form) && !window_open(c, globals::advisors) &&
			    !direct_at<units::has_ability>(c, play_depth, u, int32_t{biq::UnitType::nuclear}) &&
			    !direct_at<units::has_ability>(c, play_depth, u, int32_t{biq::UnitType::cruise_missile})) {
				u.unknown_1dc() = 1;
				switch (q.action()[a]) {
				case 1: {
					const int32_t dx = minus(q.by()[a], u.x()), dy = minus(q.facing()[a], u.y());
					direct_at<units::play_attack_animation>(c, play_depth, u, direction_of(c, dx, dy));
					u.unknown_1dc() = 0;
					break;
				}
				case 3: {
					const Unit o = unit(q.by()[a]);
					set_other(o);
					if (o) {
						const int32_t dx = minus(o.x(), u.x()), dy = minus(o.y(), u.y());
						direct_at<units::play_attack_animation>(c, play_depth, u, direction_of(c, dx, dy));
					}
					u.unknown_1dc() = 0;
					break;
				}
				case 4:
					direct_at<units::play_attack_animation>(c, play_depth, u, facing_down);
					u.unknown_1dc() = 0;
					break;
				case 5:
				case 9:
					if (u.owner() == screen_player(c))
						direct_at<ui::main_screen_map_message>(
						    c, play_depth, the_main_screen(c), q.by()[a].get(), q.facing()[a].get(),
						    gaddr<const char>(q.action()[a] == 5 ? globals::str_air_sam_intercepted
						                                         : globals::str_air_flak_intercepted),
						    0);
					break;
				case 6: set_other(unit(q.other()[a])); break;
				default: break;
				}
			}
		} else if (!window_open(c, globals::city_form) && !window_open(c, globals::advisors)) {
			direct_at<ui::animator_play_unit>(c, play_depth, the_animator(c), u, q.kind()[a].get(), uint8_t{0});
		}
		after(a, u);
	}
	clear(a);
}

// An animation's end: the unit's drawing back, a fortifying's run, and what
// the other machines are sent, where this one plays the unit.
void Walk::after(uint32_t a, Unit u) {
	const int32_t kind = q.kind()[a];
	if (kind == kind_12 || kind == Animation::fortify || q.action()[a] == 1) {
		u.unknown_1dc() = 0;
		Field<uint8_t>(c.mem, globals::animating) = 0;
	}
	if (q.flag_b()[a] && q.kind()[a] != kind_12 && q.action()[a] != 6) {
		set_kind(u, battle_over);
		direct_at<ui::animator_run>(c, play_depth, the_animator(c));
		Field<uint8_t>(c.mem, globals::animating) = 0;
	}
	if (q.player()[a] != -1 && plays(c, u)) {
		const int32_t player = q.player()[a], id = u.id();
		const Unit v = unit(id);
		if (v && (v.owner() == screen_player(c) ||
		          (host(c, play_depth) &&
		           !(method_at(c, play_depth, civ3_player_is_human, civ3::player(c, u32(v.owner())).addr) & 0xff))))
			send_despawn(c, self, end_message_at, id, player, 0);
	}
	if (q.unit()[a] == -1 || !plays(c, u)) return;
	switch (q.action()[a]) {
	case 0:
		if (self.steps_since_reset() > 3) direct_at<send_build_city>(c, play_depth, self, u);
		else set_kind(u, battle_over);
		break;
	case 1: {
		const int32_t id = u.id();
		const int32_t y = unit(id).y();
		const int32_t x = Unit(c, direct_at<id_list::object>(c, play_depth, the_unit_list(c), id)).x();
		const OrderMessage m = make_at<OrderMessage>(c, order_at, OrderMessage::kind);
		m.unit() = id;
		m.by() = q.by()[a];
		m.facing() = q.facing()[a];
		m.flag() = q.byte_38268()[a];
		m.x() = x;
		m.y() = y;
		direct_at<send_message_to_all>(c, play_depth, self, m.head());
		break;
	}
	case 2: {
		const Unit o = unit(q.by()[a]);
		if (!o) break;
		const int32_t direction = q.facing()[a];
		const int32_t used = o.moves_used();
		if (clamped(c, play_depth, minus(direct_at<units::max_move_points>(c, play_depth, o), used)) == 0) break;
		if (direct_at<units::can_move_to_adjacent_tile>(c, play_depth, o, direction, false) == 9) {
			const TileHolders there(c, c.esp - capture_holders_at);
			direct_at<units::holders_toward>(c, play_depth, o, direction, gaddr<TileHolders>(there.addr));
			if (!direct_at<units::confirm_war>(c, play_depth, o, there.holder().get(), true)) break;
		}
		const int32_t player = screen_player(c);
		const CaptureMessage m = make_at<CaptureMessage>(c, capture_at, CaptureMessage::kind);
		m.player() = player;
		m.unit() = o.id();
		m.direction() = direction;
		m.x() = o.x();
		m.y() = o.y();
		direct_at<send_message_to_all>(c, play_depth, self, m.head());
		break;
	}
	case 3: {
		const Unit o = unit(q.by()[a]);
		set_other(o);
		if (hit_points(c, play_depth, u) <= 0 || !o || hit_points(c, play_depth, o) <= 0) break;
		const PairMessage m = make_at<PairMessage>(c, bombard_at, MessageKind::defensive_bombard);
		m.unit() = u.id();
		m.other() = o.id();
		direct_at<send_message_to_all>(c, play_depth, self, m.head());
		break;
	}
	case 4: {
		const int32_t player = screen_player(c);
		const CommandMessage m = make_at<CommandMessage>(c, command_at, CommandMessage::kind);
		m.player() = player;
		m.unit() = u.id();
		m.command() = action_4_command;
		m.x() = u.x();
		m.y() = u.y();
		send_to_all(c, play_depth, self, m.head());
		break;
	}
	case 5:
	case 9: {
		const Unit v = unit(u.id());
		if (v && (v.owner() == screen_player(c) || (host(c, play_depth) && !human(c, v.owner()))))
			send_despawn(c, self, q.action()[a] == 5 ? despawn5_at : despawn9_at, u.id(), 0, 1);
		break;
	}
	case 6: {
		// The other unit's id, from the local that the walk's last look-up
		// set (0x0046c8a8, 0x0046c8bf): where that look-up found no unit
		// (0x0046c19a, 0x0046c27a, 0x0046c64d) it is 0, and the read at its
		// 0x20 faults as the original's does (a bug kept). Where no look-up
		// of this call set it, the original reads its frame's unset local;
		// the rewrite takes the entry's own other unit, or -1 for none
		// (docs/re/departures.md, "An interception's other unit").
		int32_t other_id;
		if (other_set) {
			other_id = other.id().get();
		} else {
			const Unit own = unit(q.other()[a]);
			other_id = own ? own.id().get() : -1;
		}
		const InterceptedMessage m = make_at<InterceptedMessage>(c, intercepted_at, InterceptedMessage::kind);
		m.unit() = u.id();
		m.other() = other_id;
		m.x() = q.by()[a];
		m.y() = q.facing()[a];
		m.flag() = q.flag_b()[a];
		send_to_all(c, play_depth, self, m.head());
		break;
	}
	case 7:
	case 8: {
		const AirdropMessage m =
		    make_at<AirdropMessage>(c, q.action()[a] == 7 ? airdrop_at : airdrop_off_at, AirdropMessage::kind);
		m.unit() = u.id();
		m.x() = q.by()[a];
		m.y() = q.facing()[a];
		m.flag() = q.action()[a] == 7 ? 1 : 0;
		send_to_all(c, play_depth, self, m.head());
		break;
	}
	default: break;
	}
}

// The move entry `m`: played once, its unit put at the tile it moves to.
void Walk::move(uint32_t m) {
	const int32_t id = q.move_unit()[m];
	if (id == -1 || q.move_done()[m]) return;
	for (uint32_t k = 0; k < m; ++k)
		if (q.move_unit()[k] == id) return;
	const Unit u = unit(id);
	q.move_started()[m] = 1;
	if (u) {
		q.move_done()[m] = 1;
		// Its bytes as they are queued, the direction it faces as `follow`
		// among them, which the move's bool parameters take as their low
		// bytes: through the guest call, as the native one would make them 0
		// or 1.
		method_at(c, play_depth, civ3_unit_animate_move, u.addr,
		          {u32(q.move_x()[m]), u32(q.move_y()[m]), u32(q.move_step()[m]), q.move_follow()[m].get(),
		           q.move_fast()[m].get()});
		if (q.move_unit()[m] != -1) {
			const uint32_t dx_addr = c.esp - dx_at, dy_addr = c.esp - dy_at;
			direct_at<map::neighbor_offset>(c, play_depth, q.move_step()[m].get(), gaddr<int32_t>(dx_addr),
			                                gaddr<int32_t>(dy_addr));
			const Map map = the_map(c);
			int32_t x = static_cast<int32_t>(u32(q.move_x()[m]) + rc::rd32(c.mem, dx_addr));
			if (map.wrap_flags() & Map::wraps_x) {
				if (x < 0) x = static_cast<int32_t>(u32(map.width()) + u32(x));
				else if (x >= map.width()) x = minus(x, map.width());
			}
			int32_t y = static_cast<int32_t>(u32(q.move_y()[m]) + rc::rd32(c.mem, dy_addr));
			if (map.wrap_flags() & Map::wraps_y) {
				if (y < 0) y = static_cast<int32_t>(u32(y) + u32(map.height()));
				else if (y >= map.height()) y = minus(y, map.height());
			}
			const int32_t py = static_cast<int32_t>(u32(y) << 6) / 2, px = static_cast<int32_t>(u32(x) << 7) / 2;
			method_at(c, play_depth, civ3_animation_set_position, u.animation().addr, {u32(px), u32(py)});
			direct_at<animations::set_target>(c, play_depth, u.animation(), px, py);
			if (direct_at<units::has_ability>(c, play_depth, u, int32_t{biq::UnitType::army})) {
				const int32_t top = u.army_top_defender();
				if (top != -1) {
					const Unit d = unit(top);
					if (d) {
						direct_at<animations::set_target>(c, play_depth, d.animation(), px, py);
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
	const bool centred = an.x() == static_cast<int32_t>(u32(u.x()) << 7) / 2 + 0x40 &&
	                     an.y() == static_cast<int32_t>(u32(u.y()) << 6) / 2 + 0x20;
	if (!centred || (an.queued_kind() != Animation::idle && an.queued_kind() != 0))
		direct_at<units::animate_battle_move>(c, play_depth, u, u.x().get(), u.y().get(), 1, 1);
}

} // namespace

void play_animations(rc::Cpu& c, MpObject self) {
	self.animating() = 1;
	const UnitIdList attacks(c, self.attacks().addr);
	const auto modal = [&] { return rc::rd32(c.mem, globals::ui_defaults + ui::window_state::modal_count) != 0; };
	if (!modal() && attacks.count() == 0) direct_at<ui::main_screen_mp_tick>(c, play_depth, the_main_screen(c));
	if (attacks.count() != 0) direct_at<ui::animator_run>(c, play_depth, the_animator(c));
	if (!modal()) method_at(c, play_depth, civ3_main_screen_edge_scroll, globals::main_screen);
	Walk w{c, self, mp::Queues(c, self.addr + mp::Queues::at), the_unit_list(c)};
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

bool fight_attacks(rc::Cpu& c, MpObject self, bool again) {
	bool fought = false;
	if (self.fought() && !again) return false;
	if (!self.battle_tiles().get() || self.animating()) return true;
	const uint32_t tiles = self.battle_tiles().get();
	const uint32_t n = the_map(c).tile_count();
	for (uint32_t k = 0; k < n; ++k) rc::wr8(c.mem, tiles + k, 0);
	const UnitIdList list(c, self.attacks().addr);
	const IdList units = the_unit_list(c);
	for (uint32_t at = list.first(); at; at = UnitIdNode(c, at).next()) {
		const Unit u = find_unit(units, UnitIdNode(c, at).id());
		if (u && fight_one(c, self, u)) fought = true;
	}
	for (uint32_t at = list.first(); at;) {
		const UnitIdNode node(c, at);
		const Unit u = find_unit(units, node.id());
		if (u && !attack_over(c, u)) {
			at = node.next();
			continue;
		}
		if (u) end_attack(c, self, u);
		at = node.next();
		remove_node(c, list, node);
	}
	self.fighting() = 0;
	self.fought() = 1;
	return fought;
}

} // namespace civ3::net

CIV3_ADAPTER(mp_fight, civ3::net::fight_attacks);
CIV3_ADAPTER(mp_play_animations, civ3::net::play_animations);
