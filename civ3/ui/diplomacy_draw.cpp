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

CIV3_HAND_WRITTEN(diplomacy_form_print_tradable_item_name);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(form_clear);
CIV3_HAND_WRITTEN(player_civ_formal_name);
CIV3_HAND_WRITTEN(player_civ_noun);
CIV3_HAND_WRITTEN(surface_copy_at);
CIV3_HAND_WRITTEN(surface_draw_wrapped_at);
CIV3_HAND_WRITTEN(surface_text_width);
CIV3_HAND_WRITTEN(window_shown);

namespace civ3::ui {

using namespace diplomacy_screen;

void diplomacy_form_print_tradable_item_name(rc::Cpu& c, DiplomacyForm, gaddr<char> out, int32_t kind, int32_t id,
                                             uint32_t label, uint32_t, uint32_t) {
	const auto add = [&](uint32_t text) { Bytes(c, out).strcat(Bytes(c, text)); };
	if (label != ~0u) return add(civ3::direct<civ3::engine::text_buffer_check_ptr>(c,
		civ3::StringPool(c, civ3::the_text_buffer(c).addr), label).addr);
	const Scenario s = the_scenario(c);
	switch (kind) {
	case DiplomacyForm::strategic_resources:
	case DiplomacyForm::luxuries:
		return add(s.resources()[u32(id)].name().addr);
	case DiplomacyForm::technologies:
		return add(s.techs()[u32(id)].name().addr);
	case DiplomacyForm::cities:
		if (const uint32_t city = civ3::the_city_list(c).object(id)) add(City(c, city).name().addr);
		return;
	case DiplomacyForm::units: {
		const uint32_t at = civ3::the_unit_list(c).object(id);
		if (!at) return;
		const Unit unit(c, at);
		// Its own name, else its type's; then its nation's in brackets.
		add(unit.name().bytes()[0] ? unit.name().addr
		                   : s.unit_types()[u32(unit.type())].name().addr);
		add(::civ3::source_literals::str_space.ptr().addr);
		add(::civ3::source_literals::str_open_paren.ptr().addr);
		add(s.civilizations()[u32(unit.race())].get_name(c).addr);
		add(::civ3::source_literals::str_close_paren.ptr().addr);
		return;
	}
	default:
		return;
	}
}

void deal_item_text(rc::Cpu& c, DiplomacyForm self, gaddr<char> out, int32_t kind, int32_t id, int32_t amount) {
	const auto add = [&](uint32_t text) { append(c, out.addr, text); };
	// What the item is, before its name.
	switch (kind) {
	case DiplomacyForm::alliances:
		add(label(c, labels::alliance));
		add(::civ3::source_literals::str_space.ptr().addr);
		break;
	case DiplomacyForm::embargoes:
		add(label(c, labels::embargo));
		add(::civ3::source_literals::str_space.ptr().addr);
		break;
	case DiplomacyForm::contacts:
		add(label(c, labels::contact));
		add(::civ3::source_literals::str_space.ptr().addr);
		break;
	case DiplomacyForm::gold:
		append_number(c, out.addr, amount);
		add(::civ3::source_literals::str_space.ptr().addr);
		add(label(c, labels::gold_item));
		if (id == 1) return;
		add(::civ3::source_literals::str_space.ptr().addr);
		add(::civ3::source_literals::str_open_paren.ptr().addr);
		break;
	default:
		break;
	}
	// Its name in the screen's list of its kind; a kind past the lists has
	// none, and the original reads an item at address 0.
	const uint32_t items = u32(kind) < u32(DiplomacyForm::category_count) ? self.items()[u32(kind)].get() : 0;
	const TradableItem item(c, items + u32(id) * sizeof(TradableItemLayout));
	direct<diplomacy_form_print_tradable_item_name>(c, self, out, kind, id, item.label().get(),
	                                               item.availability(), item.offered().get());
	switch (kind) {
	case DiplomacyForm::alliances:
	case DiplomacyForm::embargoes:
	case DiplomacyForm::contacts:
		// The third player's civilization.
		add(::civ3::source_literals::str_space.ptr().addr);
		add(civ3::direct<civ3::players::civ_noun>(c, civ3::Player(c, player(c, u32(id)).addr)).addr);
		break;
	case DiplomacyForm::gold:
		add(::civ3::source_literals::str_close_paren.ptr().addr);
		break;
	default:
		break;
	}
}

uint32_t player_dim_color(rc::Cpu& c, Player p) {
	// The colours' palette gives its entry's three bytes; without one the
	// original reads them at address 0.
	const JglPalette palette(c, player_palette(c, p.colour()).jgl_palette());
	const uint32_t entry = palette ? palette.entry_colour(c, 0x44).addr : 0;
	const auto components = Bytes(c, entry).at<uint8_t[3]>(0);
	const uint32_t r = components[0] >> 1, g = components[1] >> 1, b = components[2] >> 1;
	return pixel(r, g, b);
}

void diplomacy_form_draw_advice(rc::Cpu& c, DiplomacyForm self) {
	const uint32_t surface = surface_of(self);
	civ3::direct<civ3::engine::sprite_draw>(c, civ3::Sprite(c, self.advice_box().addr), civ3::Surface(c, surface),
		0x327, 0x63, civ3::Palette(c, 0));
	set_font(c, surface, 0);
	if (!self.advice_fades()) self.advice_shade() = 0;
	const uint32_t shade = u32(self.advice_shade()) & 0xff;
	style(c, surface, pixel(shade, shade, shade));
	set_text(c, civ3::the_advisor_words(c).trade_word().addr);
	civ3::direct<civ3::engine::surface_draw_wrapped_at>(c, civ3::Surface(c, surface), civ3::temp_str(c).addr, 0x32f,
		0x6c, 0xc1);
	set_font(c, surface, 2);
	style_red(c, surface);
	set_text(c, label(c, labels::more));
	const int32_t width = static_cast<int32_t>(civ3::direct<civ3::engine::surface_text_width>(c,
		civ3::Surface(c, surface), civ3::temp_str(c).addr));
	draw_text(c, surface, 0x3e1 - width, 0xb8);
}

namespace {

// The other party's words, or one of the player's, into temp_str: the AI's
// lines for the messages below 0x35.
void print_message(rc::Cpu& c, DiplomacyForm self, int32_t message, int32_t arg) {
	if (message < 0x35)
		direct<diplomacy_form_print_ai_message>(c, self, message, arg);
	else
		direct<diplomacy_form_print_message>(c, self, message, arg);
}

} // namespace

void diplomacy_form_draw_their_message(rc::Cpu& c, DiplomacyForm self) {
	const uint32_t surface = surface_of(self);
	const auto other = [&] { return player(c, u32(self.other())); };
	set_font(c, surface, 0);
	if (self.mode() == 2 && self.trade_state() == 2)
		style_grey(c, surface);
	else
		style(c, surface, direct<player_dim_color>(c, other()));
	set_text(c, civ3::direct<civ3::players::civ_formal_name>(c, civ3::Player(c, other().addr)).addr);
	append(c, civ3::temp_str(c).addr, ::civ3::source_literals::str_space.ptr().addr);
	append(c, civ3::temp_str(c).addr, ::civ3::source_literals::str_open_paren.ptr().addr);
	const int32_t mood = direct<players::mood_toward>(c, other(), me(c), 0);
	append(c, civ3::temp_str(c).addr, civ3::direct<civ3::engine::text_buffer_check_ptr>(c,
		civ3::StringPool(c, civ3::the_text_buffer(c).addr), self.moods()[u32(mood)].get()).addr);
	// The attitude's number, with the debug bits' 4 outside a network game.
	if (!multiplayer(c)) {
		const Game game = the_game(c);
		if (multiplayer(c)) game.debug_bits() &= ~0x0cu;
		if ((game.debug_bits() & 4) == 4) {
			append(c, civ3::temp_str(c).addr, ::civ3::source_literals::str_space.ptr().addr);
			append_number(c, civ3::temp_str(c).addr, direct<players::attitude_toward>(c, other(), me(c), false));
		}
	}
	append(c, civ3::temp_str(c).addr, ::civ3::source_literals::str_close_paren.ptr().addr);
	draw_text_centered(c, surface, 0x19d, 0x14d, 200);
	print_message(c, self, self.their_message(), self.their_message_arg());
	civ3::direct<civ3::engine::surface_draw_wrapped_at>(c, civ3::Surface(c, surface), civ3::temp_str(c).addr, 0x130,
		0x15e, 0x1a8);
}

void diplomacy_form_draw_our_choices(rc::Cpu& c, DiplomacyForm self) {
	constexpr const char* name = "diplomacy_form_draw_our_choices";
	const uint32_t surface = surface_of(self);
	set_font(c, surface, 0);
	uint32_t lines = 0;
	for (TripleNode choice = *self.our_choices().head(); choice.addr; choice = *choice.next()) lines += u32(choice.item()[2]);
	// The choices end on the twelfth line under the other's words.
	uint32_t y = u32(line_height(c, surface)) * 3;
	y = (y + u32(line_height(c, surface))) * 3;
	y = y - u32(line_height(c, surface)) * lines + 0x15e + u32(table_shift(self));
	int32_t row = static_cast<int32_t>(u32(choice_rows(c, self, name)) - lines);
	bool marked = false;
	for (TripleNode choice = *self.our_choices().head(); choice.addr; choice = *choice.next()) {
		const int32_t message = choice.item()[0];
		const auto under_mouse = [&] {
			const int32_t hovered = self.hovered_choice();
			return hovered >= row && hovered < static_cast<int32_t>(u32(choice.item()[2]) + u32(row));
		};
		if (self.mode() == 2 && self.trade_state() == 2) {
			style_grey(c, surface);
		} else if (under_mouse() || (!marked && row == static_cast<int32_t>(u32(choice_rows(c, self, name)) - 1))) {
			marked = true;
			// War, and what ends the talk while the two meet or as war is
			// declared, in red.
			const bool ends = message == 0x4c ||
			                  (self.meeting() && (message == 0x3e || message == 0x4d || message == 0x40 ||
			                                      (message == 0x36 && self.mode() != 2))) ||
			                  (self.outcome() == 5 && message == 0x4d);
			if (ends)
				style_red(c, surface);
			else
				style_blue(c, surface);
		} else {
			style_black(c, surface);
		}
		print_message(c, self, message, choice.item()[1]);
		y = civ3::direct<civ3::engine::surface_draw_wrapped_at>(c, civ3::Surface(c, surface),
			civ3::temp_str(c).addr, 0x130, static_cast<int32_t>(y), 0x1a8);
		row = static_cast<int32_t>(u32(row) + u32(choice.item()[2]));
	}
}

void diplomacy_form_draw_expressions(rc::Cpu& c, DiplomacyForm self, bool labels) {
	const uint32_t surface = surface_of(self);
	const Sprite radio = radio_button_sprites(c)[0];
	const uint32_t text_x = u32(radio.width()) + 5 + 0x31c, step = u32(radio.height()) + 2;
	style_black(c, surface);
	uint32_t y = (0xd8 - step) * 3;
	static constexpr uint32_t names[3] = {labels::happy, labels::neutral, labels::angry};
	for (int32_t k = 0; k < 3; ++k) {
		// The button: under the mouse, chosen, or neither.
		const uint32_t state = self.hovered_expression() == k ? 1 : self.expression() == k ? 2 : 0;
		civ3::direct<civ3::engine::sprite_draw>(c, civ3::Sprite(c, radio.addr + state * Sprite::size),
			civ3::Surface(c, surface), 0x31c, y, civ3::Palette(c, 0));
		if (labels) {
			if (const uint32_t text = label(c, names[k]))
				civ3::direct<civ3::engine::surface_draw_text>(c, civ3::Surface(c, surface), text, text_x, y + 3,
					static_cast<int32_t>(length(c, text)));
		}
		y += step;
	}
	if (!labels) return;
	// The radio's height is read again, which the drawing does not change.
	const uint32_t title_y = (0xa1 - u32(radio.height())) << 2;
	if (const uint32_t text = label(c, labels::show_expression))
		civ3::direct<civ3::engine::surface_draw_text>(c, civ3::Surface(c, surface), text, 0x31c, title_y,
			static_cast<int32_t>(length(c, text)));
}

void diplomacy_form_draw(rc::Cpu& c, DiplomacyForm self) {
	const uint32_t surface = surface_of(self);
	// Cleared to the colour its jgl surface gives (slot 0xc0), or 0xff
	// without one.
	const uint32_t jgl_surface = Surface(c, surface).jgl_surface();
	civ3::direct<civ3::engine::form_clear>(c, civ3::Form(c, self.addr),
		jgl_surface ? civ3::engine::WindowSurface(c, jgl_surface).clear_colour(c) : 0xff);
	const auto copy_leader = [&] {
		if (civ3::direct<civ3::engine::window_shown>(c, civ3::Window(c, self.addr)))
			civ3::direct<civ3::engine::surface_copy_at>(c, civ3::Surface(c, self.leader_surface().addr),
				civ3::Surface(c, surface), 0x19b, 0x3b);
	};
	if (with_person(c, self)) {
		civ3::direct<civ3::engine::sprite_draw>(c, civ3::Sprite(c, self.person_art().addr),
			civ3::Surface(c, surface), 0, 0, civ3::Palette(c, 0));
		direct<diplomacy_form_draw_table>(c, self);
		direct<diplomacy_form_draw_tradeable_items>(c, self, 2);
		if (!the_game(c).is_offline_mp()) direct<diplomacy_form_draw_expressions>(c, self, true);
		copy_leader();
		self.drawn() = 1;
		return;
	}
	if (self.mode() == 3) {
		civ3::direct<civ3::engine::sprite_draw>(c, civ3::Sprite(c, self.proposal_art().addr),
			civ3::Surface(c, surface), 0, 0, civ3::Palette(c, 0));
		direct<diplomacy_form_draw_table>(c, self);
	} else if (self.mode() == 2) {
		civ3::direct<civ3::engine::sprite_draw>(c, civ3::Sprite(c, self.trade_art().addr),
			civ3::Surface(c, surface), 0, 0, civ3::Palette(c, 0));
		direct<diplomacy_form_draw_table>(c, self);
		direct<diplomacy_form_draw_tradeable_items>(c, self, 1);
		direct<diplomacy_form_draw_tradeable_items>(c, self, 2);
	} else {
		civ3::direct<civ3::engine::sprite_draw>(c, civ3::Sprite(c, self.talk_art().addr), civ3::Surface(c, surface),
			0, 0, civ3::Palette(c, 0));
	}
	copy_leader();
	// The foreign advisor's head, by the player's era and the advice's mood.
	const AdvisorsForm advisors = the_advisors(c);
	const uint32_t head = u32(player(c, u32(me(c))).era()) * 4 + u32(advisors.mood());
	civ3::direct<civ3::engine::sprite_draw>(c, civ3::Sprite(c, advisors.advisor_pictures()[3 * 16 + head].addr),
		civ3::Surface(c, surface), 0x352, 0, civ3::Palette(c, 0));
	direct<diplomacy_form_draw_advice>(c, self);
	direct<diplomacy_form_draw_their_message>(c, self);
	direct<diplomacy_form_draw_our_choices>(c, self);
	self.drawn() = 1;
}

} // namespace civ3::ui

CIV3_ADAPTER(deal_item_text, civ3::ui::deal_item_text);
CIV3_ADAPTER(diplomacy_form_print_tradable_item_name, civ3::ui::diplomacy_form_print_tradable_item_name);
CIV3_ADAPTER(player_dim_color, civ3::ui::player_dim_color);
CIV3_ADAPTER(diplomacy_form_draw, civ3::ui::diplomacy_form_draw);
CIV3_ADAPTER(diplomacy_form_draw_advice, civ3::ui::diplomacy_form_draw_advice);
CIV3_ADAPTER(diplomacy_form_draw_their_message, civ3::ui::diplomacy_form_draw_their_message);
CIV3_ADAPTER(diplomacy_form_draw_our_choices, civ3::ui::diplomacy_form_draw_our_choices);
CIV3_ADAPTER(diplomacy_form_draw_expressions, civ3::ui::diplomacy_form_draw_expressions);
