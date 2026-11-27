// The shadow check (CIV3_SHADOW; docs/ARCHITECTURE.md, "Testing aids"): in
// a build whose recompiler also made the hand-written functions' originals
// (tools/tester/crates/recomp/src/emit.rs, `originals`), each call of a
// function that CIV3R_SHADOW names (or all of them, `all`) runs both from the
// same state, in a real game, and compares what they leave.
//
// The original runs in a copy of the whole process, made by fork() at the
// call: the guest's memory and the host's state alike (the HLE's objects and
// handles, the virtual clock, the script's position, the platform's open
// files). The game waits while the copy runs it, with its callees as they
// are and nothing in it shadowed, and writes what it left to memory the two
// share. Then the game runs the hand-written function, once, and goes on
// with its outcome, so a session plays as the overrides build plays it. The
// game never runs the original and never puts memory back. Where the
// kernel's pagemap tells which pages a process wrote since the fork (Linux,
// checked at startup: pagemap_works), the copy sends no pages but waits, and
// the game compares only the pages of the guest's memory and the screen that
// either wrote, read from the copy.
//
// The copy reaches nothing outside itself (rc::in_shadow_copy): its open
// files get file positions of their own, and its outputs (stdout and stderr,
// the logs and dumps open for writing) go nowhere; the display presents
// nothing, the script's steps write no screenshots or dumps, the control
// socket is the game's alone, named objects take no lock files, and the
// process's exit runs no exit functions. On its first change of the files the
// guest sees, the copy copies the overlay (`<overlay>.shadow/copy-<depth>`)
// and changes that instead, its open files moved there with it. The game
// must have an overlay, the virtual clock (CIV3R_DETERMINISTIC=1) and the
// offscreen display, so that both runs see the same time and nothing of
// either reaches a window system or a device.
//
// Compared are the guest memory the game state lives in (the modules'
// writable data, the heaps, VirtualAlloc's memory and the stack, but for the
// frame below the entry esp that nothing reads after the return, the
// arguments it pops and those no caller reads (overrides.toml's
// `dead_args`), and the bytes of the dropped libraries), the registers
// that later code reads, the screen (the host's pixels that `hash` and
// `shot` read), what the HLE and the platform hold of the game (the open
// files with their positions (a stream's in its bytes, not where the host's
// buffer has read to), the directory searches, the files the overlay
// hides, USER32's windows, messages and timers, GDI's objects, the sound
// engine's), and where either run changed files, the overlay's files and
// those removed while open: the copy's against the game's, or where only
// the hand-written run changed them, the game's against a copy it makes at
// its first change. Bytes of civ3/state/shadow_known.cpp's table are known
// differences. So are two kinds of bytes that differ where the two runs
// call their callees at other depths, as a hand-written function may
// (tools/tester/README.md, "Stubs, callbacks and the call log"): a dword
// that holds in both a pointer into the stack below the entry esp, the
// frames of the call and its callees, dead once it returns, at a place
// where nothing reads it as a pointer (shadow_known.cpp's frame places with
// their readers, the heaps' free blocks, and the places their writers note,
// civ3::frame_pointer_left), anywhere else it differs; and the bytes
// that both runs copied from stack that nothing set (an empty class's
// allocator, a record's padding, a date's text past its end:
// docs/re/stack.md, "What the reads change"), which each notes as it copies
// them, with what it copied (civ3::dead_stack_copied,
// tools/tester/data/dead-copies.toml's stores). Its frame sets give the
// original's run what the rewrite of a departure takes a dword of its dead
// frame to hold. Its apart table's
// functions, whose originals cannot run on what the hand-written functions
// keep, `all` leaves out and the report lists with why; naming one is
// refused.
//
// Each call's inputs also go to the ranges record, with CIV3R_RANGES
// (civ3/state/value_hash.cpp).
//
// CIV3R_SHADOW_LOG=<file> takes the report (else the log): a line per call
// that does not compare the same, and a summary by function at exit, which
// counts the calls that compare the same, the same but for known
// differences, that differ, whose original's run did not finish within
// CIV3R_SHADOW_TIMEOUT=<ms> (default 60000) of its processor time
// (wait_for), whose original's run crashed and that were still running when
// the process ended (a session's quit in the middle of one), of how many
// calls, with the longest run of the original. Of a function's calls, the first
// CIV3R_SHADOW_DENSE=<n> are compared, then those whose indexes grow by
// CIV3R_SHADOW_GROWTH=<x> times (1.5) each, so that a session's whole
// length is looked at, CIV3R_SHADOW_LIMIT=<n> (1000) at most. The dense
// calls are 16 by default, whether the run names its functions or is `all`:
// a fork takes milliseconds, and a function called millions of times in a
// session would otherwise make a run that names it take hours under the
// machine's lock; at 16 and 1.5, a function's compared calls in a session
// grow with the logarithm of its calls, 57 for 200 million. A larger
// CIV3R_SHADOW_DENSE asks for more. The choice depends on the calls alone,
// so a session compares the same calls each time. A shadowed call in the hand-written run of another is compared too.

#include "shadow_known.h"

#include "civ3/guest/call_guard.h"
#include "civ3/guest/shadow_run.h"
#include "platform/clock.h"
#include "platform/host/display.h"
#include "platform/host/gdi.h"
#include "hle/hle.h"
#include "platform/host/sound.h"
#include "platform/host/user.h"
#include "platform/file.h"
#include "platform/stream.h"
#include "platform/vfs.h"
#include "rc/guest.h"
#include "platform/log.h"
#include "rc/runtime.h"

#include <SDL3/SDL.h>

#include <dirent.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/uio.h>
#include <sys/wait.h>
#include <unistd.h>
#ifdef __APPLE__
#include <sys/param.h>
#endif

#include <algorithm>
#include <chrono>
#include <iterator>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <new>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

extern const rc::ShadowDesc civ3_originals[];
extern const uint32_t civ3_original_count;
extern const rc::ShadowDesc jgl_originals[];
extern const uint32_t jgl_original_count;
extern const char* const civ3_hand_written[];
extern const uint32_t civ3_hand_written_count;
extern const char* const jgl_hand_written[];
extern const uint32_t jgl_hand_written_count;

namespace civ3::state {
void ranges_call(const char* name, const rc::Cpu& c);
void ranges_hand_written(const char* const* names, uint32_t count);
}

