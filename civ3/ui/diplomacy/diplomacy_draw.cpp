// The diplomacy screen's drawing (civ3/include/civ3/ui/diplomacy_draw.h), but
// for its table (diplomacy_table.cpp) and its lists (diplomacy_form.cpp).

#include "civ3/ui/front_end.h"
#include "civ3/engine/state.h"
#include "civ3/engine/window.h"
#include "civ3/ui/city_form.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/engine/files.h"
#include "civ3/engine/text.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/drawing.h"
#include "civ3/guest/word.h"
#include "civ3/raw.h"
#include "civ3/text.h"
#include "civ3/ui/controls.h"
#include "civ3/source_literals.h"
#include "civ3/game/player.h"
#include "civ3/ui/diplomacy_draw.h"

#include "civ3/engine/flc.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/biq/tech.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/id_list.h"
#include "civ3/game/scenario.h"
#include "civ3/game/unit.h"
#include "civ3/game/attitude.h"
#include "civ3/ui/advisors.h"
#include "civ3/ui/diplomacy_text.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

namespace civ3::ui {

using namespace diplomacy_screen;

} // namespace civ3::ui

void civ3::DiplomacyForm::print_tradable_item_name(char* out, int32_t kind, int32_t id, const char* label, uint32_t, uint32_t) {
	const auto add = [&](const char* text) { cstr::append(out, cstr::view(text)); };
	// A label of ~0 stands for none.
	if (label != reinterpret_cast<const char*>(TradableItem::generated_name())) return add(civ3::engine::text_buffer_check_ptr(&civ3::the_text_buffer(), label));
	Scenario* s = &the_scenario();
	switch (kind) {
	case DiplomacyForm::strategic_resources:
	case DiplomacyForm::luxuries:
		return add(s->resources[id].name.ptr());
	case DiplomacyForm::technologies:
		return add(s->techs[id].name.ptr());
	case DiplomacyForm::cities:
		if (City* city = static_cast<City*>(civ3::the_city_list().object(id))) add(city->name.ptr());
		return;
	case DiplomacyForm::units: {
		Unit* at = static_cast<Unit*>(civ3::the_unit_list().object(id));
		if (!at) return;
		Unit* unit = at;
		// Its own name, else its type's; then its nation's in brackets.
		add(unit->name[0] ? unit->name.ptr()
		                   : s->unit_types[unit->type].name.ptr());
		add(::civ3::source_literals::str_space.ptr());
		add(::civ3::source_literals::str_open_paren.ptr());
		add(s->civilizations[unit->race].get_name());
		add(::civ3::source_literals::str_close_paren.ptr());
		return;
	}
	default:
		return;
	}
}

void civ3::DiplomacyForm::deal_item_text(char* out, int32_t kind, int32_t id, int32_t amount) {
	DiplomacyForm* self = this;
	const auto add = [&](const char* text) { cstr::append(out, cstr::view(text)); };
	// What the item is, before its name.
	switch (kind) {
	case DiplomacyForm::alliances:
		add(civ3::labels::get(labels::alliance));
		add(::civ3::source_literals::str_space.ptr());
		break;
	case DiplomacyForm::embargoes:
		add(civ3::labels::get(labels::embargo));
		add(::civ3::source_literals::str_space.ptr());
		break;
	case DiplomacyForm::contacts:
		add(civ3::labels::get(labels::contact));
		add(::civ3::source_literals::str_space.ptr());
		break;
	case DiplomacyForm::gold:
		ui::append_number(out, amount);
		add(::civ3::source_literals::str_space.ptr());
		add(civ3::labels::get(labels::gold_item));
		if (id == 1) return;
		add(::civ3::source_literals::str_space.ptr());
		add(::civ3::source_literals::str_open_paren.ptr());
		break;
	default:
		break;
	}
	// Its name in the screen's list of its kind; a kind past the lists has
	// none, and the original reads an item at address 0.
	TradableItem* items = static_cast<uint32_t>(kind) < static_cast<uint32_t>(DiplomacyForm::category_count) ? self->items[kind] : 0;
	TradableItem* item((items + id));
	self->print_tradable_item_name(out, kind, id, reinterpret_cast<const char*>(item->label), item->availability(), item->offered);
	switch (kind) {
	case DiplomacyForm::alliances:
	case DiplomacyForm::embargoes:
	case DiplomacyForm::contacts:
		// The third player's civilization.
		add(::civ3::source_literals::str_space.ptr());
		add(player(id)->civ_noun());
		break;
	case DiplomacyForm::gold:
		add(::civ3::source_literals::str_close_paren.ptr());
		break;
	default:
		break;
	}
}

namespace civ3::ui {

uint32_t player_dim_color(Player* p) {
	// The colours' palette gives its entry's three bytes; without one the
	// original reads them at address 0.
	JglPalette* palette(player_palette(p->colour)->jgl_palette);
	uint8_t* const entry = palette ? palette->entry_colour(0x44) : 0;
	const uint8_t* const components = raw_bytes(entry);
	const uint32_t r = components[0] >> 1, g = components[1] >> 1, b = components[2] >> 1;
	return pixel(r, g, b);
}

} // namespace civ3::ui

