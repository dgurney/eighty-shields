// Another player's wonder begun, as the travelers report it on the main
// screen (civ3/include/civ3/ui/main_screen.h), and the summaries' callbacks
// that open an advisor.

#include "civ3/engine/snippets.h"
#include "civ3/net/screens.h"
#include "civ3/engine/text.h"
#include "civ3/source_literals.h"
#include "civ3/exe_names.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/scenario.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/state.h"
#include "civ3/game/state.h"

namespace {
namespace source_literals {

CIV3_STRING(str_summary_travelers_report, "SUMMARY_TRAVELERS_REPORT");
CIV3_STRING(str_verbose_travelers_report, "VERBOSE_TRAVELERS_REPORT");

} // namespace source_literals
} // namespace

namespace {

constexpr uint32_t none = 0xFFFFFFFFu;
// The game's preference of the travelers' reports (Game::preferences [likely]).
constexpr uint32_t travelers_reports = 0x4000000;
// The main screen's popup, at 0x1668c, whose text slot the report uses, and
// its message log, at 0x5450 (globals::main_gui).

// The culture advisor's index among the advisors [likely].
constexpr uint32_t foreign_advisor = 3, culture_advisor = 4;

} // namespace

namespace civ3::ui {

// The summary's callback of a travelers' report: the culture advisor opened
// unless the summary was closed [likely].
void summary_open_culture_advisor(int32_t closed) {
	if (!closed) civ3::the_advisors().open_advisor(static_cast<int32_t>(culture_advisor));
}

// The same of a civilization destroyed (MainScreen::civ_destroyed's): the
// foreign advisor.
void summary_open_foreign_advisor(int32_t closed) {
	if (!closed) civ3::the_advisors().open_advisor(static_cast<int32_t>(foreign_advisor));
}

} // namespace civ3::ui

// Another `player` in contact with the screen's player begun wonder
// `building` (its absolute value): the travelers' report shown and summed up,
// where the game reports them and the screen's player's turn does not wait.
void civ3::MainScreen::wonder_started(int32_t player, int32_t building) {
	MainScreen* self = this;
	const int32_t b = building < 0 ? static_cast<int32_t>(0u - static_cast<uint32_t>(building)) : building;
	if (!(the_game().preferences & travelers_reports)) return;
	const int32_t screen = self->screen_player;
	if (player == screen || self->turn_waiting) return;
	if (!(civ3::player(civ3::game_state, screen)->contact[player] & 1)) return;
	char* const noun = civ3::player(civ3::game_state, player)->civ_noun(civ3::game_state);
	civ3::engine::text_param_string(0, noun, static_cast<int32_t>(none), static_cast<int32_t>(none));
	char* const name = civ3::scenario::building(civ3::game_state, b)->name.ptr();
	civ3::engine::text_param_string(1, name, static_cast<int32_t>(none), static_cast<int32_t>(none));
	const uint32_t kind = civ3::biq::building::civilopedia_kind(civ3::game_state, static_cast<uint32_t>(b));
	const uint32_t link = static_cast<uint32_t>(the_civilopedia().linked_entry(b, static_cast<int32_t>(kind)));
	civ3::engine::text_param_link(0, name, static_cast<int32_t>(link));
	self->game_popup()->set_script_text(static_cast<const char*>(civ3::script_path().ptr()), ::source_literals::str_verbose_travelers_report.ptr(), -1, 0, 0, 0);
	static_cast<MainGui*>(&self->main_gui)->show_notice(::source_literals::str_summary_travelers_report.ptr(), &ui::summary_open_culture_advisor);
}

