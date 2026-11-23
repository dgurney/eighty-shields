// The setup screen's pickers' own slots and what their choices set
// (civ3/include/civ3/ui/mp_setup_screen.h).

#include "civ3/ui/mp_setup_screen.h"

#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/leader.h"
#include "civ3/game/game.h"
#include "civ3/game/labels.h"
#include "civ3/game/player.h"
#include "civ3/net/mp_object.h"
#include "civ3/guest/override.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/popup.h"

#include <cstring>
#include <string>

#include "platform/timer.h"
#include "civ3/game/new_game.h"
#include "civ3/game/save.h"
#include "civ3/game/scenario.h"
#include "civ3/game/scenario_load.h"
#include "civ3/net/session.h"
#include "civ3/net/setup_resets.h"
#include "civ3/net/setup_messages.h"

CIV3_HAND_WRITTEN(picker_close);
CIV3_HAND_WRITTEN(picker_open);
CIV3_HAND_WRITTEN(picker_add);
CIV3_HAND_WRITTEN(picker_create);
CIV3_HAND_WRITTEN(picker_reset);
CIV3_HAND_WRITTEN(picker_select);
CIV3_HAND_WRITTEN(picker_field_close);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(font_get);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(play_sound_effect);
CIV3_HAND_WRITTEN(game_setup_is_playable);
CIV3_HAND_WRITTEN(mp_layer_local_id);
CIV3_HAND_WRITTEN(mp_reset);
CIV3_HAND_WRITTEN(mp_game_type_reset);
CIV3_HAND_WRITTEN(mp_records_take_leaders);
CIV3_HAND_WRITTEN(mp_session_take_leader_civs);
CIV3_HAND_WRITTEN(mp_setup_take_difficulty);
CIV3_HAND_WRITTEN(mp_setup_take_game_rules);
CIV3_HAND_WRITTEN(mp_setup_take_rules_flags);
CIV3_HAND_WRITTEN(mp_records_take_save_players);
CIV3_HAND_WRITTEN(mp_session_add_line);
CIV3_HAND_WRITTEN(mp_send_player);
CIV3_HAND_WRITTEN(mp_set_player_name);
CIV3_HAND_WRITTEN(mp_message_send);
CIV3_HAND_WRITTEN(is_multiplayer_host);
CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(window_present);
CIV3_HAND_WRITTEN(clamp_int);
CIV3_HAND_WRITTEN(sprintf);
CIV3_HAND_WRITTEN(get_popup_form);
CIV3_HAND_WRITTEN(popup_form_set_text);
CIV3_HAND_WRITTEN(popup_add_choice);
CIV3_HAND_WRITTEN(text_field_init);
CIV3_HAND_WRITTEN(text_param_string);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

int32_t civ_count(const rc::Cpu& c) { return Field<int32_t>(c.mem, globals::scenario_civilization_count); }

bool human_leader(const rc::Cpu& c) {
	return Field<int32_t>(c.mem, globals::scenario_leader_count) > 0 &&
	       Field<int32_t>(c.mem, globals::scenario_human_leader) > -1;
}

biq::Leader leader(rc::Cpu& c, int32_t k) {
	return {c, rc::rd32(c.mem, globals::scenario_leaders) + uint32_t{sizeof(biq::LeaderLayout)} * u32(k)};
}

// The local machine's record (1 to 8), as mp_local_player_slot finds it,
// inlined.
int32_t local_slot(rc::Cpu& c, uint32_t depth) {
	if (!the_mp_object(c).unknown_1c()) return Field<int32_t>(c.mem, globals::screen_player);
	for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k)
		if (mp_player::record(c, k).id() == call_at(c, depth, civ3_mp_layer_local_id)) return k;
	return 0;
}

} // namespace

