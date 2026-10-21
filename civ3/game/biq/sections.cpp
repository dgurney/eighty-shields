// The scenario's readers of the other sections that the loader calls
// (docs/re/bic.md, "The other sections"): DIFF, ESPN, LEAD, RULE, TFRM,
// UNIT and WSIZ. Each reads its section's tag and count, resizes its array
// to the count (TFRM's to 13), reads each record, and sets up what files
// before some version lack, writing records by their index without
// checking how many there are, as the original does. The code is the same
// in both releases but for scheduling and the test of the version, which
// differs only for a NaN.
//
// A count that the loader does not expect only shows an error: the popup's
// parameters (the count expected and the scenario's path), then the error
// box of its key. Their calls and those of the resize functions and readers
// are at the originals' depths with the registers the originals hold there.
//
// The version is computed on the x87 as the originals do, `fild` of the
// minor version (as a qword: it is unsigned), `fmul` by 0.01f and `fiadd` of
// the major, and compared with each threshold by `fcomp`; some keep it as a
// float first (`fst`) and compare that after their first comparison. Their
// result is what `fnstsw ax` and the fix-ups leave in eax.

#include "civ3/game/scenario.h"
#include "civ3/override.h"

CIV3_HAND_WRITTEN(fread);
CIV3_HAND_WRITTEN(strncpy);
CIV3_HAND_WRITTEN(clamp_int);
CIV3_HAND_WRITTEN(scenario_resize_difficulties);
CIV3_HAND_WRITTEN(scenario_resize_espionage);
CIV3_HAND_WRITTEN(scenario_resize_worker_jobs);
CIV3_HAND_WRITTEN(scenario_resize_world_sizes);
CIV3_HAND_WRITTEN(biq_difficulty_read);
CIV3_HAND_WRITTEN(biq_espionage_read);
CIV3_HAND_WRITTEN(biq_leader_read);
CIV3_HAND_WRITTEN(biq_rules_reset);
CIV3_HAND_WRITTEN(biq_rules_read);
CIV3_HAND_WRITTEN(biq_unit_read);
CIV3_HAND_WRITTEN(biq_worker_job_read);
CIV3_HAND_WRITTEN(biq_world_size_read);
CIV3_RECOMPILED(scenario_resize_leaders);
CIV3_RECOMPILED(scenario_resize_units);
CIV3_RECOMPILED(text_param_int);
CIV3_RECOMPILED(text_param_string);
CIV3_RECOMPILED(error_message);
CIV3_RECOMPILED(text_buffer_check_ptr);

