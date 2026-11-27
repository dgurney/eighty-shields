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
#include "civ3/net/screen_views.h"
#include "civ3/engine/native/animation.h"
#include "civ3/engine/native/animation_step.h"
#include "civ3/engine/native/form_fill.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/ui/native/popup_setters.h"
#include "civ3/engine/native/feedback.h"
#include "civ3/ui/native/ui_styles.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/guest/bytes.h"
#include "civ3/crt/host.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/native/text_helpers.h"
#include "civ3/game/audio.h"
#include "civ3/engine/debug_trace.h"
#include "civ3/engine/files.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/window_helpers.h"
#include "civ3/engine/native/window_redraw.h"
#include "civ3/engine/native/window_tooltip.h"
#include "civ3/game/native/dates.h"
#include "civ3/game/native/int_vector.h"
#include "civ3/ui/list_box.h"
#include "civ3/net/multiplayer.h"
#include "civ3/guest/frame.h"
#include "civ3/guest/code.h"
#include "civ3/ui/native/city_form_methods.h"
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

#include "platform/timer.h"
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
#include "civ3/game/int_vector.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/net/senders.h"
#include "civ3/ui/city_draw.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/interface_art.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/list_part.h"
#include "civ3/game/labels.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/popup.h"

#include <cstring>
#include <string>

