// The city screen's own methods (civ3/include/civ3/ui/city_form.h): its
// close and its walk to the next or previous city of the owner's, the
// citizens' box laid out for the city's size, the production list's and
// queue's closing, the queue's changes, the hover over a tile, a citizen
// and a unit's row, and the screen's parts that its draw draws through
// them: the header, the stocks, the luxuries, the yields of a tile, the
// improvements' list and the production's picture.
//
// Their colours are RGB555's: the originals ask jgl's IsRGB565 (slot 0xb4)
// for each, even black, which answers 0 (jgl/include/jgl/surface.h,
// SurfaceFormat).

#include "platform/lifetime.h"
#include "civ3/net/state.h"
#include "civ3/engine/state.h"
#include "civ3/net/screen_views.h"
#include "civ3/engine/animation.h"
#include "civ3/engine/window.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/city_citizens.h"
#include "civ3/engine/startup.h"
#include "civ3/ui/ui_styles.h"
#include "civ3/engine/text.h"
#include "civ3/engine/drawing.h"
#include "civ3/text.h"
#include "civ3/crt/host.h"
#include "civ3/game/audio.h"
#include "civ3/engine/debug_trace.h"
#include "civ3/engine/files.h"
#include "civ3/engine/sprites.h"
#include "civ3/game/dates.h"
#include "civ3/game/int_vector.h"
#include "civ3/ui/list_box.h"
#include "civ3/net/multiplayer.h"
#include "civ3/guest/frame.h"
#include "civ3/guest/code.h"
#include "civ3/ui/city_form.h"
#include "civ3/game/city.h"
#include "civ3/game/map_yields.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/source_literals.h"
#include "civ3/ui/source_literals.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_art_city_buildings_large, "art\\city screen\\buildings-large.pcx");
CIV3_STRING(str_art_city_buildings_small, "art\\city screen\\buildings-small.pcx");
CIV3_STRING(str_unhappiness_share, "^%d%% %s");
CIV3_STRING(str_unsigned, "%lu");

} // namespace source_literals
} // namespace

#include "civ3/ui/art_assets.h"
#include "platform/timer.h"
#include "platform/window.h"
#include "platform/input.h"
#include "civ3/engine/rectangle.h"
#include "civ3/crt/format.h"
#include "civ3/crt/runtime.h"
#include "civ3/crt/strings.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/paths.h"
#include "civ3/game/scenario.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/net/senders.h"
#include "civ3/ui/city_draw.h"
#include "civ3/ui/interface_art.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/list_part.h"
#include "civ3/game/labels.h"
#include "civ3/ui/main_screen.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

#include <cstring>
#include <string>

