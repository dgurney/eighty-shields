// jgl.dll graphics library object (vtable 0x100685f8, 86 slots, 0x14c bytes).
// Owns the window, display modes, message pumps, screen presentation, and JGL object factories.
#pragma once

#include "civ3/jgl_names.h"
#include "civ3/globals.h"
#include "jgl/surface.h"

#include <cstddef>
#include <cstdint>

namespace platform::window { struct Event; }

namespace jgl {

struct EventSink;
struct Sprite;
struct FontHolder;

// A display mode that a change of mode saves, in the 0x94 bytes where the
// original keeps it as a DEVMODEA: whether one is saved, and its width,
// height, bits and refresh rate.
struct SavedMode {
	uint32_t saved;
	uint32_t width;
	uint32_t height;
	uint32_t bits;
	uint32_t frequency;
	uint8_t unused_14[0x80]; // the rest of the original's DEVMODEA
	CIV3_FIELDS(saved, width, height, bits, frequency, unused_14)
};
static_assert(sizeof(SavedMode) == 0x94);


// The display's modes as slot 0x68 lists them: each one's width, height,
// bits and refresh rate (the width once more at +0x08, which nothing reads).
struct Mode {
	int32_t width;
	int32_t height;
	int32_t width_again;
	int32_t bits;
	int32_t frequency;
	CIV3_FIELDS(width, height, width_again, bits, frequency)
};
static_assert(sizeof(Mode) == 0x14);

// A growing array, of which jgl's static initializers make three
// (0x10070ef4, 0x10070f08 and 0x10070f1c): its elements, how many it has
// room for and holds, and by how many its room grows when full. Its first
// word is its vtable, which nothing calls through.
struct GrowingArray {
	void* elements;
	int32_t capacity;
	int32_t count;
	int32_t growth;
	CIV3_FIELDS(elements, capacity, count, growth)
};

namespace graphsy_slot {
inline constexpr uint32_t release = 0x00;      // (flags): destroyed, and freed for bit 0
inline constexpr uint32_t set_mode = 0x58;     // (width, height, bits): the best refresh rate up to 75 Hz
inline constexpr uint32_t keep_mode = 0x60;    // (width, height, bits, keep)
inline constexpr uint32_t change_mode = 0x64;  // (index): the mode of that index of the list, 0x1003b9e0
inline constexpr uint32_t modes = 0x68;        // (): the list of the display's modes, 0x1003b560
inline constexpr uint32_t pump_char = 0x138;   // (): a character's message taken off the queue and handled, 1, or 0 for none
inline constexpr uint32_t pump_message = 0x128; // (): a message taken off the queue and handled, 1, or 0 for none
} // namespace graphsy_slot

struct GraphsyBase {
	GraphsyBase();
	// Its destructor only puts the vtables back.
	virtual ~GraphsyBase() = default;
	virtual civ3::Vtable class_vtable() const;
	civ3::Vtable vtable() const { return class_vtable(); }
	virtual uint32_t delete_object(uint32_t);
	virtual uint32_t initialize(EventSink*, const char*, EngineSurface*, uint32_t);
	virtual void shutdown();
	virtual void release();
	virtual uint32_t start();
	virtual uint32_t window_handle();
	virtual uint32_t instance_handle();
	virtual void place_window(uint32_t, uint32_t, uint32_t, uint32_t);
	virtual void screen_to_client(int32_t*, int32_t*);
	virtual uint32_t invalidate_window(Rect*);
	virtual void window_rect(Rect*);
	virtual uint32_t set_mode(int32_t, int32_t, int32_t);
	virtual uint32_t set_mode_refresh(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t);
	virtual uint32_t keep_mode(int32_t, int32_t, int32_t, uint32_t);
	virtual uint32_t change_mode(int32_t);
	virtual GrowingArray* modes();
	virtual uint32_t switch_mode(int32_t, int32_t);
	virtual uint32_t restore_mode();
	virtual Font* make_font(Font**);
	virtual Palette* make_palette(PaletteHolder*);
	virtual Surface* make_surface(EngineSurface*, uint32_t);
	virtual Sprite* make_sprite(Sprite**, uint32_t);
	virtual void destroy_font(Font*);
	virtual uint32_t destroy_surface(Surface*);
	virtual void destroy_palette(Palette*);
	virtual void destroy_sprite(Sprite*);
	virtual uint32_t set_sprite_scale(uint32_t, uint32_t, uint32_t);
	virtual void get_sprite_scale(uint32_t*, uint32_t*, uint32_t*);
	virtual void present(Rect*);
	virtual uint32_t screen_width();
	virtual uint32_t screen_height();
	virtual int32_t screen_bits();
	virtual uint32_t is_rgb565();
	virtual uint32_t initialize_fonts();
	virtual void shutdown_fonts();
	virtual uint32_t init_global_palette(PaletteHolder*, PaletteHolder*);
	virtual uint32_t release_global_palette();
	virtual uint32_t pump_frame();
	virtual uint32_t pump_message();
	virtual uint32_t pump_other();
	virtual uint32_t pump_paint();
	virtual uint32_t pump_key();
	virtual uint32_t pump_char();
	virtual uint32_t pump_mouse();
	virtual void discard_keys();
	virtual void discard_mouse();
	virtual uint32_t pump_timers();
	// The mode the display was in when slot 0x64 (0x1003b9e0) changed it,
	// which only that slot writes; Shutdown changes back to it, or to the
	// desktop's where none is saved.
	SavedMode desktop_mode;
	// The mode slot 0x6c saved before its change, which slot 0x70 restores
	// (the desktop's where none is saved).
	SavedMode saved_mode;
	// The screen's, as the slots 0xa8, 0xac and 0xb0 report them.
	int32_t width;
	int32_t height;
	int32_t bits;
	// The window's own DC (CS_OWNDC), which the original's Present copies
	// the screen into. The platform presents in the window itself, so it is
	// left as the constructor sets it, 0: only Present read it, and the exe
	// sees graphsy through its vtable alone.
	uint32_t window_dc;
	uint32_t unknown_13c; // nothing sets it
	uint32_t instance;    // the exe's module (GetModuleHandleA(NULL))
	uint32_t window;
	// The exe's screen surface (window_screen_surface, vtable 0x006711d0),
	// which Init's third argument gives: its slot 0x00 makes its jgl surface
	// (width, height, bits, 1), slot 0x08 releases it, and +0x04 holds it.
	EngineSurface* screen;
	CIV3_FIELDS(vtable, desktop_mode, saved_mode, width, height, bits, window_dc, unknown_13c, instance, window, screen)
};

struct Graphsy : GraphsyBase {
	civ3::Vtable class_vtable() const override;
	civ3::Vtable vtable() const { return class_vtable(); }
	uint32_t delete_object(uint32_t) override;
	uint32_t initialize(EventSink*, const char*, EngineSurface*, uint32_t) override;
	void shutdown() override;
	void release() override;
	uint32_t start() override;
	uint32_t window_handle() override;
	uint32_t instance_handle() override;
	void place_window(uint32_t, uint32_t, uint32_t, uint32_t) override;
	void screen_to_client(int32_t*, int32_t*) override;
	uint32_t invalidate_window(Rect*) override;
	void window_rect(Rect*) override;
	uint32_t set_mode(int32_t, int32_t, int32_t) override;
	uint32_t set_mode_refresh(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) override;
	uint32_t keep_mode(int32_t, int32_t, int32_t, uint32_t) override;
	uint32_t change_mode(int32_t) override;
	GrowingArray* modes() override;
	uint32_t switch_mode(int32_t, int32_t) override;
	uint32_t restore_mode() override;
	Font* make_font(Font**) override;
	Palette* make_palette(PaletteHolder*) override;
	Surface* make_surface(EngineSurface*, uint32_t) override;
	Sprite* make_sprite(Sprite**, uint32_t) override;
	void destroy_font(Font*) override;
	uint32_t destroy_surface(Surface*) override;
	void destroy_palette(Palette*) override;
	void destroy_sprite(Sprite*) override;
	uint32_t set_sprite_scale(uint32_t, uint32_t, uint32_t) override;
	void get_sprite_scale(uint32_t*, uint32_t*, uint32_t*) override;
	void present(Rect*) override;
	uint32_t screen_width() override;
	uint32_t screen_height() override;
	int32_t screen_bits() override;
	uint32_t is_rgb565() override;
	uint32_t initialize_fonts() override;
	void shutdown_fonts() override;
	uint32_t init_global_palette(PaletteHolder*, PaletteHolder*) override;
	uint32_t release_global_palette() override;
	uint32_t pump_frame() override;
	uint32_t pump_message() override;
	uint32_t pump_other() override;
	uint32_t pump_paint() override;
	uint32_t pump_key() override;
	uint32_t pump_char() override;
	uint32_t pump_mouse() override;
	void discard_keys() override;
	void discard_mouse() override;
	uint32_t pump_timers() override;

