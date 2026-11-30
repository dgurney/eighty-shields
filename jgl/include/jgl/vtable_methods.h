// Forward declarations of jgl.dll vtable methods.
#pragma once

#include "civ3/guest/view.h"
#include "civ3/guest/word.h"
#include "jgl/font.h"
#include "jgl/graphsy.h"
#include "jgl/object.h"
#include "jgl/palette.h"
#include "jgl/sprite.h"
#include "jgl/surface.h"

namespace civ3 { struct UiRect; struct Palette; }

namespace jgl::font {
uint32_t create(Font* self, civ3::gaddr<const char> face, uint32_t size, uint32_t style);
Font* delete_from_base(Object* self, uint32_t flags);
Font* delete_object(Font* self, uint32_t flags);
uint32_t load(Font* self, civ3::gaddr<const char> path, civ3::gaddr<const char> face, uint32_t size, uint32_t style);
uint32_t release(Font* self);
int32_t text_width(Font* self, civ3::gaddr<const char> text, uint32_t length);
} // namespace jgl::font
namespace jgl::graphsy {
int32_t bits(Graphsy* self);
uint32_t change_mode(Graphsy* self, int32_t index);
void delete_graphics_object(Graphsy*, Object* object);
jgl::Graphsy* delete_object(Graphsy* self, uint32_t flags);
uint32_t discard_keys(Graphsy*);
uint32_t discard_mouse(Graphsy*);
uint32_t fonts_begin(Graphsy*);
uint32_t fonts_end(Graphsy*);
int32_t height(Graphsy* self);
void ignored_1(civ3::gaddr<void>, uint32_t);
uint32_t init(Graphsy* self, EventSink* sink, civ3::gaddr<const char> title, EngineSurface* screen, uint32_t icon);
uint32_t instance(Graphsy* self);
uint32_t invalidate(Graphsy* self, Rect* rect);
uint32_t is_rgb565(civ3::gaddr<void>);
uint32_t keep_mode(Graphsy* self, int32_t width, int32_t height, int32_t bits, uint32_t keep);
jgl::GrowingArray* modes(Graphsy*);
jgl::Font* new_font(Graphsy*, FontHolder* holder);
jgl::Palette* new_palette(Graphsy*, PaletteHolder* holder);
jgl::Sprite* new_sprite(Graphsy*, civ3::gaddr<struct Sprite*> holder, uint32_t);
jgl::Surface* new_surface(Graphsy*, EngineSurface* holder, uint32_t);
uint32_t place_window(Graphsy* self, int32_t x, int32_t y, int32_t width, int32_t height);
int32_t pointer(Graphsy* self, civ3::gaddr<int32_t> x, civ3::gaddr<int32_t> y);
uint32_t present(Graphsy* self, Rect* rect);
uint32_t pump_char(Graphsy*);
uint32_t pump_frame(Graphsy* self);
uint32_t pump_key(Graphsy*);
uint32_t pump_message(Graphsy*);
uint32_t pump_mouse(Graphsy*);
uint32_t pump_other(Graphsy*);
uint32_t pump_paint(Graphsy*);
uint32_t pump_timers(Graphsy*);
void release(Graphsy*);
uint32_t release_palette(Graphsy*);
uint32_t restore_mode(Graphsy* self);
uint32_t set_mode(Graphsy* self, int32_t width, int32_t height, int32_t bits);
uint32_t set_mode_refresh(Graphsy* self, int32_t width, int32_t height, int32_t bits, uint32_t keep, int32_t wanted);
uint32_t set_palette(Graphsy*, PaletteHolder* first, PaletteHolder* second);
uint32_t show(Graphsy* self);
uint32_t shutdown(Graphsy* self);
uint32_t switch_mode(Graphsy* self, uint32_t width, uint32_t height);
uint32_t unimplemented_4(civ3::gaddr<void>, uint32_t, uint32_t, uint32_t, uint32_t);
int32_t width(Graphsy* self);
uint32_t window(Graphsy* self);
uint32_t window_rect(Graphsy* self, Rect* rect);
} // namespace jgl::graphsy
namespace jgl::palette {
uint32_t animate(Palette* self);
Palette* delete_object(Palette* self, uint32_t flags);
civ3::gaddr<uint8_t> entry_rgb(Palette* self, uint32_t index);
uint32_t get_entries(Palette* self, civ3::gaddr<uint8_t> out, uint32_t first, int32_t count);
uint32_t invalidate(Palette* self);
uint32_t reset(Palette* self);
civ3::gaddr<uint16_t> rgb555_table(Palette* self);
civ3::gaddr<uint16_t> rgb565_table(Palette* self);
uint32_t set_entries(Palette* self, civ3::gaddr<const uint8_t> in, uint32_t first, int32_t count);
} // namespace jgl::palette
namespace jgl::sprite {
int32_t bit_depth(Sprite* self);
Sprite* copy(Sprite* self, Sprite* from);
uint32_t create(Sprite* self, civ3::gaddr<const uint8_t> pixels, uint32_t width, uint32_t height, uint32_t bits, uint32_t flag, Palette* palette);
Sprite* delete_object(Sprite* self, uint32_t flags);
uint32_t free_pixels(Sprite* self);
jgl::Palette* get_palette(Sprite* self);
int32_t height(Sprite* self);
int32_t pitch(Sprite* self);
civ3::gaddr<uint8_t> pixel_data(Sprite* self);
int32_t scale_get(Graphsy*, civ3::gaddr<int32_t> x, civ3::gaddr<int32_t> y, civ3::gaddr<int32_t> unit);
int32_t scale_set(Graphsy*, int32_t x, int32_t y, int32_t unit);
int32_t set_key(Sprite* self, int32_t key);
jgl::Palette* set_palette(Sprite* self, Palette* palette);
int32_t width(Sprite* self);
} // namespace jgl::sprite
namespace jgl::surface {
Rect* bounds(Surface* s);
uint32_t clear_colour(Surface* s);
Rect* clip(Surface* s);
uint32_t draw(Surface* s, Surface* onto, int32_t x, int32_t y);
uint32_t fill(Surface* s, Rect* rect, int32_t colour);
SurfaceFormat* format(Surface* s);
Rect* get_bounds(Surface* s, Rect* out);
Rect* get_clip(Surface* s, Rect* out);
int32_t height(Surface* s);
uint32_t line(Surface* s, int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t colour, uint32_t);
gaddr<uint8_t> lock(Surface* s);
gaddr<uint8_t> lock_sized(Surface* s);
Palette* palette(Surface* s);
int32_t pitch(Surface* s);
gaddr<uint8_t> pixel(Surface* s, int32_t x, int32_t y);
gaddr<uint8_t> pixel_sized(Surface* s, int32_t x, int32_t y);
uint32_t remap(Surface* s, Rect* rect, civ3::gaddr<const uint8_t> table);
uint32_t replace(Surface* s, Rect* rect, uint32_t from, uint32_t to);
uint32_t reset_clip(Surface* s);
uint32_t shade(Surface* s, Rect* rect, Surface* from, int32_t level, civ3::gaddr<const uint16_t> table);
uint32_t tint(Surface* s, Rect* rect, int32_t colour, int32_t percent);
int32_t unlock(Surface* s, int32_t count);
int32_t width(Surface* s);
} // namespace jgl::surface