namespace civ3::ui {

namespace {

CIV3_LITERAL(citizen_head_width, int32_t, 49);
// The original's buffer is 0x104 bytes, and a citizen's 0x106-byte tip copied
// whole runs two bytes past it, into memory no code of the exe references;
// the two are kept here so that the copy needs no cut.
CIV3_GLOBAL(citizen_tip_text, citizen_tip_text, ::civ3::FixedString<0x106>);

// The player's city, or another's for anyone outside a network game with
// the debug bits' 4, which a network game clears, as the draft button's
// test inlines it.
bool controls_inline(City* city) {
	if (city->owner == static_cast<uint32_t>(civ3::the_main_screen().screen_player)) return true;
	if (civ3::net::is_multiplayer()) return false;
	Game* game = &the_game();
	if (civ3::net::is_multiplayer()) game->debug_bits &= ~0x0cu;
	return (game->debug_bits & 4) == 4;
}

// A list's virtual bases, by its vbtable from its vbptr: its form and its
// list part.
Form* list_form(TaggedListBox* list) { return list->box()->window(); }
ListBoxBase* list_part(TaggedListBox* list) { return list->box()->base(); }
Form* queue_list_form(CityForm* self) { return list_form(&self->queue_list); }

// The production queue's window's surface, or none for none, as the casts
// compile to.
Surface* queue_surface(CityForm* self) {
	return civ3::cast<Surface*>(&self->queue_window.surface);
}

// The type of the production list's row that its rows' cursor is on, its
// item's tag (City::unit or City::improvement), or none without rows.
uint32_t chosen_type(CityForm* self) {
	NameList* rows = &list_part(&self->production_list)->rows;
	return rows->first ? rows->current()->unknown_8 : 0;
}

// Whether the shown city has the improvement queued or builds it.
bool queued_or_built(City* city, int32_t building) {
	for (int32_t k = 0; k < city->queue_count; ++k) {
		CityOrder* o = &city->queue[k];
		if (o->id == building && o->type == City::improvement) return true;
	}
	return city->order.type == City::improvement && city->order.id == building;
}

// A record of the buildings' art (improvement_art's), its kind first and
// its row in the art's pictures second.

// The production list's window's flag (Window::flags) that its layout adds,
// which is not known.
constexpr uint32_t production_list_flag = 0x80000;

// The production queue's chosen row after a change at `row`, round the
// queue's nine.
int32_t next_row(int32_t row) { return (row + 1) % 9; }

// The screen moved on to `other`, a city of the shown one's owner: the
// production list and queue closed, the citizens' box laid out anew, the
// map centred two tiles above it, the unit it builds loaded, the citizens
// drawn and the draft button shown where the city can draft, then the
// screen refreshed. The next city's walk clears the units' first row after
// centring the map, the previous city's before.
void go_to(CityForm* self, City* other, bool rows_first) {
	civ3::cast<::civ3::Window*>(self->queue_window)->close();
	city_form_close_production(self);
	city_form_close_queue(self);
	self->city = other;
	city_form_center(self);
	map_city_shown() = self->city;
	if (rows_first) self->first_unit_row = 0;
	const auto city = [&] { return civ3::cast<City*>(self->city); };
	civ3::ui::main_screen_center_on(&civ3::the_main_screen(), city()->x, city()->y + 2, 0, 1, 1);
	if (!rows_first) self->first_unit_row = 0;
	if (city()->order.type == City::unit) load_unit_animation(self);
	civ3::ui::animator_run(&civ3::the_animator());
	city_draw_citizens(civ3::cast<City*>(self->city), &self->form.surface, civ3::cast<UiRect*>(self->citizens_box), uint8_t{0});
	Button* draft = &self->draft_button;
	if ((static_cast<uint8_t>(static_cast<uint32_t>(civ3::cities::can_draft(civ3::cast<civ3::City*>(self->city), nullptr))) != 0) && controls_inline(city()))
		civ3::cast<::civ3::Window*>(draft)->open(0);
	else
		civ3::cast<::civ3::Window*>(draft)->close();
	civ3::cast<::civ3::Window*>(self)->refresh();
}

// Whether the city list holds another city than `self`'s one: its count
// (the slots up to the last, less the free ones) above 1.
bool more_than_one_city(IdList* list) { return list->last - list->free_count + 1 > 1; }

// The city in slot `k` where it is the owner's, as the walks inline the
// list's lookup.
City* owners_city(IdList* list, int32_t k, uint8_t owner) {
	City* city = civ3::cast<City*>(list->object(k));
	return city && city->owner == owner ? city : civ3::cast<City*>(static_cast<City*>(nullptr));
}

} // namespace

void city_form_center(CityForm* self) {
	const int32_t free_x = civ3::the_scenario().screen_width - self->background.width;
	const int32_t top = (civ3::the_scenario().screen_height - self->background.height) / 2;
	// A head for each citizen, up to 16.
	int32_t heads = 1;
	if (self->city) {
		const int32_t size = civ3::cast<City*>(self->city)->population.size;
		heads = (size > 15 ? 15 : size) + 1;
	}
	auto& box = self->citizens_box;
	box[1] = top + 0x1b1;
	const int32_t left = free_x / 2 - 25 * heads + 0x200;
	box[0] = left;
	box[3] = top + 0x1e3;
	box[2] = left + (heads * 5 + 10) * 10;
}

void city_form_close_queue(CityForm* self) {
	if (!self->queue_shown) return;
	civ3::cast<::civ3::Window*>(queue_list_form(self))->close();
	self->queue_shown = 0;
	civ3::cast<::civ3::Window*>(self)->refresh();
}

void city_form_close_production(CityForm* self) {
	if (!self->list_shown) return;
	tagged_list_box_clear_values(&self->production_list);
	list_box_clear(self->production_list.box());
	self->list_shown = 0;
	if (civ3::engine::window_shown(civ3::cast<civ3::Window*>(queue_list_form(self))) && self->queue_shown) {
		civ3::cast<::civ3::Window*>(queue_list_form(self))->close();
		self->queue_shown = 0;
		civ3::cast<::civ3::Window*>(self)->refresh();
	}
}

void city_form_close(CityForm* self) {
	if (!self->open) return;
	self->open = 0;
	civ3::cast<::civ3::Window*>(self)->close();
	// The main screen as the screen found it.
	civ3::the_scenario().map_zoomed = city_form_kept_zoom();
	if (self->city) {
		City* city(self->city);
		civ3::ui::main_screen_center_on(&civ3::the_main_screen(), int32_t{city->x}, int32_t{city->y}, 0, 1, 0);
	}
	civ3::ui::animator_run(&civ3::the_animator());
	civ3::cast<::civ3::Window*>(self->queue_window)->close();
	if (self->list_shown) {
		tagged_list_box_clear_values(&self->production_list);
		list_box_clear(self->production_list.box());
		self->list_shown = 0;
		if (civ3::engine::window_shown(civ3::cast<civ3::Window*>(queue_list_form(self)))) city_form_close_queue(self);
	}
	city_form_close_queue(self);
	self->city = 0;
	city_form_center(self);
	the_animator().battle_shown &= ~1;
	map_city_shown() = nullptr;
	MainScreen* screen = &civ3::the_main_screen();
	civ3::ui::main_screen_scroll_to(screen, screen->scroll_x, screen->scroll_y, 0, 1);
	window_refresh(civ3::cast<Form*>(civ3::the_main_screen()));
	window_refresh(civ3::cast<Form*>(civ3::the_main_gui()));
	civ3::engine::window_present(civ3::cast<civ3::Form*>(civ3::the_main_screen()), 0);
	if (city_form_kept_log()) {
		for (Form* panel : {&turn_panel_1(), &turn_panel_2(), &turn_panel_3()})
			panel->window.open(0);
		if (!civ3::the_main_screen().main_gui_open()) {
			civ3::the_main_screen().main_gui_open() = 1;
			civ3::cast<::civ3::Window*>(civ3::the_main_gui())->refresh();
		} else {
			window_open(civ3::cast<Window*>(civ3::the_main_gui()), 0u);
		}
	}
	// The key that closed it to an advisor (F1 to F6), passed on to the main
	// screen.
	if (const int32_t key = self->opener) {
		platform::window::post_key_down(static_cast<platform::input::Key>(key));
		self->opener = 0;
	}
}

void city_form_next_city(CityForm* self) {
	IdList* list = &the_city_list();
	if (!more_than_one_city(list)) return;
	City* city(self->city);
	const int32_t id = city->id;
	// From the one after it round to it: past the last back to the first,
	// which is the shown city itself where it is the first.
	for (int32_t k = id == list->last ? 0 : id + 1; k != id; ++k) {
		if (k > list->last) k = 0;
		if (City* other = owners_city(list, k, city->owner)) {
			go_to(self, other, false);
			return;
		}
	}
}

void city_form_previous_city(CityForm* self) {
	IdList* list = &the_city_list();
	if (!more_than_one_city(list)) return;
	City* city(self->city);
	const int32_t id = city->id;
	for (int32_t k = id == 0 ? list->last : id - 1; k != id; --k) {
		if (k < 0) k = list->last;
		if (City* other = owners_city(list, k, city->owner)) {
			go_to(self, other, true);
			return;
		}
	}
}

void city_form_queue_set(CityForm* self, int32_t type, int32_t id, int32_t row, uint32_t add) {
	City* city(self->city);
	// In a network game the change goes to the host, with the queue's chosen
	// row; the screen shows it when the host's message comes back
	// (city_form_queue_changed).
	if (civ3::net::is_multiplayer()) {
		const int32_t selected = list_part(&self->queue_list)->selected;
		net::send_queue_set(&the_mp_object(), city, type, id, row, add, selected);
		return;
	}
	civ3::cast<::civ3::Window*>(queue_list_form(self))->close();
	civ3::engine::sprite_draw(&self->queue_box, queue_surface(self), 0, 0, nullptr);
	// An improvement that the city has queued or builds is not queued again.
	if (type == City::improvement) {
		if (queued_or_built(civ3::cast<City*>(self->city), id)) {
			city_form_queue_fill(self);
			city_form_lay_out_production(self);
			return;
		}
		list_box_select_row(self->production_list.box(), -1, 1);
	}
	civ3::cities::queue_set(civ3::cast<civ3::City*>(self->city), type, id, row, static_cast<int32_t>(add));
	if (add == 1) civ3::cast<City*>(self->city)->queue_row = next_row(list_part(&self->queue_list)->selected);
	city_form_queue_fill(self);
	city_form_list_refresh(&self->production_list);
	city_form_lay_out_production(self);
}

void city_form_queue_changed(CityForm* self, int32_t type, int32_t id, uint32_t add, int32_t row) {
	if (civ3::net::is_multiplayer() && !civ3::engine::window_shown(civ3::cast<civ3::Window*>(self))) return;
	civ3::cast<::civ3::Window*>(queue_list_form(self))->close();
	civ3::engine::sprite_draw(&self->queue_box, queue_surface(self), 0, 0, nullptr);
	if (type == City::improvement) {
		if (civ3::net::is_multiplayer()) civ3::cast<City*>(self->city)->queue_row = next_row(row);
		if (queued_or_built(civ3::cast<City*>(self->city), id)) {
			city_form_queue_fill(self);
			city_form_lay_out_production(self);
			return;
		}
		list_box_select_row(self->production_list.box(), -1, 1);
	}
	if (add == 1) civ3::cast<City*>(self->city)->queue_row = next_row(row);
	city_form_queue_fill(self);
	city_form_list_refresh(&self->production_list);
	city_form_lay_out_production(self);
}

void city_form_lay_out_production(CityForm* self) {
	Form* window = &self->queue_window;
	JglSurface* window_jgl = &*window->surface.jgl_surface;
	const int32_t height = window_jgl ? static_cast<int32_t>(window_jgl->height()) : 0;
	// What the queue leaves of the window's height, which the list takes.
	const int32_t room = height - queue_list_form(self)->window.area_bottom - 0x1e;
	Form* list = list_form(&self->production_list);
	civ3::cast<::civ3::Window*>(list)->close();
	DrawingFont* font = civ3::ui::font_get(0xa, 1);
	civ3::engine::sprite_draw(&self->queue_box, queue_surface(self), 0, 0, nullptr);
	// The queue's title, red with Shift held (its orders then go into the
	// queue rather than the city's production).
	const bool shift = civ3::city_form_shift_held() != 0;
	const uint32_t color = shift ? 0x80007c00u : 0x80000000u;
	Surface* surface = &window->surface;
	civ3::engine::surface_set_style0(surface, color, ~0u, 2, 2);
	// The original reads the rectangle without a test, as the queue's window
	// always has a jgl surface.
	UiRect* rect = surface->jgl_surface ? civ3::cast<civ3::engine::WindowSurface*>(surface->jgl_surface)->bounds() : nullptr;
	if (const gaddr<char> title = self->queue_texts[shift ? 1 : 0]) {
		const int32_t width = rect->right - rect->left;
		civ3::engine::surface_draw_text_centered_in(surface, font, title, 5, 0xb, static_cast<uint32_t>(width), std::strlen(chars(title)));
	}
	// The list laid out below the queue, as wide as its window was.
	engine::WindowSurface* list_jgl = civ3::cast<engine::WindowSurface*>(list->surface.jgl_surface);
	const int32_t width = list_jgl ? static_cast<int32_t>(list_jgl->width()) : 0;
	civ3::cast<::civ3::Window*>(list)->resize(width, room, 0, 0);
	ListBoxBase* part = list_part(&self->production_list);
	part->height = list->window.area_bottom - list->window.area_top;
	ListBox* box = self->production_list.box();
	box->on_select() = 0;
	const int32_t top = queue_list_form(self)->window.area_bottom + 0x14;
	part->attach_to(&window->window, 5, top, 0x20);
	list->window.flags |= production_list_flag;
	box->on_select() = code_of<&city_form_production_choose>();
	civ3::cast<::civ3::Window*>(list)->open(0);
	civ3::cast<::civ3::Window*>(window)->refresh();
	const int32_t bottom = queue_list_form(self)->window.area_bottom;
	civ3::engine::sprite_draw(&self->queue_bar, queue_surface(self), 3, static_cast<uint32_t>(bottom + 0xa), nullptr);
	civ3::cast<::civ3::Window*>(window)->present();
}

void city_form_choose_order(CityForm* self, int32_t id) {
	civ3::game::play_sound_effect(5);
	if (platform::input::is_key_down(platform::input::Key::shift)) self->adding_to_queue = 1;
	if (self->adding_to_queue) {
		// Into the queue at its chosen row, at most just past its last.
		const int32_t count = civ3::cast<City*>(self->city)->queue_count;
		if (list_part(&self->queue_list)->selected > count)
			list_box_select_row(self->queue_list.box(), count, 1);
		const int32_t row = list_part(&self->queue_list)->selected;
		city_form_queue_set(self, static_cast<int32_t>(chosen_type(self)), id, row, 1u);
		self->adding_to_queue = 0;
		return;
	}
	// An improvement the city has queued or builds is not chosen again.
	if (chosen_type(self) == City::improvement && queued_or_built(civ3::cast<City*>(self->city), id)) return;
	if (civ3::net::is_multiplayer()) {
		net::send_production(&the_mp_object(), civ3::cast<City*>(self->city), chosen_type(self), id);
		self->adding_to_queue = 0;
		return;
	}
	cities::set_production(civ3::cast<City*>(self->city), static_cast<int32_t>(chosen_type(self)), id, 1u);
	self->adding_to_queue = 0;
}

void city_form_after_draft(CityForm* self) {
	if (!(static_cast<uint8_t>(static_cast<uint32_t>(civ3::cities::can_draft(civ3::cast<civ3::City*>(self->city), nullptr))) != 0))
		civ3::cast<::civ3::Window*>(self->draft_button)->close();
	civ3::cast<::civ3::Window*>(self)->refresh();
}

int32_t city_form_citizen_place(CityForm* self, Citizen* citizen) {
	City* city(self->city);
	const int32_t last = city->citizens.last;
	int32_t place = 0;
	// The heads by mood, a place apart between moods that have any.
	for (int32_t mood = 0; mood < 5; ++mood) {
		bool any = false;
		for (int32_t k = 0; k <= last; ++k) {
			if (!city->citizens.slots || k < 0 || k > last) continue;
			IdItem* item = city->citizens.slots[k].item;
			if (!item || reinterpret_cast<uintptr_t>(item) == IdList::item_base) continue;
			Citizen* z = civ3::containing<Citizen*>(civ3::cast<IdItem*>(item), IdList::item_base);
			if (z->mood != mood) continue;
			any = true;
			if (z == citizen) return place;
			++place;
		}
		if (any) ++place;
	}
	return -1;
}

void city_form_citizen_tip(CityForm* self, int32_t x, int32_t y, bool popup, bool again) {
	UiRect rect_value{};
	// The tip's rectangle, the causes' indexes and shares as the sort takes
	// them, and a line of the popup, where the original's frame has them;
	// the calls go below it.

	UiRect* rect = civ3::local_view<UiRect>(rect_value);
	civ3::storage_t<int32_t[9]> shares_storage{};
	civ3::storage_t<int32_t[9]> causes_storage{};
	auto&& causes = civ3::local_view<int32_t[9]>(causes_storage), shares = civ3::local_view<int32_t[9]>(shares_storage);
	civ3::FixedString<0x100> line{};
	UiRect* box = civ3::cast<UiRect*>(civ3::cast<UiRect*>(self->citizens_box));
	bool hide = false;
	if (civ3::get_rect(box).contains(static_cast<uint32_t>(x), static_cast<uint32_t>(y))) {
		const auto at = [&] { return city_citizen_at(civ3::cast<City*>(self->city), x, y, box); };
		const int32_t n = at();
		if (n == self->hover_citizen && !again) return;
		Citizen* citizen(civ3::cast<Citizen*>(id_list::object(&civ3::cast<City*>(self->city)->citizens, at())));
		if (citizen) {
			city_form_citizen_place(self, citizen);
			rect->left = x;
			rect->top = self->citizens_box[1];
			rect->right = x + citizen_head_width.get();
			rect->bottom = rect->top + 0x19;
			// An unhappy citizen's popup of the causes of the city's unhappiness,
			// by their shares.
			if (citizen->mood == Citizen::unhappy && popup) {
				Popup* form = civ3::cast<Popup*>(get_popup_form());
				int32_t listed = 0;
				City* city(self->city);
				for (uint32_t k = 0; k < 9; ++k) {
					const uint8_t share = city->unhappiness[k];
					if (share) ++listed;
					causes[k] = static_cast<int32_t>(k);
					shares[k] = share;
				}
				civ3::engine::sort_by_values(9, causes.ptr().as<uint32_t>(), shares.ptr(), true);
				civ3::ui::popup_clear_choices(form, 0, 0);
				const gaddr<char> title = civ3::engine::text_buffer_check_ptr(&civ3::the_text_buffer(), text_labels()[labels::unhappiness_causes / sizeof(uint32_t)]);
				civ3::ui::popup_set_title(form, title);
				for (int32_t k = 0; k < listed; ++k) {
					const uint32_t cause = static_cast<uint32_t>(causes[k]);
					civ3::crt::format(line.ptr(), ::source_literals::str_unhappiness_share.ptr(), shares[k].get(), civ3::crt::string_arg(unhappiness_cause_names()[static_cast<int32_t>(cause)].ptr()));
					popup_add_text(form, line.ptr().as<const char>(), false);
				}
				popup_show(form, 0, 0);
			}
			civ3::ui::citizen_set_tip(citizen);
			citizen_tip_text().assign(citizen->tip.view());
			civ3::engine::window_show_tip(civ3::cast<civ3::Window*>(self), citizen_tip_text().ptr(), rect);
			civ3::engine::window_present_pending();
			self->tip_shown = 1;
			self->hover_citizen = n;
		} else if (self->hover_citizen != -1) {
			hide = true;
		}
	} else {
		hide = true;
	}
	if (self->hover_citizen != -1 && hide) {
		civ3::engine::tooltip_hide();
		self->hover_citizen = -1;
		self->unknown_19d0 = 0;
	}
}

namespace {

// The map's zoom (its slot 0x28), by which a tile is drawn 0x80 by 0x40
// pixels, or 0x40 by 0x20 zoomed out.
int32_t tile_width() { return civ3::the_map().zoomed() ? 0x40 : 0x80; }
int32_t tile_height() { return civ3::the_map().zoomed() ? 0x20 : 0x40; }

// The map's tile at (x, y), its index as the original computes it inline.

// The player's city, or another's for anyone outside a network game with
// the debug bits' `bit`, which a network game clears.
bool owner_or_debug(uint32_t owner, uint32_t bit) {
	if (owner == static_cast<uint32_t>(civ3::the_main_screen().screen_player)) return true;
	Game* game = &the_game();
	if (civ3::net::is_multiplayer()) game->debug_bits &= ~0x0cu;
	return (game->debug_bits & bit) == bit;
}

} // namespace

bool city_form_draw_highlighted_yields(CityForm* self, int32_t x, int32_t y, int32_t n) {
	// The city's place on the screen and the tile's offset, where the
	// original's frame has them; the calls go below it.

	civ3::storage_t<int32_t> sy_storage{};
	civ3::storage_t<int32_t> sx_storage{};
	Local<int32_t> sx = civ3::local_view<int32_t>(sx_storage), sy = civ3::local_view<int32_t>(sy_storage);
	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage), dy = civ3::local_view<int32_t>(dy_storage);
	City* city(self->city);
	main_screen_tile_to_point(&civ3::the_main_screen(), int32_t{city->x}, int32_t{city->y}, sx.ptr(), sy.ptr());
	sx = sx.get() + tile_width() / 2;
	sy = sy.get() + tile_height() / 2;
	map::neighbor_offset(n, dx.ptr(), dy.ptr());
	const int32_t px = tile_width() / 2 * dx.get() + sx.get();
	const int32_t py = tile_height() / 2 * dy.get() + sy.get();
	Map* map = &the_map();
	const auto tile = [&] { return civ3::map::tile_at(map, x, y); };
	Surface* surface = &self->form.surface;
	// A tile of another city's area marked as worked elsewhere.
	if (!tile::has_city(tile()) && tile()->city_area != -1 &&
	    tile()->city_area != civ3::cast<City*>(self->city)->id) {
		const int32_t w = tile_width() / 2;
		const int32_t h = tile_height() / 2;
		civ3::engine::sprite_draw(&art_assets::worked_elsewhere_sprite(), surface, static_cast<uint32_t>(px - w), static_cast<uint32_t>(py - h), nullptr);
	}
	// The tile highlighted before, unless it is this one, given back its
	// yields.
	if (self->hover_tile) {
		if (self->hover_tile == tile()) return true;
		city_form_draw_yields(self);
	}
	if (tile()->city_area != civ3::cast<City*>(self->city)->id) return false;
	civ3::ui::draw_tile_yields(&the_map(), surface, x, y, px, py, static_cast<int32_t>(civ3::cast<City*>(self->city)->owner), true);
	civ3::cast<::civ3::Window*>(self)->present();
	return true;
}

