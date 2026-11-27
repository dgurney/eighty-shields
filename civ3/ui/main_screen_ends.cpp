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
#include "civ3/engine/saved_fields.h"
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

// CNSL file words in GOG 1.22, from the timer constructor (0x00620500)
// and main_screen_left_down. These values belong to the 32-bit file format.
constexpr uint32_t gog_timer_vtable_word = 0x00671f94;
constexpr uint32_t gog_hold_method_word = 0x004ee6b0;
constexpr uint32_t gog_main_screen_word = 0x009f8700;

// The single main screen's CNSL record can originate in another release.
// Retain its vtable word only for writing the record back to disk.
uint32_t saved_hold_timer_vtable;

namespace source_literals {
CIV3_STRING(str_cnsl, "CNSL");
} // namespace source_literals
using civ3::gaddr;

// The array of `n` objects of `size` bytes at `at` destroyed back to front,
// each by `destructor` (the compiler's `eh vector destructor iterator`).
void destroy_array(gaddr<void> at, uint32_t size, uint32_t n, civ3::crt::ElementFunction destructor) {
	civ3::crt::eh_vector_destructor_iterator(at, size, static_cast<int32_t>(n), destructor);
}

// A button's destructor as the compiler inlines it: its form's vtables, its
// members', then its base's.
void destroy_button_inline(civ3::Button button) {
	const civ3::Control control = button.control();
	const civ3::Form form = control.form();
	form.window().vtable() = CIV3_VTABLE(button_vtable);
	form.surface().vtable() = CIV3_VTABLE(button_part_vtable);
	civ3::engine::button_destruct_members(button);
	civ3::ui::button_base_destruct(control);
}

void erase_vector(civ3::PointerVector vector) {
	const auto first = vector.first().get();
	civ3::game::method_noop_2(first, vector.last().get());
	vector.last().set(first);
}

void free_vector(civ3::PointerVector vector) {
	civ3::crt::operator_delete(gaddr<void>(vector.first().get()));
	vector.first() = nullptr;
	vector.last() = nullptr;
	vector.end() = nullptr;
}

} // namespace

