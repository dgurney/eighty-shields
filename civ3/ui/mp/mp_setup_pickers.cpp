// The setup screen's pickers' own slots and what their choices set
// (civ3/include/civ3/ui/mp_setup_screen.h).

#include "civ3/crt/format.h"
#include "civ3/net/state.h"
#include "civ3/engine/state.h"
#include "civ3/engine/drawing.h"
#include "civ3/ui/text_field_group.h"
#include "civ3/ui/ui_styles.h"
#include "civ3/engine/snippets.h"
#include "civ3/engine/text.h"
#include "civ3/game/audio.h"
#include "civ3/game/clamp.h"
#include "civ3/ui/picker.h"
#include "civ3/engine/window.h"
#include "civ3/ui/controls.h"
#include "civ3/engine/files.h"
#include "civ3/net/multiplayer.h"
#include "civ3/ui/main_screen.h"
#include "civ3/globals.h"
#include "civ3/game/map.h"
#include "civ3/net/layer.h"
#include "civ3/net/mp_object_life.h"
#include "civ3/source_literals.h"
#include "civ3/text.h"
#include "civ3/ui/source_literals.h"
#include "civ3/exe_names.h"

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
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

namespace civ3::ui {

namespace {

bool human_leader() {
	return civ3::the_scenario().leader_count > 0 &&
	       civ3::the_scenario().first_human_player > -1;
}

biq::Leader* leader(int32_t k) {
	return &civ3::the_scenario().leaders[k];
}

// The local machine's record (1 to 8), as mp_local_player_slot finds it,
// inlined.
int32_t local_slot() {
	if (!civ3::the_mp_object().unknown_1c) return civ3::the_main_screen().screen_player;
	for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k)
		if (mp_player::record(k)->id == civ3::net::layer_local_id()) return k;
	return 0;
}

} // namespace

} // namespace civ3::ui