namespace civ3::ui {

namespace {

CIV3_LITERAL(citizen_head_width, int32_t, 49);
CIV3_GLOBAL(plane_sprites, plane_sprites, embed<Sprite>[6]);
CIV3_GLOBAL(small_plane_sprites, small_plane_sprites, embed<Sprite>[6]);
CIV3_GLOBAL(citizen_tip_text, citizen_tip_text, char[0x104]);
CIV3_GLOBAL(unhappiness_cause_names, unhappiness_cause_names, char[City::unhappy_causes][0x104]);

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
bool yes(uint32_t al) { return static_cast<uint8_t>(al) != 0; }

bool multiplayer() { return yes(static_cast<uint32_t>(civ3::net::is_multiplayer())); }

// The player's city, or another's for anyone outside a network game with
// the debug bits' 4, which a network game clears, as the draft button's
// test inlines it.
bool controls_inline(City city) {
	if (city.owner() == static_cast<uint32_t>(civ3::the_main_screen().screen_player().get())) return true;
	if (multiplayer()) return false;
	Game game = the_game();
	if (multiplayer()) game.debug_bits() &= ~0x0cu;
	return (game.debug_bits() & 4) == 4;
}

// A list's virtual bases, by its vbtable from its vbptr: its form and its
// list part.
Form list_form(TaggedListBox list) { return list.box().window(); }
ListBoxBase list_part(TaggedListBox list) { return list.box().base(); }
Form queue_list_form(CityForm self) { return list_form(self.queue_list()); }

// The production queue's window's surface, or none for none, as the casts
// compile to.
Surface queue_surface(CityForm self) {
	return self.queue_window() ? Surface(self.queue_window().surface()) : Surface::none();
}

// The type of the production list's row that its rows' cursor is on, its
// item's tag (City::unit or City::improvement), or none without rows.
uint32_t chosen_type(CityForm self) {
	const NameList rows = list_part(self.production_list()).rows();
	return rows.first() ? rows.current().unknown_8().get() : 0;
}

// Whether the shown city has the improvement queued or builds it.
bool queued_or_built(City city, int32_t building) {
	for (int32_t k = 0; k < city.queue_count(); ++k) {
		const CityOrder o = city.queue()[u32(k)];
		if (o.id() == building && o.type() == City::improvement) return true;
	}
	return city.order().type() == City::improvement && city.order().id() == building;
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
void go_to(CityForm self, City other, bool rows_first) {
	self.queue_window().as<::civ3::Window>().close();
	city_form_close_production(self);
	city_form_close_queue(self);
	self.city() = other;
	city_form_center(self);
	map_city_shown().set(self.city().get());
	if (rows_first) self.first_unit_row() = 0;
	const auto city = [&] { return City(self.city()); };
	civ3::ui::main_screen_center_on(civ3::the_main_screen(), city().x(), city().y() + 2, 0, 1, 1);
	if (!rows_first) self.first_unit_row() = 0;
	if (city().order().type() == City::unit) load_unit_animation(self);
	civ3::ui::animator_run(civ3::the_animator());
	city_draw_citizens(City(self.city()), self.form().surface(), civ3::cast<UiRect>(self.citizens_box()), uint8_t{0});
	const Button draft = self.draft_button();
	if (yes(static_cast<uint32_t>(civ3::cities::can_draft(civ3::City(self.city()), civ3::Citizen(0)))) && controls_inline(city()))
		draft.as<::civ3::Window>().open(0);
	else
		draft.as<::civ3::Window>().close();
	self.as<::civ3::Window>().refresh();
}

// Whether the city list holds another city than `self`'s one: its count
// (the slots up to the last, less the free ones) above 1.
bool more_than_one_city(const IdList& list) { return list.last() - list.free_count() + 1 > 1; }

// The city in slot `k` where it is the owner's, as the walks inline the
// list's lookup.
City owners_city(const IdList& list, int32_t k, uint8_t owner) {
	const City city = list.at_address<City>(list.object(k));
	return city && city.owner() == owner ? city : list.at_address<City>(gaddr<City>(nullptr));
}

} // namespace

void city_form_center(CityForm self) {
	const int32_t free_x = civ3::the_scenario().screen_width() - self.background().width();
	const int32_t top = (civ3::the_scenario().screen_height() - self.background().height()) / 2;
	// A head for each citizen, up to 16.
	int32_t heads = 1;
	if (self.city()) {
		const int32_t size = City(self.city()).population().size();
		heads = (size > 15 ? 15 : size) + 1;
	}
	const Array<Field<int32_t>, 4> box = self.citizens_box();
	box[1] = top + 0x1b1;
	const int32_t left = free_x / 2 - 25 * heads + 0x200;
	box[0] = left;
	box[3] = top + 0x1e3;
	box[2] = left + (heads * 5 + 10) * 10;
}

void city_form_close_queue(CityForm self) {
	if (!self.queue_shown()) return;
	queue_list_form(self).as<::civ3::Window>().close();
	self.queue_shown() = 0;
	self.as<::civ3::Window>().refresh();
}

void city_form_close_production(CityForm self) {
	if (!self.list_shown()) return;
	tagged_list_box_clear_values(self.production_list());
	list_box_clear(self.production_list().box());
	self.list_shown() = 0;
	if (civ3::engine::window_shown(queue_list_form(self).as<civ3::Window>()) && self.queue_shown()) {
		queue_list_form(self).as<::civ3::Window>().close();
		self.queue_shown() = 0;
		self.as<::civ3::Window>().refresh();
	}
}

void city_form_close(CityForm self) {
	if (!self.open()) return;
	self.open() = 0;
	self.as<::civ3::Window>().close();
	// The main screen as the screen found it.
	civ3::the_scenario().map_zoomed() = city_form_kept_zoom().get();
	if (self.city()) {
		const City city(self.city());
		civ3::ui::main_screen_center_on(civ3::the_main_screen(), int32_t{city.x()}, int32_t{city.y()}, 0, 1, 0);
	}
	civ3::ui::animator_run(civ3::the_animator());
	self.queue_window().as<::civ3::Window>().close();
	if (self.list_shown()) {
		tagged_list_box_clear_values(self.production_list());
		list_box_clear(self.production_list().box());
		self.list_shown() = 0;
		if (civ3::engine::window_shown(queue_list_form(self).as<civ3::Window>())) city_form_close_queue(self);
	}
	city_form_close_queue(self);
	self.city() = 0;
	city_form_center(self);
	the_animator().battle_shown() &= ~1;
	map_city_shown() = nullptr;
	const MainScreen screen = civ3::the_main_screen();
	civ3::ui::main_screen_scroll_to(screen, screen.scroll_x(), screen.scroll_y(), 0, 1);
	window_refresh(civ3::the_main_screen().as<Form>());
	window_refresh(civ3::the_main_gui().as<Form>());
	civ3::engine::window_present(civ3::the_main_screen().as<civ3::Form>(), 0);
	if (city_form_kept_log()) {
		for (const Form panel : {net::screens::turn_panel_1(), net::screens::turn_panel_2(), net::screens::turn_panel_3()})
			panel.window().open(0);
		if (!civ3::the_main_screen().main_gui_open()) {
			civ3::the_main_screen().main_gui_open() = 1;
			civ3::the_main_gui().as<::civ3::Window>().refresh();
		} else {
			window_open(civ3::the_main_gui().as<Window>(), 0u);
		}
	}
	// The key that closed it to an advisor (F1 to F6), passed on to the main
	// screen.
	if (const int32_t key = self.opener()) {
		const uint32_t window = civ3::engine::window_graphics()->window_handle();
		platform::timer::post(window, 0x100, u32(key), 0);
		self.opener() = 0;
	}
}

void city_form_next_city(CityForm self) {
	const IdList list = the_city_list();
	if (!more_than_one_city(list)) return;
	const City city(self.city());
	const int32_t id = city.id();
	// From the one after it round to it: past the last back to the first,
	// which is the shown city itself where it is the first.
	for (int32_t k = id == list.last() ? 0 : id + 1; k != id; ++k) {
		if (k > list.last()) k = 0;
		if (const City other = owners_city(list, k, city.owner())) {
			go_to(self, other, false);
			return;
		}
	}
}

void city_form_previous_city(CityForm self) {
	const IdList list = the_city_list();
	if (!more_than_one_city(list)) return;
	const City city(self.city());
	const int32_t id = city.id();
	for (int32_t k = id == 0 ? list.last() : id - 1; k != id; --k) {
		if (k < 0) k = list.last();
		if (const City other = owners_city(list, k, city.owner())) {
			go_to(self, other, true);
			return;
		}
	}
}

void city_form_queue_set(CityForm self, int32_t type, int32_t id, int32_t row, uint32_t add) {
	const City city(self.city());
	// In a network game the change goes to the host, with the queue's chosen
	// row; the screen shows it when the host's message comes back
	// (city_form_queue_changed).
	if (multiplayer()) {
		const int32_t selected = list_part(self.queue_list()).selected();
		net::send_queue_set(the_mp_object(), city, type, id, row, add, selected);
		return;
	}
	queue_list_form(self).as<::civ3::Window>().close();
	civ3::engine::sprite_draw(self.queue_box(), queue_surface(self), 0, 0, civ3::Palette(0));
	// An improvement that the city has queued or builds is not queued again.
	if (type == City::improvement) {
		if (queued_or_built(City(self.city()), id)) {
			city_form_queue_fill(self);
			city_form_lay_out_production(self);
			return;
		}
		list_box_select_row(self.production_list().box(), -1, 1);
	}
	civ3::cities::queue_set(civ3::City(self.city()), type, id, row, static_cast<int32_t>(add));
	if (add == 1) City(self.city()).queue_row() = next_row(list_part(self.queue_list()).selected());
	city_form_queue_fill(self);
	city_form_list_refresh(self.production_list());
	city_form_lay_out_production(self);
}

void city_form_queue_changed(CityForm self, int32_t type, int32_t id, uint32_t add, int32_t row) {
	if (multiplayer() && !civ3::engine::window_shown(self.as<civ3::Window>())) return;
	queue_list_form(self).as<::civ3::Window>().close();
	civ3::engine::sprite_draw(self.queue_box(), queue_surface(self), 0, 0, civ3::Palette(0));
	if (type == City::improvement) {
		if (multiplayer()) City(self.city()).queue_row() = next_row(row);
		if (queued_or_built(City(self.city()), id)) {
			city_form_queue_fill(self);
			city_form_lay_out_production(self);
			return;
		}
		list_box_select_row(self.production_list().box(), -1, 1);
	}
	if (add == 1) City(self.city()).queue_row() = next_row(row);
	city_form_queue_fill(self);
	city_form_list_refresh(self.production_list());
	city_form_lay_out_production(self);
}

void city_form_lay_out_production(CityForm self) {
	const Form window = self.queue_window();
	const JglSurface window_jgl = *window.surface().jgl_surface();
	const int32_t height = window_jgl ? static_cast<int32_t>(window_jgl.height()) : 0;
	// What the queue leaves of the window's height, which the list takes.
	const int32_t room = height - queue_list_form(self).window().area_bottom() - 0x1e;
	const Form list = list_form(self.production_list());
	list.as<::civ3::Window>().close();
	const DrawingFont font = civ3::ui::font_get(0xa, 1);
	civ3::engine::sprite_draw(self.queue_box(), queue_surface(self), 0, 0, civ3::Palette(0));
	// The queue's title, red with Shift held (its orders then go into the
	// queue rather than the city's production).
	const bool shift = civ3::city_form_shift_held() != 0;
	const uint32_t color = shift ? 0x80007c00u : 0x80000000u;
	const Surface surface = window.surface();
	civ3::engine::surface_set_style0(surface, color, ~0u, 2, 2);
	// The original reads the rectangle without a test, as the queue's window
	// always has a jgl surface.
	const UiRect rect = surface.jgl_surface() ? surface.jgl_surface()->as<civ3::engine::WindowSurface>().bounds() : UiRect::none();
	if (const gaddr<char> title = self.queue_texts()[shift ? 1 : 0]) {
		const int32_t width = rect.right() - rect.left();
		civ3::engine::surface_draw_text_centered_in(surface, font, title, 5, 0xb, u32(width), Bytes(title).str().size());
	}
	// The list laid out below the queue, as wide as its window was.
	const engine::WindowSurface list_jgl = list.surface().jgl_surface()->as<engine::WindowSurface>();
	const int32_t width = list_jgl ? static_cast<int32_t>(list_jgl.width()) : 0;
	list.as<::civ3::Window>().resize(width, room, 0, 0);
	const ListBoxBase part = list_part(self.production_list());
	part.height() = list.window().area_bottom() - list.window().area_top();
	const ListBox box = self.production_list().box();
	box.on_select() = 0;
	const int32_t top = queue_list_form(self).window().area_bottom() + 0x14;
	part.attach_to(window.window(), 5, top, 0x20);
	list.window().flags() |= production_list_flag;
	box.on_select() = code_of<&city_form_production_choose>();
	list.as<::civ3::Window>().open(0);
	window.as<::civ3::Window>().refresh();
	const int32_t bottom = queue_list_form(self).window().area_bottom();
	civ3::engine::sprite_draw(self.queue_bar(), queue_surface(self), 3, u32(bottom + 0xa), civ3::Palette(0));
	window.as<::civ3::Window>().present();
}

void city_form_choose_order(CityForm self, int32_t id) {
	civ3::game::play_sound_effect(5);
	if ((platform::input::asynchronous_key_state(0x10) >> 8) & 0xff) self.adding_to_queue() = 1;
	if (self.adding_to_queue()) {
		// Into the queue at its chosen row, at most just past its last.
		const int32_t count = City(self.city()).queue_count();
		if (list_part(self.queue_list()).selected() > count)
			list_box_select_row(self.queue_list().box(), count, 1);
		const int32_t row = list_part(self.queue_list()).selected();
		city_form_queue_set(self, static_cast<int32_t>(chosen_type(self)), id, row, 1u);
		self.adding_to_queue() = 0;
		return;
	}
	// An improvement the city has queued or builds is not chosen again.
	if (chosen_type(self) == City::improvement && queued_or_built(City(self.city()), id)) return;
	if (multiplayer()) {
		net::send_production(the_mp_object(), City(self.city()), chosen_type(self), id);
		self.adding_to_queue() = 0;
		return;
	}
	cities::set_production(City(self.city()), static_cast<int32_t>(chosen_type(self)), id, 1u);
	self.adding_to_queue() = 0;
}

void city_form_after_draft(CityForm self) {
	if (!yes(static_cast<uint32_t>(civ3::cities::can_draft(civ3::City(self.city()), civ3::Citizen(0)))))
		self.draft_button().as<::civ3::Window>().close();
	self.as<::civ3::Window>().refresh();
}

int32_t city_form_citizen_place(CityForm self, Citizen citizen) {
	const City city(self.city());
	const int32_t last = city.citizens().last();
	int32_t place = 0;
	// The heads by mood, a place apart between moods that have any.
	for (int32_t mood = 0; mood < 5; ++mood) {
		bool any = false;
		for (int32_t k = 0; k <= last; ++k) {
			if (!city.citizens().slots().get() || k < 0 || k > last) continue;
			const gaddr<IdItem> item = city.citizens().slots()[u32(k)].item().get();
			if (!item || (item.as<uint8_t>() - static_cast<int32_t>(IdList::item_base)) == nullptr) continue;
			const Citizen z = civ3::containing<Citizen>(IdItem(item), IdList::item_base);
			if (z.mood() != mood) continue;
			any = true;
			if (z == citizen) return place;
			++place;
		}
		if (any) ++place;
	}
	return -1;
}

void city_form_citizen_tip(CityForm self, int32_t x, int32_t y, bool popup, bool again) {
	civ3::storage_t<UiRect> rect_value{};
	// The tip's rectangle, the causes' indexes and shares as the sort takes
	// them, and a line of the popup, where the original's frame has them;
	// the calls go below it.

	const UiRect rect = civ3::local_view<UiRect>(rect_value);
	civ3::storage_t<int32_t[9]> shares_storage{};
	civ3::storage_t<int32_t[9]> causes_storage{};
	const Array<Field<int32_t>, 9> causes = civ3::local_view<int32_t[9]>(causes_storage), shares = civ3::local_view<int32_t[9]>(shares_storage);
	civ3::storage_t<char[0x100]> line_storage{};
	const Text<0x100> line = civ3::local_view<char[0x100]>(line_storage);
	const UiRect box = UiRect(self.citizens_box().ptr().as<UiRect>());
	bool hide = false;
	if (platform::rect::contains(civ3::rect_storage(box), u32(x), u32(y))) {
		const auto at = [&] { return city_citizen_at(City(self.city()), x, y, box); };
		const int32_t n = at();
		if (n == self.hover_citizen() && !again) return;
		const Citizen citizen(id_list::object(City(self.city()).citizens(), at()).as<Citizen>());
		if (citizen) {
			city_form_citizen_place(self, citizen);
			rect.left() = x;
			rect.top() = self.citizens_box()[1];
			rect.right() = x + citizen_head_width.get();
			rect.bottom() = rect.top() + 0x19;
			// An unhappy citizen's popup of the causes of the city's unhappiness,
			// by their shares.
			if (citizen.mood() == Citizen::unhappy && popup) {
				const Popup form = Popup(get_popup_form());
				int32_t listed = 0;
				const City city(self.city());
				for (uint32_t k = 0; k < 9; ++k) {
					const uint8_t share = city.unhappiness()[k];
					if (share) ++listed;
					causes[k] = static_cast<int32_t>(k);
					shares[k] = share;
				}
				civ3::engine::sort_by_values(9, causes.ptr().as<uint32_t>(), shares.ptr(), true);
				civ3::ui::popup_clear_choices(form, 0, 0);
				const gaddr<char> title = civ3::engine::text_buffer_check_ptr(civ3::the_text_buffer(), text_labels()[labels::unhappiness_causes / sizeof(uint32_t)].get());
				civ3::ui::popup_set_title(form, title);
				for (int32_t k = 0; k < listed; ++k) {
					const uint32_t cause = u32(causes[u32(k)]);
					civ3::crt::format(line.ptr(), ::source_literals::str_unhappiness_share.ptr(), shares[u32(k)].get(), civ3::crt::string_arg(unhappiness_cause_names()[cause].ptr()));
					popup_add_text(form, line.ptr().as<const char>(), false);
				}
				popup_show(form, 0, 0);
			}
			civ3::citizens::set_tip(citizen);
			civ3::bytes_of(citizen_tip_text()).strcpy(civ3::bytes_of(citizen.tip()));
			civ3::engine::window_show_tip(self.as<civ3::Window>(), citizen_tip_text().ptr(), rect);
			civ3::engine::window_present_pending();
			self.tip_shown() = 1;
			self.hover_citizen() = n;
		} else if (self.hover_citizen() != -1) {
			hide = true;
		}
	} else {
		hide = true;
	}
	if (self.hover_citizen() != -1 && hide) {
		civ3::engine::tooltip_hide();
		self.hover_citizen() = -1;
		self.unknown_19d0() = 0;
	}
}

namespace {

// The map's zoom (its slot 0x28), by which a tile is drawn 0x80 by 0x40
// pixels, or 0x40 by 0x20 zoomed out.
bool zoomed() {
	return static_cast<uint8_t>(the_map().zoomed()) != 0;
}
int32_t tile_width() { return zoomed() ? 0x40 : 0x80; }
int32_t tile_height() { return zoomed() ? 0x20 : 0x40; }

// The map's tile at (x, y), its index as the original computes it inline.
int32_t tile_index(const Map& map, int32_t x, int32_t y) {
	return static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xffff) >> 1)) & 0xffff);
}

