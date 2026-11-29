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

void close(VictoryStatus self) { self.as<::civ3::Window>().close(); }
void reset(VictoryStatus self) { victory_status_reset(self); }
void refresh(VictoryStatus self) { self.as<::civ3::Window>().refresh(); }

// The range of the graph converted to the axis it now has, through the
// history's turns from the first: each end the last turn's whose other
// field (its year for turns, its turn for years) is not past it, the second
// end's walk going on from the first's turn.
void convert_range(VictoryStatus self, HistoryTurn first) {
	HistoryTurn t = first;
	const auto walk = [&](int32_t end, bool to_turns) {
		for (HistoryTurn next = *t.next(); next; next = *t.next()) {
			if ((to_turns ? next.year() : next.turn()) > end) break;
			t = next;
		}
		return to_turns ? t.turn().get() : t.year().get();
	};
	if (self.axis() == VictoryStatus::turns) {
		self.range_from() = walk(self.range_from(), true);
		self.range_to() = walk(self.range_to(), true);
	} else if (self.axis() == VictoryStatus::years) {
		self.range_from() = walk(self.range_from(), false);
		self.range_to() = walk(self.range_to(), false);
	}
}

// The surface's jgl surface's height and width (its slots 0xdc and 0xd8),
// each 0 where it has none, as the set-up asks them.
struct Size {
	uint32_t width = 0, height = 0;
};
Size jgl_size(Surface s) {
	Size z;
	if (!s.jgl_surface()) return z;
	z.height = ::civ3::JglSurface(s.jgl_surface()).height();
	if (s.jgl_surface()) z.width = ::civ3::JglSurface(s.jgl_surface()).width();
	return z;
}

// The text's width in the screen's surface's font.
int32_t width_of(VictoryStatus self, uint32_t label) {
	return static_cast<int32_t>(engine::surface_text_width(self.form().surface(), civ3::labels::get(label)));
}

} // namespace

// The screen made ready to show anew (0x00542e70): its first picker's list
// prepared and its field refreshed, its art released, the scroll at the
// top, the scroll bar reset where more players are listed than the
// ranking's rows, the form reset and its game-over mark cleared.
void victory_status_reset(VictoryStatus self) {
	const Picker picker = self.pickers()[0].picker();
	const ListBox list = picker.drop().box();
	ui::list_part_prepare(list.base());
	civ3::ui::picker_field_refresh(picker);
	engine::sprite_release(self.histograph_art());
	engine::sprite_release(self.status_art());
	self.scroll() = 0;
	int32_t listed = 0;
	for (uint32_t k = 1; k < Player::count; ++k) {
		if (!(the_history().players() & (1u << k))) continue;
		const bool all = !net::is_multiplayer() && game::has_debug_bit(the_game(), 4u);
		const uint32_t sp = static_cast<uint32_t>(the_main_screen().screen_player());
		const uint32_t contact = player(sp).contact()[k];
		if (all || self.game_over() || k == sp || (contact & Player::has_contact)) ++listed;
	}
	if (listed > VictoryStatus::ranking_rows) ui::scroll_bar_reset(self.scroll_bar());
	engine::form_reset(self.form());
	self.game_over() = 0;
}


void victory_status_destruct(VictoryStatus self) {
	crt::eh_vector_destructor_iterator(self.pickers()[0].ptr(), uint32_t{sizeof(VictoryStatusPickerLayout)}, 2, code_of<&picker_destruct_thunk>());
	button_destruct(self.close_button());
	destruct_scroll_bar(self.scroll_bar());
	destruct_sprite(self.histograph_art());
	destruct_sprite(self.status_art());
	engine::form_destruct(self.form());
}

VictoryStatus victory_status_delete(VictoryStatus self, uint8_t flags) {
	victory_status_destruct(self);
	if (flags & 1) crt::operator_delete(self.ptr());
	return self;
}

