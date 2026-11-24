// The setup screen's drawing (civ3/include/civ3/ui/mp_setup_screen.h): its
// frame and titles, the game's name, the players' marks and numbers, the
// rules' list and the messages. Its colours are RGB555's, which the
// original picks after asking jgl (IsRGB565, civ3/include/civ3/engine/pcx.h).

#include "civ3/ui/front_end.h"
#include "civ3/engine/native/window_helpers.h"
#include "civ3/ui/native/ui_styles.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/text_flow.h"
#include "civ3/engine/native/text_markup.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/native/text_helpers.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/ui/native/picker.h"
#include "civ3/guest/bytes.h"
#include "civ3/engine/files.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/labels.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/frame.h"
#include "civ3/game/scenario.h"
#include "civ3/net/layer.h"
#include "civ3/source_literals.h"
#include "civ3/ui/source_literals.h"
#include "civ3/ui/mp_setup_screen.h"

#include <cstring>

#include "platform/guest_rect.h"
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
#include "civ3/guest/override.h"


namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// The colours, RGB555's of the original's pairs.
constexpr uint32_t black = 0x80000000, plain = 0x80007ff9, lit = 0x80005960, mark = 0x80007c00, checked = 0x8000039e,
                   message = 0x80007fd9;

struct Draw {
	rc::Cpu& c;
	MpSession self;
	uint32_t depth = 0;

	uint32_t surface() const { return self.form().surface().addr; }
	uint32_t label(uint32_t offset) const {
		return civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
			civ3::StringPool(c, civ3::the_text_buffer(c).addr), civ3::text_labels(c)[(offset) / 4].get()).addr;
	}
	// The screen's text made `text`, as the originals' inlined strcpy.
	uint32_t set_text(uint32_t text) const {
		self.text().bytes()[0] = 0;
		::civ3::Bytes(c, self.text().addr).strcpy(::civ3::Bytes(c, text));
		return self.text().addr;
	}
	uint32_t text() const { return self.text().addr; }
	void clear() const { self.text().bytes()[0] = 0; }
	// `s` added to the screen's text, as the originals' inlined strcat.
	void append(uint32_t s) const { ::civ3::Bytes(c, text() + length()).strcpy(::civ3::Bytes(c, s)); }
	uint32_t length() const { return static_cast<uint32_t>(::civ3::Bytes(c, text()).str().size()); }
	void font(int32_t size) const {
		const uint32_t f = civ3::ui::font_get_at(c, depth, size, 0, 0).addr;
		civ3::direct_at<civ3::engine::surface_set_font>(c, depth, civ3::Surface(c, surface()),
			civ3::DrawingFont(c, f), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0));
	}
	void style(uint32_t colour) const { civ3::direct_at<civ3::engine::surface_set_style0>(c, depth,
		civ3::Surface(c, surface()), colour, ~0u, 2, 2); }
	void spread() const { civ3::direct_at<civ3::engine::text_spread>(c, depth, text(), 0x104, 0x20, 2); }
	void text_at(int32_t x, int32_t y) const {
		civ3::direct_at<civ3::engine::surface_draw_text>(c, depth, civ3::Surface(c, surface()), text(), u32(x),
			u32(y), static_cast<int32_t>(length()));
	}
	void centred(int32_t x, int32_t y, int32_t width) const {
		civ3::direct_at<civ3::engine::surface_draw_text_centered>(c, depth, civ3::Surface(c, surface()), text(),
			u32(x), u32(y), u32(width), static_cast<int32_t>(length()));
	}
	void in_rect(uint32_t rect) const {
		civ3::direct_at<civ3::engine::surface_draw_text_in_rect>(c, depth, civ3::Surface(c, surface()), text(),
			civ3::Clip(c, rect), static_cast<int32_t>(length()));
	}
	void in(int32_t x, int32_t y, int32_t w, int32_t h) const {
		civ3::direct_at<civ3::engine::surface_draw_text_in>(c, depth, civ3::Surface(c, surface()), text(), u32(x),
			u32(y), u32(w), u32(h), static_cast<int32_t>(length()));
	}
	void sprite(const Sprite& s, int32_t x, int32_t y) const {
		civ3::direct_at<civ3::engine::sprite_draw>(c, depth, civ3::Sprite(c, s.addr), civ3::Surface(c, surface()),
			u32(x), u32(y), civ3::Palette(c, 0));
	}
	void fill(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t colour) const {
		civ3::direct_at<civ3::engine::window_fill_rect>(c, depth, civ3::Form(c, self.addr), u32(x), u32(y), u32(w),
			u32(h), colour);
	}
	bool hosts() const { return static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer_host>(c, depth)) != 0; }
	int32_t width(uint32_t s) const {
		return static_cast<int32_t>(civ3::direct_at<civ3::engine::surface_text_width>(c, depth,
			civ3::Surface(c, surface()), s));
	}
	// The text cut to fit `room` pixels with the ellipsis after it, as the
	// originals inline it: measured twice before the first cut.
	void fit(int32_t room) const {
		const auto fits = [&] {
			const int32_t left = room - width(::civ3::source_literals::str_ellipsis.ptr().addr);
			return width(text()) <= left;
		};
		if (fits()) return;
		if (!fits()) {
			do self.text().bytes()[length() - 1] = 0;
			while (!fits());
		}
		::civ3::Bytes(c, text() + length()).strcpy(::civ3::Bytes(c, ::civ3::source_literals::str_ellipsis.ptr().addr));
	}
	// The local machine's record (1 to 8), as mp_local_player_slot finds
	// it, inlined: the screen player where the network object does not
	// match machines by their ids, else the record of this machine's id, or
	// 0.
	int32_t local_slot() const {
		if (!civ3::the_mp_object(c).unknown_1c()) return civ3::the_main_screen(c).screen_player();
		for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k)
			if (mp_player::record(c, k).id() == civ3::direct_at<civ3::net::layer_local_id>(c, depth)) return k;
		return 0;
	}
	// Whether a local record is found, as the host settings' first search
	// stops: the screen player's is one where it is not 0.
	bool found_local_slot() const {
		if (!civ3::the_mp_object(c).unknown_1c()) return civ3::the_main_screen(c).screen_player() != 0;
		for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k)
			if (mp_player::record(c, k).id() == civ3::direct_at<civ3::net::layer_local_id>(c, depth)) return true;
		return false;
	}
	// Whether a local record is found, as the originals' first search
	// stops: the screen player's is one where it is positive.
	bool has_local_slot() const {
		if (!civ3::the_mp_object(c).unknown_1c()) return civ3::the_main_screen(c).screen_player() > 0;
		for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k)
			if (mp_player::record(c, k).id() == civ3::direct_at<civ3::net::layer_local_id>(c, depth)) return k > 0;
		return false;
	}
};

