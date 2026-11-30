#include "civ3/ui/controls.h"
#include "civ3/engine/state.h"
#include "civ3/engine/flc.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/drawing.h"

#include "civ3/guest/global.h"
#include "platform/timer.h"
#include "civ3/ui/leader_art.h"

#include <climits>

#include "civ3/crt/runtime.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/paths.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/override.h"
#include "civ3/game/state.h"

namespace civ3::ui {

namespace {

// Frame index at `percent` (clamped to [4, 96]) of `last`.
int32_t frame_at(int32_t last, int32_t percent) {
	if (percent < 4)
		percent = 4;
	else if (percent > 0x60)
		percent = 0x60;
	return static_cast<int32_t>(static_cast<uint32_t>(last) * static_cast<uint32_t>(percent)) / 100;
}

int32_t rest_frame(int32_t frame) {
	if (frame > 4 && frame < 0x10) return frame >= 10 ? 0x10 : 4;
	if (frame > 0xe && frame < 0x1a) return frame >= 0x14 ? 0x1a : 0xe;
	if (frame > 0x4a && frame < 0x56) return frame >= 0x50 ? 0x56 : 0x4a;
	if (frame > 0x5e && frame < 0x6a) return frame >= 0x64 ? 0x6a : 0x5e;
	return frame;
}

// Set target frame and idle sway bounds (+/-5 frames, clamped to [0, last]).
void rest_around(LeaderArt* self, int32_t frame, int32_t last) {
	self->target = frame;
	const int32_t below = static_cast<int32_t>(static_cast<uint32_t>(frame) - 5), above = static_cast<int32_t>(static_cast<uint32_t>(frame) + 5);
	self->low = below < 0 ? 0 : below;
	self->high = last < above ? last : above;
	if (self->low > self->high) self->low = self->high;
}

// Shift target by `by` percent and save current mood to restore after holding.
void react(LeaderArt* self, int32_t by, const char* fn) {
	if (self->reacting) return;
	const int32_t last = static_cast<int32_t>(static_cast<uint32_t>(self->frame_count) - 1);
	const int32_t scaled = static_cast<int32_t>(static_cast<uint32_t>(self->target) * 100);
	if (last == 0 || (scaled == INT_MIN && last == -1)) divide_error(fn);
	const int32_t percent = scaled / last;
	self->pending_mood = -1;
	rest_around(self, rest_frame(frame_at(last, static_cast<int32_t>(static_cast<uint32_t>(percent) + static_cast<uint32_t>(by)))), last);
	self->pending_mood = static_cast<int32_t>(100 - static_cast<uint32_t>(percent));
	self->reacting = 1;
}

void release_player(FlcPlayer* player) {
	civ3::engine::flc_player_release(player);
	civ3::engine::sprite_release(&player->sprite);
}

void destruct_flc(Flc* flc) {
	civ3::engine::flc_close(flc);
	release_player(flc);
}

} // namespace

LeaderArt* leader_art_construct(LeaderArt* self) {
	new (self) LeaderArt;
	civ3::engine::surface_construct(&self->surface);
	civ3::engine::flc_construct(&self->forward);
	civ3::engine::flc_player_construct(&self->forward_player);
	civ3::engine::flc_construct(&self->backward);
	civ3::engine::flc_player_construct(&self->backward_player);
	return self;
}

} // namespace civ3::ui

// The deleting destructor (0x004c80d0), the vtable's slot 0.
void civ3::LeaderArt::delete_with(uint32_t a0) {
	LeaderArt* self = this;
	int32_t flags = static_cast<int32_t>(a0);
	destruct();
	if (flags & 1) crt::operator_delete(self);
}

void civ3::LeaderArt::destruct() {
	LeaderArt* self = this;
	ui::release_player(&self->backward_player);
	ui::destruct_flc(&self->backward);
	ui::release_player(&self->forward_player);
	ui::destruct_flc(&self->forward);
	civ3::engine::surface_destruct(&self->surface);
}

