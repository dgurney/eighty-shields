#include "civ3/ui/scroll_bar.h"

#include <utility>

namespace civ3::ui {

void scroll_bar_set_range(rc::Cpu& c, ScrollBar self, int32_t minimum, int32_t maximum) {
	self.reversed() = minimum >= maximum;
	if (minimum >= maximum) std::swap(minimum, maximum);
	self.minimum() = minimum;
	self.maximum() = maximum;
	self.position() = minimum;
	call_virtual(c, self.addr, Window::refresh_slot);
}

void scroll_bar_set_position(rc::Cpu& c, ScrollBar self, int32_t position) {
	rc::wr32(c.mem, globals::window_handling, self.form().window().parent());
	const int32_t low = self.minimum(), high = self.maximum();
	if (position < low) position = low;
	else if (position > high) position = high;
	if (self.reversed())
		position = static_cast<int32_t>(static_cast<uint32_t>(high) - static_cast<uint32_t>(position) +
		                                static_cast<uint32_t>(low));
	self.position() = position;
	call_virtual(c, self.addr, Window::refresh_slot);
}

void scroll_bar_reset_thumb(rc::Cpu&, ScrollBar self) {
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

void scroll_bar_set_button_size(rc::Cpu& c, ScrollBar self, int32_t size) {
	self.button_size() = size;
	direct<scroll_bar_reset_thumb>(c, self);
}

} // namespace civ3::ui

CIV3_ADAPTER(scroll_bar_set_range, civ3::ui::scroll_bar_set_range);
CIV3_ADAPTER(scroll_bar_set_position, civ3::ui::scroll_bar_set_position);
CIV3_ADAPTER(scroll_bar_reset_thumb, civ3::ui::scroll_bar_reset_thumb);
CIV3_ADAPTER(scroll_bar_set_button_size, civ3::ui::scroll_bar_set_button_size);
