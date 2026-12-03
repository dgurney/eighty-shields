// Runs the hand-written rules against the original game's committed results.
#include "platform/log.h"
#include "civ3/engine/state.h"
#include "platform/host/process.h"
#include "civ3/test/rules/harness.h"

#include "civ3/crt/runtime.h"
#include "civ3/engine/debug_trace.h"
#include "civ3/engine/startup.h"
#include "civ3/engine/window.h"
#include "civ3/engine/unit_art.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/game/game.h"
#include "civ3/game/save.h"
#include "civ3/game/scenario.h"
#include "civ3/game/start_up.h"
#include "civ3/game/unit_state.h"
#include "civ3/game/win_main.h"
#include "civ3/exe_names.h"
#include "civ3/net/screens.h"
#include "civ3/game/map.h"
#include "civ3/game/score.h"
#include "civ3/ui/front_end.h"
#include "civ3/ui/map_view.h"
#include "jgl/crt.h"
#include "platform/host/autotest.h"
#include "platform/host/config.h"
#include "platform/vfs.h"
#include "game_start.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <random>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;

namespace {

std::vector<civ3::rule_test::TestEntry>& registry() {
	static std::vector<civ3::rule_test::TestEntry> list;
	return list;
}

void set_env_var(const char* name, const char* value) {
#ifdef _WIN32
	_putenv_s(name, value);
#else
	setenv(name, value, 1);
#endif
}

struct TempOverlay {
	fs::path dir;
	TempOverlay() {
		const fs::path temp = fs::temp_directory_path();
		std::random_device random;
		do {
			dir = temp / ("civ3-rule-tests-" + std::to_string(random()));
		} while (!fs::create_directory(dir));
		fs::create_directories(dir / "Conquests" / "Saves" / "RuleTest");
		// Disable sound, force feedback, and AI patrol to keep startup minimal
		// and deterministic.
		std::ofstream ini(dir / "Conquests" / "conquests.ini", std::ios::binary);
		ini << "[Conquests]\r\nNoSound=1\r\nNoForceFeedback=1\r\nNoAIPatrol=1\r\n";
		std::ofstream cfg(dir / "civ3remaster.ini", std::ios::binary);
		cfg << "";
	}
	void cleanup() {
		if (dir.empty()) return;
		std::error_code ec;
		fs::remove_all(dir, ec);
		dir.clear();
	}
	~TempOverlay() { cleanup(); }
	TempOverlay(const TempOverlay&) = delete;
	TempOverlay& operator=(const TempOverlay&) = delete;
};

struct CaseKey {
	std::string group;
	std::string fn_name;
	std::string orig_addr;
	std::string case_name;

