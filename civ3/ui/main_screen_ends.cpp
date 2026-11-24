// The main screen's ends (civ3/include/civ3/ui/main_screen.h): its
// constructor, which the game's static initialisers run
// (main_screen_initialize), and at the game's exit (main_screen_destroy,
// main_screen_delete) its destructor, the main interface's, the animator's
// and those of its members that have their own code: the map's messages,
// the interface's command buttons, the redraw list's points and the
// progress window's. Each member goes in the reverse of its construction,
// as the compiler's destructors take them.
#include "civ3/engine/flc.h"
#include "civ3/game/native/folded_methods.h"
#include "civ3/engine/native/animation_ends.h"
#include "civ3/engine/native/button_reset.h"
#include "civ3/engine/native/dataio.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/timer.h"
#include "civ3/ui/native/advisors_form.h"
#include "civ3/ui/native/main_screen_ends.h"
#include "civ3/ui/native/button_input.h"
#include "civ3/ui/popup.h"
#include "civ3/guest/view.h"
#include <cstring>

#include "civ3/crt/runtime.h"
#include "civ3/guest/override.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/map_view.h"


namespace {

namespace source_literals {
CIV3_STRING(str_cnsl, "CNSL");
} // namespace source_literals
using civ3::gaddr;

// The array of `n` objects of `size` bytes at `at` destroyed back to front,
// each by `destructor` (the compiler's `eh vector destructor iterator`).
void destroy_array(rc::Cpu& c, uint32_t at, uint32_t size, uint32_t n, uint32_t destructor) {
	civ3::direct<civ3::crt::eh_vector_destructor_iterator>(c, gaddr<void>(at), size, n, destructor);
}

// A sprite (0x2c bytes): its vtable, then its release.
void destroy_sprite(rc::Cpu& c, uint32_t at) {
	civ3::Sprite(c, at).vtable() = CIV3_VTABLE(sprite_vtable);
	civ3::direct<civ3::engine::sprite_release>(c, civ3::Sprite(c, at));
}

// A button's destructor as the compiler inlines it: its form's vtables, its
// members', then its base's.
void destroy_button_inline(rc::Cpu& c, civ3::Button button) {
	const civ3::Control control = button.control();
	const civ3::Form form = control.form();
	form.window().vtable() = CIV3_VTABLE(button_vtable).addr;
	form.surface().vtable() = CIV3_VTABLE(button_part_vtable).addr;
	civ3::direct<civ3::engine::button_destruct_members>(c, button);
	civ3::direct<civ3::ui::button_base_destruct>(c, control);
}

void erase_vector(rc::Cpu& c, civ3::biq::IntVector vector) {
	const uint32_t first = vector.first().get();
	civ3::direct<civ3::game::method_noop_2>(c, first, vector.last().get());
	vector.last().set(first);
}

void free_vector(rc::Cpu& c, civ3::biq::IntVector vector) {
	civ3::direct<civ3::crt::operator_delete>(c, gaddr<void>(vector.first().get()));
	vector.first() = nullptr;
	vector.last() = nullptr;
	vector.end() = nullptr;
}

// The main interface's members (main_screen.h's MainGuiLayout), by offset.
namespace gui {
constexpr uint32_t button_size = 0x6d4, command_button_size = 0x6dc, sprite_size = 0x2c;
using L = civ3::MainGuiLayout;
// Its pictures as it frees them, a sprite or an array of `n` sprites
// (n = 0 for one), from its last to its first.
struct Pictures {
	uint32_t at, n;
};
constexpr Pictures pictures[] = {
	{0x16c54, 0},  {0x16c28, 0}, {0x16bfc, 0}, {0x16b78, 3},  {0x16af4, 3},  {0x16ac8, 0}, {0x16a9c, 0},
	{0x16a70, 0},  {0x14a78, 0xba}, {0x149f4, 3}, {0x14970, 3}, {0x148ec, 3}, {0x14868, 3}, {0x147e4, 3},
	{0x14264, 0x20}, {0x141e0, 3}, {0x1415c, 3}, {offsetof(L, images), 0}, {offsetof(L, player_list_divider), 0},
	{offsetof(L, game_end_image), 0},
};
} // namespace gui

} // namespace