void civ3::MpSession::name_leader(int32_t k) {
	MpSession* self = this;
	// The names' texts where the original's frame has them, which the
	// popup's fields start from, the renamed name and the name as it was;
	// the calls go below them.
	civ3::FixedString<32> name_at{};
	civ3::FixedString<24> title_at{};
	civ3::FixedString<40> formal_at{};
	civ3::FixedString<40> noun_at{};
	civ3::FixedString<40> adjective_at{};
	// The name and "_1": a name of 0x102 or 0x103 bytes, which the layer carries,
	// runs past the original's 0x104 bytes of its frame, so it has room for both.
	civ3::FixedString<0x104 + 2> renamed_at{};
	civ3::FixedString<0x104> old_at{};
	if (self->from_save) return;
	mp_player::Record* r = mp_player::record(k);
	const auto local = [&] { return mp_player::record(ui::local_slot()); };
	const auto label = [&](uint32_t offset) {
		return civ3::the_text_buffer().check_ptr(civ3::text_labels()[static_cast<int32_t>((offset) / 4)]);
	};
	bool named = false;
	old_at.assign(r->name.view());
	for (;;) {
		Popup* form = static_cast<Popup*>(civ3::ui::get_popup_form());
		form->form_set_text(civ3::script_path().ptr(), ::civ3::source_literals::str_customnames.ptr(), -1, nullptr, Popup::cancel | 0x4, nullptr);
		// The names shown: with a civilization chosen, this machine's
		// player's (the original tests the address of the record's own
		// field, never null, where it means the field's text, and takes the
		// local record's; the civilization's names are never reached), else
		// the record's own.
		int32_t gender;
		if (r->civ < civ3::the_scenario().civilization_count) {
			adjective_at.assign(local()->adjective.view());
			formal_at.assign(local()->formal_name.view());
			name_at.assign(local()->name.view());
			noun_at.assign(local()->noun.view());
			title_at.assign(local()->title.view());
			gender = local()->gender;
		} else {
			adjective_at.assign(r->adjective.view());
			formal_at.assign(r->formal_name.view());
			name_at.assign(r->name.view());
			noun_at.assign(r->noun.view());
			title_at.assign(r->title.view());
			gender = r->gender;
		}
		const auto field = [&](uint32_t label_at, const char* text, uint32_t size) {
			form->choices_storage.text_fields()->add(label(label_at), text, size);
		};
		field(0x388, name_at.ptr(), 0x14);
		field(0x38c, formal_at.ptr(), 0x14);
		field(0x390, noun_at.ptr(), 0x14);
		field(0x394, adjective_at.ptr(), 0xf);
		field(0x3ec, title_at.ptr(), 0x17);
		const int32_t shown = form->show(0, 0);
		if (self->result == 3 || self->result == 2) return;
		// Cancelled: the name as it was, and a hotseat or e-mail game's slot
		// opened.
		if (shown < 0) {
			const int32_t type = mp_setup::the_mp_setup().game_type;
			if (type == 3 || type == 4) r->kind = mp_player::open;
			r->name.assign(old_at.view());
			return;
		}
		if (form->unknown_1fd8 != 0) {
			// [guess] The script's reset button: the names cleared.
			const std::string_view none = cstr::view((::civ3::source_literals::str_none.ptr()));
			r->adjective.assign(none);
			r->formal_name.assign(none);
			r->name.assign(none);
			r->noun.assign(none);
			r->title.assign(none);
			r->gender = 0;
		} else {
			// The names the player changed taken, the leader's with its
			// spaces made underscores; a new leader's name asks for its
			// gender too.
			bool renamed = false;
			if (name_at.view() != snippet_state::entered_text()[0].view()) {
				char* const name = snippet_state::entered_text()[0].data();
				for (uint32_t i = 0; name[i]; ++i)
					if (name[i] == ' ') name[i] = '_';
				r->name.assign(snippet_state::entered_text()[0].view());
				renamed = true;
			}
			const auto take = [&](std::string_view shown, char* entered, char* into) {
				if (shown != cstr::view(entered)) cstr::copy(into, cstr::view(entered));
			};
			take(formal_at.view(), snippet_state::entered_text()[1].ptr(), r->formal_name.ptr());
			take(noun_at.view(), snippet_state::entered_text()[2].ptr(), r->noun.ptr());
			take(adjective_at.view(), snippet_state::entered_text()[3].ptr(), r->adjective.ptr());
			take(title_at.view(), snippet_state::entered_text()[4].ptr(), r->title.ptr());
			if (renamed) {
				civ3::engine::text_param_string(0, r->name.ptr(), -1, -1);
				form->set_script_text(civ3::script_path().ptr(), ::civ3::source_literals::str_customgender.ptr(), -1, 0, 0, 0);
				form->choices()->add_choice(label(0x41c), 0);
				form->choices()->add_choice(label(0x420), 1);
				form->preset = gender;
				const int32_t chosen = form->show(0, 0);
				r->gender = chosen > 0 ? chosen : 0;
			}
		}
		// Asked again until the name is not empty and no other machine's
		// player has it: a name taken gets "_1" added, and asks again.
		if (r->name.view() != cstr::view((::civ3::source_literals::str_none.ptr()))) named = true;
		if (!named) continue;
		for (int32_t m = 1; m <= static_cast<int32_t>(mp_player::machines); ++m) {
			if (m != k && mp_player::record(m)->name.view() == r->name.view()) {
				named = false;
				renamed_at.assign(r->name.view());
				renamed_at.append("_1");
				// The strcpy back into the record: a name past its 0x104 bytes puts
				// the rest, its NUL included, at the start of formal_name, which
				// the record's message carries.
				const std::string_view renamed = renamed_at.view();
				if (renamed.size() < r->name.capacity) {
					r->name.assign(renamed);
				} else {
					r->name.assign_n(renamed, r->name.capacity);
					const std::string_view rest = renamed.substr(r->name.capacity);
					std::memcpy(r->formal_name.data(), rest.data(), rest.size());
					r->formal_name[rest.size()] = 0;
				}
			}
			if (!named) break;
		}
		if (!named) continue;
		civ3::net::set_player_name(r->name.ptr());
		self->owes_record[k] = 1;
		return;
	}
}

