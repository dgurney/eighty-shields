#include "civ3/ui/front_end.h"
#include "civ3/net/state.h"
#include "civ3/engine/state.h"
#include "civ3/engine/window.h"
#include "civ3/ui/ui_styles.h"
#include "civ3/engine/text.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/sprites.h"
#include "civ3/ui/picker.h"
#include "civ3/engine/files.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/labels.h"
#include "civ3/ui/main_screen.h"
#include "civ3/globals.h"
#include "civ3/game/scenario.h"
#include "civ3/net/layer.h"
#include "civ3/source_literals.h"
#include "civ3/text.h"
#include "civ3/ui/source_literals.h"
#include "civ3/ui/mp_setup_screen.h"

#include <cstring>

#include "civ3/engine/rectangle.h"
#include "civ3/crt/strings.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/difficulty.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/leader.h"
#include "civ3/game/biq/world_size.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/net/mp_object.h"
#include "civ3/exe_names.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

namespace civ3::ui {

namespace {

// RGB555 colors.
constexpr uint32_t black = 0x80000000, plain = 0x80007ff9, lit = 0x80005960, mark = 0x80007c00, checked = 0x8000039e,
                   message = 0x80007fd9;

struct Draw {
		MpSession* self;
	uint32_t depth = 0;

	Surface* surface() { return static_cast<Surface*>(self); }
	char* label(uint32_t offset) const {
		return civ3::the_text_buffer().check_ptr(civ3::text_labels()[static_cast<int32_t>((offset) / 4)]);
	}
	char* set_text(char* text) {
		self->text[0] = 0;
		self->text.assign(cstr::view(text));
		return self->text.ptr();
	}
	char* text() const { return self->text.ptr(); }
	void clear() const { self->text[0] = 0; }
	void append(char* s) { self->text.append(cstr::view(s)); }
	uint32_t length() const { return static_cast<uint32_t>(self->text.size()); }
	void font(int32_t size) {
		DrawingFont* f = civ3::ui::font_get(size, 0);
		surface()->Surface::set_font(f, nullptr, nullptr, nullptr);
	}
	void style(uint32_t colour) { surface()->Surface::set_style0(colour, ~0u, 2, 2); }
	void spread() const { civ3::engine::text_spread(text(), 0x104, 0x20, 2); }
	void text_at(int32_t x, int32_t y) {
		surface()->Surface::draw_text(text(), static_cast<uint32_t>(x), static_cast<uint32_t>(y), static_cast<int32_t>(length()));
	}
	void centred(int32_t x, int32_t y, int32_t width) {
		surface()->Surface::draw_text_centered(text(), static_cast<uint32_t>(x), static_cast<uint32_t>(y), static_cast<uint32_t>(width), static_cast<int32_t>(length()));
	}
	void in_rect(UiRect* rect) {
		surface()->Surface::draw_text_in_rect(text(), static_cast<Clip*>(rect), static_cast<int32_t>(length()));
	}
	void in(int32_t x, int32_t y, int32_t w, int32_t h) {
		surface()->Surface::draw_text_in(text(), static_cast<uint32_t>(x), static_cast<uint32_t>(y), static_cast<uint32_t>(w), static_cast<uint32_t>(h), static_cast<int32_t>(length()));
	}
	void sprite(Sprite* s, int32_t x, int32_t y) {
		s->draw(surface(), static_cast<uint32_t>(x), static_cast<uint32_t>(y), nullptr);
	}
	void fill(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t colour) const {
		static_cast<civ3::Form*>(self)->Form::fill_rect(static_cast<uint32_t>(x), static_cast<uint32_t>(y), static_cast<uint32_t>(w), static_cast<uint32_t>(h), colour);
	}
	bool hosts() const { return static_cast<uint8_t>(civ3::net::is_multiplayer_host()) != 0; }
	int32_t width(const char* s) {
		return static_cast<int32_t>(surface()->Surface::text_width(s));
	}
	void fit(int32_t room) {
		const auto fits = [&] {
			const int32_t left = room - width(::civ3::source_literals::str_ellipsis.ptr());
			return width(text()) <= left;
		};
		if (fits()) return;
		if (!fits()) {
			do self->text.data()[static_cast<int32_t>(length()) - 1] = 0;
			while (!fits());
		}
		self->text.append(cstr::view((::civ3::source_literals::str_ellipsis.ptr())));
	}
	int32_t local_slot() const {
		if (!civ3::the_mp_object().unknown_1c) return civ3::the_main_screen().screen_player;
		for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k)
			if (mp_player::record(k)->id == civ3::net::layer_local_id()) return k;
		return 0;
	}
	// Non-zero screen_player check (vs > 0 in has_local_slot).
	bool found_local_slot() const {
		if (!civ3::the_mp_object().unknown_1c) return civ3::the_main_screen().screen_player != 0;
		for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k)
			if (mp_player::record(k)->id == civ3::net::layer_local_id()) return true;
		return false;
	}
	bool has_local_slot() const {
		if (!civ3::the_mp_object().unknown_1c) return civ3::the_main_screen().screen_player > 0;
		for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k)
			if (mp_player::record(k)->id == civ3::net::layer_local_id()) return k > 0;
		return false;
	}
};

