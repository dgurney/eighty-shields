// What the game asks of its install, and the files it sees to at its start
// (civ3/include/civ3/game/install.h).
//
// The original reads Min_Install under HKLM\SOFTWARE\Infogrames
// Interactive\Civilization* III, which only a CD install sets; where it is
// set, the victory movies and the era music are looked for on a CD, found by
// a scan of the drives (0x0054c950). The GOG install does not set it, and
// the remaster is never a minimal install, so nothing reaches the scan,
// which is left out.
//
// The start-up's folders go through the C runtime's _mkdir, which is the
// platform's (civ3/crt/), and leaves errno as the original's does.

#include "civ3/engine/state.h"
#include "civ3/engine/startup.h"
#include "civ3/engine/snippets.h"
#include "civ3/engine/text.h"
#include "civ3/source_literals.h"
#include "civ3/exe_names.h"
#include "civ3/game/install.h"

#include "civ3/crt/runtime.h"
#include "civ3/game/paths.h"
#include "civ3/game/prefs.h"
#include "civ3/game/scenario.h"
#include "civ3/game/interface.h"
#include "civ3/game/state.h"

namespace {
namespace source_literals {

CIV3_STRING(str_language, "Language");
CIV3_STRING(str_language_key, "LANGUAGE");
CIV3_STRING(str_saves, "Saves");
CIV3_STRING(str_saves_auto, "Saves\\Auto");
CIV3_STRING(str_scenarios_folder, "Scenarios");

} // namespace source_literals
} // namespace

namespace {

namespace crt = civ3::crt;
using namespace civ3;

} // namespace

bool civ3::install::min_install() { return false; }

bool civ3::install::startup_init(civ3::GameState& rules_state) {
	for (const char* const folder : {::source_literals::str_saves.ptr(), ::source_literals::str_saves_auto.ptr(), ::source_literals::str_scenarios_folder.ptr()})
		crt::_mkdir(folder);
	rules_state.no_game_running = 1;
	char* const version =
		rules_state.scenario.resolve(rules_state, ::civ3::source_literals::str_version_txt.ptr(), true);
	civ3::engine::text_open(version, ::source_literals::str_language_key.ptr());
	civ3::engine::text_read_line();
	const uint32_t language = civ3::engine::text_read_number();
	civ3::engine::text_close();
	engine::language_set(static_cast<uint32_t>(prefs::read_int(rules_state, ::source_literals::str_language.ptr(), language, 0)));
	if (static_cast<uint32_t>(civ3::engine::labels_load()) & 0xff) return true;
	civ3::game::the_interface().start_fonts();
	return false;
}

