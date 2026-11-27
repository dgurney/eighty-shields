// The setup screen's pickers' own slots and what their choices set
// (civ3/include/civ3/ui/mp_setup_screen.h).

#include "civ3/crt/format.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/ui/native/text_field_group.h"
#include "civ3/ui/native/ui_styles.h"
#include "civ3/guest/bytes.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/game/audio.h"
#include "civ3/game/clamp.h"
#include "civ3/ui/native/picker.h"
#include "civ3/engine/native/window_redraw.h"
#include "civ3/ui/controls.h"
#include "civ3/engine/files.h"
#include "civ3/net/multiplayer.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/frame.h"
#include "civ3/game/map.h"
#include "civ3/net/layer.h"
#include "civ3/net/mp_object_life.h"
#include "civ3/source_literals.h"
#include "civ3/ui/source_literals.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_mp_tournament, "Scenarios\\MPTournament.biq");

} // namespace source_literals
} // namespace

#include "civ3/ui/mp_setup_screen.h"

#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/leader.h"
#include "civ3/game/game.h"
#include "civ3/game/labels.h"
#include "civ3/game/player.h"
#include "civ3/net/mp_object.h"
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


namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

int32_t civ_count(const rc::Cpu& c) { return civ3::the_scenario(c).civilization_count(); }

bool human_leader(const rc::Cpu& c) {
	return civ3::the_scenario(c).leader_count() > 0 &&
	       civ3::the_scenario(c).first_human_player() > -1;
}

biq::Leader leader(rc::Cpu& c, int32_t k) {
	return civ3::the_scenario(c).leaders()[u32(k)];
}

// The local machine's record (1 to 8), as mp_local_player_slot finds it,
// inlined.
int32_t local_slot(rc::Cpu& c, uint32_t depth) {
	if (!civ3::the_mp_object(c).unknown_1c()) return civ3::the_main_screen(c).screen_player();
	for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k)
		if (mp_player::record(c, k).id() == civ3::direct_at<civ3::net::layer_local_id>(c, depth)) return k;
	return 0;
}

} // namespace