// The player's city, or another's for anyone outside a network game with
// the debug bits' `bit`, which a network game clears.
bool owner_or_debug(uint32_t owner, uint32_t bit) {
	if (owner == static_cast<uint32_t>(civ3::the_main_screen().screen_player().get())) return true;
	Game game = the_game();
	if (multiplayer()) game.debug_bits() &= ~0x0cu;
	return (game.debug_bits() & bit) == bit;
}

} // namespace

bool city_form_draw_highlighted_yields(CityForm self, int32_t x, int32_t y, int32_t n) {
	// The city's place on the screen and the tile's offset, where the
	// original's frame has them; the calls go below it.

	civ3::storage_t<int32_t> sy_storage{};
	civ3::storage_t<int32_t> sx_storage{};
	Local<int32_t> sx = civ3::local_view<int32_t>(sx_storage), sy = civ3::local_view<int32_t>(sy_storage);
	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage), dy = civ3::local_view<int32_t>(dy_storage);
	const City city(self.city());
	main_screen_tile_to_point(civ3::the_main_screen(), int32_t{city.x()}, int32_t{city.y()}, sx.ptr(), sy.ptr());
	sx = sx.get() + tile_width() / 2;
	sy = sy.get() + tile_height() / 2;
	map::neighbor_offset(n, dx.ptr(), dy.ptr());
	const int32_t px = tile_width() / 2 * dx.get() + sx.get();
	const int32_t py = tile_height() / 2 * dy.get() + sy.get();
	const Map map = the_map();
	const auto tile = [&] { return map::tile(map, tile_index(map, x, y)); };
	const Surface surface = self.form().surface();
	// A tile of another city's area marked as worked elsewhere.
	if (!tile::has_city(tile()) && tile().city_area() != -1 &&
	    tile().city_area() != City(self.city()).id()) {
		const int32_t w = tile_width() / 2;
		const int32_t h = tile_height() / 2;
		civ3::engine::sprite_draw(worked_elsewhere_marker(), surface, u32(px - w), u32(py - h), civ3::Palette(0));
	}
	// The tile highlighted before, unless it is this one, given back its
	// yields.
	if (self.hover_tile()) {
		if (self.hover_tile() == tile()) return true;
		city_form_draw_yields(self);
	}
	if (tile().city_area() != City(self.city()).id()) return false;
	civ3::map::draw_tile_yields(the_map(), surface, x, y, px, py, static_cast<int32_t>(City(self.city()).owner()), true);
	self.as<::civ3::Window>().present();
	return true;
}

