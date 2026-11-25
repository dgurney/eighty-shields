// Scripted and interactive input, screenshots and waits for automated testing.
//
// A step is "[<ms>] <command> [args]":
//   shot /tmp/menu.png          save the game screen as PNG
//   pshot /tmp/p.png [w h]      save the presented image (window or w x h pixels)
//   move 300 400                move the mouse (game screen coordinates)
//   click 300 400 [right|middle] click (left by default)
//   mouse down|up 300 400 [right|middle] hold or release a mouse button, for dragging
//   wheel -3                   scroll down three notches (positive: up)
//   focus lost|gained          lose or regain the game's input focus
//   touch down 1 300 400        put a finger (its id: any number) on a touch
//                               screen, move it or lift it (`move`, `up`), as
//                               the iPad's: its gestures (platform/gesture.h)
//   key shift+RETURN            press and release a key (SDL key name, optional
//                               shift+/ctrl+/alt+ modifiers)
//   keydown shift              hold a key across steps; keyup releases it
//   type hello                  type letters and digits
//   hash                        log a hash of the game's memory, one of its
//                               state by value and one of the game screen
//                               (with CIV3R_DETERMINISTIC=1, identical runs
//                               give identical hashes)
//   wait 500                    let 500 ms of game time pass
//   wait idle [timeout]         until the game waits for input (timeout 600000 ms)
//   wait change [timeout]       until the screen differs from the last shot, or
//                               from the screen at the start (60000 ms)
//   wait stable [ms [timeout]]  until the screen has not changed for ms (500;
//                               60000 ms)
//   state                       report what the game is doing
//   net wait <players> [timeout] until the network session has that many
//                               players as this machine's transport knows
//                               them (others' departures noticed), without
//                               the game's time passing (timeout 60000 ms of
//                               the host's time)
//   dialog /tmp/x/Save.SAV      answer the next file dialog with a host path
//                               (the rest of the line), or `dialog cancel`
//                               (platform/dialog.h)
//   quit                        exit
//   cancel                      CIV3R_CONTROL only: end the running wait now
// Steps run one after another from the main thread's message pump. One with a
// time also waits until then (ms since startup); one without runs as soon as
// the step before it is done. Input steps only queue the input: the game
// handles it while a wait runs. A wait that times out fails.
//
// CIV3R_SCRIPT holds ';'-separated steps, or "@<file>" for a file of steps,
// one per line ('#' starts a comment line). A malformed script stops the
// program at startup, and a failed step ends the run with exit code 1.
//
// CIV3R_CONTROL=<path> takes more steps from a Unix socket, one per line, after
// the script's, and answers each when it is done: "ok [result]" or
// "error: <message>". A failed step does not end the run, and `cancel` is
// taken even while a wait runs (the wait fails, and `cancel` answers too).
// In deterministic mode the game stops while no step runs, so that a session
// depends on its steps alone: CIV3R_CONTROL_LOG=<file> records each step that
// ran with the time it started, a script that replays the session exactly.
// There each step also sees only what other machines of a network session
// sent before it began, and ends once what it sent has reached them
// (platform/host/net.h), so that a session of several games stepped in turn
// depends on its steps alone too.

#include "platform/host/autotest.h"
#include "prefix.h"
#include "profile.h"

#include "platform/clock.h"
#include "platform/host/display.h"
#include "platform/host/guest.h"
#include "platform/host/net.h"
#include "platform/host/user.h"
#include "platform/dialog.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <charconv>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fstream>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#ifndef _WIN32
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>
#endif

