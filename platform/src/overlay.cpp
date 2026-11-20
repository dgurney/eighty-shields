// The debug overlay (see overlay.h): Dear ImGui windows drawn by the
// presenters over the game's screen.
//
// Everything here runs on the game's thread, in display::present() and in the
// event handling, but for the log's sink, which any thread calls. Each window
// reads what it shows as it is drawn, the expensive ones (the heaps' walk,
// the value walk, the coverage counters) at most once a second or when asked.

#include "platform/host/overlay.h"

#include "platform/host/autotest.h"
#include "platform/clock.h"
#include "platform/host/config.h"
#include "platform/host/display.h"
#include "platform/host/guest.h"
#include "rc/coverage.h"
#include "rc/runtime.h"

#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_internal.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlgpu3.h>
#include <imgui_impl_sdlrenderer3.h>

#include <algorithm>
#include <bitset>
#include <chrono>
#include <cctype>
#include <cinttypes>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <deque>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace platform::host::overlay {

namespace {

using Clock = std::chrono::steady_clock;

double seconds_since(Clock::time_point t) { return std::chrono::duration<double>(Clock::now() - t).count(); }

enum class Backend { none, gpu, renderer };

// Constant-initialised: the game's side registers it while static objects
// are constructed.
GameProbe g_probe{};

Backend g_backend = Backend::none;
SDL_Window* g_window = nullptr;
PresenterInfo g_presenter;
bool g_visible = false;
bool g_erase = false; // closed, and the window still shows the overlay
Clock::time_point g_last_frame;
const Clock::time_point g_start = Clock::now();

// The mouse buttons and keys that went down for the game: their release goes
// to the game too, whatever the overlay wants, so the game never sees a
// button held that is not.
uint32_t g_game_buttons = 0;
std::bitset<SDL_SCANCODE_COUNT> g_game_keys;
// The buttons a touch pressed on the overlay: its moves and release stay the
// overlay's wherever they go, as a mouse's do through io.WantCaptureMouse.
uint32_t g_overlay_touch = 0;

// Which of the windows besides the main one are open.
struct Windows {
	bool inspector = false, log = false;
	bool damage = false; // outlines of the screen's damage, over the game
} g_open;
// Whether the build counts calls (CIV3_COVERAGE): the Coverage section is
// only there if it does.
bool g_has_coverage = false;

// ------------------------------------------------------------ performance

struct Perf {
	static constexpr int kHistory = 240;
	float frame_ms[kHistory] = {}; // between presented frames
	int head = 0;
	Clock::time_point last_presented;
	// Counted over the current second, shown for the last one.
	struct Counts {
		uint32_t presented = 0, busy = 0;
		uint32_t game_frames = 0; // presented with something new from the game
		double present_s = 0, worst_s = 0;
	} cur, last;
	Clock::time_point since = Clock::now();

	void roll() {
		if (seconds_since(since) < 1.0) return;
		last = cur;
		cur = {};
		since = Clock::now();
	}
} g_perf;

struct DamageMark {
	int x, y, w, h;
	Clock::time_point at;
};
std::deque<DamageMark> g_damage;

// --------------------------------------------------------------------- log

struct LogLine {
	rc::LogLevel level;
	double t;
	std::string text;
};
std::mutex g_log_lock;
std::vector<LogLine> g_log_pending; // from any thread, under the lock
std::deque<LogLine> g_log;          // the window's, on the game's thread
constexpr size_t kLogLines = 5000;

void log_sink(rc::LogLevel level, double t, const char* text) {
	std::lock_guard lk(g_log_lock);
	if (g_log_pending.size() < kLogLines) g_log_pending.push_back({level, t, text});
}

void drain_log() {
	std::vector<LogLine> lines;
	{
		std::lock_guard lk(g_log_lock);
		lines.swap(g_log_pending);
	}
	for (LogLine& l : lines) g_log.push_back(std::move(l));
	while (g_log.size() > kLogLines) g_log.pop_front();
}

// ------------------------------------------------------------- random draws

// Counts a linear congruential generator's draws between frames by stepping
// the last state seen until it reaches the current one: nothing in the game's
// code has to tell. A state that many steps cannot reach was set (a load, a
// seed) or moved more than a frame's worth of draws could.
struct DrawCounter {
	uint32_t mul, inc;
	bool seen = false;
	uint32_t state = 0;
	uint64_t draws = 0, jumps = 0;
	uint64_t window_draws = 0, last_second = 0;
	Clock::time_point since = Clock::now();