	auto operator<=>(const CaseKey&) const = default;
};

struct ExpectedFile {
	std::map<CaseKey, std::string> entries;
};

ExpectedFile load_expected(const fs::path& file) {
	ExpectedFile out;
	std::ifstream in(file);
	if (!in) throw std::runtime_error("cannot open expected file: " + file.string());
	std::string line;
	int lineno = 0;
	while (std::getline(in, line)) {
		++lineno;
		if (!line.empty() && line.back() == '\r') line.pop_back();
		if (line.empty() || line[0] == '#') continue;
		const size_t bar = line.find(" | ");
		if (bar == std::string::npos)
			throw std::runtime_error(file.string() + ":" + std::to_string(lineno) + ": missing ' | ' separator");
		std::istringstream head(line.substr(0, bar));
		CaseKey key;
		if (!(head >> key.group >> key.fn_name >> key.orig_addr >> key.case_name))
			throw std::runtime_error(file.string() + ":" + std::to_string(lineno) + ": malformed header");
		const std::string val = line.substr(bar + 3);
		if (!out.entries.emplace(std::move(key), val).second)
			throw std::runtime_error(file.string() + ":" + std::to_string(lineno) + ": duplicate case entry");
	}
	return out;
}

// Runs WinMain's pre-loop initialization through Scenario::start_up and
// game_prepare_{start,screens}, stopping before world::game_loop.
void init_engine_and_scenario() {
	civ3::the_game().random.state = 1;
	civ3::crt::srand(1u);
	civ3::unknown_0074cf90() |= 4;
	civ3::flavors::read_prefs(civ3::game_state);
	civ3::engine::debug_trace();

	civ3::ScratchString jgl_dll("jgl.dll");
	civ3::ScratchString title("Sid Meier's Civilization III: Complete");
	constexpr uint32_t start_flags = 0x9a87u, icon = 0x8bu;
	const uint32_t failed =
	    civ3::engine::engine_start(jgl_dll.ptr(), title.ptr(), start_flags, icon);
	if (failed) throw std::runtime_error("engine_start failed");

	const uint32_t mode_failed = civ3::engine::window_graphics()->set_mode(1024, 768, 16);
	if (mode_failed) throw std::runtime_error("window_graphics::set_mode failed");

	civ3::text_palette() = &civ3::the_static_palette();
	civ3::color_key() = 0x80007c1fu;
	civ3::engine::window_graphics()->start();

	civ3::ScratchObject<civ3::UiRect> rect;
	rect->left = 0;
	rect->top = 0;
	rect->right = 1024;
	rect->bottom = 768;
	civ3::unit_art::set_up(&civ3::the_unit_art(), rect.get());
	civ3::game::save_version_reset(civ3::game_state);

	civ3::Scenario* s = &civ3::the_scenario();
	s->screen_width = 1024;
	s->screen_height = 768;
	if (s->start_up(civ3::game_state)) throw std::runtime_error("scenario_start_up failed");
	civ3::game::game_prepare_start(civ3::game_state);
	civ3::engine::game_prepare_screens();
}

class RuleHarness final : public civ3::rule_test::Harness {
public:
	RuleHarness(fs::path repo, fs::path overlay)
	    : repo_(std::move(repo)), overlay_(std::move(overlay)) {}

	void begin_test(const civ3::rule_test::TestEntry& entry, const ExpectedFile* expected) {
		current_ = &entry;
		expected_ = expected;
	}

	void load_save(std::string_view repo_relative_path) override {
		const fs::path src = repo_ / fs::path(repo_relative_path);
		if (!fs::exists(src)) throw std::runtime_error("save not found: " + src.string());
		const fs::path dst = overlay_ / "Conquests" / "Saves" / "RuleTest" / "test.SAV";
		fs::copy_file(src, dst, fs::copy_options::overwrite_existing);
		civ3::ScratchString path("Saves\\RuleTest\\test.SAV");
		const int32_t r = civ3::save::load_game(civ3::game_state, path.ptr());
		if (r != civ3::save::loaded) {
			throw std::runtime_error("load_game failed for " + std::string(repo_relative_path) +
			                         " (code " + std::to_string(r) + ")");
		}
		civ3::loading_game() = 0;
		// Allocate MapView tile records and surfaces just as load_game_dialog
		// does after loading, so rules that refresh territory borders (city
		// capture, culture expansion, founding, razing) have valid map views.
		civ3::map_view().lay_out(160, 120, uint8_t{0});
	}

	void new_game(uint32_t seed) override {
		if (seed == 0) throw std::runtime_error("new_game: seed 0 would take the clock's time");
		civ3::Scenario* s = &civ3::the_scenario();
		if (s->load_default(civ3::game_state, false) != 0) throw std::runtime_error("load_default failed");
		civ3::NewGame* settings = &civ3::the_new_game();
		settings->seed = static_cast<int32_t>(seed);
		settings->world_size = 5;
		settings->aridity = settings->landmass = settings->ocean_coverage = settings->temperature = settings->age =
		    civ3::WorldCharacteristics::random_choice;
		for (int32_t& faction : settings->factions) faction = -1;
		settings->factions[0] = s->civilization_count;
		// The random world size and civilizations are drawn on rand.
		civ3::crt::srand(seed);
		if (civ3::ui::main_menu_new_game(2)) throw std::runtime_error("new_game: setup cancelled");
		civ3::loading_game() = 0;
		civ3::map_view().lay_out(160, 120, uint8_t{0});
		// What the game loop does before the first turn's people's turns.
		civ3::the_history().record_turn(civ3::game_state);
		civ3::the_map().reveal(civ3::game_state, s->game_setup.map_visible != 0);
	}

