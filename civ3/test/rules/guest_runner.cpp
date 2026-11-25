// Guest-build runner for rule-logic unit tests (#460).
//
// Compiles in two modes from the same test sources:
//   - rule_tests: links handwritten + generated_module, checks every case
//     against committed expectations in civ3/test/rules/expected/<group>.txt.
//   - rule_tests_reference (-DCIV3_RULE_TEST_REFERENCE): links
//     generated_originals with NO hand-written game code; --record writes
//     expected/<group>.txt strictly from the original binary's behaviour.
//
// Step 4 (#443) replaces only this runner with a native runner; the test
// sources themselves (civ3/test/rules/*_test.cpp) stay unchanged.

#include "civ3/test/rules/harness.h"

#include "civ3_funcs.h"
#include "jgl_funcs.h"

#include "civ3/crt/runtime.h"
#include "civ3/engine/debug_trace.h"
#include "civ3/engine/native/engine_start.h"
#include "civ3/engine/native/message_pump.h"
#include "civ3/engine/unit_art.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/game/game.h"
#include "civ3/game/native/game_start.h"
#include "civ3/game/native/turn_loop.h"
#include "civ3/game/save.h"
#include "civ3/game/scenario.h"
#include "civ3/game/start_up.h"
#include "civ3/game/unit_state.h"
#include "civ3/game/win_main.h"
#include "civ3/guest/inspect.h"
#include "civ3/guest/override.h"
#include "civ3/net/screen_views.h"
#include "civ3/ui/map_view.h"
#include "jgl/crt.h"
#include "platform/host/autotest.h"
#include "platform/host/config.h"
#include "platform/host/guest.h"
#include "platform/vfs.h"
#include "rc/runtime.h"
#ifndef CIV3_RULE_TEST_REFERENCE
#include "game_start.h"
#endif

#include <SDL3/SDL.h>

#include <algorithm>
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

CIV3_GLOBAL(window_defaults_word, unknown_0074cf90, uint32_t);
CIV3_GLOBAL(text_palette, text_palette, civ3::gaddr<civ3::Palette>);
CIV3_GLOBAL(static_palette, static_palette, civ3::Palette);
CIV3_GLOBAL(color_key, color_key, uint32_t);

constexpr uint32_t kMainGuestStack = 0x100000;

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

void write_expected_atomic(const fs::path& file, const std::vector<std::pair<CaseKey, std::string>>& records) {
	fs::create_directories(file.parent_path());
	const fs::path tmp = file.string() + ".tmp";
	{
		std::ofstream out(tmp, std::ios::binary);
		if (!out) throw std::runtime_error("cannot write " + tmp.string());
		out << "# Recorded by rule_tests_reference from original Civ3Conquests.exe (GOG 1.22).\n";
		out << "# Format: <group> <function> <orig_addr> <case> | <key=value ...>\n";
		for (const auto& [k, v] : records) {
			out << k.group << ' ' << k.fn_name << ' ' << k.orig_addr << ' ' << k.case_name << " | " << v << '\n';
		}
		if (!out) throw std::runtime_error("write failed for " + tmp.string());
	}
	fs::rename(tmp, file);
}

#ifdef CIV3_RULE_TEST_REFERENCE
// Original MSVC 6 CRT startup sequence (WinMainCRTStartup at 0x0064c9f0) up to
// static constructors (_cinit at 0x0064a0e1), without entering WinMain.
void init_original_crt(rc::Cpu& c) {
	const auto call_cdecl = [&](uint32_t addr, std::initializer_list<uint32_t> args = {}) {
		return rc::guest_call(c, addr, args, rc::CallConv::cdecl_);
	};
	constexpr uint32_t iat_get_version = 0x006650dcu; // KERNEL32.dll!GetVersion
	const uint32_t ver = civ3::call_import(c, iat_get_version);
	rc::wr32(c.mem, 0x00ccf3b4u, (ver >> 8) & 0xffu);
	rc::wr32(c.mem, 0x00ccf3b0u, ver & 0xffu);
	rc::wr32(c.mem, 0x00ccf3acu, ((ver & 0xffu) << 8) | ((ver >> 8) & 0xffu));
	rc::wr32(c.mem, 0x00ccf3a8u, ver >> 16);
	if (!call_cdecl(0x0064e3c5u, {1u})) throw std::runtime_error("original _heap_init failed");
	if (!call_cdecl(0x0064dc2cu)) throw std::runtime_error("original _mtinit failed");
	call_cdecl(0x00651310u); // _ioinit
	const uint32_t cmd = civ3::call_import(c, civ3::imports::GetCommandLineA);
	rc::wr32(c.mem, 0x00cd0af0u, cmd);
	const uint32_t env = call_cdecl(0x0065342bu); // __crtGetEnvironmentStringsA
	rc::wr32(c.mem, 0x00ccf3e8u, env);
	call_cdecl(0x006531deu); // _setargv
	call_cdecl(0x00653125u); // _setenvp
	call_cdecl(0x0064a0e1u); // _cinit (runs 0x00680004..0x006803c0 static constructors)
}
#endif