// The main interface's destructor (0x004edf50): its vtables, its command
// buttons reset (main_gui_reset_commands), its popup reset where it has
// one, then its members from the last.
void civ3::ui::main_gui_destruct(rc::Cpu& c, const uint32_t self) {
	const MainGui gui_view(c, self);
	gui_view.form().window().vtable() = CIV3_VTABLE(main_gui_vtable).addr;
	gui_view.form().surface().vtable() = CIV3_VTABLE(main_gui_part_vtable).addr;
	direct<main_gui_reset_commands>(c, gui_view);
	if (const uint32_t popup = gui_view.notice().get()) {
		direct<popup_reset>(c, Popup(c, popup));
		gui_view.notice() = nullptr;
	}
	destroy_array(c, gui_view.command_buttons().addr, gui::command_button_size, 0x2a, civ3::code_of<&civ3::ui::command_button_destruct>().addr);
	for (const EngineTimer timer : {gui_view.second_timer(), gui_view.timer()})
		direct<engine::timer_destruct>(c, timer);
	for (const gui::Pictures& p : gui::pictures) {
		if (p.n) destroy_array(c, self + p.at, gui::sprite_size, p.n, civ3::code_of<&civ3::engine::sprite_destruct>().addr);
		else destroy_sprite(c, self + p.at);
	}
	civ3::direct<civ3::engine::form_destruct>(c, gui_view.progress().form());
	civ3::ui::destruct_game_popup<civ3::ui::GamePopupInlines{.choices = civ3::ui::Inline::once}>(
		c, 0, gui_view.notice_window());
	civ3::direct<civ3::ui::map_view_destruct>(c, gui_view.navigator().addr);
	destroy_array(c, gui_view.screen_buttons().addr, gui::button_size, 7, civ3::code_of<&civ3::ui::button_destruct>().addr);
	destroy_array(c, gui_view.navigator_buttons().addr, gui::button_size, 8, civ3::code_of<&civ3::ui::button_destruct>().addr);
	for (const Button button : {gui_view.civilopedia_button(), gui_view.map_button(),
	                            gui_view.menu_button(), gui_view.advisors_button()})
		destroy_button_inline(c, button);
	civ3::direct<civ3::engine::form_destruct>(c, civ3::Form(c, self));
	return;
}
CIV3_ADAPTER(main_gui_destruct, civ3::ui::main_gui_destruct);

// A command button's destructor (0x004ee430), a button's inlined.
void civ3::ui::command_button_destruct(rc::Cpu& c, Button button) {
	destroy_button_inline(c, button);
}
CIV3_ADAPTER(command_button_destruct, civ3::ui::command_button_destruct);

// The progress window's destructor (0x004ee420), the form's tail jump.
void civ3::ui::progress_window_destruct(rc::Cpu& c, Form form) {
	civ3::direct<civ3::engine::form_destruct>(c, form);
}
CIV3_ADAPTER(progress_window_destruct, civ3::ui::progress_window_destruct);

// The map message installs its vtable before destroying its timer at
// 0x004ee4d0. The deleting destructor at 0x004ee530 then tests its flags.
void civ3::ui::map_message_destruct(rc::Cpu& c, MapMessage message) {
	message.vtable() = CIV3_VTABLE(map_message_vtable);
	civ3::direct<civ3::engine::timer_destruct>(c, EngineTimer(c, message.timer().addr));
}
CIV3_ADAPTER(map_message_destruct, civ3::ui::map_message_destruct);

civ3::MapMessage civ3::ui::map_message_delete(rc::Cpu& c, MapMessage message, uint32_t flags) {
	civ3::direct<map_message_destruct>(c, message);
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, message.addr);
	return message;
}
CIV3_ADAPTER(map_message_delete, civ3::ui::map_message_delete);

// The redraw list destroys each point in [first, last) at 0x004ed380.
void civ3::ui::map_list_destroy_range(rc::Cpu& c, gaddr<Point16> first, gaddr<Point16> last) {
	for (uint32_t at = first.addr; at != last.addr; at += sizeof(Point16Layout)) {
		const Point16 point(c, at);
		point.x() = -1;
		point.y() = -1;
	}
}
CIV3_ADAPTER(map_list_destroy_range, civ3::ui::map_list_destroy_range);

