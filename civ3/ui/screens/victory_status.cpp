// The victory status screen's set-up, show, slots and destructors
// (civ3/include/civ3/ui/victory_status.h).

#include "civ3/ui/ui_styles.h"
#include "civ3/engine/state.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/window.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/text.h"
#include "civ3/guest/override.h"
#include "civ3/ui/picker.h"

namespace {
namespace source_literals {

CIV3_STRING(str_histograph_top5, "art\\histograph-top5_final.pcx");
CIV3_STRING(str_histograph_win5, "art\\histograph-win5_final.pcx");

} // namespace source_literals
} // namespace

#include "platform/timer.h"
#include "platform/window.h"
#include "civ3/ui/victory_status.h"

#include "civ3/crt/runtime.h"
#include "civ3/game/audio.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/game.h"
#include "civ3/game/labels.h"
#include "civ3/game/victory.h"
#include "civ3/game/paths.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/game/unit.h"
#include "civ3/ui/art_assets.h"
#include "civ3/ui/context_menu.h"
#include "civ3/ui/front_end.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/name_list.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/ui/screen_lifetimes.h"
#include "civ3/ui/state.h"
#include "civ3/ui/victory_status_text.h"
#include "civ3/game/state.h"

namespace civ3::ui {

namespace {

using namespace victory_text;

// The sounds of its keys and pickers (play_sound_effect's).
constexpr uint32_t sound_close = 0x15, sound_button = 1, sound_picker_open = 0x27, sound_choice = 0xf;
// The keys: Return and Escape close it, as do the function keys F1 to F11
// but F8, its own, which the screen it gives way to then takes (the show
// posts it again).
constexpr int32_t key_return = 0xd, key_escape = 0x1b, key_f1 = 0x70, key_f8 = 0x77, key_f11 = 0x7a;

bool function_key(int32_t key) { return key >= key_f1 && key <= key_f11 && key != key_f8; }

void close(VictoryStatus* self) { static_cast<::civ3::Window*>(self)->close(); }
void reset(VictoryStatus* self) { self->reset_status(); }
void refresh(VictoryStatus* self) { static_cast<::civ3::Window*>(self)->refresh(); }

// The range of the graph converted to the axis it now has, through the
// history's turns from the first: each end the last turn's whose other
// field (its year for turns, its turn for years) is not past it, the second
// end's walk going on from the first's turn.
void convert_range(VictoryStatus* self, HistoryTurn* first) {
	HistoryTurn* t = first;
	const auto walk = [&](int32_t end, bool to_turns) {
		for (HistoryTurn* next = t->next; next; next = t->next) {
			if ((to_turns ? next->year : next->turn) > end) break;
			t = next;
		}
		return to_turns ? t->turn : t->year;
	};
	if (self->axis == VictoryStatus::turns) {
		self->range_from = walk(self->range_from, true);
		self->range_to = walk(self->range_to, true);
	} else if (self->axis == VictoryStatus::years) {
		self->range_from = walk(self->range_from, false);
		self->range_to = walk(self->range_to, false);
	}
}

// The surface's jgl surface's height and width (its slots 0xdc and 0xd8),
// each 0 where it has none, as the set-up asks them.
struct Size {
	uint32_t width = 0, height = 0;
};
Size jgl_size(Surface* s) {
	Size z;
	if (!s->jgl_surface) return z;
	z.height = static_cast<::civ3::JglSurface*>(s->jgl_surface)->get_height();
	if (s->jgl_surface) z.width = static_cast<::civ3::JglSurface*>(s->jgl_surface)->get_width();
	return z;
}

// The text's width in the screen's surface's font.
int32_t width_of(VictoryStatus* self, uint32_t label) {
	return static_cast<int32_t>(engine::surface_text_width(self, civ3::labels::get(label)));
}

} // namespace

} // namespace civ3::ui

// The screen made ready to show anew (0x00542e70): its first picker's list
// prepared and its field refreshed, its art released, the scroll at the
// top, the scroll bar reset where more players are listed than the
// ranking's rows, the form reset and its game-over mark cleared.
void civ3::VictoryStatus::reset_status() {
	VictoryStatus* self = this;
	Picker* picker = &self->pickers[0];
	ListBox* list = picker->drop()->box();
	ui::list_part_prepare(list->base());
	picker->refresh_field();
	engine::sprite_release(&self->histograph_art);
	engine::sprite_release(&self->status_art);
	self->scroll = 0;
	int32_t listed = 0;
	for (uint32_t k = 1; k < Player::count; ++k) {
		if (!(the_history().players & (1u << k))) continue;
		const bool all = !net::is_multiplayer() && the_game().has_debug_bit(4u);
		const uint32_t sp = static_cast<uint32_t>(the_main_screen().screen_player);
		const uint32_t contact = player(sp)->contact[k];
		if (all || self->game_over || k == sp || (contact & Player::has_contact)) ++listed;
	}
	if (listed > VictoryStatus::ranking_rows) self->scroll_bar.reset_bar();
	engine::form_reset(self);
	self->game_over = 0;
}

