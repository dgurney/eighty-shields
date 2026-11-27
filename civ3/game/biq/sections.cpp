#include "civ3/engine/native/snippets.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/files.h"
#include "civ3/game/biq/native/game_rules.h"
#include "civ3/ui/native/error_message.h"
// The scenario's readers of the other sections that the loader calls:
// DIFF, ESPN, LEAD, RULE, TFRM,
// UNIT and WSIZ. Each reads its section's tag and count, resizes its array
// to the count (TFRM's to 13), reads each record, and sets up what files
// before some version lack, writing records by their index without
// checking how many there are, as the original does.
//
// A count that the loader does not expect only shows an error: the popup's
// parameters (the count expected and the scenario's path), then the error
// box of its key. The tag and the count are read into the frame, or the
// count into the argument's slot, and the calls are below them.
//
// The version is computed on the x87 as the originals do (version.h) and
// compared with each threshold; some keep it as a float first (`fst`) and
// compare that after their first comparison. The readers are native
// (section_readers.h): what they leave in eax nothing reads.

#include "civ3/guest/override.h"
#include "civ3/game/biq/native/game_rules.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/leader.h"
#include "civ3/game/biq/map_objects.h"
#include "platform/process.h"
#include "version.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/biq/section_readers.h"
#include "civ3/game/clamp.h"
#include "civ3/game/labels.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/frame.h"

namespace {
namespace source_literals {

CIV3_STRING(str_bic_error_espn, "BIC_ERROR_ESPN");
CIV3_STRING(str_bic_error_tfrm, "BIC_ERROR_TFRM");
CIV3_STRING(str_bic_error_wsiz, "BIC_ERROR_WSIZ");
CIV3_STRING(str_diff_2_06, "[Scenario::loadDIFF()]: Setting up data added in v2.06\n");
CIV3_STRING(str_diff_2_07, "[Scenario::loadDIFF()]: Setting up data added in v2.07\n");
CIV3_STRING(str_diff_3_06, "[Scenario::loadDIFF()]: Setting up data added in v3.06\n");
CIV3_STRING(str_espn_2_10, "[Scenario::loadESPN()]: Setting up data added in v2.10\n");
CIV3_STRING(str_rule_12_05, "[Scenario::loadRULE()]: Setting up data added in v.12.05\n");
CIV3_STRING(str_rule_2_09, "[Scenario::loadRULE()]: Setting up data added in v2.09\n");
CIV3_STRING(str_tfrm_11_15, "[Scenario::loadTFRM()]: Setting up data added in v11.15\n");
CIV3_STRING(str_tfrm_airfield, "TFRM_Airfield");
CIV3_STRING(str_tfrm_outpost, "TFRM_Outpost");
CIV3_STRING(str_tfrm_radar_tower, "TFRM_Radar_Tower");
CIV3_STRING(str_unit_11_07, "[Scenario::loadUNIT()]: Setting up data added in v11.07\n");

} // namespace source_literals
} // namespace