bool city_form_hover_tile(CityForm self, int32_t x, int32_t y) {
	// The tile's place, where the original's frame has it; the calls go
	// below it.

	civ3::storage_t<int32_t> ty_at_storage{};
	civ3::storage_t<int32_t> tx_at_storage{};
	const Local<int32_t> tx_at = civ3::local_view<int32_t>(tx_at_storage), ty_at = civ3::local_view<int32_t>(ty_at_storage);
	const auto city = [&] { return City(self.city()); };
	// The player's city, or another's with the debug bits' 8.
	if (!owner_or_debug(city().owner(), 8)) return false;
	if (static_cast<uint32_t>(civ3::ui::main_screen_tile_from_point(civ3::the_main_screen(), x, y, tx_at.ptr(), ty_at.ptr())))
		return false;
	const Map map = the_map();
	const int32_t tx = tx_at.get(), ty = ty_at.get();
	if (tx < 0 || tx >= map.width() || ty < 0 || ty >= map.height()) return false;
	const auto n = civ3::map::neighbor_index(the_map(), int32_t{city().x()}, int32_t{city().y()}, tx, ty, 21);
	if (n >= 21 || n < 0) return false;
	// The tile's worker among the city's citizens.
	const Citizen worker = civ3::cities::worker_of_tile(civ3::City(self.city()), u32(n));
	if (!worker) return false;
	if (!city_form_draw_highlighted_yields(self, tx, ty, n) && self.hover_tile()) {
		self.hover_tile() = 0;
		return true;
	}
	// The citizens drawn again, the worker's head highlighted.
	const UiRect box = UiRect(self.citizens_box().ptr().as<UiRect>());
	const engine::WindowSurface jgl = self.form().surface().jgl_surface()->as<engine::WindowSurface>();
	civ3::engine::form_fill_area(self.as<civ3::Form>(), box, jgl ? jgl.clear_colour() : 0xff);
	city_draw_citizens(City(self.city()), self.form().surface(), box, uint8_t{0});
	self.hover_tile() = map::tile(map, tile_index(map, tx, ty));
	const int32_t place = city_form_citizen_place(self, worker);
	if (place <= -1) return true;
	const Array<Field<int32_t>, 4> heads = self.citizens_box();
	const int32_t room = heads[2] - heads[0], w = citizen_head_width.get();
	const int32_t count = city().population().size() + 4;
	int32_t step = w;
	if (count > 1 && w * count > room) {
		step = (room - w) / (count - 1);
		step = w < 1 || step < 1 ? 1 : step > w ? w : step;
	}
	civ3::engine::sprite_draw(self.citizens_head(), self.form().surface(), u32(step * place + heads[0]), u32(heads[1].get()), civ3::Palette(0));
	self.citizens_due() = 1;
	if (city().owner() != static_cast<uint32_t>(civ3::the_main_screen().screen_player().get())) {
		if (multiplayer()) return true;
		if (!owner_or_debug(city().owner(), 4)) return true;
	}
	// The mouse's region the worker's, with the sound of the mouse onto it.
	const int32_t region = -0x17 - worker.index();
	if (self.hover_region() != region) {
		self.hover_region() = region;
		if (civ3::engine::feedback_on()) civ3::engine::feedback_play(::civ3::source_literals::str_mouseoverleft.ptr());
	}
	return true;
}

int32_t city_form_unit_row_at(CityForm self, int32_t x, int32_t y) {
	civ3::storage_t<UiRect> rect_value{};
	// The row's rectangle, where the original's frame has it; the calls go
	// below it.
	const UiRect rect = civ3::local_view<UiRect>(rect_value);
	const Array<Field<int32_t>, 4> box = self.units_box();
	rect.left() = box[0];
	rect.top() = box[1];
	rect.right() = box[0] + 0x20;
	rect.bottom() = box[3];
	const City city(self.city());
	const int16_t cx = city.x();
	const int32_t cy = city.y();
	const Map map = the_map();
	int32_t row = 0;
	if (cx < 0 || cx >= map.width() || cy < 0 || cy >= map.height()) return -1;
	const Tile t = map::tile(map, tile_index(map, cx, cy));
	// The units of the city's tile, as the original inlines tile_units_get:
	// a row of 0x20 pixels each, from the left of the units' box.
	const TileUnits slots = the_tile_units();
	int32_t next = 0;
	const auto get = [&](int32_t slot) {
		if (slots.slots().get() && slot >= 0 && slot <= slots.last()) {
			const TileUnitSlot s = slots.slots()[u32(slot)];
			next = s.next();
			return s.unit().get();
		}
		next = -1;
		return slots.no_unit().get();
	};
	for (int32_t id = get(static_cast<int32_t>(t.get_unit())); id != -1; id = get(next)) {
		if (!the_unit_list().object(id)) continue;
		if (platform::rect::contains(civ3::rect_storage(rect), u32(x), u32(y))) return row;
		platform::rect::offset(civ3::rect_storage(rect), 0x20, 0);
		++row;
	}
	return -1;
}

void city_form_list_refresh(TaggedListBox self) {
	const NameList rows = list_part(self).rows();
	rows.rewind();
	// Each improvement's row's value: 1 where the shown city cannot build it
	// yet (it would be second in the queue), has it queued or builds it, 0
	// where it can; 0 for every row with Shift held.
	for (int32_t k = 0; k < rows.count(); ++k) {
		if (rows.first() && rows.current().unknown_8() == City::improvement) {
			uint32_t value = 0;
			if (!civ3::city_form_shift_held()) {
				const City city(civ3::the_city_form().city().get());
				const auto id = [&] { return rows.first() ? rows.at_cursor().id().get() : 0; };
				if (!cities::can_build_improvement(city, id(), 1u))
					value = 1;
				else
					value = queued_or_built(City(civ3::the_city_form().city().get()), id()) ? 1 : 0;
			}
			Bytes(self.values()).at<uint32_t>(sizeof(uint32_t) * u32(k)).set(value);
		}
		rows.advance();
	}
	list_form(self).as<::civ3::Window>().refresh();
}

void tagged_list_box_set_rect(TaggedListBox self, gaddr<void> rect, uint32_t flag) {
	list_box_clear(self.box());
	civ3::ui::list_part_set_bounds_rect(list_part(self), civ3::UiRect(rect.as<civ3::UiRect>()), static_cast<int32_t>(flag));
}

Sprite city_form_building_icon(CityForm self, int32_t building, bool large) {
	city_form_load_improvement_art(self);
	const civ3::gaddr<Sprite> icons = (large ? self.improvement_icons_large() : self.improvement_icons_small()).get();
	return Sprite(icons.plus(building));
}