void mp_session_name_leader(rc::Cpu& c, MpSession self, int32_t k) {
	uint8_t name_at_storage[32]{};
	uint8_t title_at_storage[24]{};
	uint8_t formal_at_storage[40]{};
	uint8_t noun_at_storage[40]{};
	uint8_t adjective_at_storage[40]{};
	uint8_t renamed_at_storage[0x104]{};
	uint8_t old_at_storage[0x104]{};
	// The names' texts where the original's frame has them, which the
	// popup's fields start from, the renamed name and the name as it was;
	// the calls go below them.
	constexpr uint32_t depth = 0x2e0;
	const gaddr<uint8_t> name_at = civ3::local_view<uint8_t[32]>(name_at_storage).ptr(), title_at = civ3::local_view<uint8_t[24]>(title_at_storage).ptr(), formal_at = civ3::local_view<uint8_t[40]>(formal_at_storage).ptr(), noun_at = civ3::local_view<uint8_t[40]>(noun_at_storage).ptr(),
	               adjective_at = civ3::local_view<uint8_t[40]>(adjective_at_storage).ptr(), renamed_at = civ3::local_view<uint8_t[0x104]>(renamed_at_storage).ptr(), old_at = civ3::local_view<uint8_t[0x104]>(old_at_storage).ptr();
	if (self.from_save()) return;
	const mp_player::Record r = mp_player::record(c, k);
	const auto local = [&] { return mp_player::record(c, local_slot(c, depth)); };
	const auto label = [&](uint32_t offset) {
		return civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
			civ3::the_text_buffer(c), civ3::text_labels(c)[(offset) / 4].get());
	};
	bool named = false;
	::civ3::Bytes(c, old_at).strcpy(civ3::bytes_of(r.name()));
	for (;;) {
		const Popup form = Popup(c, civ3::direct_at<civ3::ui::get_popup_form>(c, depth));
		civ3::direct_at<civ3::ui::popup_form_set_text>(c, depth, form, civ3::script_path(c).ptr(),
			::civ3::source_literals::str_customnames.ptr(), -1, nullptr, Popup::cancel | 0x4, nullptr);
		// The names shown: with a civilization chosen, this machine's
		// player's (the original tests the address of the record's own
		// field, never null, where it means the field's text, and takes the
		// local record's; the civilization's names are never reached), else
		// the record's own.
		int32_t gender;
		if (r.civ() < civ_count(c)) {
			::civ3::Bytes(c, adjective_at).strcpy(civ3::bytes_of(local().adjective()));
			::civ3::Bytes(c, formal_at).strcpy(civ3::bytes_of(local().formal_name()));
			::civ3::Bytes(c, name_at).strcpy(civ3::bytes_of(local().name()));
			::civ3::Bytes(c, noun_at).strcpy(civ3::bytes_of(local().noun()));
			::civ3::Bytes(c, title_at).strcpy(civ3::bytes_of(local().title()));
			gender = local().gender();
		} else {
			::civ3::Bytes(c, adjective_at).strcpy(civ3::bytes_of(r.adjective()));
			::civ3::Bytes(c, formal_at).strcpy(civ3::bytes_of(r.formal_name()));
			::civ3::Bytes(c, name_at).strcpy(civ3::bytes_of(r.name()));
			::civ3::Bytes(c, noun_at).strcpy(civ3::bytes_of(r.noun()));
			::civ3::Bytes(c, title_at).strcpy(civ3::bytes_of(r.title()));
			gender = r.gender();
		}
		const auto field = [&](uint32_t label_at, gaddr<uint8_t> text, uint32_t size) {
			civ3::direct_at<civ3::ui::text_field_group_add>(c, depth,
				form.choices_storage().text_fields(), label(label_at), text.as<const char>(), size);
		};
		field(0x388, name_at, 0x14);
		field(0x38c, formal_at, 0x14);
		field(0x390, noun_at, 0x14);
		field(0x394, adjective_at, 0xf);
		field(0x3ec, title_at, 0x17);
		const int32_t shown = direct_at<popup_show>(c, depth, form, 0, 0);
		if (self.result() == 3 || self.result() == 2) return;
		// Cancelled: the name as it was, and a hotseat or e-mail game's slot
		// opened.
		if (shown < 0) {
			const int32_t type = mp_setup::the_mp_setup(c).game_type();
			if (type == 3 || type == 4) r.kind() = mp_player::open;
			civ3::bytes_of(r.name()).strcpy(::civ3::Bytes(c, old_at));
			return;
		}
		if (form.unknown_1fd8() != 0) {
			// [guess] The script's reset button: the names cleared.
			civ3::bytes_of(r.adjective()).strcpy(::civ3::Bytes(c, ::civ3::source_literals::str_none.ptr()));
			civ3::bytes_of(r.formal_name()).strcpy(::civ3::Bytes(c, ::civ3::source_literals::str_none.ptr()));
			civ3::bytes_of(r.name()).strcpy(::civ3::Bytes(c, ::civ3::source_literals::str_none.ptr()));
			civ3::bytes_of(r.noun()).strcpy(::civ3::Bytes(c, ::civ3::source_literals::str_none.ptr()));
			civ3::bytes_of(r.title()).strcpy(::civ3::Bytes(c, ::civ3::source_literals::str_none.ptr()));
			r.gender() = 0;
		} else {
			// The names the player changed taken, the leader's with its
			// spaces made underscores; a new leader's name asks for its
			// gender too.
			bool renamed = false;
			if (::civ3::Bytes(c, name_at).str() != civ3::bytes_of(civ3::entered_text_slots(c)[0]).str()) {
				const Bytes name = civ3::bytes_of(civ3::entered_text_slots(c)[0]);
				for (uint32_t i = 0; name.at<uint8_t>(i); ++i)
					if (name.at<uint8_t>(i) == ' ') name.at<uint8_t>(i) = '_';
				civ3::bytes_of(r.name()).strcpy(civ3::bytes_of(civ3::entered_text_slots(c)[0]));
				renamed = true;
			}
			const auto take = [&](gaddr<uint8_t> shown_at, gaddr<char> entered, gaddr<char> into) {
				if (::civ3::Bytes(c, shown_at).str() != ::civ3::Bytes(c, entered).str()) ::civ3::Bytes(c, into).strcpy(::civ3::Bytes(c, entered));
			};
			take(formal_at, civ3::entered_text_slots(c)[1].ptr(), r.formal_name().ptr());
			take(noun_at, civ3::entered_text_slots(c)[2].ptr(), r.noun().ptr());
			take(adjective_at, civ3::entered_text_slots(c)[3].ptr(), r.adjective().ptr());
			take(title_at, civ3::entered_text_slots(c)[4].ptr(), r.title().ptr());
			if (renamed) {
				civ3::direct_at<civ3::engine::text_param_string>(c, depth, 0, r.name().ptr(), -1, -1);
				form.set_script_text_at(c, depth, civ3::script_path(c).ptr(), ::civ3::source_literals::str_customgender.ptr(), -1, 0, 0, 0);
				civ3::direct_at<civ3::ui::popup_add_choice>(c, depth, form.choices(), label(0x41c), 0);
				civ3::direct_at<civ3::ui::popup_add_choice>(c, depth, form.choices(), label(0x420), 1);
				form.preset() = gender;
				const int32_t chosen = direct_at<popup_show>(c, depth, form, 0, 0);
				r.gender() = chosen > 0 ? chosen : 0;
			}
		}
		// Asked again until the name is not empty and no other machine's
		// player has it: a name taken gets "_1" added, and asks again.
		if (civ3::bytes_of(r.name()).str() != ::civ3::Bytes(c, ::civ3::source_literals::str_none.ptr()).str()) named = true;
		if (!named) continue;
		for (int32_t m = 1; m <= static_cast<int32_t>(mp_player::machines); ++m) {
			if (m != k && civ3::bytes_of(mp_player::record(c, m).name()).str() == civ3::bytes_of(r.name()).str()) {
				named = false;
				::civ3::Bytes(c, renamed_at).strcpy((std::string(civ3::bytes_of(r.name()).str()) + "_1").c_str());
				civ3::bytes_of(r.name()).strcpy(::civ3::Bytes(c, renamed_at));
			}
			if (!named) break;
		}
		if (!named) continue;
		civ3::direct_at<civ3::net::set_player_name>(c, depth, r.name().ptr());
		self.owes_record()[u32(k)] = 1;
		return;
	}
}