void mp_session_name_leader(rc::Cpu& c, MpSession self, int32_t k) {
	// The names' texts where the original's frame has them, which the
	// popup's fields start from, the renamed name and the name as it was;
	// the calls go below them.
	constexpr uint32_t depth = 0x2e0;
	const uint32_t name_at = c.esp - 0x2b8, title_at = c.esp - 0x298, formal_at = c.esp - 0x280, noun_at = c.esp - 0x258,
	               adjective_at = c.esp - 0x230, renamed_at = c.esp - 0x200, old_at = c.esp - 0x100;
	if (self.unknown_ccc()) return;
	const mp_player::Record r = mp_player::record(c, k);
	const auto local = [&] { return mp_player::record(c, local_slot(c, depth)); };
	const auto label = [&](uint32_t offset) {
		return method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer,
		                 {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + offset)});
	};
	bool named = false;
	copy_str(c, old_at, r.name().addr);
	for (;;) {
		const uint32_t form = call_at(c, depth, civ3_get_popup_form);
		method_at(c, depth, civ3_popup_form_set_text, form,
		          {globals::script_path, globals::str_customnames, ~0u, 0, Popup::cancel | 0x4, 0});
		// The names shown: with a civilization chosen, this machine's
		// player's (the original tests the address of the record's own
		// field, never null, where it means the field's text, and takes the
		// local record's; the civilization's names are never reached), else
		// the record's own.
		int32_t gender;
		if (r.civ() < civ_count(c)) {
			copy_str(c, adjective_at, local().adjective().addr);
			copy_str(c, formal_at, local().formal_name().addr);
			copy_str(c, name_at, local().name().addr);
			copy_str(c, noun_at, local().noun().addr);
			copy_str(c, title_at, local().title().addr);
			gender = local().gender();
		} else {
			copy_str(c, adjective_at, r.adjective().addr);
			copy_str(c, formal_at, r.formal_name().addr);
			copy_str(c, name_at, r.name().addr);
			copy_str(c, noun_at, r.noun().addr);
			copy_str(c, title_at, r.title().addr);
			gender = r.gender();
		}
		const auto field = [&](uint32_t label_at, uint32_t text, uint32_t size) {
			method_at(c, depth, civ3_text_field_init, form + Popup::text_field_at, {label(label_at), text, size});
		};
		field(0x388, name_at, 0x14);
		field(0x38c, formal_at, 0x14);
		field(0x390, noun_at, 0x14);
		field(0x394, adjective_at, 0xf);
		field(0x3ec, title_at, 0x17);
		const int32_t shown = direct_at<popup_show>(c, depth, Popup(c, form), 0, 0);
		if (self.result() == 3 || self.result() == 2) return;
		// Cancelled: the name as it was, and a hotseat or e-mail game's slot
		// opened.
		if (shown < 0) {
			const int32_t type = mp_setup::the_mp_setup(c).game_type();
			if (type == 3 || type == 4) r.kind() = mp_player::open;
			copy_str(c, r.name().addr, old_at);
			return;
		}
		if (Popup(c, form).unknown_1fd8() != 0) {
			// [guess] The script's reset button: the names cleared.
			copy_str(c, r.adjective().addr, globals::str_none);
			copy_str(c, r.formal_name().addr, globals::str_none);
			copy_str(c, r.name().addr, globals::str_none);
			copy_str(c, r.noun().addr, globals::str_none);
			copy_str(c, r.title().addr, globals::str_none);
			r.gender() = 0;
		} else {
			// The names the player changed taken, the leader's with its
			// spaces made underscores; a new leader's name asks for its
			// gender too.
			bool renamed = false;
			if (std::strcmp(ptr(c, name_at), ptr(c, globals::entered_text)) != 0) {
				for (char* p = ptr(c, globals::entered_text); *p; ++p)
					if (*p == ' ') *p = '_';
				copy_str(c, r.name().addr, globals::entered_text);
				renamed = true;
			}
			const auto take = [&](uint32_t shown_at, uint32_t entered, uint32_t into) {
				if (std::strcmp(ptr(c, shown_at), ptr(c, entered)) != 0) copy_str(c, into, entered);
			};
			take(formal_at, globals::entered_text + 0x1000, r.formal_name().addr);
			take(noun_at, globals::entered_text + 0x2000, r.noun().addr);
			take(adjective_at, globals::entered_text + 0x3000, r.adjective().addr);
			take(title_at, globals::entered_text + 0x4000, r.title().addr);
			if (renamed) {
				call_at(c, depth, civ3_text_param_string, {0, r.name().addr, ~0u, ~0u});
				virtual_at(c, depth, form, Popup::text_slot, {globals::script_path, globals::str_customgender, ~0u, 0, 0, 0});
				method_at(c, depth, civ3_popup_add_choice, form + Popup::choices_at, {label(0x41c), 0});
				method_at(c, depth, civ3_popup_add_choice, form + Popup::choices_at, {label(0x420), 1});
				Popup(c, form).preset() = gender;
				const int32_t chosen = direct_at<popup_show>(c, depth, Popup(c, form), 0, 0);
				r.gender() = chosen > 0 ? chosen : 0;
			}
		}
		// Asked again until the name is not empty and no other machine's
		// player has it: a name taken gets "_1" added, and asks again.
		if (std::strcmp(ptr(c, r.name().addr), ptr(c, globals::str_none)) != 0) named = true;
		if (!named) continue;
		for (int32_t m = 1; m <= static_cast<int32_t>(mp_player::machines); ++m) {
			if (m != k && std::strcmp(ptr(c, mp_player::record(c, m).name().addr), ptr(c, r.name().addr)) == 0) {
				named = false;
				guest_strcpy(c, renamed_at, (std::string(ptr(c, r.name().addr)) + "_1").c_str());
				copy_str(c, r.name().addr, renamed_at);
			}
			if (!named) break;
		}
		if (!named) continue;
		call_at(c, depth, civ3_mp_set_player_name, {r.name().addr});
		self.unknown_73f58()[u32(k)] = 1;
		return;
	}
}

