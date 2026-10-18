// Scripted input and screenshots for automated testing.
//
// CIV3R_SCRIPT is a ';'-separated list of "<ms> <command> [args]" steps,
// times measured from startup:
//   5000 shot /tmp/menu.png     save the game screen as PNG
//   5000 pshot /tmp/p.png [w h] save the presented image (window or w x h pixels)
//   6000 move 300 400           move the mouse (game screen coordinates)
//   6100 click 300 400 [right]  click (left by default)
//   7000 key shift+RETURN       press and release a key (SDL key name, optional
//                               shift+/ctrl+/alt+ modifiers)
//   7500 type hello             type letters and digits
//   8000 hash                   log a hash of the game's memory (with
//                               CIV3R_DETERMINISTIC=1, identical runs give
//                               identical hashes)
//   9000 quit                   exit
// Steps run from the main thread's message pump. A malformed script stops
// the program at startup, and a failed step ends the run with exit code 1.

#include "hle/autotest.h"

#include "hle/display.h"
#include "hle/hle.h"

#include <SDL3/SDL.h>

#include <cctype>
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace hle::autotest {

namespace {

struct Step {
	uint64_t at = 0;
	std::string cmd;
	std::string text; // shot/pshot path, type text
	int x = 0, y = 0; // move/click position, pshot size (0: window size)
	int button = SDL_BUTTON_LEFT;
	SDL_Keycode key = SDLK_UNKNOWN;
	SDL_Keymod mod = SDL_KMOD_NONE;
	std::vector<SDL_Keycode> mods; // held down around `key`
};
std::deque<Step> g_steps;

template <class T> bool to_num(const std::string& s, T& out) {
	const auto [end, ec] = std::from_chars(s.data(), s.data() + s.size(), out);
	return ec == std::errc() && end == s.data() + s.size();
}

// Fills `st` from the words of one step; returns an error message if invalid.
std::string parse(const std::vector<std::string>& w, Step& st) {
	if (w.size() < 2 || !to_num(w[0], st.at)) return "expected \"<ms> <command> [args]\"";
	st.cmd = w[1];
	const std::vector<std::string> a(w.begin() + 2, w.end());
	if (st.cmd == "shot") {
		if (a.size() != 1) return "usage: shot <file.png>";
		st.text = a[0];
	} else if (st.cmd == "pshot") {
		if (a.size() != 1 && a.size() != 3) return "usage: pshot <file.png> [width height]";
		st.text = a[0];
		if (a.size() == 3 && !(to_num(a[1], st.x) && to_num(a[2], st.y) && st.x > 0 && st.y > 0))
			return "pshot: width and height must be positive integers";
	} else if (st.cmd == "move" || st.cmd == "click") {
		const size_t max = st.cmd == "click" ? 3 : 2;
		if (a.size() < 2 || a.size() > max || !to_num(a[0], st.x) || !to_num(a[1], st.y))
			return st.cmd == "click" ? "usage: click <x> <y> [left|right]" : "usage: move <x> <y>";
		if (a.size() == 3) {
			if (a[2] == "right") st.button = SDL_BUTTON_RIGHT;
			else if (a[2] != "left") return "click: the button must be left or right";
		}
	} else if (st.cmd == "key") {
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
		st.key = SDL_GetKeyFromName(name.c_str());
		if (st.key == SDLK_UNKNOWN) return "key: unknown key name " + name;
	} else if (st.cmd == "type") {
		if (a.size() != 1) return "usage: type <text>";
		for (char ch : a[0])
			if (!std::isalnum(static_cast<unsigned char>(ch))) return "type: only letters and digits can be typed";
		st.text = a[0];
	} else if (st.cmd == "hash" || st.cmd == "quit") {
		if (!a.empty()) return st.cmd + " takes no arguments";
	} else {
		return "unknown command " + st.cmd;
	}
	return {};
}

// The exe's .data section (with its uninitialised tail), rounded up to whole
// pages, from the PE headers the loader mapped: it differs between releases.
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
// fingerprint of the complete game state.
// With CIV3R_STATE_DUMP=<dir>, the hashed memory is also written there (one
// file per region, named by address) so two runs can be diffed.
uint64_t state_hash() {
	static int n_dump = 0;
	const char* dump_dir = std::getenv("CIV3R_STATE_DUMP");
	const int dump_id = n_dump++;
	uint64_t h = rc::kFnvBasis;
	auto mix = [&](uint32_t a, uint32_t n) {
		const uint8_t* p = rc::mem() + a;
		h = rc::fnv1a64(p, n, h);
		if (dump_dir) {
			char name[64];
			std::snprintf(name, sizeof name, "/%d_%08x.bin", dump_id, a);
			const std::string path = std::string(dump_dir) + name;
			FILE* f = std::fopen(path.c_str(), "wb");
			if (!f || std::fwrite(p, 1, n, f) != n || std::fclose(f) != 0) {
				RC_ERROR("CIV3R_STATE_DUMP: cannot write %s", path.c_str());
				rc::process_exit(1);
			}
		}
	};
	const auto [data, data_size] = exe_data_section();
	mix(data, data_size);
	for (const rc::VmRegion& r : rc::vm_regions()) {
		if (std::string_view(r.tag) != "heap" && std::string_view(r.tag) != "VirtualAlloc") continue;
		for (uint32_t off = 0; off < r.size; off += 0x1000)
			if (rc::vm_is_committed(r.base + off, 0x1000)) mix(r.base + off, 0x1000);
	}
	return h;
}

void push_mouse(int sx, int sy, int button, bool down, bool move_only) {
	float wx, wy;
	display::screen_to_window(sx, sy, &wx, &wy);
	SDL_Event ev{};
	if (move_only) {
		ev.type = SDL_EVENT_MOUSE_MOTION;
		ev.motion.windowID = SDL_GetWindowID(display::window());
		ev.motion.x = wx;
		ev.motion.y = wy;
	} else {
		ev.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
		ev.button.windowID = SDL_GetWindowID(display::window());
		ev.button.button = static_cast<Uint8>(button);
		ev.button.down = down;
		ev.button.clicks = 1;
		ev.button.x = wx;
		ev.button.y = wy;
	}
	SDL_PushEvent(&ev);
}

void push_key(SDL_Keycode key, bool down, SDL_Keymod mod = SDL_KMOD_NONE) {
	SDL_Event ev{};
	ev.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
	ev.key.windowID = SDL_GetWindowID(display::window());
	ev.key.key = key;
	ev.key.scancode = SDL_GetScancodeFromKey(key, nullptr);
	ev.key.mod = mod;
	ev.key.down = down;
	SDL_PushEvent(&ev);
}

void run(const Step& st) {
	RC_INFO("autotest: %s", st.cmd.c_str());
	if (st.cmd == "shot") {
		if (!save_screenshot(st.text)) rc::process_exit(1);
	} else if (st.cmd == "pshot") {
		if (!display::save_presented(st.text, st.x, st.y)) {
			RC_ERROR("autotest: pshot %s failed", st.text.c_str());
			rc::process_exit(1);
		}
	} else if (st.cmd == "move") {
		push_mouse(st.x, st.y, 0, false, true);
	} else if (st.cmd == "click") {
		push_mouse(st.x, st.y, 0, false, true);
		push_mouse(st.x, st.y, st.button, true, false);
		push_mouse(st.x, st.y, st.button, false, false);
	} else if (st.cmd == "key") {
		for (SDL_Keycode m : st.mods) push_key(m, true, st.mod);
		push_key(st.key, true, st.mod);
		push_key(st.key, false, st.mod);
		for (SDL_Keycode m : st.mods) push_key(m, false);
	} else if (st.cmd == "type") {
		for (char ch : st.text) {
			const bool upper = ch >= 'A' && ch <= 'Z';
			const SDL_Keycode k = static_cast<SDL_Keycode>(upper ? ch + 32 : ch);
			push_key(k, true, upper ? SDL_KMOD_LSHIFT : SDL_KMOD_NONE);
			push_key(k, false, upper ? SDL_KMOD_LSHIFT : SDL_KMOD_NONE);
		}
	} else if (st.cmd == "hash") {
		RC_INFO("autotest: state hash %016llx", static_cast<unsigned long long>(state_hash()));
	} else if (st.cmd == "quit") {
		rc::process_exit(0);
	}
}

} // namespace

void init() {
	const char* s = std::getenv("CIV3R_SCRIPT");
	if (!s) return;
	std::stringstream all(s);
	std::string item;
	std::vector<std::string> errors;
	for (int n = 1; std::getline(all, item, ';'); ++n) {
		std::stringstream in(item);
		std::vector<std::string> words;
		for (std::string w; in >> w;) words.push_back(w);
		if (words.empty()) continue; // e.g. a trailing ';'
		Step st;
		std::string err = parse(words, st);
		if (err.empty() && !g_steps.empty() && st.at < g_steps.back().at) err = "steps must be in time order";
		if (!err.empty())
			errors.push_back("CIV3R_SCRIPT step " + std::to_string(n) + " (\"" + item + "\"): " + err);
		else
			g_steps.push_back(std::move(st));
	}
	if (!errors.empty()) {
		for (auto& e : errors) std::fprintf(stderr, "%s\n", e.c_str());
		std::exit(1);
	}
	RC_INFO("autotest: %zu scripted steps", g_steps.size());
}

void tick() {
	const uint64_t t = ticks_ms();
	while (!g_steps.empty() && g_steps.front().at <= t && display::ready()) {
		const Step st = g_steps.front();
		g_steps.pop_front();
		run(st);
	}
}

uint64_t next_due_ms() {
	return g_steps.empty() ? UINT64_MAX : g_steps.front().at;
}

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

} // namespace hle::autotest
