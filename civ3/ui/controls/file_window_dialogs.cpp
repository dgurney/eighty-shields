// The file window as the Save and Load dialogs (civ3/game/save/save_dialogs.cpp)
// make and end it: its caption, its show for a save or a load, and its
// destructor, which both inline, the load's twice and to two depths; each
// calls what its original calls, in its order.

#include "civ3/engine/sprites.h"
#include "civ3/engine/timer.h"
#include "civ3/engine/window.h"
#include "civ3/game/labels.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/override.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/edit_field.h"
#include "civ3/ui/file_browser.h"
#include "civ3/ui/file_window.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/ui/text_field.h"
#include "civ3/ui/state.h"
#include "civ3/game/state.h"

#include <algorithm>
#include <string_view>

namespace {

using civ3::FileWindow;

// Its first steps, which every inlining has: its vtables, and its form reset
// (0x004a0640, a jmp to form_reset).
void destruct_window_start(FileWindow window) {
	window.form().window().vtable() = CIV3_VTABLE(file_window_vtable);
	window.form().surface().vtable() = CIV3_VTABLE(file_window_surface_vtable);
	civ3::engine::form_reset(window.as<civ3::Form>());
}

// A scroll bar, inlined whole: its vtables and reset, its buttons, then its
// form's part.
void destruct_scroll_bar(civ3::ScrollBar bar) {
	bar.form().window().vtable() = CIV3_VTABLE(scroll_bar_vtable);
	bar.form().surface().vtable() = CIV3_VTABLE(scroll_bar_part_vtable);
	civ3::ui::scroll_bar_reset(bar);
	civ3::ui::button_destruct(bar.last());
	civ3::ui::button_destruct(bar.first());
	civ3::engine::form_destruct(bar.as<civ3::Form>());
}

// The browser's list box's parts (its virtual bases, list_box.h): its form,
// whose destructor list_box_destruct is and which ends with the form's
// part, and the list's part.

// The browser inlined as far as its text field: its vtable and close, its
// list box's parts.
void destruct_browser_start(civ3::FileBrowser browser) {
	browser.vtable() = CIV3_VTABLE(file_browser_vtable);
	civ3::ui::file_browser_close(browser);
	const civ3::ListBox list = browser.list();
	civ3::ui::list_box_destruct(list.standalone_form());
	civ3::ui::list_part_destruct(list.member_at<civ3::ListBoxBase>(civ3::ListBox::base_at));
	civ3::engine::form_destruct(list.standalone_form());
}

// The browser's sprite, the last of its parts.
void destruct_browser_sprite(civ3::FileBrowser browser) {
	const civ3::Sprite sprite = browser.member_at<civ3::Sprite>(civ3::FileBrowser::sprite_at);
	sprite.vtable() = CIV3_VTABLE(sprite_vtable);
	civ3::engine::sprite_release(sprite);
}

// The text field's scroll bar, after its form.
constexpr uint32_t field_scroll_bar_at = sizeof(civ3::FormLayout);

} // namespace

namespace civ3::ui {

// The window as the load's cancel leaves it: the scroll bar's and the
// browser's destructors called.
void file_window_destruct_cancelled(FileWindow window) {
	destruct_window_start(window);
	civ3::ui::scroll_bar_destruct(window.scroll_bar());
	civ3::ui::file_browser_destruct(window.browser());
	civ3::engine::form_destruct(window.as<civ3::Form>());
}

// As the Save dialog leaves it: the scroll bar inlined, and the browser as far
// as its text field, whose destructor and its buttons' it calls.
void file_window_destruct_saved(FileWindow window) {
	destruct_window_start(window);
	destruct_scroll_bar(window.scroll_bar());
	const civ3::FileBrowser browser = window.browser();
	destruct_browser_start(browser);
	civ3::ui::text_field_destruct(browser.member_at<civ3::TextField>(civ3::FileBrowser::field_at));
	civ3::ui::button_destruct(browser.member_at<civ3::Button>(civ3::FileBrowser::cancel_at));
	civ3::ui::button_destruct(browser.member_at<civ3::Button>(civ3::FileBrowser::ok_at));
	destruct_browser_sprite(browser);
	civ3::engine::form_destruct(window.as<civ3::Form>());
}

// As the load leaves it after a load: everything inlined.
void file_window_destruct_loaded(FileWindow window) {
	destruct_window_start(window);
	destruct_scroll_bar(window.scroll_bar());
	const civ3::FileBrowser browser = window.browser();
	destruct_browser_start(browser);
	const civ3::TextField field = browser.field();
	const civ3::Form form = field.as<civ3::Form>();
	form.window().vtable() = CIV3_VTABLE(edit_field_vtable);
	form.surface().vtable() = CIV3_VTABLE(edit_field_surface_vtable);
	civ3::ui::text_field_destroy(field);
	civ3::engine::timer_destruct(field.blink_timer());
	destruct_scroll_bar(field.member_at<civ3::ScrollBar>(field_scroll_bar_at));
	civ3::engine::form_destruct(field.as<civ3::Form>());
	civ3::ui::button_destruct(browser.member_at<civ3::Button>(civ3::FileBrowser::cancel_at));
	civ3::ui::button_destruct(browser.member_at<civ3::Button>(civ3::FileBrowser::ok_at));
	destruct_browser_sprite(browser);
	civ3::engine::form_destruct(window.as<civ3::Form>());
}

// The window made over the main screen, with its caption: at most 0xff
// bytes of the label at `caption` and a NUL, as lstrcpynA copies.
void file_window_create_titled(FileWindow window, uint32_t caption) {
	file_window_create(window);
	const std::string_view title = Bytes(labels::get(caption)).str();
	const Bytes to(window.title().ptr());
	const size_t n = std::min<size_t>(title.size(), sizeof(FileWindowLayout::title) - 1);
	to.copy(title.data(), n);
	to.at<uint8_t>(static_cast<uint32_t>(n)) = 0;
}

gaddr<char> file_window_save(FileWindow self) {
	open_file_window() = self;
	return file_browser_save(self.browser());
}

gaddr<char> file_window_load(FileWindow self) {
	open_file_window() = self;
	return file_browser_load(self.browser());
}

} // namespace civ3::ui
