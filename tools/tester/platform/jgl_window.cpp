// The platform's window (platform/window.h) in the tester, for jgl.dll's
// hand-written window, procedure, pumps and Present: each call makes the calls
// of jgl's import stubs that the original makes where it stands, in the same
// order and with the same arguments (a structure of its frame as one on the
// stack, which the call log takes for a constant), so that the hand-written
// function and its original get the same answers and leave the same call log,
// as the HLE's definitions stand on the same work as its Win32 functions.
#include "civ3/guest/override.h"
#include "civ3/guest/jgl_override.h"
#include "platform/window.h"

namespace platform::window {

namespace {

uint32_t imp(rc::Cpu& c, uint32_t slot, std::initializer_list<uint32_t> args = {}) {
	return civ3::call_import(c, slot, args);
}

// A local of `size` bytes below esp, as the originals' frames hold the
// structures they pass, which the calls go below.
class Local {
public:
	Local(rc::Cpu& c, uint32_t size) : c_(c), esp_(c.esp) {
		c.esp -= (size + 3) & ~3u;
		at = c.esp;
	}
	~Local() { c_.esp = esp_; }
	Local(const Local&) = delete;
	Local& operator=(const Local&) = delete;
	uint32_t at;

private:
	rc::Cpu& c_;
	uint32_t esp_;
};

void put(rc::Cpu& c, uint32_t at, uint32_t v) { rc::wr32(c.mem, at, v); }
uint32_t get(const rc::Cpu& c, uint32_t at) { return rc::rd32(c.mem, at); }

// A MSG's fields at `at`.
void write_message(rc::Cpu& c, uint32_t at, const Message& m) {
	put(c, at, m.window);
	put(c, at + 4, m.message);
	put(c, at + 8, m.wparam);
	put(c, at + 12, m.lparam);
	put(c, at + 16, m.time);
	put(c, at + 20, static_cast<uint32_t>(m.x));
	put(c, at + 24, static_cast<uint32_t>(m.y));
}

// LoadIconA's IDI_APPLICATION, GetStockObject's BLACK_BRUSH, GetSystemMetrics'
// SM_CXSCREEN and SM_CYSCREEN, SetBkMode's TRANSPARENT and BitBlt's SRCCOPY.
constexpr uint32_t application_icon = 0x7f00, black_brush = 4, screen_width = 0, screen_height = 1, transparent = 1,
                   copy = 0xcc0020;

} // namespace

// Init's (0x1003b400): the class's icon (the application's where the module
// has none), its brush, the class registered from a WNDCLASSA of the frame,
// whose atom's low word says whether it was; the screen's size, the window,
// the size again, its DC, and its background mode.
Opened open(rc::Cpu& c, const Spec& spec) {
	Opened out;
	uint32_t icon = imp(c, jgl::imports::LoadIconA, {spec.instance, spec.icon});
	if (!icon) icon = imp(c, jgl::imports::LoadIconA, {0, application_icon});
	const uint32_t brush = imp(c, jgl::imports::GetStockObject, {black_brush});
	{
		const Local wc(c, 0x28);
		const uint32_t fields[] = {spec.class_style, jgl::entries::graphsy_window_procedure, 0, 0, spec.instance, icon, 0, brush, 0, spec.class_name};
		for (uint32_t k = 0; k < 10; ++k) put(c, wc.at + 4 * k, fields[k]);
		out.registered = (imp(c, jgl::imports::RegisterClassA, {wc.at}) & 0xffff) != 0;
	}
	if (!out.registered) return out;
	const uint32_t height = imp(c, jgl::imports::GetSystemMetrics, {screen_height});
	const uint32_t width = imp(c, jgl::imports::GetSystemMetrics, {screen_width});
	out.window = imp(c, jgl::imports::CreateWindowExA,
	                 {spec.ex_style, spec.class_name, spec.title, spec.style, 0, 0, width, height, 0, 0, spec.instance, 0});
	if (!out.window) return out;
	out.width = static_cast<int32_t>(imp(c, jgl::imports::GetSystemMetrics, {screen_width}));
	out.height = static_cast<int32_t>(imp(c, jgl::imports::GetSystemMetrics, {screen_height}));
	out.dc = imp(c, jgl::imports::GetDC, {out.window});
	imp(c, jgl::imports::SetBkMode, {out.dc, transparent});
	return out;
}

bool destroy(rc::Cpu& c, uint32_t window) { return imp(c, jgl::imports::DestroyWindow, {window}) != 0; }

bool unregister(rc::Cpu& c, uint32_t class_name, uint32_t instance) {
	return imp(c, jgl::imports::UnregisterClassA, {class_name, instance}) != 0;
}

bool show(rc::Cpu& c, uint32_t window, Show command) {
	return imp(c, jgl::imports::ShowWindow, {window, static_cast<uint32_t>(command)}) != 0;
}

bool place(rc::Cpu& c, uint32_t window, int32_t x, int32_t y, int32_t width, int32_t height, uint32_t flags) {
	return imp(c, jgl::imports::SetWindowPos,
	           {window, 0, static_cast<uint32_t>(x), static_cast<uint32_t>(y), static_cast<uint32_t>(width),
	            static_cast<uint32_t>(height), flags}) != 0;
}

bool frame(rc::Cpu& c, uint32_t window, uint32_t rect) { return imp(c, jgl::imports::GetWindowRect, {window, rect}) != 0; }

bool invalidate(rc::Cpu& c, uint32_t window, uint32_t area, bool erase) {
	return imp(c, jgl::imports::InvalidateRect, {window, area, erase ? 1u : 0u}) != 0;
}

// Slot 0x2c's (0x1003bbd0): a POINT of the frame, the pointer's, then in the
// window's coordinates.
bool to_client(rc::Cpu& c, uint32_t window, Point& p) {
	const Local pt(c, 8);
	put(c, pt.at, static_cast<uint32_t>(p.x));
	put(c, pt.at + 4, static_cast<uint32_t>(p.y));
	if (!imp(c, jgl::imports::ScreenToClient, {window, pt.at})) return false;
	p = {static_cast<int32_t>(get(c, pt.at)), static_cast<int32_t>(get(c, pt.at + 4))};
	return true;
}

Point pointer(rc::Cpu& c, uint32_t window) {
	const Local pt(c, 8);
	imp(c, jgl::imports::GetCursorPos, {pt.at});
	imp(c, jgl::imports::ScreenToClient, {window, pt.at});
	return {static_cast<int32_t>(get(c, pt.at)), static_cast<int32_t>(get(c, pt.at + 4))};
}

bool peek(rc::Cpu& c, Message& out, uint32_t window, uint32_t first, uint32_t last, bool remove) {
	const Local msg(c, 0x1c);
	if (!imp(c, jgl::imports::PeekMessageA, {msg.at, window, first, last, remove ? 1u : 0u})) return false;
	out = {get(c, msg.at), get(c, msg.at + 4), get(c, msg.at + 8), get(c, msg.at + 12), get(c, msg.at + 16),
	       static_cast<int32_t>(get(c, msg.at + 20)), static_cast<int32_t>(get(c, msg.at + 24))};
	return true;
}

bool wait(rc::Cpu& c) { return imp(c, jgl::imports::WaitMessage) != 0; }

bool translate(rc::Cpu& c, const Message& m) {
	const Local msg(c, 0x1c);
	write_message(c, msg.at, m);
	return imp(c, jgl::imports::TranslateMessage, {msg.at}) != 0;
}

uint32_t dispatch(rc::Cpu& c, const Message& m) {
	const Local msg(c, 0x1c);
	write_message(c, msg.at, m);
	return imp(c, jgl::imports::DispatchMessageA, {msg.at});
}

uint32_t default_procedure(rc::Cpu& c, uint32_t window, uint32_t message, uint32_t wparam, uint32_t lparam) {
	return imp(c, jgl::imports::DefWindowProcA, {window, message, wparam, lparam});
}

// WM_PAINT's (0x1003cc70): a PAINTSTRUCT of the frame, its DC, whether the
// background is still to be erased, and the area to paint.
Paint begin_paint(rc::Cpu& c, uint32_t window) {
	const Local ps(c, 0x40);
	Paint out;
	out.dc = imp(c, jgl::imports::BeginPaint, {window, ps.at});
	if (!out.dc) return out;
	out.erase = get(c, ps.at + 4) != 0;
	out.area = {static_cast<int32_t>(get(c, ps.at + 8)), static_cast<int32_t>(get(c, ps.at + 12)),
	            static_cast<int32_t>(get(c, ps.at + 16)), static_cast<int32_t>(get(c, ps.at + 20))};
	return out;
}

void end_paint(rc::Cpu& c, uint32_t window, uint32_t dc) {
	const Local ps(c, 0x40);
	put(c, ps.at, dc);
	imp(c, jgl::imports::EndPaint, {window, ps.at});
}

// WM_QUERYNEWPALETTE's (0x1003cc10).
void realize_palette(rc::Cpu& c, uint32_t window, uint32_t palette) {
	const uint32_t dc = imp(c, jgl::imports::GetDC, {window});
	imp(c, jgl::imports::SelectPalette, {dc, palette, 0});
	imp(c, jgl::imports::RealizePalette, {dc});
	imp(c, jgl::imports::ReleaseDC, {window, dc});
}

bool present(rc::Cpu& c, uint32_t dc, const Rect& area, uint32_t source, int32_t source_x, int32_t source_y) {
	return imp(c, jgl::imports::BitBlt,
	           {dc, static_cast<uint32_t>(area.left), static_cast<uint32_t>(area.top), static_cast<uint32_t>(area.width()),
	            static_cast<uint32_t>(area.height()), source, static_cast<uint32_t>(source_x),
	            static_cast<uint32_t>(source_y), copy}) != 0;
}

uint32_t focus(rc::Cpu& c) {
	return civ3::platform_import(c, civ3::imports::GetFocus);
}
uint32_t instance(rc::Cpu& c, uint32_t window) {
	return civ3::platform_import(c, civ3::imports::GetWindowLongA, {window, static_cast<uint32_t>(-6)});
}
uint32_t drawing_context(rc::Cpu& c, uint32_t window) {
	return civ3::platform_import(c, jgl::imports::GetDC, {window});
}
uint32_t icon(rc::Cpu& c, uint32_t module, uint32_t name) {
	return civ3::platform_import(c, jgl::imports::LoadIconA, {module, name});
}
uint32_t create(rc::Cpu& c, uint32_t ex_style, uint32_t class_name, uint32_t title, uint32_t style, int32_t x, int32_t y,
                int32_t width, int32_t height, uint32_t parent, uint32_t menu, uint32_t instance, uint32_t param) {
	return civ3::platform_import(
	    c, civ3::imports::CreateWindowExA,
	    {ex_style, class_name, title, style, static_cast<uint32_t>(x), static_cast<uint32_t>(y),
	     static_cast<uint32_t>(width), static_cast<uint32_t>(height), parent, menu, instance, param});
}
} // namespace platform::window