// Runs WinMain's pre-loop initialization through scenario_start_up and
// game_prepare_{start,screens}, stopping before world::game_loop.
void init_engine_and_scenario(rc::Cpu& c) {
	civ3::the_game(c).random().state() = 1;
	civ3::direct<civ3::crt::srand>(c, 1u);
	window_defaults_word(c) |= 4;
	civ3::direct<civ3::flavors::read_prefs>(c);
	civ3::direct<civ3::engine::debug_trace>(c);

	civ3::ScratchString jgl_dll(c, "jgl.dll");
	civ3::ScratchString title(c, "Sid Meier's Civilization III: Complete");
	constexpr uint32_t start_flags = 0x9a87u, icon = 0x8bu;
	const uint32_t failed =
	    civ3::direct<civ3::engine::engine_start>(c, jgl_dll.ptr().addr, title.ptr().addr, start_flags, icon);
	if (failed) throw std::runtime_error("engine_start failed");

	const uint32_t mode_failed = civ3::engine::window_graphics(c)->set_mode(c, 1024, 768, 16);
	if (mode_failed) throw std::runtime_error("window_graphics::set_mode failed");

	text_palette(c).set(static_palette(c).addr);
	color_key(c) = 0x80007c1fu;
	civ3::engine::window_graphics(c)->start(c);

	civ3::ScratchView<civ3::UiRect> rect(c);
	rect->left() = 0;
	rect->top() = 0;
	rect->right() = 1024;
	rect->bottom() = 768;
	civ3::direct<civ3::unit_art::set_up>(c, civ3::the_unit_art(c), rect.view());
	civ3::direct<civ3::game::save_version_reset>(c);

	const civ3::Scenario s = civ3::the_scenario(c);
	s.screen_width() = 1024;
	s.screen_height() = 768;
	if (civ3::direct<civ3::game::scenario_start_up>(c, s)) throw std::runtime_error("scenario_start_up failed");
	civ3::direct<civ3::game::game_prepare_start>(c);
	civ3::direct<civ3::engine::game_prepare_screens>(c);
}

class GuestHarness final : public civ3::rule_test::Harness {
public:
	GuestHarness(rc::Cpu& cpu, fs::path repo, fs::path overlay, bool record)
	    : cpu_(cpu), repo_(std::move(repo)), overlay_(std::move(overlay)), record_(record) {}

	void begin_test(const civ3::rule_test::TestEntry& entry, const ExpectedFile* expected) {
		current_ = &entry;
		expected_ = expected;
	}

	civ3::rule_test::Context& ctx() override { return cpu_; }

	void load_save(std::string_view repo_relative_path) override {
		const fs::path src = repo_ / fs::path(repo_relative_path);
		if (!fs::exists(src)) throw std::runtime_error("save not found: " + src.string());
		const fs::path dst = overlay_ / "Conquests" / "Saves" / "RuleTest" / "test.SAV";
		fs::copy_file(src, dst, fs::copy_options::overwrite_existing);
		civ3::ScratchString guest_path(cpu_, "Saves\\RuleTest\\test.SAV");
		const int32_t r = civ3::direct<civ3::save::load_game>(cpu_, guest_path.ptr());
		if (r != civ3::save::loaded) {
			throw std::runtime_error("load_game failed for " + std::string(repo_relative_path) +
			                         " (code " + std::to_string(r) + ")");
		}
		civ3::loading_game(cpu_) = 0;
		// Allocate MapView tile records and surfaces just as load_game_dialog
		// does after loading, so rules that refresh territory borders (city
		// capture, culture expansion, founding, razing) have valid map views.
		civ3::direct<civ3::ui::map_view_lay_out>(cpu_, civ3::net::screens::map_view(cpu_), 160, 120, uint8_t{0});
	}

