// The animation's step (civ3/include/civ3/engine/animation.h): its update
// (its vtable's slot 4) by the seconds the animator gives it, which plays its
// kind's frames, moves it toward its target and turns it to its direction,
// and starts the kind that comes next; its frame's decode and its draw; and
// its art's sounds of a kind.
//
// The original keeps its times as floats and computes on the x87, whose
// precision control, rounding and condition codes the rewrite follows
// operation by operation (the x87 namespace below): each value is loaded,
// computed and stored as the original does, and each compare leaves the
// status word as its fcom does.
#include "civ3/crt/runtime.h"
#include "civ3/engine/animation.h"
#include "civ3/engine/audio.h"
#include "civ3/engine/flc.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/scenario.h"
#include "civ3/game/unit.h"
#include "civ3/override.h"

CIV3_HAND_WRITTEN(animation_play);
CIV3_HAND_WRITTEN(animation_step_move);
CIV3_HAND_WRITTEN(animation_step_still);
CIV3_HAND_WRITTEN(animation_step_turn);
CIV3_HAND_WRITTEN(animation_run);
CIV3_HAND_WRITTEN(unit_type_art_has);
CIV3_HAND_WRITTEN(unit_type_art_frame_length);
CIV3_HAND_WRITTEN(unit_type_art_play_sound);
CIV3_HAND_WRITTEN(flc_player_attach);
CIV3_HAND_WRITTEN(flc_player_decode);
CIV3_HAND_WRITTEN(flc_player_sprite);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(sprite_draw_shaded);
CIV3_HAND_WRITTEN(sprite_draw_blended);
CIV3_HAND_WRITTEN(sprite_draw_blended_scaled);
CIV3_HAND_WRITTEN(rand);

namespace {

using civ3::Animation;
using civ3::UnitTypeArt;
using L = civ3::AnimationLayout;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// The x87's operations on the floats of an animation, by their addresses.
namespace x87 {
void fld(rc::Cpu& c, uint32_t at) { rc::fpush(c, rc::ldf32(c.mem, at)); }
void fild(rc::Cpu& c, int32_t v) { rc::fpush(c, static_cast<double>(v)); }
void fst(rc::Cpu& c, uint32_t at) { rc::wrf32(c.mem, at, static_cast<float>(FST(0))); }
void fstp(rc::Cpu& c, uint32_t at) {
	fst(c, at);
	rc::fpop(c);
}
// fadd, fsub, fmul and fdiv of a float in memory, and fsubr and fdivr.
void op(rc::Cpu& c, char o, uint32_t at) { rc::farith(c, 0, rc::ldf32(c.mem, at), o, false); }
void opr(rc::Cpu& c, char o, double v) { rc::farith(c, 0, v, o, true); }
void com(rc::Cpu& c, double v) { rc::fcom(c, FST(0), v); }
void com(rc::Cpu& c, uint32_t at) { com(c, rc::ldf32(c.mem, at)); }
// The condition codes as `fnstsw ax` puts them in ah: C0 0x01, C2 0x04, C3 0x40.
uint32_t ah(const rc::Cpu& c) { return rc::fsw(c) >> 8; }
// `test ah, mask` and its parity flag: even where the bits set are even.
bool even(const rc::Cpu& c, uint32_t mask) { return (__builtin_popcount(ah(c) & mask) & 1) == 0; }
// fcom's less or equal (or unordered): `and eax, 0x4100` not zero.
bool below_or_equal(const rc::Cpu& c) { return (rc::fsw(c) & 0x4100) != 0; }
} // namespace x87

uint32_t at(const Animation& a, size_t offset) { return a.addr + static_cast<uint32_t>(offset); }

UnitTypeArt art_of(rc::Cpu& c, const Animation& a) { return {c, a.info().get()}; }

int32_t frame_count(rc::Cpu& c, const Animation& a, int32_t kind) {
	return civ3::direct<civ3::animations::art_frame_count>(c, a.info().get(), kind);
}

bool art_has(rc::Cpu& c, const Animation& a, int32_t kind) {
	return static_cast<uint8_t>(civ3::call_method(c, civ3_unit_type_art_has, a.info().get(), {u32(kind)})) != 0;
}

// The seconds of a frame of the kind on the x87 stack (unit_type_art_frame_length's ST(0)).
void push_frame_length(rc::Cpu& c, const Animation& a, int32_t kind) {
	civ3::call_method(c, civ3_unit_type_art_frame_length, a.info().get(), {u32(kind)});
}

// The kinds whose sound plays once, not each time a frame of theirs starts:
// an aircraft's flight (2), the workers' jobs (0xb, 0xd to 0x12), a fortify
// and a death.
bool once(rc::Cpu& c, const Animation& a, int32_t kind) {
	if (const civ3::Unit u{c, a.object().get()}) {
		const civ3::biq::UnitType t = civ3::the_scenario(c).unit_types()[u32(u.type().get())];
		if (t.unit_class() == civ3::biq::UnitType::air && kind == 2) return true;
	}
	switch (kind) {
	case 0xd: case 0xe: case 0xf: case 0xb: case 0x11: case 0x10: case 0x12: case 7: case 6: return true;
	default: return false;
	}
}

// A kind's sound of the animation (its 0x138), which plays each frame where
// its flags (0x44) have 0x20: its slot 0x130 with the next frame.
void frame_sound(rc::Cpu& c, const Animation& a, int32_t frame) {
	const uint32_t sound = a.sounds()[u32(a.kind().get())];
	if (sound && (civ3::SoundProxy(c, sound).flags() & 0x20)) civ3::call_virtual(c, sound, 0x130, {u32(frame + 1)});
}

void play(rc::Cpu& c, const Animation& a, int32_t kind, int32_t direction) {
	civ3::call_method(c, civ3_animation_play, a.addr, {u32(kind), u32(direction)});
}

} // namespace

