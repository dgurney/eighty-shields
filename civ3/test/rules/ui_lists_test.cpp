#include "civ3/test/rules/harness.h"

#include "civ3/engine/files.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/native/window_create.h"
#include "civ3/engine/native/window_layout.h"
#include "civ3/engine/native/window_manager.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/hall_of_fame.h"
#include "civ3/game/labels.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/game/score.h"
#include "civ3/net/layer_globals.h"
#include "civ3/net/received.h"
#include "civ3/net/screen_views.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/civilopedia_records.h"
#include "civ3/ui/context_menu.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/diplomacy_deal.h"
#include "civ3/ui/diplomacy_form.h"
#include "civ3/ui/front_end.h"
#include "civ3/ui/gamespy_connecting.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/native/context_menu_input.h"
#include "civ3/ui/native/drop_list.h"
#include "civ3/ui/native/list_box_form.h"
#include "civ3/ui/native/picker.h"
#include "civ3/ui/native/scenario_screen.h"
#include "civ3/ui/scenario_screen.h"
#include "civ3/ui/victory_status.h"

#include <string>

namespace {

using namespace civ3;
using namespace civ3::rule_test;

// The Trade Advisor's resource icons open the resource's Civilopedia
// section (callers 0x005adf13, 0x005ae2ee, 0x005ae732 and 0x005af610), each
// with a resource of the scenario's list.
void test_resource_sections(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/iroquois_growth_limit.SAV");
	const Scenario s = the_scenario(ctx);
	h.require(s.resource_count() > 0, "The scenario has resources");
	for (int32_t good = 0; good < s.resource_count(); ++good) {
		const int32_t section = direct<ui::resource_pedia_section>(ctx, good);
		h.check("resource_" + std::to_string(good), Record().add("section", section));
	}
}

CIV3_RULE_TEST("ui_lists", "resource_pedia_section", "0x004c9820", test_resource_sections);

// The foreign advisor's trade advice compares the two capitals' landmasses
// (diplomacy_form_advise_trade's call at 0x00518139), for every other
// civilization of the game.
void test_capital_landmass(Harness& h) {
	Context& ctx = h.ctx();
	for (const char* save : {"saves/iroquois_growth_limit.SAV", "saves/persia_before_first_city.SAV",
	                         "saves/rome_conquest.SAV", "saves/middle_ages_flags.SAV"}) {
		h.load_save(save);
		const std::string name = std::string(save).substr(6, std::string(save).size() - 10);
		const int32_t me = 1;
		for (int32_t other = 1; other < static_cast<int32_t>(Player::count); ++other) {
			if (other == me || !(the_game(ctx).player_bits() & (1u << other))) continue;
			const bool shared = direct<ui::player_capitals_share_landmass>(ctx, player(ctx, me), other);
			h.check(name + "_player_" + std::to_string(other), Record().add("shared", shared));
		}
	}
}

CIV3_RULE_TEST("ui_lists", "player_capitals_share_landmass", "0x00501390", test_capital_landmass);

// Main menu item 6 shows the campaign screen; its paint looks up the next
// campaign's file into next_path (campaign_screen_find_next), and Next
// leads to campaign_chosen (0x00550479), which opens that file.
void test_campaign_chosen(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/rome_multiplayer.SAV");
	const ScratchView<CampaignScreen> storage(ctx);
	const CampaignScreen screen = direct<hall_of_fame::screen_construct>(ctx, storage.view());
	for (const auto& [case_name, campaign] : {std::pair{"mesopotamia", "1 Mesopotamia"},
	                                          std::pair{"wwii_in_the_pacific", "9 WWII in the Pacific"}}) {
		const ScratchString name(ctx, campaign);
		const bool found = direct<hall_of_fame::screen_find_next>(ctx, screen, name.ptr());
		h.require(found, "Conquests' folder has the campaign's file");
		const bool chosen = direct<ui::campaign_chosen>(ctx, screen);
		h.check(case_name, Record().add("chosen", chosen).add("path", screen.next_path().get()));
	}
	direct<hall_of_fame::screen_destruct>(ctx, screen);
}

CIV3_RULE_TEST("ui_lists", "campaign_chosen", "0x004aaa40", test_campaign_chosen);

// The GameSpy connecting window, set up and opened as
// gamespy_connecting_run does before its modal run (0x0053a490), then given
// a key (slot 0x8c) or a button press (slot 0xd4).
void test_gamespy_connecting(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/rome_multiplayer.SAV");
	const GamespyConnecting self = the_gamespy_connecting(ctx);
	const Window window(ctx, self.addr);
	const auto show = [&] {
		direct<ui::gamespy_connecting_setup>(ctx, self);
		direct<ui::window_open>(ctx, window, 0u);
		h.require(direct<engine::window_shown>(ctx, window), "The connecting window is shown");
	};
	const auto record = [&] {
		return Record().add("connected", self.connected().get()).add("shown", direct<engine::window_shown>(ctx, window));
	};
	for (const auto& [name, key] : {std::pair{"escape", 0x1b}, std::pair{"return", 0x0d}, std::pair{"letter_a", int{'a'}}}) {
		show();
		const int32_t result = direct<ui::gamespy_connecting_on_key>(ctx, self, 0, key);
		h.check(name, record().add("result", result));
		window.close(ctx);
	}
	// The window's one button is its cancel button, id 0 (button_create in
	// gamespy_connecting_setup, 0x0053a2a0).
	show();
	direct<ui::gamespy_connecting_on_button>(ctx, self, 0);
	h.check("gamespy_connecting_on_button", "0x0053a760", "cancel_button", record());
	window.close(ctx);
}

CIV3_RULE_TEST("ui_lists", "gamespy_connecting_on_key", "0x0053a730", test_gamespy_connecting);

// The scenario screen's list keeps the base ListBox table (0x006718e8;
// constructed at 0x0059ccf2). Main menu item 5 opens it on the Scenarios
// folders: game_start (0x0054f5d0) passes 1 as scenario_load's
// (0x0059b030) screen argument, `scenarios`. Their files are more than
// the list shows. It is set up as scenario_screen_run (0x0059ec50) does
// before its modal run. The run makes its window the background's size,
// centred on the screen; the background art (x_Scenario Mgmt Back.pcx) is
// the screen's 1024 by 768, and no handler of the list reads its parent's
// size.
struct ScenarioList {
	Harness& h;
	Context& ctx;
	ScratchView<ScenarioScreen> storage;
	ScenarioScreen screen;
	ListBox list;

