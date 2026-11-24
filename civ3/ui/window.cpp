// The window's methods that the controls and the forms that hold them run
// through their vtables (civ3/include/civ3/ui/controls.h): its open and close,
// its leaving the modal windows' stack, a form's refresh and the focus moved to
// a control. The original inlines the getters of the hover, the style's child
// bit and the control list's count, the copies and offsets of its rectangles
// and the telling of the hooks.

#include "civ3/guest/override.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/text_field.h"

CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(window_blit);
CIV3_HAND_WRITTEN(window_register);
CIV3_HAND_WRITTEN(windows_update);
CIV3_HAND_WRITTEN(window_fit);
CIV3_HAND_WRITTEN(window_invalidate);
CIV3_HAND_WRITTEN(window_invalidate_child);
CIV3_HAND_WRITTEN(window_capture);
CIV3_HAND_WRITTEN(window_release_capture);
CIV3_HAND_WRITTEN(window_contains);
CIV3_HAND_WRITTEN(tooltip_hide);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
uint32_t state(rc::Cpu& c, uint32_t offset) { return rc::rd32(c.mem, globals::ui_defaults + offset); }
void set_state(rc::Cpu& c, uint32_t offset, uint32_t v) { rc::wr32(c.mem, globals::ui_defaults + offset, v); }

// A hook told of an open or a close (its slot 0x1c), where there is one.
constexpr uint32_t hook_slot = 0x1c;
void tell(rc::Cpu& c, uint32_t depth, uint32_t hook) {
	if (hook) virtual_at(c, depth, hook, hook_slot);
}

// jgl's slot that is given the rectangle of the screen that changed, or none.
constexpr uint32_t jgl_changed = 0x30;

// The open's rectangle, which its callees read, where the original's frame
// has it: 0x10 bytes below the return address.
constexpr uint32_t rect_depth = 0x10;

// The control with the focus: the one the list's cursor is on.
uint32_t focused(rc::Cpu& c, ControlList list) {
	return list.first() ? rc::rd32(c.mem, list.cursor() + ControlList::node_control) : 0;
}

} // namespace

void window_open(rc::Cpu& c, Window self, uint32_t how) {
	if (self.style() & Window::open_style) return;
	if (!(self.style() & Window::made)) return;
	const uint32_t depth = rect_depth;
	virtual_at(c, depth, self.addr, Window::opening_slot);
	self.state() |= Window::opened;
	if (!(self.flags() & Window::keeps_hover)) {
		set_state(c, window_state::hovered_window, 0);
		set_state(c, window_state::hovered_window2, 0);
	}
	self.style() |= Window::open_style;
	if (!(how & Window::no_register)) method_at(c, depth, civ3_window_register, self.addr);
	call_at(c, depth, civ3_windows_update);
	if (!(how & Window::no_fit))
		method_at(c, depth, civ3_window_fit, self.addr,
		          {u32(self.area_right() - self.area_left()), u32(self.area_bottom() - self.area_top())});
	if (!(how & Window::no_paint)) virtual_at(c, depth, self.addr, Window::paint_slot);
	if (self.refreshed_with()) virtual_at(c, depth, self.refreshed_with(), Window::refresh_slot);
	const ControlList controls = self.controls();
	if (controls.count()) {
		if (const uint32_t control = focused(c, controls)) virtual_at(c, depth, control, Window::set_focus_slot, {1});
	}
	// The rectangle it covers, from its own corner: on the screen for a
	// child, else the one it is made with.
	const uint32_t rect = c.esp - rect_depth;
	const bool child = self.style() & Window::child;
	const int32_t l = child ? self.left() : self.area_left(), t = child ? self.top() : self.area_top();
	const int32_t r = child ? self.right() : self.area_right(), b = child ? self.bottom() : self.area_bottom();
	rc::wr32(c.mem, rect, 0);
	rc::wr32(c.mem, rect + 4, 0);
	rc::wr32(c.mem, rect + 8, u32(r - l));
	rc::wr32(c.mem, rect + 12, u32(b - t));
	method_at(c, depth, child ? civ3_window_invalidate_child : civ3_window_invalidate, self.addr, {rect});
	if (const uint32_t jgl = rc::rd32(c.mem, globals::jgl)) virtual_at(c, depth, jgl, jgl_changed, {rect});
	tell(c, depth, self.opened_hook());
	if (rc::rd32(c.mem, globals::window_captured) == self.addr)
		method_at(c, depth, civ3_window_capture, self.addr, {globals::window_capture_state});
}

