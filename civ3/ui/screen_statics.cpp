// The static constructors of the interface's global screens, forms, popups
// and their art, which the C runtime's table of initialisers (0x00680004)
// runs once before WinMain, and the destructors that they give atexit,
// which its exit calls once, last registered first. Each constructs its
// global with its class's constructor; the classes' own constructors and
// destructors are written with their classes, or still recompiled.
#include "civ3/crt/runtime.h"
#include "civ3/engine/pcx.h"
#include "civ3/override.h"
#include "civ3/ui/civilopedia_form.h"

CIV3_HAND_WRITTEN(atexit);

namespace {

namespace globals = civ3::globals;
namespace entries = civ3::entries;
using civ3::gaddr;

uint32_t at_exit(rc::Cpu& c, uint32_t destroy) { return civ3::call(c, civ3_atexit, {destroy}); }

} // namespace

// The Civilopedia's form and the eight sprites of its books' covers.
CIV3_CDECL(civilopedia_initialize) {
	civ3::direct<civ3::ui::civilopedia_construct>(c, civ3::Civilopedia(c, globals::civilopedia));
	return at_exit(c, entries::civilopedia_destroy);
}
CIV3_CDECL(civilopedia_destroy) {
	civ3::direct<civ3::ui::civilopedia_destruct>(c, civ3::Civilopedia(c, globals::civilopedia));
	return c.eax;
}
CIV3_CDECL(civilopedia_covers_initialize) {
	civ3::direct<civ3::crt::eh_vector_constructor_iterator>(c, gaddr<void>(globals::civilopedia_covers),
	                                                        civ3::Sprite::size, 8, entries::sprite_construct,
	                                                        entries::sprite_destruct);
	return at_exit(c, entries::civilopedia_covers_destroy);
}
CIV3_CDECL(civilopedia_covers_destroy) {
	civ3::direct<civ3::crt::eh_vector_destructor_iterator>(c, gaddr<void>(globals::civilopedia_covers),
	                                                       civ3::Sprite::size, 8, entries::sprite_destruct);
	return 0;
}
