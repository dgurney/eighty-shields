// Small pieces of the engine's start and end: the deferred sprites' scratch
// surface, the screen's pixel format, the never-made DirectDraw objects'
// release and the file window's title.

#include "civ3/crt/host.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/debug_trace.h"
#include "civ3/engine/native/engine_statics.h"
#include "civ3/engine/native/files.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/snippets.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/code.h"

namespace {
namespace source_literals {

CIV3_STRING(str_filewin, "FILEWIN");
CIV3_STRING(str_jackal, "jackal");

} // namespace source_literals

using civ3::Code;
using civ3::Convention;
using civ3::gaddr;

struct DirectDraw;
struct DirectDrawSurface;

struct DirectDrawTableLayout {
	uint32_t before_release[2];
	Code<uint32_t(gaddr<DirectDraw>), Convention::stdcall> release;
	uint32_t before_restore_display_mode[16];
	Code<int32_t(gaddr<DirectDraw>), Convention::stdcall> restore_display_mode;
};
static_assert(offsetof(DirectDrawTableLayout, release) == 0x08);
static_assert(offsetof(DirectDrawTableLayout, restore_display_mode) == 0x4c);

struct DirectDrawTable : civ3::View<DirectDrawTable, DirectDrawTableLayout> {
	using View::View;
	CIV3_FIELDS(release, restore_display_mode)
};

struct DirectDrawSurfaceTableLayout {
	uint32_t before_set_clipper[32];
	Code<int32_t(gaddr<DirectDrawSurface>, gaddr<void>), Convention::stdcall> set_clipper;
};
static_assert(offsetof(DirectDrawSurfaceTableLayout, set_clipper) == 0x80);

struct DirectDrawSurfaceTable : civ3::View<DirectDrawSurfaceTable, DirectDrawSurfaceTableLayout> {
	using View::View;
	CIV3_FIELDS(set_clipper)
};

struct DirectDrawLayout {
	gaddr<DirectDrawTable> methods;
};

struct DirectDraw : civ3::View<DirectDraw, DirectDrawLayout> {
	using View::View;
	CIV3_FIELDS(methods)
};

struct DirectDrawSurfaceLayout {
	gaddr<DirectDrawSurfaceTable> methods;
};

struct DirectDrawSurface : civ3::View<DirectDrawSurface, DirectDrawSurfaceLayout> {
	using View::View;
	CIV3_FIELDS(methods)
};

CIV3_GLOBAL(temporary_surface, sprite_temporary_surface, civ3::Surface);
CIV3_GLOBAL(temporary_destructed, sprite_temporary_destructed, uint8_t);
CIV3_GLOBAL(unread_dword, unread_dword, uint32_t);
CIV3_GLOBAL(screen_bits, screen_bits, uint32_t);
CIV3_GLOBAL(draw_device, direct_draw, gaddr<DirectDraw>);
CIV3_GLOBAL(draw_surface, direct_draw_surface, gaddr<DirectDrawSurface>);
CIV3_GLOBAL(draw_clipper, direct_draw_clipper, gaddr<void>);
CIV3_GLOBAL(file_window_title, file_window_title, gaddr<char>);

} // namespace

// The scratch surface that the deferred sprites' drawing loads their PCX into
// (0x00caa848): its static constructor, the exit callback it registers and
// that callback, which destroys it once.
uint32_t civ3::engine::sprite_temporary_initialize(rc::Cpu& c) {
	civ3::direct<civ3::engine::sprite_temporary_construct>(c);
	return civ3::direct<civ3::engine::sprite_temporary_register>(c);
}
CIV3_ADAPTER(sprite_temporary_initialize, civ3::engine::sprite_temporary_initialize);
civ3::Surface civ3::engine::sprite_temporary_construct(rc::Cpu& c) {
	return direct<surface_construct>(c, temporary_surface(c));
}
CIV3_ADAPTER(sprite_temporary_construct, civ3::engine::sprite_temporary_construct);
uint32_t civ3::engine::sprite_temporary_register(rc::Cpu& c) {
	return static_cast<uint32_t>(direct<crt::atexit>(c, code_of<&sprite_temporary_destroy>()));
}
CIV3_ADAPTER(sprite_temporary_register, civ3::engine::sprite_temporary_register);
void civ3::engine::sprite_temporary_destroy(rc::Cpu& c) {
	const Field<uint8_t> guard = temporary_destructed(c);
	const uint8_t old = guard.get();
	if (old & 1) return;
	guard.set(old | 1);
	direct<surface_destruct>(c, temporary_surface(c));
}
CIV3_ADAPTER(sprite_temporary_destroy, civ3::engine::sprite_temporary_destroy);