	void update(uint32_t now) {
		if (seen && now != state) {
			uint32_t s = state;
			uint32_t n = 0;
			constexpr uint32_t kLimit = 1u << 22;
			while (s != now && n < kLimit) {
				s = s * mul + inc;
				++n;
			}
			if (s == now) {
				draws += n;
				window_draws += n;
			} else {
				++jumps;
			}
		}
		seen = true;
		state = now;
		if (seconds_since(since) >= 1.0) {
			last_second = window_draws;
			window_draws = 0;
			since = Clock::now();
		}
	}
	void reset() {
		seen = false;
		draws = jumps = window_draws = last_second = 0;
	}
};
// The game's generator and the C runtime's rand.
DrawCounter g_game_rng{0x41C64E6Du, 0x3039u};
DrawCounter g_crt_rng{214013u, 2531011u};

// ------------------------------------------------------------ the hashes

struct Hashes {
	bool done = false;
	uint64_t memory = 0, value = 0, elsewhere = 0;
	bool has_value = false;
	double seconds = 0;
	std::string at; // the state report when they were taken
} g_hashes;

// ------------------------------------------------------------------ heaps

std::vector<HeapStats> g_heaps;
Clock::time_point g_heaps_at;

// --------------------------------------------------------------- coverage

struct CoverageRow {
	const char* module;
	uint32_t addr;
	const char* name;
	uint64_t total;
	uint64_t per_second;
};
std::vector<rc::coverage::Count> g_cov_prev;
std::vector<CoverageRow> g_cov_rows;
size_t g_cov_functions = 0, g_cov_ever = 0;
Clock::time_point g_cov_at;

void update_coverage() {
	if (g_cov_at != Clock::time_point{} && seconds_since(g_cov_at) < 1.0) return;
	const double dt = g_cov_at == Clock::time_point{} ? 1.0 : seconds_since(g_cov_at);
	g_cov_at = Clock::now();
	std::vector<rc::coverage::Count> now;
	rc::coverage::snapshot(now);
	g_cov_functions = now.size();
	g_cov_rows.clear();
	g_cov_ever = 0;
	for (size_t i = 0; i < now.size(); ++i) {
		const uint64_t before = i < g_cov_prev.size() ? g_cov_prev[i].calls : now[i].calls;
		if (now[i].calls) ++g_cov_ever;
		if (now[i].calls > before)
			g_cov_rows.push_back({now[i].module, now[i].addr, now[i].name, now[i].calls,
			                      static_cast<uint64_t>((now[i].calls - before) / dt)});
	}
	std::sort(g_cov_rows.begin(), g_cov_rows.end(),
	          [](const CoverageRow& a, const CoverageRow& b) { return a.per_second > b.per_second; });
	g_cov_prev = std::move(now);
}

// -------------------------------------------------------------- inspector

// The value hash's dump (civ3/state/value_hash.cpp), a line of `path = value`
// for each value of the game's state in the walk's order, as a tree: the
// walk is depth first, so the lines under a path are contiguous.
struct Snapshot {
	std::string text;
	struct Line {
		uint32_t path, path_len, value, value_len; // offsets into text
	};
	std::vector<Line> lines;
	uint64_t hash = 0;
	double seconds = 0;
	bool taken = false;

