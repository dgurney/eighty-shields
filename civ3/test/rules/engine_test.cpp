#include "civ3/test/rules/harness.h"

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
#include "civ3/game/native/city.h"
#include "civ3/game/player.h"
#include "civ3/game/save.h"
#include "civ3/game/scenario.h"
#include "civ3/game/unit.h"
#include "civ3/engine/audio.h"
#include "civ3/engine/native/audio.h"
#include "civ3/engine/native/window_input.h"
#include "civ3/engine/timer.h"
#include "civ3/net/screen_views.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/native/popup_setters.h"
#include "civ3/ui/popup.h"
#include "civ3/engine/snippets.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/game/biq/building.h"
#include "civ3/ui/native/button_input.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/ui/victory_status.h"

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
	Context& ctx = h.ctx();
	h.load_save("saves/aztecs_captive_worker.SAV");
	const Game game = the_game(ctx);
	const IdList units = the_unit_list(ctx);
	Unit captive(ctx, 0);
	for (int32_t id = 0; id <= units.last(); ++id) {
		const Unit u = find_unit(units, id);
		if (u && u.owner() != 0 && player(ctx, static_cast<uint32_t>(u.owner().get())).race() != u.race()) {
			captive = u;
			break;
		}
	}
	h.require(static_cast<bool>(captive), "The saved game has a captured unit of another race");
	const int32_t owner_id = captive.owner();
	const Player owner = player(ctx, static_cast<uint32_t>(owner_id));
	h.require(direct<players::knows_tech_with_flags>(ctx, owner, 0x100000u),
	          "The captive's owner knows Ritual Sacrifice");

	// An AI's captive: the capture spawns the taken unit for the winner
	// with the loser's race (0x005b70b3, unit_capture_units). No AI of
	// the save knows Ritual Sacrifice yet, so the first one of another
	// race learns it as research gives it (player_unlock_technology).
	int32_t ai_id = -1;
	for (int32_t i = 1; i < 32 && ai_id < 0; ++i) {
		const uint32_t bit = 1u << i;
		if ((game.player_bits() & bit) && !(game.human_players() & bit) &&
		    player(ctx, static_cast<uint32_t>(i)).race() != captive.race())
			ai_id = i;
	}
	h.require(ai_id >= 0, "The game has an AI civilization of another race");
	int32_t sacrifice = -1;
	const Scenario scenario = the_scenario(ctx);
	for (int32_t t = 0; t < scenario.tech_count() && sacrifice < 0; ++t)
		if (scenario.techs()[static_cast<uint32_t>(t)].flags() & 0x100000u) sacrifice = t;
	h.require(sacrifice >= 0, "The scenario has a tech of flag 0x100000");
	h.set_game_rng(seed);
	h.set_crt_rng(seed);
	direct<players::unlock_technology>(ctx, player(ctx, static_cast<uint32_t>(ai_id)), sacrifice, 0u, 1u, 0u);
	h.require(direct<players::knows_tech_with_flags>(ctx, player(ctx, static_cast<uint32_t>(ai_id)), 0x100000u),
	          "The AI knows Ritual Sacrifice");
	const Player ai = player(ctx, static_cast<uint32_t>(ai_id));
	Unit beside(ctx, 0);
	for (int32_t id = 0; id <= units.last(); ++id) {
		const Unit u = find_unit(units, id);
		if (u && u.owner() == ai_id && !direct<map::city_at>(ctx, u.x(), u.y())) {
			beside = u;
			break;
		}
	}
	h.require(static_cast<bool>(beside), "The AI has a unit outside its cities");
	const auto spawn = [&](int32_t x, int32_t y) {
		return direct<players::spawn_unit>(ctx, ai, captive.type(), x, y, -1, -1, 1, 0, captive.race());
	};
	const Unit field = spawn(beside.x(), beside.y());
	h.require(static_cast<bool>(field), "The capture's spawn makes the AI's captive in the field");
	const auto dispatch = [&](const char* function, const char* address, const char* name, Unit u) {
		h.set_game_rng(seed);
		h.set_crt_rng(seed);
		const int32_t id = u.id();
		const bool dead = direct<units::ai_dispatch>(ctx, u);
		const Unit after = find_unit(units, id);
		Record r;
		r.add("ai", ai_id).add("dead", dead).add("exists", static_cast<bool>(after));
		if (after) r.add("state", after.state().get()).add("x", after.x().get()).add("y", after.y().get());
		h.check(function, address, name, r.hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	};
	dispatch("unit_take_order", "0x00466a60", "captive_outside_city_waits", field);
}