void mp_setup_slot_open(rc::Cpu& c, MpSetupSlot self) {
	uint8_t text_storage[0x104]{};
	// The text of a civilization's choice, where the original's frame has
	// it; the calls go below it.
	constexpr uint32_t depth = 0x124;
	const gaddr<char> text = civ3::local_view<uint8_t[0x104]>(text_storage).ptr().as<char>();
	const MpSession screen = the_mp_session(c);
	for (uint32_t k = 0; k < 11; ++k) civ3::direct_at<civ3::ui::picker_close>(c, depth,
		screen.settings()[k].as<civ3::Picker>());
	for (uint32_t k = 0; k < 8; ++k) {
		civ3::direct_at<civ3::ui::picker_close>(c, depth, screen.players()[k].as<civ3::Picker>());
		civ3::direct_at<civ3::ui::picker_close>(c, depth, screen.civs()[k].as<civ3::Picker>());
	}
	screen.unknown_73f3c() = self.id();
	if (self.id() < MpSetupSlot::first_civ) {
		civ3::direct_at<civ3::ui::picker_open>(c, depth, self.as<civ3::Picker>());
		civ3::direct_at<civ3::game::play_sound_effect>(c, depth, 0x27);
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
	const ListBox drop = self.picker().drop().box();
	direct_at<name_list_clear>(c, depth, drop.base().rows());
	drop.base().selected() = 0;
	drop.top() = 0;
	drop.lines() = 0;
	const auto label = [&](uint32_t offset) {
		return civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
			civ3::the_text_buffer(c), civ3::text_labels(c)[(offset) / 4].get());
	};
	for (int32_t civ = 0; civ_count(c) >= 0 && civ <= civ_count(c); ++civ) {
		if (civ == 0) continue;
		if (civ == civ_count(c)) {
			civ3::direct_at<civ3::ui::picker_add>(c, depth, self.picker(), label(0x884), civ);
			continue;
		}
		if (!(~taken & (1u << (u32(civ) & 31)))) continue;
		if (!civ3::direct_at<civ3::biq::game_setup::is_playable>(c, depth,
			civ3::the_scenario(c).game_setup(), civ)) continue;
		Bytes(c, text).at<uint8_t>(0) = 0;
		if (human_leader(c)) {
			for (int32_t k = 0; k < civ3::the_scenario(c).leader_count(); ++k)
				if (leader(c, k).civ() == civ && leader(c, k).human() == 0) {
					const gaddr<char> ai = label(0xd80);
					::civ3::Bytes(c, text + static_cast<uint32_t>(::civ3::Bytes(c, text).str().size())).strcpy(::civ3::Bytes(c, ai));
				}
		}
		const biq::Civilization record = civ3::the_scenario(c).civilizations()[u32(civ)];
		const gaddr<const char> name = record.get_name_at(c, depth);
		::civ3::Bytes(c, text + static_cast<uint32_t>(::civ3::Bytes(c, text).str().size())).strcpy(::civ3::Bytes(c, name));
		civ3::direct_at<civ3::ui::picker_add>(c, depth, self.picker(), text, civ);
	}
	const int32_t k = self.id() - MpSetupSlot::first_civ;
	const MpSetupSlot civ_slot = screen.civs()[u32(k)];
	civ3::direct_at<civ3::ui::picker_create>(c, depth, civ_slot.picker(), 0x2ae,
		0x78 + MpSession::row_height * k, 0xea, 0x12c, screen.as<civ3::Window>(), 0);
	const Surface font_surface = civ_slot.picker().field().form().surface();
	const DrawingFont main_font = civ3::ui::font_get_at(c, depth, 0xe, 0, 0);
	direct_at<engine::surface_set_font>(c, depth, font_surface, main_font, DrawingFont::none(c), DrawingFont::none(c), DrawingFont::none(c));
	civ_slot.id() = k + MpSetupSlot::first_civ;
	// The rows' cursor on random's, inlined.
	const int32_t random = civ_count(c);
	const NameList rows = civ_slot.picker().drop().box().base().rows();
	if (const gaddr<NameNode> first = rows.first()) {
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
	civ3::direct_at<civ3::ui::picker_reset>(c, depth, civ_slot.as<civ3::Picker>());
	civ3::direct_at<civ3::ui::picker_select>(c, depth, civ_slot.as<civ3::Picker>(), civ_count(c));
	civ3::direct_at<civ3::ui::picker_open>(c, depth, self.as<civ3::Picker>());
	civ3::direct_at<civ3::game::play_sound_effect>(c, depth, 0x27);
}

// The scenario at `path` loaded for the session, with its five choices none
// (-1): where it loads, each other machine's record (2 to 8) of a person
// there gets the scenario's file, sent now where the machine has its
// session (unknown_73f6c) and marked to send (unknown_62113) where not, and
// the log says "Scenario: <the scenario's file>". Whether it loaded.
// Its frame: the choices and the log's line, whose addresses its callees
// take.
uint8_t mp_session_load_scenario(rc::Cpu& c, MpSession self, gaddr<const char> path) {
	constexpr uint32_t load_depth = 0x124, depth = 0x12c;
	civ3::storage_t<int32_t[5]> choices_storage{};
	const Array<Field<int32_t>, 5> choices = civ3::local_view<int32_t[5]>(choices_storage);
	for (uint32_t k = 0; k < choices.count; ++k) choices[k] = -1;
	const uint32_t failed = static_cast<uint32_t>(civ3::direct_at<civ3::scenario::load>(c, load_depth,
		civ3::the_scenario(c), path, nullptr, choices.ptr().as<const uint32_t>(), 1));
	if (failed) return 0;
	for (uint32_t k = 2; k <= mp_player::machines; ++k) {
		if (mp_player::record(c, k).kind() != mp_player::remote) continue;
		if (!self.joined()[k]) self.owes_scenario()[k] = 1;
		else direct_at<net::send_scenario_file>(c, depth, self.as<civ3::net::MpSession>(), static_cast<int32_t>(k));
	}
	const gaddr<char> label = civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
		civ3::the_text_buffer(c), civ3::text_labels(c)[(labels::scenario) / 4].get());
	civ3::storage_t<char[260]> line_storage{};
	const gaddr<char> line = civ3::local_view<char[260]>(line_storage).ptr();
	::civ3::Bytes(c, line).strcpy(::civ3::Bytes(c, label));
	::civ3::Bytes(c, line).strcat(::civ3::Bytes(c, ::civ3::source_literals::str_colon_space.ptr()));
	::civ3::Bytes(c, line).strcat(civ3::bytes_of(civ3::the_scenario(c).file()));
	direct_at<net::session_add_line>(c, depth, self.as<civ3::net::MpSession>(), gaddr<const char>(line), 0);
	return 1;
}