namespace platform::host::autotest {

namespace {

ValueHash g_value_hash = nullptr;
RandState g_rand_state = nullptr;

constexpr uint64_t kIdleTimeoutMs = 600000, kScreenTimeoutMs = 60000, kStableMs = 500;
// How long a step may wait, in the host's time, for what it sent over the
// network to reach the other machines, and `net wait` for their departures.
constexpr uint64_t kNetTimeoutMs = 60000;
// The game is idle once it has looked for input and found none for kIdleUs,
// without working for more than kBusyGapUs in between, and does not show the
// wait cursor. It animates while it waits (timer messages), but an AI turn
// only pumps other messages, and loading pumps none. During the AI's turn the
// game also waits for input, in the messages it shows on the map for a few
// seconds, but it shows the wait cursor then, and sets the arrow for a popup.
constexpr uint64_t kIdleUs = 500000, kBusyGapUs = 20000;
// Screen waits compare the screen this often, in game time.
constexpr uint64_t kScreenCheckUs = 10000;

enum class Wait { None, Time, Idle, Change, Stable };

struct Step {
	uint64_t profile_start = 0;
	bool timed = false;
	uint64_t at = 0;
	std::string cmd;
	std::string line; // the step without its time, for the log
	std::string text; // shot/pshot path, type text
	int x = 0, y = 0; // move/click position, pshot size (0: window size)
	int button = SDL_BUTTON_LEFT;
	uint64_t finger = 0; // touch: the finger's id
	SDL_Keycode key = SDLK_UNKNOWN;
	SDL_Keymod mod = SDL_KMOD_NONE;
	std::vector<SDL_Keycode> mods; // held down around `key`
	Wait wait = Wait::None;
	uint64_t ms = 0, timeout = 0; // wait: duration (time, stable) and timeout (ms)
	bool control = false;         // from CIV3R_CONTROL, answered there
};
std::deque<Step> g_steps;
size_t g_completed = 0;
SDL_Keymod g_held_mod = SDL_KMOD_NONE;

struct Frame {
	uint32_t width = 0, height = 0;
	std::vector<uint32_t> pixels;
};

// The wait that is running.
struct Active {
	Step st;
	uint64_t start_us = 0;
	Frame frame;             // change: the screen to differ from; stable: the one last seen
	uint64_t since_us = 0;   // stable: when the screen last changed
	uint64_t checked_us = 0; // when the screen was last compared
	uint64_t cancel_ms = 0;  // cancelled: ends this long after the start
};
std::optional<Active> g_active;
Frame g_last_shot;

// The main thread's looks for input that found none: blocking in
// WaitMessage, or polling with PeekMessage.
struct {
	bool waiting = false;           // in WaitMessage
	uint64_t since_us = UINT64_MAX; // start of the current idle stretch, MAX after scripted input
	uint64_t last_us = 0;           // the last look, the end of the last wait, or scripted input
	uint32_t site[4] = {};          // return addresses at the last look, innermost first
} g_idle;

struct {
	std::string path;
	int listener = -1, client = -1;
	std::string input;
	std::chrono::steady_clock::time_point polled;
	FILE* log = nullptr;
} g_ctl;

template <class T> bool to_num(const std::string& s, T& out) {
	const auto [end, ec] = std::from_chars(s.data(), s.data() + s.size(), out);
	return ec == std::errc() && end == s.data() + s.size();
}

// Fills `st` from the words of one step; returns an error message if invalid.
std::string parse(const std::vector<std::string>& words, Step& st) {
	std::vector<std::string> w = words;
	if (!w.empty() && !w[0].empty() && std::isdigit(static_cast<unsigned char>(w[0][0]))) {
		if (!to_num(w[0], st.at)) return "expected \"[<ms>] <command> [args]\"";
		st.timed = true;
		w.erase(w.begin());
	}
	if (w.empty()) return "expected \"[<ms>] <command> [args]\"";
	st.cmd = w[0];
	for (const std::string& s : w) st.line += (st.line.empty() ? "" : " ") + s;
	const std::vector<std::string> a(w.begin() + 1, w.end());
	if (st.cmd == "shot") {
		if (a.size() != 1) return "usage: shot <file.png>";
		st.text = a[0];
	} else if (st.cmd == "pshot") {
		if (a.size() != 1 && a.size() != 3) return "usage: pshot <file.png> [width height]";
		st.text = a[0];
		if (a.size() == 3 && !(to_num(a[1], st.x) && to_num(a[2], st.y) && st.x > 0 && st.y > 0))
			return "pshot: width and height must be positive integers";
	} else if (st.cmd == "mouse") {
		const char* usage = "usage: mouse down|up <x> <y> [left|right|middle]";
		if (a.size() < 3 || a.size() > 4 || (a[0] != "down" && a[0] != "up") ||
		    !to_num(a[1], st.x) || !to_num(a[2], st.y)) return usage;
		st.text = a[0];
		if (a.size() == 4) {
			if (a[3] == "right") st.button = SDL_BUTTON_RIGHT;
			else if (a[3] == "middle") st.button = SDL_BUTTON_MIDDLE;
			else if (a[3] != "left") return usage;
		}
	} else if (st.cmd == "wheel") {
		// A Windows wheel message carries a signed 16-bit delta, 120 per notch.
		if (a.size() != 1 || !to_num(a[0], st.y) || st.y < -273 || st.y > 273)
			return "usage: wheel <notches in -273..273>";
	} else if (st.cmd == "focus") {
		if (a.size() != 1 || (a[0] != "lost" && a[0] != "gained")) return "usage: focus lost|gained";
		st.text = a[0];
	} else if (st.cmd == "move" || st.cmd == "click") {
		const size_t max = st.cmd == "click" ? 3 : 2;
		if (a.size() < 2 || a.size() > max || !to_num(a[0], st.x) || !to_num(a[1], st.y))
			return st.cmd == "click" ? "usage: click <x> <y> [left|right|middle]" : "usage: move <x> <y>";
		if (a.size() == 3) {
			if (a[2] == "right") st.button = SDL_BUTTON_RIGHT;
			else if (a[2] == "middle") st.button = SDL_BUTTON_MIDDLE;
			else if (a[2] != "left") return "click: the button must be left, right or middle";
		}
	} else if (st.cmd == "touch") {
		const char* usage = "usage: touch down|move|up <finger> <x> <y>";
		if (a.size() != 4 || (a[0] != "down" && a[0] != "move" && a[0] != "up")) return usage;
		if (!to_num(a[1], st.finger) || !to_num(a[2], st.x) || !to_num(a[3], st.y)) return usage;
		st.text = a[0];
	} else if (st.cmd == "key" || st.cmd == "keydown" || st.cmd == "keyup") {
		if (a.size() != 1) return "usage: key [shift+|ctrl+|alt+]<SDL key name>";
		std::string name = a[0];
		for (size_t plus; (plus = name.find('+')) != std::string::npos && plus + 1 < name.size();) {
			const std::string m = name.substr(0, plus);
			name = name.substr(plus + 1);
			if (m == "shift") { st.mod |= SDL_KMOD_LSHIFT; st.mods.push_back(SDLK_LSHIFT); }
			else if (m == "ctrl") { st.mod |= SDL_KMOD_LCTRL; st.mods.push_back(SDLK_LCTRL); }
			else if (m == "alt") { st.mod |= SDL_KMOD_LALT; st.mods.push_back(SDLK_LALT); }
			else return "key: unknown modifier " + m;
		}
		if (name == "shift") st.key = SDLK_LSHIFT;
		else if (name == "ctrl") st.key = SDLK_LCTRL;
		else if (name == "alt") st.key = SDLK_LALT;
		else st.key = SDL_GetKeyFromName(name.c_str());
		if (st.key == SDLK_UNKNOWN) return "key: unknown key name " + name;
		if (st.cmd != "key" && !st.mods.empty()) return "keydown/keyup: give one key without modifiers";
	} else if (st.cmd == "type") {
		if (a.size() != 1) return "usage: type <text>";
		for (char ch : a[0])
			if (!std::isalnum(static_cast<unsigned char>(ch))) return "type: only letters and digits can be typed";
		st.text = a[0];
	} else if (st.cmd == "wait") {
		const char* usage = "usage: wait <ms> | idle [timeout] | change [timeout] | stable [ms [timeout]]";
		if (a.empty()) return usage;
		auto opt = [&](size_t i, uint64_t def, uint64_t& out) { return a.size() <= i ? (out = def, true) : to_num(a[i], out); };
		if (to_num(a[0], st.ms)) {
			st.wait = Wait::Time;
			if (a.size() != 1) return usage;
		} else if (a[0] == "idle" || a[0] == "change") {
			st.wait = a[0] == "idle" ? Wait::Idle : Wait::Change;
			if (a.size() > 2 || !opt(1, st.wait == Wait::Idle ? kIdleTimeoutMs : kScreenTimeoutMs, st.timeout))
				return usage;
		} else if (a[0] == "stable") {
			st.wait = Wait::Stable;
			if (a.size() > 3 || !opt(1, kStableMs, st.ms) || !opt(2, kScreenTimeoutMs, st.timeout)) return usage;
		} else {
			return usage;
		}
	} else if (st.cmd == "net") {
		const char* usage = "usage: net wait <players> [timeout]";
		uint64_t players = 0;
		if (a.size() < 2 || a.size() > 3 || a[0] != "wait" || !to_num(a[1], players)) return usage;
		st.x = static_cast<int>(players);
		st.timeout = kNetTimeoutMs;
		if (a.size() == 3 && !to_num(a[2], st.timeout)) return usage;
	} else if (st.cmd == "dialog") {
		if (a.empty()) return "usage: dialog <host path> | cancel";
		for (const std::string& w : a) st.text += (st.text.empty() ? "" : " ") + w;
	} else if (st.cmd == "hash" || st.cmd == "state" || st.cmd == "quit" || st.cmd == "cancel") {
		if (!a.empty()) return st.cmd + " takes no arguments";
	} else {
		return "unknown command " + st.cmd;
	}
	return {};
}

std::vector<std::string> split_words(const std::string& s) {
	std::stringstream in(s);
	std::vector<std::string> words;
	for (std::string w; in >> w;) words.push_back(w);
	return words;
}

// The exe's .data section (with its uninitialised tail), rounded up to whole
// pages, from the PE headers the loader mapped.
std::pair<uint32_t, uint32_t> exe_data_section() {
	constexpr uint32_t base = 0x400000;
	const uint32_t pe = base + rd32(base + 0x3C);
	const uint16_t nsec = rd16(pe + 6);
	uint32_t sec = pe + 24 + rd16(pe + 20);
	for (uint16_t i = 0; i < nsec; ++i, sec += 40) {
		char name[9] = {};
		for (int k = 0; k < 8; ++k) name[k] = static_cast<char>(rd8(sec + k));
		if (std::string_view(name) == ".data") return {base + rd32(sec + 12), (rd32(sec + 8) + 0xFFF) & ~0xFFFu};
	}
	RC_ERROR("hash: Civ3Conquests.exe has no .data section");
	rc::process_exit(1);
}

// FNV-1a over the exe's writable data and every guest heap page: a cheap
// fingerprint of the complete game state. What the dropped libraries'
// original code writes, which the game never reads, is hashed as zeros, as
// a build without that code leaves it (rc::ModuleDesc::unhashed).
// With CIV3R_STATE_DUMP=<dir>, the hashed memory is also written there, so
// two runs can be diffed: <n>_memory.bin for the hash's number, a record per
// run of contiguous memory of its address and size (little-endian dwords)
// and its bytes.
uint64_t state_hash(const char* dump_dir, int dump_id) {
	profile::Span measured(profile::Phase::MemoryHash);
	uint64_t h = rc::kFnvBasis;
	std::vector<uint8_t> copy;
	FILE* dump = nullptr;
	std::string dump_path;
	long run_at = -1; // where the record of the run that ends at run_end has its size
	uint32_t run_size = 0, run_end = 0;
	const auto failed = [&] {
		RC_ERROR("CIV3R_STATE_DUMP: cannot write %s", dump_path.c_str());
		rc::process_exit(1);
	};
	const auto put32 = [&](uint32_t v) {
		const uint8_t b[4] = {static_cast<uint8_t>(v), static_cast<uint8_t>(v >> 8), static_cast<uint8_t>(v >> 16),
		                      static_cast<uint8_t>(v >> 24)};
		if (std::fwrite(b, 1, 4, dump) != 4) failed();
	};
	const auto end_run = [&] {
		if (run_at < 0) return;
		if (std::fseek(dump, run_at, SEEK_SET) != 0) failed();
		put32(run_size);
		if (std::fseek(dump, 0, SEEK_END) != 0) failed();
		run_at = -1;
	};
	if (dump_dir) {
		dump_path = std::string(dump_dir) + "/" + std::to_string(dump_id) + "_memory.bin";
		if (!(dump = std::fopen(dump_path.c_str(), "wb"))) failed();
	}
	auto mix = [&](uint32_t a, uint32_t n) {
		const uint8_t* p = rc::mem() + a;
		for (const rc::LoadedModule* m : rc::loaded_modules()) {
			if (!m->desc) continue;
			for (uint32_t i = 0; i < m->desc->unhashed_count; ++i) {
				const rc::MemRange& r = m->desc->unhashed[i];
				const uint32_t from = std::max(a, r.addr), to = std::min(a + n, r.addr + r.size);
				if (from >= to) continue;
				if (p != copy.data()) {
					copy.assign(p, p + n);
					p = copy.data();
				}
				std::fill(copy.begin() + (from - a), copy.begin() + (to - a), uint8_t{0});
			}
		}
		h = rc::fnv1a64(p, n, h);
		if (dump) {
			if (run_at < 0 || a != run_end) {
				end_run();
				put32(a);
				run_at = std::ftell(dump);
				put32(0);
				run_size = 0;
			}
			if (std::fwrite(p, 1, n, dump) != n) failed();
			run_size += n;
			run_end = a + n;
		}
	};
	const auto [data, data_size] = exe_data_section();
	mix(data, data_size);
	for (const rc::VmRegion& r : rc::vm_regions()) {
		if (std::string_view(r.tag) != "heap" && std::string_view(r.tag) != "VirtualAlloc") continue;
		for (uint32_t off = 0; off < r.size; off += 0x1000)
			if (rc::vm_is_committed(r.base + off, 0x1000)) mix(r.base + off, 0x1000);
	}
	if (dump) {
		end_run();
		if (std::fclose(dump) != 0) failed();
	}
	return h;
}

Frame capture_screen() {
	const auto mode = display::current_mode();
	Frame f{mode.width, mode.height, {}};
	f.pixels.resize(static_cast<size_t>(f.width) * f.height);
	for (uint32_t y = 0; y < f.height; ++y)
		std::memcpy(&f.pixels[static_cast<size_t>(y) * f.width], display::screen() + y * display::screen_pitch(),
		            f.width * 4);
	return f;
}

// FNV-1a over the game screen's size and pixels, the image that `shot` saves:
// what the game drew, which neither the value hash nor a save holds. Its text
// is FreeType's, so it is of one machine and its library versions.
uint64_t screen_hash() {
	profile::Span measured(profile::Phase::ScreenHash);
	const auto mode = display::current_mode();
	const uint32_t size[2] = {mode.width, mode.height};
	uint64_t h = rc::fnv1a64(size, sizeof size);
	for (uint32_t y = 0; y < mode.height; ++y)
		h = rc::fnv1a64(display::screen() + y * display::screen_pitch(), mode.width * 4, h);
	return h;
}

bool screen_is(const Frame& f) {
	const auto mode = display::current_mode();
	if (mode.width != f.width || mode.height != f.height) return false;
	for (uint32_t y = 0; y < f.height; ++y)
		if (std::memcmp(&f.pixels[static_cast<size_t>(y) * f.width], display::screen() + y * display::screen_pitch(),
		                f.width * 4) != 0)
			return false;
	return true;
}

// The function of a module's function table that holds a guest code address,
// if any.
uint32_t function_of(uint32_t addr) {
	for (const rc::LoadedModule* m : rc::loaded_modules()) {
		if (!m->desc || addr < m->base || addr - m->base >= m->size) continue;
		uint32_t best = 0;
		for (uint32_t i = 0; i < m->desc->function_count; ++i) {
			const uint32_t f = m->desc->functions[i].addr;
			if (f <= addr && f > best) best = f;
		}
		return best;
	}
	return 0;
}

constexpr uint32_t kIdcWait = 32514;

// How long the game has been idle, 0 if it is not.
uint64_t idle_us(uint64_t now) {
	if (g_idle.since_us > now || (!g_idle.waiting && now - g_idle.last_us > kBusyGapUs)) return 0;
	if (user::cursor_id() == kIdcWait) return 0;
	return now - g_idle.since_us;
}

const char* cursor_name(uint32_t idc) {
	switch (idc) {
	case 0: return "hidden";
	case 32512: return "arrow";
	case 32513: return "ibeam";
	case kIdcWait: return "wait";
	case 32649: return "hand";
	case 32650: return "app-starting";
	default: return nullptr;
	}
}

// What the game is doing: the game time, whether it waits for input and
// where (the functions of the waiting code, innermost first: the exe keeps
// frame pointers, so they name the screen's modal loop and what opened it),
// and the cursor.
std::string report() {
	const uint64_t now = platform::clock::now_us();
	char buf[160];
	std::string s = "t=" + std::to_string(now / 1000);
	if (const uint64_t idle = idle_us(now); idle || (g_idle.waiting && g_idle.since_us != UINT64_MAX)) {
		std::snprintf(buf, sizeof buf, " idle %llums in", static_cast<unsigned long long>(idle / 1000));
		s += buf;
		bool first = true;
		for (uint32_t ret : g_idle.site) {
			const uint32_t f = ret ? function_of(ret) : 0;
			if (!f) break;
			std::snprintf(buf, sizeof buf, "%s%08x", first ? " " : " < ", f);
			s += buf;
			first = false;
		}
	} else {
		std::snprintf(buf, sizeof buf, " busy %llums", static_cast<unsigned long long>((now - g_idle.last_us) / 1000));
		s += buf;
	}
	const uint32_t idc = user::cursor_id();
	if (const char* name = cursor_name(idc)) s += std::string(", cursor ") + name;
	else s += ", cursor " + std::to_string(idc);
	return s;
}

// Scripted input ends an idle stretch: the game is busy until it looks for input again.
void input_queued() {
	g_idle.since_us = UINT64_MAX;
	g_idle.last_us = platform::clock::now_us();
}

void push_mouse(int sx, int sy, int button, bool down, bool move_only) {
	float wx, wy;
	display::screen_to_window(sx, sy, &wx, &wy);
	SDL_Event ev{};
	if (move_only) {
		ev.type = SDL_EVENT_MOUSE_MOTION;
		ev.motion.windowID = SDL_GetWindowID(display::window());
		ev.motion.which = kScriptDevice;
		ev.motion.x = wx;
		ev.motion.y = wy;
	} else {
		ev.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
		ev.button.windowID = SDL_GetWindowID(display::window());
		ev.button.which = kScriptDevice;
		ev.button.button = static_cast<Uint8>(button);
		ev.button.down = down;
		ev.button.clicks = 1;
		ev.button.x = wx;
		ev.button.y = wy;
	}
	SDL_PushEvent(&ev);
}

// A touch screen's finger, at a screen position: the HLE makes its mouse of
// it (platform/touch.h), so that scripts can try the gestures.
void push_finger(const std::string& phase, uint64_t finger, int sx, int sy) {
	float wx, wy;
	display::screen_to_window(sx, sy, &wx, &wy);
	int w = 1, h = 1;
	SDL_GetWindowSize(display::window(), &w, &h);
	SDL_Event ev{};
	ev.type = phase == "down" ? SDL_EVENT_FINGER_DOWN : phase == "up" ? SDL_EVENT_FINGER_UP : SDL_EVENT_FINGER_MOTION;
	ev.tfinger.windowID = SDL_GetWindowID(display::window());
	ev.tfinger.touchID = kScriptDevice;
	ev.tfinger.fingerID = finger;
	ev.tfinger.x = wx / static_cast<float>(std::max(w, 1));
	ev.tfinger.y = wy / static_cast<float>(std::max(h, 1));
	ev.tfinger.pressure = phase == "up" ? 0.0f : 1.0f;
	SDL_PushEvent(&ev);
}

SDL_Keymod modifier_for(SDL_Keycode key) {
	switch (key) {
	case SDLK_LSHIFT: return SDL_KMOD_LSHIFT;
	case SDLK_RSHIFT: return SDL_KMOD_RSHIFT;
	case SDLK_LCTRL: return SDL_KMOD_LCTRL;
	case SDLK_RCTRL: return SDL_KMOD_RCTRL;
	case SDLK_LALT: return SDL_KMOD_LALT;
	case SDLK_RALT: return SDL_KMOD_RALT;
	case SDLK_LGUI: return SDL_KMOD_LGUI;
	case SDLK_RGUI: return SDL_KMOD_RGUI;
	default: return SDL_KMOD_NONE;
	}
}

void push_key(SDL_Keycode key, bool down, SDL_Keymod mod = SDL_KMOD_NONE) {
	SDL_Event ev{};
	ev.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
	ev.key.windowID = SDL_GetWindowID(display::window());
	ev.key.which = kScriptDevice;
	ev.key.key = key;
	ev.key.scancode = SDL_GetScancodeFromKey(key, nullptr);
	ev.key.mod = mod | g_held_mod;
	ev.key.down = down;
	SDL_PushEvent(&ev);
}

// ------------------------------------------------------------- control

#ifdef _WIN32
// The client, `civ3-tester control`, needs Unix sockets, which it lacks on
// Windows; CIV3R_SCRIPT needs no socket.
void control_answer(const std::string&) {}
void control_read() {}
void control_block() {}
void control_init(const std::string&) {
	std::fprintf(stderr, "CIV3R_CONTROL: not supported on Windows; use CIV3R_SCRIPT\n");
	std::exit(1);
}
#else
#ifdef MSG_NOSIGNAL
constexpr int kSendFlags = MSG_NOSIGNAL;
#else
constexpr int kSendFlags = 0; // SO_NOSIGPIPE is set on the socket instead
#endif

void control_close_client() {
	if (g_ctl.client >= 0) close(g_ctl.client);
	g_ctl.client = -1;
	g_ctl.input.clear();
}

// The socket is the game's: the shadow check's copy (rc::in_shadow_copy)
// neither reads nor answers it.
void control_answer(const std::string& text) {
	if (g_ctl.client < 0 || rc::in_shadow_copy()) return;
	const std::string line = text + "\n";
	for (size_t off = 0; off < line.size();) {
		const ssize_t n = send(g_ctl.client, line.data() + off, line.size() - off, kSendFlags);
		if (n < 0 && errno == EINTR) continue;
		if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
			pollfd p{g_ctl.client, POLLOUT, 0};
			poll(&p, 1, 1000);
			continue;
		}
		if (n <= 0) {
			RC_WARN("CIV3R_CONTROL: the client went away");
			control_close_client();
			return;
		}
		off += static_cast<size_t>(n);
	}
}

void set_nonblocking(int fd) {
	fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
	fcntl(fd, F_SETFD, FD_CLOEXEC);
}

// Ends the running wait at the next whole millisecond after now, so that the
// session's log can replay it as a plain wait that ends at the same moment.
void cancel() {
	if (!g_active || g_active->cancel_ms) return control_answer("ok nothing to cancel");
	g_active->cancel_ms = (platform::clock::now_us() - g_active->start_us) / 1000 + 1;
	control_answer("ok");
}

// Accepts a client and reads what it sent; queues the steps of complete lines.
void control_read() {
	if (rc::in_shadow_copy()) return;
	if (g_ctl.client < 0) {
		const int fd = accept(g_ctl.listener, nullptr, nullptr);
		if (fd < 0) return;
		set_nonblocking(fd);
#ifdef SO_NOSIGPIPE
		const int one = 1;
		setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
#endif
		g_ctl.client = fd;
		RC_INFO("CIV3R_CONTROL: client connected");
	}
	char buf[4096];
	for (;;) {
		const ssize_t n = recv(g_ctl.client, buf, sizeof buf, 0);
		if (n < 0 && errno == EINTR) continue;
		if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) break;
		if (n <= 0) {
			RC_INFO("CIV3R_CONTROL: client disconnected");
			control_close_client();
			return;
		}
		g_ctl.input.append(buf, static_cast<size_t>(n));
	}
	for (size_t nl; (nl = g_ctl.input.find('\n')) != std::string::npos;) {
		std::string line = g_ctl.input.substr(0, nl);
		g_ctl.input.erase(0, nl + 1);
		const std::vector<std::string> words = split_words(line);
		if (words.empty() || words[0][0] == '#') continue;
		Step st;
		st.control = true;
		if (std::string err = parse(words, st); !err.empty()) control_answer("error: " + err);
		else if (st.cmd == "cancel") cancel();
		else g_steps.push_back(std::move(st));
	}
}