// animation_play(kind, direction) (0x004026a0): the kind started in the
// direction, unless the one it plays may not be cut short yet (an attack but
// for another attack, a fortify but for 0 or itself, an idle or a fidget but
// for 1, while it has frames left and is not moving, flying or dying); an
// idle unit whose wait has run out fidgets instead (8) and draws its next
// wait. The old kind's sound stops where the kind changes or plays once; a
// kind held at its last frame stays there; and the new kind's sound starts
// (where its art has the kind, else the idle one plays), but for a fidget of
// a unit that is not the current one. 0.
CIV3_THISCALL(animation_play, 2) {
	const Animation a(c, c.ecx);
	const int32_t kind = static_cast<int32_t>(A(0));
	const uint32_t direction = A(1);
	const int32_t count = frame_count(c, a, a.kind());
	if (a.frame() < count) {
		const int32_t k = a.kind();
		const bool cut = (k == 3 && kind != 4 && kind != 5) || (k == 7 && kind != 0 && kind != k) || a.moving() ||
		                 k == 2 || kind == 6;
		if (!cut) {
			if (k != 1 && k != 8) return 0;
			if (kind == 1) return 0;
		}
	}
	const int32_t old = a.kind();
	if (old == 1 && kind == 0) {
		x87::fld(c, at(a, offsetof(L, idle_countdown)));
		x87::com(c, 0.0);
		rc::fpop(c);
		if (!x87::even(c, 0x05)) {
			const int32_t r = static_cast<int32_t>(civ3::call(c, civ3_rand));
			x87::fild(c, r % 1000);
			rc::farith(c, 0, static_cast<double>(0.1f), '*', false);
			rc::farith(c, 0, 90.0, '+', false);
			x87::fstp(c, at(a, offsetof(L, idle_countdown)));
			play(c, a, 8, a.last_direction());
			return 0;
		}
	}
	a.restarted() = kind != 1 && kind == old ? 1 : 0;
	if ((a.restarted() && once(c, a, old)) || kind != old)
		if (const uint32_t sound = a.sounds()[u32(old)]) civ3::call_virtual(c, sound, 0x20);
	if (a.kind() == 6) a.unknown_184() = 0;
	if (a.kind() == 7 && kind != 0) a.holds_last_frame() = 0;
	if (a.holds_last_frame()) {
		if (old != 7 && old != 6 && old != 0xc) a.holds_last_frame() = 0;
		if (a.holds_last_frame() && a.frame() >= frame_count(c, a, a.kind())) {
			a.frame() = frame_count(c, a, a.kind()) - 1;
			return 0;
		}
	}
	a.unknown_20() = static_cast<int32_t>(direction);
	a.kind() = art_has(c, a, kind) ? kind : int32_t{Animation::idle};
	a.started() = 1;
	a.queued_kind() = 0;
	const bool quiet = (a.restarted() && once(c, a, a.kind())) ||
	                   (a.object().get() && rc::rd32(c.mem, civ3::globals::current_unit) != a.object().get() && a.kind() == 8);
	if (!quiet) {
		if (const uint32_t sound = a.sounds()[u32(a.kind().get())]) {
			if (civ3::call_virtual(c, sound, 0x5c) == 0) civ3::call_virtual(c, a.sounds()[u32(a.kind().get())], 0x1c);
		} else {
			a.sound_id() = static_cast<int32_t>(
			    civ3::call_method(c, civ3_unit_type_art_play_sound, a.info().get(), {u32(a.kind().get()), a.addr}));
		}
		a.restarted() = 0;
	}
	a.frame() = 0;
	a.frame_time() = 0.0f;
	return 0;
}