namespace {

using civ3::gaddr;
using civ3::Scenario;
using rc::Cpu;
namespace biq = civ3::biq;


// The section's tag and count, `fread(&x, 4, 1, f)` each, from `depth`
// below the caller's entry. Returns the count.
uint32_t read_header(Cpu& c, uint32_t depth, civ3::gaddr<civ3::CrtFile> file,
                     civ3::Local<uint32_t> tag, civ3::Local<uint32_t> count) {
	civ3::direct_at<civ3::crt::fread>(c, depth, tag.ptr(), 4, 1, file);
	civ3::direct_at<civ3::crt::fread>(c, depth, count.ptr(), 4, 1, file);
	return count;
}

// The error of a count other than `expected`.
void count_error(Cpu& c, const Scenario& s, uint32_t expected, gaddr<const char> key) {
	civ3::direct<civ3::engine::text_param_int>(c, 0u, static_cast<int32_t>(expected));
	civ3::direct<civ3::engine::text_param_string>(c, 0u, s.load_path().ptr().as<const char>(), -1, -1);
	civ3::direct<civ3::ui::error_message>(c, civ3::gaddr<const char>(key), 1);
}

// OutputDebugStringA of the message that a fix-up starts with.
void debug_message(Cpu& c, gaddr<const char> message) { platform::process::debug_output(c, civ3::host_text(c, message)); }

// A DIFF fix-up's value, clamped as the editor's setters do [guess].
struct Clamped {
	uint32_t record;
	civ3::Field<int32_t> (biq::Difficulty::*field)() const;
	int32_t value;
};

// The DIFF records that the fix-ups of files before 2.06, 2.07 and 3.06
// set: the levels of a game of six (Chieftain to Emperor, then Deity) at
// their indices in Conquests' eight, which leaves Demigod's alone.
constexpr uint32_t old_levels[6] = {0, 1, 2, 3, 4, 6};

// The clamped fields of the 2.06 fix-up, in the original's order.
using biq::Difficulty;

constexpr Clamped clamped_2_06[] = {
	{0, &Difficulty::max_government_transition, 0},
	{1, &Difficulty::max_government_transition, 0},
	{2, &Difficulty::max_government_transition, 0},
	{3, &Difficulty::max_government_transition, 4},
	{4, &Difficulty::max_government_transition, 3},
	{6, &Difficulty::max_government_transition, 2},
	{0, &Difficulty::ai_defensive_start_units, 0},
	{0, &Difficulty::ai_offensive_start_units, 0},
	{0, &Difficulty::extra_start_unit_1, 0},
	{0, &Difficulty::extra_start_unit_2, 0},
	{1, &Difficulty::ai_defensive_start_units, 0},
	{1, &Difficulty::ai_offensive_start_units, 0},
	{1, &Difficulty::extra_start_unit_1, 0},
	{1, &Difficulty::extra_start_unit_2, 0},
	{2, &Difficulty::ai_defensive_start_units, 0},
	{2, &Difficulty::ai_offensive_start_units, 0},
	{2, &Difficulty::extra_start_unit_1, 0},
	{2, &Difficulty::extra_start_unit_2, 0},
	{3, &Difficulty::ai_defensive_start_units, 1},
	{3, &Difficulty::ai_offensive_start_units, 0},
	{3, &Difficulty::extra_start_unit_1, 0},
	{3, &Difficulty::extra_start_unit_2, 0},
	{4, &Difficulty::ai_defensive_start_units, 2},
	{4, &Difficulty::ai_offensive_start_units, 1},
	{4, &Difficulty::extra_start_unit_1, 0},
	{4, &Difficulty::extra_start_unit_2, 0},
	{6, &Difficulty::ai_defensive_start_units, 3},
	{6, &Difficulty::ai_offensive_start_units, 2},
	{6, &Difficulty::extra_start_unit_1, 1},
	{6, &Difficulty::extra_start_unit_2, 1},
	{0, &Difficulty::additional_free_support, 0},
	{0, &Difficulty::bonus_per_city, 0},
	{1, &Difficulty::additional_free_support, 0},
	{1, &Difficulty::bonus_per_city, 0},
	{2, &Difficulty::additional_free_support, 0},
	{2, &Difficulty::bonus_per_city, 0},
	{3, &Difficulty::additional_free_support, 4},
	{3, &Difficulty::bonus_per_city, 1},
};

} // namespace

