#include "civ3/ui/native/button_input.h"
#include "civ3/guest/code.h"
#include "civ3/guest/bytes.h"
#include "civ3/engine/native/flc.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/surface.h"
// A leader's animated head (civ3/include/civ3/ui/leader_art.h).

#include "civ3/guest/frame.h"
#include "platform/timer.h"
#include "civ3/ui/leader_art.h"

#include <climits>

#include "civ3/crt/runtime.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/paths.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/override.h"

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t i32(uint32_t v) { return static_cast<int32_t>(v); }

// The frame as far into `last` frames as `percent`, kept 4% from either
// end, is into 100.
int32_t frame_at(int32_t last, int32_t percent) {
	if (percent < 4)
		percent = 4;
	else if (percent > 0x60)
		percent = 0x60;
	return i32(u32(last) * u32(percent)) / 100;
}

int32_t rest_frame(int32_t frame) {
	if (frame > 4 && frame < 0x10) return frame >= 10 ? 0x10 : 4;
	if (frame > 0xe && frame < 0x1a) return frame >= 0x14 ? 0x1a : 0xe;
	if (frame > 0x4a && frame < 0x56) return frame >= 0x50 ? 0x56 : 0x4a;
	if (frame > 0x5e && frame < 0x6a) return frame >= 0x64 ? 0x6a : 0x5e;
	return frame;
}

// The target at `frame` and the sway up to 5 frames around it, within the
// animation's `last` frame.
void rest_around(LeaderArt self, int32_t frame, int32_t last) {
	self.target() = frame;
	const int32_t below = i32(u32(frame) - 5), above = i32(u32(frame) + 5);
	self.low() = below < 0 ? 0 : below;
	self.high() = last < above ? last : above;
	if (self.low() > self.high()) self.low() = self.high();
}

// A reaction: the target moved by `by` percent of the animation, the mood
// it had kept to go back to.
void react(LeaderArt self, int32_t by, const char* fn) {
	if (self.reacting()) return;
	const int32_t last = i32(u32(self.frame_count()) - 1);
	const int32_t scaled = i32(u32(self.target()) * 100);
	if (last == 0 || (scaled == INT_MIN && last == -1)) divide_error(fn);
	const int32_t percent = scaled / last;
	self.pending_mood() = -1;
	rest_around(self, rest_frame(frame_at(last, i32(u32(percent) + u32(by)))), last);
	self.pending_mood() = i32(100 - u32(percent));
	self.reacting() = 1;
}

void release_player(FlcPlayer player) {
	player.vtable() = CIV3_VTABLE(flc_player_vtable);
	civ3::engine::flc_player_release(player);
	player.sprite().vtable() = CIV3_VTABLE(sprite_vtable);
	civ3::engine::sprite_release(player.sprite());
}

// An FLC's destructor, as the compiler inlined it.
void destruct_flc(Flc flc) {
	flc.player().vtable() = CIV3_VTABLE(flc_vtable);
	civ3::engine::flc_close(flc);
	release_player(flc.player());
}

} // namespace

LeaderArt leader_art_construct(LeaderArt self) {
	civ3::engine::surface_construct(self.surface());
	civ3::engine::flc_construct(self.forward());
	civ3::engine::flc_player_construct(self.forward_player());
	civ3::engine::flc_construct(self.backward());
	civ3::engine::flc_player_construct(self.backward_player());
	self.vtable() = CIV3_VTABLE(leader_art_vtable);
	return self;
}

LeaderArt leader_art_delete(LeaderArt self, int32_t flags) {
	leader_art_destruct(self);
	if (flags & 1) crt::operator_delete(self.ptr());
	return self;
}

void leader_art_destruct(LeaderArt self) {
	self.vtable() = CIV3_VTABLE(leader_art_vtable);
	release_player(self.backward_player());
	destruct_flc(self.backward());
	release_player(self.forward_player());
	destruct_flc(self.forward());
	civ3::engine::surface_destruct(self.surface());
}

int32_t leader_art_load(LeaderArt self, int32_t who, bool is_civilization, int32_t era) {
	// The two files' names, where the original's frame has them; the calls
	// go below.
	civ3::storage_t<gaddr<char>> forward_name_storage{};
	const civ3::Ptr<civ3::Field<char>> forward_name = civ3::local_view<gaddr<char>>(forward_name_storage);
	civ3::storage_t<gaddr<char>> backward_name_storage{};
	const civ3::Ptr<civ3::Field<char>> backward_name = civ3::local_view<gaddr<char>>(backward_name_storage);
	forward_name.set(nullptr);
	backward_name.set(nullptr);
	leader_art_files(self, forward_name.ptr(), backward_name.ptr(), who, is_civilization, era);
	const auto open = [&](Flc flc, FlcPlayer player, gaddr<const char> name) {
		const gaddr<char> path = paths::scenario_resolve(the_scenario(), name, true);
		civ3::engine::flc_open(flc, path, flc.load_flags(), civ3::Palette::none(), 1u);
		civ3::engine::flc_player_attach(player, flc, 0);
	};
	open(self.forward(), self.forward_player(), forward_name.get());
	open(self.backward(), self.backward_player(), backward_name.get());
	int32_t count = 0;
	if (self.forward().data().get()) {
		const FlcHeader header = *self.forward().header();
		count = i32(uint32_t{header.frames_per_direction().get()} * uint32_t{header.directions().get()});
	}
	self.frame_count() = count;
	self.pending_mood() = -1;
	const int32_t middle = count / 2;
	self.frame() = middle;
	rest_around(self, rest_frame(middle), i32(u32(count) - 1));
	self.forward_shown() = 1;
	self.reacting() = 0;
	self.hold() = -1;
	civ3::engine::flc_player_decode(self.forward_player(), 0, u32(middle), civ3::Sprite(0));
	civ3::engine::flc_player_decode(self.backward_player(), 0, u32(self.frame_count()) - u32(self.frame()) - 1, civ3::Sprite(0));
	return 0;
}