int32_t game_type() { return mp_setup::the_mp_setup().game_type; }
bool offline() { return game_type() == 3 || game_type() == 4; }
bool human_leader() {
	return civ3::the_scenario().leader_count > 0 &&
	       civ3::the_scenario().first_human_player > -1;
}

} // namespace

} // namespace civ3::ui

// Its drawing (civ3/ui/mp_setup_draw.cpp): the paint (slot 0x58 of
// mp_session_vtable, 0x00486990): the frame, the settings as the host or
// the others see them, and the messages; the frame (0x00486a70): the
// background, the titles and headings, the game's name, the buttons'
// texts, the local row's mark and the other hosts', the rules and the
// players' numbers; the players' numbers (0x0048a500); the rules' list,
// five rows of it from the scroll bar's place (0x0048a820); and the
// messages, the newest at the foot (0x00492df0).
void civ3::MpSession::paint() {
	MpSession* self = this;
	ui::Draw d{self};
	d.style(ui::black);
	self->draw_session_frame();
	d.font(0xe);
	if (!d.hosts() || mp_player::record(d.local_slot())->ready) self->draw_settings();
	else self->draw_host_settings();
	self->draw_messages();
}

void civ3::MpSession::draw_session_frame() {
	MpSession* self = this;
	ui::Draw d{self};
	self->background.draw(self ? d.surface() : nullptr, 0, 0, nullptr);
	d.style(ui::black);
	d.font(0x18);
	d.set_text(d.label(0x3c8));
	d.spread();
	d.centred(0, 0x19, 0x400);
	d.font(0x14);
	const struct {
		uint32_t label;
		int32_t x, y;
	} headings[] = {{0x1fc, 0x28, 0x4e}, {0x1c4, 0x17e, 0x4e}, {0x160, 0x17e, 0x1b5}, {0x15c, 0x17e, 0x24f}};
	for (const auto& h : headings) {
		d.set_text(d.label(h.label));
		d.spread();
		d.text_at(h.x, h.y);
	}
	d.font(0x10);
	d.style(ui::plain);
	for (int32_t k = 0; k < 11; ++k) {
		d.set_text(d.label(0x200 + 4 * static_cast<uint32_t>(k)));
		d.text_at(0x2c, 0x99 + 0x2d * k);
	}
	d.set_text(d.label(0x3cc));
	d.text_at(0x17e, 0x67);
	d.set_text(d.label(0x720));
	d.text_at(0x2ae, 0x67);
	if (!ui::offline()) {
		d.set_text(d.label(0x54));
		d.font(0xa);
		d.centred(0x3c9, 0x69, 0x18);
	}
	d.style(d.hosts() && self->unknown_6210f ? ui::lit : ui::plain);
	d.font(0x10);
	d.set_text(mp_setup::the_mp_setup().session_address.ptr());
	d.fit(0x10a);
	d.centred(0x2e, 0x7b, 0x10a);
	d.style(ui::plain);
	if (d.hosts()) {
		if (self->unknown_62101) d.style(ui::lit);
		d.set_text(d.label(0x188));
		d.in_rect(&self->unknown_rects[1]);
	}
	if (!self->from_save) {
		d.style(ui::plain);
		if (self->unknown_62102) d.style(ui::lit);
		d.set_text(d.label(0x7f0));
		d.in_rect(&self->unknown_rects[0]);
	}
	d.style(ui::black);
	if (!ui::offline()) {
		UiRect* own = &self->own_row;
		if (self->unknown_62100) {
			if (d.has_local_slot() && !civ3::get_rect(own).empty()) {
				d.fill(own->left - 2, own->top - 2, own->right - own->left + 4, own->bottom - own->top + 4, ui::mark);
			}
			d.sprite(&self->unknown_sprites_25898[1], own->left, own->top);
		}
		for (int32_t k = 1; k <= 8; ++k) {
			mp_player::Record* record = mp_player::record(k);
			if (k == d.local_slot() && self->unknown_62100) continue;
			if (record->kind != mp_player::remote) continue;
			if (k == d.local_slot() && !civ3::get_rect(own).empty())
				d.fill(0x3c7, 0x79 + MpSession::row_height * (k - 1) - 2, own->right - own->left + 4,
				       own->bottom - own->top + 4, ui::mark);
			d.sprite(record->ready ? &self->unknown_sprites_25898[2] : &self->unknown_sprites_25898[0], 0x3c9,
			         0x79 + MpSession::row_height * (k - 1));
		}
	}
	self->draw_rules();
	if (ui::human_leader() || (!ui::offline() && self->from_save)) self->draw_numbers();
	d.style(ui::black);
}

