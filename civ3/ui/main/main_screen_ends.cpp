// The main screen's ends (civ3/include/civ3/ui/main_screen.h): its
// constructor, which the game's static initialisers run
// (main_screen_initialize), and at the game's exit (main_screen_destroy,
// MainScreen::delete_instance) its destructor, the main interface's, the
// animator's and the redraw list's. Each member goes in the reverse of its
// construction, as the compiler's destructors take them.
#include "civ3/engine/flc.h"
#include "civ3/game/folded_methods.h"
#include "civ3/engine/animation.h"
#include "civ3/engine/window.h"
#include "civ3/engine/dataio.h"
#include "civ3/engine/saved_fields.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/timer.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/popup.h"
#include "civ3/classes.h"
#include <cstring>

#include "civ3/crt/runtime.h"
#include "civ3/exe_names.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/map_view.h"

namespace {

// CNSL file words in GOG 1.22, from the timer constructor (0x00620500)
// and MainScreen::left_down. These values belong to the 32-bit file format.
constexpr uint32_t gog_timer_vtable_word = 0x00671f94;
constexpr uint32_t gog_hold_method_word = 0x004ee6b0;
constexpr uint32_t gog_main_screen_word = 0x009f8700;

// The single main screen's CNSL record can originate in another release.
// Retain its vtable word only for writing the record back to disk.
uint32_t saved_hold_timer_vtable;

namespace source_literals {
CIV3_STRING(str_cnsl, "CNSL");
} // namespace source_literals

void erase_vector(civ3::PointerVector* vector) {
	const auto first = vector->first;
	civ3::game::method_noop_2(first, vector->last);
	vector->last = first;
}

} // namespace

// The interface's buttons (each a button's destructor, inlined in the
// original), its timers, sprites, progress window, notice window and
// navigator go after the body by their own destructors, from the last.
civ3::MainGui::~MainGui() {
	MainGui* gui_view = this;
	gui_view->reset_commands();
	if (Popup* popup = static_cast<Popup*>(gui_view->notice)) {
		popup->reset_popup();
		gui_view->notice = nullptr;
	}
}
// The map message's deleting destructor (0x004ee530): its destructor, then
// its flags tested.
void civ3::MapMessage::delete_with(uint32_t flags) {
	MapMessage* message = this;
	message->~MapMessage();
	if (flags & 1) civ3::crt::operator_delete(message);
}
// The redraw list destroys each point in [first, last) at 0x004ed380.
void civ3::ui::map_list_destroy_range(Point16* first, Point16* last) {
	for (Point16* at = first; at != last; at = (at + 1)) {
		Point16* point(at);
		point->x = -1;
		point->y = -1;
	}
}
// The animator's destructor (0x004ee8c0): its vectors of a strike's units,
// of the animations and of a strike's effects erased (their elements'
// destroy is method_noop_2's); then its members' destructors, its
// animation's and the vectors' (their storage freed) in their reverse order.
civ3::Animator::~Animator() {
	civ3::Animator* animator = this;
	for (civ3::PointerVector* vector : {&animator->battle_units, &animator->animations, &animator->battle_effects})
		erase_vector(vector);
}
// The CNSL block at the main screen spans 0x4dbc..0x4e9f.
// Its timer uses the screen as its first argument and a packed tile as
// its second (MainScreen::left_down). Saved process addresses and timer
// ids cannot identify live callbacks or timers after a load.
void civ3::ui::console_fields(DataIO* io, const civ3::SavedFields& fields) {
	const auto screen = civ3::MainScreen::from_cnsl(io);
	fields.scalar(0x00, screen->screen_player);
	fields.scalar(0x04, screen->site_unit);
	fields.scalar(0x08, screen->site_x);
	fields.scalar(0x0c, screen->site_y);
	for (unsigned tile = 0; tile < 21; ++tile)
		for (unsigned side = 0; side < 4; ++side)
			fields.scalar(0x10 + 4 * tile + side, screen->site_sides[tile][side]);
	fields.scalar(0x64, screen->units_listed);
	fields.scalar(0x65, screen->left_held);
	auto& timer = screen->hold_timer;
	fields.file_word(0x68, saved_hold_timer_vtable);
	fields.scalar(0x70, timer.flags);
	fields.saved_word(0x74, timer.id);
	fields.saved_word(0x7c, timer.method ? gog_hold_method_word : 0);
	fields.word(0x80, timer.second_argument);
	fields.saved_word(0x84, timer.first_argument == civ3::Word(screen) ? gog_main_screen_word : 0);
	fields.scalar(0x88, timer.interval);
	fields.scalar(0x8c, timer.posted);
	fields.scalar(0x90, timer.resolution);
	fields.scalar(0x94, timer.reserved);
	for (unsigned i = 0; i < 4; ++i) fields.scalar(0xa0 + 4 * i, screen->dirty_area[i]);
	fields.scalar(0xb4, screen->screen_tile_left);
	fields.scalar(0xb8, screen->screen_tile_right);
	fields.scalar(0xbc, screen->screen_tile_top);
	fields.scalar(0xc0, screen->screen_tile_bottom);
	fields.scalar(0xc4, screen->dragging);
	for (unsigned i = 0; i < 4; ++i) fields.scalar(0xc8 + 4 * i, screen->drag[i]);
	fields.scalar(0xd8, screen->unknown_4e94);
	fields.scalar(0xd9, screen->joining);
	fields.scalar(0xda, screen->joining_ctrl);
	fields.scalar(0xdc, screen->scroll_x);
	fields.scalar(0xe0, screen->scroll_y);
}