void window_close(rc::Cpu& c, Window self) {
	call_virtual(c, self.addr, Window::closing_slot);
	if (rc::rd32(c.mem, globals::window_captured) == self.addr) call_method(c, civ3_window_release_capture, self.addr);
	if (rc::rd32(c.mem, globals::tooltip_owner) == self.addr) call(c, civ3_tooltip_hide);
	// The hover is forgotten where it is on this window or one it holds.
	const auto hovered = [&] {
		const uint32_t h = state(c, window_state::hovered_window);
		return h ? h : state(c, window_state::hovered_window2);
	};
	if (hovered() == self.addr || call_method(c, civ3_window_contains, self.addr, {hovered()})) {
		set_state(c, window_state::hovered_window, 0);
		set_state(c, window_state::hovered_window2, 0);
	}
	if (state(c, window_state::input) == self.addr) {
		set_state(c, window_state::input, 0);
		call_virtual(c, self.addr, Window::released_slot);
	}
	if (state(c, window_state::input2) == self.addr) set_state(c, window_state::input2, 0);
	if (!(self.style() & Window::open_style)) return;
	self.style() &= ~Window::open_style;
	if (state(c, window_state::modal_window) == self.addr) call_virtual(c, self.addr, Window::end_modal_slot);
	call(c, civ3_windows_update);
	if (const uint32_t jgl = rc::rd32(c.mem, globals::jgl)) call_virtual(c, jgl, jgl_changed, {0});
	tell(c, 0, self.closed_hook());
}

void window_end_modal(rc::Cpu& c, Window self) {
	const uint32_t count = state(c, window_state::modal_count);
	if (!count) return;
	const uint32_t top = count - 1;
	set_state(c, window_state::modal_count, top);
	const auto window_at = [&](uint32_t k) { return globals::modal_windows + 4 * k; };
	const auto other_at = [&](uint32_t k) { return globals::modal_others + 4 * k; };
	if (rc::rd32(c.mem, window_at(top)) != self.addr) {
		// Taken out from under the top, where it is on the stack at all.
		uint32_t k = 0;
		while (k < top && rc::rd32(c.mem, window_at(k)) != self.addr) ++k;
		if (k == top) {
			set_state(c, window_state::modal_count, count);
			return;
		}
		for (; k < top; ++k) {
			rc::wr32(c.mem, window_at(k), rc::rd32(c.mem, window_at(k + 1)));
			rc::wr32(c.mem, other_at(k), rc::rd32(c.mem, other_at(k + 1)));
		}
		return;
	}
	rc::wr32(c.mem, other_at(top), 0);
	rc::wr32(c.mem, window_at(top), 0);
	if (top) {
		set_state(c, window_state::modal_other, rc::rd32(c.mem, other_at(top - 1)));
		set_state(c, window_state::modal_window, rc::rd32(c.mem, window_at(top - 1)));
	} else {
		set_state(c, window_state::modal_window, 0);
	}
}

void window_refresh(rc::Cpu& c, Form self) {
	const Window w = self.window();
	if (w.state() & Window::painting) return;
	if (!call_method(c, civ3_window_shown, self.addr)) return;
	w.state() |= Window::painting;
	rc::wr32(c.mem, globals::window_handling, self.addr);
	// The original leaves in ecx what window_shown left there: the hook
	// takes no `this`.
	if (const uint32_t hook = self.draw_hook()) civ3::call_indirect(c, hook);
	call_virtual(c, self.addr, Window::paint_slot);
	w.state() &= ~Window::painting;
	call_method(c, civ3_window_blit, self.addr);
}

namespace {
uint64_t g_focus_lost_writes = 0;
} // namespace

void set_focus_lost(rc::Cpu& c, uint32_t control) {
	rc::wr32(c.mem, globals::focus_lost, control);
	++g_focus_lost_writes;
}

uint64_t focus_lost_writes() { return g_focus_lost_writes; }

void window_focus(rc::Cpu& c, Window self, uint32_t control) {
	const ControlList controls = self.controls();
	if (!control || !controls.count()) return;
	const uint32_t old = focused(c, controls);
	if (control == old) return;
	set_focus_lost(c, old);
	if (!control_list_has(c, controls, control)) return;
	if (old && controls.count() > 1) call_virtual(c, old, Window::set_focus_slot, {0});
	if (const uint32_t now = focused(c, controls)) call_virtual(c, now, Window::set_focus_slot, {1});
}

} // namespace civ3::ui

CIV3_ADAPTER(window_open, civ3::ui::window_open);
CIV3_ADAPTER(window_close, civ3::ui::window_close);
CIV3_ADAPTER(window_end_modal, civ3::ui::window_end_modal);
CIV3_ADAPTER(window_refresh, civ3::ui::window_refresh);
CIV3_ADAPTER(window_focus, civ3::ui::window_focus);