int32_t game_type(const rc::Cpu& c) { return mp_setup::the_mp_setup(c).game_type(); }
bool offline(const rc::Cpu& c) { return game_type(c) == 3 || game_type(c) == 4; }
bool human_leader(const rc::Cpu& c) {
	return civ3::the_scenario(c).leader_count() > 0 &&
	       civ3::the_scenario(c).first_human_player() > -1;
}

} // namespace

void mp_session_draw(rc::Cpu& c, MpSession self) {
	const Draw d{c, self};
	d.style(black);
	direct<mp_session_draw_frame>(c, self);
	d.font(0xe);
	if (!d.hosts() || mp_player::record(c, d.local_slot()).ready()) direct<mp_session_draw_settings>(c, self);
	else direct<mp_session_draw_host_settings>(c, self);
	direct<mp_session_draw_messages>(c, self);
}

void mp_session_draw_frame(rc::Cpu& c, MpSession self) {
	const Draw d{c, self};
	civ3::direct_at<civ3::engine::sprite_draw>(c, 0, civ3::Sprite(c, self.background().addr),
		civ3::Surface(c, self.addr ? d.surface() : 0), 0, 0, civ3::Palette(c, 0));
	d.style(black);
	// The title and the parts' headings, spread out.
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
	// The settings' names, the players' and the civilizations' headings.
	d.font(0x10);
	d.style(plain);
	for (int32_t k = 0; k < 11; ++k) {
		d.set_text(d.label(0x200 + 4 * u32(k)));
		d.text_at(0x2c, 0x99 + 0x2d * k);
	}
	d.set_text(d.label(0x3cc));
	d.text_at(0x17e, 0x67);
	d.set_text(d.label(0x720));
	d.text_at(0x2ae, 0x67);
	if (!offline(c)) {
		d.set_text(d.label(0x54));
		d.font(0xa);
		d.centred(0x3c9, 0x69, 0x18);
	}
	// The game's name, cut to fit.
	d.style(d.hosts() && self.unknown_6210f() ? lit : plain);
	d.font(0x10);
	d.set_text(mp_setup::the_mp_setup(c).session_address().addr);
	d.fit(0x10a);
	d.centred(0x2e, 0x7b, 0x10a);
	d.style(plain);
	if (d.hosts()) {
		if (self.unknown_62101()) d.style(lit);
		d.set_text(d.label(0x188));
		d.in_rect(self.unknown_rects()[1].addr);
	}
	if (!self.unknown_ccc()) {
		d.style(plain);
		if (self.unknown_62102()) d.style(lit);
		d.set_text(d.label(0x7f0));
		d.in_rect(self.unknown_rects()[0].addr);
	}
	d.style(black);
	if (!offline(c)) {
		const UiRect own = self.own_row();
		if (self.unknown_62100()) {
			// The local row's mark, framed where the row is placed.
			if (d.has_local_slot() && !platform_at<platform::rect::empty>(c, 0, own.addr)) {
				d.fill(own.left() - 2, own.top() - 2, own.right() - own.left() + 4, own.bottom() - own.top() + 4, mark);
			}
			d.sprite(self.unknown_sprites_25898()[1], own.left(), own.top());
		}
		// The hosts' ready marks, at their rows (this machine's where the
		// mouse is not over it, framed).
		for (int32_t k = 1; k <= 8; ++k) {
			const mp_player::Record record = mp_player::record(c, k);
			if (k == d.local_slot() && self.unknown_62100()) continue;
			if (record.kind() != mp_player::remote) continue;
			if (k == d.local_slot() && !platform_at<platform::rect::empty>(c, 0, own.addr))
				d.fill(0x3c7, 0x79 + MpSession::row_height * (k - 1) - 2, own.right() - own.left() + 4,
				       own.bottom() - own.top() + 4, mark);
			d.sprite(record.ready() ? self.unknown_sprites_25898()[2] : self.unknown_sprites_25898()[0], 0x3c9,
			         0x79 + MpSession::row_height * (k - 1));
		}
	}
	direct<mp_session_draw_rules>(c, self);
	if (human_leader(c) || (!offline(c) && self.unknown_ccc())) direct<mp_session_draw_numbers>(c, self);
	d.style(black);
}

