// Small pieces of the engine's start and end: the deferred sprites' scratch
// surface, the screen's pixel format, the never-made DirectDraw objects'
// release and the file window's title.

#include "platform/lifetime.h"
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
using civ3::gaddr;

struct DirectDraw;
struct DirectDrawSurface;

struct DirectDrawTableLayout {
	uint32_t before_release[2];
	Code<uint32_t(gaddr<DirectDraw>)> release;
	uint32_t before_restore_display_mode[16];
	Code<int32_t(gaddr<DirectDraw>)> restore_display_mode;
};
// Original DirectDrawTableLayout.release = 0x08.
// Original DirectDrawTableLayout.restore_display_mode = 0x4c.
struct DirectDrawTable : civ3::View<DirectDrawTable, DirectDrawTableLayout> {
	using View::View;
	CIV3_FIELDS(release, restore_display_mode)
};

struct DirectDrawSurfaceTableLayout {
	uint32_t before_set_clipper[32];
	Code<int32_t(gaddr<DirectDrawSurface>, gaddr<void>)> set_clipper;
};
// Original DirectDrawSurfaceTableLayout.set_clipper = 0x80.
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
uint32_t civ3::engine::sprite_temporary_initialize() {
	civ3::engine::sprite_temporary_construct();
	return civ3::engine::sprite_temporary_register();
}
civ3::Surface civ3::engine::sprite_temporary_construct() {
	return surface_construct(temporary_surface());
}
uint32_t civ3::engine::sprite_temporary_register() {
	return platform::lifetime::on_exit(&sprite_temporary_destroy);
}
void civ3::engine::sprite_temporary_destroy() {
	const Field<uint8_t> guard = temporary_destructed();
	const uint8_t old = guard.get();
	if (old & 1) return;
	guard.set(old | 1);
	surface_destruct(temporary_surface());
}
// A static constructor's: a dword that nothing else writes or reads.
void civ3::engine::unread_dword_initialize() {
	unread_dword() = 0;
}
// The screen's pixel format, which sprite_create_screen passes to jgl, and
// its bits per pixel, 8 where it has none. Nothing writes it, and
// sprite_create_screen only reads through that pointer (0x005f8c1d), so it
// keeps the loader's 0 and screen_depth answers 8 in every game.
gaddr<const uint32_t> civ3::engine::screen_pixel_format() {
	return screen_bits().ptr();
}
uint32_t civ3::engine::screen_depth() {
	const uint32_t bits = screen_bits();
	return bits ? bits : 8;
}
// The engine's end (0x006204b0) releases DirectDraw objects that nothing
// makes: no instruction writes their cells but these, which clear them. Each
// is a COM interface, its methods stdcall with the interface first.
void civ3::engine::direct_draw_shutdown() {
	direct_draw_release_clipper();
	if (const DirectDraw draw = *draw_device()) {
		draw.methods()->restore_display_mode()(draw.ptr());
		const DirectDraw again = *draw_device();
		again.methods()->release()(again.ptr());
		draw_device() = nullptr;
	}
	draw_surface() = nullptr;
	debug_trace();
}
void civ3::engine::direct_draw_release_clipper() {
	const DirectDrawSurface surface = *draw_surface();
	if (!surface) return;
	const gaddr<void> clipper = draw_clipper().get();
	if (!clipper) return;
	surface.methods()->set_clipper()(surface.ptr(), clipper);
	draw_clipper() = nullptr;
}
// The file window's title: the first line of jackal.txt's #FILEWIN, in a
// block of its own. Nothing reads it. 0, or 6 where the section is not
// there, 1 where it has no line and 4 where the block cannot be had.
uint32_t civ3::engine::file_window_title_load() {
	file_window_title_free();
	if (text_open(::source_literals::str_jackal.ptr(), ::source_literals::str_filewin.ptr())) return 6;
	const Bytes line(text_read_line());
	if (!line) return 1;
	file_window_title_free();
	const uint32_t size = static_cast<uint32_t>(line.str().size()) + 1;
	const Bytes block(crt::malloc(size));
	file_window_title().set(block.ptr<char>());
	if (!block) return 4;
	block.at<uint8_t>(0) = 0;
	block.copy_forward(line, size);
	return 0;
}
void civ3::engine::file_window_title_free() {
	const gaddr<char> title = file_window_title().get();
	if (!title) return;
	crt::free(title.as<void>());
	file_window_title() = nullptr;
}
// The game's language (0x00cc3e20), which version.txt and conquests.ini give
// (install.cpp): the value set, and left in eax.
uint32_t civ3::engine::language_set(uint32_t language_id) {
	snippet_state::language() = language_id;
	return language_id;
}
