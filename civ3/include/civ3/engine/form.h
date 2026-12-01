// The engine's windows: Window, its list of child controls, and Form
// (Window + Surface), which the interface's controls and screens derive from.
#pragma once

#include "civ3/engine/pcx.h"
#include "civ3/engine/regions.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/engine/window_hooks.h"
#include "civ3/engine/timer.h"
#include "civ3/exe_names.h"
#include "civ3/by_value.h"
#include "civ3/classes.h"
#include "civ3/engine/drawing.h"

#include <memory>

namespace civ3::engine {
struct WindowFrameMetrics;
}

namespace civ3 {

struct ScrollBar;

// Circular linked list of child controls owned by a Window.
struct ControlList {
	virtual Vtable class_vtable() const;
	Vtable vtable() const { return class_vtable(); }
	struct ControlNode* first;   // 0x04
	struct ControlNode* cursor;  // 0x08
	int32_t count;                     // 0x0c
	int32_t index;                     // 0x10
	Arena* arena;                // 0x14, null for malloc-owned nodes
	CIV3_FIELDS(vtable, first, cursor, count, index, arena)

	ControlList();
	virtual ~ControlList();

	static constexpr uint32_t node_control = 0x04, node_next = 0x0c;
};

// Base UI window (0x274 bytes); geometry in screen pixels.
struct Window : WindowHooks {
	Vtable class_vtable() const override;
	// The supplied companion receives the window being created at slot 0x170.
	virtual uint32_t attach_window(Window*);
	virtual Window* inherited_scroll_bar();
	virtual Window* detach_scroll_bar(Window*);
	void delete_instance(uint32_t) override;
	virtual uint32_t is_running_modal();
	virtual uint32_t input_wheel(int32_t, int32_t, int32_t);
	virtual uint32_t input_move(int32_t, int32_t, uint32_t);
	virtual void input_leave(int32_t, int32_t);
	virtual void input_key(uint32_t, uint32_t);
	virtual uint32_t input_character(uint32_t);
	virtual void input_left_down(uint32_t, int32_t, int32_t, uint32_t);
	virtual uint32_t input_left_up(int32_t, int32_t, uint32_t);
	virtual void input_right_down(uint32_t, int32_t, int32_t, uint32_t);
	virtual uint32_t input_right_up(int32_t, int32_t, uint32_t);
	virtual int32_t hit_frame(int32_t, int32_t);
	// Button input notifies its parent with the control ID.
	virtual void button_hovered(int32_t, uint32_t);
	virtual uint32_t button_repeated(int32_t);
	virtual void button_released(int32_t);
	virtual void button_pressed(int32_t);
	virtual void button_state(int32_t, int32_t);
	virtual uint32_t draw_button_text(Window*, const char*, int32_t);
	virtual void menu_to_screen(int32_t*, int32_t*);
	virtual void advisor_screen_made();
	virtual uint32_t invoke_button(int32_t);
	virtual void advance_focus();
	virtual uint32_t region_mouse_move(uint32_t, uint32_t, UiRect*);
	virtual void mouse_move(uint32_t, uint32_t);
	virtual void alternate_mouse_move(uint32_t, uint32_t);
	virtual uint32_t follow_number_link(uint32_t, int32_t);
	virtual uint32_t follow_name_link(uint32_t, const char*);
	virtual uint32_t release_key(uint32_t);
	virtual uint32_t press_key(uint32_t);
	// The file window creates its bar (0x004a0940); the base answers zero.
	virtual ScrollBar* make_scroll_bar();
	// The base returns its argument (0x004115f0), the file window zero.
	virtual uint32_t translate_control_value(uint32_t);
	// A parent may paint a child's background (check_box_paint).
	virtual uint32_t draw_control_background(Window*);
	virtual uint32_t draw_control_row(Window*, int32_t, uint32_t, UiRect*);
	// Window input routes these slots with the pointer's client coordinates.
	virtual uint32_t left_button_up(int32_t, int32_t);
	virtual uint32_t left_button_down(int32_t, int32_t);
	virtual uint32_t left_double_click(int32_t, int32_t);
	// list_box_scroll reads a signed operation and position at slot 0xe8.
	virtual uint32_t scroll_tracked(int32_t, int32_t);
	virtual uint32_t scroll_moved(int32_t, int32_t);
	// ListBox::select_row reports the selected ID, then the ID and notice flag.
	virtual void list_selection_notice(int32_t, uint32_t);
	virtual void list_selection(int32_t);
	virtual void list_row_notice(int32_t, uint32_t);
	virtual void list_row_chosen(int32_t);
	virtual void adjust_resize(int32_t*, int32_t*, uint32_t*);
	virtual void resized(uint32_t, uint32_t);
	virtual uint32_t has_drawing_surface();
	virtual void draw_frame();
	virtual void draw_frame_surfaces(int32_t);
	virtual void present_frame_part(Surface*, int32_t);
	virtual void paint_surface(UiRect*);
	virtual void paint_frame(UiRect*, int32_t);
	virtual uint32_t close();
	virtual void closing();
	virtual uint32_t end_modal();
	virtual void focus(Window*);
	virtual uint32_t key_down(uint32_t, int32_t);
	virtual uint32_t open(uint32_t);
	virtual void opening();
	virtual void paint();
	virtual uint32_t present();
	virtual uint32_t refresh();
	virtual void released();
	virtual void reset();
	virtual uint32_t resize(int32_t, int32_t, uint32_t, uint32_t);
	virtual int32_t run(uint32_t, uint32_t, uint32_t);
	// Modal loop overload taking (flags, poll_callback, companion_window).
	virtual int32_t run_polled(uint32_t, uint32_t (*)(), Window*);
	virtual void set_focus(uint32_t);
	// The size conversions at 0x00606430 and 0x00606500 use this extent.
	virtual uint32_t frame_extent();
	virtual uint32_t region_left_double_click(uint32_t, uint32_t, UiRect*);
	virtual void alternate_left_double_click(uint32_t, uint32_t);
	virtual uint32_t region_right_double_click(uint32_t, uint32_t, UiRect*);
	virtual void right_double_click(uint32_t, uint32_t);
	virtual void alternate_right_double_click(uint32_t, uint32_t);
	virtual uint32_t region_left_up(uint32_t, uint32_t, UiRect*);
	virtual void alternate_left_up(uint32_t, uint32_t);
	virtual uint32_t region_left_down(uint32_t, uint32_t, UiRect*);
	virtual void alternate_left_down(uint32_t, uint32_t);
	virtual uint32_t region_left_released(uint32_t, uint32_t, UiRect*);
	virtual uint32_t left_released(int32_t, int32_t);
	virtual void alternate_left_released(uint32_t, uint32_t);
	virtual uint32_t region_right_up(uint32_t, uint32_t, UiRect*);
	virtual void right_up(uint32_t, uint32_t);
	virtual void alternate_right_up(uint32_t, uint32_t);
	virtual uint32_t region_right_down(uint32_t, uint32_t, UiRect*);
	virtual void right_down(uint32_t, uint32_t);
	virtual void alternate_right_down(uint32_t, uint32_t);
	virtual uint32_t region_right_released(uint32_t, uint32_t, UiRect*);
	virtual void right_released(uint32_t, uint32_t);
	virtual void alternate_right_released(uint32_t, uint32_t);
	uint32_t flags;                    // 0x09c
	uint32_t style;                    // 0x0a0, Window::Style
	uint32_t blit_alpha;               // 0x0a4, also used by hit testing
	uint32_t blit_filter;              // 0x0a8, 0x0060297b
	uint32_t blit_shade;               // 0x0ac, 0x0060298c
	Window* routing_root;        // 0x0b0
	uint32_t routing_related[2];       // 0x0b4
	RegionMap regions;          // 0x0bc, hit targets for pointer events
	Surface* frame_surfaces[4];  // 0x11c
	Window* companion;           // 0x12c, moved with this window
	struct Form* parent;         // 0x130, or null for top-level
	ControlList controls;       // 0x134, cursor points to focused control

