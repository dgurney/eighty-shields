#include "civ3/ui/scroll_bar.h"

#include <utility>

namespace civ3::ui {

void scroll_bar_set_range(ScrollBar self, int32_t minimum, int32_t maximum) {
	self.reversed() = minimum >= maximum;
	if (minimum >= maximum) std::swap(minimum, maximum);
	self.minimum() = minimum;
	self.maximum() = maximum;
	self.position() = minimum;
	self.form().window().refresh();
}

void scroll_bar_set_position(ScrollBar self, int32_t position) {
	window_handling() = self.form().window().parent().get().as<Window>();
	const int32_t low = self.minimum(), high = self.maximum();
	if (position < low) position = low;
	else if (position > high) position = high;
	if (self.reversed())
		position = static_cast<int32_t>(static_cast<uint32_t>(high) - static_cast<uint32_t>(position) +
		                                static_cast<uint32_t>(low));
	self.position() = position;
	self.form().window().refresh();
}

void scroll_bar_reset_thumb(ScrollBar self) {
	self.thumb().left() = 0;
	self.thumb().top() = 0;
	self.thumb().right() = self.button_size();
	self.thumb().bottom() = self.button_size();
	if (self.border() != -1) {
		self.thumb().left() = 1;
		self.thumb().top() += 1;
		self.thumb().right() -= 1;
		self.thumb().bottom() -= 1;
	}
}

void scroll_bar_set_button_size(ScrollBar self, int32_t size) {
	self.button_size() = size;
	scroll_bar_reset_thumb(self);
}

} // namespace civ3::ui

