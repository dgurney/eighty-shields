// Small pieces of the engine's start and end: the deferred sprites' scratch
// surface, the screen's pixel format, the never-made DirectDraw objects'
// release and the file window's title.

#include "civ3/crt/runtime.h"
#include "civ3/engine/pcx.h"
#include "civ3/guest/override.h"

#include <cstring>

CIV3_HAND_WRITTEN(atexit);
CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(sprite_temporary_construct);
CIV3_HAND_WRITTEN(sprite_temporary_register);
CIV3_HAND_WRITTEN(debug_trace);
CIV3_HAND_WRITTEN(text_open);
CIV3_HAND_WRITTEN(text_read_line);
CIV3_HAND_WRITTEN(direct_draw_release_clipper);
CIV3_HAND_WRITTEN(file_window_title_free);

// The scratch surface that the deferred sprites' drawing loads their PCX into
// (0x00caa848): its static constructor, the exit callback it registers and
// that callback, which destroys it once.
CIV3_CDECL(sprite_temporary_initialize) {
	civ3::call(c, civ3_sprite_temporary_construct);
	return civ3::call(c, civ3_sprite_temporary_register);
}
CIV3_CDECL(sprite_temporary_construct) {
	return civ3::call_method(c, civ3_surface_construct, civ3::globals::sprite_temporary_surface);
}
CIV3_CDECL(sprite_temporary_register) {
	return civ3::call(c, civ3_atexit, {civ3::entries::sprite_temporary_destroy});
}
CIV3_CDECL(sprite_temporary_destroy) {
	const uint32_t guard = civ3::globals::sprite_temporary_destructed;
	const uint8_t old = rc::rd8(c.mem, guard);
	if (old & 1) return c.eax;
	rc::wr8(c.mem, guard, old | 1);
	return civ3::call_method(c, civ3_surface_destruct, civ3::globals::sprite_temporary_surface);
}

// A static constructor's: a dword that nothing else writes or reads.
CIV3_CDECL(unread_dword_initialize) {
	rc::wr32(c.mem, civ3::globals::unread_dword, 0);
	return c.eax;
}

// The screen's pixel format, which sprite_create_screen passes to jgl, and
// its bits per pixel, 8 where it has none. Nothing writes it, and
// sprite_create_screen only reads through that pointer (0x005f8c1d), so it
// keeps the loader's 0 and screen_depth answers 8 in every game.
CIV3_CDECL(screen_pixel_format) {
	static_cast<void>(c);
	return civ3::globals::screen_bits;
}
CIV3_CDECL(screen_depth) {
	const uint32_t bits = rc::rd32(c.mem, civ3::globals::screen_bits);
	return bits ? bits : 8;
}

// The engine's end (0x006204b0) releases DirectDraw objects that nothing
// makes: no instruction writes their cells but these, which clear them. Each
// is a COM interface, its methods stdcall with the interface first.
CIV3_CDECL(direct_draw_shutdown) {
	civ3::call(c, civ3_direct_draw_release_clipper);
	if (const uint32_t draw = rc::rd32(c.mem, civ3::globals::direct_draw)) {
		const uint32_t vtable = rc::rd32(c.mem, draw);
		civ3::call_indirect(c, rc::rd32(c.mem, vtable + 0x4c), {draw});  // RestoreDisplayMode
		const uint32_t again = rc::rd32(c.mem, civ3::globals::direct_draw);
		civ3::call_indirect(c, rc::rd32(c.mem, rc::rd32(c.mem, again) + 0x08), {again});  // Release
		rc::wr32(c.mem, civ3::globals::direct_draw, 0);
	}
	rc::wr32(c.mem, civ3::globals::direct_draw_surface, 0);
	return civ3::call(c, civ3_debug_trace);
}
CIV3_CDECL(direct_draw_release_clipper) {
	const uint32_t surface = rc::rd32(c.mem, civ3::globals::direct_draw_surface);
	if (!surface) return surface;
	const uint32_t clipper = rc::rd32(c.mem, civ3::globals::direct_draw_clipper);
	if (!clipper) return clipper;
	const uint32_t r = civ3::call_indirect(c, rc::rd32(c.mem, rc::rd32(c.mem, surface) + 0x80), {surface, clipper});
	rc::wr32(c.mem, civ3::globals::direct_draw_clipper, 0);
	return r;
}

// The file window's title: the first line of jackal.txt's #FILEWIN, in a
// block of its own. Nothing reads it. 0, or 6 where the section is not
// there, 1 where it has no line and 4 where the block cannot be had.
CIV3_CDECL(file_window_title_load) {
	civ3::call(c, civ3_file_window_title_free);
	if (civ3::call(c, civ3_text_open, {civ3::globals::str_jackal, civ3::globals::str_filewin})) return 6;
	const uint32_t line = civ3::call(c, civ3_text_read_line);
	if (!line) return 1;
	civ3::call(c, civ3_file_window_title_free);
	const uint32_t size = static_cast<uint32_t>(std::strlen(civ3::ptr(c, line))) + 1;
	const uint32_t block = civ3::direct<civ3::crt::malloc>(c, size).addr;
	rc::wr32(c.mem, civ3::globals::file_window_title, block);
	if (!block) return 4;
	rc::wr8(c.mem, block, 0);
	civ3::copy_forward(c, block, line, size);
	return 0;
}
CIV3_CDECL(file_window_title_free) {
	const uint32_t title = rc::rd32(c.mem, civ3::globals::file_window_title);
	if (!title) return title;
	civ3::direct<civ3::crt::free>(c, civ3::gaddr<void>(title));
	rc::wr32(c.mem, civ3::globals::file_window_title, 0);
	return c.eax;
}

// The game's language (0x00cc3e20), which version.txt and conquests.ini give
// (install.cpp): the value set, and left in eax.
CIV3_CDECL(language_set) {
	const uint32_t language = A(0);
	rc::wr32(c.mem, civ3::globals::language, language);
	return language;
}