void city_form_load_improvement_art(CityForm self) {
	// The picture's surface, where the original's frame has it; the calls go
	// below it.
	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	civ3::engine::surface_construct(surface);
	// The era and the culture group of the shown city's owner, or the screen
	// player's without a city, which the art's columns are of.
	const uint32_t owner = self.city() ? uint32_t{City(self.city()).owner()} : static_cast<uint32_t>(civ3::the_main_screen().screen_player().get());
	self.era() = player(owner).era();
	const biq::Civilization civ = civ3::the_scenario().civilizations()[u32(player(owner).race())];
	self.culture_group() = civ.culture_group();
	bool changed = false;
	if (self.era() != self.art_era() || self.culture_group() != self.art_culture_group()) {
		self.art_era() = self.era();
		changed = true;
		self.art_culture_group() = self.culture_group();
	}
	const auto count = [&] { return civ3::the_scenario().building_count().get(); };
	const auto delete_array = [&](Ptr<Sprite> array) {
		if (const Sprite old = Sprite(array.get())) {
			old.delete_vector(3);
			array = nullptr;
		}
	};
	// Read again where they are missing or the era or culture changed.
	if (self.improvement_icons_small() && self.improvement_icons_large() && !changed) {
		civ3::engine::surface_destruct(surface);
		return;
	}
	delete_array(self.improvement_icons_small());
	delete_array(self.improvement_icons_large());
	// An array of the heap of `n` sprites, new[]'s, its count before it.
	const auto sprites = [&](int32_t n) -> gaddr<Sprite> {
		const gaddr<void> block = crt::operator_new(u32(n) * Sprite::size + SpriteArray::header_size);
		if (!block) return nullptr;
		Bytes(block).at<int32_t>(0).set(n);
		const gaddr<void> first = (Bytes(block) + SpriteArray::header_size).ptr();
		crt::eh_vector_constructor_iterator(first, Sprite::size, n, ::civ3::code_of<&civ3::engine::sprite_construct>(), ::civ3::code_of<&civ3::engine::sprite_destruct>());
		return first.as<Sprite>();
	};
	const auto read = [&](gaddr<const char> name) {
		const gaddr<char> path =
		    paths::scenario_resolve(civ3::the_scenario(), gaddr<const char>(name), true);
		civ3::engine::pcx_read(surface, path, civ3::Palette::none(), 0, 0x100, 1);
	};
	// A building's column in the art: of its era, of its culture group, or the
	// first, by its art's kind; its row its art's.
	const auto column = [&](ImprovementArt art) -> int32_t {
		switch (art.kind()) {
		case 1: return self.era();
		case 2: return self.culture_group();
		default: return 0;
		}
	};

	const auto cut = [&](Sprite sprite, int32_t x, int32_t y, int32_t w, int32_t h) {
		civ3::engine::sprite_copy_surface(sprite, surface, x, y, w, h, 1, 1);
	};
	if (const int32_t n = count()) self.improvement_icons_small().set(sprites(n));
	read(::source_literals::str_art_city_buildings_small.ptr());
	for (int32_t b = 0; b < count(); ++b) {
		const ImprovementArt art = the_improvement_art()[b];
		const int32_t row = art.number(), col = column(art);
		cut(self.improvement_icons_small()[u32(b)], (col + 1) * 0x21, (row + 1) * 0x21, 0x20, 0x20);
	}
	self.improvement_icons_large().set(sprites(count()));
	if (count()) read(::source_literals::str_art_city_buildings_large.ptr());
	for (int32_t b = 0; b < count(); ++b) {
		const ImprovementArt art = the_improvement_art()[b];
		const int32_t row = art.number(), col = column(art);
		cut(self.improvement_icons_large()[u32(b)], col * 0x33 + 0x21, row * 0x29 + 0x21, 0x32, 0x28);
	}
	civ3::engine::surface_destruct(surface);
}

uint32_t city_form_draw_improvement_text(Form form, int32_t id, int32_t, UiRect box, gaddr<const char> text) {
	// The text's box, where the original's frame has it; the call goes below
	// it.
	civ3::storage_t<UiRect> rect_storage{};
	const UiRect rect = civ3::local_view<UiRect>(rect_storage);
	rect.left() = box.left();
	rect.top() = box.top();
	rect.right() = box.right();
	rect.bottom() = (box.bottom() - box.top()) / 2 + box.top();
	city_form_load_improvement_art(civ3::the_city_form());
	// Right of the icon, two pixels down and to the right.
	const int32_t width = building_icons()[u32(id)].width();
	rect.left() = rect.left() + width + 2;
	rect.top() = rect.top() + 2;
	rect.right() = rect.right() + 2;
	rect.bottom() = rect.bottom() + 2;
	if (text)
		civ3::engine::surface_draw_text_left_in_rect(form.surface(), text, rect.as<civ3::Clip>(), Bytes(text).str().size());
	return 1;
}

void city_form_fill_improvements(CityForm self) {
	// The list's box, where the original's frame has it; the calls go below
	// it.
	civ3::storage_t<UiRect> rect_storage{};
	const UiRect rect = civ3::local_view<UiRect>(rect_storage);
	const Array<Field<int32_t>, 4> area = self.improvements_box();
	rect.left() = area[0];
	rect.top() = area[1];
	rect.right() = area[2];
	rect.bottom() = area[3];
	civ3::ui::scroll_bar_defaults_small();
	// Below its heading.
	rect.top() = rect.top() + 0x10;
	const TaggedListBox list = self.improvements_list();
	const auto count = [&] { return civ3::the_scenario().building_count().get(); };
	list.parent() = self;
	list.capacity() = count();
	if (!list.values()) list.values().set(crt::operator_new(u32(count()) * 4).as<uint32_t>());
	list.count() = 0;
	tagged_list_box_set_rect(list, rect.ptr(), 0u);
	const ListBox box = list.box();
	box.row_draw() = ::civ3::code_of<&civ3::ui::city_form_draw_improvement_icons>().as<void(Form, int32_t, int32_t, int32_t, int32_t, int32_t)>();
	box.draw_entire_row() = ::civ3::code_of<&civ3::ui::city_form_draw_improvement_text>();
	const ListBoxBase part = list_part(list);
	part.unknown_4c() = 0x20;
	const DrawingFont a = civ3::ui::font_get(0xa, 0);
	const DrawingFont b = civ3::ui::font_get(0xa, 0);
	const DrawingFont f = civ3::ui::font_get(0xa, 0);
	civ3::ui::list_part_set_fonts(part, f, b, a);
	civ3::ui::list_set_normal_text_style(part, static_cast<int32_t>(0x80000000u), -1, 1, 1);
	civ3::ui::list_set_selected_text_style(part, static_cast<int32_t>(0x80000000u), -1, 1, 1);
	civ3::ui::list_set_alternate_text_style(part, static_cast<int32_t>(0x80000000u), -1, 1, 1);
	const uint32_t chosen = 0x800001d7u;
	box.unknown_40() = 0;
	box.unknown_18() = static_cast<int32_t>(chosen);
	box.row_color() = ~0u;
	box.unknown_20() = 0;
	box.unknown_44() = ::civ3::source_literals::str_mouseoverright.ptr();
	part.unknown_b8() = 0;
	part.text_indent() = 0x20;
	part.gap() = 0;
	box.on_select() = ::civ3::code_of<&civ3::engine::debug_trace>().as<void(int32_t)>();
	// The city's improvements: the plain ones, those of the capitalization's
	// kind, the wonders, the small wonders and the spaceship's parts, each a
	// row of its name, of a value and a tag of 0.
	using Building = biq::Building;
	const civ3::gaddr<Building> buildings = civ3::the_scenario().buildings().get();
	const auto add = [&](int32_t k) {
		if (!cities::has_improvement(City(self.city()), k, true)) return;
		civ3::temp_str().bytes()[0] = 0;
		civ3::bytes_of(civ3::temp_str()).strcpy(civ3::bytes_of(Building(buildings.plus(k)).name()));
		tagged_list_box_add(list, civ3::temp_str().ptr().as<const char>(), k, 0u, 0u);
	};
	const auto plain = [&](const Building r) {
		return !(r.characteristics() & Building::wonder) && !(r.characteristics() & Building::small_wonder) &&
		       r.spaceship_part() == -1;
	};
	for (int32_t k = 0; k < count(); ++k)
		if (plain(Building(buildings.plus(k))) && !(Building(buildings.plus(k)).flags() & Building::capitalization)) add(k);
	for (int32_t k = 0; k < count(); ++k)
		if (plain(Building(buildings.plus(k))) && (Building(buildings.plus(k)).flags() & Building::capitalization)) add(k);
	for (int32_t k = 0; k < count(); ++k)
		if ((Building(buildings.plus(k)).characteristics() & Building::wonder) && Building(buildings.plus(k)).spaceship_part() == -1) add(k);
	for (int32_t k = 0; k < count(); ++k)
		if ((Building(buildings.plus(k)).characteristics() & Building::small_wonder) && Building(buildings.plus(k)).spaceship_part() == -1)
			add(k);
	for (int32_t k = 0; k < count(); ++k)
		if (Building(buildings.plus(k)).spaceship_part() != -1) add(k);
	// Attached to the screen where its part is placed; nothing chosen.
	list_box_attach(box.standalone_part(), self.as<Window>(), part.x().get(), part.y().get(), 0x20u);
	list_box_select_row(box, -1, 1);
	list_form(list).window().flags() |= production_list_flag;
	list_form(list).as<::civ3::Window>().open(0);
}