// The step of a move (0x00402990): the queued kind started (or, where none
// is, the rest kind but for an attack, a death or a capture's), then the
// move's seconds added on each axis it moves on; where it has some distance
// left, it arrives where each axis's seconds cover the distance at its art's
// pace, else it moves by the share of the distance its seconds cover. Then
// its frames play for the seconds left, each one's sound, and its kind
// starts again at its last frame. 0.
CIV3_THISCALL(animation_step_move, 0) {
	const Animation a(c, c.ecx);
	const int32_t queued = a.queued_kind();
	if (a.kind() != queued && queued != 0) {
		play(c, a, queued, a.unknown_20());
	} else {
		const int32_t rest = a.rest_kind(), k = a.kind();
		if (k != rest && k != 3 && k != 4 && k != 5 && k != 6 && k != 9) play(c, a, rest, a.unknown_20());
	}
	const int32_t to_x = a.to_x(), to_y = a.to_y();
	const int32_t dx = static_cast<int32_t>(u32(to_x) - u32(a.x()));
	const int32_t dy = static_cast<int32_t>(u32(to_y) - u32(a.y()));
	const int32_t dy2 = static_cast<int32_t>(u32(dy) * 2);
	x87::fild(c, static_cast<int32_t>(u32(dy2) * u32(dy2) + u32(dx) * u32(dx)));
	FST(0) = rc::fprec(c, std::sqrt(FST(0)));
	if (dx != 0) {
		x87::fld(c, at(a, offsetof(L, pending)));
		x87::op(c, '+', at(a, offsetof(L, move_x)));
		x87::fstp(c, at(a, offsetof(L, move_x)));
	}
	if (dy2 != 0) {
		x87::fld(c, at(a, offsetof(L, pending)));
		x87::op(c, '+', at(a, offsetof(L, move_y)));
		x87::fstp(c, at(a, offsetof(L, move_y)));
	}
	const UnitTypeArt art = art_of(c, a);
	x87::fild(c, art.fast_speed());
	x87::op(c, '*', at(a, offsetof(L, speed)));
	rc::farith(c, 1, FST(0), '/', false);
	rc::fpop(c);
	x87::com(c, 0.0);
	if (x87::below_or_equal(c)) {
		rc::fpop(c);
	} else {
		bool partial = false;
		if (dx != 0) {
			x87::com(c, at(a, offsetof(L, move_x)));
			partial = x87::even(c, 0x41);
		}
		if (!partial && dy2 != 0) {
			x87::com(c, at(a, offsetof(L, move_y)));
			partial = x87::even(c, 0x41);
		}
		if (partial) {
			x87::opr(c, '/', rc::ldf32(c.mem, civ3::globals::float_1));
			rc::fpush(c, FST(0));
			x87::op(c, '*', at(a, offsetof(L, move_x)));
			rc::farith(c, 0, static_cast<double>(dx), '*', false);
			const int32_t ix = static_cast<int32_t>(civ3::direct<civ3::crt::_ftol>(c));
			x87::op(c, '*', at(a, offsetof(L, move_y)));
			rc::farith(c, 0, static_cast<double>(dy), '*', false);
			const int32_t iy = static_cast<int32_t>(civ3::direct<civ3::crt::_ftol>(c));
			if (ix != 0) {
				a.move_x() = 0.0f;
				a.x() = static_cast<int32_t>(u32(a.x()) + u32(ix));
			}
			if (iy != 0) {
				a.move_y() = 0.0f;
				a.y() = static_cast<int32_t>(u32(a.y()) + u32(iy));
			}
		} else {
			x87::fld(c, at(a, offsetof(L, pending)));
			rc::farith(c, 0, FST(1), '-', false);
			a.x() = to_x;
			a.y() = to_y;
			x87::fstp(c, at(a, offsetof(L, pending)));
			rc::fpop(c);
		}
	}
	push_frame_length(c, a, a.kind());
	x87::op(c, '/', at(a, offsetof(L, speed)));
	x87::fstp(c, at(a, offsetof(L, frame_length)));
	const int32_t count = frame_count(c, a, a.kind());
	const auto more = [&] {
		x87::fld(c, at(a, offsetof(L, frame_time)));
		x87::op(c, '+', at(a, offsetof(L, pending)));
		x87::com(c, at(a, offsetof(L, frame_length)));
		rc::fpop(c);
		return !x87::below_or_equal(c);
	};
	while (more()) {
		x87::fld(c, at(a, offsetof(L, frame_length)));
		x87::op(c, '-', at(a, offsetof(L, frame_time)));
		a.frame_time() = 0.0f;
		a.frame() += 1;
		x87::opr(c, '-', rc::ldf32(c.mem, at(a, offsetof(L, pending))));
		x87::fstp(c, at(a, offsetof(L, pending)));
		const int32_t k = a.kind();
		const uint32_t sound = a.sounds()[u32(k)];
		if (sound && (civ3::SoundProxy(c, sound).flags() & 0x20)) {
			civ3::call_virtual(c, sound, 0x130, {u32(a.frame() + 1)});
		} else if (!once(c, a, k)) {
			const uint32_t art_sound = art_of(c, a).sounds().array()[u32(k)].get();
			if (art_sound && civ3::call_virtual(c, art_sound, 0x5c) == 0)
				a.sound_id() = static_cast<int32_t>(
				    civ3::call_method(c, civ3_unit_type_art_play_sound, a.info().get(), {u32(a.kind().get()), a.addr}));
		}
		if (a.frame() == count) play(c, a, a.kind(), a.unknown_20());
	}
	x87::fld(c, at(a, offsetof(L, frame_time)));
	x87::op(c, '+', at(a, offsetof(L, pending)));
	a.pending() = 0.0f;
	x87::fstp(c, at(a, offsetof(L, frame_time)));
	return 0;
}