void mp_session_draw_numbers(rc::Cpu& c, MpSession self) {
	const Draw d{c, self};
	// The local row's spot framed (its record's row, 0x0048a584).
	if (d.has_local_slot()) {
		const UiRect r = self.number_spots()[u32(d.local_slot() - 1)];
		const int32_t left = r.left() - 2, top = r.top() - 2, right = r.right() + 2, bottom = r.bottom() + 2;
		d.fill(left, top, right - left + 2, bottom - top + 1, mark);
	}
	// Each slot's number (the record's player) where it plays: the host, or
	// a person or the AI in a hotseat or e-mail game, or the AI in a loaded
	// game or a scenario of human leaders. The original goes on past the
	// eight rows to a ninth, whose spot is the words after them (kept).
	for (int32_t k = 0; k < 9; ++k) {
		const mp_player::Record record = mp_player::record(c, k + 1);
		const UiRect r = self.number_spots()[u32(k)];
		const int32_t kind = record.kind();
		bool shown = kind == mp_player::remote ||
		             ((kind == mp_player::ai || kind == mp_player::person) && offline(c));
		if (!shown && (self.unknown_ccc() || human_leader(c))) shown = kind == mp_player::ai;
		if (!shown) continue;
		d.style(black);
		const int32_t local = d.local_slot();
		const bool lit_row = (k == local - 1 && self.unknown_62103()) || k == self.unknown_73f50();
		d.sprite(lit_row ? self.unknown_sprites_2591c()[1] : self.unknown_sprites_2591c()[0], r.left(), r.top());
		self.text().bytes()[0] = 0;
		crt::write_decimal(c, d.text(), record.player());
		d.in_rect(r.addr);
	}
}

void mp_session_draw_rules(rc::Cpu& c, MpSession self) {
	const Draw d{c, self};
	d.font(0xe);
	const biq::GameSetup setup = civ3::the_scenario(c).game_setup();
	for (int32_t k = 0; k < 18; ++k) {
		const uint32_t rule = static_cast<uint32_t>(::civ3::source_literals::mp_setup_rules.get()[u32(k)]);
		const int32_t row = k % 9 - self.rules_scroll();
		// Whether the host may change it: the rules the scenario leaves to
		// the player, or all in a tournament, but the random victory
		// location's (0x20000), and none in a scenario's mode.
		bool editable;
		if (setup.default_victory_conditions() != 0) editable = setup.use_default_rules() != 0 || (rule & 0x1001f);
		else editable = setup.use_default_rules() != 0 && (rule & 0x6ffe0);
		if (!editable) editable = mp_setup::the_mp_setup(c).game_kind() == 3;
		if (editable && rule == 0x20000) editable = false;
		if (the_mp_session(c).unknown_ccc()) editable = false;
		if (row < 0 || row >= 5) continue;
		const int32_t y = 0x1d3 + 23 * (row % 5);
		const int32_t x = k < 9 ? 0x17e : 0x2a0;
		uint32_t box;
		if (mp_setup::the_mp_setup(c).rules() & rule) {
			d.style(checked);
			box = check_box_sprites(c)[2].addr;
		} else if (self.unknown_73f44() == k) {
			d.style(lit);
			box = check_box_sprites(c)[1].addr;
		} else {
			d.style(black);
			box = check_box_sprites(c)[0].addr;
		}
		if (editable) civ3::direct_at<civ3::engine::sprite_draw>(c, 0, civ3::Sprite(c, box),
			civ3::Surface(c, d.surface()), u32(x), u32(y), civ3::Palette(c, 0));
		d.set_text(d.label(0x89c + 4 * u32(k)));
		d.text_at(x + 0x14, y);
	}
	d.font(0x10);
}