VictoryStatus victory_status_delete_from_surface(Surface part, uint8_t flags) {
	return victory_status_delete(Form::from_surface(part).as<VictoryStatus>(), flags);
}

void victory_status_command(VictoryStatus self, int32_t id) {
	if (id != VictoryStatus::close_id) return;
	game::play_sound_effect(sound_button);
	close(self);
	reset(self);
}

uint32_t victory_status_raw_key(VictoryStatus self, int32_t key) {
	if (function_key(key)) {
		close(self);
		reset(self);
		self.key_after() = static_cast<uint32_t>(key);
	}
	return 1;
}

uint32_t victory_status_key_down(VictoryStatus self, int32_t character, int32_t key) {
	if (key == key_return || key == key_escape) {
		game::play_sound_effect(sound_close);
		close(self);
		reset(self);
		return 1;
	}
	if (function_key(key)) {
		close(self);
		reset(self);
		self.key_after() = static_cast<uint32_t>(key);
		return 1;
	}
	switch (character) {
	case 'M':
	case 'm':
		// The axis turns, where the scenario counts its time in years (its
		// time unit 0; otherwise the drawing alone).
		if (civ3::the_scenario().game_setup().base_time_unit() == 0) {
			self.axis() = (self.axis() + 1) % 2;
			convert_range(self, *the_history().first());
		}
		refresh(self);
		return 1;
	case 'S':
	case 's': {
		const int32_t pages = (the_game().flags() & point_games) ? 5 : 4;
		self.page() = (self.page() + 1) % pages;
		civ3::ui::picker_select(self.pickers()[0].as<civ3::Picker>(), self.page());
		refresh(self);
		return 1;
	}
	case 't':
		self.turn_scores() = !self.turn_scores();
		refresh(self);
		return 1;
	default:
		return 0;
	}
}

void victory_status_scroll_dragged(VictoryStatus self, int32_t, int32_t position) {
	self.scroll() = position;
	refresh(self);
}

void victory_status_wheel(VictoryStatus self, int32_t delta, int32_t, int32_t) {
	const ScrollBar bar = self.scroll_bar();
	if (!engine::window_shown(bar.as<Window>())) return;
	if (delta > 0) {
		if (self.scroll() <= 0) return;
		self.scroll() -= 1;
	} else {
		if (delta == 0 || self.scroll() >= bar.maximum()) return;
		self.scroll() += 1;
	}
	scroll_bar_set_position(bar, self.scroll().get());
	refresh(self);
}

void victory_status_picker_open(VictoryStatusPicker self) {
	// The pages' picker closes the axis's, which nothing makes.
	if (self.which() == 0) civ3::ui::picker_close(VictoryStatus(self.screen()).pickers()[1].as<civ3::Picker>());
	game::play_sound_effect(sound_picker_open);
	civ3::ui::picker_open(self.as<civ3::Picker>());
}

void victory_status_picker_chosen(VictoryStatusPicker self) {
	const VictoryStatus screen(self.screen());
	const HistoryTurn first = *the_history().first();
	if (self.which() == 0) {
		screen.page() = self.picker().chosen();
	} else if (self.which() == 1) {
		screen.axis() = self.picker().chosen();
		convert_range(screen, first);
	}
	game::play_sound_effect(sound_choice);
	civ3::ui::picker_reset(self.as<civ3::Picker>());
	refresh(VictoryStatus(self.screen()));
}