// The step of a kind played in place (0x00402c80): its frame's seconds
// played, the next frame where they are over (its sound), then the kind that
// comes next: the queued one, or at its end the idle one or the next of the
// kinds' table (unit_art_actions, where the art has it; a fortify and a
// capture's 0xc go back to idle). 0.
CIV3_THISCALL(animation_step_still, 0) {
	const Animation a(c, c.ecx);
	const uint32_t local = c.esp - 4;
	push_frame_length(c, a, a.kind());
	x87::fstp(c, local);
	x87::fld(c, at(a, offsetof(L, pending)));
	x87::op(c, '+', at(a, offsetof(L, frame_time)));
	rc::wr32(c.mem, at(a, offsetof(L, frame_length)), rc::rd32(c.mem, local));
	x87::com(c, local);
	if (x87::below_or_equal(c)) {
		x87::fstp(c, at(a, offsetof(L, frame_time)));
		a.pending() = 0.0f;
	} else {
		rc::fpop(c);
		if (a.kind() != 0) {
			x87::fld(c, local);
			x87::op(c, '-', at(a, offsetof(L, frame_time)));
			a.frame_time() = 0.0f;
			x87::fstp(c, at(a, offsetof(L, frame_length)));
		}
		x87::fld(c, at(a, offsetof(L, pending)));
		x87::op(c, '-', at(a, offsetof(L, frame_length)));
		a.frame() += 1;
		x87::fstp(c, at(a, offsetof(L, pending)));
		frame_sound(c, a, a.frame());
	}
	const int32_t last = a.last_kind();
	if (a.next_kind() == 0 && last != 7 && last != 0xc) {
		if (a.queued_kind() != 0) {
			play(c, a, a.queued_kind(), a.last_direction());
			return 0;
		}
		if (a.frame() >= frame_count(c, a, a.kind())) play(c, a, 0, a.last_direction());
		return 0;
	}
	if (a.queued_kind() != 0) {
		play(c, a, a.queued_kind(), a.last_direction());
		return 0;
	}
	if (a.frame() < frame_count(c, a, a.kind())) return 0;
	if (a.last_kind() == 7 || a.last_kind() == 0xc) {
		play(c, a, 0, a.last_direction());
		return 0;
	}
	if (art_has(c, a, a.next_kind())) play(c, a, a.next_kind(), a.next_direction());
	else play(c, a, a.last_kind(), a.next_direction());
	return 0;
}