// Deterministic mode: the game stops until the controller sends a step.
void control_block() {
	if (rc::in_shadow_copy()) rc::fatal("the original's run waits for a step from CIV3R_CONTROL, which only the game takes");
	while (g_steps.empty()) {
		control_read();
		if (!g_steps.empty()) break;
		pollfd p{g_ctl.client >= 0 ? g_ctl.client : g_ctl.listener, POLLIN, 0};
		poll(&p, 1, 50);
		// A closed window still ends the program.
		SDL_PumpEvents();
		SDL_Event ev;
		if (SDL_PeepEvents(&ev, 1, SDL_PEEKEVENT, SDL_EVENT_QUIT, SDL_EVENT_QUIT) > 0) {
			RC_INFO("window closed; exiting");
			rc::process_exit(0);
		}
	}
}

void control_init(const std::string& path) {
	sockaddr_un addr{};
	if (path.size() >= sizeof addr.sun_path) {
		std::fprintf(stderr, "CIV3R_CONTROL: the path %s is too long for a socket\n", path.c_str());
		std::exit(1);
	}
	struct stat sb;
	if (lstat(path.c_str(), &sb) == 0) {
		if (!S_ISSOCK(sb.st_mode)) {
			std::fprintf(stderr, "CIV3R_CONTROL: %s exists and is not a socket\n", path.c_str());
			std::exit(1);
		}
		unlink(path.c_str()); // left by an earlier run
	}
	addr.sun_family = AF_UNIX;
	std::memcpy(addr.sun_path, path.c_str(), path.size());
	const int fd = socket(AF_UNIX, SOCK_STREAM, 0);
	if (fd < 0 || bind(fd, reinterpret_cast<const sockaddr*>(&addr), sizeof addr) != 0 || listen(fd, 4) != 0) {
		std::fprintf(stderr, "CIV3R_CONTROL: cannot listen on %s: %s\n", path.c_str(), std::strerror(errno));
		std::exit(1);
	}
	set_nonblocking(fd);
	g_ctl.path = path;
	g_ctl.listener = fd;
	RC_INFO("CIV3R_CONTROL: listening on %s", path.c_str());
}
#endif

