#include "civ3/engine/window_state.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/ui/control_node.h"
#include "civ3/guest/code.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/engine/native/window_capture.h"
#include "civ3/engine/native/window_layout.h"
#include "civ3/engine/native/window_manager.h"
#include "civ3/engine/native/window_redraw.h"
#include "civ3/engine/native/window_tooltip.h"
// The window's methods that the controls and the forms that hold them run
// through their vtables (civ3/include/civ3/ui/controls.h): its open and close,
// its leaving the modal windows' stack, a form's refresh and the focus moved to
// a control. The original inlines the getters of the hover, the style's child
// bit and the control list's count, the copies and offsets of its rectangles
// and the telling of the hooks.

#include "civ3/guest/override.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/text_field.h"


namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
CIV3_GLOBAL(tooltip_owner, tooltip_owner, gaddr<Window>);
CIV3_GLOBAL(lost_focus_control, focus_lost, gaddr<Window>);

struct WindowLifecycleHookLayout { vptr vtable; };
struct WindowLifecycleHook : View<WindowLifecycleHook, WindowLifecycleHookLayout> {
	using View::View;
	CIV3_VIRTUAL(notify, 0x1c, void())
};

void tell(rc::Cpu& c, uint32_t depth, gaddr<void> hook) {
	if (hook) WindowLifecycleHook(c, hook.as<WindowLifecycleHook>()).notify_at(c, depth);
}

// The open's rectangle, which its callees read, where the original's frame
// has it: 0x10 bytes below the return address.
constexpr uint32_t rect_depth = 0x10;

// The control with the focus: the one the list's cursor is on.
gaddr<Window> focused(rc::Cpu& c, ControlList list) {
	return list.first() ? ControlNode(c, list.cursor()).control().get() : nullptr;
}

} // namespace