void civ3::DiplomacyForm::draw_advice() {
	DiplomacyForm* self = this;
	Surface* surface = ui::surface_of(self);
	civ3::engine::sprite_draw(&self->advice_box, surface, 0x327, 0x63, nullptr);
	ui::set_font(surface, 0);
	if (!self->advice_fades) self->advice_shade = 0;
	const uint32_t shade = static_cast<uint32_t>(self->advice_shade) & 0xff;
	ui::style(surface, ui::pixel(shade, shade, shade));
	ui::set_text(the_advisor_words().trade_word.ptr());
	civ3::engine::surface_draw_wrapped_at(surface, civ3::temp_str().ptr(), 0x32f, 0x6c, 0xc1);
	ui::set_font(surface, 2);
	ui::style_red(surface);
	ui::set_text(civ3::labels::get(labels::more));
	const int32_t width = static_cast<int32_t>(civ3::engine::surface_text_width(surface, civ3::temp_str().ptr()));
	ui::draw_text(surface, 0x3e1 - width, 0xb8);
}

namespace civ3::ui {

namespace {

// The other party's words, or one of the player's, into temp_str: the AI's
// lines for the messages below 0x35.
void print_message(DiplomacyForm* self, int32_t message, int32_t arg) {
	if (message < 0x35)
		self->print_ai_message(message, arg);
	else
		self->print_message(message, arg);
}

} // namespace

} // namespace civ3::ui

void civ3::DiplomacyForm::draw_their_message() {
	DiplomacyForm* self = this;
	Surface* surface = ui::surface_of(self);
	const auto other = [&] { return player(self->other); };
	ui::set_font(surface, 0);
	if (self->mode == 2 && self->trade_state == 2)
		ui::style_grey(surface);
	else
		ui::style(surface, ui::player_dim_color(other()));
	ui::set_text(other()->civ_formal_name());
	civ3::temp_str().append(::civ3::source_literals::str_space.get());
	civ3::temp_str().append(::civ3::source_literals::str_open_paren.get());
	const int32_t mood = other()->mood_toward(civ3::screen_player(), 0);
	civ3::temp_str().append(cstr::view((civ3::engine::text_buffer_check_ptr(&civ3::the_text_buffer(), reinterpret_cast<const char*>(self->moods[mood])))));
	// The attitude's number, with the debug bits' 4 outside a network game.
	if (!civ3::net::is_multiplayer()) {
		Game* game = &the_game();
		if (civ3::net::is_multiplayer()) game->debug_bits &= ~0x0cu;
		if ((game->debug_bits & 4) == 4) {
			civ3::temp_str().append(::civ3::source_literals::str_space.get());
			ui::append_number(civ3::temp_str().ptr(), other()->attitude_toward(civ3::screen_player(), false));
		}
	}
	civ3::temp_str().append(::civ3::source_literals::str_close_paren.get());
	ui::draw_text_centered(surface, 0x19d, 0x14d, 200);
	ui::print_message(self, self->their_message, self->their_message_arg);
	civ3::engine::surface_draw_wrapped_at(surface, civ3::temp_str().ptr(), 0x130, 0x15e, 0x1a8);
}

void civ3::DiplomacyForm::draw_our_choices() {
	DiplomacyForm* self = this;
	constexpr const char* name = "diplomacy_form_draw_our_choices";
	Surface* surface = ui::surface_of(self);
	ui::set_font(surface, 0);
	uint32_t lines = 0;
	for (TripleNode* choice = self->our_choices.head; choice; choice = choice->next) lines += static_cast<uint32_t>(choice->item[2]);
	// The choices end on the twelfth line under the other's words.
	uint32_t y = static_cast<uint32_t>(ui::line_height(surface)) * 3;
	y = (y + static_cast<uint32_t>(ui::line_height(surface))) * 3;
	y = y - static_cast<uint32_t>(ui::line_height(surface)) * lines + 0x15e + static_cast<uint32_t>(ui::table_shift(self));
	int32_t row = static_cast<int32_t>(static_cast<uint32_t>(ui::choice_rows(self, name)) - lines);
	bool marked = false;
	for (TripleNode* choice = self->our_choices.head; choice; choice = choice->next) {
		const int32_t message = choice->item[0];
		const auto under_mouse = [&] {
			const int32_t hovered = self->hovered_choice;
			return hovered >= row && hovered < static_cast<int32_t>(static_cast<uint32_t>(choice->item[2]) + static_cast<uint32_t>(row));
		};
		if (self->mode == 2 && self->trade_state == 2) {
			ui::style_grey(surface);
		} else if (under_mouse() || (!marked && row == static_cast<int32_t>(static_cast<uint32_t>(ui::choice_rows(self, name)) - 1))) {
			marked = true;
			// War, and what ends the talk while the two meet or as war is
			// declared, in red.
			const bool ends = message == 0x4c ||
			                  (self->meeting && (message == 0x3e || message == 0x4d || message == 0x40 ||
			                                      (message == 0x36 && self->mode != 2))) ||
			                  (self->outcome == 5 && message == 0x4d);
			if (ends)
				ui::style_red(surface);
			else
				ui::style_blue(surface);
		} else {
			ui::style_black(surface);
		}
		ui::print_message(self, message, choice->item[1]);
		y = civ3::engine::surface_draw_wrapped_at(surface, civ3::temp_str().ptr(), 0x130, static_cast<int32_t>(y), 0x1a8);
		row = static_cast<int32_t>(static_cast<uint32_t>(row) + static_cast<uint32_t>(choice->item[2]));
	}
}