	explicit ScenarioList(Harness& harness)
	    : h(harness), ctx(harness.ctx()), storage(ctx),
	      screen(direct<ui::scenario_screen_construct>(ctx, storage.view(), 1)), list(screen.list()) {
		direct<ui::scenario_screen_load_labels>(ctx, screen);
		direct<ui::scenario_screen_load_art>(ctx, screen);
		direct<scenario_list::fill>(ctx, screen);
		const Scenario s = the_scenario(ctx);
		direct<engine::window_create>(ctx, screen.form(), 0, 0, s.screen_width().get(), s.screen_height().get(), 0u, 0u,
		                              Window(ctx, 0), Window(ctx, 0), engine::WindowFrameMetrics(ctx, 0));
		direct<ui::scenario_screen_make_buttons>(ctx, screen);
		direct<scenario_list::show>(ctx, screen);
		direct<ui::window_open>(ctx, screen.form().window(), 0u);
		list.window().window().open(ctx, 0);
		screen.ok_button().control().form().window().open(ctx, 0);
		screen.close_button().control().form().window().open(ctx, 0);
	}
	~ScenarioList() {
		direct<ui::scenario_screen_end>(ctx, screen);
		direct<ui::scenario_screen_destruct>(ctx, screen);
	}
	ScenarioList(const ScenarioList&) = delete;
	ScenarioList& operator=(const ScenarioList&) = delete;

