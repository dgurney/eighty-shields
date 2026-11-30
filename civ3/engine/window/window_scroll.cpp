#include "civ3/engine/window.h"
#include "civ3/guest/override.h"
#include "civ3/ui/scroll_bar.h"

void civ3::Window::scroll_v_to(int32_t position) {
	Window* window = this;
	ScrollBar* bar = static_cast<ScrollBar*>(window->scroll_v);
	if (bar) bar->set_position(position);
}

void civ3::Window::scroll_h_to(int32_t position) {
	Window* window = this;
	ScrollBar* bar = static_cast<ScrollBar*>(window->scroll_h);
	if (bar) bar->set_position(position);
}

void civ3::Window::scroll_v_range(int32_t minimum, int32_t maximum) {
	Window* window = this;
	ScrollBar* bar = static_cast<ScrollBar*>(window->scroll_v);
	if (bar) bar->set_range(minimum, maximum);
}

void civ3::Window::scroll_h_range(int32_t minimum, int32_t maximum) {
	Window* window = this;
	ScrollBar* bar = static_cast<ScrollBar*>(window->scroll_h);
	if (bar) bar->set_range(minimum, maximum);
}

void civ3::Window::scroll_v_page(int32_t page) {
	Window* window = this;
	ScrollBar* bar = static_cast<ScrollBar*>(window->scroll_v);
	if (bar) bar->page = page;
}

void civ3::Window::scroll_h_page(int32_t page) {
	Window* window = this;
	ScrollBar* bar = static_cast<ScrollBar*>(window->scroll_h);
	if (bar) bar->page = page;
}

