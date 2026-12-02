#include "window/native.h"

#include "civ3-core/src/bridge.rs.h"
#include "civ3-window/src/bridge.rs.h"
#include "core/profile.h"
#include "platform/clipboard.h"
#include "platform/dialog.h"
#include "platform/gesture.h"
#include "platform/host/autotest.h"
#include "platform/host/config.h"
#include "platform/host/display.h"
#include "platform/host/game_window.h"
#include "platform/host/overlay.h"
#include "platform/host/process.h"
#include "platform/host/rounds.h"
#include "platform/host/sound.h"
#include "platform/host/timers.h"
#include "platform/keyboard.h"
#include "platform/log.h"
#include "platform/net.h"
#include "platform/touch.h"
#include "platform/window.h"
#include "video/render2d.h"

#include <bit>
#include <string_view>

#ifdef SDL_PLATFORM_IOS
#include "haptic_ios.h"
#endif

namespace platform {

namespace {
namespace bridge = window_bridge;

rust::Slice<const uint8_t> bytes(std::string_view text) {
	return {reinterpret_cast<const uint8_t*>(text.data()), text.size()};
}

rust::Vec<uint8_t> owned_bytes(std::string_view text) {
	rust::Vec<uint8_t> out;
	out.reserve(text.size());
	for (const auto byte : bytes(text)) out.push_back(byte);
	return out;
}

std::string_view text(const rust::Vec<uint8_t>& bytes) {
	return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
}

bridge::Rect encode(Rect r) { return {r.left, r.top, r.right, r.bottom}; }
Rect decode(bridge::Rect r) { return {r.left, r.top, r.right, r.bottom}; }

bridge::NativeMode encode(display::Mode m) { return {m.width, m.height, m.bpp, m.hz}; }
display::Mode decode(bridge::NativeMode m) { return {m.width, m.height, m.bpp, m.hz}; }

bridge::NativeEvent encode(const window::Event& e) {
	return {static_cast<uint8_t>(e.type), static_cast<uint32_t>(e.key), e.system, e.character,
	        static_cast<uint32_t>(e.button), e.x, e.y, e.wheel, e.width, e.height, e.active,
	        encode(e.area), reinterpret_cast<std::size_t>(e.tick_object), reinterpret_cast<std::size_t>(e.timer.tick),
	        reinterpret_cast<std::size_t>(e.timer.user), e.timer_id, e.scancode, e.modifiers};
}

window::Event decode(const bridge::NativeEvent& e) {
	window::Event out{static_cast<window::Event::Type>(e.kind)};
	out.key = static_cast<input::Key>(e.key);
	out.system = e.system;
	out.character = e.character;
	out.button = static_cast<input::Button>(e.button);
	out.x = e.x;
	out.y = e.y;
	out.wheel = e.wheel;
	out.width = e.width;
	out.height = e.height;
	out.active = e.active;
	out.area = decode(e.area);
	out.tick_object = reinterpret_cast<void*>(e.tick_object);
	out.timer = {reinterpret_cast<decltype(out.timer.tick)>(e.timer_tick), reinterpret_cast<void*>(e.timer_user)};
	out.timer_id = e.timer_id;
	out.scancode = e.scancode;
	out.modifiers = e.modifiers;
	return out;
}

} // namespace

namespace window_bridge {

class StillCall {
public:
	const window::Still& call;
};

NativeConfig native_config() {
	const auto& c = host::config();
	return {c.fullscreen, c.high_dpi, c.game_width, c.game_height, c.scale, c.keep_aspect, c.integer_scale,
	        static_cast<uint8_t>(c.backend), static_cast<uint8_t>(c.present_mode), c.frames_in_flight,
	        c.window_width, c.window_height};
}

rust::Vec<uint8_t> native_gpu_driver() { return owned_bytes(host::config().gpu_driver); }
int32_t native_update_rate() { return host::config().update_rate; }
bool game_chooses_display() { return host::game_chooses_display(); }
uint32_t native_tick_count() { return host::tick_count(); }
void register_window_save() { host::at_process_exit(save_window_size_on_exit); }
void save_window_size(int32_t width, int32_t height) { host::save_window_size(width, height); }

void exit_from_window() {
	PLATFORM_INFO("window closed; exiting");
	host::process_exit(0);
}

void deliver(std::size_t handler, const NativeEvent& event) {
	reinterpret_cast<window::Handler>(handler)(decode(event));
}

bool run_close_handler(std::size_t handler) {
	return reinterpret_cast<host::game_window::CloseHandler>(handler)();
}

void timer_tick(std::size_t tick, uint32_t id, std::size_t user) {
	reinterpret_cast<decltype(timer::Callback::tick)>(tick)(id, reinterpret_cast<void*>(user));
}

void run_due_timers() { host::timers::run_due(); }
void dispatch_network() { net::dispatch(); }
void advance_audio() { host::snd::advance_virtual_time(); }
void autotest_tick() { host::autotest::tick(); }
uint64_t next_threaded_due() { return host::timers::next_due_us(); }
uint64_t next_net_due() { return net::next_due_us(); }
uint64_t next_autotest_due() { return host::autotest::next_due_us(); }
void wait_begin() { host::autotest::wait_begin(); }
void wait_end() { host::autotest::wait_end(); }
void polled() { host::autotest::polled(); }
bool save_screenshot(rust::Slice<const uint8_t> path) {
	return host::autotest::save_screenshot(std::string(reinterpret_cast<const char*>(path.data()), path.size()));
}
uint64_t screen_digest() { return host::autotest::screen_digest(); }
uint64_t native_memory_hash(uint64_t& bytes) { return host::rounds::memory_hash(&bytes); }

void forget_waiting_rows() { surface::forget_waiting_rows(); }
void convert_waiting_rows(rust::Slice<uint32_t> pixels, uint32_t width, uint32_t height) {
	surface::convert_waiting_rows({pixels.data(), pixels.size()}, width, height);
}
uint64_t profile_begin(uint64_t& children) { return core_bridge::profile_begin_span(children); }
void profile_end(uint64_t start, uint64_t children) {
	constexpr auto presentation = static_cast<uint8_t>(host::profile::Phase::Present);
	core_bridge::profile_end_span(presentation, start, children);
}

bool still_at(const StillCall& still, uint32_t first, uint32_t& until) {
	const auto deadline = still.call(first);
	if (!deadline) return false;
	until = *deadline;
	return true;
}

bool overlay_handle_event(std::size_t event) {
	return host::overlay::handle_event(*reinterpret_cast<const SDL_Event*>(event));
}
void overlay_init_gpu(std::size_t window, std::size_t device, int32_t format, rust::Str api, rust::Str gpu, rust::Str mode) {
	host::overlay::init_gpu(reinterpret_cast<SDL_Window*>(window), reinterpret_cast<SDL_GPUDevice*>(device), format,
	                        {std::string(api), std::string(gpu), std::string(mode)});
}
void overlay_init_renderer(std::size_t window, std::size_t renderer, rust::Str api, rust::Str mode) {
	host::overlay::init_renderer(reinterpret_cast<SDL_Window*>(window), reinterpret_cast<SDL_Renderer*>(renderer),
	                             {std::string(api), {}, std::string(mode)});
}
void overlay_shutdown() { host::overlay::shutdown(); }
bool overlay_wants_frame() { return host::overlay::wants_frame(); }
bool overlay_build(bool damaged, const Rect& area) {
	const int xywh[] = {area.left, area.top, area.right - area.left, area.bottom - area.top};
	return host::overlay::build(damaged ? xywh : nullptr);
}
void overlay_prepare_gpu(std::size_t cmd) { host::overlay::prepare_gpu(reinterpret_cast<SDL_GPUCommandBuffer*>(cmd)); }
void overlay_render_gpu(std::size_t cmd, std::size_t pass) {
	host::overlay::render_gpu(reinterpret_cast<SDL_GPUCommandBuffer*>(cmd), reinterpret_cast<SDL_GPURenderPass*>(pass));
}
void overlay_render_renderer(std::size_t renderer) { host::overlay::render_renderer(reinterpret_cast<SDL_Renderer*>(renderer)); }
void overlay_note_present(bool presented, double seconds) { host::overlay::note_present(presented, seconds); }

void haptic_long_press() {
#ifdef SDL_PLATFORM_IOS
	haptic::long_press();
#endif
}

} // namespace window_bridge

namespace host::display {

void init() { bridge::display_init(); }
bool ready() { return bridge::display_ready(); }
Mode desktop_mode() { return decode(bridge::desktop_mode()); }
Mode current_mode() { return decode(bridge::current_mode()); }
const std::vector<Mode>& modes() {
	// The native view remains valid until a refit adds to the mode list.
	static thread_local std::vector<Mode> view;
	const auto modes = bridge::display_modes();
	for (auto i = view.size(); i < modes.size(); ++i) view.push_back(decode(modes[i]));
	return view;
}
bool set_mode(const Mode& mode) { return bridge::set_mode(encode(mode)); }
void restore_desktop_mode() { bridge::restore_desktop_mode(); }

uint32_t* screen() { return bridge::screen(true); }
uint32_t screen_pitch() { return bridge::screen_pitch(); }
std::span<uint32_t> screen_without_waiting() {
	const auto mode = bridge::current_mode();
	return {bridge::screen(false), static_cast<std::size_t>(mode.width) * mode.height};
}
bool shows_screen() { return bridge::shows_screen(); }
void damage(int x, int y, int w, int h) { bridge::damage(x, y, w, h); }
void present(bool force) { bridge::present(force); }
double paced_rate() { return bridge::paced_rate(); }
bool handle_event(const SDL_Event& ev) { return bridge::display_event(reinterpret_cast<std::size_t>(&ev)); }
bool fit_wanted() { return bridge::fit_wanted(); }
std::optional<std::pair<uint32_t, uint32_t>> refit() {
	const auto size = bridge::refit();
	if (!size.width) return std::nullopt;
	return std::pair{size.width, size.height};
}
void request_fit(uint32_t width, uint32_t height) { bridge::request_fit(width, height); }
bool fullscreen() { return bridge::fullscreen(); }
void set_fullscreen(bool on) { bridge::set_fullscreen(on); }
void apply_settings() { bridge::apply_settings(); }

bool window_to_screen(float wx, float wy, int* sx, int* sy) {
	const auto p = bridge::window_to_screen(wx, wy);
	*sx = p.point.x;
	*sy = p.point.y;
	return p.inside;
}
void screen_to_window(int sx, int sy, float* wx, float* wy) {
	const auto p = bridge::screen_to_window(sx, sy);
	*wx = p.x;
	*wy = p.y;
}

SDL_Window* window() { return reinterpret_cast<SDL_Window*>(bridge::sdl_window()); }
void set_title(const char* title) { bridge::set_title(bytes(title)); }
void show() { bridge::show_display(); }
void set_cursor_visible(bool visible) { bridge::set_cursor_visible(visible); }
void set_cursor_clip(bool clip) { bridge::set_cursor_clip(clip); }
bool save_presented(const std::string& path, int width, int height) { return bridge::save_presented(bytes(path), width, height); }

} // namespace host::display

namespace display {

std::span<const Mode> modes() { host::display::init(); return host::display::modes(); }
Mode current_mode() { host::display::init(); return host::display::current_mode(); }
Mode desktop_mode() { host::display::init(); return host::display::desktop_mode(); }
bool set_mode(const Mode& mode) {
	host::rounds::effect("display::set_mode");
	return host::display::set_mode(mode);
}
void restore_desktop_mode() {
	host::rounds::effect("display::restore_desktop_mode");
	host::display::restore_desktop_mode();
}
Size screen_size() { const auto mode = current_mode(); return {mode.width, mode.height}; }
bool fit_wanted() { return bridge::fit_wanted(); }
std::optional<Size> refit() {
	host::rounds::effect("display::refit");
	const auto size = bridge::refit_clamp_pointer();
	if (!size.width) return std::nullopt;
	return Size{size.width, size.height};
}

} // namespace display

namespace window {

Opened open(const char* title, Handler handler) {
	const auto size = bridge::open_window(bytes(title), reinterpret_cast<std::size_t>(handler));
	return {static_cast<int32_t>(size.width), static_cast<int32_t>(size.height)};
}
void close() { bridge::close_window(); }
bool show() { return bridge::show_window(); }
bool set_bounds(const Rect& bounds) { return bridge::set_bounds(encode(bounds)); }
std::optional<Rect> bounds() {
	const auto placed = host::game_window::placement();
	return placed ? std::optional{placed->frame} : std::nullopt;
}
void invalidate(const Rect* area) { bridge::invalidate(area != nullptr, area ? encode(*area) : bridge::Rect{}); }
Point pointer() { const auto p = bridge::pointer(); return {p.x, p.y}; }
bool has_focus() { return bridge::has_focus(); }
bool peek(Event& out, Filter filter, bool remove) {
	bridge::NativeEvent event{};
	// Filter is one word of event-type bits, shared with the Rust queue.
	if (!bridge::peek(event, std::bit_cast<uint32_t>(filter), remove)) return false;
	out = decode(event);
	return true;
}
bool wait() { return bridge::wait(); }
void translate(const Event& event) { bridge::translate(encode(event)); }
void dispatch(const Event& event) { bridge::dispatch(encode(event)); }
bool post_key_down(input::Key key) { return bridge::post_key_down(static_cast<uint32_t>(key)); }
bool post_timer_tick(void* object) { return bridge::post_timer_tick(reinterpret_cast<std::size_t>(object)); }
uint64_t begin_round_loop() { return bridge::begin_round_loop(); }
void frame_wait(Round round, uint64_t invocation, Still still) {
	bridge::frame_wait(round.address(), invocation, bridge::StillCall{still});
}

} // namespace window

namespace host::game_window {

std::optional<Placement> placement() {
	bridge::NativePlacement placed{};
	if (!bridge::window_placement(placed)) return std::nullopt;
	return Placement{decode(placed.frame), placed.painting_active ? std::optional{decode(placed.painting)} : std::nullopt};
}
input::SystemCursor shown_cursor() { return static_cast<input::SystemCursor>(bridge::shown_cursor()); }
void queue_focus(bool gained) { bridge::queue_focus(gained); }
void queue_close() { bridge::queue_close(); }
void post_display_change() { bridge::post_display_change(); }
void set_close_handler(CloseHandler handler) { bridge::set_close_handler(reinterpret_cast<std::size_t>(handler)); }

} // namespace host::game_window

namespace timer {

uint32_t start(Firing firing, uint32_t interval, bool periodic, Callback callback) {
	host::rounds::effect("timer::start");
	if (firing == Firing::threaded) return host::start_threaded_timer(interval, periodic, callback);
	return bridge::start_queued_timer(interval, reinterpret_cast<std::size_t>(callback.tick),
	                                 reinterpret_cast<std::size_t>(callback.user));
}
bool cancel(Firing firing, uint32_t id) {
	host::rounds::effect("timer::cancel");
	if (firing == Firing::threaded) return host::cancel_threaded_timer(id);
	return bridge::cancel_queued_timer(id);
}

} // namespace timer

namespace input {

bool is_key_down(Key key) { return bridge::async_key(static_cast<uint32_t>(key)); }
bool was_key_down(Key key) { return bridge::previous_key(static_cast<uint32_t>(key)); }
bool is_key_toggled(Key key) { return bridge::toggled_key(static_cast<uint32_t>(key)); }
bool is_mouse_button_down(Button button) { return is_key_down(static_cast<Key>(button)); }
uint32_t key_to_char(Key key) { return bridge::key_to_char(static_cast<uint32_t>(key)); }
SystemCursor set_cursor(SystemCursor cursor) { return static_cast<SystemCursor>(bridge::set_cursor(static_cast<uint32_t>(cursor))); }
SystemCursor cursor() { return static_cast<SystemCursor>(bridge::cursor()); }
int32_t show_cursor(bool visible) { return bridge::show_cursor(visible); }
bool confine_cursor(bool confined) { return bridge::confine_cursor(confined); }

} // namespace input

void keyboard::translate(SDL_KeyboardEvent& event) { bridge::translate_keyboard(reinterpret_cast<std::size_t>(&event)); }

namespace clipboard {

bool set(std::string_view value) { return bridge::clipboard_set(bytes(value)); }
bool read(const std::function<void(std::string_view)>& receive) {
	const auto value = bridge::clipboard_read();
	if (value.chosen) receive(text(value.path));
	return true;
}

} // namespace clipboard

namespace dialog {

std::optional<std::string> choose(const Request& request) {
	std::vector<bridge::DialogFilter> filters;
	filters.reserve(request.filters.size());
	for (const auto& filter : request.filters) filters.push_back({owned_bytes(filter.description), owned_bytes(filter.patterns)});
	const auto answer = bridge::dialog_choose(request.kind == Kind::save, {filters.data(), filters.size()},
	                                          bytes(request.file), bytes(request.folder), bytes(request.extension));
	if (!answer.chosen) return std::nullopt;
	return std::string(text(answer.path));
}
void answer(std::optional<std::string> path) {
	bridge::dialog_answer(path.has_value(), bytes(path ? std::string_view(*path) : std::string_view{}));
}
Response message(const char* body, const char* caption, Buttons buttons, Icon icon) {
	return static_cast<Response>(bridge::dialog_message(bytes(body), bytes(caption), buttons == Buttons::abort_retry_ignore,
	                                                    static_cast<uint8_t>(icon)));
}

} // namespace dialog

namespace gesture {

// Keep the value type in the native API usable by the existing callers and
// tests. Its storage is marshalled by value into the same recognizer as SDL.
#define APPLY_GESTURE(operation, contact, px, py, time, is_pen, out)                                                       \
	bridge::GestureState storage{p_.slop, p_.long_press_us, p_.double_tap_us, p_.double_tap_slop,                  \
	                             static_cast<uint8_t>(state_), id_, t0_, pen_, x0_, y0_, x_, y_, have_tap_,       \
	                             tap_t_, tap_x_, tap_y_};                                                        \
	for (const auto& action : bridge::gesture_apply(storage, operation, contact, px, py, time, is_pen))                      \
		out.push_back({static_cast<Action::Kind>(action.kind), action.right ? Button::right : Button::left,       \
		               action.x, action.y});                                                                    \
	state_ = static_cast<State>(storage.state);                                                                 \
	id_ = storage.id;                                                                                           \
	t0_ = storage.start;                                                                                        \
	pen_ = storage.pen;                                                                                         \
	x0_ = storage.x0;                                                                                           \
	y0_ = storage.y0;                                                                                           \
	x_ = storage.x;                                                                                             \
	y_ = storage.y;                                                                                             \
	have_tap_ = storage.have_tap;                                                                                \
	tap_t_ = storage.tap_t;                                                                                     \
	tap_x_ = storage.tap_x;                                                                                     \
	tap_y_ = storage.tap_y

void Recognizer::down(uint64_t id, float x, float y, uint64_t now, bool pen, std::vector<Action>& out) {
	APPLY_GESTURE(0, id, x, y, now, pen, out);
}
void Recognizer::move(uint64_t id, float x, float y, std::vector<Action>& out) {
	APPLY_GESTURE(1, id, x, y, 0, false, out);
}
void Recognizer::up(uint64_t id, float x, float y, uint64_t now, std::vector<Action>& out) {
	APPLY_GESTURE(2, id, x, y, now, false, out);
}
void Recognizer::cancel(std::vector<Action>& out) { APPLY_GESTURE(3, 0, 0, 0, 0, false, out); }
void Recognizer::tick(uint64_t now, std::vector<Action>& out) { APPLY_GESTURE(4, 0, 0, 0, now, false, out); }

#undef APPLY_GESTURE

} // namespace gesture

namespace touch {

namespace {
void append(const rust::Vec<bridge::TouchMouse>& generated, std::vector<SDL_Event>& out) {
	for (const auto& mouse : generated) {
		const auto& a = mouse.action;
		SDL_Event event{};
		if (a.kind == gesture::Action::move) {
			event.type = SDL_EVENT_MOUSE_MOTION;
			event.motion.windowID = mouse.window_id;
			event.motion.which = mouse.device;
			event.motion.x = a.x;
			event.motion.y = a.y;
		} else {
			const bool down = a.kind == gesture::Action::down;
			event.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
			event.button.windowID = mouse.window_id;
			event.button.which = mouse.device;
			event.button.button = a.right ? SDL_BUTTON_RIGHT : SDL_BUTTON_LEFT;
			event.button.down = down;
			event.button.clicks = 1;
			event.button.x = a.x;
			event.button.y = a.y;
		}
		out.push_back(event);
	}
}
} // namespace

bool is_input(const SDL_Event& event) { return bridge::touch_is_input(event.type); }
void handle(const SDL_Event& event, uint64_t now, std::vector<SDL_Event>& out) {
	append(bridge::touch_handle(reinterpret_cast<std::size_t>(&event), now), out);
}
void tick(uint64_t now, std::vector<SDL_Event>& out) { append(bridge::touch_tick(now), out); }
uint64_t deadline_us() { return bridge::touch_deadline(); }
void cancel(std::vector<SDL_Event>& out) { append(bridge::touch_cancel(), out); }

} // namespace touch

namespace host::rounds {

void reading(uint32_t ms) { bridge::round_reading(ms); }
void untimed_reading() { bridge::round_untimed_reading(); }
void game_code_ran() { bridge::round_game_code_ran(); }
void effect(const char* what) { bridge::round_effect(reinterpret_cast<std::size_t>(what)); }
uint64_t effects() { return bridge::round_effects(); }
const char* last_effect() { return reinterpret_cast<const char*>(bridge::round_last_effect()); }
platform::rounds::Seen take(uint32_t token, uint64_t invocation) {
	const auto round = bridge::round_take(token, invocation);
	return {round.same_loop, round.readings, round.first, round.last, round.untimed, round.game_code_ran};
}
void sleeping(bool on) { bridge::round_sleeping(on); }
bool game_code_ran_since_take() { return bridge::round_game_code_ran_since_take(); }

} // namespace host::rounds

} // namespace platform