	std::string_view path(size_t i) const { return {text.data() + lines[i].path, lines[i].path_len}; }
	std::string_view value(size_t i) const { return {text.data() + lines[i].value, lines[i].value_len}; }
};

struct Node {
	std::string name;
	uint32_t begin, end; // its lines
	uint32_t prefix;     // the length of its path in them
	bool built = false;
	std::vector<Node> children;
};

Snapshot g_snap;
Node g_root;
bool g_auto_refresh = false;
Clock::time_point g_snap_at;
char g_filter[128] = {};
std::vector<uint32_t> g_matches;
std::string g_matched_filter;
bool g_matches_capped = false;

void take_snapshot() {
	const autotest::ValueHash fn = autotest::value_hash();
	if (!fn) return;
	const auto t0 = Clock::now();
	std::FILE* f = std::tmpfile();
	if (!f) {
		RC_WARN("overlay: no temporary file for the value dump");
		return;
	}
	uint64_t elsewhere = 0;
	g_snap = {};
	g_snap.hash = fn(f, elsewhere);
	const long size = std::ftell(f);
	std::rewind(f);
	g_snap.text.resize(size > 0 ? static_cast<size_t>(size) : 0);
	if (size > 0 && std::fread(g_snap.text.data(), 1, g_snap.text.size(), f) != g_snap.text.size()) g_snap.text.clear();
	std::fclose(f);
	const std::string_view t = g_snap.text;
	for (size_t at = 0; at < t.size();) {
		size_t eol = t.find('\n', at);
		if (eol == std::string_view::npos) eol = t.size();
		const std::string_view line = t.substr(at, eol - at);
		const size_t eq = line.find(" = ");
		if (eq != std::string_view::npos)
			g_snap.lines.push_back({static_cast<uint32_t>(at), static_cast<uint32_t>(eq), static_cast<uint32_t>(at + eq + 3),
			                        static_cast<uint32_t>(line.size() - eq - 3)});
		at = eol + 1;
	}
	g_snap.seconds = seconds_since(t0);
	g_snap.taken = true;
	g_snap_at = Clock::now();
	g_root = Node{"", 0, static_cast<uint32_t>(g_snap.lines.size()), 0, false, {}};
	g_matched_filter = "\x01"; // search again
}

// The next component of `rest`: `.name` (or `name` at the start) or `[i]`;
// its length in `rest` and its name.
size_t component(std::string_view rest, std::string& name) {
	size_t skip = 0;
	if (!rest.empty() && rest[0] == '.') skip = 1;
	size_t end = skip;
	if (end < rest.size() && rest[end] == '[') {
		end = rest.find(']', end);
		end = end == std::string_view::npos ? rest.size() : end + 1;
	} else {
		while (end < rest.size() && rest[end] != '.' && rest[end] != '[') ++end;
	}
	name.assign(rest.substr(skip, end - skip));
	return end;
}

void build_children(Node& n) {
	n.built = true;
	std::string name;
	for (uint32_t i = n.begin; i < n.end;) {
		const std::string_view rest = g_snap.path(i).substr(n.prefix);
		if (rest.empty()) { // the node's own value
			++i;
			continue;
		}
		const size_t len = component(rest, name);
		Node child{name, i, i + 1, n.prefix + static_cast<uint32_t>(len), false, {}};
		// Its lines are those after it with the same component.
		while (child.end < n.end) {
			const std::string_view r = g_snap.path(child.end).substr(n.prefix);
			if (r.size() < len || r.substr(0, len) != rest.substr(0, len) ||
			    (r.size() > len && r[len] != '.' && r[len] != '['))
				break;
			++child.end;
		}
		i = child.end;
		n.children.push_back(std::move(child));
	}
}

// A line's path and value, for the clipboard.
std::string line_text(uint32_t i) { return std::string(g_snap.path(i)) + " = " + std::string(g_snap.value(i)); }

void leaf_context(uint32_t line, const char* id) {
	if (ImGui::BeginPopupContextItem(id)) {
		if (ImGui::MenuItem("Copy path and value")) ImGui::SetClipboardText(line_text(line).c_str());
		if (ImGui::MenuItem("Copy path")) ImGui::SetClipboardText(std::string(g_snap.path(line)).c_str());
		ImGui::EndPopup();
	}
}

void draw_node(Node& n);

void draw_children(Node& n) {
	if (!n.built) build_children(n);
	// Long arrays (the map's tiles, the units) in pages, so that opening one
	// does not draw thousands of rows.
	constexpr size_t kPage = 100;
	if (n.children.size() <= kPage) {
		for (Node& c : n.children) draw_node(c);
		return;
	}
	for (size_t p = 0; p < n.children.size(); p += kPage) {
		const size_t last = std::min(p + kPage, n.children.size()) - 1;
		char label[96];
		std::snprintf(label, sizeof label, "%s .. %s##page%zu", n.children[p].name.c_str(), n.children[last].name.c_str(), p);
		if (ImGui::TreeNode(label)) {
			for (size_t k = p; k <= last; ++k) draw_node(n.children[k]);
			ImGui::TreePop();
		}
	}
}

void draw_node(Node& n) {
	ImGui::PushID(static_cast<int>(n.begin));
	// A value: its line is the node's whole range, with nothing under it.
	if (n.end == n.begin + 1 && g_snap.path(n.begin).size() == n.prefix) {
		const std::string_view v = g_snap.value(n.begin);
		ImGui::TreeNodeEx("##leaf", ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen | ImGuiTreeNodeFlags_SpanAvailWidth,
		                  "%s = %.*s", n.name.c_str(), static_cast<int>(v.size()), v.data());
		leaf_context(n.begin, "ctx");
	} else {
		if (ImGui::TreeNodeEx("##node", ImGuiTreeNodeFlags_SpanAvailWidth, "%s  (%u)", n.name.c_str(), n.end - n.begin)) {
			draw_children(n);
			ImGui::TreePop();
		}
	}
	ImGui::PopID();
}

bool contains_nocase(std::string_view hay, std::string_view needle) {
	if (needle.empty()) return true;
	const auto it = std::search(hay.begin(), hay.end(), needle.begin(), needle.end(), [](char a, char b) {
		return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
	});
	return it != hay.end();
}

// ---------------------------------------------------------------- windows

const char* level_name(rc::LogLevel l) {
	static const char* const names[] = {"trace", "debug", "info", "warn", "error"};
	return names[static_cast<int>(l)];
}

std::string bytes_text(uint64_t n) {
	char buf[32];
	if (n >= (1ull << 20)) std::snprintf(buf, sizeof buf, "%.1f MiB", n / 1048576.0);
	else if (n >= 1024) std::snprintf(buf, sizeof buf, "%.1f KiB", n / 1024.0);
	else std::snprintf(buf, sizeof buf, "%" PRIu64 " B", n);
	return buf;
}

const char* filter_name(ScaleFilter f) {
	switch (f) {
	case ScaleFilter::nearest: return "nearest";
	case ScaleFilter::linear: return "linear";
	case ScaleFilter::pixelart: return "pixel art";
	}
	return "?";
}

void help_marker(const char* text) {
	ImGui::SameLine();
	ImGui::TextDisabled("(?)");
	if (ImGui::BeginItemTooltip()) {
		ImGui::PushTextWrapPos(ImGui::GetFontSize() * 30.0f);
		ImGui::TextUnformatted(text);
		ImGui::PopTextWrapPos();
		ImGui::EndTooltip();
	}
}

// Where a window first opens, as fractions of the game window, so that
// windows opened together do not cover each other.
void first_place(float fx, float fy, float fw, float fh) {
	const ImVec2 size = ImGui::GetMainViewport()->WorkSize;
	ImGui::SetNextWindowPos(ImVec2(size.x * fx, size.y * fy), ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowSize(ImVec2(size.x * fw, size.y * fh), ImGuiCond_FirstUseEver);
}

// A row of a label/value table; the value is printf-formatted.
void row(const char* label, const char* fmt, ...) IM_FMTARGS(2);
void row(const char* label, const char* fmt, ...) {
	ImGui::TableNextRow();
	ImGui::TableNextColumn();
	ImGui::TextDisabled("%s", label);
	ImGui::TableNextColumn();
	va_list args;
	va_start(args, fmt);
	ImGui::TextWrappedV(fmt, args);
	va_end(args);
}

bool begin_facts(const char* id) {
	if (!ImGui::BeginTable(id, 2, ImGuiTableFlags_SizingFixedFit)) return false;
	ImGui::TableSetupColumn("label", ImGuiTableColumnFlags_WidthFixed);
	ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch);
	return true;
}

void performance_section() {
	const Perf::Counts& c = g_perf.last;
	// The game presents only when its screen changed, so the interval between
	// frames jitters between multiples of the display's refresh whenever the
	// game is idle; only the rare long one tells about performance.
	constexpr float kHitchMs = 50.0f;
	float worst = 0;
	double span_ms = 0;
	int hitches = 0;
	for (float v : g_perf.frame_ms) {
		worst = std::max(worst, v);
		span_ms += v;
		hitches += v > kHitchMs;
	}
	const Config& cfg = config();
	const uint32_t reached = c.presented + c.busy;
	if (begin_facts("perf")) {
		const double rate = display::paced_rate();
		if (rate <= 0) row("Frame limit", "none");
		else row("Frame limit", "%.0f/s (%s)", rate, cfg.fps_cap > 0 && std::lround(rate) == cfg.fps_cap ? "FpsCap" : "vsync");
		row("Slowest frame", "%.1f ms in the last %.0f s%s", worst, span_ms / 1000,
		    hitches ? (", " + std::to_string(hitches) + " over 50 ms").c_str() : "");
		help_marker("The longest time between two frames shown. With the overlay open the window is redrawn at "
		            "least 60 times a second while the game runs freely, so anything over 50 ms is a hitch.");
		row("Present cost", "%.2f ms avg, %.2f ms max", reached ? 1000.0 * c.present_s / reached : 0.0,
		    1000.0 * c.worst_s);
		help_marker("Time the game's thread spends handing a frame to the GPU: uploading the changed part of the "
		            "screen, drawing it and this overlay, submitting.");
		row("GPU behind", "%u/s", c.busy);
		help_marker("Frames that found the GPU still busy with every frame in flight, and were shown on a later "
		            "call instead of making the game wait. Hitches with these mean the GPU or compositor fell "
		            "behind; hitches without them, the game itself.");
		ImGui::EndTable();
	}

	ImGui::SeparatorText("Display");
	const display::Mode m = display::current_mode();
	int pw = 0, ph = 0;
	SDL_GetWindowSizeInPixels(g_window, &pw, &ph);
	if (begin_facts("display")) {
		if (g_presenter.device.empty()) row("Renderer", "%s", g_presenter.api.c_str());
		else row("GPU", "%s (%s)", g_presenter.device.c_str(), g_presenter.api.c_str());
		row("Present mode", "%s", g_presenter.mode.c_str());
		row("Game", "%ux%u in a %dx%d px window", m.width, m.height, pw, ph);
		row("Scaling", "%s%s%s", filter_name(cfg.filter), cfg.keep_aspect ? ", keep aspect" : "",
		    cfg.integer_scale ? ", integer" : "");
		ImGui::EndTable();
	}
	ImGui::Checkbox("Outline redrawn areas", &g_open.damage);
	help_marker("Briefly outlines each part of the game's screen that changed and was sent to the GPU.");
}

void runtime_section() {
	const double wall = seconds_since(g_start);
	const double game = platform::clock::now_us() / 1e6;
	ImGui::Text("Clock: %s", platform::clock::watching() ? "virtual, watched" : platform::clock::deterministic() ? "virtual" : "host");
	ImGui::Text("Game time %.1f s, wall time %.1f s (x%.2f)", game, wall, wall > 0 ? game / wall : 0.0);
	help_marker("The time the game sees since startup against the host's. In deterministic mode the game's clock is "
	            "virtual: time queries, sleeps and waits for input move it, so it can run ahead of the host's.");
	ImGui::Text("Blits paced to %d full screens a second", config().update_rate);
	help_marker("Some of the game's animations count redraws rather than time, so after each blit to its window "
	            "the game waits as if a full-window blit took 1/UpdateRate s (smaller ones in proportion). This "
	            "sets how fast those animations run; vsync and the display's refresh rate don't change it.");
	ImGui::TextWrapped("State: %s", autotest::state_report().c_str());
	help_marker("What the control socket's `state` answers: game time in ms, whether the game waits for input and in "
	            "which functions (innermost first), and the cursor.");
	ImGui::SeparatorText("Guest heaps");
	if (g_heaps_at == Clock::time_point{} || seconds_since(g_heaps_at) >= 1.0) {
		g_heaps = heap_stats();
		g_heaps_at = Clock::now();
	}
	if (ImGui::BeginTable("heaps", 6, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingFixedFit)) {
		// Widths for the widest values, so the columns stay put as they change.
		const float bytes = ImGui::CalcTextSize("000.0 MiB").x;
		ImGui::TableSetupColumn("Heap", ImGuiTableColumnFlags_WidthFixed, ImGui::CalcTextSize("00000000 HLE").x);
		ImGui::TableSetupColumn("Reserved", ImGuiTableColumnFlags_WidthFixed, bytes);
		ImGui::TableSetupColumn("Used", ImGuiTableColumnFlags_WidthFixed, bytes);
		ImGui::TableSetupColumn("Blocks", ImGuiTableColumnFlags_WidthFixed, ImGui::CalcTextSize("0000000").x);
		ImGui::TableSetupColumn("Free", ImGuiTableColumnFlags_WidthFixed, bytes);
		ImGui::TableSetupColumn("Largest free", ImGuiTableColumnFlags_WidthFixed, ImGui::CalcTextSize("Largest free").x);
		ImGui::TableHeadersRow();
		for (const HeapStats& h : g_heaps) {
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			ImGui::Text("%08x%s", h.handle, h.internal ? " HLE" : "");
			ImGui::TableNextColumn();
			ImGui::TextUnformatted(bytes_text(h.reserved).c_str());
			ImGui::TableNextColumn();
			ImGui::TextUnformatted(bytes_text(h.used).c_str());
			ImGui::TableNextColumn();
			ImGui::Text("%u", h.used_blocks);
			ImGui::TableNextColumn();
			ImGui::TextUnformatted(bytes_text(h.free).c_str());
			ImGui::TableNextColumn();
			ImGui::TextUnformatted(bytes_text(h.largest_free).c_str());
		}
		ImGui::EndTable();
	}
}

void game_section() {
	if (!g_probe.read) {
		ImGui::TextUnformatted("No game probe in this build.");
		return;
	}
	GameInfo info{};
	g_probe.read(info);
	ImGui::Text("Turn %d", info.turn);
	ImGui::Text("debug_bits %#x", info.debug_bits);
	{
		// The bits by name, so that 0x2 at a turn's end isn't taken for debug mode.
		static const std::pair<uint32_t, const char*> names[] = {
		    {1, "clean map"}, {2, "units moved"}, {4, "debug"}, {8, "see all"}};
		std::string set;
		for (const auto& [bit, name] : names)
			if (info.debug_bits & bit) set += set.empty() ? name : std::string(", ") + name;
		if (!set.empty()) {
			ImGui::SameLine();
			ImGui::TextDisabled("%s", set.c_str());
		}
	}
	help_marker("Only bits 4 and 8 are debug mode. Bit 1 is Clean Map (Ctrl+Shift+M) and bit 2 is set when every unit "
	            "has moved and the main screen waits for the turn's end; they share the word.");
	bool debug = (info.debug_bits & 0xC) == 0xC;
	ImGui::BeginDisabled(platform::clock::deterministic() || !g_probe.set_debug_mode);
	if (ImGui::Checkbox("Debug mode (changes the game)", &debug)) g_probe.set_debug_mode(debug);
	ImGui::EndDisabled();
	help_marker("The game's own debug mode, bits 4 and 8 of debug_bits, as its toggle sets them: "
	            "the whole map, extra information, and commands. Seeing everything changes what the AI chooses, and a "
	            "save carries the bits, so don't use it on a save being investigated. Multiplayer clears it. Not "
	            "available in deterministic mode.");

	ImGui::SeparatorText("Random number generators");
	if (ImGui::Button("Reset counts")) {
		g_game_rng.reset();
		g_crt_rng.reset();
	}
	help_marker("Draws are counted by stepping each generator from the state seen at the last frame to the current "
	            "one, so nothing in the game reports them. A state that can't be reached that way was set (a load, a "
	            "new seed): a jump. Counting starts when the overlay opens.");
	if (ImGui::BeginTable("rng", 5, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit)) {
		ImGui::TableSetupColumn("Generator");
		ImGui::TableSetupColumn("State");
		ImGui::TableSetupColumn("Draws");
		ImGui::TableSetupColumn("Last second");
		ImGui::TableSetupColumn("Jumps");
		ImGui::TableHeadersRow();
		const auto row = [](const char* name, const DrawCounter& d, bool known) {
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			ImGui::TextUnformatted(name);
			ImGui::TableNextColumn();
			if (known) ImGui::Text("%08x", d.state);
			else ImGui::TextDisabled("none yet");
			ImGui::TableNextColumn();
			ImGui::Text("%" PRIu64, d.draws);
			ImGui::TableNextColumn();
			ImGui::Text("%" PRIu64, d.last_second);
			ImGui::TableNextColumn();
			ImGui::Text("%" PRIu64, d.jumps);
		};
		row("Game::random", g_game_rng, true);
		row("C runtime rand", g_crt_rng, info.has_holdrand);
		ImGui::EndTable();
	}

	ImGui::SeparatorText("State hashes");
	if (ImGui::Button("Hash now")) {
		const auto t0 = Clock::now();
		g_hashes.memory = autotest::memory_hash();
		g_hashes.has_value = autotest::value_hash() != nullptr;
		if (g_hashes.has_value) g_hashes.value = autotest::value_hash()(nullptr, g_hashes.elsewhere);
		g_hashes.seconds = seconds_since(t0);
		g_hashes.at = autotest::state_report();
		g_hashes.done = true;
	}
	help_marker("The hashes the script's `hash` step logs: of the memory, and of the game's state by value (the "
	            "golden master's verdict). Comparable with a session's only at the same point of the same session.");
	if (g_hashes.done) {
		ImGui::SameLine();
		ImGui::TextDisabled("(%.0f ms)", g_hashes.seconds * 1000);
		ImGui::Text("memory %016" PRIx64, g_hashes.memory);
		if (g_hashes.has_value)
			ImGui::Text("value  %016" PRIx64 " (%" PRIu64 " pointers as not null)", g_hashes.value, g_hashes.elsewhere);
		ImGui::TextWrapped("at %s", g_hashes.at.c_str());
		if (ImGui::Button("Copy")) {
			char buf[64];
			std::snprintf(buf, sizeof buf, "%016" PRIx64 " %016" PRIx64, g_hashes.memory, g_hashes.value);
			ImGui::SetClipboardText(buf);
		}
	}
}

void inspector_window() {
	if (!g_open.inspector) return;
	first_place(0.3f, 0.0f, 0.4f, 0.75f);
	if (!ImGui::Begin("Inspector", &g_open.inspector)) {
		ImGui::End();
		return;
	}
	if (!autotest::value_hash()) {
		ImGui::TextUnformatted("No value walk in this build.");
		ImGui::End();
		return;
	}
	if (ImGui::Button("Snapshot")) take_snapshot();
	ImGui::SameLine();
	ImGui::Checkbox("Every second", &g_auto_refresh);
	help_marker("A snapshot is the value hash's walk of the game's state (civ3/state/value_hash.cpp): the game, the "
	            "scenario, the players, units, cities, the map and more, each field by its typed view's name. "
	            "Pointers show as what they point to (unit[12]+0x1c). It is read while the game is stopped in its "
	            "message loop or a blit, so it can catch an object half updated. Right-click a value to copy it. The game waits while a "
	            "snapshot is taken (the time is shown): about 0.2 s for a large late game.");
	if (g_auto_refresh && (!g_snap.taken || seconds_since(g_snap_at) >= 1.0)) take_snapshot();
	if (!g_snap.taken) {
		ImGui::TextDisabled("No snapshot yet.");
		ImGui::End();
		return;
	}
	ImGui::Text("%zu values, value hash %016" PRIx64 ", %.0f ms, %.1f s ago", g_snap.lines.size(), g_snap.hash,
	            g_snap.seconds * 1000, seconds_since(g_snap_at));
	ImGui::SetNextItemWidth(-FLT_MIN);
	ImGui::InputTextWithHint("##filter", "search paths and values (e.g. players[1].gold)", g_filter, sizeof g_filter);
	ImGui::BeginChild("tree", ImVec2(0, 0), ImGuiChildFlags_Borders);
	if (g_filter[0]) {
		if (g_matched_filter != g_filter) {
			g_matched_filter = g_filter;
			g_matches.clear();
			g_matches_capped = false;
			for (uint32_t i = 0; i < g_snap.lines.size(); ++i)
				if (contains_nocase(g_snap.path(i), g_filter) || contains_nocase(g_snap.value(i), g_filter)) {
					if (g_matches.size() == 100000) {
						g_matches_capped = true;
						break;
					}
					g_matches.push_back(i);
				}
		}
		ImGui::TextDisabled("%zu%s matches", g_matches.size(), g_matches_capped ? "+" : "");
		ImGuiListClipper clip;
		clip.Begin(static_cast<int>(g_matches.size()));
		while (clip.Step())
			for (int k = clip.DisplayStart; k < clip.DisplayEnd; ++k) {
				const uint32_t i = g_matches[k];
				ImGui::PushID(k);
				const std::string text = line_text(i);
				ImGui::Selectable(text.c_str());
				leaf_context(i, "ctx");
				ImGui::PopID();
			}
	} else {
		draw_children(g_root);
	}
	ImGui::EndChild();
	ImGui::End();
}

rc::LogLevel g_log_show = rc::LogLevel::trace;
char g_log_filter[128] = {};
bool g_log_follow = true;

void log_window() {
	if (!g_open.log) return;
	first_place(0.0f, 0.75f, 0.7f, 0.25f);
	if (!ImGui::Begin("Log", &g_open.log)) {
		ImGui::End();
		return;
	}
	int level = static_cast<int>(rc::log_level());
	ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7);
	if (ImGui::Combo("Logged", &level, "trace\0debug\0info\0warn\0error\0")) rc::set_log_level(static_cast<rc::LogLevel>(level));
	help_marker("What the game logs from now on, to stderr and here (CIV3R_LOG sets it at startup). Debug and trace "
	            "log a lot.");
	ImGui::SameLine();
	int show = static_cast<int>(g_log_show);
	ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7);
	if (ImGui::Combo("Shown", &show, "trace\0debug\0info\0warn\0error\0")) g_log_show = static_cast<rc::LogLevel>(show);
	ImGui::SameLine();
	ImGui::Checkbox("Follow", &g_log_follow);
	ImGui::SameLine();
	if (ImGui::Button("Clear")) g_log.clear();
	ImGui::SameLine();
	if (ImGui::Button("Copy")) {
		std::string all;
		for (const LogLine& l : g_log) {
			char head[32];
			std::snprintf(head, sizeof head, "[%9.3f] %-5s ", l.t, level_name(l.level));
			all += head + l.text + "\n";
		}
		ImGui::SetClipboardText(all.c_str());
	}
	ImGui::SetNextItemWidth(-FLT_MIN);
	ImGui::InputTextWithHint("##logfilter", "filter", g_log_filter, sizeof g_log_filter);
	ImGui::BeginChild("lines", ImVec2(0, 0), ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar);
	std::vector<const LogLine*> shown;
	for (const LogLine& l : g_log)
		if (l.level >= g_log_show && contains_nocase(l.text, g_log_filter)) shown.push_back(&l);
	ImGuiListClipper clip;
	clip.Begin(static_cast<int>(shown.size()));
	while (clip.Step())
		for (int k = clip.DisplayStart; k < clip.DisplayEnd; ++k) {
			const LogLine& l = *shown[k];
			const ImVec4 colour = l.level >= rc::LogLevel::error ? ImVec4(1, 0.4f, 0.4f, 1)
			                      : l.level == rc::LogLevel::warn ? ImVec4(1, 0.8f, 0.3f, 1)
			                      : l.level <= rc::LogLevel::debug ? ImVec4(0.6f, 0.6f, 0.6f, 1)
			                                                       : ImGui::GetStyleColorVec4(ImGuiCol_Text);
			ImGui::TextColored(colour, "[%9.3f] %-5s %s", l.t, level_name(l.level), l.text.c_str());
		}
	if (g_log_follow && ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 1) ImGui::SetScrollHereY(1.0f);
	ImGui::EndChild();
	ImGui::End();
}