namespace civ3::shadow {

// A shadowed function's calls and how their comparisons went.
struct Counts {
	uint64_t same = 0, known = 0, differ = 0, unfinished = 0, crashed = 0;
	// The calls chosen that have not ended: at the report, those the process
	// ended in (a script's quit while the hand-written run waits for input).
	uint64_t running = 0;
	double longest_ms = 0;
	uint64_t all = 0, next = 0; // the calls so far, and the next of them to compare past the dense ones
	const rc::ShadowDesc* desc = nullptr;
	uint64_t compared() const { return same + known + differ + unfinished + crashed; }
};

namespace {

namespace fs = std::filesystem;

constexpr uint32_t page = 0x1000;

// Why the C runtime's functions on the platform's are left out.
const std::string platform_apart =
	"a C runtime function on the platform's (docs/ARCHITECTURE.md, \"The C runtime's streams\", and jgl/crt.cpp): "
	"its original works on the runtime's own state, the streams' lowio handles and buffers, its lock table, its "
	"exit table and its heap, which the platform keeps instead (of a FILE, the game reads only its end-of-file "
	"flag, its _file and the lock after it, which the adapter keeps), so it fails or crashes on what the "
	"hand-written functions leave; the tester runs the original in its place, and the golden master checks it";
constexpr uint32_t shown_ranges = 8, shown_bytes = 16, shown_files = 8;

// What the copy leaves in the memory it shares with the game: this, then the
// addresses of its compared pages, their bytes, the screen's pixels and the
// description of the host's state (describe_host).
struct Report {
	enum End : uint32_t { returned, jumped, ended };
	uint32_t done = 0; // all of it is written
	End end = returned;
	uint32_t exit_code = 0;
	bool copied = false; // the copy changed files
	rc::Cpu cpu;
	uint64_t pages = 0, text_size = 0;
	uint32_t width = 0, height = 0, pitch = 0;
	const uint32_t* screen = nullptr; // where the copy's pixels are, for the game to read with pagemap
	uint64_t at_offset = 0, bytes_offset = 0, screen_offset = 0, text_offset = 0;
	uint64_t copied_offset = 0, copied_count = 0; // its run's dead_stack_copy bytes
};

// A byte that a run noted with what it held: one it copied from stack
// that nothing set (rc::shadow_dead_copy), or one of a place it left a
// pointer into its frames in (rc::shadow_frame_place).
struct DeadByte {
	enum Kind : uint8_t { copied, place };
	uint32_t at;
	uint8_t value;
	Kind kind;
};
// As much as the guest's memory, its screen and the description need.
constexpr size_t shared_size = (size_t{5} << 30);

// A shadowed call under way in the game.
struct Depth {
	fs::path copy; // the copy's copy of the overlay
	bool wants_before = false; // the copy returned without changing files
	bool hand_changed = false, outside = false;
	std::shared_ptr<const fs::path> before; // the overlay before the hand-written run's first change
	std::vector<DeadByte> dead; // the hand-written run's dead_stack_copy bytes
};

struct State {
	bool ready = false, all = false;
	std::vector<std::string> names;
	uint32_t limit = 1000, timeout_ms = 60000;
	// Which calls of a function are compared (chosen): the first `dense`,
	// then calls spaced out by `growth`, `limit` at most.
	uint64_t dense = 0;
	double growth = 1.5;
	FILE* log = nullptr;
	std::map<std::string, const rc::ShadowDesc*, std::less<>> descs;
	std::map<std::string, Counts, std::less<>> counts;
	// Whether this is the copy, in which callees run as they are.
	bool in_original = false;
	// The memory each depth shares with its copy: a shadowed call in another's
	// hand-written run has its own, as the outer call's report is still to
	// be compared.
	std::vector<void*> shared;
	int capture = -1; // the copy's stdout and stderr
	// Whether pagemap tells which pages each process wrote since the fork
	// (written_pages), so that the copy sends none and the game compares only
	// those, read from the copy as it waits.
	bool pagemap = false;
	std::vector<int> holds; // the game's ends of each depth's `hold`
	// The copies killed once compared, whose memory goes while the game goes
	// on.
	std::vector<pid_t> dying;
	int alive = -1, hold = -1; // the copy's: done, and the game's end of its compare
	fs::path overlay, scratch;
	std::vector<Depth> depths;
	// The copy's.
	Report* report = nullptr;
	size_t copy_depth = 0;
	bool copied = false;
	std::vector<DeadByte> dead;
	uint64_t befores = 0;
	std::vector<uint32_t> page_addresses, copied_screen;
	uint64_t pages_made_at = ~uint64_t{0};
};

// Native exit reports after the game's statics; its owner must predate them.
State g_state;
State& state() { return g_state; }

std::string hex(uint32_t v) {
	char b[16];
	std::snprintf(b, sizeof b, "%08x", v);
	return b;
}

void say(const std::string& line) {
	State& s = state();
	if (s.log) {
		std::fputs((line + "\n").c_str(), s.log);
		std::fflush(s.log);
	} else {
		PLATFORM_INFO("shadow: %s", line.c_str());
	}
}

// ----------------------------------------------------------------- memory

// The pages the game state lives in, in order: the modules' writable
// sections (the exe's and jgl's data), the heaps', VirtualAlloc's
// and the stacks' committed pages. Made again only where the address space
// changed since.
const std::vector<uint32_t>& state_pages() {
	auto& at = state().page_addresses;
	auto& made_at = state().pages_made_at;
	if (rc::vm_changes() == made_at) return at;
	made_at = rc::vm_changes();
	at.clear();
	uint8_t* const m = rc::mem();
	for (const rc::LoadedModule* mod : rc::loaded_modules()) {
		if (!mod->desc) continue;
		const uint32_t pe = mod->base + rc::rd32(m, mod->base + 0x3C);
		uint32_t sec = pe + 24 + rc::rd16(m, pe + 20);
		for (uint16_t i = 0, n = rc::rd16(m, pe + 6); i < n; ++i, sec += 40) {
			constexpr uint32_t writable = 0x80000000; // IMAGE_SCN_MEM_WRITE
			if (!(rc::rd32(m, sec + 36) & writable)) continue;
			const uint32_t from = mod->base + rc::rd32(m, sec + 12), size = (rc::rd32(m, sec + 8) + page - 1) & ~(page - 1);
			for (uint32_t a = from; a < from + size; a += page) at.push_back(a);
		}
	}
	for (const rc::VmRegion& r : rc::vm_regions()) {
		const std::string_view tag(r.tag);
		if (tag != "heap" && tag != "VirtualAlloc" && tag != "stack") continue;
		for (uint32_t off = 0; off < r.size; off += page)
			if (rc::vm_is_committed(r.base + off, page)) at.push_back(r.base + off);
	}
	std::sort(at.begin(), at.end());
	return at;
}

// Whether later code may read the byte at `a`: not in the stack below `top`
// (its frame, the arguments it pops and those no caller reads) but for the
// bytes the function keeps, nor in a dropped library's memory.
bool read_later(const rc::ShadowDesc& d, uint32_t entry_esp, uint32_t top, uint32_t a) {
	for (const rc::LoadedModule* m : rc::loaded_modules()) {
		if (!m->desc) continue;
		for (uint32_t i = 0; i < m->desc->unhashed_count; ++i)
			if (a - m->desc->unhashed[i].addr < m->desc->unhashed[i].size) return false;
	}
	rc::VmRegion stack;
	if (rc::vm_query(entry_esp, &stack) && a >= stack.base && a < top) {
		for (uint32_t i = 0; i < d.frame_count; ++i)
			if (a - (entry_esp + d.frame[i].addr) < d.frame[i].size) return true;
		return false;
	}
	return true;
}

// The known differences' bytes of a call, from its entry's registers.
std::vector<rc::MemRange> known_ranges(const char* name, const rc::Cpu& c) {
	std::vector<rc::MemRange> out;
	for (const Known& k : known()) {
		if (k.vtable || std::strcmp(k.function, name) != 0) continue;
		const uint32_t regs[] = {c.eax, c.ecx, c.edx, c.ebx, c.esp, c.ebp, c.esi, c.edi};
		const uint32_t base = k.base == Reg::none ? 0 : regs[static_cast<size_t>(k.base)];
		out.push_back({base + static_cast<uint32_t>(k.offset), k.size});
	}
	return out;
}

bool in(const std::vector<rc::MemRange>& ranges, uint32_t a) {
	return std::any_of(ranges.begin(), ranges.end(), [a](const rc::MemRange& r) { return a - r.addr < r.size; });
}

// The bits of a register that later code reads, of registers.parse's
// three a register: the low byte, the high byte and the upper half.
uint32_t mask_of(uint32_t parts, int k) {
	const uint32_t p = parts >> (3 * k) & 7;
	return (p & 1 ? 0xFFu : 0) | (p & 2 ? 0xFF00u : 0) | (p & 4 ? 0xFFFF0000u : 0);
}

// What differs.
struct Diff {
	std::string unknown, known;
	bool any() const { return !unknown.empty(); }
};

// Whether the byte at offset k of a page is of a dword that holds, in both
// runs, an address in the stack below the entry esp `low` to `entry_esp`:
// a pointer into the frames of the call and its callees, whose places
// differ where the two call their callees at other depths, and which point
// at dead stack once the call returns.
bool into_dead_frame(const uint8_t* o, const uint8_t* h, uint32_t k, uint32_t low, uint32_t entry_esp) {
	uint32_t a, b;
	std::memcpy(&a, o + (k & ~3u), 4);
	std::memcpy(&b, h + (k & ~3u), 4);
	return a - low < entry_esp - low && b - low < entry_esp - low;
}

// The bytes that each run noted, with what they held: the original's and
// the hand-written run's.
struct Dead {
	using Bytes = std::map<uint32_t, uint8_t>;
	const Bytes& original_copied;
	const Bytes& hand_copied;
	const Bytes& original_places;
	const Bytes& hand_places;
	static bool both(const Bytes& x, const Bytes& y, uint32_t a, uint8_t o, uint8_t h) {
		const auto i = x.find(a), j = y.find(a);
		return i != x.end() && j != y.end() && i->second == o && j->second == h;
	}
	// Whether both runs copied the byte at `a` from dead stack, and it still
	// holds what they copied.
	bool copied(uint32_t a, uint8_t o, uint8_t h) const { return both(original_copied, hand_copied, a, o, h); }
	// Which runs noted the dword at `a` as a place of a pointer into their
	// frames, for the report of one that both did not: "", "the original's",
	// "the hand-written run's" or "both runs'" (holding other values).
	std::string noted_by(uint32_t a) const {
		const bool o = original_places.count(a), h = hand_places.count(a);
		return o && h ? "both runs'" : o ? "the original's" : h ? "the hand-written run's" : "";
	}
	// Whether both runs left the dword at `a` as a place of a pointer into
	// their frames, which it still is.
	bool placed(uint32_t a, const uint8_t* o, const uint8_t* h) const {
		for (uint32_t i = 0; i < 4; ++i)
			if (!both(original_places, hand_places, a + i, o[i], h[i])) return false;
		return true;
	}
};

// The heaps' free blocks, or with `used` those in use, read once a compare
// needs them.
class FreeBlocks {
public:
	explicit FreeBlocks(bool used = false) : used_(used) {}