void civ3::MpSession::draw_numbers() {
	MpSession* self = this;
	ui::Draw d{self};
	if (d.has_local_slot()) {
		UiRect* r = &self->number_spots[d.local_slot() - 1];
		const int32_t left = r->left - 2, top = r->top - 2, right = r->right + 2, bottom = r->bottom + 2;
		d.fill(left, top, right - left + 2, bottom - top + 1, ui::mark);
	}
	// Original loops 0..8 (past the 8 rows into the following words).
	for (int32_t k = 0; k < 9; ++k) {
		mp_player::Record* record = mp_player::record(k + 1);
		UiRect* r = &self->number_spots[k];
		const int32_t kind = record->kind;
		bool shown = kind == mp_player::remote ||
		             ((kind == mp_player::ai || kind == mp_player::person) && ui::offline());
		if (!shown && (self->from_save || ui::human_leader())) shown = kind == mp_player::ai;
		if (!shown) continue;
		d.style(ui::black);
		const int32_t local = d.local_slot();
		const bool lit_row = (k == local - 1 && self->unknown_62103) || k == self->unknown_73f50;
		d.sprite(lit_row ? &self->unknown_sprites_2591c[1] : &self->unknown_sprites_2591c[0], r->left, r->top);
		self->text[0] = 0;
		crt::write_decimal(d.text(), record->player);
		d.in_rect(r);
	}
}