	void set_game_rng(uint32_t seed) override { civ3::the_game().random.state = seed; }
	uint32_t game_rng() override { return civ3::the_game().random.state; }

	// Every modal loop starts with game_prepare_screens (0x00626a20, from
	// window_run_modal at 0x00605400), whose pump_discard_keys drops input
	// already pending: the steps wait until the loop waits for input.
	void queue_input(std::string_view steps) override {
		platform::host::autotest::load_script("wait idle; " + std::string(steps), "rule case input");
	}

	void set_crt_rng(uint32_t seed) override { civ3::crt::srand(seed); }
	uint32_t crt_rng() override {
		return civ3::crt::rand_state();

	}

	void require(bool condition, std::string_view detail) override {
		if (!condition) {
			throw std::runtime_error(std::string(current_->group) + "/" + current_->fn_name +
			                         ": precondition failed: " + std::string(detail));
		}
	}

	void check(std::string_view case_name, const civ3::rule_test::Record& rec) override {
		check(current_->fn_name, current_->orig_addr, case_name, rec);
	}

	void check(std::string_view fn_name, std::string_view orig_addr, std::string_view case_name,
	           const civ3::rule_test::Record& rec) override {
		CaseKey key{current_->group, std::string(fn_name), std::string(orig_addr), std::string(case_name)};
		if (!seen_.insert(key).second) {
			++failures_;
			std::fprintf(stderr, "FAIL duplicate case: %s %s %s %s\n", key.group.c_str(), key.fn_name.c_str(),
			             key.orig_addr.c_str(), key.case_name.c_str());
			return;
		}
		++checked_;
		const auto it = expected_->entries.find(key);
		if (it == expected_->entries.end()) {
			++failures_;
			std::fprintf(stderr, "FAIL missing expected entry: %s %s %s %s\n  actual:   %s\n",
			             key.group.c_str(), key.fn_name.c_str(), key.orig_addr.c_str(), key.case_name.c_str(),
			             rec.text().c_str());
			return;
		}
		if (it->second != rec.text()) {
			++failures_;
			std::fprintf(stderr, "FAIL mismatch: %s %s %s %s\n  expected: %s\n  actual:   %s\n",
			             key.group.c_str(), key.fn_name.c_str(), key.orig_addr.c_str(), key.case_name.c_str(),
			             it->second.c_str(), rec.text().c_str());
		}
	}