// DIFF: the records, then the fix-ups of files before 2.06, 2.07 and 3.06,
// which set the old levels' unit and support numbers, barbarian bonus and
// cost factor, their optimal cities and their AI's trade rate.
void civ3::biq::read_difficulties(Cpu& c, Scenario s, gaddr<CrtFile> file) {
	civ3::storage_t<uint32_t> count_value{};
	constexpr uint32_t depth = 0x10;

	civ3::storage_t<uint32_t> count_storage{};
	const uint32_t count = read_header(c, depth, file, civ3::local_view<uint32_t>(count_storage), civ3::local_view<uint32_t>(count_value));
	civ3::direct_at<civ3::biq::resize_difficulties>(c, depth, s,
		static_cast<int32_t>(count));
	for (int32_t i = 0; i < s.difficulty_count(); ++i)
		direct_at<difficulty::read>(c, depth, s.difficulties()[static_cast<uint32_t>(i)], file);
	const auto level = [&](uint32_t k) -> Difficulty { return s.difficulties()[old_levels[k]]; };
	const Version version(s);
	if (version.unrounded_below(2.06f)) {
		debug_message(c, ::source_literals::str_diff_2_06.ptr());
		for (const Clamped& k : clamped_2_06)
			(s.difficulties()[k.record].*k.field)() = direct_at<clamp_int>(c, depth, k.value, 0, 100);
		constexpr int32_t support[2][2] = {{8, 2}, {16, 4}};
		s.difficulties()[4].additional_free_support() = support[0][0];
		s.difficulties()[4].bonus_per_city() = support[0][1];
		s.difficulties()[6].additional_free_support() = support[1][0];
		s.difficulties()[6].bonus_per_city() = support[1][1];
		constexpr int32_t barbarians[6] = {800, 400, 200, 100, 50, 0};
		constexpr int32_t cost[6] = {20, 12, 10, 9, 8, 6};
		for (uint32_t k = 0; k < 6; ++k) level(k).barbarian_attack_bonus() = barbarians[k];
		for (uint32_t k = 0; k < 6; ++k) level(k).cost_factor() = cost[k];
	}
	if (version.below(2.07f)) {
		debug_message(c, ::source_literals::str_diff_2_07.ptr());
		constexpr int32_t optimal[6] = {100, 94, 88, 81, 75, 69};
		for (uint32_t k = 0; k < 6; ++k) level(k).optimal_cities_percent() = optimal[k];
	}
	if (version.below(3.06f)) {
		debug_message(c, ::source_literals::str_diff_3_06.ptr());
		for (uint32_t k = 0; k < 6; ++k) level(k).ai_trade_rate() = 110 + 10 * static_cast<int32_t>(k);
	}
}

// ESPN: the records, then for a file before 2.10 the base costs of the nine
// missions.
void civ3::biq::read_espionage(Cpu& c, Scenario s, gaddr<CrtFile> file) {
	civ3::storage_t<uint32_t> count_value{};
	constexpr uint32_t depth = 0xc;

	civ3::storage_t<uint32_t> count_storage{};
	const uint32_t count = read_header(c, depth, file, civ3::local_view<uint32_t>(count_storage), civ3::local_view<uint32_t>(count_value));
	if (count != static_cast<uint32_t>(Espionage::expected_count))
		count_error(c, s, Espionage::expected_count, ::source_literals::str_bic_error_espn.ptr());
	civ3::direct_at<civ3::biq::resize_espionage>(c, depth, s, static_cast<int32_t>(count));
	for (int32_t i = 0; i < s.espionage_count(); ++i)
		direct_at<espionage::read>(c, depth, s.espionage()[static_cast<uint32_t>(i)], file);
	if (Version(s).unrounded_below(2.10f)) {
		debug_message(c, ::source_literals::str_espn_2_10.ptr());
		constexpr int32_t costs[9] = {20, 10, 10, 1, 60, 10, 100, 10, 80};
		for (uint32_t k = 0; k < 9; ++k)
			s.espionage()[k].base_cost() = costs[k];
	}
}

