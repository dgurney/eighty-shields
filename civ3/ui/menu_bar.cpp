// The menu bar's titles open context menus, which pass their choice back.

#include "civ3/ui/native/menu_bar.h"

#include "civ3/engine/native/message_pump.h"
#include "civ3/engine/native/text_markup.h"
#include "civ3/engine/window_hooks.h"
#include "civ3/guest/frame.h"
#include "civ3/source_literals.h"

namespace civ3::ui {

namespace {

CIV3_GLOBAL_INIT(open_menu, menu_bar_open, int32_t, -1);
CIV3_GLOBAL(last_x, menu_bar_hover_x, int32_t);
CIV3_GLOBAL(last_y, menu_bar_hover_y, int32_t);

} // namespace

// The open menu closed and none open, the bar redrawn and the screens
// prepared again.
uint32_t menu_bar_close(rc::Cpu& c, MenuBar self) {
	const int32_t open = self.open_menu();
	if (open == -1) return static_cast<uint32_t>(open);
	self.menu_window(open).close(c);
	self.open_menu() = -1;
	open_menu(c) = -1;
	self.form().window().refresh(c);
	return direct<engine::game_prepare_screens>(c);
}

// Its menus closed, the window too unless it stays open, and the id given
// to its callback, with the parent's sound where it has one.
uint32_t menu_bar_choose(rc::Cpu& c, MenuBar self, int32_t id) {
	const Window window = self.form().window();
	direct<menu_bar_close>(c, self);
	if (!(self.flags() & MenuBar::stays_open)) window.close(c);
	const Code<uint32_t(int32_t)> callback = self.chosen().get();
	if (!callback) return 0;
	const uint32_t result = callback(c, id);
	const Window parent = window.parent()->as<Window>();
	if (!parent) return result;
	// The sound hook is the event object at 0x8c in the parent (0x0062c7c0).
	constexpr uint32_t menu_sound_hook = (0x8c - offsetof(Window::Layout, event_hooks)) / sizeof(uint32_t);
	const WindowEventHook hook = *parent.event_hooks()[menu_sound_hook];
	if (!hook) return result;
	hook.notify(c);
	return 0u;
}

// Another title under the pointer closes the open menu and opens the new
// one a space's width left of its title. The same point again does nothing.
void menu_bar_hover(rc::Cpu& c, MenuBar self, int32_t x, int32_t y) {
	int32_t x_slot_storage = x;
	int32_t y_slot_storage = y;
	if (self.open_menu() == -1 || (last_x(c) == x && last_y(c) == y)) return;
	last_y(c) = y;
	last_x(c) = x;
	// The title's id occupies the original push-ecx slot; all calls go below it.
	constexpr uint32_t depth = 4;

	civ3::storage_t<uint32_t> id_storage{};
	const Local<uint32_t> id = civ3::local_view<uint32_t>(id_storage);
	const RegionMap titles = self.titles();
	if (direct_at<region_map_at>(c, depth, titles, x, y, id.ptr(), gaddr<uint32_t>(nullptr)) == -1) return;
	const int32_t open = self.open_menu(), title = static_cast<int32_t>(id.get());
	if (open == title || (self.flags() & MenuBar::holds_menu)) return;
	self.menu_window(open).close_at(c, depth);
	self.open_menu() = title;
	const Form form = self.form();
	const Surface surface = form.surface();
	const uint32_t space = direct_at<engine::surface_text_width>(c, depth, surface, ::civ3::source_literals::str_space.ptr());
	const uint32_t left = static_cast<uint32_t>(titles.entries()[title].rect().left().get()) - space;
	const JglSurface jgl = drawing_surface(c, surface);
	const uint32_t height = jgl ? jgl.height_at(c, depth) : 0;
	form.window().refresh_at(c, depth);

	// The original reuses the x and y argument slots to convert coordinates.
	const Local<int32_t> px = civ3::local_view<int32_t>(x_slot_storage), py = civ3::local_view<int32_t>(y_slot_storage);
	px.set(static_cast<int32_t>(left));
	py.set(static_cast<int32_t>(height));
	form.window().menu_to_screen_at(c, depth, px.ptr(), py.ptr());
	direct_at<context_menu_open>(c, depth, *self.entries()[title].menu(), px.get(), py.get(), 0);
}

} // namespace civ3::ui

CIV3_ADAPTER(menu_bar_close, civ3::ui::menu_bar_close);
CIV3_ADAPTER(menu_bar_choose, civ3::ui::menu_bar_choose);
CIV3_ADAPTER(menu_bar_hover, civ3::ui::menu_bar_hover);