bool city_form_hover_tile(CityForm* self, int32_t x, int32_t y) {
	// The tile's place, where the original's frame has it; the calls go
	// below it.

	civ3::storage_t<int32_t> ty_at_storage{};
	civ3::storage_t<int32_t> tx_at_storage{};
	const Local<int32_t> tx_at = civ3::local_view<int32_t>(tx_at_storage), ty_at = civ3::local_view<int32_t>(ty_at_storage);
	const auto city = [&] { return civ3::cast<City*>(self->city); };
	// The player's city, or another's with the debug bits' 8.
	if (!owner_or_debug(city()->owner, 8)) return false;
	if (static_cast<uint32_t>(civ3::ui::main_screen_tile_from_point(&civ3::the_main_screen(), x, y, tx_at.ptr(), ty_at.ptr())))
		return false;
	Map* map = &the_map();
	const int32_t tx = tx_at.get(), ty = ty_at.get();
	if (tx < 0 || tx >= map->width || ty < 0 || ty >= map->height) return false;
	const auto n = civ3::map::neighbor_index(&the_map(), int32_t{city()->x}, int32_t{city()->y}, tx, ty, 21);
	if (n >= 21 || n < 0) return false;
	// The tile's worker among the city's citizens.
	Citizen* worker = civ3::cities::worker_of_tile(civ3::cast<civ3::City*>(self->city), static_cast<uint32_t>(n));
	if (!worker) return false;
	if (!city_form_draw_highlighted_yields(self, tx, ty, n) && self->hover_tile) {
		self->hover_tile = 0;
		return true;
	}
	// The citizens drawn again, the worker's head highlighted.
	UiRect* box = civ3::cast<UiRect*>(civ3::cast<UiRect*>(self->citizens_box));
	engine::WindowSurface* jgl = civ3::cast<engine::WindowSurface*>(self->form.surface.jgl_surface);
	civ3::engine::form_fill_area(civ3::cast<civ3::Form*>(self), box, jgl ? jgl->clear_colour() : 0xff);
	city_draw_citizens(civ3::cast<City*>(self->city), &self->form.surface, box, uint8_t{0});
	self->hover_tile = civ3::map::tile_at(map, tx, ty);
	const int32_t place = city_form_citizen_place(self, worker);
	if (place <= -1) return true;
	auto& heads = self->citizens_box;
	const int32_t room = heads[2] - heads[0], w = citizen_head_width.get();
	const int32_t count = city()->population.size + 4;
	int32_t step = w;
	if (count > 1 && w * count > room) {
		step = (room - w) / (count - 1);
		step = w < 1 || step < 1 ? 1 : step > w ? w : step;
	}
	civ3::engine::sprite_draw(&self->citizens_head, &self->form.surface, static_cast<uint32_t>(step * place + heads[0]), static_cast<uint32_t>(heads[1]), nullptr);
	self->citizens_due = 1;
	if (city()->owner != static_cast<uint32_t>(civ3::the_main_screen().screen_player)) {
		if (civ3::net::is_multiplayer()) return true;
		if (!owner_or_debug(city()->owner, 4)) return true;
	}
	// The mouse's region the worker's, with the sound of the mouse onto it.
	const int32_t region = -0x17 - worker->index;
	if (self->hover_region != region) {
		self->hover_region = region;
		if (civ3::engine::feedback_on()) civ3::engine::feedback_play(::civ3::source_literals::str_mouseoverleft.ptr());
	}
	return true;
}