// ----------------------------------------------------------------- steps

// Records a step that ran, for replay.
void log_step(const std::string& line, uint64_t start_us) {
	if (!g_ctl.log) return;
	std::fprintf(g_ctl.log, "%llu %s\n", static_cast<unsigned long long>(start_us / 1000), line.c_str());
	std::fflush(g_ctl.log);
}

// Ends a step: answers it, or fails it.
void finish(const Step& st, uint64_t start_us, bool ok, std::string result) {
	profile::interval(st.wait == Wait::None ? profile::Phase::Input : profile::Phase::Wait, st.profile_start);
	std::string net_error;
	if (ok && platform::clock::deterministic() && !host::net::flush(kNetTimeoutMs, net_error)) {
		ok = false;
		result = "net: " + net_error;
	}
	if (!ok) {
		RC_ERROR("autotest: %s: %s", st.line.c_str(), result.c_str());
		if (!st.control) rc::process_exit(1);
		control_answer("error: " + result);
		return;
	}
	log_step(st.line, start_us);
	if (st.control) control_answer(result.empty() ? "ok" : "ok " + result);
}

void start(Step st) {
	st.profile_start = profile::stamp();
	// What other machines sent before the step began is the step's to see.
	if (platform::clock::deterministic()) host::net::take();
	const uint64_t now = platform::clock::now_us();
	RC_INFO("autotest: %s (%s)", st.line.c_str(), report().c_str());
	if (st.wait != Wait::None) {
		Active a{std::move(st), now, {}, now, now};
		if (a.st.wait == Wait::Change) a.frame = g_last_shot.pixels.empty() ? capture_screen() : g_last_shot;
		if (a.st.wait == Wait::Stable) a.frame = capture_screen();
		g_active = std::move(a);
		return;
	}
	// The shadow check's copy writes no screenshots or hashes: it plays the
	// steps for the game's input alone.
	if (st.cmd == "shot") {
		Frame f = capture_screen();
		if (!rc::in_shadow_copy() && !save_screenshot(st.text)) return finish(st, now, false, "cannot save " + st.text);
		g_last_shot = std::move(f);
		finish(st, now, true, st.text);
	} else if (st.cmd == "pshot") {
		if (!rc::in_shadow_copy() && !display::save_presented(st.text, st.x, st.y))
			return finish(st, now, false, "cannot save " + st.text);
		finish(st, now, true, st.text);
	} else if (st.cmd == "move") {
		push_mouse(st.x, st.y, 0, false, true);
		input_queued();
		finish(st, now, true, {});
	} else if (st.cmd == "click") {
		push_mouse(st.x, st.y, 0, false, true);
		push_mouse(st.x, st.y, st.button, true, false);
		push_mouse(st.x, st.y, st.button, false, false);
		input_queued();
		finish(st, now, true, {});
	} else if (st.cmd == "mouse") {
		push_mouse(st.x, st.y, 0, false, true);
		push_mouse(st.x, st.y, st.button, st.text == "down", false);
		input_queued();
		finish(st, now, true, {});
	} else if (st.cmd == "wheel") {
		SDL_Event ev{};
		ev.type = SDL_EVENT_MOUSE_WHEEL;
		ev.wheel.windowID = SDL_GetWindowID(display::window());
		ev.wheel.which = kScriptDevice;
		ev.wheel.y = static_cast<float>(st.y);
		SDL_PushEvent(&ev);
		input_queued();
		finish(st, now, true, {});
	} else if (st.cmd == "touch") {
		push_finger(st.text, st.finger, st.x, st.y);
		input_queued();
		finish(st, now, true, {});
	} else if (st.cmd == "focus") {
		user::queue_focus(st.text == "gained");
		if (st.text == "lost") g_held_mod = SDL_KMOD_NONE;
		input_queued();
		finish(st, now, true, {});
	} else if (st.cmd == "key") {
		for (SDL_Keycode m : st.mods)
			if (!(g_held_mod & modifier_for(m))) push_key(m, true, st.mod);
		push_key(st.key, true, st.mod);
		push_key(st.key, false, st.mod);
		for (SDL_Keycode m : st.mods)
			if (!(g_held_mod & modifier_for(m))) push_key(m, false);
		input_queued();
		finish(st, now, true, {});
	} else if (st.cmd == "keydown" || st.cmd == "keyup") {
		const SDL_Keymod mod = modifier_for(st.key);
		if (st.cmd == "keydown") g_held_mod |= mod;
		else g_held_mod &= ~mod;
		push_key(st.key, st.cmd == "keydown");
		input_queued();
		finish(st, now, true, {});
	} else if (st.cmd == "type") {
		for (char ch : st.text) {
			const bool upper = ch >= 'A' && ch <= 'Z';
			const SDL_Keycode k = static_cast<SDL_Keycode>(upper ? ch + 32 : ch);
			push_key(k, true, upper ? SDL_KMOD_LSHIFT : SDL_KMOD_NONE);
			push_key(k, false, upper ? SDL_KMOD_LSHIFT : SDL_KMOD_NONE);
		}
		input_queued();
		finish(st, now, true, {});
	} else if (st.cmd == "hash" && rc::in_shadow_copy()) {
		finish(st, now, true, {});
	} else if (st.cmd == "hash") {
		static int n_dump = 0;
		const char* dump_dir = std::getenv("CIV3R_STATE_DUMP");
		const int dump_id = n_dump++;
		char hex[17];
		std::string result;
		// A debugging aid (AGENTS.md, "The game, not its memory") that takes as long
		// as many a session's start: the golden master asks for it when it wants it.
		const char* no_memory = std::getenv("CIV3R_NO_MEMORY_HASH");
		if (dump_dir || !no_memory || !*no_memory) {
			std::snprintf(hex, sizeof hex, "%016llx", static_cast<unsigned long long>(state_hash(dump_dir, dump_id)));
			RC_INFO("autotest: state hash %s", hex);
			result = hex;
			result += " ";
		}
		if (g_value_hash) {
			profile::Span measured(profile::Phase::ValueHash);
			// The values' dump is <n>_values.txt, beside the memory's, or in
			// CIV3R_VALUE_DUMP without it.
			const char* values_dir = std::getenv("CIV3R_VALUE_DUMP");
			if (!values_dir) values_dir = dump_dir;
			std::FILE* dump = nullptr;
			std::string path;
			if (values_dir) {
				path = std::string(values_dir) + "/" + std::to_string(dump_id) + "_values.txt";
				if (!(dump = std::fopen(path.c_str(), "w"))) {
					RC_ERROR("value dump: cannot write %s", path.c_str());
					rc::process_exit(1);
				}
			}
			uint64_t elsewhere = 0;
			std::snprintf(hex, sizeof hex, "%016llx", static_cast<unsigned long long>(g_value_hash(dump, elsewhere)));
			if (dump && std::fclose(dump) != 0) {
				RC_ERROR("value dump: cannot write %s", path.c_str());
				rc::process_exit(1);
			}
			RC_INFO("autotest: value hash %s (%llu pointers hashed as not null)", hex,
			        static_cast<unsigned long long>(elsewhere));
			result += hex;
			result += " ";
		}
		std::snprintf(hex, sizeof hex, "%016llx", static_cast<unsigned long long>(screen_hash()));
		RC_INFO("autotest: screen hash %s", hex);
		result += hex;
		finish(st, now, true, result);
	} else if (st.cmd == "dialog") {
		platform::dialog::answer(st.text == "cancel" ? std::nullopt : std::optional<std::string>(st.text));
		finish(st, now, true, {});
	} else if (st.cmd == "state") {
		finish(st, now, true, report());
	} else if (st.cmd == "net") {
		std::string error;
		const bool ok = host::net::wait_players(static_cast<uint32_t>(st.x), st.timeout, error);
		finish(st, now, ok, ok ? std::string{} : "net: " + error);
	} else if (st.cmd == "quit") {
		// A session's other machines hear of the departure before the
		// answer, as they would before the process's end.
		host::net::leave();
		finish(st, now, true, {});
		rc::process_exit(0);
	}
}