void civ3::VictoryStatus::destruct() {
	VictoryStatus* self = this;
	crt::eh_vector_destructor_iterator(&self->pickers[0], uint32_t{sizeof(VictoryStatusPicker)}, 2, &ui::picker_destruct_thunk);
	ui::button_destruct(&self->close_button);
	ui::destruct_scroll_bar(&self->scroll_bar);
	ui::destruct_sprite(&self->histograph_art);
	ui::destruct_sprite(&self->status_art);
	engine::form_destruct(self);
}

void civ3::VictoryStatus::delete_instance(uint32_t a0) {
	VictoryStatus* self = this;
	uint8_t flags = static_cast<uint8_t>(a0);
	destruct();
	if (flags & 1) crt::operator_delete(self);
}

void civ3::VictoryStatus::delete_owned(uint32_t a0) {
	Surface* part = static_cast<civ3::Surface*>(this);
	static_cast<VictoryStatus*>(Form::from_surface(part))->VictoryStatus::delete_instance(a0);
}

void civ3::VictoryStatus::command(int32_t id) {
	VictoryStatus* self = this;
	if (id != VictoryStatus::close_id) return;
	game::play_sound_effect(ui::sound_button);
	ui::close(self);
	ui::reset(self);
}

uint32_t civ3::VictoryStatus::raw_key(int32_t key) {
	VictoryStatus* self = this;
	if (ui::function_key(key)) {
		ui::close(self);
		ui::reset(self);
		self->key_after = static_cast<uint32_t>(key);
	}
	return 1;
}

uint32_t civ3::VictoryStatus::on_key(int32_t character, int32_t key) {
	VictoryStatus* self = this;
	if (key == ui::key_return || key == ui::key_escape) {
		game::play_sound_effect(ui::sound_close);
		ui::close(self);
		ui::reset(self);
		return 1;
	}
	if (ui::function_key(key)) {
		ui::close(self);
		ui::reset(self);
		self->key_after = static_cast<uint32_t>(key);
		return 1;
	}
	switch (character) {
	case 'M':
	case 'm':
		// The axis turns, where the scenario counts its time in years (its
		// time unit 0; otherwise the drawing alone).
		if (civ3::the_scenario().game_setup.base_time_unit == 0) {
			self->axis = (self->axis + 1) % 2;
			ui::convert_range(self, the_history().first);
		}
		ui::refresh(self);
		return 1;
	case 'S':
	case 's': {
		const int32_t pages = (the_game().flags & ui::point_games) ? 5 : 4;
		self->page = (self->page + 1) % pages;
		static_cast<civ3::Picker*>(&self->pickers[0])->select(self->page);
		ui::refresh(self);
		return 1;
	}
	case 't':
		self->turn_scores = !self->turn_scores;
		ui::refresh(self);
		return 1;
	default:
		return 0;
	}
}

void civ3::VictoryStatus::scroll_dragged(int32_t, int32_t position) {
	VictoryStatus* self = this;
	self->scroll = position;
	ui::refresh(self);
}

void civ3::VictoryStatus::wheel(int32_t delta, int32_t, int32_t) {
	VictoryStatus* self = this;
	ScrollBar* bar = &self->scroll_bar;
	if (!engine::window_shown(static_cast<Window*>(bar))) return;
	if (delta > 0) {
		if (self->scroll <= 0) return;
		self->scroll -= 1;
	} else {
		if (delta == 0 || self->scroll >= bar->maximum) return;
		self->scroll += 1;
	}
	bar->set_position(self->scroll);
	ui::refresh(self);
}

void civ3::VictoryStatusPicker::open_picker() {
	VictoryStatusPicker* self = this;
	// The pages' picker closes the axis's, which nothing makes.
	if (self->which == 0) static_cast<civ3::Picker*>(&(static_cast<VictoryStatus*>(self->screen)->pickers[1]))->close();
	game::play_sound_effect(ui::sound_picker_open);
	static_cast<civ3::Picker*>(self)->open_list();
}