void civ3::MpSession::draw_rules() {
	MpSession* self = this;
	ui::Draw d{self};
	d.font(0xe);
	biq::GameSetup* setup = &civ3::the_scenario().game_setup;
	for (int32_t k = 0; k < 18; ++k) {
		const uint32_t rule = static_cast<uint32_t>(::civ3::source_literals::mp_setup_rules.get()[k]);
		const int32_t row = k % 9 - self->rules_scroll;
		// Editable if scenario allows or tournament mode, never random-victory (0x20000) or saves.
		bool editable;
		if (setup->default_victory_conditions != 0) editable = setup->use_default_rules != 0 || (rule & 0x1001f);
		else editable = setup->use_default_rules != 0 && (rule & 0x6ffe0);
		if (!editable) editable = mp_setup::the_mp_setup().game_kind == 3;
		if (editable && rule == 0x20000) editable = false;
		if (the_mp_session().from_save) editable = false;
		if (row < 0 || row >= 5) continue;
		const int32_t y = 0x1d3 + 23 * (row % 5);
		const int32_t x = k < 9 ? 0x17e : 0x2a0;
		Sprite* box = nullptr;
		if (mp_setup::the_mp_setup().rules & rule) {
			d.style(ui::checked);
			box = &check_box_sprites()[2];
		} else if (self->unknown_73f44 == k) {
			d.style(ui::lit);
			box = &check_box_sprites()[1];
		} else {
			d.style(ui::black);
			box = &check_box_sprites()[0];
		}
		if (editable) box->draw(d.surface(), static_cast<uint32_t>(x), static_cast<uint32_t>(y), nullptr);
		d.set_text(d.label(0x89c + 4 * static_cast<uint32_t>(k)));
		d.text_at(x + 0x14, y);
	}
	d.font(0x10);
}

namespace civ3::ui {

namespace {

bool in_game(Player* p) {
	return (the_game().player_bits >> (static_cast<uint32_t>(p->id) & 31)) & 1;
}

biq::Leader* scenario_leader(int32_t k) {
	return civ3::the_scenario().leaders + k;
}

void add_civilization(Draw& d, int32_t civ) {
	if (human_leader()) {
		for (int32_t i = 0; i < civ3::the_scenario().leader_count; ++i) {
			biq::Leader* l = scenario_leader(i);
			if (l->civ == civ && l->human == 0) d.append(d.label(0xd80));
		}
	}
	d.append(const_cast<char*>(civ3::scenario::civilization(civ3::game_state, civ)->get_name()));
}

// Blinking waiting indicator (3s period).
char* waiting(Draw& d) {
	return d.label(platform::timer::milliseconds() % 6000 < 3000 ? 0x10 : 0);
}

} // namespace

} // namespace civ3::ui