// Whether the running wait is over (and finished).
bool wait_over(Active& a) {
	const uint64_t now = platform::clock::now_us();
	const Step& st = a.st;
	bool done = false;
	switch (st.wait) {
	case Wait::Time: done = now - a.start_us >= st.ms * 1000; break;
	case Wait::Idle: done = idle_us(now) >= kIdleUs; break;
	case Wait::Change:
	case Wait::Stable:
		if (now - a.checked_us < kScreenCheckUs) break;
		a.checked_us = now;
		if (st.wait == Wait::Change) {
			done = !screen_is(a.frame);
		} else if (!screen_is(a.frame)) {
			a.frame = capture_screen();
			a.since_us = now;
		} else {
			done = now - a.since_us >= st.ms * 1000;
		}
		break;
	case Wait::None: break;
	}
	if (done) {
		finish(st, a.start_us, true, st.wait == Wait::Time ? std::string() : report());
		return true;
	}
	if (a.cancel_ms && now - a.start_us >= a.cancel_ms * 1000) {
		log_step("wait " + std::to_string(a.cancel_ms), a.start_us);
		finish(st, a.start_us, false, "cancelled after " + std::to_string(a.cancel_ms) + " ms (" + report() + ")");
		return true;
	}
	if (st.wait != Wait::Time && now - a.start_us >= st.timeout * 1000) {
		// It ran exactly as long as a plain wait for its timeout would have.
		log_step("wait " + std::to_string(st.timeout), a.start_us);
		finish(st, a.start_us, false, "timed out after " + std::to_string(st.timeout) + " ms (" + report() + ")");
		return true;
	}
	return false;
}

} // namespace