void victory_status_set_up(VictoryStatus self, bool small) {
	// The surface the backgrounds are read into and its rectangle, in the
	// original's frame (their addresses go to the callees); the calls below.

	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	civ3::storage_t<UiRect> rect_storage{};
	const UiRect rect = civ3::local_view<UiRect>(rect_storage);
	engine::surface_construct(surface);
	self.turn_scores() = 0;
	const int32_t sw = civ3::the_scenario().screen_width(), sh = civ3::the_scenario().screen_height();
	rect.left() = 0;
	rect.top() = 0;
	rect.right() = sw;
	rect.bottom() = sh;
	if (engine::window_set_rect(self.form(), rect, nullptr, 0u, Window::none(), Window::none(), engine::WindowFrameMetrics::none()) != 0) {
		engine::surface_destruct(surface);
		return;
	}
	const auto load = [&](gaddr<const char> name, Sprite into) {
		engine::surface_init(surface, static_cast<uint32_t>(the_scenario().screen_width()), static_cast<uint32_t>(the_scenario().screen_height()), 0, 1, 0, 0);
		const gaddr<char> path = paths::scenario_resolve(the_scenario(), name, true);
		engine::pcx_read(surface, path, civ3::Palette::none(), 0, 0x100, 1);
		const Size z = jgl_size(surface);
		engine::sprite_copy_surface(into, surface, 0, 0, z.width, z.height, 1, 1);
		engine::surface_release(surface);
	};
	load(::source_literals::str_histograph_top5.ptr(), self.histograph_art());
	load(::source_literals::str_histograph_win5.ptr(), self.status_art());
	const int32_t left = (civ3::the_scenario().screen_width() - self.histograph_art().width()) / 2;
	const int32_t top = (civ3::the_scenario().screen_height() - self.histograph_art().height()) / 2;
	const auto font = [&](uint32_t size, uint32_t style) { return civ3::ui::font_get(static_cast<int32_t>(size), static_cast<int32_t>(style)); };
	self.label_font().set(font(0xe, 1));
	self.heading_font().set(font(0xe, 5));
	self.title_font().set(font(0x18, 0));
	self.text_font().set(font(0xc, 0));
	self.graph_font().set(font(small ? 8 : 10, 0));
	self.axis() = VictoryStatus::turns;
	self.page() = VictoryStatus::status;
	const Surface surface_to_draw = self.form().surface();
	const DrawingFont default_font(0);
	engine::surface_set_font(surface_to_draw, *self.text_font(), default_font, default_font, default_font);
	const int32_t picker_x = width_of(self, label::show) + left + 0xa0;

	// The pages' picker: its drop list emptied, then its choices.
	const Picker picker = self.pickers()[0].picker();
	const ListBox drop_list = picker.drop().as<ListBox>();
	const ListBoxBase part = drop_list.base();
	name_list_clear(part.rows());
	part.selected() = 0;
	drop_list.top() = 0;
	drop_list.lines() = 0;
	const auto add = [&](uint32_t text, int32_t id) {
		picker_add(picker, civ3::labels::get(text), id);
	};
	add(label::victory_status, VictoryStatus::status);
	if (the_game().flags() & point_games) add(label::victory_points, VictoryStatus::victory_points);
	else add(label::score, VictoryStatus::score);
	add(label::power, VictoryStatus::power);
	add(label::culture, VictoryStatus::culture);
	// Its width: the widest of its last three choices, 100 at least, as the
	// original's nested max measures them (each again where it is taken).
	const auto power = [&] {
		return width_of(self, label::power) < 100 ? 100 : width_of(self, label::power);
	};
	const auto score_or_culture = [&] {
		const int32_t score = width_of(self, label::score), culture = width_of(self, label::culture);
		return width_of(self, score > culture ? label::score : label::culture);
	};
	const int32_t power_width = power();
	const int32_t other_width = score_or_culture();
	const int32_t most = power_width > other_width ? power() : score_or_culture();
	self.pickers()[0].which() = 0;
	self.pickers()[0].screen() = self;
	picker_create(picker, picker_x, top + 0x29c, most + 0x19, self.histograph_art().height() - 0x29f, self.form().window(), 0);
	civ3::ui::list_part_set_fonts(drop_list.base(), civ3::DrawingFont(self.graph_font().get()), civ3::DrawingFont::none(), civ3::DrawingFont::none());
	engine::surface_set_font(picker.field().form().surface(), *self.graph_font(), default_font, default_font, default_font);
	civ3::ui::picker_select(picker, self.page());
	// The drop list's cursor on the row of the page, as the original inlines
	// its seek, and that row's id the page.
	const int32_t page = self.page();
	const NameList rows = drop_list.base().rows();
	if (rows.first()) {
		rows.cursor() = rows.first();
		rows.index() = 0;
		for (int32_t k = 0; k < rows.count(); ++k) {
			if (rows.at_cursor().id() == page) break;
			rows.index() += 1;
			rows.cursor() = rows.at_cursor().next();
		}
	}
	if (rows.first() && rows.cursor()) rows.at_cursor().id() = self.page();
	civ3::ui::picker_reset(picker);

	// The close button, over the exit box's picture.
	const int32_t bx = left + 0x3b8, by = top + 0x2ce;
	engine::sprite_draw(art_assets::exit_box_sprite(), surface_to_draw, static_cast<uint32_t>(bx), static_cast<uint32_t>(by), Palette::none());
	const Button close_button = self.close_button();
	button_create(close_button, gaddr<const char>(nullptr), VictoryStatus::close_id, bx, by, 0x48, 0x30, self.ptr(), 0u);
	for (uint32_t k = 0; k < 3; ++k) close_button.images()[k] = advisor_close_sprites()[k];
	civ3::temp_str().bytes()[0] = 0;
	civ3::temp_append(civ3::labels::get(label::exit));
	button_set_tooltip(close_button, civ3::temp_str().ptr().as<const char>());
	close_button.as<::civ3::Window>().close();

	// The scroll bar, where the ranking lists more than its rows.
	self.scroll() = 0;
	int32_t listed = 0;
	for (int32_t p = 1; p < int32_t{Player::count}; ++p)
		if (the_history().players() & civ3::bit(p) && shown(self, p)) ++listed;
	if (listed > VictoryStatus::ranking_rows) {
		const ScrollBar bar = self.scroll_bar();
		scroll_bar_create(bar, left + 0x3b0, top + 0x74, 0x14, 0xec, self.form().window().ptr(), 0, 0);
		scroll_bar_set_range(bar, 0, listed - VictoryStatus::ranking_rows);
		scroll_bar_set_position(bar, self.scroll().get());
		bar.as<::civ3::Window>().open(0);
		victory_status_scrolls() = 1;
		bar.as<::civ3::Window>().close();
	} else {
		victory_status_scrolls() = 0;
	}
	engine::surface_destruct(surface);
}

