#include "civ3/ui/scroll_bar.h"
#include "civ3/engine/state.h"
#include "civ3/ui/state.h"

#include <utility>

namespace civ3::ui {
namespace {

// Slot mapping for the twelve arrow sprites cut from Art/Scroll.PCX.
constexpr uint32_t button_slots[12] = {3, 4, 5, 9, 10, 11, 0, 1, 2, 6, 7, 8};

int32_t set_defaults(Sprite (&buttons)[12], Sprite* thumb, Sprite* track) {
	ScrollBarLiveDefaults* defaults = &the_scroll_bar_live_defaults();
	const int32_t width = thumb->width;
	for (uint32_t k = 0; k < 12; ++k)
		defaults->arrows[static_cast<int32_t>(button_slots[k])] = &buttons[k];
	defaults->thumb = thumb;
	defaults->track = track;
	scroll_bar_width() = width;
	return width;
}

} // namespace

// 0x0054caf0
int32_t scroll_bar_defaults_large() {
	return set_defaults(scroll_arrow_sprites(), &scroll_thumb_sprite(), &scroll_track_sprite());
}

// 0x0054cb90
int32_t scroll_bar_defaults_small() {
	return set_defaults(small_scroll_arrow_sprites(), &small_scroll_thumb_sprite(), &small_scroll_track_sprite());
}

} // namespace civ3::ui

void civ3::ScrollBar::set_range(int32_t minimum, int32_t maximum) {
	ScrollBar* self = this;
	self->reversed = minimum >= maximum;
	if (minimum >= maximum) std::swap(minimum, maximum);
	self->minimum = minimum;
	self->maximum = maximum;
	self->position = minimum;
	self->refresh();
}

void civ3::ScrollBar::set_position(int32_t position) {
	ScrollBar* self = this;
	engine::window_handling() = static_cast<Window*>(self->parent);
	const int32_t low = self->minimum, high = self->maximum;
	if (position < low) position = low;
	else if (position > high) position = high;
	if (self->reversed)
		position = static_cast<int32_t>(static_cast<uint32_t>(high) - static_cast<uint32_t>(position) +
		                                static_cast<uint32_t>(low));
	self->position = position;
	self->refresh();
}

void civ3::ScrollBar::reset_thumb() {
	ScrollBar* self = this;
	self->thumb.left = 0;
	self->thumb.top = 0;
	self->thumb.right = self->button_size;
	self->thumb.bottom = self->button_size;
	if (self->border != -1) {
		self->thumb.left = 1;
		self->thumb.top += 1;
		self->thumb.right -= 1;
		self->thumb.bottom -= 1;
	}
}

void civ3::ScrollBar::set_button_size(int32_t size) {
	ScrollBar* self = this;
	self->button_size = size;
	self->reset_thumb();
}

