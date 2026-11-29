#include "civ3/engine/window_state.h"
#include "civ3/engine/state.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/ui/control_node.h"
#include "civ3/guest/code.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/engine/window.h"
// The window's methods that the controls and the forms that hold them run
// through their vtables (civ3/include/civ3/ui/controls.h): its open and close,
// its leaving the modal windows' stack, a form's refresh and the focus moved to
// a control. The original inlines the getters of the hover, the style's child
// bit and the control list's count, the copies and offsets of its rectangles
// and the telling of the hooks.

#include "civ3/guest/override.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/state.h"
#include "civ3/ui/text_field.h"

namespace civ3::ui {

namespace {

struct WindowLifecycleHookLayout { vptr vtable; };
struct WindowLifecycleHook : View<WindowLifecycleHook, WindowLifecycleHookLayout> {
	using View::View;
	CIV3_VIRTUAL(notify, 0x1c, void())
};

void tell(gaddr<void> hook) {
	if (hook) WindowLifecycleHook(hook.as<WindowLifecycleHook>()).notify();
}

// The open's rectangle, which its callees read, where the original's frame
// has it: 0x10 bytes below the return address.

// The control with the focus: the one the list's cursor is on.
gaddr<Window> focused(ControlList list) {
	return list.first() ? ControlNode(list.cursor()).control().get() : nullptr;
}

} // namespace

void window_open(Window self, uint32_t how) {
	if (self.style() & Window::open_style) return;
	if (!(self.style() & Window::made)) return;
	self.opening();
	self.state() |= Window::opened;
	if (!(self.flags() & Window::keeps_hover)) {
		engine::window_system().hovered_window().set(nullptr);
		engine::window_system().secondary_hovered_window().set(nullptr);
	}
	self.style() |= Window::open_style;
	if (!(how & Window::no_register)) civ3::engine::window_register(self);
	civ3::engine::windows_update();
	if (!(how & Window::no_fit))
		civ3::engine::window_fit(self, static_cast<uint32_t>(self.area_right() - self.area_left()), static_cast<uint32_t>(self.area_bottom() - self.area_top()));
	if (!(how & Window::no_paint)) self.paint();
	if (self.refreshed_with()) ::civ3::Window(self.refreshed_with()).refresh();
	const ControlList controls = self.controls();
	if (controls.count()) {
		if (const gaddr<Window> control = focused(controls)) ::civ3::Window(control).set_focus(1);
	}
	// The rectangle it covers, from its own corner: on the screen for a
	// child, else the one it is made with.
	civ3::storage_t<UiRect> rect_storage{};
	const UiRect rect = civ3::local_view<UiRect>(rect_storage);
	const bool child = self.style() & Window::child;
	const int32_t l = child ? self.left() : self.area_left(), t = child ? self.top() : self.area_top();
	const int32_t r = child ? self.right() : self.area_right(), b = child ? self.bottom() : self.area_bottom();
	rect.left() = 0;
	rect.top() = 0;
	rect.right() = r - l;
	rect.bottom() = b - t;
	if (child) engine::window_invalidate_child(self, rect);
	else engine::window_invalidate(self, rect);
	if (const auto jgl = engine::window_graphics()) jgl.invalidate_window(rect);
	tell(self.opened_hook());
	if (engine::captured_window().get() == self)
		civ3::engine::window_capture(self, engine::capture_bounds());
}

void window_close(Window self) {
	self.closing();
	if (engine::captured_window().get() == self) civ3::engine::window_release_capture(self);
	if (tooltip_owner().get() == self) civ3::engine::tooltip_hide();
	// The hover is forgotten where it is on this window or one it holds.
	const auto hovered = [&] {
		const gaddr<Window> h = engine::window_system().hovered_window().get();
		return h ? h : engine::window_system().secondary_hovered_window().get();
	};
	if (hovered() == self || civ3::engine::window_contains(self, civ3::Window(hovered()))) {
		engine::window_system().hovered_window().set(nullptr);
		engine::window_system().secondary_hovered_window().set(nullptr);
	}
	if (engine::window_system().input_holder().get() == self) {
		engine::window_system().input_holder().set(nullptr);
		self.released();
	}
	if (engine::window_system().secondary_input_holder().get() == self) engine::window_system().secondary_input_holder().set(nullptr);
	if (!(self.style() & Window::open_style)) return;
	self.style() &= ~Window::open_style;
	if (engine::window_system().modal_window().get() == self) self.end_modal();
	civ3::engine::windows_update();
	if (const auto jgl = engine::window_graphics()) jgl.invalidate_window(UiRect(0));
	tell(self.closed_hook());
}

void window_end_modal(Window self) {
	const uint32_t count = engine::window_system().modal_count().get();
	if (!count) return;
	const uint32_t top = count - 1;
	engine::window_system().modal_count() = static_cast<int32_t>(top);
	const auto window_at = [&](uint32_t k) { return engine::modal_windows()[k]; };
	const auto other_at = [&](uint32_t k) { return engine::modal_others()[k]; };
	if (window_at(top).get() != self) {
		// Taken out from under the top, where it is on the stack at all.
		uint32_t k = 0;
		while (k < top && window_at(k).get() != self) ++k;
		if (k == top) {
			engine::window_system().modal_count() = static_cast<int32_t>(count);
			return;
		}
		for (; k < top; ++k) {
			window_at(k).set(window_at(k + 1).get());
			other_at(k).set(other_at(k + 1).get());
		}
		return;
	}
	other_at(top).set(nullptr);
	window_at(top).set(nullptr);
	if (top) {
		engine::window_system().modal_other().set(other_at(top - 1).get());
		engine::window_system().modal_window().set(window_at(top - 1).get());
	} else {
		engine::window_system().modal_window().set(nullptr);
	}
}

void window_refresh(Form self) {
	const Window w = self.window();
	if (w.state() & Window::painting) return;
	if (!civ3::engine::window_shown(self.as<civ3::Window>())) return;
	w.state() |= Window::painting;
	engine::window_system().handling().set(self.as<Window>());
	// The original leaves in ecx what window_shown left there: the hook
	// takes no `this`.
	if (const Code<void()> hook = self.draw_hook()) hook();
	self.as<::civ3::Window>().paint();
	w.state() &= ~Window::painting;
	civ3::engine::window_blit(self);
}

namespace {
uint64_t g_focus_lost_writes = 0;
} // namespace

void set_focus_lost(Window control) {
	focus_lost() = control.ptr();
	++g_focus_lost_writes;
}

uint64_t focus_lost_writes() { return g_focus_lost_writes; }

void window_focus(Window self, Window control) {
	const ControlList controls = self.controls();
	if (!control || !controls.count()) return;
	const gaddr<Window> old = focused(controls);
	if (control == old) return;
	set_focus_lost(Window(old));
	if (!control_list_has(controls, control.as<TextField>())) return;
	if (old && controls.count() > 1) ::civ3::Window(old).set_focus(0);
	if (const gaddr<Window> now = focused(controls)) ::civ3::Window(now).set_focus(1);
}

int32_t screen_width() {
	const engine::WindowGraphics graphics = engine::window_graphics();
	return graphics ? static_cast<int32_t>(graphics.width()) : 0;
}
int32_t screen_height() {
	const engine::WindowGraphics graphics = engine::window_graphics();
	return graphics ? static_cast<int32_t>(graphics.height()) : 0;
}

} // namespace civ3::ui