// The main interface's destructor (0x004edf50): its vtables, its command
// buttons reset (main_gui_reset_commands), its popup reset where it has
// one, then its members from the last.
void civ3::ui::main_gui_destruct(const MainGui self) {
	const MainGui gui_view = self;
	gui_view.form().window().vtable() = CIV3_VTABLE(main_gui_vtable);
	gui_view.form().surface().vtable() = CIV3_VTABLE(main_gui_part_vtable);
	main_gui_reset_commands(gui_view);
	if (const Popup popup = Popup(gui_view.notice().get().as<Popup>())) {
		popup_reset(popup);
		gui_view.notice() = nullptr;
	}
	destroy_array(gui_view.command_buttons().ptr(), sizeof(CommandButtonLayout), 0x2a, civ3::code_of<&civ3::ui::command_button_destruct>());
	for (const EngineTimer timer : {gui_view.second_timer(), gui_view.timer()})
		engine::timer_destruct(timer);
	destroy_array(gui_view.images().ptr(), sizeof(SpriteLayout), decltype(gui_view.images())::count, code_of<&engine::sprite_destruct>());
	engine::sprite_destruct(gui_view.player_list_divider());
	engine::sprite_destruct(gui_view.game_end_image());
	civ3::engine::form_destruct(gui_view.progress().form());
	civ3::ui::destruct_game_popup<civ3::ui::GamePopupInlines{.choices = civ3::ui::Inline::once}>(gui_view.notice_window());
	civ3::ui::map_view_destruct(civ3::MapView(gui_view.navigator().ptr().as<civ3::MapView>()));
	destroy_array(gui_view.screen_buttons().ptr(), sizeof(ButtonLayout), 7, civ3::code_of<&civ3::ui::button_destruct>());
	destroy_array(gui_view.navigator_buttons().ptr(), sizeof(ButtonLayout), 8, civ3::code_of<&civ3::ui::button_destruct>());
	for (const Button button : {gui_view.civilopedia_button(), gui_view.map_button(),
	                            gui_view.menu_button(), gui_view.advisors_button()})
		destroy_button_inline(button);
	civ3::engine::form_destruct(self.as<civ3::Form>());
	return;
}
// A command button's destructor (0x004ee430), a button's inlined.
void civ3::ui::command_button_destruct(Button button) {
	destroy_button_inline(button);
}
// The progress window's destructor (0x004ee420), the form's tail jump.
void civ3::ui::progress_window_destruct(Form form) {
	civ3::engine::form_destruct(form);
}
// The map message installs its vtable before destroying its timer at
// 0x004ee4d0. The deleting destructor at 0x004ee530 then tests its flags.
void civ3::ui::map_message_destruct(MapMessage message) {
	message.vtable() = CIV3_VTABLE(map_message_vtable);
	civ3::engine::timer_destruct(message.timer());
}
civ3::MapMessage civ3::ui::map_message_delete(MapMessage message, uint32_t flags) {
	map_message_destruct(message);
	if (flags & 1) civ3::crt::operator_delete(message.ptr());
	return message;
}
// The redraw list destroys each point in [first, last) at 0x004ed380.
void civ3::ui::map_list_destroy_range(gaddr<Point16> first, gaddr<Point16> last) {
	for (gaddr<Point16> at = first; at != last; at = at.plus(1)) {
		const Point16 point(at);
		point.x() = -1;
		point.y() = -1;
	}
}
// The animator's destructor (0x004ee8c0): its vectors of a strike's units,
// of the animations and of a strike's effects erased (their elements'
// destroy is method_noop_2's), its animation's destructor, then their
// storage freed in their members' reverse order.
void civ3::ui::animator_destruct(const civ3::Animator self) {
	const civ3::Animator animator = self;
	for (const civ3::PointerVector vector : {animator.battle_units(), animator.animations(), animator.battle_effects()})
		erase_vector(vector);
	civ3::engine::animation_destruct(animator.marker());
	for (const civ3::PointerVector vector : {animator.battle_units(), animator.battle_effects(), animator.animations()})
		free_vector(vector);
	return;
}
// The CNSL block at the main screen spans 0x4dbc..0x4e9f.
// Its timer uses the screen as its first argument and a packed tile as
// its second (main_screen_left_down). Saved process addresses and timer
// ids cannot identify live callbacks or timers after a load.
void civ3::ui::console_fields(DataIO io, const civ3::SavedFields& fields) {
	const auto screen = civ3::MainScreen::from_cnsl(io);
	fields.scalar(0x00, screen.screen_player());
	fields.scalar(0x04, screen.site_unit());
	fields.scalar(0x08, screen.site_x());
	fields.scalar(0x0c, screen.site_y());
	for (unsigned tile = 0; tile < 21; ++tile)
		for (unsigned side = 0; side < 4; ++side)
			fields.scalar(0x10 + 4 * tile + side, screen.site_sides()[tile][side]);
	fields.scalar(0x64, screen.units_listed());
	fields.scalar(0x65, screen.left_held());
	const auto timer = screen.hold_timer();
	fields.file_word(0x68, saved_hold_timer_vtable);
	fields.scalar(0x70, timer.flags());
	fields.saved_word(0x74, timer.id());
	fields.saved_word(0x7c, timer.method() ? gog_hold_method_word : 0);
	fields.word(0x80, timer.second_argument());
	fields.saved_word(0x84, timer.first_argument().get() == civ3::Word(screen) ? gog_main_screen_word : 0);
	fields.scalar(0x88, timer.interval());
	fields.scalar(0x8c, timer.posted());
	fields.scalar(0x90, timer.resolution());
	fields.scalar(0x94, timer.reserved());
	for (unsigned i = 0; i < 4; ++i) fields.scalar(0xa0 + 4 * i, screen.dirty_area()[i]);
	fields.scalar(0xb4, screen.screen_tile_left());
	fields.scalar(0xb8, screen.screen_tile_right());
	fields.scalar(0xbc, screen.screen_tile_top());
	fields.scalar(0xc0, screen.screen_tile_bottom());
	fields.scalar(0xc4, screen.dragging());
	for (unsigned i = 0; i < 4; ++i) fields.scalar(0xc8 + 4 * i, screen.drag()[i]);
	fields.scalar(0xd8, screen.unknown_4e94());
	fields.scalar(0xd9, screen.joining());
	fields.scalar(0xda, screen.joining_ctrl());
	fields.scalar(0xdc, screen.scroll_x());
	fields.scalar(0xe0, screen.scroll_y());
}

