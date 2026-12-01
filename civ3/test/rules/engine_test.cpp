#include "civ3/test/rules/harness.h"
#include "civ3/engine/state.h"

#include "civ3/crt/runtime.h"
#include "civ3/engine/dataio.h"
#include "civ3/game/ai.h"
#include "civ3/game/biq/flavor.h"
#include "civ3/game/biq/tech.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/map_queries.h"
#include "civ3/game/player.h"
#include "civ3/game/save.h"
#include "civ3/game/scenario.h"
#include "civ3/game/unit.h"
#include "civ3/engine/audio.h"
#include "civ3/engine/window.h"
#include "civ3/engine/timer.h"
#include "civ3/net/screens.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/popup.h"
#include "civ3/engine/snippets.h"
#include "civ3/game/biq/building.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/ui/victory_status.h"
#include "civ3/game/state.h"
#include "civ3/net/state.h"
#include "civ3/ui/state.h"

#include <string>
#include <string_view>

namespace {

using namespace civ3;
using namespace civ3::rule_test;

constexpr uint32_t seed = 0x2468ace1;

// The AI's dispatcher (0x004611f0) gives a unit it may sacrifice state 0x1d
// through unit_take_order (0x0046126b) where no city is on its tile
// (0x00461251). unit_ai_can_sacrifice (0x005c32f0) wants an owner other
// than the barbarians who knows a tech of flag 0x100000 and a unit of
// another race. In the saved Mesoamerica game the Aztecs know Ritual
// Sacrifice, the scenario's tech of that flag, and hold a captured Mayan
// Worker.
void test_sacrifice_wait(Harness& h) {
h.load_save("saves/aztecs_captive_worker.SAV");
	Game* game = &the_game();
	IdList* units = &the_unit_list();
	Unit* captive(0);
	for (int32_t id = 0; id <= units->last; ++id) {
		Unit* u = find_unit(units, id);
		if (u && u->owner != 0 && player(civ3::game_state, static_cast<uint32_t>(u->owner))->race != u->race) {
			captive = u;
			break;
		}
	}
	h.require(static_cast<bool>(captive), "The saved game has a captured unit of another race");
	const int32_t owner_id = captive->owner;
	Player* owner = player(civ3::game_state, static_cast<uint32_t>(owner_id));
	h.require(owner->knows_tech_with_flags(civ3::game_state, 0x100000u),
	          "The captive's owner knows Ritual Sacrifice");

	// An AI's captive: the capture spawns the taken unit for the winner
	// with the loser's race (0x005b70b3, unit_capture_units). No AI of
	// the save knows Ritual Sacrifice yet, so the first one of another
	// race learns it as research gives it (player_unlock_technology).
	int32_t ai_id = -1;
	for (int32_t i = 1; i < 32 && ai_id < 0; ++i) {
		const uint32_t bit = 1u << i;
		if ((game->player_bits & bit) && !(game->human_players & bit) &&
		    player(civ3::game_state, static_cast<uint32_t>(i))->race != captive->race)
			ai_id = i;
	}
	h.require(ai_id >= 0, "The game has an AI civilization of another race");
	int32_t sacrifice = -1;
	Scenario* scenario = &the_scenario();
	for (int32_t t = 0; t < scenario->tech_count && sacrifice < 0; ++t)
		if (scenario->techs[static_cast<uint32_t>(t)].flags & 0x100000u) sacrifice = t;
	h.require(sacrifice >= 0, "The scenario has a tech of flag 0x100000");
	h.set_game_rng(seed);
	h.set_crt_rng(seed);
	player(civ3::game_state, static_cast<uint32_t>(ai_id))->unlock_technology(civ3::game_state, sacrifice, 0u, 1u, 0u);
	h.require(player(civ3::game_state, static_cast<uint32_t>(ai_id))->knows_tech_with_flags(civ3::game_state, 0x100000u),
	          "The AI knows Ritual Sacrifice");
	Player* ai = player(civ3::game_state, static_cast<uint32_t>(ai_id));
	Unit* beside(0);
	for (int32_t id = 0; id <= units->last; ++id) {
		Unit* u = find_unit(units, id);
		if (u && u->owner == ai_id && !map::city_at(civ3::game_state, u->x, u->y)) {
			beside = u;
			break;
		}
	}
	h.require(static_cast<bool>(beside), "The AI has a unit outside its cities");
	const auto spawn = [&](int32_t x, int32_t y) {
		return ai->spawn_unit(civ3::game_state, captive->type, x, y, -1, -1, 1, 0, captive->race);
	};
	Unit* field = spawn(beside->x, beside->y);
	h.require(static_cast<bool>(field), "The capture's spawn makes the AI's captive in the field");
	const auto dispatch = [&](const char* function, const char* address, const char* name, Unit* u) {
		h.set_game_rng(seed);
		h.set_crt_rng(seed);
		const int32_t id = u->id;
		const bool dead = u->ai_dispatch(civ3::game_state);
		Unit* after = find_unit(units, id);
		Record r;
		r.add("ai", ai_id).add("dead", dead).add("exists", static_cast<bool>(after));
		if (after) r.add("state", after->state).add("x", after->x).add("y", after->y);
		h.check(function, address, name, r.hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	};
	dispatch("unit_take_order", "0x00466a60", "captive_outside_city_waits", field);
}

CIV3_RULE_TEST("engine", "unit_ai_dispatch", "0x004611f0", test_sacrifice_wait);

// CityBase::read (0x004bbed0) takes the founding date of a saved game before
// minor 4 from old_founding_year through year_to_turn (0x004bc380), where
// the save has no DATE record (0x004bc351). load_game (0x005920e0) reads
// such minors from major 0x11 on (0x005921ec), and below 0x11 sets 0
// (0x005921ff). The case writes a saved city's record, drops its DATE and
// reads it back as minor 3.
void test_old_founding_date(Harness& h) {
h.load_save("saves/rome_multiplayer.SAV");
	IdList* cities = &the_city_list();
	City* city(0);
	for (int32_t id = 0; id <= cities->last && !city; ++id) city = find_city(cities, id);
	h.require(static_cast<bool>(city), "The saved game has a city");
	const int32_t minor = save_minor();
	biq::GameSetup* setup = &the_scenario().game_setup;
	const int32_t start = setup->start_year;
	for (const auto& [name, year] : {
	         std::pair<const char*, int32_t>{"start_year", start},
	         std::pair<const char*, int32_t>{"first_part", start + 1234},
	         std::pair<const char*, int32_t>{"later_part", 1500},
	         std::pair<const char*, int32_t>{"before_start", start - 50},
	     }) {
		city->old_founding_year = year;
		const uint32_t size = city->record_size(civ3::game_state);
		ScratchString buffer(std::string(size + 16, '\0'));
		const uint32_t written = city->write(civ3::game_state, static_cast<void*>(buffer.mut_ptr()));
		DataIO* date = &city->founded;
		const uint32_t date_size = date->record_size(civ3::game_state);
		ScratchString date_buffer(std::string(date_size + 16, '\0'));
		h.require(date->write(civ3::game_state, static_cast<void*>(date_buffer.mut_ptr())) == date_size, "The DATE record is written alone");
		auto&& bytes = (reinterpret_cast<uint8_t*>(buffer.mut_ptr()));
		auto&& date_bytes = (reinterpret_cast<uint8_t*>(date_buffer.mut_ptr()));
		std::string record, date_record;
		for (uint32_t i = 0; i < written; ++i) record += static_cast<char>(bytes[i]);
		for (uint32_t i = 0; i < date_size; ++i) date_record += static_cast<char>(date_bytes[i]);
		const size_t at = record.find(date_record);
		h.require(at != std::string::npos && record.find(date_record, at + 1) == std::string::npos,
		          "The city's record holds its DATE once");
		record.erase(at, date_record.size());
		ScratchString old(record);
		save_minor() = 3;
		const uint32_t read = city->read(civ3::game_state, static_cast<void*>(old.mut_ptr()));
		save_minor() = minor;
		Date* founded = &city->founded;
		h.check("year_to_turn", "0x005df710", name,
		        Record().add("year", year).add("read_all", read == record.size()).add("date_year", founded->year)
		            .add("month", founded->month).add("week", founded->week)
		            .add("unit", founded->unit).add("text", founded->text.view()));
	}
}

CIV3_RULE_TEST("engine", "city_read", "0x004bbed0", test_old_founding_date);

// A FLAV section of the scenario file (scenario_load_file's FLAV case,
// 0x00594ce9) whose count is not the default 7: the read erases the reset's
// extra flavours where it is below (flavors_read, 0x0052d427); above, the
// read inserts and the next reset erases (flavors_reset, 0x0052d03d).
std::string flavor_section(int32_t count) {
	std::string out;
	const auto put = [&](int32_t v) {
		for (int k = 0; k < 4; ++k) out += static_cast<char>((static_cast<uint32_t>(v) >> (8 * k)) & 0xff);
	};
	put(1);
	put(count);
	for (int32_t i = 0; i < count; ++i) {
		put(1);
		std::string name = "Rule Flavor " + std::to_string(i);
		name.resize(256, '\0');
		out += name;
		put(count);
		for (int32_t j = 0; j < count; ++j) put(i == j ? 100 : 10 * ((i + j) % 9));
	}
	return out;
}

void test_flavor_counts(Harness& h) {
h.load_save("saves/rome_multiplayer.SAV");
	biq::Flavors* flavors = the_scenario().flavors;
	h.require(flavors->count == biq::Flavors::default_relation_count, "The saved rules have seven flavours");
	const ScratchString saved_path(R"(C:\Civ3\Conquests\rule-flavors-saved.bin)");
	const ScratchString path(R"(C:\Civ3\Conquests\rule-flavors.bin)");
	const ScratchString write_mode("w+b"), read_mode("rb");
	const auto open = [&](const ScratchString& p, const ScratchString& mode) {
		CrtFile* const file = crt::fopen(p.ptr(), mode.ptr());
		h.require(file != 0, "The test overlay opens the flavour file");
		return file;
	};
	// The rules' own flavours, put back after the case: a later fixture's
	// load may keep these rules.
	CrtFile* file = open(saved_path, write_mode);
	flavors->write(file);
	crt::fclose(file);

	const auto describe = [&] {
		biq::FlavorVector* v = &flavors->flavors;
		const uint32_t size = static_cast<uint32_t>(v->last - v->first);
		Record r;
		r.add("count", flavors->count).add("size", size);
		for (uint32_t i = 0; i < size; ++i) {
			biq::Flavor* f = &v->first[i];
			std::string relations;
			for (int32_t j = 0; j < f->relation_count; ++j) {
				if (j) relations += ',';
				relations += std::to_string(f->relations.first[j]);
			}
			r.add("name" + std::to_string(i), f->name.view()).add("rel" + std::to_string(i), relations);
		}
		return r;
	};
	const auto read_section = [&](int32_t count) {
		const std::string body = flavor_section(count);
		const ScratchString data(body);
		CrtFile* out = open(path, write_mode);
		crt::fwrite(data.ptr(), 1u, static_cast<uint32_t>(body.size()), out);
		crt::fclose(out);
		CrtFile* in = open(path, read_mode);
		flavors->read(civ3::game_state, in);
		crt::fclose(in);
	};
	// Six flavours: the erase of the reset's seventh destroys it
	// (flavor_destruct, 0x0052dd45 in flavor_vector_erase).
	read_section(6);
	h.check("flavor_destruct", "0x0052d290", "read_six_destroys_seventh", describe());
	read_section(3);
	h.check("flavor_vector_erase", "0x0052dcc0", "read_fewer_than_seven", describe());
	read_section(9);
	h.check("flavor_vector_insert", "0x0052d900", "read_more_than_seven", describe());
	flavors->reset(civ3::game_state);
	h.check("flavor_vector_erase", "0x0052dcc0", "reset_after_nine", describe());

	file = open(saved_path, read_mode);
	flavors->read(civ3::game_state, file);
	crt::fclose(file);
	h.check("restored", describe());
}

CIV3_RULE_TEST("engine", "flavors_read", "0x0052d2c0", test_flavor_counts);

// The Histograph's ranking page shows its scroll bar (0x00545950, as in
// the scenario group's VictoryStatus::wheel case). A press held on its
// down arrow starts the arrow's repeat at its delay (Control::press, a
// window timer); the first tick, event 1, restarts it at the repeat
// interval through EngineTimer::set_method (0x0060b9ea in Button::timer_event);
// later ticks press the arrow again (slot 0x78).
void test_scroll_arrow_repeat(Harness& h) {
h.load_save("saves/middle_ages_histograph.SAV");
	VictoryStatus* screen = &civ3::the_victory_status();
	History* history = &civ3::the_history();
	screen->game_over = 1;
	screen->set_up(false);
	h.require(history->first && history->last, "The saved game has a history range");
	screen->range_from = history->first->turn;
	screen->range_to = history->last->turn;
	ui::window_open(screen, 0u);
	screen->on_key('s', 0x53);
	screen->paint();
	ScrollBar* bar = &screen->scroll_bar;
	h.require(static_cast<Window*>(bar)->Window::shown(), "The ranking scrollbar is shown");
	Control* arrow = static_cast<Control*>(&bar->last);
	const auto record = [&] {
		EngineTimer* timer = &arrow->repeat_timer;
		return Record().add("pressed", arrow->pressed).add("delay", arrow->repeat_delay)
		    .add("interval", arrow->repeat_interval).add("timer_event", timer->first_argument.integer())
		    .add("timer_interval", timer->interval).add("thumb", bar->position)
		    .add("top", screen->scroll);
	};
	arrow->press(0u, 0u);
	h.check("button_press", "0x0060b400", "arrow_held", record());
	static_cast<civ3::Button*>(arrow)->timer_event(1u);
	h.check("timer_set_method", "0x00620600", "first_tick_restarts_repeat", record());
	static_cast<civ3::Button*>(arrow)->timer_event(2u);
	h.check("button_timer_event", "0x0060b900", "repeat_tick_presses_again", record());
	arrow->button_up(0u, 0u);
	h.check("button_release", "0x0060b530", "arrow_released", record());

	screen->close();
}

CIV3_RULE_TEST("engine", "button_timer_event", "0x0060b900", test_scroll_arrow_repeat);

// Sound Effects ticked again in a cancelled Preferences dialog
// (AudioPreferences::close_prefs, 0x00588536) disables mixer channel 1. With effects
// off at start-up the channel is disabled (0x005375ff); ticking the box
// enables it. SoundDevice::mixer_disable (0x005f9480) unloads each member through
// slot 0x14 (0x005f94d0). The animations' AMBs that it would release
// (SoundAmb::unload) are not members here: the rule runner's AMB opens
// do not leave one in the channel, so its members are the game's waves.
void test_effects_channel_off(Harness& h) {
h.load_save("saves/pacific_kamikaze.SAV");
	civ3::SoundDevice* mixer = &the_sound_wave_manager();
	SoundChannel* channel = the_sound_wave_manager().channel(1u);
	const auto members = [&] {
		int32_t n = 0;
		for (SoundMember* at = channel->first; at && at->sound;
		     at = at->next)
			++n;
		return n;
	};
	Record r;
	r.add("disabled_at_load", mixer->mixer_disabled(1u));
	mixer->mixer_enable(1u);
	r.add("disabled_ticked", mixer->mixer_disabled(1u)).add("members", members());
	r.add("result", mixer->mixer_disable(1u));
	r.add("disabled_after", mixer->mixer_disabled(1u)).add("members_after", members());
	h.check("effects_channel_disabled", r);
	mixer->mixer_enable(1u);
}

CIV3_RULE_TEST("engine", "sound_mixer_disable", "0x005f9480", test_effects_channel_off);

// A popup without an owner is made with window style 1 (framed, popup.cpp's
// popup_show), so a press on its frame hits its caption: Popup::hit_test
// (0x00613871) asks Window::hit_frame (0x00608770), which answers 2;
// WindowEventSink::left_down (0x0063049c) starts the drag, and each move goes to
// Window::drag (0x0063032c) until the release. Escape then cancels it.
void test_popup_drag(Harness& h) {
h.load_save("saves/rome_multiplayer.SAV");
	Popup* popup(ui::get_popup_form());
	const ScratchString key("EDITORUNIT");
	popup->set_script_text(script_path().ptr(), key.ptr(), -1, nullptr, Popup::cancel, nullptr);
	const ScratchString choice("Warrior");
	popup->choices()->add_choice(choice.ptr(), 0);
	popup->set_position(200, 200);
	h.queue_input("mouse down 260 201; move 300 260; move 340 300; mouse up 340 300; key ESCAPE");
	const int32_t result = popup->show(0, 0);
	Window* w = popup;
	h.check("window_drag", "0x006094b0", "popup_frame_dragged",
	        Record().add("result", result).add("left", w->left).add("top", w->top)
	            .add("right", w->right).add("bottom", w->bottom)
	            .add("shown", w->Window::shown() != 0));
}

CIV3_RULE_TEST("engine", "window_hit_frame", "0x00608770", test_popup_drag);

// A travelers' report (MainScreen::wonder_started, 0x004dd514) shows its
// summary as a notice with the Culture Advisor's action (0x00585a10) and
// saves the text parameters (MainGui::show_notice, 0x0055661d); Escape
// ends the notice's loop. A popup between fills the parameters again. The
// players' panel's click (0x00555cc0) restores them (text_params_restore,
// 0x00555d52) only where the notice's advisor (MainGui+0x57c) is below 6
// (0x00555cd8); the GUI's constructor sets 6 (0x00558b36) and the notice
// leaves it, so the click restores nothing.
void test_notice_restore(Harness& h) {
h.load_save("saves/benchmark_civ3complete.SAV");
	MainScreen* screen = &the_main_screen();
	MainGui* gui = &the_main_gui();
	const int32_t me = screen->screen_player;
	int32_t rival = -1;
	for (int32_t i = 1; i < 32 && rival < 0; ++i)
		if (i != me && (the_game().player_bits & (1u << i)) &&
		    (player(civ3::game_state, static_cast<uint32_t>(me))->contact[i] & 1))
			rival = i;
	h.require(rival > 0, "The screen player has met a rival");
	Scenario* scenario = &the_scenario();
	int32_t wonder = -1;
	for (int32_t b = 0; b < scenario->building_count && wonder < 0; ++b)
		if (scenario->buildings[static_cast<uint32_t>(b)].characteristics & biq::Building::wonder) wonder = b;
	h.require(wonder >= 0, "The rules have a great wonder");
	// The player's preference for travelers' reports (0x4000000).
	the_game().preferences = the_game().preferences | 0x4000000u;
	const auto texts = [&](Record& r, const std::string& prefix) {
		for (uint32_t k = 0; k < 2; ++k) r.add(prefix + std::to_string(k), civ3::snippet_state::entered_text()[k].view());
		r.add(prefix + "link", text_param_links()[0].text.view()).add(prefix + "target", text_param_links()[0].target);
	};
	h.queue_input("key ESCAPE");
	screen->wonder_started(rival, wonder);
	Record shown;
	shown.add("rival", rival).add("wonder", wonder).add("notice", gui->notice != 0)
	    .add("notice_shown", gui->notice_shown).add("advisor", gui->notice_advisor)
	    .add("has_action", static_cast<bool>(gui->notice_action));
	texts(shown, "text");
	h.check("main_gui_show_notice", "0x005565b0", "travelers_report_notice", shown);

	// Another popup's parameters in between.
	const ScratchString other("Intervening");
	engine::text_param_string(0u, other.ptr(), -1, -1);
	engine::text_param_string(1u, other.ptr(), -1, -1);
	gui->click_players_panel(2, 760);
	Record clicked;
	clicked.add("notice", gui->notice != 0).add("notice_shown", gui->notice_shown);
	texts(clicked, "text");
	clicked.add("advisor", gui->notice_advisor);
	h.check("main_gui_click_players_panel", "0x00555cc0", "no_advisor_keeps_parameters", clicked);
}

CIV3_RULE_TEST("engine", "main_gui_show_notice", "0x005565b0", test_notice_restore);

} // namespace