// The step of a turn (0x00403330): its frame's seconds played, the next
// frame where they are over (its sound), and it faces its direction.
CIV3_THISCALL(animation_step_turn, 0) {
	const Animation a(c, c.ecx);
	const uint32_t local = c.esp - 4;
	push_frame_length(c, a, a.kind());
	x87::fst(c, local);
	x87::fstp(c, at(a, offsetof(L, frame_length)));
	x87::fld(c, at(a, offsetof(L, pending)));
	x87::op(c, '+', at(a, offsetof(L, frame_time)));
	x87::com(c, local);
	if (x87::below_or_equal(c)) {
		a.pending() = 0.0f;
		x87::fstp(c, at(a, offsetof(L, frame_time)));
		a.unknown_20() = a.direction().get();
		return c.eax;
	}
	rc::fpop(c);
	x87::fld(c, local);
	x87::op(c, '-', at(a, offsetof(L, frame_time)));
	a.frame_time() = 0.0f;
	a.frame() += 1;
	x87::fstp(c, at(a, offsetof(L, frame_length)));
	x87::fld(c, at(a, offsetof(L, pending)));
	x87::op(c, '-', at(a, offsetof(L, frame_length)));
	x87::fstp(c, at(a, offsetof(L, pending)));
	frame_sound(c, a, a.frame());
	a.unknown_20() = a.direction().get();
	return c.eax;
}

