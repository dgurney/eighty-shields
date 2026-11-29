// The tutorial's lesson popup (civ3/include/civ3/ui/tutorial_popup.h): its
// take-down at a key, its slots, and the pointers it draws over the city
// screen after the city screen's lessons.

#include "civ3/engine/drawing.h"
#include "civ3/engine/startup.h"
#include "civ3/engine/window.h"
#include "civ3/game/tutorial.h"
#include "civ3/guest/frame.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/screen_statics.h"
#include "civ3/ui/tutorial_popup.h"
#include "civ3/ui/state.h"

namespace civ3::ui {

namespace {

// The pointers of the city screen's lessons that show, each from the middle of the popup's bottom edge to its part of the city screen
// (the production button's middle, the shields' stock's corner a little to
// the right, the citizens' top middle), each in a box of the frame's: the
// code at 0x005b1ba0, which tutorial_popup_paint jumps to.
void draw_pointers(TutorialScreen self) {
	civ3::storage_t<UiRect> box_storage{};
	const UiRect box = civ3::local_view<UiRect>(box_storage);
	const Window popup = self.lesson_popup().as<Window>();
	const CityForm form = civ3::the_city_form();
	const auto put = [&](int32_t left, int32_t top, int32_t right, int32_t bottom) {
		box.left() = left;
		box.top() = top;
		box.right() = right;
		box.bottom() = bottom;
	};
	const auto middle = [&] { return (popup.right() - popup.left()) / 2 + popup.left(); };
	if (self.showing()[0]) {
		const civ3::Array<civ3::Field<int32_t>, 4> b = form.production_box();
		const int32_t x1 = middle(), y1 = popup.bottom();
		const int32_t x2 = (b[2] - b[0]) / 2 + b[0], y2 = (b[3] - b[1]) / 2 + b[1];
		put(x1 - 5, y1, x2, form.unknown_687c()[1]);
		tutorial_draw_pointer(the_tutorial(), x1, y1, x2, y2, form.as<Window>(), box.as<civ3::Clip>());
	}
	if (self.showing()[1]) {
		const civ3::Array<civ3::Field<int32_t>, 4> b = form.shields_stock_box();
		const int32_t x1 = middle() + 0xf, y1 = popup.bottom();
		put(x1 - 5, y1, b[0], form.unknown_687c()[1]);
		tutorial_draw_pointer(the_tutorial(), x1, y1, b[0], b[1], form.as<Window>(), box.as<civ3::Clip>());
	}
	if (self.showing()[2]) {
		const civ3::Array<civ3::Field<int32_t>, 4> b = form.citizens_box();
		const int32_t x1 = middle(), y1 = popup.bottom();
		const int32_t x2 = (b[2] - b[0]) / 2 + b[0], y2 = b[1];
		put(x1 - 5, y1, x2, y2);
		tutorial_draw_pointer(the_tutorial(), x1, y1, x2, y2, form.as<Window>(), box.as<civ3::Clip>());
	}
}

} // namespace

// (0x005b0d80) The lesson's popup taken down where it shows, as a key
// pressed on the main screen asks.
void tutorial_key_check() {
	const Window popup = the_tutorial_screen().lesson_popup().as<Window>();
	if (civ3::engine::window_shown(popup)) civ3::ui::popup_reset(popup.as<civ3::Popup>());
}

// (0x005b1ac0) After the city screen's lessons, a red line 4 pixels wide
// from (x1, y1) to (x2, y2) on `window`'s surface, the screen's surface put
// back over `box` first and the window made the host while it draws; the
// main screen the host after.
void tutorial_draw_pointer(Tutorial self, int32_t x1, int32_t y1, int32_t x2, int32_t y2, Window window, Clip box) {
	if (!self.city_lessons_given()) return;
	const Form target = window.as<Form>();
	const Surface surface = target ? target.surface() : Surface(0);
	if (box) civ3::engine::surface_copy_rects(civ3::the_main_screen().surface(), surface, box, box);
	if (!window) return;
	const LineRenderer lines = the_line_renderer();
	civ3::engine::window_set_host(window);
	civ3::engine::window_show(window);
	civ3::engine::opengl_init(lines, surface);
	civ3::engine::opengl_set_line_width(lines, 4);
	// Red, RGB555's: the original asks jgl's IsRGB565 (slot 0xb4), which
	// answers 0 (jgl/include/jgl/surface.h, SurfaceFormat).
	civ3::engine::opengl_set_color(lines, 0x80007c00u);
	civ3::engine::opengl_set_opacity(lines, 0xff);
	civ3::engine::opengl_draw_line(lines, x1, y1, x2, y2);
	civ3::engine::window_set_host(civ3::the_main_screen().as<civ3::Window>());
	civ3::engine::window_show(civ3::the_main_screen().as<civ3::Window>());
}

// (0x005b2110, the popup's slot 0x1a4) The city screen refreshed where it
// shows while the popup does, then the game popup's own (game_popup_hide_head).
void tutorial_popup_close(Window popup) {
	if (civ3::engine::window_shown(popup) && civ3::engine::window_shown(civ3::the_city_form().form().window()))
		civ3::ui::window_refresh(civ3::the_city_form().form());
	civ3::ui::game_popup_hide_head(popup.as<civ3::GamePopup>());
}

// (0x005b2140, the popup's slot 0x58) Its text drawn, then the lessons'
// pointers.
void tutorial_popup_paint(Popup popup) {
	civ3::ui::popup_draw_text(popup);
	draw_pointers(the_tutorial_screen());
}

// (0x005b2150, the popup's part's slot 0xc) The popup's deletion, of the
// popup the part (at its 0x274) belongs to.
GamePopup tutorial_popup_part_delete(Surface part, uint32_t flags) {
	return ui::tutorial_popup_delete(Form::from_surface(part).as<GamePopup>(), flags);
}

} // namespace civ3::ui