	char* title;                 // 0x14c, heap string or null
	Window* caption_buttons[3];  // 0x150
	Window* refreshed_with;      // 0x15c
	uint32_t client_background_color;  // 0x160, 0x0060822f
	DrawingFont* title_font;     // 0x164
	Sprite* background_sprite;   // 0x168
	uint32_t background_color;         // 0x16c
	int32_t title_colors[4];           // 0x170
	int32_t frame_width;               // 0x180
	int32_t frame_top;                 // 0x184
	int32_t frame_bottom;              // 0x188
	uint32_t frame_light;              // 0x18c
	uint32_t frame_dark;               // 0x190
	int32_t frame_margin;              // 0x194
	int32_t title_indent;              // 0x198
	Surface* client_background_surface; // 0x19c, 0x006081cf
	uint32_t center_client_background; // 0x1a0, 0x00608309
	int32_t minimum_frame_width;       // 0x1a4
	int32_t minimum_frame_height;      // 0x1a8
	// Requested creation rect and current screen rect (right/bottom exclusive).
	int32_t area_left;                 // 0x1ac
	int32_t area_top;                  // 0x1b0
	int32_t area_right;                // 0x1b4
	int32_t area_bottom;               // 0x1b8
	int32_t left;                      // 0x1bc
	int32_t top;                       // 0x1c0
	int32_t right;                     // 0x1c4
	int32_t bottom;                    // 0x1c8
	UiRect initial_area;        // 0x1cc
	UiRect clip_area;           // 0x1dc
	int32_t caption_hit_height;        // 0x1ec
	int32_t resize_hit_width;          // 0x1f0
	int32_t resize_parameters[4];      // 0x1f4
	uint32_t cursor_flags;             // 0x204
	Sprite* cursor_image;        // 0x208
	int32_t cursor_x;                  // 0x20c
	int32_t cursor_y;                  // 0x210
	void* cursor_214;            // 0x214
	uint32_t system_cursor;            // 0x218
	uint32_t layout_state;             // 0x21c
	uint32_t state;                    // 0x220, Window::State
	Window** descendants;  // 0x224
	int32_t descendant_capacity;       // 0x228
	int32_t descendant_count;          // 0x22c
	void (*resize_callback)(uint32_t, uint32_t); // 0x230, (width, height)
	uint32_t unknown_234;              // 0x234
	void (*unknown_238)(uint32_t, uint32_t); // 0x238, (x, y)
	// cdecl callbacks invoked before virtual dispatch.
	// 0x23c, each of its own type by its event: read as that type.
	void (*input_callbacks[11])();
	uint32_t unknown_268;              // 0x268
	Window* scroll_v;            // 0x26c
	Window* scroll_h;            // 0x270
	CIV3_FIELDS(vtable, hook4, hook8, opened_hook, closed_hook, event_hooks, flags, style, regions, parent, controls, title, refreshed_with, frame_width,
	            frame_top, frame_bottom, frame_margin, minimum_frame_width, minimum_frame_height, area_left, area_top, area_right, area_bottom, left, top, right,
	            bottom, state, descendants, descendant_capacity, descendant_count, input_callbacks, scroll_v, scroll_h,
	            blit_alpha, blit_filter, blit_shade, routing_root, routing_related, frame_surfaces, companion, caption_buttons,
	            client_background_color, title_font, background_sprite, background_color, title_colors, frame_light, frame_dark, title_indent,
	            client_background_surface, center_client_background, initial_area, clip_area, caption_hit_height, resize_hit_width,
	            resize_parameters,
	            cursor_flags, cursor_image, cursor_x, cursor_y, cursor_214, system_cursor, layout_state, resize_callback,
	            unknown_234, unknown_238, unknown_268)