void coverage_section() {
	update_coverage();
	ImGui::TextWrapped("%zu of %zu functions called so far; %zu in the last second", g_cov_ever, g_cov_functions,
	                   g_cov_rows.size());
	if (ImGui::BeginTable("cov", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingFixedFit,
	                      ImVec2(0, ImGui::GetTextLineHeightWithSpacing() * 16))) {
		ImGui::TableSetupScrollFreeze(0, 1);
		ImGui::TableSetupColumn("Calls/s");
		ImGui::TableSetupColumn("Total");
		ImGui::TableSetupColumn("Address");
		ImGui::TableSetupColumn("Function", ImGuiTableColumnFlags_WidthStretch);
		ImGui::TableHeadersRow();
		ImGuiListClipper clip;
		clip.Begin(static_cast<int>(g_cov_rows.size()));
		while (clip.Step())
			for (int k = clip.DisplayStart; k < clip.DisplayEnd; ++k) {
				const CoverageRow& r = g_cov_rows[k];
				ImGui::TableNextRow();
				ImGui::TableNextColumn();
				ImGui::Text("%" PRIu64, r.per_second);
				ImGui::TableNextColumn();
				ImGui::Text("%" PRIu64, r.total);
				ImGui::TableNextColumn();
				ImGui::Text("%08x", r.addr);
				ImGui::TableNextColumn();
				ImGui::Text("%s (%s)", r.name, r.module);
			}
		ImGui::EndTable();
	}
}