	// A point inside the shown row `k`, in the list's own coordinates.
	int32_t row_y(int32_t k) const {
		const ListBoxBase p = list.base();
		return p.top_margin() + k * (p.row_height() + p.gap()) + p.row_height() / 2;
	}
	int32_t row_x() const { return list.base().margin() + 4; }

	Record record() const {
		const ListBoxBase p = list.base();
		return Record().add("rows", p.rows().count().get()).add("top", list.top().get())
		       .add("selected", p.selected().get()).add("hovered", p.hovered_row().get())
		       .add("notice", list_box_notice(ctx).get()).add("path", screen.path().get())
		       .add("previewed", screen.previewed().get())
		       .add("shown", direct<engine::window_shown>(ctx, screen.form().window()));
	}
};

void test_scenario_list_input(Harness& h) {
	h.load_save("saves/rome_multiplayer.SAV");
	{
		ScenarioList s(h);
		Context& ctx = s.ctx;
		const Form form = s.list.window();
		h.require(s.list.base().rows().count() > s.list.shown(),
		          "The Scenarios folders list more files than the list shows");
		h.check("opened", s.record());
		const auto wheel = [&](int32_t delta) { direct<ui::list_box_slot_64>(ctx, form, delta, s.row_x(), s.row_y(0)); };
		wheel(120);
		h.check("wheel_up_at_top", s.record());
		wheel(-120);
		h.check("wheel_down", s.record());
		for (int32_t k = 0; k < 120; ++k) wheel(-120);
		h.check("wheel_down_to_end", s.record());
		wheel(120);
		h.check("wheel_up", s.record());
		for (int32_t k = 0; k < 120; ++k) wheel(120);
		h.check("wheel_up_to_top", s.record());
	}
	// A right press selects the row under it, as a left one does, with
	// the notice set while it runs; the list tells its parent, whose OK
	// closes the screen (scenario_screen_button). The window's dispatch
	// reads no result of slot 0x84 (0x00605dfc) or 0x9c (0x006059ec).
	{
		ScenarioList s(h);
		direct<ui::list_box_slot_84>(s.ctx, s.list.window(), s.row_x(), s.row_y(2));
		h.check("list_box_slot_84", "0x00619090", "right_press_row_2", s.record());
	}
	{
		ScenarioList s(h);
		direct<ui::list_box_slot_84>(s.ctx, s.list.window(), s.row_x(), s.list.base().top_margin() - 1);
		h.check("list_box_slot_84", "0x00619090", "right_press_above_rows", s.record());
	}
	// A right double click chooses the row, as a left one does.
	{
		ScenarioList s(h);
		direct<ui::list_box_slot_9c>(s.ctx, s.list.window(), s.row_x(), s.row_y(1));
		const Record chosen = s.record();
		h.check("list_box_slot_9c", "0x006190c0", "right_double_click_row_1", chosen);
		h.check("list_box_notice_98", "0x006187a0", "list_box_right_double_click", chosen);
	}
}

CIV3_RULE_TEST("ui_lists", "list_box_slot_64", "0x00619040", test_scenario_list_input);

// The victory status screen (F8) set up and opened as the scenario
// group's ranking case does, then its pages' picker (a drop list, the
// DropList table 0x00671fa8) opened by its button (picker_field_toggle,
// its field's slot 0xd4).
struct VictoryPages {
	Harness& h;
	Context& ctx;
	VictoryStatus screen;
	Picker picker;
	DropList drop;