	enum Style : uint32_t {
		open_style = 0x1,
		child = 0x2,
		made = 0x4,
	};
	static constexpr uint32_t keeps_hover = 0x2;
	enum State : uint32_t {
		painting = 0x1,
		opened = 0x2,
	};

	enum Slot : uint32_t {
		open_slot = 0x04,
		close_slot = 0x08,
		resize_slot = 0x0c,
		released_slot = 0x10,
		paint_slot = 0x58,
		key_down_slot = 0x8c,
		set_focus_slot = 0xf0,
		closing_slot = 0xf8,
		opening_slot = 0xfc,
		run_slot = 0x110,
		end_modal_slot = 0x114,
		refresh_slot = 0x124,
		present_slot = 0x128,
		focus_slot = 0x130,
		reset_slot = 0x170,
	};

	enum Open : uint32_t {
		no_paint = 0x1,
		no_fit = 0x2,
		no_register = 0x4,
	};

	uint32_t set_cursor_image(Sprite* image, int32_t x, int32_t y);
	uint32_t shown();
	void to_screen(int32_t* x, int32_t* y);
	void set_border(int32_t border);
	void invalidate(civ3::UiRect* rect);
	void invalidate_child(civ3::UiRect* rect);
	void from_screen(int32_t* x, int32_t* y);
	void origin_from_screen(int32_t* x, int32_t* y);
	void outer_rect(civ3::UiRect* rect);
	void set_title(const char* text);
	void add_child(civ3::Window* child);
	void remove_child(civ3::Window* child);
	void unregister_control();
	uint32_t contains(civ3::Window* child);
	void inner_rect(civ3::UiRect* rect);
	void outer_size(int32_t* width, int32_t* height);
	void inner_size(int32_t* width, int32_t* height);

