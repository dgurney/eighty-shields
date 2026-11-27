#include "hle/hle.h"
#include "platform/host/user.h"
#include "platform/host/rounds.h"
#include "platform/host/gdi.h"
#include "platform/window.h"
#include "platform/clipboard.h"
#include "platform/rect_storage.h"
#include "platform/display.h"
#include "platform/dialog.h"
#include "platform/input.h"
#include "platform/timer.h"

namespace hle {
using namespace platform::host::user;

uint32_t g_clipboard = 0; // text handed out by GetClipboardData (owned by the "system")
void write_msg(uint32_t p, const platform::window::Message& m) {
	wr32(p, m.window);
	wr32(p + 4, m.message);
	wr32(p + 8, m.wparam);
	wr32(p + 12, m.lparam);
	wr32(p + 16, m.time);
	wr32(p + 20, static_cast<uint32_t>(m.x));
	wr32(p + 24, static_cast<uint32_t>(m.y));
}
platform::window::Message read_msg(uint32_t p) {
	return {rd32(p), rd32(p + 4), rd32(p + 8), rd32(p + 12), rd32(p + 16), static_cast<int32_t>(rd32(p + 20)),
	        static_cast<int32_t>(rd32(p + 24))};
}

HLE_API("user32", RegisterClassA, 1) {
	const uint32_t p = A(0);
	const uint32_t procedure = rd32(p + 4);
	return register_class(class_name(rd32(p + 36)), rd32(p),
		[procedure](rc::Cpu& cpu, const platform::window::Message& m) {
			return rc::guest_call(cpu, procedure, {m.window, m.message, m.wparam, m.lparam});
		}, rd32(p + 28), rd32(p + 20));
}

HLE_API("user32", UnregisterClassA, 2) { return platform::window::unregister(c, A(0), A(1)) ? 1 : 0; }

HLE_API("user32", CreateWindowExA, 12) {
	return platform::window::create(c, A(0), A(1), A(2), A(3), static_cast<int32_t>(A(4)), static_cast<int32_t>(A(5)),
	                                static_cast<int32_t>(A(6)), static_cast<int32_t>(A(7)), A(8), A(9), A(10), A(11));
}

HLE_API("user32", DestroyWindow, 1) { return platform::window::destroy(c, A(0)) ? 1 : 0; }

HLE_API("user32", ShowWindow, 2) { return platform::window::show(c, A(0), static_cast<platform::window::Show>(A(1))) ? 1 : 0; }

HLE_API("user32", SetWindowPos, 7) {
	return platform::window::place(c, A(0), static_cast<int32_t>(A(2)), static_cast<int32_t>(A(3)),
	                               static_cast<int32_t>(A(4)), static_cast<int32_t>(A(5)), A(6))
	           ? 1
	           : 0;
}

HLE_API("user32", GetWindowRect, 2) { return platform::window::frame(c, A(0), A(1)) ? 1 : 0; }

HLE_API("user32", GetWindowLongA, 2) {
	// The game only asks for GWL_HINSTANCE (of the focus window).
	const int32_t index = static_cast<int32_t>(A(1));
	if (index != -6) rc::fatal("GetWindowLongA(%d) not implemented", index);
	return platform::window::instance(c, A(0));
}

HLE_API("user32", GetFocus, 0) { return platform::window::focus(c); }

HLE_API("user32", GetForegroundWindow, 0) { return platform::input::foreground_window(c); }

HLE_API("user32", GetActiveWindow, 0) { return platform::window::focus(c); }

HLE_API("user32", GetLastActivePopup, 1) { return A(0); }

HLE_API("user32", DefWindowProcA, 4) { return platform::window::default_procedure(c, A(0), A(1), A(2), A(3)); }

HLE_API("user32", GetDC, 1) { return platform::window::drawing_context(c, A(0)); }

HLE_API("user32", ReleaseDC, 2) { return 1; }

HLE_API("user32", BeginPaint, 2) {
	const uint32_t ps = A(1);
	const platform::window::Paint paint = platform::window::begin_paint(c, A(0));
	if (!paint.dc) return 0;
	std::memset(gw(ps, 64), 0, 64);
	wr32(ps, paint.dc);
	wr32(ps + 4, paint.erase ? 1 : 0);
	gdi::write_rect(ps + 8, paint.area);
	return paint.dc;
}

HLE_API("user32", EndPaint, 2) {
	platform::window::end_paint(c, A(0), rd32(A(1)));
	return 1;
}

HLE_API("user32", InvalidateRect, 3) { return platform::window::invalidate(c, A(0), A(1), A(2) != 0) ? 1 : 0; }

HLE_API("user32", PeekMessageA, 5) {
	platform::window::Message m;
	if (!platform::window::peek(c, m, A(1), A(2), A(3), A(4) & 1u)) return 0;
	write_msg(A(0), m);
	return 1;
}

HLE_API("user32", WaitMessage, 0) { return platform::window::wait(c) ? 1 : 0; }

HLE_API("user32", TranslateMessage, 1) { return platform::window::translate(c, read_msg(A(0))) ? 1 : 0; }

HLE_API("user32", DispatchMessageA, 1) { return platform::window::dispatch(c, read_msg(A(0))); }

HLE_API("user32", PostMessageA, 4) { return platform::timer::post(c, A(0), A(1), A(2), A(3)); }

HLE_API("user32", SetTimer, 4) {
	platform::host::rounds::effect("timer::start_message");
	return start_message_timer(A(0), A(1), A(2), A(3), {});
}

HLE_API("user32", KillTimer, 2) { return platform::timer::cancel_message(c, A(0), A(1)); }

HLE_API("user32", GetKeyState, 1) { return platform::input::key_state(c, A(0)); }

HLE_API("user32", GetAsyncKeyState, 1) { return platform::input::asynchronous_key_state(c, A(0)); }

HLE_API("user32", MapVirtualKeyA, 2) { return platform::input::virtual_key(c, A(0), A(1)); }

HLE_API("user32", GetCursorPos, 1) {
	const auto p = platform::window::pointer(c, 0);
	wr32(A(0), static_cast<uint32_t>(p.x));
	wr32(A(0) + 4, static_cast<uint32_t>(p.y));
	return 1;
}

HLE_API("user32", ScreenToClient, 2) {
	platform::window::Point p{static_cast<int32_t>(rd32(A(1))), static_cast<int32_t>(rd32(A(1) + 4))};
	if (!platform::window::to_client(c, A(0), p)) return 0;
	wr32(A(1), static_cast<uint32_t>(p.x));
	wr32(A(1) + 4, static_cast<uint32_t>(p.y));
	return 1;
}

HLE_API("user32", ClipCursor, 1) { return platform::input::confine_cursor(c, A(0)); }

HLE_API("user32", ReleaseCapture, 0) { return platform::input::release_capture(c) ? 1 : 0; }

HLE_API("user32", LoadCursorA, 2) { return platform::input::load_cursor(c, A(0), A(1)); }

HLE_API("user32", SetCursor, 1) { return platform::input::set_cursor(c, A(0)); }

HLE_API("user32", GetCursor, 0) { return platform::input::cursor(c); }

HLE_API("user32", ShowCursor, 1) { return static_cast<uint32_t>(platform::input::show_cursor(c, A(0) != 0)); }

HLE_API("user32", LoadIconA, 2) { return platform::window::icon(c, A(0), A(1)); }

HLE_API("user32", GetSystemMetrics, 1) { return platform::input::metric(c, A(0)); }

HLE_API("user32", EnumDisplaySettingsA, 3) { return platform::display::describe(c, A(1), reinterpret_cast<platform::display::ModeRecord*>(c.mem + A(2))) ? 1 : 0; }

HLE_API("user32", ChangeDisplaySettingsA, 2) {
	return static_cast<uint32_t>(platform::display::change(c, A(0) ? reinterpret_cast<const platform::display::ModeRecord*>(c.mem + A(0)) : nullptr, A(1)));
}

HLE_API("user32", MessageBoxA, 4) { return platform::dialog::message(c, A(0), A(1) ? reinterpret_cast<const char*>(c.mem + A(1)) : nullptr,
	                                 A(2) ? reinterpret_cast<const char*>(c.mem + A(2)) : nullptr, A(3)); }

HLE_API("user32", MessageBeep, 1) { return platform::dialog::beep(c, A(0)) ? 1 : 0; }

HLE_CDECL("user32", wsprintfA) {
	const std::string fmt = cstr(A(1));
	std::string out;
	int arg = 2;
	for (size_t i = 0; i < fmt.size(); ++i) {
		if (fmt[i] != '%') {
			out += fmt[i];
			continue;
		}
		std::string spec = "%";
		while (++i < fmt.size() && std::strchr("-#0123456789.", fmt[i])) spec += fmt[i];
		bool half = false;
		if (i < fmt.size() && (fmt[i] == 'h' || fmt[i] == 'l')) half = fmt[i++] == 'h';
		const char type = i < fmt.size() ? fmt[i] : '\0';
		spec += type;
		char buf[1100];
		switch (type) {
		case '%': out += '%'; continue;
		case 's': {
			const uint32_t s = A(arg++);
			std::snprintf(buf, sizeof buf, spec.c_str(), s ? cstr(s).c_str() : "(null)");
			break;
		}
		case 'c': std::snprintf(buf, sizeof buf, spec.c_str(), static_cast<int>(A(arg++) & 0xFF)); break;
		case 'd':
		case 'i': {
			const uint32_t v = A(arg++);
			std::snprintf(buf, sizeof buf, spec.c_str(), half ? static_cast<int16_t>(v) : static_cast<int32_t>(v));
			break;
		}
		case 'u':
		case 'x':
		case 'X': {
			const uint32_t v = A(arg++);
			std::snprintf(buf, sizeof buf, spec.c_str(), half ? static_cast<uint16_t>(v) : v);
			break;
		}
		default: rc::fatal("wsprintfA: unsupported format \"%s\"", fmt.c_str());
		}
		out += buf;
	}
	out.resize(std::min<size_t>(out.size(), 1023));
	rc::write_cstr(A(0), out);
	return static_cast<uint32_t>(out.size());
}

HLE_API("user32", OpenClipboard, 1) { return 1; }

HLE_API("user32", CloseClipboard, 0) { return 1; }

HLE_API("user32", EmptyClipboard, 0) { return 1; }

HLE_API("user32", SetClipboardData, 2) {
	const uint32_t h = A(1);
	if (!platform::clipboard::set(c, rc::read_cstr(h, gsize(h)))) return 0;
	gfree(h); // the system owns the block once it is on the clipboard
	return h;
}

HLE_API("user32", GetClipboardData, 1) {
	// The previous text is the system's to free: the game copies it at once.
	gfree(g_clipboard);
	g_clipboard = 0;
	platform::clipboard::read(c, [](std::string_view text) { g_clipboard = gstrdup(text); });
	return g_clipboard;
}

HLE_API("user32", SetRectEmpty, 1) { return platform::rect::clear(platform::rect::Storage(c.mem + A(0))); }

HLE_API("user32", IsRectEmpty, 1) { return platform::rect::empty(platform::rect::Storage(c.mem + A(0))) ? 1 : 0; }

HLE_API("user32", EqualRect, 2) { return platform::rect::equal(platform::rect::Storage(c.mem + A(0)), platform::rect::Storage(c.mem + A(1))); }

HLE_API("user32", IntersectRect, 3) { return platform::rect::intersect(platform::rect::Storage(c.mem + A(0)), platform::rect::Storage(c.mem + A(1)), platform::rect::Storage(c.mem + A(2))); }

HLE_API("user32", UnionRect, 3) { return platform::rect::unite(platform::rect::Storage(c.mem + A(0)), platform::rect::Storage(c.mem + A(1)), platform::rect::Storage(c.mem + A(2))); }

HLE_API("user32", OffsetRect, 3) { return platform::rect::offset(platform::rect::Storage(c.mem + A(0)), A(1), A(2)); }

HLE_API("user32", InflateRect, 3) { return platform::rect::inflate(platform::rect::Storage(c.mem + A(0)), A(1), A(2)); }

HLE_API("user32", PtInRect, 3) { return platform::rect::contains(platform::rect::Storage(c.mem + A(0)), A(1), A(2)); }

} // namespace hle::user