void civ3::MpSetupSlot::open_slot() {
	MpSetupSlot* self = this;
	// The text of a civilization's choice, where the original's frame has
	// it; the calls go below it.
	civ3::FixedString<0x104> text{};
	MpSession* screen = &the_mp_session();
	for (uint32_t k = 0; k < 11; ++k) static_cast<civ3::Picker*>(&screen->settings[k])->close();
	for (uint32_t k = 0; k < 8; ++k) {
		static_cast<civ3::Picker*>(&screen->players[k])->close();
		static_cast<civ3::Picker*>(&screen->civs[k])->close();
	}
	screen->unknown_73f3c = self->id;
	if (self->id < MpSetupSlot::first_civ) {
		static_cast<civ3::Picker*>(self)->open_list();
		civ3::game::play_sound_effect(0x27);
		return;
	}
	// A civilization's picker made anew: the civilizations that no other
	// slot has, playable, each with the AI's mark of a scenario's leader of
	// it, and random.
	uint32_t taken = 0;
	for (int32_t k = 1; k <= 8; ++k) {
		const int32_t civ = mp_player::record(k)->civ;
		if (civ < civ3::the_scenario().civilization_count && k != ui::local_slot()) taken |= 1u << (static_cast<uint32_t>(civ) & 31);
	}
	ListBox* drop = self->drop()->box();
	drop->base()->rows.clear_names();
	drop->base()->selected = 0;
	drop->top = 0;
	drop->lines = 0;
	const auto label = [&](uint32_t offset) {
		return civ3::the_text_buffer().check_ptr(civ3::text_labels()[static_cast<int32_t>((offset) / 4)]);
	};
	for (int32_t civ = 0; civ3::the_scenario().civilization_count >= 0 && civ <= civ3::the_scenario().civilization_count; ++civ) {
		if (civ == 0) continue;
		if (civ == civ3::the_scenario().civilization_count) {
			self->add(label(0x884), civ);
			continue;
		}
		if (!(~taken & (1u << (static_cast<uint32_t>(civ) & 31)))) continue;
		if (!civ3::the_scenario().game_setup.is_playable(civ)) continue;
		text[0] = 0;
		if (ui::human_leader()) {
			for (int32_t k = 0; k < civ3::the_scenario().leader_count; ++k)
				if (ui::leader(k)->civ == civ && ui::leader(k)->human == 0) {
					char* const ai = label(0xd80);
					text.append(cstr::view(ai));
				}
		}
		biq::Civilization* record = &civ3::the_scenario().civilizations[civ];
		const char* const name = record->get_name();
		text.append(cstr::view(name));
		self->add(text.ptr(), civ);
	}
	const int32_t k = self->id - MpSetupSlot::first_civ;
	MpSetupSlot* civ_slot = &screen->civs[k];
	civ_slot->create(0x2ae, 0x78 + MpSession::row_height * k, 0xea, 0x12c, static_cast<civ3::Window*>(screen), 0);
	Surface* font_surface = &civ_slot->field;
	DrawingFont* main_font = civ3::ui::font_get(0xe, 0);
	font_surface->Surface::set_font(main_font, nullptr, nullptr, nullptr);
	civ_slot->id = k + MpSetupSlot::first_civ;
	// The rows' cursor on random's, inlined.
	const int32_t random = civ3::the_scenario().civilization_count;
	NameList* rows = &civ_slot->drop()->box()->base()->rows;
	if (NameNode* first = rows->first) {
		rows->index = 0;
		rows->cursor = first;
		const int32_t count = rows->count;
		for (int32_t i = 0; i < count; ++i) {
			NameNode* node(rows->cursor);
			if (node->id == random) break;
			rows->index += 1;
			rows->cursor = node->next;
		}
	}
	static_cast<civ3::Picker*>(civ_slot)->reset();
	static_cast<civ3::Picker*>(civ_slot)->select(civ3::the_scenario().civilization_count);
	static_cast<civ3::Picker*>(self)->open_list();
	civ3::game::play_sound_effect(0x27);
}