int32_t civ3::LeaderArt::load(int32_t who, bool is_civilization, int32_t era) {
	LeaderArt* self = this;
	char* forward_name_storage{};
	char*& forward_name = forward_name_storage;
	char* backward_name_storage{};
	char*& backward_name = backward_name_storage;
	forward_name = nullptr;
	backward_name = nullptr;
	self->files(&forward_name, &backward_name, who, is_civilization, era);
	const auto open = [&](Flc* flc, FlcPlayer* player, const char* name) {
		char* const path = the_scenario().resolve(name, true);
		civ3::engine::flc_open(flc, path, flc->load_flags, nullptr, 1u);
		civ3::engine::flc_player_attach(player, flc, 0);
	};
	open(&self->forward, &self->forward_player, forward_name);
	open(&self->backward, &self->backward_player, backward_name);
	int32_t count = 0;
	if (self->forward.data) {
		FlcHeader* header = self->forward.header;
		count = static_cast<int32_t>(uint32_t{header->frames_per_direction} * uint32_t{header->directions});
	}
	self->frame_count = count;
	self->pending_mood = -1;
	const int32_t middle = count / 2;
	self->frame = middle;
	ui::rest_around(self, ui::rest_frame(middle), static_cast<int32_t>(static_cast<uint32_t>(count) - 1));
	self->forward_shown = 1;
	self->reacting = 0;
	self->hold = -1;
	civ3::engine::flc_player_decode(&self->forward_player, 0, static_cast<uint32_t>(middle), nullptr);
	civ3::engine::flc_player_decode(&self->backward_player, 0, static_cast<uint32_t>(self->frame_count) - static_cast<uint32_t>(self->frame) - 1, nullptr);
	return 0;
}

uint32_t civ3::LeaderArt::draw(uint32_t since, Surface* surface) {
	LeaderArt* self = this;
	const uint32_t now = platform::timer::milliseconds();
	self->advance(static_cast<int32_t>(now - since));
	FlcPlayer* player = self->forward_shown ? &self->forward_player : &self->backward_player;
	civ3::engine::sprite_draw(&player->sprite, surface, 0, 0, engine::window_palette());
	return now;
}

int32_t civ3::LeaderArt::files(char** forward, char** backward, int32_t who,
                               bool is_civilization, int32_t era) {
	const auto names = [&](int32_t civilization, int32_t of_era) {
		biq::Civilization* record = &the_scenario().civilizations[civilization];
		(*forward) = record->forward_animations[of_era].ptr();
		(*backward) = record->reverse_animations[of_era].ptr();
	};
	if (era != -1)
		names(who, era);
	else if (is_civilization)
		names(who, 0);
	else
		names(player(who)->race, player(who)->era);
	return 0;
}

int32_t civ3::LeaderArt::reset() {
	LeaderArt* self = this;
	self->elapsed = 0;
	return 0;
}