// Its members are made by their own constructors, in their order: the map's
// messages, the unit holder, the two timers, the turn's window, the
// interface, the selectable units' list, the turn's timer, the redraw list
// and the animator.
civ3::MainScreen::MainScreen() {
	// Below the four registers it saves and its two locals.
	civ3::MainScreen* s = this;
	// The selectable units' list, empty, as the original inlines its
	// constructor.
	civ3::UnitIdList* units = &s->selectable;
	units->first = 0;
	units->last = 0;
	units->count = 0;
	s->mouse_x = 0;
	s->mouse_y = 0;
	s->select_unit(nullptr, 0u);
	s->site_unit = -1;
	s->site_x = -1;
	s->site_y = -1;
	for (uint32_t site = 0; site < 21; ++site)
		for (uint32_t side = 0; side < 4; ++side) s->site_sides[site][side] = 0;
	s->left_held = 0;
	for (uint32_t k = 0; k < 4; ++k) s->drag[k] = -1;
	s->dragging = 0;
	s->turn_waiting = 0;
	s->loading = 0;
	s->blink = 0;
	s->mode_5 = 0;
	s->unknown_4e94 = 0;
	s->joining = 0;
	s->joining_ctrl = 0;
	s->goto_shown = 0;
	s->city_site_drawn = 0;
	s->double_clicked = 0;
	s->clicked_city = 0;
	s->clicked_unit = 0;
	s->clicked_box_part = -1;
	for (uint32_t k = 0; k < 4; ++k) s->dirty_area[k] = -1;
	s->mode = 0;
	for (civ3::UnitIdNode* node = units->first; node;) {
		const civ3::UnitIdNode* next = node->next;
		node->delete_with(1);
		node = const_cast<civ3::UnitIdNode*>(next);
	}
	units->first = 0;
	units->last = 0;
	units->count = 0;
	s->cycle_cursor = 0;
	s->completed_unit_cycle = 0;
	civ3::ConsoleRecord* cnsl = s;
	cnsl->fourcc = civ3::record_code(reinterpret_cast<const uint8_t*>(source_literals::str_cnsl.get()), true);
	// CNSL stores 0xe4 bytes (screen_player at 0x4dbc through scroll_y at
	// 0x4e9c). DataIO transfers these at file widths, including the timer.
	cnsl->block_begin = reinterpret_cast<uint8_t*>(&s->screen_player);
	cnsl->block_end = reinterpret_cast<uint8_t*>(&s->scroll_x);
	cnsl->size = 0xe4;
	saved_hold_timer_vtable = gog_timer_vtable_word;
}
// The redraw list erased in the body; the animator's destructor, the redraw
// list's (its storage freed), the turn's timer's, then the selectable units'
// teardown, the interface's, the turn's window's, two timers', the unit
// holder's, the map's messages', the CNSL record's and the form's follow as
// members and bases. The selectable units' list's class has no destructor
// of its own, so its nodes are deleted in the body: before the animator's
// and the turn's timer's destructors rather than after them, which read
// nothing of it.
civ3::MainScreen::~MainScreen() {
	MainScreen* s = this;
	MapRedrawList* list = &s->map_list;
	Point16* first = list->first;
	ui::map_list_destroy_range(first, list->last);
	list->last = first;
	civ3::UnitIdList* units = &s->selectable;
	for (civ3::UnitIdNode* node = units->first; node;) {
		const civ3::UnitIdNode* next = node->next;
		node->delete_with(1);
		node = const_cast<civ3::UnitIdNode*>(next);
	}
	units->first = 0;
	units->last = 0;
	units->count = 0;
}
// The redraw list made empty, and destroyed: its places (none are left after
// the screen's erase) set to -1, its storage freed.
civ3::MapRedrawList::MapRedrawList() {
	allocator = 0;
	first = nullptr;
	last = nullptr;
	end = nullptr;
}
civ3::MapRedrawList::~MapRedrawList() {
	MapRedrawList* list = this;
	for (Point16* address = list->first; address != list->last; address = (address + 1)) {
		Point16* point(address);
		point->x = -1;
		point->y = -1;
	}
	crt::operator_delete(list->first);
	list->first = nullptr;
	list->last = nullptr;
	list->end = nullptr;
}