namespace {

using civ3::Holding;
using civ3::Scenario;
using rc::Cpu;
namespace biq = civ3::biq;

uint32_t rd32(const Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
void wr32(Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }

// The section's tag and count, `fread(&x, 4, 1, f)` each, the second below
// the first's arguments. Returns the count.
uint32_t read_header(Cpu& c, uint32_t depth, uint32_t f, uint32_t tag_at, uint32_t count_at) {
	civ3::call_at(c, depth, civ3_fread, {tag_at, 4, 1, f});
	civ3::call_at(c, depth + 0x10, civ3_fread, {count_at, 4, 1, f});
	return rd32(c, count_at);
}

// The error of a count other than `expected`, at `depth` and below.
void count_error(Cpu& c, uint32_t depth, const Scenario& s, uint32_t expected, uint32_t key) {
	civ3::call_at(c, depth, civ3_text_param_int, {0, expected});
	civ3::call_at(c, depth + 8, civ3_text_param_string, {0, s.load_path().addr, 0xFFFFFFFFu, 0xFFFFFFFFu});
	civ3::call_at(c, depth + 0x18, civ3_error_message, {key, 1});
}

// The version on the x87 stack: the original's `fild`, `fmul` and `fiadd`.
void load_version(Cpu& c, const Scenario& s) {
	rc::fpush(c, static_cast<double>(static_cast<uint32_t>(s.version().minor())));
	rc::farith(c, 0, static_cast<double>(0.01f), '*', false);
	rc::farith(c, 0, static_cast<double>(static_cast<int32_t>(s.version().major())), '+', false);
}

// `fcomp` of ST(0) with `threshold`, `fnstsw ax` into `eax`, and whether the
// original takes it as below: Steam's `test ah, 1; je` (C0), GOG's
// `test ah, 5; jp` (C0 but not C2).
bool below(Cpu& c, float threshold, uint32_t& eax) {
	rc::fcom(c, FST(0), static_cast<double>(threshold));
	rc::fpop(c);
	eax = (eax & 0xFFFF0000u) | rc::fsw(c);
	const uint32_t ah = eax >> 8 & 0xff;
	return civ3::release_is_gog ? (ah & 5) == 1 || (ah & 5) == 4 : (ah & 1) != 0;
}

// The same for a version kept as a float, which the original loads again.
bool below(Cpu& c, uint32_t kept, float threshold, uint32_t& eax) {
	rc::fpush(c, rc::ldf32(c.mem, kept));
	return below(c, threshold, eax);
}

// OutputDebugStringA of the message that a fix-up starts with.
uint32_t debug_message(Cpu& c, uint32_t depth, uint32_t message) {
	return civ3::import_at(c, depth, civ3::imports::OutputDebugStringA, {message});
}

// A DIFF fix-up's value, clamped as the editor's setters do [guess].
struct Clamped {
	uint32_t record, field;
	int32_t value;
};

// The DIFF records that the fix-ups of files before 2.06, 2.07 and 3.06
// set: the levels of a game of six (Chieftain to Emperor, then Deity) at
// their indices in Conquests' eight, which leaves Demigod's alone.
constexpr uint32_t old_levels[6] = {0, 1, 2, 3, 4, 6};

// The clamped fields of the 2.06 fix-up, in the original's order: its
// pushes accumulate over six calls before each pop.
constexpr Clamped clamped_2_06[] = {
	{0, 0x48, 0}, {1, 0x48, 0}, {2, 0x48, 0}, {3, 0x48, 4}, {4, 0x48, 3}, {6, 0x48, 2},
	{0, 0x4c, 0}, {0, 0x50, 0}, {0, 0x54, 0}, {0, 0x58, 0}, {1, 0x4c, 0}, {1, 0x50, 0},
	{1, 0x54, 0}, {1, 0x58, 0}, {2, 0x4c, 0}, {2, 0x50, 0}, {2, 0x54, 0}, {2, 0x58, 0},
	{3, 0x4c, 1}, {3, 0x50, 0}, {3, 0x54, 0}, {3, 0x58, 0}, {4, 0x4c, 2}, {4, 0x50, 1},
	{4, 0x54, 0}, {4, 0x58, 0}, {6, 0x4c, 3}, {6, 0x50, 2}, {6, 0x54, 1}, {6, 0x58, 1},
	{0, 0x5c, 0}, {0, 0x60, 0}, {1, 0x5c, 0}, {1, 0x60, 0}, {2, 0x5c, 0}, {2, 0x60, 0},
	{3, 0x5c, 4}, {3, 0x60, 1},
};

} // namespace

// DIFF: the records, then the fix-ups of files before 2.06, 2.07 and 3.06,
// which set the old levels' unit and support numbers, barbarian bonus and
// cost factor, their optimal cities and their AI's trade rate.
CIV3_THISCALL(scenario_read_difficulties, 1) {
	constexpr uint32_t depth = 0x20;
	const Scenario s(c, c.ecx);
	const uint32_t f = A(0);
	const Holding ebx(c, &Cpu::ebx, f), esi(c, &Cpu::esi, s.addr), ebp(c, &Cpu::ebp, c.ebp), edi(c, &Cpu::edi, c.edi);
	const uint32_t count = read_header(c, depth, f, c.esp - 0xc, c.esp - 0x10);
	civ3::method_at(c, depth, civ3_scenario_resize_difficulties, s.addr, {count});
	c.edi = 0;
	c.ebp = 0;
	for (int32_t i = 0; i < s.difficulty_count(); ++i) {
		c.edi = static_cast<uint32_t>(i);
		c.ebp = static_cast<uint32_t>(i) * civ3::elem_size<biq::Difficulty>;
		civ3::method_at(c, depth, civ3_biq_difficulty_read, s.difficulties()[static_cast<uint32_t>(i)].addr, {f});
		c.edi = static_cast<uint32_t>(i) + 1;
	}
	auto level = [&](uint32_t k) { return s.difficulties().get() + old_levels[k] * civ3::elem_size<biq::Difficulty>; };
	auto set = [&](uint32_t record, uint32_t field, uint32_t v) {
		wr32(c, s.difficulties().get() + record * civ3::elem_size<biq::Difficulty> + field, v);
	};
	uint32_t eax = 0;
	load_version(c, s);
	// fst: the version as a float, in the original's argument slot.
	const uint32_t kept = c.esp + 4;
	rc::wrf32(c.mem, kept, static_cast<float>(FST(0)));
	c.ebx = rd32(c, civ3::imports::OutputDebugStringA);
	c.ebp = 100;
	if (below(c, 2.06f, eax)) {
		debug_message(c, depth, civ3::globals::str_diff_2_06);
		uint32_t pushed = 0;
		for (const Clamped& k : clamped_2_06) {
			set(k.record, k.field,
			    civ3::call_at(c, depth + pushed, civ3_clamp_int, {static_cast<uint32_t>(k.value), 0, 100}));
			pushed = pushed == 0x3c ? 0 : pushed + 12;
		}
		constexpr int32_t support[2][2] = {{8, 2}, {16, 4}};
		set(4, 0x5c, support[0][0]);
		set(4, 0x60, support[0][1]);
		set(6, 0x5c, support[1][0]);
		set(6, 0x60, support[1][1]);
		constexpr int32_t barbarians[6] = {800, 400, 200, 100, 50, 0};
		constexpr int32_t cost[6] = {20, 12, 10, 9, 8, 6};
		for (uint32_t k = 0; k < 6; ++k) wr32(c, level(k) + 0x64, static_cast<uint32_t>(barbarians[k]));
		for (uint32_t k = 0; k < 6; ++k) wr32(c, level(k) + 0x68, static_cast<uint32_t>(cost[k]));
		eax = s.difficulties().get();
	}
	if (below(c, kept, 2.07f, eax)) {
		debug_message(c, depth, civ3::globals::str_diff_2_07);
		constexpr int32_t optimal[6] = {100, 94, 88, 81, 75, 69};
		for (uint32_t k = 0; k < 6; ++k) wr32(c, level(k) + 0x6c, static_cast<uint32_t>(optimal[k]));
		eax = s.difficulties().get();
	}
	if (below(c, kept, 3.06f, eax)) {
		debug_message(c, depth, civ3::globals::str_diff_3_06);
		for (uint32_t k = 0; k < 6; ++k) wr32(c, level(k) + 0x70, 110 + 10 * k);
		eax = s.difficulties().get();
	}
	return eax;
}

// ESPN: the records, then for a file before 2.10 the base costs of the nine
// missions. Returns eax as the original leaves it: 10 after the fix-up.
CIV3_THISCALL(scenario_read_espionage, 1) {
	constexpr uint32_t depth = 0x18;
	const Scenario s(c, c.ecx);
	const uint32_t f = A(0);
	const Holding ebp(c, &Cpu::ebp, f), esi(c, &Cpu::esi, s.addr), edi(c, &Cpu::edi, c.edi);
	const uint32_t count = read_header(c, depth, f, c.esp - 0xc, c.esp + 4);
	if (count != static_cast<uint32_t>(biq::Espionage::expected_count))
		count_error(c, depth, s, biq::Espionage::expected_count, civ3::globals::str_bic_error_espn);
	civ3::method_at(c, depth, civ3_scenario_resize_espionage, s.addr, {count});
	c.edi = 0;
	if (s.espionage_count() > 0) {
		const Holding ebx(c, &Cpu::ebx, 0);
		for (int32_t i = 0; i < s.espionage_count(); ++i) {
			c.edi = static_cast<uint32_t>(i);
			c.ebx = static_cast<uint32_t>(i) * civ3::elem_size<biq::Espionage>;
			civ3::method_at(c, depth + 4, civ3_biq_espionage_read, s.espionage()[static_cast<uint32_t>(i)].addr,
			                {f});
			c.edi = static_cast<uint32_t>(i) + 1;
		}
	}
	uint32_t eax = 0;
	load_version(c, s);
	if (below(c, 2.10f, eax)) {
		debug_message(c, depth, civ3::globals::str_espn_2_10);
		constexpr int32_t costs[9] = {20, 10, 10, 1, 60, 10, 100, 10, 80};
		for (uint32_t k = 0; k < 9; ++k)
			wr32(c, s.espionage().get() + k * civ3::elem_size<biq::Espionage> + 0xe8, static_cast<uint32_t>(costs[k]));
		eax = 10;
	}
	return eax;
}

// LEAD: the records, the first human one noted, and if there are records
// but none is human the first made human (through the array, as the
// original does for a negative count too). Returns eax as the original
// leaves it: the count, or the array where it makes the first human.
CIV3_THISCALL(scenario_read_leaders, 1) {
	constexpr uint32_t depth = 0x10;
	const Scenario s(c, c.ecx);
	const uint32_t f = A(0);
	const Holding ebx(c, &Cpu::ebx, c.ebx), ebp(c, &Cpu::ebp, f), esi(c, &Cpu::esi, s.addr);
	const uint32_t count = read_header(c, depth, f, c.esp - 4, c.esp + 4);
	civ3::method_at(c, depth, civ3_scenario_resize_leaders, s.addr, {count});
	c.ebx = 0;
	s.first_human_player() = -1;
	uint32_t eax = static_cast<uint32_t>(s.leader_count().get());
	if (s.leader_count() > 0) {
		const Holding edi(c, &Cpu::edi, 0);
		for (int32_t i = 0; i < s.leader_count(); ++i) {
			const biq::Leader r = s.leaders()[static_cast<uint32_t>(i)];
			c.ebx = static_cast<uint32_t>(i);
			c.edi = static_cast<uint32_t>(i) * civ3::elem_size<biq::Leader>;
			civ3::method_at(c, depth + 4, civ3_biq_leader_read, r.addr, {f});
			if (r.human() && s.first_human_player() == -1) s.first_human_player() = i;
			c.ebx = static_cast<uint32_t>(i) + 1;
		}
		eax = static_cast<uint32_t>(s.leader_count().get());
	}
	if (eax && s.first_human_player() == -1) {
		eax = s.leaders().get();
		s.leaders()[0].human() = 1;
		s.first_human_player() = 0;
	}
	return eax;
}

// RULE: the object reset and its record read, then the fix-ups of files
// before 2.09 (the culture and research numbers) and before 12.05 (the
// upgrade cost).
CIV3_THISCALL(scenario_read_rules, 1) {
	constexpr uint32_t depth = 0x1c;
	const Scenario s(c, c.ecx);
	const uint32_t f = A(0);
	const Holding edi(c, &Cpu::edi, f), esi(c, &Cpu::esi, s.addr), ebx(c, &Cpu::ebx, c.ebx);
	read_header(c, depth, f, c.esp - 0x10, c.esp - 0xc);
	const biq::Rules r = s.rules();
	c.ebx = r.addr;
	civ3::method_at(c, depth, civ3_biq_rules_reset, r.addr);
	civ3::method_at(c, depth, civ3_biq_rules_read, r.addr, {f});
	uint32_t eax = 0;
	load_version(c, s);
	const uint32_t kept = c.esp + 4;
	rc::wrf32(c.mem, kept, static_cast<float>(FST(0)));
	c.edi = rd32(c, civ3::imports::OutputDebugStringA);
	if (below(c, 2.09f, eax)) {
		eax = debug_message(c, depth, civ3::globals::str_rule_2_09);
		r.future_tech_cost() = 400;
		r.min_research_turns() = 4;
		r.max_research_turns() = 40;
		r.golden_age_turns() = 20;
		r.border_factor() = 10;
	}
	if (below(c, kept, 12.05f, eax)) {
		eax = debug_message(c, depth, civ3::globals::str_rule_12_05);
		r.upgrade_cost() = 4;
	}
	return eax;
}

namespace {

// The labels of the jobs that the TFRM fix-up adds, by their byte offsets in
// the labels' table, which differ by an entry between the releases: the
// name and the order of each.
constexpr uint32_t label_base = civ3::off(0xc38, 0xc34);

// One of the jobs: its label's name and order, its civilopedia entry, its
// turns (the airfield's clamped as the editor's setter does [guess]) and
// required tech.
void add_job(Cpu& c, const Scenario& s, uint32_t index, uint32_t entry, int32_t tech) {
	constexpr uint32_t depth = 0x20;
	auto job = [&] { return biq::WorkerJob(c, s.worker_jobs().get() + index * civ3::elem_size<biq::WorkerJob>); };
	auto label = [&](uint32_t k) {
		const uint32_t labels = rd32(c, civ3::globals::text_labels);
		return civ3::method_at(c, depth, civ3_text_buffer_check_ptr, civ3::globals::text_buffer,
		                       {rd32(c, labels + label_base + 4 * (2 * (index - biq::WorkerJob::airfield) + k))});
	};
	const uint32_t name = label(0);
	c.edi = job().addr;
	civ3::call_at(c, depth, civ3_strncpy, {job().name().addr, name, 0x1f});
	job().name().bytes()[0x1f] = 0;
	c.edi = job().addr;
	civ3::call_at(c, depth + 12, civ3_strncpy, {job().civilopedia_entry().addr, entry, 0x1f});
	c.ebp = 1;
	job().civilopedia_entry().bytes()[0x1f] = 0;
	if (index == biq::WorkerJob::airfield) {
		c.edi = job().addr;
		job().turns() = static_cast<int32_t>(civ3::call_at(c, depth + 24, civ3_clamp_int, {1, 1, 1000}));
	} else {
		job().turns() = 1;
	}
	job().required_tech() = tech;
	for (uint32_t k = 0; k < 2; ++k) job().required_resources()[k] = -1;
	const uint32_t order = label(1);
	c.edi = job().addr;
	civ3::call_at(c, depth, civ3_strncpy, {job().order().addr, order, 0x1f});
	job().order().bytes()[0x1f] = 0;
}

} // namespace

// TFRM: the array resized to 13 jobs, unless the file has more, which only
// shows an error, then the file's count of records (past the array if it
// has more), and for a file before 11.15 of ten jobs, the airfield, radar
// tower and outpost added at 9 to 11. Returns eax as the original leaves it:
// the last strncpy's after the fix-up.
CIV3_THISCALL(scenario_read_worker_jobs, 1) {
	constexpr uint32_t depth = 0x20;
	const Scenario s(c, c.ecx);
	const uint32_t f = A(0);
	const Holding edi(c, &Cpu::edi, f), esi(c, &Cpu::esi, s.addr), ebx(c, &Cpu::ebx, c.ebx), ebp(c, &Cpu::ebp, c.ebp);
	const uint32_t count = read_header(c, depth, f, c.esp - 0xc, c.esp - 0x10);
	c.ebx = 0;
	if (static_cast<int32_t>(count) > biq::WorkerJob::count)
		count_error(c, depth, s, biq::WorkerJob::count, civ3::globals::str_bic_error_tfrm);
	else
		civ3::method_at(c, depth, civ3_scenario_resize_worker_jobs, s.addr, {biq::WorkerJob::count});
	uint32_t eax = count;
	c.ebp = 0;
	c.edi = 0;
	for (int32_t i = 0; i < static_cast<int32_t>(count); ++i) {
		c.ebp = static_cast<uint32_t>(i);
		c.edi = static_cast<uint32_t>(i) * civ3::elem_size<biq::WorkerJob>;
		civ3::method_at(c, depth, civ3_biq_worker_job_read, s.worker_jobs()[static_cast<uint32_t>(i)].addr, {f});
		c.ebp = static_cast<uint32_t>(i) + 1;
		c.edi = static_cast<uint32_t>(i + 1) * civ3::elem_size<biq::WorkerJob>;
	}
	load_version(c, s);
	if (below(c, 11.15f, eax)) {
		eax = debug_message(c, depth, civ3::globals::str_tfrm_11_15);
		if (count == static_cast<uint32_t>(biq::WorkerJob::count_before_11_15)) {
			add_job(c, s, biq::WorkerJob::airfield, civ3::globals::str_tfrm_airfield, 58);
			add_job(c, s, biq::WorkerJob::radar_tower, civ3::globals::str_tfrm_radar_tower, 64);
			add_job(c, s, biq::WorkerJob::outpost, civ3::globals::str_tfrm_outpost, 1);
			eax = s.worker_jobs()[biq::WorkerJob::outpost].order().addr;
		}
	}
	return eax;
}

// UNIT: the records, then for a file before 11.07 each unit's name moved to
// its custom name. Returns eax as the original leaves it: the count after
// the fix-up.
CIV3_THISCALL(scenario_read_units, 1) {
	constexpr uint32_t depth = 0x1c;
	const Scenario s(c, c.ecx);
	const uint32_t f = A(0);
	const Holding ebx(c, &Cpu::ebx, f), esi(c, &Cpu::esi, s.addr), ebp(c, &Cpu::ebp, c.ebp), edi(c, &Cpu::edi, c.edi);
	const uint32_t count = read_header(c, depth, f, c.esp - 0xc, c.esp + 4);
	civ3::method_at(c, depth, civ3_scenario_resize_units, s.addr, {count});
	c.edi = 0;
	for (int32_t i = 0; i < s.unit_count(); ++i) {
		c.edi = static_cast<uint32_t>(i);
		c.ebp = static_cast<uint32_t>(i) * civ3::elem_size<biq::Unit>;
		civ3::method_at(c, depth, civ3_biq_unit_read, s.units()[static_cast<uint32_t>(i)].addr, {f});
		c.edi = static_cast<uint32_t>(i) + 1;
	}
	uint32_t eax = 0;
	load_version(c, s);
	if (below(c, 11.07f, eax)) {
		debug_message(c, depth, civ3::globals::str_unit_11_07);
		eax = static_cast<uint32_t>(s.unit_count().get());
		for (int32_t i = 0; i < s.unit_count(); ++i) {
			const biq::Unit u = s.units()[static_cast<uint32_t>(i)];
			c.ebx = static_cast<uint32_t>(i);
			c.ebp = static_cast<uint32_t>(i) * civ3::elem_size<biq::Unit>;
			c.edi = u.addr;
			civ3::call_at(c, depth, civ3_strncpy, {u.custom_name().addr, u.name().addr, 0x38});
			u.custom_name().bytes()[0x38] = 0;
			c.edi = s.units()[static_cast<uint32_t>(i)].addr;
			civ3::call_at(c, depth + 12, civ3_strncpy, {c.edi, civ3::globals::ansi_empty, 0x1f});
			s.units()[static_cast<uint32_t>(i)].name().bytes()[0x1f] = 0;
			eax = static_cast<uint32_t>(s.unit_count().get());
		}
	}
	return eax;
}

// WSIZ: the records, after an error for a count other than 5. Returns the
// count, which the original reads last.
CIV3_THISCALL(scenario_read_world_sizes, 1) {
	constexpr uint32_t depth = 0x10;
	const Scenario s(c, c.ecx);
	const uint32_t f = A(0);
	const Holding ebp(c, &Cpu::ebp, f), esi(c, &Cpu::esi, s.addr), edi(c, &Cpu::edi, c.edi);
	const uint32_t count = read_header(c, depth, f, c.esp - 4, c.esp + 4);
	if (count != static_cast<uint32_t>(biq::WorldSize::expected_count))
		count_error(c, depth, s, biq::WorldSize::expected_count, civ3::globals::str_bic_error_wsiz);
	civ3::method_at(c, depth, civ3_scenario_resize_world_sizes, s.addr, {rd32(c, c.esp + 4)});
	c.edi = 0;
	if (s.world_size_count() > 0) {
		const Holding ebx(c, &Cpu::ebx, 0);
		for (int32_t i = 0; i < s.world_size_count(); ++i) {
			c.edi = static_cast<uint32_t>(i);
			c.ebx = static_cast<uint32_t>(i) * civ3::elem_size<biq::WorldSize>;
			const uint32_t r = s.world_sizes()[static_cast<uint32_t>(i)].addr;
			civ3::method_at(c, depth + 4, civ3_biq_world_size_read, r, {f});
			c.edi = static_cast<uint32_t>(i) + 1;
		}
	}
	return static_cast<uint32_t>(s.world_size_count().get());
}