	explicit VictoryPages(Harness& harness)
	    : h(harness), ctx(harness.ctx()), screen(net::screens::victory_status(ctx)),
	      picker(screen.pickers()[0].picker()), drop(ctx, picker.drop().addr) {
		direct<ui::victory_status_set_up>(ctx, screen, false);
		const History history = the_history(ctx);
		h.require(history.first() && history.last(), "The saved game has a history range");
		screen.range_from() = history.first()->turn();
		screen.range_to() = history.last()->turn();
		direct<ui::window_open>(ctx, screen.form().window(), 0u);
		direct<ui::victory_status_draw>(ctx, screen);
		direct<ui::picker_field_toggle>(ctx, picker.field(), 0u);
		h.require(direct<engine::window_shown>(ctx, drop.window().window()), "The pages' drop list is open");
	}
	~VictoryPages() {
		if (picker.flags() & Picker::open) direct<ui::picker_close>(ctx, picker);
		screen.form().window().close(ctx);
	}
	VictoryPages(const VictoryPages&) = delete;
	VictoryPages& operator=(const VictoryPages&) = delete;

	Form form() const { return drop.window(); }
	int32_t row_y(int32_t k) const {
		const ListBoxBase p = drop.base();
		return p.top_margin() + k * (p.row_height() + p.gap()) + p.row_height() / 2;
	}
	int32_t row_x() const { return drop.base().margin() + 4; }

	Record record() const {
		const ListBox box = drop.box();
		const ListBoxBase p = drop.base();
		return Record().add("rows", p.rows().count().get()).add("top", box.top().get())
		       .add("selected", p.selected().get()).add("hovered", p.hovered_row().get())
		       .add("open", (picker.flags() & Picker::open) != 0).add("chosen", picker.chosen().get())
		       .add("page", screen.page().get())
		       .add("drop_shown", direct<engine::window_shown>(ctx, drop.window().window()));
	}
};

void test_drop_list_input(Harness& h) {
	h.load_save("saves/middle_ages_histograph.SAV");
	{
		VictoryPages v(h);
		// Its four pages fit the list, which has no scroll bar
		// (ListBox::scrolls_down unset), so the wheel moves nothing.
		h.require(v.drop.box().shown() == v.drop.base().rows().count(), "The pages' list shows every page");
		h.check("opened", v.record());
		direct<ui::drop_list_slot_64>(v.ctx, v.form(), -120, v.row_x(), v.row_y(0));
		h.check("wheel_down_without_scroll_bar", v.record());
		direct<ui::drop_list_slot_64>(v.ctx, v.form(), 120, v.row_x(), v.row_y(0));
		h.check("wheel_up_without_scroll_bar", v.record());
		// A right press selects the row under it.
		direct<ui::drop_list_slot_84>(v.ctx, v.form(), v.row_x(), v.row_y(2));
		h.check("drop_list_slot_84", "0x006222d0", "right_press_row_2", v.record());
		direct<ui::drop_list_slot_84>(v.ctx, v.form(), v.row_x(), v.drop.base().top_margin() - 1);
		h.check("drop_list_slot_84", "0x006222d0", "right_press_above_rows", v.record());
	}
	// A double click on an item the press selected chooses it: the list
	// closed, then the list's choice told its parent (list_box_chosen).
	{
		VictoryPages v(h);
		direct<ui::drop_list_slot_78>(v.ctx, v.form(), v.row_x(), v.row_y(3));
		direct<ui::drop_list_slot_98>(v.ctx, v.form(), v.row_x(), v.row_y(3));
		const Record chosen = v.record();
		h.check("drop_list_slot_98", "0x006222f0", "double_click_row_3", chosen);
		h.check("drop_list_chosen", "0x00621ea0", "double_click_row_3", chosen);
	}
	{
		VictoryPages v(h);
		direct<ui::drop_list_slot_84>(v.ctx, v.form(), v.row_x(), v.row_y(1));
		direct<ui::drop_list_slot_9c>(v.ctx, v.form(), v.row_x(), v.row_y(1));
		h.check("drop_list_slot_9c", "0x00622300", "right_double_click_row_1", v.record());
	}
}

CIV3_RULE_TEST("ui_lists", "drop_list_slot_64", "0x00622280", test_drop_list_input);

// A meeting of two people in a network game: the diplomacy screen with
// the other person, and the offers each puts on the table as the received
// messages of kind 0x24 put them (diplomacy_form_receive_put, which the
// directip replay records). Then a received clear or withdraw. The two
// people are those of the hotseat save; the receivers read nothing of the
// network but the end of deals that a withdrawn peace sends.
struct NetworkMeeting {
	Harness& h;
	Context& ctx;
	DiplomacyForm form;
	int32_t me, other;
	Field<net::LayerState> phase;
	net::LayerState previous;