int32_t city_form_unit_row_at(CityForm* self, int32_t x, int32_t y) {
	UiRect rect_value{};
	// The row's rectangle, where the original's frame has it; the calls go
	// below it.
	UiRect* rect = civ3::local_view<UiRect>(rect_value);
	auto& box = self->units_box;
	rect->left = box[0];
	rect->top = box[1];
	rect->right = box[0] + 0x20;
	rect->bottom = box[3];
	City* city(self->city);
	const int16_t cx = city->x;
	const int32_t cy = city->y;
	Map* map = &the_map();
	int32_t row = 0;
	if (cx < 0 || cx >= map->width || cy < 0 || cy >= map->height) return -1;
	Tile* t = civ3::map::tile_at(map, cx, cy);
	// The units of the city's tile, as the original inlines tile_units_get:
	// a row of 0x20 pixels each, from the left of the units' box.
	TileUnits* slots = &the_tile_units();
	int32_t next = 0;
	const auto get = [&](int32_t slot) {
		if (slots->slots && slot >= 0 && slot <= slots->last) {
			TileUnitSlot* s = &slots->slots[slot];
			next = s->next;
			return s->unit;
		}
		next = -1;
		return slots->no_unit;
	};
	for (int32_t id = get(static_cast<int32_t>(t->get_unit())); id != -1; id = get(next)) {
		if (!the_unit_list().object(id)) continue;
		if (civ3::get_rect(rect).contains(static_cast<uint32_t>(x), static_cast<uint32_t>(y))) return row;
		civ3::set_rect(rect, civ3::get_rect(rect).offset(0x20, 0));
		++row;
	}
	return -1;
}

void city_form_list_refresh(TaggedListBox* self) {
	NameList* rows = &list_part(self)->rows;
	rows->rewind();
	// Each improvement's row's value: 1 where the shown city cannot build it
	// yet (it would be second in the queue), has it queued or builds it, 0
	// where it can; 0 for every row with Shift held.
	for (int32_t k = 0; k < rows->count; ++k) {
		if (rows->first && rows->current()->unknown_8 == City::improvement) {
			uint32_t value = 0;
			if (!civ3::city_form_shift_held()) {
				City* city(the_city_form().city);
				const auto id = [&] { return rows->first ? rows->at_cursor()->id : 0; };
				if (!cities::can_build_improvement(city, id(), 1u))
					value = 1;
				else
					value = queued_or_built(civ3::cast<City*>(the_city_form().city), id()) ? 1 : 0;
			}
			self->values[k] = value;
		}
		rows->advance();
	}
	civ3::cast<::civ3::Window*>(list_form(self))->refresh();
}