int32_t civ3::LeaderArt::advance(int32_t ms) {
	LeaderArt* self = this;
	self->elapsed = self->elapsed + static_cast<uint32_t>(ms);
	const int32_t away = static_cast<int32_t>(static_cast<uint32_t>(self->target) - static_cast<uint32_t>(self->frame));
	// The original's absolute value, which leaves INT_MIN as it is.
	const int32_t distance = away < 0 ? static_cast<int32_t>(0 - static_cast<uint32_t>(away)) : away;
	if (self->elapsed <= (distance <= 10 ? 100u : 50u)) return 0;
	if (self->frame == self->target) {
		if (self->reacting) {
			self->reacting = 0;
			self->hold = 4;
		} else if (self->hold > 0) {
			self->hold = self->hold - 1;
		} else if (self->hold == 0) {
			if (self->pending_mood >= 0) {
				const int32_t last = static_cast<int32_t>(static_cast<uint32_t>(self->frame_count) - 1);
				self->target =
				    self->rest_frame(ui::frame_at(last, static_cast<int32_t>(100 - static_cast<uint32_t>(self->pending_mood))));
				self->pending_mood = -1;
				self->set_low(static_cast<int32_t>(static_cast<uint32_t>(self->target) - 5));
				self->set_high(static_cast<int32_t>(static_cast<uint32_t>(self->target) + 5));
				self->pending_mood = -1;
			}
			self->hold = -1;
		}
		// Random 16-bit offset within the sway range.
		const auto draw = [&] {
			const uint32_t span = (static_cast<uint32_t>(self->high) - static_cast<uint32_t>(self->low) + 1) & 0xffff;
			return span ? static_cast<uint32_t>(static_cast<int32_t>(civ3::crt::rand()) % static_cast<int32_t>(span)) & 0xffff : 0;
		};
		const auto half = [&] { return static_cast<uint32_t>(static_cast<int32_t>(static_cast<uint32_t>(self->high) - static_cast<uint32_t>(self->low)) / 2); };
		if (self->target == self->high) {
			const uint32_t r = draw();
			self->target = static_cast<int32_t>(r - half() + static_cast<uint32_t>(self->low));
		} else if (self->target == self->low) {
			const uint32_t r = draw();
			self->target = static_cast<int32_t>(r + static_cast<uint32_t>(self->low) + half());
		} else {
			self->target = (civ3::crt::rand() & 1) ? self->low : self->high;
		}
	}
	if (self->frame < self->target) {
		self->forward_shown = 1;
		self->frame = static_cast<int32_t>(static_cast<uint32_t>(self->frame) + 1);
	} else if (self->frame > self->target) {
		self->forward_shown = 0;
		self->frame = static_cast<int32_t>(static_cast<uint32_t>(self->frame) - 1);
	}
	const int32_t last = static_cast<int32_t>(static_cast<uint32_t>(self->frame_count) - 1);
	const auto within = [&](int32_t frame) {
		if (last < 0 || frame < 0) return 0;
		return frame > last ? last : frame;
	};
	if (self->forward_shown)
		civ3::engine::flc_player_decode(&self->forward_player, 0, static_cast<uint32_t>(within(self->frame)), nullptr);
	else
		civ3::engine::flc_player_decode(&self->backward_player, 0, static_cast<uint32_t>(within(static_cast<int32_t>(static_cast<uint32_t>(self->frame_count) - static_cast<uint32_t>(self->frame) - 1))), nullptr);
	self->elapsed = 0;
	return 0;
}

void civ3::LeaderArt::set_mood(int32_t mood) {
	LeaderArt* self = this;
	const int32_t last = static_cast<int32_t>(static_cast<uint32_t>(self->frame_count) - 1);
	const int32_t frame = ui::rest_frame(ui::frame_at(last, static_cast<int32_t>(100 - static_cast<uint32_t>(mood))));
	self->pending_mood = -1;
	ui::rest_around(self, frame, last);
}

void civ3::LeaderArt::close() {
	LeaderArt* self = this;
	civ3::engine::flc_close(&self->forward);
	civ3::engine::flc_close(&self->backward);
}

void civ3::LeaderArt::mood_up() { ui::react(this, -10, "leader_art_mood_up"); }

void civ3::LeaderArt::mood_down() { ui::react(this, 10, "leader_art_mood_down"); }

int32_t civ3::LeaderArt::rest_frame(int32_t frame) { return ui::rest_frame(frame); }

void civ3::LeaderArt::set_low(int32_t frame) {
	LeaderArt* self = this;
	self->low = frame < 0 ? 0 : frame;
	if (self->high < self->low) self->high = self->low;
}

void civ3::LeaderArt::set_high(int32_t frame) {
	LeaderArt* self = this;
	const int32_t last = static_cast<int32_t>(static_cast<uint32_t>(self->frame_count) - 1);
	self->high = last < frame ? last : frame;
	if (self->low > self->high) self->low = self->high;
}