// The main window: what is small enough to read at a glance, in sections
// that open and close, and the switches for the large windows.
void main_window() {
	// A fixed width that fits the widest section (the heaps table) without
	// wrapping, so opening a section or a number growing a digit moves
	// nothing sideways; the height follows what is open, up to the window's.
	const ImVec2 work = ImGui::GetMainViewport()->WorkSize;
	const float width = std::min(ImGui::GetFontSize() * 44, work.x);
	ImGui::SetNextWindowPos(ImVec2(0, 0), ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowSizeConstraints(ImVec2(width, 0), ImVec2(width, work.y));
	if (!ImGui::Begin("Debug", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
		ImGui::End();
		return;
	}
	// Not "fps": the game draws only what changes, so a still screen is 0.
	ImGui::Text("%u screen updates/s", g_perf.last.game_frames);
	if (platform::clock::deterministic()) {
		ImGui::SameLine();
		ImGui::TextColored(ImVec4(1, 0.8f, 0.3f, 1), platform::clock::watching() ? "watching: input stays here" : "deterministic: input stays here");
	}
	ImGui::Checkbox("Inspector", &g_open.inspector);
	ImGui::SameLine();
	ImGui::Checkbox("Log", &g_open.log);
	if (ImGui::CollapsingHeader("Performance", ImGuiTreeNodeFlags_DefaultOpen)) performance_section();
	if (ImGui::CollapsingHeader("Runtime")) runtime_section();
	if (ImGui::CollapsingHeader("Game")) game_section();
	if (g_has_coverage && ImGui::CollapsingHeader("Coverage")) coverage_section();
	ImGui::End();
}

void damage_marks(const int* damage) {
	if (damage && g_open.damage) g_damage.push_back({damage[0], damage[1], damage[2], damage[3], Clock::now()});
	while (!g_damage.empty() && seconds_since(g_damage.front().at) > 0.5) g_damage.pop_front();
	if (!g_open.damage) {
		g_damage.clear();
		return;
	}
	ImDrawList* dl = ImGui::GetForegroundDrawList();
	for (const DamageMark& d : g_damage) {
		float x0, y0, x1, y1;
		display::screen_to_window(d.x, d.y, &x0, &y0);
		display::screen_to_window(d.x + d.w - 1, d.y + d.h - 1, &x1, &y1);
		const float alpha = 1.0f - static_cast<float>(seconds_since(d.at) / 0.5);
		dl->AddRect(ImVec2(x0, y0), ImVec2(x1, y1), ImGui::GetColorU32(ImVec4(1, 0.2f, 0.8f, alpha)), 0.0f, 2.0f);
	}
}

void common_init(SDL_Window* window, const PresenterInfo& presenter) {
	IMGUI_CHECKVERSION();
	ImGui::CreateContext();
	ImGuiIO& io = ImGui::GetIO();
	// Nothing written next to the game, and the game's cursor stays the game's.
	io.IniFilename = nullptr;
	io.LogFilename = nullptr;
	io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
	ImGui::StyleColorsDark();
	// ImGui works in window coordinates and the backend already renders them
	// at the pixel density (2 on a Retina Mac), so only the part of the display
	// scale that isn't pixel density (Windows' 150%) enlarges the overlay.
	const float density = SDL_GetWindowPixelDensity(window);
	const float scale = std::max(1.0f, SDL_GetWindowDisplayScale(window) / (density > 0 ? density : 1.0f));
	ImGuiStyle& style = ImGui::GetStyle();
	style.ScaleAllSizes(scale);
	style.FontScaleDpi = scale;
	style.FontSizeBase = 15.0f;
	io.Fonts->AddFontDefaultVector();
	g_window = window;
	g_presenter = presenter;
	rc::set_log_sink(log_sink);
	std::vector<rc::coverage::Count> counts;
	rc::coverage::snapshot(counts);
	g_has_coverage = !counts.empty();
}

} // namespace

void set_game_probe(const GameProbe& probe) { g_probe = probe; }

void init_gpu(SDL_Window* window, SDL_GPUDevice* dev, int target_format, const PresenterInfo& info) {
	common_init(window, info);
	ImGui_ImplSDL3_InitForSDLGPU(window);
	ImGui_ImplSDLGPU3_InitInfo gpu{};
	gpu.Device = dev;
	gpu.ColorTargetFormat = static_cast<SDL_GPUTextureFormat>(target_format);
	gpu.MSAASamples = SDL_GPU_SAMPLECOUNT_1;
	ImGui_ImplSDLGPU3_Init(&gpu);
	g_backend = Backend::gpu;
}

void init_renderer(SDL_Window* window, SDL_Renderer* renderer, const PresenterInfo& info) {
	common_init(window, info);
	ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
	ImGui_ImplSDLRenderer3_Init(renderer);
	g_backend = Backend::renderer;
}

void shutdown() {
	if (g_backend == Backend::none) return;
	rc::set_log_sink(nullptr);
	if (g_backend == Backend::gpu) ImGui_ImplSDLGPU3_Shutdown();
	else ImGui_ImplSDLRenderer3_Shutdown();
	ImGui_ImplSDL3_Shutdown();
	ImGui::DestroyContext();
	g_backend = Backend::none;
	g_visible = false;
}

bool visible() { return g_visible; }

bool wants_frame() {
	if (g_erase) return true;
	// The game presents when its screen changes; the overlay's own windows
	// change too, so it redraws at up to 60 frames a second while open.
	return g_visible && seconds_since(g_last_frame) >= 1.0 / 60;
}

bool build(const int* damage_xywh) {
	g_erase = false;
	if (!g_visible || g_backend == Backend::none) return false;
	g_last_frame = Clock::now();
	drain_log();
	if (g_probe.read) {
		GameInfo info{};
		g_probe.read(info);
		g_game_rng.update(info.random);
		if (info.has_holdrand) g_crt_rng.update(info.holdrand);
	}
	if (g_backend == Backend::gpu) ImGui_ImplSDLGPU3_NewFrame();
	else ImGui_ImplSDLRenderer3_NewFrame();
	ImGui_ImplSDL3_NewFrame();
	ImGui::NewFrame();
	// The game hides the host's cursor where it draws its own (the map): the
	// overlay draws one there.
	ImGui::GetIO().MouseDrawCursor = !SDL_CursorVisible();
	if (damage_xywh) {
		g_perf.roll();
		++g_perf.cur.game_frames;
	}
	main_window();
	inspector_window();
	log_window();
	damage_marks(damage_xywh);
	ImGui::Render();
	return ImGui::GetDrawData()->CmdListsCount > 0;
}

void prepare_gpu(SDL_GPUCommandBuffer* cmd) { ImGui_ImplSDLGPU3_PrepareDrawData(ImGui::GetDrawData(), cmd); }

void render_gpu(SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass) {
	ImGui_ImplSDLGPU3_RenderDrawData(ImGui::GetDrawData(), cmd, pass);
}

void render_renderer(SDL_Renderer* renderer) { ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer); }