	const std::set<CaseKey>& seen() const { return seen_; }
	int checked() const { return checked_; }
	int failures() const { return failures_; }
	void add_failure() { ++failures_; }

private:
		fs::path repo_;
	fs::path overlay_;
	const civ3::rule_test::TestEntry* current_ = nullptr;
	const ExpectedFile* expected_ = nullptr;
	std::set<CaseKey> seen_;
	int checked_ = 0;
	int failures_ = 0;
};

struct Options {
	fs::path repo = fs::current_path();
	fs::path game_dir;
	std::string group;
	std::string filter;
	// Run only the shard_index-th (from 0) of shard_count equal runs of
	// consecutive tests selected, so that a group's tests can run in several
	// processes side by side. Some tests depend on what the tests before them
	// left (implode on a save another test loaded), so each keeps an unbroken
	// run of those before it.
	unsigned shard_index = 0;
	unsigned shard_count = 1;
	// Where a passing run writes the cases it checked, one per line.
	fs::path seen;
	// The files of a group's shards' --seen, which together must check each
	// of the group's committed cases once.
	std::vector<fs::path> covered;
	bool list = false;
	bool jgl_exit = false;
};

void usage() {
	std::fprintf(stderr,
	             "usage: rule_tests [--repo DIR] [--game-dir DIR] [--group NAME] [--filter SUBSTR] [--shard I/N]"
	             " [--seen FILE] [--list] [--jgl-exit]\n"
	             "       rule_tests [--repo DIR] --group NAME --covered FILE...\n");
}

Options parse_args(int argc, char** argv) {
	Options o;
	const auto take_value = [&](int& idx, std::string_view flag, std::string_view& out) -> bool {
		const std::string_view arg = argv[idx];
		if (arg == flag) {
			if (idx + 1 >= argc) return false;
			out = argv[++idx];
			return true;
		}
		if (arg.starts_with(flag) && arg.size() > flag.size() && arg[flag.size()] == '=') {
			out = arg.substr(flag.size() + 1);
			return true;
		}
		return false;
	};
	for (int i = 1; i < argc; ++i) {
		const std::string_view arg = argv[i];
		std::string_view val;
		if (take_value(i, "--repo", val)) {
			o.repo = fs::path(val);
		} else if (take_value(i, "--game-dir", val)) {
			o.game_dir = fs::path(val);
		} else if (take_value(i, "--group", val)) {
			o.group = std::string(val);
		} else if (take_value(i, "--filter", val)) {
			o.filter = std::string(val);
		} else if (take_value(i, "--shard", val)) {
			const size_t slash = val.find('/');
			const std::string index(val.substr(0, slash));
			const std::string count(slash == std::string_view::npos ? "" : val.substr(slash + 1));
			char* index_end = nullptr;
			char* count_end = nullptr;
			const unsigned long i_value = std::strtoul(index.c_str(), &index_end, 10);
			const unsigned long n_value = std::strtoul(count.c_str(), &count_end, 10);
			if (index.empty() || count.empty() || *index_end || *count_end || n_value == 0 || i_value >= n_value) {
				usage();
				std::exit(2);
			}
			o.shard_index = static_cast<unsigned>(i_value);
			o.shard_count = static_cast<unsigned>(n_value);
		} else if (take_value(i, "--seen", val)) {
			o.seen = fs::path(val);
		} else if (take_value(i, "--covered", val)) {
			o.covered.emplace_back(val);
		} else if (arg == "--list") {
			o.list = true;
		} else if (arg == "--jgl-exit") {
			o.jgl_exit = true;
		} else {
			usage();
			std::exit(2);
		}
	}
	if (o.game_dir.empty()) {
		if (const char* env = std::getenv("CIV3_DIR"); env && *env) o.game_dir = env;
		else o.game_dir = o.repo / "game_gog";
	}
	return o;
}

// Checks that the --seen files of a group's shards check each committed case
// of the group once.
int check_covered(const Options& opt) {
	ExpectedFile expected;
	try {
		expected = load_expected(opt.repo / "civ3" / "test" / "rules" / "expected" / (opt.group + ".txt"));
	} catch (const std::exception& e) {
		std::fprintf(stderr, "error: %s\n", e.what());
		return 1;
	}
	int failures = 0;
	std::set<CaseKey> seen;
	for (const fs::path& file : opt.covered) {
		std::ifstream in(file);
		if (!in) {
			std::fprintf(stderr, "error: %s is missing: its shard has not passed\n", file.string().c_str());
			return 1;
		}
		std::string line;
		while (std::getline(in, line)) {
			std::istringstream fields(line);
			CaseKey key;
			if (!(fields >> key.group >> key.fn_name >> key.orig_addr >> key.case_name) || key.group != opt.group) {
				std::fprintf(stderr, "error: %s: not a case of %s: %s\n", file.string().c_str(), opt.group.c_str(),
				             line.c_str());
				return 1;
			}
			if (!seen.insert(key).second) {
				++failures;
				std::fprintf(stderr, "FAIL duplicate case across shards: %s %s %s %s\n", key.group.c_str(),
				             key.fn_name.c_str(), key.orig_addr.c_str(), key.case_name.c_str());
			}
		}
	}
	for (const auto& [k, _] : expected.entries) {
		if (!seen.contains(k)) {
			++failures;
			std::fprintf(stderr, "FAIL unexecuted expected entry: %s %s %s %s\n", k.group.c_str(),
			             k.fn_name.c_str(), k.orig_addr.c_str(), k.case_name.c_str());
		}
	}
	if (failures > 0) {
		std::fprintf(stderr, "rule_tests: %d case problems across %zu shard(s) of %s\n", failures,
		             opt.covered.size(), opt.group.c_str());
		return 1;
	}
	std::printf("rule_tests: %zu shard(s) of %s checked all %zu cases\n", opt.covered.size(), opt.group.c_str(),
	            expected.entries.size());
	return 0;
}

} // namespace