// The animator's destructor (0x004ee8c0): its vectors of a strike's units,
// of the animations and of a strike's effects erased (their elements'
// destroy is method_noop_2's), its animation's destructor, then their
// storage freed in their members' reverse order.
void civ3::ui::animator_destruct(rc::Cpu& c, const uint32_t self) {
	const civ3::Animator animator(c, self);
	for (const civ3::biq::IntVector vector : {animator.battle_units(), animator.animations(), animator.battle_effects()})
		erase_vector(c, vector);
	civ3::direct<civ3::engine::animation_destruct>(c, animator.marker());
	for (const civ3::biq::IntVector vector : {animator.battle_units(), animator.battle_effects(), animator.animations()})
		free_vector(c, vector);
	return;
}
CIV3_ADAPTER(animator_destruct, civ3::ui::animator_destruct);

// The main screen's constructor (0x004df0d0): its form, its CNSL record,
// the map's 50 messages, the unit holder (its vtable, no unit), two timers,
// the turn's window, the interface, the selectable units' list (empty), the
// turn's timer, the redraw list (empty) and the animator; then its
// vtables, no unit selected (main_screen_select_unit), its fields set, the
// selectable units' nodes deleted (there are none) and the CNSL record's
// fourcc and block, its 0x4dbc to 0x4e98.
uint32_t civ3::ui::main_screen_construct(rc::Cpu& c, const uint32_t self) {
	// Below the four registers it saves and its two locals.
	constexpr uint32_t depth = 0x24;
	const civ3::MainScreen s(c, self);
	civ3::direct_at<civ3::engine::form_construct>(c, depth, civ3::Form(c, self));
	civ3::direct_at<civ3::engine::dataio_construct>(c, depth, s.cnsl());
	civ3::direct_at<civ3::crt::eh_vector_constructor_iterator>(c, depth, gaddr<void>(s.map_messages().addr),
	                                                          sizeof(civ3::MapMessageLayout), int32_t{0x32},
	                                                          civ3::code_of<&civ3::ui::map_message_construct>().addr, civ3::code_of<&civ3::ui::map_message_destruct>().addr);
	s.current_unit_holder_vtable() = CIV3_VTABLE(current_unit_holder_vtable);
	s.current_unit() = 0;
	civ3::direct_at<civ3::engine::timer_construct>(c, depth, s.click_timer());
	civ3::direct_at<civ3::engine::timer_construct>(c, depth, s.hold_timer());
	civ3::direct_at<civ3::engine::form_construct>(c, depth, s.turn_window());
	direct_at<main_gui_construct>(c, depth, MainGui(c, s.main_gui().addr));
	const civ3::UnitIdList units = s.selectable();
	units.vtable() = CIV3_VTABLE(unit_ids_vtable);
	units.first() = 0;
	units.last() = 0;
	units.count() = 0;
	civ3::direct_at<civ3::engine::timer_construct>(c, depth, s.turn_timer());
	// The redraw list's vector: its allocator, an empty class's byte that
	// nothing reads, is 0 (the original copies a byte of its frame that
	// nothing sets), and its pointers null.
	const civ3::MapRedrawList list = s.map_list();
	list.allocator() = 0;
	civ3::dead_stack_copied(c, list.addr, 1);
	list.first() = 0;
	list.last() = 0;
	list.end() = 0;
	s.mouse_x() = 0;
	s.mouse_y() = 0;
	civ3::direct_at<civ3::ui::animator_construct>(c, depth, civ3::Animator(c, s.animator().addr));
	s.vtable() = CIV3_VTABLE(main_screen_vtable).addr;
	s.surface().vtable() = CIV3_VTABLE(main_screen_part_vtable).addr;
	s.cnsl().vtable() = CIV3_VTABLE(main_screen_cnsl_vtable).addr;
	civ3::direct_at<civ3::ui::main_screen_select_unit>(c, depth, s, 0, 0);
	s.site_unit() = -1;
	s.site_x() = -1;
	s.site_y() = -1;
	for (uint32_t site = 0; site < 21; ++site)
		for (uint32_t side = 0; side < 4; ++side) s.site_sides()[site][side] = 0;
	s.left_held() = 0;
	for (uint32_t k = 0; k < 4; ++k) s.drag()[k] = -1;
	s.dragging() = 0;
	s.turn_waiting() = 0;
	s.loading() = 0;
	s.blink() = 0;
	s.mode_5() = 0;
	s.unknown_4e94() = 0;
	s.joining() = 0;
	s.joining_ctrl() = 0;
	s.goto_shown() = 0;
	s.city_site_drawn() = 0;
	s.double_clicked() = 0;
	s.clicked_city() = 0;
	s.clicked_unit() = 0;
	s.clicked_box_part() = -1;
	for (uint32_t k = 0; k < 4; ++k) s.dirty_area()[k] = -1;
	s.mode() = 0;
	for (uint32_t node = units.first(); node;) {
		const uint32_t next = civ3::UnitIdNode(c, node).next();
		civ3::UnitIdNode(c, node).delete_node_at(c, depth, 1);
		node = next;
	}
	units.first() = 0;
	units.last() = 0;
	units.count() = 0;
	s.cycle_cursor() = 0;
	s.completed_unit_cycle() = 0;
	s.cnsl().fourcc() = civ3::record_code(reinterpret_cast<const uint8_t*>(source_literals::str_cnsl.get()), true);
	// Its block, from the screen's player to the scroll's two dwords. It
	// holds hold_timer, an EngineTimer, whole, as the CNSL vtable's write
	// and read (DataIO's own, 0x004fcb60 and 0x004fcbb0) copy it, so that a
	// load overwrites the live timer with what was saved: its vtable word
	// (the image's timer_vtable); at rest, as timer_reset leaves it, 0 but
	// the resolution of 5; while a held left button waits
	// (main_screen_mouse.cpp), the image's addresses of
	// main_screen_hold_timer and of the main screen as its method and
	// receiver, the tile, the wait and the platform's timer id.
	s.cnsl().set_block_at(c, depth, s, CIV3_SAVED_ADDRESSES(civ3::MainScreen, screen_player, scroll_x, 8, hold_timer));
	return self;
}
CIV3_ADAPTER(main_screen_construct, civ3::ui::main_screen_construct);