void civ3::MpSession::draw_host_settings() {
	MpSession* self = this;
	ui::Draw d{self, 0x38};
	mp_setup::MpSetup* game = &mp_setup::the_mp_setup();
	auto& settings = self->settings;
	auto& players = self->players;
	auto& civs = self->civs;
	const auto close = [&](MpSetupSlot* s) { s->close_field(); };
	const auto select = [&](MpSetupSlot* s, int32_t id) { static_cast<civ3::Picker*>(s)->select(id); };
	const auto reset = [&](MpSetupSlot* s) { static_cast<civ3::Picker*>(s)->reset(); };
	const auto reset_shown = [&](MpSetupSlot* s) {
		if (s->enabled) reset(s);
	};
	d.font(0xe);
	if ((civ3::the_scenario().sections_loaded[1] == 0 || self->unknown_ccd) && !self->from_save) {
		select(&settings[3], game->world_size);
		select(&settings[4], game->barbarians + 1);
		select(&settings[5], game->landmass);
		select(&settings[6], game->ocean_coverage);
		select(&settings[7], game->aridity);
		select(&settings[8], game->temperature);
		select(&settings[9], game->age);
		select(&settings[10], game->difficulty);
		for (uint32_t k = 3; k <= 10; ++k) reset_shown(&settings[k]);
	} else {
		for (uint32_t k = 3; k <= 10; ++k) close(&settings[k]);
		for (int32_t k = 3; k <= 10; ++k) {
			uint32_t label = 0x1c0;
			if (k == 4) {
				const int32_t barbarians = civ3::the_map().world.chosen_barbarian_activity;
				label = barbarians == 4 ? 0x884 : 0x81c + 4 * static_cast<uint32_t>(barbarians);
			}
			d.set_text(d.label(label));
			d.centred(0x2c, 0x137 + 0x2d * (k - 3), 0xfb);
		}
	}
	select(&settings[0], game->game_type);
	reset_shown(&settings[0]);
	select(&settings[1], game->game_kind);
	reset_shown(&settings[1]);
	select(&settings[2], game->turn_timer);
	reset_shown(&settings[2]);
	if (!ui::offline()) {
		d.set_text(d.label(0x58));
		d.font(0xa);
		d.style(ui::plain);
		d.centred(0x3a7, 0x69, 0x18);
		d.font(0xe);
		d.style(ui::black);
	}
	if (self->from_save) {
		for (int32_t k = 0; k < 8; ++k) {
			mp_player::Record* r = mp_player::record(k + 1);
			Player* row = player(civ3::game_state, k + 1);
			const int32_t y = 0x7e + 0x23 * k;
			if (!ui::offline()) {
				if (r->kind == mp_player::remote) close(&players[k]);
				else if (ui::in_game(row)) reset(&players[k]);
				else close(&players[k]);
			} else {
				close(&players[k]);
				if (ui::in_game(row)) {
					d.clear();
					if (!self->ready[k + 1] && r->kind == mp_player::remote && k != 0) {
						d.style(ui::mark);
						d.append(waiting(d));
					} else {
						d.append(row->leader_name(civ3::game_state));
					}
					d.in(0x17e, y, 0x125, 0xc);
					d.style(ui::black);
				}
			}
			close(&civs[k]);
			const auto civ_text = [&] {
				d.clear();
				const int32_t race = player(civ3::game_state, r->player)->race;
				if (race > 0) add_civilization(d, race);
				d.in(0x2ae, y, 0xd2, 0xc);
			};
			const int32_t kind = r->kind;
			if (kind == mp_player::remote || kind == mp_player::ai) {
				if (!ui::offline()) {
					d.clear();
					// Reassign out-of-game player to first active player (original writes owes_record[p]).
					if (!ui::in_game(player(civ3::game_state, r->player))) {
						for (int32_t p = 1; p < 32; ++p) {
							if (!civ3::players::in_game(civ3::game_state, player(civ3::game_state, p))) continue;
							r->player = p;
							self->owes_record[p] = 1;
							break;
						}
					}
					if (!self->ready[k + 1] && k != 0) {
						d.style(ui::mark);
						d.append(waiting(d));
					} else {
						d.append(player(civ3::game_state, r->player)->leader_name(civ3::game_state));
						d.fit(0xfb);
					}
					d.in(0x17e, y, 0x125, 0xc);
					d.style(ui::black);
				}
				civ_text();
			} else if (ui::offline() && ui::in_game(player(civ3::game_state, r->player))) {
				civ_text();
			}
		}
		return;
	}
	for (int32_t k = 0; k < 8; ++k) {
		mp_player::Record* r = mp_player::record(k + 1);
		const int32_t y = 0x7e + 0x23 * k;
		MpSetupSlot* civ_slot = &civs[k];
		const auto civ_text = [&](int32_t civ, bool none_shown) {
			close(civ_slot);
			d.clear();
			if (civ >= civ3::the_scenario().civilization_count) d.append(d.label(0x884));
			else if (none_shown ? civ <= 0 : civ == -1) d.append(d.label(0x1e0));
			else if (civ > 0) add_civilization(d, civ);
			d.in(0x2ae, y, 0xd2, 0xc);
		};
		const auto random = [&] {
			int32_t civ = r->civ;
			if (civ == -3 || civ == -2) {
				civ = civ3::the_scenario().civilization_count;
				r->civ = civ;
			}
			return civ;
		};
		const auto leader_random = [&] { return ui::scenario_leader(r->player - 1)->civ == -3; };
		if (r->kind == mp_player::remote && self->joined[k + 1]) {
			close(&players[k]);
			d.clear();
			bool named = d.found_local_slot() && self->joined[d.local_slot()];
			if (named) {
				d.append(r->name.ptr());
				d.fit(0xfb);
			} else {
				d.append(d.label(0x14));
			}
			d.in(0x17e, y, 0x125, 0xc);
			if (k != 0) {
				close(civ_slot);
				d.clear();
				const int32_t civ = r->civ;
				if (civ <= 0) continue;
				if (civ >= civ3::the_scenario().civilization_count) d.append(d.label(0x884));
				else add_civilization(d, civ);
				d.in(0x2ae, y, 0xd2, 0xc);
			} else if (ui::human_leader()) {
				if (leader_random()) {
					if (r->civ < 0) r->civ = civ3::the_scenario().civilization_count;
					select(civ_slot, r->civ);
					reset(civ_slot);
				} else {
					civ_text(random(), true);
				}
			} else {
				if (r->civ <= 0) r->civ = civ3::the_scenario().civilization_count;
				select(civ_slot, r->civ);
				reset(civ_slot);
			}
			continue;
		}
		const int32_t kind = r->kind;
		select(&players[k], kind);
		reset(&players[k]);
		if (kind != mp_player::ai && kind != mp_player::person) {
			if (ui::human_leader()) {
				close(civ_slot);
			} else {
				if (r->civ <= 0) r->civ = civ3::the_scenario().civilization_count;
				select(civ_slot, r->civ);
				reset(civ_slot);
			}
			continue;
		}
		if (r->civ <= 0) r->civ = civ3::the_scenario().civilization_count;
		if (ui::human_leader() && !leader_random()) {
			civ_text(random(), false);
		} else {
			select(civ_slot, r->civ);
			reset(civ_slot);
		}
	}
}