void load_script(const std::string& text, const std::string& where) {
	std::stringstream all(text);
	std::string item;
	std::vector<std::string> errors;
	uint64_t last_at = 0;
	for (int n = 1; std::getline(all, item, ';'); ++n) {
		const std::vector<std::string> words = split_words(item);
		if (words.empty()) continue;
		Step st;
		std::string err = parse(words, st);
		if (err.empty() && st.timed && st.at < last_at) err = "steps must be in time order";
		if (!err.empty()) errors.push_back(where + " step " + std::to_string(n) + " (\"" + item + "\"): " + err);
		else if (st.cmd == "cancel") errors.push_back(where + " step " + std::to_string(n) + ": cancel is for CIV3R_CONTROL only");
		else {
			if (st.timed) last_at = st.at;
			g_steps.push_back(std::move(st));
		}
	}
	if (!errors.empty()) {
		for (const auto& e : errors) std::fprintf(stderr, "%s\n", e.c_str());
		std::exit(1);
	}
	RC_INFO("autotest: %zu scripted steps", g_steps.size());
}

bool discard_steps() {
	const bool any = !g_steps.empty() || g_active;
	g_steps.clear();
	g_active.reset();
	return any;
}

void init() {
	profile::interval(profile::Phase::Startup, 1);
	if (std::getenv("CIV3R_NATIVE_PROFILE")) rc::at_process_exit(profile::write);
	if (const char* s = std::getenv("CIV3R_SCRIPT")) {
		std::string text = s;
		std::string where = "CIV3R_SCRIPT";
		if (text.starts_with("@")) {
			std::ifstream f(text.substr(1));
			if (!f) {
				std::fprintf(stderr, "CIV3R_SCRIPT: cannot read %s\n", text.c_str() + 1);
				std::exit(1);
			}
			// Lines are steps too; a comment line holds no steps.
			std::string all;
			for (std::string line; std::getline(f, line);)
				if (!line.starts_with("#")) all += line + ";";
			text = all;
			where = std::string("CIV3R_SCRIPT file ") + (s + 1);
		}
		load_script(text, where);
	}
	if (const char* path = std::getenv("CIV3R_CONTROL")) control_init(path);
	if (const char* path = std::getenv("CIV3R_CONTROL_LOG")) {
		g_ctl.log = std::fopen(path, "w");
		if (!g_ctl.log) {
			std::fprintf(stderr, "CIV3R_CONTROL_LOG: cannot write %s\n", path);
			std::exit(1);
		}
	}
	if (g_ctl.listener >= 0 || g_ctl.log) {
		rc::at_process_exit([] {
			if (g_ctl.log) std::fclose(g_ctl.log);
			if (g_ctl.listener >= 0) std::remove(g_ctl.path.c_str());
		});
	}
}