	void show();

	uint32_t drag(int32_t x, int32_t y);
	uint32_t capture(civ3::UiRect* requested);
	void release_capture();
	uint32_t register_control(civ3::Window* parent);
	uint32_t create_base(int32_t x, int32_t y, int32_t width, int32_t height, const char* title, uint32_t flags, civ3::Window* parent, civ3::Window* refreshed, engine::WindowFrameMetrics* frame);
	void origin_to_screen(int32_t* x, int32_t* y);
	uint32_t is_focused();
	uint32_t set_cursor(int32_t cursor);
	uint32_t clear_caption_buttons();
	Surface* frame_surface(uint32_t which);
	void from_pointer(int32_t* x, int32_t* y);
	uint32_t key_up(uint32_t character);
	uint32_t raw_key_down(uint32_t key);
	uint32_t dispatch_key_down(uint32_t character, uint32_t key);
	uint32_t dispatch_left_double_click(uint32_t x, uint32_t y, uint32_t alternate);
	uint32_t dispatch_right_double_click(uint32_t x, uint32_t y, uint32_t alternate);
	uint32_t dispatch_left_up(uint32_t x, uint32_t y, uint32_t alternate);
	uint32_t dispatch_left_down(uint32_t x, uint32_t y, uint32_t alternate);
	uint32_t dispatch_left_released(uint32_t x, uint32_t y, uint32_t alternate);
	uint32_t dispatch_right_up(uint32_t x, uint32_t y, uint32_t alternate);
	uint32_t dispatch_right_down(uint32_t x, uint32_t y, uint32_t alternate);
	uint32_t dispatch_right_released(uint32_t x, uint32_t y, uint32_t alternate);
	void place_caption_buttons();
	void fit(uint32_t width, uint32_t height);
	void set_margin(int32_t value);
	void set_bottom_border(int32_t value);
	Window();
	~Window();
	uint32_t reset_window();
	void register_window();
	void append_drawing_order();
	void update_clip(civ3::UiRect* enclosing);
	uint32_t move(uint32_t x, uint32_t y);
	void center();
	uint32_t run_modal(uint32_t flags, uint32_t (*poll)(), civ3::Window* other);
	civ3::Window* hit_test(int32_t* x, int32_t* y);
	uint32_t raise_child(civ3::Window* child);
	void redraw(int32_t x, int32_t y, int32_t width, int32_t height, uint32_t unused);
	void redraw_area(UiRect*);
	void character(uint8_t ch);
	uint32_t route_key(uint32_t key, uint32_t down);
	void route_move(uint32_t x, uint32_t y, uint32_t alternate);
	void route_left_down(uint32_t twice, uint32_t x, uint32_t y, uint32_t alternate);
	void route_left_up(uint32_t x, uint32_t y, uint32_t alternate);
	void route_right_down(uint32_t twice, uint32_t x, uint32_t y, uint32_t alternate);
	void route_right_up(uint32_t x, uint32_t y, uint32_t alternate);
	void scroll_v_to(int32_t position);
	void scroll_v_range(int32_t minimum, int32_t maximum);
	void scroll_h_to(int32_t position);
	void scroll_h_range(int32_t minimum, int32_t maximum);
	void scroll_v_page(int32_t page);
	void scroll_h_page(int32_t page);
	void show_tip(char* text, civ3::UiRect* anchor);
};

// Window with an engine Surface (0x574 bytes, constructor 0x00601e20).
struct Form : Window, Surface {
	Vtable class_vtable() const override;
	Vtable surface_class() const override;
	void delete_instance(uint32_t) override;
	uint32_t follow_number_link(uint32_t, int32_t) override;
	uint32_t follow_name_link(uint32_t, const char*) override;
	uint32_t has_drawing_surface() override;
	void draw_frame() override;
	void draw_frame_surfaces(int32_t) override;
	void paint_surface(UiRect*) override;
	uint32_t present() override;
	uint32_t refresh() override;
	uint32_t resize(int32_t, int32_t, uint32_t, uint32_t) override;
	virtual void draw_caption(const char*, Surface*);
	Window* delegate_window() override;
	void delete_owned(uint32_t) override;
	Sprite* frame_sprites[15];   // 0x52c, corners, edges, and caption controls
	Surface* background_surface; // 0x568
	void (*background_hook)(struct Form*, const char*, Surface*); // 0x56c, cdecl
	void (*draw_hook)();            // 0x570, thiscall, called before paint on refresh
	CIV3_FIELDS(vtable, hook4, hook8, opened_hook, closed_hook, event_hooks, frame_sprites, background_surface,
	            background_hook, draw_hook)

