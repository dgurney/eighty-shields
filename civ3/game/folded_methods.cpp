// The game's folded methods: one-line bodies that the linker gave one copy
// each, which the vtables of many classes share and some callers call
// directly (the int vectors' destroy of a range). Each name says what the
// code does, whoever's slot it fills; `_N` is the count of stack arguments
// it pops. The engine's own copies are in civ3/engine/audio_helpers.cpp.
#include "civ3/game/native/folded_methods.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/window_redraw.h"
#include "civ3/net/poll.h"
#include "civ3/engine/animation.h"
#include "civ3/guest/override.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/map.h"

// The empty bodies leave eax as they find it.
void civ3::game::method_noop_1(civ3::Word) { return; }
void civ3::game::method_noop_2(civ3::Word, civ3::Word) { return; }
void civ3::game::method_noop_3(civ3::Word, civ3::Word, civ3::Word) { return; }
uint32_t civ3::game::method_zero_1(civ3::Word) { return 0; }
uint32_t civ3::game::method_zero_2(civ3::Word, civ3::Word) { return 0; }
uint32_t civ3::game::method_zero_3(civ3::Word, civ3::Word, civ3::Word) { return 0; }
uint32_t civ3::game::method_zero_4(civ3::Word, civ3::Word, civ3::Word, civ3::Word) { return 0; }
uint32_t civ3::game::method_zero_7(civ3::Word, civ3::Word, civ3::Word, civ3::Word, civ3::Word, civ3::Word, civ3::Word) { return 0; }
uint32_t civ3::game::method_0x18_4(civ3::Word, civ3::Word, civ3::Word, civ3::Word) { return 0x18; }
uint32_t civ3::game::method_one() { return 1; }
// The same body again, which the linker kept apart (the timer slots, 0x118,
// of the credits' and two other screens' vtables).
uint32_t civ3::game::method_one_second() { return 1; }
uint32_t civ3::game::method_one_2(civ3::Word, civ3::Word) { return 1; }
namespace civ3::game {

uint32_t method_first_argument(uint32_t argument) { return argument; }
gaddr<void> method_this(gaddr<void> self) { return self; }

// The form is recovered from its embedded surface.
Form method_this_from_surface(Surface self) { return Form::from_surface(self); }

gaddr<int8_t> method_dword_at_4(AnimationInfo self) { return self.path().get(); }
Word method_dword_at_8(gaddr<void> self) {
	const Tile tile(self.as<Tile>());
	if (tile.vtable() == CIV3_VTABLE(tile_vtable) || tile.vtable() == CIV3_VTABLE(tile_base_vtable))
		return tile.resource().get();
	return AnimationInfo(self.as<AnimationInfo>()).palette().get();
}
gaddr<SoundProxy> method_dword_at_0x48(SoundProxy self) { return self.previous().get(); }
gaddr<SoundProxy> method_dword_at_0x4c(SoundProxy self) { return self.next().get(); }
gaddr<const char> method_address_of_0x74(biq::Civilization self) { return self.adjective().ptr(); }

uint32_t method_dword_at_0x20_1(AnimationInfo self, uint32_t) { return self.unknown_20(); }
uint32_t method_dword_at_0x24_1(AnimationInfo self, uint32_t) { return self.unknown_24(); }

uint32_t surface_slot_init(Surface self, uint32_t width, uint32_t height, uint32_t bits, uint32_t flags) {
	return engine::surface_init(self, width, height, bits, flags, 0, 0);
}
uint32_t surface_slot_create(Surface self, uint32_t width, uint32_t height, uint32_t bits) {
	return engine::surface_create(self, width, height, bits);
}
uint32_t surface_slot_release(Surface self) { return engine::surface_release(self); }

uint32_t form_slot_present(Form self) {
	engine::window_present(self, 0);
	return 0u;
}

} // namespace civ3::game

// A screen's poll that has nothing of its own: the network's messages
// handled, and 1.
uint32_t civ3::game::form_poll_network() {
	civ3::net::poll();
	return 1;
}