// The step's run (0x00402e40): while seconds are left, the kind and the
// direction it plays noted with those the kinds' tables give after them, and
// a turn where it does not face its direction, a move where it is not where
// it goes, else a kind in place (held at its last frame for a fortify, a
// death and a capture's 0xc); a move's end stops it, starting its queued
// kind (where it does not animate on). 0.
CIV3_THISCALL(animation_run, 0) {
	const Animation a(c, c.ecx);
	const auto left = [&] {
		x87::fld(c, at(a, offsetof(L, pending)));
		x87::com(c, 0.0);
		rc::fpop(c);
		return x87::even(c, 0x44);
	};
	if (!left()) return 0;
	do {
		const int32_t kind = a.kind(), direction = a.unknown_20();
		const uint32_t index = u32(kind) * 9 + u32(direction);
		const auto note = [&] {
			a.last_kind() = kind;
			a.last_direction() = direction;
			a.next_kind() = static_cast<int32_t>(rc::rd32(c.mem, civ3::globals::unit_art_actions + 4 * index));
			a.next_direction() = static_cast<int32_t>(rc::rd32(c.mem, civ3::globals::unit_art_directions + 4 * index));
		};
		note();
		if (direction != a.direction()) {
			civ3::call_method(c, civ3_animation_step_turn, a.addr);
		} else if (a.x() == a.to_x() && a.y() == a.to_y()) {
			if (a.moving()) {
				a.move_x() = 0.0f;
				a.move_y() = 0.0f;
				if (!a.unknown_186()) play(c, a, a.queued_kind(), a.unknown_20());
				a.moving() = 0;
				return 0;
			}
			note();
			if (kind == 7 || kind == 6 || kind == 0xc) a.holds_last_frame() = 1;
			civ3::call_method(c, civ3_animation_step_still, a.addr);
		} else {
			a.moving() = 1;
			civ3::call_method(c, civ3_animation_step_move, a.addr);
		}
	} while (left());
	return 0;
}

// Its update (its vtable's slot 4) by `seconds`: where its art has its kind,
// its idle wait shortened and its seconds run; else the kind's name and
// "animation doesn't exist" told the debugger, and it plays its queued kind
// where its art has that, else the idle one. 0.
CIV3_THISCALL(animation_update, 1) {
	const Animation a(c, c.ecx);
	a.unknown_124() = 0;
	if (art_has(c, a, a.kind())) {
		x87::fld(c, at(a, offsetof(L, idle_countdown)));
		x87::op(c, '-', c.esp + 4);
		rc::wr32(c.mem, at(a, offsetof(L, pending)), A(0));
		x87::fstp(c, at(a, offsetof(L, idle_countdown)));
		civ3::call_method(c, civ3_animation_run, a.addr);
		return 0;
	}
	civ3::call_import(c, civ3::imports::OutputDebugStringA,
	                  {rc::rd32(c.mem, civ3::globals::animation_kind_names + 4 * u32(a.kind().get()))});
	civ3::call_import(c, civ3::imports::OutputDebugStringA, {civ3::globals::str_animation_missing});
	a.kind() = art_has(c, a, a.queued_kind()) ? a.queued_kind().get() : int32_t{Animation::idle};
	return 0;
}

// animation_decode_frame(direction, frame) (0x00402620): its first player
// attached to its art's FLC of its kind (to the idle one, telling the
// debugger, where that fails) and its frame decoded, of the direction (its
// own where 0) and the frame (its own where -1) by the directions' row of
// unit_art_mirror. The decode's result.
CIV3_THISCALL(animation_decode_frame, 2) {
	const Animation a(c, c.ecx);
	const uint32_t direction = A(0) ? A(0) : u32(a.unknown_20());
	const uint32_t frame = A(1) != 0xffffffffu ? A(1) : u32(a.frame());
	const uint32_t player = a.addr + Animation::flc_at;
	const UnitTypeArt art = art_of(c, a);
	if (civ3::call_method(c, civ3_flc_player_attach, player, {art.flcs().array()[u32(a.kind().get())].get(), 0})) {
		civ3::call_method(c, civ3_flc_player_attach, player, {art_of(c, a).flcs().array()[1].get(), 0});
		civ3::call_import(c, civ3::imports::OutputDebugStringA, {civ3::globals::str_draw_init_failed});
	}
	return civ3::call_method(c, civ3_flc_player_decode, player,
	                         {rc::rd32(c.mem, civ3::globals::unit_art_mirror + 4 * (direction - 1)), frame, 0});
}