	void delete_graphics_object(Object* object);
	jgl::Graphsy* do_delete_object(uint32_t flags);
	uint32_t do_discard_keys();
	uint32_t do_discard_mouse();
	uint32_t fonts_end();
	int32_t do_height();
	jgl::GrowingArray* do_modes();
	jgl::Font* new_font(FontHolder* holder);
	jgl::Palette* new_palette(PaletteHolder* holder);
	jgl::Sprite* new_sprite(struct Sprite** holder, uint32_t);
	jgl::Surface* new_surface(EngineSurface* holder, uint32_t);
	uint32_t do_place_window(int32_t x, int32_t y, int32_t width, int32_t height);
	int32_t pointer(int32_t* x, int32_t* y);
	uint32_t do_present(Rect* rect);
	uint32_t do_set_mode_refresh(int32_t width, int32_t height, int32_t bits, uint32_t keep, int32_t wanted);
	uint32_t do_shutdown();
	uint32_t do_switch_mode(uint32_t width, uint32_t height);
	int32_t do_width();
	uint32_t do_window_rect(Rect* rect);

	int32_t scale_get(int32_t* x, int32_t* y, int32_t* unit);
	int32_t scale_set(int32_t x, int32_t y, int32_t unit);
};
// The display's modes (jgl::globals::display_modes), which slot 0x68 lists
// and returns, an array of Modes, and slot 0x64 changes the display to. The
// original also keeps their DEVMODEA records, as EnumDisplaySettingsA gave
// them, in a second array (0x10070f1c), which slot 0x64 reads.
inline Mode* mode_at(GrowingArray* modes, uint32_t i) {
	return static_cast<Mode*>(modes->elements) + i;
}

// The exe's event sink as jgl declares it, which the window procedure calls:
// the exe's window event sink (vtable 0x0067138c) is its one class.
struct EventSink {
	virtual uint32_t size(uint32_t width, uint32_t height) = 0;
	virtual uint32_t paint(Rect* area) = 0; // the area to paint
	// (x, y): the part of the window frame at the screen point.
	virtual uint32_t hit_test(int32_t x, int32_t y) = 0;
	virtual uint32_t key(uint32_t key, uint32_t down) = 0;
	virtual uint32_t character(uint32_t character) = 0;
	virtual uint32_t mouse_move(int32_t x, int32_t y) = 0;
	virtual uint32_t wheel(int32_t delta, int32_t x, int32_t y) = 0;
	virtual uint32_t left_down(uint32_t twice, int32_t x, int32_t y) = 0;
	virtual uint32_t left_up(int32_t x, int32_t y) = 0;
	virtual uint32_t right_down(uint32_t twice, int32_t x, int32_t y) = 0;
	virtual uint32_t right_up(int32_t x, int32_t y) = 0;
	// (state, minimized): the window's activation.
	virtual uint32_t activate(uint32_t state, uint32_t minimized) = 0;
	virtual uint32_t timer(void* timer) = 0; // an engine timer's tick
	// The old network layer's message, 0x402.
	virtual uint32_t network() = 0;
};

namespace window {
// The window's handler: jgl.dll's window procedure (0x1003c730).
void handle(const platform::window::Event& e);
} // namespace window

// The engine obtains its graphics interface once JGL's display lists are ready.
void initialize_display_lists();
Graphsy* open_graphics();

} // namespace jgl