void tick() {
	if (!display::ready()) return;
	const bool control = g_ctl.listener >= 0;
	if (control) {
		// Steps arrive while the game runs on (or waits), and `cancel` must
		// get through to a wait that never ends. Host time: what the
		// controller sends does not depend on the game's.
		const auto now = std::chrono::steady_clock::now();
		if (now - g_ctl.polled >= std::chrono::milliseconds(5)) {
			g_ctl.polled = now;
			control_read();
		}
	}
	for (;;) {
		if (g_active) {
			if (!wait_over(*g_active)) return;
			g_active.reset();
			continue;
		}
		if (g_steps.empty()) {
			if (!control || !platform::clock::deterministic()) return;
			control_block();
		}
		std::string suffix;
		if (fork_prefix(g_completed, suffix)) {
			g_steps.clear();
			load_script(suffix, "prefix suffix");
		}
		if (g_steps.front().timed && g_steps.front().at > ticks_ms()) return;
		Step st = std::move(g_steps.front());
		g_steps.pop_front();
		++g_completed;
		start(std::move(st));
	}
}

uint64_t next_due_us() {
	if (g_active) {
		const Step& st = g_active->st;
		uint64_t ms = st.wait == Wait::Time ? st.ms : st.timeout;
		if (g_active->cancel_ms) ms = std::min(ms, g_active->cancel_ms);
		return g_active->start_us + ms * 1000;
	}
	if (g_steps.empty()) return UINT64_MAX;
	return g_steps.front().timed ? g_steps.front().at * 1000 : platform::clock::now_us();
}