// animation_draw_extra(surface, x, y, half) (0x00403120): an animation that
// holds its art drawn on `surface` at its place less (x, y), halved where
// the map is zoomed out and `half` asks: with an art of version 0 its second
// player's frame shaded with the dimmed colours, then its first's; else its
// first's blended with the explosions' shade tables, at a quarter of its
// size zoomed out, and onto the main screen where `half` asks.
CIV3_THISCALL(animation_draw_extra, 4) {
	const Animation a(c, c.ecx);
	if (!a.holds_art()) return c.eax;
	const uint32_t surface = A(0);
	const bool half = static_cast<uint8_t>(A(3)) != 0;
	const bool zoomed = rc::rd8(c.mem, civ3::globals::map_zoomed) != 0;
	int32_t x = a.x(), y = a.y();
	if (zoomed && half) {
		x /= 2;
		y /= 2;
	}
	x = static_cast<int32_t>(u32(x) - A(1));
	y = static_cast<int32_t>(u32(y) - A(2));
	const auto sprite = [&](uint32_t player) {
		return civ3::Sprite(c, civ3::call_method(c, civ3_flc_player_sprite, a.addr + player));
	};
	const uint32_t first = Animation::flc_at, second = Animation::flc2_at;
	if (art_of(c, a).version() == 0) {
		const int32_t h2 = sprite(second).height(), w2 = sprite(second).width();
		civ3::call_method(c, civ3_sprite_draw_shaded, sprite(second).addr,
		                  {surface, u32(x - (w2 >> 1)), u32(y - (h2 >> 1)), rc::rd32(c.mem, civ3::globals::resource_shade), 0});
		const int32_t h = sprite(first).height(), w = sprite(first).width();
		return civ3::call_method(c, civ3_sprite_draw, sprite(first).addr, {surface, u32(x - (w >> 1)), u32(y - (h >> 1)), 0});
	}
	const int32_t h = sprite(first).height(), w = sprite(first).width();
	const uint32_t onto = half ? civ3::globals::main_screen + 0x274 : surface;
	const uint32_t shades = rc::rd32(c.mem, civ3::globals::explosion_shade_tables);
	if (!zoomed)
		return civ3::call_method(c, civ3_sprite_draw_blended, sprite(first).addr,
		                         {onto, surface, u32(x - (w >> 1)), u32(y - (h >> 1)), shades, 0});
	return civ3::call_method(c, civ3_sprite_draw_blended_scaled, sprite(first).addr,
	                         {onto, surface, u32(x - (w >> 2)), u32(y - (h >> 2)), 1, 1, 2, shades, 0});
}

// A unit type's art's sound of a kind played (0x00405930, its slot 0x1c),
// its pan and pitch [guess] stepped as it plays, which the play reads not
// (unit_art_sound_flip, unit_art_sound_pan, unit_art_sound_pitch); and one
// stopped where it plays (0x004059b0, slots 0x5c and 0x20). 0.
CIV3_THISCALL(unit_type_art_play_sound, 2) {
	const UnitTypeArt art(c, c.ecx);
	const uint32_t sound = art.sounds().array()[A(0)].get();
	if (!sound) return 0;
	const uint32_t flip = civ3::globals::unit_art_sound_flip, pan = civ3::globals::unit_art_sound_pan,
	               pitch = civ3::globals::unit_art_sound_pitch;
	int32_t v = static_cast<int32_t>(rc::rd32(c.mem, pan));
	if (rc::rd8(c.mem, flip)) {
		v = -v;
		rc::wr8(c.mem, flip, 0);
	} else {
		rc::wr8(c.mem, flip, 1);
	}
	rc::wr32(c.mem, pan, v > 0x44c ? 0 : u32(v + 0x7d));
	const int32_t p = static_cast<int32_t>(rc::rd32(c.mem, pitch));
	rc::wr32(c.mem, pitch, p > 0x78 ? 0x4d : u32(p + 0x1e));
	civ3::call_virtual(c, sound, 0x1c);
	return 0;
}
CIV3_THISCALL(unit_type_art_stop_sound, 2) {
	const UnitTypeArt art(c, c.ecx);
	const uint32_t sound = art.sounds().array()[A(0)].get();
	if (sound && civ3::call_virtual(c, sound, 0x5c)) civ3::call_virtual(c, sound, 0x20);
	return 0;
}