// The scenario at `path` loaded for the session, with its five choices none
// (-1): where it loads, each other machine's record (2 to 8) of a person
// there gets the scenario's file, sent now where the machine has its
// session (unknown_73f6c) and marked to send (unknown_62113) where not, and
// the log says "Scenario: <the scenario's file>". Whether it loaded.
// Its frame: the choices and the log's line, whose addresses its callees
// take.
uint8_t civ3::MpSession::load_scenario(const char* path) {
	MpSession* self = this;
	int32_t choices_storage[5]{};
	auto&& choices = choices_storage;
	for (uint32_t k = 0; k < std::size(choices); ++k) choices[k] = -1;
	const uint32_t failed = static_cast<uint32_t>(civ3::the_scenario().load(path, nullptr, reinterpret_cast<const uint32_t*>(choices), 1));
	if (failed) return 0;
	for (uint32_t k = 2; k <= mp_player::machines; ++k) {
		if (mp_player::record(k)->kind != mp_player::remote) continue;
		if (!self->joined[k]) self->owes_scenario[k] = 1;
		else static_cast<civ3::net::MpSession*>(self)->send_scenario_file(static_cast<int32_t>(k));
	}
	char* const label = civ3::the_text_buffer().check_ptr(civ3::text_labels()[static_cast<int32_t>((labels::scenario) / 4)]);
	civ3::FixedString<260> line{};
	line.assign(cstr::view(label));
	line.append(cstr::view((::civ3::source_literals::str_colon_space.ptr())));
	line.append(civ3::the_scenario().file.view());
	static_cast<civ3::net::MpSession*>(self)->add_line(static_cast<const char*>(line.ptr()), 0);
	return 1;
}

void civ3::MpSession::take_loaded_players() {
	MpSession* self = this;
	Game* game = &the_game();
	const int32_t type = mp_setup::the_mp_setup().game_type;
	game->is_offline_mp = 1;
	static_cast<civ3::Picker*>(&self->settings[MpSetupSlot::game_type])->select(type);
	for (int32_t k = 1; k <= 8; ++k) {
		Player* p = player(k);
		mp_player::Record* r = mp_player::record(k);
		MpSetupSlot* slot = &self->players[k - 1];
		r->civ = p->race;
		const uint32_t bit = 1u << (static_cast<uint32_t>(p->id) & 31);
		if (!(game->player_bits & bit)) {
			slot->close_field();
		} else if (game->human_players & bit) {
			if (r->id == 0) {
				r->kind = mp_player::person;
				static_cast<civ3::Picker*>(slot)->select(static_cast<int32_t>(mp_player::person));
			}
		} else {
			r->kind = mp_player::ai;
			static_cast<civ3::Picker*>(slot)->select(static_cast<int32_t>(mp_player::ai));
		}
	}
}

void civ3::MpSession::take_leader(int32_t slot) {
	MpSession* self = this;
	mp_player::Record* r = mp_player::record(slot);
	if (!ui::human_leader()) {
		r->civ = civ3::the_scenario().civilization_count;
		return;
	}
	// The first of the scenario's human leaders and the first of its AI's
	// that no other open slot plays.
	int32_t human = -1, ai = -1;
	for (int32_t d = 0; d < civ3::the_scenario().leader_count; ++d) {
		if (human >= 0 && ai >= 0) break;
		const bool is_human = ui::leader(d)->human != 0;
		if ((is_human ? human : ai) >= 0) continue;
		bool taken = false;
		for (int32_t j = 0; j < 8 && !taken; ++j) {
			mp_player::Record* o = mp_player::record(j + 1);
			if (o->kind != mp_player::closed && j + 1 != slot && o->player - 1 == d) taken = true;
		}
		if (taken) continue;
		if (is_human) human = d;
		else ai = d;
	}
	int32_t p;
	if (r->kind == mp_player::ai) p = ai >= 0 ? ai + 1 : human + 1;
	else if (human >= 0) p = human + 1;
	else p = ai >= 0 ? ai + 1 : human + 1;
	if (p <= 1) p = 1;
	r->player = p;
	const int32_t civ = ui::leader(p - 1)->civ;
	r->civ = civ;
	static_cast<civ3::Picker*>(&(self->civs[slot - 1]))->select(civ);
}

