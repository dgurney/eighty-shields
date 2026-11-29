// The animation's step (civ3/include/civ3/engine/animation.h): its update
// (its vtable's slot 4) by the seconds the animator gives it, which plays its
// kind's frames, moves it toward its target and turns it to its direction,
// and starts the kind that comes next; its frame's decode and its draw; and
// its art's sounds of a kind.
#include "civ3/engine/image_strings.h"
#include "civ3/engine/state.h"
#include "civ3/engine/animation.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/unit_art.h"
#include "civ3/source_literals.h"
#include "civ3/ui/main_screen.h"

namespace {
namespace source_literals {

CIV3_STRING(str_animation_missing, " animation doesn't exist\n");
CIV3_STRING(str_draw_init_failed, "Call to drawInit (...) FAILED!!!\n");

} // namespace source_literals
} // namespace

#include "civ3/engine/audio.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/flc.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/scenario.h"
#include "civ3/game/unit.h"
#include "platform/process.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

#include <cmath>

namespace {

using civ3::Animation;
using civ3::SoundProxy;
using civ3::UnitTypeArt;

CIV3_GLOBAL_INIT(sound_pan, unit_art_sound_pan, int32_t, 500);
CIV3_GLOBAL_INIT(sound_pitch, unit_art_sound_pitch, int32_t, 120);
CIV3_GLOBAL(sound_flip, unit_art_sound_flip, uint8_t);

int32_t frame_count(const Animation& a, int32_t kind) {
	return civ3::animations::art_frame_count(a.info().get().as<UnitTypeArt>(), kind);
}

bool art_has(const Animation& a, int32_t kind) {
	return static_cast<uint8_t>(civ3::engine::unit_type_art_has(a.art(), static_cast<uint32_t>(kind))) != 0;
}

double frame_length_of(const Animation& a, int32_t kind) {
	return civ3::animations::art_frame_length(a.art(), kind);
}

// The kinds whose sound plays once, not each time a frame of theirs starts:
// an aircraft's flight (2), the workers' jobs (0xb, 0xd to 0x12), a fortify
// and a death.
bool once(const Animation& a, int32_t kind) {
	if (const civ3::Unit u{a.object().get().as<civ3::Unit>()}) {
		const civ3::biq::UnitType t = civ3::the_scenario().unit_types()[u.type().get()];
		if (t.unit_class() == civ3::biq::UnitType::air && kind == 2) return true;
	}
	switch (kind) {
	case 0xd: case 0xe: case 0xf: case 0xb: case 0x11: case 0x10: case 0x12: case 7: case 6: return true;
	default: return false;
	}
}

// A kind's sound of the animation (its 0x138), which plays each frame where
// its flags (0x44) have 0x20: its slot 0x130 with the next frame.
void frame_sound(const Animation& a, int32_t frame) {
	const SoundProxy sound(a.sounds()[a.kind()]);
	if (sound && (sound.flags() & 0x20)) sound.set_external_position(static_cast<uint32_t>(frame + 1));
}

void play(const Animation& a, int32_t kind, int32_t direction) {
	civ3::engine::animation_play(a, kind, static_cast<uint32_t>(direction));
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
uint32_t civ3::engine::animation_play(const civ3::Animation a, const int32_t kind, const uint32_t direction) {
	const int32_t count = frame_count(a, a.kind());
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
		if (static_cast<double>(a.idle_countdown().get()) < 0.0) {
			const int32_t r = static_cast<int32_t>(civ3::crt::rand());
			a.idle_countdown() = static_cast<float>(static_cast<double>(r % 1000) * static_cast<double>(0.1f) + 90.0);
			play(a, 8, a.last_direction());
			return 0;
		}
	}
	a.restarted() = kind != 1 && kind == old ? 1 : 0;
	if ((a.restarted() && once(a, old)) || kind != old)
		if (const SoundProxy sound{a.sounds()[old]}) sound.stop();
	if (a.kind() == 6) a.unknown_184() = 0;
	if (a.kind() == 7 && kind != 0) a.holds_last_frame() = 0;
	if (a.holds_last_frame()) {
		if (old != 7 && old != 6 && old != 0xc) a.holds_last_frame() = 0;
		if (a.holds_last_frame() && a.frame() >= frame_count(a, a.kind())) {
			a.frame() = frame_count(a, a.kind()) - 1;
			return 0;
		}
	}
	a.unknown_20() = static_cast<int32_t>(direction);
	a.kind() = art_has(a, kind) ? kind : int32_t{Animation::idle};
	a.started() = 1;
	a.queued_kind() = 0;
	const bool quiet = (a.restarted() && once(a, a.kind())) ||
	                   (a.object().get() && civ3::the_main_screen().current_unit().get() != a.object().get() && a.kind() == 8);
	if (!quiet) {
		if (const SoundProxy sound{a.sounds()[a.kind()]}) {
			if (sound.is_playing() == 0) SoundProxy(a.sounds()[a.kind()]).play();
		} else {
			a.sound_id() = static_cast<int32_t>(unit_type_art_play_sound(a.art(), static_cast<uint32_t>(a.kind()), a));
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
uint32_t civ3::engine::animation_step_move(const civ3::Animation a) {
	const int32_t queued = a.queued_kind();
	if (a.kind() != queued && queued != 0) {
		play(a, queued, a.unknown_20());
	} else {
		const int32_t rest = a.rest_kind(), k = a.kind();
		if (k != rest && k != 3 && k != 4 && k != 5 && k != 6 && k != 9) play(a, rest, a.unknown_20());
	}
	const int32_t to_x = a.to_x(), to_y = a.to_y();
	const int32_t dx = static_cast<int32_t>(static_cast<uint32_t>(to_x) - static_cast<uint32_t>(a.x()));
	const int32_t dy = static_cast<int32_t>(static_cast<uint32_t>(to_y) - static_cast<uint32_t>(a.y()));
	const int32_t dy2 = static_cast<int32_t>(static_cast<uint32_t>(dy) * 2);
	const double distance = std::sqrt(static_cast<double>(static_cast<int32_t>(static_cast<uint32_t>(dy2) * static_cast<uint32_t>(dy2) + static_cast<uint32_t>(dx) * static_cast<uint32_t>(dx))));
	if (dx != 0) a.move_x() = static_cast<float>(static_cast<double>(a.pending().get()) + static_cast<double>(a.move_x().get()));
	if (dy2 != 0) a.move_y() = static_cast<float>(static_cast<double>(a.pending().get()) + static_cast<double>(a.move_y().get()));
	const UnitTypeArt art = a.art();
	const double rate = static_cast<double>(art.fast_speed().get()) * static_cast<double>(a.speed().get());
	const double duration = distance / rate;
	// fcom sets C0|C3 for <= or unordered (NaN, e.g. Fast Speed == 0), skipping the move.
	if (duration > 0.0) {
		bool partial = false;
		// test ah, 0x41; jp: true for > or unordered (NaN).
		if (dx != 0) partial = !(duration <= static_cast<double>(a.move_x().get()));
		if (!partial && dy2 != 0) partial = !(duration <= static_cast<double>(a.move_y().get()));
		if (partial) {
			const double inv = static_cast<double>(::civ3::source_literals::float_1.get()) / duration;
			const int32_t ix = civ3::ftol((inv * static_cast<double>(a.move_x().get())) * static_cast<double>(dx));
			const int32_t iy = civ3::ftol((inv * static_cast<double>(a.move_y().get())) * static_cast<double>(dy));
			if (ix != 0) {
				a.move_x() = 0.0f;
				a.x() = static_cast<int32_t>(static_cast<uint32_t>(a.x()) + static_cast<uint32_t>(ix));
			}
			if (iy != 0) {
				a.move_y() = 0.0f;
				a.y() = static_cast<int32_t>(static_cast<uint32_t>(a.y()) + static_cast<uint32_t>(iy));
			}
		} else {
			const float left = static_cast<float>(static_cast<double>(a.pending().get()) - duration);
			a.x() = to_x;
			a.y() = to_y;
			a.pending() = left;
		}
	}
	a.frame_length() = static_cast<float>(frame_length_of(a, a.kind()) / static_cast<double>(a.speed().get()));
	const int32_t count = frame_count(a, a.kind());
	const auto more = [&] {
		return static_cast<double>(a.frame_time().get()) + static_cast<double>(a.pending().get()) >
		       static_cast<double>(a.frame_length().get());
	};
	while (more()) {
		const double needed = static_cast<double>(a.frame_length().get()) - static_cast<double>(a.frame_time().get());
		a.frame_time() = 0.0f;
		a.frame() += 1;
		a.pending() = static_cast<float>(static_cast<double>(a.pending().get()) - needed);
		const int32_t k = a.kind();
		const SoundProxy sound(a.sounds()[k]);
		if (sound && (sound.flags() & 0x20)) {
			sound.set_external_position(static_cast<uint32_t>(a.frame() + 1));
		} else if (!once(a, k)) {
			const SoundProxy art_sound = *a.art().sounds().items<civ3::gaddr<civ3::SoundProxy>>()[k];
			if (art_sound && art_sound.is_playing() == 0)
				a.sound_id() = static_cast<int32_t>(unit_type_art_play_sound(a.art(), static_cast<uint32_t>(a.kind()), a));
		}
		if (a.frame() == count) play(a, a.kind(), a.unknown_20());
	}
	const float ft = static_cast<float>(static_cast<double>(a.frame_time().get()) + static_cast<double>(a.pending().get()));
	a.pending() = 0.0f;
	a.frame_time() = ft;
	return 0;
}
// The step of a kind played in place (0x00402c80): its frame's seconds
// played, the next frame where they are over (its sound), then the kind that
// comes next: the queued one, or at its end the idle one or the next of the
// kinds' table (unit_art_actions, where the art has it; a fortify and a
// capture's 0xc go back to idle). 0.
uint32_t civ3::engine::animation_step_still(const civ3::Animation a) {
	const float fl = static_cast<float>(frame_length_of(a, a.kind()));
	const double total = static_cast<double>(a.pending().get()) + static_cast<double>(a.frame_time().get());
	a.frame_length() = fl;
	// fcom sets C0|C3 for <= or unordered (NaN).
	if (!(total > static_cast<double>(fl))) {
		a.frame_time() = static_cast<float>(total);
		a.pending() = 0.0f;
	} else {
		if (a.kind() != 0) {
			const float rem = static_cast<float>(static_cast<double>(fl) - static_cast<double>(a.frame_time().get()));
			a.frame_time() = 0.0f;
			a.frame_length() = rem;
		}
		const float pend = static_cast<float>(static_cast<double>(a.pending().get()) - static_cast<double>(a.frame_length().get()));
		a.frame() += 1;
		a.pending() = pend;
		frame_sound(a, a.frame());
	}
	const int32_t last = a.last_kind();
	if (a.next_kind() == 0 && last != 7 && last != 0xc) {
		if (a.queued_kind() != 0) {
			play(a, a.queued_kind(), a.last_direction());
			return 0;
		}
		if (a.frame() >= frame_count(a, a.kind())) play(a, 0, a.last_direction());
		return 0;
	}
	if (a.queued_kind() != 0) {
		play(a, a.queued_kind(), a.last_direction());
		return 0;
	}
	if (a.frame() < frame_count(a, a.kind())) return 0;
	if (a.last_kind() == 7 || a.last_kind() == 0xc) {
		play(a, 0, a.last_direction());
		return 0;
	}
	if (art_has(a, a.next_kind())) play(a, a.next_kind(), a.next_direction());
	else play(a, a.last_kind(), a.next_direction());
	return 0;
}
// The step of a turn (0x00403330): its frame's seconds played, the next
// frame where they are over (its sound), and it faces its direction.
void civ3::engine::animation_step_turn(const civ3::Animation a) {
	const float fl = static_cast<float>(frame_length_of(a, a.kind()));
	a.frame_length() = fl;
	const double total = static_cast<double>(a.pending().get()) + static_cast<double>(a.frame_time().get());
	// fcom sets C0|C3 for <= or unordered (NaN).
	if (!(total > static_cast<double>(fl))) {
		a.pending() = 0.0f;
		a.frame_time() = static_cast<float>(total);
		a.unknown_20() = a.direction().get();
		return;
	}
	const float rem = static_cast<float>(static_cast<double>(fl) - static_cast<double>(a.frame_time().get()));
	a.frame_time() = 0.0f;
	a.frame() += 1;
	a.frame_length() = rem;
	a.pending() = static_cast<float>(static_cast<double>(a.pending().get()) - static_cast<double>(a.frame_length().get()));
	frame_sound(a, a.frame());
	a.unknown_20() = a.direction().get();
	return;
}
// The step's run (0x00402e40): while seconds are left, the kind and the
// direction it plays noted with those the kinds' tables give after them, and
// a turn where it does not face its direction, a move where it is not where
// it goes, else a kind in place (held at its last frame for a fortify, a
// death and a capture's 0xc); a move's end stops it, starting its queued
// kind (where it does not animate on). 0.
uint32_t civ3::engine::animation_run(const civ3::Animation a) {
	// test ah, 0x44; jp: true for != 0.0 (including NaN).
	const auto left = [&] { return static_cast<double>(a.pending().get()) != 0.0; };
	if (!left()) return 0;
	do {
		const int32_t kind = a.kind(), direction = a.unknown_20();
		const uint32_t index = static_cast<uint32_t>(kind) * 9 + static_cast<uint32_t>(direction);
		const auto note = [&] {
			a.last_kind() = kind;
			a.last_direction() = direction;
			a.next_kind() = unit_art_actions()[index].get();
			a.next_direction() = unit_art_directions()[index].get();
		};
		note();
		if (direction != a.direction()) {
			civ3::engine::animation_step_turn(a);
		} else if (a.x() == a.to_x() && a.y() == a.to_y()) {
			if (a.moving()) {
				a.move_x() = 0.0f;
				a.move_y() = 0.0f;
				if (!a.unknown_186()) play(a, a.queued_kind(), a.unknown_20());
				a.moving() = 0;
				return 0;
			}
			note();
			if (kind == 7 || kind == 6 || kind == 0xc) a.holds_last_frame() = 1;
			civ3::engine::animation_step_still(a);
		} else {
			a.moving() = 1;
			civ3::engine::animation_step_move(a);
		}
	} while (left());
	return 0;
}
// Its update (its vtable's slot 4) by `seconds`: where its art has its kind,
// its idle wait shortened and its seconds run; else the kind's name and
// "animation doesn't exist" told the debugger, and it plays its queued kind
// where its art has that, else the idle one. 0.
uint32_t civ3::engine::animation_update(Animation a, uint32_t seconds_bits) {
	a.unknown_124() = 0;
	if (art_has(a, a.kind())) {
		const double seconds = static_cast<double>(std::bit_cast<float>(seconds_bits));
		const float countdown = static_cast<float>(static_cast<double>(a.idle_countdown().get()) - seconds);
		a.pending_bits() = seconds_bits;
		a.idle_countdown() = countdown;
		civ3::engine::animation_run(a);
		return 0;
	}
	platform::process::debug_output(civ3::host_text(image_strings::animation_kind_names()[a.kind()].get()));
	platform::process::debug_output(civ3::host_text(::source_literals::str_animation_missing.ptr()));
	a.kind() = art_has(a, a.queued_kind()) ? a.queued_kind().get() : int32_t{Animation::idle};
	return 0;
}
// animation_decode_frame(direction, frame) (0x00402620): its first player
// attached to its art's FLC of its kind (to the idle one, telling the
// debugger, where that fails) and its frame decoded, of the direction (its
// own where 0) and the frame (its own where -1) by the directions' row of
// unit_art_mirror. The decode's result.
civ3::Sprite civ3::engine::animation_decode_frame(Animation a, uint32_t requested_direction, int32_t requested_frame) {
	const uint32_t direction = requested_direction ? requested_direction : static_cast<uint32_t>(a.unknown_20());
	const uint32_t frame = requested_frame == -1 ? static_cast<uint32_t>(a.frame()) : static_cast<uint32_t>(requested_frame);
	const FlcPlayer player = a.player();
	const UnitTypeArt art = a.art();
	if (flc_player_attach(player, *art.flcs().items<civ3::gaddr<civ3::Flc>>()[a.kind()], 0)) {
		flc_player_attach(player, *a.art().flcs().items<civ3::gaddr<civ3::Flc>>()[1], 0);
		platform::process::debug_output(civ3::host_text(::source_literals::str_draw_init_failed.ptr()));
	}
	return flc_player_decode(player, civ3::unit_art_mirror()[direction - 1], frame, Sprite(0));
}
// animation_draw_extra(surface, x, y, half) (0x00403120): an animation that
// holds its art drawn on `surface` at its place less (x, y), halved where
// the map is zoomed out and `half` asks: with an art of version 0 its second
// player's frame shaded with the dimmed colours, then its first's; else its
// first's blended with the explosions' shade tables, at a quarter of its
// size zoomed out, and onto the main screen where `half` asks.
void civ3::engine::animation_draw_extra(Animation a, Surface surface, int32_t left, int32_t top, uint8_t scale) {
	if (!a.holds_art()) return;
	const bool half = scale != 0;
	const bool zoomed = the_scenario().map_zoomed() != 0;
	int32_t x = a.x(), y = a.y();
	if (zoomed && half) {
		x /= 2;
		y /= 2;
	}
	x = static_cast<int32_t>(static_cast<uint32_t>(x) - static_cast<uint32_t>(left));
	y = static_cast<int32_t>(static_cast<uint32_t>(y) - static_cast<uint32_t>(top));
	const auto sprite = [&](FlcPlayer player) {
		return flc_player_sprite(player);
	};
	const FlcPlayer first = a.player(), second = a.player2();
	const Palette no_palette(0);
	if (a.art().version() == 0) {
		const int32_t h2 = sprite(second).height(), w2 = sprite(second).width();
		const Sprite shadow = sprite(second);
		sprite_draw_shaded(shadow, surface, static_cast<uint32_t>(x - (w2 >> 1)), static_cast<uint32_t>(y - (h2 >> 1)), resource_shade().get(), no_palette);
		const int32_t h = sprite(first).height(), w = sprite(first).width();
		sprite_draw(sprite(first), surface, static_cast<uint32_t>(x - (w >> 1)), static_cast<uint32_t>(y - (h >> 1)), no_palette);
		return;
	}
	const int32_t h = sprite(first).height(), w = sprite(first).width();
	const Surface under = half ? the_main_screen().surface() : surface;
	const gaddr<uint8_t> shades = the_scenario().explosion_palette().get();
	if (!zoomed)
		sprite_draw_blended(sprite(first), under, surface, static_cast<uint32_t>(x - (w >> 1)), static_cast<uint32_t>(y - (h >> 1)), shades, no_palette);
	else
		sprite_draw_blended_scaled(sprite(first), under, surface, static_cast<uint32_t>(x - (w >> 2)), static_cast<uint32_t>(y - (h >> 2)), 1, 1, 2, shades, no_palette);
}
// A unit type's art's sound of a kind played (0x00405930, its slot 0x1c),
// its pan and pitch [guess] stepped as it plays, which the play reads not
// (unit_art_sound_flip, unit_art_sound_pan, unit_art_sound_pitch); and one
// stopped where it plays (0x004059b0, slots 0x5c and 0x20). 0.
uint32_t civ3::engine::unit_type_art_play_sound(UnitTypeArt art, uint32_t kind, Animation) {
	const SoundProxy sound = *art.sounds().items<civ3::gaddr<civ3::SoundProxy>>()[kind];
	if (!sound) return 0;
	int32_t v = sound_pan();
	if (sound_flip()) {
		v = static_cast<int32_t>(0u - static_cast<uint32_t>(v));
		sound_flip() = 0;
	} else {
		sound_flip() = 1;
	}
	sound_pan() = v > 0x44c ? 0 : v + 0x7d;
	const int32_t p = sound_pitch();
	sound_pitch() = p > 0x78 ? 0x4d : p + 0x1e;
	sound.play();
	return 0;
}
uint32_t civ3::engine::unit_type_art_stop_sound(UnitTypeArt art, uint32_t kind, Animation) {
	const SoundProxy sound = *art.sounds().items<civ3::gaddr<civ3::SoundProxy>>()[kind];
	if (sound && sound.is_playing()) sound.stop();
	return 0;
}