void note_present(bool presented, double seconds) {
	g_perf.roll();
	Perf::Counts& c = g_perf.cur;
	c.present_s += seconds;
	c.worst_s = std::max(c.worst_s, seconds);
	if (!presented) {
		++c.busy;
		return;
	}
	++c.presented;
	const auto now = Clock::now();
	if (g_perf.last_presented != Clock::time_point{}) {
		g_perf.frame_ms[g_perf.head] = static_cast<float>(std::chrono::duration<double, std::milli>(now - g_perf.last_presented).count());
		g_perf.head = (g_perf.head + 1) % Perf::kHistory;
	}
	g_perf.last_presented = now;
}

namespace {

// Whether the overlay takes a touch's mouse event. A touch moves the pointer
// and presses at once (a tap comes whole as it lifts), so io.WantCaptureMouse,
// which follows the pointer from frame to frame, still describes the touch
// before: the windows under the event decide instead.
bool touch_takes(const SDL_Event& ev) {
	if (ev.type == SDL_EVENT_MOUSE_BUTTON_UP) {
		const uint32_t bit = ev.button.button < 32 ? 1u << ev.button.button : 0;
		const bool held = g_overlay_touch & bit;
		g_overlay_touch &= ~bit;
		return held;
	}
	if (ev.type == SDL_EVENT_MOUSE_MOTION && (g_overlay_touch || g_game_buttons)) return g_overlay_touch;
	const float x = ev.type == SDL_EVENT_MOUSE_MOTION ? ev.motion.x : ev.button.x;
	const float y = ev.type == SDL_EVENT_MOUSE_MOTION ? ev.motion.y : ev.button.y;
	ImGuiWindow* hovered = nullptr;
	ImGui::FindHoveredWindowEx(ImVec2(x, y), true, &hovered, nullptr);
	if (!hovered) return false;
	if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev.button.button < 32) g_overlay_touch |= 1u << ev.button.button;
	return true;
}

} // namespace