void mp_setup_slot_open(rc::Cpu& c, MpSetupSlot self) {
	// The text of a civilization's choice, where the original's frame has
	// it; the calls go below it.
	constexpr uint32_t depth = 0x124;
	const uint32_t text = c.esp - 0x100;
	const MpSession screen = the_mp_session(c);
	for (uint32_t k = 0; k < 11; ++k) method_at(c, depth, civ3_picker_close, screen.settings()[k].addr);
	for (uint32_t k = 0; k < 8; ++k) {
		method_at(c, depth, civ3_picker_close, screen.players()[k].addr);
		method_at(c, depth, civ3_picker_close, screen.civs()[k].addr);
	}
	screen.unknown_73f3c() = self.id();
	if (self.id() < MpSetupSlot::first_civ) {
		method_at(c, depth, civ3_picker_open, self.addr);
		call_at(c, depth, civ3_play_sound_effect, {0x27});
		return;
	}
	// A civilization's picker made anew: the civilizations that no other
	// slot has, playable, each with the AI's mark of a scenario's leader of
	// it, and random.
	uint32_t taken = 0;
	for (int32_t k = 1; k <= 8; ++k) {
		const int32_t civ = mp_player::record(c, k).civ();
		if (civ < civ_count(c) && k != local_slot(c, depth)) taken |= 1u << (u32(civ) & 31);
	}
	const ListBox drop(c, self.addr + Picker::drop_list_at);
	direct_at<name_list_clear>(c, depth, drop.base().rows());
	drop.base().selected() = 0;
	drop.top() = 0;
	drop.lines() = 0;
	const auto label = [&](uint32_t offset) {
		return method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer,
		                 {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + offset)});
	};
	for (int32_t civ = 0; civ_count(c) >= 0 && civ <= civ_count(c); ++civ) {
		if (civ == 0) continue;
		if (civ == civ_count(c)) {
			method_at(c, depth, civ3_picker_add, self.addr, {label(0x884), u32(civ)});
			continue;
		}
		if (!(~taken & (1u << (u32(civ) & 31)))) continue;
		if (!method_at(c, depth, civ3_game_setup_is_playable, globals::game_setup, {u32(civ)})) continue;
		Field<uint8_t>(c.mem, text) = 0;
		if (human_leader(c)) {
			for (int32_t k = 0; k < Field<int32_t>(c.mem, globals::scenario_leader_count); ++k)
				if (leader(c, k).civ() == civ && leader(c, k).human() == 0) {
					const uint32_t ai = label(0xd80);
					copy_str(c, text + static_cast<uint32_t>(std::strlen(ptr(c, text))), ai);
				}
		}
		const uint32_t record = rc::rd32(c.mem, globals::scenario_civilizations) + 0x974 * u32(civ);
		const uint32_t name = virtual_at(c, depth, record, 0xc);
		copy_str(c, text + static_cast<uint32_t>(std::strlen(ptr(c, text))), name);
		method_at(c, depth, civ3_picker_add, self.addr, {text, u32(civ)});
	}
	const int32_t k = self.id() - MpSetupSlot::first_civ;
	const MpSetupSlot civ_slot = screen.civs()[u32(k)];
	method_at(c, depth, civ3_picker_create, civ_slot.addr,
	          {0x2ae, u32(0x78 + MpSession::row_height * k), 0xea, 0x12c, screen.addr, 0});
	method_at(c, depth, civ3_surface_set_font, civ_slot.picker().field().form().surface().addr,
	          {call_at(c, depth, civ3_font_get, {0xe, 0, 0}), 0, 0, 0});
	civ_slot.id() = k + MpSetupSlot::first_civ;
	// The rows' cursor on random's, inlined.
	const int32_t random = civ_count(c);
	const NameList rows = ListBox(c, civ_slot.addr + Picker::drop_list_at).base().rows();
	if (const uint32_t first = rows.first()) {
		rows.index() = 0;
		rows.cursor() = first;
		const int32_t count = rows.count();
		for (int32_t i = 0; i < count; ++i) {
			const NameNode node(c, rows.cursor());
			if (node.id() == random) break;
			rows.index() += 1;
			rows.cursor() = node.next();
		}
	}
	method_at(c, depth, civ3_picker_reset, civ_slot.addr);
	method_at(c, depth, civ3_picker_select, civ_slot.addr, {u32(civ_count(c))});
	method_at(c, depth, civ3_picker_open, self.addr);
	call_at(c, depth, civ3_play_sound_effect, {0x27});
}

