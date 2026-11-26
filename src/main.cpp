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
#include "civ3_names.h"
#include "jgl_names.h"
#include "civ3/guest/literal.h"
#include "civ3/guest/vtable.h"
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
#include <unordered_map>
#include <unordered_set>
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

	// Vtables and vbtables in source (#483): every table named in [globals] of
	// both modules is defined, every slot or offset matches the mapped image,
	// no two non-alias tables overlap, and no table stops short of a trailing
	// slot or virtual-base offset.
	struct CodeRange {
		uint32_t img_lo, img_hi;
		uint32_t text_lo, text_hi;
	};
	std::vector<CodeRange> code_ranges;
	for (const rc::LoadedModule* m : images) {
		const uint32_t lfanew = rc::rd32(rc::mem(), m->base + 0x3cu);
		const uint16_t nsec = rc::rd16(rc::mem(), m->base + lfanew + 6u);
		const uint16_t opt = rc::rd16(rc::mem(), m->base + lfanew + 20u);
		const uint32_t sec0 = m->base + lfanew + 24u + opt;
		for (uint16_t i = 0; i < nsec; ++i) {
			const uint32_t s = sec0 + static_cast<uint32_t>(i) * 40u;
			if (std::memcmp(rc::mem() + s, ".text\0\0\0", 8) == 0) {
				const uint32_t vsize = rc::rd32(rc::mem(), s + 8u);
				const uint32_t vaddr = rc::rd32(rc::mem(), s + 12u);
				code_ranges.push_back({m->base, m->base + m->size, m->base + vaddr, m->base + vaddr + vsize});
			}
		}
	}
	const auto is_module_code = [&](uint32_t table_addr, uint32_t value) {
		for (const CodeRange& r : code_ranges) {
			if (table_addr >= r.img_lo && table_addr < r.img_hi) return value >= r.text_lo && value < r.text_hi;
		}
		return false;
	};

	// Unnamed vtables that immediately follow a named vtable in .rdata with no
	// separator: an unused sound class (0x00671118 after sound_amb_vtable) and
	// jgl.dll's abstract ISurface/IPalette base vtables (0x10068328 after
	// surface_vtable, 0x1006895c after palette_vtable).
	constexpr uint32_t unnamed_vtable_starts[] = {0x00671118u, 0x10068328u, 0x1006895cu};
	const auto is_unnamed_boundary = [&](uint32_t addr) {
		for (uint32_t b : unnamed_vtable_starts)
			if (addr == b) return true;
		return false;
	};

	struct VtEntry {
		const char* module;
		const char* name;
		uint32_t addr;
		const civ3::VtableSlot* slots;
		uint32_t count;
		const char* alias_of;
	};
	struct VbtEntry {
		const char* module;
		const char* name;
		uint32_t addr;
		const int32_t* offsets;
		uint32_t count;
		const char* alias_of;
	};
	const auto qual_key = [](const char* module, const char* name) { return std::string(module) + "::" + name; };
	std::vector<VtEntry> vtables;
	std::vector<VbtEntry> vbtables;
	std::unordered_map<std::string, size_t> vt_by_name, vbt_by_name;
	std::unordered_set<uint32_t> table_starts;
	uint32_t table_errors = 0;

	civ3::for_each_vtable([&](const char* module, const char* name, uint32_t addr, const civ3::VtableSlot* slots,
	                          uint32_t count, const char* alias_of) {
		if (!vt_by_name.emplace(qual_key(module, name), vtables.size()).second) {
			std::fprintf(stderr, "vtable %s::%s registered more than once\n", module, name);
			++table_errors;
		}
		vtables.push_back({module, name, addr, slots, count, alias_of});
		table_starts.insert(addr);
	});
	civ3::for_each_vbtable([&](const char* module, const char* name, uint32_t addr, const int32_t* offsets,
	                           uint32_t count, const char* alias_of) {
		if (!vbt_by_name.emplace(qual_key(module, name), vbtables.size()).second) {
			std::fprintf(stderr, "vbtable %s::%s registered more than once\n", module, name);
			++table_errors;
		}
		vbtables.push_back({module, name, addr, offsets, count, alias_of});
		table_starts.insert(addr);
	});

	const auto check_expected = [&](const char* module, const auto* expected, uint32_t count) {
		for (uint32_t i = 0; i < count; ++i) {
			const auto& e = expected[i];
			const std::string key = qual_key(module, e.name);
			if (e.is_vbtable) {
				const auto it = vbt_by_name.find(key);
				if (it == vbt_by_name.end()) {
					std::fprintf(stderr, "vbtable %s::%s (%08x) in [globals] has no definition in source\n", module,
					             e.name, e.addr);
					++table_errors;
				} else if (vbtables[it->second].addr != e.addr) {
					std::fprintf(stderr, "vbtable %s::%s address mismatch (expected %08x, got %08x)\n", module, e.name,
					             e.addr, vbtables[it->second].addr);
					++table_errors;
				}
			} else {
				const auto it = vt_by_name.find(key);
				if (it == vt_by_name.end()) {
					std::fprintf(stderr, "vtable %s::%s (%08x) in [globals] has no definition in source\n", module,
					             e.name, e.addr);
					++table_errors;
				} else if (vtables[it->second].addr != e.addr) {
					std::fprintf(stderr, "vtable %s::%s address mismatch (expected %08x, got %08x)\n", module, e.name,
					             e.addr, vtables[it->second].addr);
					++table_errors;
				}
			}
		}
	};
	check_expected("civ3", civ3::tables::expected, civ3::tables::count);
	check_expected("jgl", jgl::tables::expected, jgl::tables::count);

	struct Span {
		uint32_t lo, hi;
		const char* name;
	};
	std::vector<Span> spans;
	uint32_t total_vslots = 0, total_vbentries = 0;

	for (const VtEntry& vt : vtables) {
		if (vt.count == 0) {
			std::fprintf(stderr, "vtable %s::%s (%08x) has no slots\n", vt.module, vt.name, vt.addr);
			++table_errors;
			continue;
		}
		if (vt.alias_of) {
			const auto it = vt_by_name.find(qual_key(vt.module, vt.alias_of));
			if (it == vt_by_name.end()) {
				std::fprintf(stderr, "vtable alias %s::%s targets unknown vtable %s\n", vt.module, vt.name,
				             vt.alias_of);
				++table_errors;
			} else if (vtables[it->second].addr != vt.addr || vtables[it->second].count != vt.count) {
				std::fprintf(stderr, "vtable alias %s::%s (%08x, %u slots) differs from %s (%08x, %u slots)\n",
				             vt.module, vt.name, vt.addr, vt.count, vt.alias_of, vtables[it->second].addr,
				             vtables[it->second].count);
				++table_errors;
			}
			continue;
		}
		const uint32_t bytes = vt.count * 4u;
		total_vslots += vt.count;
		if (!in_images(vt.addr, bytes)) {
			std::fprintf(stderr, "vtable %s (%08x, %u slots) is not in an image\n", vt.name, vt.addr, vt.count);
			++table_errors;
			continue;
		}
		spans.push_back({vt.addr, vt.addr + bytes, vt.name});
		for (uint32_t b : unnamed_vtable_starts) {
			if (vt.addr < b && vt.addr + bytes > b) {
				std::fprintf(stderr, "vtable %s (%08x, %u slots) crosses unnamed vtable at %08x\n", vt.name, vt.addr,
				             vt.count, b);
				++table_errors;
			}
		}
		for (uint32_t i = 0; i < vt.count; ++i) {
			const civ3::VtableSlot& s = vt.slots[i];
			if (s.kind == civ3::VtableSlotKind::function) {
				if (!s.host_fn || s.trap) {
					std::fprintf(stderr, "vtable %s slot %u (+0x%x) has invalid function target\n", vt.name, i, i * 4u);
					++table_errors;
				}
			} else {
				if (s.host_fn || !s.trap) {
					std::fprintf(stderr, "vtable %s slot %u (+0x%x) lacks a trap target\n", vt.name, i, i * 4u);
					++table_errors;
				}
			}
			const uint32_t img_val = rc::rd32(rc::mem(), vt.addr + i * 4u);
			if (img_val != s.guest_addr) {
				std::fprintf(stderr, "vtable %s (%08x) slot %u (+0x%x): image %08x, source %08x (%s)\n", vt.name,
				             vt.addr, i, i * 4u, img_val, s.guest_addr, s.name);
				++table_errors;
			}
		}
		const uint32_t end = vt.addr + bytes;
		if (!table_starts.count(end) && !is_unnamed_boundary(end) && in_images(end, 4u)) {
			const uint32_t next_word = rc::rd32(rc::mem(), end);
			if (is_module_code(vt.addr, next_word)) {
				std::fprintf(stderr,
				             "vtable %s (%08x, %u slots) is missing slot %u: image at %08x holds code address %08x\n",
				             vt.name, vt.addr, vt.count, vt.count, end, next_word);
				++table_errors;
			}
		}
	}

	for (const VbtEntry& vbt : vbtables) {
		if (vbt.count < 2) {
			std::fprintf(stderr, "vbtable %s (%08x) has fewer than 2 entries (%u)\n", vbt.name, vbt.addr, vbt.count);
			++table_errors;
			continue;
		}
		if (vbt.alias_of) {
			const auto it = vbt_by_name.find(qual_key(vbt.module, vbt.alias_of));
			if (it == vbt_by_name.end()) {
				std::fprintf(stderr, "vbtable alias %s::%s targets unknown vbtable %s\n", vbt.module, vbt.name,
				             vbt.alias_of);
				++table_errors;
			} else if (vbtables[it->second].addr != vbt.addr || vbtables[it->second].count != vbt.count) {
				std::fprintf(stderr, "vbtable alias %s::%s (%08x, %u entries) differs from %s (%08x, %u entries)\n",
				             vbt.module, vbt.name, vbt.addr, vbt.count, vbt.alias_of, vbtables[it->second].addr,
				             vbtables[it->second].count);
				++table_errors;
			}
			continue;
		}
		const uint32_t bytes = vbt.count * 4u;
		total_vbentries += vbt.count;
		if (!in_images(vbt.addr, bytes)) {
			std::fprintf(stderr, "vbtable %s (%08x, %u entries) is not in an image\n", vbt.name, vbt.addr, vbt.count);
			++table_errors;
			continue;
		}
		spans.push_back({vbt.addr, vbt.addr + bytes, vbt.name});
		if (vbt.offsets[0] > 0) {
			std::fprintf(stderr, "vbtable %s (%08x) entry 0 (%d) must be <= 0\n", vbt.name, vbt.addr, vbt.offsets[0]);
			++table_errors;
		}
		for (uint32_t i = 0; i < vbt.count; ++i) {
			if (i > 0 && vbt.offsets[i] <= 0) {
				std::fprintf(stderr, "vbtable %s (%08x) entry %u (%d) must be > 0\n", vbt.name, vbt.addr, i,
				             vbt.offsets[i]);
				++table_errors;
			}
			const int32_t img_val = static_cast<int32_t>(rc::rd32(rc::mem(), vbt.addr + i * 4u));
			if (img_val != vbt.offsets[i]) {
				std::fprintf(stderr, "vbtable %s (%08x) entry %u (+0x%x): image %d, source %d\n", vbt.name, vbt.addr, i,
				             i * 4u, img_val, vbt.offsets[i]);
				++table_errors;
			}
		}
		const uint32_t end = vbt.addr + bytes;
		if (!table_starts.count(end) && in_images(end, 4u)) {
			const int32_t next_val = static_cast<int32_t>(rc::rd32(rc::mem(), end));
			if (next_val > 0 && next_val < 0x10000) {
				std::fprintf(stderr,
				             "vbtable %s (%08x, %u entries) is missing entry %u: image at %08x holds offset %d\n",
				             vbt.name, vbt.addr, vbt.count, vbt.count, end, next_val);
				++table_errors;
			}
		}
	}

	std::sort(spans.begin(), spans.end(), [](const Span& a, const Span& b) { return a.lo < b.lo; });
	for (size_t i = 1; i < spans.size(); ++i) {
		if (spans[i].lo < spans[i - 1].hi) {
			std::fprintf(stderr, "tables %s (%08x..%08x) and %s (%08x..%08x) overlap\n", spans[i - 1].name,
			             spans[i - 1].lo, spans[i - 1].hi, spans[i].name, spans[i].lo, spans[i].hi);
			++table_errors;
		}
	}

	std::printf("%zu vtables (%u slots) and %zu vbtables (%u entries) checked, %u errors\n", vtables.size(),
	            total_vslots, vbtables.size(), total_vbentries, table_errors);
	return wrong || missing || table_errors || !checked || vtables.empty() ? 1 : 0;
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
