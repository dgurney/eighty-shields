// The menu bar's titles open context menus, which pass their choice back.

#include "civ3/engine/audio.h"
#include "civ3/ui/menu_bar.h"

#include "civ3/engine/window.h"
#include "civ3/engine/text.h"
#include "civ3/engine/window_hooks.h"
#include "civ3/guest/global.h"
#include "civ3/source_literals.h"

namespace civ3::ui {

namespace {

CIV3_GLOBAL_INIT(open_menu, menu_bar_open, int32_t, -1);
CIV3_GLOBAL(last_x, menu_bar_hover_x, int32_t);
CIV3_GLOBAL(last_y, menu_bar_hover_y, int32_t);

} // namespace

// The open menu closed and none open, the bar redrawn and the screens
// prepared again.
uint32_t MenuBar::close() {
	MenuBar* self = this;
	const int32_t open = self->open_menu;
	if (open == -1) return static_cast<uint32_t>(open);
	self->menu_window(open)->close();
	self->open_menu = -1;
	ui::open_menu() = -1;
	self->form.refresh();
	return engine::game_prepare_screens();
}

// Its menus closed, the window too unless it stays open, and the id given
// to its callback, with the parent's sound where it has one.
uint32_t MenuBar::choose(int32_t id) {
	MenuBar* self = this;
	Window* window = &self->form;
	self->close();
	if (!(self->flags & MenuBar::stays_open)) window->close();
	const auto callback = self->chosen;
	if (!callback) return 0;
	const uint32_t result = callback(id);
	Window* parent = static_cast<Window*>(window->parent);
	if (!parent) return result;
	// The sound hook is the event object at 0x8c in the parent (0x0062c7c0).
	constexpr uint32_t menu_sound_hook = (0x8c - offsetof(Window, event_hooks)) / sizeof(uint32_t);
	SoundProxy* hook = parent->event_hooks[static_cast<int32_t>(menu_sound_hook)];
	if (!hook) return result;
	hook->play();
	return 0u;
}

// Another title under the pointer closes the open menu and opens the new
// one a space's width left of its title. The same point again does nothing.
void MenuBar::hover(int32_t x, int32_t y) {
	MenuBar* self = this;
	int32_t x_slot_storage = x;
	int32_t y_slot_storage = y;
	if (self->open_menu == -1 || (last_x() == x && last_y() == y)) return;
	last_y() = y;
	last_x() = x;
	// The title's id occupies the original push-ecx slot; all calls go below it.

	uint32_t id{};
	RegionMap* titles = &self->titles;
	if (region_map_at(titles, x, y, &id, static_cast<uint32_t*>(nullptr)) == -1) return;
	const int32_t open = self->open_menu, title = static_cast<int32_t>(id);
	if (open == title || (self->flags & MenuBar::holds_menu)) return;
	self->menu_window(open)->close();
	self->open_menu = title;
	Form* form = &self->form;
	Surface* surface = form;
	const uint32_t space = engine::surface_text_width(surface, ::civ3::source_literals::str_space.ptr());
	const uint32_t left = static_cast<uint32_t>(titles->entries[title].rect.left) - space;
	JglSurface* jgl = drawing_surface(surface);
	const uint32_t height = jgl ? jgl->get_height() : 0;
	form->refresh();

	// The original reuses the x and y argument slots to convert coordinates.
	int32_t& px = x_slot_storage, &py = y_slot_storage;
	px = static_cast<int32_t>(left);
	py = static_cast<int32_t>(height);
	form->menu_to_screen(&px, &py);
	self->entries[title].menu->run_at(px, py, 0);
}

} // namespace civ3::ui