namespace {

// The game's players in the game (Game::player_bits), read each time.
bool in_game(const rc::Cpu& c, Player p) {
	return (the_game(c).player_bits() >> (static_cast<uint32_t>(p.id()) & 31)) & 1;
}

biq::Leader scenario_leader(const rc::Cpu& c, int32_t k) {
	return {c, civ3::the_scenario(c).leaders().get() + uint32_t{sizeof(biq::LeaderLayout)} * u32(k)};
}

biq::Civilization civilization(const rc::Cpu& c, int32_t civ) {
	return civ3::the_scenario(c).civilizations()[u32(civ)];
}

int32_t civ_count(const rc::Cpu& c) { return civ3::the_scenario(c).civilization_count(); }

// A civilization's name for a row, added to the screen's text: a mark
// (label 0xd80) for each of a scenario's human leaders of it, then its name.
void add_civilization(const Draw& d, int32_t civ) {
	rc::Cpu& c = d.c;
	if (human_leader(c)) {
		for (int32_t i = 0; i < civ3::the_scenario(c).leader_count(); ++i) {
			const biq::Leader l = scenario_leader(c, i);
			if (l.civ() == civ && l.human() == 0) d.append(d.label(0xd80));
		}
	}
	d.append(civilization(c, civ).get_name_at(c, d.depth).addr);
}

// A row's blinking mark of a player not yet joined: label 0x10 for 3 s,
// label 0 for the next 3.
uint32_t waiting(const Draw& d) {
	return d.label(platform_at<platform::timer::milliseconds>(d.c, d.depth) % 6000 < 3000 ? 0x10 : 0);
}

} // namespace