	// The network layer joined, as a joining machine's is (0x0049ac9f
	// writes the phase).
	NetworkMeeting(Harness& harness, int32_t with)
	    : h(harness), ctx(harness.ctx()), form(the_diplomacy_form(ctx)),
	      me(the_main_screen(ctx).screen_player().get()), other(with),
	      phase(net::net_globals::multiplayer_state(ctx)), previous(phase) {
		phase = net::layer_joined;
		form.other() = other;
		form.mode() = 2;
		direct<triple_list::clear>(ctx, form.their_offers()[static_cast<uint32_t>(other)]);
		direct<triple_list::clear>(ctx, form.our_offers()[static_cast<uint32_t>(other)]);
		direct<ui::diplomacy_form_assemble_tradable_items>(ctx, form);
	}
	~NetworkMeeting() { phase = previous; }
	NetworkMeeting(const NetworkMeeting&) = delete;
	NetworkMeeting& operator=(const NetworkMeeting&) = delete;
	void put(int32_t from, int32_t category, int32_t sub, int32_t amount) const {
		direct<ui::diplomacy_form_receive_put>(ctx, form, from, category, sub, amount);
	}
	Record record() const {
		Record r;
		r.add("me", me).add("other", other);
		for (const auto& [name, list] : {std::pair{"theirs", form.their_offers()[static_cast<uint32_t>(other)]},
		                                 std::pair{"ours", form.our_offers()[static_cast<uint32_t>(other)]}}) {
			std::string items;
			for (TripleNode n = *list.head(); n; n = *n.next()) {
				if (!items.empty()) items += ',';
				items += std::to_string(n.item()[0].get()) + ':' + std::to_string(n.item()[1].get()) + ':' +
				         std::to_string(n.item()[2].get());
			}
			r.add(std::string(name) + "_count", list.count().get()).add(name, items.empty() ? "-" : items);
		}
		for (uint32_t k = 0; k < DiplomacyForm::category_count; ++k)
			r.add("counts_" + std::to_string(k), std::to_string(form.our_counts()[k].get()) + '/' +
			                                      std::to_string(form.their_counts()[k].get()));
		return r;
	}
};

constexpr uint32_t seed = 0x13579bdf;

// The two people of the hotseat save, India (1) and the Vikings (2, whose
// screen it is), at war after India's attack.
int32_t meeting_other(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/hotseat_vikings_3400bc.SAV");
	h.set_game_rng(seed);
	h.set_crt_rng(seed);
	const Game game = the_game(ctx);
	const int32_t me = the_main_screen(ctx).screen_player().get();
	int32_t other = -1;
	for (int32_t p = 1; p < static_cast<int32_t>(Player::count); ++p)
		if (p != me && (game.human_players() & (1u << p)) && (game.player_bits() & (1u << p))) other = p;
	h.require(other != -1, "The game has a second person");
	return other;
}

void test_network_offers(Harness& h) {
	using C = DiplomacyForm::Category;
	// At war only peace can be offered (diplomacy_form_assemble_tradable_items).
	// Peace put on the table, then taken back by the other person: a mutual
	// offer withdrawn, which for peace ends the two parties' deals.
	{
		const int32_t other = meeting_other(h);
		NetworkMeeting m(h, other);
		h.require(player(m.ctx, m.me).at_war()[static_cast<uint32_t>(other)] != 0, "The two are at war");
		m.put(m.me, C::treaties, 0, 0);
		h.check("diplomacy_form_receive_put", "0x0051bb60", "peace_put", m.record());
		direct<ui::diplomacy_form_receive_withdraw>(m.ctx, m.form, other, C::treaties, 0, 0, 0);
		const Record r = m.record().hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng());
		h.check("diplomacy_form_receive_withdraw", "0x0051c060", "other_withdraws_peace", r);
		h.check("diplomacy_form_withdraw_mutual", "0x0051b930", "other_withdraws_peace", r);
	}
	// At peace (signed through player_make_peace): gold from both people
	// and a technology only the screen player has. The table is set up anew
	// for each message.
	const auto at_peace = [&](auto&& act) {
		const int32_t other = meeting_other(h);
		Context& ctx = h.ctx();
		direct<players::make_peace>(ctx, player(ctx, the_main_screen(ctx).screen_player().get()), other);
		NetworkMeeting m(h, other);
		const Scenario s = the_scenario(ctx);
		int32_t tech = -1;
		for (int32_t t = 0; t < s.tech_count() && tech == -1; ++t) {
			const TradableItem item(ctx, m.form.items()[C::technologies].get() +
			                                 static_cast<uint32_t>(t) * sizeof(TradableItemLayout));
			if (item.ours_tradable() && !item.theirs()) tech = t;
		}
		h.require(tech != -1, "The screen player has a technology to offer");
		m.put(m.me, C::gold, 0, 10);
		m.put(m.me, C::technologies, tech, 0);
		m.put(other, C::gold, 0, 5);
		act(m, tech);
	};
	at_peace([&](NetworkMeeting& m, int32_t) {
		h.check("diplomacy_form_receive_put", "0x0051bb60", "at_peace_table", m.record());
	});
	at_peace([&](NetworkMeeting& m, int32_t tech) {
		direct<ui::diplomacy_form_receive_withdraw>(m.ctx, m.form, m.me, C::technologies, tech, 0, 1);
		h.check("diplomacy_form_receive_withdraw", "0x0051c060", "screen_player_withdraws_tech", m.record());
	});
	at_peace([&](NetworkMeeting& m, int32_t) {
		direct<ui::diplomacy_form_receive_withdraw>(m.ctx, m.form, m.other, C::gold, 0, 5, 0);
		h.check("diplomacy_form_receive_withdraw", "0x0051c060", "other_withdraws_gold", m.record());
	});
	at_peace([&](NetworkMeeting& m, int32_t) {
		direct<ui::diplomacy_form_receive_withdraw>(m.ctx, m.form, m.other, C::gold, 0, 5, 3);
		h.check("diplomacy_form_receive_withdraw", "0x0051c060", "index_past_the_offers", m.record());
	});
	at_peace([&](NetworkMeeting& m, int32_t) {
		direct<ui::diplomacy_form_receive_clear>(m.ctx, m.form, m.me);
		h.check("screen_player_clears", m.record().add("first_their_offer", m.form.first_their_offer().get())
		        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	});
	at_peace([&](NetworkMeeting& m, int32_t) {
		direct<ui::diplomacy_form_receive_clear>(m.ctx, m.form, m.other);
		h.check("other_clears", m.record().add("first_our_offer", m.form.first_our_offer().get())
		        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	});
}

CIV3_RULE_TEST("ui_lists", "diplomacy_form_receive_clear", "0x0051bc80", test_network_offers);

// Kind 0x5e (mp_send_clear_deal, sent by diplomacy_form_send_deal at
// 0x0051c3cf) arrives while a diplomacy screen is open with a table, in a
// meeting or not (diplomacy_form_do_diplomacy's argument).
void test_network_clear_deal(Harness& h) {
	using C = DiplomacyForm::Category;
	for (const auto& [name, meeting] : {std::pair{"without_meeting", 0}, std::pair{"in_meeting", 1}}) {
		const int32_t other = meeting_other(h);
		Context& ctx = h.ctx();
		direct<players::make_peace>(ctx, player(ctx, the_main_screen(ctx).screen_player().get()), other);
		NetworkMeeting m(h, other);
		m.put(m.me, C::gold, 0, 10);
		m.put(other, C::gold, 0, 5);
		m.form.meeting() = meeting;
		direct<ui::diplomacy_form_clear_deal>(ctx, m.form);
		const Record r = m.record().add("meeting", m.form.meeting().get())
		                     .add("their_proposal", m.form.their_proposal().get())
		                     .add("first_their_offer", m.form.first_their_offer().get())
		                     .add("drawn", m.form.drawn().get()).hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng());
		h.check(name, r);
	}
}

CIV3_RULE_TEST("ui_lists", "diplomacy_form_clear_deal", "0x0051c6b0", test_network_clear_deal);

// A city citizen's menu (city_citizen_menu, 0x004bf0a9, base ContextMenu
// table 0x00671ac0), with its two items, Convert to Specialist and Draft
// Citizen, laid out, placed and opened as context_menu_open does before
// its modal run: its size from its widest text, its margins, its border
// and its rows of the menu font's line height (or the menu's row height
// where that is more), then moved to the click.
struct CitizenMenu {
	Context& ctx;
	ScratchView<ContextMenu> storage;
	ContextMenu menu;