void mp_session_take_loaded_players(rc::Cpu& c, MpSession self) {
	const Game game = the_game(c);
	const int32_t type = mp_setup::the_mp_setup(c).game_type();
	game.is_offline_mp() = 1;
	civ3::direct_at<civ3::ui::picker_select>(c, 0, self.settings()[MpSetupSlot::game_type].as<civ3::Picker>(),
		type);
	for (int32_t k = 1; k <= 8; ++k) {
		const Player p = player(c, u32(k));
		const mp_player::Record r = mp_player::record(c, k);
		const MpSetupSlot slot = self.players()[u32(k - 1)];
		r.civ() = p.race();
		const uint32_t bit = 1u << (u32(p.id()) & 31);
		if (!(game.player_bits() & bit)) {
			civ3::direct_at<civ3::ui::picker_field_close>(c, 0, slot.picker());
		} else if (game.human_players() & bit) {
			if (r.id() == 0) {
				r.kind() = mp_player::person;
				civ3::direct_at<civ3::ui::picker_select>(c, 0, slot.as<civ3::Picker>(),
					static_cast<int32_t>(mp_player::person));
			}
		} else {
			r.kind() = mp_player::ai;
			civ3::direct_at<civ3::ui::picker_select>(c, 0, slot.as<civ3::Picker>(),
				static_cast<int32_t>(mp_player::ai));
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
	for (int32_t d = 0; d < civ3::the_scenario(c).leader_count(); ++d) {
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
	civ3::direct_at<civ3::ui::picker_select>(c, 0, self.civs()[u32(slot - 1)].as<civ3::Picker>(), civ);
}

void mp_session_settings_changed(rc::Cpu& c, MpSession self, int32_t id) {
	const mp_setup::MpSetup game = mp_setup::the_mp_setup(c);
	const auto hosts = [&] { return static_cast<uint8_t>(civ3::direct<civ3::net::is_multiplayer_host>(c)) != 0; };
	const auto chosen = [&](int32_t k) { return self.settings()[u32(k)].picker().chosen().get(); };
	bool changed = false;
	if (hosts()) {
		if (chosen(MpSetupSlot::game_type) != game.game_type()) {
			game.game_type() = chosen(MpSetupSlot::game_type);
			direct<net::session_make_speed_picker>(c, self.as<civ3::net::MpSession>());
			const int32_t type = game.game_type();
			if ((type == 3 || type == 4) && self.from_save()) {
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
					self.owes_record()[u32(k)] = 1;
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
	if (local_slot(c, 0) != 0 && civ3::direct_at<civ3::engine::window_shown>(c, 0,
		self.civs()[u32(local_slot(c, 0) - 1)].picker().field().as<civ3::Window>())) {
		const int32_t civ = self.civs()[u32(local_slot(c, 0) - 1)].picker().chosen();
		if (civ != mp_player::record(c, local_slot(c, 0)).civ()) {
			const int32_t chosen_civ = self.civs()[u32(local_slot(c, 0) - 1)].picker().chosen();
			mp_player::record(c, local_slot(c, 0)).civ() = chosen_civ;
			self.owes_record()[u32(local_slot(c, 0))] = 1;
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
		self.owes_record()[u32(k + 1)] = 1;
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
		if ((type == 3 || type == 4) && self.from_save()) {
			if (r.kind() != self.players()[u32(k)].picker().chosen()) self.owes_record()[u32(k + 1)] = 1;
		} else if (id > 1) {
			self.owes_record()[u32(k + 1)] = 1;
		}
	});
	if (kinds) self.hosting() = 1;
}

void mp_setup_slot_chosen(rc::Cpu& c, MpSetupSlot self) {
	uint8_t text_storage[0x104]{};
	// The path of a loaded game, the request sent for it, a message's text
	// and the old mode's choice, where the original's frame has them; the
	// calls go below them.
	constexpr uint32_t depth = 0x370;
	civ3::storage_t<char[260]> path_storage{};
	const gaddr<char> path = civ3::local_view<char[260]>(path_storage).ptr(), text = civ3::local_view<uint8_t[0x104]>(text_storage).ptr().as<char>();
	civ3::storage_t<net::SaveQueryMessage> request_storage{};
	const net::SaveQueryMessage request = civ3::local_view<net::SaveQueryMessage>(request_storage);
	const MpSession screen = the_mp_session(c);
	const mp_setup::MpSetup game = mp_setup::the_mp_setup(c);
	const Game the = the_game(c);
	const int32_t old_choice = game.game_kind();
	direct_at<mp_session_settings_changed>(c, depth, screen, self.id().get());
	const auto label = [&](uint32_t offset) {
		return civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
			civ3::the_text_buffer(c), civ3::text_labels(c)[(offset) / 4].get());
	};
	const auto hosts = [&] { return static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer_host>(c, depth)) != 0; };
	const auto select = [&](MpSetupSlot slot, int32_t id) { civ3::direct_at<civ3::ui::picker_select>(c, depth,
		slot.picker(), id); };
	const auto end = [&] {
		civ3::direct_at<civ3::game::play_sound_effect>(c, depth, 0x1b);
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
			if (mp_player::record(c, k).id()) screen.ready()[u32(k)] = 0;
	};
	// The scenario's leaders' settings, where it has a human's, its limits
	// and its rules.
	const auto take_scenario = [&] {
		if (human_leader(c)) {
			direct_at<net::records_take_leaders>(c, depth);
			civ3::direct_at<civ3::net::session_take_leader_civs>(c, depth, screen.as<civ3::net::MpSession>());
			direct_at<net::setup_take_difficulty>(c, depth);
		}
		direct_at<net::setup_take_game_rules>(c, depth);
		civ3::direct_at<civ3::net::setup_take_rules_flags>(c, depth, screen.as<civ3::net::MpSession>());
	};
	const auto reset_game = [&] {
		direct_at<scenario::load_default>(c, depth, civ3::the_scenario(c), false);
		direct_at<game::reset>(c, depth);
		civ3::direct_at<civ3::net::reset>(c, depth, civ3::the_mp_object(c));
	};
	const auto clamp_civs = [&] {
		civ3::the_map(c).civ_count() = civ3::direct_at<civ3::clamp_int>(c, depth, 8, 1, 0x1f);
	};
	// A new game of the default rules, the scenario's settings taken.
	const auto new_game = [&] {
		direct_at<net::game_type_reset>(c, depth, mp_setup::the_mp_setup(c), false);
		direct_at<mp_session_fill_players>(c, depth, screen, 0);
		screen.unknown_ccd() = 1;
		screen.from_save() = 0;
		screen.sends_scenario() = 0;
		if (old_choice) unsent();
	};
	if (self.id() != MpSetupSlot::game_mode || !hosts()) return end();
	// Not while a machine loads, nor within 7 s of Launch.
	bool ok = true;
	for (uint32_t k = 2; k <= 8 && ok; ++k)
		if (!screen.ready()[k] && (screen.from_save() || screen.sends_scenario())) ok = false;
	if ((screen.counting_down() &&
	     civ3::platform_at<platform::timer::milliseconds>(c, depth) - static_cast<uint32_t>(screen.countdown_began()) > 7000) ||
	    !ok) {
		const Popup popup = Popup(c, direct_at<get_popup_form>(c, depth));
		direct_at<popup_form_set_text>(c, depth, popup, civ3::script_path(c).ptr().as<const char>(),
		                               ::civ3::source_literals::str_mp_no_load_while_loading.ptr().as<const char>(), -1, nullptr, 0u, nullptr);
		direct_at<popup_show>(c, depth, popup, 0, 0);
		select(screen.settings()[MpSetupSlot::game_mode], game.game_kind());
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
		civ3::direct_at<civ3::net::reset>(c, depth, civ3::the_mp_object(c));
		const gaddr<const char> file = choice == 1 ? ::civ3::source_literals::str_none.ptr() : ::source_literals::str_mp_tournament.ptr();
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
		screen.from_save() = 0;
		screen.sends_scenario() = 1;
		if (choice == 1)
			for (int32_t k = 1; k <= 8; ++k)
				if (mp_player::record(c, k).player() > direct_at<mp_session_player_limit>(c, depth))
					mp_player::record(c, k).player() = 1;
		unsent();
		return refresh_end();
	}
	if (choice != 2 || !hosts()) return end();
	// A saved game, which every other machine is asked for.
	Bytes(c, path).at<uint8_t>(0) = 0;
	direct_at<save::load_game_dialog>(c, depth, gaddr<char>(path));
	for (uint32_t k = 0; k < 11; ++k) civ3::direct_at<civ3::ui::picker_close>(c, depth,
		screen.settings()[k].as<civ3::Picker>());
	for (uint32_t k = 0; k < 8; ++k) {
		civ3::direct_at<civ3::ui::picker_close>(c, depth, screen.players()[k].as<civ3::Picker>());
		civ3::direct_at<civ3::ui::picker_close>(c, depth, screen.civs()[k].as<civ3::Picker>());
	}
	if (!Bytes(c, path).at<uint8_t>(0)) {
		game.game_kind() = 0;
		reset_game();
		civ3::the_map(c).civ_count() = 8;
		screen.unknown_73fc0() = 0;
		if (human_leader(c)) {
			// mp_records_take_leaders inlined: each leader's name and
			// gender where the dword at its 0x70, the next leader's second,
			// is set (kept).
			const Ptr<biq::Leader> leaders = civ3::the_scenario(c).leaders();
			for (int32_t d = 0; d < civ3::the_scenario(c).leader_count(); ++d) {
				const biq::Leader l = leaders[u32(d)];
				if (!leaders[u32(d + 1)].custom_civ_data()) continue;
				const mp_player::Record r = mp_player::record(c, d + 1);
				if (!l.name().get().empty()) civ3::bytes_of(r.name()).strcpy(civ3::bytes_of(l.name()));
				r.gender() = l.gender();
			}
			civ3::direct_at<civ3::net::session_take_leader_civs>(c, depth, screen.as<civ3::net::MpSession>());
			const int32_t difficulty = leader(c, civ3::the_scenario(c).first_human_player()).difficulty();
			if (difficulty != -2) game.difficulty() = difficulty;
		}
		direct_at<net::setup_take_game_rules>(c, depth);
		civ3::direct_at<civ3::net::setup_take_rules_flags>(c, depth, screen.as<civ3::net::MpSession>());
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
		select(screen.players()[u32(k + 1)], r.kind());
	}
	screen.from_save() = 1;
	screen.sends_scenario() = 0;
	unsent();
	civ3::direct_at<civ3::net::records_take_save_players>(c, depth, screen.as<civ3::net::MpSession>());
	for (int32_t k = 2; k <= 8; ++k) {
		if (!mp_player::record(c, k).id()) continue;
		const gaddr<char> format = label(0xc);
		crt::sprintf_msvc(c, depth, text, format, k);
		civ3::direct_at<civ3::net::session_add_line>(c, depth, screen.as<civ3::net::MpSession>(), text,
			0x80000000u);
		direct_at<window_refresh>(c, depth, screen.form());
		civ3::direct_at<civ3::engine::window_present>(c, depth, screen.as<civ3::Form>(), 0);
		civ3::direct_at<civ3::net::send_player>(c, depth, screen.as<civ3::net::MpSession>(), k, 0);
		uint8_t guid[16];
		for (uint32_t w = 0; w < std::size(guid); ++w) guid[w] = save_guid(c)[w].get();
		direct_at<net::message_make>(c, depth, request.head(), net::MessageKind::save_query,
		                             uint32_t{sizeof(net::SaveQueryMessageLayout)}, 0u, 0);
		civ3::bytes_of(request.path()).strcpy(::civ3::Bytes(c, path));
		for (uint32_t w = 0; w < std::size(guid); ++w) request.guid()[w] = guid[w];
		civ3::direct_at<civ3::net::message_send>(c, depth, k, request.as<civ3::net::MessageHead>(),
			net::guaranteed);
	}
	Bytes(c, text).at<uint8_t>(0) = 0;
	::civ3::Bytes(c, text).strcpy(::civ3::Bytes(c, label(0x8)));
	civ3::direct_at<civ3::net::session_add_line>(c, depth, screen.as<civ3::net::MpSession>(), text, 0x80000000u);
	direct_at<window_refresh>(c, depth, screen.form());
	// The loaded game's players: the AI's where no person plays, closed
	// where none does.
	for (int32_t k = 1; k <= 8; ++k) {
		const Player p = player(c, u32(k));
		const mp_player::Record r = mp_player::record(c, k);
		const MpSetupSlot players = screen.players()[u32(k - 1)], civs = screen.civs()[u32(k - 1)];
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
		game.game_type() = civ3::the_mp_object(c).game_type().get();
		direct_at<net::session_make_speed_picker>(c, depth, screen.as<civ3::net::MpSession>());
		game.turn_timer() = civ3::the_mp_object(c).turn_timer().get();
		loaded_players = false;
	}
	if (loaded_players) direct_at<mp_session_take_loaded_players>(c, depth, screen);
	game.rules() = the.flags();
	direct_at<mp_session_fill_players>(c, depth, screen, 0);
	for (int32_t k = 0; k < 8; ++k)
		if (mp_player::record(c, k + 1).kind() == mp_player::ai) select(screen.players()[u32(k)], mp_player::ai);
	select(screen.settings()[MpSetupSlot::turn_timer], game.turn_timer() == -1 ? 3 : game.turn_timer().get());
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