// A static constructor's: a dword that nothing else writes or reads.
void civ3::engine::unread_dword_initialize(rc::Cpu& c) {
	unread_dword(c) = 0;
}
CIV3_ADAPTER(unread_dword_initialize, civ3::engine::unread_dword_initialize);

// The screen's pixel format, which sprite_create_screen passes to jgl, and
// its bits per pixel, 8 where it has none. Nothing writes it, and
// sprite_create_screen only reads through that pointer (0x005f8c1d), so it
// keeps the loader's 0 and screen_depth answers 8 in every game.
gaddr<const uint32_t> civ3::engine::screen_pixel_format(rc::Cpu& c) {
	return screen_bits(c).ptr();
}
CIV3_ADAPTER(screen_pixel_format, civ3::engine::screen_pixel_format);
uint32_t civ3::engine::screen_depth(rc::Cpu& c) {
	const uint32_t bits = screen_bits(c);
	return bits ? bits : 8;
}
CIV3_ADAPTER(screen_depth, civ3::engine::screen_depth);

// The engine's end (0x006204b0) releases DirectDraw objects that nothing
// makes: no instruction writes their cells but these, which clear them. Each
// is a COM interface, its methods stdcall with the interface first.
void civ3::engine::direct_draw_shutdown(rc::Cpu& c) {
	direct<direct_draw_release_clipper>(c);
	if (const DirectDraw draw = *draw_device(c)) {
		draw.methods()->restore_display_mode()(c, draw.ptr());
		const DirectDraw again = *draw_device(c);
		again.methods()->release()(c, again.ptr());
		draw_device(c) = nullptr;
	}
	draw_surface(c) = nullptr;
	direct<debug_trace>(c);
}
CIV3_ADAPTER(direct_draw_shutdown, civ3::engine::direct_draw_shutdown);
void civ3::engine::direct_draw_release_clipper(rc::Cpu& c) {
	const DirectDrawSurface surface = *draw_surface(c);
	if (!surface) return;
	const gaddr<void> clipper = draw_clipper(c).get();
	if (!clipper) return;
	surface.methods()->set_clipper()(c, surface.ptr(), clipper);
	draw_clipper(c) = nullptr;
}
CIV3_ADAPTER(direct_draw_release_clipper, civ3::engine::direct_draw_release_clipper);

// The file window's title: the first line of jackal.txt's #FILEWIN, in a
// block of its own. Nothing reads it. 0, or 6 where the section is not
// there, 1 where it has no line and 4 where the block cannot be had.
uint32_t civ3::engine::file_window_title_load(rc::Cpu& c) {
	direct<file_window_title_free>(c);
	if (direct<text_open>(c, ::source_literals::str_jackal.ptr(), ::source_literals::str_filewin.ptr())) return 6;
	const Bytes line(c, direct<text_read_line>(c));
	if (!line) return 1;
	direct<file_window_title_free>(c);
	const uint32_t size = static_cast<uint32_t>(line.str().size()) + 1;
	const Bytes block(c, direct<crt::malloc>(c, size));
	file_window_title(c).set(block.ptr<char>());
	if (!block) return 4;
	block.at<uint8_t>(0) = 0;
	block.copy_forward(c, line, size);
	return 0;
}
CIV3_ADAPTER(file_window_title_load, civ3::engine::file_window_title_load);
void civ3::engine::file_window_title_free(rc::Cpu& c) {
	const gaddr<char> title = file_window_title(c).get();
	if (!title) return;
	direct<crt::free>(c, title.as<void>());
	file_window_title(c) = nullptr;
}
CIV3_ADAPTER(file_window_title_free, civ3::engine::file_window_title_free);

// The game's language (0x00cc3e20), which version.txt and conquests.ini give
// (install.cpp): the value set, and left in eax.
uint32_t civ3::engine::language_set(rc::Cpu& c, uint32_t language_id) {
	snippet_state::language(c) = language_id;
	return language_id;
}
CIV3_ADAPTER(language_set, civ3::engine::language_set);