bool handle_event(const SDL_Event& ev) {
	if (g_backend == Backend::none) return false;
	bool keyboard = false, mouse = false, from_script = false;
	switch (ev.type) {
	case SDL_EVENT_KEY_DOWN:
	case SDL_EVENT_KEY_UP:
		keyboard = true;
		from_script = ev.key.which == autotest::kScriptDevice;
		break;
	case SDL_EVENT_TEXT_INPUT:
	case SDL_EVENT_TEXT_EDITING: keyboard = true; break;
	case SDL_EVENT_MOUSE_MOTION:
		mouse = true;
		from_script = ev.motion.which == autotest::kScriptDevice;
		break;
	case SDL_EVENT_MOUSE_BUTTON_DOWN:
	case SDL_EVENT_MOUSE_BUTTON_UP:
		mouse = true;
		from_script = ev.button.which == autotest::kScriptDevice;
		break;
	case SDL_EVENT_MOUSE_WHEEL:
		mouse = true;
		from_script = ev.wheel.which == autotest::kScriptDevice;
		break;
	default: break;
	}
	// The script's input is the game's, always.
	if (from_script) return false;
	// The mouse platform/touch.h makes of a touch screen or a pen.
	const bool touch = (ev.type == SDL_EVENT_MOUSE_MOTION && ev.motion.which == SDL_TOUCH_MOUSEID) ||
	                   ((ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN || ev.type == SDL_EVENT_MOUSE_BUTTON_UP) && ev.button.which == SDL_TOUCH_MOUSEID);

	// The key left of 1, wherever the layout puts its symbol: a scancode is a
	// position. It never reaches the game. Apple's ISO keyboards report it as
	// the key beside left Shift and the other way round, which SDL undoes on
	// macOS but can't on iPadOS, where nothing tells an ISO keyboard from
	// another: there both are the toggle.
#ifdef SDL_PLATFORM_IOS
	constexpr SDL_Scancode kToggleIso = SDL_SCANCODE_NONUSBACKSLASH;
#else
	constexpr SDL_Scancode kToggleIso = SDL_SCANCODE_GRAVE;
#endif
	if ((ev.type == SDL_EVENT_KEY_DOWN || ev.type == SDL_EVENT_KEY_UP) &&
	    (ev.key.scancode == SDL_SCANCODE_GRAVE || ev.key.scancode == kToggleIso)) {
		if (ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat) {
			g_visible = !g_visible;
			if (g_visible) {
				g_game_rng.reset();
				g_crt_rng.reset();
			} else {
				g_erase = true;
				g_overlay_touch = 0;
				if (SDL_TextInputActive(g_window)) SDL_StopTextInput(g_window);
			}
		}
		return true;
	}

	// Releases of what went down for the game go to the game.
	if (ev.type == SDL_EVENT_MOUSE_BUTTON_UP && ev.button.button < 32 && (g_game_buttons >> ev.button.button & 1)) {
		g_game_buttons &= ~(1u << ev.button.button);
		if (g_visible) ImGui_ImplSDL3_ProcessEvent(&ev);
		return false;
	}
	if (ev.type == SDL_EVENT_KEY_UP && ev.key.scancode < SDL_SCANCODE_COUNT && g_game_keys[ev.key.scancode]) {
		g_game_keys[ev.key.scancode] = false;
		if (g_visible) ImGui_ImplSDL3_ProcessEvent(&ev);
		return false;
	}

	bool take = false;
	if (g_visible) {
		ImGui_ImplSDL3_ProcessEvent(&ev);
		const ImGuiIO& io = ImGui::GetIO();
		if (platform::clock::deterministic()) take = keyboard || mouse; // the session's input is its script's
		else if (touch) take = touch_takes(ev);
		else if (mouse) take = io.WantCaptureMouse && !(ev.type == SDL_EVENT_MOUSE_MOTION && g_game_buttons);
		else if (keyboard) take = io.WantCaptureKeyboard || io.WantTextInput;
	}
	if (take) return true;
	if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev.button.button < 32) g_game_buttons |= 1u << ev.button.button;
	if (ev.type == SDL_EVENT_KEY_DOWN && ev.key.scancode < SDL_SCANCODE_COUNT) g_game_keys[ev.key.scancode] = true;
	return false;
}

} // namespace platform::host::overlay