	explicit CitizenMenu(Context& c) : ctx(c), storage(c), menu(storage.view()) {
		direct<ui::context_menu_construct>(ctx, menu);
		direct<ui::context_menu_create>(ctx, menu, 0u);
		for (const auto& [id, label] : {std::pair{6, labels::convert_to_specialist}, std::pair{7, labels::draft_citizen}}) {
			const gaddr<char> text = direct<engine::text_buffer_check_ptr>(ctx, the_text_buffer(ctx),
			                                                               text_labels(ctx)[label / 4].get());
			direct<ui::context_menu_add_item>(ctx, menu, id, text.as<int8_t>(), false, 0);
		}
		const int32_t margin = context_menu_margin(ctx).get(), border = context_menu_border(ctx).get();
		const DrawingFont font = *context_menu_font(ctx);
		const int32_t font_line = font.extra_height() >= 0 ? font.baseline_height() + font.extra_height()
		                                                   : font.line_height().get();
		const int32_t row = font_line > menu.row_height() ? font_line : menu.row_height().get();
		int32_t width = menu.text_width() + 2 * margin + 2 * border;
		if (width > 1 && (width & 1)) --width;
		direct<engine::window_resize>(ctx, menu.form(), width, menu.rows() * row + 2 * border, 0u, 0u);
		menu.dirty() = 0;
		menu.chosen() = -1;
		direct<engine::window_move>(ctx, Window(ctx, menu.addr), 300u, 200u);
		Window(ctx, menu.addr).open(ctx, 0);
	}
	~CitizenMenu() {
		direct<ui::window_close>(ctx, Window(ctx, menu.addr));
		direct<ui::context_menu_destruct>(ctx, menu);
	}
	CitizenMenu(const CitizenMenu&) = delete;
	CitizenMenu& operator=(const CitizenMenu&) = delete;

