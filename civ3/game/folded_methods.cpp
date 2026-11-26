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

// The empty bodies leave eax as they find it.
void civ3::game::method_noop_1(rc::Cpu&, civ3::Word) { return; }
CIV3_ADAPTER(method_noop_1, civ3::game::method_noop_1);
void civ3::game::method_noop_2(rc::Cpu&, civ3::Word, civ3::Word) { return; }
CIV3_ADAPTER(method_noop_2, civ3::game::method_noop_2);
void civ3::game::method_noop_3(rc::Cpu&, civ3::Word, civ3::Word, civ3::Word) { return; }
CIV3_ADAPTER(method_noop_3, civ3::game::method_noop_3);

uint32_t civ3::game::method_zero_1(rc::Cpu& c, civ3::Word) { (void)c; return 0; }
CIV3_ADAPTER(method_zero_1, civ3::game::method_zero_1);
uint32_t civ3::game::method_zero_2(rc::Cpu& c, civ3::Word, civ3::Word) { (void)c; return 0; }
CIV3_ADAPTER(method_zero_2, civ3::game::method_zero_2);
uint32_t civ3::game::method_zero_3(rc::Cpu& c, civ3::Word, civ3::Word, civ3::Word) { (void)c; return 0; }
CIV3_ADAPTER(method_zero_3, civ3::game::method_zero_3);
uint32_t civ3::game::method_zero_4(rc::Cpu& c, civ3::Word, civ3::Word, civ3::Word, civ3::Word) { (void)c; return 0; }
CIV3_ADAPTER(method_zero_4, civ3::game::method_zero_4);
uint32_t civ3::game::method_zero_7(rc::Cpu& c, civ3::Word, civ3::Word, civ3::Word, civ3::Word, civ3::Word, civ3::Word, civ3::Word) { (void)c; return 0; }
CIV3_ADAPTER(method_zero_7, civ3::game::method_zero_7);
uint32_t civ3::game::method_0x18_4(rc::Cpu& c, civ3::Word, civ3::Word, civ3::Word, civ3::Word) { (void)c; return 0x18; }
CIV3_ADAPTER(method_0x18_4, civ3::game::method_0x18_4);
uint32_t civ3::game::method_one(rc::Cpu& c) { (void)c; return 1; }
CIV3_ADAPTER(method_one, civ3::game::method_one);
// The same body again, which the linker kept apart (the timer slots, 0x118,
// of the credits' and two other screens' vtables).
uint32_t civ3::game::method_one_second(rc::Cpu& c) { (void)c; return 1; }
CIV3_ADAPTER(method_one_second, civ3::game::method_one_second);
uint32_t civ3::game::method_one_2(rc::Cpu& c, civ3::Word, civ3::Word) { (void)c; return 1; }
CIV3_ADAPTER(method_one_2, civ3::game::method_one_2);
namespace civ3::game {
namespace {

struct FoldedWordsLayout {
	uint32_t first_word;
	uint32_t second_word;
	uint32_t third_word;
	uint8_t unused[0x3c];
	uint32_t word_48;
	uint32_t word_4c;
};
static_assert(offsetof(FoldedWordsLayout, second_word) == 4);
static_assert(offsetof(FoldedWordsLayout, third_word) == 8);
static_assert(offsetof(FoldedWordsLayout, word_48) == 0x48);
static_assert(offsetof(FoldedWordsLayout, word_4c) == 0x4c);

// These bodies are shared across unrelated receivers, including animation INI
// paths and tiles, so their argument guarantees only the named word position.
struct FoldedWords : View<FoldedWords, FoldedWordsLayout> {
	using View::View;
	CIV3_FIELDS(second_word, third_word, word_48, word_4c)
};

} // namespace

uint32_t method_first_argument(rc::Cpu&, uint32_t argument) { return argument; }
gaddr<void> method_this(rc::Cpu&, gaddr<void> self) { return self; }

// The form is recovered from its embedded surface.
Form method_this_from_surface(rc::Cpu&, Surface self) { return Form::from_surface(self); }

uint32_t method_dword_at_4(rc::Cpu& c, gaddr<void> self) { return FoldedWords(c, self.as<FoldedWords>()).second_word(); }
uint32_t method_dword_at_8(rc::Cpu& c, gaddr<void> self) { return FoldedWords(c, self.as<FoldedWords>()).third_word(); }
// These entries serve sound-list slots and direct calls for bombard
// strength and range in city production (0x00431735 and 0x004317dd).
uint32_t method_dword_at_0x48(rc::Cpu& c, gaddr<void> self) { return FoldedWords(c, self.as<FoldedWords>()).word_48(); }
uint32_t method_dword_at_0x4c(rc::Cpu& c, gaddr<void> self) { return FoldedWords(c, self.as<FoldedWords>()).word_4c(); }
gaddr<const char> method_address_of_0x74(rc::Cpu&, biq::Civilization self) { return self.adjective().ptr(); }

uint32_t method_dword_at_0x20_1(rc::Cpu&, AnimationInfo self, uint32_t) { return self.unknown_20(); }
uint32_t method_dword_at_0x24_1(rc::Cpu&, AnimationInfo self, uint32_t) { return self.unknown_24(); }

uint32_t surface_slot_init(rc::Cpu& c, Surface self, uint32_t width, uint32_t height, uint32_t bits, uint32_t flags) {
	return direct<engine::surface_init>(c, self, width, height, bits, flags, 0, 0);
}
uint32_t surface_slot_create(rc::Cpu& c, Surface self, uint32_t width, uint32_t height, uint32_t bits) {
	return direct<engine::surface_create>(c, self, width, height, bits);
}
uint32_t surface_slot_release(rc::Cpu& c, Surface self) { return direct<engine::surface_release>(c, self); }

uint32_t form_slot_present(rc::Cpu& c, Form self) {
	direct<engine::window_present>(c, self, 0);
	return previous_result(c);
}

} // namespace civ3::game

// A screen's poll that has nothing of its own: the network's messages
// handled, and 1.
uint32_t civ3::game::form_poll_network(rc::Cpu& c) {
	civ3::direct<civ3::net::poll>(c);
	return 1;
}
CIV3_ADAPTER(form_poll_network, civ3::game::form_poll_network);
CIV3_ADAPTER(method_first_argument, civ3::game::method_first_argument);
CIV3_ADAPTER(method_this, civ3::game::method_this);
CIV3_ADAPTER(method_this_from_surface, civ3::game::method_this_from_surface);
CIV3_ADAPTER(method_dword_at_4, civ3::game::method_dword_at_4);
CIV3_ADAPTER(method_dword_at_8, civ3::game::method_dword_at_8);
CIV3_ADAPTER(method_dword_at_0x48, civ3::game::method_dword_at_0x48);
CIV3_ADAPTER(method_dword_at_0x4c, civ3::game::method_dword_at_0x4c);
CIV3_ADAPTER(method_address_of_0x74, civ3::game::method_address_of_0x74);
CIV3_ADAPTER(method_dword_at_0x20_1, civ3::game::method_dword_at_0x20_1);
CIV3_ADAPTER(method_dword_at_0x24_1, civ3::game::method_dword_at_0x24_1);
CIV3_ADAPTER(surface_slot_init, civ3::game::surface_slot_init);
CIV3_ADAPTER(surface_slot_create, civ3::game::surface_slot_create);
CIV3_ADAPTER(surface_slot_release, civ3::game::surface_slot_release);
CIV3_ADAPTER(form_slot_present, civ3::game::form_slot_present);