CIV3_RULE_TEST("engine", "unit_ai_dispatch", "0x004611f0", test_sacrifice_wait);

// city_read (0x004bbed0) takes the founding date of a saved game before
// minor 4 from old_founding_year through year_to_turn (0x004bc380), where
// the save has no DATE record (0x004bc351). load_game (0x005920e0) reads
// such minors from major 0x11 on (0x005921ec), and below 0x11 sets 0
// (0x005921ff). The case writes a saved city's record, drops its DATE and
// reads it back as minor 3.
void test_old_founding_date(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/rome_multiplayer.SAV");
	const IdList cities = the_city_list(ctx);
	City city(ctx, 0);
	for (int32_t id = 0; id <= cities.last() && !city; ++id) city = find_city(cities, id);
	h.require(static_cast<bool>(city), "The saved game has a city");
	const int32_t minor = save_minor(ctx);
	const biq::GameSetup setup = the_scenario(ctx).game_setup();
	const int32_t start = setup.start_year();
	for (const auto& [name, year] : {
	         std::pair<const char*, int32_t>{"start_year", start},
	         std::pair<const char*, int32_t>{"first_part", start + 1234},
	         std::pair<const char*, int32_t>{"later_part", 1500},
	         std::pair<const char*, int32_t>{"before_start", start - 50},
	     }) {
		city.old_founding_year() = year;
		const uint32_t size = direct<game::city_record_size>(ctx, city);
		const ScratchString buffer(ctx, std::string(size + 16, '\0'));
		const uint32_t written = direct<game::city_write>(ctx, city, buffer.ptr().as<void>());
		const DataIO date = city.founded().io();
		const uint32_t date_size = date.record_size(ctx);
		const ScratchString date_buffer(ctx, std::string(date_size + 16, '\0'));
		h.require(date.write(ctx, date_buffer.ptr().as<void>()) == date_size, "The DATE record is written alone");
		const Array<Field<uint8_t>, 0> bytes = elements(ctx, buffer.ptr().as<uint8_t>());
		const Array<Field<uint8_t>, 0> date_bytes = elements(ctx, date_buffer.ptr().as<uint8_t>());
		std::string record, date_record;
		for (uint32_t i = 0; i < written; ++i) record += static_cast<char>(bytes[i].get());
		for (uint32_t i = 0; i < date_size; ++i) date_record += static_cast<char>(date_bytes[i].get());
		const size_t at = record.find(date_record);
		h.require(at != std::string::npos && record.find(date_record, at + 1) == std::string::npos,
		          "The city's record holds its DATE once");
		record.erase(at, date_record.size());
		const ScratchString old(ctx, record);
		save_minor(ctx) = 3;
		const uint32_t read = direct<game::city_read>(ctx, city, old.ptr().as<void>());
		save_minor(ctx) = minor;
		const Date founded = city.founded();
		h.check("year_to_turn", "0x005df710", name,
		        Record().add("year", year).add("read_all", read == record.size()).add("date_year", founded.year().get())
		            .add("month", founded.month().get()).add("week", founded.week().get())
		            .add("unit", founded.unit().get()).add("text", founded.text().get()));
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
	Context& ctx = h.ctx();
	h.load_save("saves/rome_multiplayer.SAV");
	const biq::Flavors flavors(ctx, the_scenario(ctx).flavors().get());
	h.require(flavors.count() == biq::Flavors::default_relation_count, "The saved rules have seven flavours");
	const ScratchString saved_path(ctx, R"(C:\Civ3\Conquests\rule-flavors-saved.bin)");
	const ScratchString path(ctx, R"(C:\Civ3\Conquests\rule-flavors.bin)");
	const ScratchString write_mode(ctx, "w+b"), read_mode(ctx, "rb");
	const auto open = [&](const ScratchString& p, const ScratchString& mode) {
		const gaddr<CrtFile> file = direct<crt::fopen>(ctx, p.ptr(), mode.ptr());
		h.require(file.addr != 0, "The test overlay opens the flavour file");
		return file;
	};
	// The rules' own flavours, put back after the case: a later fixture's
	// load may keep these rules.
	gaddr<CrtFile> file = open(saved_path, write_mode);
	direct<biq::flavors::write>(ctx, flavors, file);
	direct<crt::fclose>(ctx, file);

	const auto describe = [&] {
		const biq::FlavorVector v = flavors.flavors();
		const uint32_t size = (v.last().get() - v.first().get()) / sizeof(biq::Flavor::Layout);
		Record r;
		r.add("count", flavors.count().get()).add("size", size);
		for (uint32_t i = 0; i < size; ++i) {
			const biq::Flavor f = v.first()[i];
			std::string relations;
			for (int32_t j = 0; j < f.relation_count(); ++j) {
				if (j) relations += ',';
				relations += std::to_string(f.relations().first()[static_cast<uint32_t>(j)].get());
			}
			r.add("name" + std::to_string(i), f.name().get()).add("rel" + std::to_string(i), relations);
		}
		return r;
	};
	const auto read_section = [&](int32_t count) {
		const std::string body = flavor_section(count);
		const ScratchString data(ctx, body);
		gaddr<CrtFile> out = open(path, write_mode);
		direct<crt::fwrite>(ctx, data.ptr().as<const void>(), 1u, static_cast<uint32_t>(body.size()), out);
		direct<crt::fclose>(ctx, out);
		gaddr<CrtFile> in = open(path, read_mode);
		direct<biq::flavors::read>(ctx, flavors, in);
		direct<crt::fclose>(ctx, in);
	};
	// Six flavours: the erase of the reset's seventh destroys it
	// (flavor_destruct, 0x0052dd45 in flavor_vector_erase).
	read_section(6);
	h.check("flavor_destruct", "0x0052d290", "read_six_destroys_seventh", describe());
	read_section(3);
	h.check("flavor_vector_erase", "0x0052dcc0", "read_fewer_than_seven", describe());
	read_section(9);
	h.check("flavor_vector_insert", "0x0052d900", "read_more_than_seven", describe());
	direct<biq::flavors::reset>(ctx, flavors);
	h.check("flavor_vector_erase", "0x0052dcc0", "reset_after_nine", describe());

	file = open(saved_path, read_mode);
	direct<biq::flavors::read>(ctx, flavors, file);
	direct<crt::fclose>(ctx, file);
	h.check("restored", describe());
}

CIV3_RULE_TEST("engine", "flavors_read", "0x0052d2c0", test_flavor_counts);

// The Histograph's ranking page shows its scroll bar (0x00545950, as in
// the scenario group's victory_status_wheel case). A press held on its
// down arrow starts the arrow's repeat at its delay (button_press, a
// window timer); the first tick, event 1, restarts it at the repeat
// interval through timer_set_method (0x0060b9ea in button_timer_event);
// later ticks press the arrow again (slot 0x78).
void test_scroll_arrow_repeat(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/middle_ages_histograph.SAV");
	const VictoryStatus screen = net::screens::victory_status(ctx);
	const History history = the_history(ctx);
	screen.game_over() = 1;
	direct<ui::victory_status_set_up>(ctx, screen, false);
	h.require(history.first() && history.last(), "The saved game has a history range");
	screen.range_from() = history.first()->turn();
	screen.range_to() = history.last()->turn();
	direct<ui::window_open>(ctx, screen.form().window(), 0u);
	direct<ui::victory_status_key_down>(ctx, screen, 's', 0x53);
	direct<ui::victory_status_draw>(ctx, screen);
	const ScrollBar bar = screen.scroll_bar();
	h.require(direct<engine::window_shown>(ctx, Window(ctx, bar.addr)), "The ranking scrollbar is shown");
	const Control arrow(ctx, bar.last().addr);
	const auto record = [&] {
		const EngineTimer timer = arrow.repeat_timer();
		return Record().add("pressed", arrow.pressed().get()).add("delay", arrow.repeat_delay().get())
		    .add("interval", arrow.repeat_interval().get()).add("timer_event", timer.user().get())
		    .add("timer_interval", timer.interval().get()).add("thumb", bar.position().get())
		    .add("top", screen.scroll().get());
	};
	direct<ui::button_press>(ctx, arrow, 0u, 0u);
	h.check("button_press", "0x0060b400", "arrow_held", record());
	direct<ui::button_timer_event>(ctx, arrow, 1u);
	h.check("timer_set_method", "0x00620600", "first_tick_restarts_repeat", record());
	direct<ui::button_timer_event>(ctx, arrow, 2u);
	h.check("button_timer_event", "0x0060b900", "repeat_tick_presses_again", record());
	direct<ui::button_release>(ctx, arrow, 0u, 0u);
	h.check("button_release", "0x0060b530", "arrow_released", record());

	screen.form().window().close(ctx);
}

CIV3_RULE_TEST("engine", "button_timer_event", "0x0060b900", test_scroll_arrow_repeat);


// Sound Effects ticked again in a cancelled Preferences dialog
// (preferences_close, 0x00588536) disables mixer channel 1. With effects
// off at start-up the channel is disabled (0x005375ff); ticking the box
// enables it. sound_mixer_disable (0x005f9480) unloads each member through
// slot 0x14 (0x005f94d0). The animations' AMBs that it would release
// (sound_amb_release) are not members here: the rule runner's AMB opens
// do not leave one in the channel, so its members are the game's waves.
void test_effects_channel_off(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/pacific_kamikaze.SAV");
	const uint32_t mixer = the_sound_wave_manager(ctx).addr;
	const SoundChannel channel = the_sound_wave_manager(ctx).channel(1u);
	const auto members = [&] {
		int32_t n = 0;
		for (uint32_t at = channel.first().get(); at && SoundMember(ctx, at).sound().get();
		     at = SoundMember(ctx, at).next().get())
			++n;
		return n;
	};
	Record r;
	r.add("disabled_at_load", direct<engine::sound_mixer_disabled>(ctx, mixer, 1u));
	direct<engine::sound_mixer_enable>(ctx, mixer, 1u);
	r.add("disabled_ticked", direct<engine::sound_mixer_disabled>(ctx, mixer, 1u)).add("members", members());
	r.add("result", direct<engine::sound_mixer_disable>(ctx, mixer, 1u));
	r.add("disabled_after", direct<engine::sound_mixer_disabled>(ctx, mixer, 1u)).add("members_after", members());
	h.check("effects_channel_disabled", r);
	direct<engine::sound_mixer_enable>(ctx, mixer, 1u);
}

CIV3_RULE_TEST("engine", "sound_mixer_disable", "0x005f9480", test_effects_channel_off);

// A popup without an owner is made with window style 1 (framed, popup.cpp's
// popup_show), so a press on its frame hits its caption: popup_hit_test
// (0x00613871) asks window_hit_frame (0x00608770), which answers 2;
// engine_sink_left_down (0x0063049c) starts the drag, and each move goes to
// window_drag (0x0063032c) until the release. Escape then cancels it.
void test_popup_drag(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/rome_multiplayer.SAV");
	const Popup popup(ctx, direct<ui::get_popup_form>(ctx).addr);
	const ScratchString key(ctx, "EDITORUNIT");
	popup.set_script_text(ctx, script_path(ctx).addr, key.ptr().addr, -1, 0u, Popup::cancel, 0u);
	const ScratchString choice(ctx, "Warrior");
	direct<ui::popup_add_choice>(ctx, popup.choices(), choice.ptr(), 0);
	direct<ui::popup_set_position>(ctx, popup, 200, 200);
	h.queue_input("mouse down 260 201; move 300 260; move 340 300; mouse up 340 300; key ESCAPE");
	const int32_t result = direct<ui::popup_show>(ctx, popup, 0, 0);
	const Window w = popup.form().window();
	h.check("window_drag", "0x006094b0", "popup_frame_dragged",
	        Record().add("result", result).add("left", w.left().get()).add("top", w.top().get())
	            .add("right", w.right().get()).add("bottom", w.bottom().get())
	            .add("shown", direct<engine::window_shown>(ctx, w) != 0));
}

CIV3_RULE_TEST("engine", "window_hit_frame", "0x00608770", test_popup_drag);

// A travelers' report (main_screen_wonder_started, 0x004dd514) shows its
// summary as a notice with the Culture Advisor's action (0x00585a10) and
// saves the text parameters (main_gui_show_notice, 0x0055661d); Escape
// ends the notice's loop. A popup between fills the parameters again. The
// players' panel's click (0x00555cc0) restores them (text_params_restore,
// 0x00555d52) only where the notice's advisor (MainGui+0x57c) is below 6
// (0x00555cd8); the GUI's constructor sets 6 (0x00558b36) and the notice
// leaves it, so the click restores nothing.
void test_notice_restore(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/benchmark_civ3complete.SAV");
	const MainScreen screen = the_main_screen(ctx);
	const MainGui gui = the_main_gui(ctx);
	const int32_t me = screen.screen_player();
	int32_t rival = -1;
	for (int32_t i = 1; i < 32 && rival < 0; ++i)
		if (i != me && (the_game(ctx).player_bits() & (1u << i)) &&
		    (player(ctx, static_cast<uint32_t>(me)).contact()[static_cast<uint32_t>(i)] & 1))
			rival = i;
	h.require(rival > 0, "The screen player has met a rival");
	const Scenario scenario = the_scenario(ctx);
	int32_t wonder = -1;
	for (int32_t b = 0; b < scenario.building_count() && wonder < 0; ++b)
		if (scenario.buildings()[static_cast<uint32_t>(b)].characteristics() & biq::Building::wonder) wonder = b;
	h.require(wonder >= 0, "The rules have a great wonder");
	// The player's preference for travelers' reports (0x4000000).
	the_game(ctx).preferences() = the_game(ctx).preferences() | 0x4000000u;
	const auto texts = [&](Record& r, const std::string& prefix) {
		for (uint32_t k = 0; k < 2; ++k) r.add(prefix + std::to_string(k), snippet_state::strings(ctx)[k].get());
		r.add(prefix + "link", snippet_state::links(ctx)[0].text().get()).add(prefix + "target", snippet_state::links(ctx)[0].target().get());
	};
	h.queue_input("key ESCAPE");
	direct<ui::main_screen_wonder_started>(ctx, screen, rival, wonder);
	Record shown;
	shown.add("rival", rival).add("wonder", wonder).add("notice", gui.notice().get() != 0)
	    .add("notice_shown", gui.notice_shown().get()).add("advisor", gui.notice_advisor().get())
	    .add("has_action", static_cast<bool>(gui.notice_action()));
	texts(shown, "text");
	h.check("main_gui_show_notice", "0x005565b0", "travelers_report_notice", shown);

	// Another popup's parameters in between.
	const ScratchString other(ctx, "Intervening");
	direct<engine::text_param_string>(ctx, 0u, other.ptr(), -1, -1);
	direct<engine::text_param_string>(ctx, 1u, other.ptr(), -1, -1);
	direct<ui::main_gui_click_players_panel>(ctx, gui, 2, 760);
	Record clicked;
	clicked.add("notice", gui.notice().get() != 0).add("notice_shown", gui.notice_shown().get());
	texts(clicked, "text");
	clicked.add("advisor", gui.notice_advisor().get());
	h.check("main_gui_click_players_panel", "0x00555cc0", "no_advisor_keeps_parameters", clicked);
}

CIV3_RULE_TEST("engine", "main_gui_show_notice", "0x005565b0", test_notice_restore);

} // namespace