	// The form whose surface `surface` is.
	static Form* from_surface(Surface* surface) { return static_cast<Form*>(surface); }

	Form();
	~Form();
	uint32_t reset_form();
	uint32_t measure_frame();
	void blit_rect(UiRect*);
	uint32_t resize_surface(uint32_t how, uint32_t width, uint32_t height);
	uint32_t draw_frame_parts(int32_t which);
	uint32_t fill_area(UiRect* area, uint32_t colour);
	uint32_t clear(uint32_t colour);
	uint32_t create(int32_t x, int32_t y, int32_t width, int32_t height, const char* title, uint32_t flags, civ3::Window* parent, civ3::Window* refreshed, engine::WindowFrameMetrics* frame);
	// Form::create's last part: the form's surface made at its client size for
	// an outer size of width by height, in the windows' palette.
	uint32_t make_surface(int32_t width, int32_t height, uint32_t flags);
	uint32_t set_rect(UiRect* rect, const char* title, uint32_t flags, Window* parent, Window* refreshed, engine::WindowFrameMetrics* frame);
	uint32_t fill_rect(uint32_t x, uint32_t y, uint32_t width, uint32_t height, uint32_t colour);
	uint32_t redraw_rect(UiRect*, uint32_t unused);
	uint32_t blit();
	void present_window(uint32_t unused_arg_0);
};

// A window of the game's in zero-filled storage of the host's heap, as the
// original's frame or heap is where it is made, so that the fields its
// constructor leaves unwritten read zero; its destructor runs as the
// storage is freed.
template <class T> struct OwnedWindowDelete {
	void operator()(T* window) const {
		window->~T();
		::operator delete(window);
	}
};
template <class T> using OwnedWindow = std::unique_ptr<T, OwnedWindowDelete<T>>;
template <class T, class... A> OwnedWindow<T> make_owned_window(A&&... arguments) {
	void* const block = ::operator new(sizeof(T));
	std::memset(block, 0, sizeof(T));
	return OwnedWindow<T>(new (block) T(static_cast<A&&>(arguments)...));
}

// Zero-filled storage of the host's heap for a window that the game makes
// and ends in it itself, perhaps more than once, each time over what the
// last one left, as in a slot of the original's frame.
template <class T> class WindowSlot {
public:
	WindowSlot() : bytes_(new unsigned char[sizeof(T)]()) {}
	T* make() { return new (bytes_.get()) T; }

private:
	std::unique_ptr<unsigned char[]> bytes_;
};

} // namespace civ3

namespace civ3::engine {
template <class V> inline bool is_window_shown(V* screen) { return static_cast<Window*>(screen)->Window::shown() != 0; }
} // namespace civ3::engine
