#include "civ3/test/rules/harness.h"

#include "civ3/crt/runtime.h"
#include "civ3/game/biq/scenario_file.h"
#include "civ3/game/scenario.h"
#include "civ3/game/scenario_load.h"

#include <string>

namespace {

using namespace civ3;
using namespace civ3::rule_test;

template <size_t N>
uint32_t nonzero_bytes(const Text<N>& text) {
	uint32_t result = 0;
	for (uint32_t i = 0; i < N; ++i) {
		if (text.bytes()[i].get()) ++result;
	}
	return result;
}

void test_write_reset_version(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/rome_multiplayer.SAV");
	const Scenario scenario = the_scenario(ctx);
	const BiqVersion previous = scenario.version();
	// The VER# reader (0x005e8180) accepts the full fixed-width fields.
	// Reset a ruleset that used the last character of each C string before
	// writing a new VER#. The original writer (0x005e8080) copies both
	// complete fields, including the bytes cleared by setup (0x005940f0).
	previous.title() = std::string(previous.title().count - 1, 'T');
	previous.description() = std::string(previous.description().count - 1, 'D');
	direct<scenario::set_up>(ctx, scenario);

	const ScratchString path(ctx, R"(C:\Civ3\Conquests\rule-version.biq)");
	const ScratchString mode(ctx, "w+b");
	const gaddr<CrtFile> file = direct<crt::fopen>(ctx, path.ptr(), mode.ptr());
	h.require(file.addr != 0, "The test overlay accepts a scenario version file");
	const int32_t written = direct<biq::write_version>(ctx, scenario.version(), file);
	const int32_t rewound = direct<crt::fseek>(ctx, file, 0, 0);
	const ScratchView<BiqVersion> saved(ctx);
	direct<biq::read_version>(ctx, saved.view(), file);
	const int32_t closed = direct<crt::fclose>(ctx, file);
	h.require(written == 0 && rewound == 0 && closed == 0, "The version record was written and read");
	h.check("writes-cleared-title-and-description", Record()
		.add("major", saved->major().get()).add("minor", saved->minor().get())
		.add("title_nonzero", nonzero_bytes(saved->title()))
		.add("description_nonzero", nonzero_bytes(saved->description())));
}

CIV3_RULE_TEST("scenario", "scenario_set_up", "0x005940f0", test_write_reset_version);

} // namespace