// The scenario at `path` loaded for the session, with its five choices none
// (-1): where it loads, each other machine's record (2 to 8) of a person
// there gets the scenario's file, sent now where the machine has its
// session (unknown_73f6c) and marked to send (unknown_62113) where not, and
// the log says "Scenario: <the scenario's file>". Whether it loaded.
// Its frame: the choices and the log's line, whose addresses its callees
// take.
uint8_t mp_session_load_scenario(rc::Cpu& c, MpSession self, uint32_t path) {
	constexpr uint32_t load_depth = 0x124, depth = 0x12c, choices_at = 0x118, line_at = 0x104;
	const uint32_t choices = c.esp - choices_at;
	for (uint32_t k = 0; k < 5; ++k) Field<int32_t>(c.mem, choices + 4 * k) = -1;
	const uint32_t failed = method_at(c, load_depth, civ3_scenario_load, globals::scenario, {path, 0, choices, 1});
	if (failed) return 0;
	for (uint32_t k = 2; k <= mp_player::machines; ++k) {
		if (mp_player::record(c, k).kind() != mp_player::remote) continue;
		if (!self.unknown_73f6c()[k]) self.unknown_62113()[k] = 1;
		else direct_at<net::send_scenario_file>(c, depth, net::MpSession(c.mem, self.addr), static_cast<int32_t>(k));
	}
	const uint32_t label = method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer,
	                                 {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + labels::scenario)});
	const uint32_t line = c.esp - line_at;
	copy_str(c, line, label);
	guest_strcat(c, line, globals::str_colon_space);
	guest_strcat(c, line, globals::scenario_file);
	direct_at<net::session_add_line>(c, depth, net::MpSession(c.mem, self.addr), gaddr<const char>(line), 0);
	return 1;
}

void mp_session_take_loaded_players(rc::Cpu& c, MpSession self) {
	const Game game = the_game(c);
	const int32_t type = mp_setup::the_mp_setup(c).game_type();
	game.is_offline_mp() = 1;
	method_at(c, 0, civ3_picker_select, self.settings()[MpSetupSlot::game_type].addr, {u32(type)});
	for (int32_t k = 1; k <= 8; ++k) {
		const Player p = player(c, u32(k));
		const mp_player::Record r = mp_player::record(c, k);
		const MpSetupSlot slot = self.players()[u32(k - 1)];
		r.civ() = p.race();
		const uint32_t bit = 1u << (u32(p.id()) & 31);
		if (!(game.player_bits() & bit)) {
			method_at(c, 0, civ3_picker_field_close, slot.addr);
		} else if (game.human_players() & bit) {
			if (r.id() == 0) {
				r.kind() = mp_player::person;
				method_at(c, 0, civ3_picker_select, slot.addr, {mp_player::person});
			}
		} else {
			r.kind() = mp_player::ai;
			method_at(c, 0, civ3_picker_select, slot.addr, {mp_player::ai});
		}
	}
}

void mp_session_take_leader(rc::Cpu& c, MpSession self, int32_t slot) {
	const mp_player::Record r = mp_player::record(c, slot);
	if (!human_leader(c)) {
		r.civ() = civ_count(c);
		return;
	}
	// The first of the scenario's human leaders and the first of its AI's
	// that no other open slot plays.
	int32_t human = -1, ai = -1;
	for (int32_t d = 0; d < Field<int32_t>(c.mem, globals::scenario_leader_count); ++d) {
		if (human >= 0 && ai >= 0) break;
		const bool is_human = leader(c, d).human() != 0;
		if ((is_human ? human : ai) >= 0) continue;
		bool taken = false;
		for (int32_t j = 0; j < 8 && !taken; ++j) {
			const mp_player::Record o = mp_player::record(c, j + 1);
			if (o.kind() != mp_player::closed && j + 1 != slot && o.player() - 1 == d) taken = true;
		}
		if (taken) continue;
		if (is_human) human = d;
		else ai = d;
	}
	int32_t p;
	if (r.kind() == mp_player::ai) p = ai >= 0 ? ai + 1 : human + 1;
	else if (human >= 0) p = human + 1;
	else p = ai >= 0 ? ai + 1 : human + 1;
	if (p <= 1) p = 1;
	r.player() = p;
	const int32_t civ = leader(c, p - 1).civ();
	r.civ() = civ;
	method_at(c, 0, civ3_picker_select, self.civs()[u32(slot - 1)].addr, {u32(civ)});
}