void tagged_list_box_set_rect(TaggedListBox* self, gaddr<void> rect, uint32_t flag) {
	list_box_clear(self->box());
	civ3::ui::list_part_set_bounds_rect(list_part(self), civ3::cast<civ3::UiRect*>(rect), static_cast<int32_t>(flag));
}

Sprite* city_form_building_icon(CityForm* self, int32_t building, bool large) {
	city_form_load_improvement_art(self);
	const Sprite* icons = (large ? self->improvement_icons_large : self->improvement_icons_small);
	return civ3::cast<Sprite*>((icons + building));
}

void city_form_load_improvement_art(CityForm* self) {
	// The picture's surface, where the original's frame has it; the calls go
	// below it.
	Surface surface_storage{};
	Surface* surface = civ3::local_view<Surface>(surface_storage);
	civ3::engine::surface_construct(surface);
	// The era and the culture group of the shown city's owner, or the screen
	// player's without a city, which the art's columns are of.
	const uint32_t owner = self->city ? uint32_t{civ3::cast<City*>(self->city)->owner} : static_cast<uint32_t>(civ3::the_main_screen().screen_player);
	self->era = player(owner)->era;
	biq::Civilization* civ = &civ3::the_scenario().civilizations[player(owner)->race];
	self->culture_group = civ->culture_group;
	bool changed = false;
	if (self->era != self->art_era || self->culture_group != self->art_culture_group) {
		self->art_era = self->era;
		changed = true;
		self->art_culture_group = self->culture_group;
	}
	const auto count = [&] { return civ3::the_scenario().building_count; };
	const auto delete_array = [&](Sprite*& array) {
		if (Sprite* old = civ3::cast<Sprite*>(array)) {
			old->delete_vector(3);
			array = nullptr;
		}
	};
	// Read again where they are missing or the era or culture changed.
	if (self->improvement_icons_small && self->improvement_icons_large && !changed) {
		civ3::engine::surface_destruct(surface);
		return;
	}
	delete_array(self->improvement_icons_small);
	delete_array(self->improvement_icons_large);
	// An array of the heap of `n` sprites, new[]'s, its count before it.
	const auto sprites = [&](int32_t n) -> Sprite* {
		const gaddr<void> block = crt::operator_new(static_cast<uint32_t>(n) * Sprite::size + SpriteArray::header_size);
		if (!block) return nullptr;
		civ3::cast<civ3::crt::ArrayHeader*>(block.as<civ3::crt::ArrayHeader>())->count = static_cast<int32_t>(n);
		const gaddr<void> first = (block.as<uint8_t>() + static_cast<int32_t>(SpriteArray::header_size)).as<void>();
		crt::eh_vector_constructor_iterator(first, Sprite::size, n, ::civ3::code_of<&civ3::engine::sprite_construct>(), ::civ3::code_of<&civ3::engine::sprite_destruct>());
		return civ3::cast<Sprite*>(first);
	};
	const auto read = [&](gaddr<const char> name) {
		const gaddr<char> path =
		    paths::scenario_resolve(&civ3::the_scenario(), gaddr<const char>(name), true);
		civ3::engine::pcx_read(surface, path, nullptr, 0, 0x100, 1);
	};
	// A building's column in the art: of its era, of its culture group, or the
	// first, by its art's kind; its row its art's.
	const auto column = [&](ImprovementArt* art) -> int32_t {
		switch (art->kind) {
		case 1: return self->era;
		case 2: return self->culture_group;
		default: return 0;
		}
	};

	const auto cut = [&](Sprite* sprite, int32_t x, int32_t y, int32_t w, int32_t h) {
		civ3::engine::sprite_copy_surface(sprite, surface, x, y, w, h, 1, 1);
	};
	if (const int32_t n = count()) self->improvement_icons_small = sprites(n);
	read(::source_literals::str_art_city_buildings_small.ptr());
	for (int32_t b = 0; b < count(); ++b) {
		ImprovementArt* art = &the_improvement_art()[b];
		const int32_t row = art->number, col = column(art);
		cut(&self->improvement_icons_small[b], (col + 1) * 0x21, (row + 1) * 0x21, 0x20, 0x20);
	}
	self->improvement_icons_large = sprites(count());
	if (count()) read(::source_literals::str_art_city_buildings_large.ptr());
	for (int32_t b = 0; b < count(); ++b) {
		ImprovementArt* art = &the_improvement_art()[b];
		const int32_t row = art->number, col = column(art);
		cut(&self->improvement_icons_large[b], col * 0x33 + 0x21, row * 0x29 + 0x21, 0x32, 0x28);
	}
	civ3::engine::surface_destruct(surface);
}

uint32_t city_form_draw_improvement_text(Form* form, int32_t id, int32_t, UiRect* box, gaddr<const char> text) {
	// The text's box, where the original's frame has it; the call goes below
	// it.
	UiRect rect_storage{};
	UiRect* rect = civ3::local_view<UiRect>(rect_storage);
	rect->left = box->left;
	rect->top = box->top;
	rect->right = box->right;
	rect->bottom = (box->bottom - box->top) / 2 + box->top;
	city_form_load_improvement_art(&the_city_form());
	// Right of the icon, two pixels down and to the right.
	const int32_t width = building_icons()[id].width;
	rect->left = rect->left + width + 2;
	rect->top = rect->top + 2;
	rect->right = rect->right + 2;
	rect->bottom = rect->bottom + 2;
	if (text)
		civ3::engine::surface_draw_text_left_in_rect(&form->surface, text, civ3::cast<civ3::Clip*>(rect), std::strlen(chars(text)));
	return 1;
}

void city_form_fill_improvements(CityForm* self) {
	// The list's box, where the original's frame has it; the calls go below
	// it.
	UiRect rect_storage{};
	UiRect* rect = civ3::local_view<UiRect>(rect_storage);
	auto& area = self->improvements_box;
	rect->left = area[0];
	rect->top = area[1];
	rect->right = area[2];
	rect->bottom = area[3];
	civ3::ui::scroll_bar_defaults_small();
	// Below its heading.
	rect->top = rect->top + 0x10;
	TaggedListBox* list = &self->improvements_list;
	const auto count = [&] { return civ3::the_scenario().building_count; };
	list->parent = self;
	list->capacity = count();
	if (!list->values) list->values = crt::operator_new(static_cast<uint32_t>(count()) * 4).as<uint32_t>();
	list->count = 0;
	tagged_list_box_set_rect(list, rect, 0u);
	ListBox* box = list->box();
	box->row_draw() = ::civ3::code_of<&civ3::ui::city_form_draw_improvement_icons>().as<void(Form*, int32_t, int32_t, int32_t, int32_t, int32_t)>();
	box->draw_entire_row() = ::civ3::code_of<&civ3::ui::city_form_draw_improvement_text>();
	ListBoxBase* part = list_part(list);
	part->unknown_4c = 0x20;
	DrawingFont* a = civ3::ui::font_get(0xa, 0);
	DrawingFont* b = civ3::ui::font_get(0xa, 0);
	DrawingFont* f = civ3::ui::font_get(0xa, 0);
	civ3::ui::list_part_set_fonts(part, f, b, a);
	civ3::ui::list_set_normal_text_style(part, static_cast<int32_t>(0x80000000u), -1, 1, 1);
	civ3::ui::list_set_selected_text_style(part, static_cast<int32_t>(0x80000000u), -1, 1, 1);
	civ3::ui::list_set_alternate_text_style(part, static_cast<int32_t>(0x80000000u), -1, 1, 1);
	const uint32_t chosen = 0x800001d7u;
	box->unknown_40() = 0;
	box->unknown_18() = static_cast<int32_t>(chosen);
	box->row_color() = ~0u;
	box->unknown_20() = 0;
	box->unknown_44() = ::civ3::source_literals::str_mouseoverright.ptr();
	part->unknown_b8 = 0;
	part->text_indent = 0x20;
	part->gap = 0;
	box->on_select() = ::civ3::code_of<&civ3::engine::debug_trace>().as<void(int32_t)>();
	// The city's improvements: the plain ones, those of the capitalization's
	// kind, the wonders, the small wonders and the spaceship's parts, each a
	// row of its name, of a value and a tag of 0.
	using Building = biq::Building;
	Building* buildings = civ3::the_scenario().buildings;
	const auto add = [&](int32_t k) {
		if (!cities::has_improvement(civ3::cast<City*>(self->city), k, true)) return;
		civ3::temp_str()[0] = 0;
		civ3::temp_str().assign(buildings[k].name.view());
		tagged_list_box_add(list, civ3::temp_str().ptr().as<const char>(), k, 0u, 0u);
	};
	const auto plain = [&](Building* r) {
		return !(r->characteristics & Building::wonder) && !(r->characteristics & Building::small_wonder) &&
		       r->spaceship_part == -1;
	};
	for (int32_t k = 0; k < count(); ++k)
		if (plain(buildings + k) && !(buildings[k].flags & Building::capitalization)) add(k);
	for (int32_t k = 0; k < count(); ++k)
		if (plain(buildings + k) && (buildings[k].flags & Building::capitalization)) add(k);
	for (int32_t k = 0; k < count(); ++k)
		if ((buildings[k].characteristics & Building::wonder) && buildings[k].spaceship_part == -1) add(k);
	for (int32_t k = 0; k < count(); ++k)
		if ((buildings[k].characteristics & Building::small_wonder) && buildings[k].spaceship_part == -1)
			add(k);
	for (int32_t k = 0; k < count(); ++k)
		if (buildings[k].spaceship_part != -1) add(k);
	// Attached to the screen where its part is placed; nothing chosen.
	list_box_attach(&box->standalone_part, civ3::cast<Window*>(self), part->x, part->y, 0x20u);
	list_box_select_row(box, -1, 1);
	list_form(list)->window.flags |= production_list_flag;
	civ3::cast<::civ3::Window*>(list_form(list))->open(0);
}