void civ3::MpSession::draw_settings() {
	MpSession* self = this;
	ui::Draw d{self, 0x30};
	mp_setup::MpSetup* game = &mp_setup::the_mp_setup();
	auto& settings = self->settings;
	auto& players = self->players;
	auto& civs = self->civs;
	const auto close = [&](MpSetupSlot* s) { s->close_field(); };
	const auto select = [&](MpSetupSlot* s, int32_t id) { static_cast<civ3::Picker*>(s)->select(id); };
	const auto reset = [&](MpSetupSlot* s) { static_cast<civ3::Picker*>(s)->reset(); };
	for (uint32_t k = 0; k < 11; ++k) close(&settings[k]);
	d.font(0xe);
	const auto setting = [&](char* text, int32_t y) {
		d.set_text(text);
		d.centred(0x2c, y, 0xfb);
	};
	setting(d.label(0x1e8 + 4 * static_cast<uint32_t>(game->game_type)), 0xb0);
	setting(d.label(0x198 + 4 * static_cast<uint32_t>(game->game_kind)), 0xdd);
	const int32_t timer = game->turn_timer;
	setting(d.label(timer == -1 || timer == 3 ? 0x1e0 : 0xc4 + 4 * static_cast<uint32_t>(timer)), 0x10a);
	const auto fixed = [&] {
		return (civ3::the_scenario().sections_loaded[1] != 0 && !self->unknown_ccd) || self->from_save;
	};
	const auto chosen = [&](int32_t value, uint32_t names) { return d.label(value == 3 ? 0x884 : names + 4 * static_cast<uint32_t>(value)); };
	if (fixed()) {
		setting(d.label(0x1c0), 0x137);
	} else {
		const int32_t size = game->world_size;
		setting(size == 5 ? d.label(0x884)
		                  : (civ3::the_scenario().world_sizes + size)
		                        ->name
		                        .ptr(),
		        0x137);
	}
	const int32_t barbarians = fixed() ? civ3::the_map().world.chosen_barbarian_activity : game->barbarians;
	setting(d.label(barbarians == 4 ? 0x884 : 0x81c + 4 * static_cast<uint32_t>(barbarians)), 0x164);
	setting(fixed() ? d.label(0x1c0) : d.label(game->landmass == 3 ? 0x884 : 0x844 - 4 * static_cast<uint32_t>(game->landmass)), 0x191);
	setting(fixed() ? d.label(0x1c0) : chosen(game->ocean_coverage, 0x830), 0x1be);
	setting(fixed() ? d.label(0x1c0) : chosen(game->aridity, 0x84c), 0x1eb);
	setting(fixed() ? d.label(0x1c0) : d.label(game->temperature == 3 ? 0x884 : 0x864 - 4 * static_cast<uint32_t>(game->temperature)), 0x218);
	setting(fixed() ? d.label(0x1c0) : chosen(game->age, 0x86c), 0x245);
	setting(fixed() ? d.label(0x1c0)
	                : (civ3::the_scenario().difficulties + game->difficulty)
	                      ->name
	                      .ptr(),
	        0x272);
	if (ui::offline()) {
		for (int32_t k = 0; k < 8; ++k) {
			mp_player::Record* r = mp_player::record(k + 1);
			Player* row = player(civ3::game_state, k + 1);
			const int32_t y = 0x7e + 0x23 * k;
			close(&players[k]);
			close(&civs[k]);
			d.clear();
			const bool loaded = self->from_save;
			if (loaded && ui::in_game(row)) {
				if (!self->ready[k + 1] && r->kind == mp_player::remote && k != 0) {
					d.append(row->leader_name(civ3::game_state));
				} else {
					d.style(ui::mark);
					d.append(waiting(d));
				}
			} else {
				const int32_t kind = r->kind;
				if (kind == mp_player::person || kind == mp_player::remote) {
					d.append(r->name.ptr());
					d.fit(0xfb);
				} else if (kind == mp_player::ai) {
					d.append(d.label(0x1e4));
				} else if (kind == mp_player::closed) {
					d.append(d.label(0x190));
				} else if (!loaded) {
					d.append(d.label(0x18c));
				}
			}
			d.in(0x17e, y, 0xfb, 0xc);
			d.style(ui::black);
			d.clear();
			if (self->from_save && ui::in_game(row) && row->id != 0) {
				add_civilization(d, row->race);
			} else {
				const int32_t civ = r->civ;
				if (civ >= civ3::the_scenario().civilization_count) d.append(d.label(0x884));
				else if (civ > 0) add_civilization(d, civ);
			}
			d.in(0x2ae, y, 0xd2, 0xc);
		}
		return;
	}
	if (self->from_save) {
		for (int32_t k = 0; k < 8; ++k) {
			mp_player::Record* r = mp_player::record(k + 1);
			const int32_t y = 0x7e + 0x23 * k;
			close(&players[k]);
			close(&civs[k]);
			const int32_t kind = r->kind;
			if (kind != mp_player::remote && kind != mp_player::ai) continue;
			d.clear();
			if (!ui::in_game(player(civ3::game_state, r->player))) {
				for (int32_t p = 1; p < 32; ++p) {
					if (!civ3::players::in_game(civ3::game_state, player(civ3::game_state, p))) continue;
					r->player = p;
					self->owes_record[p] = 1;
					break;
				}
			}
			if (!self->ready[k + 1] && r->kind != mp_player::ai && k != 0) {
				d.style(ui::mark);
				d.append(waiting(d));
			} else {
				d.append(player(civ3::game_state, r->player)->leader_name(civ3::game_state));
			}
			d.in(0x17e, y, 0x125, 0xc);
			d.style(ui::black);
			d.clear();
			const int32_t race = player(civ3::game_state, r->player)->race;
			if (race > 0) add_civilization(d, race);
			d.in(0x2ae, y, 0xd2, 0xc);
		}
		return;
	}
	for (int32_t k = 0; k < 8; ++k) {
		mp_player::Record* r = mp_player::record(k + 1);
		const int32_t y = 0x7e + 0x23 * k;
		MpSetupSlot* civ_slot = &civs[k];
		close(&players[k]);
		d.clear();
		// Original reads an unset local when !human_leader(); use r.civ() instead.
		const auto civ_text = [&] {
			int32_t shown = r->civ;
			if (ui::human_leader() && (shown == -3 || shown == -2)) {
				shown = civ3::the_scenario().civilization_count;
				r->civ = shown;
			}
			d.clear();
			const int32_t civ = r->civ;
			if (civ >= civ3::the_scenario().civilization_count) d.append(d.label(0x884));
			else if (shown == -1) d.append(d.label(0x1e0));
			else if (civ > 0) add_civilization(d, civ);
			d.in(0x2ae, y, 0xd2, 0xc);
		};
		const int32_t kind = r->kind;
		if (kind != mp_player::remote) {
			d.append(d.label(kind == mp_player::open ? 0x18c : kind == mp_player::closed ? 0x190 : 0x1e4));
			d.in(0x17e, y, 0x125, 0xc);
			close(civ_slot);
			if (r->kind == mp_player::ai) civ_text();
			continue;
		}
		if (self->joined[k + 1] && d.has_local_slot() && self->joined[d.local_slot()]) {
			d.append(r->name.ptr());
			d.fit(0xfb);
		} else {
			d.append(d.label(0x14));
		}
		d.in(0x17e, y, 0x125, 0xc);
		if ((d.found_local_slot() && k + 1 != d.local_slot()) || mp_player::record(d.local_slot())->ready) {
			close(civ_slot);
			civ_text();
		} else if (ui::human_leader() && ui::scenario_leader(r->player - 1)->civ != -3) {
			close(civ_slot);
			civ_text();
		} else {
			if (r->civ < 0) r->civ = civ3::the_scenario().civilization_count;
			select(civ_slot, r->civ);
			reset(civ_slot);
		}
	}
}

