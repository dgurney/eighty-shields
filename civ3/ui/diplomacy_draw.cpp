// The diplomacy screen's drawing (civ3/include/civ3/ui/diplomacy_draw.h), but
// for its table (diplomacy_table.cpp) and its lists (diplomacy_form.cpp).

#include "civ3/ui/front_end.h"
#include "civ3/engine/native/form_fill.h"
#include "civ3/ui/city_form.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/engine/files.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/text_flow.h"
#include "civ3/engine/native/text_markup.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/surface_drawing.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/guest/word.h"
#include "civ3/guest/bytes.h"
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

namespace civ3::ui {

using namespace diplomacy_screen;

void diplomacy_form_print_tradable_item_name(DiplomacyForm, gaddr<char> out, int32_t kind, int32_t id, gaddr<const char> label, uint32_t, uint32_t) {
	const auto add = [&](gaddr<const char> text) { Bytes(out).strcat(Bytes(text)); };
	// A label of ~0 stands for none.
	if (label != TradableItem::generated_name().as<const char>()) return add(civ3::engine::text_buffer_check_ptr(civ3::the_text_buffer(), label));
	const Scenario s = the_scenario();
	switch (kind) {
	case DiplomacyForm::strategic_resources:
	case DiplomacyForm::luxuries:
		return add(s.resources()[u32(id)].name().ptr());
	case DiplomacyForm::technologies:
		return add(s.techs()[u32(id)].name().ptr());
	case DiplomacyForm::cities:
		if (const City city = City(civ3::the_city_list().object(id).as<City>())) add(city.name().ptr());
		return;
	case DiplomacyForm::units: {
		const Unit at = Unit(civ3::the_unit_list().object(id).as<Unit>());
		if (!at) return;
		const Unit unit = at;
		// Its own name, else its type's; then its nation's in brackets.
		add(unit.name().bytes()[0] ? unit.name().ptr()
		                   : s.unit_types()[u32(unit.type())].name().ptr());
		add(::civ3::source_literals::str_space.ptr());
		add(::civ3::source_literals::str_open_paren.ptr());
		add(s.civilizations()[u32(unit.race())].get_name());
		add(::civ3::source_literals::str_close_paren.ptr());
		return;
	}
	default:
		return;
	}
}

void deal_item_text(DiplomacyForm self, gaddr<char> out, int32_t kind, int32_t id, int32_t amount) {
	const auto add = [&](gaddr<const char> text) { append(out, text); };
	// What the item is, before its name.
	switch (kind) {
	case DiplomacyForm::alliances:
		add(label(labels::alliance));
		add(::civ3::source_literals::str_space.ptr());
		break;
	case DiplomacyForm::embargoes:
		add(label(labels::embargo));
		add(::civ3::source_literals::str_space.ptr());
		break;
	case DiplomacyForm::contacts:
		add(label(labels::contact));
		add(::civ3::source_literals::str_space.ptr());
		break;
	case DiplomacyForm::gold:
		append_number(out, amount);
		add(::civ3::source_literals::str_space.ptr());
		add(label(labels::gold_item));
		if (id == 1) return;
		add(::civ3::source_literals::str_space.ptr());
		add(::civ3::source_literals::str_open_paren.ptr());
		break;
	default:
		break;
	}
	// Its name in the screen's list of its kind; a kind past the lists has
	// none, and the original reads an item at address 0.
	const gaddr<TradableItem> items = u32(kind) < u32(DiplomacyForm::category_count) ? self.items()[u32(kind)].get() : 0;
	const TradableItem item(items.plus(id));
	diplomacy_form_print_tradable_item_name(self, out, kind, id, item.label().get().as<const char>(), item.availability(), item.offered().get());
	switch (kind) {
	case DiplomacyForm::alliances:
	case DiplomacyForm::embargoes:
	case DiplomacyForm::contacts:
		// The third player's civilization.
		add(::civ3::source_literals::str_space.ptr());
		add(civ3::players::civ_noun(player(u32(id))));
		break;
	case DiplomacyForm::gold:
		add(::civ3::source_literals::str_close_paren.ptr());
		break;
	default:
		break;
	}
}

uint32_t player_dim_color(Player p) {
	// The colours' palette gives its entry's three bytes; without one the
	// original reads them at address 0.
	const JglPalette palette(player_palette(p.colour()).jgl_palette());
	const gaddr<uint8_t> entry = palette ? palette.entry_colour(0x44) : 0;
	const auto components = Bytes(entry).at<uint8_t[3]>(0);
	const uint32_t r = components[0] >> 1, g = components[1] >> 1, b = components[2] >> 1;
	return pixel(r, g, b);
}

void diplomacy_form_draw_advice(DiplomacyForm self) {
	const Surface surface = surface_of(self);
	civ3::engine::sprite_draw(self.advice_box(), surface, 0x327, 0x63, civ3::Palette(0));
	set_font(surface, 0);
	if (!self.advice_fades()) self.advice_shade() = 0;
	const uint32_t shade = u32(self.advice_shade()) & 0xff;
	style(surface, pixel(shade, shade, shade));
	set_text(civ3::the_advisor_words().trade_word().ptr());
	civ3::engine::surface_draw_wrapped_at(surface, civ3::temp_str().ptr(), 0x32f, 0x6c, 0xc1);
	set_font(surface, 2);
	style_red(surface);
	set_text(label(labels::more));
	const int32_t width = static_cast<int32_t>(civ3::engine::surface_text_width(surface, civ3::temp_str().ptr()));
	draw_text(surface, 0x3e1 - width, 0xb8);
}

namespace {

// The other party's words, or one of the player's, into temp_str: the AI's
// lines for the messages below 0x35.
void print_message(DiplomacyForm self, int32_t message, int32_t arg) {
	if (message < 0x35)
		diplomacy_form_print_ai_message(self, message, arg);
	else
		diplomacy_form_print_message(self, message, arg);
}

} // namespace

void diplomacy_form_draw_their_message(DiplomacyForm self) {
	const Surface surface = surface_of(self);
	const auto other = [&] { return player(u32(self.other())); };
	set_font(surface, 0);
	if (self.mode() == 2 && self.trade_state() == 2)
		style_grey(surface);
	else
		style(surface, player_dim_color(other()));
	set_text(civ3::players::civ_formal_name(other()));
	append(civ3::temp_str().ptr(), ::civ3::source_literals::str_space.ptr());
	append(civ3::temp_str().ptr(), ::civ3::source_literals::str_open_paren.ptr());
	const int32_t mood = players::mood_toward(other(), me(), 0);
	append(civ3::temp_str().ptr(), civ3::engine::text_buffer_check_ptr(civ3::the_text_buffer(), self.moods()[u32(mood)].get().as<const char>()));
	// The attitude's number, with the debug bits' 4 outside a network game.
	if (!multiplayer()) {
		const Game game = the_game();
		if (multiplayer()) game.debug_bits() &= ~0x0cu;
		if ((game.debug_bits() & 4) == 4) {
			append(civ3::temp_str().ptr(), ::civ3::source_literals::str_space.ptr());
			append_number(civ3::temp_str().ptr(), players::attitude_toward(other(), me(), false));
		}
	}
	append(civ3::temp_str().ptr(), ::civ3::source_literals::str_close_paren.ptr());
	draw_text_centered(surface, 0x19d, 0x14d, 200);
	print_message(self, self.their_message(), self.their_message_arg());
	civ3::engine::surface_draw_wrapped_at(surface, civ3::temp_str().ptr(), 0x130, 0x15e, 0x1a8);
}

void diplomacy_form_draw_our_choices(DiplomacyForm self) {
	constexpr const char* name = "diplomacy_form_draw_our_choices";
	const Surface surface = surface_of(self);
	set_font(surface, 0);
	uint32_t lines = 0;
	for (TripleNode choice = *self.our_choices().head(); choice; choice = *choice.next()) lines += u32(choice.item()[2]);
	// The choices end on the twelfth line under the other's words.
	uint32_t y = u32(line_height(surface)) * 3;
	y = (y + u32(line_height(surface))) * 3;
	y = y - u32(line_height(surface)) * lines + 0x15e + u32(table_shift(self));
	int32_t row = static_cast<int32_t>(u32(choice_rows(self, name)) - lines);
	bool marked = false;
	for (TripleNode choice = *self.our_choices().head(); choice; choice = *choice.next()) {
		const int32_t message = choice.item()[0];
		const auto under_mouse = [&] {
			const int32_t hovered = self.hovered_choice();
			return hovered >= row && hovered < static_cast<int32_t>(u32(choice.item()[2]) + u32(row));
		};
		if (self.mode() == 2 && self.trade_state() == 2) {
			style_grey(surface);
		} else if (under_mouse() || (!marked && row == static_cast<int32_t>(u32(choice_rows(self, name)) - 1))) {
			marked = true;
			// War, and what ends the talk while the two meet or as war is
			// declared, in red.
			const bool ends = message == 0x4c ||
			                  (self.meeting() && (message == 0x3e || message == 0x4d || message == 0x40 ||
			                                      (message == 0x36 && self.mode() != 2))) ||
			                  (self.outcome() == 5 && message == 0x4d);
			if (ends)
				style_red(surface);
			else
				style_blue(surface);
		} else {
			style_black(surface);
		}
		print_message(self, message, choice.item()[1]);
		y = civ3::engine::surface_draw_wrapped_at(surface, civ3::temp_str().ptr(), 0x130, static_cast<int32_t>(y), 0x1a8);
		row = static_cast<int32_t>(u32(row) + u32(choice.item()[2]));
	}
}

void diplomacy_form_draw_expressions(DiplomacyForm self, bool labels) {
	const Surface surface = surface_of(self);
	const Sprite radio = radio_button_sprites()[0];
	const uint32_t text_x = u32(radio.width()) + 5 + 0x31c, step = u32(radio.height()) + 2;
	style_black(surface);
	uint32_t y = (0xd8 - step) * 3;
	static constexpr uint32_t names[3] = {labels::happy, labels::neutral, labels::angry};
	for (int32_t k = 0; k < 3; ++k) {
		// The button: under the mouse, chosen, or neither.
		const uint32_t state = self.hovered_expression() == k ? 1 : self.expression() == k ? 2 : 0;
		civ3::engine::sprite_draw((civ3::bytes_of(radio) + state * Sprite::size).at<civ3::Sprite>(0), surface, 0x31c, y, civ3::Palette(0));
		if (labels) {
			if (const gaddr<char> text = label(names[k]))
				civ3::engine::surface_draw_text(surface, text, text_x, y + 3, static_cast<int32_t>(length(text)));
		}
		y += step;
	}
	if (!labels) return;
	// The radio's height is read again, which the drawing does not change.
	const uint32_t title_y = (0xa1 - u32(radio.height())) << 2;
	if (const gaddr<char> text = label(labels::show_expression))
		civ3::engine::surface_draw_text(surface, text, 0x31c, title_y, static_cast<int32_t>(length(text)));
}

void diplomacy_form_draw(DiplomacyForm self) {
	const Surface surface = surface_of(self);
	// Cleared to the colour its jgl surface gives (slot 0xc0), or 0xff
	// without one.
	const engine::WindowSurface jgl_surface = surface.jgl_surface()->as<engine::WindowSurface>();
	civ3::engine::form_clear(self.as<civ3::Form>(), jgl_surface ? jgl_surface.clear_colour() : 0xff);
	const auto copy_leader = [&] {
		if (civ3::engine::window_shown(self.as<civ3::Window>()))
			civ3::engine::surface_copy_at(self.leader_surface(), surface, 0x19b, 0x3b);
	};
	if (with_person(self)) {
		civ3::engine::sprite_draw(self.person_art(), surface, 0, 0, civ3::Palette(0));
		diplomacy_form_draw_table(self);
		diplomacy_form_draw_tradeable_items(self, 2);
		if (!the_game().is_offline_mp()) diplomacy_form_draw_expressions(self, true);
		copy_leader();
		self.drawn() = 1;
		return;
	}
	if (self.mode() == 3) {
		civ3::engine::sprite_draw(self.proposal_art(), surface, 0, 0, civ3::Palette(0));
		diplomacy_form_draw_table(self);
	} else if (self.mode() == 2) {
		civ3::engine::sprite_draw(self.trade_art(), surface, 0, 0, civ3::Palette(0));
		diplomacy_form_draw_table(self);
		diplomacy_form_draw_tradeable_items(self, 1);
		diplomacy_form_draw_tradeable_items(self, 2);
	} else {
		civ3::engine::sprite_draw(self.talk_art(), surface, 0, 0, civ3::Palette(0));
	}
	copy_leader();
	// The foreign advisor's head, by the player's era and the advice's mood.
	const AdvisorsForm advisors = the_advisors();
	const uint32_t head = u32(player(u32(me())).era()) * 4 + u32(advisors.mood());
	civ3::engine::sprite_draw(advisors.advisor_pictures()[3 * 16 + head], surface, 0x352, 0, civ3::Palette(0));
	diplomacy_form_draw_advice(self);
	diplomacy_form_draw_their_message(self);
	diplomacy_form_draw_our_choices(self);
	self.drawn() = 1;
}

} // namespace civ3::ui