void mp_session_draw_host_settings(rc::Cpu& c, MpSession self) {
	const Draw d{c, self, 0x38};
	const mp_setup::MpSetup game = mp_setup::the_mp_setup(c);
	const Array<MpSetupSlot, 11> settings = self.settings();
	const Array<MpSetupSlot, 8> players = self.players();
	const Array<MpSetupSlot, 8> civs = self.civs();
	const auto close = [&](const MpSetupSlot& s) { civ3::direct_at<civ3::ui::picker_field_close>(c, d.depth,
		s.picker()); };
	const auto select = [&](const MpSetupSlot& s, int32_t id) { civ3::direct_at<civ3::ui::picker_select>(c, d.depth,
		civ3::Picker(c, s.addr), id); };
	const auto reset = [&](const MpSetupSlot& s) { civ3::direct_at<civ3::ui::picker_reset>(c, d.depth,
		civ3::Picker(c, s.addr)); };
	const auto reset_shown = [&](const MpSetupSlot& s) {
		if (s.picker().enabled()) reset(s);
	};
	d.font(0xe);
	// The map's settings: their pickers, or where a scenario's map is
	// loaded (and the game not one of its maps' [what: not known,
	// unknown_ccd]) or a saved game, their texts: the map's barbarians,
	// and label 0x1c0 for the others.
	if ((civ3::the_scenario(c).sections_loaded()[1].get() == 0 || self.unknown_ccd()) && !self.unknown_ccc()) {
		select(settings[3], game.world_size());
		select(settings[4], game.barbarians() + 1);
		select(settings[5], game.landmass());
		select(settings[6], game.ocean_coverage());
		select(settings[7], game.aridity());
		select(settings[8], game.temperature());
		select(settings[9], game.age());
		select(settings[10], game.difficulty());
		for (uint32_t k = 3; k <= 10; ++k) reset_shown(settings[k]);
	} else {
		for (uint32_t k = 3; k <= 10; ++k) close(settings[k]);
		for (int32_t k = 3; k <= 10; ++k) {
			uint32_t label = 0x1c0;
			if (k == 4) {
				const int32_t barbarians = civ3::the_map(c).world().chosen_barbarian_activity();
				label = barbarians == 4 ? 0x884 : 0x81c + 4 * u32(barbarians);
			}
			d.set_text(d.label(label));
			d.centred(0x2c, 0x137 + 0x2d * (k - 3), 0xfb);
		}
	}
	select(settings[0], game.game_type());
	reset_shown(settings[0]);
	select(settings[1], game.game_kind());
	reset_shown(settings[1]);
	select(settings[2], game.turn_timer());
	reset_shown(settings[2]);
	if (!offline(c)) {
		d.set_text(d.label(0x58));
		d.font(0xa);
		d.style(plain);
		d.centred(0x3a7, 0x69, 0x18);
		d.font(0xe);
		d.style(black);
	}
	if (self.unknown_ccc()) {
		// A saved game's players: the rows' players by their places, the
		// civilizations of the players the records play.
		for (int32_t k = 0; k < 8; ++k) {
			const mp_player::Record r = mp_player::record(c, k + 1);
			const Player row = player(c, u32(k + 1));
			const int32_t y = 0x7e + 0x23 * k;
			if (!offline(c)) {
				if (r.kind() == mp_player::remote) close(players[u32(k)]);
				else if (in_game(c, row)) reset(players[u32(k)]);
				else close(players[u32(k)]);
			} else {
				close(players[u32(k)]);
				if (in_game(c, row)) {
					d.clear();
					if (!self.unknown_73f9c()[u32(k + 1)] && r.kind() == mp_player::remote && k != 0) {
						d.style(mark);
						d.append(waiting(d));
					} else {
						d.append(civ3::direct_at<civ3::players::leader_name>(c, d.depth, civ3::Player(c, row.addr)).addr);
					}
					d.in(0x17e, y, 0x125, 0xc);
					d.style(black);
				}
			}
			close(civs[u32(k)]);
			const auto civ_text = [&] {
				d.clear();
				const int32_t race = player(c, u32(r.player())).race();
				if (race > 0) add_civilization(d, race);
				d.in(0x2ae, y, 0xd2, 0xc);
			};
			const int32_t kind = r.kind();
			if (kind == mp_player::remote || kind == mp_player::ai) {
				if (!offline(c)) {
					d.clear();
					// A record whose player is out of the game takes the
					// first one in it; the original marks the change at the
					// player's index, past the nine flags for most players.
					if (!in_game(c, player(c, u32(r.player())))) {
						for (int32_t p = 1; p < 32; ++p) {
							if (!civ3::direct_at<civ3::players::in_game>(c, d.depth,
								civ3::Player(c, player(c, u32(p)).addr))) continue;
							r.player() = p;
							self.unknown_73f58()[u32(p)] = 1;
							break;
						}
					}
					if (!self.unknown_73f9c()[u32(k + 1)] && k != 0) {
						d.style(mark);
						d.append(waiting(d));
					} else {
						d.append(civ3::direct_at<civ3::players::leader_name>(c, d.depth,
							civ3::Player(c, player(c, u32(r.player())).addr)).addr);
						d.fit(0xfb);
					}
					d.in(0x17e, y, 0x125, 0xc);
					d.style(black);
				}
				civ_text();
			} else if (offline(c) && in_game(c, player(c, u32(r.player())))) {
				civ_text();
			}
		}
		return;
	}
	// A new game's slots: the players' kinds and civilizations, the hosts'
	// rows as texts.
	for (int32_t k = 0; k < 8; ++k) {
		const mp_player::Record r = mp_player::record(c, k + 1);
		const int32_t y = 0x7e + 0x23 * k;
		const MpSetupSlot& civ_slot = civs[u32(k)];
		// The civilization's text: random (label 0x884), none (label
		// 0x1e0), or the civilization's.
		const auto civ_text = [&](int32_t civ, bool none_shown) {
			close(civ_slot);
			d.clear();
			if (civ >= civ_count(c)) d.append(d.label(0x884));
			else if (none_shown ? civ <= 0 : civ == -1) d.append(d.label(0x1e0));
			else if (civ > 0) add_civilization(d, civ);
			d.in(0x2ae, y, 0xd2, 0xc);
		};
		// A random or a leader's random civilization (-2, -3) made the
		// random one.
		const auto random = [&] {
			int32_t civ = r.civ();
			if (civ == -3 || civ == -2) {
				civ = civ_count(c);
				r.civ() = civ;
			}
			return civ;
		};
		const auto leader_random = [&] { return scenario_leader(c, r.player() - 1).civ() == -3; };
		if (r.kind() == mp_player::remote && self.unknown_73f6c()[u32(k + 1)]) {
			close(players[u32(k)]);
			d.clear();
			// The host's name where this machine has a record with
			// unknown_73f6c, else label 0x14.
			bool named = d.found_local_slot() && self.unknown_73f6c()[u32(d.local_slot())];
			if (named) {
				d.append(r.name().addr);
				d.fit(0xfb);
			} else {
				d.append(d.label(0x14));
			}
			d.in(0x17e, y, 0x125, 0xc);
			if (k != 0) {
				close(civ_slot);
				d.clear();
				const int32_t civ = r.civ();
				if (civ <= 0) continue;
				if (civ >= civ_count(c)) d.append(d.label(0x884));
				else add_civilization(d, civ);
				d.in(0x2ae, y, 0xd2, 0xc);
			} else if (human_leader(c)) {
				if (leader_random()) {
					if (r.civ() < 0) r.civ() = civ_count(c);
					select(civ_slot, r.civ());
					reset(civ_slot);
				} else {
					civ_text(random(), true);
				}
			} else {
				if (r.civ() <= 0) r.civ() = civ_count(c);
				select(civ_slot, r.civ());
				reset(civ_slot);
			}
			continue;
		}
		const int32_t kind = r.kind();
		select(players[u32(k)], kind);
		reset(players[u32(k)]);
		if (kind != mp_player::ai && kind != mp_player::person) {
			if (human_leader(c)) {
				close(civ_slot);
			} else {
				if (r.civ() <= 0) r.civ() = civ_count(c);
				select(civ_slot, r.civ());
				reset(civ_slot);
			}
			continue;
		}
		if (r.civ() <= 0) r.civ() = civ_count(c);
		if (human_leader(c) && !leader_random()) {
			civ_text(random(), false);
		} else {
			select(civ_slot, r.civ());
			reset(civ_slot);
		}
	}
}