void city_form_draw_stock(CityForm* self, int32_t kind, UiRect* box, int32_t cols, int32_t rows, int32_t amount, int32_t mark) {
	Sprite* icon = &self->icons[kind];
	// The icon of what the stock lacks: an empty food or shield.
	Sprite* empty = kind == 6   ? civ3::cast<Sprite*>(self->icons[CityForm::empty_food_icon])
	                     : kind == 4 ? civ3::cast<Sprite*>(self->icons[CityForm::empty_shield_icon])
	                                 : nullptr;
	const bool food = kind == 6;
	Surface* surface = self ? civ3::cast<Surface*>(self->form.surface) : nullptr;
	// The grid's steps: the icon's size, or squeezed to fit the box, and the
	// columns centred where they fit.
	int32_t dx = icon->trimmed_width, dy = icon->trimmed_height;
	int32_t indent = 0;
	const int32_t width = box->right - box->left;
	if (width >= dx * cols)
		indent = (box->right - dx * cols - box->left) / 2;
	else if (cols > 1)
		dx = (box->right - box->left - dx) / (cols - 1);
	if (rows > 1) dy = (box->bottom - box->top - dy) / (rows - 1);
	const auto at_x = [&](int32_t x) { return box->left - icon->origin_x + x + indent; };
	const auto at_y = [&](int32_t y) { return box->top - icon->origin_y + y; };
	const auto draw = [&](Sprite* sprite, int32_t x, int32_t y) {
		civ3::engine::sprite_draw(sprite, surface, static_cast<uint32_t>(x), static_cast<uint32_t>(y), nullptr);
	};
	if (mark == -1) {
		// Row by row: the amount's icons, then the empty ones; a starving
		// city's food beyond what it keeps (its surplus is negative) lost.
		for (int32_t r = 0, first = 0, y = 0; r < rows; ++r, y += dy, first += cols) {
			for (int32_t k = 0, n = first, x = 0; k < cols; ++k, ++n, x += dx) {
				const int32_t px = at_x(x), py = at_y(y);
				if (n < amount) {
					if (food && n >= civ3::cast<City*>(self->city)->yields[City::food_surplus] + amount)
						civ3::engine::sprite_draw(&self->icons[CityForm::lost_food_icon], &self->form.surface, static_cast<uint32_t>(px), static_cast<uint32_t>(py), nullptr);
					else
						draw(icon, px, py);
				} else if (empty) {
					draw(empty, px, py);
				}
			}
		}
		return;
	}
	// The mark's icons in all, a column more where the grid holds fewer: the
	// amount's, then the empty ones.
	if (cols * rows < mark) ++cols;
	for (int32_t r = 0, n = 0, y = 0; r < rows; ++r, y += dy) {
		for (int32_t k = 0, x = 0; k < cols; ++k, x += dx) {
			if (n >= mark) continue;
			const int32_t px = at_x(x), py = at_y(y);
			if (n < amount)
				draw(icon, px, py);
			else if (empty)
				draw(empty, px, py);
			++n;
		}
	}
}

void city_form_draw_header(CityForm* self, int32_t x, int32_t y) {
	// The treasury's and the population's digits, where the original's frame
	// has them; the calls go below it.

	civ3::FixedString<12> population_digits{};
	civ3::FixedString<12> gold_digits{};
	const gaddr<char> temp = civ3::temp_str().ptr();
	Surface* surface = &self->form.surface;
	const auto city = [&] { return civ3::cast<City*>(self->city); };
	const auto owner = [&] { return player(city()->owner); };
	const int32_t cost_factor = civ3::players::food_cost_factor(owner(), false);
	// The right column's and the far right's places.
	const int32_t left = x + 0x1a9, right = x + 0x20c;
	const auto font = [&](uint32_t size) {
		civ3::engine::surface_set_font(surface, civ3::ui::font_get(size, 0), nullptr, nullptr, nullptr);
	};
	const auto style = [&](uint32_t color) { civ3::engine::surface_set_style0(surface, color, ~0u, 2, 2); };
	const auto len = [&](gaddr<char> text) { return static_cast<uint32_t>(std::strlen(chars(text))); };
	const auto append = [&](gaddr<const char> text) { civ3::temp_str().append(cstr::view(chars(text))); };
	const auto centred = [&](gaddr<char> text, int32_t at) {
		civ3::engine::surface_draw_text_centered(surface, text, 0, static_cast<uint32_t>(at), static_cast<uint32_t>(civ3::the_scenario().screen_width), static_cast<int32_t>(len(text)));
	};
	const auto text = [&](int32_t at_x, int32_t at_y) {
		civ3::engine::surface_draw_text(surface, temp, static_cast<uint32_t>(at_x), static_cast<uint32_t>(at_y), static_cast<int32_t>(len(temp)));
	};
	// The city's name, across the screen.
	font(0x18);
	style(0x80000000);
	if (const gaddr<char> name = city()->name.ptr()) centred(name, y);
	// Its founding.
	font(0xc);
	style(0x80002108u);
	civ3::temp_str()[0] = 0;
	append(self->city_name_texts[0]);
	append(::civ3::source_literals::str_space.ptr());
	civ3::game::date_format(temp, &city()->founded);
	centred(temp, y + 0x1b);
	// Its owner's treasury.
	civ3::temp_str()[0] = 0;
	style(0x80000000);
	crt::write_decimal(gold_digits.ptr().as<char>(), owner()->gold_key + owner()->gold_rest);
	append(gold_digits.ptr());
	append(::civ3::source_literals::str_space.ptr());
	append(self->city_name_texts[2]);
	crt::upper_case(temp);
	text(left, y + 0x2b);
	// Its population: of each of its sizes a city's ten thousand times the
	// size, and its food's share of the next, with commas between the
	// thousands.
	civ3::temp_str()[0] = 0;
	append(self->city_name_texts[1]);
	append(::civ3::source_literals::str_space.ptr());
	append(::civ3::source_literals::str_space.ptr());
	const int32_t size = city()->population.size;
	const int32_t food = city()->food * 10000;
	if (cost_factor == 0 || (cost_factor == -1 && food == INT32_MIN)) divide_error("city_form_draw_header");
	const uint32_t people = static_cast<uint32_t>(size * (size + 1) / 2 * 10000) + static_cast<uint32_t>(food / cost_factor);
	civ3::crt::format(population_digits.ptr(), ::source_literals::str_unsigned.ptr(), static_cast<unsigned long>(people));
	std::string digits(population_digits.view());
	for (size_t k = digits.size(), n = 0; k > 0; --k, ++n)
		if (n == 3) {
			digits.insert(k, 1, ',');
			n = 0;
		}
	civ3::temp_str().append(digits);
	crt::upper_case(temp);
	text(left, y + 0x3c);
	// Its owner's government and the date.
	civ3::temp_str()[0] = 0;
	biq::Government* government = &civ3::the_scenario().governments[owner()->government];
	append(government->name.ptr());
	crt::upper_case(temp);
	text(right, y + 0x2b);
	civ3::temp_str()[0] = 0;
	civ3::game::date_append_text();
	crt::upper_case(temp);
	text(right, y + 0x3c);
}