	bool has(uint32_t a, uint32_t size) {
		const auto* b = of(a);
		return b && a + size - b->first <= b->second;
	}

	// The block that holds `a`, or null.
	const std::pair<uint32_t, uint32_t>* of(uint32_t a) {
		if (!read_) {
			blocks_ = platform::host::heap_free_blocks(used_);
			read_ = true;
		}
		auto it = std::upper_bound(blocks_.begin(), blocks_.end(), std::pair{a, ~0u});
		if (it == blocks_.begin()) return nullptr;
		--it;
		return a - it->first < it->second ? &*it : nullptr;
	}

private:
	bool used_;
	bool read_ = false;
	std::vector<std::pair<uint32_t, uint32_t>> blocks_;
};

// Where a byte that the report can't place is: the heap allocation that
// holds it, its offset in it and the allocation's first dword (an object's
// vtable, where it is one), to find its writer by.
std::string where_in_heap(uint32_t a, FreeBlocks& used) {
	const auto* b = used.of(a);
	if (!b) return "";
	const auto dwords = [&](uint32_t from, uint32_t n) {
		std::string out;
		for (uint32_t i = 0; i < n && from + 4 * i + 4 <= b->first + b->second; ++i)
			out += (i ? " " : "") + hex(rc::rd32(rc::mem(), from + 4 * i));
		return out;
	};
	const uint32_t around = std::max(b->first, (a & ~3u) - 0x10);
	return " (in a heap allocation at " + hex(b->first) + " of " + hex(b->second) + " bytes, at +" +
	       hex(a - b->first) + "; its first dwords " + dwords(b->first, 6) + "; from +" + hex(around - b->first) +
	       " " + dwords(around, 9) + ")";
}

// Where a dword at `a` may hold, in both runs, a pointer into the call's
// dead frames (into_dead_frame): the places of shadow_known.cpp's table,
// the heaps' free blocks and the places both runs noted; its reason, or
// null for another place, where it differs.
const char* frame_place(uint32_t a, const uint8_t* o, const uint8_t* h, const Dead& dead, FreeBlocks& free) {
	if (const FramePlace* p = frame_place_of(a, rc::mem())) return p->reason;
	if (free.has(a, 4)) return "a free block of the heap";
	if (dead.placed(a, o, h)) return "a place its writer noted";
	return nullptr;
}

// The runs of bytes in which a page differs, the original's `o` and the
// hand-written run's `h`, into the report part of known or other bytes.
void page_diff(const rc::ShadowDesc& d, uint32_t entry_esp, uint32_t top, uint32_t stack_low,
               const std::vector<rc::MemRange>& known_bytes, const Dead& dead, FreeBlocks& free, FreeBlocks& used, uint32_t at,
               const uint8_t* o, const uint8_t* h, uint32_t& runs, uint32_t& bytes, Diff& out) {
	enum Why { other, listed, dead_frame, unplaced_frame, dead_stack };
	const auto why = [&](uint32_t k) {
		if (in(known_bytes, at + k) || known_field(d.name, at + k, rc::mem())) return listed;
		// Before the frame test: what both copied from dead stack may itself
		// be a stale pointer into it (a date's text past its end).
		if (dead.copied(at + k, o[k], h[k])) return dead_stack;
		if (into_dead_frame(o, h, k, stack_low, entry_esp)) {
			const uint32_t dword = k & ~3u;
			return frame_place(at + dword, o + dword, h + dword, dead, free) ? dead_frame : unplaced_frame;
		}
		return other;
	};
	for (uint32_t k = 0; k < page;) {
		const uint32_t a = at + k;
		if (o[k] == h[k] || !read_later(d, entry_esp, top, a)) {
			++k;
			continue;
		}
		const Why w = why(k);
		uint32_t n = 0;
		while (k + n < page && o[k + n] != h[k + n] && read_later(d, entry_esp, top, a + n) && why(k + n) == w) ++n;
		const bool differs = w == other || w == unplaced_frame;
		std::string& to = differs ? out.unknown : out.known;
		if (differs) bytes += n;
		if (!differs || runs++ < shown_ranges) {
			to += " [" + hex(a) + "+" + std::to_string(n) + "]";
			if (w == dead_frame) {
				// The place's reason up to its first comma, to tell them apart.
				const std::string why_known = frame_place(a & ~3u, o + (k & ~3u), h + (k & ~3u), dead, free);
				to += " into the dead frame, at " + why_known.substr(0, why_known.find(','));
			}
			if (w == unplaced_frame) {
				to += " into the dead frame, at no place known for it" + where_in_heap(a, used);
				if (const std::string by = dead.noted_by(a & ~3u); !by.empty()) to += ", noted by " + by + " writer only";
			}
			if (w == dead_stack) to += " copied from dead stack";
			to += " original";
			for (uint32_t j = 0; j < std::min(n, shown_bytes); ++j) to += " " + hex(o[k + j]).substr(6);
			to += " hand-written";
			for (uint32_t j = 0; j < std::min(n, shown_bytes); ++j) to += " " + hex(h[k + j]).substr(6);
		}
		k += n;
	}
}

#ifdef __linux__
// Which of the pages at the host addresses `at` (in order) a process (its
// pagemap, `path`) may have written since the fork, which shares every
// page: those it maps alone, as a write copies the page, and those swapped
// out, of which pagemap cannot tell.
std::vector<bool> written_pages(const std::string& path, const std::vector<uintptr_t>& at) {
	const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
	if (fd < 0) platform::fatal("shadow: cannot read %s: %s", path.c_str(), std::strerror(errno));
	constexpr uint64_t present = 1ull << 63, swapped = 1ull << 62, exclusive = 1ull << 56;
	const uintptr_t host_page = static_cast<uintptr_t>(sysconf(_SC_PAGESIZE));
	std::vector<bool> out(at.size());
	std::vector<uint64_t> entries;
	for (size_t i = 0; i < at.size();) {
		// The entries of a run of nearby pages in one read.
		const uintptr_t first = at[i] / host_page;
		size_t k = i + 1;
		while (k < at.size() && at[k] / host_page - at[k - 1] / host_page <= 1) ++k;
		entries.resize(at[k - 1] / host_page - first + 1);
		const ssize_t want = static_cast<ssize_t>(8 * entries.size());
		if (pread(fd, entries.data(), static_cast<size_t>(want), static_cast<off_t>(8 * first)) != want)
			platform::fatal("shadow: cannot read %s", path.c_str());
		for (; i < k; ++i) {
			const uint64_t e = entries[at[i] / host_page - first];
			out[i] = (e & present && e & exclusive) || e & swapped;
		}
	}
	::close(fd);
	return out;
}

std::vector<uintptr_t> host_addresses(const uint32_t* at, size_t n) {
	std::vector<uintptr_t> out(n);
	for (size_t i = 0; i < n; ++i) out[i] = reinterpret_cast<uintptr_t>(rc::mem() + at[i]);
	return out;
}

std::string pagemap_of(pid_t pid) { return "/proc/" + std::to_string(pid) + "/pagemap"; }

void read_copy(pid_t pid, void* to, const void* from, size_t n) {
	const iovec local{to, n}, remote{const_cast<void*>(from), n};
	if (process_vm_readv(pid, &local, 1, &remote, 1, 0) != static_cast<ssize_t>(n))
		platform::fatal("shadow: cannot read the original's copy: %s", std::strerror(errno));
}

// Whether written_pages tells which pages the processes wrote, on this
// kernel: a fork of three written pages, each process writing one more.
bool pagemap_works() {
	const size_t host_page = static_cast<size_t>(sysconf(_SC_PAGESIZE));
	auto* m = static_cast<uint8_t*>(mmap(nullptr, 3 * host_page, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));
	if (m == MAP_FAILED) return false;
	std::memset(m, 1, 3 * host_page);
	int done[2], wait[2];
	if (pipe(done) != 0 || pipe(wait) != 0) platform::fatal("shadow: cannot make a pipe: %s", std::strerror(errno));
	const pid_t pid = fork();
	if (pid < 0) platform::fatal("shadow: cannot fork: %s", std::strerror(errno));
	char b = 0;
	if (pid == 0) {
		m[host_page] = 2;
		if (write(done[1], &b, 1) == 1) (void)!read(wait[0], &b, 1);
		std::_Exit(0);
	}
	const bool ran = read(done[0], &b, 1) == 1;
	m[2 * host_page] = 3;
	const auto bits = [&](const std::string& path) {
		std::vector<bool> out;
		const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
		uint64_t e[3];
		const off_t at = static_cast<off_t>(8 * (reinterpret_cast<uintptr_t>(m) / host_page));
		if (fd >= 0 && pread(fd, e, sizeof e, at) == sizeof e)
			for (const uint64_t x : e) out.push_back(x >> 63 && x >> 56 & 1);
		if (fd >= 0) ::close(fd);
		return out;
	};
	const std::vector<bool> game = bits("/proc/self/pagemap"), copy = bits("/proc/" + std::to_string(pid) + "/pagemap");
	uint8_t seen = 0;
	const iovec local{&seen, 1}, remote{m + host_page, 1};
	const bool readable = process_vm_readv(pid, &local, 1, &remote, 1, 0) == 1 && seen == 2;
	kill(pid, SIGKILL);
	waitpid(pid, nullptr, 0);
	for (const int fd : {done[0], done[1], wait[0], wait[1]}) ::close(fd);
	munmap(m, 3 * host_page);
	// A page either wrote is the other's alone too.
	return ran && readable && game.size() == 3 && copy.size() == 3 && !game[0] && game[2] && !copy[0] && copy[1];
}
#endif

// What differs between the copy's memory and registers (`r`) and the game's
// (`h`). The copy's pages are in the report, or with pagemap, only those
// that either wrote are compared, read from the copy (`pid`).
Diff compare_state(const rc::ShadowDesc& d, uint32_t entry_esp, const std::vector<rc::MemRange>& known_bytes,
                   const std::vector<DeadByte>& hand_dead, const Report& r, const rc::Cpu& h, bool registers,
                   [[maybe_unused]] pid_t pid) {
	Diff out;
	const auto* base = reinterpret_cast<const uint8_t*>(&r);
	// What each run's noted bytes hold last, by kind.
	Dead::Bytes noted[2][2];
	const auto* copied = reinterpret_cast<const DeadByte*>(base + r.copied_offset);
	for (uint64_t i = 0; i < r.copied_count; ++i) noted[0][copied[i].kind][copied[i].at] = copied[i].value;
	for (const DeadByte& b : hand_dead) noted[1][b.kind][b.at] = b.value;
	const Dead dead{noted[0][DeadByte::copied], noted[1][DeadByte::copied], noted[0][DeadByte::place],
	                noted[1][DeadByte::place]};
	FreeBlocks free, used(true);
	const auto* at = reinterpret_cast<const uint32_t*>(base + r.at_offset);
	const rc::Cpu& o = r.cpu;
	// What the call pops, and the arguments no caller reads after it.
	const uint32_t top = std::max({h.esp, o.esp, entry_esp + 4 + d.dead_args});
	rc::VmRegion stack;
	const uint32_t stack_low = rc::vm_query(entry_esp, &stack) ? stack.base : entry_esp;
	const std::vector<uint32_t>& mine = state_pages();
	std::vector<bool> copy_wrote, game_wrote;
#ifdef __linux__
	if (state().pagemap) {
		copy_wrote = written_pages(pagemap_of(pid), host_addresses(at, r.pages));
		game_wrote = written_pages("/proc/self/pagemap", host_addresses(mine.data(), mine.size()));
	}
#endif
	uint8_t theirs[page];
	uint32_t runs = 0, differing = 0, only_original = 0, only_hand = 0;
	size_t i = 0, j = 0;
	while (i < r.pages || j < mine.size()) {
		if (j == mine.size() || (i < r.pages && at[i] < mine[j])) {
			++only_original;
			++i;
		} else if (i == r.pages || mine[j] < at[i]) {
			++only_hand;
			++j;
		} else {
			const uint8_t* x = base + r.bytes_offset + i * page;
#ifdef __linux__
			if (state().pagemap) {
				if (!copy_wrote[i] && !game_wrote[j]) {
					++i;
					++j;
					continue;
				}
				read_copy(pid, theirs, rc::mem() + at[i], page);
				x = theirs;
			}
#endif
			const uint8_t* y = rc::mem() + mine[j];
			if (std::memcmp(x, y, page) != 0) page_diff(d, entry_esp, top, stack_low, known_bytes, dead, free, used, mine[j], x, y, runs, differing, out);
			++i;
			++j;
		}
	}
	if (differing) out.unknown = " " + std::to_string(differing) + " bytes in " + std::to_string(runs) + " runs:" + out.unknown;
	if (only_original || only_hand)
		out.unknown += " " + std::to_string(only_original) + " pages only the original's, " + std::to_string(only_hand) +
		               " only the hand-written function's";
	if (!registers) return out;
	const auto reg = [&](const char* what, uint32_t a, uint32_t b, uint32_t mask) {
		if ((a & mask) != (b & mask))
			out.unknown += std::string(" ") + what + " original " + hex(b & mask) + " hand-written " + hex(a & mask);
	};
	reg("esp", h.esp, o.esp, ~0u);
	reg("ebx", h.ebx, o.ebx, ~0u);
	reg("ebp", h.ebp, o.ebp, ~0u);
	reg("esi", h.esi, o.esi, ~0u);
	reg("edi", h.edi, o.edi, ~0u);
	switch (d.returns) {
	case rc::ShadowReturns::al: reg("al", h.eax, o.eax, 0xFF); break;
	case rc::ShadowReturns::ax: reg("ax", h.eax, o.eax, 0xFFFF); break;
	case rc::ShadowReturns::eax: reg("eax", h.eax, o.eax, ~0u); break;
	case rc::ShadowReturns::edx_eax:
		reg("eax", h.eax, o.eax, ~0u);
		reg("edx", h.edx, o.edx, ~0u);
		break;
	case rc::ShadowReturns::st0:
		if (h.fpu.top != o.fpu.top) out.unknown += " the x87 stack's top";
		else if (std::memcmp(&h.fpu.st[h.fpu.top & 7], &o.fpu.st[o.fpu.top & 7], sizeof h.fpu.st[0]) != 0)
			out.unknown += " st0";
		break;
	case rc::ShadowReturns::none: break;
	}
	reg("kept eax", h.eax, o.eax, mask_of(d.keeps_registers, 0));
	reg("kept ecx", h.ecx, o.ecx, mask_of(d.keeps_registers, 1));
	reg("kept edx", h.edx, o.edx, mask_of(d.keeps_registers, 2));
	return out;
}

// What differs between the copy's screen and the game's.
std::string compare_screen(const Report& r, [[maybe_unused]] pid_t pid) {
	const platform::host::display::Mode mode = platform::host::display::current_mode();
	if (mode.width != r.width || mode.height != r.height)
		return " the screen: original " + std::to_string(r.width) + "x" + std::to_string(r.height) + ", hand-written " +
		       std::to_string(mode.width) + "x" + std::to_string(mode.height);
	const auto* o = reinterpret_cast<const uint32_t*>(reinterpret_cast<const uint8_t*>(&r) + r.screen_offset);
#ifdef __linux__
	// The copy's pixels, where either process drew since the fork, and the
	// game's elsewhere: with pagemap, they are not in the report.
	auto& theirs = state().copied_screen;
	if (state().pagemap) {
		const uint32_t* mine = platform::host::display::screen();
		const size_t bytes = size_t{4} * r.pitch * r.height;
		theirs.resize(bytes / 4);
		if (r.screen != mine || r.pitch != platform::host::display::screen_pitch()) {
			read_copy(pid, theirs.data(), r.screen, bytes);
		} else {
			const uintptr_t host_page = static_cast<uintptr_t>(sysconf(_SC_PAGESIZE));
			const auto from = reinterpret_cast<uintptr_t>(mine), to = from + bytes;
			std::vector<uintptr_t> pages;
			for (uintptr_t a = from & ~(host_page - 1); a < to; a += host_page) pages.push_back(a);
			const std::vector<bool> copy_drew = written_pages(pagemap_of(pid), pages), game_drew = written_pages("/proc/self/pagemap", pages);
			if (std::none_of(copy_drew.begin(), copy_drew.end(), [](bool b) { return b; }) &&
			    std::none_of(game_drew.begin(), game_drew.end(), [](bool b) { return b; }))
				return {};
			std::memcpy(theirs.data(), mine, bytes);
			for (size_t i = 0; i < pages.size(); ++i) {
				if (!copy_drew[i] && !game_drew[i]) continue;
				const uintptr_t a = std::max(pages[i], from), b = std::min(pages[i] + host_page, to);
				read_copy(pid, reinterpret_cast<uint8_t*>(theirs.data()) + (a - from), reinterpret_cast<const void*>(a), b - a);
			}
		}
		o = theirs.data();
	}
#endif
	const uint32_t pitch = state().pagemap ? r.pitch : r.width;
	uint64_t n = 0;
	uint32_t x0 = UINT32_MAX, y0 = UINT32_MAX, x1 = 0, y1 = 0;
	for (uint32_t y = 0; y < r.height; ++y) {
		const uint32_t* h = platform::host::display::screen() + static_cast<size_t>(y) * platform::host::display::screen_pitch();
		const uint32_t* row = o + static_cast<size_t>(y) * pitch;
		if (std::memcmp(row, h, r.width * 4) == 0) continue;
		for (uint32_t x = 0; x < r.width; ++x) {
			if (row[x] == h[x]) continue;
			++n;
			x0 = std::min(x0, x);
			x1 = std::max(x1, x);
			y0 = std::min(y0, y);
			y1 = y;
		}
	}
	if (!n) return {};
	return " the screen: " + std::to_string(n) + " pixels in (" + std::to_string(x0) + "," + std::to_string(y0) +
	       ")-(" + std::to_string(x1) + "," + std::to_string(y1) + ")";
}

// What the HLE and the platform hold of the game's state outside guest
// memory, a line per item: the open files, streams and searches, the files the
// overlay hides, USER32's windows, messages and timers, GDI's objects and
// the sound engine's.
std::string describe_host() {
	std::string out = platform::file::describe() + platform::stream::describe();
	for (const std::string& w : platform::vfs::whiteouts()) out += "hidden " + w + "\n";
	return out + platform::host::user::describe() + platform::host::gdi::describe() + platform::host::snd::describe();
}

// The lines of only one of the two descriptions.
std::string compare_host(const std::string& original, const std::string& hand) {
	if (original == hand) return {};
	const auto lines = [](const std::string& text) {
		std::multiset<std::string> out;
		for (size_t at = 0, nl; at < text.size(); at = nl + 1) {
			nl = text.find('\n', at);
			out.insert(text.substr(at, nl - at));
		}
		return out;
	};
	const std::multiset<std::string> o = lines(original), h = lines(hand);
	std::vector<std::string> only_o, only_h;
	std::set_difference(o.begin(), o.end(), h.begin(), h.end(), std::back_inserter(only_o));
	std::set_difference(h.begin(), h.end(), o.begin(), o.end(), std::back_inserter(only_h));
	std::string out;
	for (size_t i = 0; i < only_o.size() && i < shown_files; ++i) out += " " + only_o[i] + ";";
	if (!only_o.empty()) out = " the original's" + out;
	if (!only_h.empty()) out += " the hand-written function's";
	for (size_t i = 0; i < only_h.size() && i < shown_files; ++i) out += " " + only_h[i] + ";";
	return out.empty() ? out : " the host's state:" + out;
}

// ------------------------------------------------------------------ files

// The descriptors open in this process.
std::vector<int> open_descriptors() {
	std::vector<int> out;
#ifdef __APPLE__
	for (int fd = 0, n = getdtablesize(); fd < n; ++fd)
		if (fcntl(fd, F_GETFD) != -1) out.push_back(fd);
#else
	DIR* dir = opendir("/proc/self/fd");
	if (!dir) platform::fatal("shadow: cannot list /proc/self/fd: %s", std::strerror(errno));
	while (const dirent* e = readdir(dir)) {
		const int fd = std::atoi(e->d_name);
		if (e->d_name[0] != '.' && fd != dirfd(dir)) out.push_back(fd);
	}
	closedir(dir);
#endif
	return out;
}

// Where an open file is on the host, if anywhere.
std::string path_of(int fd) {
#ifdef __APPLE__
	char buf[MAXPATHLEN];
	return fcntl(fd, F_GETPATH, buf) == 0 ? buf : "";
#else
	std::error_code ec;
	return fs::read_symlink("/proc/self/fd/" + std::to_string(fd), ec).string();
#endif
}

// Gives `fd` a description of its own of `path`, as it was opened, at its
// position.
void reopen(int fd, const std::string& path) {
	const int flags = fcntl(fd, F_GETFL) & ~(O_CREAT | O_EXCL | O_TRUNC);
	const int keep = fcntl(fd, F_GETFD);
	const off_t at = lseek(fd, 0, SEEK_CUR);
	const int fresh = ::open(path.c_str(), flags);
	if (fresh < 0) platform::fatal("shadow: cannot open %s again: %s", path.c_str(), std::strerror(errno));
	if (at >= 0) lseek(fresh, at, SEEK_SET);
	if (dup2(fresh, fd) < 0) platform::fatal("shadow: cannot put back descriptor %d: %s", fd, std::strerror(errno));
	fcntl(fd, F_SETFD, keep);
	::close(fresh);
}

// The guest's open files that no folder holds any more (a temporary file
// removed while open), whose bytes are the files' state as much as the
// overlay's are. Kept beside a copy of the overlay, by handle.
bool removed(int fd) {
	struct stat st;
	return fstat(fd, &st) == 0 && st.st_nlink == 0;
}

fs::path removed_dir(const fs::path& tree) { return tree.string() + ".open"; }

void copy_open(int fd, const fs::path& to) {
	std::ofstream out(to, std::ios::binary);
	char buf[1 << 16];
	off_t at = 0;
	for (ssize_t n; (n = pread(fd, buf, sizeof buf, at)) > 0; at += n) out.write(buf, n);
	if (!out) platform::fatal("shadow: cannot copy an open file to %s", to.c_str());
}

// A copy of its own of such a file, whose bytes the game's runs would
// otherwise share.
void own_copy(int fd) {
	const fs::path own = state().scratch / ("own-" + std::to_string(fd));
	copy_open(fd, own);
	reopen(fd, own.string());
	fs::remove(own);
}

void keep_removed(const fs::path& tree) {
	const fs::path dir = removed_dir(tree);
	fs::create_directories(dir);
	for (const auto& [h, fd] : platform::file::descriptors())
		if (removed(fd)) copy_open(fd, dir / hex(h));
}

// The copy's files: a description of its own of each regular file, whose
// position the game's runs then do not share, a copy of its own of each of
// the guest's removed files, and nothing for the outputs, the files open for
// writing that are not the guest's.
void detach_files(const std::vector<int>& mine) {
	const auto guests = platform::file::descriptors();
	for (const int fd : open_descriptors()) {
		struct stat st;
		if (fd <= STDERR_FILENO || std::find(mine.begin(), mine.end(), fd) != mine.end() || fstat(fd, &st) != 0 ||
		    !S_ISREG(st.st_mode))
			continue;
		const bool guest = std::any_of(guests.begin(), guests.end(), [fd](const auto& g) { return g.second == fd; });
		if (!guest && (fcntl(fd, F_GETFL) & O_ACCMODE) != O_RDONLY) {
			reopen(fd, "/dev/null");
			continue;
		}
		if (guest && removed(fd)) {
			own_copy(fd);
			continue;
		}
#ifdef __APPLE__
		reopen(fd, path_of(fd));
#else
		reopen(fd, "/proc/self/fd/" + std::to_string(fd));
#endif
	}
}

// Sets `to`'s access and modification times to `from`'s.
void keep_times(const fs::path& from, const fs::path& to) {
	struct stat st;
	if (::stat(from.c_str(), &st) != 0) platform::fatal("shadow: cannot stat %s", from.c_str());
#ifdef __APPLE__
	const timespec times[2] = {st.st_atimespec, st.st_mtimespec};
#else
	const timespec times[2] = {st.st_atim, st.st_mtim};
#endif
	if (utimensat(AT_FDCWD, to.c_str(), times, 0) != 0) platform::fatal("shadow: cannot set the times of %s", to.c_str());
}

// Copies a folder and all below it with their times, which the guest's
// directory searches read.
void copy_tree(const fs::path& from, const fs::path& to) {
	std::error_code ec;
	fs::create_directories(to, ec);
	std::vector<std::pair<fs::path, fs::path>> dirs{{from, to}};
	for (const fs::directory_entry& e : fs::recursive_directory_iterator(from, ec)) {
		const fs::path dest = to / fs::relative(e.path(), from);
		if (e.is_directory()) {
			fs::create_directory(dest, ec);
			dirs.emplace_back(e.path(), dest);
		} else {
			fs::copy_file(e.path(), dest, ec);
			keep_times(e.path(), dest);
		}
		if (ec) platform::fatal("shadow: cannot copy %s: %s", e.path().c_str(), ec.message().c_str());
	}
	if (ec) platform::fatal("shadow: cannot copy %s: %s", from.c_str(), ec.message().c_str());
	for (auto it = dirs.rbegin(); it != dirs.rend(); ++it) keep_times(it->first, it->second);
}

// The copy's first change of the files the guest sees: from then on it
// changes a copy of the overlay, with its open files of the overlay moved
// there (its removed ones have copies of their own already). A file outside
// the install or open for writing outside the overlay has no copy.
void copy_changing(bool outside) {
	State& s = state();
	if (outside) platform::fatal("shadow: the original changes a file outside the install, which its copy cannot keep");
	if (s.copied) return;
	s.copied = true;
	const fs::path copy = s.depths[s.copy_depth].copy;
	copy_tree(s.overlay, copy);
	const std::string overlay = s.overlay.string() + "/";
	for (const auto& [handle, fd] : platform::file::descriptors()) {
		if (removed(fd)) continue;
		const std::string path = path_of(fd);
		if (path.starts_with(overlay)) reopen(fd, (copy / path.substr(overlay.size())).string());
		else if ((fcntl(fd, F_GETFL) & O_ACCMODE) != O_RDONLY)
			platform::fatal("shadow: the original writes %s, outside the overlay", path.c_str());
	}
	platform::vfs::move_overlay(copy);
}

// The game's changes in a shadowed call: where the copy changed no files, the
// overlay as it was before the hand-written run's first change, to compare.
void game_changing(bool outside) {
	State& s = state();
	std::shared_ptr<const fs::path> before;
	for (Depth& d : s.depths) {
		if (outside) {
			d.outside = true;
			continue;
		}
		d.hand_changed = true;
		if (!d.wants_before || d.before) continue;
		if (!before) {
			const fs::path dir = s.scratch / ("before-" + std::to_string(s.befores++));
			copy_tree(s.overlay, dir);
			keep_removed(dir);
			before.reset(new fs::path(dir), [](const fs::path* p) {
				std::error_code ec;
				fs::remove_all(*p, ec);
				fs::remove_all(removed_dir(*p), ec);
				delete p;
			});
		}
		d.before = before;
	}
}

// The files and folders below a folder, by their paths from it.
std::map<std::string, bool> tree(const fs::path& root) {
	std::map<std::string, bool> out;
	std::error_code ec;
	for (const fs::directory_entry& e : fs::recursive_directory_iterator(root, ec))
		out[fs::relative(e.path(), root).generic_string()] = e.is_directory();
	return out;
}

std::string bytes_of(const fs::path& p) {
	std::ifstream in(p, std::ios::binary);
	return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

// What differs between the files below `original` and `hand`.
std::string compare_trees(const fs::path& original, const fs::path& hand) {
	const std::map<std::string, bool> o = tree(original), h = tree(hand);
	std::string out;
	uint32_t n = 0;
	const auto note = [&](const std::string& what) {
		if (n++ < shown_files) out += " " + what + ";";
	};
	for (const auto& [path, dir] : o) {
		const auto it = h.find(path);
		if (it == h.end()) note(path + " only the original's");
		else if (it->second != dir) note(path + (dir ? " a folder in the original's" : " a folder in the hand-written's"));
		else if (!dir) {
			const std::string x = bytes_of(original / path), y = bytes_of(hand / path);
			if (x == y) continue;
			const size_t at = std::mismatch(x.begin(), x.end(), y.begin(), y.end()).first - x.begin();
			note(path + " original " + std::to_string(x.size()) + " bytes, hand-written " + std::to_string(y.size()) +
			     ", from byte " + std::to_string(at));
		}
	}
	for (const auto& [path, dir] : h)
		if (!o.count(path)) note(path + " only the hand-written function's");
	// The removed open files, by handle.
	std::map<std::string, std::string> kept;
	std::error_code ec;
	for (const fs::directory_entry& e : fs::directory_iterator(removed_dir(original), ec))
		kept[e.path().filename().string()] = bytes_of(e.path());
	for (const auto& [handle, fd] : platform::file::descriptors()) {
		if (!removed(fd)) continue;
		std::string y;
		char buf[1 << 16];
		off_t at = 0;
		for (ssize_t k; (k = pread(fd, buf, sizeof buf, at)) > 0; at += k) y.append(buf, static_cast<size_t>(k));
		const auto it = kept.find(hex(handle));
		if (it == kept.end()) {
			note("the removed file " + hex(handle) + " only the hand-written function's");
			continue;
		}
		const std::string x = std::move(it->second);
		kept.erase(it);
		if (x == y) continue;
		const size_t at_byte = std::mismatch(x.begin(), x.end(), y.begin(), y.end()).first - x.begin();
		note("the removed file " + hex(handle) + " original " + std::to_string(x.size()) + " bytes, hand-written " +
		     std::to_string(y.size()) + ", from byte " + std::to_string(at_byte));
	}
	for (const auto& [handle, bytes] : kept) note("the removed file " + handle + " only the original's");
	if (!n) return {};
	return " the files (" + std::to_string(n) + "):" + out;
}

// --------------------------------------------------------------- the copy

// The copy's end, with what it left.
[[noreturn]] void leave(rc::Cpu& c, Report::End end, uint32_t code) {
	State& s = state();
	Report& r = *s.report;
	r.end = end;
	r.exit_code = code;
	r.copied = s.copied;
	r.cpu = c;
	auto* base = reinterpret_cast<uint8_t*>(&r);
	const auto room = [&](uint64_t from, uint64_t bytes) {
		if (from + bytes > shared_size) platform::fatal("shadow: the copy's state does not fit in its %zu bytes", shared_size);
	};
	const std::vector<uint32_t>& at = state_pages();
	r.pages = at.size();
	r.at_offset = page;
	r.bytes_offset = (r.at_offset + 4 * r.pages + page - 1) & ~uint64_t{page - 1};
	std::memcpy(base + r.at_offset, at.data(), 4 * r.pages);
	const uint64_t sent = s.pagemap ? 0 : r.pages;
	room(r.bytes_offset, uint64_t{page} * sent);
	for (size_t i = 0; i < sent; ++i) std::memcpy(base + r.bytes_offset + i * page, rc::mem() + at[i], page);
	const platform::host::display::Mode mode = platform::host::display::current_mode();
	r.width = mode.width;
	r.height = mode.height;
	r.pitch = platform::host::display::screen_pitch();
	r.screen = platform::host::display::screen();
	r.screen_offset = r.bytes_offset + uint64_t{page} * sent;
	const uint32_t rows = s.pagemap ? 0 : r.height;
	room(r.screen_offset, uint64_t{4} * r.width * rows);
	for (uint32_t y = 0; y < rows; ++y)
		std::memcpy(base + r.screen_offset + uint64_t{4} * r.width * y,
		            platform::host::display::screen() + static_cast<size_t>(y) * platform::host::display::screen_pitch(), 4 * r.width);
	const std::string text = describe_host();
	r.text_offset = r.screen_offset + uint64_t{4} * r.width * rows;
	r.text_size = text.size();
	room(r.text_offset, r.text_size);
	std::memcpy(base + r.text_offset, text.data(), text.size());
	r.copied_offset = (r.text_offset + r.text_size + 7) & ~uint64_t{7};
	r.copied_count = s.dead.size();
	room(r.copied_offset, sizeof(DeadByte) * r.copied_count);
	std::memcpy(base + r.copied_offset, s.dead.data(), sizeof(DeadByte) * r.copied_count);
	if (s.copied) keep_removed(s.depths[s.copy_depth].copy);
	r.done = 1;
	// The game reads the pages it compares from this process, so it stays
	// until the game is done.
	char b = 0;
	if (write(s.alive, &b, 1) == 1) (void)!read(s.hold, &b, 1);
	std::_Exit(0);
}

void copy_ended(uint32_t code) {
	State& s = state();
	s.report->end = Report::ended;
	s.report->exit_code = code;
	s.report->done = 1;
	std::_Exit(0);
}

// The copy: runs the original, then leaves what it left.
[[noreturn]] void be_copy(rc::Cpu& c, const rc::ShadowDesc& d, size_t depth, int alive, int hold) {
	State& s = state();
	s.alive = alive;
	s.hold = hold;
	if (dup2(s.capture, STDOUT_FILENO) < 0 || dup2(s.capture, STDERR_FILENO) < 0) std::_Exit(127);
	// A crash is reported as the copy's; its core would be the session's.
	const rlimit no_core{0, 0};
	setrlimit(RLIMIT_CORE, &no_core);
	detach_files({s.capture, alive, hold});
	rc::enter_shadow_copy(copy_ended);
	// The original's run is the reference: its hand-written callees leave the
	// stack below their calls as they would without the call guard.
	civ3::detail::scribble_width = 0;
	rc::guest_call_scribble = 0;
	platform::vfs::set_change_hook(copy_changing);
	s.in_original = true;
	s.copy_depth = depth;
	s.dead.clear();
	const uint32_t regs[] = {c.eax, c.ecx, c.edx, c.ebx, c.esp, c.ebp, c.esi, c.edi};
	for (const FrameSet& f : frame_sets())
		if (std::strcmp(f.function, d.name) == 0)
			rc::wr32(c.mem, c.esp + static_cast<uint32_t>(f.offset),
			         f.from == Reg::none ? f.value : regs[static_cast<size_t>(f.from)]);
	Report::End end = Report::returned;
	try {
		d.original(c);
	} catch (...) {
		end = Report::jumped;
	}
	leave(c, end, 0);
}

// The memory a depth shares with its copy.
void* shared(size_t depth) {
	State& s = state();
	while (s.shared.size() <= depth) {
		void* m = mmap(nullptr, shared_size, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
		if (m == MAP_FAILED) platform::fatal("shadow: cannot map %zu bytes to share with the original's copy", shared_size);
		s.shared.push_back(m);
	}
	return s.shared[depth];
}

// What the copy said before it crashed: the end of its stderr, as one line,
// without the host backtrace's frames (rc's "  host #<n>" lines), which
// would push the error itself out of the end.
std::string last_words() {
	State& s = state();
	struct stat st;
	if (fstat(s.capture, &st) != 0) return {};
	std::string text(static_cast<size_t>(st.st_size), '\0');
	if (pread(s.capture, text.data(), text.size(), 0) < 0) return {};
	std::string kept;
	for (size_t at = 0; at < text.size();) {
		const size_t end = std::min(text.find('\n', at), text.size());
		const std::string_view line(text.data() + at, end - at);
		if (line.find("  host #") == std::string_view::npos) {
			for (char ch : line)
				if (ch) kept += ch;
			kept += '|';
		}
		at = end + 1;
	}
	return kept.size() > 2048 ? kept.substr(kept.size() - 2048) : kept;
}

// --------------------------------------------------------------- the game

int reap(pid_t pid) {
	int status = 0;
	while (waitpid(pid, &status, 0) < 0)
		if (errno != EINTR) platform::fatal("shadow: cannot wait for the original's copy: %s", std::strerror(errno));
	return status;
}

void reap_dying(bool wait) {
	std::erase_if(state().dying, [wait](pid_t pid) { return waitpid(pid, nullptr, wait ? 0 : WNOHANG) != 0; });
}

void report() {
	State& s = state();
	reap_dying(true);
	if (s.all) {
		for (const Apart& a : apart()) say(std::string("apart ") + a.function + ": " + a.reason);
		say(std::string("apart the functions of overrides.toml's platform = true: ") + platform_apart);
	}
	for (const auto& [name, n] : s.counts) {
		char longest[32];
		std::snprintf(longest, sizeof longest, "%.1f", n.longest_ms);
		say("summary " + name + ": " + std::to_string(n.same) + " same, " + std::to_string(n.known) +
		    " same but for known differences, " + std::to_string(n.differ) + " differ, " + std::to_string(n.unfinished) +
		    " not compared (the original's run did not finish), " + std::to_string(n.crashed) +
		    " where the original's run crashed, " + std::to_string(n.running) +
		    " running as the process ended, of " + std::to_string(n.all) + " calls; the longest original's run " +
		    longest + " ms");
	}
	if (s.log) std::fclose(s.log);
	std::error_code ec;
	fs::remove_all(s.scratch, ec);
}

void setup() {
	State& s = state();
	s.ready = true;
	// What the ranges record was recorded against: every hand-written function,
	// shadowed or not, as each goes through run() and so into the record.
	state::ranges_hand_written(civ3_hand_written, civ3_hand_written_count);
	state::ranges_hand_written(jgl_hand_written, jgl_hand_written_count);
	const char* names = std::getenv("CIV3R_SHADOW");
	if (!names || !*names) return;
	const auto refuse = [](const char* why) {
		std::fprintf(stderr, "CIV3R_SHADOW: %s\n", why);
		std::exit(1);
	};
	if (!platform::vfs::overlay_active()) refuse("needs CIV3R_OVERLAY, so that the original's copy has files to copy");
	if (!platform::clock::deterministic())
		refuse("needs CIV3R_DETERMINISTIC=1, so that both runs see the same time and no other thread");
	const char* video = SDL_GetCurrentVideoDriver();
	if (!video || std::string_view(video) != "offscreen")
		refuse("needs SDL_VIDEO_DRIVER=offscreen, so that the original's copy reaches no window system");
	for (std::string_view rest = names; !rest.empty();) {
		const size_t k = rest.find(',');
		s.names.emplace_back(rest.substr(0, k));
		rest = k == std::string_view::npos ? std::string_view{} : rest.substr(k + 1);
	}
	s.all = std::find(s.names.begin(), s.names.end(), "all") != s.names.end();
	if (const char* limit = std::getenv("CIV3R_SHADOW_LIMIT")) s.limit = static_cast<uint32_t>(std::strtoul(limit, nullptr, 0));
	// Every run thins the calls out (the header), so that its length is
	// bounded however often the functions it names are called.
	s.dense = 16;
	if (const char* dense = std::getenv("CIV3R_SHADOW_DENSE")) s.dense = std::strtoull(dense, nullptr, 0);
	if (const char* growth = std::getenv("CIV3R_SHADOW_GROWTH")) s.growth = std::strtod(growth, nullptr);
	if (const char* t = std::getenv("CIV3R_SHADOW_TIMEOUT")) s.timeout_ms = static_cast<uint32_t>(std::strtoul(t, nullptr, 0));
	if (const char* path = std::getenv("CIV3R_SHADOW_LOG")) {
		if (!(s.log = std::fopen(path, "w"))) PLATFORM_ERROR("CIV3R_SHADOW_LOG: cannot write %s", path);
	}
	// Each module's hand-written functions' originals: the recompiler refuses a
	// name of jgl.dll's that the exe's overrides.toml has too.
	const std::pair<const rc::ShadowDesc*, uint32_t> tables[] = {{civ3_originals, civ3_original_count},
	                                                             {jgl_originals, jgl_original_count}};
	for (const auto& [descs, count] : tables)
		for (uint32_t i = 0; i < count; ++i) {
			const rc::ShadowDesc& d = descs[i];
			if (s.all || std::find(s.names.begin(), s.names.end(), d.name) != s.names.end()) s.descs[d.name] = &d;
		}
	for (const std::string& n : s.names)
		if (n != "all" && !s.descs.count(n)) PLATFORM_ERROR("CIV3R_SHADOW: %s is not a hand-written function", n.c_str());
	for (const Apart& a : apart()) {
		if (!s.all && s.descs.count(a.function))
			refuse((std::string(a.function) + " cannot be compared alone: " + a.reason).c_str());
		s.descs.erase(a.function);
	}
	for (auto it = s.descs.begin(); it != s.descs.end();) {
		if (!it->second->platform) {
			++it;
			continue;
		}
		if (!s.all) refuse((it->first + " cannot be compared alone: " + platform_apart).c_str());
		it = s.descs.erase(it);
	}
	s.overlay = platform::vfs::overlay_dir();
	s.scratch = s.overlay.parent_path() / (s.overlay.filename().string() + ".shadow");
	std::error_code ec;
	fs::remove_all(s.scratch, ec);
	if (!fs::create_directories(s.scratch, ec)) platform::fatal("shadow: cannot make %s", s.scratch.c_str());
#ifdef __APPLE__
	std::string name = (s.scratch / "stderr-XXXXXX").string();
	s.capture = mkstemp(name.data());
	if (s.capture >= 0) unlink(name.c_str());
#else
	s.capture = memfd_create("shadow stderr", MFD_CLOEXEC);
#endif
	if (s.capture < 0) platform::fatal("shadow: cannot make a file for the copy's stderr: %s", std::strerror(errno));
#ifdef __linux__
	s.pagemap = pagemap_works();
	if (!s.pagemap) PLATFORM_WARN("shadow: pagemap does not tell which pages were written; the copy sends all of them");
#endif
	platform::vfs::set_change_hook(game_changing);
	rc::at_process_exit(report);
}

// Whether the call of a function with index `call` (from 0) is compared:
// each of the first `dense`, then those at indexes that grow by `growth`
// times, so that a function's calls are looked at over the whole session
// with few forks; `limit` of them at most.
bool chosen(Counts& n, uint64_t call) {
	const State& s = state();
	if (n.compared() >= s.limit) return false;
	if (call < s.dense) return true;
	if (call < n.next) return false;
	n.next = std::max(call + 1, static_cast<uint64_t>(static_cast<double>(call) * s.growth));
	return true;
}

// How the copy's run went.
enum class Run { finished, unfinished, crashed };

// The processor time a process has had, in ms, where the system tells it
// (Linux), else none.
uint64_t cpu_ms([[maybe_unused]] pid_t pid) {
#ifdef __linux__
	std::ifstream in("/proc/" + std::to_string(pid) + "/stat");
	std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
	// The fields after the name, which ends at the last ')': utime and
	// stime are the 12th and 13th of them.
	const size_t at = text.rfind(')');
	if (at == std::string::npos) return 0;
	std::istringstream fields(text.substr(at + 2));
	std::string skip;
	for (int k = 0; k < 11; ++k) fields >> skip;
	uint64_t user = 0, system = 0;
	fields >> user >> system;
	return (user + system) * 1000 / static_cast<uint64_t>(sysconf(_SC_CLK_TCK));
#else
	return 0;
#endif
}

// Waits for the copy's report, for the timeout at most: the copy writes a
// byte to `alive` once it is done, and its end of it closes as it exits.
// The timeout is of the copy's processor time, where the system tells it,
// which the other sessions that load the machine leave alone, and of ten
// times as long on the clock, for a copy that waits on something forever.
Run wait_for(pid_t pid, int alive, const Report& r, std::string& why) {
	pollfd p{alive, POLLIN, 0};
	const uint64_t limit = state().timeout_ms;
	const auto start = std::chrono::steady_clock::now();
	for (;;) {
		const int ready = poll(&p, 1, 1000);
		if (ready < 0 && errno == EINTR) continue;
		if (ready != 0) break;
		const auto waited = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start);
		const uint64_t used = cpu_ms(pid);
		if ((used ? used : static_cast<uint64_t>(waited.count())) >= limit ||
		    static_cast<uint64_t>(waited.count()) >= 10 * limit) {
			kill(pid, SIGKILL);
			return Run::unfinished;
		}
	}
	char b;
	if (read(alive, &b, 1) == 1 || r.done) return Run::finished;
	const int status = reap(pid);
	why = WIFSIGNALED(status) ? "signal " + std::to_string(WTERMSIG(status))
	                          : "exit code " + std::to_string(WIFEXITED(status) ? WEXITSTATUS(status) : -1);
	why += ": " + last_words();
	return Run::crashed;
}

} // namespace

void run(rc::Cpu& c, Site& site, const char* name, rc::HostFn hand_written) {
	State& s = state();
	if (!s.ready) setup();
	// The ranges record's (civ3/state/value_hash.cpp): every call's inputs,
	// but those of the originals' callees.
	if (!s.in_original) state::ranges_call(name, c);
	if (!site.resolved) {
		site.resolved = true;
		if (const auto it = s.descs.find(std::string_view(name)); it != s.descs.end()) {
			Counts& counts = s.counts[name];
			counts.desc = it->second;
			site.entry = &counts;
		}
	}
	if (!site.entry || s.in_original) {
		hand_written(c);
		return;
	}
	Counts& n = *site.entry;
	const uint64_t call = n.all++;
	if (!chosen(n, call)) {
		hand_written(c);
		return;
	}
	const rc::ShadowDesc& d = *n.desc;
	const uint32_t entry_esp = c.esp;
	++n.running;
	const std::vector<rc::MemRange> known_bytes = known_ranges(name, c);
	const size_t depth = s.depths.size();
	s.depths.emplace_back().copy = s.scratch / ("copy-" + std::to_string(depth));
	std::error_code ec;
	fs::remove_all(s.depths[depth].copy, ec);
	fs::remove_all(removed_dir(s.depths[depth].copy), ec);
	Report& r = *new (shared(depth)) Report{};
	s.report = &r;
	if (ftruncate(s.capture, 0) != 0 || lseek(s.capture, 0, SEEK_SET) != 0) platform::fatal("shadow: cannot empty the copy's stderr");
	reap_dying(false);
	int alive[2], hold[2];
	if (pipe(alive) != 0 || pipe(hold) != 0) platform::fatal("shadow: cannot make a pipe: %s", std::strerror(errno));
	s.holds.push_back(hold[1]);
	std::fflush(nullptr);
	const auto start = std::chrono::steady_clock::now();
	const pid_t pid = fork();
	if (pid < 0) platform::fatal("shadow: cannot fork: %s", std::strerror(errno));
	if (pid == 0) {
		// The copy ends when the game does, should it end first.
		for (const int fd : s.holds) ::close(fd);
		::close(alive[0]);
		be_copy(c, d, depth, alive[1], hold[0]);
	}
	::close(alive[1]);
	::close(hold[0]);
	std::string why;
	const Run ran = wait_for(pid, alive[0], r, why);
	::close(alive[0]);
	n.longest_ms = std::max(n.longest_ms, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
	s.depths[depth].wants_before = ran == Run::finished && !r.copied;

	std::exception_ptr jumped;
	try {
		hand_written(c);
	} catch (...) {
		jumped = std::current_exception();
	}

	const std::string head = std::string(name) + " #" + std::to_string(call) + " at entry esp " + hex(entry_esp) + ": ";
	if (ran == Run::unfinished) {
		++n.unfinished;
		say(head + "not compared, the original's run did not finish in " + std::to_string(s.timeout_ms) + " ms of its time");
	} else if (ran == Run::crashed) {
		++n.crashed;
		say(head + "the original's run crashed (" + why + ")");
	} else {
		Depth& dp = s.depths[depth];
		std::string other;
		const bool hand_ended = jumped != nullptr;
		if (r.end == Report::ended) other += " the original ended the process (code " + std::to_string(r.exit_code) + ")";
		else if ((r.end == Report::jumped) != hand_ended)
			other += hand_ended ? " the hand-written function left by a jump past its caller, the original returned"
			                    : " the original left by a jump past its caller, the hand-written function returned";
		Diff diff;
		if (r.end != Report::ended) {
			diff = compare_state(d, entry_esp, known_bytes, dp.dead, r, c, r.end == Report::returned && !hand_ended, pid);
			other += compare_screen(r, pid);
			other += compare_host(std::string(reinterpret_cast<const char*>(&r) + r.text_offset, r.text_size), describe_host());
			if (r.copied) other += compare_trees(dp.copy, s.overlay);
			else if (dp.hand_changed) other += compare_trees(*dp.before, s.overlay);
		}
		if (diff.any() || !other.empty()) {
			++n.differ;
			say(head + "differs:" + diff.unknown + other + (diff.known.empty() ? "" : "; known:" + diff.known));
		} else if (!diff.known.empty()) {
			++n.known;
			say(head + "same but for known differences:" + diff.known);
		} else {
			++n.same;
		}
	}
	if (s.depths[depth].outside) say(head + "the hand-written run changed files outside the install, which are not compared");
	if (ran != Run::crashed) {
		kill(pid, SIGKILL);
		s.dying.push_back(pid);
	}
	::close(hold[1]);
	s.holds.pop_back();
	fs::remove_all(s.depths[depth].copy, ec);
	fs::remove_all(removed_dir(s.depths[depth].copy), ec);
	s.depths.pop_back();
	--n.running;
	if (jumped) std::rethrow_exception(jumped);
}

} // namespace civ3::shadow

namespace civ3::shadow {
namespace {
void note(const uint8_t* mem, uint32_t at, uint32_t size, DeadByte::Kind kind) {
	State& s = state();
	for (uint32_t i = 0; i < size; ++i) {
		const DeadByte b{at + i, mem[at + i], kind};
		if (s.in_original) s.dead.push_back(b);
		else
			for (Depth& d : s.depths) d.dead.push_back(b);
	}
}
} // namespace
} // namespace civ3::shadow

void rc::shadow_dead_copy(const uint8_t* mem, uint32_t at, uint32_t size) {
	civ3::shadow::note(mem, at, size, civ3::shadow::DeadByte::copied);
}

void rc::shadow_frame_place(const uint8_t* mem, uint32_t at) {
	civ3::shadow::note(mem, at, 4, civ3::shadow::DeadByte::place);
}
