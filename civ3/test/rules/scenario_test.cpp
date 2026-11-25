#include "civ3/test/rules/harness.h"

#include "civ3/crt/runtime.h"
#include "civ3/game/biq/scenario_file.h"
#include "civ3/game/biq/terrain.h"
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

void test_legacy_terrains(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/rome_multiplayer.SAV");
	const Scenario scenario = the_scenario(ctx);
	// Both files ship with Civ3 Complete and have twelve TERR records.
	// Request just the rules, as the default rules loader (0x0059b200)
	// does. The TERR reader (0x00596490) supplies the later fields.
	const ScratchString mask(ctx, sizeof(ScenarioLayout::sections_loaded));
	deref(ctx, mask.mut_ptr().as<uint32_t>()) = UINT32_MAX;
	struct RulesFile {
		const char* name;
		const char* path;
	};
	constexpr RulesFile files[] = {
		{"civ3", R"(C:\Civ3\civ3mod.bic)"},
		{"ptw", R"(C:\Civ3\civ3PTW\civ3X.bix)"},
	};
	using biq::Terrain;
	constexpr uint32_t indices[] = {
		Terrain::desert, Terrain::flood_plain, Terrain::jungle,
		Terrain::marsh, Terrain::volcano, Terrain::coast, Terrain::ocean,
	};
	for (const RulesFile& file : files) {
		const ScratchString path(ctx, file.path);
		h.require(direct<scenario::reload>(ctx, scenario, path.ptr(), mask.ptr().as<const uint32_t>()) == 0,
		          "The original rules file can be read");
		const BiqVersion version = scenario.version();
		h.require(scenario.terrain_count() == Terrain::count && scenario.old_format(),
		          "Twelve legacy records expand to fourteen");
		for (const uint32_t index : indices) {
			const Terrain terrain = scenario.terrains()[index];
			h.check(std::string(file.name) + "_" + std::to_string(index), Record()
			        .add("major", version.major().get()).add("minor", version.minor().get())
			        .add("resources", terrain.resource_count().get())
			        .add("has_resource_mask", direct<biq::terrain::has_resource_bits>(ctx, terrain))
			        .add("causes_disease", direct<biq::terrain::causes_disease>(ctx, terrain))
			        .add("disease_strength", direct<biq::terrain::disease_strength>(ctx, terrain))
			        .add("disease_cured", direct<biq::terrain::disease_cured>(ctx, terrain))
			        .add("impassable", terrain.impassable().get())
			        .add("wheeled_impassable", terrain.impassable_by_wheeled().get())
			        .add("landmark", terrain.landmark_enabled().get())
			        .add("landmark_matches_name", terrain.landmark_name().get() == terrain.name().get())
			        .add("landmark_food", terrain.landmark_food().get())
			        .add("landmark_movement", terrain.landmark_movement_cost().get())
			        .add("landmark_defence", terrain.landmark_defence_bonus().get()));
		}
	}
}

CIV3_RULE_TEST("scenario", "terrains_read", "0x00596490", test_legacy_terrains);

} // namespace