void civ3::MpSession::draw_messages() {
	MpSession* self = this;
	constexpr uint32_t depth = 0x34;

	UiRect clip_storage{};
	UiRect saved_storage{};
	UiRect* saved = &saved_storage, *clip = &clip_storage;
	ui::Draw d{self, depth};
	Surface* surface = static_cast<Surface*>(self);
	if (engine::WindowSurface* jgl = static_cast<engine::WindowSurface*>(surface->jgl_surface)) jgl->get_clip(saved);
	static_cast<::civ3::Window*>(&self->chat_field)->refresh();
	DrawingFont* f2 = civ3::ui::font_get(0x10, 2);
	DrawingFont* f1 = civ3::ui::font_get(0x10, 1);
	DrawingFont* f0 = civ3::ui::font_get(0x10, 0);
	surface->Surface::set_font(f0, f1, f2, nullptr);
	const auto ring = [](int32_t v) { return v % 256; };
	const int32_t last = self->last_message;
	const int32_t shown = ring(last - self->first_message + 0x100);
	int32_t k = ring(self->messages_scroll - shown + last + 0xff);
	if (self->messages[k].empty()) return;
	const auto line = [&] { return static_cast<int32_t>(surface->Surface::line_height()); };
	const int32_t five = 5 * line();
	const int32_t top = 0x2c0 - 5 * line();
	clip->left = 0x17e;
	clip->top = top;
	clip->right = 0x3c2;
	clip->bottom = top + five;
	surface->Surface::set_clip(static_cast<civ3::Clip*>(clip));
	const auto colour = [&](int32_t m) {
		const int32_t own = self->message_colors[m];
		d.style(own ? static_cast<uint32_t>(own) : ui::message);
	};
	const auto draw = [&](int32_t m, int32_t y) {
		return static_cast<int32_t>(surface->Surface::draw_wrapped_at(self->messages[m].ptr(), 0x17e, y, 0x244));
	};
	const auto restore = [&] { surface->Surface::set_clip(static_cast<civ3::Clip*>(saved)); };
	int32_t& lines = self->message_lines[k];
	if (lines == -1) {
		// Unmeasured message: draw on last line and count overflow lines.
		colour(k);
		const int32_t bottom = draw(k, 0x2c0 - line());
		if (bottom > 0x2c0) {
			const int32_t over = line() + bottom - 0x2c0;
			lines = over / line();
			self->redraw = 1;
			restore();
			return;
		}
		lines = 1;
	} else {
		colour(k);
		draw(k, 0x2c0 - line() * lines);
	}
	int32_t y = 0x2c0 - line() * lines;
	while (y > 0x266) {
		k = k - 1 == -1 ? 0xff : k - 1;
		if (self->message_lines[k] == -1) break;
		colour(k);
		draw(k, y - line() * self->message_lines[k]);
		y -= line() * self->message_lines[k];
	}
	restore();
}