void civ3::VictoryStatusPicker::choice_changed() {
	VictoryStatusPicker* self = this;
	VictoryStatus* screen(self->screen);
	HistoryTurn* first = the_history().first;
	if (self->which == 0) {
		screen->page = self->chosen;
	} else if (self->which == 1) {
		screen->axis = self->chosen;
		ui::convert_range(screen, first);
	}
	game::play_sound_effect(ui::sound_choice);
	static_cast<civ3::Picker*>(self)->reset();
	ui::refresh(static_cast<VictoryStatus*>(self->screen));
}

void civ3::VictoryStatus::set_up(bool small) {
	VictoryStatus* self = this;
	// The surface the backgrounds are read into and its rectangle, in the
	// original's frame (their addresses go to the callees); the calls below.

	Surface surface_storage{};
	Surface* surface = &surface_storage;
	UiRect rect_storage{};
	UiRect* rect = &rect_storage;
	engine::surface_construct(surface);
	self->turn_scores = 0;
	const int32_t sw = civ3::the_scenario().screen_width, sh = civ3::the_scenario().screen_height;
	rect->left = 0;
	rect->top = 0;
	rect->right = sw;
	rect->bottom = sh;
	if (engine::window_set_rect(self, rect, nullptr, 0u, nullptr, nullptr, nullptr) != 0) {
		engine::surface_destruct(surface);
		return;
	}
	const auto load = [&](const char* name, Sprite* into) {
		engine::surface_init(surface, static_cast<uint32_t>(the_scenario().screen_width), static_cast<uint32_t>(the_scenario().screen_height), 0, 1, 0, 0);
		char* const path = the_scenario().resolve(name, true);
		engine::pcx_read(surface, path, nullptr, 0, 0x100, 1);
		const ui::Size z = ui::jgl_size(surface);
		engine::sprite_copy_surface(into, surface, 0, 0, z.width, z.height, 1, 1);
		engine::surface_release(surface);
	};
	load(::source_literals::str_histograph_top5.ptr(), &self->histograph_art);
	load(::source_literals::str_histograph_win5.ptr(), &self->status_art);
	const int32_t left = (civ3::the_scenario().screen_width - self->histograph_art.width) / 2;
	const int32_t top = (civ3::the_scenario().screen_height - self->histograph_art.height) / 2;
	const auto font = [&](uint32_t size, uint32_t style) { return civ3::ui::font_get(static_cast<int32_t>(size), static_cast<int32_t>(style)); };
	self->label_font = font(0xe, 1);
	self->heading_font = font(0xe, 5);
	self->title_font = font(0x18, 0);
	self->text_font = font(0xc, 0);
	self->graph_font = font(small ? 8 : 10, 0);
	self->axis = VictoryStatus::turns;
	self->page = VictoryStatus::status;
	Surface* surface_to_draw = self;
	DrawingFont* default_font(0);
	engine::surface_set_font(surface_to_draw, self->text_font, default_font, default_font, default_font);
	const int32_t picker_x = ui::width_of(self, ui::label::show) + left + 0xa0;

	// The pages' picker: its drop list emptied, then its choices.
	Picker* picker = &self->pickers[0];
	ListBox* drop_list = static_cast<ListBox*>(picker->drop());
	ListBoxBase* part = drop_list->base();
	part->rows.clear_names();
	part->selected = 0;
	drop_list->top = 0;
	drop_list->lines = 0;
	const auto add = [&](uint32_t text, int32_t id) {
		picker->add(civ3::labels::get(text), id);
	};
	add(ui::label::victory_status, VictoryStatus::status);
	if (the_game().flags & ui::point_games) add(ui::label::victory_points, VictoryStatus::victory_points);
	else add(ui::label::score, VictoryStatus::score);
	add(ui::label::power, VictoryStatus::power);
	add(ui::label::culture, VictoryStatus::culture);
	// Its width: the widest of its last three choices, 100 at least, as the
	// original's nested max measures them (each again where it is taken).
	const auto power = [&] {
		return ui::width_of(self, ui::label::power) < 100 ? 100 : ui::width_of(self, ui::label::power);
	};
	const auto score_or_culture = [&] {
		const int32_t score = ui::width_of(self, ui::label::score), culture = ui::width_of(self, ui::label::culture);
		return ui::width_of(self, score > culture ? ui::label::score : ui::label::culture);
	};
	const int32_t power_width = power();
	const int32_t other_width = score_or_culture();
	const int32_t most = power_width > other_width ? power() : score_or_culture();
	self->pickers[0].which = 0;
	self->pickers[0].screen = self;
	picker->create(picker_x, top + 0x29c, most + 0x19, self->histograph_art.height - 0x29f, self, 0);
	civ3::ui::list_part_set_fonts(drop_list->base(), static_cast<civ3::DrawingFont*>(self->graph_font), nullptr, nullptr);
	engine::surface_set_font(&picker->field, self->graph_font, default_font, default_font, default_font);
	picker->select(self->page);
	// The drop list's cursor on the row of the page, as the original inlines
	// its seek, and that row's id the page.
	const int32_t page = self->page;
	NameList* rows = &drop_list->base()->rows;
	if (rows->first) {
		rows->cursor = rows->first;
		rows->index = 0;
		for (int32_t k = 0; k < rows->count; ++k) {
			if (rows->at_cursor()->id == page) break;
			rows->index += 1;
			rows->cursor = rows->at_cursor()->next;
		}
	}
	if (rows->first && rows->cursor) rows->at_cursor()->id = self->page;
	picker->reset();

	// The close button, over the exit box's picture.
	const int32_t bx = left + 0x3b8, by = top + 0x2ce;
	engine::sprite_draw(&art_assets::exit_box_sprite(), surface_to_draw, static_cast<uint32_t>(bx), static_cast<uint32_t>(by), nullptr);
	Button* close_button = &self->close_button;
	close_button->create_button(static_cast<const char*>(nullptr), VictoryStatus::close_id, bx, by, 0x48, 0x30, self, 0u);
	for (uint32_t k = 0; k < 3; ++k) close_button->images[k] = &advisor_close_sprites()[k];
	civ3::temp_str()[0] = 0;
	civ3::temp_append(civ3::labels::get(ui::label::exit));
	close_button->set_tooltip(static_cast<const char*>(civ3::temp_str().ptr()));
	static_cast<::civ3::Window*>(close_button)->close();

	// The scroll bar, where the ranking lists more than its rows.
	self->scroll = 0;
	int32_t listed = 0;
	for (int32_t p = 1; p < int32_t{Player::count}; ++p)
		if (the_history().players & civ3::bit(p) && ui::shown(self, p)) ++listed;
	if (listed > VictoryStatus::ranking_rows) {
		ScrollBar* bar = &self->scroll_bar;
		bar->create(left + 0x3b0, top + 0x74, 0x14, 0xec, self, 0, 0);
		bar->set_range(0, listed - VictoryStatus::ranking_rows);
		bar->set_position(self->scroll);
		static_cast<::civ3::Window*>(bar)->open(0);
		victory_status_scrolls() = 1;
		static_cast<::civ3::Window*>(bar)->close();
	} else {
		victory_status_scrolls() = 0;
	}
	engine::surface_destruct(surface);
}