void civ3::DiplomacyForm::draw_expressions(bool labels) {
	DiplomacyForm* self = this;
	Surface* surface = ui::surface_of(self);
	Sprite* radio = &radio_button_sprites()[0];
	const uint32_t text_x = static_cast<uint32_t>(radio->width) + 5 + 0x31c, step = static_cast<uint32_t>(radio->height) + 2;
	ui::style_black(surface);
	uint32_t y = (0xd8 - step) * 3;
	static constexpr uint32_t names[3] = {labels::happy, labels::neutral, labels::angry};
	for (int32_t k = 0; k < 3; ++k) {
		// The button: under the mouse, chosen, or neither.
		const uint32_t state = self->hovered_expression == k ? 1 : self->expression == k ? 2 : 0;
		civ3::engine::sprite_draw(&radio_button_sprites()[static_cast<int32_t>(state)], surface, 0x31c, y, nullptr);
		if (labels) {
			if (char* const text = civ3::labels::get(names[k]))
				civ3::engine::surface_draw_text(surface, text, text_x, y + 3, static_cast<int32_t>(std::strlen(text)));
		}
		y += step;
	}
	if (!labels) return;
	// The radio's height is read again, which the drawing does not change.
	const uint32_t title_y = (0xa1 - static_cast<uint32_t>(radio->height)) << 2;
	if (char* const text = civ3::labels::get(labels::show_expression))
		civ3::engine::surface_draw_text(surface, text, 0x31c, title_y, static_cast<int32_t>(std::strlen(text)));
}

// The screen drawn (0x00507470, its vtable's slot 0x58, C3X's
// DiploForm_m22_Draw): cleared, then with a person its picture, the table,
// our list and, outside a hotseat game, the expressions; with an AI the
// picture of its mode (the table too for a proposal, the table and both
// lists for a trade), the foreign advisor's head by era and advice, the
// advisor's words, the other's words and the player's choices. The leader's
// art is copied in where the window is shown.
void civ3::DiplomacyForm::paint() {
	DiplomacyForm* self = this;
	Surface* surface = ui::surface_of(self);
	// Cleared to the colour its jgl surface gives (slot 0xc0), or 0xff
	// without one.
	engine::WindowSurface* jgl_surface = static_cast<engine::WindowSurface*>(surface->jgl_surface);
	civ3::engine::form_clear(static_cast<civ3::Form*>(self), jgl_surface ? jgl_surface->get_clear_colour() : 0xff);
	const auto copy_leader = [&] {
		if (civ3::engine::window_shown(static_cast<civ3::Window*>(self)))
			civ3::engine::surface_copy_at(&self->leader_surface, surface, 0x19b, 0x3b);
	};
	if (ui::with_person(self)) {
		civ3::engine::sprite_draw(&self->person_art, surface, 0, 0, nullptr);
		self->draw_table();
		self->draw_tradeable_items(2);
		if (!the_game().is_offline_mp) self->draw_expressions(true);
		copy_leader();
		self->drawn = 1;
		return;
	}
	if (self->mode == 3) {
		civ3::engine::sprite_draw(&self->proposal_art, surface, 0, 0, nullptr);
		self->draw_table();
	} else if (self->mode == 2) {
		civ3::engine::sprite_draw(&self->trade_art, surface, 0, 0, nullptr);
		self->draw_table();
		self->draw_tradeable_items(1);
		self->draw_tradeable_items(2);
	} else {
		civ3::engine::sprite_draw(&self->talk_art, surface, 0, 0, nullptr);
	}
	copy_leader();
	// The foreign advisor's head, by the player's era and the advice's mood.
	AdvisorsForm* advisors = &the_advisors();
	const uint32_t head = static_cast<uint32_t>(player(civ3::screen_player())->era) * 4 + static_cast<uint32_t>(advisors->mood);
	civ3::engine::sprite_draw(&advisors->advisor_pictures[static_cast<int32_t>(3 * 16 + head)], surface, 0x352, 0, nullptr);
	self->draw_advice();
	self->draw_their_message();
	self->draw_our_choices();
	self->drawn = 1;
}