void window_open(rc::Cpu& c, Window self, uint32_t how) {
	if (self.style() & Window::open_style) return;
	if (!(self.style() & Window::made)) return;
	const uint32_t depth = rect_depth;
	self.opening_at(c, depth);
	self.state() |= Window::opened;
	if (!(self.flags() & Window::keeps_hover)) {
		engine::window_system(c).hovered_window().set(nullptr);
		engine::window_system(c).secondary_hovered_window().set(nullptr);
	}
	self.style() |= Window::open_style;
	if (!(how & Window::no_register)) civ3::direct_at<civ3::engine::window_register>(c, depth, self);
	civ3::direct_at<civ3::engine::windows_update>(c, depth);
	if (!(how & Window::no_fit))
		civ3::direct_at<civ3::engine::window_fit>(c, depth, self, u32(self.area_right() - self.area_left()), u32(self.area_bottom() - self.area_top()));
	if (!(how & Window::no_paint)) self.paint_at(c, depth);
	if (self.refreshed_with()) ::civ3::Window(c, self.refreshed_with()).refresh_at(c, depth);
	const ControlList controls = self.controls();
	if (controls.count()) {
		if (const gaddr<Window> control = focused(c, controls)) ::civ3::Window(c, control).set_focus_at(c, depth, 1);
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
	if (child) direct_at<engine::window_invalidate_child>(c, depth, self, rect);
	else direct_at<engine::window_invalidate>(c, depth, self, rect);
	if (const auto jgl = *engine::window_graphics(c)) jgl.invalidate_window_at(c, depth, rect);
	tell(c, depth, self.opened_hook());
	if (engine::captured_window(c).get() == self)
		civ3::direct_at<civ3::engine::window_capture>(c, depth, self, engine::capture_bounds(c));
}

void window_close(rc::Cpu& c, Window self) {
	self.closing(c);
	if (engine::captured_window(c).get() == self) civ3::direct<civ3::engine::window_release_capture>(c, self);
	if (tooltip_owner(c).get() == self) civ3::direct<civ3::engine::tooltip_hide>(c);
	// The hover is forgotten where it is on this window or one it holds.
	const auto hovered = [&] {
		const gaddr<Window> h = engine::window_system(c).hovered_window().get();
		return h ? h : engine::window_system(c).secondary_hovered_window().get();
	};
	if (hovered() == self || civ3::direct<civ3::engine::window_contains>(c, self, civ3::Window(c, hovered()))) {
		engine::window_system(c).hovered_window().set(nullptr);
		engine::window_system(c).secondary_hovered_window().set(nullptr);
	}
	if (engine::window_system(c).input_holder().get() == self) {
		engine::window_system(c).input_holder().set(nullptr);
		self.released(c);
	}
	if (engine::window_system(c).secondary_input_holder().get() == self) engine::window_system(c).secondary_input_holder().set(nullptr);
	if (!(self.style() & Window::open_style)) return;
	self.style() &= ~Window::open_style;
	if (engine::window_system(c).modal_window().get() == self) self.end_modal(c);
	civ3::direct<civ3::engine::windows_update>(c);
	if (const auto jgl = *engine::window_graphics(c)) jgl.invalidate_window(c, UiRect(c, 0));
	tell(c, 0, self.closed_hook());
}

void window_end_modal(rc::Cpu& c, Window self) {
	const uint32_t count = engine::window_system(c).modal_count().get();
	if (!count) return;
	const uint32_t top = count - 1;
	engine::window_system(c).modal_count() = static_cast<int32_t>(top);
	const auto window_at = [&](uint32_t k) { return engine::modal_windows(c)[k]; };
	const auto other_at = [&](uint32_t k) { return engine::modal_companions(c)[k]; };
	if (window_at(top).get() != self) {
		// Taken out from under the top, where it is on the stack at all.
		uint32_t k = 0;
		while (k < top && window_at(k).get() != self) ++k;
		if (k == top) {
			engine::window_system(c).modal_count() = static_cast<int32_t>(count);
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
		engine::window_system(c).modal_other().set(other_at(top - 1).get());
		engine::window_system(c).modal_window().set(window_at(top - 1).get());
	} else {
		engine::window_system(c).modal_window().set(nullptr);
	}
}

void window_refresh(rc::Cpu& c, Form self) {
	const Window w = self.window();
	if (w.state() & Window::painting) return;
	if (!civ3::direct<civ3::engine::window_shown>(c, self.as<civ3::Window>())) return;
	w.state() |= Window::painting;
	engine::window_system(c).handling().set(self.as<Window>());
	// The original leaves in ecx what window_shown left there: the hook
	// takes no `this`.
	if (const Code<void()> hook = self.draw_hook()) hook(c);
	self.as<::civ3::Window>().paint(c);
	w.state() &= ~Window::painting;
	civ3::direct<civ3::engine::window_blit>(c, self);
}

namespace {
uint64_t g_focus_lost_writes = 0;
} // namespace

void set_focus_lost(rc::Cpu& c, Window control) {
	lost_focus_control(c) = control.ptr();
	++g_focus_lost_writes;
}

uint64_t focus_lost_writes() { return g_focus_lost_writes; }

void window_focus(rc::Cpu& c, Window self, Window control) {
	const ControlList controls = self.controls();
	if (!control || !controls.count()) return;
	const gaddr<Window> old = focused(c, controls);
	if (control == old) return;
	set_focus_lost(c, Window(c, old));
	if (!control_list_has(c, controls, control.as<TextField>())) return;
	if (old && controls.count() > 1) ::civ3::Window(c, old).set_focus(c, 0);
	if (const gaddr<Window> now = focused(c, controls)) ::civ3::Window(c, now).set_focus(c, 1);
}

} // namespace civ3::ui

CIV3_ADAPTER(window_open, civ3::ui::window_open);
CIV3_ADAPTER(window_close, civ3::ui::window_close);
CIV3_ADAPTER(window_end_modal, civ3::ui::window_end_modal);
CIV3_ADAPTER(window_refresh, civ3::ui::window_refresh);
CIV3_ADAPTER(window_focus, civ3::ui::window_focus);