void mp_session_draw_settings(rc::Cpu& c, MpSession self) {
	const Draw d{c, self, 0x30};
	const mp_setup::MpSetup game = mp_setup::the_mp_setup(c);
	const Array<MpSetupSlot, 11> settings = self.settings();
	const Array<MpSetupSlot, 8> players = self.players();
	const Array<MpSetupSlot, 8> civs = self.civs();
	const auto close = [&](const MpSetupSlot& s) { civ3::direct_at<civ3::ui::picker_field_close>(c, d.depth,
		s.picker()); };
	const auto select = [&](const MpSetupSlot& s, int32_t id) { civ3::direct_at<civ3::ui::picker_select>(c, d.depth,
		civ3::Picker(c, s.addr), id); };
	const auto reset = [&](const MpSetupSlot& s) { civ3::direct_at<civ3::ui::picker_reset>(c, d.depth,
		civ3::Picker(c, s.addr)); };
	for (uint32_t k = 0; k < 11; ++k) close(settings[k]);
	d.font(0xe);
	// The settings as texts: the map's as a scenario's or saved game's map
	// has them where it is loaded (label 0x1c0), else each one's name, a
	// random one's label 0x884.
	const auto setting = [&](uint32_t text, int32_t y) {
		d.set_text(text);
		d.centred(0x2c, y, 0xfb);
	};
	setting(d.label(0x1e8 + 4 * u32(game.game_type())), 0xb0);
	setting(d.label(0x198 + 4 * u32(game.game_kind())), 0xdd);
	const int32_t timer = game.turn_timer();
	setting(d.label(timer == -1 || timer == 3 ? 0x1e0 : 0xc4 + 4 * u32(timer)), 0x10a);
	const auto fixed = [&] {
		return (civ3::the_scenario(c).sections_loaded()[1].get() != 0 && !self.unknown_ccd()) || self.unknown_ccc();
	};
	const auto chosen = [&](int32_t value, uint32_t names) { return d.label(value == 3 ? 0x884 : names + 4 * u32(value)); };
	if (fixed()) {
		setting(d.label(0x1c0), 0x137);
	} else {
		const int32_t size = game.world_size();
		setting(size == 5 ? d.label(0x884)
		                  : biq::WorldSize(c, civ3::the_scenario(c).world_sizes().get() +
		                                          uint32_t{sizeof(biq::WorldSizeLayout)} * u32(size))
		                        .name()
		                        .addr,
		        0x137);
	}
	const int32_t barbarians = fixed() ? civ3::the_map(c).world().chosen_barbarian_activity().get() : game.barbarians().get();
	setting(d.label(barbarians == 4 ? 0x884 : 0x81c + 4 * u32(barbarians)), 0x164);
	setting(fixed() ? d.label(0x1c0) : d.label(game.landmass() == 3 ? 0x884 : 0x844 - 4 * u32(game.landmass())), 0x191);
	setting(fixed() ? d.label(0x1c0) : chosen(game.ocean_coverage(), 0x830), 0x1be);
	setting(fixed() ? d.label(0x1c0) : chosen(game.aridity(), 0x84c), 0x1eb);
	setting(fixed() ? d.label(0x1c0) : d.label(game.temperature() == 3 ? 0x884 : 0x864 - 4 * u32(game.temperature())), 0x218);
	setting(fixed() ? d.label(0x1c0) : chosen(game.age(), 0x86c), 0x245);
	setting(fixed() ? d.label(0x1c0)
	                : biq::Difficulty(c, civ3::the_scenario(c).difficulties().get() +
	                                         uint32_t{sizeof(biq::DifficultyLayout)} * u32(game.difficulty()))
	                      .name()
	                      .addr,
	        0x272);
	if (offline(c)) {
		// A hotseat or e-mail game's rows: a saved game's players by their
		// places, a new game's records.
		for (int32_t k = 0; k < 8; ++k) {
			const mp_player::Record r = mp_player::record(c, k + 1);
			const Player row = player(c, u32(k + 1));
			const int32_t y = 0x7e + 0x23 * k;
			close(players[u32(k)]);
			close(civs[u32(k)]);
			d.clear();
			const bool loaded = self.unknown_ccc();
			if (loaded && in_game(c, row)) {
				// The leader's name, but the blinking mark where the row's
				// machine has [what: not known, unknown_73f9c], the row is
				// not a host's, or it is the first.
				if (!self.unknown_73f9c()[u32(k + 1)] && r.kind() == mp_player::remote && k != 0) {
					d.append(civ3::direct_at<civ3::players::leader_name>(c, d.depth, civ3::Player(c, row.addr)).addr);
				} else {
					d.style(mark);
					d.append(waiting(d));
				}
			} else {
				const int32_t kind = r.kind();
				if (kind == mp_player::person || kind == mp_player::remote) {
					d.append(r.name().addr);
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
			d.style(black);
			d.clear();
			if (self.unknown_ccc() && in_game(c, row) && row.id() != 0) {
				add_civilization(d, row.race());
			} else {
				const int32_t civ = r.civ();
				if (civ >= civ_count(c)) d.append(d.label(0x884));
				else if (civ > 0) add_civilization(d, civ);
			}
			d.in(0x2ae, y, 0xd2, 0xc);
		}
		return;
	}
	if (self.unknown_ccc()) {
		// A saved network game's rows, as the host's draw shows them, but
		// for the pickers closed.
		for (int32_t k = 0; k < 8; ++k) {
			const mp_player::Record r = mp_player::record(c, k + 1);
			const int32_t y = 0x7e + 0x23 * k;
			close(players[u32(k)]);
			close(civs[u32(k)]);
			const int32_t kind = r.kind();
			if (kind != mp_player::remote && kind != mp_player::ai) continue;
			d.clear();
			if (!in_game(c, player(c, u32(r.player())))) {
				for (int32_t p = 1; p < 32; ++p) {
					if (!civ3::direct_at<civ3::players::in_game>(c, d.depth,
						civ3::Player(c, player(c, u32(p)).addr))) continue;
					r.player() = p;
					self.unknown_73f58()[u32(p)] = 1;
					break;
				}
			}
			if (!self.unknown_73f9c()[u32(k + 1)] && r.kind() != mp_player::ai && k != 0) {
				d.style(mark);
				d.append(waiting(d));
			} else {
				d.append(civ3::direct_at<civ3::players::leader_name>(c, d.depth,
					civ3::Player(c, player(c, u32(r.player())).addr)).addr);
			}
			d.in(0x17e, y, 0x125, 0xc);
			d.style(black);
			d.clear();
			const int32_t race = player(c, u32(r.player())).race();
			if (race > 0) add_civilization(d, race);
			d.in(0x2ae, y, 0xd2, 0xc);
		}
		return;
	}
	// A new network game's rows: the kinds' and hosts' names, and the
	// civilizations, but the pickers of this machine's own row while it is
	// not ready.
	for (int32_t k = 0; k < 8; ++k) {
		const mp_player::Record r = mp_player::record(c, k + 1);
		const int32_t y = 0x7e + 0x23 * k;
		const MpSetupSlot& civ_slot = civs[u32(k)];
		close(players[u32(k)]);
		d.clear();
		// A record's civilization's text. The original tests the leaders'
		// random civilization against a local that only the scenario's
		// leaders' branch sets; without them it reads what the stack held
		// there (docs/re/departures.md, "The setup screen's civilization
		// without leaders"), where the rewrite takes the record's.
		const auto civ_text = [&] {
			int32_t shown = r.civ();
			if (human_leader(c) && (shown == -3 || shown == -2)) {
				shown = civ_count(c);
				r.civ() = shown;
			}
			d.clear();
			const int32_t civ = r.civ();
			if (civ >= civ_count(c)) d.append(d.label(0x884));
			else if (shown == -1) d.append(d.label(0x1e0));
			else if (civ > 0) add_civilization(d, civ);
			d.in(0x2ae, y, 0xd2, 0xc);
		};
		const int32_t kind = r.kind();
		if (kind != mp_player::remote) {
			d.append(d.label(kind == mp_player::open ? 0x18c : kind == mp_player::closed ? 0x190 : 0x1e4));
			d.in(0x17e, y, 0x125, 0xc);
			close(civ_slot);
			if (r.kind() == mp_player::ai) civ_text();
			continue;
		}
		if (self.unknown_73f6c()[u32(k + 1)] && d.has_local_slot() && self.unknown_73f6c()[u32(d.local_slot())]) {
			d.append(r.name().addr);
			d.fit(0xfb);
		} else {
			d.append(d.label(0x14));
		}
		d.in(0x17e, y, 0x125, 0xc);
		if ((d.found_local_slot() && k + 1 != d.local_slot()) || mp_player::record(c, d.local_slot()).ready()) {
			close(civ_slot);
			civ_text();
		} else if (human_leader(c) && scenario_leader(c, r.player() - 1).civ() != -3) {
			close(civ_slot);
			civ_text();
		} else {
			if (r.civ() < 0) r.civ() = civ_count(c);
			select(civ_slot, r.civ());
			reset(civ_slot);
		}
	}
}

void mp_session_draw_messages(rc::Cpu& c, MpSession self) {
	// The surface's clip as it was and the messages' clip, where the
	// original's frame has them; the calls go below them.
	constexpr uint32_t depth = 0x34;
	const Frame frame(c);
	const UiRect saved = frame.local<UiRect>(0x10), clip = frame.local<UiRect>(0x20);
	const Draw d{c, self, depth};
	const Surface surface = self.form().surface();
	if (const uint32_t jgl = surface.jgl_surface()) engine::WindowSurface(c, jgl).get_clip_at(c, depth, saved);
	::civ3::Window(c, self.chat_field().addr).refresh_at(c, depth);
	const uint32_t f2 = civ3::ui::font_get_at(c, depth, 0x10, 2, 0).addr;
	const uint32_t f1 = civ3::ui::font_get_at(c, depth, 0x10, 1, 0).addr;
	const uint32_t f0 = civ3::ui::font_get_at(c, depth, 0x10, 0, 0).addr;
	civ3::direct_at<civ3::engine::surface_set_font>(c, depth, civ3::Surface(c, surface.addr),
		civ3::DrawingFont(c, f0), civ3::DrawingFont(c, f1), civ3::DrawingFont(c, f2), civ3::DrawingFont(c, 0));
	const auto ring = [](int32_t v) { return v % 256; };
	const int32_t last = self.last_message();
	const int32_t shown = ring(last - self.first_message() + 0x100);
	int32_t k = ring(self.messages_scroll() - shown + last + 0xff);
	if (self.messages()[u32(k)].get().empty()) return;
	const auto line = [&] { return static_cast<int32_t>(civ3::direct_at<civ3::engine::surface_line_height>(c, depth,
		civ3::Surface(c, surface.addr))); };
	const int32_t five = 5 * line();
	const int32_t top = 0x2c0 - 5 * line();
	clip.left() = 0x17e;
	clip.top() = top;
	clip.right() = 0x3c2;
	clip.bottom() = top + five;
	civ3::direct_at<civ3::engine::surface_set_clip>(c, depth, civ3::Surface(c, surface.addr),
		civ3::Clip(c, clip.addr));
	const auto colour = [&](int32_t m) {
		const int32_t own = self.message_colors()[u32(m)];
		d.style(own ? u32(own) : message);
	};
	const auto draw = [&](int32_t m, int32_t y) {
		return static_cast<int32_t>(civ3::direct_at<civ3::engine::surface_draw_wrapped_at>(c, depth,
			civ3::Surface(c, surface.addr), self.messages()[u32(m)].addr, 0x17e, y, 0x244));
	};
	const auto restore = [&] { civ3::direct_at<civ3::engine::surface_set_clip>(c, depth,
		civ3::Surface(c, surface.addr), civ3::Clip(c, saved.addr)); };
	Field<int32_t> lines = self.message_lines()[u32(k)];
	if (lines == -1) {
		// The newest message, not yet measured: drawn on the last line, and
		// its lines counted where it runs past the foot.
		colour(k);
		const int32_t bottom = draw(k, 0x2c0 - line());
		if (bottom > 0x2c0) {
			const int32_t over = line() + bottom - 0x2c0;
			lines = over / line();
			self.redraw() = 1;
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
		if (self.message_lines()[u32(k)] == -1) break;
		colour(k);
		draw(k, y - line() * self.message_lines()[u32(k)]);
		y -= line() * self.message_lines()[u32(k)];
	}
	restore();
}

} // namespace civ3::ui

CIV3_ADAPTER(mp_session_draw, civ3::ui::mp_session_draw);
CIV3_ADAPTER(mp_session_draw_frame, civ3::ui::mp_session_draw_frame);
CIV3_ADAPTER(mp_session_draw_numbers, civ3::ui::mp_session_draw_numbers);
CIV3_ADAPTER(mp_session_draw_rules, civ3::ui::mp_session_draw_rules);
CIV3_ADAPTER(mp_session_draw_messages, civ3::ui::mp_session_draw_messages);
CIV3_ADAPTER(mp_session_draw_host_settings, civ3::ui::mp_session_draw_host_settings);
CIV3_ADAPTER(mp_session_draw_settings, civ3::ui::mp_session_draw_settings);