namespace {

void looked(const rc::Cpu& c) {
	const uint64_t now = platform::clock::now_us();
	if (g_idle.since_us == UINT64_MAX || now - g_idle.last_us > kBusyGapUs || user::cursor_id() == kIdcWait)
		g_idle.since_us = now;
	g_idle.last_us = now;
	// The return address of the call, then up the exe's frame-pointer chain.
	uint32_t* site = g_idle.site;
	std::fill(site, site + 4, 0u);
	if (!rc::vm_is_committed(c.esp, 4)) return;
	site[0] = rd32(c.esp);
	uint32_t fp = c.ebp;
	for (int i = 1; i < 4 && fp && rc::vm_is_committed(fp, 8); ++i) {
		site[i] = rd32(fp + 4);
		const uint32_t up = rd32(fp);
		if (up <= fp) break;
		fp = up;
	}
}

} // namespace

void wait_begin(const rc::Cpu& c) {
	looked(c);
	g_idle.waiting = true;
}

void wait_end() {
	g_idle.waiting = false;
	g_idle.last_us = platform::clock::now_us();
}

void polled(const rc::Cpu& c) { looked(c); }

void charged(uint64_t us) { g_idle.last_us += us; }

void set_value_hash(ValueHash fn) { g_value_hash = fn; }
ValueHash value_hash() { return g_value_hash; }
void set_rand_state(RandState fn) { g_rand_state = fn; }
RandState rand_state() { return g_rand_state; }
uint64_t memory_hash() { return state_hash(nullptr, 0); }
uint64_t screen_digest() { return screen_hash(); }
std::string state_report() { return report(); }

bool save_screenshot(const std::string& path) {
	const auto mode = display::current_mode();
	SDL_Surface* shot = SDL_CreateSurfaceFrom(static_cast<int>(mode.width), static_cast<int>(mode.height),
	                                          SDL_PIXELFORMAT_XRGB8888, display::screen(),
	                                          static_cast<int>(display::screen_pitch() * 4));
	const bool ok = shot && SDL_SavePNG(shot, path.c_str());
	SDL_DestroySurface(shot);
	if (!ok) {
		RC_WARN("screenshot %s: %s", path.c_str(), SDL_GetError());
		return false;
	}
	RC_INFO("screenshot saved to %s", path.c_str());
	return true;
}

} // namespace platform::host::autotest
