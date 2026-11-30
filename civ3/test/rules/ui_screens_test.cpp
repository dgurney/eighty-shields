#include "civ3/test/rules/harness.h"
#include "civ3/engine/state.h"

#include "civ3/engine/drawing.h"
#include "civ3/engine/window.h"
#include "civ3/engine/window_state.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/net/screen_views.h"
#include "civ3/ui/advisor_culture.h"
#include "civ3/ui/advisor_domestic.h"
#include "civ3/ui/advisor_espionage.h"
#include "civ3/ui/advisor_foreign.h"
#include "civ3/ui/advisor_military.h"
#include "civ3/ui/advisor_spaceship.h"
#include "civ3/ui/advisor_trade.h"
#include "civ3/ui/advisor_tree.h"
#include "civ3/ui/advisor_wonders.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/ui/check_box.h"
#include "civ3/ui/choice_grid.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/civilopedia_records.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/diplomacy_form.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/map_renderer.h"
#include "civ3/ui/map_view.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/ui/screen_clears.h"
#include "civ3/ui/state.h"
#include "civ3/game/state.h"

#include <string>

namespace {

using namespace civ3;
using namespace civ3::rule_test;

// The advisors opened on a page as advisors_open (0x0049d070) opens them
// before its run loop: the page chosen while the form is closed, the form
// opened and its page refreshed, which shows it.
AdvisorsForm* open_advisors(int32_t page) {
	AdvisorsForm* advisors = &civ3::the_advisors();
	advisors->current = page;
	ui::window_open(&advisors->form.window, 0u);
	ui::advisors_refresh(advisors);
	return advisors;
}

// A saved game loaded as the load dialog's views step (save_dialogs.cpp,
// views_steps) follows the load: the harness lays out the main map view,
// and this the advisors' map view, which the cultural advisor draws.
void load(Harness& h, const char* save) {
	h.load_save(save);
MapView* view(civ3::ui::the_culture_advisor().map);
	ui::map_view_lay_out(view, 0x12c, 0x91, uint8_t{1});
	ui::map_view_update(view);
}

int32_t mid_x(UiRect* box) { return (box->left + box->right) / 2; }
int32_t mid_y(UiRect* box) { return (box->top + box->bottom) / 2; }

void test_culture_advisor(Harness& h) {
load(h, "saves/benchmark_civ3complete.SAV");
	AdvisorsForm* advisors = open_advisors(0);
	ui::DomesticAdvisor* domestic = &civ3::the_domestic_advisor();
	ui::CultureAdvisor* culture = &civ3::ui::the_culture_advisor();
	h.require(civ3::engine::is_window_shown(&domestic->form()->window) && domestic->city_count > 8,
	          "The domestic advisor lists more than a page of Persia's cities");
	const auto domestic_city = [&](uint32_t row) {
		return int32_t{domestic->city_ids[static_cast<int32_t>(static_cast<uint32_t>(domestic->first_city) + row)]};
	};
	const auto culture_row_city = [&] {
		const int32_t row = culture->selected_row;
		return row < 0 ? -1 : culture->city_ids[row];
	};
	const auto record = [&] {
		return Record().add("page", advisors->current)
		       .add("domestic_shown", civ3::engine::is_window_shown(&domestic->form()->window))
		       .add("culture_shown", civ3::engine::is_window_shown(&culture->form()->window))
		       .add("culture_listed", culture->city_count).add("selected_row", culture->selected_row)
		       .add("selected_city", culture_row_city()).add("first_city", culture->first_city);
	};
	// A right-click on a city's row in the domestic advisor, away from its
	// production column (0x0051fd32), selects the city in the cultural
	// advisor and turns to it.
	UiRect* row2 = &domestic->row_boxes[2];
	ui::domestic_advisor_right_up(domestic->form(), mid_x(row2), mid_y(row2));
	h.check("domestic_row_2", record().add("clicked_city", domestic_city(2)));

	// A right-click on a city row of the cultural advisor goes back.
	// The row's start, left of the culture column whose right-click opens
	// the Civilopedia (x 0x175 to 0x1b1).
	UiRect* culture_row = &culture->row_boxes[1];
	const int32_t culture_x = culture_row->left + 8, culture_y = mid_y(culture_row);
	ui::culture_advisor_right_up(culture->form(), culture_x, culture_y);
	h.check("culture_advisor_right_up", "0x004fb860", "city_row_to_domestic", record());

	UiRect* row5 = &domestic->row_boxes[5];
	ui::domestic_advisor_right_up(domestic->form(), mid_x(row5), mid_y(row5));
	h.check("domestic_row_5", record().add("clicked_city", domestic_city(5)));

	// The advisors form passes a right-up on to its page (0x0049d8bb).
	ui::advisors_right_up(advisors, culture_x, culture_y);
	h.check("advisors_right_up", "0x0049d850", "passed_to_culture_page", record());
	// F5 turns to the cultural advisor through advisors_key's tabs
	// (0x0049d504), which refresh the page chosen.
	ui::advisors_key(advisors, 0, 0x74);
	h.check("advisors_refresh", "0x0049d240", "f5_culture_page", record());

	// Away from any region, nothing happens.
	ui::culture_advisor_right_up(culture->form(), 4, 4);
	h.check("culture_advisor_right_up", "0x004fb860", "outside_regions", record());

	// The culture meter's panel opens the Civilopedia's page on culture
	// (civilopedia_open), which the player leaves with Escape.
	Civilopedia* pedia = &civ3::the_civilopedia();
	const auto pedia_record = [&] {
		return record().add("pedia_entry", pedia->current).add("pedia_shown", civ3::engine::is_window_shown(&pedia->form.window));
	};
	h.queue_input("key ESCAPE");
	ui::culture_advisor_right_up(culture->form(), 0x200, 0x80);
	h.check("culture_advisor_right_up", "0x004fb860", "culture_help", pedia_record());
	// A building of the chosen city opens its own page.
	h.require(culture->shown_buildings[0] != -1, "The chosen city shows a building");
	UiRect* building = &culture->building_boxes[0];
	h.queue_input("key ESCAPE");
	ui::culture_advisor_right_up(culture->form(), mid_x(building), mid_y(building));
	h.check("culture_advisor_right_up", "0x004fb860", "building_page",
	        pedia_record().add("building", culture->shown_buildings[0]));

	// The wheel over the cities (x below 0x2d2) and over the buildings.
	const auto wheel = [&](int32_t delta, int32_t x) {
		ui::culture_advisor_wheel(culture->form(), delta, x, 0x150);
		return record().add("first_building", culture->first_building)
		       .add("last_first_city", culture->previous_first_city)
		       .add("last_first_building", culture->previous_first_building);
	};
	h.check("culture_advisor_wheel", "0x004fbc50", "cities_up_at_top", wheel(120, 0x100));
	h.check("culture_advisor_wheel", "0x004fbc50", "cities_down", wheel(-120, 0x100));
	h.check("culture_advisor_wheel", "0x004fbc50", "cities_down_again", wheel(-120, 0x100));
	h.check("culture_advisor_wheel", "0x004fbc50", "cities_up", wheel(120, 0x100));
	h.check("culture_advisor_wheel", "0x004fbc50", "buildings_down_at_end", wheel(-120, 0x300));
	h.check("culture_advisor_wheel", "0x004fbc50", "buildings_up_at_top", wheel(120, 0x300));

	// A double click away from the rows leaves the page open.
	ui::culture_advisor_double_click(culture->form(), 4, 4);
	h.check("culture_advisor_double_click", "0x004fbcf0", "outside_rows", record());
	// On a city's row it closes the page and opens the City screen
	// (zoom_to), which closes the advisors, until the player leaves it.
	UiRect* city_row = &culture->row_boxes[2];
	const int32_t row_city = culture->city_ids[static_cast<int32_t>(static_cast<uint32_t>(culture->first_city) + 2)];
	h.queue_input("key ESCAPE");
	ui::culture_advisor_double_click(culture->form(), city_row->left + 8, mid_y(city_row));
	CityForm* city_form = &civ3::the_city_form();
	h.check("culture_advisor_double_click", "0x004fbcf0", "city_row_opens_city_screen",
	        record().add("row_city", row_city).add("form_shown", civ3::engine::is_window_shown(&advisors->form.window))
	        .add("city_screen_open", city_form->open).add("city_screen_shown", civ3::engine::is_window_shown(&city_form->form.window)));
	if (civ3::engine::is_window_shown(&advisors->form.window)) advisors->form.window.close();

	// Rome has four cities: a double click on a row past them finds no
	// city and leaves the page open.
	load(h, "saves/rome_multiplayer.SAV");
	open_advisors(4);
	h.require(culture->city_count == 4, "Rome lists four cities");
	UiRect* empty_row = &culture->row_boxes[6];
	ui::culture_advisor_double_click(culture->form(), empty_row->left + 8, mid_y(empty_row));
	h.check("culture_advisor_double_click", "0x004fbcf0", "row_without_city", record());
	advisors->form.window.close();
}

CIV3_RULE_TEST("ui_screens", "culture_advisor_select_city", "0x004fb2f0", test_culture_advisor);

// A checksum of a surface's pixels in a box, every second pixel each way,
// for drawing that leaves no other trace.
uint32_t pixels(Surface* surface, int32_t left, int32_t top, int32_t right, int32_t bottom) {
	uint32_t hash = 2166136261u;
	for (int32_t y = top; y < bottom; y += 2)
		for (int32_t x = left; x < right; x += 2) {
			hash ^= engine::surface_get_pixel(surface, static_cast<uint32_t>(x), static_cast<uint32_t>(y));
			hash *= 16777619u;
		}
	return hash;
}

void test_trade_advisor(Harness& h) {
// Thirteen of the player's fourteen cities here are not connected
	// to its capital, more than the list's seven rows.
	load(h, "saves/rome_conquest.SAV");
	AdvisorsForm* advisors = open_advisors(1);
	TradeAdvisor* trade = &civ3::the_trade_advisor();
	h.require(civ3::engine::is_window_shown(&trade->advisor.form.window), "The trade advisor is shown");
	Surface* surface = &trade->advisor.form.surface;
	const auto goods = [&] {
		Record rec;
		for (uint32_t k = 0; k < 7; ++k) {
			UiRect* box = &trade->city_boxes[k];
			rec.hex("row" + std::to_string(k), pixels(surface, box->left, box->top - 4, box->right, box->bottom));
		}
		return rec.add("skipped", trade->offset_unconnected);
	};
	// The paint (0x005ab90d) draws the unconnected cities, each with its
	// goods (0x005ac010).
	ui::trade_paint(trade);
	h.check("trade_draw_city_goods", "0x005ad320", "first_unconnected_rows", goods());
	// The wheel over the unconnected list tests the count of the connected
	// cities (0x005afd40), one here, so it does not move.
	ui::trade_wheel(trade, -120, 0x180, 0x200);
	h.check("trade_wheel", "0x005afd40", "unconnected_list_kept_by_connected_count",
	        Record().add("skipped", trade->offset_unconnected).add("connected_skipped", trade->offset_connected));
	// Scrolled by its bar, the list draws the next cities' goods.
	trade->offset_unconnected = 3;
	ui::trade_paint(trade);
	h.check("trade_draw_city_goods", "0x005ad320", "scrolled_unconnected_rows", goods());
	// The close button tells its parent (0x0060b893), which tells the form.
	ui::button_click(&trade->close.control, 0u, 0u);
	h.check("trade_button", "0x005ab660", "close_button", Record().add("form_shown", civ3::engine::is_window_shown(&advisors->form.window))
	        .add("page_shown", civ3::engine::is_window_shown(&trade->advisor.form.window)));

	load(h, "saves/benchmark_civ3complete.SAV");
	advisors = open_advisors(1);
	trade = &civ3::the_trade_advisor();
	ui::trade_paint(trade);
	const auto offsets = [&] {
		return Record().add("connected", trade->offset_connected).add("unconnected", trade->offset_unconnected)
		       .add("civs", trade->offset_civs);
	};
	// The connected list (x to 0xf4) holds 59 cities, the civilizations'
	// (x from 0x22c) Persia's six partners.
	const auto wheel = [&](const char* name, int32_t delta, int32_t x, int32_t y) {
		ui::trade_wheel(trade, delta, x, y);
		h.check("trade_wheel", "0x005afd40", name, offsets());
	};
	wheel("connected_up_at_top", 120, 0x80, 0x200);
	wheel("connected_down", -120, 0x80, 0x200);
	wheel("connected_down_again", -120, 0x80, 0x200);
	wheel("connected_up", 120, 0x80, 0x200);
	wheel("above_lists", -120, 0x80, 0x100);
	wheel("civs_down", -120, 0x300, 0x200);
	wheel("civs_up", 120, 0x300, 0x200);
	wheel("civs_up_at_top", 120, 0x300, 0x200);
	wheel("zero_delta", 0, 0x80, 0x200);

	// A right-click on a partner's box left of its goods (0x5a past its
	// left) shows nothing more and opens nothing. The first box holds the
	// list's heading (trade_draw_civs, 0x005ac050), the second the first
	// partner.
	UiRect* civ_box = &trade->civ_boxes[1];
	const auto hovers = [&] {
		Record rec;
		for (uint32_t k = 0; k < 7; ++k) rec.add("hover" + std::to_string(k), trade->hover[k]);
		return rec.add("cursor_set", trade->cursor_set);
	};
	ui::trade_right_click(trade, civ_box->left + 4, mid_y(civ_box));
	h.check("trade_right_click", "0x005ac7f0", "partner_box_left_edge", hovers().add("civ", trade->civ_ids[1]));
	ui::trade_right_click(trade, 2, 2);
	h.check("trade_right_click", "0x005ac7f0", "outside_boxes", hovers());
	// On the first good a partner can sell, its page in the Civilopedia,
	// which the player leaves.
	{
		const int32_t me = the_main_screen().screen_player;
		Civilopedia* pedia = &civ3::the_civilopedia();
		int32_t box = -1, good = -1, total = 0;
		for (uint32_t k = 1; k < 8 && box == -1; ++k) {
			const int32_t civ = trade->civ_ids[k];
			if (civ <= 0) continue;
			total = 0;
			int32_t first = -1;
			for (int32_t g = 0; g < the_scenario().resource_count; ++g)
				if (players::can_export(player(static_cast<uint32_t>(civ)), me, g, true, 1, true)) {
					if (first == -1) first = g;
					++total;
				}
			if (total) {
				box = static_cast<int32_t>(k);
				good = first;
			}
		}
		h.require(box != -1, "A partner can sell Persia a good");
		UiRect* partner = &trade->civ_boxes[box];
		h.queue_input("key ESCAPE");
		ui::trade_right_click(trade, partner->left + 0x5a + 2, mid_y(partner));
		h.check("trade_right_click", "0x005ac7f0", "partner_good_page",
		        hovers().add("box", box).add("good", good).add("goods", total).add("pedia_entry", pedia->current)
		        .add("pedia_shown", civ3::engine::is_window_shown(&pedia->form.window)));
	}

	// A double click opens diplomacy only on a box with a civilization
	// and while no diplomacy is open (0x005afbd0).
	ui::trade_double_click(trade, 2, 2);
	h.check("trade_double_click", "0x005afbd0", "outside_boxes", Record().add("busy", trade->busy)
	        .add("form_shown", civ3::engine::is_window_shown(&advisors->form.window)));
	UiRect* last_box = &trade->civ_boxes[7];
	h.require(trade->civ_ids[7] == -1, "Persia's six partners leave the last box empty");
	ui::trade_double_click(trade, mid_x(last_box), mid_y(last_box));
	h.check("trade_double_click", "0x005afbd0", "box_without_civ", Record().add("busy", trade->busy)
	        .add("civ", trade->civ_ids[7]).add("form_shown", civ3::engine::is_window_shown(&advisors->form.window)));
	// On a partner's box: the advisors close for the diplomacy screen,
	// which the player leaves with Escape.
	{
		UiRect* partner = &trade->civ_boxes[1];
		DiplomacyForm* diplomacy = &civ3::the_diplomacy_form();
		h.queue_input("key ESCAPE");
		ui::trade_double_click(trade, mid_x(partner), mid_y(partner));
		h.check("trade_double_click", "0x005afbd0", "partner_box_diplomacy",
		        Record().add("busy", trade->busy).add("civ", trade->civ_ids[1])
		        .add("other", diplomacy->other).add("diplomacy_shown", civ3::engine::is_window_shown(&diplomacy->form.window))
		        .add("form_shown", civ3::engine::is_window_shown(&advisors->form.window)));
		advisors = open_advisors(1);
	}
	// Another id than the close button's does nothing.
	ui::trade_button(civ3::cast<Window*>(trade), 0);
	h.check("trade_button", "0x005ab660", "other_id", Record().add("form_shown", civ3::engine::is_window_shown(&advisors->form.window)));
	advisors->form.window.close();
}

CIV3_RULE_TEST("ui_screens", "trade_draw_city_goods", "0x005ad320", test_trade_advisor);

void test_military_advisor(Harness& h) {
	const auto rows = [&](ui::MilitaryAdvisor* military) {
		Record rec;
		rec.add("shown_player", military->shown_player).add("menu_state", military->unknown_28d38);
		for (uint32_t k = 0; k < 2; ++k)
			rec.add("first_type" + std::to_string(k), military->first_type_row[k])
			   .add("first_city" + std::to_string(k), military->first_city_row[k]);
		std::string columns;
		for (uint32_t list = 0; list < 4; ++list)
			for (uint32_t k = 0; k < 6; ++k) columns += std::to_string(military->row_columns[list][k]) + ",";
		for (uint32_t k = 0; k < 4; ++k) columns += std::to_string(military->panel_columns[k]) + ",";
		return rec.add("columns", columns);
	};
	// The player has met no one in this game: the chooser of the right-hand
	// heading (0x00571ff6) lists nobody and opens no menu.
	load(h, "saves/middle_ages_histograph.SAV");
	AdvisorsForm* advisors = open_advisors(2);
	ui::MilitaryAdvisor* military = &civ3::ui::the_military_advisor();
	h.require(civ3::engine::is_window_shown(&military->form()->window), "The military advisor is shown");
	ui::military_advisor_choose_player(military);
	h.check("military_advisor_choose_player", "0x00570e20", "nobody_met", rows(military));
	advisors->form.window.close();

	load(h, "saves/benchmark_civ3complete.SAV");
	advisors = open_advisors(2);
	military = &civ3::ui::the_military_advisor();
	// Persia has met six civilizations: the menu of them runs until the
	// player leaves it (Escape, no choice) or chooses with the arrows and
	// Return (context_menu_key_down).
	h.queue_input("key ESCAPE");
	ui::military_advisor_choose_player(military);
	h.check("military_advisor_choose_player", "0x00570e20", "menu_left", rows(military));
	h.queue_input("key DOWN; key DOWN; key DOWN; key RETURN");
	ui::military_advisor_choose_player(military);
	h.check("military_advisor_choose_player", "0x00570e20", "third_chosen", rows(military));
	h.queue_input("key UP; key RETURN");
	ui::military_advisor_choose_player(military);
	h.check("military_advisor_choose_player", "0x00570e20", "last_chosen_round_the_top", rows(military));
	const auto wheel = [&](const char* name, int32_t delta, int32_t x, int32_t y) {
		ui::military_advisor_wheel(military, delta, x, y);
		h.check("military_advisor_wheel", "0x00575fa0", name, rows(military));
	};
	wheel("left_down", -120, 0x100, 0x150);
	wheel("left_down_again", -120, 0x100, 0x150);
	wheel("left_up", 120, 0x100, 0x150);
	wheel("right_list", -120, 0x300, 0x150);
	UiRect* row = &military->our_hit_rows[0];
	wheel("our_first_row", -120, mid_x(row), mid_y(row));
	wheel("left_panel", -120, 0x90, 0x2a0);
	// The close button, the only button the screen parents (0x0056e2eb),
	// closes the advisors through the form's button (0x0056f970).
	ui::button_click(&military->close_button.control, 0u, 0u);
	h.check("military_advisor_scrolled", "0x0056f970", "close_button",
	        Record().add("form_shown", civ3::engine::is_window_shown(&advisors->form.window)));
}

CIV3_RULE_TEST("ui_screens", "military_advisor_wheel", "0x00575fa0", test_military_advisor);

void test_tech_goals(Harness& h) {
	load(h, "saves/iroquois_democracy_research.SAV");
	const int32_t me = the_main_screen().screen_player;
	Player* mine = player(static_cast<uint32_t>(me));
	// Goals queued in the order of the tree, the second since learned some
	// other way (a trade, a hut or a theft), as the tree's chart can
	// queue them (0x005a74e7 drops the known ones only as it closes).
	int32_t known = -1, unknown[2] = {mine->research, -1};
	for (int32_t tech = 0; tech < the_scenario().tech_count; ++tech) {
		if (players::has_tech(mine, tech)) {
			if (known == -1) known = tech;
		} else if (tech != unknown[0] && unknown[1] == -1) {
			unknown[1] = tech;
		}
	}
	h.require(known != -1 && unknown[0] >= 0 && unknown[1] != -1, "The Iroquois know some techs and not others");
	AdvisorsForm* advisors = open_advisors(5);
	ui::TechTree* tree = civ3::cast<ui::TechTree*>(the_tech_tree());
	h.require(civ3::engine::is_window_shown(&tree->form()->window) && tree->thief == -1, "The science advisor shows the player's tree");
	Ring* ring(tree->ring);
	const auto goals = [&] {
		std::string list;
		for (int32_t k = 0; k < ring->count; ++k)
			list += std::to_string(ring->items[static_cast<uint32_t>((ring->start + k) % 256)]) + ",";
		return Record().add("goals", list).add("count", ring->count).add("changed", ring->changed)
		       .add("research", mine->research).add("page", advisors->current)
		       .add("tree_shown", civ3::engine::is_window_shown(&tree->form()->window));
	};
	ring->start = 254;
	ring->count = 3;
	ring->items[254] = unknown[0];
	ring->items[255] = known;
	ring->items[0] = unknown[1];
	ring->changed = 0;
	// F1 leaves the tree for the domestic advisor (0x0049d487), which
	// asks the tree whether it closes (slot 0x178).
	ui::advisors_key(advisors, 0, 0x70);
	h.check("ring_remove_at", "0x005aa060", "known_goal_dropped_on_close",
	        goals().add("known", known).add("first", unknown[0]).add("last", unknown[1]));
	advisors->form.window.close();
}

CIV3_RULE_TEST("ui_screens", "ring_remove_at", "0x005aa060", test_tech_goals);

// The lines a drawing counts between the leaders' places (0x3654), as
// "from>to:count" for each nonzero count.
std::string line_counts(ui::ForeignAdvisor* foreign) {
	std::string list;
	for (uint32_t k = 0; k < 64; ++k)
		if (const int32_t n = foreign->line_counts[k])
			list += std::to_string(k / 8) + ">" + std::to_string(k % 8) + ":" + std::to_string(n) + ",";
	return list;
}

// The first a, b and d in the game, a below b, where a holds an alliance
// (or an embargo) with b against d, as draw_triples (0x0052f268) looks.
struct Triple {
	int32_t a = -1, b = -1, d = -1;
};
Triple first_triple(bool embargo) {
	const uint32_t in_game = the_game().player_bits;
	for (uint32_t a = 1; a < 32; ++a)
		for (uint32_t b = a + 1; b < 32; ++b)
			for (uint32_t d = 1; d < 32; ++d) {
				if (!(in_game >> a & in_game >> b & in_game >> d & 1)) continue;
				Player* owner = player(a);
				const uint32_t targets = (embargo ? owner->embargoes[d] : owner->alliances[d]);
				if (targets >> b & 1) return {static_cast<int32_t>(a), static_cast<int32_t>(b), static_cast<int32_t>(d)};
			}
	return {};
}

void test_foreign_advisor(Harness& h) {
	const auto run = [&](const char* save, const char* name, bool embargo) {
		load(h, save);
		AdvisorsForm* advisors = open_advisors(3);
		ui::ForeignAdvisor* foreign = &civ3::ui::the_foreign_advisor();
		h.require(civ3::engine::is_window_shown(&foreign->form()->window), "The foreign advisor is shown");
		const Triple triple = first_triple(embargo);
		h.require(triple.a != -1, "Two civilizations hold a pact against a third");
		if (embargo) {
			// The trade tab (0x0052f845 draws its pacts).
			UiRect* tab = &foreign->tab_boxes[1];
			ui::foreign_advisor_on_left(foreign, mid_x(tab), mid_y(tab));
		}
		// The first of the pact's leaders chosen, so that its lines show.
		for (uint32_t k = 0; k < 8; ++k)
			if (foreign->record.compared[k] == triple.a) {
				UiRect* leader = &foreign->leader_boxes[k];
				ui::foreign_advisor_on_left(foreign, mid_x(leader), mid_y(leader));
			}
		std::string compared;
		for (uint32_t k = 0; k < 8; ++k)
			compared += std::to_string(foreign->record.compared[k]) + "/" +
			            std::to_string(foreign->record.compared_flags[k]) + ",";
		const bool knows = ui::foreign_advisor_knows_triple(foreign, triple.a, triple.b, triple.d);
		const auto triple_record = [&] {
			return Record().add("a", triple.a).add("b", triple.b).add("d", triple.d).add("compared", compared)
			       .add("knows", knows).add("mode", foreign->record.mode);
		};
		h.check("foreign_advisor_knows_triple", "0x005345a0", std::string(name) + "_triple",
		        triple_record());
		// The pacts' check box, alliances' fifth of the relations tab and
		// embargoes' third of the trade tab's, ticked by its key's Space
		// (0x0061ef0a), as the window's raw key (0x006062ce) passes it on.
		CheckBox* box = &foreign->check_boxes[embargo ? 8 : 4];
		Window* box_window = civ3::cast<Window*>(box->window());
		const auto marked = [&] { return ui::check_box_marked_id(box, 0) != 0; };
		const bool before = marked();
		ui::foreign_advisor_draw(foreign);
		const uint32_t unticked = pixels(&foreign->form()->surface, 0, 0, 0x2d0, 0x2c0);
		engine::window_raw_key_down(box_window, 0x20u);
		h.check("check_box_toggle", "0x0061e1d0", std::string(name) + "_space_ticks",
		        Record().add("before", before).add("after", marked()).add("cursor_row", box->cursor_row()));
		// The paint (slot 0x58) reads the boxes, then draws the lines and
		// the dashed triangles of the pacts shown.
		ui::foreign_advisor_draw(foreign);
		h.check("foreign_advisor_draw_triangle", "0x0052ed60", std::string(name) + "_lines",
		        triple_record().add("lines", line_counts(foreign))
		            .hex("unticked", unticked).hex("pixels", pixels(&foreign->form()->surface, 0, 0, 0x2d0, 0x2c0)));
		// A double click on the box (slot 0x98, which window_left_double_click
		// reaches at 0x0060591c) tells its choice's callback.
		box_window->left_double_click(4, 4);
		h.check("check_box_slot_98", "0x0061f3f0", std::string(name) + "_double_click",
		        Record().add("marked", marked()).add("cursor_row", box->cursor_row()));
		advisors->form.window.close();
	};
	run("saves/xerxes_espionage.SAV", "alliance", false);
	run("saves/celts_space_race.SAV", "celts_alliance", false);
	// Embargoes whose places' triangles cross lines that count_crossing
	// (0x00534120) moves aside: places 0, 4 and 5, and 0, 3 and 6.
	run("saves/doomstacked_gog.SAV", "embargo", true);
	run("saves/trade_freeze.SAV", "trade_freeze_embargo", true);
}

CIV3_RULE_TEST("ui_screens", "foreign_advisor_count_crossing", "0x00534120", test_foreign_advisor);

void test_foreign_deals(Harness& h) {
load(h, "saves/celts_space_race.SAV");
	AdvisorsForm* advisors = open_advisors(3);
	ui::ForeignAdvisor* foreign = &civ3::ui::the_foreign_advisor();
	ScrollBar* bar = &foreign->deals_bar;
	// The deals tab with each other leader chosen in turn, until one's
	// deals overflow the panel, whose drawing (0x0052fbd0) opens the bar.
	UiRect* tab = &foreign->tab_boxes[2];
	ui::foreign_advisor_on_left(foreign, mid_x(tab), mid_y(tab));
	const int32_t me = the_main_screen().screen_player;
	for (uint32_t k = 0; k < 8 && !civ3::engine::is_window_shown(civ3::cast<Window*>(bar)); ++k) {
		const int32_t p = foreign->record.compared[k];
		if (p == -1 || p == me) continue;
		UiRect* leader = &foreign->leader_boxes[k];
		ui::foreign_advisor_on_left(foreign, mid_x(leader), mid_y(leader));
		ui::foreign_advisor_draw(foreign);
	}
	h.require(civ3::engine::is_window_shown(civ3::cast<Window*>(bar)), "A partner's deals overflow the panel");
	const auto record = [&] {
		return Record().add("mode", foreign->record.mode).add("deals_of", foreign->deals_of)
		       .add("bar_shown", civ3::engine::is_window_shown(civ3::cast<Window*>(bar))).add("maximum", bar->maximum)
		       .add("position", bar->position).add("scroll", foreign->deals_scroll);
	};
	// The bar's arrow tells its parent (slot 0xe4, window_scroll_tracked,
	// 0x005432a0), which passes it on to slot 0xe8.
	ui::scroll_bar_arrow_click(bar, 2u);
	h.check("arrow_down", record());
	ui::scroll_bar_arrow_click(bar, 2u);
	h.check("arrow_down_again", record());
	ui::scroll_bar_arrow_click(bar, 1u);
	h.check("arrow_up", record());
	advisors->form.window.close();
}

CIV3_RULE_TEST("ui_screens", "foreign_advisor_scrolled", "0x00535aa0", test_foreign_deals);

void test_espionage_screen(Harness& h) {
load(h, "saves/benchmark_civ3complete.SAV");
	ui::EspionageState* screen = &civ3::the_espionage_screen();
	Form* self = &screen->form;
	// The screen set up and opened as espionage_screen_open's reopen does
	// before its run loop (0x0052b170), on the civilization row with the
	// most cities, whose list overflows its thirteen rows.
	ui::espionage_screen_setup(screen, -1);
	const int32_t civs = screen->civ_count;
	int32_t row = 0, most = -1;
	for (int32_t k = 0; k < civs; ++k) {
		ui::espionage_screen_setup(screen, k);
		if (screen->city_count > most) {
			most = screen->city_count;
			row = k;
		}
	}
	ui::espionage_screen_setup(screen, row);
	ui::window_open(civ3::cast<Window*>(self), 0u);
	ScrollBar* cities = &screen->bars[1];
	h.require(most > 13 && civ3::engine::is_window_shown(civ3::cast<Window*>(cities)), "The chosen civilization's cities overflow the list");
	const auto record = [&] {
		return Record().add("civs", screen->civ_count).add("cities", screen->city_count)
		       .add("first_civ", screen->first_shown[0]).add("first_city", screen->first_shown[1])
		       .add("bar", cities->position).add("left_bar_shown", civ3::engine::is_window_shown(civ3::cast<Window*>(screen->bars[0])));
	};
	const auto wheel = [&](const char* name, int32_t delta, int32_t x, int32_t y) {
		ui::espionage_screen_on_wheel(screen, delta, x, y);
		h.check("espionage_screen_on_wheel", "0x0052b230", name, record());
	};
	wheel("cities_down", -120, 0x300, 0x100);
	wheel("cities_down_again", -120, 0x300, 0x100);
	wheel("cities_up", 120, 0x300, 0x100);
	wheel("zero_delta", 0, 0x300, 0x100);
	wheel("civs_without_bar", -120, 0x100, 0x100);
	wheel("outside_lists", -120, 0x200, 0x300);
	// The bar's arrow tells its parent the new place (0x0060dff7).
	ui::scroll_bar_arrow_click(cities, 2u);
	h.check("arrow_down", record());
	for (int32_t k = 0; k < most; ++k) ui::scroll_bar_arrow_click(cities, 2u);
	h.check("arrow_down_at_end", record());
	wheel("cities_down_at_end", -120, 0x300, 0x100);
	wheel("cities_up_from_end", 120, 0x300, 0x100);
	ui::espionage_screen_close(screen);
}

CIV3_RULE_TEST("ui_screens", "espionage_screen_scrolled", "0x0052b210", test_espionage_screen);

void test_wonders_screen(Harness& h) {
load(h, "saves/benchmark_civ3complete.SAV");
	Form* screen = &civ3::the_wonders_screen().form;
	// Set up and opened as wonders_screen_show (0x005d08a0) does before its
	// run loop. Its rows are known only by what it draws: the page's
	// pixels after each wheel's turn.
	ui::wonders_screen_set_up(screen);
	ui::window_open(&screen->window, 0u);
	const auto page = [&] {
		ui::wonders_screen_draw(screen);
		return pixels(&screen->surface, 0, 0, 0x400, 0x300);
	};
	const uint32_t first = page();
	const auto wheel = [&](int32_t delta) {
		ui::wonders_screen_wheel(screen, delta, 0x200u, 0x180u);
		return page();
	};
	const uint32_t up_at_top = wheel(120);
	const uint32_t down = wheel(-120);
	const uint32_t down_again = wheel(-120);
	const uint32_t up = wheel(120);
	uint32_t last = up, steps = 0;
	for (; steps < 64; ++steps) {
		const uint32_t next = wheel(-120);
		if (next == last) break;
		last = next;
	}
	h.check("wonders_screen_wheel", "0x005d1560", "pages", Record().hex("first", first).add("up_at_top", up_at_top == first)
	        .hex("down", down).hex("down_again", down_again).add("up_is_down", up == down)
	        .add("steps_to_end", steps).hex("end", last));
	screen->window.close();
}

CIV3_RULE_TEST("ui_screens", "wonders_screen_wheel", "0x005d1560", test_wonders_screen);

void test_script_buttons(Harness& h) {
load(h, "saves/benchmark_civ3complete.SAV");
	Popup* popup(ui::get_popup_form());
	// The debug key's popup of the unit to make (main_screen_debug_key,
	// script entry EDITORUNIT), whose #BUTTON lines (0x0061119f) give it
	// three buttons of its own.
	const ScratchString key("EDITORUNIT");
	popup->set_script_text(script_path().ptr(), key.ptr(), -1, 0u, Popup::cancel, 0u);
	const ScratchString choice("Warrior");
	ui::popup_add_choice(popup->choices(), choice.ptr(), 0);
	// The player cancels it.
	h.queue_input("key ESCAPE");
	const int32_t result = ui::popup_show(popup, 0, 0);
	const auto buttons = [&] {
		std::string list;
		for (uint32_t k = 0; k < 8; ++k) {
			Button* button = popup->choice_buttons[k];
			list += button ? std::to_string(button->control.id) : std::string("-");
			list += ",";
		}
		return list;
	};
	const std::string made = buttons();
	const bool popup_shown = civ3::engine::is_window_shown(&popup->form.window);
	// Any later popup resets this one first, deleting its buttons through
	// their windows' slot 0 (0x0061012d).
	const ScratchString next("EDITORBLDG");
	popup->set_script_text(script_path().ptr(), next.ptr(), -1, 0u, Popup::cancel, 0u);
	h.check("button_delete", "0x00416060", "script_buttons_deleted_by_next_popup",
	        Record().add("result", result).add("made", made).add("popup_shown", popup_shown).add("after_reset", buttons())
	        .add("labels", popup->script_button_labels.count));
	ui::popup_reset(popup);
}

CIV3_RULE_TEST("ui_screens", "button_delete", "0x00416060", test_script_buttons);

void test_button_drag(Harness& h) {
load(h, "saves/benchmark_civ3complete.SAV");
	AdvisorsForm* advisors = open_advisors(1);
	TradeAdvisor* trade = &civ3::the_trade_advisor();
	Button* button = &trade->close;
	Control* control = &button->control;
	h.require(civ3::engine::is_window_shown(&control->form.window), "The trade advisor's close button is shown");
	// The pointer over the button with the left button held, as the
	// event sink leaves them (window_system's hovered window and press).
	auto& state = engine::window_system();
	Window* const hovered = state.hovered_window;
	const uint32_t pressed_before = state.left_pressed;
	state.hovered_window = &control->form.window;
	state.left_pressed = 1;
	ui::button_press(control, 0u, 0u);
	const auto record = [&] {
		return Record().add("pressed", control->pressed).add("hovered", control->hovered)
		       .add("holds_input", civ3::same_place(state.input_holder, control))
		       .add("form_shown", civ3::engine::is_window_shown(&advisors->form.window));
	};
	h.check("pressed", record());
	// Moves while it holds the press (button_mouse_move, 0x0060ab55):
	// out of the button lets go, back in presses again.
	ui::button_mouse_move(button, -6, -6);
	h.check("dragged_out", record());
	ui::button_mouse_move(button, -8, 4);
	h.check("still_out", record());
	ui::button_mouse_move(button, 3, 3);
	h.check("dragged_back", record());
	ui::button_mouse_move(button, 4, 4);
	h.check("moved_within", record());
	// Without the press held, a move does nothing.
	state.left_pressed = 0;
	ui::button_mouse_move(button, -6, -6);
	h.check("released_elsewhere", record());
	state.hovered_window = hovered;
	state.left_pressed = pressed_before;
	state.input_holder = nullptr;
	advisors->form.window.close();
}

CIV3_RULE_TEST("ui_screens", "button_drag", "0x0060b630", test_button_drag);

void test_resource_grid(Harness& h) {
load(h, "saves/benchmark_civ3complete.SAV");
	const int32_t me = the_main_screen().screen_player;
	Scenario* scenario = &the_scenario();
	// The city of Persia's with the most strategic resources.
	City* city(0);
	int32_t most = 0;
	const auto strategic = [&](City* at) {
		int32_t n = 0;
		for (int32_t g = 0; g < scenario->resource_count; ++g)
			if (cities::has_resource(at, g) &&
			    biq::resource::is_strategic(&scenario->resources[static_cast<uint32_t>(g)]))
				++n;
		return n;
	};
	for (int32_t id = 0; id <= the_city_list().last; ++id) {
		City* at(civ3::cast<City*>(the_city_list().object(id)));
		if (!at || at->owner != static_cast<uint32_t>(me)) continue;
		if (const int32_t n = strategic(at); n > most) {
			most = n;
			city = at;
		}
	}
	h.require(most >= 2, "A city of Persia's has two strategic resources or more");
	// The City screen's resources button (city_form_button, 0x0041b6c0):
	// a picture per strategic resource, ten rows a column, which makes the
	// choices a grid (popup.cpp's kind 8), shown and run until the player
	// leaves it. Each run makes it anew, as each press of the button does.
	Popup* popup(ui::get_popup_form());
	ChoiceGrid* grid = popup->picture_grid();
	RegionMap* regions = &grid->regions;
	const auto run = [&](const std::string& steps) {
		ui::popup_clear_choices(popup, 0u, 0);
		ui::popup_set_position(popup, Popup::keep, 0x28);
		ui::popup_set_title(popup, static_cast<const char*>(civ3::the_city_form().section_labels[CityForm::resources_label]));
		popup->choices_part()->most_column_rows = 10;
		for (int32_t g = scenario->resource_count - 1; g >= 0; --g) {
			biq::Resource* good = &scenario->resources[static_cast<uint32_t>(g)];
			if (!cities::has_resource(city, g) || !biq::resource::is_strategic(good)) continue;
			const std::string caption = std::string(good->name.view()) + ": " +
			                            std::to_string(player(static_cast<uint32_t>(me))->spare_resources[g] + 1);
			const ScratchString text(caption);
			civ3::Sprite* sprite = ui::map_renderer_resource_sprite(&civ3::the_map_renderer(), good->icon, false);
			popup->unknown_13d8 = popup->picture_grid()->pictures.count ? nullptr : sprite;
			ui::popup_picture_set(popup->picture_grid(), sprite, text.ptr(), g);
		}
		h.queue_input(steps);
		const int32_t result = ui::popup_show(popup, 0, 0);
		std::string boxes;
		for (int32_t k = 0; k < regions->count; ++k) {
			UiRect* box = &regions->entries[k].rect;
			boxes += std::to_string(regions->entries[k].id) + "@" +
			         std::to_string(box->left) + "," + std::to_string(box->top) + "," +
			         std::to_string(box->right) + "," + std::to_string(box->bottom) + ";";
		}
		return Record().add("result", result).add("pictures", grid->pictures.count)
		       .add("selected", grid->part()->selected)
		       .add("cell", std::to_string(grid->cell_width) + "x" + std::to_string(grid->cell_height))
		       .add("caption_width", grid->caption_width).add("line_height", grid->line_height)
		       .add("regions", boxes).add("shown", civ3::engine::is_window_shown(&popup->form.window));
	};
	// Left as it opened: its layout (choice_grid_attach, 0x00614a58), its
	// paint (popup slot 0x58) and its focus as the window opens (slot 0xf0,
	// 0x006050ed).
	const Record opened = run("key RETURN");
	h.require(grid->pictures.count == most && regions->count == most, "The grid shows the city's resources");
	h.check("choice_grid_layout", "0x00614e20", "city_resources", opened);
	h.check("choice_grid_paint", "0x006157c0", "city_resources",
	        Record(opened).hex("pixels", pixels(&grid->form()->surface, 0, 0, 0x30 + grid->caption_width, 0x118)));
	h.check("choice_grid_refresh", "0x00615a80", "focused_as_opened", opened);
	// The second picture's middle on the screen, from the grid's window.
	UiRect* second = &regions->entries[1].rect;
	const Scratch<int32_t> sx(mid_x(second)), sy(mid_y(second));
	engine::window_to_screen(popup->choices_window(), sx.ptr(), sy.ptr());
	const std::string at = std::to_string(sx.get()) + " " + std::to_string(sy.get());
	h.check("second_picture_on_screen", Record().add("at", at));
	// A left click: down (slot 0x78), up (0x74, which chooses the picture
	// under it) and released (0x7c).
	h.check("choice_grid_select_at", "0x00615560", "click_second_picture", run("click " + at + "; key RETURN"));
	// A right click: down (0x84), up (0x80) and released (0x88), which
	// choose nothing. It follows a left click, so it makes no double click
	// (the platform's on_button pairs presses of one button).
	h.check("choice_grid_press_80", "0x00615680", "right_click_second_picture",
	        run("click " + at + " right; key RETURN"));
	// Off the pictures nothing is chosen; the first click follows a right
	// one, the second is elsewhere, so neither is a double click.
	h.check("choice_grid_select_at", "0x00615560", "click_between_pictures",
	        run("click " + at + "; click " + std::to_string(sx.get() + 0x200) + " " + std::to_string(sy.get()) + "; key RETURN"));
	// The arrow keys move the choice (0x0061958f).
	h.check("choice_grid_key", "0x00615890", "down_down_up", run("key DOWN; key DOWN; key UP; key RETURN"));
	h.check("choice_grid_key", "0x00615890", "up_at_first", run("key UP; key RETURN"));
	h.check("choice_grid_key", "0x00615890", "sideways_in_one_column", run("key DOWN; key DOWN; key RIGHT; key LEFT; key RETURN"));
	h.check("choice_grid_key", "0x00615890", "down_past_last", run("key DOWN; key DOWN; key DOWN; key DOWN; key DOWN; key DOWN; key RETURN"));
	ui::popup_reset(popup);
}

CIV3_RULE_TEST("ui_screens", "choice_grid_draw_item", "0x00615150", test_resource_grid);

void test_spaceship_screen(Harness& h) {
load(h, "saves/celts_space_race.SAV");
	Form* screen = &civ3::the_spaceship_screen().form;
	// Loaded, filled and opened as spaceship_screen_update (0x005a3910)
	// does before its own loop.
	ui::spaceship_screen_load(screen);
	ui::spaceship_screen_fill(screen);
	ui::spaceship_screen_mark_hot_spots(screen);
	ui::window_open(&screen->window, 0u);
	h.require(civ3::engine::is_window_shown(&screen->window), "The spaceship screen is shown");
	// A right-click away from the hot spots: the hot spot's map holds
	// 0xff there, past the buildings, so no page opens (0x005a5300).
	Civilopedia* pedia = &civ3::the_civilopedia();
	const int32_t entry = pedia->current;
	ui::spaceship_screen_right_click(screen, 2, 2);
	h.check("away_from_spots", Record().add("pedia_shown", civ3::engine::is_window_shown(&pedia->form.window))
	        .add("pedia_entry_kept", pedia->current == entry).add("screen_shown", civ3::engine::is_window_shown(&screen->window)));
	ui::spaceship_screen_close(screen);
}

CIV3_RULE_TEST("ui_screens", "spaceship_screen_right_click", "0x005a5300", test_spaceship_screen);

} // namespace
