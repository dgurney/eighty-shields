#include "civ3/engine/window.h"
#include "civ3/engine/state.h"
// The form's drawing: a rectangle of it shown, its surface made again at a
// new size, its frame's four surfaces drawn from its sprites, and its
// surface copied into the screen as the drawing order reaches it.
#include "civ3/guest/global.h"
#include "civ3/engine/drawing.h"
#include "civ3/ui/controls.h"
#include "platform/rect.h"

#include "civ3/engine/sprites.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/ui/scroll_bar.h"

namespace civ3::engine {
namespace {

using civ3::Form;
using civ3::Sprite;
using civ3::Surface;
using civ3::UiRect;
using civ3::Window;

platform::Rect read(UiRect* r) { return {r->left, r->top, r->right, r->bottom}; }
void write(UiRect* r, const platform::Rect& v) {
	r->left = v.left;
	r->top = v.top;
	r->right = v.right;
	r->bottom = v.bottom;
}

int32_t width(Surface* surface) {
	JglSurface* drawing = drawing_surface(surface);
	return drawing ? static_cast<int32_t>(drawing->get_width()) : 0;
}
int32_t height(Surface* surface) {
	JglSurface* drawing = drawing_surface(surface);
	return drawing ? static_cast<int32_t>(drawing->get_height()) : 0;
}

UiRect* clip(Surface* surface) {
	WindowSurface* drawing = static_cast<WindowSurface*>(surface->jgl_surface);
	return drawing ? drawing->bounds_rect() : nullptr;
}

void lock_screen() {
	if (JglObject*& drawing = the_jgl()) drawing->set_sprite_scale(1, 1, 1);
}

// The frame's height above its client area: the title's for a window of a
// title (flag 0x10, unless 0x400000), else the border's; and below it, the
// bottom border's unless it is -1.
constexpr uint32_t titled = 0x10, untitled = 0x400000;
int32_t frame_top(Window* w) { return (w->flags & titled) && !(w->flags & untitled) ? w->frame_width : w->frame_top; }
int32_t frame_bottom(Window* w) { return w->frame_bottom == -1 ? w->frame_top : w->frame_bottom; }

// The form's frame sprites (Form::frame_sprites) by their index.
enum FrameSprite : uint32_t {
	title_left = 0, bottom_left = 1, title_right = 2, bottom_right = 3, left_edge = 4, right_edge = 5,
	bottom_edge = 6, title_edge = 7, top_left = 8, top_right = 9, top_edge = 10,
};

void draw(Sprite* sprite, Surface* surface, int32_t x, int32_t y) {
	sprite->draw(surface, static_cast<uint32_t>(x), static_cast<uint32_t>(y), nullptr);
}
void tile(Surface* surface, Sprite* sprite, int32_t x, int32_t y, int32_t w, int32_t h) {
	surface->Surface::tile_sprite(sprite, 0, 0, static_cast<uint32_t>(x), static_cast<uint32_t>(y), static_cast<uint32_t>(w), static_cast<uint32_t>(h));
}
void clear(Surface* surface) {
	WindowSurface* drawing = static_cast<WindowSurface*>(surface->jgl_surface);
	surface->Surface::clear(drawing ? drawing->get_clear_colour() : 0xff);
}
bool part(int32_t which, int32_t n) { return which == -1 || which == n; }

} // namespace

} // namespace civ3::engine

// A rectangle of a shown form (none: all of it), cut to its surface's clip,
// given to jgl (slot 0x30) at its place on the screen. A shown form has
// its surface (Form::create fails without it), whose clip the original
// passes to IntersectRect unchecked.
void civ3::Form::blit_rect(UiRect* rectangle) {
	Form* form = this;
	if (!form->Window::shown()) return;
	if (!rectangle) {
		form->Form::blit();
		return;
	}

	UiRect r_storage{};
	UiRect* r = &r_storage;
	engine::WindowSurface* drawing = static_cast<engine::WindowSurface*>(form->jgl_surface);
	if (!drawing) return;
	const platform::Rect cut = engine::read(rectangle).intersect(engine::read(drawing->bounds_rect()));
	engine::write(r, cut);
	if (cut.empty()) return;
	int32_t y_storage{};
	int32_t x_storage{};
	int32_t& x = x_storage, &y = y_storage;
	x = 0;
	y = 0;
	form->Window::to_screen(&x, &y);
	const int32_t dx = x, dy = y;
	engine::write(r, {static_cast<int32_t>(static_cast<uint32_t>(cut.left) + static_cast<uint32_t>(dx)), static_cast<int32_t>(static_cast<uint32_t>(cut.top) + static_cast<uint32_t>(dy)), static_cast<int32_t>(static_cast<uint32_t>(cut.right) + static_cast<uint32_t>(dx)), static_cast<int32_t>(static_cast<uint32_t>(cut.bottom) + static_cast<uint32_t>(dy))});
	engine::window_graphics()->invalidate_window(r);
}