void civ3::VictoryStatus::show() {
	VictoryStatus* self = this;
	if (civ3::net::is_multiplayer() && engine::window_shown(&the_right_click_menu()))
		window_dismiss(&the_right_click_menu());
	self->key_after = 0;
	self->game_over = the_game().end_kind != Game::end_none;
	self->set_up(false);
	the_history().rank_cities();
	game::play_sound_effect(ui::sound_close);
	History* h = &the_history();
	if (self->axis == VictoryStatus::turns) {
		self->range_from = h->first->turn;
		self->range_to = h->last->turn;
	} else {
		self->range_from = h->first->year;
		self->range_to = h->last->year;
	}
	ui::window_open(self, 0u);
	static_cast<::civ3::Window*>(&self->close_button)->open(0);
	ui::close_popups(false);
	static_cast<::civ3::Window*>(self)->run(0, 0, 0);
	if (const uint32_t key = self->key_after) {
		platform::window::post_key_down(static_cast<platform::input::Key>(key));
		self->key_after = 0;
	}
}

namespace civ3::players {

int32_t count_kings(Player* p) {
	int32_t kings = 0;
	IdList* units = &the_unit_list();
	for (int32_t k = 0; k <= units->last; ++k) {
		Unit* u(static_cast<Unit*>(units->object(k)));
		if (u && u->owner == p->id && u->has_ability(int32_t{biq::UnitType::king})) ++kings;
	}
	return kings;
}

} // namespace civ3::players