	// A point in the menu's own coordinates inside item row `k`.
	int32_t row_y(int32_t k) const {
		const DrawingFont font = *context_menu_font(ctx);
		const int32_t line = font.extra_height() >= 0 ? font.baseline_height() + font.extra_height()
		                                              : font.line_height().get();
		const int32_t row = line > menu.row_height() ? line : menu.row_height().get();
		return context_menu_border(ctx).get() + k * row + row / 2;
	}
	Record record() const {
		return Record().add("rows", menu.rows().get()).add("chosen", menu.chosen().get())
		       .add("shown", direct<engine::window_shown>(ctx, Window(ctx, menu.addr)));
	}
};

void test_context_menu_right_button(Harness& h) {
	h.load_save("saves/iroquois_growth_limit.SAV");
	Context& ctx = h.ctx();
	struct Case {
		const char* name;
		bool up;
		int32_t x, row;
	};
	for (const Case& k : {Case{"press_on_item", false, 10, 0}, Case{"press_outside", false, -5, 0}}) {
		CitizenMenu m(ctx);
		direct<ui::context_menu_right_down>(ctx, m.menu, k.x, m.row_y(k.row));
		h.check(k.name, m.record());
	}
	for (const Case& k : {Case{"release_on_first_item", true, 10, 0}, Case{"release_on_second_item", true, 10, 1},
	                      Case{"release_outside", true, -5, 0}, Case{"release_below_items", true, 10, 5}}) {
		CitizenMenu m(ctx);
		direct<ui::context_menu_right_up>(ctx, m.menu, k.x, m.row_y(k.row));
		h.check("context_menu_right_up", "0x0061aa80", k.name, m.record());
	}
}

CIV3_RULE_TEST("ui_lists", "context_menu_right_down", "0x0061a930", test_context_menu_right_button);

// The city screen's improvements list (improvements_list_vtable, installed
// at 0x00416615), filled as the screen's draw does (city_form_draw's call
// of city_form_fill_improvements) for the capital of the save's player.
// The city screen's slots 0x108 and 0x10c, which a list's choice tells its
// parent, are method_noop_2 (0x004c1e80) and method_noop_1 (0x00402010)
// (city_form_vtable 0x006658b0).
void test_city_lists(Harness& h) {
	h.load_save("saves/iroquois_wonders.SAV");
	Context& ctx = h.ctx();
	const CityForm form = the_city_form(ctx);
	const Player p = player(ctx, 1);
	const City city(ctx, the_city_list(ctx).object(p.capital()));
	h.require(static_cast<bool>(city), "The player has a capital");
	// city_form_show opens the screen's window before its first draw.
	form.city() = city.addr;
	const Window screen(ctx, form.addr);
	screen.open(ctx, 0);
	direct<ui::city_form_fill_improvements>(ctx, form);
	const TaggedListBox list = form.improvements_list();
	const ListBox box = list.box();
	const uint32_t base = box.window().addr;
	h.require(box.base().rows().count() > 1, "The capital has several improvements");
	const ListBoxBase part = box.base();
	const auto row_y = [&](int32_t k) { return part.top_margin() + k * (part.row_height() + part.gap()) + part.row_height() / 2; };
	const int32_t x = part.margin() + 4;
	const auto record = [&] {
		return Record().add("rows", part.rows().count().get()).add("top", box.top().get())
		       .add("selected", part.selected().get()).add("hovered", part.hovered_row().get())
		       .add("notice", list_box_notice(ctx).get())
		       .add("shown", direct<engine::window_shown>(ctx, box.window().window()));
	};
	h.check("filled", record());
	// A release of the left button over the list does nothing.
	direct<ui::improvements_list_slot_74>(ctx, base, static_cast<uint32_t>(x), static_cast<uint32_t>(row_y(1)));
	h.check("improvements_list_slot_74", "0x00427090", "left_release_on_row_1", record());
	// A left double click chooses the row the first press selected, a right
	// one as well with the notice set.
	direct<ui::improvements_list_slot_84>(ctx, base, static_cast<uint32_t>(x), static_cast<uint32_t>(row_y(1)));
	direct<ui::tagged_list_box_slot_98>(ctx, base, static_cast<uint32_t>(x), static_cast<uint32_t>(row_y(1)));
	h.check("tagged_list_box_slot_98", "0x00427010", "left_double_click_row_1", record());
	direct<ui::tagged_list_box_slot_9c>(ctx, base, static_cast<uint32_t>(x), static_cast<uint32_t>(row_y(0)));
	h.check("tagged_list_box_slot_9c", "0x00427020", "right_double_click_row_0", record());
	box.window().window().close(ctx);
	screen.close(ctx);
	form.city() = 0;
}

CIV3_RULE_TEST("ui_lists", "tagged_list_box_slot_98", "0x00427010", test_city_lists);

} // namespace