void luxury_entry_set(LuxuryEntry* self, int32_t good) {
	self->good = good;
	self->icon = civ3::the_scenario().resources[good].icon;
}

void luxury_list_sort(LuxuryList* self) {
	bool swapped = true;
	for (int32_t pass = 0; self->first && pass < self->size() && swapped; ++pass) {
		swapped = false;
		for (int32_t k = 0; k < self->size() - 1; ++k) {
			LuxuryEntry* a = &self->first[k], *b = &self->first[k + 1];
			if (a->icon <= b->icon) continue;
			swapped = true;
			const int32_t good = a->good, icon = a->icon;
			a->good = b->good;
			a->icon = b->icon;
			b->good = good;
			b->icon = icon;
		}
	}
	}

void city_form_draw_luxuries(CityForm* self) {
	// The digits of a spare count, where the original's frame has them; the
	// calls go below it.
	civ3::FixedString<12> digits{};
	const gaddr<char> temp = civ3::temp_str().ptr();
	Surface* surface = &self->form.surface;
	const int32_t left = (civ3::the_scenario().screen_width - self->background.width) / 2;
	const int32_t top = (civ3::the_scenario().screen_height - self->background.height) / 2;
	// The luxuries' column: their icons and counts from its left, their faces
	// from the middle to its right; a row each, of a ninth of its height.
	const int32_t column = left + 0x9e, faces_left = left + 0xce, right = left + 0x118;
	civ3::engine::surface_set_font(surface, civ3::ui::font_get(0xc, 0), nullptr, nullptr, nullptr);
	civ3::engine::surface_set_style0(surface, 0x80000000u, ~0u, 2, 2);
	if (const gaddr<char> heading = self->section_labels[CityForm::luxuries_label])
		civ3::engine::surface_draw_text(surface, heading, static_cast<uint32_t>(left + 0xa2), static_cast<uint32_t>(top + 0x202), std::strlen(chars(heading)));
	const int32_t row_height = (0xbe) / 8;
	int32_t y = top + 0x20c + 3;
	const bool marketplace =
	    civ3::cities::count_improvements_with_flag(civ3::cast<civ3::City*>(self->city), 0x400) > 0;
	// The luxuries of the scenario, by their icons.
	LuxuryList* list = &the_luxury_list();
	const auto goods = [&] { return civ3::the_scenario().resource_count; };
	const auto good = [&](int32_t g) -> auto& { return civ3::the_scenario().resources[g]; };
	const auto luxury = [&](int32_t g) { return (static_cast<uint8_t>(static_cast<uint32_t>(civ3::biq::resource::is_luxury(&good(g)))) != 0); };
	civ3::ui::luxury_list_reset(civ3::cast<civ3::biq::IntVector*>(list), static_cast<uint32_t>(goods() + 1));
	for (int32_t g = 0, n = 0; g < goods(); ++g) {
		if (!luxury(g)) continue;
		const int32_t k = n++;
		if (static_cast<int32_t>(civ3::int_vector::lava_size(civ3::cast<civ3::biq::IntVector*>(list))) <= k)
			civ3::game::vector_out_of_range(list);
		luxury_entry_set(&list->first[k], g);
	}
	luxury_list_sort(list);
	const auto& face_counts = ::civ3::source_literals::marketplace_luxury_faces;
	using FaceCounts = std::remove_reference_t<decltype(face_counts.get())>;
	const auto faces = deref(face_counts.ptr().as<FaceCounts>());
	uint32_t luxuries = 0;
	City* city(self->city);
	for (int32_t g = 0; g < goods(); ++g) {
		luxury(g);
		if (!cities::has_resource(city, g) || !luxury(g) || luxuries == faces.count - 1) continue;
		++luxuries;
		// Its place among the sorted ones, its icon's.
		int32_t index = -1;
		for (int32_t k = 0; list->first && k < list->size(); ++k) {
			if ((civ3::ui::luxury_list_at(civ3::cast<civ3::biq::IntVector*>(list), static_cast<uint32_t>(k)))->good == g) {
				index = k;
				break;
			}
		}
		civ3::engine::sprite_draw(&self->luxury_icons[index], surface, static_cast<uint32_t>(column + 0xc), static_cast<uint32_t>(y), nullptr);
		// "(n)": the owner's spare copies, plus one.
		civ3::temp_str()[0] = 0;
		const uint8_t spare = player(city->owner)->spare_resources[g];
		civ3::temp_str().assign(::civ3::source_literals::str_open_paren.get());
		crt::write_decimal(digits.ptr().as<char>(), spare + 1);
		civ3::temp_str().append(digits.view());
		civ3::temp_str().append(::civ3::source_literals::str_close_paren.get());
		civ3::engine::surface_draw_text(surface, temp, static_cast<uint32_t>(column), static_cast<uint32_t>(y + 8), std::strlen(chars(temp)));
		Sprite* face = &self->icons[CityForm::luxury_icon];
		if (marketplace) {
			// The marketplace's faces of this luxury, the table's step.
			const int32_t n = faces[static_cast<int32_t>(luxuries)].get() - faces[static_cast<int32_t>(luxuries - 1)].get();
			const int32_t room = (right - column) / 2, w = face->width / 2;
			int32_t step = w;
			if (n > 1 && w * n > room) {
				step = (room - w) / (n - 1);
				step = w < 1 || step < 1 ? 1 : step > w ? w : step;
			}
			for (int32_t k = n, x = faces_left; k > 0; --k, x += step)
				civ3::engine::sprite_draw(face, surface, static_cast<uint32_t>(x), static_cast<uint32_t>(y), nullptr);
		} else {
			civ3::engine::sprite_draw(face, surface, static_cast<uint32_t>(faces_left), static_cast<uint32_t>(y), nullptr);
		}
		y += row_height;
	}
}