// A form's slot 0x13c: its surface copied into the screen at its place,
// within its clip, blended, shaded or filtered where its blit fields
// say so (flag 0x1000000), else its area's size from its corner. The
// rectangle it is given is unused. The original would draw into the
// surface at ui_defaults+0x14 instead where one is set, which nothing sets.
void civ3::Form::paint_surface(UiRect*) {
	Form* form = this;
	Window* w = form;
	engine::lock_screen();

	UiRect r_storage{};
	UiRect* r = &r_storage;
	engine::write(r, engine::read(&w->clip_area));
	Surface* screen = &engine::screen_surface();
	screen->Surface::set_clip(static_cast<Clip*>(r));
	int32_t py_storage{};
	int32_t px_storage{};
	int32_t& px = px_storage, &py = py_storage;
	px = 0;
	py = 0;
	w->Window::to_screen(&px, &py);
	const uint32_t x = static_cast<uint32_t>(px), y = static_cast<uint32_t>(py);
	Surface* surface = form;
	if (w->flags & 0x1000000) {
		const uint32_t alpha = w->blit_alpha, filter = w->blit_filter, shade = w->blit_shade;
		if (alpha) surface->Surface::copy_blended(screen, x, y, alpha);
		else if (shade) surface->Surface::copy_shaded(screen, x, y, shade);
		else if (filter) surface->Surface::copy_filtered(screen, x, y, filter);
		else surface->Surface::copy_at(screen, x, y);
	} else {
		surface->Surface::copy_area(screen, 0, 0, x, y, static_cast<uint32_t>(w->area_right) - static_cast<uint32_t>(w->area_left), static_cast<uint32_t>(w->area_bottom) - static_cast<uint32_t>(w->area_top));
	}
	if (JglSurface* drawing = drawing_surface(screen)) drawing->reset_clip();
}

// A form's slot 0x16c (how, width, height): unless `how` is 1, its surface
// made again at the size (none: the surface's own) less its scroll bars,
// in the default palette, its background surface too (flag 0x40000000),
// then its frame made (slot 0x134) and drawn (0x140), the window fitted to
// the surface's clip and refreshed where shown (0x124).
uint32_t civ3::Form::resize_surface(uint32_t how, uint32_t wd, uint32_t ht) {
	Form* form = this;
	if (how == 1) return 1;
	Window* w = form;
	Surface* surface = form;
	if (!wd || !ht) {
		wd = static_cast<uint32_t>(engine::width(surface));
		ht = static_cast<uint32_t>(engine::height(surface));
	}
	const uint32_t bar = static_cast<uint32_t>(civ3::scroll_bar_width());
	if (w->flags & 8) wd -= bar;
	if (w->flags & 4) ht -= bar;
	surface->Surface::init(wd, ht, static_cast<uint32_t>(surface->kind), 1, 0, 0);
	surface->Surface::set_palette(engine::window_palette());
	Surface* background(form->background_surface);
	if ((w->flags & 0x40000000) && background) {
		background->Surface::create(wd, ht, 0);
		background->Surface::set_palette(engine::window_palette());
	}
	w->draw_frame();
	w->paint_frame(nullptr, -1);
	UiRect* first = engine::clip(surface);
	UiRect* second = engine::clip(surface);
	w->Window::fit(static_cast<uint32_t>(second->right) - static_cast<uint32_t>(second->left), static_cast<uint32_t>(first->bottom) - static_cast<uint32_t>(first->top));
	if (w->Window::shown()) w->refresh();
	return 0u;
}