void mp_session_settings_changed(rc::Cpu& c, MpSession self, int32_t id) {
	const mp_setup::MpSetup game = mp_setup::the_mp_setup(c);
	const auto hosts = [&] { return static_cast<uint8_t>(call(c, civ3_is_multiplayer_host)) != 0; };
	const auto chosen = [&](int32_t k) { return self.settings()[u32(k)].picker().chosen().get(); };
	bool changed = false;
	if (hosts()) {
		if (chosen(MpSetupSlot::game_type) != game.game_type()) {
			game.game_type() = chosen(MpSetupSlot::game_type);
			direct<net::session_make_speed_picker>(c, net::MpSession(c.mem, self.addr));
			const int32_t type = game.game_type();
			if ((type == 3 || type == 4) && self.unknown_ccc()) {
				direct<mp_session_take_loaded_players>(c, self);
			} else {
				// Every machine's slot its host's, and a person's slot the
				// AI's where no machine has it.
				for (int32_t k = 1; k <= 8; ++k)
					if (mp_player::record(c, k).id()) mp_player::record(c, k).kind() = mp_player::remote;
				for (int32_t k = 1; k <= 8; ++k) {
					const mp_player::Record r = mp_player::record(c, k);
					if (r.kind() != mp_player::person) continue;
					r.kind() = r.id() ? mp_player::remote : mp_player::ai;
					self.unknown_73f58()[u32(k)] = 1;
				}
			}
			direct<mp_session_fill_players>(c, self, 1);
			changed = true;
		}
		// The turn timer, none (-1) for its last choice.
		const int32_t timer = chosen(MpSetupSlot::turn_timer);
		if (timer != game.turn_timer() && !(game.turn_timer() == -1 && timer == 3)) {
			game.turn_timer() = timer;
			if (timer >= 3) game.turn_timer() = -1;
			changed = true;
		}
		const auto take = [&](Field<int32_t> setting, int32_t value) {
			if (value == setting) return;
			setting = value;
			changed = true;
		};
		take(game.world_size(), chosen(MpSetupSlot::world_size));
		take(game.barbarians(), chosen(MpSetupSlot::barbarians) - 1);
		take(game.landmass(), chosen(MpSetupSlot::land_mass));
		take(game.ocean_coverage(), chosen(MpSetupSlot::water));
		take(game.aridity(), chosen(MpSetupSlot::climate));
		take(game.temperature(), chosen(MpSetupSlot::temperature));
		take(game.age(), chosen(MpSetupSlot::age));
		take(game.difficulty(), chosen(MpSetupSlot::difficulty));
		if (changed) {
			self.hosting() = 1;
			self.redraw() = 1;
		}
	}
	// The local player's civilization from its picker, where it shows.
	if (local_slot(c, 0) != 0 && method_at(c, 0, civ3_window_shown, self.civs()[u32(local_slot(c, 0) - 1)].picker().field().addr)) {
		const int32_t civ = self.civs()[u32(local_slot(c, 0) - 1)].picker().chosen();
		if (civ != mp_player::record(c, local_slot(c, 0)).civ()) {
			const int32_t chosen_civ = self.civs()[u32(local_slot(c, 0) - 1)].picker().chosen();
			mp_player::record(c, local_slot(c, 0)).civ() = chosen_civ;
			self.unknown_73f58()[u32(local_slot(c, 0))] = 1;
			self.redraw() = 1;
		}
	}
	// The host's: the others' civilizations, then the slots' kinds with
	// their leaders, the host asked again after each slot as the original
	// does.
	const auto each = [&](const auto& body) {
		if (!hosts()) return;
		for (int32_t k = 0; k < 8;) {
			body(k);
			++k;
			if (!hosts()) break;
		}
	};
	each([&](int32_t k) {
		if (k + 1 == local_slot(c, 0)) return;
		const mp_player::Record r = mp_player::record(c, k + 1);
		if (r.kind() != mp_player::ai && r.kind() != mp_player::person) return;
		const int32_t civ = self.civs()[u32(k)].picker().chosen();
		if (r.civ() == civ || r.civ() < 0) return;
		r.civ() = civ;
		self.unknown_73f58()[u32(k + 1)] = 1;
		self.redraw() = 1;
	});
	bool kinds = false;
	each([&](int32_t k) {
		const mp_player::Record r = mp_player::record(c, k + 1);
		const int32_t kind = r.kind();
		const int32_t to = self.players()[u32(k)].picker().chosen();
		if (kind == mp_player::remote || to == kind) return;
		r.civ() = civ_count(c);
		r.kind() = to;
		kinds = true;
		direct<mp_session_take_leader>(c, self, k + 1);
		int32_t type = game.game_type();
		if ((type == 3 || type == 4) && r.kind() == mp_player::person && id - MpSetupSlot::first_player == k) {
			direct<mp_session_name_leader>(c, self, k + 1);
			direct<mp_session_fill_players>(c, self, 0);
			type = game.game_type();
		}
		if ((type == 3 || type == 4) && self.unknown_ccc()) {
			if (r.kind() != self.players()[u32(k)].picker().chosen()) self.unknown_73f58()[u32(k + 1)] = 1;
		} else if (id > 1) {
			self.unknown_73f58()[u32(k + 1)] = 1;
		}
	});
	if (kinds) self.hosting() = 1;
}