void civ3::MpSession::settings_changed(int32_t id) {
	MpSession* self = this;
	mp_setup::MpSetup* game = &mp_setup::the_mp_setup();
	const auto hosts = [&] { return static_cast<uint8_t>(civ3::net::is_multiplayer_host()) != 0; };
	const auto chosen = [&](int32_t k) { return self->settings[k].chosen; };
	bool changed = false;
	if (hosts()) {
		if (chosen(MpSetupSlot::game_type) != game->game_type) {
			game->game_type = chosen(MpSetupSlot::game_type);
			static_cast<civ3::net::MpSession*>(self)->make_speed_picker();
			const int32_t type = game->game_type;
			if ((type == 3 || type == 4) && self->from_save) {
				self->take_loaded_players();
			} else {
				// Every machine's slot its host's, and a person's slot the
				// AI's where no machine has it.
				for (int32_t k = 1; k <= 8; ++k)
					if (mp_player::record(k)->id) mp_player::record(k)->kind = mp_player::remote;
				for (int32_t k = 1; k <= 8; ++k) {
					mp_player::Record* r = mp_player::record(k);
					if (r->kind != mp_player::person) continue;
					r->kind = r->id ? mp_player::remote : mp_player::ai;
					self->owes_record[k] = 1;
				}
			}
			self->fill_players(1);
			changed = true;
		}
		// The turn timer, none (-1) for its last choice.
		const int32_t timer = chosen(MpSetupSlot::turn_timer);
		if (timer != game->turn_timer && !(game->turn_timer == -1 && timer == 3)) {
			game->turn_timer = timer;
			if (timer >= 3) game->turn_timer = -1;
			changed = true;
		}
		const auto take = [&](int32_t& setting, int32_t value) {
			if (value == setting) return;
			setting = value;
			changed = true;
		};
		take(game->world_size, chosen(MpSetupSlot::world_size));
		take(game->barbarians, chosen(MpSetupSlot::barbarians) - 1);
		take(game->landmass, chosen(MpSetupSlot::land_mass));
		take(game->ocean_coverage, chosen(MpSetupSlot::water));
		take(game->aridity, chosen(MpSetupSlot::climate));
		take(game->temperature, chosen(MpSetupSlot::temperature));
		take(game->age, chosen(MpSetupSlot::age));
		take(game->difficulty, chosen(MpSetupSlot::difficulty));
		if (changed) {
			self->hosting = 1;
			self->redraw = 1;
		}
	}
	// The local player's civilization from its picker, where it shows.
	if (ui::local_slot() != 0 && static_cast<civ3::Window*>(&self->civs[ui::local_slot() - 1].field)->Window::shown()) {
		const int32_t civ = self->civs[ui::local_slot() - 1].chosen;
		if (civ != mp_player::record(ui::local_slot())->civ) {
			const int32_t chosen_civ = self->civs[ui::local_slot() - 1].chosen;
			mp_player::record(ui::local_slot())->civ = chosen_civ;
			self->owes_record[ui::local_slot()] = 1;
			self->redraw = 1;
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
		if (k + 1 == ui::local_slot()) return;
		mp_player::Record* r = mp_player::record(k + 1);
		if (r->kind != mp_player::ai && r->kind != mp_player::person) return;
		const int32_t civ = self->civs[k].chosen;
		if (r->civ == civ || r->civ < 0) return;
		r->civ = civ;
		self->owes_record[k + 1] = 1;
		self->redraw = 1;
	});
	bool kinds = false;
	each([&](int32_t k) {
		mp_player::Record* r = mp_player::record(k + 1);
		const int32_t kind = r->kind;
		const int32_t to = self->players[k].chosen;
		if (kind == mp_player::remote || to == kind) return;
		r->civ = civ3::the_scenario().civilization_count;
		r->kind = to;
		kinds = true;
		self->take_leader(k + 1);
		int32_t type = game->game_type;
		if ((type == 3 || type == 4) && r->kind == mp_player::person && id - MpSetupSlot::first_player == k) {
			self->name_leader(k + 1);
			self->fill_players(0);
			type = game->game_type;
		}
		if ((type == 3 || type == 4) && self->from_save) {
			if (r->kind != self->players[k].chosen) self->owes_record[k + 1] = 1;
		} else if (id > 1) {
			self->owes_record[k + 1] = 1;
		}
	});
	if (kinds) self->hosting = 1;
}

