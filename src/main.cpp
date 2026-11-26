// Civ3 remaster launcher: maps the original game's data from
// Civ3Conquests.exe next to this executable and starts the game: the
// hand-written start-up in the build with overrides (src/game_start.cpp),
// the original's entry point in the build without them.

#include "civ3_funcs.h"
#include "jgl_funcs.h"

#include "platform/host/autotest.h"
#include "platform/host/config.h"
#include "platform/host/guest.h"
#include "platform/vfs.h"
#include "rc/runtime.h"
#ifdef CIV3_NATIVE_STARTUP
#include "civ3/guest/literal.h"
#include "game_start.h"
#endif

#include <SDL3/SDL.h>
#ifndef _WIN32
#include <sys/resource.h>
#endif
#ifdef SDL_PLATFORM_IOS
// SDL's main(), which starts UIKit and calls ours (as SDL_main) on the main thread.
#include <SDL3/SDL_main.h>

#include "platform/objects.h"

#include <sys/mman.h>
#include <unistd.h>
#endif

#include <algorithm>
#include <cerrno>
#include <climits>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;

namespace {

[[noreturn]] void usage_error(const char* msg) {
	std::fprintf(stderr, "%s\nusage: Civ3Remaster [--game-dir <Civilization III Complete directory>] [--check-literals]\n", msg);
	std::exit(2);
}

#ifndef _WIN32
// The game keeps each unit animation it has loaded open (about 270 files a
// few turns into an ordinary game), which Windows' handle limit allows and a
// macOS terminal's default of 256 doesn't: an open that fails leaves an
// animation without its file, and drawing it crashes. macOS refuses a limit
// above OPEN_MAX.
void raise_open_file_limit() {
	rlimit limit{};
	if (getrlimit(RLIMIT_NOFILE, &limit) != 0) return;
	rlim_t wanted = limit.rlim_max;
#ifdef __APPLE__
	wanted = std::min<rlim_t>(wanted, OPEN_MAX);
#endif
	if (limit.rlim_cur >= wanted) return;
	limit.rlim_cur = wanted;
	if (setrlimit(RLIMIT_NOFILE, &limit) != 0)
		RC_WARN("cannot raise the open file limit to %llu: %s", static_cast<unsigned long long>(wanted), std::strerror(errno));
}
#endif

fs::path self_dir() {
	const char* base = SDL_GetBasePath();
	if (!base) {
		std::fprintf(stderr, "cannot find the directory of this program: %s\n", SDL_GetError());
		std::exit(1);
	}
	return base;
}

// A macOS app bundle (tools/bundle-macos.sh) carries the install in
// Contents/Resources/game, and SDL_GetBasePath is then Contents/Resources. A
// Linux user install (tools/install-linux.sh) has it in game/, next to us.
std::optional<fs::path> bundled_conquests_dir() {
	const fs::path dir = self_dir() / "game" / "Conquests";
	std::error_code ec;
	if (!fs::exists(dir / civ3_module.name, ec)) return std::nullopt;
	return dir;
}

struct Options {
	std::optional<fs::path> game_dir;
	bool check_literals = false;
};

Options parse_options(int argc, char** argv) {
	Options o;
	for (int i = 1; i < argc; ++i) {
		if (std::strcmp(argv[i], "--check-literals") == 0) {
			o.check_literals = true;
			continue;
		}
		if (std::strcmp(argv[i], "--game-dir") != 0) usage_error((std::string("unknown argument: ") + argv[i]).c_str());
		if (i + 1 >= argc) usage_error("--game-dir needs a directory");
		o.game_dir = argv[++i];
	}
	return o;
}

// The Conquests directory: given explicitly, carried by the app bundle, or
// next to us (drop-in install).
fs::path find_conquests_dir(const std::optional<fs::path>& game_dir, const std::optional<fs::path>& bundled) {
	if (game_dir) return *game_dir / "Conquests";
	if (const char* env = std::getenv("CIV3_DIR")) return fs::path(env) / "Conquests";
	if (bundled) return *bundled;
	return self_dir();
}

void set_log_level_from_env() {
	const char* v = std::getenv("CIV3R_LOG");
	if (!v) return;
	const std::string s = v;
	if (s == "trace") rc::set_log_level(rc::LogLevel::trace);
	else if (s == "debug") rc::set_log_level(rc::LogLevel::debug);
	else if (s == "info") rc::set_log_level(rc::LogLevel::info);
	else if (s == "warn") rc::set_log_level(rc::LogLevel::warn);
	else if (s == "error") rc::set_log_level(rc::LogLevel::error);
	else usage_error("CIV3R_LOG must be one of trace, debug, info, warn, error");
}

// Where file writes go instead of the install.
fs::path make_overlay(const char* v) {
	// Canonical, so one directory always gets the same lock files and cache keys.
	std::error_code ec;
	fs::create_directories(v, ec);
	const fs::path dir = ec ? fs::path() : fs::canonical(v, ec);
	if (ec || !fs::is_directory(dir)) {
		std::fprintf(stderr, "cannot use %s as the overlay: %s\n", v, ec ? ec.message().c_str() : "not a directory");
		std::exit(1);
	}
	return dir;
}

// CIV3R_OVERLAY (tests).
std::optional<fs::path> overlay_from_env() {
	const char* v = std::getenv("CIV3R_OVERLAY");
	if (!v) return std::nullopt;
	if (!*v) usage_error("CIV3R_OVERLAY is set but empty");
	return make_overlay(v);
}

// The app bundle is signed and may be read-only (in /Applications, or
// translocated by Gatekeeper; always, on iOS), so its settings, saves and
// everything else the game writes go to the user's folder
// (~/Library/Application Support/Civ3Remaster, ~/.local/share/Civ3Remaster
// on Linux, or the app's Documents on iOS, which the Files app shows),
// laid out like the install.
fs::path user_data_dir() {
#ifdef SDL_PLATFORM_IOS
	if (const char* docs = SDL_GetUserFolder(SDL_FOLDER_DOCUMENTS)) return make_overlay(docs);
	std::fprintf(stderr, "cannot find the app's Documents folder: %s\n", SDL_GetError());
	std::exit(1);
#endif
	char* pref = SDL_GetPrefPath("", "Civ3Remaster");
	if (!pref) {
		std::fprintf(stderr, "cannot find a folder for settings and saves: %s\n", SDL_GetError());
		std::exit(1);
	}
	const fs::path dir = make_overlay(pref);
	SDL_free(pref);
	return dir;
}

#ifdef SDL_PLATFORM_IOS
// Calls fn(arg) with the stack pointer at top, returning to the caller's
// stack. The frame pointer chain and the unwind information lead back to
// the caller, for backtraces and debuggers.
extern "C" void civ3r_call_on_stack(void* arg, void (*fn)(void*), void* top);
asm(R"(
	.text
	.p2align 2
	.globl _civ3r_call_on_stack
_civ3r_call_on_stack:
	.cfi_startproc
	stp x29, x30, [sp, #-16]!
	.cfi_def_cfa_offset 16
	.cfi_offset w30, -8
	.cfi_offset w29, -16
	mov x29, sp
	.cfi_def_cfa w29, 16
	mov sp, x2
	blr x1
	mov sp, x29
	.cfi_def_cfa wsp, 16
	ldp x29, x30, [sp], #16
	.cfi_def_cfa_offset 0
	.cfi_restore w30
	.cfi_restore w29
	ret
	.cfi_endproc
)");
#endif

constexpr uint32_t kMainGuestStack = 0x100000;

int run(int argc, char** argv);

} // namespace

#ifdef SDL_PLATFORM_IOS
// iOS gives the main thread a 1 MiB stack, which no setting enlarges, and
// UIKit (the window and its events) must stay on the main thread. The game
// runs there on a stack of the size the HLE gives other guest threads' hosts,
// below a guard page.
int main(int argc, char** argv) {
	const size_t page = static_cast<size_t>(sysconf(_SC_PAGESIZE));
	const size_t size = platform::sync::host_stack_for(kMainGuestStack);
	auto* stack = static_cast<uint8_t*>(mmap(nullptr, size + page, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));
	if (stack == MAP_FAILED || mprotect(stack, page, PROT_NONE) != 0) {
		std::fprintf(stderr, "cannot make a %zu-byte stack for the game\n", size);
		return 1;
	}
	struct Args {
		int argc;
		char** argv;
		int result;
	} args{argc, argv, 0};
	civ3r_call_on_stack(&args, [](void* p) {
		auto* a = static_cast<Args*>(p);
		a->result = run(a->argc, a->argv);
	}, stack + page + size);
	return args.result;
}
#else
int main(int argc, char** argv) { return run(argc, argv); }
#endif

namespace {

#ifdef CIV3_NATIVE_STARTUP
// --check-literals (ctest's source_literals): every string, constant and
// writable global initial value that hand-written code holds in source
// (civ3/guest/literal.h, civ3/guest/global.h) against the bytes of the mapped
// images, before anything runs, and that no declared mutable global has
// non-zero image bytes without an initial value in source (#482). 0 when all
// match.
int check_literals(const fs::path& conquests) {
	rc::map_module(&jgl_module, conquests / jgl_module.name);
	const std::vector<rc::LoadedModule*> images = rc::loaded_modules();
	const auto in_images = [&](uint32_t addr, uint32_t size) {
		return std::any_of(images.begin(), images.end(), [&](const rc::LoadedModule* m) {
			return addr >= m->base && size <= m->size && addr - m->base <= m->size - size;
		});
	};
	uint32_t checked = 0, wrong = 0;
	std::vector<std::pair<uint32_t, uint32_t>> covered;
	civ3::for_each_literal([&](const char* name, uint32_t addr, const void* bytes, uint32_t size) {
		++checked;
		if (!in_images(addr, size)) {
			std::fprintf(stderr, "%s (%08x, %u bytes) is not in an image\n", name, addr, size);
			++wrong;
		} else if (std::memcmp(rc::mem() + addr, bytes, size) != 0) {
			const auto* img = rc::mem() + addr;
			const auto* src = static_cast<const uint8_t*>(bytes);
			uint32_t at = 0;
			while (at < size && img[at] == src[at]) ++at;
			std::fprintf(stderr, "%s (%08x, %u bytes) differs from the image at +%u (image %02x, source %02x)\n",
			             name, addr, size, at, img[at], src[at]);
			++wrong;
		} else {
			covered.emplace_back(addr, addr + size);
		}
	});
	std::sort(covered.begin(), covered.end());
	std::vector<std::pair<uint32_t, uint32_t>> merged;
	for (const auto& [lo, hi] : covered) {
		if (!merged.empty() && lo <= merged.back().second) {
			if (hi > merged.back().second) merged.back().second = hi;
		} else {
			merged.emplace_back(lo, hi);
		}
	}
	const auto is_covered = [&](uint32_t addr) {
		const auto it = std::upper_bound(merged.begin(), merged.end(), addr,
		                                 [](uint32_t a, const std::pair<uint32_t, uint32_t>& r) { return a < r.first; });
		return it != merged.begin() && addr < std::prev(it)->second;
	};
	uint32_t globals_checked = 0, missing = 0;
	civ3::for_each_global([&](const char* name, uint32_t addr, uint32_t size) {
		++globals_checked;
		if (!in_images(addr, size)) {
			std::fprintf(stderr, "%s (%08x, %u bytes) is not in an image\n", name, addr, size);
			++missing;
			return;
		}
		const uint8_t* img = rc::mem() + addr;
		for (uint32_t i = 0; i < size; ++i) {
			if (img[i] != 0 && !is_covered(addr + i)) {
				std::fprintf(stderr,
				             "%s (%08x, %u bytes) has non-zero image bytes (first at +%u: %02x) with no initial value in source\n",
				             name, addr, size, i, img[i]);
				++missing;
				return;
			}
		}
	});
	std::printf("%u literals checked, %u differ; %u globals checked, %u missing initial values\n",
	            checked, wrong, globals_checked, missing);
	return wrong || missing || !checked ? 1 : 0;
}
#endif

int run(int argc, char** argv) {
	set_log_level_from_env();
#ifndef _WIN32
	raise_open_file_limit();
#endif
	const Options options = parse_options(argc, argv);
	const std::optional<fs::path> bundled = bundled_conquests_dir();
	const fs::path conquests = fs::weakly_canonical(find_conquests_dir(options.game_dir, bundled));
	std::error_code ec;
	const bool in_bundle = bundled && fs::equivalent(conquests, *bundled, ec);
	std::optional<fs::path> overlay = overlay_from_env();
	if (!overlay && in_bundle) overlay = user_data_dir();
	const fs::path exe = conquests / civ3_module.name;
	if (!fs::exists(exe, ec)) {
		std::fprintf(stderr,
		             "Civ3Conquests.exe not found in %s.\n"
		             "Place this program in the Conquests folder of Civilization III Complete,\n"
		             "or pass --game-dir <install directory>.\n",
		             conquests.string().c_str());
		return 1;
	}
	const fs::path root = conquests.parent_path();
	RC_INFO("Civilization III Complete at %s", root.string().c_str());
	if (options.check_literals) {
#ifdef CIV3_NATIVE_STARTUP
		rc::memory_init();
		rc::map_module(&civ3_module, exe);
		return check_literals(conquests);
#else
		usage_error("--check-literals needs the build with overrides");
#endif
	}

	// The bundle's settings sit with its saves, at the top of the overlay.
	// CIV3R_SETTINGS names another file, for tests that need their own.
	const char* settings = std::getenv("CIV3R_SETTINGS");
	platform::host::load_config(settings && *settings ? std::string(settings)
	                                       : ((in_bundle ? *overlay : self_dir()) / "civ3remaster.ini").string());
	platform::host::autotest::init();
	SDL_SetAppMetadata("Civilization III Remaster", "0.1", "dev.gurney.civ3remaster");
	// Touch screens come as themselves, and a pen as touches, without the mouse
	// SDL would make of either, so that the HLE's gestures can tell a right
	// click from a left one before the game sees a button (platform/touch.h).
	SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
	SDL_SetHint(SDL_HINT_PEN_MOUSE_EVENTS, "0");
	SDL_SetHint(SDL_HINT_PEN_TOUCH_EVENTS, "1");
	if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
		std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
		return 1;
	}