// LEAD: the records, the first human one noted, and if there are records
// but none is human the first made human (through the array, as the
// original does for a negative count too: a count other than 0).
void civ3::biq::read_leaders(Cpu& c, Scenario s, gaddr<CrtFile> file) {
	civ3::storage_t<uint32_t> count_value{};
	constexpr uint32_t depth = 4;
	const gaddr<CrtFile> f = file;

	civ3::storage_t<uint32_t> count_storage{};
	const uint32_t count = read_header(c, depth, file, civ3::local_view<uint32_t>(count_storage), civ3::local_view<uint32_t>(count_value));
	civ3::direct_at<civ3::biq::resize_leaders>(c, depth, s, static_cast<int32_t>(count));
	s.first_human_player() = -1;
	for (int32_t i = 0; i < s.leader_count(); ++i) {
		const Leader r = s.leaders()[static_cast<uint32_t>(i)];
		civ3::direct_at<civ3::biq::leader::read>(c, depth, r, f);
		if (r.human() && s.first_human_player() == -1) s.first_human_player() = i;
	}
	if (s.leader_count() != 0 && s.first_human_player() == -1) {
		s.leaders()[0].human() = 1;
		s.first_human_player() = 0;
	}
}

// RULE: the object reset and its record read, then the fix-ups of files
// before 2.09 (the culture and research numbers) and before 12.05 (the
// upgrade cost).
void civ3::biq::read_rules(Cpu& c, Scenario s, gaddr<CrtFile> file) {
	civ3::storage_t<uint32_t> result_storage{};
	civ3::storage_t<uint32_t> result_value{};
	constexpr uint32_t depth = 0x10;
	const gaddr<CrtFile> f = file;

	read_header(c, depth, file, civ3::local_view<uint32_t>(result_storage), civ3::local_view<uint32_t>(result_value));
	const Rules r = s.rules();
	civ3::direct_at<civ3::game::biq_rules_reset>(c, depth, r);
	civ3::direct_at<civ3::biq::rules::read>(c, depth, r, f);
	const Version version(s);
	if (version.unrounded_below(2.09f)) {
		debug_message(c, ::source_literals::str_rule_2_09.ptr());
		r.future_tech_cost() = 400;
		r.min_research_turns() = 4;
		r.max_research_turns() = 40;
		r.golden_age_turns() = 20;
		r.border_factor() = 10;
	}
	if (version.below(12.05f)) {
		debug_message(c, ::source_literals::str_rule_12_05.ptr());
		r.upgrade_cost() = 4;
	}
}

namespace {


// One of the jobs: its label's name and order, its civilopedia entry, its
// turns (the airfield's clamped as the editor's setter does [guess]) and
// required tech.
void add_job(Cpu& c, const Scenario& s, uint32_t index, gaddr<const char> entry, int32_t tech) {
	auto job = [&] { return s.worker_jobs()[index]; };
	auto label = [&](uint32_t k) {
		const uint32_t label = civ3::labels::worker_jobs / 4 + 2 * (index - biq::WorkerJob::airfield) + k;
		const civ3::gaddr<const char> text(civ3::text_labels(c)[label].get());
		return civ3::direct<civ3::engine::text_buffer_check_ptr>(
			c, civ3::the_text_buffer(c), text);
	};
	const civ3::gaddr<char> name = label(0);
	job().name() = civ3::Bytes(c, name).str();
	job().civilopedia_entry() = civ3::Bytes(c, entry).str();
	if (index == biq::WorkerJob::airfield) {
		job().turns() = civ3::direct<civ3::clamp_int>(c, 1, 1, 1000);
	} else {
		job().turns() = 1;
	}
	job().required_tech() = tech;
	for (uint32_t k = 0; k < 2; ++k) job().required_resources()[k] = -1;
	const civ3::gaddr<char> order = label(1);
	job().order() = civ3::Bytes(c, order).str();
}

} // namespace