// The main screen's constructor (0x004df0d0): its form, its CNSL record,
// the map's 50 messages, the unit holder (its vtable, no unit), two timers,
// the turn's window, the interface, the selectable units' list (empty), the
// turn's timer, the redraw list (empty) and the animator; then its
// vtables, no unit selected (main_screen_select_unit), its fields set, the
// selectable units' nodes deleted (there are none) and the CNSL record's
// fourcc and block, its 0x4dbc to 0x4e98.
civ3::MainScreen civ3::ui::main_screen_construct(const civ3::MainScreen self) {
	// Below the four registers it saves and its two locals.
	const civ3::MainScreen s = self;
	civ3::engine::form_construct(self.as<civ3::Form>());
	civ3::engine::dataio_construct(s.cnsl());
	civ3::crt::eh_vector_constructor_iterator(s.map_messages().ptr(), sizeof(civ3::MapMessageLayout), int32_t{0x32}, civ3::code_of<&civ3::ui::map_message_construct>(), civ3::code_of<&civ3::ui::map_message_destruct>());
	s.current_unit_holder_vtable() = CIV3_VTABLE(current_unit_holder_vtable);
	s.current_unit() = 0;
	civ3::engine::timer_construct(s.click_timer());
	civ3::engine::timer_construct(s.hold_timer());
	civ3::engine::form_construct(s.turn_window());
	main_gui_construct(civ3::cast<MainGui>(s.main_gui()));
	const civ3::UnitIdList units = s.selectable();
	units.vtable() = CIV3_VTABLE(unit_ids_vtable);
	units.first() = 0;
	units.last() = 0;
	units.count() = 0;
	civ3::engine::timer_construct(s.turn_timer());
	// The redraw list's vector: its allocator, an empty class's byte that
	// nothing reads, is 0 (the original copies a byte of its frame that
	// nothing sets), and its pointers null.
	const civ3::MapRedrawList list = s.map_list();
	list.allocator() = 0;

	list.first() = nullptr;
	list.last() = nullptr;
	list.end() = nullptr;
	s.mouse_x() = 0;
	s.mouse_y() = 0;
	civ3::ui::animator_construct(civ3::cast<civ3::Animator>(s.animator()));
	s.vtable() = CIV3_VTABLE(main_screen_vtable);
	s.surface().vtable() = CIV3_VTABLE(main_screen_part_vtable);
	s.cnsl().vtable() = CIV3_VTABLE(main_screen_cnsl_vtable);
	civ3::ui::main_screen_select_unit(s, civ3::Unit::none(), 0u);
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
	for (civ3::UnitIdNode node = *units.first(); node;) {
		const civ3::gaddr<civ3::UnitIdNode> next = node.next();
		node.delete_node(1);
		node = civ3::UnitIdNode(next);
	}
	units.first() = 0;
	units.last() = 0;
	units.count() = 0;
	s.cycle_cursor() = 0;
	s.completed_unit_cycle() = 0;
	s.cnsl().fourcc() = civ3::record_code(reinterpret_cast<const uint8_t*>(source_literals::str_cnsl.get()), true);
	// CNSL stores 0xe4 bytes (screen_player at 0x4dbc through scroll_y at
	// 0x4e9c). DataIO transfers these at file widths, including the timer.
	s.cnsl().block_begin() = s.screen_player().ptr().as<uint8_t>();
	s.cnsl().block_end() = s.scroll_x().ptr().as<uint8_t>();
	s.cnsl().size() = 0xe4;
	saved_hold_timer_vtable = gog_timer_vtable_word;
	return self;
}
// The main screen's destructor (0x004df360): its vtables; the redraw list
// erased, its points set to -1, the animator's end, its points destroyed
// again (none are left) and its storage freed; the turn's timer; the
// selectable units' nodes each deleted (their slot 0, with 1); then the
// interface, the turn's window, two timers, the unit holder's vtable and
// unit, the map's messages, the CNSL record and the form.
void civ3::ui::main_screen_destruct(const MainScreen self) {
	const MainScreen s = self;
	s.vtable() = CIV3_VTABLE(main_screen_vtable);
	s.surface().vtable() = CIV3_VTABLE(main_screen_part_vtable);
	s.cnsl().vtable() = CIV3_VTABLE(main_screen_cnsl_vtable);
	const MapRedrawList list = s.map_list();
	const gaddr<Point16> first = list.first();
	map_list_destroy_range(first, list.last().get());
	list.last() = first;
	animator_destruct(civ3::cast<civ3::Animator>(s.animator()));
	for (gaddr<Point16> address = list.first(); address != list.last(); address = address.plus(1)) {
		const Point16 point(address);
		point.x() = -1;
		point.y() = -1;
	}
	crt::operator_delete(list.first().get());
	list.first() = nullptr;
	list.last() = nullptr;
	list.end() = nullptr;
	civ3::engine::timer_destruct(s.turn_timer());
	const civ3::UnitIdList units = s.selectable();
	units.vtable() = CIV3_VTABLE(unit_ids_vtable);
	for (civ3::UnitIdNode node = *units.first(); node;) {
		const civ3::gaddr<civ3::UnitIdNode> next = node.next();
		node.delete_node(1);
		node = civ3::UnitIdNode(next);
	}
	units.first() = 0;
	units.last() = 0;
	units.count() = 0;
	civ3::ui::main_gui_destruct(civ3::cast<MainGui>(s.main_gui()));
	civ3::engine::form_destruct(s.turn_window());
	civ3::engine::timer_destruct(s.hold_timer());
	civ3::engine::timer_destruct(s.click_timer());
	s.current_unit_holder_vtable() = CIV3_VTABLE(current_unit_holder_vtable);
	s.current_unit() = 0;
	destroy_array(s.map_messages().ptr(), sizeof(civ3::MapMessageLayout), 0x32, civ3::code_of<&civ3::ui::map_message_destruct>());
	civ3::engine::dataio_destruct(s.cnsl());
	civ3::engine::form_destruct(self.as<civ3::Form>());
	return;
}