void civ3::MpSetupSlot::choice_changed() {
	MpSetupSlot* self = this;
	civ3::FixedString<0x104> text{};
	// The path of a loaded game, the request sent for it, a message's text
	// and the old mode's choice, where the original's frame has them; the
	// calls go below them.
	civ3::FixedString<260> path{};
	net::SaveQueryMessage request_storage{};
	net::SaveQueryMessage* request = &request_storage;
	MpSession* screen = &the_mp_session();
	mp_setup::MpSetup* game = &mp_setup::the_mp_setup();
	Game* the = &the_game();
	const int32_t old_choice = game->game_kind;
	screen->settings_changed(self->id);
	const auto label = [&](uint32_t offset) {
		return civ3::the_text_buffer().check_ptr(civ3::text_labels()[static_cast<int32_t>((offset) / 4)]);
	};
	const auto hosts = [&] { return static_cast<uint8_t>(civ3::net::is_multiplayer_host()) != 0; };
	const auto select = [&](MpSetupSlot* slot, int32_t id) { slot->select(id); };
	const auto end = [&] {
		civ3::game::play_sound_effect(0x1b);
		screen->unknown_73f3c = -1;
	};
	const auto refresh_end = [&] {
		ui::window_refresh(screen);
		screen->hosting = 1;
		end();
	};
	// The machines' marks of having this machine's setup cleared.
	const auto unsent = [&] {
		for (int32_t k = 0; k <= 8; ++k)
			if (mp_player::record(k)->id) screen->ready[k] = 0;
	};
	// The scenario's leaders' settings, where it has a human's, its limits
	// and its rules.
	const auto take_scenario = [&] {
		if (ui::human_leader()) {
			net::records_take_leaders();
			static_cast<civ3::net::MpSession*>(screen)->take_leader_civs();
			net::setup_take_difficulty();
		}
		net::setup_take_game_rules();
		static_cast<civ3::net::MpSession*>(screen)->take_rules_flags();
	};
	const auto reset_game = [&] {
		civ3::the_scenario().load_default(false);
		game::reset();
		civ3::the_mp_object().MpObject::reset();
	};
	const auto clamp_civs = [&] {
		civ3::the_map().civ_count = civ3::clamp_int(8, 1, 0x1f);
	};
	// A new game of the default rules, the scenario's settings taken.
	const auto new_game = [&] {
		net::game_type_reset(&mp_setup::the_mp_setup(), false);
		screen->fill_players(0);
		screen->unknown_ccd = 1;
		screen->from_save = 0;
		screen->sends_scenario = 0;
		if (old_choice) unsent();
	};
	if (self->id != MpSetupSlot::game_mode || !hosts()) return end();
	// Not while a machine loads, nor within 7 s of Launch.
	bool ok = true;
	for (uint32_t k = 2; k <= 8 && ok; ++k)
		if (!screen->ready[k] && (screen->from_save || screen->sends_scenario)) ok = false;
	if ((screen->counting_down &&
	     platform::timer::milliseconds() - static_cast<uint32_t>(screen->countdown_began) > 7000) ||
	    !ok) {
		Popup* popup = static_cast<Popup*>(ui::get_popup_form());
		popup->form_set_text(static_cast<const char*>(civ3::script_path().ptr()), ::civ3::source_literals::str_mp_no_load_while_loading.ptr(), -1, nullptr, 0u, nullptr);
		popup->show(0, 0);
		select(&screen->settings[MpSetupSlot::game_mode], game->game_kind);
		return;
	}
	const int32_t choice = screen->settings[MpSetupSlot::game_mode].chosen;
	game->game_kind = choice;
	if (choice == 0) {
		// Standard: the victories' mode of the rules (rules_hit's), the old
		// choice's where they set none.
		const uint32_t rules = game->rules;
		const bool victories = (rules & 0x1001f) != 0;
		int32_t mode = old_choice, count = 0;
		for (uint32_t bit = 0; bit < 5; ++bit) {
			if (rules & (0x400u << bit)) {
				mode = 4 + static_cast<int32_t>(bit);
				++count;
			}
		}
		if (victories) game->game_rules = count == 0 ? 0 : count == 1 ? mode : 9;
		else game->game_rules = count == 1 ? mode : 9;
		reset_game();
		clamp_civs();
		mp_player::record(1)->kind = mp_player::remote;
		screen->unknown_73fc0 = 0;
		take_scenario();
		new_game();
		mp_player::record(1)->kind = mp_player::remote;
		screen->hosting = 1;
		ui::window_refresh(screen);
		return end();
	}
	game->game_rules = choice;
	if (choice == 1 || choice == 3) {
		// A scenario, or the tournament's.
		civ3::the_mp_object().MpObject::reset();
		const char* const file = choice == 1 ? ::civ3::source_literals::str_none.ptr() : ::source_literals::str_mp_tournament.ptr();
		const uint8_t loaded = static_cast<uint8_t>(screen->load_scenario(file));
		if (choice == 1 && !loaded) {
			game->game_kind = 0;
			reset_game();
			clamp_civs();
			screen->unknown_73fc0 = 0;
			take_scenario();
			new_game();
			return refresh_end();
		}
		screen->unknown_73fc0 = 0;
		take_scenario();
		screen->unknown_ccd = 0;
		screen->from_save = 0;
		screen->sends_scenario = 1;
		if (choice == 1)
			for (int32_t k = 1; k <= 8; ++k)
				if (mp_player::record(k)->player > ui::mp_session_player_limit())
					mp_player::record(k)->player = 1;
		unsent();
		return refresh_end();
	}
	if (choice != 2 || !hosts()) return end();
	// A saved game, which every other machine is asked for.
	path[0] = 0;
	save::load_game_dialog(path.ptr());
	for (uint32_t k = 0; k < 11; ++k) static_cast<civ3::Picker*>(&screen->settings[k])->close();
	for (uint32_t k = 0; k < 8; ++k) {
		static_cast<civ3::Picker*>(&screen->players[k])->close();
		static_cast<civ3::Picker*>(&screen->civs[k])->close();
	}
	if (!path[0]) {
		game->game_kind = 0;
		reset_game();
		civ3::the_map().civ_count = 8;
		screen->unknown_73fc0 = 0;
		if (ui::human_leader()) {
			// mp_records_take_leaders inlined: each leader's name and
			// gender where the dword at its 0x70, the next leader's second,
			// is set (kept).
			biq::Leader* leaders = civ3::the_scenario().leaders;
			for (int32_t d = 0; d < civ3::the_scenario().leader_count; ++d) {
				biq::Leader* l = &leaders[d];
				if (!leaders[d + 1].custom_civ_data) continue;
				mp_player::Record* r = mp_player::record(d + 1);
				if (!l->name.empty()) r->name.assign(l->name.view());
				r->gender = l->gender;
			}
			static_cast<civ3::net::MpSession*>(screen)->take_leader_civs();
			const int32_t difficulty = ui::leader(civ3::the_scenario().first_human_player)->difficulty;
			if (difficulty != -2) game->difficulty = difficulty;
		}
		net::setup_take_game_rules();
		static_cast<civ3::net::MpSession*>(screen)->take_rules_flags();
		new_game();
		return refresh_end();
	}
	// The loaded game's limits.
	game->turn_limit = 0x21c;
	game->victory_points = 50000;
	game->time_limit = static_cast<int32_t>(the->time_limit / 60000);
	game->victory[0] = 1;
	game->victory[1] = 20000;
	game->victory[2] = 100000;
	game->victory[3] = 0x42;
	game->victory[4] = 0x42;
	game->victory[5] = 10;
	game->victory[6] = 10;
	game->victory[7] = 5;
	game->victory[8] = 100;
	game->victory[9] = 25;
	game->victory[10] = 1000;
	game->gold_for_capture = 0;
	// Each slot's kind but the hosts' and the AI's open, shown in the next
	// slot's picker. After the last the original's select runs on the chat
	// field, which is no picker: its id lands on the field's mouse-move sound
	// (event_hooks[2], where the picker has `chosen`), and its test of its
	// field's open style reads the messages' bar's up arrow's
	// input_callbacks[3], which nothing sets, so it stops there. An open
	// slot's id is no sound; another's is a bad pointer that the field's next
	// mouse move plays, where the original fails, so the rewrite ends the
	// game at the write.
	for (int32_t k = 0; k < 8; ++k) {
		mp_player::Record* r = mp_player::record(k + 1);
		if (r->kind != mp_player::remote && r->kind != mp_player::ai) r->kind = mp_player::open;
		if (k + 1 < static_cast<int32_t>(std::size(screen->players))) {
			select(&screen->players[k + 1], r->kind);
			continue;
		}
		if (r->kind != mp_player::open)
			platform::fatal("a loaded game's eighth slot's kind written over the chat field's mouse-move sound");
		screen->chat_field.event_hooks[2] = nullptr;
	}
	screen->from_save = 1;
	screen->sends_scenario = 0;
	unsent();
	static_cast<civ3::net::MpSession*>(screen)->take_save_players();
	for (int32_t k = 2; k <= 8; ++k) {
		if (!mp_player::record(k)->id) continue;
		char* const format = label(0xc);
		crt::sprintf_msvc(text.ptr(), format, k);
		static_cast<civ3::net::MpSession*>(screen)->add_line(text.ptr(), 0x80000000u);
		ui::window_refresh(screen);
		static_cast<civ3::Form*>(screen)->Form::present_window(0);
		static_cast<civ3::net::MpSession*>(screen)->send_player(k, 0);
		uint8_t guid[16];
		for (uint32_t w = 0; w < std::size(guid); ++w) guid[w] = save_guid()[w];
		request->head.MessageHead::make(net::MessageKind::save_query, uint32_t{sizeof(net::SaveQueryMessage)}, 0u, 0);
		request->path.assign(path.view());
		for (uint32_t w = 0; w < std::size(guid); ++w) request->guid[w] = guid[w];
		civ3::net::message_send(k, reinterpret_cast<civ3::net::MessageHead*>(request), net::guaranteed);
	}
	text[0] = 0;
	text.assign(cstr::view((label(0x8))));
	static_cast<civ3::net::MpSession*>(screen)->add_line(text.ptr(), 0x80000000u);
	ui::window_refresh(screen);
	// The loaded game's players: the AI's where no person plays, closed
	// where none does.
	for (int32_t k = 1; k <= 8; ++k) {
		Player* p = player(k);
		mp_player::Record* r = mp_player::record(k);
		MpSetupSlot* players = &screen->players[k - 1], *civs = &screen->civs[k - 1];
		uint32_t bit = 1u << (static_cast<uint32_t>(p->id) & 31);
		if ((the->player_bits & bit) && p->id != 0 && !(the->human_players & bit) && r->kind != mp_player::remote) {
			r->kind = mp_player::ai;
			select(players, mp_player::ai);
			select(civs, r->civ);
		}
		bit = 1u << (static_cast<uint32_t>(p->id) & 31);
		if (!(the->player_bits & bit) && r->kind != mp_player::remote) {
			r->kind = mp_player::closed;
			select(players, mp_player::closed);
			select(civs, r->civ);
		}
	}
	bool loaded_players = true;
	if (the->is_pbem) {
		game->game_type = 4;
	} else if (the->is_offline_mp) {
		game->game_type = 3;
	} else {
		if (game->game_type == 3 || game->game_type == 4) mp_player::record(1)->kind = mp_player::remote;
		game->game_type = civ3::the_mp_object().game_type;
		static_cast<civ3::net::MpSession*>(screen)->make_speed_picker();
		game->turn_timer = civ3::the_mp_object().turn_timer;
		loaded_players = false;
	}
	if (loaded_players) screen->take_loaded_players();
	game->rules = the->flags;
	screen->fill_players(0);
	for (int32_t k = 0; k < 8; ++k)
		if (mp_player::record(k + 1)->kind == mp_player::ai) select(&screen->players[k], mp_player::ai);
	select(&screen->settings[MpSetupSlot::turn_timer], game->turn_timer == -1 ? 3 : game->turn_timer);
	refresh_end();
}