// The main screen's destructor (0x004df360): its vtables; the redraw list
// erased, its points set to -1, the animator's end, its points destroyed
// again (none are left) and its storage freed; the turn's timer; the
// selectable units' nodes each deleted (their slot 0, with 1); then the
// interface, the turn's window, two timers, the unit holder's vtable and
// unit, the map's messages, the CNSL record and the form.
void civ3::ui::main_screen_destruct(rc::Cpu& c, const uint32_t self) {
	const MainScreen s(c, self);
	s.vtable() = CIV3_VTABLE(main_screen_vtable).addr;
	s.surface().vtable() = CIV3_VTABLE(main_screen_part_vtable).addr;
	s.cnsl().vtable() = CIV3_VTABLE(main_screen_cnsl_vtable).addr;
	const MapRedrawList list = s.map_list();
	const uint32_t first = list.first();
	direct<map_list_destroy_range>(c, first, list.last().get());
	list.last() = first;
	direct<animator_destruct>(c, s.animator().addr);
	for (uint32_t address = list.first(); address != list.last(); address += sizeof(Point16Layout)) {
		const Point16 point(c, address);
		point.x() = -1;
		point.y() = -1;
	}
	direct<crt::operator_delete>(c, gaddr<void>(list.first().get()));
	list.first() = 0;
	list.last() = 0;
	list.end() = 0;
	civ3::direct<civ3::engine::timer_destruct>(c, s.turn_timer());
	const civ3::UnitIdList units = s.selectable();
	units.vtable() = CIV3_VTABLE(unit_ids_vtable);
	for (uint32_t node = units.first(); node;) {
		const uint32_t next = civ3::UnitIdNode(c, node).next();
		civ3::UnitIdNode(c, node).delete_node(c, 1);
		node = next;
	}
	units.first() = 0;
	units.last() = 0;
	units.count() = 0;
	civ3::direct<civ3::ui::main_gui_destruct>(c, s.main_gui().addr);
	civ3::direct<civ3::engine::form_destruct>(c, s.turn_window());
	civ3::direct<civ3::engine::timer_destruct>(c, s.hold_timer());
	civ3::direct<civ3::engine::timer_destruct>(c, s.click_timer());
	s.current_unit_holder_vtable() = CIV3_VTABLE(current_unit_holder_vtable);
	s.current_unit() = 0;
	destroy_array(c, s.map_messages().addr, sizeof(civ3::MapMessageLayout), 0x32,
	              civ3::code_of<&civ3::ui::map_message_destruct>().addr);
	civ3::direct<civ3::engine::dataio_destruct>(c, s.cnsl());
	civ3::direct<civ3::engine::form_destruct>(c, civ3::Form(c, self));
	return;
}
CIV3_ADAPTER(main_screen_destruct, civ3::ui::main_screen_destruct);