void city_form_draw_stock(CityForm self, int32_t kind, UiRect box, int32_t cols, int32_t rows, int32_t amount, int32_t mark) {
	const Sprite icon = self.icons()[u32(kind)];
	// The icon of what the stock lacks: an empty food or shield.
	const Sprite empty = kind == 6   ? Sprite(self.icons()[CityForm::empty_food_icon])
	                     : kind == 4 ? Sprite(self.icons()[CityForm::empty_shield_icon])
	                                 : Sprite::none();
	const bool food = kind == 6;
	const Surface surface = self ? Surface(self.form().surface()) : Surface::none();
	// The grid's steps: the icon's size, or squeezed to fit the box, and the
	// columns centred where they fit.
	int32_t dx = icon.trimmed_width(), dy = icon.trimmed_height();
	int32_t indent = 0;
	const int32_t width = box.right() - box.left();
	if (width >= dx * cols)
		indent = (box.right() - dx * cols - box.left()) / 2;
	else if (cols > 1)
		dx = (box.right() - box.left() - dx) / (cols - 1);
	if (rows > 1) dy = (box.bottom() - box.top() - dy) / (rows - 1);
	const auto at_x = [&](int32_t x) { return box.left() - icon.origin_x() + x + indent; };
	const auto at_y = [&](int32_t y) { return box.top() - icon.origin_y() + y; };
	const auto draw = [&](Sprite sprite, int32_t x, int32_t y) {
		civ3::engine::sprite_draw(sprite, surface, u32(x), u32(y), civ3::Palette(0));
	};
	if (mark == -1) {
		// Row by row: the amount's icons, then the empty ones; a starving
		// city's food beyond what it keeps (its surplus is negative) lost.
		for (int32_t r = 0, first = 0, y = 0; r < rows; ++r, y += dy, first += cols) {
			for (int32_t k = 0, n = first, x = 0; k < cols; ++k, ++n, x += dx) {
				const int32_t px = at_x(x), py = at_y(y);
				if (n < amount) {
					if (food && n >= City(self.city()).yields()[City::food_surplus] + amount)
						civ3::engine::sprite_draw(self.icons()[CityForm::lost_food_icon], self.form().surface(), u32(px), u32(py), civ3::Palette(0));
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

void city_form_draw_header(CityForm self, int32_t x, int32_t y) {
	// The treasury's and the population's digits, where the original's frame
	// has them; the calls go below it.

	civ3::storage_t<char[12]> population_digits_storage{};
	civ3::storage_t<char[12]> gold_digits_storage{};
	const Text<12> gold_digits = civ3::local_view<char[12]>(gold_digits_storage), population_digits = civ3::local_view<char[12]>(population_digits_storage);
	const gaddr<char> temp = civ3::temp_str().ptr();
	const Surface surface = self.form().surface();
	const auto city = [&] { return City(self.city()); };
	const auto owner = [&] { return player(city().owner()); };
	const int32_t cost_factor = civ3::players::food_cost_factor(owner(), false);
	// The right column's and the far right's places.
	const int32_t left = x + 0x1a9, right = x + 0x20c;
	const auto font = [&](uint32_t size) {
		civ3::engine::surface_set_font(surface, civ3::ui::font_get(size, 0), civ3::DrawingFont(0), civ3::DrawingFont(0), civ3::DrawingFont(0));
	};
	const auto style = [&](uint32_t color) { civ3::engine::surface_set_style0(surface, color, ~0u, 2, 2); };
	const auto len = [&](gaddr<char> text) { return u32(Bytes(text).str().size()); };
	const auto append = [&](gaddr<const char> text) { Bytes(temp).strcat(Bytes(text)); };
	const auto centred = [&](gaddr<char> text, int32_t at) {
		civ3::engine::surface_draw_text_centered(surface, text, 0, u32(at), static_cast<uint32_t>(civ3::the_scenario().screen_width().get()), static_cast<int32_t>(len(text)));
	};
	const auto text = [&](int32_t at_x, int32_t at_y) {
		civ3::engine::surface_draw_text(surface, temp, u32(at_x), u32(at_y), static_cast<int32_t>(len(temp)));
	};
	// The city's name, across the screen.
	font(0x18);
	style(0x80000000);
	if (const gaddr<char> name = city().name().ptr()) centred(name, y);
	// Its founding.
	font(0xc);
	style(0x80002108u);
	civ3::temp_str().bytes()[0] = 0;
	append(self.city_name_texts()[0].get());
	append(::civ3::source_literals::str_space.ptr());
	civ3::game::date_format(temp, city().founded());
	centred(temp, y + 0x1b);
	// Its owner's treasury.
	civ3::temp_str().bytes()[0] = 0;
	style(0x80000000);
	crt::write_decimal(gold_digits.ptr().as<char>(), owner().gold_key() + owner().gold_rest());
	append(gold_digits.ptr());
	append(::civ3::source_literals::str_space.ptr());
	append(self.city_name_texts()[2].get());
	crt::upper_case(temp);
	text(left, y + 0x2b);
	// Its population: of each of its sizes a city's ten thousand times the
	// size, and its food's share of the next, with commas between the
	// thousands.
	civ3::temp_str().bytes()[0] = 0;
	append(self.city_name_texts()[1].get());
	append(::civ3::source_literals::str_space.ptr());
	append(::civ3::source_literals::str_space.ptr());
	const int32_t size = city().population().size();
	const int32_t food = city().food() * 10000;
	if (cost_factor == 0 || (cost_factor == -1 && food == INT32_MIN)) divide_error("city_form_draw_header");
	const uint32_t people = u32(size * (size + 1) / 2 * 10000) + u32(food / cost_factor);
	civ3::crt::format(population_digits.ptr(), ::source_literals::str_unsigned.ptr(), static_cast<unsigned long>(people));
	std::string digits(civ3::bytes_of(population_digits).str());
	for (size_t k = digits.size(), n = 0; k > 0; --k, ++n)
		if (n == 3) {
			digits.insert(k, 1, ',');
			n = 0;
		}
	Bytes(temp).strcat(digits.c_str());
	crt::upper_case(temp);
	text(left, y + 0x3c);
	// Its owner's government and the date.
	civ3::temp_str().bytes()[0] = 0;
	const biq::Government government = civ3::the_scenario().governments()[u32(owner().government())];
	append(government.name().ptr());
	crt::upper_case(temp);
	text(right, y + 0x2b);
	civ3::temp_str().bytes()[0] = 0;
	civ3::game::date_append_text();
	crt::upper_case(temp);
	text(right, y + 0x3c);
}

void luxury_entry_set(LuxuryEntry self, int32_t good) {
	self.good() = good;
	self.icon() = civ3::the_scenario().resources()[u32(good)].icon();
}

void luxury_list_sort(LuxuryList self) {
	bool swapped = true;
	for (int32_t pass = 0; self.first().get() && pass < self.size() && swapped; ++pass) {
		swapped = false;
		for (int32_t k = 0; k < self.size() - 1; ++k) {
			const LuxuryEntry a = self.first()[u32(k)], b = self.first()[u32(k + 1)];
			if (a.icon() <= b.icon()) continue;
			swapped = true;
			const int32_t good = a.good(), icon = a.icon();
			a.good() = b.good().get();
			a.icon() = b.icon().get();
			b.good() = good;
			b.icon() = icon;
		}
	}
	}

void city_form_draw_luxuries(CityForm self) {
	// The digits of a spare count, where the original's frame has them; the
	// calls go below it.
	civ3::storage_t<char[12]> digits_storage{};
	const Text<12> digits = civ3::local_view<char[12]>(digits_storage);
	const gaddr<char> temp = civ3::temp_str().ptr();
	const Surface surface = self.form().surface();
	const int32_t left = (civ3::the_scenario().screen_width() - self.background().width()) / 2;
	const int32_t top = (civ3::the_scenario().screen_height() - self.background().height()) / 2;
	// The luxuries' column: their icons and counts from its left, their faces
	// from the middle to its right; a row each, of a ninth of its height.
	const int32_t column = left + 0x9e, faces_left = left + 0xce, right = left + 0x118;
	civ3::engine::surface_set_font(surface, civ3::ui::font_get(0xc, 0), civ3::DrawingFont(0), civ3::DrawingFont(0), civ3::DrawingFont(0));
	civ3::engine::surface_set_style0(surface, 0x80000000u, ~0u, 2, 2);
	if (const gaddr<char> heading = self.section_labels()[CityForm::luxuries_label])
		civ3::engine::surface_draw_text(surface, heading, u32(left + 0xa2), u32(top + 0x202), Bytes(heading).str().size());
	const int32_t row_height = (0xbe) / 8;
	int32_t y = top + 0x20c + 3;
	const bool marketplace =
	    civ3::cities::count_improvements_with_flag(civ3::City(self.city()), 0x400) > 0;
	// The luxuries of the scenario, by their icons.
	const LuxuryList list = the_luxury_list();
	const auto goods = [&] { return civ3::the_scenario().resource_count().get(); };
	const auto good = [&](int32_t g) { return civ3::the_scenario().resources()[u32(g)]; };
	const auto luxury = [&](int32_t g) { return yes(static_cast<uint32_t>(civ3::biq::resource::is_luxury(good(g)))); };
	civ3::ui::luxury_list_reset(list.as<civ3::biq::IntVector>(), u32(goods() + 1));
	for (int32_t g = 0, n = 0; g < goods(); ++g) {
		if (!luxury(g)) continue;
		const int32_t k = n++;
		if (static_cast<int32_t>(civ3::int_vector::lava_size(list.as<civ3::biq::IntVector>())) <= k)
			civ3::game::vector_out_of_range(list.ptr());
		luxury_entry_set(list.first()[u32(k)], g);
	}
	luxury_list_sort(list);
	const auto& face_counts = ::civ3::source_literals::marketplace_luxury_faces;
	using FaceCounts = std::remove_reference_t<decltype(face_counts.get())>;
	const auto faces = deref(face_counts.ptr().as<FaceCounts>());
	uint32_t luxuries = 0;
	const City city(self.city());
	for (int32_t g = 0; g < goods(); ++g) {
		luxury(g);
		if (!cities::has_resource(city, g) || !luxury(g) || luxuries == faces.count - 1) continue;
		++luxuries;
		// Its place among the sorted ones, its icon's.
		int32_t index = -1;
		for (int32_t k = 0; list.first().get() && k < list.size(); ++k) {
			if ((civ3::ui::luxury_list_at(list.as<civ3::biq::IntVector>(), u32(k))).good() == g) {
				index = k;
				break;
			}
		}
		civ3::engine::sprite_draw(self.luxury_icons()[u32(index)], surface, u32(column + 0xc), u32(y), civ3::Palette(0));
		// "(n)": the owner's spare copies, plus one.
		civ3::temp_str().bytes()[0] = 0;
		const uint8_t spare = player(city.owner()).spare_resources()[u32(g)];
		Bytes(temp).strcpy(Bytes(::civ3::source_literals::str_open_paren.ptr()));
		crt::write_decimal(digits.ptr().as<char>(), spare + 1);
		Bytes(temp).strcat(civ3::bytes_of(digits));
		Bytes(temp).strcat(Bytes(::civ3::source_literals::str_close_paren.ptr()));
		civ3::engine::surface_draw_text(surface, temp, u32(column), u32(y + 8), Bytes(temp).str().size());
		const Sprite face = self.icons()[CityForm::luxury_icon];
		if (marketplace) {
			// The marketplace's faces of this luxury, the table's step.
			const int32_t n = faces[luxuries].get() - faces[luxuries - 1].get();
			const int32_t room = (right - column) / 2, w = face.width() / 2;
			int32_t step = w;
			if (n > 1 && w * n > room) {
				step = (room - w) / (n - 1);
				step = w < 1 || step < 1 ? 1 : step > w ? w : step;
			}
			for (int32_t k = n, x = faces_left; k > 0; --k, x += step)
				civ3::engine::sprite_draw(face, surface, u32(x), u32(y), civ3::Palette(0));
		} else {
			civ3::engine::sprite_draw(face, surface, u32(faces_left), u32(y), civ3::Palette(0));
		}
		y += row_height;
	}
}

void city_form_draw_unit_art(CityForm self, uint32_t, uint32_t, Surface surface_addr, int32_t type) {
	// The colours of the owner's palette, where the original's frame has
	// them; the calls go below it.
	civ3::storage_t<uint8_t[0x300]> colours_storage{};
	const Array<Field<uint8_t>, 0x300> colours = civ3::local_view<uint8_t[0x300]>(colours_storage);
	const Animation animation = self.unit_animation();
	if (!animation.holds_art()) return;
	civ3::engine::animation_decode_frame(animation, 3, 0);
	// The city screen draws only when the art's version is nonzero.
	if (!UnitTypeArt(animation.info().get().as<UnitTypeArt>()).version()) return;
	const Surface surface = surface_addr;
	// The surface's rectangle (its jgl surface's), read without a test for
	// none as the original reads it.
	const auto bounds = [&] {
		const engine::WindowSurface jgl = surface.jgl_surface()->as<engine::WindowSurface>();
		return jgl ? jgl.bounds() : UiRect::none();
	};
	const gaddr<uint8_t> shades = civ3::the_scenario().explosion_palette().get();
	// The six planes of planes.pcx (types 41 to 46) as their sprites, with
	// their shadows, in the owner's colours, but in a game of the setup's
	// kind 2.
	if (!yes(static_cast<uint32_t>(civ3::game::has_setup_kind(the_game(), 2))) && type > 0x28 && type < 0x2f) {
		const Sprite shadow = small_plane_sprites()[u32(type - 0x29)];
		const Sprite plane = plane_sprites()[u32(type - 0x29)];
		const UiRect a = bounds(), b = bounds();
		const int32_t x = (b.right() - b.left()) / 2 - plane.origin_x() - plane.trimmed_width() / 2 + a.left();
		const UiRect d = bounds(), e = bounds();
		const int32_t y = (e.bottom() - e.top()) / 2 - plane.origin_y() - plane.trimmed_height() / 2 + d.top() - 5;
		const City city(self.city());
		recolour_icon(player_palette(player(city.owner()).colour()), plane, colours.ptr());
		civ3::engine::sprite_draw_filtered(shadow, surface, u32(x), u32(y), shades, civ3::Palette(0));
		civ3::engine::sprite_draw(plane, surface, u32(x), u32(y), civ3::Palette(0));
		return;
	}
	// The animation's frame in the owner's colours, centred, three pixels
	// down.
	const Palette palette =
	    civ3::engine::animation_player_palette(animation, static_cast<int32_t>(City(self.city()).owner()));
	const Sprite sprite = civ3::engine::flc_player_sprite(animation.player());
	const UiRect a = bounds();
	const int32_t x = (a.right() - sprite.width() - a.left()) / 2;
	const UiRect b = bounds();
	const int32_t y = (b.bottom() - b.top() - sprite.height()) / 2 + 3;
	civ3::engine::sprite_draw_blended(sprite, surface, surface, u32(x), u32(y), shades, palette);
}

void city_form_draw_production_art(CityForm self, int32_t type, int32_t id, Form form) {
	// Three surfaces of the original's frame, made and destroyed unused.
	civ3::storage_t<embed<Surface>[3]> surfaces_storage{};
	const Array<Surface, 3> surfaces = civ3::local_view<embed<Surface>[3]>(surfaces_storage);
	crt::eh_vector_constructor_iterator(surfaces.ptr(), Surface::size, 3, code_of<&engine::surface_construct>(), code_of<&engine::surface_destruct>());
	if (type == City::improvement) {
		// The improvement's large icon, centred on the form, 0x13 pixels up.
		city_form_load_improvement_art(civ3::the_city_form());
		const Sprite icon = civ3::the_city_form().improvement_icons_large()[u32(id)];
		const Surface surface = form.surface();
		const engine::WindowSurface jgl = surface.jgl_surface()->as<engine::WindowSurface>();
		icon.origin_x() = ((jgl ? static_cast<int32_t>(jgl.width()) : 0) - icon.trimmed_width()) / 2;
		const engine::WindowSurface jgl2 = surface.jgl_surface()->as<engine::WindowSurface>();
		icon.origin_y() =
		    ((jgl2 ? static_cast<int32_t>(jgl2.height()) : 0) - icon.trimmed_height()) / 2 - 0x13;
		civ3::engine::sprite_draw(icon, form ? surface : Surface::none(), 0, 0, civ3::Palette(0));
	} else if (type == City::unit) {
		city_form_draw_unit_art(self, 0u, 4u, form ? Surface(form.surface()) : Surface::none(), id);
	}
	crt::eh_vector_destructor_iterator(surfaces.ptr(), Surface::size, 3, code_of<&engine::surface_destruct>());
}

} // namespace civ3::ui

// The production list's choice (its on_select, cdecl), of the global screen.
uint32_t civ3::ui::city_form_production_choose(int32_t id) {
	city_form_choose_order(the_city_form(), id);
	return 0u;
}
// The luxuries' list's static constructor, entry 0x00680010 of the C
// runtime's table of initialisers, and the destructor it gives atexit.
uint32_t civ3::ui::luxury_list_static_initialize() {
	civ3::ui::luxury_list_construct(civ3::the_luxury_list().as<civ3::biq::IntVector>());
	return platform::lifetime::on_exit(&civ3::ui::luxury_list_static_destroy);
}
uint32_t civ3::ui::luxury_list_static_destroy() {
	return civ3::ui::luxury_list_destruct(civ3::the_luxury_list().as<civ3::biq::IntVector>());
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
void reset_all(IntVector v) {
	for (civ3::gaddr<civ3::LuxuryEntry> at = v.first().get().as<civ3::LuxuryEntry>(); at != v.last().get().as<civ3::LuxuryEntry>(); at = at.plus(1)) {
		const civ3::LuxuryEntry e(at);
		e.good() = reset_good;
		e.icon() = reset_icon;
	}
}

// The vector made `n` long by the original's resize: the reset entry at
// `value` (a local of the caller's frame, its calls `depth` below c.esp)
// added at the end, or the entries past `n` erased.
void resize(IntVector v, uint32_t n, civ3::LuxuryEntry entry) {
	entry.good() = reset_good;
	entry.icon() = reset_icon;
	const uint32_t size = civ3::int_vector::pairs_count(v);
	if (size < n) {
		civ3::int_vector::pairs_insert(v, v.last().get(), n - size, entry.ptr());
	} else if (v.first().get() && n < size) {
		civ3::int_vector::pairs_erase(v, v.first().get().plus(static_cast<int32_t>(2 * n)), v.last().get());
	}
}

} // namespace

// The allocator's byte, an empty class's, which the original copies from
// its frame where nothing set it ([esp+3] at 0x0041c868), is the empty
// allocator's 0 (#350, dead-copies.toml).
civ3::biq::IntVector civ3::ui::luxury_list_construct(IntVector v) {
	civ3::storage_t<LuxuryEntry> initial_storage{};
	const LuxuryEntry initial = civ3::local_view<LuxuryEntry>(initial_storage);
	v.allocator() = 0;

	v.first() = nullptr;
	v.last() = nullptr;
	v.end() = nullptr;
	resize(v, 100, initial);
	reset_all(v);
	return v;
}
// Its entries' destruction (none to do), its storage freed and the vector
// emptied.
uint32_t civ3::ui::luxury_list_destruct(const civ3::biq::IntVector v) {
	v.last().set(v.first().get());
	civ3::crt::operator_delete(civ3::gaddr<void>(v.first().get()));
	v.first() = nullptr;
	v.last() = nullptr;
	v.end() = nullptr;
	return 0;
}
// The vector emptied, then made `n` reset entries long. Its one caller
// reads nothing of eax.
uint32_t civ3::ui::luxury_list_reset(IntVector v, uint32_t count) {
	civ3::storage_t<LuxuryEntry> initial_storage{};
	const LuxuryEntry initial = civ3::local_view<LuxuryEntry>(initial_storage);
	v.last().set(v.first().get());
	resize(v, count, initial);
	reset_all(v);
	return 0u;
}
// The checked subscript: the place of entry `i`, after the vectors' range
// error (which the original's copy of it, 0x00425ee0, throws alike) for one
// past the end.
civ3::LuxuryEntry civ3::ui::luxury_list_at(const civ3::biq::IntVector v, const uint32_t i) {
	if (!v.first().get() || civ3::int_vector::pairs_count(v) <= i) civ3::game::vector_out_of_range(v.ptr());
	return civ3::LuxuryEntry(v.first().get().as<civ3::LuxuryEntry>().plus(static_cast<int32_t>(i)));
}