void civ3::rule_test::register_test(TestEntry entry) { registry().push_back(entry); }

int main(int argc, char** argv) {
	const Options opt = parse_args(argc, argv);
	if (opt.jgl_exit && (opt.list || !opt.group.empty() || !opt.filter.empty() || opt.shard_count != 1)) {
		usage();
		return 2;
	}
	if (!opt.covered.empty()) {
		if (opt.group.empty() || opt.list || opt.jgl_exit || !opt.filter.empty() || opt.shard_count != 1 ||
		    !opt.seen.empty()) {
			usage();
			return 2;
		}
		return check_covered(opt);
	}
	if (!opt.seen.empty()) {
		std::error_code ec;
		fs::remove(opt.seen, ec);
	}

	std::vector<civ3::rule_test::TestEntry> tests = registry();
	std::stable_sort(tests.begin(), tests.end(), [](const auto& a, const auto& b) {
		const int g = std::strcmp(a.group, b.group);
		if (g != 0) return g < 0;
		const int f = std::strcmp(a.fn_name, b.fn_name);
		if (f != 0) return f < 0;
		return std::strcmp(a.orig_addr, b.orig_addr) < 0;
	});

	std::vector<const civ3::rule_test::TestEntry*> selected;
	std::set<std::string> selected_groups;
	for (const auto& t : tests) {
		if (!opt.group.empty() && opt.group != t.group) continue;
		if (!opt.filter.empty()) {
			const std::string full = std::string(t.group) + "/" + t.fn_name + "/" + t.orig_addr;
			if (full.find(opt.filter) == std::string::npos) continue;
		}
		selected.push_back(&t);
	}
	const size_t matched = selected.size();
	selected.erase(selected.begin() + static_cast<ptrdiff_t>(matched * (opt.shard_index + 1) / opt.shard_count),
	               selected.end());
	selected.erase(selected.begin(),
	               selected.begin() + static_cast<ptrdiff_t>(matched * opt.shard_index / opt.shard_count));
	for (const auto* t : selected) selected_groups.insert(t->group);
	if (opt.list) {
		for (const auto* t : selected) std::printf("%s %s %s\n", t->group, t->fn_name, t->orig_addr);
		return 0;
	}
	if (selected.empty()) {
		std::fprintf(stderr, "error: no rule tests matched\n");
		return 2;
	}

	const fs::path expected_dir = opt.repo / "civ3" / "test" / "rules" / "expected";
	std::map<std::string, ExpectedFile> expected_by_group;
	if (!opt.jgl_exit) {
		try {
			if (opt.group.empty() && opt.filter.empty() && fs::exists(expected_dir)) {
				for (const auto& ent : fs::directory_iterator(expected_dir)) {
					if (!ent.is_regular_file() || ent.path().extension() != ".txt") continue;
					const std::string stem = ent.path().stem().string();
					if (!selected_groups.contains(stem)) {
						throw std::runtime_error("expected file " + ent.path().filename().string() +
						                         " has no registered tests (dropped group?)");
					}
				}
			}
			for (const std::string& g : selected_groups) {
				expected_by_group.emplace(g, load_expected(expected_dir / (g + ".txt")));
			}
		} catch (const std::exception& e) {
			std::fprintf(stderr, "error: %s\n", e.what());
			return 1;
		}
	}

	set_env_var("SDL_VIDEO_DRIVER", "offscreen");
	set_env_var("SDL_AUDIO_DRIVER", "dummy");
	set_env_var("CIV3R_HEADLESS", "1");
	set_env_var("CIV3R_DETERMINISTIC", "1");
	set_env_var("DBUS_SESSION_BUS_ADDRESS", "disabled:");
	set_env_var("DBUS_SYSTEM_BUS_ADDRESS", "disabled:");
	if (!std::getenv("CIV3R_LOG")) set_env_var("CIV3R_LOG", "warn");
	platform::set_log_level(platform::LogLevel::warn);

	const fs::path conquests = fs::weakly_canonical(opt.game_dir / "Conquests");
	const fs::path rules = conquests / "conquests.biq";
	if (!fs::is_regular_file(rules)) {
		std::fprintf(stderr, "error: %s not found (pass --game-dir or set CIV3_DIR)\n", rules.string().c_str());
		return 1;
	}

	TempOverlay overlay;
	if (opt.jgl_exit) {
		// ExitProcess ends the child before local destructors run.
		static TempOverlay* exit_overlay = &overlay;
		platform::host::at_process_exit([] { exit_overlay->cleanup(); });
	}

	platform::host::load_config((overlay.dir / "civ3remaster.ini").string());
	platform::host::autotest::init();
	if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
		std::fprintf(stderr, "error: SDL_Init failed: %s\n", SDL_GetError());
		return 1;
	}

	platform::vfs::init(conquests.parent_path(), platform::vfs::kGameFolder);
	platform::vfs::set_overlay(overlay.dir);

	initialize_game_process();