	rc::memory_init();
	rc::install_fault_handler();
	platform::host::set_paths({root.string(), conquests.string()});
	platform::vfs::init(root, platform::vfs::kGameFolder);
	if (overlay) platform::vfs::set_overlay(*overlay);
	// CIV3R_OVERLAY_HIDE (tests): folders of the install, separated by commas and
	// relative to it, whose contents the overlay hides.
	if (const char* hide = std::getenv("CIV3R_OVERLAY_HIDE"); hide && *hide) {
		if (!overlay) usage_error("CIV3R_OVERLAY_HIDE needs CIV3R_OVERLAY");
		std::string_view rest = hide;
		while (!rest.empty()) {
			const size_t comma = rest.find(',');
			std::string folder(rest.substr(0, comma));
			rest = comma == std::string_view::npos ? std::string_view() : rest.substr(comma + 1);
			std::replace(folder.begin(), folder.end(), '/', '\\');
			if (!folder.empty()) platform::vfs::hide(std::string(platform::vfs::kInstallRoot) + "\\" + folder);
		}
	}

	rc::register_module(&civ3_module);
	rc::register_module(&jgl_module);
	rc::LoadedModule* m = rc::map_module(&civ3_module, exe);
	m->initialised = true;

	rc::attach_thread(kMainGuestStack, "main");
#ifdef CIV3_NATIVE_STARTUP
	start_game(rc::current_thread()->cpu);
#else
	RC_INFO("starting game at %08x", civ3_module.entry);
	rc::guest_call(civ3_module.entry, {});
	rc::process_exit(0);
#endif
}

} // namespace