void mp_setup_slot_chosen(rc::Cpu& c, MpSetupSlot self) {
	// The path of a loaded game, the request sent for it, a message's text
	// and the old mode's choice, where the original's frame has them; the
	// calls go below them.
	constexpr uint32_t depth = 0x370;
	const uint32_t path = c.esp - 0x104, text = c.esp - 0x208;
	const net::SaveQueryMessage request(c.mem, c.esp - 0x34c);
	const MpSession screen = the_mp_session(c);
	const mp_setup::MpSetup game = mp_setup::the_mp_setup(c);
	const Game the = the_game(c);
	const int32_t old_choice = game.game_kind();
	direct_at<mp_session_settings_changed>(c, depth, screen, self.id().get());
	const auto label = [&](uint32_t offset) {
		return method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer,
		                 {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + offset)});
	};
	const auto hosts = [&] { return static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer_host)) != 0; };
	const auto select = [&](uint32_t slot, int32_t id) { method_at(c, depth, civ3_picker_select, slot, {u32(id)}); };
	const auto end = [&] {
		call_at(c, depth, civ3_play_sound_effect, {0x1b});
		screen.unknown_73f3c() = -1;
	};
	const auto refresh_end = [&] {
		direct_at<window_refresh>(c, depth, screen.form());
		screen.hosting() = 1;
		end();
	};
	// The machines' marks of having this machine's setup cleared.
	const auto unsent = [&] {
		for (int32_t k = 0; k <= 8; ++k)
			if (mp_player::record(c, k).id()) screen.unknown_73f9c()[u32(k)] = 0;
	};
	// The scenario's leaders' settings, where it has a human's, its limits
	// and its rules.
	const auto take_scenario = [&] {
		if (human_leader(c)) {
			method_at(c, depth, civ3_mp_records_take_leaders, screen.addr);
			method_at(c, depth, civ3_mp_session_take_leader_civs, screen.addr);
			method_at(c, depth, civ3_mp_setup_take_difficulty, screen.addr);
		}
		method_at(c, depth, civ3_mp_setup_take_game_rules, screen.addr);
		method_at(c, depth, civ3_mp_setup_take_rules_flags, screen.addr);
	};
	const auto reset_game = [&] {
		direct_at<scenario::load_default>(c, depth, the_scenario(c), false);
		direct_at<game::reset>(c, depth);
		method_at(c, depth, civ3_mp_reset, globals::mp_object);
	};
	const auto clamp_civs = [&] {
		Field<int32_t>(c.mem, globals::map_civ_count) = static_cast<int32_t>(call_at(c, depth, civ3_clamp_int, {8, 1, 0x1f}));
	};
	// A new game of the default rules, the scenario's settings taken.
	const auto new_game = [&] {
		direct_at<net::game_type_reset>(c, depth, mp_setup::the_mp_setup(c), false);
		direct_at<mp_session_fill_players>(c, depth, screen, 0);
		screen.unknown_ccd() = 1;
		screen.unknown_ccc() = 0;
		screen.unknown_ccf() = 0;
		if (old_choice) unsent();
	};
	if (self.id() != MpSetupSlot::game_mode || !hosts()) return end();
	// Not while a machine loads, nor within 7 s of Launch.
	bool ok = true;
	for (uint32_t k = 2; k <= 8 && ok; ++k)
		if (!screen.unknown_73f9c()[k] && (screen.unknown_ccc() || screen.unknown_ccf())) ok = false;
	if ((screen.unknown_6210d() &&
	     civ3::platform_at<platform::timer::milliseconds>(c, depth) - static_cast<uint32_t>(screen.unknown_73f48()) > 7000) ||
	    !ok) {
		const Popup popup(c, direct_at<get_popup_form>(c, depth).addr);
		direct_at<popup_form_set_text>(c, depth, popup, gaddr<const char>(globals::script_path),
		                               gaddr<const char>(globals::str_mp_no_load_while_loading), -1, 0, 0u, 0);
		direct_at<popup_show>(c, depth, popup, 0, 0);
		select(screen.settings()[MpSetupSlot::game_mode].addr, game.game_kind());
		return;
	}
	const int32_t choice = screen.settings()[MpSetupSlot::game_mode].picker().chosen();
	game.game_kind() = choice;
	if (choice == 0) {
		// Standard: the victories' mode of the rules (rules_hit's), the old
		// choice's where they set none.
		const uint32_t rules = game.rules();
		const bool victories = (rules & 0x1001f) != 0;
		int32_t mode = old_choice, count = 0;
		for (uint32_t bit = 0; bit < 5; ++bit) {
			if (rules & (0x400u << bit)) {
				mode = 4 + static_cast<int32_t>(bit);
				++count;
			}
		}
		if (victories) game.game_rules() = count == 0 ? 0 : count == 1 ? mode : 9;
		else game.game_rules() = count == 1 ? mode : 9;
		reset_game();
		clamp_civs();
		mp_player::record(c, 1).kind() = mp_player::remote;
		screen.unknown_73fc0() = 0;
		take_scenario();
		new_game();
		mp_player::record(c, 1).kind() = mp_player::remote;
		screen.hosting() = 1;
		direct_at<window_refresh>(c, depth, screen.form());
		return end();
	}
	game.game_rules() = choice;
	if (choice == 1 || choice == 3) {
		// A scenario, or the tournament's.
		method_at(c, depth, civ3_mp_reset, globals::mp_object);
		const uint32_t file = choice == 1 ? globals::str_none : globals::str_mp_tournament;
		const uint8_t loaded = static_cast<uint8_t>(direct_at<mp_session_load_scenario>(c, depth, screen, file));
		if (choice == 1 && !loaded) {
			game.game_kind() = 0;
			reset_game();
			clamp_civs();
			screen.unknown_73fc0() = 0;
			take_scenario();
			new_game();
			return refresh_end();
		}
		screen.unknown_73fc0() = 0;
		take_scenario();
		screen.unknown_ccd() = 0;
		screen.unknown_ccc() = 0;
		screen.unknown_ccf() = 1;
		if (choice == 1)
			for (int32_t k = 1; k <= 8; ++k)
				if (mp_player::record(c, k).player() > direct_at<mp_session_player_limit>(c, depth))
					mp_player::record(c, k).player() = 1;
		unsent();
		return refresh_end();
	}
	if (choice != 2 || !hosts()) return end();
	// A saved game, which every other machine is asked for.
	Field<uint8_t>(c.mem, path) = 0;
	direct_at<save::load_game_dialog>(c, depth, gaddr<char>(path));
	for (uint32_t k = 0; k < 11; ++k) method_at(c, depth, civ3_picker_close, screen.settings()[k].addr);
	for (uint32_t k = 0; k < 8; ++k) {
		method_at(c, depth, civ3_picker_close, screen.players()[k].addr);
		method_at(c, depth, civ3_picker_close, screen.civs()[k].addr);
	}
	if (!Field<uint8_t>(c.mem, path)) {
		game.game_kind() = 0;
		reset_game();
		Field<int32_t>(c.mem, globals::map_civ_count) = 8;
		screen.unknown_73fc0() = 0;
		if (human_leader(c)) {
			// mp_records_take_leaders inlined: each leader's name and
			// gender where the dword at its 0x70, the next leader's second,
			// is set (kept).
			const uint32_t leaders = rc::rd32(c.mem, globals::scenario_leaders);
			for (int32_t d = 0; d < Field<int32_t>(c.mem, globals::scenario_leader_count); ++d) {
				const biq::Leader l(c, leaders + uint32_t{sizeof(biq::LeaderLayout)} * u32(d));
				if (Field<int32_t>(c.mem, l.addr + 0x70) == 0) continue;
				const mp_player::Record r = mp_player::record(c, d + 1);
				if (!l.name().get().empty()) copy_str(c, r.name().addr, l.name().addr);
				r.gender() = l.gender();
			}
			method_at(c, depth, civ3_mp_session_take_leader_civs, screen.addr);
			const int32_t difficulty = leader(c, Field<int32_t>(c.mem, globals::scenario_human_leader)).difficulty();
			if (difficulty != -2) game.difficulty() = difficulty;
		}
		method_at(c, depth, civ3_mp_setup_take_game_rules, screen.addr);
		method_at(c, depth, civ3_mp_setup_take_rules_flags, screen.addr);
		new_game();
		return refresh_end();
	}
	// The loaded game's limits.
	game.turn_limit() = 0x21c;
	game.victory_points() = 50000;
	game.time_limit() = static_cast<int32_t>(the.time_limit() / 60000);
	game.victory()[0] = 1;
	game.victory()[1] = 20000;
	game.victory()[2] = 100000;
	game.victory()[3] = 0x42;
	game.victory()[4] = 0x42;
	game.victory()[5] = 10;
	game.victory()[6] = 10;
	game.victory()[7] = 5;
	game.victory()[8] = 100;
	game.victory()[9] = 25;
	game.victory()[10] = 1000;
	game.gold_for_capture() = 0;
	// Each slot's kind but the hosts' and the AI's open, shown in the next
	// slot's picker; the original goes on into the chat's field after the
	// last (kept).
	for (int32_t k = 0; k < 8; ++k) {
		const mp_player::Record r = mp_player::record(c, k + 1);
		if (r.kind() != mp_player::remote && r.kind() != mp_player::ai) r.kind() = mp_player::open;
		select(screen.players()[0].addr + MpSetupSlot::size * u32(k + 1), r.kind());
	}
	screen.unknown_ccc() = 1;
	screen.unknown_ccf() = 0;
	unsent();
	method_at(c, depth, civ3_mp_records_take_save_players, screen.addr);
	for (int32_t k = 2; k <= 8; ++k) {
		if (!mp_player::record(c, k).id()) continue;
		const uint32_t format = label(0xc);
		call_at(c, depth, civ3_sprintf, {text, format, u32(k)});
		method_at(c, depth, civ3_mp_session_add_line, screen.addr, {text, 0x80000000u});
		direct_at<window_refresh>(c, depth, screen.form());
		method_at(c, depth, civ3_window_present, screen.addr, {0});
		method_at(c, depth, civ3_mp_send_player, screen.addr, {u32(k), 0});
		uint32_t guid[4];
		for (uint32_t w = 0; w < 4; ++w) guid[w] = rc::rd32(c.mem, globals::save_guid + 4 * w);
		direct_at<net::message_make>(c, depth, request.head(), net::MessageKind::save_query,
		                             uint32_t{sizeof(net::SaveQueryMessageLayout)}, 0u, 0);
		copy_str(c, request.path().addr, path);
		for (uint32_t w = 0; w < 4; ++w) rc::wr32(c.mem, request.guid().addr + 4 * w, guid[w]);
		call_at(c, depth, civ3_mp_message_send, {u32(k), request.addr, net::guaranteed});
	}
	Field<uint8_t>(c.mem, text) = 0;
	copy_str(c, text, label(0x8));
	method_at(c, depth, civ3_mp_session_add_line, screen.addr, {text, 0x80000000u});
	direct_at<window_refresh>(c, depth, screen.form());
	// The loaded game's players: the AI's where no person plays, closed
	// where none does.
	for (int32_t k = 1; k <= 8; ++k) {
		const Player p = player(c, u32(k));
		const mp_player::Record r = mp_player::record(c, k);
		const uint32_t players = screen.players()[u32(k - 1)].addr, civs = screen.civs()[u32(k - 1)].addr;
		uint32_t bit = 1u << (u32(p.id()) & 31);
		if ((the.player_bits() & bit) && p.id() != 0 && !(the.human_players() & bit) && r.kind() != mp_player::remote) {
			r.kind() = mp_player::ai;
			select(players, mp_player::ai);
			select(civs, r.civ());
		}
		bit = 1u << (u32(p.id()) & 31);
		if (!(the.player_bits() & bit) && r.kind() != mp_player::remote) {
			r.kind() = mp_player::closed;
			select(players, mp_player::closed);
			select(civs, r.civ());
		}
	}
	bool loaded_players = true;
	if (the.is_pbem()) {
		game.game_type() = 4;
	} else if (the.is_offline_mp()) {
		game.game_type() = 3;
	} else {
		if (game.game_type() == 3 || game.game_type() == 4) mp_player::record(c, 1).kind() = mp_player::remote;
		game.game_type() = Field<int32_t>(c.mem, globals::mp_object_game_type).get();
		direct_at<net::session_make_speed_picker>(c, depth, net::MpSession(c.mem, screen.addr));
		game.turn_timer() = Field<int32_t>(c.mem, globals::mp_object_turn_timer).get();
		loaded_players = false;
	}
	if (loaded_players) direct_at<mp_session_take_loaded_players>(c, depth, screen);
	game.rules() = the.flags();
	direct_at<mp_session_fill_players>(c, depth, screen, 0);
	for (int32_t k = 0; k < 8; ++k)
		if (mp_player::record(c, k + 1).kind() == mp_player::ai) select(screen.players()[u32(k)].addr, mp_player::ai);
	select(screen.settings()[MpSetupSlot::turn_timer].addr, game.turn_timer() == -1 ? 3 : game.turn_timer().get());
	refresh_end();
}

} // namespace civ3::ui

CIV3_ADAPTER(mp_session_settings_changed, civ3::ui::mp_session_settings_changed);
CIV3_ADAPTER(mp_setup_slot_chosen, civ3::ui::mp_setup_slot_chosen);
CIV3_ADAPTER(mp_session_name_leader, civ3::ui::mp_session_name_leader);
CIV3_ADAPTER(mp_setup_slot_open, civ3::ui::mp_setup_slot_open);
CIV3_ADAPTER(mp_session_take_loaded_players, civ3::ui::mp_session_take_loaded_players);
CIV3_ADAPTER(mp_session_load_scenario, civ3::ui::mp_session_load_scenario);
CIV3_ADAPTER(mp_session_take_leader, civ3::ui::mp_session_take_leader);