void victory_status_show(VictoryStatus self) {
	if (civ3::net::is_multiplayer() && engine::window_shown(the_right_click_menu().menu().form().window()))
		window_dismiss(the_right_click_menu().menu().form().window());
	self.key_after() = 0;
	self.game_over() = the_game().end_kind() != Game::end_none;
	victory_status_set_up(self, false);
	history::rank_cities(the_history());
	game::play_sound_effect(sound_close);
	const History h = the_history();
	if (self.axis() == VictoryStatus::turns) {
		self.range_from() = h.first()->turn();
		self.range_to() = h.last()->turn();
	} else {
		self.range_from() = h.first()->year();
		self.range_to() = h.last()->year();
	}
	window_open(self.form().window(), 0u);
	self.close_button().as<::civ3::Window>().open(0);
	close_popups(false);
	self.as<::civ3::Window>().run(0, 0, 0);
	if (const uint32_t key = self.key_after()) {
		platform::window::post_key_down(static_cast<platform::input::Key>(key));
		self.key_after() = 0;
	}
}

} // namespace civ3::ui

namespace civ3::players {

int32_t count_kings(Player p) {
	int32_t kings = 0;
	const IdList units = the_unit_list();
	for (int32_t k = 0; k <= units.last(); ++k) {
		const Unit u(units.object(k).as<Unit>());
		if (u && u.owner() == p.id() && units::has_ability(u, int32_t{biq::UnitType::king})) ++kings;
	}
	return kings;
}

} // namespace civ3::players