uint32_t leader_art_draw(LeaderArt self, uint32_t since, Surface surface) {
	const uint32_t now = platform::timer::milliseconds();
	leader_art_advance(self, i32(now - since));
	const FlcPlayer player = self.forward_shown() ? self.forward_player() : self.backward_player();
	civ3::engine::sprite_draw(player.sprite(), surface, 0, 0, *button_palette());
	return now;
}

int32_t leader_art_files(LeaderArt, gaddr<gaddr<char>> forward, gaddr<gaddr<char>> backward, int32_t who,
                         bool is_civilization, int32_t era) {
	// The RACE records are indexed as the original does, whatever `who` and
	// the era are: only the names' addresses leave here.
	const auto names = [&](int32_t civilization, int32_t of_era) {
		const biq::Civilization record = the_scenario().civilizations()[u32(civilization)];
		deref(forward) = record.forward_animations()[u32(of_era)].ptr();
		deref(backward) = record.reverse_animations()[u32(of_era)].ptr();
	};
	if (era != -1)
		names(who, era);
	else if (is_civilization)
		names(who, 0);
	else
		names(player(u32(who)).race(), player(u32(who)).era());
	return 0;
}

int32_t leader_art_reset(LeaderArt self) {
	self.elapsed() = 0;
	return 0;
}

int32_t leader_art_advance(LeaderArt self, int32_t ms) {
	self.elapsed() = self.elapsed() + u32(ms);
	const int32_t away = i32(u32(self.target()) - u32(self.frame()));
	// The original's absolute value, which leaves INT_MIN as it is.
	const int32_t distance = away < 0 ? i32(0 - u32(away)) : away;
	if (self.elapsed() <= (distance <= 10 ? 100u : 50u)) return 0;
	if (self.frame() == self.target()) {
		if (self.reacting()) {
			self.reacting() = 0;
			self.hold() = 4;
		} else if (self.hold() > 0) {
			self.hold() = self.hold() - 1;
		} else if (self.hold() == 0) {
			if (self.pending_mood() >= 0) {
				const int32_t last = i32(u32(self.frame_count()) - 1);
				self.target() =
				    leader_art_rest_frame(self, frame_at(last, i32(100 - u32(self.pending_mood()))));
				self.pending_mood() = -1;
				leader_art_set_low(self, i32(u32(self.target()) - 5));
				leader_art_set_high(self, i32(u32(self.target()) + 5));
				self.pending_mood() = -1;
			}
			self.hold() = -1;
		}
		// A draw among the sway's frames, as a word.
		const auto draw = [&] {
			const uint32_t span = (u32(self.high()) - u32(self.low()) + 1) & 0xffff;
			return span ? u32(i32(civ3::crt::rand()) % i32(span)) & 0xffff : 0;
		};
		const auto half = [&] { return u32(i32(u32(self.high()) - u32(self.low())) / 2); };
		if (self.target() == self.high()) {
			const uint32_t r = draw();
			self.target() = i32(r - half() + u32(self.low()));
		} else if (self.target() == self.low()) {
			const uint32_t r = draw();
			self.target() = i32(r + u32(self.low()) + half());
		} else {
			self.target() = (civ3::crt::rand() & 1) ? self.low() : self.high();
		}
	}
	if (self.frame() < self.target()) {
		self.forward_shown() = 1;
		self.frame() = i32(u32(self.frame()) + 1);
	} else if (self.frame() > self.target()) {
		self.forward_shown() = 0;
		self.frame() = i32(u32(self.frame()) - 1);
	}
	const int32_t last = i32(u32(self.frame_count()) - 1);
	const auto within = [&](int32_t frame) {
		if (last < 0 || frame < 0) return 0;
		return frame > last ? last : frame;
	};
	if (self.forward_shown())
		civ3::engine::flc_player_decode(self.forward_player(), 0, u32(within(self.frame())), civ3::Sprite(0));
	else
		civ3::engine::flc_player_decode(self.backward_player(), 0, u32(within(i32(u32(self.frame_count()) - u32(self.frame()) - 1))), civ3::Sprite(0));
	self.elapsed() = 0;
	return 0;
}

void leader_art_set_mood(LeaderArt self, int32_t mood) {
	const int32_t last = i32(u32(self.frame_count()) - 1);
	const int32_t frame = rest_frame(frame_at(last, i32(100 - u32(mood))));
	self.pending_mood() = -1;
	rest_around(self, frame, last);
}

void leader_art_close(LeaderArt self) {
	civ3::engine::flc_close(self.forward());
	civ3::engine::flc_close(self.backward());
}

void leader_art_mood_up(LeaderArt self) { react(self, -10, "leader_art_mood_up"); }

void leader_art_mood_down(LeaderArt self) { react(self, 10, "leader_art_mood_down"); }

int32_t leader_art_rest_frame(LeaderArt, int32_t frame) { return rest_frame(frame); }

void leader_art_set_low(LeaderArt self, int32_t frame) {
	self.low() = frame < 0 ? 0 : frame;
	if (self.high() < self.low()) self.high() = self.low();
}

void leader_art_set_high(LeaderArt self, int32_t frame) {
	const int32_t last = i32(u32(self.frame_count()) - 1);
	self.high() = last < frame ? last : frame;
	if (self.low() > self.high()) self.low() = self.high();
}

} // namespace civ3::ui