const auto finish = [&](uint32_t code) -> int {
		overlay.cleanup();
		std::fflush(nullptr);
		platform::host::process_exit(code);
	};

	try {
		initialize_game_objects();

		init_engine_and_scenario();
	} catch (const std::exception& e) {
		std::fprintf(stderr, "error: startup failed: %s\n", e.what());
		return finish(1);
	}
	if (opt.jgl_exit) {
		// A failed surface allocation passes 4 at 0x10001922 to
		// jgl.dll's exit (0x1004df00). CTest checks the child's status.
		jgl::crt::exit(4u);
		return finish(1);
	}

	RuleHarness harness(opt.repo, overlay.dir);
	const char* stop_on_failure = std::getenv("CIV3R_RULE_FIRST_FAILURE");
	const bool first_failure = stop_on_failure && std::string_view(stop_on_failure) == "1";
	for (const auto* t : selected) {
		const ExpectedFile* exp = &expected_by_group.at(t->group);
		harness.begin_test(*t, exp);
		try {
			t->run(harness);
		} catch (const std::exception& e) {
			harness.add_failure();
			std::fprintf(stderr, "FAIL exception in %s/%s: %s\n", t->group, t->fn_name, e.what());
		}
		// Input a case queued that no modal loop took would reach a later
		// case's screens.
		if (platform::host::autotest::discard_steps()) {
			harness.add_failure();
			std::fprintf(stderr, "FAIL %s/%s: queued input left untaken\n", t->group, t->fn_name);
		}
		if (first_failure && harness.failures() > 0) break;
	}

	// Verify that a completed full group visited every committed case. A test
	// may check cases of other functions than its own, so a shard can't tell
	// which cases are its own: --covered checks the shards' cases together.
	if (opt.filter.empty() && opt.shard_count == 1 && (!first_failure || harness.failures() == 0)) {
		for (const auto& [g, exp] : expected_by_group) {
			for (const auto& [k, _] : exp.entries) {
				if (!harness.seen().contains(k)) {
					harness.add_failure();
					std::fprintf(stderr, "FAIL unexecuted expected entry: %s %s %s %s\n",
					             k.group.c_str(), k.fn_name.c_str(), k.orig_addr.c_str(), k.case_name.c_str());
				}
			}
		}
	}

	constexpr const char* mode = "rule_tests";

	if (harness.failures() > 0) {
		std::fprintf(stderr, "%s: %d of %d cases failed\n", mode, harness.failures(), harness.checked());
		return finish(1);
	}
	if (!opt.seen.empty()) {
		std::error_code ec;
		fs::create_directories(opt.seen.parent_path(), ec);
		std::ofstream out(opt.seen, std::ios::binary);
		for (const CaseKey& k : harness.seen())
			out << k.group << ' ' << k.fn_name << ' ' << k.orig_addr << ' ' << k.case_name << '\n';
		if (!out.flush()) {
			std::fprintf(stderr, "error: cannot write %s\n", opt.seen.string().c_str());
			return finish(1);
		}
	}
	std::printf("%s: %d cases passed across %zu group(s)\n", mode, harness.checked(), selected_groups.size());
	return finish(0);
}