// TFRM: the array resized to 13 jobs, unless the file has more, which only
// shows an error, then the file's count of records (past the array if it
// has more), and for a file before 11.15 of ten jobs, the airfield, radar
// tower and outpost added at 9 to 11.
void civ3::biq::read_worker_jobs(Cpu& c, Scenario s, gaddr<CrtFile> file) {
	civ3::storage_t<uint32_t> count_value{};
	constexpr uint32_t depth = 0x10;

	civ3::storage_t<uint32_t> count_storage{};
	const uint32_t count = read_header(c, depth, file, civ3::local_view<uint32_t>(count_storage), civ3::local_view<uint32_t>(count_value));
	if (static_cast<int32_t>(count) > WorkerJob::count)
		count_error(c, s, WorkerJob::count, ::source_literals::str_bic_error_tfrm.ptr());
	else
		civ3::direct_at<civ3::biq::resize_worker_jobs>(c, depth, s,
			static_cast<int32_t>(WorkerJob::count));
	for (int32_t i = 0; i < static_cast<int32_t>(count); ++i)
		direct_at<worker_job::read>(c, depth, s.worker_jobs()[static_cast<uint32_t>(i)], file);
	if (Version(s).unrounded_below(11.15f)) {
		debug_message(c, ::source_literals::str_tfrm_11_15.ptr());
		if (count == static_cast<uint32_t>(WorkerJob::count_before_11_15)) {
			add_job(c, s, WorkerJob::airfield, ::source_literals::str_tfrm_airfield.ptr(), 58);
			add_job(c, s, WorkerJob::radar_tower, ::source_literals::str_tfrm_radar_tower.ptr(), 64);
			add_job(c, s, WorkerJob::outpost, ::source_literals::str_tfrm_outpost.ptr(), 1);
		}
	}
}

// UNIT: the records, then for a file before 11.07 each unit's name moved to
// its custom name.
void civ3::biq::read_units(Cpu& c, Scenario s, gaddr<CrtFile> file) {
	civ3::storage_t<uint32_t> count_value{};
	constexpr uint32_t depth = 0xc;

	civ3::storage_t<uint32_t> count_storage{};
	const uint32_t count = read_header(c, depth, file, civ3::local_view<uint32_t>(count_storage), civ3::local_view<uint32_t>(count_value));
	civ3::direct_at<civ3::biq::resize_units>(c, depth, s, static_cast<int32_t>(count));
	for (int32_t i = 0; i < s.unit_count(); ++i)
		direct_at<unit::read>(c, depth, s.units()[static_cast<uint32_t>(i)], file);
	if (Version(s).unrounded_below(11.07f)) {
		debug_message(c, ::source_literals::str_unit_11_07.ptr());
		for (int32_t i = 0; i < s.unit_count(); ++i) {
			const Unit u = s.units()[static_cast<uint32_t>(i)];
			u.custom_name() = civ3::bytes_of(u.name()).str();
			s.units()[static_cast<uint32_t>(i)].name() = "";
		}
	}
}

// WSIZ: the records, after an error for a count other than 5.
void civ3::biq::read_world_sizes(Cpu& c, Scenario s, gaddr<CrtFile> file) {
	civ3::storage_t<uint32_t> count_slot_storage{};
	constexpr uint32_t depth = 4;

	const Local<uint32_t> count_slot = civ3::local_view<uint32_t>(count_slot_storage);
	civ3::storage_t<uint32_t> count_storage{};
	const uint32_t count = read_header(c, depth, file, civ3::local_view<uint32_t>(count_storage), count_slot);
	if (count != static_cast<uint32_t>(WorldSize::expected_count))
		count_error(c, s, WorldSize::expected_count, ::source_literals::str_bic_error_wsiz.ptr());
	civ3::direct_at<civ3::biq::resize_world_sizes>(c, depth, s,
		static_cast<int32_t>(count_slot.get()));
	for (int32_t i = 0; i < s.world_size_count(); ++i)
		direct_at<world_size::read>(c, depth, s.world_sizes()[static_cast<uint32_t>(i)], file);
}

CIV3_ADAPTER(scenario_read_difficulties, civ3::biq::read_difficulties);
CIV3_ADAPTER(scenario_read_espionage, civ3::biq::read_espionage);
CIV3_ADAPTER(scenario_read_leaders, civ3::biq::read_leaders);
CIV3_ADAPTER(scenario_read_rules, civ3::biq::read_rules);
CIV3_ADAPTER(scenario_read_worker_jobs, civ3::biq::read_worker_jobs);
CIV3_ADAPTER(scenario_read_units, civ3::biq::read_units);
CIV3_ADAPTER(scenario_read_world_sizes, civ3::biq::read_world_sizes);