void city_form_draw_unit_art(CityForm* self, uint32_t, uint32_t, Surface* surface_addr, int32_t type) {
	// The colours of the owner's palette, where the original's frame has
	// them; the calls go below it.
	civ3::storage_t<uint8_t[0x300]> colours_storage{};
	auto&& colours = civ3::local_view<uint8_t[0x300]>(colours_storage);
	Animation* animation = &self->unit_animation;
	if (!animation->holds_art) return;
	civ3::engine::animation_decode_frame(animation, 3, 0);
	// The city screen draws only when the art's version is nonzero.
	if (!civ3::cast<UnitTypeArt*>(animation->info)->version) return;
	Surface* surface = surface_addr;
	// The surface's rectangle (its jgl surface's), read without a test for
	// none as the original reads it.
	const auto bounds = [&] {
		engine::WindowSurface* jgl = civ3::cast<engine::WindowSurface*>(surface->jgl_surface);
		return jgl ? jgl->bounds() : nullptr;
	};
	const gaddr<uint8_t> shades = civ3::the_scenario().explosion_palette;
	// The six planes of planes.pcx (types 41 to 46) as their sprites, with
	// their shadows, in the owner's colours, but in a game of the setup's
	// kind 2.
	if (!(static_cast<uint8_t>(static_cast<uint32_t>(civ3::game::has_setup_kind(&the_game(), 2))) != 0) && type > 0x28 && type < 0x2f) {
		Sprite* shadow = &art_assets::small_plane_sprites()[type - 0x29];
		Sprite* plane = &art_assets::plane_sprites()[type - 0x29];
		UiRect* a = bounds(), *b = bounds();
		const int32_t x = (b->right - b->left) / 2 - plane->origin_x - plane->trimmed_width / 2 + a->left;
		UiRect* d = bounds(), *e = bounds();
		const int32_t y = (e->bottom - e->top) / 2 - plane->origin_y - plane->trimmed_height / 2 + d->top - 5;
		City* city(self->city);
		recolour_icon(player_palette(player(city->owner)->colour), plane, colours.ptr());
		civ3::engine::sprite_draw_filtered(shadow, surface, static_cast<uint32_t>(x), static_cast<uint32_t>(y), shades, nullptr);
		civ3::engine::sprite_draw(plane, surface, static_cast<uint32_t>(x), static_cast<uint32_t>(y), nullptr);
		return;
	}
	// The animation's frame in the owner's colours, centred, three pixels
	// down.
	Palette* palette =
	    civ3::engine::animation_player_palette(animation, static_cast<int32_t>(civ3::cast<City*>(self->city)->owner));
	Sprite* sprite = civ3::engine::flc_player_sprite(&animation->player);
	UiRect* a = bounds();
	const int32_t x = (a->right - sprite->width - a->left) / 2;
	UiRect* b = bounds();
	const int32_t y = (b->bottom - b->top - sprite->height) / 2 + 3;
	civ3::engine::sprite_draw_blended(sprite, surface, surface, static_cast<uint32_t>(x), static_cast<uint32_t>(y), shades, palette);
}

void city_form_draw_production_art(CityForm* self, int32_t type, int32_t id, Form* form) {
	// Three surfaces of the original's frame, made and destroyed unused.
	civ3::storage_t<Surface[3]> surfaces_storage{};
	auto&& surfaces = civ3::local_view<Surface[3]>(surfaces_storage);
	crt::eh_vector_constructor_iterator(&surfaces, Surface::size, 3, code_of<&engine::surface_construct>(), code_of<&engine::surface_destruct>());
	if (type == City::improvement) {
		// The improvement's large icon, centred on the form, 0x13 pixels up.
		city_form_load_improvement_art(&the_city_form());
		Sprite* icon = &the_city_form().improvement_icons_large[id];
		Surface* surface = &form->surface;
		engine::WindowSurface* jgl = civ3::cast<engine::WindowSurface*>(surface->jgl_surface);
		icon->origin_x = ((jgl ? static_cast<int32_t>(jgl->width()) : 0) - icon->trimmed_width) / 2;
		engine::WindowSurface* jgl2 = civ3::cast<engine::WindowSurface*>(surface->jgl_surface);
		icon->origin_y =
		    ((jgl2 ? static_cast<int32_t>(jgl2->height()) : 0) - icon->trimmed_height) / 2 - 0x13;
		civ3::engine::sprite_draw(icon, form ? surface : nullptr, 0, 0, nullptr);
	} else if (type == City::unit) {
		city_form_draw_unit_art(self, 0u, 4u, form ? civ3::cast<Surface*>(form->surface) : nullptr, id);
	}
	crt::eh_vector_destructor_iterator(&surfaces, Surface::size, 3, code_of<&engine::surface_destruct>());
}

} // namespace civ3::ui

// The production list's choice (its on_select, cdecl), of the global screen.
uint32_t civ3::ui::city_form_production_choose(int32_t id) {
	city_form_choose_order(&civ3::the_city_form(), id);
	return 0u;
}
// The luxuries' list's static constructor, entry 0x00680010 of the C
// runtime's table of initialisers, and the destructor it gives atexit.
uint32_t civ3::ui::luxury_list_static_initialize() {
	civ3::ui::luxury_list_construct(civ3::cast<civ3::biq::IntVector*>(civ3::the_luxury_list()));
	return platform::lifetime::on_exit(&civ3::ui::luxury_list_static_destroy);
}
uint32_t civ3::ui::luxury_list_static_destroy() {
	return civ3::ui::luxury_list_destruct(civ3::cast<civ3::biq::IntVector*>(civ3::the_luxury_list()));
}
// The luxuries' list's own methods, the C++ library's vector of pairs as
// MSVC 6 instantiates it: its constructor (100 reset entries), destructor,
// reset (to `n` reset entries) and checked subscript. The vector's insert
// and erase are the lava's (civ3/game/int_vector.cpp), with the pair's
// copy and construction (0x0041c7b0, 0x00426cd0) inlined, as the original
// inlines them elsewhere. A reset entry is no good and the icon 1000.
namespace {

using civ3::biq::IntVector;
constexpr int32_t reset_good = -1, reset_icon = 1000;

// Every entry from first to last reset.
void reset_all(IntVector* v) {
	for (civ3::LuxuryEntry* at = civ3::cast<civ3::LuxuryEntry*>(v->first); at != civ3::cast<civ3::LuxuryEntry*>(v->last); at = (at + 1)) {
		civ3::LuxuryEntry* e(at);
		e->good = reset_good;
		e->icon = reset_icon;
	}
}

// The vector made `n` long by the original's resize: the reset entry at
// `value` (a local of the caller's frame, its calls `depth` below c.esp)
// added at the end, or the entries past `n` erased.
void resize(IntVector* v, uint32_t n, civ3::LuxuryEntry* entry) {
	entry->good = reset_good;
	entry->icon = reset_icon;
	const uint32_t size = civ3::int_vector::pairs_count(v);
	if (size < n) {
		civ3::int_vector::pairs_insert(v, v->last, n - size, entry);
	} else if (v->first && n < size) {
		civ3::int_vector::pairs_erase(v, v->first.plus(static_cast<int32_t>(2 * n)), v->last);
	}
}

} // namespace

// The allocator's byte, an empty class's, is initialized to 0; the original
// copies an unset stack byte ([esp+3] at 0x0041c868).
civ3::biq::IntVector* civ3::ui::luxury_list_construct(IntVector* v) {
	LuxuryEntry initial_storage{};
	LuxuryEntry* initial = civ3::local_view<LuxuryEntry>(initial_storage);
	v->allocator = 0;

	v->first = nullptr;
	v->last = nullptr;
	v->end = nullptr;
	resize(v, 100, initial);
	reset_all(v);
	return v;
}
// Its entries' destruction (none to do), its storage freed and the vector
// emptied.
uint32_t civ3::ui::luxury_list_destruct(civ3::biq::IntVector* v) {
	v->last = v->first;
	civ3::crt::operator_delete(civ3::gaddr<void>(v->first));
	v->first = nullptr;
	v->last = nullptr;
	v->end = nullptr;
	return 0;
}
// The vector emptied, then made `n` reset entries long. Its one caller
// reads nothing of eax.
uint32_t civ3::ui::luxury_list_reset(IntVector* v, uint32_t count) {
	LuxuryEntry initial_storage{};
	LuxuryEntry* initial = civ3::local_view<LuxuryEntry>(initial_storage);
	v->last = v->first;
	resize(v, count, initial);
	reset_all(v);
	return 0u;
}
// The checked subscript: the place of entry `i`, after the vectors' range
// error (which the original's copy of it, 0x00425ee0, throws alike) for one
// past the end.
civ3::LuxuryEntry* civ3::ui::luxury_list_at(civ3::biq::IntVector* v, const uint32_t i) {
	if (!v->first || civ3::int_vector::pairs_count(v) <= i) civ3::game::vector_out_of_range(v);
	return civ3::cast<civ3::LuxuryEntry*>(v->first) + static_cast<int32_t>(i);
}