	void set_game_rng(uint32_t seed) override { civ3::the_game(cpu_).random().state() = seed; }
	uint32_t game_rng() override { return civ3::the_game(cpu_).random().state().get(); }

	// Every modal loop starts with game_prepare_screens (0x00626a20, from
	// window_run_modal at 0x00605400), whose pump_discard_keys drops input
	// already pending: the steps wait until the loop waits for input.
	void queue_input(std::string_view steps) override {
		platform::host::autotest::load_script("wait idle; " + std::string(steps), "rule case input");
	}

	void set_crt_rng(uint32_t seed) override { civ3::direct<civ3::crt::srand>(cpu_, seed); }
	uint32_t crt_rng() override {
#ifdef CIV3_RULE_TEST_REFERENCE
		const auto h = civ3::inspect::original_holdrand();
		if (!h) throw std::runtime_error("original CRT holdrand unavailable");
		return h->get();
#else
		return civ3::crt::rand_state();
#endif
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
		if (record_) {
			recorded_[key.group].emplace_back(std::move(key), rec.text());
			return;
		}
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
	const std::map<std::string, std::vector<std::pair<CaseKey, std::string>>>& recorded() const { return recorded_; }
	int checked() const { return checked_; }
	int failures() const { return failures_; }
	void add_failure() { ++failures_; }

private:
	rc::Cpu& cpu_;
	fs::path repo_;
	fs::path overlay_;
	bool record_;
	const civ3::rule_test::TestEntry* current_ = nullptr;
	const ExpectedFile* expected_ = nullptr;
	std::set<CaseKey> seen_;
	std::map<std::string, std::vector<std::pair<CaseKey, std::string>>> recorded_;
	int checked_ = 0;
	int failures_ = 0;
};

struct Options {
	fs::path repo = fs::current_path();
	fs::path game_dir;
	std::string group;
	std::string filter;
	bool record = false;
	bool list = false;
	bool jgl_exit = false;
};

void usage() {
	std::fprintf(stderr,
	             "usage: rule_tests [--repo DIR] [--game-dir DIR] [--group NAME] [--filter SUBSTR] [--list] [--record] [--jgl-exit]\n");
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
		} else if (arg == "--record") {
			o.record = true;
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

} // namespace

void civ3::rule_test::register_test(TestEntry entry) { registry().push_back(entry); }

int main(int argc, char** argv) {
	const Options opt = parse_args(argc, argv);
	if (opt.jgl_exit && (opt.list || opt.record || !opt.group.empty() || !opt.filter.empty())) {
		usage();
		return 2;
	}

	std::vector<civ3::rule_test::TestEntry> tests = registry();
	std::stable_sort(tests.begin(), tests.end(), [](const auto& a, const auto& b) {
		const int g = std::strcmp(a.group, b.group);
		if (g != 0) return g < 0;
		const int f = std::strcmp(a.fn_name, b.fn_name);
		if (f != 0) return f < 0;
		return std::strcmp(a.orig_addr, b.orig_addr) < 0;
	});

	if (opt.list) {
		for (const auto& t : tests) std::printf("%s %s %s\n", t.group, t.fn_name, t.orig_addr);
		return 0;
	}

	if (opt.record) {
#ifndef CIV3_RULE_TEST_REFERENCE
		std::fprintf(stderr, "error: --record must run on rule_tests_reference (original binary), not rule_tests\n");
		return 2;
#else
		if (!opt.filter.empty()) {
			std::fprintf(stderr, "error: --record cannot be combined with --filter (use --group to record one group)\n");
			return 2;
		}
#endif
	}

	std::vector<const civ3::rule_test::TestEntry*> selected;
	std::set<std::string> selected_groups;
	for (const auto& t : tests) {
		if (!opt.group.empty() && opt.group != t.group) continue;
		if (!opt.filter.empty()) {
			const std::string full = std::string(t.group) + "/" + t.fn_name + "/" + t.orig_addr;
			if (full.find(opt.filter) == std::string::npos) continue;
		}
		selected.push_back(&t);
		selected_groups.insert(t.group);
	}
	if (selected.empty()) {
		std::fprintf(stderr, "error: no rule tests matched\n");
		return 2;
	}

	const fs::path expected_dir = opt.repo / "civ3" / "test" / "rules" / "expected";
	std::map<std::string, ExpectedFile> expected_by_group;
	if (!opt.record && !opt.jgl_exit) {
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
	set_env_var("CIV3R_DETERMINISTIC", "1");
	set_env_var("DBUS_SESSION_BUS_ADDRESS", "disabled:");
	set_env_var("DBUS_SYSTEM_BUS_ADDRESS", "disabled:");
	if (!std::getenv("CIV3R_LOG")) set_env_var("CIV3R_LOG", "warn");
	rc::set_log_level(rc::LogLevel::warn);

	const fs::path conquests = fs::weakly_canonical(opt.game_dir / "Conquests");
	const fs::path exe = conquests / civ3_module.name;
	if (!fs::exists(exe)) {
		std::fprintf(stderr, "error: %s not found (pass --game-dir or set CIV3_DIR)\n", exe.string().c_str());
		return 1;
	}

	TempOverlay overlay;
	if (opt.jgl_exit) {
		// ExitProcess ends the child before local destructors run.
		static TempOverlay* exit_overlay = &overlay;
		rc::at_process_exit([] { exit_overlay->cleanup(); });
	}

	platform::host::load_config((overlay.dir / "civ3remaster.ini").string());
	platform::host::autotest::init();
	if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
		std::fprintf(stderr, "error: SDL_Init failed: %s\n", SDL_GetError());
		return 1;
	}

	rc::memory_init();
	rc::install_fault_handler();
	platform::host::set_paths({conquests.parent_path().string(), conquests.string()});
	platform::vfs::init(conquests.parent_path(), platform::vfs::kGameFolder);
	platform::vfs::set_overlay(overlay.dir);

	rc::register_module(&civ3_module);
	rc::register_module(&jgl_module);
	rc::LoadedModule* m = rc::map_module(&civ3_module, exe);
	m->initialised = true;
	rc::attach_thread(kMainGuestStack, "main");
	rc::Cpu& c = rc::current_thread()->cpu;

	const auto finish = [&](uint32_t code) -> int {
		overlay.cleanup();
		std::fflush(nullptr);
		rc::process_exit(code);
	};

	try {
#ifdef CIV3_RULE_TEST_REFERENCE
		init_original_crt(c);
#else
		initialize_game_objects(c);
#endif
		init_engine_and_scenario(c);
	} catch (const std::exception& e) {
		std::fprintf(stderr, "error: startup failed: %s\n", e.what());
		return finish(1);
	}
	if (opt.jgl_exit) {
		// A failed surface allocation passes 4 at 0x10001922 to
		// jgl.dll's exit (0x1004df00). CTest checks the child's status.
		civ3::direct<jgl::crt::exit>(c, 4u);
		return finish(1);
	}

	GuestHarness harness(c, opt.repo, overlay.dir, opt.record);
	const char* stop_on_failure = std::getenv("CIV3R_RULE_FIRST_FAILURE");
	const bool first_failure = !opt.record && stop_on_failure && std::string_view(stop_on_failure) == "1";
	for (const auto* t : selected) {
		const ExpectedFile* exp = opt.record ? nullptr : &expected_by_group.at(t->group);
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

	if (opt.record) {
		if (harness.failures() > 0) {
			std::fprintf(stderr, "rule_tests_reference: %d failure(s); refused to write expected files\n",
			             harness.failures());
			return finish(1);
		}
		for (const std::string& g : selected_groups) {
			const auto it = harness.recorded().find(g);
			if (it == harness.recorded().end() || it->second.empty()) {
				std::fprintf(stderr, "error: group %s produced no recorded cases\n", g.c_str());
				return finish(1);
			}
			const fs::path out = expected_dir / (g + ".txt");
			write_expected_atomic(out, it->second);
			std::printf("recorded %zu cases -> %s\n", it->second.size(), out.string().c_str());
		}
		return finish(0);
	}

	// Verify that a completed full group visited every committed case.
	if (opt.filter.empty() && (!first_failure || harness.failures() == 0)) {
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

	const char* mode =
#ifdef CIV3_RULE_TEST_REFERENCE
	    "rule_tests_reference";
#else
	    "rule_tests";
#endif
	if (harness.failures() > 0) {
		std::fprintf(stderr, "%s: %d of %d cases failed\n", mode, harness.failures(), harness.checked());
		return finish(1);
	}
	std::printf("%s: %d cases passed across %zu group(s)\n", mode, harness.checked(), selected_groups.size());
	return finish(0);
}