// A form's slot 0x138 (which: -1 for all, or 0 top, 1 right, 2 bottom, 3
// left): a framed form of flag 0x10000000 draws its frame's surfaces from
// its sprites (corners drawn, edges tiled between them), the top's with
// its title through the background hook and slot 0x168, each given to slot
// 0x11c; any other draws the window's frame (Window::draw_frame_surfaces).
uint32_t civ3::Form::draw_frame_parts(int32_t which) {
	Form* form = this;
	Window* w = form;
	if (!(w->style & Window::child)) return 0u;
	engine::lock_screen();
	const bool title = (w->flags & engine::titled) && !(w->flags & engine::untitled);
	const int32_t top = engine::frame_top(w);
	const auto sprite = [&](engine::FrameSprite i) { return static_cast<Sprite*>(form->frame_sprites[i]); };
	Sprite* edge = sprite(title ? engine::title_edge : engine::top_edge);
	Sprite* left = sprite(title ? engine::title_left : engine::top_left);
	Sprite* right = sprite(title ? engine::title_right : engine::top_right);
	const int32_t bottom = engine::frame_bottom(w);
	if (!(w->flags & 0x10000000)) {
		w->Window::draw_frame_surfaces(which);
		return 0u;
	}
	const auto sw = [](Sprite* art) { return art->width; };
	const auto sh = [](Sprite* art) { return art->height; };
	if (Surface* f{w->frame_surfaces[0]}; f && engine::part(which, 0)) {
		engine::clear(f);
		if (left) engine::draw(left, f, 0, 0);
		if (right) engine::draw(right, f, static_cast<int32_t>(static_cast<uint32_t>(engine::width(f)) - static_cast<uint32_t>(sw(right))), 0);
		if (edge && right && left) {
			const int32_t span = static_cast<int32_t>(static_cast<uint32_t>(w->right) - static_cast<uint32_t>(w->left) - static_cast<uint32_t>(sw(right)) - static_cast<uint32_t>(sw(left)));
			engine::tile(f, edge, sw(left), 0, span, engine::height(f));
		}
		if (w->title && (w->flags & engine::titled)) {
			if (const auto hook = form->background_hook)
				hook(form, static_cast<const char*>(w->title), f);
			form->draw_caption(static_cast<const char*>(w->title), f);
		}
		w->present_frame_part(f, 0);
	}
	if (Surface* f{w->frame_surfaces[3]}; f && engine::part(which, 2)) {
		engine::clear(f);
		if (Sprite* bl = sprite(engine::bottom_left)) engine::draw(bl, f, 0, static_cast<int32_t>(static_cast<uint32_t>(engine::height(f)) - static_cast<uint32_t>(sh(bl))));
		if (Sprite* br = sprite(engine::bottom_right)) {
			const int32_t h = engine::height(f);
			engine::draw(br, f, static_cast<int32_t>(static_cast<uint32_t>(engine::width(f)) - static_cast<uint32_t>(sw(br))), static_cast<int32_t>(static_cast<uint32_t>(h) - static_cast<uint32_t>(sh(br))));
		}
		if (Sprite* be = sprite(engine::bottom_edge); be && sprite(engine::bottom_left) && sprite(engine::bottom_right)) {
			const int32_t x = sw(sprite(engine::bottom_left));
			const int32_t h = engine::height(f);
			const int32_t y = static_cast<int32_t>(static_cast<uint32_t>(h) - static_cast<uint32_t>(sh(be)));
			const int32_t span = static_cast<int32_t>(static_cast<uint32_t>(engine::width(f)) - static_cast<uint32_t>(sw(sprite(engine::bottom_right))) - static_cast<uint32_t>(sw(sprite(engine::bottom_left))));
			engine::tile(f, be, x, y, span, sh(be));
		}
		w->present_frame_part(f, 2);
	}
	if (Surface* f{w->frame_surfaces[2]}; f && engine::part(which, 3)) {
		engine::clear(f);
		if (left) engine::draw(left, f, 0, static_cast<int32_t>(0u - static_cast<uint32_t>(top)));
		if (Sprite* bl = sprite(engine::bottom_left)) engine::draw(bl, f, 0, static_cast<int32_t>(static_cast<uint32_t>(engine::height(f)) - static_cast<uint32_t>(sh(bl)) + static_cast<uint32_t>(bottom)));
		if (Sprite* le = sprite(engine::left_edge); le && left && sprite(engine::bottom_left)) {
			const int32_t y = static_cast<int32_t>(static_cast<uint32_t>(sh(left)) - static_cast<uint32_t>(top));
			const int32_t h = engine::height(f);
			const int32_t span = static_cast<int32_t>(static_cast<uint32_t>(h) - static_cast<uint32_t>(sh(sprite(engine::bottom_left))) - static_cast<uint32_t>(sh(left)) + static_cast<uint32_t>(bottom) + static_cast<uint32_t>(top));
			engine::tile(f, le, 0, y, w->frame_top, span);
		}
		w->present_frame_part(f, 3);
	}
	if (Surface* f{w->frame_surfaces[1]}; f && engine::part(which, 1)) {
		engine::clear(f);
		if (right) engine::draw(right, f, static_cast<int32_t>(static_cast<uint32_t>(engine::width(f)) - static_cast<uint32_t>(sw(right))), static_cast<int32_t>(0u - static_cast<uint32_t>(top)));
		if (Sprite* br = sprite(engine::bottom_right)) {
			const int32_t x = static_cast<int32_t>(static_cast<uint32_t>(engine::width(f)) - static_cast<uint32_t>(sw(br)));
			const int32_t h = engine::height(f);
			engine::draw(br, f, x, static_cast<int32_t>(static_cast<uint32_t>(h) - static_cast<uint32_t>(sh(br)) + static_cast<uint32_t>(bottom)));
		}
		if (Sprite* re = sprite(engine::right_edge); re && right && sprite(engine::bottom_right)) {
			const int32_t x = static_cast<int32_t>(static_cast<uint32_t>(engine::width(f)) - static_cast<uint32_t>(sw(re)));
			const int32_t y = static_cast<int32_t>(static_cast<uint32_t>(sh(right)) - static_cast<uint32_t>(top));
			const int32_t h = engine::height(f);
			const int32_t span = static_cast<int32_t>(static_cast<uint32_t>(h) - static_cast<uint32_t>(sh(sprite(engine::bottom_right))) - static_cast<uint32_t>(sh(right)) + static_cast<uint32_t>(bottom) + static_cast<uint32_t>(top));
			engine::tile(f, re, x, y, sw(re), span);
		}
		w->present_frame_part(f, 1);
	}
	return 0u;
}

